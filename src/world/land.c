// The land of a side room: cells of one metre that are solid, slopes, or platforms. Here they are changed, and here they are shapes on
// the plane, for rays, sight and ways. How somebody walks on them is in side.c.
#include "world/inner.h"
#include <math.h>
#include <string.h>

#define SLOPE_THICK 0.3f                  // metres: below a slope there is more land, so this much of it is enough to stop a ray

static int32_t floor_of(float v) {
    const int32_t n = (int32_t)v;
    return (float)n > v ? n - 1 : n;
}

static uint8_t cell_at(const Land *l, int32_t x, int32_t y) {
    x -= l->x, y -= l->y;
    return x < 0 || y < 0 || x >= (int32_t)l->w || y >= (int32_t)l->h ? LAND_NONE : l->cells[(uint32_t)y * l->w + (uint32_t)x];
}

uint64_t land_hash(const Land *l) {
    if (!l->w) return 0;
    const int32_t frame[4] = {l->x, l->y, (int32_t)l->w, (int32_t)l->h};
    return hash_bytes(hash_bytes(HASH_START, frame, sizeof frame), l->cells, (size_t)l->w * l->h) | 1;
}

static void changed(World *w) {
    const uint64_t now = land_hash(&w->land);
    w->walls_hash += now - w->land_hash;
    w->land_hash = now;
}

void land_sides(uint8_t kind, float *left, float *right) {
    static const float SIDES[LAND_KINDS][2] = {{0, 0}, {1, 1}, {1, 1}, {0, 1}, {1, 0}, {0, 0.5f}, {0.5f, 1}, {1, 0.5f}, {0.5f, 0}};
    *left = SIDES[kind][0];
    *right = SIDES[kind][1];
}

// ---- changing ----
bool world_land_frame(World *w, int32_t x, int32_t y, uint32_t wide, uint32_t high) {
    const int32_t far = (int32_t)WORLD_FAR;
    if (wide == 0 || high == 0) x = y = 0, wide = high = 0;
    if (wide > LAND_SIDE || high > LAND_SIDE || wide * high > LAND_CELLS || x < -far || y < -far || x > far - (int32_t)wide || y > far - (int32_t)high) return false;
    Land old = w->land;
    w->land = (Land){.x = x, .y = y, .w = wide, .h = high};
    for (uint32_t r = 0; r < high; r++)
        for (uint32_t c = 0; c < wide; c++) w->land.cells[r * wide + c] = cell_at(&old, x + (int32_t)c, y + (int32_t)r);
    changed(w);
    return true;
}

bool world_land_put(World *w, int32_t x, int32_t y, uint32_t wide, uint32_t high, uint8_t kind) {
    Land *l = &w->land;
    if (kind >= LAND_KINDS || wide > 2 * LAND_SIDE || high > 2 * LAND_SIDE || x < -100000 || y < -100000 || x > 100000 || y > 100000) return false;
    const int32_t from_x = x > l->x ? x - l->x : 0, from_y = y > l->y ? y - l->y : 0;
    const int32_t to_x = x + (int32_t)wide - l->x, to_y = y + (int32_t)high - l->y;
    bool any = false;
    for (int32_t r = from_y; r < to_y && r < (int32_t)l->h; r++)
        for (int32_t c = from_x; c < to_x && c < (int32_t)l->w; c++) l->cells[(uint32_t)r * l->w + (uint32_t)c] = kind, any = true;
    if (any) changed(w);
    return any;
}

uint8_t world_land(const World *w, float x, float y) {
    if (!(absf(x) <= 2 * WORLD_FAR && absf(y) <= 2 * WORLD_FAR)) return LAND_NONE;
    return cell_at(&w->land, floor_of(x), floor_of(y));
}

