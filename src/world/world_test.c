// The whole world: a brawl that is the same everywhere, saved and loaded at any tick, replayed; the camera; full rooms.
#include "world/brawl.h"
#include "world/inner.h"
#include "base/test.h"

static Brawl one, two;
static WorldWork work, work_two;
static uint8_t save[WORLD_SAVE_BYTES + 32], again[WORLD_SAVE_BYTES + 32];
static char why[WORLD_WHY];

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
    for (uint32_t i = 0; i < w->touch_count; i++) {
        const Touch *t = &w->touches[i];
        CHECK(t->a < t->b && t->when >= 0 && t->when <= 1 && (t->began || t->when == 0));
        if (i) CHECK(t[-1].when < t->when || (t[-1].when == t->when && (t[-1].a < t->a || (t[-1].a == t->a && t[-1].b < t->b))));
    }
}

// 100,000 ticks of 200 imps against a hero, in eight rooms so that the test runner can spread them. With --world_ticks=100000
// every room runs that long. ./check full compares the digests of four builds.
static void brawl(uint64_t room, const char *name) {
    const uint32_t ticks = (uint32_t)test_option("world_ticks", test_rounds(12500));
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

// ---- what is only remembered may save work, but never change a result ----
static float between(Pcg32 *r, float low, float high) { return low + (float)(pcg32_next(r) >> 8) / 16777216.0f * (high - low); }

static void step(World *w) { if (world_begin(w)) world_tick(w, &work); }

// A small, crowded room: walls across each other, some of them moving or turning, things in walls, on each other, on
// each other's shoulders, fast and slow, looking for ways. With `closed`, four walls around it.
static void random_room(World *w, Pcg32 *r, bool closed) {
    world_init(w);
    for (int side = 0; side < 4 && closed; side++) brawl_wall(w, side == 0 ? 8.0f : side == 1 ? -8.0f : 0, side == 2 ? 8.0f : side == 3 ? -8.0f : 0, 17, 1, side < 2 ? 90 : 0);
    const uint32_t walls = 2 + pcg32_below(r, 10), things = 4 + pcg32_below(r, 14);
    const float wide = between(r, 2, 7);
    for (uint32_t i = 0; i < walls; i++) {
        const float x = between(r, -wide, wide), z = between(r, -wide, wide), width = between(r, 0.1f, 5), depth = between(r, 0.1f, 3), turn = pcg32_below(r, 2) ? 0 : between(r, 0, 360);
        const float vx = between(r, -20, 20), vz = between(r, -20, 20);
        const uint32_t id = brawl_wall(w, x, z, width, depth, turn);
        if (pcg32_below(r, 4) == 0) world_set_text(w, id, "shape", "circle", NULL);
        if (pcg32_below(r, 5) == 0) world_set_text(w, id, "low", "yes", NULL);
        if (pcg32_below(r, 4) == 0) brawl_set(w, id, "velocity", vx, 0, vz);
    }
    for (uint32_t i = 0; i < things; i++) {
        const uint32_t id = world_add(w);
        world_set_text(w, id, pcg32_below(r, 5) ? "solid" : "sensor", "yes", NULL);
        if (pcg32_below(r, 5) == 0) world_set_text(w, id, "shape", "box", NULL);
        if (pcg32_below(r, 6) == 0) world_set_text(w, id, "ghost", "yes", NULL);
        brawl_set(w, id, "radius", between(r, 0, 0.7f), 0, 0);
        brawl_set(w, id, "weight", between(r, 0.1f, 5), 0, 0);
        const float x = between(r, -wide, wide), z = between(r, -wide, wide), vx = between(r, -40, 40), vz = between(r, -40, 40);
        brawl_set(w, id, "at", x, 0, z);
        if (pcg32_below(r, 3) == 0) brawl_set(w, id, "velocity", vx, 0, vz);
        if (pcg32_below(r, 3) == 0) brawl_set(w, id, "bounce", between(r, 0, 1), 0, 0);
        if (pcg32_below(r, 6) == 0) brawl_set(w, id, "parent", (float)(1 + pcg32_below(r, id - 1)), 0, 0);
    }
}

// The scripts of that room: they walk, jump, turn walls and switch them on and off. The dice are the caller's, so that two
// worlds get the same.
static void random_step(World *w, WorldWork *k, Pcg32 r, bool ways) {
    if (!world_begin(w)) return;
    for (uint32_t id = 0; (id = world_next(w, id)) != 0;) {
        const uint32_t dice = pcg32_below(&r, 60);
        const float x = between(&r, -1, 1), z = between(&r, -1, 1);
        if (dice < 20) world_move(w, id, x * 0.3f, z * 0.3f);
        else if (dice < 30 && ways) {
            const Way way = world_way(w, k, id, world_next(w, id - 1 - pcg32_below(&r, id)));
            world_move(w, id, way.dx * 0.1f, way.dz * 0.1f);
        } else if (dice == 30) brawl_set(w, id, "at", x * 5, 0, z * 5);
        else if (dice == 31) world_set_text(w, id, "solid", world_thing(w, id)->solid ? "no" : "yes", NULL);
        else if (dice == 32) world_set_text(w, id, "flies", world_thing(w, id)->flies ? "no" : "yes", NULL);
        else if (dice < 36) brawl_set(w, id, "turn", world_thing(w, id)->turn + between(&r, -20, 20), 0, 0);
        else if (dice == 36) brawl_set(w, id, "fade_ticks", (float)(int32_t)((z + 1) * 6), 0, 0);
    }
    world_tick(w, k);
    for (uint32_t id = 0; (id = world_faded(w, id)) != 0;) world_remove(w, id);
    for (uint32_t i = 0; i < w->touch_count; i++)
        if (w->touches[i].began && pcg32_below(&r, 40) == 0) world_set_text(w, w->touches[i].b, "low", "yes", NULL);
}

static uint64_t world_hash(const World *w) {
    SimSection s[2];
    world_sections(w, s);
    return s[0].hash * 31 + s[1].hash;
}

// Three games of the same room: one simply runs, one remembers nothing, and one is saved and loaded after every single tick.
static void forgetful_rooms(uint64_t seed) {
    static World plain, forgetful, loaded;
    static WorldWork forgets;
    memset(&forgets, 0, sizeof forgets);
    forgets.forget = true;
    Pcg32 r;
    pcg32_seed(&r, seed, 60);
    int different = 0;
    const int rooms = (int)test_rounds(125);
    for (int room = 0; room < rooms && different < 5; room++) {
        const bool ways = room % 10 == 0;                          // they are dear without a memory
        random_room(&plain, &r, ways);
        forgetful = loaded = plain;
        for (int tick = 0; tick < 20; tick++) {
            const size_t bytes = world_save(&loaded, save, sizeof save);
            CHECK(bytes && world_load(&loaded, &work_two, save, bytes));
            random_step(&plain, &work, r, ways);
            random_step(&forgetful, &forgets, r, ways);
            random_step(&loaded, &work_two, r, ways);
            pcg32_next(&r);
            const uint64_t hash = world_hash(&plain);
            const bool same = hash == world_hash(&forgetful) && hash == world_hash(&loaded);
            CHECK(same);
            if (same) continue;
            printf("  seed %d, room %d, tick %d: %s\n", (int)seed, room, tick, hash == world_hash(&loaded) ? "forgetting changes it" : "loading changes it");
            different++;
            break;
        }
    }
}
TEST(world_forgets_1) { forgetful_rooms(1); }
TEST(world_forgets_2) { forgetful_rooms(2); }
TEST(world_forgets_3) { forgetful_rooms(3); }
TEST(world_forgets_4) { forgetful_rooms(4); }
TEST(world_forgets_5) { forgetful_rooms(5); }
TEST(world_forgets_6) { forgetful_rooms(6); }
TEST(world_forgets_7) { forgetful_rooms(7); }
TEST(world_forgets_8) { forgetful_rooms(8); }

// The brawl with and without a memory. --forget_ticks=12500 is as long as the brawls above.
TEST(world_forgets_brawl) {
    const uint32_t ticks = (uint32_t)test_option("forget_ticks", test_rounds(120));
    for (uint64_t room = 1; room <= 2; room++) {
        Pcg32 r;
        pcg32_seed(&r, room, 5);
        memset(&one, 0, sizeof one);
        memset(&two, 0, sizeof two);
        memset(&work_two, 0, sizeof work_two);
        one.work = &work;
        two.work = &work_two;
        work_two.forget = true;
        const SimRules a = brawl_rules(&one), b = brawl_rules(&two);
        a.init(&one, room);
        b.init(&two, room);
        InputFrame in = {0};
        bool same = true;
        for (uint32_t tick = 0; tick < ticks && same; tick++) {
            in = brawl_input(&r, in, tick);
            a.step(&one, &in);
            b.step(&two, &in);
            same = hash_of(&one) == hash_of(&two);
        }
        CHECK(same);
        work_two.forget = false;
    }
}

// Pushed out of one wall into another one that was too far away to be looked at first.
TEST(world_pushed_into_the_next_wall) {
    static World w;
    world_init(&w);
    brawl_wall(&w, 0, 0, 4, 4, 0);
    const uint32_t pillar = brawl_wall(&w, 2.8f, 0.1f, 1, 1, 0), me = world_add(&w);
    world_set_text(&w, pillar, "shape", "circle", why);
    world_set_text(&w, me, "solid", "yes", why);
    world_set_text(&w, me, "radius", "0.3", why);
    world_set_text(&w, me, "at", "1.5 0 0", why);
    for (int i = 0; i < 60; i++) step(&w);
    float nx, nz;
    for (uint32_t i = 0; i < 2; i++) CHECK(body_gap(&w.bodies[i], w.bodies[2].at[0], w.bodies[2].at[2], &nx, &nz) >= 0.3f);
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
        const PropValue v = {.n = {p->low, p->low, p->low}, .text = p->kind == PROP_TEXT || p->kind == PROP_ASSET ? "x" : NULL, .bytes = 1};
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
    static World before;
    before = back;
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
    for (int i = 0; i < 12; i++) {                                 // another format, or a table with other properties: a save from before them
        save[i] ^= 1;
        CHECK(!world_load(&back, &work, save, bytes));
        save[i] ^= 1;
    }
    CHECK(world_load(&back, &work, save, bytes));
}

// Numbers that no function lets in, written past the functions: every one must be refused when it is loaded.
TEST(world_load_refuses_impossible_numbers) {
    static World w, back;
    for (int fault = 0; fault <= 36; fault++) {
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
        case 16: t->given.bits[1] = 1ull << 63; break;
        case 17: w.figure_count = 1, w.figures[0].id = 9; break;
        case 18: w.camera.at[1] = NAN; break;
        case 19: w.camera.shake_left = 5; break;
        case 20: w.camera.freeze = -1; break;
        case 21: w.pair_count = 1, w.pairs[0].a = 2, w.pairs[0].b = 2; break;
        case 22: w.ways[2].to = 1, w.ways[2].cell = 3; break;
        case 23: w.own[0].owner = 77; break;
        case 24: t->fade_ticks = 5; break;                         // out of how many?
        case 25: t->fade_ticks = 5, t->fade_from = 4; break;
        case 26: t->fade_from = 3601; break;
        case 29: w.camera.slow = 1000, w.camera.slow_left = 1, w.camera.slow_ticks = 2; break;
        case 30: w.camera.slow = 99, w.camera.slow_left = 1, w.camera.slow_ticks = 2; break;
        case 31: w.camera.slow = 500, w.camera.slow_left = 3, w.camera.slow_ticks = 2; break;
        case 32: w.camera.slow = 500, w.camera.slow_left = 3, w.camera.slow_ticks = 3601; break;
        case 33: w.camera.shake_along = true; break;               // but nothing shakes
        case 34: w.camera.shake = 1, w.camera.shake_left = w.camera.shake_ticks = 5, w.camera.shake_along = true, w.camera.shake_turn = NAN; break;
        case 35: w.camera.shake = 1, w.camera.shake_left = w.camera.shake_ticks = 5, w.camera.shake_along = true, w.camera.shake_turn = 1.1e6f; break;
        case 36: w.camera.shake = 1, w.camera.shake_left = w.camera.shake_ticks = 3601, w.camera.shake_along = true; break;
        case 27: t->mark = 6; break;
        default: break;                                            // nothing wrong
        }
        const size_t bytes = world_save(&w, save, sizeof save);
        const bool loaded = world_load(&back, &work, save, bytes);
        CHECK(bytes > 0 && loaded == (fault == 28));
        if (loaded != (fault == 28)) printf("  fault %d was not refused\n", fault);
    }
}

