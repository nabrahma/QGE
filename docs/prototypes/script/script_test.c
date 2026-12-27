// Tests and timings for the script host. usage: script_test [golden-hash]
#define _POSIX_C_SOURCE 200809L
#include "qge_script.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
enum { MEM = 16 * 1024 * 1024 };
static int fails;
#define CHECK(c) do { if (!(c)) { printf("  FAIL line %d: %s\n", __LINE__, #c); fails++; } } while (0)
static double now(void) { struct timespec t; clock_gettime(CLOCK_MONOTONIC, &t); return (double)t.tv_sec * 1e6 + (double)t.tv_nsec * 1e-3; }
static int dcmp(const void *a, const void *b) { double x = *(const double *)a, y = *(const double *)b; return (x > y) - (x < y); }
static char *file(const char *p, size_t *n) { FILE *f = fopen(p, "rb"); if (!f) { perror(p); exit(1); } static char b[65536]; *n = fread(b, 1, sizeof b, f); fclose(f); return b; }
static Script *fresh(uint64_t seed) { void *m = malloc(MEM); if (!m) exit(1); memset(m, 0xDD, MEM); Script *s = script_create(m, MEM, seed); if (!s) { puts("create failed"); exit(1); } return s; }
static void done(Script *s) { script_destroy(s); free(s); }
static bool load(Script *s, const char *t) { return script_load(s, t, strlen(t), "test.lua"); }
static ScriptInput input(uint32_t t) { uint32_t h = t * 2654435761u; return (ScriptInput){ (int32_t)(h % 30720), (int32_t)(h >> 8) % 17280, h % 7 == 0 }; }
#define GAME(tick) "local g = {} function g.new_state() return { n = 0 } end function g.on_start(state) end function g.on_draw(state) end function g.on_tick(state, input) " tick " end return g"
static bool says(Script *s, const char *want) { bool ok = strstr(script_error(s), want) != NULL; if (!ok) printf("  got: %s\n", script_error(s)); return ok; }

