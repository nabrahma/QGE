#include "ship/inner.h"
#include <stdio.h>
#include <string.h>

enum { PATH_BYTES = 1024, LOG_BYTES = 48 * 1024, CRASH_BYTES = 8 * 1024 };                  // CRASH: what plat_watch_crashes may have put behind the log
enum { KEEP_TICKS = 60 * SIM_HZ, HOPELESS_TICKS = 2 * SIM_HZ };            // the game is kept once in a minute; after two seconds of nothing but mistakes it cannot go on
static const uint64_t LOOK_NS = 250000000, NOTICE_NS = 6000000000u, HOLD_NS = 1000000000;       // HOLD: so long on Escape, and the page comes although the game has one of its own

struct Ship {
    App       app;
    GameAbout about;
    Settings  settings;
    Pause     pause;
    bool      paused, broken, room, own_pause;
    bool      deaf;                                        // what is still held was meant for the pause screen
    bool      menu_before, quits;
    bool      overlay;                                     // that of Steam has just opened
    bool      blind;                                       // the graphics card does not answer, so nothing moves
    uint64_t  blind_ns;                                    // since when
    bool      has_save;                                    // there is one on the disk that this version can read
    bool      unsaved, warned;                             // the last try failed; and the player knows it and leaves all the same
    bool      hurt;                                        // the player knows that something in this room does not work any more
    bool      other_version;                               // the save on the disk was made by other scripts than these
    int       goes_to;                                     // 1 + the place of another saved game, as soon as this one is on the disk. 0 = nowhere
    bool      goes_kept, goes_anyway;                      // this one was handed over to be kept; that failed, and the player knows it
    uint32_t  goes_failed;                                 // not_saved before that
    void     *room_for_saves;                              // the memory of the next two
    uint8_t  *before, *other;                              // the save as it was found, for save.qgs.before; one that is only looked at
    size_t    read_bytes;                                  // of the save that was loaded, it lies in save_buffer
    size_t    before_bytes;                                // 0 = there is nothing to keep, or it is kept already
    uint32_t  kept_at;                                     // the tick of the last save
    uint32_t  saved, not_saved;                            // as in App, when they were looked at last
    uint32_t  game;                                        // a number for these scripts
    uint64_t  last_ns, looked_ns, notice_ns, menu_ns;
    float     alpha;
    InputFrame frame;                                      // the last one
    char      settings_path[PATH_BYTES], front_path[PATH_BYTES], folder[PATH_BYTES];
    char      settings_text[SETTINGS_BYTES];               // on its way to the disk
    int32_t   settings_request, front_request, before_request;             // -1 = none
    Awards    awards;
    uint8_t   earned[AWARDS_WAIT];                         // they are shown one after the other
    uint32_t  earned_count;
    uint64_t  earned_ns;                                   // since when the first of them is there
    char      told[256];                                   // to the player, by tell
};
static Ship the_ship;
static char error_text[1400];
static bool error_is_a_sentence;
const char *ship_error(void) { return error_text; }

static bool path_of(char out[PATH_BYTES], const char *folder, const char *name) { return (size_t)snprintf(out, PATH_BYTES, "%s%s", folder, name) < PATH_BYTES; }

