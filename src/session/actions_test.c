// From the devices to the scripts of a room: directions, the point under the cursor, and every press told once.
#include "base/test.h"
#include "session/inner.h"
#include "draw3d/draw3d.h"
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static World world;
static WorldWork *work;
static void one_hero(float camera_turn) {
    static const char HERO[] = "qge scene 1\n[scene]\ncamera_follow = hero\n[thing]\nkind = hero\nat = 3 0 -2\nturn = 90\n";
    SceneError why = {0};
    if (!work) work = world_work_init(malloc(world_work_bytes()), world_work_bytes());
    world_init(&world);
    if (!scene_read(&world, work, HERO, strlen(HERO), &why)) printf("  line %u: %s\n", why.line, why.message);
    CHECK_EQ(world.count, 1);
    world.scene.camera_turn = camera_turn;
}
static ScriptInput ask(InputFrame in) {
    Actions a = {0};
    ScriptInput out = {0};
    room_input(&world, &in, &a, &out);
    return out;
}
static bool near(float a, float b, float slack) { return fabsf(a - b) <= slack; }

TEST(session_actions_have_their_keys) {
    static const struct { InputFrame in; uint8_t want; } CASES[] = {
        {{.buttons = BUTTON_LEFT}, ACTION_ATTACK}, {{.buttons = BUTTON_RIGHT}, ACTION_SPECIAL}, {{.keys = KEY_ATTACK}, ACTION_ATTACK}, {{.keys = KEY_SPECIAL}, ACTION_SPECIAL},
        {{.keys = KEY_LENS}, ACTION_DASH}, {{.keys = KEY_USE}, ACTION_USE}, {{.keys = KEY_CONNECT}, ACTION_FIRST}, {{.keys = KEY_REFUSE}, ACTION_SECOND},
        {{.keys = KEY_MENU}, ACTION_MENU}, {{.keys = KEY_PAD, .buttons = 5 << 8}, 0}, {{.keys = 0x7F00}, 0}, {{.keys = KEY_JUMP}, ACTION_JUMP},
        {{.keys = KEY_USE | KEY_MENU, .buttons = BUTTON_LEFT}, ACTION_USE | ACTION_MENU | ACTION_ATTACK},
    };
    one_hero(0);
    for (size_t i = 0; i < sizeof CASES / sizeof *CASES; i++) {
        const ScriptInput got = ask(CASES[i].in);
        CHECK(got.down == CASES[i].want && got.went_down == CASES[i].want && got.went_up == 0 && got.aims);
    }
}

TEST(session_actions_go_where_the_camera_looks) {
    static const float TURNS[] = {0, 45, 90, 180, -30, 300};
    for (size_t i = 0; i < sizeof TURNS / sizeof *TURNS; i++) {
        one_hero(TURNS[i]);
        const float t = TURNS[i] * 0.017453293f, away[2] = {-sinf(t), -cosf(t)}, right[2] = {cosf(t), -sinf(t)};
        ScriptInput got = ask((InputFrame){.move_y = -127});
        CHECK(near(got.move_x, away[0], 1e-5f) && near(got.move_z, away[1], 1e-5f));
        got = ask((InputFrame){.move_x = 127});
        CHECK(near(got.move_x, right[0], 1e-5f) && near(got.move_z, right[1], 1e-5f));
        got = ask((InputFrame){.move_x = 90, .move_y = 90});
        CHECK(near(got.move_x * got.move_x + got.move_z * got.move_z, 1, 0.01f));
        got = ask((InputFrame){.move_x = -127, .move_y = 127});     // no device sends this, but a file can
        CHECK(got.move_x * got.move_x + got.move_z * got.move_z < 1.00001f);
        got = ask((InputFrame){.move_x = 64});
        CHECK(near(got.move_x * right[0] + got.move_z * right[1], 64.0f / 127, 1e-5f));

        // A gamepad aims with the right stick, else where the hero goes, else where he looks.
        got = ask((InputFrame){.keys = KEY_PAD, .aim_y = -20, .move_x = 127});
        CHECK(near(got.aim_x, 3 + 5 * away[0], 1e-4f) && near(got.aim_z, -2 + 5 * away[1], 1e-4f));
        got = ask((InputFrame){.keys = KEY_PAD, .move_x = 20});
        CHECK(near(got.aim_x, 3 + 5 * right[0], 1e-4f) && near(got.aim_z, -2 + 5 * right[1], 1e-4f));
        got = ask((InputFrame){.keys = KEY_PAD});
        CHECK(got.gamepad && !ask((InputFrame){.keys = KEY_USE}).gamepad);
        CHECK(near(got.aim_x, 8, 1e-4f) && near(got.aim_z, -2, 1e-4f));
    }
    CHECK(world_remove(&world, 1));                                 // nobody is there: from the middle of the picture, away from the camera
    world.scene.camera_turn = 0;
    ScriptInput got = ask((InputFrame){.keys = KEY_PAD});
    CHECK(near(got.aim_x, world.scene.camera_at[0], 1e-4f) && near(got.aim_z, world.scene.camera_at[2] - 5, 1e-4f));
}

