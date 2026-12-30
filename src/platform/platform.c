#define SDL_MAIN_HANDLED   // src/main.c owns main()
#define _CRT_RAND_S        // rand_s, on Windows
#include "platform/internal.h"
#include <SDL3/SDL.h>
#include <SDL3/SDL_main.h>
#include <assert.h>
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#ifndef _WIN32
#include <sys/random.h>
#endif

// A button or key. At most one change is shown per poll, so a click shorter than a frame is held for one frame,
// and letting go and pressing again within a frame is seen as both.
typedef struct { bool down, shown; uint8_t waiting; } Held;   // waiting: changes not shown yet

enum { MAX_PADS = 4 };                                        // one player: whichever pad is used, more than these do nothing
typedef struct { SDL_Gamepad *open; SDL_JoystickID id; bool pulled[2]; } Pad;            // pulled: its triggers

static struct {
    bool        on, null;
    SDL_Window *window;
    int         width, height;                                // in pixels
    float       density;                                      // pixels per unit of SDL's mouse position
    PlatView    view;
    Held        controls[CONTROL_COUNT][3], digits[7];        // each control with its two keys and its button on the gamepad; 3 to 9
    uint16_t    pressed;                                      // what went down in this poll, the first of all
    float       x, y;                                         // the mouse, in pixels
    int         wheel;                                        // steps not reported yet
    Pad         pads[MAX_PADS];
    int         polls;                                        // counted up to the second
    int         pad;                                          // the one that was used last, -1 when it was the mouse or the keyboard
    float       pad_x, pad_y;                                 // where the mouse was then
    bool        away;                                         // another window has the keyboard
    InputFrame  next;                                         // null backend
} plat;
static char error_text[256];

bool plat_fail(const char *what, const char *why) {
    snprintf(error_text, sizeof error_text, "%s: %s", what, why);
    return false;
}
const char *plat_error(void) { return error_text; }
bool plat_is_null(void) { return !plat.on || plat.null; }

// ---- the canvas ----
PlatView plat_view(int width, int height) {
    float w = (float)(width > 0 ? width : 1), h = (float)(height > 0 ? height : 1);   // a minimised window has no size
    float across = w / CANVAS_W, down = h / CANVAS_H, scale = across < down ? across : down;
    return (PlatView){scale, (w - CANVAS_W * scale) * 0.5f, (h - CANVAS_H * scale) * 0.5f};
}

static int16_t sixteenths(float units) {
    float v = floorf(units * 16 + 0.5f);
    if (!(v > INT16_MIN)) return v == v ? INT16_MIN : 0;      // v != v: not a number
    return v < INT16_MAX ? (int16_t)v : INT16_MAX;
}

void plat_to_canvas(PlatView v, float px, float py, int16_t *x, int16_t *y) {
    *x = sixteenths((px - v.x) / v.scale);
    *y = sixteenths((py - v.y) / v.scale);
}

// ---- the window ----
static bool measure(void) {   // true when the size changed
    int w = 0, h = 0;
    SDL_GetWindowSizeInPixels(plat.window, &w, &h);
    float density = SDL_GetWindowPixelDensity(plat.window);
    plat.density = density > 0 ? density : 1;
    if (w == plat.width && h == plat.height) return false;
    plat.width = w;
    plat.height = h;
    plat.view = plat_view(w, h);
    return true;
}

bool plat_init(PlatBackend backend, const char *title, int width, int height, bool hidden) {
    assert(!plat.on);
    error_text[0] = 0;
    plat.null = backend == PLAT_NULL;
    SDL_SetMainReady();
    if (!SDL_Init(plat.null ? 0 : SDL_INIT_VIDEO)) return plat_fail("SDL does not start", SDL_GetError());
    plat.on = true;
    if (plat.null) {
        plat.width = width;
        plat.height = height;
    } else {
        SDL_WindowFlags flags = SDL_WINDOW_RESIZABLE | SDL_WINDOW_HIGH_PIXEL_DENSITY | (hidden ? SDL_WINDOW_HIDDEN : 0);
        plat.window = SDL_CreateWindow(title, width, height, flags);
        if (!plat.window) {
            plat_fail("no window", SDL_GetError());
            plat_shutdown();
            return false;
        }
        measure();
        hear_the_end();
        plat.pad = -1;
        plat.x = (float)plat.width / 2;                       // until the mouse moves for the first time
        plat.y = (float)plat.height / 2;
    }
    if (files_start()) return true;
    plat_shutdown();
    return false;
}

