// A session with a room: the game in tests/projects/room, played by a robot. World and script are stepped, undone, saved and hashed together.
#include "base/test.h"
#include "session/robot.h"
#include "session/inner.h"
#include "text/text.h"
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

enum { FILES = 5, FILE_CAP = 16 * 1024 };
static const char *const NAMES[FILES] = {"arrow.lua", "hero.lua", "imp.lua", "main.lua", "torch.lua"};
static char texts[FILES][FILE_CAP], arena[FILE_CAP], cellar[FILE_CAP];
static ScriptFile files[FILES];
static uint8_t save[SESSION_SAVE_BYTES], again[SESSION_SAVE_BYTES];

static size_t read_text(const char *path, char *out) {
    FILE *f = fopen(path, "rb");
    if (!f) { printf("cannot open %s\n", path); exit(1); }
    const size_t bytes = fread(out, 1, FILE_CAP - 1, f);
    fclose(f);
    out[bytes] = 0;
    return bytes;
}
static void read_room(void) {
    for (int i = 0; i < FILES; i++) {
        char path[100];
        snprintf(path, sizeof path, "tests/projects/room/%s", NAMES[i]);
        const size_t bytes = read_text(path, texts[i]);
        files[i] = (ScriptFile){NAMES[i], texts[i], bytes};
    }
    read_text("tests/projects/room/scenes/arena.scene", arena);
    read_text("tests/projects/room/scenes/cellar.scene", cellar);
}
static void log_line(const char *text) { printf("  %s\n", text); }

static Session *new_session(void) {
    if (!files[0].name) read_room();
    Session *s = session_create(malloc(session_bytes()), session_bytes(), 0, log_line);
    if (!s) { printf("no session\n"); exit(1); }
    CHECK(session_set_scene(s, "arena.scene", arena, strlen(arena)) && session_set_scene(s, "cellar", cellar, strlen(cellar)));
    return s;
}
static void free_session(Session *s) {
    session_destroy(s);
    free(s);
}
static bool good(Session *s) {
    if (!session_error(s)[0]) return true;
    printf("  %s\n", session_error(s));
    return false;
}
static Session *open_room(uint64_t seed) {
    Session *s = new_session();
    CHECK(session_load_scripts(s, files, FILES) && session_start(s, seed) && good(s));
    return s;
}
static bool one_script(Session *s, const char *code) { return session_load_scripts(s, &(ScriptFile){"main.lua", code, strlen(code)}, 1); }

// One session goes straight on. The other is saved and loaded, gets its scripts again, and loses its memory of ways, at random ticks.
TEST(session_room_interrupted_plays_the_same) {
    const uint32_t ticks = (uint32_t)test_option("room_ticks", test_rounds(2400));
    Session *s = open_room(5), *other = open_room(5), *spare = open_room(77);
    SimRules straight = session_rules(s), broken = session_rules(other), third = session_rules(spare);
    Robot play = new_robot(11);
    Pcg32 chance;
    pcg32_seed(&chance, 12, 1);
    uint32_t saves = 0, reloads = 0, most = 0, kinds = 0, cellar_ticks = 0;
    for (uint32_t t = 0; t < ticks; t++) {
        const InputFrame in = robot(&play, t);
        const uint32_t what = pcg32_below(&chance, 40);
        if (what < 2) {
            const size_t bytes = broken.save(other, save, sizeof save);
            CHECK(bytes > 0);
            if (what == 1) {                                       // into another session, and that one plays on
                CHECK(third.load(spare, save, bytes));
                Session *was = other;
                other = spare;
                spare = was;
                broken = session_rules(other);
                third = session_rules(spare);
            } else CHECK(broken.load(other, save, bytes));
            CHECK(broken.save(other, again, sizeof again) == bytes && memcmp(save, again, bytes) == 0);
            saves++;
        } else if (what == 2) {
            CHECK(session_load_scripts(other, files, FILES));
            reloads++;
        }
        const bool ok = straight.step(s, &in) && good(s);
        CHECK(ok && broken.step(other, &in) && good(other));
        if (sim_hash(&straight) != sim_hash(&broken)) {
            SimSection a[SIM_MAX_SECTIONS], b[SIM_MAX_SECTIONS];
            const uint32_t n = straight.sections(s, a);
            broken.sections(other, b);
            for (uint32_t i = 0; i < n; i++)
                if (a[i].hash != b[i].hash) printf("  %s differs at tick %u\n", a[i].name, t);
            CHECK(!"the same game");
            break;
        }
        const World *w = session_world(s);
        if (w->count > most) most = w->count;
        cellar_ticks += w->scene.camera_turn != 0;
        for (uint32_t i = 0; i < w->count; i++) kinds |= 1u << (hash_name(w->things[i].kind) & 31);
    }
    printf("  %u ticks, %u saves, %u reloads, %u things at most, %u ticks in the cellar\n", ticks, saves, reloads, most, cellar_ticks);
    CHECK(saves > 10 && reloads > 10 && most > 200);
    CHECK((kinds >> (hash_name("arrow") & 31) & 1) && cellar_ticks > 100 && cellar_ticks < ticks - 100);     // he shoots, and dies
    test_digest("session_room", sim_hash(&straight));
    free_session(s);
    free_session(other);
    free_session(spare);
}

// The file sits next to this program, so test runs from two build folders cannot meet.
static bool program_path(char *path, size_t cap, const char *extension) {
    char program[1024] = {0};
#ifdef _WIN32
    char *found = NULL;
    if (_get_pgmptr(&found) == 0 && found) snprintf(program, sizeof program, "%s", found);
#else
    FILE *f = fopen("/proc/self/cmdline", "rb");
    if (f && fread(program, 1, sizeof program - 1, f) == 0) program[0] = 0;
    if (f) fclose(f);
#endif
    const int n = snprintf(path, cap, "%s%s", program, extension);
    return program[0] && n > 0 && (size_t)n < cap;
}

