// Mistakes in a finished game: what is left out, when, and that nothing of it reaches the state.
#include "base/test.h"
#include "session/inner.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static char heard[16 * 1024];
static void hear_line(const char *text) {
    const size_t used = strlen(heard);
    snprintf(heard + used, sizeof heard - used, "%s\n", text);
}
static uint32_t lines_with(const char *a, const char *b) {         // whole lines of the log
    uint32_t n = 0;
    char copy[sizeof heard];
    memcpy(copy, heard, sizeof copy);
    for (char *at = copy, *end; (end = strchr(at, '\n')) != NULL; at = end + 1) {
        *end = 0;
        n += strstr(at, a) && strstr(at, b);
    }
    return n;
}

// A hero, four imps and what one kind says beyond that. Line 1 is the head, the kinds begin on line 2.
#define GAME(kinds, tick) "local hero, imp, arrow = { radius = 0.4 }, { radius = 0.3 }, { radius = 0.1 } local g = { scene = 'one', kinds = { hero = hero, imp = imp, arrow = arrow } }\n" kinds "\n" \
    "function g.new_state() return { n = 0, imps = 0, shots = 0 } end function g.on_tick(state, input) state.n = state.n + 1 " tick " end return g"
static const char ONE[] = "qge scene 2\n[thing]\nkind = hero\nat = 0 0 0\n[thing]\nkind = imp\nat = 5 0 0\n[thing]\nkind = imp\nat = 5 -3 0\n[thing]\nkind = imp\nat = 5 -6 0\n[thing]\nkind = imp\nat = 5 -9 0\n";
enum { HERO = 1, IMP = 2 };

typedef struct { Session *s; SimRules rules; } Play;
static Play play(const char *code, bool for_player) {
    Play p = {.s = session_create(malloc(session_bytes()), session_bytes(), 0, hear_line)};
    if (!p.s) { printf("no session\n"); exit(1); }
    heard[0] = 0;
    p.rules = session_rules(p.s);
    if (for_player) session_for_player(p.s);
    CHECK(session_set_scene(p.s, "one", ONE, strlen(ONE)) && session_set_scene(p.s, "two", ONE, strlen(ONE)));
    if (!session_load_scripts(p.s, &(ScriptFile){"main.lua", code, strlen(code)}, 1) || !session_start(p.s, 1)) printf("  %s\n", session_error(p.s)), CHECK(false);
    return p;
}
static void end(Play *p) {
    session_destroy(p->s);
    free(p->s);
}
static uint32_t failed(Play *p, uint32_t ticks, uint16_t keys) {   // so many of them did
    uint32_t n = 0;
    for (uint32_t i = 0; i < ticks; i++) n += !p->rules.step(p->s, &(InputFrame){.keys = keys});
    return n;
}
static int number_in(const Play *p, const char *name) {
    static char text[32 * 1024];
    char line[64];
    session_describe(p->s, text, sizeof text);
    snprintf(line, sizeof line, "\t%s\t", name);
    const char *at = strstr(text, line);
    return at ? atoi(at + strlen(line)) : -1;
}
static float x_of(const Play *p, uint32_t id) { const Thing *t = world_thing(session_world(p->s), id); return t ? t->at[0] : -99; }

TEST(slips_leave_out_one_thing) {
    Play p = play(GAME("function imp.on_tick(me, state)\n  if me.id == 3 then local x = nil + 1 end state.imps = state.imps + 1 end\nfunction hero.on_tick(me) me.x = me.x + 1 end", ""), true);
    CHECK(failed(&p, 9, 0) == 9 && session_failures(p.s) == 9 && lines_with("left out", "") == 0);
    CHECK(failed(&p, 1, 0) == 1 && session_failures(p.s) == 0);    // now the next try is another one
    CHECK(failed(&p, 50, 0) == 0 && number_in(&p, "n") == 50 && number_in(&p, "imps") == 150 && x_of(&p, HERO) == 50);
    CHECK(lines_with("qge: main.lua:3: attempt to perform arithmetic on a nil value", "on_tick of imp 3 is left out, and tried again from time to time") == 1);
    CHECK(lines_with("left out", "") == 1 && lines_with("main.lua:3: attempt", "") == 2);              // the mistake itself is there once
    end(&p);

    p = play(GAME("function imp.on_tick(me, state) if me.id == 3 then local x = nil + 1 end end", ""), false);
    CHECK(failed(&p, 1, 0) == 1 && session_paused(p.s) && session_failures(p.s) == UINT32_MAX && failed(&p, 50, 0) == 50 && number_in(&p, "n") == 0);
    CHECK(strstr(session_error(p.s), "main.lua:2: attempt") && !heard[0]);          // whoever makes the game sees it at once, and for as long as it is there
    end(&p);
}

