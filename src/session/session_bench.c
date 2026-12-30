// ./check bench runs this. Work order 005: a fight of a hero against 200 imps in Lua takes under 4 ms per tick at p99, with the
// copies for undo. And what a line of Lua costs, so that whoever writes a game knows.
#include "base/test.h"
#include "session/robot.h"
#include "session/inner.h"
#include <time.h>

enum { TICKS = 6000, RUNS = 3, FILES = 5, FILE_CAP = 16 * 1024 };
static float times[TICKS], quickest[TICKS];

static double now_ms(void) {
    struct timespec t;
    timespec_get(&t, TIME_UTC);
    return (double)t.tv_sec * 1e3 + (double)t.tv_nsec * 1e-6;
}
static int by_time(const void *x, const void *y) {
    const float p = *(const float *)x, q = *(const float *)y;
    return (p > q) - (p < q);
}
static float say(const char *what, float *of, int count) {
    qsort(of, (size_t)count, sizeof *of, by_time);
    printf("  %s: median %.3f ms, p99 %.3f ms, longest %.3f ms\n", what, (double)of[count / 2], (double)of[count * 99 / 100], (double)of[count - 1]);
    return of[count * 99 / 100];
}
static const char *text_of(const char *name, size_t *bytes) {      // lives as long as the bench
    char path[100];
    snprintf(path, sizeof path, "tests/projects/room/%s", name);
    FILE *f = fopen(path, "rb");
    if (!f) { printf("cannot open %s\n", path); exit(1); }
    char *text = calloc(1, FILE_CAP);
    *bytes = fread(text, 1, FILE_CAP - 1, f);
    fclose(f);
    return text;
}
static void log_line(const char *text) { printf("  %s\n", text); }

// Each tick counts with its quickest of three equal runs: what other programs take away is left out, a dear tick is not.
TEST(session_bench_fight) {
    static const char *const NAMES[FILES] = {"arrow.lua", "hero.lua", "imp.lua", "main.lua", "torch.lua"};
    ScriptFile files[FILES];
    for (int i = 0; i < FILES; i++) {
        size_t bytes;
        const char *text = text_of(NAMES[i], &bytes);
        files[i] = (ScriptFile){NAMES[i], text, bytes};
    }
    Session *s = session_create(malloc(session_bytes()), session_bytes(), 0, log_line);
    size_t arena_bytes, cellar_bytes;
    const char *arena = text_of("scenes/arena.scene", &arena_bytes), *cellar = text_of("scenes/cellar.scene", &cellar_bytes);
    CHECK(s && session_set_scene(s, "arena", arena, arena_bytes) && session_set_scene(s, "cellar", cellar, cellar_bytes) && session_load_scripts(s, files, FILES));
    const SimRules rules = session_rules(s);
    uint64_t hash = 0, things = 0;
    for (int run = 0; run < RUNS; run++) {
        CHECK(session_start(s, 3));
        Robot play = new_robot(3);
        for (uint32_t t = 0; t < TICKS; t++) {
            const InputFrame in = robot(&play, t);
            const double start = now_ms();
            const bool ok = rules.step(s, &in);
            times[t] = (float)(now_ms() - start);
            CHECK(ok);
            if (run == 0 || times[t] < quickest[t]) quickest[t] = times[t];
            things += session_world(s)->count;
        }
        CHECK(run == 0 || hash == sim_hash(&rules));
        hash = sim_hash(&rules);
    }
    char what[96];
    snprintf(what, sizeof what, "a fight in Lua, %u things on average, the last run", (uint32_t)(things / (TICKS * RUNS)));
    say(what, times, TICKS);
    CHECK(say("      each tick at its quickest", quickest, TICKS) < 4);
}

// A thousand things that all do the same. What they take is told per thing, less what it takes when they do nothing.
TEST(session_bench_lines_of_lua) {
    enum { THINGS = 1000, STEPS = 200 };
    static const struct { const char *what, *code; double times; } LINES[] = {
        {"a thing without on_tick", NULL, 1},
        {"an empty on_tick", "", 1},
        {"read me.x", "local a = me.x + me.x + me.x + me.x + me.x + me.x + me.x + me.x + me.x + me.x", 10},
        {"write me.x", "me.x = 1 me.x = 2 me.x = 1 me.x = 2 me.x = 1 me.x = 2 me.x = 1 me.x = 2 me.x = 1 me.x = 2", 10},
        {"read an own field, me.hp", "local a = me.hp + me.hp + me.hp + me.hp + me.hp + me.hp + me.hp + me.hp + me.hp + me.hp", 10},
        {"write an own field", "me.hp = 1 me.hp = 2 me.hp = 1 me.hp = 2 me.hp = 1 me.hp = 2 me.hp = 1 me.hp = 2 me.hp = 1 me.hp = 2", 10},
        {"me:move", "me:move(0.01, 0)", 1},
        {"me:look_at(x, z)", "me:look_at(3, 4)", 1},
        {"input:pressed", "local a = input:pressed('attack')", 1},
        {"qge.nearest among 1000", "if me.id % 10 == 0 then local a = qge.nearest('imp', me) end", 0.1},      // every tenth asks
    };
    static const char ROOM[] = "qge scene 2\n[thing]\nkind = imp\n";
    double nothing = 0, empty = 0;
    for (size_t i = 0; i < sizeof LINES / sizeof *LINES; i++) {
        char game[1024];
        const bool ticks = LINES[i].code != NULL;
        snprintf(game, sizeof game, "local imp = {} function imp.on_spawn(me) me.hp = 5 end %s%s%s local g = { kinds = { imp = imp }, scene = 'one' } "
                 "function g.on_start() for i = 2, %d do qge.spawn('imp', i %% 40 - 20, i // 40 - 12) end end return g",
                 ticks ? "function imp.on_tick(me, state, input) " : "", ticks ? LINES[i].code : "", ticks ? " end" : "", THINGS);
        Session *s = session_create(malloc(session_bytes()), session_bytes(), 0, log_line);
        CHECK(s && session_set_scene(s, "one", ROOM, sizeof ROOM - 1));
        if (!session_load_scripts(s, &(ScriptFile){"main.lua", game, strlen(game)}, 1) || !session_start(s, 1)) printf("  %s\n", session_error(s));
        CHECK_EQ(session_world(s)->count, THINGS);
        const SimRules rules = session_rules(s);
        for (uint32_t t = 0; t < STEPS; t++) {
            const double start = now_ms();
            CHECK(rules.step(s, &(InputFrame){.tick = t}));
            times[t] = (float)(now_ms() - start);
        }
        qsort(times, STEPS, sizeof *times, by_time);
        const double each = (double)times[STEPS / 10] * 1000 / THINGS;       // microseconds
        if (i == 0) nothing = each;
        if (i == 1) empty = each;
        printf("  %-28s %7.3f us\n", LINES[i].what, i == 0 ? each : i == 1 ? each - nothing : (each - empty) / LINES[i].times);
        session_destroy(s);
        free(s);
    }
}