enum { REPLAY_CAP = 8 * 1024 * 1024 };

// Started by the next test with --child=1. On its own it has nothing to do.
TEST(session_room_child_process) {
    if (!test_option("child", 0)) return;
    char path[1100];
    CHECK(program_path(path, sizeof path, ".room"));
    FILE *f = fopen(path, "rb");
    uint8_t *file = malloc(REPLAY_CAP);
    const size_t bytes = f ? fread(file, 1, REPLAY_CAP, f) : 0;
    if (f) fclose(f);
    Session *s = open_room(1);
    const SimRules rules = session_rules(s);
    const ReplayResult r = replay_verify(file, bytes, &rules);
    if (!r.ok) printf("  %s\n", r.message);
    CHECK(r.ok && r.ticks > 0);
    free_session(s);
    free(file);
}

// --room_ticks=36000 --write=1 leaves ten minutes in build/room.replay, for `qge replay tests/projects/room build/room.replay`.
TEST(session_room_replays_in_a_new_process) {
    const uint32_t ticks = (uint32_t)test_option("room_ticks", 1500);
    Session *s = open_room(21);
    const SimRules rules = session_rules(s);
    uint8_t *file = malloc(REPLAY_CAP);
    ReplayWriter w;
    replay_begin(&w, file, REPLAY_CAP);
    CHECK(replay_segment(&w, &rules, 21));
    Robot play = new_robot(21);
    for (uint32_t t = 0; t < ticks; t++) {
        const InputFrame in = robot(&play, t);
        CHECK(rules.step(s, &in) && replay_tick(&w, &rules, &in));
    }
    const size_t bytes = replay_end(&w, &rules);
    char path[1100], program[1100], command[2300];
    CHECK(bytes > 0 && program_path(path, sizeof path, ".room") && program_path(program, sizeof program, ""));
    if (test_option("write", 0)) snprintf(path, sizeof path, "build/room.replay");
    FILE *f = fopen(path, "wb");
    CHECK(f && fwrite(file, 1, bytes, f) == bytes);
    if (f) fclose(f);
    if (!test_option("write", 0)) {
#ifdef _WIN32
        snprintf(command, sizeof command, "\"\"%s\" --filter=session_room_child_process --child=1\"", program);   // cmd strips the outer quotes
#else
        snprintf(command, sizeof command, "\"%s\" --filter=session_room_child_process --child=1", program);
#endif
        CHECK_EQ(system(command), 0);
        remove(path);
    }
    test_digest("session_room_replay", sim_hash(&rules));
    free_session(s);
    free(file);
}

// ---- a game that keeps something outside of its state, ./check script ----
static bool load_again(void *state) { return session_load_scripts(state, files, FILES); }
static bool hides_nothing(uint32_t ticks, uint32_t every, char *why, size_t why_bytes) {
    Session *a = new_session(), *b = new_session();
    const SimRules straight = session_rules(a), reloaded = session_rules(b);
    InputFrame *inputs = malloc(ticks * sizeof *inputs);
    Robot play = new_robot(31);
    for (uint32_t t = 0; t < ticks; t++) inputs[t] = robot(&play, t);
    CHECK(load_again(a) && load_again(b));
    const HiddenStateTest test = {&straight, &reloaded, load_again, save, sizeof save};
    const bool ok = script_hidden_state(&test, 42, inputs, ticks, every, why, why_bytes);
    free(inputs);
    free_session(a);
    free_session(b);
    return ok;
}

TEST(script_hidden_state_in_a_room) {
    char why[256] = "";
    const uint32_t ticks = test_option("script_full", 0) ? 20000 : (uint32_t)test_rounds(1200);
    if (!hides_nothing(ticks, 100, why, sizeof why)) printf("  tests/projects/room: %s\n", why);
    CHECK(why[0] == 0 && hides_nothing((uint32_t)test_rounds(700), 7, why, sizeof why));

    // An imp that counts in a file-level local, as somebody would write it.
    static char wrong[FILE_CAP];
    static const char TICK[] = "function Imp.on_tick(me, state, input)";
    const ScriptFile was = files[2];
    const char *at = strstr(was.text, TICK);
    CHECK(at != NULL);
    if (!at) return;
    snprintf(wrong, sizeof wrong, "local steps = 0 %.*s%s steps = steps + 1 if steps %% 900 == 0 then me.hp = me.hp - 1 end %s", (int)(at - was.text), was.text, TICK, at + strlen(TICK));
    files[2].text = wrong;
    files[2].len = strlen(wrong);
    CHECK(!hides_nothing(600, 100, why, sizeof why));
    printf("  %s\n", why);
    CHECK(strstr(why, "the script keeps data outside state, for example a counter in a file-level local") != NULL);
    files[2] = was;
}

#define GAME(kinds, tick) "local imp = { radius = 0.3 } " kinds " local g = { scene = 'one', kinds = { imp = imp } } function g.new_state() return { n = 0 } end " \
                          "function g.on_tick(state, input) " tick " end return g"
static const char ONE[] = "qge scene 2\n[thing]\nkind = imp\nat = 1 -2 0\n", TWO[] = "qge scene 2\n[thing]\nkind = imp\nat = 1 -2 0\n[thing]\nat = 3 -3 0\n";

