// A game, tick by tick, exactly as the window plays it: the same Session, the same rules, the same drawing after every tick.
// Only the hands are different.
#include "agent/inner.h"
#include "draw3d/draw3d.h"
#include "text/text.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

enum { ARENA_BYTES = 192 * 1024 * 1024, VIEW_W = 960, VIEW_H = 540, ART_EVERY = 10 };
static Walk W;

// ---- what the game says ----
static void engine_says(const char *text) {                // about something that is not right
    if (W.purpose == FOR_CHECK && strncmp(text, "scenes/", 7) == 0 && strstr(text, " is an own field. Did you mean ")) return;        // check_own_fields says it with its line
    const char *missing_end = strncmp(text, "there is no ", 12) == 0 ? strstr(text, "' in assets/") : NULL;
    if (missing_end) {
        char what[ASSET_NAME + 16];
        snprintf(what, sizeof what, "%.*s", (int)(missing_end + 1 - text - 12), text + 12);
        if (strstr(W.missing, what)) return;
    }
    const bool model = strncmp(text, "there is no model '", 19) == 0, elsewhere = W.purpose != FOR_CHECK;
    const char *cook = elsewhere && strstr(text, "not cooked yet") ? ". `qge check` cooks" : elsewhere && strncmp(text, "nobody knows how long", 21) == 0 ? ". `qge check` looks into the models" : "";
    warning("%s%s%s", text, cook, model ? ". Without a file there are box, sphere, cylinder, cone, capsule, plane and wedge" : "");
}

static void on_log(const char *text) {
    if (W.quiet || W.purpose == FOR_STATE) return;
    if (strncmp(text, "qge: ", 5) == 0) { engine_says(text + 5); return; }
    if (W.purpose == FOR_SHOT) return;
    for (const char *at = text, *end; at; at = *end ? end + 1 : NULL) {                 // a table drawn with letters stays one
        end = strchr(at, '\n');
        if (!end) end = at + strlen(at);
        if (W.running) say("tick %u: %.*s", W.tick, (int)(end - at), at);
        else say("loading: %.*s", (int)(end - at), at);
    }
}

static void say_wide(const char *file, int bytes) {
    mistake("%.*s:1: this file is UTF-16, and QGE reads UTF-8. In PowerShell: (Get-Content \"%.*s\") | Set-Content \"%.*s\" -Encoding utf8", bytes, file, bytes, file, bytes, file);
}
bool is_wide(const char *file, const char *text, size_t bytes) {
    if (bytes < 2 || (memcmp(text, "\xFF\xFE", 2) != 0 && memcmp(text, "\xFE\xFF", 2) != 0)) return false;
    say_wide(file, (int)strlen(file));
    return true;
}