// ---- the log ----
// Whoever made the game wants to read it, and the player has to find it. No file is touched while the game runs but by the file thread.
static struct { char path[PATH_BYTES], text[LOG_BYTES + CRASH_BYTES], going[LOG_BYTES + CRASH_BYTES]; size_t bytes, gone, sure; int32_t request; } journal = {.request = -1};    // gone: handed over; sure: in the file, for whoever writes when the program crashes
static void write_down(const char *text) {
    char line[1200], time[20];
    plat_time_text(time);
    int n = snprintf(line, sizeof line, "%s  %s\n", time, text);
    if (n < 0) return;
    if ((size_t)n >= sizeof line) n = sizeof line - 1, line[n - 1] = '\n';
    if (journal.bytes + (size_t)n > LOG_BYTES) return;          // the first mistakes say more than the thousandth
    memcpy(journal.text + journal.bytes, line, (size_t)n);
    journal.bytes += (size_t)n;
}
static void journal_begin(const char *path) {
    journal.bytes = journal.gone = journal.sure = 0;
    journal.request = -1;
    snprintf(journal.path, sizeof journal.path, "%s", path);
    const int64_t size = plat_file_size(path), before = size >= 0 && size <= (int64_t)sizeof journal.text ? plat_read_file(path, journal.text, sizeof journal.text) : -1;
    if (before > 0) {                                      // what happened the last times: who wants to send it has often started the game again
        size_t n = (size_t)before, from = n > LOG_BYTES / 3 ? n - LOG_BYTES / 3 : 0;
        while (from && from < n && journal.text[from - 1] != '\n') from++;
        memmove(journal.text, journal.text + from, n - from);
        journal.bytes = journal.sure = n - from;           // it is there already, with more before it
    }
    plat_log_into(write_down);
    plat_watch_crashes(journal.path, journal.text, &journal.sure, &journal.bytes);
}
static void journal_frame(void) {
    if (journal.request >= 0) {
        const FileState state = plat_file_poll(journal.request).state;
        if (state == FILE_DONE) journal.sure = journal.gone;
        if (state != FILE_PENDING) journal.request = -1;
    }
    if (journal.request >= 0 || journal.gone == journal.bytes) return;
    memcpy(journal.going, journal.text, journal.bytes);
    journal.request = plat_file_write(journal.path, journal.going, journal.bytes);
    if (journal.request >= 0) journal.gone = journal.bytes;
}
static void journal_end(void) {                            // the file thread has nothing to do any more
    plat_log_into(NULL);
    if (journal.path[0] && journal.bytes) plat_write_file(journal.path, journal.text, journal.bytes);
    journal.path[0] = 0;
    journal.gone = journal.sure = journal.bytes;           // when it crashes on its way out, all of it is there
}