// A clock that is made up here calls the ticks, as the program does. qge.slow(0.25, 40) in tick 20 makes 30 of them four times as long,
// and in the ten after those it gets faster again.
static uint32_t pace_after(uint32_t tick) {                        // written from the text of the api, in thousandths
    const uint32_t gone = tick - 20;
    return tick < 20 || gone >= 40 ? 1000 : gone < 30 ? 250 : 1000 - 750 * (40 - gone) / 11;
}
TEST(session_slow_time_comes_at_the_right_moment) {
    static const char CODE[] = GAME("function imp.on_tick(me, state) me.x = me.x + 0.01 me.turn = me.turn + qge.random(9) end",
                                    "state.t = (state.t or 0) + 1 if state.t == 30 then qge.freeze(5) end if state.t == 20 then qge.slow(%s) end");
    static const char SCENE[] = "qge scene 2\n[thing]\nid = 1\nkind = imp\nvelocity = 0.5 0 0\n";
    enum { TICKS = 120 };
    char slow[sizeof CODE + 16], usual[sizeof CODE + 16];
    snprintf(slow, sizeof slow, CODE, "0.25, 40");
    snprintf(usual, sizeof usual, CODE, "1");
    Session *s = new_session(), *spare = new_session(), *plain = new_session();
    static double due[TICKS + 1];                                  // when each tick has to come, in ns
    for (uint32_t t = 0; t < TICKS; t++) due[t + 1] = due[t] + 1e9 / 60 * 1000 / pace_after(t);
    CHECK(session_pace(s) == 1000);
    for (int round = 0; round < 4; round++) {                      // pictures of 144 a second, of any time, one of 200 ms in the middle, and saved in between
        Session *const all[] = {s, spare, plain};
        for (int i = 0; i < 3; i++) CHECK(session_set_scene(all[i], "one", SCENE, strlen(SCENE)) && one_script(all[i], all[i] == plain ? usual : slow) && session_start(all[i], 5) && good(all[i]));
        SimRules rules = session_rules(s), other = session_rules(plain);
        const InputFrame in = {0};
        SimClock c = {0};
        Pcg32 r;
        pcg32_seed(&r, (uint64_t)round, 18);
        uint64_t time = 0;
        uint32_t tick = 0, unlike = 0;
        bool right = true, stalled = false;
        while (tick < TICKS && right) {
            uint64_t next = time + (round == 0 ? 6944444 : 1 + pcg32_below(&r, 20000000));
            if (round == 2 && tick == 30 && !stalled) next = time + 200000000, stalled = true;                 // three ticks fit, and none is lost
            sim_clock_add(&c, next - time);
            time = next;
            while (tick < TICKS && sim_clock_tick(&c, session_pace(s))) {
                right &= rules.step(s, &in) && other.step(plain, &in);
                tick++;
                right &= due[tick] <= (double)time + 0.01;
                unlike += sim_hash(&rules) != sim_hash(&other);
                right &= (sim_hash(&rules) == sim_hash(&other)) == (tick < 20 || tick >= 60);                 // while it lasts, it is a part of the world
            }
            right &= tick == TICKS || due[tick + 1] >= (double)time - 0.01;
            if (round != 3) continue;
            const size_t bytes = rules.save(s, save, sizeof save);                                              // the clock is not in it, and goes on
            Session *was = s;
            s = spare, spare = was, rules = session_rules(s);
            right &= bytes > 0 && rules.load(s, save, bytes);
        }
        if (!right) printf("  round %d, tick %u at %llu ns, due at %.3f\n", round, tick, (unsigned long long)time, due[tick]);
        CHECK(right && unlike == 40 && c.dropped_ticks == 0 && sim_hash(&rules) == sim_hash(&other));
    }
    printf("  40 ticks took %.3f s and not %.3f\n", (due[60] - due[20]) / 1e9, 40.0 / 60);
    free_session(s), free_session(spare), free_session(plain);
}

// F5 on the Scene screen: any room can be the first one. It stays that when the start failed and the scripts were repaired.
TEST(session_room_starts_in_any_room) {
    Session *s = new_session();
    CHECK(session_set_scene(s, "one", ONE, strlen(ONE)) && session_set_scene(s, "two", TWO, strlen(TWO)));
    CHECK(one_script(s, GAME("", "")));
    CHECK(session_start_in(s, 1, "two") && session_world(s)->count == 2);
    CHECK(session_start(s, 1) && session_world(s)->count == 1);
    CHECK(session_start_in(s, 1, NULL) && session_world(s)->count == 1);
    CHECK(!session_start_in(s, 1, "three") && strstr(session_error(s), "there is no scenes/three.scene"));
    CHECK(session_start_in(s, 1, "two") && session_paused(s) == false);
    CHECK(one_script(s, GAME("function imp.on_spawn(me) error('no') end", "")) && !session_start_in(s, 1, "two"));
    CHECK(one_script(s, GAME("", "")) && session_world(s)->count == 2);     // the repaired one starts by itself, in the same room
    CHECK(one_script(s, "return { new_state = function() return {} end, docs = {}, on_start = function() end, on_tick = function() end, on_stamp = function() end, on_draw = function() end }"));
    CHECK(!session_start_in(s, 1, "one") && strstr(session_error(s), "game.scene = \"one\""));
    CHECK(session_start(s, 1));
    free_session(s);
}

