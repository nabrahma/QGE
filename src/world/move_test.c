// Movement against a reference that walks in tiny steps, walls that nobody gets through, crowds, touches.
#include "world/inner.h"
#include "base/test.h"
#include <math.h>

static World w;
static WorldWork work;
static char why[WORLD_WHY];

static float between(Pcg32 *r, float low, float high) { return low + (float)(pcg32_next(r) >> 8) / 16777216.0f * (high - low); }

static void set(uint32_t id, const char *name, const char *text) {
    const bool ok = world_set_text(&w, id, name, text, why);
    CHECK(ok);
    if (!ok) printf("  %s = %s: %s\n", name, text, why);
}
static void set3(uint32_t id, const char *name, float x, float y, float z) {
    const int32_t n = prop_find(id ? &THING_TABLE : &SCENE_TABLE, name, (uint32_t)strlen(name));
    const PropValue v = world_value(&(id ? &THING_TABLE : &SCENE_TABLE)->props[n], x, y, z);
    CHECK(world_set(&w, id, (uint32_t)n, &v, why));
}
static uint32_t add_wall(float x, float z, float width, float depth, float turn) {
    const uint32_t id = world_add(&w);
    set3(id, "at", x, 0, z);
    set3(id, "size", width, 1, depth);
    set3(id, "turn", turn, 0, 0);
    set(id, "shape", "box");
    set(id, "solid", "yes");
    set(id, "fixed", "yes");
    return id;
}
static uint32_t add_circle(float x, float z, float radius, bool fixed) {
    const uint32_t id = world_add(&w);
    set3(id, "at", x, 0, z);
    set3(id, "radius", radius, 0, 0);
    set(id, "solid", "yes");
    if (fixed) set(id, "fixed", "yes");
    return id;
}
static const Thing *thing(uint32_t id) { return world_thing(&w, id); }
static void step(void) { if (world_begin(&w)) world_tick(&w, &work); }

static float wall_gap(uint32_t id) {                               // to the nearest wall
    const Body *me = &w.bodies[world_index(&w, id)];
    float least = 1e9f, nx, nz;
    for (uint32_t i = 0; i < w.wall_count; i++) least = fminf(least, body_gap(&w.bodies[w.walls[i]], me->at[0], me->at[2], &nx, &nz) - me->radius);
    return least;
}
static const Touch *touch_of(uint32_t a, uint32_t b) {
    for (uint32_t i = 0; i < w.touch_count; i++)
        if (w.touches[i].a == a && w.touches[i].b == b) return &w.touches[i];
    return NULL;
}

// The slow reference: half a millimetre at a time, and out of whatever it is in then.
static void slow_walk(float *x, float *z, float dx, float dz, float radius, int steps) {
    for (int s = 0; s < steps; s++) {
        *x += dx / (float)steps;
        *z += dz / (float)steps;
        for (int round = 0; round < 100; round++) {                // between two walls it takes many to get out of both
            float worst = radius + SKIN, out_x = 0, out_z = 0;
            for (uint32_t i = 0; i < w.wall_count; i++) {
                float nx, nz, gap = body_gap(&w.bodies[w.walls[i]], *x, *z, &nx, &nz);
                if (gap < worst) worst = gap, out_x = nx, out_z = nz;
            }
            if (out_x == 0 && out_z == 0) break;
            *x += out_x * (radius + SKIN - worst);
            *z += out_z * (radius + SKIN - worst);
        }
    }
}

TEST(world_move_matches_small_steps) {
    Pcg32 r;
    pcg32_seed(&r, 21, 1);
    int compared = 0, balanced = 0, slid = 0;
    double worst = 0;
    for (int round = 0; round < 4000; round++) {
        world_init(&w);
        const uint32_t walls = 1 + pcg32_below(&r, 7);
        for (uint32_t i = 0; i < walls; i++) {
            const bool round_one = pcg32_below(&r, 3) == 0;
            const float x = between(&r, -3, 3), z = between(&r, -3, 3);
            if (round_one) {
                add_circle(x, z, between(&r, 0.2f, 1.2f), true);
                continue;
            }
            const float width = between(&r, 0.1f, 3), depth = between(&r, 0.1f, 3), turn = pcg32_below(&r, 2) ? between(&r, 0, 360) : 0;
            add_wall(x, z, width, depth, turn);
        }
        const float radius = between(&r, 0.1f, 0.6f);
        const uint32_t me = add_circle(0, 0, radius, false);
        for (int go = 0; go < 6; go++) {
            const float x = between(&r, -4, 4), z = between(&r, -4, 4), dx = between(&r, -0.6f, 0.6f), dz = between(&r, -0.6f, 0.6f);
            set3(me, "at", x, 0, z);
            if (wall_gap(me) < 2 * SKIN || wall_gap(me) > hypotf(dx, dz)) continue;      // inside is another test, far away is none
            const bool free = world_move(&w, me, dx, dz);
            slid += !free;
            const int steps = (int)(hypotf(dx, dz) * 2000) + 1;
            float sx = x, sz = z;
            slow_walk(&sx, &sz, dx, dz, radius, steps);
            const float off = hypotf(sx - thing(me)->at[0], sz - thing(me)->at[2]);
            CHECK(wall_gap(me) >= SKIN * 0.4f);
            compared++;
            if (off <= 0.012f) {
                worst = fmax(worst, off);
                continue;
            }
            // Head on against a corner, a hair decides how far it slides, or on which side. Then the reference, started 4 mm
            // beside, ends far from itself too, and only that far may the two be apart.
            float spread = 0;
            for (int k = 0; k < 8; k++) {
                float ax = x + (float)cos_q15((uint16_t)(k * 8192)) / 32768 * 0.004f, az = z + (float)sin_q15((uint16_t)(k * 8192)) / 32768 * 0.004f;
                slow_walk(&ax, &az, dx, dz, radius, steps);
                spread = fmaxf(spread, hypotf(ax - sx, az - sz));
            }
            balanced++;
            CHECK(off < 3 * spread && spread > 0.006f);
            if (off >= 3 * spread) printf("  round %d: %g apart, spread %g\n", round, (double)off, (double)spread);
        }
    }
    printf("  %d ways compared, %d along walls, at most %.1f mm apart, %d on the edge of a corner\n", compared, slid, worst * 1000, balanced);
    CHECK(compared > 3000 && slid > 900 && balanced * 50 < slid);
}