// ---- keeping the game ----
static bool cannot_keep(const Ship *s) {                   // where nothing but mistakes comes is no place to come back to, if there is another one. And a game that never began is none
    const uint32_t failures = session_failures(s->app.session);
    return failures == UINT32_MAX || (failures && s->has_save);
}
static void keep_game(Ship *s) {
    if (app_saving(&s->app) || (session_failures(s->app.session) && s->has_save)) return;
    char path[SAVE_PATH];                                  // until the first one since the start has worked: what was there is kept beside it. The file thread does one after the other, so at no moment both are open
    if (s->before_bytes && s->before_request < 0 && save_before(path, s->app.save_path)) s->before_request = plat_file_write(path, s->before, s->before_bytes);
    s->app.wanted = WANT_SAVE;                             // app_update writes it, and look_at_saving hears how it went
    s->kept_at = s->app.ticks;
}
static const char HURT[] = "Something in this room has stopped working. If you cannot go on, open a saved game or start over";
static const char NOT_SAVED[] = "The game could not be saved. Is the disk full?", LEAVE[] = "The game could not be saved. Is the disk full? Quit once more to leave all the same";
// For the player: on the page that is open, or over the game for some seconds.
static void tell(Ship *s, const char *text) {
    snprintf(s->told, sizeof s->told, "%s", !s->paused && s->app.language[0] ? words_of(s->app.words, text) : text);         // the page translates by itself
    if (s->paused) { s->pause.note = s->told; return; }
    session_notice(s->app.session, s->told);
    s->notice_ns = (s->last_ns ? s->last_ns : plat_now_ns()) + NOTICE_NS;                     // the time of the frame, for a robot has one of its own
}
// later: it is whole, and these scripts cannot use it, for example because of a mistake in game.on_load. It stays where it is: the next update may open it.
static const char STAYS[] = "This version of the game cannot open that saved game. It stays as it is, and an update may open it";
static const char STAYS_AT_START[] = "This version of the game cannot open your last saved game. It is still there, under Saved games, and this is a new one";
typedef enum { LOAD_NONE, LOAD_DONE, LOAD_BEFORE, LOAD_BAD, LOAD_LATER, LOAD_BUSY } Loaded;       // before: the last one was damaged or gone, this is the one before it. BUSY: it is there, and nobody can read it now. Then nothing may be written over it
static bool take(Ship *s, int64_t bytes) {                 // what lies in save_buffer. False: it changed nothing
    App *a = &s->app;
    if (bytes <= 0 || !a->rules.load(a->session, a->save_buffer, (size_t)bytes)) return false;
    s->read_bytes = (size_t)bytes;
    if (s->other_version && !session_add_fields(a->session)) plat_log("the saved game is of another version, and what is new in this one could not be added to it");
    return true;
}
static bool is_whole(const Ship *s, int64_t bytes) {        // what lies in save_buffer
    SaveInfo info;
    return bytes > 0 && session_save_info(s->app.save_buffer, (size_t)bytes, &info);
}
static Loaded load_game(Ship *s) {                         // blocks: at the start, or on a page where nothing moves
    App *a = &s->app;
    plat_file_finish();                                    // the save may still be on its way
    a->save_request = -1;
    a->wanted = WANT_NOTHING;
    s->settings_request = s->front_request = s->before_request = s->awards.request = journal.request = -1;
    enum { TRIES = 40 };
    char before[SAVE_PATH];
    const int64_t bytes = save_read(a->save_path, a->save_buffer, SESSION_SAVE_BYTES, TRIES);
    if (bytes == SAVE_BUSY) return LOAD_BUSY;
    if (take(s, bytes)) return LOAD_DONE;
    const bool whole = is_whole(s, bytes);
    // Damaged. Or gone, and the one before is there: the power went off between the two, or somebody else took it away.
    const int64_t old = save_before(before, a->save_path) ? save_read(before, a->save_buffer, SESSION_SAVE_BYTES, TRIES) : SAVE_NONE;
    if (old == SAVE_BUSY) return LOAD_BUSY;                // nothing was moved yet, so the next start finds all of it
    if (bytes == SAVE_NONE && old == SAVE_NONE) return LOAD_NONE;
    const bool other = s->other_version;
    s->other_version = true;                               // nobody wrote down which scripts made this one
    const bool taken = take(s, old);
    if (!taken) s->other_version = other;
    const bool later = !taken && (whole || is_whole(s, old));
    if (bytes != SAVE_NONE && !(later && whole)) {
        if (!save_put_aside(a->save_path)) return LOAD_BUSY;       // whoever gets this starts anew, or stays in the game that he plays: see go_there
        plat_log("the saved game is damaged, and was put aside");
    }
    if (taken) {
        plat_log("this is the saved game of the time before");
        return LOAD_BEFORE;
    }
    if (later) {
        plat_log("the saved game is whole, but this version of the game cannot open it. It stays where it is");
        return LOAD_LATER;
    }
    if (old != SAVE_NONE && !save_put_aside(before)) plat_log("the saved game of the time before is damaged, too, and cannot be moved");
    return LOAD_BAD;
}
static bool is_there(Loaded l) { return l == LOAD_DONE || l == LOAD_BEFORE; }
// What the next save of this game finds beside itself: save_buffer as it was read. Not when that was the one before already, which then stays.
static void remember_save(Ship *s, Loaded loaded) {
    s->before_bytes = loaded == LOAD_DONE ? s->read_bytes : 0;
    memcpy(s->before, s->app.save_buffer, s->before_bytes);
}
static void say_loaded(Ship *s, Loaded loaded) {           // once it is known whether a page is open
    const char *note = is_there(loaded) ? session_load_note(s->app.session) : "";
    if (note[0]) plat_log(note);
    if (loaded == LOAD_BAD) tell(s, "The saved game could not be read. This is a new one");
    else if (loaded == LOAD_LATER) tell(s, STAYS_AT_START);
    else if (loaded == LOAD_BEFORE) tell(s, "The last saved game could not be read. This is the one before it");
    else if (note[0]) tell(s, note);
}
static void clean_hands(Ship *s) {                         // nothing of the game before reaches this one
    s->app.clock = (SimClock){0};
    s->app.input = (InputQueue){0};
}
static void new_game(Ship *s) {
    session_start(s->app.session, plat_random_seed());
    clean_hands(s);
}

static uint32_t number_of(const App *a) {                  // of all scripts: another one means another version
    uint64_t h = HASH_START;
    for (uint32_t i = 0; i < a->script_count; i++) {
        h = hash_bytes(h, a->scripts[i].name, strlen(a->scripts[i].name) + 1);
        h = hash_bytes(h, a->scripts[i].text, a->scripts[i].len);
    }
    const uint32_t n = (uint32_t)(h ^ h >> 32);
    return n ? n : 1;
}

static void keep_settings(Ship *s) {
    if (s->settings_request >= 0 && plat_file_poll(s->settings_request).state != FILE_PENDING) s->settings_request = -1;
    if (!s->settings_path[0]) s->pause.changed = false;
    if (!s->pause.changed || s->settings_request >= 0) return;
    const size_t bytes = settings_write(&s->settings, s->settings_text, sizeof s->settings_text);
    s->settings_request = plat_file_write(s->settings_path, s->settings_text, bytes);
    s->pause.changed = s->settings_request < 0;
}

