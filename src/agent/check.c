// `qge check`: everything that can be known to be wrong without playing far, all of it at once.
#include "agent/inner.h"
#include <stdio.h>
#include <string.h>

enum { CHECK_TICKS = 60 };

static const char *no_reason(void *ctx) { (void)ctx; return ""; }
static void no_log(void *ctx, const char *text) { (void)ctx; (void)text; }

// Each file by itself, because the game stops at the first one that cannot be read.
static void check_files(Walk *w) {
    static const ScriptHost HOST = {.log = no_log, .why = no_reason};                   // nothing runs, so nothing is ever called
    App *a = &w->app;
    size_t start = w->arena.pos;
    void *memory = arena_push(&w->arena, SCRIPT_MEMORY, 64);
    Script *s = memory ? script_create(memory, SCRIPT_MEMORY, 1, &HOST) : NULL;
    for (uint32_t i = 0; i < a->script_count && s; i++) {
        int64_t size = plat_file_size(path_join(w->o->folder, "/", a->scripts[i].name).text);
        if (size > SCRIPT_BYTES) mistake("%s:1: this file has %lld bytes, and %d is the most. Move a part of it into another file and require that", a->scripts[i].name, (long long)size, SCRIPT_BYTES);
        else if (!script_check(s, &a->scripts[i])) say_game_error(script_error(s));
    }
    if (s) script_destroy(s);
    arena_pop_to(&w->arena, start);
}

// Pictures, models and sounds go through the cook tool in a process of its own, as the editor does it.
static void check_assets(Walk *w) {
    Path from = path_join(w->o->folder, "/assets", ""), to = path_join(w->o->folder, "/.qge/cooked", "");
    if (!plat_is_folder(from.text)) return;
    const char *const words[] = {plat_exe_path(), "cook", from.text, to.text, NULL};
    int code = 1;
    if (!plat_run(words)) { mistake("the assets were not looked at: %s", plat_error()); return; }
    while (plat_run_poll(&code, w->scratch, SCRATCH_BYTES) == RUN_BUSY) plat_sleep_ns(2000000);
    uint32_t before = mistakes();
    for (char *at = w->scratch, *end; *at; at = end) {
        end = at + strcspn(at, "\r\n");
        while (*end == '\r' || *end == '\n') *end++ = 0;
        if (strncmp(at, "ERROR ", 6) == 0) mistake("assets/%s", at + 6);
        else if (strncmp(at, "WARNING ", 8) == 0) warning("assets/%s", at + 8);
    }
    if (code != 0 && mistakes() == before) mistake("the assets cannot be used, and nobody says why");
}

// ---- scenes ----
static uint32_t line_of(const char *text, const char *end, const char *key, const char *value) {      // the first "key = value" in a scene file
    uint32_t line = 1;
    for (const char *at = text; at < end; line++) {
        const char *stop = memchr(at, '\n', (size_t)(end - at));
        if (!stop) stop = end;
        while (at < stop && (*at == ' ' || *at == '\t')) at++;
        const char *equals = memchr(at, '=', (size_t)(stop - at));
        if (equals && (size_t)(equals - at) >= strlen(key) && memcmp(at, key, strlen(key)) == 0) {
            const char *from = equals + 1, *to = stop;
            while (from < to && *from == ' ') from++;
            while (to > from && (to[-1] == ' ' || to[-1] == '\r')) to--;
            if ((size_t)(to - from) == strlen(value) && memcmp(from, value, strlen(value)) == 0) return line;
        }
        at = stop + 1;
    }
    return 1;
}

