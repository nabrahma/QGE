// No test here opens a real window, a real sound device or the user's own save folder.
#ifndef _WIN32
#define _GNU_SOURCE   // symlink, lstat
#endif
#include "platform/platform.h"
#include "base/test.h"
#include "platform/internal.h"
#include <SDL3/SDL.h>
#include <limits.h>
#include <math.h>
#ifndef _WIN32
#include <sys/stat.h>
#include <unistd.h>
#endif

#if defined(__SANITIZE_ADDRESS__)
#define COUNT_MALLOC 1
#elif defined(__has_feature)
#if __has_feature(address_sanitizer)
#define COUNT_MALLOC 1
#endif
#endif
#ifdef COUNT_MALLOC
// AddressSanitizer reports every heap call of the whole program, SDL and miniaudio included.
int __sanitizer_install_malloc_and_free_hooks(void (*on_malloc)(const volatile void *, size_t), void (*on_free)(const volatile void *));
static SDL_AtomicInt mallocs;
static void on_malloc(const volatile void *p, size_t bytes) { (void)p; (void)bytes; SDL_AddAtomicInt(&mallocs, 1); }
static void on_free(const volatile void *p) { (void)p; }
static int malloc_count(void) {
    static bool hooked;
    if (!hooked) hooked = __sanitizer_install_malloc_and_free_hooks(on_malloc, on_free) != 0;
    if (!hooked) printf("  cannot count heap calls\n");
    return hooked ? SDL_GetAtomicInt(&mallocs) : -1;
}
#else
static int malloc_count(void) { return 0; }   // only the sanitizer build can count
#endif

static bool start_sdl(int width, int height) {
    SDL_SetHint(SDL_HINT_VIDEO_DRIVER, "dummy");
    bool ok = plat_init(PLAT_SDL3, "test", width, height, true);
    if (!ok) printf("  %s\n", plat_error());
    return ok;
}

// ---- the canvas ----
static const int SCREENS[][2] = {{1280, 720}, {1280, 800}, {1920, 1080}, {2560, 1440}, {3840, 2160}, {3440, 1440}, {1080, 1920}};
enum { SCREEN_COUNT = sizeof SCREENS / sizeof *SCREENS };

TEST(platform_view_fits_and_centres_the_canvas) {
    uint64_t digest = HASH_START;
    for (int i = 0; i < SCREEN_COUNT; i++) {
        int w = SCREENS[i][0], h = SCREENS[i][1];
        PlatView v = plat_view(w, h);
        float right = CANVAS_W * v.scale + v.x, bottom = CANVAS_H * v.scale + v.y;
        CHECK(v.x > -0.01f && v.y > -0.01f && right < (float)w + 0.01f && bottom < (float)h + 0.01f);   // all of it is visible
        CHECK(fabsf(v.x - ((float)w - right)) < 0.01f && fabsf(v.y - ((float)h - bottom)) < 0.01f);     // the same margin on both sides
        CHECK(v.x < 0.01f || v.y < 0.01f);                                                              // and as big as possible
        int16_t x, y;
        plat_to_canvas(v, (float)w / 2, (float)h / 2, &x, &y);
        CHECK_EQ(x, 960 * 16);
        CHECK_EQ(y, 540 * 16);
        digest = hash_bytes(digest, &v, sizeof v);
    }
    PlatView full = plat_view(1920, 1080), deck = plat_view(1280, 800), wide = plat_view(3440, 1440);
    CHECK(full.scale == 1 && full.x == 0 && full.y == 0);
    CHECK(fabsf(deck.scale - 2.0f / 3) < 1e-6f && deck.x == 0 && fabsf(deck.y - 40) < 1e-3f);
    CHECK(fabsf(wide.scale - 4.0f / 3) < 1e-6f && fabsf(wide.x - 440) < 1e-3f && fabsf(wide.y) < 1e-3f);
    PlatView none = plat_view(0, 0);
    CHECK(none.scale > 0);
    test_digest("platform_view", digest);
}

TEST(platform_canvas_positions_survive_every_resolution) {
    uint64_t digest = HASH_START;
    for (int i = 0; i < SCREEN_COUNT; i++) {
        PlatView v = plat_view(SCREENS[i][0], SCREENS[i][1]);
        uint32_t wrong = 0;
        for (int32_t x = 0; x <= CANVAS_W * 16; x++) {          // every position there is
            int32_t y = x * CANVAS_H / CANVAS_W;
            int16_t got_x, got_y;
            plat_to_canvas(v, (float)x / 16 * v.scale + v.x, (float)y / 16 * v.scale + v.y, &got_x, &got_y);
            wrong += got_x != x || got_y != y;
        }
        CHECK_EQ(wrong, 0);
        for (int px = -50; px < SCREENS[i][0] + 50; px += 7) {
            int16_t c[2];
            plat_to_canvas(v, (float)px, (float)px / 2, &c[0], &c[1]);
            digest = hash_bytes(digest, c, sizeof c);
        }
    }
    int16_t x, y;
    PlatView v = plat_view(1920, 1080);
    plat_to_canvas(v, 1e9f, -1e9f, &x, &y);
    CHECK_EQ(x, INT16_MAX);
    CHECK_EQ(y, INT16_MIN);
    plat_to_canvas(v, NAN, INFINITY, &x, &y);
    CHECK_EQ(x, 0);
    CHECK_EQ(y, INT16_MAX);
    plat_to_canvas(v, -1, 0.04f, &x, &y);
    CHECK_EQ(x, -16);
    CHECK_EQ(y, 1);                                             // rounds to the nearest 1/16
    test_digest("platform_to_canvas", digest);
}

// ---- both backends ----
TEST(platform_null_needs_no_video_system) {
    SDL_SetHint(SDL_HINT_VIDEO_DRIVER, "there is no such driver");
    CHECK(!plat_init(PLAT_SDL3, "test", 640, 360, true));
    CHECK(plat_error()[0] != 0);
    CHECK(plat_init(PLAT_NULL, "test", 640, 360, true));
    CHECK(plat_error()[0] == 0);
    CHECK(plat_window() == NULL);
    int w, h;
    plat_size(&w, &h);
    CHECK(w == 640 && h == 360);

    InputFrame in = {.tick = 5, .cursor_x = 77, .cursor_y = -8, .buttons = input_buttons(BUTTON_LEFT, -4), .keys = KEY_LENS, .move_x = 50, .aim_y = -60};
    plat_null_input(&in);
    PlatInput got = plat_poll();
    CHECK(!got.quit && !got.save && !got.load && !got.resized);
    CHECK_EQ(got.frame.tick, 0);
    CHECK(got.frame.cursor_x == 77 && got.frame.cursor_y == -8 && got.frame.move_x == 50 && got.frame.aim_y == -60);
    CHECK(got.frame.buttons == in.buttons && got.frame.keys == KEY_LENS);
    got = plat_poll();                                          // nothing new: the cursor and what is held stay
    CHECK(got.frame.cursor_x == 77 && got.frame.cursor_y == -8 && got.frame.keys == KEY_LENS);
    CHECK(got.frame.buttons == BUTTON_LEFT && got.frame.move_x == 50 && got.frame.aim_y == -60);
    plat_shutdown();
    plat_shutdown();                                            // harmless
    CHECK(start_sdl(1280, 720));
    CHECK(plat_window() != NULL);
    plat_shutdown();
}

TEST(platform_clock_and_sleep) {
    CHECK(plat_init(PLAT_NULL, "test", 1, 1, true));
    uint64_t before = plat_now_ns(), last = before;
    for (int i = 0; i < 1000; i++) {
        uint64_t now = plat_now_ns();
        CHECK(now >= last);
        last = now;
    }
    plat_sleep_ns(3000000);
    CHECK(plat_now_ns() - before >= 3000000);
    plat_shutdown();
}

static char heard[64];
static void hear(const char *text) { snprintf(heard, sizeof heard, "%s", text); }

TEST(platform_memory_log_and_seed) {                            // all of it before plat_init
    enum { BLOCK = 3 * 1024 * 1024 + 5 };
    uint8_t *block = plat_allocate(BLOCK);
    CHECK(block && (uintptr_t)block % 4096 == 0);
    uint32_t dirty = 0;
    for (size_t i = 0; block && i < BLOCK; i++) dirty += block[i] != 0;
    CHECK_EQ(dirty, 0);
    if (block) memset(block, 0xAB, BLOCK);
    plat_free(block);
    plat_free(NULL);
    CHECK(plat_allocate(SIZE_MAX - 100) == NULL);
    plat_log("a line from plat_log");
    plat_log_into(hear);
    plat_log("a line for somebody else");
    plat_log_into(NULL);
    CHECK(strcmp(heard, "a line for somebody else") == 0);
    uint64_t a = plat_random_seed(), b = plat_random_seed();
    CHECK(a != 0 && b != 0 && a != b);
}

static void push(SDL_Event e) { CHECK(SDL_PushEvent(&e)); }
static void push_mouse(float x, float y) { push((SDL_Event){.motion = {.type = SDL_EVENT_MOUSE_MOTION, .x = x, .y = y}}); }
static void push_button(uint8_t button, bool down, float x, float y) {
    push((SDL_Event){.button = {.type = down ? SDL_EVENT_MOUSE_BUTTON_DOWN : SDL_EVENT_MOUSE_BUTTON_UP, .button = button, .down = down, .x = x, .y = y}});
}
static void push_key(SDL_Scancode code, bool down, bool repeat) {
    push((SDL_Event){.key = {.type = down ? SDL_EVENT_KEY_DOWN : SDL_EVENT_KEY_UP, .scancode = code, .down = down, .repeat = repeat}});
}
static void push_wheel(int steps) {
    push((SDL_Event){.wheel = {.type = SDL_EVENT_MOUSE_WHEEL, .y = (float)steps, .integer_y = steps}});
}