// ---- start and end ----
static Ship *fail(const char *text) {
    error_is_a_sentence = false;
    snprintf(error_text, sizeof error_text, "%.*s", (int)sizeof error_text - 1, text);   // it may lie in the memory that goes now
    plat_log(text);
    plat_file_finish();
    steam_close();
    journal_end();
    plat_free(the_ship.room_for_saves);
    the_ship.room_for_saves = NULL;
    app_close(&the_ship.app);
    return NULL;
}
static Ship *fail_sentence(const char *text, const char *why) {            // for a player. The log has the reason, too
    char whole[sizeof error_text];
    snprintf(whole, sizeof whole, text, the_ship.about.title);
    if (why) plat_log(why);
    fail(whole);
    error_is_a_sentence = true;
    return NULL;
}
static const char NO_VULKAN[] = "%s cannot start on this computer: no graphics card with a driver for Vulkan was found.\n\n"
#ifdef _WIN32
    "Install the newest driver for your graphics card, from the pages of NVIDIA, AMD or Intel, then start your computer and the game again. "
#else
    "Install the driver for Vulkan, then start the game again. For cards of AMD and Intel it is called mesa-vulkan-drivers (Ubuntu, Debian, Fedora) or vulkan-radeon and vulkan-intel (Arch); for NVIDIA it comes with the driver of NVIDIA. "
#endif
    "Cards from before about 2013 have none, and the game cannot run on them.";