void say_game_error(const char *text) {
    static const char NIL[] = "Does new_state() give it a first value?", NIL_IN_ROOM[] = "Does new_state(), or on_spawn of its kind, give it a first value?";
    static const char NOBODY[] = "Something is not there: qge.find and qge.nearest give nil when there is nobody";
    static const struct { const char *part, *advice; } REPAIRS[] = {
        {"variable 'print' not declared", "Use qge.log(text)"},
        {"variable 'os' not declared", "There is no clock: count ticks in state, 60 are a second"},
        {"variable 'io' not declared", "There are no files: put data into a .lua file and require it"},
        {"not declared", "Write `local` in front of it where it is first used, or keep it in state"},
        {"arithmetic on a nil value (field", NIL},
        {"compare number with nil", NIL},
        {"compare nil with number", NIL},
        {"index a nil value\n", NOBODY},
        {"must be a thing, got a nil", NOBODY},
        {"call a nil value (method", "`qge api` lists what a thing can do"},
        {"(field 'random')", "Use qge.random(n)"},
        {"main.lua must return a table", "Its last line is `return game`"},
        {"main.lua: function", "A game needs new_state, on_start, on_tick and on_draw, also when they do nothing, and with game.stamps on_stamp"},
    };
    const char *end = strchr(text, '\n'), *advice = NULL;
    if (!end) end = text + strlen(text);
    static const char *const MARKS[] = {".lua:1: unexpected symbol near '<\\255>'", ".lua:1: unexpected symbol near '<\\254>'"};
    for (int i = 0; i < 2; i++) {
        const char *found = strstr(text, MARKS[i]);
        if (found && found < end) { say_wide(text, (int)(found + 4 - text)); return; }
    }
    for (size_t i = 0; i < sizeof REPAIRS / sizeof *REPAIRS && !advice; i++) {
        const char *found = strstr(text, REPAIRS[i].part);
        if (found && found < end) advice = REPAIRS[i].advice;    // a part that ends with \n: nothing more is known about it
    }
    if (advice == NIL && W.app.session && session_has_room(W.app.session)) advice = NIL_IN_ROOM;
    char trace[1024] = "", where[256] = "";
    size_t used = 0;
    for (const char *at = end; *at; at = end) {            // "\n  at main.lua:13 in field 'hit'". The place of the mistake itself is known already
        end = at + 1 + strcspn(at + 1, "\n");
        const char *place = at + 6, *line = memchr(text, ':', strcspn(text, "\n"));
        size_t n = line ? (size_t)(line - text) + 1 + strspn(line + 1, "0123456789") : 0;
        if (n && strncmp(place, text, n) == 0 && (place[n] == '\n' || !place[n])) continue;
        if (used + (size_t)(end - at) < sizeof trace) { memcpy(trace + used, at, (size_t)(end - at)); trace[used += (size_t)(end - at)] = 0; }
    }
    if (strncmp(text, "state.", 6) == 0) {                 // the state cannot be saved, or on_draw changed it
        char field[64];
        size_t n = 6 + strcspn(text + 6, " \n"), first = n;
        while (first > 6 && text[first - 1] != '.') first--;
        snprintf(field, sizeof field, "%.*s", (int)(n - first), text + first);
        field[strcspn(field, "[")] = 0;
        scan_assigned(W.app.scripts, W.app.script_count, field, where, sizeof where);
    }
    mistake("%.*s%s%s%s%s%s", (int)strcspn(text, "\n"), text, advice ? ". " : "", advice ? advice : "", *where ? ". It is set in " : "", where, trace);
}

static bool stopped(Walk *w) {
    say_game_error(session_error(w->app.session));
    return false;
}

// ---- opening ----
// The names in one folder. Less than 0: there are more than fit, and it is said. A folder that is not there has none.
static int64_t names_in(const Path *folder, const char *shown, const char *ending, char *names, size_t cap) {
    const int64_t bytes = plat_list_files(folder->text, ending, names, cap);
    if (bytes >= 0) return bytes;
    names[0] = 0;
    if (!plat_is_folder(folder->text)) return 0;
    mistake("%s: there are more %s files than QGE can list: their names together may have %u bytes. Move some of them away, or make the names shorter", shown, ending, (uint32_t)cap - 1);
    return -1;
}

// The engine takes as many files as it has places for, and says nothing about the others. Whoever looks for them in vain has to know.
bool walk_fits(const Options *o) {
    static const struct { const char *folder, *shown, *ending; uint32_t files, bytes; } LISTS[] = {
        {"/scenes", "scenes", ".scene", SESSION_SCENES, SCENE_NAMES_BYTES - 1},
        {"/.qge/cooked/models", "assets/models", ".blob", MODELS_3D, 128 * 1024 - 1},    // ART_NAMES in src/session/art.c
        {"/.qge/cooked/images", "assets/images", ".blob", IMAGES_3D, 128 * 1024 - 1},
    };
    static char names[256 * 1024];
    const uint32_t before = mistakes();
    for (size_t i = 0; i < sizeof LISTS / sizeof *LISTS; i++) {
        const Path folder = path_join(o->folder, LISTS[i].folder, "");
        const int64_t bytes = names_in(&folder, LISTS[i].shown, LISTS[i].ending, names, sizeof names);
        const size_t ending = i ? strlen(LISTS[i].ending) : 0;                          // a scene is remembered with its ending
        uint32_t files = 0;
        for (const char *at = names, *end; (end = strchr(at, '\n')) != NULL; at = end + 1, files++)
            if ((size_t)(end - at) - ending >= ASSET_NAME) mistake("%s/%.*s: this name is too long. %d letters are the most", LISTS[i].shown, (int)((size_t)(end - at) - ending), at, i ? ASSET_NAME - 1 : ASSET_NAME - 7);
        if (files > LISTS[i].files || bytes > LISTS[i].bytes)
            mistake("%s has %u files, with %u bytes of names, and the game does not see all of them: %u files and %u bytes are the most", LISTS[i].shown, files, (uint32_t)bytes, LISTS[i].files, LISTS[i].bytes);
    }
    return mistakes() == before;
}