void plat_shutdown(void) {
    if (!plat.on) return;
    files_stop();
    desktop_stop();
    for (int i = 0; i < MAX_PADS; i++)
        if (plat.pads[i].open) SDL_CloseGamepad(plat.pads[i].open);
    if (plat.window) SDL_DestroyWindow(plat.window);
    SDL_Quit();
    SDL_zero(plat);
}

bool plat_opens_windows(void) {
#ifdef _WIN32
    return true;
#else
    for (int i = 0; i < SDL_GetNumVideoDrivers(); i++) {
        const char *name = SDL_GetVideoDriver(i);
        if (name && (strcmp(name, "x11") == 0 || strcmp(name, "wayland") == 0)) return true;
    }
    return false;
#endif
}
void *plat_window(void) { return plat.window; }
bool plat_has_focus(void) { return !plat.away; }
void plat_mouse(float *x, float *y) { *x = plat.x, *y = plat.y; }
void plat_size(int *width, int *height) {
    *width = plat.width;
    *height = plat.height;
}

// ---- input ----
static void change(Held *h, bool down) {
    if (h->down == down) return;                              // also the repeats of a held key
    h->down = down;
    if (++h->waiting > 2) h->waiting -= 2;                    // after a long stall, do not play back old clicks
}
static bool show(Held *h) {
    if (h->waiting) {
        h->waiting--;
        h->shown = !h->shown;
    }
    return h->shown;
}

// ---- what a key or a button does ----
#define MOUSE(n) (uint16_t)(PRESS_MOUSE + SDL_BUTTON_##n)
#define PAD(n) (uint16_t)(PRESS_PAD + SDL_GAMEPAD_BUTTON_##n)
#define KEY(n) (uint16_t)SDL_SCANCODE_##n                     // where the key is, so 1 is 1 on a French keyboard too
static const PlatBinding USUAL[CONTROL_COUNT] = {             // SOUTH is A, or the cross
    [CONTROL_LEFT] = {{KEY(A), KEY(LEFT)}, 0}, [CONTROL_RIGHT] = {{KEY(D), KEY(RIGHT)}, 0}, [CONTROL_UP] = {{KEY(W), KEY(UP)}, 0}, [CONTROL_DOWN] = {{KEY(S), KEY(DOWN)}, 0},
    [CONTROL_ATTACK] = {{MOUSE(LEFT), 0}, PAD(WEST)}, [CONTROL_SPECIAL] = {{MOUSE(RIGHT), 0}, PAD(NORTH)}, [CONTROL_DASH] = {{KEY(SPACE), 0}, PAD(SOUTH)},
    [CONTROL_USE] = {{KEY(E), 0}, PAD(EAST)}, [CONTROL_FIRST] = {{KEY(1), 0}, PAD(LEFT_SHOULDER)}, [CONTROL_SECOND] = {{KEY(2), 0}, PAD(RIGHT_SHOULDER)},
    [CONTROL_MENU] = {{KEY(ESCAPE), 0}, PAD(START)},        // and jump is nothing
}, JUMPS[CONTROL_COUNT] = {                                   // the second keys are for whoever plays with the arrows and without a mouse
    [CONTROL_LEFT] = {{KEY(A), KEY(LEFT)}, 0}, [CONTROL_RIGHT] = {{KEY(D), KEY(RIGHT)}, 0}, [CONTROL_UP] = {{KEY(W), KEY(UP)}, 0}, [CONTROL_DOWN] = {{KEY(S), KEY(DOWN)}, 0},
    [CONTROL_ATTACK] = {{MOUSE(LEFT), KEY(X)}, PAD(WEST)}, [CONTROL_SPECIAL] = {{MOUSE(RIGHT), KEY(V)}, PAD(NORTH)}, [CONTROL_DASH] = {{KEY(LSHIFT), KEY(C)}, PAD_RIGHT_TRIGGER},
    [CONTROL_USE] = {{KEY(E), 0}, PAD(EAST)}, [CONTROL_FIRST] = {{KEY(TAB), KEY(1)}, PAD(LEFT_SHOULDER)}, [CONTROL_SECOND] = {{KEY(2), KEY(F)}, PAD(RIGHT_SHOULDER)},
    [CONTROL_MENU] = {{KEY(ESCAPE), 0}, PAD(START)}, [CONTROL_JUMP] = {{KEY(SPACE), KEY(Z)}, PAD(SOUTH)},
};
static const uint16_t BITS[CONTROL_COUNT] = {0, 0, 0, 0, KEY_ATTACK, KEY_SPECIAL, KEY_LENS, KEY_USE, KEY_CONNECT, KEY_REFUSE, KEY_MENU, KEY_JUMP};
_Static_assert((int)SDL_SCANCODE_COUNT <= (int)PRESS_MOUSE && (int)PRESS_PAD + (int)SDL_GAMEPAD_BUTTON_COUNT <= (int)PAD_LEFT_TRIGGER && (int)PAD_RIGHT_TRIGGER < (int)PRESS_END, "every press has a number of its own");
_Static_assert(SDL_SCANCODE_9 - SDL_SCANCODE_3 == 6 && KEY_THIRD << 6 < KEY_JUMP, "seven digits in a row");

