// The whole world: a brawl that is the same everywhere, saved and loaded at any tick, replayed; the camera; full rooms.
#include "world/brawl.h"
#include "world/inner.h"
#include "base/test.h"

static Brawl one, two;
static WorldWork work, work_two;
static uint8_t save[WORLD_SAVE_BYTES + 32], again[WORLD_SAVE_BYTES + 32];
static char why[WORLD_WHY];

static void step(World *w) { if (world_begin(w)) world_tick(w, &work); }
static uint64_t hash_of(Brawl *b) { const SimRules r = brawl_rules(b); return sim_hash(&r); }

// What must hold after every tick, whatever happened.
static void check_room(const World *w) {
    for (uint32_t i = 0; i < w->count; i++) {
        const Thing *t = &w->things[i];
        const Body *b = &w->bodies[i];
        CHECK(t->id == w->ids[i] && (i == 0 || t->id > t[-1].id) && t->id < w->next_id);
        for (int n = 0; n < 3; n++) CHECK(t->at[n] >= -WORLD_FAR && t->at[n] <= WORLD_FAR && t->velocity[n] >= -100 && t->velocity[n] <= 100);
        if (!t->parent) CHECK(memcmp(b->at, t->at, sizeof b->at) == 0);
    }
    uint32_t walls = 0;
    for (uint32_t i = 0; i < w->count; i++)
        if (w->bodies[i].flags & BODY_WALL) CHECK(walls < w->wall_count && w->walls[walls] == i), walls++;
    CHECK_EQ(walls, w->wall_count);
    for (uint32_t i = 1; i < w->touch_count; i++) CHECK(w->touches[i - 1].a < w->touches[i].a || (w->touches[i - 1].a == w->touches[i].a && w->touches[i - 1].b < w->touches[i].b));
}

// 100,000 ticks of 200 imps against a hero, in eight rooms so that the test runner can spread them. With --world_ticks=100000
// every room runs that long. ./check full compares the digests of four builds.
static void brawl(uint64_t room, const char *name) {
    const uint32_t ticks = (uint32_t)test_option("world_ticks", 12500);
    Pcg32 r;
    pcg32_seed(&r, room, 5);
    memset(&one, 0, sizeof one);
    one.work = &work;
    const SimRules rules = brawl_rules(&one);
    rules.init(&one, room);
    uint64_t digest = HASH_START;
    InputFrame in = {0};
    uint32_t outside = 0, touched = 0, most = 0;
    for (uint32_t tick = 0; tick < ticks; tick++) {
        in = brawl_input(&r, in, tick);
        rules.step(&one, &in);
        touched += one.w.touch_count;
        if (one.w.count > most) most = one.w.count;
        if (tick % 100) continue;
        const uint64_t hash = sim_hash(&rules);
        digest = hash_bytes(digest, &hash, sizeof hash);
        check_room(&one.w);
        for (uint32_t i = 0; i < one.w.count; i++)
            outside += strcmp(one.w.things[i].kind, "arrow") != 0 && (absf(one.w.bodies[i].at[0]) > 20.5f || absf(one.w.bodies[i].at[2]) > 15.5f);
    }
    CHECK_EQ(outside, 0);
    CHECK(one.hits > ticks / 100 && touched > ticks && one.w.refused == 0 && most < MAX_THINGS);
    test_digest(name, digest);
}
TEST(world_brawl_1) { brawl(1, "world_brawl_1"); }
TEST(world_brawl_2) { brawl(2, "world_brawl_2"); }
TEST(world_brawl_3) { brawl(3, "world_brawl_3"); }
TEST(world_brawl_4) { brawl(4, "world_brawl_4"); }
TEST(world_brawl_5) { brawl(5, "world_brawl_5"); }
TEST(world_brawl_6) { brawl(6, "world_brawl_6"); }
TEST(world_brawl_7) { brawl(7, "world_brawl_7"); }
TEST(world_brawl_8) { brawl(8, "world_brawl_8"); }