TEST(session_room_undoes_a_failed_tick) {
    Session *s = new_session();
    SimRules rules = session_rules(s);
    const InputFrame in = {0};
    CHECK(session_set_scene(s, "one", ONE, strlen(ONE)));
    CHECK(one_script(s, GAME("function imp.on_tick(me, state) me.x = me.x + 1 state.n = state.n + 1 qge.spawn('imp', 5, 5) me.hp = 5 if state.stop then error('stop') end end", "")) && session_start(s, 1));
    for (int i = 0; i < 3; i++) CHECK(rules.step(s, &in));
    CHECK(session_world(s)->count == 8);                           // 1, 2, 4: every one adds one
    CHECK(one_script(s, GAME("function imp.on_tick(me, state) me.x = me.x + 1 qge.spawn('imp', 5, 5) if me.id == 4 then local x = nil + 1 end if me.id > 2 then me:remove() end end", "qge.play('x')")));
    const uint64_t before = sim_hash(&rules);
    CHECK(!rules.step(s, &in) && session_paused(s) && strstr(session_error(s), "main.lua:1: attempt to perform arithmetic on a nil value"));
    CHECK(sim_hash(&rules) == before && session_world(s)->count == 8);
    uint32_t sound;
    CHECK_EQ(session_take_sounds(s, &sound, 1), 0);
    CHECK(one_script(s, GAME("", "")) && rules.step(s, &in) && session_world(s)->tick == 4);

    // Sparks are no part of the game, but those of a tick that never was are not shown either.
    CHECK(one_script(s, GAME("", "qge.sparks { x = 1, y = 2, count = 5 }")) && rules.step(s, &in) && s->sparks.next == 1);
    CHECK(one_script(s, GAME("", "qge.sparks { x = 1, y = 2 } local x = nil + 1")) && !rules.step(s, &in) && s->sparks.next == 1);
    free_session(s);
}

// In front of a player a mistake costs its tick and nothing else, and how much of a shake somebody wants to see is no part of the game.
TEST(session_room_goes_on_for_a_player) {
    static const char *const game = GAME("function imp.on_tick(me, state) me.x = me.x + 1 state.n = state.n + 1 end", "if input:down('attack') then local x = nil + 1 end");
    Session *s = new_session();
    SimRules rules = session_rules(s);
    session_for_player(s);
    CHECK(session_set_scene(s, "one", ONE, strlen(ONE)) && one_script(s, game) && session_start(s, 1));
    CHECK(!session_own_pause(s));
    uint32_t bad = 0, row = 0;
    for (int i = 0; i < 40; i++) {
        const uint64_t before = sim_hash(&rules);
        const bool ok = rules.step(s, &(InputFrame){.keys = i % 7 > 3 ? KEY_ATTACK : 0});
        row = ok ? 0 : row + 1;
        CHECK(!session_paused(s) && session_failures(s) == row);
        CHECK(ok ? sim_hash(&rules) != before : sim_hash(&rules) == before);
        CHECK(ok ? !session_error(s)[0] : strstr(session_error(s), "arithmetic on a nil value") != NULL);
        bad += !ok;
    }
    CHECK_EQ(bad, 16);
    CHECK(one_script(s, GAME("", "end g.own_pause = true do")) && session_own_pause(s));
    CHECK(!one_script(s, GAME("", "end g.own_pause = 1 do")) && strstr(session_error(s), "own_pause must be true or false") && session_own_pause(s));
    free_session(s);
    const InputFrame in = {0};

    s = new_session();
    rules = session_rules(s);
    CHECK(session_set_scene(s, "one", ONE, strlen(ONE)) && one_script(s, GAME("", "if state.n == 0 then qge.shake(0.5, 60) end state.n = 1")) && session_start(s, 1));
    CHECK(session_rumble(s) == 0);                         // the motors of a gamepad follow the shake: hard at first, then less and less
    float widest = 0, last = 2;
    for (int i = 0; i < 20; i++) {
        CHECK(rules.step(s, &in));
        const uint64_t hash = sim_hash(&rules);
        const Camera3D whole = drawn_camera(s, 1, 1920, 1080);
        const float hard = session_rumble(s);
        CHECK(hard > 0 && hard <= 1 && hard <= last);
        last = hard;
        session_set_shake(s, 0);
        CHECK(session_rumble(s) == 0);
        const Camera3D none = drawn_camera(s, 1, 1920, 1080);
        session_set_shake(s, 0.5f);
        const Camera3D half = drawn_camera(s, 1, 1920, 1080);
        session_set_shake(s, 1);
        const Camera3D same = drawn_camera(s, 1, 1920, 1080);
        const WorldView v = world_view(session_world(s), 1);
        CHECK(sim_hash(&rules) == hash && memcmp(&same, &whole, sizeof same) == 0);
        for (int k = 0; k < 3; k++) {
            const float off = whole.at[k] - v.at[k];
            if (off > widest) widest = off;
            CHECK(fabsf(none.at[k] - v.at[k]) < 1e-4f && fabsf(half.at[k] - v.at[k] - off / 2) < 1e-4f);
        }
    }
    CHECK(widest > 0.05f);
    for (int i = 0; i < 60; i++) CHECK(rules.step(s, &in));
    CHECK(session_rumble(s) == 0);
    free_session(s);
}

