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
#ifdef _WIN32
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#else
#include <sys/random.h>
#include <sys/resource.h>
#include <unistd.h>
#endif

// A button or key. At most one change is shown per poll, so a click shorter than a frame is held for one frame,
// and letting go and pressing again within a frame is seen as both.
typedef struct { bool down, shown; uint8_t waiting; } Held;   // waiting: changes not shown yet

enum { MAX_PADS = 4 };                                        // one player: whichever pad is used, more than these do nothing
typedef struct { SDL_Gamepad *open; SDL_JoystickID id; } Pad;

static struct {
    bool        on, null;
    SDL_Window *window;
    int         width, height;                                // in pixels
    float       density;                                      // pixels per unit of SDL's mouse position
    PlatView    view;
    Held        buttons[2], keys[5], digits[7], ways[8], pad_keys[7];     // digits: 3 to 9. ways: the letters and the arrows for left, right, up, down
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

void *plat_window(void) { return plat.window; }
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

static Held *button(uint8_t number) {
    return number == SDL_BUTTON_LEFT ? &plat.buttons[0] : number == SDL_BUTTON_RIGHT ? &plat.buttons[1] : NULL;
}
static Held *key(SDL_Scancode code) {                         // where the key is, so 1 is 1 on a French keyboard too
    switch (code) {
    case SDL_SCANCODE_1: return &plat.keys[0];                // KEY_CONNECT
    case SDL_SCANCODE_2: return &plat.keys[1];                // KEY_REFUSE
    case SDL_SCANCODE_SPACE: return &plat.keys[2];            // KEY_LENS
    case SDL_SCANCODE_E: return &plat.keys[3];                // KEY_USE
    case SDL_SCANCODE_ESCAPE: return &plat.keys[4];           // KEY_MENU
    case SDL_SCANCODE_3: case SDL_SCANCODE_4: case SDL_SCANCODE_5: case SDL_SCANCODE_6: case SDL_SCANCODE_7: case SDL_SCANCODE_8: case SDL_SCANCODE_9:
        return &plat.digits[code - SDL_SCANCODE_3];
    case SDL_SCANCODE_A: return &plat.ways[0];
    case SDL_SCANCODE_LEFT: return &plat.ways[1];
    case SDL_SCANCODE_D: return &plat.ways[2];
    case SDL_SCANCODE_RIGHT: return &plat.ways[3];
    case SDL_SCANCODE_W: return &plat.ways[4];
    case SDL_SCANCODE_UP: return &plat.ways[5];
    case SDL_SCANCODE_S: return &plat.ways[6];
    case SDL_SCANCODE_DOWN: return &plat.ways[7];
    default: return NULL;
    }
}
static Held *pad_key(uint8_t number) {                        // where the button is: SOUTH is A, or the cross
    switch (number) {
    case SDL_GAMEPAD_BUTTON_LEFT_SHOULDER: return &plat.pad_keys[0];
    case SDL_GAMEPAD_BUTTON_RIGHT_SHOULDER: return &plat.pad_keys[1];
    case SDL_GAMEPAD_BUTTON_SOUTH: return &plat.pad_keys[2];
    case SDL_GAMEPAD_BUTTON_EAST: return &plat.pad_keys[3];
    case SDL_GAMEPAD_BUTTON_START: return &plat.pad_keys[4];
    case SDL_GAMEPAD_BUTTON_WEST: return &plat.pad_keys[5];   // KEY_ATTACK
    case SDL_GAMEPAD_BUTTON_NORTH: return &plat.pad_keys[6];  // KEY_SPECIAL
    default: return NULL;
    }
}
_Static_assert(BUTTON_LEFT == 1 && BUTTON_RIGHT == 2 && KEY_CONNECT == 1 && KEY_REFUSE == 2 && KEY_LENS == 4 && KEY_USE == 8 && KEY_MENU == 16 &&
               KEY_ATTACK == 32 && KEY_SPECIAL == 64, "bit i is entry i");
_Static_assert(SDL_SCANCODE_9 - SDL_SCANCODE_3 == 6 && KEY_THIRD << 6 <= UINT16_MAX, "seven digits in a row");

// A row of them as bits.
static uint32_t show_all(Held *h, int n) {
    uint32_t bits = 0;
    for (int i = 0; i < n; i++) bits |= (uint32_t)show(&h[i]) << i;
    return bits;
}
static void let_go(Held *h, int n) {
    for (int i = 0; i < n; i++) change(&h[i], false);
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

static void sticks(InputFrame *f) {
    for (int i = 0; i < MAX_PADS && !plat.away; i++) {
        if (!plat.pads[i].open) continue;
        int8_t v[4];
        const bool left = pad_stick(SDL_GetGamepadAxis(plat.pads[i].open, SDL_GAMEPAD_AXIS_LEFTX), SDL_GetGamepadAxis(plat.pads[i].open, SDL_GAMEPAD_AXIS_LEFTY), STICK_REST_LEFT, &v[0], &v[1]);
        const bool right = pad_stick(SDL_GetGamepadAxis(plat.pads[i].open, SDL_GAMEPAD_AXIS_RIGHTX), SDL_GetGamepadAxis(plat.pads[i].open, SDL_GAMEPAD_AXIS_RIGHTY), STICK_REST_RIGHT, &v[2], &v[3]);
        if (!(v[0] || v[1] || v[2] || v[3])) continue;
        if (left || right) use_pad(i);                            // a worn stick walks a little, but it does not take the aim from the mouse
        f->move_x = v[0], f->move_y = v[1], f->aim_x = v[2], f->aim_y = v[3];
    }
    const uint32_t ways = show_all(plat.ways, 8);
    const int x = ((ways & 12) != 0) - ((ways & 3) != 0), y = ((ways & 192) != 0) - ((ways & 48) != 0);
    if (!x && !y) return;
    const int far = x && y ? 90 : 127;                        // 90 = 127 / sqrt 2: slantwise is not faster
    f->move_x = (int8_t)(x * far);
    f->move_y = (int8_t)(y * far);
}

static PlatInput poll_window(void) {
    PlatInput in = {0};
    bool pressed = false;
    float press_x = 0, press_y = 0;
    SDL_Event e;
    // Looking for gamepads takes 0.1 s, so the first picture comes before it. Without this there are no pads, and that is all.
    if (plat.polls < 2 && ++plat.polls == 2) SDL_InitSubSystem(SDL_INIT_GAMEPAD);
    events_clear();
    while (SDL_PollEvent(&e)) {
        events_add(&e, plat.density);
        switch (e.type) {
        case SDL_EVENT_QUIT:
        case SDL_EVENT_WINDOW_CLOSE_REQUESTED:
            in.quit = true;
            break;
        case SDL_EVENT_WINDOW_PIXEL_SIZE_CHANGED:
        case SDL_EVENT_WINDOW_DISPLAY_SCALE_CHANGED:
            in.resized |= measure();
            break;
        case SDL_EVENT_WINDOW_FOCUS_LOST:                     // nobody tells this window when they are let go now
            let_go(plat.buttons, 2);
            let_go(plat.keys, 5);
            let_go(plat.digits, 7);
            let_go(plat.ways, 8);
            let_go(plat.pad_keys, 7);
            plat.away = true;
            break;
        case SDL_EVENT_WINDOW_FOCUS_GAINED: plat.away = false; break;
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
            let_go(plat.pad_keys, 7);                         // it may have been unplugged with a button down
            if (plat.pad == i) plat.pad = -1;
            break;
        }
        case SDL_EVENT_GAMEPAD_BUTTON_DOWN:
        case SDL_EVENT_GAMEPAD_BUTTON_UP:
            if (!pad_key(e.gbutton.button)) break;
            if (e.gbutton.down) use_pad(find_pad(e.gbutton.which));
            change(pad_key(e.gbutton.button), e.gbutton.down);
            break;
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
            if (!button(e.button.button)) break;
            if (e.button.down && !pressed) {                  // a click counts where it happened, not where the mouse went next
                pressed = true;
                press_x = plat.x;
                press_y = plat.y;
            }
            change(button(e.button.button), e.button.down);
            break;
        case SDL_EVENT_MOUSE_WHEEL:
            plat.wheel += e.wheel.integer_y;                  // whole steps; SDL adds up the fractions of a trackpad
            break;
        case SDL_EVENT_KEY_DOWN:
        case SDL_EVENT_KEY_UP:
            if (e.key.down && !e.key.repeat) {
                in.save |= e.key.scancode == SDL_SCANCODE_F5;
                in.load |= e.key.scancode == SDL_SCANCODE_F9;
            }
            if (key(e.key.scancode)) {
                if (e.key.down) plat.pad = -1;
                change(key(e.key.scancode), e.key.down);
            }
            break;
        default: break;
        }
    }
    sticks(&in.frame);
    const uint32_t keys = show_all(plat.keys, 5) | show_all(plat.digits, 7) * KEY_THIRD, pad_keys = show_all(plat.pad_keys, 7);
    in.frame.keys = (uint16_t)(keys | pad_keys | (plat.pad >= 0 ? KEY_PAD : 0));
    in.frame.buttons = input_buttons(show_all(plat.buttons, 2), plat.wheel);
    plat.wheel -= input_wheel(&in.frame);
    plat_to_canvas(plat.view, pressed ? press_x : plat.x, pressed ? press_y : plat.y, &in.frame.cursor_x, &in.frame.cursor_y);
    return in;
}

PlatInput plat_poll(void) {
    assert(plat.on);
    if (!plat.null) return poll_window();
    PlatInput in = {.frame = plat.next};
    in.frame.tick = 0;
    plat.next.buttons &= 0xFF;                                // like a real device: what is held stays held, wheel steps come once
    return in;
}

void plat_null_input(const InputFrame *in) { plat.next = *in; }

// ---- time ----
uint64_t plat_now_ns(void) { return SDL_GetTicksNS(); }
void plat_sleep_ns(uint64_t ns) { SDL_DelayNS(ns); }

// ---- the rest of the system ----
enum { PAGE = 4096 };

static SDL_AtomicInt blocks;
int plat_blocks(void) { return SDL_GetAtomicInt(&blocks); }
void *plat_allocate(size_t bytes) {
    void *block = SDL_aligned_alloc(PAGE, bytes);
    if (!block) { plat_fail("out of memory", SDL_GetError()); return NULL; }
    SDL_AddAtomicInt(&blocks, 1);
    return memset(block, 0, bytes);                           // also brings in every page now and not during the game
}
void plat_free(void *block) {
    if (block) SDL_AddAtomicInt(&blocks, -1);
    SDL_aligned_free(block);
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

#ifdef _WIN32
static uint64_t units(FILETIME t) { return (uint64_t)t.dwHighDateTime << 32 | t.dwLowDateTime; }
PlatWork plat_work(void) {
    FILETIME idle, kernel, user, born, died, own_kernel, own_user;
    if (!GetSystemTimes(&idle, &kernel, &user) || !GetProcessTimes(GetCurrentProcess(), &born, &died, &own_kernel, &own_user)) return (PlatWork){0};
    return (PlatWork){.all = units(kernel) + units(user), .idle = units(idle), .own = units(own_kernel) + units(own_user)};       // the time of the kernel contains that of nobody
}
#else
PlatWork plat_work(void) {
    unsigned long long n[8] = {0};                            // user, nice, system, idle, waiting for a disk, and three more, in ticks of the system
    FILE *file = fopen("/proc/stat", "r");
    const int got = file ? fscanf(file, "cpu %llu %llu %llu %llu %llu %llu %llu %llu", &n[0], &n[1], &n[2], &n[3], &n[4], &n[5], &n[6], &n[7]) : 0;
    if (file) fclose(file);
    struct rusage own;
    const long second = sysconf(_SC_CLK_TCK);
    if (got != 8 || second <= 0 || getrusage(RUSAGE_SELF, &own) != 0) return (PlatWork){0};
    PlatWork w = {.own = (uint64_t)(own.ru_utime.tv_sec + own.ru_stime.tv_sec) * 1000000 + (uint64_t)(own.ru_utime.tv_usec + own.ru_stime.tv_usec)};
    for (int i = 0; i < 8; i++) w.all += n[i] * 1000000 / (uint64_t)second;
    w.idle = (n[3] + n[4]) * 1000000 / (uint64_t)second;
    return w;
}
#endif
float plat_work_of_others(PlatWork before) {
    const PlatWork now = plat_work();
    if (now.all <= before.all || now.idle < before.idle || now.own < before.own) return 0;
    const uint64_t all = now.all - before.all, known = now.idle - before.idle + now.own - before.own;
    return known >= all ? 0 : (float)(all - known) / (float)all;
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