static bool set_place(Ship *s, int place) {
    s->settings.place = place;
    s->other_version = s->settings.game[place] != s->game;
    return save_path(s->app.save_path, s->folder, place);
}
// How many the page shows, 1 = there is no such page. What is played, and what waits for an update, can always be found there.
static int places_of(const Ship *s) {
    int n = s->about.saved_games;
    if (n > 1 && s->settings.place >= n) n = s->settings.place + 1;
    if (s->settings.left) n = n > s->settings.left ? n : s->settings.left;
    return s->settings.left && n <= s->settings.place ? s->settings.place + 1 : n;
}
// After a start, and in another place: the game that was there, or a new one.
static void begin_with(Ship *s, Loaded loaded) {
    s->has_save = is_there(loaded);
    remember_save(s, loaded);
    clean_hands(s);
    s->unsaved = s->warned = false;
    s->kept_at = s->app.ticks;
    s->pause.trouble = s->pause.note = NULL;
    s->pause.place = s->settings.place;
    if (s->settings.left == s->settings.place + 1) s->settings.left = 0, s->pause.changed = true;              // it could be opened after all
    s->pause.places = places_of(s);
    if (!s->has_save) s->other_version = true, new_game(s);
    else if (s->other_version) keep_game(s);               // with the new fields, before anything else happens
    s->paused = s->has_save && !s->own_pause;              // one comes back to a game that waits, not into the middle of a fight
    if (s->paused) pause_open(&s->pause, PAGE_PAUSE);
    say_loaded(s, loaded);
}
// A new game may not be written over one that the next update may open. So it begins in the first place that is free, also when the game shows no others.
static bool leave_it_there(Ship *s) {
    for (int i = 0; i < SAVE_PLACES; i++) {
        SavedGame there;
        save_look(&there, s->folder, i, s->other, SESSION_SAVE_BYTES);
        if (there.there) continue;
        s->settings.left = s->settings.place + 1;
        s->pause.changed = true;
        return set_place(s, i);
    }
    char before[SAVE_PATH];
    plat_log("there is no free place for a new game, so that one is put aside");
    if (save_before(before, s->app.save_path) && plat_file_size(before) >= 0) save_put_aside(before);
    return plat_file_size(s->app.save_path) < 0 || save_put_aside(s->app.save_path);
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
    static const char *const ACTIONS[] = {"attack", "special", "dash", "use", "first", "second", "menu", "jump"};
    Ship *s = &the_ship;
    char path[PATH_BYTES], text[SETTINGS_BYTES];
    memset(s, 0, sizeof *s);
    s->settings_request = s->front_request = s->before_request = -1;
    if (!path_of(path, saves, "log.txt")) return fail("the path of the saved games is too long");
    journal_begin(path);
    app_about(folder, &s->about);
    char system[256];
    plat_system_text(system, sizeof system);
    snprintf(path, sizeof path, "%.*s %.*s, made with QGE " QGE_VERSION " (build %s), on %s", (int)sizeof s->about.title, s->about.title, (int)sizeof s->about.version, s->about.version, plat_build_id(), system);
    plat_log(path);
    snprintf(s->folder, sizeof s->folder, "%s", saves);
    if (!path_of(s->settings_path, saves, "settings.txt") || !path_of(s->front_path, saves, "front")) return fail("the path of the saved games is too long");

    App *a = &s->app;
    if (!app_open(a, folder)) return fail(app_error());
    settings_usual(&s->settings);                          // the scripts are there now, and with them which keys are the usual ones: a game with a jump has others
    const int64_t bytes = save_read(s->settings_path, text, sizeof text, 40);
    if (bytes > 0) settings_read(&s->settings, text, (size_t)bytes);
    if (bytes == SAVE_BUSY) {                              // the game goes on with the usual ones, and the player's stay as they are for the next time
        plat_log("settings.txt cannot be read just now. Another program may be holding it. Nothing is written into it this time");
        s->settings_path[0] = 0;
        s->settings.place = save_newest(saves);            // the file would have said it
    }
    plat_fullscreen(s->settings.full);                     // the window is still hidden
    a->finished = true;
    session_for_player(a->session);
    steam_open(plat_exe_folder());                         // before the graphics: that is when its overlay looks for them
    if (!app_open_graphics(a, backend, window)) return gpu_missing() ? fail_sentence(NO_VULKAN, app_error()) : fail(app_error());
    snprintf(path, sizeof path, "graphics card: %s, driver: %s", gpu_device_name(), gpu_driver_name());
    plat_log(path);
    s->room_for_saves = plat_allocate(2 * (size_t)SESSION_SAVE_BYTES);
    if (!s->room_for_saves) return fail("not enough memory for the saved games");
    s->before = s->room_for_saves, s->other = s->before + SESSION_SAVE_BYTES;
    ui_start(NULL, NULL);
    s->room = session_has_room(a->session);
    s->own_pause = session_own_pause(a->session);
    settings_apply(&s->settings, a->session);
    s->pause = (Pause){.title = s->about.title, .folder = s->folder, .room = s->room, .settings = &s->settings, .app = a, .own_language = s->about.language};
    if (a->language_count && !app_language(a, !s->settings.language[0] ? app_own_language(a) : strcmp(s->settings.language, "-") == 0 ? "" : s->settings.language)) plat_log(app_error());
    static char licences[64 * 1024];
    const int64_t letters = plat_read_file("pack:/licences.txt", licences, sizeof licences - 1);
    licences[letters > 0 ? letters : 0] = 0;
    if (letters > 0) s->pause.licences = licences;
    for (int c = 0; c < CONTROL_COUNT; c++) s->pause.used[c] = c != CONTROL_MENU && (c <= CONTROL_DOWN || asks_for(a, ACTIONS[c - CONTROL_ATTACK]));

    uint32_t awards;
    const Achievement *list = session_achievements(a->session, &awards);
    if (!path_of(path, saves, "achievements.txt")) return fail("the path of the saved games is too long");
    awards_open(&s->awards, path, list, awards);
    if (awards) s->pause.awards = &s->awards;

    s->game = number_of(a);
    if (s->settings.place >= s->about.saved_games) {       // an earlier version of the game had more places. What was played there last goes on, and only then is it one of the others
        SavedGame there;
        save_look(&there, saves, s->settings.place, s->other, SESSION_SAVE_BYTES);
        if (!there.there) s->settings.place = 0;
    }
    if (!set_place(s, s->settings.place)) return fail("the path of the saved games is too long");
    const Loaded loaded = load_game(s);
    if (loaded == LOAD_LATER && !leave_it_there(s)) return fail("the saved games cannot be moved");
    if (loaded == LOAD_BUSY) {
        snprintf(text, sizeof text, "The saved game cannot be read just now. Another program may be holding it. Start the game again in a moment. It lies in %s", saves);
        fail(text);
        error_is_a_sentence = true;
        return NULL;
    }
    begin_with(s, loaded);
    return s;
}

void ship_close(Ship *s) {
    plat_file_finish();
    if (s->pause.changed && s->settings_path[0]) {
        const size_t bytes = settings_write(&s->settings, s->settings_text, sizeof s->settings_text);
        plat_write_file(s->settings_path, s->settings_text, bytes);
    }
    awards_close(&s->awards);
    steam_close();
    journal_end();
    plat_free(s->room_for_saves);
    s->room_for_saves = NULL;
    app_close(&s->app);
}

