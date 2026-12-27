// G5: from saving a Lua file to the first tick that runs it, the way the game does it: watcher, load, tick.
#include "assets/assets.h"
#include "base/test.h"
#include "platform/platform.h"
#include "script/qge_script.h"
#include <time.h>

enum { FILE_CAP = 64 * 1024 };
static int last_logged;
static int32_t add_paper(void *ctx, const char *doc, int32_t x, int32_t y, int32_t angle) { (void)doc; (void)x; (void)y; (void)angle; return ++*(int32_t *)ctx; }
static bool slide_paper(void *ctx, int32_t id, int32_t x, int32_t y, int32_t ticks) { (void)ctx; (void)id; (void)x; (void)y; (void)ticks; return true; }
static bool remove_paper(void *ctx, int32_t id) { (void)ctx; (void)id; return true; }
static bool set_text(void *ctx, int32_t id, const char *field, const char *text) { (void)ctx; (void)id; (void)field; (void)text; return true; }
static void play(void *ctx, const char *sound) { (void)ctx; (void)sound; }
static void log_number(void *ctx, const char *text) { (void)ctx; last_logged = atoi(text); }
static void draw_text(void *ctx, const char *text, int32_t x, int32_t y, int32_t size, uint32_t rgba) { (void)ctx; (void)text; (void)x; (void)y; (void)size; (void)rgba; }
static void draw_rect(void *ctx, int32_t x, int32_t y, int32_t w, int32_t h, uint32_t rgba) { (void)ctx; (void)x; (void)y; (void)w; (void)h; (void)rgba; }

TEST(script_reload_after_saving_a_file) {
    CHECK(plat_init(PLAT_NULL, "test", 1, 1, true));                 // the file thread
    bool full = test_option("script_full", 0) != 0;
    static char texts[SCRIPT_MAX_FILES][FILE_CAP], names[SCRIPT_MAX_FILES][SCRIPT_NAME_MAX + 1], paths[SCRIPT_MAX_FILES][160], changed_text[FILE_CAP + 256];
    static uint8_t arena_memory[1024 * 1024];
    static DocSet docs;
    ScriptFile files[SCRIPT_MAX_FILES];
    struct timespec t;
    timespec_get(&t, TIME_UTC);
    Arena level = arena_make(arena_memory, sizeof arena_memory);
    Watcher *w = watcher_create(&level, SCRIPT_MAX_FILES);

    // A copy of samples/switchboard/ that this test may change. Every run has its own, since two builds may be tested at once.
    uint32_t count = 1;
    strcpy(names[0], "main.lua");
    for (uint32_t i = 0; i < count; i++) {
        char original[160];
        snprintf(original, sizeof original, "samples/switchboard/%s", names[i]);
        snprintf(paths[i], sizeof paths[i], "build/reload_test_%ld_%s", t.tv_nsec, names[i]);
        int64_t bytes = plat_read_file(original, texts[i], FILE_CAP);
        CHECK(bytes > 0 && bytes < FILE_CAP);
        if (bytes < 0) return;
        files[i] = (ScriptFile){names[i], texts[i], (size_t)bytes};
        CHECK(plat_write_file(paths[i], texts[i], (size_t)bytes));
        CHECK_EQ(watcher_add(w, paths[i]), i);
        char name[SCRIPT_NAME_MAX + 1];
        for (size_t at = 0; script_next_require(&files[i], &at, name);) {
            bool known = false;
            for (uint32_t k = 0; k < count; k++) known |= strcmp(names[k], name) == 0;
            if (!known) strcpy(names[count++], name);
        }
    }
    static const char HOOK[] = "function game.on_tick(state, input)";
    char *hook = strstr(texts[0], HOOK), *original = malloc(FILE_CAP);
    memcpy(original, texts[0], FILE_CAP);
    CHECK(hook != NULL);
    if (!hook) return;
    size_t before_hook = (size_t)(hook - texts[0]) + sizeof HOOK - 1;

    void *memory = malloc(SCRIPT_MEMORY);
    int32_t ids = 0;
    ScriptHost host = {.ctx = &ids, .add_paper = add_paper, .slide_paper = slide_paper, .remove_paper = remove_paper, .set_text = set_text, .play = play, .log = log_number, .draw_text = draw_text, .draw_rect = draw_rect};
    Script *s = script_create(memory, SCRIPT_MEMORY, 1, &host);
    CHECK(script_load(s, files, count, &docs) && script_start(s));

    int saves = full ? 20 : 2;
    double worst = 0, sum = 0;
    for (int k = 1; k <= saves; k++) {
        uint64_t saved = 0, next_frame = plat_now_ns();
        int save_at = 12 + k % 7;   // frames, so the saves fall on different moments between two looks at the files
        for (int frame = 0; last_logged != k && frame < 200; frame++) {
            if (frame == save_at) {
                int bytes = snprintf(changed_text, sizeof changed_text, "%.*s qge.log('%d')%s", (int)before_hook, original, k, original + before_hook);
                saved = plat_now_ns();
                CHECK(plat_write_file(paths[0], changed_text, (size_t)bytes));
            }
            int32_t changed;
            if (watcher_poll(w, plat_now_ns(), &changed, 1)) {
                size_t bytes;
                const void *content = watcher_content(w, &bytes);
                CHECK(bytes < FILE_CAP);
                memcpy(texts[changed], content, bytes);
                files[changed].len = bytes;
                uint64_t random[2], state[2];
                script_hash(s, &random[0], &state[0]);
                CHECK(script_load(s, files, count, &docs));
                if (script_error(s)[0]) printf("  %s\n", script_error(s));
                script_hash(s, &random[1], &state[1]);
                CHECK(random[0] == random[1] && state[0] == state[1]);
            }
            CHECK(script_tick(s, &(ScriptInput){0}) && script_commit(s));
            next_frame += 1000000000 / SIM_HZ;
            uint64_t now = plat_now_ns();
            if (last_logged != k && now < next_frame) plat_sleep_ns(next_frame - now);
        }
        CHECK_EQ(last_logged, k);
        double ms = (double)(plat_now_ns() - saved) * 1e-6;
        sum += ms;
        if (ms > worst) worst = ms;
    }
    if (full) {
        printf("  saving a file to the first tick with it: %.0f ms on average, %.0f ms at worst, %d saves\n", sum / saves, worst, saves);
        CHECK(worst < 250);   // PRD G5
    }
    script_destroy(s);
    free(memory);
    free(original);
    for (uint32_t i = 0; i < count; i++) remove(paths[i]);
    plat_shutdown();
}