// What a person's mouse and keyboard would send to get from one frame's input to the next.
static void push_frame(const InputFrame *before, const InputFrame *now) {
    int w, h;
    plat_size(&w, &h);
    PlatView v = plat_view(w, h);
    float x = (float)now->cursor_x / 16 * v.scale + v.x, y = (float)now->cursor_y / 16 * v.scale + v.y;
    push_mouse(x / 2, y / 3);                                   // on the way there
    push_mouse(x, y);
    int changed = before->buttons ^ now->buttons;
    if (changed & BUTTON_LEFT) push_button(SDL_BUTTON_LEFT, now->buttons & BUTTON_LEFT, x, y);
    if (changed & BUTTON_RIGHT) push_button(SDL_BUTTON_RIGHT, now->buttons & BUTTON_RIGHT, x, y);
    push_button(SDL_BUTTON_MIDDLE, true, x, y);                 // means nothing
    const SDL_Scancode codes[] = {SDL_SCANCODE_1, SDL_SCANCODE_2, SDL_SCANCODE_SPACE, SDL_SCANCODE_3, SDL_SCANCODE_9};
    const uint16_t keys[] = {KEY_CONNECT, KEY_REFUSE, KEY_LENS, key_of_digit(3), key_of_digit(9)};
    for (int i = 0; i < 5; i++)
        if ((before->keys ^ now->keys) & keys[i]) push_key(codes[i], now->keys & keys[i], false);
    int wheel = input_wheel(now);
    for (; wheel > 0; wheel--) push_wheel(1);
    if (wheel < 0) push_wheel(wheel);
}

// A small rule set: a paper that follows the cursor, and a hash of everything that was ever put in.
typedef struct { uint64_t seen; int32_t x, y; uint32_t angle, stamps; } Desk;
static void desk_init(void *state, uint64_t seed) { *(Desk *)state = (Desk){.seen = seed}; }
static bool desk_step(void *state, const InputFrame *in) {
    Desk *d = state;
    d->seen = hash_bytes(d->seen, in, sizeof *in);
    if (in->buttons & BUTTON_LEFT) { d->x = in->cursor_x; d->y = in->cursor_y; d->angle += (uint32_t)input_wheel(in) * 1024; }
    d->stamps += (in->buttons & BUTTON_RIGHT) && (in->keys & (KEY_CONNECT | KEY_REFUSE));
    return true;
}
static size_t desk_save(void *state, void *dst, size_t cap) {
    if (cap < sizeof(Desk)) return 0;
    memcpy(dst, state, sizeof(Desk));                           // no padding, asserted below
    return sizeof(Desk);
}
_Static_assert(sizeof(Desk) == 24, "Desk");
static bool desk_load(void *state, const void *src, size_t len) {
    if (len != sizeof(Desk)) return false;
    memcpy(state, src, len);
    return true;
}
static uint32_t desk_sections(void *state, SimSection out[SIM_MAX_SECTIONS]) {
    out[0] = (SimSection){"desk", hash_bytes(HASH_START, state, sizeof(Desk))};
    return 1;
}
static const SimRules DESK = {.init = desk_init, .step = desk_step, .save = desk_save, .load = desk_load, .sections = desk_sections};

enum { LOG_TICKS = 2000 };
static void make_log(InputFrame *log) {
    Pcg32 r;
    pcg32_seed(&r, 3, 3);
    InputFrame in = {0};
    for (uint32_t i = 0; i < LOG_TICKS; i++) {
        uint32_t held = in.buttons & 0xFF;
        in.tick = i;
        in.cursor_x = (int16_t)pcg32_below(&r, CANVAS_W * 16);
        in.cursor_y = (int16_t)pcg32_below(&r, CANVAS_H * 16);
        if (pcg32_below(&r, 6) == 0) held ^= BUTTON_LEFT;
        if (pcg32_below(&r, 9) == 0) held ^= BUTTON_RIGHT;
        if (pcg32_below(&r, 5) == 0) in.keys ^= (uint16_t)(1u << pcg32_below(&r, 3));
        in.buttons = input_buttons(held, pcg32_below(&r, 4) == 0 ? (int)pcg32_below(&r, 9) - 4 : 0);
        log[i] = in;
    }
}

TEST(platform_replay_is_equal_under_both_backends) {
    static InputFrame log[LOG_TICKS];
    static uint8_t file[LOG_TICKS * 17 + 1024];
    Desk desk;
    SimRules rules = DESK;
    rules.state = &desk;
    make_log(log);
    ReplayWriter w;
    replay_begin(&w, file, sizeof file);
    rules.init(&desk, 1);
    CHECK(replay_segment(&w, &rules, 1));
    CHECK(plat_init(PLAT_NULL, "test", 1920, 1080, true));
    for (uint32_t i = 0; i < LOG_TICKS; i++) {
        plat_null_input(&log[i]);
        InputFrame in = plat_poll().frame;
        in.tick = i;
        rules.step(&desk, &in);
        CHECK(replay_tick(&w, &rules, &in));
    }
    plat_shutdown();
    uint64_t want = sim_hash(&rules);
    size_t bytes = replay_end(&w, &rules);
    CHECK(bytes > 0);
    CHECK(desk.stamps > 0 && desk.angle != 0);

    // The same input as SDL events, while the window changes its size.
    CHECK(start_sdl(1000, 700));
    rules.init(&desk, 1);
    InputFrame before = {0};
    uint32_t resizes = 0;
    for (uint32_t i = 0; i < LOG_TICKS; i++) {
        if (i % 100 == 50) {
            const int *size = SCREENS[i / 100 % SCREEN_COUNT];
            CHECK(SDL_SetWindowSize(plat_window(), size[0], size[1]));
            PlatInput in = plat_poll();
            int width, height;
            plat_size(&width, &height);
            CHECK(width == size[0] && height == size[1]);
            resizes += in.resized;
        }
        push_frame(&before, &log[i]);
        PlatInput in = plat_poll();
        CHECK(!in.quit && !in.resized);
        in.frame.tick = i;
        CHECK(memcmp(&in.frame, &log[i], sizeof in.frame) == 0);
        rules.step(&desk, &in.frame);
        before = log[i];
    }
    CHECK_EQ(resizes, 20);
    CHECK(sim_hash(&rules) == want);
    plat_shutdown();
    ReplayResult r = replay_verify(file, bytes, &rules);
    CHECK(r.ok);
    CHECK(sim_hash(&rules) == want);
    test_digest("platform_replay", want);
}

// Playing a recording back in a window that somebody is resizing and clicking in.
static uint32_t resizes_seen;
static bool resize_and_step(void *state, const InputFrame *in) {
    if (in->tick % 10 == 0) {
        const int *size = SCREENS[in->tick / 10 % SCREEN_COUNT];
        SDL_SetWindowSize(plat_window(), size[0], size[1]);
        push_button(SDL_BUTTON_LEFT, in->tick % 20 == 0, 10, 10);
    }
    resizes_seen += plat_poll().resized;
    return desk_step(state, in);
}
TEST(platform_resizing_does_not_change_a_replay) {
    static InputFrame log[LOG_TICKS];
    static uint8_t file[LOG_TICKS * 17 + 1024];
    Desk desk;
    SimRules rules = DESK;
    rules.state = &desk;
    make_log(log);
    ReplayWriter w;
    replay_begin(&w, file, sizeof file);
    rules.init(&desk, 2);
    CHECK(replay_segment(&w, &rules, 2));
    for (uint32_t i = 0; i < LOG_TICKS; i++) CHECK(rules.step(&desk, &log[i]) && replay_tick(&w, &rules, &log[i]));
    uint64_t want = sim_hash(&rules);
    size_t bytes = replay_end(&w, &rules);
    CHECK(start_sdl(1280, 720));
    rules.step = resize_and_step;
    resizes_seen = 0;
    ReplayResult r = replay_verify(file, bytes, &rules);
    if (!r.ok) printf("  %s\n", r.message);
    CHECK(r.ok && r.ticks == LOG_TICKS);
    CHECK(sim_hash(&rules) == want);
    CHECK(resizes_seen > LOG_TICKS / 10 - 5);
    plat_shutdown();
}

// ---- input ----
static uint32_t held(void) { return plat_poll().frame.buttons & 0xFF; }

TEST(platform_short_clicks_are_seen) {
    CHECK(start_sdl(1920, 1080));
    push_button(SDL_BUTTON_LEFT, true, 100, 50);                // all within one frame
    push_button(SDL_BUTTON_LEFT, false, 100, 50);
    push_key(SDL_SCANCODE_1, true, false);
    push_key(SDL_SCANCODE_1, false, false);
    push_mouse(400, 300);                                       // and the mouse has moved on
    PlatInput in = plat_poll();
    CHECK_EQ(in.frame.buttons, BUTTON_LEFT);
    CHECK_EQ(in.frame.keys, KEY_CONNECT);
    CHECK(in.frame.cursor_x == 1600 && in.frame.cursor_y == 800);   // the click counts where it happened
    in = plat_poll();
    CHECK(in.frame.buttons == 0 && in.frame.keys == 0);
    CHECK(in.frame.cursor_x == 6400 && in.frame.cursor_y == 4800);
    in = plat_poll();
    CHECK(in.frame.cursor_x == 6400 && in.frame.cursor_y == 4800);  // nothing moved

    push_button(SDL_BUTTON_RIGHT, true, 0, 0);
    CHECK_EQ(held(), BUTTON_RIGHT);
    CHECK_EQ(held(), BUTTON_RIGHT);                             // still held
    push_button(SDL_BUTTON_RIGHT, false, 0, 0);                 // up and down again within a frame: two clicks
    push_button(SDL_BUTTON_RIGHT, true, 0, 0);
    CHECK_EQ(held(), 0);
    CHECK_EQ(held(), BUTTON_RIGHT);
    push_button(SDL_BUTTON_RIGHT, false, 0, 0);
    CHECK_EQ(held(), 0);
    for (int i = 0; i < 21; i++) push_button(SDL_BUTTON_LEFT, i % 2 == 0, 0, 0);   // hammering during a stall ends held down
    uint32_t last = 0;
    for (int i = 0; i < 3; i++) last = held();
    CHECK_EQ(last, BUTTON_LEFT);
    plat_shutdown();
}