static void let_go_of_all(int first);
static struct { bool changed; PlatBinding own[CONTROL_COUNT]; } bindings;               // of the program, not of a window
static const PlatBinding *usual = USUAL;
void plat_usual_jumps(bool jumps) {
    if (usual == (jumps ? JUMPS : USUAL)) return;
    let_go_of_all(0);
    usual = jumps ? JUMPS : USUAL;
}
PlatBinding plat_usual_binding(PlatControl c) { return usual[c]; }
PlatBinding plat_binding_without_jump(PlatControl c) { return USUAL[c]; }
PlatBinding plat_binding(PlatControl c) { return bindings.changed ? bindings.own[c] : usual[c]; }
void plat_bind(PlatControl c, PlatBinding b) {
    if (!bindings.changed) memcpy(bindings.own, usual, sizeof USUAL);
    bindings.changed = true;
    for (int i = 0; i < 3; i++) change(&plat.controls[c][i], false);                     // whoever holds the old one lets go of it now
    bindings.own[c] = b;
}
static uint16_t code_of(PlatControl c, int slot) {
    const PlatBinding *b = bindings.changed ? &bindings.own[c] : &usual[c];
    return slot < 2 ? b->keys[slot] : b->pad;
}
// The same key may do two things, when the player wants it so. True: it does something.
static bool press(uint16_t code, bool down) {
    bool known = false;
    for (int c = 0; c < CONTROL_COUNT; c++)
        for (int slot = 0; code && slot < 3; slot++)
            if (code_of((PlatControl)c, slot) == code) change(&plat.controls[c][slot], down), known = true;
    if (!known && plat_is_choice(code)) change(&plat.digits[code - SDL_SCANCODE_3], down), known = true;
    return known;
}

