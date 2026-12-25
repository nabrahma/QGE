#include "ship/inner.h"
#include <stdio.h>
#include <string.h>

enum { PATH_BYTES = 1024, LOG_BYTES = 48 * 1024 };
enum { KEEP_TICKS = 60 * SIM_HZ, HOPELESS_TICKS = 2 * SIM_HZ };            // the game is kept once in a minute; after two seconds of nothing but mistakes it cannot go on
static const uint64_t LOOK_NS = 250000000, NOTICE_NS = 6000000000u;

struct Ship {
    App       app;
    GameAbout about;
    Settings  settings;
    Pause     pause;
    bool      paused, broken, room, own_pause;
    bool      deaf;                                        // what is still held was meant for the pause screen
    bool      menu_before, quits;
    bool      has_save;
    uint32_t  kept_at;                                     // the tick of the last save
    uint64_t  last_ns, looked_ns, notice_ns;
    float     alpha;
    InputFrame frame;                                      // the last one
    char      settings_path[PATH_BYTES], front_path[PATH_BYTES], folder[PATH_BYTES];
    char      settings_text[SETTINGS_BYTES];               // on its way to the disk
    int32_t   settings_request, front_request;             // -1 = none
    char      said[512];                                   // the mistake that is in the log already
};
static Ship the_ship;
static char error_text[600];
const char *ship_error(void) { return error_text; }

static bool path_of(char out[PATH_BYTES], const char *folder, const char *name) { return (size_t)snprintf(out, PATH_BYTES, "%s%s", folder, name) < PATH_BYTES; }

// ---- the log ----
// Whoever made the game wants to read it, and the player has to find it. No file is touched while the game runs but by the file thread.
static struct { char path[PATH_BYTES], text[LOG_BYTES], going[LOG_BYTES]; size_t bytes, gone; int32_t request; } journal = {.request = -1};
static void write_down(const char *text) {
    char line[1200], time[20];
    plat_time_text(time);
    int n = snprintf(line, sizeof line, "%s  %s\n", time, text);
    if (n < 0) return;
    if ((size_t)n >= sizeof line) n = sizeof line - 1, line[n - 1] = '\n';
    if (journal.bytes + (size_t)n > sizeof journal.text) return;          // the first mistakes say more than the thousandth
    memcpy(journal.text + journal.bytes, line, (size_t)n);
    journal.bytes += (size_t)n;
}
static void journal_begin(const char *path) {
    journal.bytes = journal.gone = 0;
    journal.request = -1;
    snprintf(journal.path, sizeof journal.path, "%s", path);
    plat_log_into(write_down);
}
static void journal_frame(void) {
    if (journal.request >= 0 && plat_file_poll(journal.request).state != FILE_PENDING) journal.request = -1;
    if (journal.request >= 0 || journal.gone == journal.bytes) return;
    memcpy(journal.going, journal.text, journal.bytes);
    journal.request = plat_file_write(journal.path, journal.going, journal.bytes);
    if (journal.request >= 0) journal.gone = journal.bytes;
}
static void journal_end(void) {                            // the file thread has nothing to do any more
    plat_log_into(NULL);
    if (journal.path[0] && journal.bytes) plat_write_file(journal.path, journal.text, journal.bytes);
    journal.path[0] = 0;
}

// ---- keeping the game ----
static void keep_game(Ship *s) {
    if (session_failures(s->app.session) || app_saving(&s->app)) return;
    s->app.wanted = WANT_SAVE;                             // app_update writes it
    s->kept_at = s->app.ticks;
    s->has_save = true;
}
static bool load_game(Ship *s) {                           // blocks: at the start, or on a page where nothing moves
    App *a = &s->app;
    plat_file_finish();                                    // the save may still be on its way
    a->save_request = -1;
    a->wanted = WANT_NOTHING;
    s->settings_request = s->front_request = journal.request = -1;
    const int64_t bytes = plat_file_size(a->save_path) < 0 ? -1 : plat_read_file(a->save_path, a->save_buffer, SESSION_SAVE_BYTES);
    if (bytes < 0) return false;
    if (a->rules.load(a->session, a->save_buffer, (size_t)bytes)) return true;
    char aside[PATH_BYTES + 16];
    snprintf(aside, sizeof aside, "%s.damaged", a->save_path);
    plat_delete(aside);
    plat_rename(a->save_path, aside);                      // for whoever wants to look at it
    plat_log("the saved game is damaged, or of another version of this game, and was put aside");
    session_notice(a->session, "The saved game could not be read. This is a new one");
    s->notice_ns = plat_now_ns() + NOTICE_NS;
    return false;
}
static void new_game(Ship *s) {
    session_start(s->app.session, plat_random_seed());
    s->app.clock = (SimClock){0};
    s->app.input = (InputQueue){0};
    s->said[0] = 0;
}