TEST(platform_letters_and_arrows_move) {
    CHECK(start_sdl(1920, 1080));
    push_key(SDL_SCANCODE_D, true, false);
    PlatInput in = plat_poll();
    CHECK(in.frame.move_x == 127 && in.frame.move_y == 0 && in.frame.keys == 0);
    push_key(SDL_SCANCODE_UP, true, false);                     // slantwise is not faster
    in = plat_poll();
    CHECK(in.frame.move_x == 90 && in.frame.move_y == -90);
    push_key(SDL_SCANCODE_LEFT, true, false);                   // left and right at once is neither
    in = plat_poll();
    CHECK(in.frame.move_x == 0 && in.frame.move_y == -127);
    push_key(SDL_SCANCODE_D, false, false);
    push_key(SDL_SCANCODE_LEFT, false, false);
    push_key(SDL_SCANCODE_UP, false, false);
    in = plat_poll();
    CHECK(in.frame.move_x == 0 && in.frame.move_y == 0);
    push_key(SDL_SCANCODE_S, true, false);                      // a short tap is one frame long
    push_key(SDL_SCANCODE_S, false, false);
    push_key(SDL_SCANCODE_E, true, false);
    push_key(SDL_SCANCODE_ESCAPE, true, false);
    in = plat_poll();
    CHECK(in.frame.move_x == 0 && in.frame.move_y == 127 && in.frame.keys == (KEY_USE | KEY_MENU));
    in = plat_poll();
    CHECK(in.frame.move_y == 0 && in.frame.keys == (KEY_USE | KEY_MENU));
    push_key(SDL_SCANCODE_W, true, false);
    CHECK_EQ(plat_poll().frame.move_y, -127);
    push((SDL_Event){.window = {.type = SDL_EVENT_WINDOW_FOCUS_LOST}});
    in = plat_poll();
    CHECK(in.frame.move_y == 0 && in.frame.keys == 0);
    plat_shutdown();
}

TEST(platform_keys_can_be_given_away) {
    const PlatBinding dash = {{SDL_SCANCODE_K, SDL_SCANCODE_7}, PAD_NORTH}, hit = {{PRESS_MOUSE + SDL_BUTTON_X1, 0}, PAD_WEST}, special = {{PRESS_MOUSE + SDL_BUTTON_LEFT, 0}, PAD_NORTH};
    CHECK(start_sdl(1920, 1080));
    plat_poll();
    CHECK_EQ(plat_pressed(), 0);
    push_key(SDL_SCANCODE_SPACE, true, false);
    CHECK_EQ(plat_poll().frame.keys, KEY_LENS);
    CHECK_EQ(plat_pressed(), SDL_SCANCODE_SPACE);
    plat_bind(CONTROL_DASH, dash);                              // whoever holds the old key lets go of it
    CHECK_EQ(plat_poll().frame.keys, 0);
    push_key(SDL_SCANCODE_SPACE, false, false);
    push_key(SDL_SCANCODE_SPACE, true, false);                  // means nothing now, but it can be asked for
    push_key(SDL_SCANCODE_8, true, false);
    CHECK_EQ(plat_poll().frame.keys, key_of_digit(8));
    CHECK_EQ(plat_pressed(), SDL_SCANCODE_SPACE);
    push_key(SDL_SCANCODE_8, false, false);
    push_key(SDL_SCANCODE_K, true, false);
    push_key(SDL_SCANCODE_7, true, false);                      // both do it, and it is no seven any more
    CHECK_EQ(plat_poll().frame.keys, KEY_LENS);
    push_key(SDL_SCANCODE_K, false, false);
    CHECK_EQ(plat_poll().frame.keys, KEY_LENS);
    push_key(SDL_SCANCODE_7, false, false);
    CHECK_EQ(plat_poll().frame.keys, 0);
    plat_bind(CONTROL_ATTACK, hit);
    plat_bind(CONTROL_SPECIAL, special);
    push_button(SDL_BUTTON_X1, true, 0, 0);
    PlatInput in = plat_poll();
    CHECK(in.frame.keys == KEY_ATTACK && in.frame.buttons == 0);
    push_button(SDL_BUTTON_X1, false, 0, 0);
    push_button(SDL_BUTTON_LEFT, true, 0, 0);
    in = plat_poll();
    CHECK(in.frame.keys == KEY_SPECIAL && in.frame.buttons == 0);
    push_button(SDL_BUTTON_LEFT, false, 0, 0);
    plat_bind(CONTROL_USE, dash);                               // one key for two things
    push_key(SDL_SCANCODE_K, true, false);
    CHECK_EQ(plat_poll().frame.keys, KEY_LENS | KEY_USE);
    push_key(SDL_SCANCODE_K, false, false);
    for (int c = 0; c < CONTROL_COUNT; c++) plat_bind((PlatControl)c, plat_usual_binding((PlatControl)c));

    plat_bind(CONTROL_DASH, (PlatBinding){{SDL_SCANCODE_RETURN, 0}, PAD_SOUTH});
    push((SDL_Event){.key = {.type = SDL_EVENT_KEY_DOWN, .scancode = SDL_SCANCODE_RETURN, .key = SDLK_RETURN, .mod = SDL_KMOD_LALT, .down = true}});       // full screen, and no dash
    const PlatEvent *events;
    CHECK(plat_poll().frame.keys == 0 && plat_pressed() == 0);
    CHECK(plat_events(&events) == 1 && events[0].key == PKEY_ENTER && events[0].mods == MOD_ALT);
    static const struct { SDL_Keymod system; uint8_t ours; } MODS[] = {{SDL_KMOD_LSHIFT, MOD_SHIFT}, {SDL_KMOD_RSHIFT, MOD_SHIFT}, {SDL_KMOD_LCTRL, MOD_CTRL}, {SDL_KMOD_RALT, MOD_ALT}, {SDL_KMOD_LCTRL | SDL_KMOD_LSHIFT, MOD_CTRL | MOD_SHIFT}, {SDL_KMOD_CAPS, 0}};
    for (size_t i = 0; i < sizeof MODS / sizeof *MODS; i++) {       // windows.h has two of these names, too, for other numbers
        push((SDL_Event){.key = {.type = SDL_EVENT_KEY_DOWN, .scancode = SDL_SCANCODE_P, .key = SDLK_P, .mod = MODS[i].system, .down = true}});
        plat_poll();
        CHECK(plat_events(&events) == 1 && events[0].key == 'p' && events[0].mods == MODS[i].ours);
    }
    push_key(SDL_SCANCODE_P, false, false);
    static const struct { SDL_Keycode key; char keypad; uint16_t on, off; } PAD[] = {               // the number pad: what is on the key, whatever Num Lock makes of it
        {SDLK_KP_0, '0', '0', 0}, {SDLK_KP_1, '1', '1', PKEY_END}, {SDLK_KP_2, '2', '2', PKEY_DOWN}, {SDLK_KP_3, '3', '3', PKEY_PAGE_DOWN}, {SDLK_KP_4, '4', '4', PKEY_LEFT}, {SDLK_KP_5, '5', '5', 0},
        {SDLK_KP_6, '6', '6', PKEY_RIGHT}, {SDLK_KP_7, '7', '7', PKEY_HOME}, {SDLK_KP_8, '8', '8', PKEY_UP}, {SDLK_KP_9, '9', '9', PKEY_PAGE_UP}, {SDLK_KP_PERIOD, '.', '.', PKEY_DELETE},
        {SDLK_KP_PLUS, '+', '+', '+'}, {SDLK_KP_MINUS, '-', '-', '-'}, {SDLK_KP_ENTER, 0, PKEY_ENTER, PKEY_ENTER}, {SDLK_1, 0, '1', '1'}, {SDLK_HOME, 0, PKEY_HOME, PKEY_HOME}};
    for (size_t i = 0; i < 2 * sizeof PAD / sizeof *PAD; i++) {
        const bool lock = i & 1;
        push((SDL_Event){.key = {.type = SDL_EVENT_KEY_DOWN, .scancode = SDL_SCANCODE_KP_1, .key = PAD[i / 2].key, .mod = lock ? SDL_KMOD_NUM : 0, .down = true}});
        plat_poll();
        CHECK(plat_events(&events) == 1 && events[0].keypad == PAD[i / 2].keypad && events[0].key == (lock ? PAD[i / 2].on : PAD[i / 2].off) && !events[0].mods);
    }
    push_key(SDL_SCANCODE_KP_1, false, false);
    push_key(SDL_SCANCODE_RETURN, false, false);
    push_key(SDL_SCANCODE_RETURN, true, false);
    CHECK_EQ(plat_poll().frame.keys, KEY_LENS);
    push_key(SDL_SCANCODE_RETURN, false, false);
    plat_poll();
    plat_bind(CONTROL_DASH, plat_usual_binding(CONTROL_DASH));

    CHECK(plat_can_bind(SDL_SCANCODE_A) && plat_can_bind(SDL_SCANCODE_LSHIFT) && plat_can_bind(PRESS_MOUSE + 5) && plat_can_bind(PAD_UP));
    CHECK(!plat_can_bind(0) && !plat_can_bind(SDL_SCANCODE_F11) && !plat_can_bind(SDL_SCANCODE_LALT) && !plat_can_bind(SDL_SCANCODE_LGUI) && !plat_can_bind(PRESS_END) && !plat_can_bind(UINT16_MAX));
    CHECK(strcmp(plat_press_name(SDL_SCANCODE_SPACE), "Space") == 0 && strcmp(plat_press_name(PRESS_MOUSE + SDL_BUTTON_RIGHT), "Right mouse") == 0 && strcmp(plat_press_name(SDL_SCANCODE_UP), "Up arrow") == 0);
    for (uint32_t code = 1; code < PRESS_END; code++) CHECK(plat_press_name((uint16_t)code)[0]);
    CHECK(!plat_press_name(0)[0] && !plat_press_name(UINT16_MAX)[0]);
    plat_shutdown();
}