// Saved and loaded at random ticks into another world with another memory: both go on alike, tick by tick.
TEST(world_save_and_load_go_on_alike) {
    Pcg32 r;
    pcg32_seed(&r, 51, 1);
    memset(&one, 0, sizeof one);
    memset(&two, 0, sizeof two);
    one.work = &work;
    two.work = &work_two;
    one.imps = 60;
    const SimRules a = brawl_rules(&one), b = brawl_rules(&two);
    a.init(&one, 9);
    InputFrame in = {0};
    uint32_t largest = 0;
    for (int round = 0; round < 80; round++) {
        for (uint32_t n = pcg32_below(&r, 25); n > 0; n--) a.step(&one, &(InputFrame){.cursor_x = in.cursor_x, .cursor_y = in.cursor_y, .buttons = in.buttons});
        const size_t bytes = a.save(&one, save, sizeof save);
        CHECK(bytes > 0);
        if (bytes > largest) largest = (uint32_t)bytes;
        if (round % 4 == 0) memset(&work_two, 0, sizeof work_two);
        CHECK(b.load(&two, save, bytes));
        two.imps = one.imps;
        CHECK(b.save(&two, again, sizeof again) == bytes && memcmp(save, again, bytes) == 0);
        CHECK(a.save(&one, again, bytes) == bytes && a.save(&one, again, bytes - 1) == 0 && a.save(&one, again, 40) == 0);
        CHECK(hash_of(&one) == hash_of(&two) && one.w.walls_hash == two.w.walls_hash);
        for (int n = 0; n < 12; n++) {
            in = brawl_input(&r, in, 0);
            a.step(&one, &in);
            b.step(&two, &in);
            CHECK(hash_of(&one) == hash_of(&two));
        }
        const World *p = &one.w, *q = &two.w;                      // also what is made from the things
        CHECK(p->count == q->count && p->touch_count == q->touch_count && memcmp(p->touches, q->touches, p->touch_count * sizeof *p->touches) == 0);
    }
    printf("  a brawl of 60 is saved in %u bytes at most\n", largest);
}

// Every property, own fields, a blend, touches and the camera, through a save and back.
TEST(world_save_holds_everything) {
    static World w, back;
    Pcg32 r;
    pcg32_seed(&r, 52, 1);
    world_init(&w);
    for (int i = 0; i < 40; i++) {
        const uint32_t id = world_add(&w);
        for (uint32_t n = 0; n < THING_TABLE.count; n++) {
            const Prop *p = &THING_TABLE.props[n];
            PropValue v = {.text = p->kind == PROP_TEXT || p->kind == PROP_ASSET ? "abc" : NULL, .bytes = 3};
            for (int k = 0; k < 3; k++) {
                v.n[k] = p->kind == PROP_COLOR ? pcg32_next(&r) : p->low + (double)pcg32_next(&r) / 4294967295.0 * ((double)p->high - p->low);
                if (p->kind != PROP_NUMBER && p->kind != PROP_THREE) v.n[k] = (double)(int64_t)v.n[k];
            }
            if (strcmp(p->name, "parent") == 0) v.n[0] = i % 3 ? 0 : i;
            if (pcg32_below(&r, 2)) world_set(&w, id, n, &v, NULL);
        }
        world_set_own(&w, id, "hp", "30", why);
        if (i % 2) world_set_text(&w, id, "clip", "other", why);
    }
    for (uint32_t n = 0; n < SCENE_TABLE.count; n++) {
        const Prop *p = &SCENE_TABLE.props[n];
        const PropValue v = {.n = {p->low, p->low, p->low}, .text = p->kind == PROP_TEXT ? "x" : NULL, .bytes = 1};
        world_set(&w, 0, n, &v, NULL);
    }
    world_shake(&w, 0.5f, 30);
    world_flash(&w, 0xFF8000FF, 40);
    for (int i = 0; i < 20; i++) if (world_begin(&w)) world_tick(&w, &work);
    world_freeze(&w, 5);
    const size_t bytes = world_save(&w, save, sizeof save);
    CHECK(bytes && world_load(&back, &work, save, bytes));
    CHECK(back.count == 40 && back.tick == w.tick && back.next_id == w.next_id && memcmp(back.things, w.things, 40 * sizeof *w.things) == 0 && memcmp(&back.scene, &w.scene, sizeof w.scene) == 0);
    CHECK(back.camera.freeze == 5 && back.camera.shake_left == 10 && back.camera.flash == 0xFF8000FF && back.pair_count == w.pair_count && back.own_bytes == w.own_bytes);
    CHECK(memcmp(back.own_text, w.own_text, w.own_bytes) == 0 && memcmp(back.pairs, w.pairs, w.pair_count * sizeof *w.pairs) == 0);

    // A changed byte is refused or gives another world; it is never accepted as this one, and a refusal changes nothing.
    SimSection right[2], now[2];
    world_sections(&w, right);
    const World before = back;
    int refused = 0;
    for (size_t at = 0; at < bytes; at += bytes / 3000 + 1) {
        const uint8_t was = save[at];
        save[at] ^= (uint8_t)(1u << pcg32_below(&r, 8));
        if (world_load(&back, &work, save, bytes)) {
            world_sections(&back, now);
            CHECK(now[0].hash != right[0].hash || now[1].hash != right[1].hash);
            CHECK(world_save(&back, again, sizeof again) == bytes && memcmp(save, again, bytes) == 0);
            back = before;
        } else {
            refused++;
            CHECK(at % 7 || memcmp(&back, &before, sizeof back) == 0);
        }
        save[at] = was;
        CHECK(at % 3 || !world_load(&back, &work, save, at));      // cut off
    }
    CHECK(refused > 300 && !world_load(&back, &work, NULL, 0) && !world_load(&back, &work, save, bytes + 1));
}