TEST(slips_leave_out_a_kind) {
    Play p = play(GAME("function imp.on_tick(me, state) state.imps = state.imps + 1 me.word.x = 1 end function hero.on_tick(me) me.x = me.x + 1 end", ""), true);
    CHECK(failed(&p, 100, 0) == 31 && number_in(&p, "imps") == 0 && x_of(&p, HERO) == 69);       // three things, and after the rest one tick to see that it is no better
    CHECK(lines_with("main.lua:2:", "on_tick of imp ") == 3 && lines_with("main.lua:2:", "on_tick of every imp is left out") == 1);
    end(&p);

    // Each new arrow makes the same mistake. After three of them the others fly.
    static const char *const ARROWS[] = {
        "function arrow.on_tick(me, state) me.word.x = 1 end", "function arrow.on_spawn(me, state) me.word.x = 1 end",
        "function arrow.on_touch(me, other, state) me.word.x = 1 end arrow.sensor = true arrow.team = 2 imp.solid = true", "function arrow.on_remove(me, state) me.word.x = 1 end",
    };
    static const char *const NAMES[] = {"on_tick", "on_spawn", "on_touch", "on_remove"};
    for (int i = 0; i < 4; i++) {
        char code[2048];
        snprintf(code, sizeof code, GAME("%s", "if state.n %% 20 == 0 then state.shots = state.shots + 1 state.a = qge.spawn('arrow', 5, -3) %s elseif state.n %% 20 == 5 and state.a and not state.a.gone then state.a:remove() end"), ARROWS[i], i == 2 ? "" : "state.a.fade_ticks = 5");   // who fades touches nobody
        p = play(code, true);
        const uint32_t bad = failed(&p, 400, 0);
        char every[64];
        snprintf(every, sizeof every, "%s of every arrow", NAMES[i]);
        if (bad != 32 || !lines_with(every, "main.lua:2:")) printf("  %s: %u failed\n%s", NAMES[i], bad, heard), CHECK(false);
        CHECK(number_in(&p, "n") == 368 && number_in(&p, "shots") == 18 && session_world(p.s)->count <= 6);          // and those who are left out go like the others
        end(&p);
    }
}

TEST(slips_are_forgotten) {
    Play p = play(GAME("function imp.on_tick(me, state) if me.id == 3 then me.word.x = 1 end state.imps = state.imps + 1 end", "if input:pressed('use') then qge.load_scene('two') end"), true);
    static uint8_t save[SESSION_SAVE_BYTES];
    CHECK(failed(&p, 40, 0) == 10 && failed(&p, 1, KEY_USE) == 0);
    CHECK(failed(&p, 40, 0) == 10);                                // the next room, and the thing with this id is another one
    const size_t bytes = p.rules.save(p.s, save, sizeof save);
    CHECK(bytes && failed(&p, 5, 0) == 0 && p.rules.load(p.s, save, bytes) && failed(&p, 40, 0) == 10);
    CHECK(session_start(p.s, 1) && failed(&p, 40, 0) == 10 && lines_with("left out", "") == 4);
    save[bytes / 2] ^= 255;
    const uint64_t before = sim_hash(&p.rules);
    if (!p.rules.load(p.s, save, bytes)) CHECK(sim_hash(&p.rules) == before && failed(&p, 40, 0) == 0);      // nothing was loaded, so nothing is forgotten
    end(&p);

    // Entering a room is all or nothing. What was left out in the old room still is.
    p = play(GAME("function imp.on_tick(me, state) if me.id == 3 then me.word.x = 1 end end function imp.on_spawn(me, state) if state.n > 30 then me.word.x = 1 end end",
                  "if input:down('use') then qge.load_scene('two') end"), true);
    CHECK(failed(&p, 50, 0) == 10 && failed(&p, 40, KEY_USE) == 40 && session_failures(p.s) == 40 && failed(&p, 20, 0) == 1 && lines_with("left out", "") == 1);
    end(&p);
}