TEST(platform_splash_and_full_screen) {
    int w = 0, h = 0;
    static uint8_t rgba[4000 * 600];
    CHECK(start_sdl(800, 600));
    plat_poll();
    CHECK(plat_splash_open(400, 150, &w, &h) && w >= 400 && h >= 150 && (size_t)w * (size_t)h * 4 <= sizeof rgba);
    CHECK(!plat_splash_open(400, 150, &w, &h));                 // one is enough
    plat_splash_show(rgba);
    push((SDL_Event){.window = {.type = SDL_EVENT_WINDOW_CLOSE_REQUESTED, .windowID = 9999}});       // that is not the game
    push((SDL_Event){.window = {.type = SDL_EVENT_WINDOW_FOCUS_LOST, .windowID = 9999}});
    CHECK(!plat_poll().quit && plat_has_focus());
    plat_splash_close();
    plat_splash_close();
    plat_set_icon(rgba, 16);
    plat_place_window(0, 0, false);
    CHECK(!plat_is_fullscreen());
    plat_fullscreen(true);
    plat_poll();
    CHECK(plat_is_fullscreen());
    plat_fullscreen(false);
    plat_poll();
    CHECK(!plat_is_fullscreen());
    plat_to_front();
    CHECK(plat_splash_open(400, 150, &w, &h));                  // and it goes with everything else
    plat_shutdown();
    CHECK(plat_init(PLAT_NULL, "test", 1, 1, true) && !plat_splash_open(400, 150, &w, &h));
    plat_shutdown();
}

TEST(platform_stick_has_a_middle_and_an_end) {
    static const struct { int x, y, out_x, out_y; } WANT[] = {
        {0, 0, 0, 0}, {7800, 0, 0, 0}, {-5000, 5000, 0, 0},                               // at rest
        {32767, 0, 127, 0}, {-32768, 0, -127, 0}, {0, 31500, 0, 127}, {0, -32768, 0, -127},
        {32767, 32767, 90, 90}, {-32768, -32768, -90, -90}, {23170, -23170, 90, -90},     // the corners are not longer
        {19600, 0, 64, 0},                                                                // half of the way between
    };
    for (size_t i = 0; i < sizeof WANT / sizeof *WANT; i++) {
        int8_t x = 1, y = 1;
        CHECK_EQ(pad_stick(WANT[i].x, WANT[i].y, STICK_REST_LEFT, &x, &y), WANT[i].out_x || WANT[i].out_y);
        if (x != WANT[i].out_x || y != WANT[i].out_y) printf("  %d %d gives %d %d\n", WANT[i].x, WANT[i].y, x, y);
        CHECK(x == WANT[i].out_x && y == WANT[i].out_y);
    }
    int8_t a, b;
    CHECK(!pad_stick(8600, 0, STICK_REST_LEFT, &a, &b) && a > 0);  // the right one rests further out, and neither means anything yet
    CHECK(!pad_stick(8600, 0, STICK_REST_RIGHT, &a, &b) && a == 0);
    CHECK(!pad_stick(16000, 0, STICK_REST_RIGHT, &a, &b) && pad_stick(-12000, 12000, STICK_REST_RIGHT, &a, &b));
    for (int x = -32768; x <= 32767; x += 331)                  // never longer than all the way, and never against the push
        for (int y = -32768; y <= 32767; y += 331) {
            pad_stick(x, y, STICK_REST_RIGHT, &a, &b);
            CHECK(a * a + b * b <= 128 * 128 && a * x >= 0 && b * y >= 0);
        }
}

// SDL makes the pad up, and everything behind it is the real way: it is found, opened, read and unplugged.
TEST(platform_gamepad) {
    SDL_SetHint(SDL_HINT_JOYSTICK_ALLOW_BACKGROUND_EVENTS, "1");   // the window of a test is hidden
    CHECK(start_sdl(1920, 1080));
    plat_poll();                                                // gamepads are looked for after the first picture
    CHECK(!SDL_WasInit(SDL_INIT_GAMEPAD));
    plat_poll();
    CHECK(SDL_WasInit(SDL_INIT_GAMEPAD));
    SDL_VirtualJoystickDesc desc;
    SDL_INIT_INTERFACE(&desc);
    desc.type = SDL_JOYSTICK_TYPE_GAMEPAD;
    desc.naxes = SDL_GAMEPAD_AXIS_COUNT;
    desc.nbuttons = SDL_GAMEPAD_BUTTON_COUNT;
    desc.name = "test pad";
    const SDL_JoystickID id = SDL_AttachVirtualJoystick(&desc);
    CHECK(id != 0);
    PlatInput in = plat_poll();
    CHECK(in.frame.keys == 0 && in.frame.move_x == 0);          // plugged in is not used
    SDL_Joystick *pad = SDL_OpenJoystick(id);
    CHECK(pad != NULL);
    if (!pad) { plat_shutdown(); return; }

    static const struct { SDL_GamepadButton button; uint16_t bit; } BUTTONS[] = {
        {SDL_GAMEPAD_BUTTON_WEST, KEY_ATTACK}, {SDL_GAMEPAD_BUTTON_NORTH, KEY_SPECIAL}, {SDL_GAMEPAD_BUTTON_SOUTH, KEY_LENS}, {SDL_GAMEPAD_BUTTON_EAST, KEY_USE},
        {SDL_GAMEPAD_BUTTON_LEFT_SHOULDER, KEY_CONNECT}, {SDL_GAMEPAD_BUTTON_RIGHT_SHOULDER, KEY_REFUSE}, {SDL_GAMEPAD_BUTTON_START, KEY_MENU},
    };
    for (size_t i = 0; i < sizeof BUTTONS / sizeof *BUTTONS; i++) {
        SDL_SetJoystickVirtualButton(pad, BUTTONS[i].button, true);
        CHECK_EQ(plat_poll().frame.keys, BUTTONS[i].bit | KEY_PAD);
        SDL_SetJoystickVirtualButton(pad, BUTTONS[i].button, false);
        CHECK_EQ(plat_poll().frame.keys, KEY_PAD);
    }
    push_mouse(500, 500);
    CHECK_EQ(plat_poll().frame.keys, 0);                        // the mouse has it back
    SDL_SetJoystickVirtualAxis(pad, SDL_GAMEPAD_AXIS_LEFTX, 7800);
    in = plat_poll();
    CHECK(in.frame.move_x == 0 && in.frame.keys == 0);          // a stick at rest
    SDL_SetJoystickVirtualAxis(pad, SDL_GAMEPAD_AXIS_LEFTX, 12000);
    in = plat_poll();
    CHECK(in.frame.move_x > 0 && in.frame.keys == 0);           // walks, and the mouse still aims
    SDL_SetJoystickVirtualAxis(pad, SDL_GAMEPAD_AXIS_LEFTX, 32767);
    SDL_SetJoystickVirtualAxis(pad, SDL_GAMEPAD_AXIS_RIGHTY, -32768);
    in = plat_poll();
    CHECK(in.frame.move_x == 127 && in.frame.move_y == 0 && in.frame.aim_x == 0 && in.frame.aim_y == -127 && in.frame.keys == KEY_PAD);
    SDL_SetJoystickVirtualAxis(pad, SDL_GAMEPAD_AXIS_LEFTX, 2000);
    SDL_SetJoystickVirtualAxis(pad, SDL_GAMEPAD_AXIS_RIGHTY, 0);
    push_mouse(503, 502);                                       // the table shook
    in = plat_poll();
    CHECK(in.frame.move_x == 0 && in.frame.aim_y == 0 && in.frame.keys == KEY_PAD);

    SDL_SetJoystickVirtualAxis(pad, SDL_GAMEPAD_AXIS_LEFTX, 32767);
    push((SDL_Event){.window = {.type = SDL_EVENT_WINDOW_FOCUS_LOST}});
    CHECK_EQ(plat_poll().frame.move_x, 0);
    push((SDL_Event){.window = {.type = SDL_EVENT_WINDOW_FOCUS_GAINED}});
    CHECK_EQ(plat_poll().frame.move_x, 127);                    // still pushed, and nobody has to let go first
    SDL_SetJoystickVirtualButton(pad, SDL_GAMEPAD_BUTTON_WEST, true);
    CHECK_EQ(plat_poll().frame.keys, KEY_ATTACK | KEY_PAD);
    SDL_CloseJoystick(pad);
    SDL_DetachVirtualJoystick(id);                              // unplugged with a button down and a stick pushed
    in = plat_poll();
    CHECK(in.frame.keys == 0 && in.frame.move_x == 0 && in.pad_gone);
    CHECK(!plat_poll().pad_gone);
    const SDL_JoystickID other = SDL_AttachVirtualJoystick(&desc);
    plat_poll();
    SDL_DetachVirtualJoystick(other);                           // nobody had used this one
    CHECK(!plat_poll().pad_gone);
    plat_shutdown();
    SDL_ResetHint(SDL_HINT_JOYSTICK_ALLOW_BACKGROUND_EVENTS);
}