// The point under the cursor is the one that the picture shows there: draw3d asks the same question with sines of its own.
TEST(session_actions_aim_at_the_cursor) {
    Pcg32 r;
    pcg32_seed(&r, 3, 3);
    float worst = 0;
    uint32_t hits = 0, far = 0;
    for (int i = 0; i < 8000; i++) {
        one_hero((float)pcg32_below(&r, 720) - 360);
        Scene *s = &world.scene;
        s->camera_pitch = (float)pcg32_below(&r, 86) + 5;
        s->camera_distance = (float)pcg32_below(&r, 40) + 2;
        s->camera_angle = (float)pcg32_below(&r, 70) + 10;
        s->camera_flat = pcg32_below(&r, 4) == 0;
        world.camera.placed = true;
        for (int k = 0; k < 3; k++) world.camera.at[k] = world.camera.was[k] = k == 1 ? (float)pcg32_below(&r, 20) / 10 : (float)pcg32_below(&r, 300) / 10 - 15;
        world.camera.shake = 3, world.camera.shake_left = world.camera.shake_ticks = 60;            // the hand does not shake with the picture
        world.camera.shake_along = i % 2, world.camera.shake_turn = 90;
        const int32_t x = (int32_t)pcg32_below(&r, 36000) - 4000, y = (int32_t)pcg32_below(&r, 22000) - 2000;
        const ScriptInput got = ask((InputFrame){.cursor_x = (int16_t)x, .cursor_y = (int16_t)y});

        const WorldView v = world_view(&world, 1);
        const float deg = 0.017453293f;
        const Camera3D c = {.at = {v.at[0], v.at[1], v.at[2]}, .distance = v.distance, .turn = v.turn * deg, .tilt = v.pitch * deg,
                            .angle = v.flat ? 0 : v.angle * deg, .height = 2 * v.distance * tanf(v.angle * 0.5f * deg)};
        float from[3], way[3];
        camera3d_ray(&c, (float)x / 16, (float)y / 16, 1920, 1080, from, way);
        const float t = way[1] < 0 ? from[1] / -way[1] : -1, across = t * sqrtf(way[0] * way[0] + way[2] * way[2]);
        if (t > 0 && across < 100) {
            const float dx = got.aim_x - (from[0] + way[0] * t), dz = got.aim_z - (from[2] + way[2] * t), off = sqrtf(dx * dx + dz * dz) / (1 + across);
            worst = off > worst ? off : worst;
            hits++;
        } else {
            CHECK(fabsf(got.aim_x) <= WORLD_FAR && fabsf(got.aim_z) <= WORLD_FAR);
            far++;
        }
    }
    printf("  %u points on the ground, off by %.6f of the way at most; %u at the horizon\n", hits, (double)worst, far);
    CHECK(worst < 0.001f && hits > 4000 && far > 400);
}