// Who keeps running into a corner stands in it. Sharp ones are the hard ones: the way along one wall leads into the other.
TEST(world_move_stands_still_in_corners) {
    for (int angle = 20; angle <= 170; angle += 10) {
        for (int aim = -3; aim <= 3; aim++) {
            world_init(&w);
            const float half = (float)angle * 0.5f * 0.01745329f, reach = 0.3f / sinf(half);
            for (int side = -1; side <= 1; side += 2) {            // the corner is at 0, 0 and opens to +x
                const float along_x = cosf(half), along_z = (float)side * sinf(half);
                add_wall(along_x * 5 - sinf(half) * 0.1f, along_z * 5 + (float)side * cosf(half) * 0.1f, 10, 0.2f, (float)-side * (float)angle * 0.5f);
            }
            const uint32_t me = add_circle(reach + 0.4f, 0, 0.3f, false);
            const float way = (float)aim * 0.3f * (1.57079633f - half);      // aslant, but along either wall it leads into the corner
            for (int i = 0; i < 40; i++) world_move(&w, me, -0.1f * cosf(way), 0.1f * sinf(way));
            const float x = thing(me)->at[0], z = thing(me)->at[2];
            CHECK(hypotf(x - reach, z) < 0.01f + 2 * SKIN / sinf(half));
            for (int i = 0; i < 20; i++) {
                world_move(&w, me, -0.1f * cosf(way), 0.1f * sinf(way));
                CHECK(hypotf(thing(me)->at[0] - x, thing(me)->at[2] - z) < 0.0001f);
            }
        }
    }
}

// Thin walls, fast things: 100 metres per second is more than a metre and a half per tick.
TEST(world_move_never_through_walls) {
    Pcg32 r;
    pcg32_seed(&r, 22, 1);
    world_init(&w);
    add_wall(0, -10, 20.4f, 0.02f, 0);
    add_wall(0, 10, 20.4f, 0.02f, 0);
    add_wall(-10, 0, 0.02f, 20.4f, 0);
    add_wall(10, 0, 20.4f, 0.02f, 90);
    add_wall(3, 2, 6, 0.01f, 33);
    add_circle(-4, -3, 1.5f, true);
    uint32_t ids[60];
    for (int i = 0; i < 60; i++) {
        const float x = between(&r, -9, 9), z = between(&r, -9, 9), radius = between(&r, 0.01f, 0.4f);
        ids[i] = add_circle(x, z, radius, false);
        if (i % 2) set3(ids[i], "bounce", between(&r, 0, 1), 0, 0);
    }
    for (int tick = 0; tick < 3000; tick++) {
        for (int i = 0; i < 60; i++) {
            const bool thrown = pcg32_below(&r, 10) == 0, moved = pcg32_below(&r, 40) == 0;
            const float x = between(&r, -1, 1), z = between(&r, -1, 1);
            if (thrown) set3(ids[i], "velocity", x * 70, 0, z * 70);
            if (moved) world_move(&w, ids[i], z * 30, x * 30);
        }
        step();
        for (int i = 0; i < 60; i++) {
            const Thing *t = thing(ids[i]);
            CHECK(fabsf(t->at[0]) < 10 && fabsf(t->at[2]) < 10);
        }
    }
    int inside = 0;
    for (int i = 0; i < 60; i++) inside += wall_gap(ids[i]) < 0;
    CHECK_EQ(inside, 0);
}

TEST(world_move_slides_and_stops) {
    world_init(&w);
    add_wall(0, 2, 10, 1, 0);
    const uint32_t me = add_circle(0, 0.9f, 0.5f, false);
    CHECK(!world_move(&w, me, 0.3f, 0.4f));                        // the wall begins at 1.5, so it stops at 1.0
    CHECK(fabsf(thing(me)->at[0] - 0.3f) < 1e-5f && fabsf(thing(me)->at[2] - (1 - SKIN)) < 1e-4f);
    CHECK(world_move(&w, me, 0.5f, 0));                            // along it is free
    CHECK(world_move(&w, me, 0, -0.2f));
    add_wall(2, 0, 1, 10, 0);
    CHECK(!world_move(&w, me, 40, 40));                            // into the corner
    CHECK(fabsf(thing(me)->at[0] - (1 - SKIN)) < 1e-3f && fabsf(thing(me)->at[2] - (1 - SKIN)) < 1e-3f);
    for (int i = 0; i < 100; i++) {
        const float x = thing(me)->at[0], z = thing(me)->at[2];
        world_move(&w, me, 0.1f, 0.1f);
        CHECK(fabsf(thing(me)->at[0] - x) < 1e-4f && fabsf(thing(me)->at[2] - z) < 1e-4f);      // and it does not tremble there
    }
    CHECK(!world_move(&w, me, NAN, 0) && !world_move(&w, 99, 1, 0) && thing(me)->at[0] == thing(me)->at[0]);

    set3(me, "velocity", 3, 0, 4);                                 // a wall takes the part that points into it
    step();
    CHECK(fabsf(thing(me)->velocity[0]) < 1e-3f && fabsf(thing(me)->velocity[2]) < 1e-3f);
    set3(me, "at", 0, 0, 0);
    set3(me, "velocity", 0, 0, 60);
    set3(me, "bounce", 1, 0, 0);
    step();
    CHECK(fabsf(thing(me)->velocity[2] + 60) < 1e-3f && thing(me)->at[2] < 1);
}