// A program that crashes says where, after what its log has not written yet, and ends as it would have without us.
#ifndef _WIN32
#include <signal.h>
#include <sys/wait.h>
#include <unistd.h>
static __attribute__((noinline)) int deeper(volatile int n) { volatile char much[4096]; much[0] = (char)n; return n ? deeper(n + 1) + much[0] : 0; }
static int SDLCALL fall(void *unused) { (void)unused; return (int)raise(SIGSEGV); }      // the file thread, or that of the sound
TEST(platform_says_where_it_crashed) {
    static const char LOG[] = "it was here\nand then here\n";
    static size_t gone = 12, bytes = sizeof LOG - 1;
    static const struct { int how, signal; const char *says; } CASES[] = {{0, SIGSEGV, "memory that is not there"}, {1, SIGABRT, "it stopped itself"}, {2, SIGSEGV, "no more stack"}, {4, SIGSEGV, "memory that is not there"}, {3, SIGTERM, NULL}};
    const char *path = QGE_BUILD "/crash_test.txt";
    char text[8192], build[64];
    snprintf(build, sizeof build, "build %s\n    ", plat_build_id());
    for (size_t i = 0; i < sizeof CASES / sizeof *CASES; i++) {
        CHECK(plat_write_file(path, LOG, gone));
        const pid_t child = fork();
        if (child == 0) {
            alarm(20);
            plat_watch_crashes(path, LOG, &gone, &bytes);
            if (CASES[i].how == 0) raise(SIGSEGV);
            if (CASES[i].how == 1) abort();
            if (CASES[i].how == 2) deeper(1);
            if (CASES[i].how == 3) raise(SIGTERM);
            if (CASES[i].how == 4) SDL_WaitThread(SDL_CreateThread(fall, "falls", NULL), NULL);
            _exit(0);
        }
        int status = 0;
        CHECK(child > 0 && waitpid(child, &status, 0) == child && WIFSIGNALED(status) && WTERMSIG(status) == CASES[i].signal);
        const int64_t n = plat_read_file(path, text, sizeof text - 1);
        text[n > 0 ? n : 0] = 0;
        if (!CASES[i].says) { CHECK(strcmp(text, "it was here\n") == 0); continue; }        // somebody else ended it
        CHECK(strncmp(text, LOG, bytes) == 0 && strstr(text, CASES[i].says) && strstr(text, build) && strstr(text, " qge+0x") && text[strlen(text) - 1] == '\n');
        const char *first = strstr(text, "crashed: ");
        CHECK(first && !strstr(first + 1, "crashed: "));                                     // once
    }
    remove(path);
}
// The file thread may be in the middle of writing the same log. What it puts in its place a moment later must not take away what ended the program.
TEST(platform_a_crash_stays_in_the_log) {
    enum { TIMES = 60, BYTES = 40000 };
    static char log[BYTES], text[2 * BYTES];
    static size_t gone = BYTES, bytes = BYTES;
    const char *path = QGE_BUILD "/crash_race.txt";
    int lost = 0;
    memset(log, 'x', sizeof log), log[BYTES - 1] = '\n';
    for (int i = 0; i < TIMES; i++) {
        const pid_t child = fork();
        if (child == 0) {
            alarm(20);
            if (!plat_init(PLAT_NULL, "test", 1280, 720, true)) _exit(1);
            plat_watch_crashes(path, log, &gone, &bytes);
            plat_file_write(path, log, BYTES);
            plat_sleep_ns((uint64_t)i * 20000);            // every moment of it
            raise(SIGSEGV);
        }
        int status = 0;
        CHECK(child > 0 && waitpid(child, &status, 0) == child && WIFSIGNALED(status) && WTERMSIG(status) == SIGSEGV);
        const int64_t n = plat_read_file(path, text, sizeof text - 1);
        text[n > 0 ? n : 0] = 0;
        lost += !strstr(text, "crashed: ");
        remove(path);
        remove(QGE_BUILD "/crash_race.txt.tmp");
    }
    if (lost) printf("  %d of %d are lost\n", lost, TIMES);
    CHECK_EQ(lost, 0);
}
#endif

TEST(platform_shows_any_folder) {
    char out[64], tiny[14];
    CHECK(folder_url("/home/Zo\xC3\xAB/100% #9/", out, sizeof out) && strcmp(out, "file:///home/Zo\xC3\xAB/100%25 %239/") == 0);
    CHECK(folder_url("C:/Games/", out, sizeof out) && strcmp(out, "file:///C:/Games/") == 0);
    CHECK(!folder_url("/home/somebody", tiny, sizeof tiny));
}

TEST(platform_window_fits_the_screen) {
    SDL_Rect room;
    int w, h;
    CHECK(start_sdl(3200, 1800));
    CHECK(SDL_GetDisplayUsableBounds(SDL_GetPrimaryDisplay(), &room) && room.w < 3200);
    plat_fit_window();
    SDL_GetWindowSize(plat_window(), &w, &h);
    CHECK(w <= room.w && h <= room.h && w > room.w / 2 && fabsf((float)w / (float)h - 16.0f / 9) < 0.02f);
    plat_shutdown();
    CHECK(start_sdl(640, 360));                            // and one that fits stays as it is
    plat_fit_window();
    SDL_GetWindowSize(plat_window(), &w, &h);
    CHECK(w == 640 && h == 360);
    plat_shutdown();
}

TEST(platform_breaks_the_lines_of_a_box) {
    char out[2048], tiny[8], path[200];
    box_lines("short\n\nand short", out, sizeof out);
    CHECK(strcmp(out, "short\n\nand short") == 0);
    static const char LONG[] = "The game cannot start on this computer: no graphics card with a driver for Vulkan was found.\n\nInstall the driver for Vulkan, then start the game again. F\xC3\xBC" "r cards of AMD and Intel it is called mesa-vulkan-drivers.";
    box_lines(LONG, out, sizeof out);
    CHECK_EQ(strlen(out), sizeof LONG - 1);                // nothing is lost: spaces have become ends of lines
    int letters = 0, most = 0;
    for (size_t i = 0; out[i]; i++) {
        CHECK(out[i] == LONG[i] || (out[i] == '\n' && LONG[i] == ' '));
        letters = out[i] == '\n' ? 0 : letters + (((uint8_t)out[i] & 0xC0) != 0x80);
        if (letters > most) most = letters;
    }
    CHECK(most <= BOX_LETTERS && most > BOX_LETTERS - 15);
    memset(path, 'x', sizeof path), path[sizeof path - 1] = 0;
    box_lines(path, out, sizeof out);
    CHECK(strcmp(out, path) == 0);
    box_lines(LONG, tiny, sizeof tiny);
    CHECK(strcmp(tiny, "The gam") == 0);
}

TEST(platform_losing_focus_lets_go) {
    CHECK(start_sdl(1920, 1080));
    push_button(SDL_BUTTON_LEFT, true, 5, 5);
    push_key(SDL_SCANCODE_SPACE, true, false);
    PlatInput in = plat_poll();
    CHECK(in.frame.buttons == BUTTON_LEFT && in.frame.keys == KEY_LENS);
    push((SDL_Event){.window = {.type = SDL_EVENT_WINDOW_FOCUS_LOST}});
    in = plat_poll();
    CHECK(in.frame.buttons == 0 && in.frame.keys == 0);
    push_button(SDL_BUTTON_LEFT, false, 5, 5);                  // the late release changes nothing
    in = plat_poll();
    CHECK(in.frame.buttons == 0 && in.frame.keys == 0);
    push_button(SDL_BUTTON_LEFT, true, 5, 5);                   // and the next click works
    CHECK_EQ(held(), BUTTON_LEFT);
    plat_shutdown();
}

TEST(platform_wheel_keys_and_window_events) {
    CHECK(start_sdl(1280, 720));
    push_wheel(3);
    push_wheel(-1);
    push((SDL_Event){.wheel = {.type = SDL_EVENT_MOUSE_WHEEL, .y = 0.4f}});   // SDL has no whole step to report yet
    PlatInput in = plat_poll();
    CHECK_EQ(input_wheel(&in.frame), 2);
    in = plat_poll();
    CHECK_EQ(input_wheel(&in.frame), 0);
    push_wheel(200);                                            // more than one frame can hold
    in = plat_poll();
    CHECK_EQ(input_wheel(&in.frame), 127);
    in = plat_poll();
    CHECK_EQ(input_wheel(&in.frame), 73);

    push_key(SDL_SCANCODE_F5, true, false);
    in = plat_poll();
    CHECK(in.save && !in.load);
    push_key(SDL_SCANCODE_F5, true, true);                      // held down, the system repeats it
    in = plat_poll();
    CHECK(!in.save);
    push_key(SDL_SCANCODE_F5, false, false);
    push_key(SDL_SCANCODE_F9, true, false);
    in = plat_poll();
    CHECK(!in.save && in.load && !in.quit);

    push((SDL_Event){.quit = {.type = SDL_EVENT_QUIT}});
    CHECK(plat_poll().quit);
    CHECK(!plat_poll().quit);
    push((SDL_Event){.window = {.type = SDL_EVENT_WINDOW_CLOSE_REQUESTED}});
    CHECK(plat_poll().quit);
    CHECK(SDL_SetWindowSize(plat_window(), 1920, 1080));
    CHECK(plat_poll().resized);
    CHECK(!plat_poll().resized);
    plat_shutdown();
}