void walk_close(Walk *w) {
    bot_close(w);
    text_init(&w->arena, "", 0);                           // refused, which makes it forget the font in the block that app_close gives back
    app_close(&w->app);
    free(w->block);
    plat_log_into(NULL);
}

Walk *walk_open(const Options *o, WalkFor purpose) {
    Walk *w = &W;
    memset(w, 0, sizeof *w);
    w->o = o;
    w->purpose = purpose;
    w->seed = o->seed;
    plat_log_into(on_log);
    if (!plat_init(PLAT_NULL, "QGE", VIEW_W, VIEW_H, true)) { mistake("%s", plat_error()); plat_log_into(NULL); return NULL; }
    if (purpose != FOR_CHECK && !walk_fits(o)) { walk_close(w); return NULL; }         // `check` has to cook before it counts
    w->loaded = app_open(&w->app, o->folder);
    if (!w->loaded && purpose != FOR_CHECK) {              // `check` says more about it
        say_game_error(app_error());
        walk_close(w);
        return NULL;
    }
    w->block = malloc(ARENA_BYTES);                        // not plat_allocate: that brings in every page, and most commands need few of them
    w->arena = arena_make(w->block, w->block ? ARENA_BYTES : 0);
    w->scratch = arena_push(&w->arena, SCRATCH_BYTES, 16);
    w->frames = arena_push(&w->arena, FRAMES_KEPT * sizeof *w->frames, 16);
    w->lines = arena_push(&w->arena, INPUT_LINES * sizeof *w->lines, 16);
    if (!w->scratch || !w->frames || !w->lines || !look_open(&w->look, &w->arena)) {
        mistake("not enough memory");
        walk_close(w);
        return NULL;
    }
    return w;
}

bool walk_graphics(Walk *w, bool draw) {
    const size_t before = w->app.clips_bytes;
    w->app.writes_clips = w->purpose == FOR_CHECK;         // it cooks, so new models come with it. The others only read, or a recording would change under their hands
    if (app_open_graphics(&w->app, draw ? GPU_OFFSCREEN : GPU_NULL, NULL)) {
        if (w->app.clips_bytes != before) say("clips.txt was written: how long each animation of assets/models is");
        return true;
    }
    if (!draw) mistake("%s", app_error());
    return false;
}

// ---- hands ----
static bool take_input(Walk *w, const Path *file, bool bot);

// What --input and --bot say is meant as seen from here, or from inside of the game, or from its folder tests.
static bool find_input(Walk *w, const char *file, bool bot) {
    const char *const places[] = {"", w->o->folder, w->o->folder}, *const between[] = {"", "/", "/tests/"};
    for (int i = 0; i < 3; i++) {
        const Path p = path_join(places[i], between[i], file);
        if (!p.text[0] || plat_file_size(p.text) < 0) continue;
        if (w->purpose == FOR_STATE || w->purpose == FOR_SHOT) say("played by %s", p.text);               // `play` says it in its last line
        return take_input(w, &p, bot);
    }
    mistake("%s: there is no such file, neither here nor in %s", file, w->o->folder);
    return false;
}

static char *read_input(Walk *w, const Path *file, size_t *bytes) {
    const int64_t size = plat_file_size(file->text);
    snprintf(w->name, sizeof w->name, "%s", file->text);
    char *text = size >= 0 && size < REPLAY_BYTES ? arena_push(&w->arena, (size_t)size + 1, 16) : NULL;
    const int64_t n = text ? plat_read_file(file->text, text, (size_t)size) : -1;
    if (n < 0) { mistake("%s: this file cannot be read, or it is too large", file->text); return NULL; }
    text[n] = 0;
    if (is_wide(w->name, text, (size_t)n)) return NULL;
    *bytes = (size_t)n;
    return text;
}

