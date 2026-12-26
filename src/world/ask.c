// Questions about the room. Each one looks at everything once: 1,024 bodies lie close together, and that is faster than
// keeping an index right while scripts move things.
#include "world/inner.h"
#include <math.h>
#include <string.h>

typedef struct { const Ask *ask; uint32_t kind, family; } Wanted;  // family: the root of ask->except

static Wanted want(const World *w, const Ask *ask) {
    static const Ask ALL = {0};
    Wanted q = {.ask = ask ? ask : &ALL};
    if (q.ask->kind) q.kind = hash_name(q.ask->kind);
    if (q.ask->except) {
        const uint32_t i = world_index(w, q.ask->except);
        q.family = i == NO_THING ? 0 : w->bodies[i].root;
    }
    return q;
}

static bool wanted(const World *w, const Wanted *q, uint32_t i) {
    const Body *b = &w->bodies[i];
    const Ask *a = q->ask;
    switch (a->only) {
    case ASK_SOLID: if (!(b->flags & BODY_SOLID)) return false; break;
    case ASK_TALL: if (!(b->flags & BODY_SOLID) || b->flags & BODY_LOW) return false; break;
    case ASK_WALLS: if (!(b->flags & BODY_WALL)) return false; break;
    case ASK_SIGHT: if (!(b->flags & BODY_WALL) || b->flags & BODY_LOW) return false; break;
    default: break;
    }
    if (a->not_team && b->team == a->not_team) return false;
    if (q->family && b->root == q->family) return false;
    return !a->kind || (b->kind == q->kind && strcmp(w->things[i].kind, a->kind) == 0);
}

uint32_t world_all(const World *w, const Ask *ask, uint32_t *out, uint32_t cap) {
    const Wanted q = want(w, ask);
    uint32_t count = 0;
    for (uint32_t i = 0; i < w->count && count < cap; i++)
        if (wanted(w, &q, i)) out[count++] = w->ids[i];
    return count;
}

uint32_t world_nearest(const World *w, float x, float z, float within, const Ask *ask) {
    const Wanted q = want(w, ask);
    float best = within >= 0 ? within * within : -1;
    uint32_t found = 0;
    for (uint32_t i = 0; i < w->count; i++) {
        const float dx = w->bodies[i].mid[0] - x, dz = w->bodies[i].mid[1] - z, square = dx * dx + dz * dz;
        if (square > best || (square == best && found) || w->bodies[i].flags & BODY_FADES || !wanted(w, &q, i)) continue;   // the older one wins a tie
        best = square;
        found = w->ids[i];
    }
    return found;
}

static bool in_reach(const Body *b, float x, float z, float radius) {
    const float dx = b->mid[0] - x, dz = b->mid[1] - z, reach = b->reach + radius;
    return b->flags & BODY_SHAPE && dx * dx + dz * dz <= reach * reach;
}

uint32_t world_circle(const World *w, float x, float z, float radius, const Ask *ask, uint32_t *out, uint32_t cap) {
    const Wanted q = want(w, ask);
    uint32_t count = 0;
    for (uint32_t i = 0; i < w->count && count < cap; i++) {
        float nx, nz;
        const Body *b = &w->bodies[i];
        if (in_reach(b, x, z, radius) && body_gap(b, x, z, &nx, &nz) <= radius && wanted(w, &q, i)) out[count++] = w->ids[i];
    }
    return count;
}

// ---- the swing of a sword ----
typedef struct { float x, z, radius, dir_x, dir_z, cosine; float edge[2][2]; } Slice;     // edge: the far ends of its two sides, from (x, z)

static bool in_slice(const Slice *s, float x, float z) {           // from its tip
    const float square = x * x + z * z;
    return square <= s->radius * s->radius && x * s->dir_x + z * s->dir_z >= s->cosine * sqrtf(square);
}

// A straight piece against the round side of the slice.
static bool crosses_arc(const Slice *s, float ax, float az, float bx, float bz) {
    const float dx = bx - ax, dz = bz - az, a = dx * dx + dz * dz, b = ax * dx + az * dz, c = ax * ax + az * az - s->radius * s->radius;
    const float inside = b * b - a * c;
    if (!(a > 0) || inside < 0) return false;
    const float root = sqrtf(inside);
    for (int side = 0; side < 2; side++) {
        const float t = (side ? -b + root : -b - root) / a, x = ax + dx * t, z = az + dz * t;
        if (t >= 0 && t <= 1 && x * s->dir_x + z * s->dir_z >= s->cosine * s->radius) return true;
    }
    return false;
}

