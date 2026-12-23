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

static struct {
    bool        on, null;
    SDL_Window *window;
    int         width, height;                                // in pixels
    float       density;                                      // pixels per unit of SDL's mouse position
    PlatView    view;
    Held        buttons[2], keys[3];
    float       x, y;                                         // the mouse, in pixels
    int         wheel;                                        // steps not reported yet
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
    default: return NULL;
    }
}
_Static_assert(BUTTON_LEFT == 1 && BUTTON_RIGHT == 2 && KEY_CONNECT == 1 && KEY_REFUSE == 2 && KEY_LENS == 4, "bit i is entry i");

static PlatInput poll_window(void) {
    PlatInput in = {0};
    bool pressed = false;
    float press_x = 0, press_y = 0;
    SDL_Event e;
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
            for (int i = 0; i < 2; i++) change(&plat.buttons[i], false);
            for (int i = 0; i < 3; i++) change(&plat.keys[i], false);
            break;
        case SDL_EVENT_MOUSE_MOTION:
            plat.x = e.motion.x * plat.density;
            plat.y = e.motion.y * plat.density;
            break;
        case SDL_EVENT_MOUSE_BUTTON_DOWN:
        case SDL_EVENT_MOUSE_BUTTON_UP:
            plat.x = e.button.x * plat.density;
            plat.y = e.button.y * plat.density;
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
            if (key(e.key.scancode)) change(key(e.key.scancode), e.key.down);
            break;
        default: break;
        }
    }
    uint32_t held = 0;
    for (int i = 0; i < 2; i++) held |= (uint32_t)show(&plat.buttons[i]) << i;
    for (int i = 0; i < 3; i++) in.frame.keys |= (uint16_t)(show(&plat.keys[i]) << i);
    in.frame.buttons = input_buttons(held, plat.wheel);
    plat.wheel -= input_wheel(&in.frame);
    plat_to_canvas(plat.view, pressed ? press_x : plat.x, pressed ? press_y : plat.y, &in.frame.cursor_x, &in.frame.cursor_y);
    return in;
}

PlatInput plat_poll(void) {
    assert(plat.on);
    if (!plat.null) return poll_window();
    PlatInput in = {.frame = plat.next};
    in.frame.tick = 0;
    plat.next.buttons &= 0xFF;                                // like a real device: what is held stays held,
    plat.next.text = 0;                                       // wheel steps and letters come once
    return in;
}

void plat_null_input(const InputFrame *in) { plat.next = *in; }

// ---- time ----
uint64_t plat_now_ns(void) { return SDL_GetTicksNS(); }
void plat_sleep_ns(uint64_t ns) { SDL_DelayNS(ns); }

// ---- the rest of the system ----
enum { PAGE = 4096 };

void *plat_allocate(size_t bytes) {
    void *block = SDL_aligned_alloc(PAGE, bytes);
    if (!block) { plat_fail("out of memory", SDL_GetError()); return NULL; }
    return memset(block, 0, bytes);                           // also brings in every page now and not during the game
}
void plat_free(void *block) { SDL_aligned_free(block); }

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