bool plat_is_choice(uint16_t code) { return code >= SDL_SCANCODE_3 && code <= SDL_SCANCODE_9; }
bool plat_can_bind(uint16_t code) {
    if (code >= PRESS_MOUSE) return code < PRESS_END;
    return code >= SDL_SCANCODE_A && code < SDL_SCANCODE_LGUI && !(code >= SDL_SCANCODE_F1 && code <= SDL_SCANCODE_PAUSE) && !(code >= SDL_SCANCODE_F13 && code <= SDL_SCANCODE_F24)
        && code != SDL_SCANCODE_LALT && code != SDL_SCANCODE_APPLICATION;                 // the system or the window has these
}
uint16_t plat_pressed(void) { return plat.pressed; }
_Static_assert((int)PAD_START == (int)PRESS_PAD + (int)SDL_GAMEPAD_BUTTON_START && (int)PAD_NORTH == (int)PRESS_PAD + (int)SDL_GAMEPAD_BUTTON_NORTH && (int)PAD_UP == (int)PRESS_PAD + (int)SDL_GAMEPAD_BUTTON_DPAD_UP &&
               (int)PAD_RIGHT == (int)PRESS_PAD + (int)SDL_GAMEPAD_BUTTON_DPAD_RIGHT, "the names in platform.h are SDL's");
bool plat_pad_down(uint16_t code) {
    bool down = false;
    for (int i = 0; i < MAX_PADS && !plat.away && code >= PAD_LEFT_TRIGGER && code <= PAD_RIGHT_TRIGGER; i++) down |= plat.pads[i].pulled[code - PAD_LEFT_TRIGGER];
    for (int i = 0; i < MAX_PADS && !plat.away && code >= PRESS_PAD && code < PAD_LEFT_TRIGGER; i++)
        down |= plat.pads[i].open && SDL_GetGamepadButton(plat.pads[i].open, (SDL_GamepadButton)(code - PRESS_PAD));
    return down;
}
const char *plat_press_name(uint16_t code) {
    static const char *const MICE[] = {"Left mouse", "Middle mouse", "Right mouse", "Mouse 4", "Mouse 5"};
    static const char *const PADS[SDL_GAMEPAD_BUTTON_COUNT] = {
        [SDL_GAMEPAD_BUTTON_BACK] = "Back", [SDL_GAMEPAD_BUTTON_GUIDE] = "Guide", [SDL_GAMEPAD_BUTTON_START] = "Start", [SDL_GAMEPAD_BUTTON_LEFT_STICK] = "Left stick, pressed",
        [SDL_GAMEPAD_BUTTON_RIGHT_STICK] = "Right stick, pressed", [SDL_GAMEPAD_BUTTON_LEFT_SHOULDER] = "Left shoulder", [SDL_GAMEPAD_BUTTON_RIGHT_SHOULDER] = "Right shoulder",
        [SDL_GAMEPAD_BUTTON_DPAD_UP] = "Up", [SDL_GAMEPAD_BUTTON_DPAD_DOWN] = "Down", [SDL_GAMEPAD_BUTTON_DPAD_LEFT] = "Left", [SDL_GAMEPAD_BUTTON_DPAD_RIGHT] = "Right"};
    if (code == 0 || code >= PRESS_END) return "";
    if (code == PAD_LEFT_TRIGGER || code == PAD_RIGHT_TRIGGER) return code == PAD_LEFT_TRIGGER ? "Left trigger" : "Right trigger";
    if (code >= PRESS_PAD) {
        const int button = code - PRESS_PAD;
        if (button <= SDL_GAMEPAD_BUTTON_NORTH) {             // what is printed on them depends on who made it
            static const char *const FACES[][2] = {{"A", "Cross"}, {"B", "Circle"}, {"X", "Square"}, {"Y", "Triangle"}};
            const SDL_GamepadButtonLabel label = plat.pad >= 0 && plat.pads[plat.pad].open ? SDL_GetGamepadButtonLabel(plat.pads[plat.pad].open, (SDL_GamepadButton)button) : SDL_GAMEPAD_BUTTON_LABEL_UNKNOWN;
            if (label >= SDL_GAMEPAD_BUTTON_LABEL_A && label <= SDL_GAMEPAD_BUTTON_LABEL_Y) return FACES[label - SDL_GAMEPAD_BUTTON_LABEL_A][0];
            if (label >= SDL_GAMEPAD_BUTTON_LABEL_CROSS && label <= SDL_GAMEPAD_BUTTON_LABEL_TRIANGLE) return FACES[label - SDL_GAMEPAD_BUTTON_LABEL_CROSS][1];
            return FACES[button][0];
        }
        return button < SDL_GAMEPAD_BUTTON_COUNT && PADS[button] ? PADS[button] : "Another button";
    }
    if (code >= PRESS_MOUSE) return code - PRESS_MOUSE >= 1 && code - PRESS_MOUSE <= 5 ? MICE[code - PRESS_MOUSE - 1] : "Another button";
    if (code >= SDL_SCANCODE_RIGHT && code <= SDL_SCANCODE_UP) {
        static const char *const ARROWS[] = {"Right arrow", "Left arrow", "Down arrow", "Up arrow"};
        return ARROWS[code - SDL_SCANCODE_RIGHT];
    }
    const char *name = SDL_GetKeyName(SDL_GetKeyFromScancode((SDL_Scancode)code, SDL_KMOD_NONE, false));               // what is printed on this keyboard
    return name && *name ? name : "Another key";
}