// A finished game has the same state as one that is being made, tick by tick, for as long as nothing fails; and its saves are the same bytes.
TEST(slips_are_no_part_of_the_state) {
    static uint8_t saves[2][SESSION_SAVE_BYTES];
    static const char CODE[] = GAME("function imp.on_tick(me, state) me.x = me.x + (qge.random(3) - 2) * 0.1 state.imps = state.imps + 1 me.seen = me:distance(state.hero) end function arrow.on_remove(me, state) state.shots = state.shots - 1 end",
                                    "state.hero = qge.find('Zoe') or qge.things('hero')[1] if state.n % 7 == 0 then qge.spawn('arrow', 1, 1, { fade_ticks = 3 }) state.shots = state.shots + 1 end");
    Play p = play(CODE, false), q = play(CODE, true);
    bool same = true;
    for (int i = 0; i < 300; i++) {
        const InputFrame in = {.keys = i % 11 > 5 ? KEY_ATTACK : 0, .cursor_x = (int16_t)i};
        same &= p.rules.step(p.s, &in) && q.rules.step(q.s, &in) && sim_hash(&p.rules) == sim_hash(&q.rules);
    }
    const size_t bytes = p.rules.save(p.s, saves[0], sizeof saves[0]);
    CHECK(same && bytes && q.rules.save(q.s, saves[1], sizeof saves[1]) == bytes && memcmp(saves[0], saves[1], bytes) == 0);
    end(&p), end(&q);

    // Also when something is left out: the state is that of a game where the callback was never there.
    p = play(GAME("function imp.on_tick(me, state) if me.id ~= 3 then state.imps = state.imps + 1 end end", ""), false);
    q = play(GAME("function imp.on_tick(me, state) if me.id == 3 then local x = nil + 1 end state.imps = state.imps + 1 end", ""), true);
    for (int i = 0; i < 40; i++) p.rules.step(p.s, &(InputFrame){0});
    CHECK(failed(&q, 50, 0) == 10 && sim_hash(&p.rules) == sim_hash(&q.rules));
    end(&p), end(&q);
}

// What a player holds makes a mistake come and go.
TEST(slips_that_come_and_go) {
    static const char CODE[] = GAME("function hero.on_tick(me, state, input) me.x = me.x + 1 if input:down('attack') then me.word.x = 1 end end", "");
    Play p = play(CODE, true);
    uint32_t bad = 0;
    for (int i = 0; i < 100; i++) bad += failed(&p, 4, KEY_ATTACK) + failed(&p, 8, 0);
    CHECK(bad == 400 && !strstr(heard, "left out") && x_of(&p, HERO) == 800);       // a short blow does nothing, and the hero still walks
    CHECK(failed(&p, 20, KEY_ATTACK) == 10 && lines_with("on_tick of hero 1", "left out") == 1);
    end(&p);

    p = play(CODE, true);                                          // every second tick would be half the speed for ever
    bad = 0;
    for (int i = 0; i < 1000; i++) bad += failed(&p, 1, KEY_ATTACK) + failed(&p, 1, 0);
    printf("  %u of 2000 ticks were lost\n", bad);
    CHECK(bad > 60 && bad < 300 && lines_with("on_tick of hero 1", "left out") == 1);
    end(&p);

    p = play(GAME("function hero.on_tick(me, state) if state.n % 2 == 1 then me.word.x = 1 end end", ""), true);                 // the state does it, and that stands still meanwhile
    CHECK(failed(&p, 100, 0) == 11);
    end(&p);

    // Two that take turns: each has a count of its own.
    p = play(GAME("function hero.on_tick(me, state, input) if input:down('attack') then me.word.x = 1 end end function imp.on_tick(me, state, input) if me.id == 2 and not input:down('attack') then me.word.x = 1 end end", ""), true);
    bad = 0;
    for (int i = 0; i < 50; i++) bad += failed(&p, 1, KEY_ATTACK) + failed(&p, 1, 0);
    CHECK(bad >= 20 && bad < 40 && lines_with("left out", "") == 2);
    end(&p);
}