static bool fits_game(const Walk *w, const InputLine *l, char *why) {
    if (l->act != ACT_AIM || !w->loaded || session_has_room(w->app.session)) return true;
    snprintf(why, WHY_BYTES, "this game has no room, so nothing in it is aimed at. On a desk there is mouse");
    return false;
}

static int shown_words(const InputLine *l) { return l->words_bytes < 60 ? (int)l->words_bytes : 60; }
static bool read_script(Walk *w, const char *text, size_t bytes) {
    InputReader r = {.at = text, .end = text + bytes};
    InputLine line;
    char why[WHY_BYTES];
    uint32_t before = mistakes();
    w->line_count = w->last = 0;
    while (input_next(&r, &line, why)) {
        if (line.act == ACT_NONE) mistake("%s:%u: %s", w->name, line.line, why);
        else if (w->line_count == INPUT_LINES) { mistake("%s:%u: the script is too long: more than %d lines", w->name, line.line, INPUT_LINES); break; }
        else w->lines[w->line_count++] = line;
        if (line.act != ACT_NONE && input_last_tick(&line) > w->last) w->last = input_last_tick(&line);
    }
    if (mistakes() == before && w->line_count == 0) mistake("%s: there is nothing in this script", w->name);
    if (mistakes() != before) return false;
    hand_start(&w->hand);                                  // once without the game: a hand cannot do two things at the same time
    for (uint32_t tick = 1, i = 0; tick <= w->last; tick++) {
        while (i < w->line_count && w->lines[i].tick <= tick) {
            if (!fits_game(w, &w->lines[i], why) || !hand_do(&w->hand, &w->lines[i], tick, why)) mistake("%s:%u: %.*s: %s", w->name, w->lines[i].line, shown_words(&w->lines[i]), w->lines[i].words, why);
            i++;
        }
        hand_frame(&w->hand, NULL, tick);
    }
    return mistakes() == before;
}

static bool is_lua(const char *file) {
    const size_t n = strlen(file);
    return n > 4 && strcmp(file + n - 4, ".lua") == 0;
}

bool walk_hands(Walk *w, const char *input, const char *bot) {
    w->hands = HANDS_NOBODY;                               // nobody has no lines either, whoever played before
    w->helps = false;
    w->name[0] = 0;
    w->line_count = w->next_line = w->last = 0;
    if (!input && !bot) return true;
    if (find_input(w, input ? input : bot, bot || is_lua(input))) return true;           // --input takes a bot too
    if (w->helps) mistake("%s: this file returns a table, so it only has something for the bots that require it. A bot ends with: return function(state, tick) ... end", w->name);
    return false;
}

static bool take_input(Walk *w, const Path *file, bool bot) {
    size_t n = 0;
    const char *text = read_input(w, file, &n);
    if (!text) return false;
    if (bot) {
        w->hands = HANDS_BOT;
        w->last = w->o->ticks == NOT_GIVEN ? 36000 : w->o->ticks;
        return bot_open(w, w->name, text, n);
    }
    if (n >= 4 && memcmp(text, "QGER", 4) == 0) {
        w->hands = HANDS_REPLAY;
        w->replay = (const uint8_t *)text;
        w->replay_bytes = n;
        w->last = NOT_GIVEN;                               // its end is known when it is reached
        return true;
    }
    w->hands = HANDS_SCRIPT;
    if (n > INPUT_BYTES) { mistake("%s: the script is larger than 1 MiB", w->name); return false; }
    return read_script(w, text, n);
}

int64_t walk_tests(const Options *o, char names[TEST_NAMES]) {
    const Path folder = path_join(o->folder, "/tests", "");
    const int64_t scripts = names_in(&folder, folder.text, ".play", names, TEST_NAMES);
    if (scripts < 0) return -1;
    const int64_t bots = names_in(&folder, folder.text, ".lua", names + scripts, TEST_NAMES - (size_t)scripts);
    return bots < 0 ? -1 : scripts + bots;
}
bool walk_test(Walk *w, const char *name) {                // this file and no other: one with the same name may lie where the command was called
    const Path file = path_join(w->o->folder, "/tests/", name);
    walk_hands(w, NULL, NULL);
    return take_input(w, &file, is_lua(name));
}