TEST(world_move_drag_and_free_things) {
    world_init(&w);
    add_wall(0, 2, 10, 1, 0);
    const uint32_t me = world_add(&w);                             // not solid: walls mean nothing to it
    set3(me, "velocity", 6, 3, 12);
    for (int i = 0; i < 60; i++) step();
    CHECK(fabsf(thing(me)->at[0] - 6) < 1e-3f && fabsf(thing(me)->at[1] - 3) < 1e-3f && fabsf(thing(me)->at[2] - 12) < 1e-3f);
    set3(me, "drag", 5, 0, 0);
    for (int i = 0; i < 8; i++) step();
    CHECK(thing(me)->velocity[0] > 2.8f && thing(me)->velocity[0] < 3.3f);
    for (int i = 0; i < 300; i++) step();
    CHECK(thing(me)->velocity[0] == 0 && thing(me)->velocity[1] == 0 && thing(me)->velocity[2] == 0);
    set3(me, "at", 999, 999, 999);
    set3(me, "drag", 0, 0, 0);
    set3(me, "velocity", 100, 100, 100);
    for (int i = 0; i < 60; i++) step();
    CHECK(thing(me)->at[0] == WORLD_FAR && thing(me)->at[1] == WORLD_FAR && thing(me)->at[2] == WORLD_FAR);
}

// ---- traps ----
TEST(world_move_out_of_walls) {
    world_init(&w);
    const uint32_t me = add_circle(0, 0, 0.4f, false);
    const uint32_t pit = add_wall(0, 1, 4, 3, 0);                  // it appears around somebody
    step();
    CHECK(wall_gap(me) >= 0 && fabsf(thing(me)->at[2] - (-0.9f - SKIN)) < 1e-3f && thing(me)->at[0] == 0);
    set(pit, "low", "yes");
    set(me, "flies", "yes");
    for (int i = 0; i < 20; i++) world_move(&w, me, 0, 0.1f), step();
    CHECK(thing(me)->at[2] > 1);                                   // over the pit
    set(me, "flies", "no");
    step();
    CHECK(wall_gap(me) >= 0);                                      // the dash is over: to the nearest edge
    // A door that slides over somebody pushes them.
    world_init(&w);
    const uint32_t door = add_wall(-3, 0, 1, 4, 0), you = add_circle(0, 0, 0.5f, false);
    set3(door, "velocity", 2, 0, 0);
    for (int i = 0; i < 120; i++) { step(); CHECK(wall_gap(you) >= -1e-3f); }
    CHECK(fabsf(thing(door)->at[0] - 1) < 1e-3f && thing(you)->at[0] >= 2);
    // A box and a circle without any size, in a wall, on a wall and on each other.
    world_init(&w);
    add_wall(0, 0, 0, 0, 0);
    const uint32_t a = add_circle(0, 0, 0, false), b = add_circle(0, 0, 0, false);
    for (int i = 0; i < 30; i++) world_move(&w, a, 0.01f, 0), step();
    CHECK(thing(a)->at[0] == thing(a)->at[0] && fabsf(thing(a)->at[0]) < 2 && fabsf(thing(b)->at[0]) < 2);
}

TEST(world_push_apart) {
    world_init(&w);
    const uint32_t a = add_circle(1, 1, 0.5f, false), b = add_circle(1, 1, 0.5f, false);   // the same place
    for (int i = 0; i < 30; i++) step();
    float dx = thing(a)->at[0] - thing(b)->at[0], dz = thing(a)->at[2] - thing(b)->at[2];
    CHECK(hypotf(dx, dz) > 0.999f && hypotf(dx, dz) < 1.01f);
    CHECK(fabsf(thing(a)->at[0] + thing(b)->at[0] - 2) < 1e-4f && fabsf(thing(a)->at[2] + thing(b)->at[2] - 2) < 1e-4f);   // each half the way
    world_init(&w);
    const uint32_t heavy = add_circle(0, 0, 0.5f, false), light = add_circle(0.6f, 0, 0.5f, false), ghost = add_circle(0, 0.3f, 0.5f, false);
    set3(heavy, "weight", 9, 0, 0);
    set(ghost, "ghost", "yes");
    for (int i = 0; i < 30; i++) step();
    CHECK(fabsf(thing(heavy)->at[0] + 0.04f) < 2e-3f && fabsf(thing(light)->at[0] - 0.96f) < 2e-3f);
    CHECK(thing(ghost)->at[0] == 0 && thing(ghost)->at[2] == 0.3f && thing(heavy)->at[2] == 0);

    // A crowd in a small room: nobody is pushed out of it, and in the end nobody stands in anybody.
    Pcg32 r;
    pcg32_seed(&r, 23, 1);
    world_init(&w);
    for (int side = 0; side < 4; side++) add_wall(side == 0 ? 6 : side == 1 ? -6 : 0, side == 2 ? 6 : side == 3 ? -6 : 0, 12.2f, 0.2f, side < 2 ? 90 : 0);
    uint32_t ids[90];
    for (int i = 0; i < 90; i++) {
        const float x = between(&r, -1, 1), z = between(&r, -1, 1);
        ids[i] = add_circle(x, z, 0.4f, false);
    }
    for (int i = 0; i < 600; i++) {
        step();
        for (int k = 0; k < 90; k++) CHECK(wall_gap(ids[k]) >= 0);
    }
    float deepest = 0;
    for (int i = 0; i < 90; i++)
        for (int k = 0; k < i; k++) {
            float nx, nz;
            deepest = fminf(deepest, pair_gap(&w.bodies[world_index(&w, ids[i])], &w.bodies[world_index(&w, ids[k])], &nx, &nz));
        }
    CHECK(deepest > -0.02f);
}

