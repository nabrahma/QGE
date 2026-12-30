// The way around walls: the fields against a plain relaxation, crowds that really arrive, doors, and a memory that never
// changes an answer.
#include "world/inner.h"
#include "base/test.h"
#include <math.h>

static World w, copy;
static WorldWork work, other;
static char why[WORLD_WHY];

static void set(uint32_t id, const char *name, const char *text) { CHECK(world_set_text(&w, id, name, text, why)); }
static void set3(uint32_t id, const char *name, float x, float y, float z) {
    const int32_t n = prop_find(&THING_TABLE, name, (uint32_t)strlen(name));
    const PropValue v = world_value(&THING_TABLE.props[n], x, y, z);
    CHECK(world_set(&w, id, (uint32_t)n, &v, why));
}
static float between(Pcg32 *r, float low, float high) { return low + (float)(pcg32_next(r) >> 8) / 16777216.0f * (high - low); }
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
static uint32_t add_walker(float x, float z, float radius) {
    const uint32_t id = world_add(&w);
    set3(id, "at", x, 0, z);
    set3(id, "radius", radius, 0, 0);
    set(id, "solid", "yes");
    return id;
}

// A maze of rooms, 3 metres each, with a door in the walls of a random tree. Every room can be reached.
enum { ROOMS = 8 };
static void add_maze(Pcg32 *r, float door) {
    bool open_right[ROOMS][ROOMS] = {{false}}, open_down[ROOMS][ROOMS] = {{false}}, seen[ROOMS][ROOMS] = {{false}};
    int stack[ROOMS * ROOMS], depth = 0;
    stack[depth++] = 0;
    seen[0][0] = true;
    while (depth) {
        const int x = stack[depth - 1] % ROOMS, z = stack[depth - 1] / ROOMS;
        int ways[4], count = 0;
        if (x + 1 < ROOMS && !seen[z][x + 1]) ways[count++] = 0;
        if (x > 0 && !seen[z][x - 1]) ways[count++] = 1;
        if (z + 1 < ROOMS && !seen[z + 1][x]) ways[count++] = 2;
        if (z > 0 && !seen[z - 1][x]) ways[count++] = 3;
        if (!count) { depth--; continue; }
        const int way = ways[pcg32_below(r, (uint32_t)count)], nx = x + (way == 0) - (way == 1), nz = z + (way == 2) - (way == 3);
        if (way < 2) open_right[z][way == 0 ? x : nx] = true;
        else open_down[way == 2 ? z : nz][x] = true;
        seen[nz][nx] = true;
        stack[depth++] = nz * ROOMS + nx;
    }
    const float size = 3, half = ROOMS * size / 2;
    for (int side = 0; side < 4; side++) add_wall(side == 0 ? half : side == 1 ? -half : 0, side == 2 ? half : side == 3 ? -half : 0, 2 * half + 0.2f, 0.2f, side < 2 ? 90 : 0);
    for (int z = 0; z < ROOMS; z++)
        for (int x = 0; x < ROOMS; x++)
            for (int down = 0; down < 2; down++) {
                if (down ? z + 1 == ROOMS : x + 1 == ROOMS) continue;
                const float mx = ((float)x + (down ? 0.5f : 1)) * size - half, mz = ((float)z + (down ? 1 : 0.5f)) * size - half;
                if (!(down ? open_down[z][x] : open_right[z][x])) {
                    add_wall(mx, mz, size, 0.2f, down ? 0 : 90);
                    continue;
                }
                const float at = between(r, door / 2 + 0.1f, size - door / 2 - 0.1f), before = at - door / 2, after = size - at - door / 2;   // anywhere, not on the grid
                add_wall(down ? mx - size / 2 + before / 2 : mx, down ? mz : mz - size / 2 + before / 2, before, 0.2f, down ? 0 : 90);
                add_wall(down ? mx + size / 2 - after / 2 : mx, down ? mz : mz + size / 2 - after / 2, after, 0.2f, down ? 0 : 90);
            }
}