TEST(session_room_sounds_have_a_place) {
    static const char LEFT_AND_RIGHT[] = "qge scene 2\n[scene]\ncamera_distance = 18\ncamera_angle = 30\n";
    Session *s = new_session();
    SimRules rules = session_rules(s);
    const InputFrame in = {0};
    AudioPlay p[SOUND_QUEUE];
    CHECK(session_set_scene(s, "one", LEFT_AND_RIGHT, strlen(LEFT_AND_RIGHT)));
    CHECK(one_script(s, GAME("", "for i, x in ipairs { 0, 4, -4, 70, 400 } do qge.play('s' .. i, { x = x, y = 0, volume = 0.5, pitch = 0.75, vary = 0.2 }) end qge.play('s6', { x = 0, y = -12 }) qge.play('s7')")) && session_start(s, 1) && rules.step(s, &in));
    CHECK_EQ(session_take_plays(s, p, SOUND_QUEUE), 6);            // the fifth is 400 metres away
    CHECK(p[0].name == hash_name("s1") && p[0].side == 0 && p[0].volume == 0.5f && p[0].pitch == 0.75f && p[0].vary == 0.2f);
    CHECK(p[1].side > 0.3f && p[1].side < 0.6f && p[2].side == -p[1].side && p[1].volume < 0.5f && p[1].volume > 0.4f && p[2].volume == p[1].volume);
    CHECK(p[3].side == 0.8f && p[3].volume < 0.02f && p[3].volume > 0);
    CHECK(p[4].side == 0 && p[4].volume == 0.5f && p[5].side == 0 && p[5].volume == 1);
    CHECK_EQ(session_take_plays(s, p, SOUND_QUEUE), 0);
    // What has a place goes into the echo of the room, and what is far away more than it is heard. What has none is beside the ear.
    CHECK(p[0].echo == 0.5f && p[3].echo > 5 * p[3].volume && p[4].echo > 0.7f && p[5].echo == 0);
    float seconds;
    CHECK(session_echo(s, &seconds) == 0 && seconds == 1.5f);
    CHECK(one_script(s, GAME("", "local r = qge.room() r.echo, r.echo_seconds = 0.25, 3 qge.play('a', { x = 0, y = 0, echo = 0.5 }) qge.play('b', { echo = 1 })")) && rules.step(s, &in));
    CHECK(session_take_plays(s, p, SOUND_QUEUE) == 2 && p[0].echo == 0.5f && p[1].echo == 1 && session_echo(s, &seconds) == 0.25f && seconds == 3);

    // The camera is turned by a quarter: what was in front of it is at its side now.
    CHECK(one_script(s, GAME("", "qge.room().camera_turn = 90 qge.play('a', { x = 0, y = 4 }) qge.play('b', { x = 4, y = 0 })")) && rules.step(s, &in));
    CHECK(session_take_plays(s, p, SOUND_QUEUE) == 2 && p[0].side > 0.3f && p[1].side < 1e-4f && p[1].side > -1e-4f);

    // Twice in one tick is heard once: the one that is louder where the camera is, and with its side, whichever came first.
    static const char *const ORDERS[] = {"qge.play('a', { x = 0, y = 0, volume = 0.9 }) qge.play('a', { x = 60, y = 0 })", "qge.play('a', { x = 60, y = 0 }) qge.play('a', { x = 0, y = 0, volume = 0.9 })"};
    for (int i = 0; i < 2; i++) {
        CHECK(session_start(s, 1) && one_script(s, GAME("", "")));
        char code[1024];
        snprintf(code, sizeof code, "local imp = { hp = 3 } local g = { scene = 'one', kinds = { imp = imp } } function g.new_state() return { n = 0 } end function g.on_tick(state, input) %s end return g", ORDERS[i]);
        CHECK(one_script(s, code) && rules.step(s, &in));
        CHECK(session_take_plays(s, p, SOUND_QUEUE) == 1 && p[0].volume == 0.9f && p[0].side == 0);
    }
    // One that nobody can hear takes no place from one that somebody can.
    CHECK(one_script(s, GAME("", "for i = 1, 99 do qge.play('n' .. i, { x = 500, y = 0 }) end qge.play('a')")) && rules.step(s, &in));
    CHECK(session_take_plays(s, p, SOUND_QUEUE) == 1 && p[0].name == hash_name("a"));

    // Twice in one tick is heard once, as the louder one. In the next tick it is heard again. More than fit are not heard.
    CHECK(one_script(s, GAME("", "qge.play('a', { volume = 0.5 }) qge.play('a', { volume = 0.75, pitch = 2 }) qge.play('b') qge.play('a')  qge.play('a', { volume = 0.1 }) if state.many then for i = 1, 99 do qge.play('n' .. i) end end state.many = true")));
    CHECK(rules.step(s, &in));
    CHECK(session_take_plays(s, p, SOUND_QUEUE) == 2 && p[0].name == hash_name("a") && p[0].volume == 1 && p[0].pitch == 1 && p[1].name == hash_name("b"));
    CHECK(one_script(s, GAME("", "qge.play('a')")) && rules.step(s, &in) && rules.step(s, &in));
    CHECK_EQ(session_take_plays(s, p, SOUND_QUEUE), 2);
    CHECK(one_script(s, GAME("", "for i = 1, 99 do qge.play('n' .. i) end")) && rules.step(s, &in));
    CHECK(session_take_plays(s, p, SOUND_QUEUE) == SOUND_QUEUE && p[SOUND_QUEUE - 1].name == hash_name("n32"));

    // A tick that fails takes back its sounds, and the music it wanted.
    CHECK(one_script(s, GAME("", "qge.play('a') state.k = (state.k or 0) + 1 if state.k == 2 then qge.music('b') qge.play('b') error('x') end qge.music('a', { volume = 0.5 })")) && rules.step(s, &in));
    const uint64_t before = sim_hash(&rules);
    float volume;
    uint32_t fade;
    CHECK(!rules.step(s, &in) && sim_hash(&rules) == before && strcmp(session_music(s, &volume, &fade), "a") == 0 && volume == 0.5f);
    CHECK(session_take_plays(s, p, SOUND_QUEUE) == 1 && p[0].name == hash_name("a"));
    free_session(s);
}

// A door that is heard in the tick in which it leads to the next room is heard where it was.
TEST(session_room_sounds_before_the_next_room) {
    static const char HERE[] = "qge scene 2\n[scene]\ncamera_follow = hero\n[thing]\nid = 1\nkind = hero\n",
                      THERE[] = "qge scene 2\n[scene]\ncamera_follow = hero\n[thing]\nid = 1\nkind = hero\nat = 60 -60 0\n";
    Session *s = new_session();
    SimRules rules = session_rules(s);
    const InputFrame in = {0};
    AudioPlay p[SOUND_QUEUE];
    CHECK(session_set_scene(s, "one", HERE, strlen(HERE)) && session_set_scene(s, "two", THERE, strlen(THERE)));
    CHECK(one_script(s, "local hero = {} local g = { scene = 'one', kinds = { hero = hero } } function g.new_state() return { n = 0 } end "
                        "function hero.on_tick(me, state) state.n = state.n + 1 qge.play('step', { x = me.x, y = me.y }) if state.n == 3 then qge.load_scene('two') end end return g") && session_start(s, 1));
    for (int i = 1; i <= 5; i++) {
        CHECK(rules.step(s, &in) && session_take_plays(s, p, SOUND_QUEUE) == 1 && p[0].volume == 1 && p[0].side == 0);
        CHECK((world_next(session_world(s), 0) && world_thing(session_world(s), 1)->at[0] == 60) == (i >= 3));
    }
    free_session(s);
}