bool ship_paused(const Ship *s) { return s->paused; }
Session *ship_session(Ship *s) { return s->app.session; }
const Pause *ship_pause(const Ship *s) { return &s->pause; }
const char *ship_tells(const Ship *s) { return s->notice_ns ? s->told : ""; }
bool ship_writes(const Ship *s) { return app_saving(&s->app) || s->settings_request >= 0 || s->pause.changed || s->awards.request >= 0 || s->awards.changed || journal.request >= 0 || journal.gone != journal.bytes; }
Settings *ship_settings(Ship *s) { return &s->settings; }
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
    s->paused = s->broken = s->warned = s->goes_anyway = false;
    s->goes_to = 0;
    s->pause.note = NULL;
    s->deaf = true;
    s->app.input = (InputQueue){0};
    settings_apply(&s->settings, s->app.session);
    keep_settings(s);
}

// ---- the other saved games ----
static void see_saves(Ship *s) {                           // reads them, so it blocks for a moment, on a page where nothing moves
    for (int i = 0; i < s->pause.places; i++) if (i != s->settings.place) save_look(&s->pause.saved[i], s->folder, i, s->other, SESSION_SAVE_BYTES);
}
static const char GO_ANYWAY[] = "The game could not be saved. Is the disk full? Choose the other one once more to go there all the same";
static const char OTHER_BUSY[] = "This saved game cannot be read just now. Try again in a moment", NOT_ERASED[] = "This saved game cannot be erased just now. Try again in a moment";
// Once in a frame. The game that is played goes to the disk first, and only when it is there does the other one take its place. Whatever fails, one stays where one is.
static void go_there(Ship *s) {
    App *a = &s->app;
    if (!s->goes_to || app_saving(a)) return;
    if (!s->goes_kept && !cannot_keep(s)) {
        s->goes_kept = true;
        s->goes_failed = a->not_saved;
        keep_game(s);
        return;
    }
    const int to = s->goes_to - 1, from = s->settings.place;
    s->goes_to = 0;
    if (s->goes_kept && a->not_saved != s->goes_failed && !s->goes_anyway) {
        s->goes_anyway = true;                             // whoever chooses it once more knows what is lost
        s->pause.trouble = GO_ANYWAY;
        return;
    }
    set_place(s, to);
    const Loaded loaded = load_game(s);
    if (loaded == LOAD_BUSY || loaded == LOAD_LATER) {     // nothing has changed: the game goes on that was played
        set_place(s, from);
        s->pause.trouble = loaded == LOAD_LATER ? STAYS : OTHER_BUSY;
        return;
    }
    s->goes_anyway = false;
    s->pause.changed = true;                               // settings.txt says it from now on. When the power goes off before that, the next start is in the other one, and both are whole
    s->broken = false;
    begin_with(s, loaded);
    if (!s->paused) go_on(s);
}

