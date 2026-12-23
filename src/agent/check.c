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

static uint32_t check_tests(Walk *w) {
    char names[16 * 1024];
    uint32_t count = 0;
    if (plat_list_files(path_join(w->o->folder, "/tests", "").text, ".play", names, sizeof names) < 0) return 0;
    size_t start = w->arena.pos;
    for (char *at = names, *end; (end = strchr(at, '\n')) != NULL; at = end + 1, count++) {
        *end = 0;
        walk_hands(w, path_join("tests/", at, "").text, NULL);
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
    if (!scan_files(a->scripts, a->script_count, w->loaded ? session_docs(a->session) : NULL, SCAN_ALL, &w->arena)) mistake("not enough memory");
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
    if (wrong) return end_fail("%u mistake%s in %u .lua file%s and %u test%s", wrong, wrong == 1 ? "" : "s", files, files == 1 ? "" : "s", tests, tests == 1 ? "" : "s");
    return end_ok("%u .lua file%s, %u test%s written, %u ticks without input", files, files == 1 ? "" : "s", tests, tests == 1 ? "" : "s", CHECK_TICKS);
}