bool walk_to(Walk *w, uint32_t tick) {
    if (tick == NOT_GIVEN) {
        if (w->hands == HANDS_NOBODY) w->last = 60;
        return true;
    }
    if (w->o->sheet) {                                     // many pictures: it shows those there are
        if (w->hands != HANDS_SCRIPT || tick < w->last) w->last = tick;
        return true;
    }
    if (w->hands == HANDS_SCRIPT && tick > w->last) {
        mistake("%s is over after tick %u, and tick %u was asked for. The line `%u end` makes it longer", w->name, w->last, tick, tick);
        return false;
    }
    w->last = tick;
    w->must_reach = true;
    return true;
}

// The lines of this tick go to the hand. What they expect is looked at after the tick.
static bool take_lines(Walk *w, uint32_t tick) {
    char why[WHY_BYTES];
    if (w->hands == HANDS_BOT) {                           // it is asked when its hand is free: not during a drag, nor in the tick in which a click or key comes up again
        w->line_count = w->next_line = 0;
        if (tick > 0 && !w->hand.drag_ticks && !w->hand.tapped_before && !bot_ask(w, tick)) return false;
    }
    w->first_line = w->next_line;
    for (; w->next_line < w->line_count && w->lines[w->next_line].tick <= tick; w->next_line++) {
        const InputLine *l = &w->lines[w->next_line];
        if (tick == 0 || (fits_game(w, l, why) && hand_do(&w->hand, l, tick, why))) continue;
        mistake("%s: in tick %u it said \"%.*s\": %s", w->name, tick, shown_words(l), l->words, why);        // only a bot comes here, a script was tried before
        return false;
    }
    return true;
}

// ---- walking ----
bool walk_tries_all(const Walk *w) { return w->purpose != FOR_PLAY || w->o->all || w->tick <= WHOLE_TICKS; }

static bool expects(const Walk *w) {                       // it may ask for what is drawn now
    for (uint32_t i = w->first_line; i < w->next_line; i++)
        if (w->lines[i].act == ACT_EXPECT) return true;
    return false;
}

static bool visit(Walk *w) {
    App *a = &w->app;
    const bool drawn = walk_tries_all(w) || w->o->words || w->tick % 60 == 0 || expects(w);            // a long game: once in a second is enough to find a mistake in on_draw
    if (drawn) session_draw(a->session, 1, plat_view(VIEW_W, VIEW_H), VIEW_W, VIEW_H, w->frame.cursor_x, w->frame.cursor_y, &a->desk, &a->lens);
    if (*session_error(a->session)) return stopped(w);     // on_draw has a mistake, and a player would see it now
    if (a->room && drawn && w->purpose != FOR_SHOT && w->tick % ART_EVERY == 0) session_draw_room(a->session, 1, a->room, a->art, VIEW_W, VIEW_H);       // says which models and images nobody has
    switch (w->purpose) {
    case FOR_CHECK: return true;
    case FOR_PLAY: return play_visit(w);
    case FOR_STATE: return state_visit(w);
    case FOR_SHOT: return shot_visit(w);
    }
    return true;
}

// What survives_reload plays again: the input of every tick, and how each part of it began.
static void keep_start(Walk *w, uint64_t seed, const void *save, size_t save_bytes) {
    w->parts_full |= w->part_count == PARTS_KEPT;
    if (!w->parts_full && w->kept == w->tick) w->parts[w->part_count++] = (WalkPart){seed, save, save_bytes, w->tick};
}
static void keep_frame(Walk *w) {
    if (walk_tries_all(w) && w->kept + 1 == w->tick && w->kept < FRAMES_KEPT && !w->parts_full) w->frames[w->kept++] = w->frame;             // without a gap
}

// One tick of the game, with a clock next to it for --times.
static bool step(Walk *w) {
    const uint64_t before = w->times ? plat_now_ns() : 0;
    const bool ok = w->app.rules.step(w->app.session, &w->frame);
    if (!w->times) return ok;
    const float ms = (float)(plat_now_ns() - before) * 1e-6f;
    const uint32_t hundredths = ms < 100 ? (uint32_t)(ms * 100) : TIMES - 1;
    w->times[hundredths < TIMES ? hundredths : TIMES - 1]++;
    w->timed++;
    if (ms > w->slowest) {
        w->slowest = ms;
        w->slowest_tick = w->tick;
        memcpy(w->slowest_name, w->name, sizeof w->name);
    }
    return ok;
}