// A hero whose on_tick fails while a key is held may not stand still for good.
TEST(slips_come_back) {
    static const char CODE[] = GAME("function hero.on_tick(me, state, input) me.x = me.x + 1 if input:down('attack') then me.word.x = 1 end end", "");
    Play p = play(CODE, true);
    CHECK(failed(&p, 20, KEY_ATTACK) == 10 && failed(&p, 50, 0) == 0 && x_of(&p, HERO) == 0);     // 60 ticks of rest
    CHECK(failed(&p, 30, 0) == 0 && x_of(&p, HERO) == 30);         // and then he walks as before
    for (int i = 0; i < 5; i++) {                                  // however often, and never longer
        const float x = x_of(&p, HERO);
        CHECK(failed(&p, 9, KEY_ATTACK) == 9 && failed(&p, 1, 0) == 0 && x_of(&p, HERO) == x + 1);                   // the count began anew
        CHECK(failed(&p, 80, 0) == 0 && failed(&p, 10, KEY_ATTACK) == 10 && failed(&p, 60, 0) == 0 && x_of(&p, HERO) == x + 81);
        CHECK(failed(&p, 80, 0) == 0 && x_of(&p, HERO) == x + 161);
    }
    CHECK(lines_with("", "left out") == 1);                           // the log is no diary
    end(&p);

    // Who is broken costs one tick after 60, 120, 240, 480, 480 ... of them.
    p = play(CODE, true);
    uint32_t when[16], count = 0;
    failed(&p, 10, KEY_ATTACK);
    for (uint32_t i = 1; i <= 2400; i++) if (failed(&p, 1, KEY_ATTACK) && count < 16) when[count++] = i;
    CHECK(count == 7 && when[0] == 61 && when[1] == 182 && when[2] == 423 && when[3] == 904 && when[4] == 1385 && when[6] == 2347 && lines_with("", "left out") == 1);
    CHECK(failed(&p, 600, 0) == 0 && x_of(&p, HERO) > 100);        // and even he comes back
    end(&p);

    // What takes all of its time rests as long as any at once.
    p = play(GAME("function hero.on_tick(me, state, input) me.x = me.x + 1 if input:down('attack') then while true do end end end", ""), true);
    CHECK(failed(&p, 482, KEY_ATTACK) == 2 && failed(&p, 1, KEY_ATTACK) == 1 && failed(&p, 480, KEY_ATTACK) == 0 && failed(&p, 1, 0) == 0 && x_of(&p, HERO) == 1);
    end(&p);

    // The same for what cannot be saved, which is seen when the tick is over.
    p = play(GAME("function hero.on_tick(me, state, input) me.x = me.x + 1 state.f = input:down('attack') and function() end or nil end", ""), true);
    failed(&p, 30, KEY_ATTACK);
    CHECK(lines_with("on_tick of hero 1", "left out") == 1 && failed(&p, 60, KEY_ATTACK) == 1 && failed(&p, 120, 0) == 0 && failed(&p, 10, 0) == 0 && x_of(&p, HERO) > 5);
    end(&p);

    // Somebody else's mistake while he is tried: that one is counted as always, and he comes back.
    p = play(GAME("function hero.on_tick(me, state, input) me.x = me.x + 1 if input:down('attack') then me.word.x = 1 end if state.n > 40 then qge.spawn('arrow', 1, 1) end end function arrow.on_spawn(me, state) state.shots = state.shots + 1 me.word.x = 1 end", ""), true);
    CHECK(failed(&p, 10, KEY_ATTACK) == 10 && failed(&p, 60, 0) == 0);
    const uint32_t bad = failed(&p, 60, 0);
    if (bad > 32 || x_of(&p, HERO) < 28) printf("  %u failed, he is at %g\n%s", bad, (double)x_of(&p, HERO), heard), CHECK(false);
    end(&p);
}