static void keep_settings(Ship *s) {
    if (s->settings_request >= 0 && plat_file_poll(s->settings_request).state != FILE_PENDING) s->settings_request = -1;
    if (!s->pause.changed || s->settings_request >= 0) return;
    const size_t bytes = settings_write(&s->settings, s->settings_text, sizeof s->settings_text);
    s->settings_request = plat_file_write(s->settings_path, s->settings_text, bytes);
    s->pause.changed = s->settings_request < 0;
}

// ---- start and end ----
static Ship *fail(const char *text) {
    snprintf(error_text, sizeof error_text, "%s", text);   // it may lie in the memory that goes now
    plat_log(text);
    plat_file_finish();
    journal_end();
    app_close(&the_ship.app);
    return NULL;
}
static bool asks_for(const App *a, const char *action) {   // input:pressed("dash"): the name stands in quotes somewhere
    char wanted[2][24];
    snprintf(wanted[0], sizeof wanted[0], "\"%s\"", action);
    snprintf(wanted[1], sizeof wanted[1], "'%s'", action);
    const size_t n = strlen(wanted[0]);
    for (uint32_t i = 0; i < a->script_count; i++)
        for (size_t at = 0; at + n <= a->scripts[i].len; at++)
            if (memcmp(a->scripts[i].text + at, wanted[0], n) == 0 || memcmp(a->scripts[i].text + at, wanted[1], n) == 0) return true;
    return false;
}

Ship *ship_open(const char *folder, const char *saves, GpuBackend backend, void *window) {
    static const char *const ACTIONS[] = {"attack", "special", "dash", "use", "first", "second"};
    Ship *s = &the_ship;
    char path[PATH_BYTES], text[SETTINGS_BYTES];
    memset(s, 0, sizeof *s);
    s->settings_request = s->front_request = -1;
    if (!path_of(path, saves, "log.txt")) return fail("the path of the saved games is too long");
    journal_begin(path);
    app_about(folder, &s->about);
    snprintf(path, sizeof path, "%s %s", s->about.title, s->about.version);
    plat_log(path);
    snprintf(s->folder, sizeof s->folder, "%s", saves);
    if (!path_of(s->settings_path, saves, "settings.txt") || !path_of(s->front_path, saves, "front")) return fail("the path of the saved games is too long");
    settings_usual(&s->settings);
    const int64_t bytes = plat_file_size(s->settings_path) < 0 ? -1 : plat_read_file(s->settings_path, text, sizeof text);
    if (bytes > 0) settings_read(&s->settings, text, (size_t)bytes);
    plat_fullscreen(s->settings.full);                     // the window is still hidden

    App *a = &s->app;
    if (!app_open(a, folder)) return fail(app_error());
    a->finished = true;
    session_for_player(a->session);
    if (!app_open_graphics(a, backend, window)) return fail(app_error());
    if (!path_of(a->save_path, saves, "save.qgs")) return fail("the path of the saved games is too long");
    ui_start(NULL, NULL);
    s->room = session_has_room(a->session);
    s->own_pause = session_own_pause(a->session);
    settings_apply(&s->settings, a->session);
    s->pause = (Pause){.title = s->about.title, .folder = s->folder, .room = s->room, .settings = &s->settings};
    for (int c = 0; c < CONTROL_MENU; c++) s->pause.used[c] = c <= CONTROL_DOWN || asks_for(a, ACTIONS[c - CONTROL_ATTACK]);

    s->has_save = load_game(s);
    if (!s->has_save) new_game(s);
    else if (!s->own_pause) {                              // one comes back to a game that waits, not into the middle of a fight
        s->paused = true;
        pause_open(&s->pause, PAGE_PAUSE);
    }
    return s;
}

void ship_close(Ship *s) {
    plat_file_finish();
    if (s->pause.changed) {
        const size_t bytes = settings_write(&s->settings, s->settings_text, sizeof s->settings_text);
        plat_write_file(s->settings_path, s->settings_text, bytes);
    }
    journal_end();
    app_close(&s->app);
}