// A row of them as bits.
static uint32_t show_all(Held *h, int n) {
    uint32_t bits = 0;
    for (int i = 0; i < n; i++) bits |= (uint32_t)show(&h[i]) << i;
    return bits;
}
static void let_go(Held *h, int n) {
    for (int i = 0; i < n; i++) change(&h[i], false);
}
static void let_go_of_all(int first) {                        // first: 0, or 2 for the gamepad alone
    for (int c = 0; c < CONTROL_COUNT; c++) let_go(&plat.controls[c][first], 3 - first);
    if (first == 0) let_go(plat.digits, 7);
}

// ---- gamepads ----
static int find_pad(SDL_JoystickID id) {                      // 0: an empty place
    for (int i = 0; i < MAX_PADS; i++)
        if (plat.pads[i].id == id) return i;
    return -1;
}
static void use_pad(int i) {
    if (i < 0) return;
    plat.pad = i;
    plat.pad_x = plat.x;
    plat.pad_y = plat.y;
}

// A stick at rest is never quite in the middle, and one that is pushed to the end does not always reach it.
bool pad_stick(int x, int y, float rest, int8_t *out_x, int8_t *out_y) {
    const float fx = (float)x / 32767, fy = (float)y / 32767, end = 0.95f;
    const float length = sqrtf(fx * fx + fy * fy), pushed = length < rest ? 0 : length < end ? (length - rest) / (end - rest) : 1;
    *out_x = pushed > 0 ? (int8_t)(fx / length * pushed * 127 + (fx < 0 ? -0.5f : 0.5f)) : 0;
    *out_y = pushed > 0 ? (int8_t)(fy / length * pushed * 127 + (fy < 0 ? -0.5f : 0.5f)) : 0;
    return length > 0.5f;
}

static void sticks(InputFrame *f, const bool way[4]) {        // way: left, right, up and down of the keys
    for (int i = 0; i < MAX_PADS && !plat.away; i++) {
        if (!plat.pads[i].open) continue;
        int8_t v[4];
        const bool left = pad_stick(SDL_GetGamepadAxis(plat.pads[i].open, SDL_GAMEPAD_AXIS_LEFTX), SDL_GetGamepadAxis(plat.pads[i].open, SDL_GAMEPAD_AXIS_LEFTY), STICK_REST_LEFT, &v[0], &v[1]);
        const bool right = pad_stick(SDL_GetGamepadAxis(plat.pads[i].open, SDL_GAMEPAD_AXIS_RIGHTX), SDL_GetGamepadAxis(plat.pads[i].open, SDL_GAMEPAD_AXIS_RIGHTY), STICK_REST_RIGHT, &v[2], &v[3]);
        if (!(v[0] || v[1] || v[2] || v[3])) continue;
        if (left || right) use_pad(i);                            // a worn stick walks a little, but it does not take the aim from the mouse
        f->move_x = v[0], f->move_y = v[1], f->aim_x = v[2], f->aim_y = v[3];
    }
    const int x = way[1] - way[0], y = way[3] - way[2];
    if (!x && !y) return;
    const int far = x && y ? 90 : 127;                        // 90 = 127 / sqrt 2: slantwise is not faster
    f->move_x = (int8_t)(x * far);
    f->move_y = (int8_t)(y * far);
}

