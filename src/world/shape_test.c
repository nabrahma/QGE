// Gaps and sweeps against slow answers that need no thinking: many points on the border, many small steps.
#include "world/inner.h"
#include "base/test.h"
#include <math.h>

static float between(Pcg32 *r, float low, float high) { return low + (float)(pcg32_next(r) >> 8) / 16777216.0f * (high - low); }

static Body random_body(Pcg32 *r) {
    const float x = between(r, -3, 3), z = between(r, -3, 3);
    Body b = {.mid = {x, z}};
    const uint32_t kind = pcg32_below(r, 4);
    world_direction(pcg32_below(r, 3) == 0 ? (float)pcg32_below(r, 8) * 45 : between(r, -400, 400), &b.sine, &b.cosine);
    if (kind != 0) b.half_x = pcg32_below(r, 6) ? between(r, 0, 2) : 0, b.half_z = pcg32_below(r, 6) ? between(r, 0, 2) : 0;
    if (kind == 0 || kind == 3) b.radius = between(r, 0, 1);
    b.reach = b.half_x + b.half_z + b.radius;
    return b;
}

// The nearest point of the border, out of n on each side of the box and on each corner.
static double slow_gap(const Body *b, double x, double z) {
    const double dx = x - b->mid[0], dz = z - b->mid[1], lx = dx * b->cosine - dz * b->sine, lz = dx * b->sine + dz * b->cosine;
    double best = 1e9;
    enum { N = 400 };
    for (int side = 0; side < 4; side++)
        for (int i = 0; i <= N; i++) {
            const double part = 2.0 * i / N - 1, turn = (side + (double)i / N) * 1.5707963267948966;
            const double sx = side == 0 ? 1 : side == 2 ? -1 : 0, sz = side == 1 ? 1 : side == 3 ? -1 : 0;
            const double px = sx * (b->half_x + b->radius) + (sx == 0 ? part * b->half_x : 0), pz = sz * (b->half_z + b->radius) + (sz == 0 ? part * b->half_z : 0);
            best = fmin(best, hypot(px - lx, pz - lz));
            const double cx = side == 0 || side == 3 ? b->half_x : -b->half_x, cz = side < 2 ? b->half_z : -b->half_z;
            best = fmin(best, hypot(cx + cos(turn) * b->radius - lx, cz + sin(turn) * b->radius - lz));
        }
    const double ox = fmax(fabs(lx) - b->half_x, 0), oz = fmax(fabs(lz) - b->half_z, 0);
    return hypot(ox, oz) < b->radius || (ox == 0 && oz == 0) ? -best : best;
}

TEST(world_shape_gap_matches_border) {
    Pcg32 r;
    pcg32_seed(&r, 11, 1);
    double worst = 0;
    for (int i = 0; i < 4000; i++) {
        const Body b = random_body(&r);
        const float x = between(&r, -5, 5), z = between(&r, -5, 5);
        float nx, nz, gap = body_gap(&b, x, z, &nx, &nz);
        worst = fmax(worst, fabs(gap - slow_gap(&b, x, z)));
        CHECK(fabsf(nx * nx + nz * nz - 1) < 1e-5f);
        float mx, mz, there = body_gap(&b, x - nx * gap, z - nz * gap, &mx, &mz);         // the way out ends on the border
        CHECK(fabsf(there) < 1e-5f);
    }
    CHECK(worst < 0.011);                                          // the border points are at most 1 cm apart
}