// ---- files ----
// Next to the test program, with a space and letters outside ASCII.
static const char *test_folder(void) {                        // ./check runs several of these programs at once
    static char folder[900];
    snprintf(folder, sizeof folder, "%splatform test \xC3\xA9\xE6\x97\xA5 %lld/", plat_exe_folder(), test_option("shard", 0));
    return folder;
}
static const char *in_folder(const char *name) {
    static char paths[4][1024];
    static int next;
    char *path = paths[next++ % 4];
    snprintf(path, sizeof paths[0], "%s%.100s", test_folder(), name);
    return path;
}
static bool start_files(void) {
    bool ok = plat_init(PLAT_NULL, "test", 1, 1, true);
    SDL_CreateDirectory(test_folder());
    static char left[16384];                                    // what a run that was stopped, or a test that failed, left here
    if (plat_list_files(test_folder(), "", left, sizeof left) > 0) {
        for (char *at = left, *end; (end = strchr(at, '\n')) != NULL; at = end + 1) { *end = 0; SDL_RemovePath(in_folder(at)); }
    }
    return ok;
}

// The new file takes the place of the old one, and is still the file that somebody has set up: for reading only, for running, or as a link to one that two games share.
TEST(platform_files_stay_what_they_are) {
#ifndef _WIN32
    CHECK(start_files());
    char path[256], link[256], far[256], buffer[64], list[256];
    struct stat s;
    snprintf(path, sizeof path, "%s", in_folder("one"));
    CHECK(plat_write_file(path, "first", 5) && chmod(path, 0444) == 0);
    CHECK(!plat_write_file(path, "second", 6) && strstr(plat_error(), "one"));                 // Windows refuses this too
    CHECK_EQ(plat_read_file(path, buffer, sizeof buffer), 5);
    CHECK(chmod(path, 0755) == 0 && plat_write_file(path, "second", 6));
    CHECK(stat(path, &s) == 0 && (s.st_mode & 0777) == 0755 && s.st_size == 6);

    snprintf(link, sizeof link, "%s", in_folder("two")), snprintf(far, sizeof far, "%s", in_folder("three"));
    CHECK(symlink("one", link) == 0 && symlink("two", far) == 0);
    CHECK(plat_write_file(far, "third", 5));                    // through both links
    CHECK(lstat(link, &s) == 0 && S_ISLNK(s.st_mode) && lstat(far, &s) == 0 && S_ISLNK(s.st_mode));
    CHECK(plat_read_file(path, buffer, sizeof buffer) == 5 && memcmp(buffer, "third", 5) == 0);
    CHECK(unlink(path) == 0 && plat_write_file(link, "fourth", 6) && plat_file_size(far) == 6);                       // a link to nothing: then the file is here
    CHECK(plat_list_files(test_folder(), "", list, sizeof list) == 10 && strcmp(list, "three\ntwo\n") == 0);         // and no temporary file stays behind
    unlink(link), unlink(far);
    SDL_RemovePath(test_folder());
    plat_shutdown();
#endif
}

TEST(platform_files_are_read_and_replaced) {
    CHECK(start_files());
    CHECK(plat_exe_folder()[strlen(plat_exe_folder()) - 1] == '/' && !strchr(plat_exe_folder(), '\\'));
    CHECK(strcmp(plat_save_folder(), plat_exe_folder()) == 0);
    char name[64], buffer[64];
    snprintf(name, sizeof name, "%s", "a b \xC3\xBC\xE8\xAA\x9E.sav");
    const char *path = in_folder(name);
    CHECK(plat_write_file(path, "first version", 13));
    CHECK(plat_write_file(path, "second", 6));                  // over a file that exists, and shorter
    CHECK_EQ(plat_file_size(path), 6);
    CHECK_EQ(plat_read_file(path, buffer, sizeof buffer), 6);
    CHECK(memcmp(buffer, "second", 6) == 0);
    CHECK_EQ(plat_read_file(path, buffer, 6), 6);               // fits exactly
    buffer[5] = '#';
    CHECK_EQ(plat_read_file(path, buffer, 5), -1);              // half a file is an error
    CHECK_EQ(buffer[5], '#');
    CHECK(plat_error()[0] != 0);
    CHECK_EQ(plat_file_size(in_folder("missing")), -1);
    CHECK_EQ(plat_read_file(in_folder("missing"), buffer, sizeof buffer), -1);
    CHECK_EQ(plat_read_file(test_folder(), buffer, sizeof buffer), -1);
    CHECK(!plat_write_file(in_folder("no such folder/x"), "x", 1));

    // Whoever is reading the old file never sees half of the new one. Windows refuses to replace a file that is
    // open like this, and then nothing may have changed.
    SDL_IOStream *reader = SDL_IOFromFile(path, "rb");
    CHECK(reader != NULL);
    bool replaced = plat_write_file(path, "third", 5);
    memset(buffer, 0, sizeof buffer);
    CHECK_EQ(SDL_ReadIO(reader, buffer, sizeof buffer), 6);
    CHECK(memcmp(buffer, "second", 6) == 0);
    SDL_CloseIO(reader);
    CHECK_EQ(plat_read_file(path, buffer, sizeof buffer), replaced ? 5 : 6);
    CHECK(memcmp(buffer, replaced ? "third" : "second", 5) == 0);

    CHECK(plat_write_file(path, "", 0));
    CHECK_EQ(plat_file_size(path), 0);
    CHECK_EQ(plat_read_file(path, buffer, 0), 0);
    CHECK_EQ(SDL_RemovePath(path), true);

    // A write that cannot finish leaves what was there: a folder in the way is one that no system replaces.
    const char *blocked = in_folder("blocked");
    CHECK(SDL_CreateDirectory(blocked) && plat_write_file(in_folder("blocked/x"), "x", 1));
    CHECK(!plat_write_file(blocked, "y", 1));
    CHECK_EQ(plat_file_size(in_folder("blocked/x")), 1);
    char list[256];
    CHECK_EQ(plat_list_files(test_folder(), "", list, sizeof list), 0);   // and no temporary file stays behind
    SDL_RemovePath(in_folder("blocked/x"));
    SDL_RemovePath(blocked);
    SDL_RemovePath(test_folder());
    plat_shutdown();
}

TEST(platform_lock_is_held_by_one) {                            // two handles in one program are as strange to each other as two programs
    CHECK(start_files());
    const char *path = in_folder("one.lock");
    char holder[64], text[64] = "", small[6];
    CHECK(plat_write_file(path, "what somebody left who held it long ago and crashed", 51));
    void *lock = plat_lock(path, "test", 0, holder, sizeof holder);
    CHECK(lock && !holder[0]);
    const uint64_t start = plat_now_ns();
    CHECK(!plat_lock(path, "other", 60, holder, sizeof holder));
    CHECK(plat_now_ns() - start >= 60000000);
    CHECK(strncmp(holder, "test, process ", 14) == 0 && plat_read_file(path, text, sizeof text) == (int64_t)strlen(holder) && strcmp(text, holder) == 0);
    CHECK(!plat_lock(path, "other", 0, small, sizeof small) && small[0] && strlen(small) < sizeof small);
    plat_unlock(lock);
    lock = plat_lock(path, "other", 0, holder, sizeof holder);
    CHECK(lock && !holder[0]);
    plat_unlock(lock);
    plat_unlock(NULL);
    CHECK(!plat_lock(in_folder("no such folder/x"), "test", 1000, holder, sizeof holder) && !holder[0]);
    SDL_RemovePath(path);
    SDL_RemovePath(test_folder());
    plat_shutdown();
}

static FileResult wait_for(int32_t request) {
    FileResult r = {FILE_PENDING, 0, 0};
    for (uint64_t start = plat_now_ns(); r.state == FILE_PENDING && plat_now_ns() - start < 20000000000ull; plat_sleep_ns(100000)) r = plat_file_poll(request);
    return r;
}

TEST(platform_work_of_others) {
    const PlatWork before = plat_work();
    const uint64_t start = plat_now_ns();
    volatile uint32_t n = 0;
    while (plat_now_ns() - start < 100000000) n = n + 1;       // a tenth of a second of our own work
    const PlatWork after = plat_work();
    CHECK(after.all > before.all && after.idle >= before.idle && after.own - before.own <= after.all);       // both systems that we have say it
    const float others = plat_work_of_others(before);
    CHECK(others >= 0 && others <= 1);
    CHECK(plat_work_of_others((PlatWork){.all = UINT64_MAX}) == 0);
    CHECK(plat_work_of_others((PlatWork){0}) > 0);              // since the computer was started somebody else has worked, too
}