TEST(world_way_field_matches_relaxation) {
    Pcg32 r;
    pcg32_seed(&r, 41, 1);
    static uint32_t slow[WAY_CELLS];
    memset(&work, 0, sizeof work);
    for (int round = 0; round < 6; round++) {
        world_init(&w);
        for (int i = 0; i < 40; i++) {
            const float x = between(&r, -15, 15), z = between(&r, -15, 15), width = between(&r, 0.2f, 8), depth = between(&r, 0.2f, 1), turn = between(&r, 0, 360);
            add_wall(x, z, width, depth, turn);
        }
        for (int side = 0; side < 4; side++) add_wall(side == 0 ? 16 : side == 1 ? -16 : 0, side == 2 ? 16 : side == 3 ? -16 : 0, 33, 1, side < 2 ? 90 : 0);
        const uint32_t hero = add_walker(0, 0, 0.1f), imp = add_walker(0, 0, 0.35f);
        for (int k = 0; k < 200 && work.fields_made == (uint32_t)round; k++) {
            const float to_x = between(&r, -15, 15), to_z = between(&r, -15, 15), x = between(&r, -15, 15), z = between(&r, -15, 15);
            set3(hero, "at", to_x, 0, to_z);
            set3(imp, "at", x, 0, z);
            world_begin(&w);
            world_way(&w, &work, imp, hero);
        }
        CHECK_EQ(work.fields_made, round + 1);
        const WayField *f = NULL;
        for (int i = 0; i < MAX_WAYS; i++) if (work.fields[i].on) f = &work.fields[i];
        CHECK(f && f->size == 7);
        if (!f) return;
        // Where one can stand, straight from the walls: a grid of points 10 cm apart over everything, and no short cuts. In
        // each cell only the largest patch counts, the first one if two are as large.
        static uint8_t patch[WAY_SIDE * 5][WAY_SIDE * 5];
        memset(patch, 0, sizeof patch);
        const int from_cell = WAY_SIDE / 2 - 34, to_cell = WAY_SIDE / 2 + 34;
        for (int z = from_cell * 5; z < to_cell * 5; z++)
            for (int x = from_cell * 5; x < to_cell * 5; x++) {
                const float px = ((float)(x / 5) - WAY_SIDE / 2 + 0.5f) * 0.5f + (float)(x % 5 - 2) * 0.1f, pz = ((float)(z / 5) - WAY_SIDE / 2 + 0.5f) * 0.5f + (float)(z % 5 - 2) * 0.1f;
                float least = 1e9f, nx, nz;
                for (uint32_t k = 0; k < w.wall_count && least >= 0.35f + SKIN; k++) least = fminf(least, body_gap(&w.bodies[w.walls[k]], px, pz, &nx, &nz));
                patch[z][x] = least >= 0.35f + SKIN;
            }
        for (int c = 0; c < 68 * 68; c++) {
            const int cx = (from_cell + c % 68) * 5, cz = (from_cell + c / 68) * 5;
            int largest = 0, which = 1, name = 1;
            for (int p = 0; p < 25; p++) {
                if (patch[cz + p / 5][cx + p % 5] != 1) continue;
                patch[cz + p / 5][cx + p % 5] = (uint8_t)++name;
                int size = 1;
                for (bool grew = true; grew;) {
                    grew = false;
                    for (int q = 0; q < 25; q++) {
                        const int qx = q % 5, qz = q / 5;
                        if (patch[cz + qz][cx + qx] != 1) continue;
                        if ((qx > 0 && patch[cz + qz][cx + qx - 1] == name) || (qx < 4 && patch[cz + qz][cx + qx + 1] == name) ||
                            (qz > 0 && patch[cz + qz - 1][cx + qx] == name) || (qz < 4 && patch[cz + qz + 1][cx + qx] == name)) patch[cz + qz][cx + qx] = (uint8_t)name, size++, grew = true;
                    }
                }
                if (size > largest) largest = size, which = name;
            }
            for (int p = 0; p < 25; p++) patch[cz + p / 5][cx + p % 5] = largest && patch[cz + p / 5][cx + p % 5] == which;
        }
#define LINK_RIGHT(cx, cz) (patch[(cz) * 5][(cx) * 5 + 4] & patch[(cz) * 5][(cx) * 5 + 5]) | (patch[(cz) * 5 + 1][(cx) * 5 + 4] & patch[(cz) * 5 + 1][(cx) * 5 + 5]) | \
                           (patch[(cz) * 5 + 2][(cx) * 5 + 4] & patch[(cz) * 5 + 2][(cx) * 5 + 5]) | (patch[(cz) * 5 + 3][(cx) * 5 + 4] & patch[(cz) * 5 + 3][(cx) * 5 + 5]) | \
                           (patch[(cz) * 5 + 4][(cx) * 5 + 4] & patch[(cz) * 5 + 4][(cx) * 5 + 5])
        static bool right[WAY_CELLS], down[WAY_CELLS];
        memset(right, 0, sizeof right);
        memset(down, 0, sizeof down);
        for (int cz = from_cell; cz < to_cell - 1; cz++)
            for (int cx = from_cell; cx < to_cell - 1; cx++) {
                right[cz * WAY_SIDE + cx] = LINK_RIGHT(cx, cz);
                for (int p = 0; p < 5; p++) down[cz * WAY_SIDE + cx] |= patch[cz * 5 + 4][cx * 5 + p] && patch[cz * 5 + 5][cx * 5 + p];
            }
        for (int i = 0; i < WAY_CELLS; i++) slow[i] = f->distance[i] == 0 ? 0 : 1u << 30;
        for (bool changed = true; changed;) {
            changed = false;
            for (int cz = from_cell + 1; cz < to_cell - 1; cz++)
                for (int cx = from_cell + 1; cx < to_cell - 1; cx++) {
                    const int c = cz * WAY_SIDE + cx, d = c + 1 + WAY_SIDE, e = c - 1 + WAY_SIDE;
                    const struct { int to; uint32_t cost; bool free; } ways[4] = {
                        {c + 1, 5, right[c]}, {c + WAY_SIDE, 5, down[c]},
                        {d, 7, right[c] && down[c + 1] && down[c] && right[c + WAY_SIDE]}, {e, 7, right[c - 1] && down[c - 1] && down[c] && right[e]}};
                    for (int n = 0; n < 4; n++) {
                        if (!ways[n].free) continue;
                        if (slow[c] + ways[n].cost < slow[ways[n].to]) slow[ways[n].to] = slow[c] + ways[n].cost, changed = true;
                        if (slow[ways[n].to] + ways[n].cost < slow[c]) slow[c] = slow[ways[n].to] + ways[n].cost, changed = true;
                    }
                }
        }
        int reached = 0;
        for (int c = 0; c < WAY_CELLS; c++) {
            const float x = ((float)(c % WAY_SIDE) - WAY_SIDE / 2 + 0.5f) * 0.5f, z = ((float)(c / WAY_SIDE) - WAY_SIDE / 2 + 0.5f) * 0.5f;
            if (fabsf(x) > 15 || fabsf(z) > 15) continue;
            CHECK_EQ(f->distance[c] == UINT16_MAX ? 1u << 30 : f->distance[c], slow[c]);
            reached += slow[c] < 1u << 30;
        }
        CHECK(reached > 500);
    }
}