static bool of_splash(const SDL_Event *e) { return e->window.windowID && e->window.windowID != SDL_GetWindowID(plat.window); }
static void went(uint16_t code, bool down) {
    if (down && !plat.pressed) plat.pressed = code;
}

static PlatInput poll_window(void) {
    PlatInput in = {0};
    bool pressed = false;
    float press_x = 0, press_y = 0;
    SDL_Event e;
    plat.pressed = 0;
    // Looking for gamepads takes 0.1 s, so the first picture comes before it. Without this there are no pads, and that is all.
    if (plat.polls < 2 && ++plat.polls == 2) SDL_InitSubSystem(SDL_INIT_GAMEPAD);
    events_clear();
    in.quit = session_ends();
    while (SDL_PollEvent(&e)) {
        events_add(&e, plat.density);
        switch (e.type) {
        case SDL_EVENT_QUIT: in.quit = true; break;
        case SDL_EVENT_WINDOW_CLOSE_REQUESTED: in.quit |= !of_splash(&e); break;
        case SDL_EVENT_WINDOW_PIXEL_SIZE_CHANGED:
        case SDL_EVENT_WINDOW_DISPLAY_SCALE_CHANGED:
            in.resized |= measure();
            break;
        case SDL_EVENT_WINDOW_FOCUS_LOST:                     // nobody tells this window when they are let go now
            if (of_splash(&e)) break;
            let_go_of_all(0);
            plat.away = true;
            break;
        case SDL_EVENT_WINDOW_FOCUS_GAINED:
            if (!of_splash(&e)) plat.away = false;
            break;
        case SDL_EVENT_GAMEPAD_ADDED: {
            const int i = find_pad(0);
            if (i < 0 || find_pad(e.gdevice.which) >= 0) break;
            plat.pads[i].open = SDL_OpenGamepad(e.gdevice.which);
            if (plat.pads[i].open) plat.pads[i].id = e.gdevice.which;
            break;
        }
        case SDL_EVENT_GAMEPAD_REMOVED: {
            const int i = find_pad(e.gdevice.which);
            if (i < 0) break;
            SDL_CloseGamepad(plat.pads[i].open);
            plat.pads[i] = (Pad){0};
            let_go_of_all(2);                                 // it may have been unplugged with a button down
            in.pad_gone |= plat.pad == i;
            if (plat.pad == i) plat.pad = -1;
            break;
        }
        case SDL_EVENT_GAMEPAD_BUTTON_DOWN:
        case SDL_EVENT_GAMEPAD_BUTTON_UP:
            went((uint16_t)(PRESS_PAD + e.gbutton.button), e.gbutton.down);
            if (press((uint16_t)(PRESS_PAD + e.gbutton.button), e.gbutton.down) && e.gbutton.down) use_pad(find_pad(e.gbutton.which));
            break;
        case SDL_EVENT_GAMEPAD_AXIS_MOTION: {                 // a trigger is a button that is half pulled; it is let go only when it is nearly back
            const int which = e.gaxis.axis == SDL_GAMEPAD_AXIS_LEFT_TRIGGER ? 0 : e.gaxis.axis == SDL_GAMEPAD_AXIS_RIGHT_TRIGGER ? 1 : -1, i = find_pad(e.gaxis.which);
            if (which < 0 || i < 0) break;
            const bool was = plat.pads[i].pulled[which], now = e.gaxis.value > (was ? 8000 : 14000);
            if (now == was) break;
            const uint16_t code = (uint16_t)(PAD_LEFT_TRIGGER + which);
            plat.pads[i].pulled[which] = now;
            went(code, now);
            if (press(code, now) && now) use_pad(i);
            break;
        }
        case SDL_EVENT_MOUSE_MOTION:
            plat.x = e.motion.x * plat.density;
            plat.y = e.motion.y * plat.density;
            if (fabsf(plat.x - plat.pad_x) + fabsf(plat.y - plat.pad_y) > 8) plat.pad = -1;   // not because the table shook
            break;
        case SDL_EVENT_MOUSE_BUTTON_DOWN:
        case SDL_EVENT_MOUSE_BUTTON_UP:
            plat.x = e.button.x * plat.density;
            plat.y = e.button.y * plat.density;
            plat.pad = -1;
            went((uint16_t)(PRESS_MOUSE + e.button.button), e.button.down);
            if (!press((uint16_t)(PRESS_MOUSE + e.button.button), e.button.down)) break;
            if (e.button.down && !pressed) {                  // a click counts where it happened, not where the mouse went next
                pressed = true;
                press_x = plat.x;
                press_y = plat.y;
            }
            break;
        case SDL_EVENT_MOUSE_WHEEL:
            plat.wheel += e.wheel.integer_y;                  // whole steps; SDL adds up the fractions of a trackpad
            break;
        case SDL_EVENT_KEY_DOWN:
        case SDL_EVENT_KEY_UP:
            if (e.key.down && !e.key.repeat) {
                in.save |= e.key.scancode == SDL_SCANCODE_F5;
                in.load |= e.key.scancode == SDL_SCANCODE_F9;
                in.meter |= e.key.scancode == SDL_SCANCODE_F3;
            }
            if (e.key.down && e.key.scancode == SDL_SCANCODE_RETURN && e.key.mod & SDL_KMOD_ALT) break;              // changes the window, and is no Enter
            if (!e.key.repeat) went((uint16_t)e.key.scancode, e.key.down);
            if (press((uint16_t)e.key.scancode, e.key.down) && e.key.down) plat.pad = -1;
            break;
        default: break;
        }
    }
    uint32_t keys = show_all(plat.digits, 7) * KEY_THIRD, buttons = 0;
    bool way[4] = {false};
    for (int c = 0; c < CONTROL_COUNT; c++)
        for (int slot = 0; slot < 3; slot++) {
            const uint16_t code = code_of((PlatControl)c, slot);
            if (!show(&plat.controls[c][slot])) continue;
            if (c < 4) way[c] = true;
            else if (code == MOUSE(LEFT) && c == CONTROL_ATTACK) buttons |= BUTTON_LEFT;                              // a hand on the desk, and a blow in a room
            else if (code == MOUSE(RIGHT) && c == CONTROL_SPECIAL) buttons |= BUTTON_RIGHT;
            else keys |= BITS[c];
        }
    sticks(&in.frame, way);
    in.frame.keys = (uint16_t)(keys | (plat.pad >= 0 ? KEY_PAD : 0));
    in.frame.buttons = input_buttons(buttons, plat.wheel);
    plat.wheel -= input_wheel(&in.frame);
    plat_to_canvas(plat.view, pressed ? press_x : plat.x, pressed ? press_y : plat.y, &in.frame.cursor_x, &in.frame.cursor_y);
    return in;
}