TEST(slips_a_kind_comes_back) {
    // While a key is held all of them fail, and after that none.
    Play p = play(GAME("function imp.on_tick(me, state, input) state.imps = state.imps + 1 if input:down('attack') then me.word.x = 1 end end", ""), true);
    CHECK(failed(&p, 30, KEY_ATTACK) == 30 && failed(&p, 60, 0) == 0 && number_in(&p, "imps") == 0);
    CHECK(failed(&p, 1, 0) == 0 && number_in(&p, "imps") == 1);    // tried with one
    CHECK(failed(&p, 10, 0) == 0 && number_in(&p, "imps") == 41 && lines_with("", "left out") == 4);
    end(&p);

    // Three of four are broken: the kind is tried with the fourth, and that one is well from then on. The three rest, each by itself.
    p = play(GAME("function imp.on_tick(me, state) if me.id < 5 then me.word.x = 1 end state.imps = state.imps + 1 end", ""), true);
    CHECK(failed(&p, 90, 0) == 30 && failed(&p, 1, 0) == 0 && number_in(&p, "imps") == 1);
    const uint32_t bad = failed(&p, 1000, 0);
    if (bad > 15 || number_in(&p, "imps") != (int)(1001 - bad)) printf("  %u failed, %d\n%s", bad, number_in(&p, "imps"), heard), CHECK(false);
    CHECK(lines_with("", "left out") == 4);
    end(&p);

    // All broken, for a minute: nearly nothing.
    p = play(GAME("function imp.on_tick(me, state) me.word.x = 1 end", ""), true);
    const uint32_t lost = failed(&p, 3600, 0);
    CHECK(lost < 40 && lines_with("", "left out") == 4);
    end(&p);

    // One well and more broken than anybody counts: it may not begin anew each time that the well one is tried.
    static char many[4096];
    size_t n = (size_t)snprintf(many, sizeof many, "qge scene 2\n");
    for (int i = 0; i < 40; i++) n += (size_t)snprintf(many + n, sizeof many - n, "[thing]\nkind = imp\nat = %d 0 0\n", i * 2);
    p = play(GAME("function imp.on_tick(me, state) if me.id % 20 ~= 0 then me.word.x = 1 end state.imps = state.imps + 1 end", ""), true);
    CHECK(session_set_scene(p.s, "one", many, n) && session_start(p.s, 1));
    const uint32_t of_many = failed(&p, 3600, 0);
    if (of_many > 200) printf("  %u of 3600 ticks were lost\n", of_many), CHECK(false);
    end(&p);
}

// The player hears that something does not work any more, and whoever makes the game never does.
TEST(slips_hurt) {
    static const char CODE[] = GAME("function hero.on_tick(me, state, input) me.x = me.x + 1 if input:down('attack') then me.word.x = 1 end end", "if input:pressed('use') then qge.load_scene('two') end");
    Play p = play(CODE, true);
    CHECK(failed(&p, 609, KEY_ATTACK) == 13 && !session_hurt(p.s));
    CHECK(failed(&p, 2, KEY_ATTACK) == 0 && session_hurt(p.s));    // ten seconds
    CHECK(failed(&p, 1, KEY_USE) == 0 && !session_hurt(p.s));      // in the next room all is well
    end(&p);

    // Short ones that the page never sees.
    p = play(GAME("", "if input:down('attack') then state.gone.far = 1 end"), true);
    for (int i = 0; i < 5; i++) CHECK(failed(&p, 11, KEY_ATTACK) == 11 && failed(&p, 100, 0) == 0 && !session_hurt(p.s));
    CHECK(failed(&p, 5, KEY_ATTACK) == 5 && !session_hurt(p.s) && failed(&p, 1, 0) == 0 && session_hurt(p.s));
    static uint8_t save[SESSION_SAVE_BYTES];
    const size_t bytes = p.rules.save(p.s, save, sizeof save);
    CHECK(bytes && p.rules.load(p.s, save, bytes) && !session_hurt(p.s) && failed(&p, 1, 0) == 0 && !session_hurt(p.s));
    CHECK(failed(&p, 70, KEY_ATTACK) == 70 && failed(&p, 1, 0) == 0 && session_hurt(p.s) && session_start(p.s, 1) && !session_hurt(p.s));
    end(&p);

    // An imp that is dead does not stop working.
    p = play(GAME("function imp.on_tick(me, state) if me.id == 3 then me.word.x = 1 end end", "if state.n == 100 then qge.things('imp')[2]:remove() end"), true);
    CHECK(failed(&p, 1500, 0) == 11 && !session_hurt(p.s));
    end(&p);

    p = play(CODE, false);
    CHECK(failed(&p, 1000, KEY_ATTACK) == 1000 && !session_hurt(p.s));
    end(&p);
}

TEST(slips_main_lua_is_never_left_out) {
    Play p = play(GAME("", "if state.n > 5 then state.gone.far = 1 end"), true);
    CHECK(failed(&p, 125, 0) == 120 && session_failures(p.s) == 120 && !strstr(heard, "left out"));
    CHECK(session_start(p.s, 1) && session_failures(p.s) == 0);    // or the page would come back at once
    end(&p);

    p = play(GAME("function imp.on_remove(me, state) if me.id == 3 then me.word.x = 1 end end function hero.on_tick(me, state) local it = qge.things('imp')[2] if it and state.n < 3 then it:remove() end end",
                  "local ok = pcall(function() qge.things('imp')[1].word.x = 1 end) assert(not ok)"), true);
    CHECK(failed(&p, 50, 0) == 10 && session_world(p.s)->count == 3 && lines_with("on_remove of imp 3", "left out") == 1);       // whose mistake it is, and not who asked for it. The imp goes without a word
    end(&p);
}