// Numbers that no function lets in, written past the functions: every one must be refused when it is loaded.
TEST(world_load_refuses_impossible_numbers) {
    static World w, back;
    for (int fault = 0; fault <= 24; fault++) {
        world_init(&w);
        for (int i = 0; i < 3; i++) world_add(&w);
        world_set_text(&w, 3, "parent", "1", why);
        world_set_own(&w, 2, "hp", "30", why);
        for (int i = 0; i < 5; i++) step(&w);
        Thing *t = &w.things[1];
        switch (fault) {
        case 0: t->turn = NAN; break;
        case 1: t->at[2] = INFINITY; break;
        case 2: t->at[0] = -1000.5f; break;
        case 3: t->velocity[1] = 101; break;
        case 4: t->shape = 3; break;
        case 5: t->columns = 0; break;
        case 6: t->frame = -1; break;
        case 7: strcpy(t->model, "../x"); break;
        case 8: strcpy(t->name, "a\nb"); break;
        case 9: strcpy(t->name, " a"); break;
        case 10: t->parent = 2; break;
        case 11: t->parent = 9; break;
        case 12: w.things[0].parent = 3; break;
        case 13: t->id = 1; break;
        case 14: t->id = 3; break;
        case 15: w.next_id = 3; break;
        case 16: t->given = 1ull << 63; break;
        case 17: t->clip_left = 3; break;
        case 18: w.camera.at[1] = NAN; break;
        case 19: w.camera.shake_left = 5; break;
        case 20: w.camera.freeze = -1; break;
        case 21: w.pair_count = 1, w.pairs[0].a = 2, w.pairs[0].b = 2; break;
        case 22: w.ways[2].to = 1, w.ways[2].cell = 3; break;
        case 23: w.own[0].owner = 77; break;
        default: break;                                            // nothing wrong
        }
        const size_t bytes = world_save(&w, save, sizeof save);
        const bool loaded = world_load(&back, &work, save, bytes);
        CHECK(bytes > 0 && loaded == (fault == 24));
        if (loaded != (fault == 24)) printf("  fault %d was not refused\n", fault);
    }
}

TEST(world_replay) {
    static uint8_t file[4 << 20];
    memset(&one, 0, sizeof one);
    one.work = &work;
    one.imps = 50;
    const SimRules rules = brawl_rules(&one);
    Pcg32 r;
    pcg32_seed(&r, 53, 1);
    ReplayWriter writer;
    replay_begin(&writer, file, sizeof file);
    rules.init(&one, 4);
    CHECK(replay_segment(&writer, &rules, 4));
    InputFrame in = {0};
    for (uint32_t tick = 0; tick < 900; tick++) {
        in = brawl_input(&r, in, tick);
        rules.step(&one, &in);
        replay_tick(&writer, &rules, &in);
    }
    const size_t bytes = replay_end(&writer, &rules);
    memset(&two, 0, sizeof two);
    two.work = &work_two;
    two.imps = 50;
    const SimRules other = brawl_rules(&two);
    const ReplayResult result = replay_verify(file, bytes, &other);
    CHECK(bytes > 0 && result.ok && result.ticks == 900);
    if (!result.ok) printf("  %s\n", result.message);
}

// ---- the camera ----
TEST(world_camera_follows) {
    static World w;
    world_init(&w);
    world_set_text(&w, 0, "camera_follow", "Zoe", why);
    world_set_text(&w, 0, "camera_at", "0 1 0", why);
    const uint32_t other = world_add(&w), id = world_add(&w);
    CHECK(world_set_text(&w, id, "name", "Zoe", why) && world_set_text(&w, id, "at", "3 0 0", why) && world_set_text(&w, other, "kind", "Zoe", why));
    step(&w);
    CHECK(w.camera.at[0] == 3 && w.camera.at[1] == 1 && world_view(&w, 0).at[0] == 3);      // the first time it is just there
    world_set_text(&w, id, "at", "13 0 0", why);
    float last = 3, fastest = 0, first = 0;
    for (int i = 0; i < 200; i++) {
        step(&w);
        const float moved = w.camera.at[0] - last;
        if (i == 0) first = moved;
        if (moved > fastest) fastest = moved;
        CHECK(moved >= 0 && w.camera.at[0] <= 13.0001f);           // no swing, never too far
        last = w.camera.at[0];
    }
    CHECK(first > 0 && first < fastest * 0.4f && absf(last - 13) < 1e-3f);                  // it starts gently and arrives
    world_set_text(&w, 0, "camera_high", "10 1000 1000", why);
    for (int i = 0; i < 200; i++) step(&w);
    CHECK(absf(w.camera.at[0] - 10) < 1e-3f);
    world_follow(&w, other);
    world_set_text(&w, 0, "camera_soft", "0", why);
    step(&w);
    CHECK(w.camera.at[0] == 0);
    world_remove(&w, other);
    step(&w);
    CHECK(w.camera.at[1] == 1 && w.camera.at[0] == 0);             // nobody left: the point of the scene
}