// Whatever the functions accept, a save accepts, and still after some ticks: every property at its limits, at its smallest
// numbers and in between.
TEST(world_save_takes_what_the_functions_take) {
    static World w, back;
    static const float TINY[] = {1e-45f, 1e-40f, 5e-10f, 1e-6f, 1e-3f};
    Pcg32 r;
    pcg32_seed(&r, 54, 1);
    uint32_t taken = 0;
    for (int round = 0; round < 1500; round++) {
        world_init(&w);
        for (int i = 0; i < 4; i++) world_add(&w);
        world_set_text(&w, 1 + pcg32_below(&r, 4), "clip", "run", why);
        const bool all = round % 2;                                // everything at once, or one property alone
        for (uint32_t id = 0; id <= 4; id++) {
            const PropTable *table = id ? &THING_TABLE : &SCENE_TABLE;
            for (uint32_t n = 0; n < table->count; n++) {
                const Prop *p = &table->props[n];
                if (!all && (n != (uint32_t)round / 2 % table->count || pcg32_below(&r, 4) == 0)) continue;
                if (all && pcg32_below(&r, 3) == 0) continue;
                PropValue v = {.text = p->kind == PROP_TEXT ? "Zo\xC3\xAB" : p->kind == PROP_ASSET ? (round % 4 ? "attack" : "run") : NULL};
                v.bytes = v.text ? (uint32_t)strlen(v.text) : 0;
                for (int k = 0; k < 3; k++) {
                    const uint32_t which = pcg32_below(&r, 6);
                    const double tiny = TINY[pcg32_below(&r, 5)];
                    v.n[k] = p->kind == PROP_COLOR ? pcg32_next(&r) : which == 0 ? p->low : which == 1 ? p->high : which == 2 ? tiny : which == 3 ? -tiny : p->low + (double)pcg32_next(&r) / 4294967295.0 * ((double)p->high - p->low);
                    if (p->kind != PROP_NUMBER && p->kind != PROP_THREE) v.n[k] = (double)(int64_t)v.n[k];
                }
                if (strcmp(p->name, "parent") == 0) v.n[0] = pcg32_below(&r, 5);
                taken += world_set(&w, id, n, &v, NULL);
            }
        }
        world_set_text(&w, 1 + pcg32_below(&r, 4), "clip", "other", why);
        const float strength = pcg32_below(&r, 2) ? 1e-45f : 1e9f;
        const int32_t shake = (int32_t)pcg32_below(&r, 9) - 2, flash = (int32_t)pcg32_below(&r, 9) - 2;
        if (pcg32_below(&r, 2)) world_shake(&w, strength, shake);
        else world_shake_along(&w, strength, shake, (float)pcg32_below(&r, 2000001) - 1e6f);
        world_flash(&w, pcg32_next(&r), flash);
        world_follow(&w, pcg32_below(&r, 6));
        const float factor = (float)pcg32_below(&r, 12) / 10;
        world_slow(&w, factor, shake);
        for (int tick = 0; tick < 4; tick++) {
            const size_t bytes = world_save(&w, save, sizeof save);
            const bool loaded = bytes && world_load(&back, &work, save, bytes) && world_save(&back, again, sizeof again) == bytes && memcmp(save, again, bytes) == 0;
            CHECK(loaded);
            if (!loaded) { printf("  round %d, tick %d\n", round, tick); break; }
            const uint32_t id = 1 + pcg32_below(&r, 4);
            if (world_begin(&w)) {
                const float far = pcg32_below(&r, 2) ? 1e-45f : 1000;
                world_move(&w, id, far, -far);
                const Way way = world_way(&w, &work, id, 1 + pcg32_below(&r, 4));
                CHECK(way.dx == way.dx && way.distance == way.distance);
                world_tick(&w, &work);
            }
        }
    }
    CHECK(taken > 50000);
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

TEST(world_shake_with_a_direction) {
    static World w, plain;
    static const float TURNS[] = {0, 90, 180, -45, 30, 750, -999999};
    for (int n = 0; n < 7; n++) {
        world_init(&w);
        plain = w;
        float dx, dz, before = 0;
        world_direction(TURNS[n], &dx, &dz);
        world_shake_along(&w, 0.5f, 24, TURNS[n]);
        for (int k = 0; k <= 24; k++) {
            const WorldView was = world_view(&w, 0), half = world_view(&w, 0.5f), v = world_view(&w, 1);
            const float way = v.push[0] * dx + v.push[1] * dz, beside = v.push[0] * dz - v.push[1] * dx, part = (float)(23 - k) / 23, most = k < 24 ? 0.5f * part * part : 0;
            if (k == 0) CHECK(absf(way - 0.5f) < 1e-6f);           // all of it at once, and that way
            if (k % 8 == 4) CHECK(absf(way + most) < 1e-6f);       // then to the other side
            if (k % 8 == 0) CHECK(absf(way - most) < 1e-6f);
            CHECK(absf(way) <= most + 1e-6f && absf(beside) < 1e-6f && v.right == 0 && v.up == 0);
            CHECK(absf(was.push[0] * dx + was.push[1] * dz - before) < 1e-6f && absf(half.push[0] * dx + half.push[1] * dz - (before + way) / 2) < 1e-6f);     // no jump between the steps
            before = way;
            if (k % 7 == 3) {                                      // saved in the middle
                const size_t bytes = world_save(&w, save, sizeof save);
                CHECK(bytes > 0 && world_load(&w, &work, save, bytes) && world_save(&w, again, sizeof again) == bytes && memcmp(save, again, bytes) == 0);
            }
            CHECK((world_hash(&w) == world_hash(&plain)) == (k == 24));       // at the end nothing of it is left
            step(&w), step(&plain);
        }
    }
    // The stronger one counts, with a direction or without.
    world_shake_along(&w, 0.5f, 24, 90);
    world_shake(&w, 0.4f, 60);
    CHECK(world_view(&w, 1).push[0] == 0.5f && w.camera.shake_left == 24);
    world_shake_along(&w, 0.4f, 60, 0);
    CHECK(world_view(&w, 1).push[0] == 0.5f);
    world_shake(&w, 0.6f, 60);
    CHECK(world_view(&w, 1).push[0] == 0 && world_view(&w, 1).push[1] == 0 && w.camera.shake_left == 60 && !w.camera.shake_along && w.camera.shake_turn == 0);
    // Without a direction it is the trembling that it always was, to the last bit.
    world_init(&plain);
    world_shake(&plain, 0.6f, 60);
    world_init(&w);
    world_shake_along(&w, 0.6f, 60, NAN);                          // nowhere is no direction
    for (int32_t left = 60; left > 0; left--) {
        const int32_t mixed[2] = {left, 60};
        const uint16_t angle = (uint16_t)(hash_bytes(HASH_START, mixed, sizeof mixed) >> 24);
        const float part = (float)left / 60.0f, strength = 0.6f * part * part / 32768;
        const WorldView v = world_view(&plain, 1);
        CHECK(v.right == strength * (float)cos_q15(angle) && v.up == strength * (float)sin_q15(angle) && v.push[0] == 0 && v.push[1] == 0 && world_hash(&w) == world_hash(&plain));
        step(&w), step(&plain);
    }
}

TEST(world_slow_time) {
    static World w, plain;
    world_init(&w);
    const uint32_t id = world_add(&w);
    CHECK(world_set_text(&w, id, "velocity", "6 0 0", why));
    plain = w;
    CHECK(world_pace(&w) == 1000);
    world_slow(&w, 0.25f, 40);
    world_freeze(&w, 3);                                           // both count: a frozen step is a step
    world_freeze(&plain, 3);
    for (int left = 40; left > 0; left--) {                        // 30 at a quarter, then 10 that get faster, and none like the one before
        CHECK_EQ(world_pace(&w), left > 10 ? 250u : 1000u - 750u * (uint32_t)left / 11);
        if (left % 7 == 0) {                                       // saved in the middle
            const size_t bytes = world_save(&w, save, sizeof save);
            CHECK(bytes > 0 && world_load(&w, &work, save, bytes));
        }
        CHECK(world_hash(&w) != world_hash(&plain));
        step(&w), step(&plain);
    }
    CHECK(world_pace(&w) == 1000 && w.tick == 37 && world_hash(&w) == world_hash(&plain));      // nothing of it is left
    world_slow(&w, 0.5f, 100);
    world_slow(&w, 0.7f, 3);                                       // the new one counts, and three steps are too few to get faster in
    CHECK(world_pace(&w) == 700 && w.camera.slow_left == 3);
    world_slow(&w, 1, 100);
    CHECK(world_hash(&w) == world_hash(&plain));
    world_slow(&w, NAN, 99999);
    CHECK(world_pace(&w) == 100 && w.camera.slow_left == 3600);
    world_slow(&w, 0.5f, 0);
    world_slow(&w, 0.5f, -3);
    CHECK(world_hash(&w) == world_hash(&plain));
    const size_t bytes = world_save(&w, save, sizeof save), usual = world_save(&plain, again, sizeof again);
    CHECK(bytes == usual && memcmp(save, again, bytes) == 0);      // a save without slow time is as it was before there was any
}

// What the picture shows between two steps goes the straight way, and what began anew is not between anything.
TEST(world_glides_between_steps) {
    static World w;
    world_init(&w);
    const uint32_t id = world_add(&w);
    CHECK(world_set_text(&w, id, "pitch", "10", why) && world_set_text(&w, id, "roll", "350", why) && world_set_text(&w, id, "mark", "disc", why));
    CHECK(world_set_text(&w, id, "clip", "run", why) && world_set_text(&w, id, "clip_length", "0.8", why) && world_set_text(&w, id, "mark_fill", "0.2", why));
    Place p = world_place(&w, 0, 0);
    CHECK(p.pitch == 10 && p.roll == 350 && p.mark_fill == 0.2f);  // it came with this
    step(&w);
    world_set_text(&w, 0, "camera_distance", "20", why);
    step(&w);
    world_begin(&w);
    world_set_text(&w, id, "pitch", "20", why), world_set_text(&w, id, "roll", "10", why), world_set_text(&w, id, "mark_fill", "0.4", why);
    world_set_text(&w, id, "scale", "3 1 1", why), world_set_text(&w, id, "mark_radius", "5", why), world_set_text(&w, 0, "camera_distance", "10", why);
    world_tick(&w, &work);
    p = world_place(&w, 0, 0.25f);
    CHECK(p.pitch == 12.5f && absf(p.roll - 355) < 1e-3f && absf(p.mark_fill - 0.25f) < 1e-6f && p.scale[0] == 1.5f && p.scale[1] == 1);
    CHECK(absf(p.clip_time - 2.25f / 60) < 1e-6f && world_view(&w, 0.25f).distance == 17.5f);
    p = world_place(&w, 0, 1);
    CHECK(p.pitch == 20 && p.roll == 10 && p.mark_fill == 0.4f && p.mark_radius == 5 && p.scale[0] == 3 && p.clip_time == w.things[0].clip_time && world_view(&w, 1).distance == 10);
    float last = p.clip_time;
    for (int i = 3; i < 200; i++) {                                // around its end, too, it goes on by the same way
        step(&w);
        for (int k = 0; k < 4; k++) {
            float at = world_place(&w, 0, (float)k / 4).clip_time;
            at += at < 0 ? 0.8f : 0;
            const float gone = at - last + (at < last - 0.4f ? 0.8f : 0);
            CHECK(gone > -1e-5f && gone < 0.0043f);
            last = at;
        }
    }
    world_begin(&w);
    world_set_text(&w, id, "clip", "bite", why);
    world_tick(&w, &work);
    CHECK(world_place(&w, 0, 0).clip_time == w.things[0].clip_time);                        // another clip is not on the way from the last one
    world_freeze(&w, 1);
    step(&w);
    CHECK(world_place(&w, 0, 0).clip_time == w.things[0].clip_time);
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

// ---- floors ----
static uint32_t with(World *w, const char *const *words) {         // name, value, ..., NULL
    const uint32_t id = world_add(w);
    for (; *words; words += 2) if (!world_set_text(w, id, words[0], words[1], why)) printf("  %s: %s\n", words[0], why), CHECK(false);
    return id;
}
TEST(world_floors) {
    static World w;
    world_init(&w);
    const uint32_t hero = with(&w, (const char *const[]){"name", "Zoe", "at", "0 0 9", "solid", "yes", NULL});
    const uint32_t sword = with(&w, (const char *const[]){"parent", "1", "at", "0 1 0", NULL}), pillar = with(&w, (const char *const[]){"at", "0 0 -4", "fixed", "yes", NULL});
    float slope[2];
    CHECK(world_floor(&w, 0, 0, false, slope) == 0 && slope[0] == 0 && world_place(&w, 0, 1).at[1] == 0);
    // Up a stair of 1.5 metres from z = 2 to z = -1, and there is a platform behind it.
    const uint32_t stairs = with(&w, (const char *const[]){"shape", "box", "size", "4 1.5 3", "at", "0 0 0.5", "ground", "stairs", "fixed", "yes", NULL});
    const uint32_t platform = with(&w, (const char *const[]){"shape", "box", "size", "8 1.5 6", "at", "0 0 -4", "ground", "flat", "fixed", "yes", NULL});
    CHECK_EQ(w.floor_count, 2);
    CHECK(world_floor(&w, 0, 2.1f, false, NULL) == 0 && absf(world_floor(&w, 0, 0.5f, false, slope) - 0.75f) < 1e-5f && absf(slope[0]) < 1e-6f && absf(slope[1] + 0.5f) < 1e-6f);
    CHECK(world_floor(&w, 0, -3, false, slope) == 1.5f && slope[1] == 0 && world_floor(&w, 4.1f, -3, false, NULL) == 0 && world_floor(&w, 2.1f, 0.5f, false, NULL) == 0);
    // Each step is level but for its edge, they only go up, and never far from the slope.
    float before = 0, level = 0;
    for (int k = 1; k < 3000; k++) {
        const float z = 2 - (float)k * 0.001f, up = world_floor(&w, 0.3f, z, true, slope), smooth = world_floor(&w, 0.3f, z, false, NULL);
        CHECK(up >= before && up - before < 0.01f && up >= smooth - 2e-3f && up - smooth < 0.2f && slope[0] == 0 && slope[1] == 0);
        level += up == before;
        before = up;
    }
    CHECK(before == 1.5f && level > 2100);
    // y stays what it was for the rules. The picture, the camera and what hangs on the hero go up; what is fixed stays.
    CHECK(world_set_text(&w, 0, "camera_follow", "Zoe", why) && world_set_text(&w, 0, "camera_soft", "0", why));
    CHECK(world_set_text(&w, hero, "at", "0 0 -3", why) && world_set_text(&w, hero, "ground", "none", why));
    if (world_begin(&w)) world_tick(&w, &work);
    const uint32_t a = world_index(&w, hero), b = world_index(&w, sword), c = world_index(&w, pillar);
    CHECK(w.things[a].at[1] == 0 && world_place(&w, a, 1).at[1] == 1.5f && world_place(&w, b, 1).at[1] == 2.5f && world_place(&w, c, 1).at[1] == 0);
    CHECK(world_view(&w, 1).at[1] == 1.5f);
    // The highest one counts, also when both are below 0; a hidden one and one that is gone do not.
    CHECK(world_set_text(&w, platform, "at", "0 -3 -4", why) && world_floor(&w, 0, -3, false, NULL) == -1.5f);
    const uint32_t deeper = with(&w, (const char *const[]){"shape", "box", "size", "1 1 1", "at", "0 -9 -3", "ground", "flat", NULL});
    CHECK(world_floor(&w, 0, -3, false, NULL) == -1.5f && w.floor_count == 3);
    CHECK(world_set_text(&w, platform, "hidden", "yes", why) && world_floor(&w, 0, -3, false, NULL) == -8);
    CHECK(world_remove(&w, deeper) && w.floor_count == 2 && world_floor(&w, 0, -3, false, NULL) == 0);
    // Turned and made larger: the way up looks to the right then.
    CHECK(world_set_text(&w, stairs, "turn", "-90", why) && world_set_text(&w, stairs, "scale", "1 2 2", why) && world_set_text(&w, stairs, "ground", "ramp", why));
    CHECK(absf(world_floor(&w, 0, 0.5f, true, slope) - 1.5f) < 1e-5f && absf(slope[0] - 0.5f) < 1e-5f && absf(slope[1]) < 1e-5f && world_floor(&w, 2, 0.5f, false, NULL) > 2.4f);
    // Saved, loaded and looked up again: the same.
    static World back;
    const size_t bytes = world_save(&w, save, sizeof save);
    CHECK(bytes > 0 && world_load(&back, &work, save, bytes) && back.floor_count == w.floor_count);
    for (int k = 0; k < 400; k++) {
        const float x = (float)(k % 20) * 0.7f - 7, z = (float)(k / 20) * 0.7f - 7;
        CHECK(world_floor(&w, x, z, k & 1, NULL) == world_floor(&back, x, z, k & 1, NULL));
    }
    for (int k = 0; k < 100; k++) with(&w, (const char *const[]){"shape", "box", "ground", "flat", NULL});
    CHECK_EQ(w.floor_count, MAX_FLOORS);
}
