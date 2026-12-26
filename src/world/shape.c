// One shape for everything on the ground: a box with round corners. A circle is one whose box has no size. So a circle that
// moves against any of them is a point against the same shape with rounder corners.
#include "world/inner.h"
#include <math.h>

static void into_box(const Body *b, float x, float z, float *lx, float *lz) {
    *lx = x * b->cosine - z * b->sine;
    *lz = x * b->sine + z * b->cosine;
}

static void out_of_box(const Body *b, float lx, float lz, float *x, float *z) {
    *x = lx * b->cosine + lz * b->sine;
    *z = lz * b->cosine - lx * b->sine;
}

// The same in the frame of the box.
static float gap_inside(const Body *b, float x, float z, float *nx, float *nz) {
    float ex = x - clampf(x, -b->half_x, b->half_x), ez = z - clampf(z, -b->half_z, b->half_z), square = ex * ex + ez * ez;
    if (square > 1e-20f) {                                         // below that, the direction would be noise
        float distance = sqrtf(square);
        *nx = ex / distance;
        *nz = ez / distance;
        return distance - b->radius;
    }
    float to_x = b->half_x - absf(x), to_z = b->half_z - absf(z);  // inside the box itself: out through the nearest side
    bool side = to_x <= to_z;
    *nx = side ? (x < 0 ? -1.0f : 1.0f) : 0;
    *nz = side ? 0 : (z < 0 ? -1.0f : 1.0f);
    return -(side ? to_x : to_z) - b->radius;
}

float body_gap(const Body *b, float x, float z, float *nx, float *nz) {
    float lx, lz, mx, mz;
    into_box(b, x - b->mid[0], z - b->mid[1], &lx, &lz);
    float gap = gap_inside(b, lx, lz, &mx, &mz);
    out_of_box(b, mx, mz, nx, nz);
    return gap;
}

bool body_near(const Body *b, float x, float z, float reach) {
    float lx, lz;
    into_box(b, x - b->mid[0], z - b->mid[1], &lx, &lz);
    return absf(lx) <= b->half_x + b->radius + reach && absf(lz) <= b->half_z + b->radius + reach;
}

bool body_sweep(const Body *b, float x, float z, float dx, float dz, float radius, float *t, float *nx, float *nz) {
    float px, pz, vx, vz, mx, mz, best = 2;
    into_box(b, x - b->mid[0], z - b->mid[1], &px, &pz);
    into_box(b, dx, dz, &vx, &vz);
    const float round = b->radius + radius, square = vx * vx + vz * vz;
    if (!(square > 0)) return false;

    // Already there: only a way further in is stopped. The shape has no hollows, so any other way never meets it again.
    if (gap_inside(b, px, pz, &mx, &mz) - radius <= SKIN * 0.1f) {
        if (vx * mx + vz * mz >= -1e-5f * sqrtf(square)) return false;
        *t = 0;
        out_of_box(b, mx, mz, nx, nz);
        return true;
    }
    if (vx != 0) {                                                 // the side it flies towards
        float side = vx > 0 ? -1.0f : 1.0f, when = (side * (b->half_x + round) - px) / vx, there = pz + vz * when;
        if (when >= 0 && when < best && absf(there) <= b->half_z) best = when, mx = side, mz = 0;
    }
    if (vz != 0) {
        float side = vz > 0 ? -1.0f : 1.0f, when = (side * (b->half_z + round) - pz) / vz, there = px + vx * when;
        if (when >= 0 && when < best && absf(there) <= b->half_x) best = when, mx = 0, mz = side;
    }
    const int corners = b->half_x > 0 || b->half_z > 0 ? 4 : 1;
    for (int i = 0; i < corners; i++) {
        float cx = i & 1 ? b->half_x : -b->half_x, cz = i & 2 ? b->half_z : -b->half_z, ox = px - cx, oz = pz - cz;
        float nearest = -(ox * vx + oz * vz) / square;             // when it passes the corner; from there the numbers are small
        if (nearest <= 0) continue;
        float ax = ox + vx * nearest, az = oz + vz * nearest, inside = round * round - (ax * ax + az * az);
        if (inside <= 0) continue;
        float when = nearest - sqrtf(inside / square);
        if (when < 0) when = 0;
        if (when >= best) continue;
        float hx = ox + vx * when, hz = oz + vz * when, length = sqrtf(hx * hx + hz * hz);
        if (!(length > 0)) continue;
        best = when;
        mx = hx / length;
        mz = hz / length;
    }
    if (best > 1 || vx * mx + vz * mz >= 0) return false;
    *t = best;
    out_of_box(b, mx, mz, nx, nz);
    return true;
}

// How far two boxes are apart along the axes of `b`: the largest gap, and the direction from b to a.
static float boxes_along(const Body *a, const Body *b, float *nx, float *nz) {
    float x, z, ax, az, cx, cz;
    into_box(b, a->mid[0] - b->mid[0], a->mid[1] - b->mid[1], &x, &z);
    into_box(b, a->cosine, -a->sine, &ax, &az);                    // the axes of a, as b sees them
    into_box(b, a->sine, a->cosine, &cx, &cz);
    float gap_x = absf(x) - b->half_x - b->radius - a->radius - absf(ax) * a->half_x - absf(cx) * a->half_z;
    float gap_z = absf(z) - b->half_z - b->radius - a->radius - absf(az) * a->half_x - absf(cz) * a->half_z;
    bool side = gap_x >= gap_z;
    out_of_box(b, side ? (x < 0 ? -1.0f : 1.0f) : 0, side ? 0 : (z < 0 ? -1.0f : 1.0f), nx, nz);
    return side ? gap_x : gap_z;
}

static bool is_circle(const Body *b) { return b->half_x == 0 && b->half_z == 0; }

float pair_gap(const Body *a, const Body *b, float *nx, float *nz) {
    if (is_circle(a)) return body_gap(b, a->mid[0], a->mid[1], nx, nz) - a->radius;
    float mx, mz, gap;
    if (is_circle(b)) {
        gap = body_gap(a, b->mid[0], b->mid[1], &mx, &mz) - b->radius;
        *nx = -mx;
        *nz = -mz;
        return gap;
    }
    gap = boxes_along(a, b, nx, nz);
    float other = boxes_along(b, a, &mx, &mz);
    if (other <= gap) return gap;
    *nx = -mx;
    *nz = -mz;
    return other;
}