// Two rectangles for each of a large crowd fit. More than 1024 do not: the first ones are drawn, and the log says it once.
static uint32_t lines_said;
static void count_line(const char *text) { lines_said += strstr(text, "on_draw drew more than 1024 things") != NULL; }
TEST(session_room_draws_so_many_bars) {
    static DrawList desk, lens;
    const size_t bytes = 4 * 1024 * 1024;
    void *memory = malloc(bytes);
    Arena block = arena_make(memory, bytes);
    Session *s = session_create(malloc(session_bytes()), session_bytes(), 0, count_line);
    CHECK(draw_list_init(&desk, &block, 4096, 64, 64) && draw_list_init(&lens, &block, 4096, 64, 64) && session_set_scene(s, "one", ONE, strlen(ONE)));
    const PlatView view = plat_view(1280, 720);
    CHECK(one_script(s, GAME("", "") ) && session_start(s, 1));
    static const char BARS[] = "local g = { scene = 'one', kinds = { imp = {} } } function g.on_start() for i = 1, 400 do qge.spawn('imp', i / 100, 1) end end "
                               "function g.on_draw() for _, t in ipairs(qge.things('imp')) do local x, y = qge.to_screen(t, 1) qge.draw_rect(x, y, 9, 2, 255) qge.draw_rect(x, y, 5, 2, 0xFF0000FF) end %s end return g";
    char text[sizeof BARS + 80];
    snprintf(text, sizeof text, BARS, "");
    CHECK(one_script(s, text) && session_start(s, 1));
    session_draw(s, 0.5f, view, 1280, 720, 0, 0, &desk, &lens);
    CHECK(!*session_error(s) && s->command_count == 802 && lines_said == 0);
    snprintf(text, sizeof text, BARS, "for i = 1, 300 do qge.draw_rect(1, i, 1, 1, 255) end");
    CHECK(one_script(s, text));
    for (int i = 0; i < 3; i++) session_draw(s, 0.5f, view, 1280, 720, 0, 0, &desk, &lens);
    CHECK(!*session_error(s) && s->command_count == DRAW_COMMANDS && s->commands[DRAW_COMMANDS - 1].y == DRAW_COMMANDS - 802 && lines_said == 1);
    free_session(s);
    free(memory);
}

// Hints name the key that the player has, of what they hold, and a frame reaches the edge of every screen.
TEST(session_room_hints_and_edges) {
    static DrawList desk, lens;
    enum { FONT_CAP = 32 * 1024 * 1024, LISTS = 4 * 1024 * 1024 };
    static _Alignas(16) uint8_t for_text[TEXT_ARENA_BYTES];         // text keeps it for the tests that come later
    void *memory = malloc(LISTS), *blob = malloc(FONT_CAP);
    Arena block = arena_make(memory, LISTS), shelf = arena_make(for_text, sizeof for_text);
    FILE *f = fopen(QGE_TEST_FONT, "rb");
    const size_t bytes = f ? fread(blob, 1, FONT_CAP, f) : 0;
    if (f) fclose(f);
    CHECK(bytes && text_init(&shelf, blob, bytes));
    free(blob);
    Session *s = new_session();
    const SimRules rules = session_rules(s);
    CHECK(draw_list_init(&desk, &block, 4096, 64, 64) && draw_list_init(&lens, &block, 4096, 64, 64) && session_set_scene(s, "one", ONE, strlen(ONE)));
    CHECK(one_script(s, "local g = { scene = 'one', kinds = { imp = {} } } function g.on_draw() local l, t, r, b = qge.view() qge.draw_rect(l, t, r - l, b - t, 255) "
                        "qge.draw_text(qge.key('use') .. ', ' .. qge.key('attack') .. ', ' .. qge.key('walk'), 9, 9, 24) end return g") && session_start(s, 1));
    static const struct { int w, h, left, top, wide, high; } SCREENS[] = {{1280, 720, 0, 0, 1920, 1080}, {2560, 1080, -320, 0, 2560, 1080}, {1280, 800, 0, -60, 1920, 1200}};
    for (int i = 0; i < 3; i++) {
        session_draw(s, 1, plat_view(SCREENS[i].w, SCREENS[i].h), SCREENS[i].w, SCREENS[i].h, 0, 0, &desk, &lens);
        const DrawCommand *c = &s->commands[0];
        CHECK(!*session_error(s) && c->x == SCREENS[i].left && c->y == SCREENS[i].top && c->w == SCREENS[i].wide && c->h == SCREENS[i].high);
    }
    // A window that somebody shrinks to a line sees millions of units up and down. A script gets numbers that it may draw with.
    static const int LINES[][2] = {{1, 900}, {1600, 1}, {1, 16384}, {16384, 1}, {1, 1}};
    for (int i = 0; i < 5; i++) {
        session_draw(s, 1, plat_view(LINES[i][0], LINES[i][1]), LINES[i][0], LINES[i][1], 0, 0, &desk, &lens);
        const DrawCommand *c = &s->commands[0];
        CHECK(!*session_error(s) && c->x <= 0 && c->y <= 0 && c->x + c->w >= 1920 && c->y + c->h >= 1080 && c->w <= 200000 && c->h <= 200000);
        if (*session_error(s)) printf("  %d x %d: %s\n", LINES[i][0], LINES[i][1], session_error(s)), s->error[0] = 0, s->paused = false;
    }
    session_draw(s, 1, plat_view(1280, 720), 1280, 720, 0, 0, &desk, &lens);
    CHECK(session_drew_text(s, "E, Left mouse, W A S D"));
    const PlatBinding usual = plat_usual_binding(CONTROL_USE);
    plat_bind(CONTROL_USE, (PlatBinding){.keys = {14}, .pad = PAD_NORTH});                    // 14: K
    session_draw(s, 1, plat_view(1280, 720), 1280, 720, 0, 0, &desk, &lens);
    CHECK(session_drew_text(s, "K, Left mouse"));
    CHECK(rules.step(s, &(InputFrame){.keys = KEY_PAD}));
    session_draw(s, 1, plat_view(1280, 720), 1280, 720, 0, 0, &desk, &lens);
    CHECK(session_drew_text(s, "Y, X, Left stick"));
    plat_bind(CONTROL_USE, usual);
    free_session(s);
    free(memory);
}