// ---- touches ----
TEST(world_near_matches_all_pairs) {
    Pcg32 r;
    pcg32_seed(&r, 24, 1);
    uint32_t found = 0, needed = 0, extra = 0;
    for (int round = 0; round < 60; round++) {
        world_init(&w);
        const int count = round < 3 ? MAX_THINGS : 150;
        for (int i = 0; i < count; i++) {
            const float wide = round % 3 ? 12 : 200;
            const float x = between(&r, -wide, wide), z = between(&r, -wide, wide);
            const bool box = pcg32_below(&r, 5) == 0, fixed = pcg32_below(&r, 3) == 0;
            const float width = between(&r, 0, 9), depth = between(&r, 0, 2), turn = between(&r, 0, 360), radius = pcg32_below(&r, 5) ? between(&r, 0, 0.8f) : between(&r, 0, 5);
            const uint32_t id = box ? add_wall(x, z, width, depth, turn) : add_circle(x, z, radius, fixed);
            if (pcg32_below(&r, 3) == 0) set(id, "solid", "no"), set(id, "sensor", "yes");
            if (pcg32_below(&r, 4) == 0) set3(id, "team", (float)pcg32_below(&r, 3), 0, 0);
            if (i > 5 && pcg32_below(&r, 6) == 0) set3(id, "parent", (float)(id - 1 - pcg32_below(&r, 4)), 0, 0);
            work.travelled[i] = pcg32_below(&r, 3) ? 0 : between(&r, 0, 1);
        }
        const float margin = between(&r, 0, 0.2f);
        const uint32_t n = find_near(&w, &work, margin);
        for (uint32_t i = 1; i < n; i++) CHECK(work.near[i - 1].a < work.near[i].a || (work.near[i - 1].a == work.near[i].a && work.near[i - 1].b < work.near[i].b));
        uint32_t at = 0;
        for (uint32_t a = 0; a < w.count; a++)
            for (uint32_t b = a + 1; b < w.count; b++) {
                const Body *p = &w.bodies[a], *q = &w.bodies[b];
                const bool in_list = at < n && work.near[at].a == a && work.near[at].b == b;
                const bool allowed = p->flags & (BODY_SOLID | BODY_SENSOR) && q->flags & (BODY_SOLID | BODY_SENSOR) && pair_matters(&w, a, b);
                at += in_list;
                if (!allowed) { CHECK(!in_list); continue; }
                float nx, nz;                                      // whoever can have touched must be there; a few more may be
                const float gap = pair_gap(p, q, &nx, &nz);
                if (gap <= work.travelled[a] + work.travelled[b] + margin - 1e-4f) CHECK(in_list), needed++;
                else extra += in_list;
            }
        CHECK_EQ(at, n);
        CHECK_EQ(work.near_refused, 0);
        found += n;
    }
    printf("  %u pairs near, %u of them may touch, %u only nearly\n", found, needed, extra);
    CHECK(found > 5000 && extra < needed);
}

TEST(world_touch_begins_and_ends) {
    world_init(&w);
    const uint32_t plate = world_add(&w), me = add_circle(3, 0, 0.4f, false), wall = add_wall(-3, 0, 1, 5, 0);
    set(plate, "sensor", "yes");
    set(plate, "shape", "box");
    set(plate, "fixed", "yes");
    int began = 0, ended = 0;
    for (int i = 0; i < 80; i++) {
        world_begin(&w);
        world_move(&w, me, -0.1f, 0);
        world_tick(&w, &work);
        for (uint32_t k = 0; k < w.touch_count; k++) {
            const Touch *t = &w.touches[k];
            if (t->a == plate) {
                CHECK(t->b == me);
                if (t->began) { began++; CHECK(fabsf(thing(me)->at[0] - 0.9f) < 0.11f && t->nx == -1); }
                else { ended++; CHECK(fabsf(thing(me)->at[0] + 0.9f) < 0.11f); }
            } else CHECK(t->a == me && t->b == wall && t->began && fabsf(t->nx - 1) < 1e-5f);
        }
    }
    CHECK(began == 1 && ended == 1 && w.pair_count == 1);          // it stands at the wall and still touches it
    world_begin(&w);
    CHECK(world_remove(&w, wall));                                 // gone while it is touched
    world_tick(&w, &work);
    CHECK(w.touch_count == 1 && !w.touches[0].began && w.touches[0].b == wall && w.pair_count == 0);
}