// ---- as shapes ----
// The cell in column x and row y, as a box on the plane (x, -y): whole, or for a slope the piece right under its surface.
static Body body_of(uint8_t kind, int32_t x, int32_t y) {
    float left, right;
    land_sides(kind, &left, &right);
    if (left == right) return (Body){.mid = {(float)x + 0.5f, -((float)y + 0.5f)}, .cosine = 1, .half_x = 0.5f, .half_z = 0.5f};
    const float rise = right - left, length = sqrtf(1 + rise * rise), along = 1 / length, up = rise / length;
    // The middle of the surface, and from there half the thickness down into the land. On the plane "up" is the other way.
    const float mx = (float)x + 0.5f + up * SLOPE_THICK * 0.5f, my = (float)y + (left + right) * 0.5f - along * SLOPE_THICK * 0.5f;
    return (Body){.mid = {mx, -my}, .sine = up, .cosine = along, .half_x = length * 0.5f, .half_z = SLOPE_THICK * 0.5f};
}

static bool counts(uint8_t kind, bool low) { return kind != LAND_NONE && (low || kind != LAND_LOW); }

// A platform is only its upper edge.
static Body shape_of(uint8_t kind, int32_t x, int32_t y) {
    Body b = body_of(kind, x, y);
    if (kind == LAND_LOW) b.mid[1] = -((float)y + 0.95f), b.half_z = 0.05f;
    return b;
}

float land_gap(const Land *l, float x, float z, float most) {
    const float y = -z;
    if (!(absf(x) < 4 * WORLD_FAR && absf(y) < 4 * WORLD_FAR)) return most;
    for (int32_t r = floor_of(y - most); r <= floor_of(y + most); r++)
        for (int32_t c = floor_of(x - most); c <= floor_of(x + most); c++) {
            const uint8_t kind = cell_at(l, c, r);
            if (!counts(kind, false)) continue;
            float nx, nz;
            const Body b = shape_of(kind, c, r);
            const float gap = body_gap(&b, x, z, &nx, &nz);
            most = gap < most ? gap : most;
        }
    return most;
}

// Column by column along the way, or row by row when it is steep, so that a long ray asks few cells.
bool land_sweep(const Land *l, float x, float z, float dx, float dz, float radius, bool low, float *t, float *nx, float *nz) {
    const float y = -z, dy = -dz;
    if (!l->w || !(absf(x) + absf(dx) < 8 * WORLD_FAR && absf(y) + absf(dy) < 8 * WORLD_FAR && radius < LAND_SIDE)) return false;
    const bool flat = absf(dx) >= absf(dy);                        // a: the direction in which it goes further, b: the other one
    const float a = flat ? x : y, da = flat ? dx : dy, b = flat ? y : x, db = flat ? dy : dx;
    const int32_t first_a = flat ? l->x : l->y, last_a = first_a + (int32_t)(flat ? l->w : l->h) - 1, way = da >= 0 ? 1 : -1;
    int32_t from = floor_of(da >= 0 ? a - radius : a + radius), to = floor_of(da >= 0 ? a + da + radius : a + da - radius);
    if (way > 0) from = from < first_a ? first_a : from, to = to > last_a ? last_a : to;
    else from = from > last_a ? last_a : from, to = to < first_a ? first_a : to;
    float best = 2;
    for (int32_t n = from; way > 0 ? n <= to : n >= to; n += way) {
        // Where it is while it passes this column, and a column to each side because it is round.
        const float t0 = da != 0 ? clampf(((float)n - radius - a) / da, 0, 1) : 0, t1 = da != 0 ? clampf(((float)n + 1 + radius - a) / da, 0, 1) : 1;
        const float b0 = b + db * t0, b1 = b + db * t1, low_b = (b0 < b1 ? b0 : b1) - radius, high_b = (b0 > b1 ? b0 : b1) + radius;
        for (int32_t m = floor_of(low_b); m <= floor_of(high_b); m++) {
            const int32_t c = flat ? n : m, r = flat ? m : n;
            const uint8_t kind = cell_at(l, c, r);
            float when, mx, mz;
            if (!counts(kind, low)) continue;
            const Body body = shape_of(kind, c, r);
            if (body_sweep(&body, x, z, dx, dz, radius, &when, &mx, &mz) && when < best) best = when, *t = when, *nx = mx, *nz = mz;
        }
        if (best <= 1 && da != 0 && best < clampf(((float)(n + (way > 0)) - (float)way * (radius + 1) - a) / da, 0, 1)) break;     // nothing further on can come before that
    }
    return best <= 1;
}