TEST(world_camera_freeze_shake_flash) {
    static World w;
    world_init(&w);
    const uint32_t id = world_add(&w);
    CHECK(world_set_text(&w, id, "velocity", "6 0 0", why));
    world_freeze(&w, 3);
    world_freeze(&w, 2);                                           // the longer one counts
    world_shake(&w, 1, 10);
    world_shake(&w, 0.5f, 60);
    world_flash(&w, 0xFFFFFF80, 4);
    float strongest = 0, least = 9;
    int frozen = 0;
    for (int i = 0; i < 14; i++) {
        if (world_begin(&w)) world_tick(&w, &work);
        else frozen++;
        const WorldView v = world_view(&w, 1);
        const float shake = sqrtf(v.right * v.right + v.up * v.up);
        if (shake > strongest) strongest = shake;
        CHECK(shake <= least + 1e-4f && absf(w.things[0].at[0] - (i < 3 ? 0 : (float)(i - 2) * 0.1f)) < 1e-5f);
        least = shake;
        CHECK((v.flash & 0xFFFFFF00) == (i < 3 ? 0xFFFFFF00 : 0) && (v.flash & 255) == (i < 3 ? 128u * (uint32_t)(3 - i) / 4 : 0));
    }
    CHECK(frozen == 3 && w.tick == 11 && strongest > 0.7f && least == 0);
    world_shake(&w, NAN, 5);
    world_shake(&w, 1, -5);
    world_freeze(&w, -5);
    CHECK(w.camera.shake == 0 && w.camera.freeze == 0);
}

TEST(world_place_between_steps) {
    static World w;
    world_init(&w);
    const uint32_t id = world_add(&w), child = world_add(&w);
    world_set_text(&w, id, "turn", "350", why);
    char text[8];
    snprintf(text, sizeof text, "%u", id);
    CHECK(world_set_text(&w, child, "parent", text, why) && world_set_text(&w, child, "at", "0 0 1", why));
    step(&w);
    world_begin(&w);
    world_set_text(&w, id, "turn", "10", why);
    world_move(&w, id, 0.4f, 0);
    world_tick(&w, &work);
    const Place p = world_place(&w, 0, 0.5f), end = world_place(&w, 0, 1), c = world_place(&w, 1, 0.5f);
    CHECK(absf(p.at[0] - 0.2f) < 1e-6f && absf(p.turn - 360) < 1e-3f && end.at[0] == 0.4f && end.turn == 10 && absf(c.at[0] - 0.2f) < 1e-4f);
    world_begin(&w);
    world_set_text(&w, id, "at", "50 0 0", why);                   // a jump is not a flight
    world_tick(&w, &work);
    CHECK(world_place(&w, 0, 0).at[0] == 50);
}

TEST(world_full_room) {
    static World w;
    world_init(&w);
    for (int i = 0; i < MAX_THINGS; i++) CHECK(world_add(&w) == (uint32_t)i + 1);
    CHECK(world_add(&w) == 0 && w.refused == 1);
    CHECK(world_remove(&w, 500) && !world_remove(&w, 500) && !world_remove(&w, 0) && !world_thing(&w, 500));
    CHECK(world_add(&w) == MAX_THINGS + 1);                        // never 500 again
    // Everybody solid, on one spot: too many pairs. The oldest things keep theirs, and it is counted.
    for (uint32_t id = 0; (id = world_next(&w, id)) != 0;) world_set_text(&w, id, "solid", "yes", NULL);
    step(&w);
    CHECK(w.pair_count == MAX_PAIRS && w.touch_count == MAX_PAIRS && w.refused > 1000);
    const uint64_t bytes = world_save(&w, save, sizeof save);
    CHECK(bytes > 0 && bytes < WORLD_SAVE_BYTES && world_load(&two.w, &work, save, bytes));
    check_room(&two.w);
    for (int i = 0; i < 20; i++) step(&w);
    check_room(&w);
}