TEST(world_touch_fast_arrow) {
    for (int box = 0; box < 2; box++) {
        world_init(&w);
        const uint32_t arrow = world_add(&w), imp = box ? add_wall(5.13f, 0, 0.1f, 0.6f, 20) : add_circle(5.13f, 0, 0.1f, false), friend = add_circle(8, 0, 0.3f, false), low = add_wall(9, 0, 1, 1, 0);
        set(arrow, "sensor", "yes");
        set3(arrow, "radius", 0.05f, 0, 0);
        set3(arrow, "velocity", 80, 0, 0);
        set3(arrow, "team", 2, 0, 0);
        set3(friend, "team", 2, 0, 0);
        set(arrow, "flies", "yes");
        set(low, "low", "yes");
        int began = 0, ended = 0;
        for (int i = 0; i < 12; i++) {
            step();
            const Touch *t = touch_of(arrow, imp);
            if (t && t->began) { began++; CHECK(t->nx < -0.9f); }
            if (t && !t->began) ended++;
            CHECK(!touch_of(arrow, friend) && !touch_of(arrow, low));
        }
        CHECK(began == 1 && ended == 1);
        // Put somewhere else, it did not fly there.
        set3(arrow, "velocity", 0, 0, 0);
        set3(arrow, "at", 0, 0, 0);
        step();
        set3(arrow, "at", 10, 0, 0);
        step();
        CHECK(!touch_of(arrow, imp));
    }
    // A ball that comes back from a wall within one tick still touched it.
    world_init(&w);
    const uint32_t ball = add_circle(0, 0, 0.1f, false), wall = add_wall(1, 0, 0.2f, 4, 0);
    set3(ball, "velocity", 100, 0, 0);
    set3(ball, "bounce", 1, 0, 0);
    step();
    CHECK(touch_of(ball, wall) && touch_of(ball, wall)->began && thing(ball)->at[0] < 0.2f);
    step();
    CHECK(touch_of(ball, wall) && !touch_of(ball, wall)->began);
}

// An arrow goes through a thin wall and into somebody behind it within one tick. The wall comes first, whoever is older.
TEST(world_touch_wall_before_whom_it_hides) {
    for (int older = 0; older < 2; older++) {
        world_init(&w);
        const uint32_t arrow = world_add(&w);
        uint32_t wall = 0, imp = 0;
        for (int i = 0; i < 2; i++) {
            if (i == older) wall = add_wall(0.4f, 0, 0.02f, 2, 0);
            else imp = add_circle(0.95f, 0, 0.3f, false);
        }
        set(arrow, "sensor", "yes");
        set3(arrow, "radius", 0.05f, 0, 0);
        set3(arrow, "velocity", 80, 0, 0);
        step();
        CHECK(w.touch_count == 2 && w.touches[0].b == wall && w.touches[1].b == imp);
        CHECK(fabsf(w.touches[0].when - 0.34f / (80.0f / 60)) < 1e-4f && fabsf(w.touches[1].when - 0.6f / (80.0f / 60)) < 1e-4f);
        CHECK(w.touches[0].nx == -1 && w.touches[1].nx == -1);     // the way back, also when it ended behind the middle
        step();
        CHECK(w.touch_count == 2 && !w.touches[0].began && w.touches[0].when == 0 && w.touches[0].a == arrow);
    }
}

// `when` against small steps, for things that fly by each other.
TEST(world_touch_when_matches_small_steps) {
    Pcg32 r;
    pcg32_seed(&r, 26, 1);
    int touched = 0;
    for (int round = 0; round < 400; round++) {
        world_init(&w);
        for (int i = 0; i < 12; i++) {
            const float x = between(&r, -2, 2), z = between(&r, -2, 2);
            const bool sensor = i % 2, box = !sensor && i % 4 == 0;
            const float width = between(&r, 0.02f, 1), depth = between(&r, 0.02f, 1), turn = between(&r, 0, 360), radius = between(&r, 0.02f, 0.4f);
            const float vx = between(&r, -70, 70), vz = between(&r, -70, 70);
            const uint32_t id = box ? add_wall(x, z, width, depth, turn) : add_circle(x, z, radius, true);
            if (sensor) set(id, "solid", "no"), set(id, "sensor", "yes"), set(id, "fixed", "no");
            if (sensor || i % 3 == 0) set3(id, "velocity", vx, 0, vz);
        }
        step();
        for (uint32_t i = 1; i < w.touch_count; i++) CHECK(w.touches[i - 1].when <= w.touches[i].when);
        for (uint32_t a = 0; a < w.count; a++)
            for (uint32_t b = a + 1; b < w.count; b++) {
                const Touch *t = touch_of(a + 1, b + 1);
                Body p = w.bodies[a], q = w.bodies[b];
                if (!((p.flags ^ q.flags) & BODY_SENSOR)) { CHECK(!t); continue; }
                float first = 2, least = 1e9f, nx, nz;
                for (int s = 0; s <= 400 && first > 1; s++) {
                    const float part = (float)s / 400;
                    for (int k = 0; k < 2; k++) {
                        p.mid[k] = p.mid_was[k] + (w.bodies[a].mid[k] - p.mid_was[k]) * part;
                        q.mid[k] = q.mid_was[k] + (w.bodies[b].mid[k] - q.mid_was[k]) * part;
                    }
                    const float gap = pair_gap(&p, &q, &nx, &nz);
                    least = fminf(least, gap);
                    if (gap <= 0) first = part;
                }
                if (first > 1 && least < 0.01f) continue;          // too near to tell
                CHECK((t != NULL) == (first <= 1));
                if (!t || first > 1) continue;
                CHECK(t->when <= first + 1e-4f && (t->when >= first - 0.0026f || (first - t->when) < 0.1f));    // a grazing touch is found late by steps
                touched++;
            }
    }
    CHECK(touched > 1000);
}