// What is no error until the tick is saved has no line of its own. The culprit is found all the same.
TEST(slips_find_who_spoils_the_state) {
    static const char *const SPOIL[] = {"state.act = function() end", "state.a = {} state.b = state.a", "state.far = 0 / 0", "me.list = {} me.other = me.list", "state.big = ('x'):rep(300000)"};
    for (size_t i = 0; i < sizeof SPOIL / sizeof *SPOIL; i++) {
        char code[2048];
        snprintf(code, sizeof code, GAME("function imp.on_tick(me, state) state.imps = state.imps + 1 if me.id == 4 then %s end end function hero.on_tick(me) me.x = me.x + 1 end", ""), SPOIL[i]);
        Play p = play(code, true);
        const uint32_t bad = failed(&p, 60, 0);
        if (bad > 20 || !lines_with("on_tick of imp 4", "left out") || lines_with("left out", "") != 1) printf("  %s: %u failed\n%s", SPOIL[i], bad, heard), CHECK(false);
        CHECK(number_in(&p, "imps") == 3 * (int)(60 - bad) && x_of(&p, HERO) == (float)(60 - bad));
        end(&p);
    }
    Play p = play(GAME("function imp.on_tick(me, state) end", "if state.n > 2 then state.act = function() end end"), true);
    CHECK(failed(&p, 100, 0) == 98 && !strstr(heard, "left out") && session_failures(p.s) == 98);
    end(&p);
}

TEST(slips_that_take_long_are_few) {
    static const char *const SLOW[] = {"while true do end", "local t = {} for i = 1, 1e9 do t[i] = { i, i, i } end", "('a'):rep(60):find(('a-'):rep(40) .. 'b')"};
    for (size_t i = 0; i < sizeof SLOW / sizeof *SLOW; i++) {
        char code[2048];
        snprintf(code, sizeof code, GAME("function imp.on_tick(me, state) if me.id < 4 then %s end end function hero.on_tick(me) me.x = me.x + 1 end", ""), SLOW[i]);
        Play p = play(code, true);
        const uint64_t start = plat_now_ns();
        const uint32_t bad = failed(&p, 30, 0);
        printf("  %s: %.0f ms for %u tries\n", SLOW[i], (double)(plat_now_ns() - start) * 1e-6, bad);
        CHECK(bad == 4 && x_of(&p, HERO) == 26 && lines_with("main.lua:2:", "left out") == 2);
        end(&p);
        snprintf(code, sizeof code, GAME("", "%s"), SLOW[i]);
        p = play(code, true);
        CHECK(failed(&p, 10, 0) == 10 && session_failures(p.s) == 120);              // the page comes after ten of these
        end(&p);
    }
}

// Ten kinds that all call one function with a mistake: nobody waits ten times as long as for one.
TEST(slips_in_a_shared_file) {
    static char main_lua[4096], scene[2048];
    size_t n = (size_t)snprintf(main_lua, sizeof main_lua, "local shared = require 'shared' local g = { scene = 'many', kinds = {} }\nfor i = 1, 10 do g.kinds['k' .. i] = { on_tick = function(me, state) shared.step(me) state.imps = state.imps + 1 end } end\n"
                                                           "function g.new_state() return { n = 0, imps = 0 } end function g.on_tick(state) state.n = state.n + 1 end return g"), at = (size_t)snprintf(scene, sizeof scene, "qge scene 2\n");
    CHECK(n < sizeof main_lua);
    for (int i = 0; i < 40; i++) at += (size_t)snprintf(scene + at, sizeof scene - at, "[thing]\nkind = k%d\nat = %d 0 0\n", i % 10 + 1, i);
    static const char SHARED[] = "local s = {}\nfunction s.step(me)\n  local x = me.nobody + 1\nend\nreturn s";
    const ScriptFile files[] = {{"main.lua", main_lua, n}, {"shared.lua", SHARED, sizeof SHARED - 1}};
    Play p = play(GAME("", ""), true);
    CHECK(session_set_scene(p.s, "many", scene, at) && session_load_scripts(p.s, files, 2) && session_start(p.s, 1));
    const uint32_t bad = failed(&p, 200, 0);
    printf("  %u ticks were lost\n", bad);
    CHECK(bad < 120 && number_in(&p, "n") == (int)(200 - bad) && lines_with("shared.lua:3:", "of every k") == 10);
    end(&p);
}