// Everybody starts in another room of a maze and must stand next to the goal in the end.
TEST(world_way_crowd_arrives) {
    Pcg32 r;
    pcg32_seed(&r, 42, 1);
    for (int round = 0; round < 6; round++) {
        world_init(&w);
        const float radius = round % 2 ? 0.4f : 0.25f, half = ROOMS * 1.5f;
        add_maze(&r, 2 * radius + 0.12f);                          // just wide enough, at any place
        const uint32_t hero = add_walker(-half + 1.5f, -half + 1.5f, 0.4f);
        uint32_t ids[12];
        for (int i = 0; i < 12; i++) {
            const float x = -half + 1.5f + 3 * (float)pcg32_below(&r, ROOMS), z = -half + 1.5f + 3 * (float)pcg32_below(&r, ROOMS);
            ids[i] = add_walker(x, z, radius);
            set(ids[i], "ghost", "yes");                           // in a line through doors this narrow, they would only push each other
        }
        int arrived = 0;
        for (int tick = 0; tick < 60 * 60 && arrived < 12; tick++) {
            arrived = 0;
            if (!world_begin(&w)) continue;
            for (int i = 0; i < 12; i++) {
                const Way way = world_way(&w, &work, ids[i], hero);
                CHECK(way.found && (fabsf(hypotf(way.dx, way.dz) - 1) < 1e-4f || way.distance == 0));
                if (way.distance < 1.2f) arrived++;
                else world_move(&w, ids[i], way.dx * 0.08f, way.dz * 0.08f);
            }
            world_tick(&w, &work);
        }
        CHECK_EQ(arrived, 12);
    }
}