// ---- parents ----
TEST(world_parents) {
    world_init(&w);
    const uint32_t hero = add_circle(2, 0, 0.5f, false), arm = world_add(&w), sword = world_add(&w), imp = add_circle(2, 1.6f, 0.3f, false);
    set3(arm, "parent", (float)hero, 0, 0);
    set3(sword, "parent", (float)arm, 0, 0);
    set3(arm, "at", 0, 1, 0.5f);
    set3(sword, "at", 0, 0, 0.5f);
    set3(sword, "radius", 0.2f, 0, 0);
    set(sword, "sensor", "yes");
    step();
    const Body *b = &w.bodies[world_index(&w, sword)];
    CHECK(b->at[0] == 2 && b->at[1] == 1 && b->at[2] == 1 && b->root == hero && !touch_of(sword, imp));
    set3(hero, "turn", 90, 0, 0);
    CHECK(b->at[0] == 3 && b->at[2] == 0 && b->turn == 90);
    set3(hero, "scale", 2, 3, 2);
    CHECK(b->at[0] == 4 && b->at[1] == 3 && b->scale[1] == 3 && fabsf(b->radius - 0.4f) < 1e-6f);
    set3(hero, "scale", 1, 1, 1);
    set3(hero, "turn", 0, 0, 0);
    world_begin(&w);
    world_move(&w, hero, 0, 0.2f);
    CHECK(fabsf(b->at[2] - 1.2f) < 1e-6f);                         // at once, for questions within the same step
    world_tick(&w, &work);
    CHECK(fabsf(b->at[2] - 1.2f) < 1e-6f && touch_of(sword, imp) && touch_of(sword, imp)->began);
    CHECK(!world_move(&w, arm, 1, 0));
    set(hero, "hidden", "yes");
    CHECK(world_place(&w, world_index(&w, sword), 1).hidden);
    set(hero, "hidden", "no");

    CHECK(!world_set_text(&w, hero, "parent", "3", why) && strstr(why, "circle") && thing(hero)->parent == 0);
    CHECK(world_set_text(&w, sword, "parent", "0", why) && b->at[0] == 0 && b->at[2] == 0.5f && w.child_count == 1);
    CHECK(world_set_text(&w, sword, "parent", "2", why));
    CHECK(world_remove(&w, hero) && w.count == 1 && w.ids[0] == imp && w.child_count == 0 && !world_remove(&w, sword));   // with all that hung on it
    // A shield hangs on its owner: it does not block them, nobody pushes it, and it pushes others.
    world_init(&w);
    const uint32_t owner = add_circle(0, 0, 0.5f, false), shield = add_circle(0, 0.6f, 0.4f, true), foe = add_circle(0, 2, 0.4f, false);
    set3(shield, "parent", (float)owner, 0, 0);
    for (int i = 0; i < 60; i++) {
        world_begin(&w);
        world_move(&w, owner, 0, 0.05f);
        world_tick(&w, &work);
    }
    CHECK(fabsf(thing(owner)->at[2] - 3) < 1e-3f && thing(foe)->at[2] > 4.35f && w.wall_count == 0);
    // Sixteen deep works, seventeen does not, also when the lower part of a chain is hung up.
    world_init(&w);
    for (int i = 0; i < 20; i++) world_add(&w);
    for (int i = 2; i <= 17; i++) CHECK(world_set(&w, (uint32_t)i, 3, &(PropValue){.n = {i - 1}}, why));
    CHECK(!world_set(&w, 18, 3, &(PropValue){.n = {17}}, why) && strstr(why, "at most 16"));
    CHECK(!world_set(&w, 1, 3, &(PropValue){.n = {19}}, why) && w.things[0].parent == 0);
}

// Put somewhere else, a whole family is just there: what hangs on it, at any depth, hits nobody on the way and glides nowhere.
TEST(world_jump_takes_the_family) {
    for (int by_parent = 0; by_parent < 2; by_parent++) {
        world_init(&w);
        const uint32_t hero = add_circle(-5, 0, 0.3f, false), arm = world_add(&w), sword = world_add(&w), imp = add_circle(0, 1, 0.3f, false), post = add_circle(5, 0, 0.1f, true);
        set3(arm, "parent", (float)hero, 0, 0);
        set3(sword, "parent", (float)arm, 0, 0);
        set3(sword, "at", 0, 0, 1);
        set(sword, "sensor", "yes");
        set3(post, "at", 5, 0, -3);
        step();
        CHECK(world_begin(&w));
        if (by_parent) set3(arm, "parent", (float)post, 0, 0);
        else set3(hero, "at", 5, 0, 0);
        world_tick(&w, &work);
        CHECK(!touch_of(sword, imp));
        for (uint32_t i = 0; i < 3; i++) CHECK(world_place(&w, i, 0).at[0] == world_place(&w, i, 1).at[0]);
        CHECK(world_begin(&w));                                    // a step is still a step, for all of them
        set3(by_parent ? post : hero, "at", 4.5f, 0, by_parent ? -3 : 0);
        world_tick(&w, &work);
        CHECK(world_place(&w, 2, 0).at[0] == 5 && world_place(&w, 2, 1).at[0] == 4.5f);
    }
}