// ---- the hand ----
#define DESK(rest) "local g = { docs = { form = { w = 200, h = 200, items = { { region = 'box', x = 0, y = 0, w = 100, h = 200 }, { region = 'rest', x = 100, y = 0, w = 100, h = 200 } } } }, stamps = { yes = { text = 'YES', key = 1 } } } function g.new_state() return { n = 0, clicks = 0, prints = 0, drops = 0 } end " \
    "function g.on_start(state) qge.add_paper('form', 500, 500) end function g.on_tick(state) state.n = state.n + 1 if state.trap then state.gone.far = 1 end end function g.on_draw() end\n" rest " return g"
static InputFrame hand(int x, int y, uint8_t buttons) { return (InputFrame){.cursor_x = (int16_t)(x * 16), .cursor_y = (int16_t)(y * 16), .buttons = buttons}; }
static uint32_t press(Play *p, int x, int y, uint8_t button, uint32_t down, uint32_t up) {
    uint32_t bad = 0;
    const InputFrame on = hand(x, y, button), off = hand(x, y, 0);
    for (uint32_t i = 0; i < down; i++) bad += !p->rules.step(p->s, &on);
    for (uint32_t i = 0; i < up; i++) bad += !p->rules.step(p->s, &off);
    return bad;
}

TEST(slips_of_the_hand_are_dropped) {
    Play p = play(DESK("function g.on_stamp(state, stamp) state.prints = state.prints + 1 if stamp.region == 'box' then state.gone.far = 1 end end "
                       "function g.on_click(state, click) state.clicks = state.clicks + 1 if click.region == 'box' then state.gone.far = 1 end end "
                       "function g.on_drop(state, drop) state.drops = state.drops + 1 if drop.x > 700 then state.gone.far = 1 end end"), true);
    CHECK(press(&p, 550, 500, BUTTON_LEFT, 3, 30) == 0 && number_in(&p, "clicks") == 1);
    CHECK(press(&p, 450, 500, BUTTON_LEFT, 3, 30) == 10 && number_in(&p, "clicks") == 1 && number_in(&p, "n") == 56);
    CHECK(lines_with("main.lua:2: attempt to index a nil value", "this click is dropped") == 1);
    CHECK(press(&p, 450, 500, BUTTON_LEFT, 3, 30) == 1 && lines_with("dropped", "") == 1);       // it is known by now
    CHECK(press(&p, 550, 500, BUTTON_LEFT, 3, 30) == 0 && number_in(&p, "clicks") == 2);         // and the others still work

    CHECK(press(&p, 550, 500, BUTTON_RIGHT, 3, 3) == 0 && number_in(&p, "prints") == 1 && session_desk(p.s)->stamp_count == 1);
    CHECK(press(&p, 450, 500, BUTTON_RIGHT, 30, 3) == 10 && number_in(&p, "prints") == 1 && session_desk(p.s)->stamp_count == 1);        // no ink of a print that nobody heard of
    CHECK(lines_with("on", "this print is dropped") == 1);

    CHECK(press(&p, 550, 500, BUTTON_LEFT, 3, 0) == 0 && press(&p, 800, 500, BUTTON_LEFT, 3, 30) == 10 && number_in(&p, "drops") == 0);
    CHECK(session_desk(p.s)->held < 0 && session_desk(p.s)->papers[0].x / 16 > 700 && lines_with("this paper put down is dropped", "") == 1);
    CHECK(session_failures(p.s) == 0);
    end(&p);

    // on_click works, and on_tick stumbles over what it left: without the click the game is as good as before.
    p = play(DESK("function g.on_stamp() end function g.on_click(state, click) state.trap = true end"), true);
    CHECK(press(&p, 100, 100, BUTTON_LEFT, 3, 30) == 10 && number_in(&p, "n") == 23 && lines_with("main.lua:1:", "this click is dropped") == 1);
    end(&p);
    p = play(DESK("function g.on_stamp() end function g.on_click(state, click) state.f = function() end end"), true);
    CHECK(press(&p, 100, 100, BUTTON_LEFT, 3, 30) == 10 && number_in(&p, "n") == 23);
    end(&p);
    p = play(DESK("function g.on_stamp() end function g.on_click(state, click) while true do end end"), true);
    CHECK(press(&p, 100, 100, BUTTON_LEFT, 3, 30) == 2 && number_in(&p, "n") == 31);
    end(&p);

    p = play(DESK("function g.on_stamp() end function g.on_click(state, click) state.gone.far = 1 end"), false);
    CHECK(press(&p, 100, 100, BUTTON_LEFT, 3, 30) == 30 && session_paused(p.s) && !heard[0]);
    end(&p);
}