int main(int argc, char **argv) {
    size_t len; char *src = file("game.lua", &len); static char game[65536]; memcpy(game, src, len);
    static uint8_t a[262144], b[262144];

    puts("T1 replay: 100,000 ticks, twice, and against the golden hash");
    uint64_t h[2];
    for (int k = 0; k < 2; k++) { Script *s = fresh(42); CHECK(script_load(s, game, len, "game.lua")); CHECK(script_start(s)); for (uint32_t t = 0; t < 100000; t++) { ScriptInput in = input(t); if (!script_tick(s, &in)) { puts(script_error(s)); return 1; } } h[k] = script_hash(s); done(s); }
    printf("  hash %016llx\n", (unsigned long long)h[0]); CHECK(h[0] == h[1]); if (argc > 1) CHECK(strtoull(argv[1], NULL, 16) == h[0]);

    puts("T2 save at 50 points, load into a new host, continue 600 ticks");
    for (uint32_t k = 0; k < 50; k++) {
        Script *s = fresh(k), *r = fresh(999); script_load(s, game, len, "game.lua"); script_load(r, game, len, "game.lua"); script_start(s);
        uint32_t at = 1 + k * 37; for (uint32_t t = 0; t < at; t++) { ScriptInput in = input(t); script_tick(s, &in); }
        size_t n = script_save(s, a, sizeof a); CHECK(n && script_restore(r, a, n)); CHECK(script_hash(r) == script_hash(s));
        for (uint32_t t = at; t < at + 600; t++) { ScriptInput in = input(t); CHECK(script_tick(s, &in)); CHECK(script_tick(r, &in)); }
        CHECK(script_hash(r) == script_hash(s)); done(s); done(r);
    }

    puts("T3 reload: new code runs, state stays, new fields get defaults");
    Script *s = fresh(1); ScriptInput in = { 0, 0, true };
    CHECK(load(s, GAME("state.n = state.n + 1"))); CHECK(script_start(s)); for (int i = 0; i < 5; i++) script_tick(s, &in);
    CHECK(load(s, "local g = {} function g.new_state() return { n = 0, combo = 7 } end function g.on_start(state) end function g.on_draw(state) end function g.on_tick(state, input) state.n = state.n + 10 * state.combo end return g"));
    script_tick(s, &in); script_save(s, a, sizeof a);
    CHECK(load(s, GAME("if state.n ~= 75 then error('n is ' .. state.n) end"))); CHECK(script_tick(s, &in));

    puts("T4 broken code: the old version keeps running and the error names the line");
    uint64_t before = script_hash(s);
    CHECK(!load(s, "local g = {}\nfunction g.on_tick(state)\n  state.n = = 1\nend\nreturn g")); CHECK(says(s, "test.lua:3:"));
    CHECK(!load(s, GAME("state.n = stat.n + 1"))); CHECK(says(s, "variable 'stat' not declared"));
    CHECK(!load(s, GAME("total = 5"))); CHECK(says(s, "variable 'total' not declared"));
    CHECK(!load(s, "return { on_tick = function() end }")); CHECK(says(s, "is missing"));
    CHECK(script_tick(s, &in)); CHECK(script_hash(s) == before);

    puts("T5 a tick that fails is undone completely");
    CHECK(load(s, GAME("state.n = 12345 state.junk = {} qge.random(9) local x = nil; x.y = 1"))); before = script_hash(s);
    CHECK(!script_tick(s, &in)); CHECK(says(s, "attempt to index a nil value")); CHECK(script_hash(s) == before);
    CHECK(load(s, GAME("while true do end"))); CHECK(!script_tick(s, &in)); CHECK(says(s, "endless loop")); CHECK(script_hash(s) == before);
    CHECK(load(s, GAME("while true do pcall(function() while true do end end) end"))); CHECK(!script_tick(s, &in)); CHECK(script_hash(s) == before);
    CHECK(load(s, GAME("local t = {} for i = 1, 1e9 do t[i] = { i, i, i, i } end"))); CHECK(!script_tick(s, &in)); CHECK(script_hash(s) == before);
    CHECK(load(s, GAME("state.n = 1"))); CHECK(script_tick(s, &in));

    puts("T6 state accepts only what can be saved");
    static const char *const bad[][2] = { { "state.n = 1 / 3", "not a whole number" }, { "state.f = function() end", "is a function" }, { "state.t = {} state.u = state.t", "stored twice" }, { "state.me = state", "stored twice" }, { "state[1.5] = 1", "keys must be" }, { "state.s = string.rep('x', 100000) state.s2 = state.s state.s3 = state.s", "larger than" } };
    for (size_t i = 0; i < sizeof bad / sizeof *bad; i++) { char t[512]; snprintf(t, sizeof t, "local g = {} function g.new_state() return { n = 0 } end function g.on_start(state) end function g.on_draw(state) end function g.on_tick(state, input) %s end return g", bad[i][0]); before = script_hash(s); CHECK(load(s, t)); CHECK(!script_tick(s, &in)); CHECK(says(s, bad[i][1])); CHECK(script_hash(s) == before); }

    puts("T7 nothing random or outside the game is reachable");
    static const char *const names[] = { "os", "io", "package", "debug", "require", "load", "loadfile", "dofile", "next", "collectgarbage", "coroutine", "print" };
    for (size_t i = 0; i < sizeof names / sizeof *names; i++) { char t[512]; snprintf(t, sizeof t, "local g = {} function g.new_state() return {} end function g.on_start(state) end function g.on_draw(state) end function g.on_tick(state, input) local x = %s end return g", names[i]); CHECK(!load(s, t)); CHECK(says(s, "not declared")); }
    CHECK(load(s, GAME("if math.random or math.sin or string.dump then error('reachable') end local ok = pcall(tostring, {}) if ok then error('address') end ok = pcall(string.format, '%s', {}) if ok then error('address') end"))); CHECK(script_tick(s, &in));

    CHECK(!load(s, GAME("_ENV.sneaky = 1"))); CHECK(says(s, "_ENV is not allowed"));
    CHECK(load(s, GAME("math.sneaky = 1"))); CHECK(!script_tick(s, &in)); CHECK(says(s, "read only"));

    puts("T8 pairs runs in sorted order and survives removal");
    CHECK(load(s, GAME("local t, o = {}, '' for _, k in ipairs({ 'pear', 'fig', 'apple', 'kiwi' }) do t[k] = 1 end t[3] = 1 t[-2] = 1 for k in pairs(t) do o = o .. k .. ' ' t.kiwi = nil end if o ~= '-2 3 apple fig pear ' then error(o) end"))); CHECK(script_tick(s, &in));

    puts("T9 drawing cannot change the state");
    CHECK(load(s, "local g = {} function g.new_state() return { n = 0 } end function g.on_start(state) end function g.on_tick(state, input) end function g.on_draw(state) state.n = 99 end return g")); before = script_hash(s);
    CHECK(!script_draw(s)); CHECK(says(s, "on_draw changed the state")); CHECK(script_hash(s) == before);

    puts("T10 damaged saves: every truncation and 200,000 random byte changes");
    CHECK(script_load(s, game, len, "game.lua")); CHECK(script_start(s)); script_tick(s, &in); size_t n = script_save(s, a, sizeof a);
    for (size_t i = 0; i < n; i++) CHECK(!script_restore(s, a, i));
    uint32_t r = 1; int accepted = 0; for (int i = 0; i < 200000; i++) { memcpy(b, a, n); r = r * 1664525u + 1013904223u; b[(r >> 8) % n] = (uint8_t)(r >> 3); r = r * 1664525u + 1013904223u; b[(r >> 8) % n] ^= (uint8_t)(1u << (r >> 29)); accepted += script_restore(s, b, n); }
    printf("  no crash, %d still well formed\n", accepted); CHECK(script_restore(s, a, n)); done(s);

    puts("T11 10,000 reloads during play: memory stays bounded, state hash unchanged");
    s = fresh(5); script_load(s, game, len, "game.lua"); script_start(s); before = script_hash(s); for (int i = 0; i < 10000; i++) if (!script_load(s, game, len, "game.lua")) { puts(script_error(s)); fails++; break; } CHECK(script_hash(s) == before); done(s);

    puts("T12 data hidden outside state is found by saving and reloading mid-run");
    static const char *const kinds[2] = { "state.n = state.n + 1", "count = count + 1 state.n = state.n + count" };
    for (int k = 0; k < 2; k++) {
        char code[600]; snprintf(code, sizeof code, "local count = 0 local g = {} function g.new_state() return { n = 0 } end function g.on_start(state) end function g.on_draw(state) end function g.on_tick(state, input) %s end return g", kinds[k]);
        Script *x = fresh(3), *y = fresh(3); load(x, code); load(y, code); script_start(x); script_start(y);
        for (int i = 1; i <= 500; i++) { script_tick(x, &in); script_tick(y, &in); if (i % 100 == 0) { size_t m = script_save(y, a, sizeof a); load(y, code); script_restore(y, a, m); } }
        bool same = script_hash(x) == script_hash(y); printf("  %s: %s\n", k ? "counter in a file-level local" : "counter in state", same ? "same result" : "difference found"); CHECK(same == (k == 0)); done(x); done(y);
    }

    puts("timings");
    enum { N = 20000 }; static double t[N]; s = fresh(7); script_load(s, game, len, "game.lua"); script_start(s);
    for (int i = 0; i < N; i++) { ScriptInput q = input((uint32_t)i); double x = now(); script_tick(s, &q); t[i] = now() - x; } qsort(t, N, sizeof *t, dcmp); printf("  tick with undo snapshot  p50 %6.1f us  p99 %6.1f us  max %6.1f us  (%zu bytes of state)\n", t[N/2], t[N*99/100], t[N-1], script_save(s, a, sizeof a));
    for (int i = 0; i < N; i++) { double x = now(); script_draw(s); t[i] = now() - x; } qsort(t, N, sizeof *t, dcmp); printf("  draw, 17 calls           p50 %6.1f us  p99 %6.1f us\n", t[N/2], t[N*99/100]);
    for (int i = 0; i < 2000; i++) { double x = now(); script_load(s, game, len, "game.lua"); t[i] = now() - x; } qsort(t, 2000, sizeof *t, dcmp); printf("  reload game.lua          p50 %6.1f us  p99 %6.1f us\n", t[1000], t[1980]);
    const char *big = "local g = {} function g.new_state() local d = {} for i = 1, 300 do d[i] = { x = i, y = i, spin = i, kind = 'slip' } end return { d = d } end function g.on_start(state) end function g.on_tick(state, input) for _, p in ipairs(state.d) do p.x = (p.x + p.spin) % 30720 p.y = (p.y * 3 + 1) % 17280 end end function g.on_draw(state) for _, p in ipairs(state.d) do qge.draw_paper(p.x, p.y, 0) end end return g";
    Script *s2 = fresh(8); if (!load(s2, big) || !script_start(s2)) { puts(script_error(s2)); return 1; }
    for (int i = 0; i < N; i++) { double x = now(); script_tick(s2, &in); t[i] = now() - x; } qsort(t, N, sizeof *t, dcmp); printf("  tick, 300 moving items   p50 %6.1f us  p99 %6.1f us  max %6.1f us  (%zu bytes of state)\n", t[N/2], t[N*99/100], t[N-1], script_save(s2, a, sizeof a));
    done(s); done(s2);
    puts(fails ? "FAILED" : "ALL PASSED"); return fails != 0;
}