static bool in_word(char c) { return c == '_' || (c >= '0' && c <= '9') || (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z'); }
static bool in_a_script(const Walk *w, const char *word) {
    const size_t n = strlen(word);
    for (uint32_t i = 0; i < w->app.script_count; i++) {
        const char *text = w->app.scripts[i].text, *end = text + w->app.scripts[i].len;
        for (const char *at = text; at + n <= end; at++) {
            if (memcmp(at, word, n) == 0 && (at == text || !in_word(at[-1])) && (at + n == end || !in_word(at[n]))) return true;
        }
    }
    return false;
}
// `solidd = yes` is a field of the thing's own and allowed. The engine remarks on it when the room is entered; here it is said for all
// rooms, with the line. The settings of a room have a fixed meaning, and one that is nearly right does nothing: that is a mistake.
static void check_own_fields(const Walk *w, const World *room, uint32_t id, const char *name, const char *text, const char *end) {
    const PropTable *table = id ? &THING_TABLE : &SCENE_TABLE;
    OwnField own;
    for (uint32_t n = 0; world_own(room, id, n, &own); n++) {
        const size_t bytes = strlen(own.name);
        for (uint32_t p = 0; p < table->count; p++) {
            const char *right = table->props[p].name;
            const size_t n_right = strlen(right);
            if (n_right < 5 || word_distance(own.name, bytes, right, n_right) != 1 || (bytes == n_right + 1 && memcmp(own.name, right, n_right) == 0)) continue;
            const uint32_t line = line_of(text, end, own.name, own.value);
            if (!id) mistake("scenes/%s:%u: a room has no %s. Did you mean %s?", name, line, own.name, right);
            else if (!in_a_script(w, own.name)) warning("scenes/%s:%u: a thing has no %s. Did you mean %s?", name, line, own.name, right);      // else the game knows this name
            break;
        }
    }
}

// Every scene file is read, also those that the game opens much later. `kinds`: "\nhero\nimp\n", or NULL when main.lua does not load.
static uint32_t check_scenes(Walk *w, const char *kinds) {
    const size_t start = w->arena.pos;
    World *room = arena_push(&w->arena, sizeof *room, 16);
    void *work_memory = arena_push(&w->arena, world_work_bytes(), 16);
    char *text = arena_push(&w->arena, SESSION_SCENE_BYTES, 16);
    WorldWork *work = work_memory ? world_work_init(work_memory, world_work_bytes()) : NULL;
    if (!room || !work || !text) { mistake("not enough memory for the scenes"); arena_pop_to(&w->arena, start); return 0; }
    for (uint32_t i = 0; i < w->app.scene_count; i++) {
        const char *name = w->app.scenes[i];
        SceneError error;
        const int64_t bytes = plat_read_file(path_join(w->o->folder, "/scenes/", name).text, text, SESSION_SCENE_BYTES);
        if (bytes < 0) { mistake("scenes/%s: %s", name, plat_error()); continue; }
        world_init(room);
        if (!scene_read(room, work, text, (size_t)bytes, &error)) { mistake("scenes/%s:%u: %s", name, error.line, error.message); continue; }
        for (uint32_t k = 0; k <= room->count; k++) check_own_fields(w, room, k ? room->things[k - 1].id : 0, name, text, text + bytes);
        for (uint32_t k = 0; k < room->count && kinds; k++) {
            char wanted[THING_NAME + 3];
            const char *kind = room->things[k].kind;
            snprintf(wanted, sizeof wanted, "\n%s\n", kind);
            if (!kind[0] || strstr(kinds, wanted)) continue;
            Nearest near;
            nearest_start(&near, kind, strlen(kind));
            for (uint32_t n = 0; session_kind_name(w->app.session, n); n++) nearest_try(&near, session_kind_name(w->app.session, n), strlen(session_kind_name(w->app.session, n)));
            const char *found = nearest_found(&near);
            mistake("scenes/%s:%u: game.kinds in main.lua has no \"%s\"%s%s%s", name, line_of(text, text + bytes, "kind", kind), kind, found ? ". Did you mean \"" : "", found ? found : "", found ? "\"?" : "");
        }
    }
    arena_pop_to(&w->arena, start);
    return w->app.scene_count;
}

// ---- names for scan.c: "\npaper\ncard\n" ----
typedef struct { char text[SCRIPT_MAX_KINDS * (THING_NAME + 1) + 2]; size_t used; } NameList;
static void name_add(NameList *l, const char *name) {
    if (!l->used) l->text[l->used++] = '\n';
    const int n = snprintf(l->text + l->used, sizeof l->text - l->used, "%s\n", name);
    if (n > 0 && (size_t)n < sizeof l->text - l->used) l->used += (size_t)n;
    else l->text[l->used] = 0;
}

static uint32_t check_tests(Walk *w) {
    char names[16 * 1024];
    uint32_t count = 0;
    if (walk_tests(w->o, names, sizeof names) <= 0) return 0;
    size_t start = w->arena.pos;
    for (char *at = names, *end; (end = strchr(at, '\n')) != NULL; at = end + 1, count++) {
        *end = 0;
        if (!w->loaded && strcmp(at + strlen(at) - 4, ".lua") == 0) continue;            // a bot needs the files of the game, and what is wrong in those was said
        walk_test(w, at);
        bot_close(w);
        arena_pop_to(&w->arena, start);
    }
    walk_hands(w, NULL, NULL);
    return count;
}

int check_command(const Options *o) {
    Walk *w = walk_open(o, FOR_CHECK);
    if (!w) return end_fail("the game does not load");
    App *a = &w->app;
    char why[WHY_BYTES];
    if (!w->loaded) check_files(w);
    if (!w->loaded && mistakes() == 0) say_game_error(app_error());
    static NameList docs, kinds, scenes, sounds;
    static char blobs[4096];
    docs = kinds = scenes = sounds = (NameList){.text = "\n"};
    if (plat_list_files("pack:/assets/sounds", ".blob", blobs, sizeof blobs) < 0) blobs[0] = 0;
    for (char *at = blobs, *end; (end = strstr(at, ".blob\n")) != NULL; at = end + 6) *end = 0, name_add(&sounds, at);
    for (uint32_t i = 0; i < session_docs(a->session)->doc_count; i++) name_add(&docs, session_docs(a->session)->docs[i].name);
    for (uint32_t i = 0; session_kind_name(a->session, i); i++) name_add(&kinds, session_kind_name(a->session, i));
    for (uint32_t i = 0; i < a->scene_count; i++) {
        char name[ASSET_NAME];
        snprintf(name, sizeof name, "%.*s", (int)strcspn(a->scenes[i], "."), a->scenes[i]);
        name_add(&scenes, name);
    }
    const Known known = {.docs = w->loaded ? docs.text : NULL, .kinds = w->loaded && session_has_room(a->session) ? kinds.text : NULL, .scenes = scenes.text, .sounds = sounds.used ? sounds.text : NULL};
    if (!api_load()) mistake("the help is missing from the program");
    else if (!scan_files(a->scripts, a->script_count, &known, SCAN_ALL, &w->arena)) mistake("not enough memory");
    const uint32_t scene_count = check_scenes(w, known.kinds);
    char with_scenes[32] = "";
    if (scene_count) snprintf(with_scenes, sizeof with_scenes, ", %u scene%s", scene_count, scene_count == 1 ? "" : "s");
    uint32_t tests = check_tests(w), files = a->script_count;
    check_assets(w);
    const char *stopped = NULL;
    if (mistakes() == 0) {
        w->last = CHECK_TICKS;
        if (!walk_graphics(w, false)) stopped = "the game does not start";
        else {
            gpu_seal();
            if (!walk_run(w)) snprintf(why, sizeof why, "it stopped in tick %u", w->tick), stopped = why;
            else if (!survives_reload(w, why)) mistake("the game is not the same after saving and loading: %s", why);
        }
    }
    uint32_t wrong = mistakes();
    walk_close(w);
    if (stopped) return end_fail("%s", stopped);
    if (wrong) return end_fail("%u mistake%s in %u .lua file%s%s and %u test%s", wrong, wrong == 1 ? "" : "s", files, files == 1 ? "" : "s", with_scenes, tests, tests == 1 ? "" : "s");
    return end_ok("%u .lua file%s%s, %u test%s written, %u ticks without input", files, files == 1 ? "" : "s", with_scenes, tests, tests == 1 ? "" : "s", CHECK_TICKS);
}