// Two shapes meet if a border of one crosses a border of the other, or if one lies in the other.
static bool slice_meets(const Slice *s, const Body *b) {
    float nx, nz, t;
    if (body_gap(b, s->x, s->z, &nx, &nz) <= 0) return true;                               // the tip is in the shape
    for (int side = 0; side < 2; side++)
        if (body_sweep(b, s->x, s->z, s->edge[side][0], s->edge[side][1], 0, &t, &nx, &nz)) return true;
    const float mx = b->mid[0] - s->x, mz = b->mid[1] - s->z;
    if (b->half_x == 0 && b->half_z == 0) {                                                // a circle: is its nearest point in it?
        const float away = sqrtf(mx * mx + mz * mz), less = away > 0 ? (away - b->radius) / away : 0;
        return in_slice(s, mx * less, mz * less);
    }
    float corner[4][2];
    for (int i = 0; i < 4; i++) {
        const float x = i == 1 || i == 2 ? b->half_x : -b->half_x, z = i >= 2 ? b->half_z : -b->half_z;
        corner[i][0] = mx + x * b->cosine + z * b->sine;
        corner[i][1] = mz + z * b->cosine - x * b->sine;
        if (in_slice(s, corner[i][0], corner[i][1])) return true;
    }
    for (int i = 0; i < 4; i++)
        if (crosses_arc(s, corner[i][0], corner[i][1], corner[(i + 1) & 3][0], corner[(i + 1) & 3][1])) return true;
    return false;
}

uint32_t world_arc(const World *w, float x, float z, float radius, float turn, float width, const Ask *ask, uint32_t *out, uint32_t cap) {
    if (width >= 360) return world_circle(w, x, z, radius, ask, out, cap);
    if (!(width >= 0) || !(radius >= 0)) return 0;
    Slice s = {.x = x, .z = z, .radius = radius};
    float ignored;
    world_direction(turn, &s.dir_x, &s.dir_z);
    world_direction(width * 0.5f, &ignored, &s.cosine);
    for (int side = 0; side < 2; side++) {
        world_direction(turn + (side ? 0.5f : -0.5f) * width, &s.edge[side][0], &s.edge[side][1]);
        s.edge[side][0] *= radius;
        s.edge[side][1] *= radius;
    }
    const Wanted q = want(w, ask);
    uint32_t count = 0;
    for (uint32_t i = 0; i < w->count && count < cap; i++)
        if (in_reach(&w->bodies[i], x, z, radius) && wanted(w, &q, i) && slice_meets(&s, &w->bodies[i])) out[count++] = w->ids[i];
    return count;
}

// ---- rays ----
bool world_ray(const World *w, float x, float z, float to_x, float to_z, float radius, const Ask *ask, RayHit *hit) {
    const Wanted q = want(w, ask);
    const float dx = to_x - x, dz = to_z - z, middle_x = x + dx * 0.5f, middle_z = z + dz * 0.5f, length = sqrtf(dx * dx + dz * dz);
    float first = 2;
    *hit = (RayHit){0};
    for (uint32_t i = 0; i < w->count; i++) {
        float t, nx, nz;
        const Body *b = &w->bodies[i];
        if (!in_reach(b, middle_x, middle_z, length * 0.5f + radius) || !wanted(w, &q, i)) continue;
        if (!body_sweep(b, x, z, dx, dz, radius, &t, &nx, &nz) || t >= first) continue;
        first = t;
        *hit = (RayHit){w->ids[i], x + dx * t, z + dz * t, nx, nz, length * t};
    }
    float t, nx, nz;
    const bool land = w->land.w && !q.ask->kind && !q.ask->not_team;
    if (land && land_sweep(&w->land, x, z, dx, dz, radius, q.ask->only != ASK_SIGHT && q.ask->only != ASK_TALL, &t, &nx, &nz) && t < first) {
        first = t;
        *hit = (RayHit){0, x + dx * t, z + dz * t, nx, nz, length * t};
    }
    return first <= 1;
}

bool world_sees(const World *w, float x, float z, float to_x, float to_z) {
    const Ask walls = {.only = ASK_SIGHT};
    RayHit hit;
    return !world_ray(w, x, z, to_x, to_z, 0, &walls, &hit);
}