// Whatever moves a wall, and however fast: whoever stands in its way ends in front of it.
TEST(world_walls_take_along) {
    Pcg32 r;
    pcg32_seed(&r, 25, 1);
    int taken = 0;
    for (int round = 0; round < 3000; round++) {
        world_init(&w);
        const float turn = pcg32_below(&r, 2) ? 0 : between(&r, 0, 360), speed = between(&r, 1, 100), thick = between(&r, 0.02f, 0.5f), radius = between(&r, 0.05f, 0.5f);
        const int how = (int)pcg32_below(&r, 3);                   // by itself, by a script, or on something that moves
        const uint32_t post = add_circle(-1000, 0, 0, true), door = add_wall(0, 0, thick, 6, turn);
        float dx, dz;
        world_direction(turn + 90, &dx, &dz);                      // out of its broad side
        const float side = pcg32_below(&r, 2) ? 1.0f : -1.0f, ahead = side * (thick / 2 + radius + between(&r, 0.01f, 1.7f)), along = between(&r, -2, 2);
        const uint32_t me = add_circle(dx * ahead + dz * along, dz * ahead - dx * along, radius, false);
        if (how == 2) set3(post, "at", 0, 0, 0), set(post, "solid", "no"), set3(door, "parent", (float)post, 0, 0);
        const uint32_t mover = how == 2 ? post : door;
        const float x = thing(me)->at[0], z = thing(me)->at[2];
        CHECK(world_begin(&w));
        if (how == 1) {
            const float by = fminf(speed / 60, 0.99f);             // a script's step; further would be a jump
            set3(door, "at", side * dx * by, 0, side * dz * by);
        } else set3(mover, "velocity", side * dx * speed, 0, side * dz * speed);
        world_tick(&w, &work);
        const Body *wall = &w.bodies[world_index(&w, door)], *b = &w.bodies[world_index(&w, me)];
        const float in_front = side * ((b->at[0] - wall->at[0]) * dx + (b->at[2] - wall->at[2]) * dz) - thick / 2 - radius;
        CHECK(in_front >= SKIN * 0.4f);
        const float moved = hypotf(b->at[0] - x, b->at[2] - z);
        taken += moved > 0;
        CHECK(moved == 0 || (in_front < SKIN * 1.6f && fabsf((b->at[0] - x) * dz - (b->at[2] - z) * dx) < 1e-3f));    // straight ahead
    }
    CHECK(taken > 700);
    // Another wall behind them stops them, also a thin one. Then the fast one is let through, but nobody goes through the still one.
    world_init(&w);
    const uint32_t me = add_circle(1, 0, 0.3f, false), press = add_wall(0, 0, 0.3f, 4, 0);
    add_wall(1.5f, 0, 0.02f, 4, 0);
    set3(press, "velocity", 30, 0, 0);
    for (int i = 0; i < 20; i++) { step(); CHECK(thing(me)->at[0] < 1.5f); }
    for (int i = 0; i < 5; i++) step();
    CHECK(wall_gap(me) >= 0);
}

// ---- clocks ----
// A thing that fades is on its way out: it is gone in the tick that was said, and until then nothing finds or touches it.
TEST(world_fades) {
    world_init(&w);
    const uint32_t imp = add_circle(1, 0, 0.5f, false), sword = world_add(&w), wall = add_wall(0, 3, 4, 1, 0), plate = world_add(&w);
    set3(sword, "parent", (float)imp, 0, 0);
    set(sword, "sensor", "yes");
    set(plate, "sensor", "yes");
    set3(plate, "at", 1, 0, 0);
    step();
    CHECK(touch_of(imp, plate) && w.pair_count == 1 && w.wall_count == 1);
    const Ask but = {.except = plate};
    uint32_t ids[8];
    RayHit hit;
    CHECK(world_circle(&w, 1, 0, 0.1f, &but, ids, 8) == 2 && world_nearest(&w, 1, 0, 1, &but) == imp && world_ray(&w, -3, 0, 3, 0, 0, &but, &hit) && !world_sees(&w, 0, 0, 0, 6));

    set3(imp, "fade_ticks", 8, 0, 0);
    set3(wall, "fade_ticks", 3600, 0, 0);
    CHECK(w.walls_hash == 0 && w.wall_count == 0 && world_sees(&w, 0, 0, 0, 6));
    CHECK(world_circle(&w, 1, 0, 0.1f, &but, ids, 8) == 0 && world_arc(&w, 0, 0, 3, 90, 60, &but, ids, 8) == 0 && !world_ray(&w, -3, 0, 3, 0, 0, &but, &hit));
    CHECK(world_nearest(&w, 1, 0, 0.5f, &but) == 0 && world_all(&w, NULL, ids, 8) == 4);   // but it is still in the room
    float before = 1;
    for (int tick = 1; tick <= 7; tick++) {
        if (tick == 4) {                                           // time stands still, and so does the picture
            world_freeze(&w, 3);
            for (int i = 0; i < 3; i++) CHECK(!world_begin(&w) && thing(imp)->fade_ticks == 5 && world_place(&w, 0, 0).shown == before && world_place(&w, 0, 0.7f).shown == before);
        }
        step();
        CHECK(tick > 1 ? w.touch_count == 0 : w.touch_count == 1 && !touch_of(imp, plate)->began);
        const Place from = world_place(&w, 0, 0), to = world_place(&w, 0, 1), held = world_place(&w, 1, 1);
        CHECK(thing(imp)->fade_ticks == 8 - tick && !world_faded(&w, 0) && from.shown == before && held.shown == to.shown);
        CHECK(fabsf(to.shown - (float)(7 - tick) / 7) < 1e-6f);
        before = to.shown;
    }
    CHECK(before == 0);                                            // nothing jumps when it goes
    step();
    CHECK(world_faded(&w, 0) == imp && world_faded(&w, imp) == 0 && w.count == 4);         // the caller takes it away
    CHECK(world_remove(&w, imp) && w.count == 2 && !world_faded(&w, 0));

    set3(wall, "fade_ticks", 0, 0, 0);                             // whole again
    CHECK(w.walls_hash != 0 && w.wall_count == 1 && !world_sees(&w, 0, 0, 0, 6) && world_place(&w, world_index(&w, wall), 1).shown == 1);
    set3(wall, "fade_ticks", 4, 0, 0);
    step();
    set3(wall, "fade_ticks", 4, 0, 0);                             // said again: it goes on
    CHECK(thing(wall)->fade_ticks == 3 && world_place(&w, world_index(&w, wall), 1).shown == 2.0f / 3);
    for (int i = 0; i < 3; i++) CHECK(!world_faded(&w, 0)), step();
    CHECK(world_faded(&w, 0) == wall);
    set3(plate, "fade_ticks", 1, 0, 0);
    step();
    CHECK(world_faded(&w, wall) == plate);                         // one tick is this one
}