// Those of the old room end with it, those that on_spawn makes in the new one are there.
TEST(session_room_sparks_end_with_the_room) {
    Session *s = new_session();
    SimRules rules = session_rules(s);
    const InputFrame in = {0};
    const size_t bytes = 4 * 1024 * 1024;
    void *memory = malloc(bytes);
    Arena block = arena_make(memory, bytes);
    static List3D list;
    CHECK(list3d_init(&list, &block) && session_set_scene(s, "one", ONE, strlen(ONE)));
    CHECK(one_script(s, GAME("function imp.on_spawn(me, state) if state.n > 0 then qge.sparks { at = me, count = 3, seconds = 9, cover = 1 } end end",
                             "state.n = state.n + 1 if state.n == 1 then qge.sparks { x = 1, y = 2, count = 40, seconds = 9, cover = 1 } end if state.n == 3 then qge.load_scene('one') end")) && session_start(s, 1));
    static const uint32_t WANT[] = {40, 40, 3, 3};
    for (int i = 0; i < 4; i++) {
        CHECK(rules.step(s, &in));
        session_draw_room(s, 0, &list, NULL, 1280, 720);
        CHECK_EQ(list.spark_count, WANT[i]);
    }
    free_session(s);
    free(memory);
}

// Things fade at every moment of the game, with signs, in freezes, and one of them is made whole. One session goes straight on. The
// other plays three ticks ahead from everywhere and is put back, as F9 does it, or goes over into a new session. Then a replay.
TEST(session_room_fades_the_same) {
    static const char SCENE[] = "qge scene 2\n[thing]\nid = 1\nkind = imp\nat = 1 -2 0\nmark = ring\n[thing]\nid = 2\nparent = 1\nmark = disc\n";
    static const char CODE[] = GAME("function imp.on_tick(me, state) me.turn = me.turn + 7 me.mark_fill = 1 - me.fade_ticks / 24 if me.fade_ticks == 3 and me.id % 4 == 1 then me.fade_ticks = 0 me.saved = true end end "
                                    "function imp.on_remove(me, state) state.n = state.n * 31 % 1000003 + me.id end",
                                    "state.t = (state.t or 0) + 1 local mine = qge.things('imp') "
                                    "if state.t % 3 == 0 then qge.spawn('imp', qge.random(9), 1, { mark = 'arc', fade_ticks = 5 + qge.random(20) }) end "
                                    "if state.t % 5 == 0 then qge.spawn('', 3, qge.random(9), { mark = 'line', mark_color = 0xFF2010C0, fade_ticks = qge.random(9), parent = mine[1] }) end "
                                    "if state.t % 37 == 0 then qge.freeze(4) end if state.t % 50 == 0 and mine[1] then mine[1].fade_ticks = 6 end");
    Session *s = new_session(), *other = new_session(), *spare = new_session();
    SimRules straight = session_rules(s), broken = session_rules(other), third = session_rules(spare);
    Session *const all[] = {s, other, spare};
    for (int i = 0; i < 3; i++) CHECK(session_set_scene(all[i], "one", SCENE, strlen(SCENE)) && one_script(all[i], CODE) && session_start(all[i], 9) && good(all[i]));
    uint8_t *file = malloc(REPLAY_CAP);
    ReplayWriter w;
    replay_begin(&w, file, REPLAY_CAP);
    CHECK(replay_segment(&w, &straight, 9));
    uint32_t fading = 0, whole = 0;
    for (uint32_t t = 0; t < 600; t++) {
        const InputFrame in = {.cursor_x = (int16_t)(t * 7 % 1920 * 16)};
        const size_t bytes = broken.save(other, save, sizeof save);
        CHECK(bytes > 0);
        for (int ahead = 0; ahead < 3; ahead++) CHECK(broken.step(other, &in) && good(other));
        if (t % 7 == 0) {
            CHECK(third.load(spare, save, bytes) && one_script(spare, CODE));
            Session *was = other;
            other = spare, spare = was;
            broken = session_rules(other), third = session_rules(spare);
        } else CHECK(broken.load(other, save, bytes));
        CHECK(straight.step(s, &in) && good(s) && broken.step(other, &in) && good(other) && replay_tick(&w, &straight, &in));
        if (sim_hash(&straight) != sim_hash(&broken)) { printf("  tick %u\n", t); CHECK(!"the same game"); break; }
        const World *room = session_world(s);
        for (uint32_t i = 0; i < room->count; i++) fading += room->things[i].fade_ticks > 0, whole += !room->things[i].fade_ticks && room->things[i].kind[0];
    }
    printf("  %u things on average, %u of them fading\n", (fading + whole) / 600, fading / 600);
    CHECK(fading > 600 && whole > 600 && session_world(s)->count < 100);
    const size_t bytes = replay_end(&w, &straight);
    const ReplayResult r = replay_verify(file, bytes, &third);
    if (!r.ok) printf("  %s\n", r.message);
    CHECK(r.ok && r.ticks == 600);
    test_digest("session_room_fades", sim_hash(&straight));
    free(file);
    free_session(s), free_session(other), free_session(spare);
}