bool ship_paused(const Ship *s) { return s->paused; }
Session *ship_session(Ship *s) { return s->app.session; }
uint64_t ship_hash(Ship *s) { return sim_hash(&s->app.rules); }

// ---- a frame ----
static void stop_here(Ship *s, Page page) {
    if (page != PAGE_BROKEN) keep_game(s);
    s->paused = true;
    s->broken = page == PAGE_BROKEN;
    pause_open(&s->pause, page);
}
void ship_break(Ship *s, const char *why) {
    plat_log(why);
    stop_here(s, PAGE_BROKEN);
}
static void go_on(Ship *s) {
    s->paused = s->broken = false;
    s->deaf = true;
    s->app.input = (InputQueue){0};
    settings_apply(&s->settings, s->app.session);
    keep_settings(s);
}

static void obey(Ship *s, Wish wish) {
    switch (wish) {
    case WISH_NOTHING: break;
    case WISH_GO_ON: go_on(s); break;
    case WISH_LAST_SAVE:
        if (!load_game(s)) new_game(s);
        s->said[0] = 0;
        go_on(s);
        break;
    case WISH_NEW_GAME:
        new_game(s);
        go_on(s);
        break;
    case WISH_FULL:
        s->settings.full = !s->settings.full;
        s->pause.changed = true;
        plat_fullscreen(s->settings.full);
        break;
    case WISH_SHOW_FOLDER: plat_show_in_folder(s->folder); break;
    case WISH_QUIT: s->quits = true; break;
    }
}

static bool wants_window(const ShipInput *in) {            // Alt+Enter, F11
    for (uint32_t i = 0; i < in->event_count; i++) {
        const PlatEvent *e = &in->events[i];
        if (e->kind == EVENT_KEY && !e->repeat && (e->key == PKEY_F1 + 10 || (e->key == PKEY_ENTER && e->mods & MOD_ALT))) return true;
    }
    return false;
}

// Somebody started the game a second time: that one has left a file and is gone.
static void look_for_second(Ship *s, uint64_t now) {
    if (s->front_request >= 0) {
        const FileState state = plat_file_poll(s->front_request).state;
        if (state == FILE_PENDING) return;
        s->front_request = -1;
        if (state == FILE_DONE) {
            plat_delete(s->front_path);
            plat_to_front();
        }
    } else if (now - s->looked_ns >= LOOK_NS) {
        s->looked_ns = now;
        s->front_request = plat_file_stat(s->front_path);
    }
}

bool ship_frame(Ship *s, const ShipInput *in) {
    App *a = &s->app;
    PlatInput input = in->in;
    if (s->last_ns == 0) s->last_ns = in->now_ns;
    const uint64_t passed = in->now_ns - s->last_ns;
    s->last_ns = in->now_ns;
    if (s->notice_ns && in->now_ns >= s->notice_ns) session_notice(a->session, NULL), s->notice_ns = 0;
    if (wants_window(in)) obey(s, WISH_FULL);
    const bool menu = input.frame.keys & KEY_MENU, opens = menu && !s->menu_before && !s->deaf;
    s->menu_before = menu;
    if (!s->own_pause) input.frame.keys &= (uint16_t)~KEY_MENU;
    if (!s->paused && !s->own_pause && (opens || (s->room && !in->focus))) stop_here(s, PAGE_PAUSE);
    else if (s->paused) {
        s->pause.has_save = s->has_save;
        const PauseInput page = {.events = in->events, .event_count = in->event_count, .mouse_x = in->mouse_x, .mouse_y = in->mouse_y, .width = in->width, .height = in->height, .pressed = in->pressed,
                                 .steer_x = in->steer_x, .steer_y = in->steer_y, .gamepad = (input.frame.keys & KEY_PAD) != 0, .now_ns = in->now_ns};
        const Wish wish = pause_frame(&s->pause, &page, &a->over);
        settings_apply(&s->settings, a->session);          // one hears it while one drags
        obey(s, wish);
    }
    if (!s->paused) {
        draw_list_clear(&a->over);
        const bool held = (input.frame.keys & ~KEY_PAD) || (input.frame.buttons & 0xFF);
        s->deaf = s->deaf && (held || menu);
        if (s->deaf) input.frame.keys &= KEY_PAD, input.frame.buttons = 0;
        s->frame = input.frame;
        const bool waits = s->room && !in->focus;          // a game with a pause of its own, and nobody looks
        s->alpha = app_tick(a, waits ? 0 : passed, &input.frame);
        const char *wrong = session_error(a->session);
        if (wrong[0] && strcmp(wrong, s->said) != 0) {
            snprintf(s->said, sizeof s->said, "%s", wrong);
            plat_log(wrong);
        }
        if (session_failures(a->session) >= HOPELESS_TICKS) stop_here(s, PAGE_BROKEN);
        else if (a->ticks - s->kept_at >= KEEP_TICKS) keep_game(s);
    }
    if ((input.quit || s->quits) && !s->quits) s->quits = true;
    if (s->quits && !s->broken && s->kept_at != UINT32_MAX) {
        if (!s->paused) keep_game(s);                      // a page has kept it already
        s->kept_at = UINT32_MAX;
    }
    input.save = input.load = false;
    app_update(a, &input);
    look_for_second(s, in->now_ns);
    keep_settings(s);
    journal_frame();
    memory_next_frame(&a->memory);
    return !(s->quits && !app_saving(a));
}