// Whatever hangs on a thing fades with it, and faster when it fades itself.
// A rule may say `fade_ticks = 20` in every tick, or a second blow may ask for it. Every whole, moment and new number.
TEST(world_fades_only_sooner) {
    for (int whole = 1; whole <= 12; whole++)
        for (int gone = 0; gone <= whole; gone++)
            for (int now = 0; now <= 14; now++) {
                world_init(&w);
                const uint32_t a = world_add(&w);
                set3(a, "fade_ticks", 5, 0, 0);
                set3(a, "fade_ticks", (float)whole, 0, 0);         // nothing was counted yet, so the last word is the one that holds
                for (int i = 0; i < gone; i++) step();
                const int left = whole - gone;
                static World before;                                 // larger than the whole stack of a program on Windows
                before = w;
                float seen = world_place(&w, 0, 1).shown;
                set3(a, "fade_ticks", (float)now, 0, 0);
                if (now == 0) {
                    CHECK(world_place(&w, 0, 1).shown == 1 && !(w.bodies[0].flags & BODY_FADES) && thing(a)->fade_from == 0);
                    set3(a, "fade_ticks", 14, 0, 0);               // from the beginning, in the same tick
                    CHECK(thing(a)->fade_ticks == 14 && world_place(&w, 0, 1).shown == 1);
                    continue;
                }
                if (gone && now >= left) CHECK(memcmp(&w, &before, sizeof w) == 0);
                const int last = gone && now >= left ? left : now;
                CHECK(thing(a)->fade_ticks == last);
                if (!gone) seen = world_place(&w, 0, 1).shown;
                for (int i = 0; i < last; i++) {
                    CHECK(!world_faded(&w, 0) && world_place(&w, 0, 1).shown <= seen);         // never clearer again
                    seen = world_place(&w, 0, 1).shown;
                    step();
                }
                CHECK(world_faded(&w, 0) == a && (whole == 1 || last == 1 || seen == 0));
            }

    world_init(&w);                                                // 20 of 40 left, now 5: from half to nothing in even steps
    const uint32_t a = world_add(&w);
    set3(a, "fade_ticks", 41, 0, 0);
    for (int i = 0; i < 20; i++) step();
    CHECK(world_place(&w, 0, 1).shown == 0.5f);
    set3(a, "fade_ticks", 5, 0, 0);
    for (int i = 4; i >= 0; i--) { CHECK(world_place(&w, 0, 1).shown == (float)i / 8); step(); }
    CHECK(world_faded(&w, 0) == a);
}

TEST(world_fades_with_its_parent) {
    world_init(&w);
    const uint32_t a = world_add(&w), b = world_add(&w), c = world_add(&w);
    set3(b, "parent", (float)a, 0, 0);
    set3(c, "parent", (float)b, 0, 0);
    set3(a, "fade_ticks", 5, 0, 0);
    set3(c, "fade_ticks", 3, 0, 0);
    step();
    const float first = 3.0f / 4, third = first * 0.5f;            // of 5: 3 of 4 steps are left. Of 3: 1 of 2
    CHECK(world_place(&w, 0, 1).shown == first && world_place(&w, 1, 1).shown == first && world_place(&w, 2, 1).shown == third);
    CHECK(world_place(&w, 2, 0).shown == 1 && w.bodies[1].flags & BODY_FADES);
    set3(a, "fade_ticks", 0, 0, 0);
    CHECK(world_place(&w, 1, 1).shown == 1 && !(w.bodies[1].flags & BODY_FADES) && w.bodies[2].flags & BODY_FADES);
}

TEST(world_clocks) {
    world_init(&w);
    const uint32_t a = world_add(&w), s = world_add(&w), still = world_add(&w);
    set(a, "clip", "attack");
    set3(a, "clip_length", 0.5f, 0, 0);
    set(a, "clip_loop", "no");
    set(s, "sprite", "imp");
    set3(s, "columns", 8, 0, 0);
    set3(s, "rows", 4, 0, 0);
    set3(s, "frame", 2, 0, 0);
    set3(s, "frames", 3, 0, 0);
    set3(s, "frame_rate", 10, 0, 0);
    set3(s, "directions", 4, 0, 0);
    set3(a, "flash_ticks", 3, 0, 0);
    for (int i = 0; i < 20; i++) step();
    CHECK(fabsf(thing(a)->clip_time - 20.0f / 60) < 1e-4f && thing(a)->flash_ticks == 0 && thing(still)->clip_time == 0);
    for (int i = 0; i < 20; i++) step();
    CHECK(thing(a)->clip_time == 0.5f && thing(s)->clip_time < 0.3f);
    set3(s, "clip_time", 0.25f, 0, 0);
    CHECK_EQ(thing_frame(thing(s), 0, 0), 4);
    CHECK_EQ(thing_frame(thing(s), 90, 0), 7);
    CHECK_EQ(thing_frame(thing(s), -90, 0), 13);
    CHECK_EQ(thing_frame(thing(s), 135, 90), 4 + 3);               // 45 degrees away counts as the next side
    set(a, "clip", "run");
    set(a, "clip_loop", "yes");
    for (int i = 0; i < 8; i++) step();
    CHECK(world_figure(&w, a) && strcmp(world_figure(&w, a)->past[0].clip, "attack") == 0 && world_figure(&w, a)->past[0].time == 0.5f);
    for (int i = 0; i < 3; i++) step();
    CHECK(!world_figure(&w, a) && w.figure_count == 0);
    set3(a, "turn", 35990, 0, 0);
    for (int i = 0; i < 100; i++) { set3(a, "turn", thing(a)->turn + 7, 0, 0); step(); CHECK(fabsf(thing(a)->turn) <= 360); }
}