TEST(world_way_doors_and_sizes) {
    world_init(&w);
    add_wall(0, 4, 20, 0.4f, 0);
    add_wall(0, -4, 20, 0.4f, 0);
    add_wall(-6, 0, 0.4f, 8, 0);
    add_wall(6, 0, 0.4f, 8, 0);
    add_wall(0, 2.68f, 0.4f, 3, 0);                                // two halves of a wall with a gap from 0.33 to 1.18
    add_wall(0, -1.87f, 0.4f, 4.4f, 0);
    const uint32_t hero = add_walker(4, 0, 0.3f), imp = add_walker(-4, 0, 0.35f), boss = add_walker(-4, -2, 0.45f), bird = add_walker(-4, 2, 0.45f);
    const uint32_t door = add_wall(0, 0.73f, 0.4f, 1, 0);
    set(bird, "flies", "yes");
    world_begin(&w);
    CHECK(!world_way(&w, &work, imp, hero).found && world_way(&w, &work, imp, hero).dx == 0);
    set(door, "low", "yes");                                       // a table in the door: only the bird passes, but it is too large
    CHECK(!world_way(&w, &work, imp, hero).found && !world_way(&w, &work, bird, hero).found);
    set3(bird, "radius", 0.35f, 0, 0);
    CHECK(world_way(&w, &work, bird, hero).found && !world_way(&w, &work, imp, hero).found);
    set(door, "solid", "no");
    CHECK(world_way(&w, &work, imp, hero).found && !world_way(&w, &work, boss, hero).found);
    const Way way = world_way(&w, &work, imp, hero);
    CHECK(way.distance > 8 && way.distance < 9.2f && way.dx > 0.9f && way.dz > 0);
    set3(imp, "at", 1, 0, 0);
    CHECK(world_way(&w, &work, imp, hero).dx == 1 && world_way(&w, &work, imp, hero).distance == 3);   // in sight: straight on
    set3(imp, "at", 4, 0, 0);
    CHECK(world_way(&w, &work, imp, hero).found && world_way(&w, &work, imp, hero).dx == 0);
    CHECK(!world_way(&w, &work, imp, 99).found && !world_way(&w, &work, 99, imp).found);
    set3(hero, "at", 500, 0, 0);
    CHECK(!world_way(&w, &work, imp, hero).found);

    // More than eight goals behind walls: refused and counted, until one was not asked for in a quarter of a second.
    world_init(&w);
    add_wall(0, 0, 0.4f, 24, 0);
    const uint32_t me = add_walker(-2, 0, 0.4f);
    uint32_t goals[9];
    for (int i = 0; i < 9; i++) goals[i] = add_walker(2, (float)i * 2 - 8, 0.4f);
    world_begin(&w);
    for (int i = 0; i < 9; i++) CHECK(world_way(&w, &work, me, goals[i]).found == (i < 8));
    CHECK(world_way(&w, &work, me, goals[3]).found && w.refused == 1);
    for (int tick = 0; tick < 17; tick++) {
        CHECK(world_begin(&w) && !world_way(&w, &work, me, goals[8]).found);
        for (int i = 1; i < 8; i++) CHECK(world_way(&w, &work, me, goals[i]).found);
        world_tick(&w, &work);
        if (tick == 15) break;
    }
    CHECK(world_way(&w, &work, me, goals[8]).found && !world_way(&w, &work, me, goals[0]).found);
}