// A replay goes through sim's own reader, which compares the state with the recording every second. These rules are the game's, and the visitor sees each tick.
static void replay_init(void *state, uint64_t seed) { Walk *w = state; w->part_seed = seed; w->app.rules.init(w->app.session, seed); }
static size_t replay_save(void *state, void *dst, size_t cap) { Walk *w = state; return w->app.rules.save(w->app.session, dst, cap); }
static uint32_t replay_sections(void *state, SimSection out[SIM_MAX_SECTIONS]) { Walk *w = state; return w->app.rules.sections(w->app.session, out); }
static bool replay_load(void *state, const void *src, size_t len) {
    Walk *w = state;
    keep_start(w, w->part_seed, src, len);                 // it lies in the file, which stays
    return w->app.rules.load(w->app.session, src, len) && (w->tick > 0 || visit(w));
}
static bool replay_step(void *state, const InputFrame *in) {
    Walk *w = state;
    if (w->enough || w->tick == w->last) { w->enough = true; return false; }
    w->tick++;
    w->frame = *in;
    keep_frame(w);
    if (!step(w)) return stopped(w);
    return visit(w);
}
static bool run_replay(Walk *w) {
    const SimRules rules = {.state = w, .init = replay_init, .step = replay_step, .save = replay_save, .load = replay_load, .sections = replay_sections};
    uint32_t before = mistakes();
    ReplayResult r = replay_verify(w->replay, w->replay_bytes, &rules);
    if (mistakes() != before) return false;
    if (r.ok && w->must_reach && w->tick < w->last) {
        mistake("%s is over after tick %u, and tick %u was asked for", w->name, w->tick, w->last);
        return false;
    }
    if (w->enough || r.ok) return true;
    mistake("%s: %s. Was it recorded with other scripts than those of today?", w->name, r.message);
    return false;
}

// Those of the script, and then those of the command, which so has the last word.
static bool take_sets(Walk *w) {
    w->set_count = 0;
    for (uint32_t i = 0; i < w->line_count + w->o->set_count; i++) {
        const bool of_script = i < w->line_count;
        if (of_script && (w->hands != HANDS_SCRIPT || w->lines[i].act != ACT_SET)) continue;
        if (w->set_count == SCRIPT_SETS) { mistake("there are more than %d values to set", SCRIPT_SETS); return false; }
        w->sets[w->set_count++] = of_script ? w->lines[i].set : w->o->sets[i - w->line_count];
    }
    session_set_first(w->app.session, w->sets, w->set_count);
    return true;
}

bool walk_run(Walk *w) {
    App *a = &w->app;
    w->tick = w->first_line = w->next_line = w->expected = w->missed = w->kept = w->part_count = 0;
    w->enough = w->finished = w->parts_full = false;
    w->running = true;
    w->frame = (InputFrame){.cursor_x = CANVAS_W / 2 * 16, .cursor_y = CANVAS_H / 2 * 16};
    if (w->hands == HANDS_REPLAY) {
        if (w->o->set_count) { mistake("%s: a recording knows what was set when it was made. --set is for scripts, bots and nobody", w->name); return false; }
        session_set_first(a->session, NULL, 0);
        return run_replay(w);
    }
    if (!take_sets(w)) return false;
    if (!session_start(a->session, w->seed)) return stopped(w);
    keep_start(w, w->seed, NULL, 0);
    hand_start(&w->hand);
    if (w->writer.buf) replay_segment(&w->writer, &a->rules, w->seed);
    if (!take_lines(w, 0) || !visit(w)) return false;
    while (w->tick < w->last && !w->enough) {
        if (!take_lines(w, w->tick + 1)) return false;
        w->frame = hand_frame(&w->hand, session_has_room(a->session) ? session_world(a->session) : NULL, w->tick + 1);
        w->tick++;
        keep_frame(w);
        if (!step(w)) return stopped(w);
        if (w->writer.buf) replay_tick(&w->writer, &a->rules, &w->frame);
        if (!visit(w)) return false;
        if (w->finished && w->must_reach && w->tick < w->last) {
            mistake("%s said \"end\" in tick %u, and tick %u was asked for", w->name, w->tick, w->last);
            return false;
        }
        if (w->finished) return true;
    }
    return true;
}