TEST(platform_lists_files) {
    CHECK(start_files());
    const char *names[] = {"main.lua", "a b.lua", "\xC3\xA9t\xC3\xA9.lua", "B.lua", "docs.lua", "docs.lua.bak", "doc.lua", "lua", ".lua", ".x.lua"};
    const char want[] = "B.lua\na b.lua\ndoc.lua\ndocs.lua\nmain.lua\n\xC3\xA9t\xC3\xA9.lua\n";
    enum { WANT = sizeof want - 1 };
    char list[256];
    CHECK_EQ(plat_list_files(test_folder(), ".lua", list, sizeof list), 0);
    CHECK_EQ(list[0], 0);
    for (size_t i = 0; i < sizeof names / sizeof *names; i++) CHECK(plat_write_file(in_folder(names[i]), "x", 1));
    CHECK(SDL_CreateDirectory(in_folder("folder.lua")));        // not a file
    CHECK_EQ(plat_list_files(test_folder(), ".lua", list, sizeof list), WANT);
    CHECK(strcmp(list, want) == 0);
    CHECK(plat_list_files(test_folder(), "", list, sizeof list) > WANT && strstr(list, "docs.lua\ndocs.lua.bak\nlua\nmain.lua") && !strstr(list, ".x"));   // shorter first
    char folder[1000];                                          // the same without the '/' at the end
    snprintf(folder, sizeof folder, "%s", test_folder());
    folder[strlen(folder) - 1] = 0;
    memset(list, '#', sizeof list);
    CHECK_EQ(plat_list_files(folder, ".lua", list, WANT + 1), WANT);   // fits exactly
    CHECK(strcmp(list, want) == 0);
    CHECK_EQ(list[WANT + 1], '#');
    for (size_t cap = 0; cap <= WANT; cap++) {
        memset(list, '#', sizeof list);
        CHECK_EQ(plat_list_files(test_folder(), ".lua", list, cap), -1);
        CHECK_EQ(list[cap], '#');
    }
    CHECK_EQ(plat_list_files(in_folder("missing"), ".lua", list, sizeof list), -1);

    memset(list, '#', sizeof list);
    FileResult r = wait_for(plat_file_list(test_folder(), ".lua", list, sizeof list));
    CHECK(r.state == FILE_DONE && r.bytes == WANT && strcmp(list, want) == 0);
    r = wait_for(plat_file_list(test_folder(), ".lua", list, WANT));
    CHECK(r.state == FILE_FAILED && r.bytes == -1);
    r = wait_for(plat_file_list(in_folder("missing"), ".lua", list, sizeof list));
    CHECK(r.state == FILE_FAILED);
    CHECK_EQ(plat_file_list(test_folder(), "a suffix that is much longer than any real one", list, sizeof list), -1);

    for (size_t i = 0; i < sizeof names / sizeof *names; i++) SDL_RemovePath(in_folder(names[i]));
    SDL_RemovePath(in_folder("folder.lua"));

    // More names than one call of the system returns, made in an order that is not the sorted one.
    static char many[16384];
    for (int i = 0; i < 300; i++) {
        char name[64];
        snprintf(name, sizeof name, "a file with a rather long name %03d", i * 7 % 300);
        SDL_IOStream *file = SDL_IOFromFile(in_folder(name), "wb");   // plat_write_file waits for the disk each time
        CHECK(file && SDL_CloseIO(file));
    }
    CHECK_EQ(plat_list_files(test_folder(), "", many, sizeof many), 300 * 35);
    int sorted = 0;
    for (int i = 0; i < 300; i++) sorted += atoi(many + i * 35 + 31) == i;
    CHECK_EQ(sorted, 300);
    for (int i = 0; i < 300; i++) { many[i * 35 + 34] = 0; SDL_RemovePath(in_folder(many + i * 35)); }
    CHECK(SDL_RemovePath(test_folder()));
    plat_shutdown();
}

TEST(platform_file_thread_finishes_what_was_asked) {         // after that the memory may go away, and every request is free again
    CHECK(start_files());
    static uint8_t in[FILE_REQUESTS][40000];
    static uint8_t out[40000];
    int32_t request[FILE_REQUESTS];
    memset(out, 7, sizeof out);
    CHECK(plat_write_file(in_folder("large"), out, sizeof out));
    for (int round = 0; round < 3; round++) {
        memset(in, 0, sizeof in);
        for (int i = 0; i < FILE_REQUESTS; i++) CHECK((request[i] = plat_file_read(in_folder("large"), in[i], sizeof in[i])) >= 0);
        plat_file_finish();
        for (int i = 0; i < FILE_REQUESTS; i++) {
            CHECK(memcmp(in[i], out, sizeof out) == 0);
            CHECK_EQ(plat_file_poll(request[i]).state, FILE_FREE);           // nobody hears of them any more
        }
    }
    plat_file_finish();                                         // nothing to do
    CHECK(SDL_RemovePath(in_folder("large")));                  // platform_lists_files counts what is in this folder
    plat_shutdown();
}

TEST(platform_file_thread_does_what_was_asked) {
    CHECK(start_files());
    static uint8_t out[FILE_REQUESTS][100], in[FILE_REQUESTS][100];
    int32_t request[FILE_REQUESTS];
    int before = 0;
    for (int round = 0; round < 3; round++) {
        if (round == 1) before = malloc_count();
        for (int i = 0; i < FILE_REQUESTS; i += 2) {            // a write, then a read of the same file: they go in order
            char name[32];
            snprintf(name, sizeof name, "file %d", i % 8);
            memset(out[i], i + round * 64, sizeof out[i]);
            request[i] = plat_file_write(in_folder(name), out[i], (size_t)(i + 1));
            request[i + 1] = plat_file_read(in_folder(name), in[i], sizeof in[i]);
            CHECK(request[i] >= 0 && request[i + 1] >= 0);
        }
        CHECK_EQ(plat_file_stat(in_folder("file 0")), -1);      // the queue is full until a result was fetched
        for (int i = 0; i < FILE_REQUESTS; i++) {
            FileResult r = wait_for(request[i]);
            CHECK_EQ(r.state, FILE_DONE);
            CHECK_EQ(r.bytes, i / 2 * 2 + 1);
            CHECK_EQ(plat_file_poll(request[i]).state, FILE_FREE);   // reported once
        }
        for (int i = 0; i < FILE_REQUESTS; i += 2) CHECK(memcmp(in[i], out[i], (size_t)(i + 1)) == 0);
    }
    CHECK_EQ(malloc_count(), before);                           // reading and writing allocate nothing

    int32_t old = request[0], stat = plat_file_stat(in_folder("file 0"));
    CHECK(stat != old && plat_file_poll(old).state == FILE_FREE);    // an old number never means a new request
    FileResult r = wait_for(stat);
    CHECK_EQ(r.state, FILE_DONE);
    CHECK_EQ(r.bytes, 57);
    SDL_PathInfo info;
    CHECK(SDL_GetPathInfo(in_folder("file 0"), &info));
    CHECK_EQ(r.mtime_ns, info.modify_time);
    r = wait_for(plat_file_stat(in_folder("missing")));
    CHECK(r.state == FILE_FAILED && r.bytes == -1);
    r = wait_for(plat_file_read(in_folder("file 0"), in[0], 5));
    CHECK(r.state == FILE_FAILED);
    CHECK_EQ(plat_file_poll(-1).state, FILE_FREE);
    CHECK_EQ(plat_file_poll(INT32_MAX).state, FILE_FREE);
    static char long_name[2000];
    memset(long_name, 'x', sizeof long_name - 1);
    CHECK_EQ(plat_file_stat(long_name), -1);

    // Closing the game right after pressing F5 must not lose the save.
    static uint8_t big[4 << 20];
    for (size_t i = 0; i < sizeof big; i++) big[i] = (uint8_t)(i * 31 >> 7);
    CHECK(plat_file_write(in_folder("big"), big, sizeof big) >= 0);
    CHECK(plat_file_write(in_folder("last"), "saved", 5) >= 0);
    plat_shutdown();
    CHECK_EQ(plat_file_stat("x"), -1);                          // nobody there to do it
    char last[8];
    CHECK_EQ(plat_read_file(in_folder("last"), last, sizeof last), 5);
    CHECK_EQ(plat_file_size(in_folder("big")), sizeof big);
    const char *names[] = {"file 0", "file 2", "file 4", "file 6", "big", "last"};
    for (int i = 0; i < 6; i++) CHECK(SDL_RemovePath(in_folder(names[i])));
    CHECK(SDL_RemovePath(test_folder()));
}

#ifdef __linux__
// Windows has no way to redirect the folder, so there it is only tried under the null backend.
TEST(platform_save_folder_is_created) {
    char want[1200];
    char *old = SDL_getenv("XDG_DATA_HOME") ? SDL_strdup(SDL_getenv("XDG_DATA_HOME")) : NULL;
    SDL_SetEnvironmentVariable(SDL_GetEnvironment(), "XDG_DATA_HOME", test_folder(), true);
    CHECK(start_sdl(100, 100));
    snprintf(want, sizeof want, "%sQuietide Games/QGE/", test_folder());
    CHECK(strcmp(plat_save_folder(), want) == 0);
    CHECK(plat_write_file(in_folder("Quietide Games/QGE/x"), "x", 1));
    CHECK(SDL_RemovePath(in_folder("Quietide Games/QGE/x")) && SDL_RemovePath(in_folder("Quietide Games/QGE")));
    CHECK(SDL_RemovePath(in_folder("Quietide Games")) && SDL_RemovePath(test_folder()));
    if (old) SDL_SetEnvironmentVariable(SDL_GetEnvironment(), "XDG_DATA_HOME", old, true);
    else SDL_UnsetEnvironmentVariable(SDL_GetEnvironment(), "XDG_DATA_HOME");
    SDL_free(old);
    plat_shutdown();

    SDL_SetEnvironmentVariable(SDL_GetEnvironment(), "XDG_DATA_HOME", test_folder(), true);
    CHECK(start_sdl(100, 100));                                 // a game has a folder of its own
    plat_name_save_folder("", "Ember Hall");
    snprintf(want, sizeof want, "%sEmber Hall/", test_folder());
    CHECK(strcmp(plat_save_folder(), want) == 0);
    plat_name_save_folder("Quietide Games", "QGE");
    CHECK(SDL_RemovePath(in_folder("Ember Hall")) && SDL_RemovePath(test_folder()));
    SDL_UnsetEnvironmentVariable(SDL_GetEnvironment(), "XDG_DATA_HOME");
    plat_shutdown();
}
#endif

// ---- sound ----
enum { RING_FRAMES = 30000, CLICK_FRAMES = 700, LOUD_FRAMES = 900 };
static int16_t ring[RING_FRAMES], click_sound[CLICK_FRAMES], loud[LOUD_FRAMES];

