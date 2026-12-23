// A session with a room: the game in tests/room, played by a robot. World and script are stepped, undone, saved and hashed together.
#include "base/test.h"
#include "desk/desk.h"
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
        snprintf(path, sizeof path, "tests/room/%s", NAMES[i]);
        const size_t bytes = read_text(path, texts[i]);
        files[i] = (ScriptFile){NAMES[i], texts[i], bytes};
    }
    read_text("tests/room/scenes/arena.scene", arena);
    read_text("tests/room/scenes/cellar.scene", cellar);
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

// ---- the robot: runs about, strikes, dashes and shoots. Every few seconds it changes between mouse and gamepad ----
typedef struct { Pcg32 r; InputFrame in; uint32_t steps_left; } Robot;
static Robot new_robot(uint64_t seed) {
    Robot b = {.in = {.cursor_x = 15360, .cursor_y = 8640}};
    pcg32_seed(&b.r, seed, 1);
    return b;
}
static InputFrame robot(Robot *b, uint32_t tick) {
    static const int8_t WAYS[9][2] = {{0, 0}, {127, 0}, {-127, 0}, {0, 127}, {0, -127}, {90, 90}, {-90, 90}, {90, -90}, {-90, -90}};
    InputFrame *in = &b->in;
    in->tick = tick;
    if (b->steps_left-- == 0) {
        b->steps_left = 5 + pcg32_below(&b->r, 40);
        const uint32_t way = pcg32_below(&b->r, 9), device = pcg32_below(&b->r, 8);
        in->move_x = WAYS[way][0];
        in->move_y = WAYS[way][1];
        if (device == 0) in->keys ^= KEY_PAD;
        const uint32_t x = pcg32_below(&b->r, 200), y = pcg32_below(&b->r, 200), far_x = pcg32_below(&b->r, 12000), far_y = pcg32_below(&b->r, 9000);
        in->aim_x = (int8_t)(in->keys & KEY_PAD ? (int)x - 100 : 0);
        in->aim_y = (int8_t)(in->keys & KEY_PAD ? (int)y - 100 : 0);
        in->cursor_x = (int16_t)(15360 - 6000 + (int)far_x);
        in->cursor_y = (int16_t)(8640 - 4500 + (int)far_y);
    }
    const bool pad = in->keys & KEY_PAD;
    const uint32_t attack = pcg32_below(&b->r, 12), special = pcg32_below(&b->r, 60), dash = pcg32_below(&b->r, 50), other = pcg32_below(&b->r, 90);
    if (attack == 0 && pad) in->keys ^= KEY_ATTACK;
    if (attack == 0 && !pad) in->buttons ^= BUTTON_LEFT;
    if (special == 0) in->buttons ^= BUTTON_RIGHT;
    if (dash == 0) in->keys ^= KEY_LENS;
    if (other == 0) in->keys ^= KEY_USE;
    return *in;
}

// One session goes straight on. The other is saved and loaded, gets its scripts again, and loses its memory of ways, at random ticks.
TEST(session_room_interrupted_plays_the_same) {
    const uint32_t ticks = (uint32_t)test_option("room_ticks", 2400);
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

#define GAME(kinds, tick) "local imp = { radius = 0.3 } " kinds " local g = { scene = 'one', kinds = { imp = imp } } function g.new_state() return { n = 0 } end " \
                          "function g.on_tick(state, input) " tick " end return g"
static const char ONE[] = "qge scene 1\n[thing]\nkind = imp\nat = 1 0 2\n", TWO[] = "qge scene 1\n[thing]\nkind = imp\nat = 1 0 2\n[thing]\nat = 3 0 3\n";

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
    free_session(s);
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
    CHECK(session_set_scene(s, "one", "qge scene 1\n[thing]\nradius = -1\n", 32));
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
    for (uint32_t i = 0; i < 800; i++) {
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
    CHECK(taken > 0 && taken < 800);
    CHECK(others.load(other, save, bytes) && sim_hash(&others) == sim_hash(&rules));
    free_session(s);
    free_session(other);
}