// ---- saving, reloading, loading ----
// A game that begins as a part of a recording did: these are the rules of its session, only the start is another one.
typedef struct { SimRules rules; const WalkPart *part; const App *app; } Started;
static void started_init(void *state, uint64_t seed) {
    Started *s = state;
    s->rules.init(s->rules.state, seed);
    if (s->part->save) s->rules.load(s->rules.state, s->part->save, s->part->save_bytes);                 // it has worked once
}
static bool started_step(void *state, const InputFrame *in) { Started *s = state; return s->rules.step(s->rules.state, in); }
static size_t started_save(void *state, void *dst, size_t cap) { Started *s = state; return s->rules.save(s->rules.state, dst, cap); }
static bool started_load(void *state, const void *src, size_t len) { Started *s = state; return s->rules.load(s->rules.state, src, len); }
static uint32_t started_sections(void *state, SimSection out[SIM_MAX_SECTIONS]) { Started *s = state; return s->rules.sections(s->rules.state, out); }
static bool started_reload(void *state) { Started *s = state; return session_load_scripts(s->rules.state, s->app->scripts, s->app->script_count); }
static SimRules started_rules(Started *s) {
    return (SimRules){.state = s, .init = started_init, .step = started_step, .save = started_save, .load = started_load, .sections = started_sections};
}

bool survives_reload(Walk *w, char why[WHY_BYTES]) {
    why[0] = 0;
    void *memory = plat_allocate(session_bytes());
    Session *second = memory ? session_create(memory, session_bytes(), w->seed, plat_log) : NULL;
    if (!second) { snprintf(why, WHY_BYTES, "not enough memory for a second game"); plat_free(memory); return false; }
    session_copy_scenes(second, w->app.session);
    session_set_clips(second, w->app.clips, w->app.clips_bytes);
    if (w->hands != HANDS_REPLAY) session_set_first(second, w->sets, w->set_count);
    w->quiet = true;                                       // it was all said before
    bool ok = true;
    for (uint32_t i = 0; i < w->part_count && ok; i++) {
        const uint32_t first = w->parts[i].first, end = i + 1 < w->part_count ? w->parts[i + 1].first : w->kept;
        Started a = {w->app.rules, &w->parts[i], &w->app}, b = {session_rules(second), &w->parts[i], &w->app};
        const SimRules straight = started_rules(&a), reloaded = started_rules(&b);
        const HiddenStateTest test = {.straight = &straight, .reloaded = &reloaded, .reload = started_reload, .buffer = w->scratch, .buffer_bytes = SCRATCH_BYTES};
        why[0] = 0;
        ok = started_reload(&b) && started_reload(&a) && script_hidden_state(&test, w->parts[i].seed, w->frames + first, end - first, end - first < 300 ? 10 : 60, why, WHY_BYTES);
        if (!ok && *session_error(second)) {               // the second game stopped. What stopped it says more than that it did
            if (w->tick == 0) snprintf(why, WHY_BYTES, "a second game does not start: %s", session_error(second));
            else snprintf(why, WHY_BYTES, "it stops with %.*s", (int)strcspn(session_error(second), "\n"), session_error(second));
        }
        else if (!ok && !why[0]) {                         // the first one could not take its own files again
            const char *wrong = session_error(w->app.session);
            snprintf(why, WHY_BYTES, "its files do not load a second time while it runs: %.*s", (int)strcspn(wrong, "\n"), wrong);
        } else if (!ok && *session_refused(second)) {      // or it could not be saved or loaded, and then the scripts know why
            const size_t bytes = strlen(why);
            snprintf(why + bytes, WHY_BYTES - bytes, ": %.*s", (int)strcspn(session_refused(second), "\n"), session_refused(second));
        }
        const size_t used = strlen(why);
        if (!ok && first) snprintf(why + used, WHY_BYTES - used, ". These ticks count from tick %u of the recording", first);
    }
    session_destroy(second);
    plat_free(memory);
    w->quiet = false;
    return ok;
}