static void make_sounds(void) {
    Pcg32 r;
    pcg32_seed(&r, 8, 8);
    for (int i = 0; i < RING_FRAMES; i++) ring[i] = (int16_t)((sin_q15((uint16_t)(i * 601)) + sin_q15((uint16_t)(i * 757))) / 5 * (RING_FRAMES - i) / RING_FRAMES);
    for (int i = 0; i < CLICK_FRAMES; i++) click_sound[i] = (int16_t)(((int32_t)pcg32_below(&r, 20001) - 10000) * (CLICK_FRAMES - i) / CLICK_FRAMES);
    for (int i = 0; i < LOUD_FRAMES; i++) loud[i] = i % 100 < 50 ? 32767 : -32768;
    CHECK(audio_add_sound(hash_name("ring"), ring, RING_FRAMES));
    CHECK(audio_add_sound(hash_name("click"), click_sound, CLICK_FRAMES));
    CHECK(audio_add_sound(hash_name("loud"), loud, LOUD_FRAMES));
}

// What the limiter leaves of the largest number in a sum, see audio.c: up to 26214 all of it.
static int32_t bent(int64_t peak) { return (int32_t)(peak > 26214 ? 26214 + 6554 * (peak - 26214) / (peak - 26214 + 6554) : peak); }
static bool near_to(float is, double want) { const double off = (double)is * 32768 - want; return off > -3 && off < 3 && is < 1 && is > -1; }

TEST(platform_mix_adds_and_limits) {
    static const int16_t a[3] = {1000, -2000, 32767}, b[2] = {500, -31000};
    CHECK(audio_init(false));
    CHECK(audio_add_sound(1, a, 3) && audio_add_sound(2, b, 2));
    CHECK(!audio_add_sound(1, b, 2) && !audio_add_sound(3, a, 0) && !audio_add_sound(3, NULL, 5));
    audio_play(1);
    audio_play(2);
    audio_play(99);                                             // no such sound
    float out[10];
    memset(out, 0x7F, sizeof out);
    audio_mix(out, 4);
    const double least = bent(33000) / 33000.0;                 // it does not let go within a few samples
    CHECK(out[0] * 32768 == 1500 && near_to(out[2], -bent(33000)) && near_to(out[4], 32767 * least) && out[6] == 0);
    for (int i = 0; i < 4; i++) CHECK(out[2 * i + 1] == out[2 * i]);
    audio_shutdown();
    CHECK(audio_init(false) && audio_add_sound(1, a, 3) && audio_add_sound(2, b, 2));
    CHECK(memcmp(&out[8], "\x7F\x7F\x7F\x7F\x7F\x7F\x7F\x7F", 8) == 0);
    audio_play(2);
    audio_mix(out, 1);
    CHECK(audio_change_sound(2, a, 3) && !audio_change_sound(99, a, 3));
    audio_play(2);
    audio_mix(out, 1);
    CHECK(out[0] * 32768 == -2000 + 1000);                      // the one that is playing goes on in the new samples
    audio_mix(out, 3);
    CHECK(near_to(out[0], bent(32767 - 2000)) && near_to(out[2], bent(32767)) && out[4] == 0);
    audio_shutdown();
    CHECK(audio_init(false) && audio_add_sound(1, a, 3) && audio_add_sound(2, b, 2));
    for (uint32_t i = 3; i <= MAX_SOUNDS; i++) CHECK(audio_add_sound(i, a, 3));
    CHECK(!audio_add_sound(1000, a, 3));

    CHECK_EQ(audio_refused(), 0);
    for (int i = 0; i < 20; i++) audio_play(1);                 // 16 voices, 4 refused
    audio_mix(out, 1);
    CHECK(out[0] * 32768 == 16000);
    CHECK_EQ(audio_refused(), 4);
    audio_mix(out, 4);
    CHECK(near_to(out[0], -bent(32000)) && near_to(out[2], bent(16 * 32767)) && out[4] == 0);        // all of them end together
    for (int i = 0; i < 70; i++) audio_play(1);                 // the queue holds 64, and without a device whoever sends empties it
    CHECK_EQ(audio_refused(), 4 + 48);
    audio_mix(out, 1);
    CHECK_EQ(audio_refused(), 4 + 48 + 6);
    audio_shutdown();
    audio_play(1);                                              // ignored, not a crash
    CHECK(audio_init(false));                                   // starts empty
    audio_play(1);
    audio_mix(out, 1);
    CHECK(out[0] == 0);
    audio_shutdown();
}

// As loud as the player wants it, sounds and music each for itself, and on the way there nothing jumps.
TEST(platform_mix_has_two_levels) {
    enum { FRAMES = 12000 };
    static int16_t one[FRAMES], other[FRAMES];
    static float out[2 * FRAMES];
    for (int i = 0; i < FRAMES; i++) one[i] = 8000, other[i] = 4000;
    audio_levels(0.5f, 0);
    CHECK(audio_init(false) && audio_add_sound(1, one, FRAMES) && audio_add_sound(2, other, FRAMES));
    audio_play(1);
    audio_music(2, 1, 0);
    audio_mix(out, 100);
    CHECK(out[2] * 32768 == 4000 && out[199] * 32768 == 4000);  // from the first sample on
    audio_levels(2, 1);
    audio_mix(out, 6000);
    int32_t steepest = 0;
    for (int i = 1; i < 6000; i++) {
        const int32_t step = (int32_t)(out[2 * i] * 32768) - (int32_t)(out[2 * i - 2] * 32768);
        if (step > steepest) steepest = step;
        CHECK(step >= 0);
    }
    CHECK(steepest <= 4 && out[2 * 5999] * 32768 == 12000);
    audio_levels(0, 0);
    audio_mix(out, 5000);
    CHECK(out[9998] == 0);
    audio_shutdown();
    audio_levels(1, 1);
}

static void put_u32(uint8_t *p, uint32_t v) { memcpy(p, &v, 4); }

// Three seconds of sound as a WAV file. `engine_tests --filter=platform_mix_to_wav --keep=1` leaves it next to the program.
TEST(platform_mix_to_wav) {
    enum { FRAMES = 3 * AUDIO_HZ, WAV = 44 + FRAMES * 4 };
    static float mixed[FRAMES * 2], again[FRAMES * 2];
    static uint8_t wav[WAV];
    CHECK(audio_init(false));
    make_sounds();
    for (int pass = 0; pass < 2; pass++) {
        float *out = pass ? again : mixed;
        Pcg32 r;
        pcg32_seed(&r, 5, 5);
        for (uint32_t tick = 0; tick < 180; tick++) {
            if (tick % 60 == 0) audio_play(hash_name("ring"));
            if (pcg32_below(&r, 12) == 0) audio_play(hash_name("click"));
            if (tick == 100) { audio_play(hash_name("loud")); audio_play(hash_name("loud")); }
            float *at = out + tick * 2 * (AUDIO_HZ / 60);
            for (uint32_t left = AUDIO_HZ / 60; left;) {        // a device asks for any number of frames
                uint32_t n = pass && left > 1 + tick % 300 ? 1 + tick % 300 : left;
                audio_mix(at, n);
                at += 2 * n;
                left -= n;
            }
        }
    }
    CHECK(audio_refused() == 0);
    audio_shutdown();
    CHECK(memcmp(mixed, again, sizeof mixed) == 0);
    memcpy(wav, "RIFF----WAVEfmt ", 16);
    put_u32(wav + 4, WAV - 8);
    put_u32(wav + 16, 16);
    put_u32(wav + 20, 1 | 2 << 16);                             // whole numbers, two channels
    put_u32(wav + 24, AUDIO_HZ);
    put_u32(wav + 28, AUDIO_HZ * 4);
    put_u32(wav + 32, 4 | 16 << 16);                            // 4 bytes per frame, 16 bits
    memcpy(wav + 36, "data", 4);
    put_u32(wav + 40, FRAMES * 4);
    int32_t loudest = 0;
    for (int i = 0; i < FRAMES * 2; i++) {
        int32_t s = (int32_t)(mixed[i] * 32768);
        if (s > loudest) loudest = s;
        CHECK(s >= -32768 && s <= 32767);
        wav[44 + 2 * i] = (uint8_t)s;
        wav[45 + 2 * i] = (uint8_t)(s >> 8);
    }
    CHECK(loudest >= bent(2 * 32767) - 1000 && loudest < 32767);   // both `loud` at once, twice what speakers can play
    test_digest("platform_mix_samples", hash_bytes(HASH_START, mixed, sizeof mixed));
    test_digest("platform_mix_to_wav", hash_bytes(HASH_START, wav, sizeof wav));
    if (test_option("keep", 0)) {
        char path[1100];
        snprintf(path, sizeof path, "%smix.wav", plat_exe_folder());
        CHECK(plat_write_file(path, wav, sizeof wav));
        printf("  %s\n", path);
    }
}

// miniaudio's null device calls audio_mix from a real audio thread, but no sound card is needed.
TEST(platform_audio_callback_allocates_nothing) {
    CHECK(audio_init_silent());
    make_sounds();
    plat_sleep_ns(5000000);                                     // the first sleep of a thread sets up a timer, once
    audio_play(hash_name("loud"));
    int before = malloc_count();
    uint32_t miniaudio_before = speakers_allocations();
    CHECK(miniaudio_before > 0);                                // it does count
    for (int i = 0; i < 30; i++) {
        audio_play(hash_name("click"));
        plat_sleep_ns(5000000);
    }
    CHECK_EQ(speakers_allocations(), miniaudio_before);
    CHECK_EQ(malloc_count(), before);
    CHECK_EQ(audio_refused(), 0);                               // it took the sounds out of the queue in time
    audio_shutdown();
}

TEST(platform_full_path_of_a_new_file) {                   // what does not exist yet is meant from the folder one is in, on every system
    char full[1024];
    CHECK(plat_full_path("nobody_has_this.file", full, sizeof full));
    const size_t n = strlen(full), tail = strlen("/nobody_has_this.file");
    CHECK(n > tail && strcmp(full + n - tail, "/nobody_has_this.file") == 0 && (full[0] == '/' || full[1] == ':'));
}