PlatInput plat_poll(void) {
    assert(plat.on);
    audio_look();
    if (!plat.null) return poll_window();
    PlatInput in = {.frame = plat.next};
    in.frame.tick = 0;
    plat.next.buttons &= 0xFF;                                // like a real device: what is held stays held, wheel steps come once
    return in;
}

void plat_null_input(const InputFrame *in) { plat.next = *in; }

// ---- time ----
uint64_t plat_now_ns(void) { return SDL_GetTicksNS(); }
float plat_refreshes(void) {
    if (!plat.window) return 0;
    const SDL_DisplayMode *mode = SDL_GetCurrentDisplayMode(SDL_GetDisplayForWindow(plat.window));
    return !mode ? 0 : mode->refresh_rate_numerator > 0 && mode->refresh_rate_denominator > 0 ? (float)mode->refresh_rate_numerator / (float)mode->refresh_rate_denominator : mode->refresh_rate;
}

bool plat_language(uint32_t nth, char out[16]) {
    if (plat.null) return false;                                  // a test goes the same way on every computer
    int count = 0;
    SDL_Locale **all = SDL_GetPreferredLocales(&count);
    const bool there = all && nth < (uint32_t)count && all[nth]->language;
    if (there) SDL_snprintf(out, 16, "%s%s%s", all[nth]->language, all[nth]->country ? "-" : "", all[nth]->country ? all[nth]->country : "");
    SDL_free(all);
    return there;
}