// Everybody follows where the goal was a few ticks ago, one size after the other: a crowd of many sizes never makes more than one
// field in a tick, except for the first ones.
TEST(world_way_one_field_per_tick) {
    world_init(&w);
    memset(&work, 0, sizeof work);
    add_wall(0, 0, 0.4f, 24, 0);
    const uint32_t hero = add_walker(3, -10, 0.3f);
    uint32_t ids[6], most = 0;
    for (int i = 0; i < 6; i++) ids[i] = add_walker(-3, (float)i * 2 - 6, 0.2f + 0.05f * (float)i);
    for (int tick = 0; tick < 200; tick++) {
        const uint32_t before = work.fields_made;
        world_begin(&w);
        world_move(&w, hero, 0, 0.1f);
        for (int i = 0; i < 6; i++) CHECK(world_way(&w, &work, ids[i], hero).found);
        world_tick(&w, &work);
        if (tick && work.fields_made - before > most) most = work.fields_made - before;
        for (int i = 0; i < 6; i++) {                              // eight ticks of the hero are 0.8 metres
            const float z = ((float)(w.ways[i].cell / WAY_SIDE) - WAY_SIDE / 2 + 0.5f) * 0.5f;
            CHECK(fabsf(z - w.things[1].at[2]) <= 0.8f + 0.25f + 0.1f);
        }
    }
    CHECK_EQ(most, 1);
}

// What was remembered must never show: a fresh memory gives the same bits, whatever happened to the walls.
TEST(world_way_memory_changes_nothing) {
    Pcg32 r;
    pcg32_seed(&r, 43, 1);
    world_init(&w);
    memset(&work, 0, sizeof work);
    add_maze(&r, 1);
    uint32_t walls[6], ids[14];
    for (int i = 0; i < 6; i++) {
        const float x = between(&r, -12, 12), z = between(&r, -12, 12), width = between(&r, 0.5f, 4), depth = between(&r, 0.5f, 2), turn = between(&r, 0, 90);
        walls[i] = add_wall(x, z, width, depth, turn);
    }
    for (int i = 0; i < 14; i++) {
        const float x = between(&r, -11, 11), z = between(&r, -11, 11);
        ids[i] = add_walker(x, z, i % 3 ? 0.4f : 0.2f);
        set(ids[i], "flies", i % 4 ? "no" : "yes");
    }
    uint64_t digest = HASH_START;
    int found = 0;
    for (int step = 0; step < 150; step++) {
        world_begin(&w);
        const uint32_t wall = walls[pcg32_below(&r, 6)];
        const float x = between(&r, -12, 12), z = between(&r, -12, 12);
        switch (pcg32_below(&r, 6)) {
        case 0: set(wall, "solid", world_thing(&w, wall)->solid ? "no" : "yes"); break;
        case 1: set3(wall, "at", x, 0, z); break;
        case 2: set(wall, "low", world_thing(&w, wall)->low ? "no" : "yes"); break;
        case 3: copy = w; break;                                   // the same memory serves another world in between
        case 4: if (copy.count) { world_begin(&copy); world_way(&copy, &work, copy.ids[copy.count - 1], copy.ids[copy.count - 2]); } break;
        default: break;
        }
        for (int i = 0; i < 14; i++) {
            const float dx = between(&r, -0.4f, 0.4f), dz = between(&r, -0.4f, 0.4f);
            world_move(&w, ids[i], dx, dz);
        }
        if (step % 10 == 0) memset(&other, 0, sizeof other);
        for (int i = 0; i < 14; i++) {
            const uint32_t to = ids[pcg32_below(&r, 3)];
            World *const both[2] = {&w, &w};
            const Way a = world_way(both[0], &work, ids[i], to);
            if (step % 10 == 0 || i % 5 == 0) {
                if (i % 5 == 0) memset(&other, 0, sizeof other);
                const Way b = world_way(both[1], &other, ids[i], to);
                CHECK(a.found == b.found && a.dx == b.dx && a.dz == b.dz && a.distance == b.distance);
            }
            found += a.found;
            const float bits[3] = {a.dx, a.dz, a.distance};
            digest = hash_bytes(digest, bits, sizeof bits);
        }
        world_tick(&w, &work);
    }
    CHECK(found > 1000);
    test_digest("world_ways", digest);
}