TEST(world_shape_sweep_matches_small_steps) {
    Pcg32 r;
    pcg32_seed(&r, 12, 1);
    int hits = 0, close = 0;
    for (int i = 0; i < 42000; i++) {
        const Body b = random_body(&r);
        const float x = between(&r, -5, 5), z = between(&r, -5, 5), dx = between(&r, -8, 8), dz = between(&r, -8, 8), radius = pcg32_below(&r, 3) ? between(&r, 0, 1) : 0;
        float t, nx, nz, ax, az;
        if (body_gap(&b, x, z, &nx, &nz) <= radius + 0.002f) continue;                    // starts inside are tested below
        const bool hit = body_sweep(&b, x, z, dx, dz, radius, &t, &nx, &nz);
        float least = 1e9f, first = 2;
        for (int k = 0; k <= 2000; k++) {
            const float part = (float)k / 2000, gap = body_gap(&b, x + dx * part, z + dz * part, &ax, &az) - radius;
            if (gap < least) least = gap;
            if (gap <= 0) { first = part; break; }
        }
        if (first > 1 && least < 0.004f) { close++; continue; }                           // too near to tell with steps
        CHECK(hit == (first <= 1));
        if (!hit || first > 1) continue;
        hits++;
        CHECK(fabsf(t - first) <= 0.0006f || (first - t) * hypotf(dx, dz) < 0.2f);        // a grazing hit is found late by steps, never early
        CHECK(t <= first + 1e-4f);
        const float gap = body_gap(&b, x + dx * t, z + dz * t, &ax, &az) - radius;
        CHECK(fabsf(gap) < 3e-5f);
        CHECK(ax * nx + az * nz > 0.9999f || b.half_x < 0.01f || b.half_z < 0.01f);
        CHECK(nx * dx + nz * dz < 0);
    }
    printf("  %d hits, %d too near to tell\n", hits, close);
    CHECK(hits > 4000 && close < 200);
}

TEST(world_shape_sweep_from_inside) {
    const Body circle = {.radius = 1, .cosine = 1, .reach = 1}, box = {.half_x = 2, .half_z = 1, .cosine = 1, .reach = 3}, point = {.cosine = 1};
    float t = 9, nx, nz;
    CHECK(!body_sweep(&circle, 0.5f, 0, 1, 0, 0, &t, &nx, &nz));                           // on its way out
    CHECK(body_sweep(&circle, 0.5f, 0, -1, 0, 0, &t, &nx, &nz) && t == 0 && nx == 1);
    CHECK(body_sweep(&box, 0, 0.9f, 0, -5, 0.5f, &t, &nx, &nz) && t == 0 && nz == 1);
    CHECK(!body_sweep(&box, 0, 1.5f, 3, 0, 0.5f, &t, &nx, &nz));                           // along its side
    CHECK(!body_sweep(&box, 0, 5, 0, 0, 0.5f, &t, &nx, &nz));                              // no way at all
    CHECK(body_sweep(&point, -1, 0, 2, 0, 0.25f, &t, &nx, &nz) && fabsf(t - 0.375f) < 1e-6f && nx == -1);     // a box without a size
    CHECK(body_gap(&point, 0, 0, &nx, &nz) == 0 && nx == 1 && nz == 0);
}

TEST(world_shape_pairs_agree_both_ways) {
    Pcg32 r;
    pcg32_seed(&r, 13, 1);
    for (int i = 0; i < 20000; i++) {
        const Body a = random_body(&r), b = random_body(&r);
        float nx, nz, mx, mz;
        const float one = pair_gap(&a, &b, &nx, &nz), two = pair_gap(&b, &a, &mx, &mz);
        CHECK(fabsf(one - two) < 1e-5f);
        // Moving a out by the gap frees it.
        if (one >= 0) continue;
        Body moved = a;
        moved.mid[0] -= nx * (one - 1e-4f);
        moved.mid[1] -= nz * (one - 1e-4f);
        CHECK(pair_gap(&moved, &b, &mx, &mz) > -1e-5f || (a.half_x + a.half_z == 0) != (b.half_x + b.half_z == 0));
    }
}

TEST(world_directions) {
    for (int turn = -3600; turn <= 3600; turn += 90) {
        float x, z;
        world_direction((float)turn, &x, &z);
        const int quarter = (turn / 90 % 4 + 4) % 4;
        CHECK(x == (quarter == 1 ? 1 : quarter == 3 ? -1 : 0) && z == (quarter == 0 ? 1 : quarter == 2 ? -1 : 0));
    }
    double worst = 0;
    for (int i = -100000; i <= 100000; i++) {
        const float turn = (float)i * 0.00371f;
        float x, z;
        world_direction(turn, &x, &z);
        worst = fmax(worst, fmax(fabs(x - sin(turn * 0.017453292519943295)), fabs(z - cos(turn * 0.017453292519943295))));
        if (turn > -179.9f && turn < 179.9f) CHECK(fabsf(world_turn_to(x, z) - turn) < 5e-5f);
    }
    CHECK(worst < 1.3e-7);
}