TEST(session_room_starts) {
    Session *s = new_session();
    SimRules rules = session_rules(s);
    SimSection parts[SIM_MAX_SECTIONS];
    const InputFrame in = {0};
    static const char DESK[] = "local g = { docs = {} } function g.new_state() return { n = 1 } end function g.on_start() end function g.on_stamp() end function g.on_draw() end function g.on_tick(state) state.n = state.n + 1 end return g";
    CHECK(one_script(s, DESK) && session_start(s, 1) && rules.step(s, &in) && !session_has_room(s));
    CHECK_EQ(rules.sections(s, parts), 6);
    const size_t desk_bytes = rules.save(s, again, sizeof again);
    CHECK(desk_bytes && memcmp(again, "QGS1", 4) == 0);

    // The first scene is missing, then broken, then right. Each time the script is loaded again, as when a file was saved.
    CHECK(!one_script(s, GAME("", "")) && session_paused(s) && strstr(session_error(s), "there is no scenes/one.scene") && session_world(s)->count == 0);
    CHECK_EQ(rules.save(s, save, sizeof save), 0);
    CHECK(session_set_scene(s, "one", "qge scene 2\n[thing]\nradius = -1\n", 32));
    CHECK(!one_script(s, GAME("", "")) && strstr(session_error(s), "scenes/one.scene:3: radius must be from 0 to 100"));
    CHECK(session_set_scene(s, "one", ONE, strlen(ONE)));
    CHECK(one_script(s, GAME("", "")) && session_has_room(s) && session_world(s)->count == 1 && rules.step(s, &in));
    CHECK_EQ(rules.sections(s, parts), 8);
    CHECK(strcmp(parts[6].name, "world things") == 0 && strcmp(parts[7].name, "world room") == 0);
    CHECK(!rules.load(s, again, desk_bytes));                      // a save of the game before it had a room

    CHECK(one_script(s, GAME("function imp.on_spawn() error('no') end", "")) && !session_start(s, 1) && session_paused(s));
    CHECK(one_script(s, GAME("", "")) && session_world(s)->count == 1 && rules.step(s, &in));       // and is started again

    // New text for a scene counts from the next time on.
    CHECK(session_set_scene(s, "one.scene", TWO, strlen(TWO)) && rules.step(s, &in) && session_world(s)->count == 1);
    CHECK(one_script(s, GAME("", "if #qge.things() == 1 then qge.load_scene('one') end")) && rules.step(s, &in) && session_world(s)->count == 2);
    CHECK(session_set_scene(s, "arena", ONE, strlen(ONE)) && session_set_scene(s, "one", ONE, strlen(ONE)));      // moves the texts behind it
    CHECK(one_script(s, GAME("", "state.n = state.n + 1 if state.n == 4 then qge.load_scene('cellar') end")) && good(s));
    for (int i = 0; i < 6; i++) rules.step(s, &in);
    CHECK(strstr(session_error(s), "scenes/cellar.scene: thing 1: there is no kind 'hero'"));

    static char large[SESSION_SCENE_BYTES + 1];
    CHECK(!session_set_scene(s, "large", large, sizeof large) && !session_set_scene(s, "", "x", 1) && !session_set_scene(s, ".scene", "x", 1));
    CHECK(!session_set_scene(s, "a-name-that-is-far-too-long-for-a-scene-because-nobody-can-type-it", "x", 1));
    int more = 0;
    for (char name[16]; snprintf(name, sizeof name, "s%d", more) > 0 && session_set_scene(s, name, "x", 1); more++) {}
    CHECK_EQ(more, SESSION_SCENES - 3);
    free_session(s);
}

TEST(session_room_damaged_saves) {                                 // refused as a whole, whatever part is damaged
    Session *s = open_room(3), *other = open_room(3);
    SimRules rules = session_rules(s), others = session_rules(other);
    Robot b = new_robot(2);
    Pcg32 r;
    pcg32_seed(&r, 1, 2);
    for (uint32_t t = 0; t < 60; t++) {
        const InputFrame in = robot(&b, t);
        rules.step(s, &in);
    }
    const size_t bytes = rules.save(s, save, sizeof save);
    CHECK(bytes > 1000 && rules.save(s, again, bytes) == bytes);
    for (size_t less = 0; less < bytes; less += less < 32 ? 1 : 997) CHECK_EQ(rules.save(s, again, less), 0);
    const uint64_t before = sim_hash(&others);
    for (size_t cut = 0; cut < bytes; cut += cut < 32 ? 1 : 1999) CHECK(!others.load(other, save, cut));
    uint32_t taken = 0;
    memcpy(again, save, bytes);
    const uint32_t tries = (uint32_t)test_rounds(800);
    for (uint32_t i = 0; i < tries; i++) {
        const uint32_t at = pcg32_below(&r, (uint32_t)bytes);
        again[at] ^= (uint8_t)(1 << (i & 7));
        if (others.load(other, again, bytes)) {                    // a number may have become another number
            taken++;
            CHECK(others.step(other, &(InputFrame){0}) || session_paused(other));
            session_load_scripts(other, files, FILES);
            CHECK(session_start(other, 3));
        } else CHECK_EQ(sim_hash(&others), before);
        again[at] = save[at];
    }
    CHECK(taken > 0 && taken < tries);
    CHECK(others.load(other, save, bytes) && sim_hash(&others) == sim_hash(&rules));
    free_session(s);
    free_session(other);
}