void plat_rumble(float strength) {
    static float now;                                             // what the gamepad was told last
    const float wanted = plat.pad < 0 || !(strength > 0) ? 0 : strength < 1 ? strength : 1;
    if (wanted == 0 && now == 0) return;
    now = wanted;
    // The heavy motor carries a blow, the light one gives it an edge. A tenth of a second longer than a frame, so nothing buzzes on when the game hangs.
    for (int i = 0; i < MAX_PADS; i++)
        if (plat.pads[i].open) SDL_RumbleGamepad(plat.pads[i].open, i == plat.pad ? (Uint16)(wanted * 65535) : 0, i == plat.pad ? (Uint16)(wanted * wanted * 40000) : 0, 100);
}

void plat_sleep_ns(uint64_t ns) { SDL_DelayNS(ns); }

// ---- the rest of the system ----
enum { PAGE = 4096 };

static SDL_AtomicInt blocks;
int plat_blocks(void) { return SDL_GetAtomicInt(&blocks); }
void *plat_allocate(size_t bytes) {
    // calloc, because the system has fresh pages that are zero already and only brings in those that somebody touches.
    uint8_t *whole = bytes < SIZE_MAX - 2 * PAGE ? SDL_calloc(1, bytes + PAGE + sizeof(void *)) : NULL;
    if (!whole) { plat_fail("out of memory", SDL_GetError()); return NULL; }
    SDL_AddAtomicInt(&blocks, 1);
    void **block = (void **)(((uintptr_t)whole + sizeof(void *) + PAGE - 1) & ~(uintptr_t)(PAGE - 1));
    block[-1] = whole;
    if (!plat.null) memset(block, 0, bytes);                  // with a window all pages come now and not during the game. Without one, tests and commands need few of them
    return block;
}
void plat_free(void *block) {
    if (!block) return;
    SDL_AddAtomicInt(&blocks, -1);
    SDL_free(((void **)block)[-1]);
}

static void (*log_reader)(const char *text);
void plat_log(const char *text) {
    if (log_reader) log_reader(text);
    else fprintf(stderr, "%s\n", text);
}
static void drop_line(void *user, int category, SDL_LogPriority priority, const char *text) { (void)user; (void)category; (void)priority; (void)text; }
void plat_log_into(void (*reader)(const char *text)) {
    log_reader = reader;
    SDL_SetLogOutputFunction(reader ? drop_line : SDL_GetDefaultLogOutputFunction(), NULL);          // remarks of SDL about the driver would stand between the lines of a command
}

uint64_t plat_random_seed(void) {
    uint64_t seed = 0;
#ifdef _WIN32
    unsigned int low = 0, high = 0;
    if (rand_s(&low) == 0 && rand_s(&high) == 0) seed = (uint64_t)high << 32 | low;
#else
    if (getrandom(&seed, sizeof seed, 0) != (ssize_t)sizeof seed) seed = 0;
#endif
    if (seed == 0) {                                          // no random numbers here: two games only have to differ
        SDL_Time now = 0;
        SDL_GetCurrentTime(&now);
        seed = (uint64_t)now | 1;
    }
    return seed;
}