// ---- pictures ----
static uint32_t draws(Play *p, uint32_t pictures) {                // returns how many commands the last one has
    static DrawList desk, lens;
    static uint8_t memory[8 * 1024 * 1024];
    if (!desk.insts) {
        Arena arena = arena_make(memory, sizeof memory);
        static _Alignas(16) uint8_t letters[TEXT_ARENA_BYTES];     // the message of a game that is being made needs them, and other tests may have taken theirs away
        enum { FONT_CAP = 32 * 1024 * 1024 };
        void *font = malloc(FONT_CAP);
        Arena own = arena_make(letters, sizeof letters);
        FILE *f = fopen(QGE_TEST_FONT, "rb");
        const size_t bytes = f ? fread(font, 1, FONT_CAP, f) : 0;
        if (f) fclose(f);
        CHECK(bytes && text_init(&own, font, bytes));
        free(font);
        CHECK(draw_list_init(&desk, &arena, 16384, 1024, 256) && draw_list_init(&lens, &arena, 16384, 1024, 256));
    }
    for (uint32_t i = 0; i < pictures; i++) {
        p->rules.step(p->s, &(InputFrame){0});
        session_draw(p->s, 1, plat_view(1280, 720), 1280, 720, 0, 0, &desk, &lens);
    }
    return p->s->command_count;
}
#define DRAWN(under, over) "local g = { docs = {} } function g.new_state() return { n = 0 } end function g.on_start(state) end function g.on_tick(state) state.n = state.n + 1 end\n" \
    "function g.on_draw_under(state)\n" under " end function g.on_draw(state)\n" over " end return g"
TEST(slips_in_a_picture) {

    char code[1024];

#define RECT "qge.draw_rect(1, 1, 5, 5, 0xFFFFFFFF) "
    Play p = play(DRAWN(RECT "local x = nil + 1", RECT RECT "state.gone.far = 1 " RECT), true);
    CHECK(draws(&p, 50) == 3 && p.s->under_count == 1 && number_in(&p, "n") == 50 && !session_paused(p.s));
    CHECK(lines_with("main.lua:3: attempt to perform arithmetic", "") == 1);
    end(&p);
    p = play(DRAWN(RECT, RECT RECT "state.gone.far = 1 " RECT), true);
    CHECK(draws(&p, 50) == 3 && lines_with("main.lua:4: attempt to index", "") == 1 && lines_with("at main.lua", "") == 1);
    end(&p);
    p = play(DRAWN(RECT, RECT "state.n = 1"), true);              // it may still not touch the state
    CHECK(draws(&p, 50) == 2 && number_in(&p, "n") == 50 && lines_with("state was changed by on_draw", "") + lines_with("changed by", "") > 0);
    end(&p);

    // An endless loop takes its time with every picture, so it is not tried with every picture. The other one is drawn meanwhile.
    p = play(DRAWN(RECT, RECT "while true do end"), true);
    const uint64_t start = plat_now_ns();
    CHECK(draws(&p, 1) == 2 && draws(&p, 1) == 1 && draws(&p, 239) == 1 && draws(&p, 1) == 2);
    CHECK(draws(&p, 238) == 1 && number_in(&p, "n") == 480 && p.s->under_count == 1);
    const double ms = (double)(plat_now_ns() - start) * 1e-6;
    printf("  480 pictures with an endless loop: %.0f ms\n", ms);
    CHECK(lines_with("script ran too long", "") == 1);
    end(&p);

    snprintf(code, sizeof code, "%s", DRAWN(RECT, "local x = nil + 1"));
    p = play(code, false);
    draws(&p, 3);
    CHECK(session_paused(p.s) && strstr(session_error(p.s), "main.lua:4: attempt") && !heard[0]);
    end(&p);
}