void ship_draw(Ship *s, int width, int height, GpuTexture target) {
    app_draw(&s->app, s->paused ? 1 : s->alpha, plat_view(width, height), width, height, s->frame.cursor_x, s->frame.cursor_y, target);
}

// ---- the program ----
static bool draw(Ship *s) {
    uint32_t w, h;
    if (!gpu_begin(&w, &h)) return false;                  // minimised
    ship_draw(s, (int)w, (int)h, (GpuTexture){0});
    gpu_end();
    return true;
}

static ShipInput listen(void) {
    ShipInput in = {.in = plat_poll(), .now_ns = plat_now_ns(), .pressed = plat_pressed(), .focus = plat_has_focus()};
    in.event_count = plat_events(&in.events);
    plat_mouse(&in.mouse_x, &in.mouse_y);
    plat_size(&in.width, &in.height);
    const bool stick = in.in.frame.keys & KEY_PAD;         // else these two are the keys
    in.steer_x = (plat_pad_down(PAD_RIGHT) || (stick && in.in.frame.move_x > 64)) - (plat_pad_down(PAD_LEFT) || (stick && in.in.frame.move_x < -64));
    in.steer_y = (plat_pad_down(PAD_DOWN) || (stick && in.in.frame.move_y > 64)) - (plat_pad_down(PAD_UP) || (stick && in.in.frame.move_y < -64));
    return in;
}

static int stop(const char *title, const char *why) {
    char text[1600];
    snprintf(text, sizeof text, "%s cannot start on this computer: %s", title, why);
    plat_stop_message(title, text);
    plat_shutdown();
    return 1;
}

int ship_main(int argc, char **argv) {
    static const char FOLDER[] = "pack:/game";
    static char maker[160], title[160];
    static GameAbout about;
    app_about(FOLDER, &about);
    if (argc > 1 && strcmp(argv[1], "--version") == 0) {
        char line[200];
        const int n = snprintf(line, sizeof line, "%s %s\n", about.title, about.version);
        plat_print(line, (size_t)n);
        return 0;
    }
    if (!plat_init(PLAT_SDL3, about.title, 1600, 900, true)) return stop(about.title, plat_error());
    app_file_name(about.title, title, sizeof title);
    if (about.maker[0]) app_file_name(about.maker, maker, sizeof maker);
    plat_name_save_folder(maker, title);
    const char *saves = plat_save_folder();

    char path[PATH_BYTES], holder[128] = "";
    void *lock = path_of(path, saves, "running") ? plat_lock(path, about.title, 0, holder, sizeof holder) : NULL;
    if (!lock && holder[0]) {                              // it runs already: that one comes to the front, and this one was never here
        plat_let_front();
        if (path_of(path, saves, "front")) plat_write_file(path, "", 0);
        plat_shutdown();
        return 0;
    }
    app_splash(about.title, about.maker);
    Ship *s = ship_open(FOLDER, saves, GPU_SDL3, plat_window());
    if (!s) return stop(about.title, ship_error());
    gpu_seal();
    draw(s);
    plat_place_window(0, 0, false);
    app_splash_end();
    draw(s);                                               // some systems throw away what was drawn into a hidden window
    if (audio_init(true)) app_open_sounds(&s->app);
    for (;;) {
        const ShipInput in = listen();
        if (!ship_frame(s, &in)) break;
        app_hear(&s->app);
        if (!draw(s)) plat_sleep_ns(10000000);
        plat_cursor(ship_paused(s) ? (PlatCursor)ui_cursor() : CURSOR_ARROW);
    }
    ship_close(s);
    plat_unlock(lock);
    return 0;
}