// Frames, ticks and freezes in any order, all the way: a tap is told once to main.lua and once to every kind, never twice, never not.
TEST(session_actions_tell_every_press_once) {
    static const char GAME[] =
        "local names = { 'attack', 'special', 'dash', 'use', 'first', 'second', 'menu', 'jump' }\n"
        "local hero = {}\n"
        "local function count(input, into) for _, n in ipairs(names) do if input:pressed(n) then into[n] = into[n] + 1 end if input:released(n) then into[n .. '_up'] = into[n .. '_up'] + 1 end end end\n"
        "function hero.on_tick(me, state, input) count(input, state.kind) if qge.random(5) == 1 then qge.freeze(1 + qge.random(12)) end end\n"
        "local g = { kinds = { hero = hero }, scene = 'one' }\n"
        "function g.new_state() local s = { main = {}, kind = {} } for _, t in pairs(s) do for _, n in ipairs(names) do t[n] = 0 t[n .. '_up'] = 0 end end return s end\n"
        "function g.on_tick(state, input) count(input, state.main) end\n"
        "function g.on_draw(state) local line = '' for _, t in ipairs { state.main, state.kind } do for _, n in ipairs(names) do line = line .. t[n] .. ' ' .. t[n .. '_up'] .. ' ' end end qge.draw_text(line, 0, 0, 24) end\n"
        "return g";
    static const char ONE[] = "qge scene 1\n[thing]\nkind = hero\n";
    static uint8_t save[SESSION_SAVE_BYTES];
    enum { ROUNDS = 700 };
    Session *s = session_create(malloc(session_bytes()), session_bytes(), 0, NULL);
    CHECK(s && session_set_scene(s, "one", ONE, strlen(ONE)));
    if (!session_load_scripts(s, &(ScriptFile){"main.lua", GAME, strlen(GAME)}, 1) || !session_start(s, 4)) printf("  %s\n", session_error(s));
    SimRules rules = session_rules(s);
    InputQueue q = {0};
    InputFrame now = {0};
    Pcg32 r;
    pcg32_seed(&r, 8, 8);
    int pressed[ACTION_COUNT] = {0};
    uint32_t tick = 0, held_back = 0;
    static const struct { int action; uint16_t buttons, keys; } TAPS[] = {
        {0, BUTTON_LEFT, 0}, {0, 0, KEY_ATTACK}, {1, BUTTON_RIGHT, 0}, {1, 0, KEY_SPECIAL}, {2, 0, KEY_LENS}, {3, 0, KEY_USE}, {4, 0, KEY_CONNECT}, {5, 0, KEY_REFUSE}, {6, 0, KEY_MENU}, {7, 0, KEY_JUMP},
    };
    for (int round = 0; round < ROUNDS; round++) {
        const uint32_t which = pcg32_below(&r, 10);
        for (int half = 0; half < 2; half++) {
            now.buttons ^= TAPS[which].buttons;
            now.keys ^= TAPS[which].keys;
            input_add(&q, &now);
            uint32_t ticks = half == 0 ? pcg32_below(&r, 3) : 16;    // 16: longer than the longest freeze, for presses in one freeze are one press
            for (; ticks > 0; ticks--) {
                const InputFrame in = input_take(&q, tick++);
                CHECK(rules.step(s, &in));
                held_back += s->actions.went_down != 0;
                if (pcg32_below(&r, 50) == 0) {                       // also when the game is saved while a press waits
                    const size_t bytes = rules.save(s, save, sizeof save);
                    CHECK(bytes && rules.load(s, save, bytes));
                }
            }
        }
        pressed[TAPS[which].action]++;
    }
    char want[512] = "";
    for (int twice = 0; twice < 2; twice++)
        for (int i = 0; i < ACTION_COUNT; i++) snprintf(want + strlen(want), sizeof want - strlen(want), "%d %d ", pressed[i], pressed[i]);
    s->command_count = s->command_bytes = 0;
    CHECK(script_draw(s->script) || !printf("  %s\n", script_error(s->script)));
    if (!session_drew_text(s, want)) printf("  wanted %s\n  got    %s\n", want, s->command_text);
    CHECK(session_drew_text(s, want));
    CHECK(held_back > 100);
    session_destroy(s);
    free(s);
}

TEST(session_actions_in_a_save_are_checked) {
    Session *s = session_create(malloc(session_bytes()), session_bytes(), 0, NULL);
    static const char GAME[] = "return { kinds = { hero = {} }, scene = 'one' }", ONE[] = "qge scene 1\n[thing]\nkind = hero\n";
    static uint8_t save[SESSION_SAVE_BYTES];
    CHECK(session_set_scene(s, "one", ONE, strlen(ONE)) && session_load_scripts(s, &(ScriptFile){"main.lua", GAME, strlen(GAME)}, 1) && session_start(s, 4));
    SimRules rules = session_rules(s);
    CHECK(rules.step(s, &(InputFrame){.keys = KEY_USE}));
    const size_t bytes = rules.save(s, save, sizeof save);
    const uint64_t before = sim_hash(&rules);
    CHECK_EQ(save[12], ACTION_USE);
    for (int bit = 0; bit < 8; bit++) {                             // every bit of the first three bytes is an action, and none of the fourth means something
        save[15] ^= (uint8_t)(1 << bit);
        CHECK(!rules.load(s, save, bytes) && sim_hash(&rules) == before);
        save[15] ^= (uint8_t)(1 << bit);
    }
    save[13] ^= ACTION_DASH;                                        // and one that does
    CHECK(rules.load(s, save, bytes) && sim_hash(&rules) != before);
    session_destroy(s);
    free(s);
}