static void obey(Ship *s, Wish wish) {
    switch (wish) {
    case WISH_NOTHING: break;
    case WISH_GO_ON: go_on(s); break;
    case WISH_LAST_SAVE: {
        const Loaded loaded = load_game(s);
        if (loaded == LOAD_BUSY) { s->pause.trouble = "The saved game cannot be read just now. Try again in a moment"; break; }
        if (loaded == LOAD_LATER) { s->pause.trouble = STAYS; break; }
        s->pause.trouble = NULL;
        s->has_save = is_there(loaded);
        if (!s->has_save) new_game(s);
        go_on(s);
        say_loaded(s, loaded);
        break;
    }
    case WISH_NEW_GAME:
        if (session_failures(s->app.session) == UINT32_MAX) new_game(s);                    // it never began, so there is nothing to take along
        else session_start_over(s->app.session, plat_random_seed()), clean_hands(s);
        go_on(s);
        break;
    case WISH_SEE_SAVES:
        see_saves(s);
        s->pause.trouble = NULL;
        s->goes_anyway = false;
        pause_open(&s->pause, PAGE_SAVES);
        break;
    case WISH_GO_TO:
        if (s->goes_to || s->pause.pick == s->settings.place || s->pause.pick < 0 || s->pause.pick >= s->pause.places) break;
        s->goes_to = s->pause.pick + 1;
        s->goes_kept = false;
        break;
    case WISH_ERASE:
        if (s->goes_to || s->pause.pick == s->settings.place || s->pause.pick < 0 || s->pause.pick >= s->pause.places) break;                       // never the one that is played
        s->pause.trouble = save_erase(s->folder, s->pause.pick) ? NULL : NOT_ERASED;
        if (!s->pause.trouble) s->settings.game[s->pause.pick] = 0, s->pause.changed = true, plat_log("a saved game was erased, as the player wished");
        see_saves(s);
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

// The save is on the disk, or it is not and the player hears of it. Whoever was about to leave is asked once more.
static void look_at_saving(Ship *s) {
    const App *a = &s->app;
    if (s->before_request >= 0 && plat_file_poll(s->before_request).state != FILE_PENDING) s->before_request = -1;       // its place is free again. How it went does not matter: it is tried until the game itself is kept
    if (a->saved != s->saved) {
        s->saved = a->saved;
        s->has_save = true;
        s->before_bytes = 0;
        s->unsaved = s->warned = false;
        s->pause.trouble = NULL;
        s->other_version = false;
        uint32_t *game = &s->settings.game[s->settings.place];
        if (*game != s->game) *game = s->game, s->pause.changed = true;            // only now, or a crash would leave an old save with a new number
    }
    if (a->not_saved == s->not_saved) return;
    s->not_saved = a->not_saved;
    plat_log("the game could not be saved");
    const bool leaves = s->quits && !s->warned && !s->blind;                                // nobody could read the question
    s->unsaved = true;
    s->pause.trouble = leaves ? LEAVE : NOT_SAVED;
    if (leaves) {
        s->quits = false;
        s->warned = true;
        s->kept_at = a->ticks;
        if (!s->paused) s->paused = true, pause_open(&s->pause, PAGE_PAUSE);
    } else if (!s->paused) {
        session_notice(a->session, NOT_SAVED);
        s->notice_ns = s->last_ns + NOTICE_NS;
    }
}

// What was earned in this frame is kept at once, whether the game is saved or not, and shown when nothing else is.
static void look_at_awards(Ship *s, const ShipInput *in) {
    for (int i; (i = session_earned(s->app.session)) >= 0;)
        if (awards_add(&s->awards, (uint32_t)i) && s->earned_count < AWARDS_WAIT) s->earned[s->earned_count++] = (uint8_t)i;
    if (!s->earned_count) return;
    if (!s->earned_ns) s->earned_ns = in->now_ns;
    const float seconds = (float)((double)(in->now_ns - s->earned_ns) * 1e-9);
    if (seconds >= 4) {
        memmove(s->earned, s->earned + 1, --s->earned_count);
        s->earned_ns = 0;
        return;
    }
    const PauseInput page = {.width = in->width, .height = in->height, .now_ns = in->now_ns};
    award_frame(&s->pause, &s->awards.list[s->earned[0]], seconds, &page, &s->app.over);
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
    if (opens) s->menu_ns = in->now_ns;
    const bool insists = menu && !s->deaf && s->menu_ns && in->now_ns - s->menu_ns >= HOLD_NS;           // a game may have a pause that lets nobody out
    if (!s->own_pause) input.frame.keys &= (uint16_t)~KEY_MENU;
    if (!s->paused && input.pad_gone) {                    // whoever holds nothing any more is not fought on. Also in a game with a pause of its own: it cannot know
        stop_here(s, PAGE_PAUSE);
        tell(s, "The gamepad is gone. Plug it in again, or go on with the keys");
    } else if (!s->paused && s->overlay) stop_here(s, PAGE_PAUSE);
    else if (!s->paused && (insists || (!s->own_pause && (opens || (s->room && !in->focus))))) stop_here(s, PAGE_PAUSE);
    else if (s->paused) {
        s->pause.has_save = s->has_save;
        s->pause.ticks = session_desk(a->session)->tick;
        s->pause.keeps = session_keeps(a->session);
        const PauseInput page = {.events = in->events, .event_count = in->event_count, .mouse_x = in->mouse_x, .mouse_y = in->mouse_y, .width = in->width, .height = in->height, .pressed = in->pressed,
                                 .steer_x = in->steer_x, .steer_y = in->steer_y, .gamepad = (input.frame.keys & KEY_PAD) != 0, .now_ns = in->now_ns};
        if (!s->pause.note && session_hurt(a->session)) s->pause.note = HURT;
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
        const bool waits = s->blind || (s->room && !in->focus);          // a game with a pause of its own, and nobody looks
        s->alpha = app_tick(a, waits ? 0 : app_pace(a, passed), &input.frame);
        look_at_awards(s, in);
        if (session_failures(a->session) >= HOPELESS_TICKS) stop_here(s, PAGE_BROKEN);
        else if (a->ticks - s->kept_at >= KEEP_TICKS) keep_game(s);
        if (session_hurt(a->session) && !s->hurt) tell(s, HURT);
        s->hurt = session_hurt(a->session);                // once in each room
    }
    if (input.quit) s->quits = true;
    if (s->quits) s->goes_to = 0;
    if (s->quits && !s->broken && s->kept_at != UINT32_MAX) {
        if (!s->paused || s->unsaved) keep_game(s);        // else a page has kept it already. Also when the player was told and leaves all the same: there may be room now, and nobody is asked again
        s->kept_at = UINT32_MAX;
    }
    input.save = input.load = false;
    app_update(a, &input);
    look_at_saving(s);
    go_there(s);
    look_for_second(s, in->now_ns);
    keep_settings(s);
    awards_keep(&s->awards);
    s->overlay = steam_frame(&s->awards, in->now_ns);      // it lies over the game from now on, and the next frame stops it
    journal_frame();
    memory_next_frame(&a->memory);
    return !(s->quits && !app_saving(a));
}

// Once is nothing: the driver may have been in the middle of something. After a second it is gone, and with it every picture of this program.
bool ship_card(Ship *s, bool lost, uint64_t now_ns) {
    static const uint64_t GONE_NS = 1000000000;
    if (!lost) {
        if (s->blind) plat_log("the graphics card answers again");
        s->blind = false;
        return true;
    }
    if (!s->blind) {
        s->blind = true;
        s->blind_ns = now_ns;
        char text[400];
        snprintf(text, sizeof text, "the graphics card does not answer: %s", gpu_error());
        plat_log(text);
        if (!s->paused) keep_game(s);
    }
    if (now_ns - s->blind_ns < GONE_NS) return true;
    if (!s->quits) plat_log("the graphics card is lost, so the game ends");
    s->quits = true;                                       // ship_frame keeps the game, and ends when it is kept
    return false;
}
bool ship_kept(const Ship *s) { return s->has_save && !s->unsaved; }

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
    gpu_await();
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
    if (error_is_a_sentence) snprintf(text, sizeof text, "%s", why);
    else snprintf(text, sizeof text, "%s cannot start on this computer: %s", title, why);
    plat_stop_message(title, text);
    plat_shutdown();
    return 1;
}

int ship_main(int argc, char **argv) {
    static const char FOLDER[] = "pack:/game";
    static char maker[136], folder[136];
    static GameAbout about;
    app_about(FOLDER, &about);
    if (argc > 1 && strcmp(argv[1], "--version") == 0) {
        char line[200];
        const int n = snprintf(line, sizeof line, "%s %s\n", about.title, about.version);
        plat_print(line, (size_t)n);
        return 0;
    }
    if (!plat_init(PLAT_SDL3, about.title, about.window[0], about.window[1], true)) return stop(about.title, plat_error());
    plat_fit_window();
    app_save_names(&about, maker, folder);
    plat_name_save_folder(maker, folder);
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
    bool card = true;
    for (;;) {
        const ShipInput in = listen();
        if (!ship_frame(s, &in)) break;
        app_hear(&s->app);
        plat_rumble(s->paused ? 0 : session_rumble(s->app.session));
        if (!draw(s)) plat_sleep_ns(10000000);
        card = ship_card(s, gpu_lost(), in.now_ns);
        plat_cursor(ship_paused(s) ? (PlatCursor)ui_cursor() : CURSOR_ARROW);
    }
    const bool kept = ship_kept(s);
    ship_close(s);
    plat_unlock(lock);
    if (!card) {
        char text[600];
        snprintf(text, sizeof text, "The graphics card stopped answering, so %s had to end. %s\n\nThis happens when the driver of the card is updated or restarted, or when the card is too hot. Start the game again. If it happens often, install the newest driver of your graphics card.",
                 about.title, kept ? "Your game was saved." : "It could not be saved any more, but what was saved before is still there.");
        plat_stop_message(about.title, text);
        return 1;
    }
    return 0;
}
