// One tick: speeds, sliding along walls, pushing apart, touches, clocks. Everything is visited by rising id (PRD R10).
#include "world/inner.h"
#include <math.h>
#include <string.h>

#define STEP_LENGTH 0.1f                  // longer ways are walked in parts, so that a pillar is walked around and not past;
#define STEP_OF_RADIUS 0.08f              // small things take smaller parts, because they turn sharper around a corner
#define PUSH_MOST 0.1f                    // metres per tick that others can push a thing: a crowd gives way, it does not burst
#define NEAR_SOLID 0.01f                  // two solid things touch when they are this close, and let go at twice that
enum { MOST_PARTS = 32, MOST_PLANES = 8, PUSH_ROUNDS = 4, OUT_ROUNDS = 8 };

// ---- walls ----
typedef struct { uint32_t count; uint16_t index[MAX_THINGS]; } Walls;

// All walls that the thing can meet on a way of this length.
static void walls_near(const World *w, uint32_t i, float x, float z, float length, Walls *near) {
    const Body *me = &w->bodies[i];
    const float mine = me->reach + length + 2 * SKIN;
    near->count = 0;
    for (uint32_t k = 0; k < w->wall_count; k++) {
        const float dx = w->wall_spots[k].x - x, dz = w->wall_spots[k].z - z, reach = w->wall_spots[k].reach + mine;
        if (dx * dx + dz * dz > reach * reach) continue;
        const Body *b = &w->bodies[w->walls[k]];
        if (b->root == me->root || !body_near(b, x, z, mine)) continue;
        if ((b->flags & BODY_LOW) && (me->flags & BODY_FLIES)) continue;
        near->index[near->count++] = w->walls[k];
    }
}

// Things move as circles, a box as the largest circle inside it.
static float moving_radius(const Body *b) {
    return b->flags & BODY_SHAPE ? b->radius + (b->half_x < b->half_z ? b->half_x : b->half_z) : 0;
}

static bool gives_way(const Body *b) { return (b->flags & (BODY_SOLID | BODY_STILL)) == BODY_SOLID; }

// Out of the wall it is deepest in, until it is in none. A door that closes on somebody, a dash that ends in a pit.
// True when it stands in no wall in the end, and in no wall of the whole room: whoever is pushed may come to walls that were
// too far away before, so they are looked up again.
static bool push_out(const World *w, uint32_t i, Walls *near, float radius, float *x, float *z) {
    for (int round = 0; round <= OUT_ROUNDS; round++) {
        float worst = radius + SKIN * 0.5f, out_x = 0, out_z = 0;
        for (uint32_t k = 0; k < near->count; k++) {
            float nx, nz, gap = body_gap(&w->bodies[near->index[k]], *x, *z, &nx, &nz);
            if (gap < worst) worst = gap, out_x = nx, out_z = nz;
        }
        if (out_x == 0 && out_z == 0) return true;
        if (round == OUT_ROUNDS) break;
        *x += out_x * (radius + SKIN - worst);
        *z += out_z * (radius + SKIN - worst);
        walls_near(w, i, *x, *z, 0, near);
    }
    return false;
}

// The directions out of all walls that a circle touches here.
static int planes_at(const World *w, const Walls *near, float radius, float x, float z, float planes[MOST_PLANES][2]) {
    int count = 0;
    for (uint32_t k = 0; k < near->count && count < MOST_PLANES; k++)
        if (body_gap(&w->bodies[near->index[k]], x, z, &planes[count][0], &planes[count][1]) - radius <= SKIN * 1.1f) count++;
    return count;
}

// What is left of this way for somebody who touches all of these walls at once: the way itself, or the way along one of them
// that leads into no other. Looking at one wall after the other would send it back out of a sharp corner.
static bool along(float planes[MOST_PLANES][2], int count, float *x, float *z) {
    const float into = -1e-5f * sqrtf(*x * *x + *z * *z);
    for (int k = -1; k < count; k++) {
        float vx = *x, vz = *z;
        for (int twice = 0; twice < 2 && k >= 0; twice++) {        // the second time for the rounding of the first
            const float part = vx * planes[k][0] + vz * planes[k][1];
            vx -= planes[k][0] * part;
            vz -= planes[k][1] * part;
        }
        bool free = k < 0 || *x * planes[k][0] + *z * planes[k][1] < 0;
        for (int j = 0; j < count && free; j++) free = vx * planes[j][0] + vz * planes[j][1] >= into;
        if (!free) continue;
        *x = vx;
        *z = vz;
        return true;
    }
    *x = *z = 0;
    return false;
}

// Goes by (dx, dz) and slides along these walls. `velocity` loses what points into the walls it met, or comes back from them.
// Returns the first wall it met, or NO_THING; *when: after which part of the way, 0 to 1. `walks`: exactly, in small parts.
static uint32_t walk(const World *w, const Walls *near, float radius, float *x, float *z, float dx, float dz, bool walks, float bounce, float velocity[3], float *when) {
    const float length = sqrtf(dx * dx + dz * dz), stride = clampf(radius * STEP_OF_RADIUS, STEP_LENGTH * 0.2f, STEP_LENGTH);
    uint32_t met = NO_THING;
    int parts = 1;
    if (walks && bounce == 0) parts = length < stride * (MOST_PARTS - 1) ? (int)(length / stride) + 1 : MOST_PARTS;
    for (int part = 0; part < parts && length > 0; part++) {
        const float part_x = dx / (float)parts, part_z = dz / (float)parts, from_x = *x, from_z = *z;
        float go_x = part_x, go_z = part_z, left = 1, planes[MOST_PLANES][2];
        int count = 0;
        for (int turn = 0; turn < 8; turn++) {
            float first = 2, nx = 0, nz = 0;
            uint32_t wall = 0;
            for (uint32_t k = 0; k < near->count; k++) {
                float t, mx, mz;
                if (body_sweep(&w->bodies[near->index[k]], *x, *z, go_x, go_z, radius + SKIN, &t, &mx, &mz) && t < first)
                    first = t, nx = mx, nz = mz, wall = near->index[k];
            }
            if (first > 1) {
                *x += go_x;
                *z += go_z;
                break;
            }
            if (met == NO_THING) met = wall, *when = ((float)part + 1 - left * (1 - first)) / (float)parts;
            *x += go_x * first;
            *z += go_z * first;
            left *= 1 - first;
            if (first > 0) count = bounce == 0 ? planes_at(w, near, radius, *x, *z, planes) : 0;
            if (count == MOST_PLANES) break;
            planes[count][0] = nx;
            planes[count++][1] = nz;
            if (bounce == 0) {
                if (velocity) along(planes, count, &velocity[0], &velocity[2]);
                go_x = part_x * left;
                go_z = part_z * left;
                if (!along(planes, count, &go_x, &go_z)) break;
                continue;
            }
            const float into = (go_x * nx + go_z * nz) * (1 + bounce);
            go_x = (go_x - nx * into) * (1 - first);
            go_z = (go_z - nz * into) * (1 - first);
            const float speed = velocity ? velocity[0] * nx + velocity[2] * nz : 0;
            if (speed < 0) velocity[0] -= nx * speed * (1 + bounce), velocity[2] -= nz * speed * (1 + bounce);
            bool corner = false;
            for (int k = 0; k < count - 1; k++) corner |= go_x * planes[k][0] + go_z * planes[k][1] < 0;
            if (corner) break;                                     // between two walls there is no way on
        }
        if (*x == from_x && *z == from_z) break;                   // stuck: the other parts would find the same
    }
    return met;
}

// The same with all walls of the room but `but`, and out of any it stands in afterwards. *clear: it stands in none now.
static uint32_t slide(const World *w, uint32_t i, uint32_t but, float *x, float *z, float dx, float dz, bool walks, float bounce, float velocity[3], float *when, bool *clear) {
    const float radius = moving_radius(&w->bodies[i]);
    Walls near;
    walls_near(w, i, *x, *z, sqrtf(dx * dx + dz * dz), &near);
    Walls *met_by = &near, others;
    if (but != NO_THING) {
        others.count = 0;
        for (uint32_t k = 0; k < near.count; k++)
            if (near.index[k] != but) others.index[others.count++] = near.index[k];
        met_by = &others;
    }
    bool blocked = false;
    for (uint32_t k = 0; k < met_by->count && !blocked; k++) {
        float t, nx, nz;
        blocked = body_sweep(&w->bodies[met_by->index[k]], *x, *z, dx, dz, radius + SKIN, &t, &nx, &nz);
    }
    uint32_t met = NO_THING;
    if (blocked) met = walk(w, met_by, radius, x, z, dx, dz, walks, bounce, velocity, when);
    else *x += dx, *z += dz;
    *clear = push_out(w, i, &near, radius, x, z);
    return met;
}

// `clear` is for this place only, not for the edge of the world.
static void put_at(World *w, uint32_t i, float x, float z, bool clear) {
    Thing *t = &w->things[i];
    t->at[0] = clampf(x, -WORLD_FAR, WORLD_FAR);
    t->at[2] = clampf(z, -WORLD_FAR, WORLD_FAR);
    body_moved(w, i);
    w->bodies[i].clear_of = clear && t->at[0] == x && t->at[2] == z ? w->walls_hash : 0;
}

bool world_move(World *w, uint32_t id, float dx, float dz) {
    uint32_t i = world_index(w, id);
    if (i == NO_THING || w->things[i].parent) return false;
    if (!(absf(dx) <= 2 * WORLD_FAR && absf(dz) <= 2 * WORLD_FAR)) return false;   // also not a number
    float x = w->things[i].at[0], z = w->things[i].at[2];
    uint32_t met = NO_THING;
    float when;
    bool clear = false;
    if (gives_way(&w->bodies[i])) met = slide(w, i, NO_THING, &x, &z, dx, dz, true, 0, NULL, &when, &clear);
    else x += dx, z += dz;
    put_at(w, i, x, z, clear);
    if (w->child_count) refresh(w, i);
    return met == NO_THING;
}

// ---- who is near whom ----
// Who may touch: solid and solid, or a sensor and something solid. Not the same family, and not two that never move.
bool pair_matters(const World *w, uint32_t a, uint32_t b) {
    const Body *p = &w->bodies[a], *q = &w->bodies[b];
    const uint32_t both = p->flags & q->flags;
    if (p->root == q->root || (both & BODY_ROOTED)) return false;
    if (both & BODY_SOLID) {
        if (both & BODY_STILL) return false;
    } else {
        if (!((p->flags & BODY_SENSOR && q->flags & BODY_SOLID) || (q->flags & BODY_SENSOR && p->flags & BODY_SOLID))) return false;
        if (p->team && p->team == q->team) return false;
    }
    return !((p->flags & BODY_LOW && q->flags & BODY_FLIES) || (q->flags & BODY_LOW && p->flags & BODY_FLIES));
}

#define BIN_SIZE 2.0f                    // metres. Things whose circle fits into half a bin can only meet the bins around theirs
static int32_t bin_at(float v) { return (int32_t)(v / BIN_SIZE + 4096); }
static uint32_t bin(int32_t x, int32_t z) { return (uint32_t)(x & (BINS - 1)) | (uint32_t)(z & (BINS - 1)) * BINS; }

static void add_near(const World *w, WorldWork *k, uint32_t a, uint32_t b) {
    if (!pair_matters(w, a, b)) return;
    if (k->near_count == MAX_NEAR) k->near_refused++;
    else k->near[k->near_count++] = a < b ? (Near){(uint16_t)a, (uint16_t)b} : (Near){(uint16_t)b, (uint16_t)a};
}

// By a, then by b: first counted into place by b, then, keeping that order, by a.
static void sort_near(WorldWork *k, uint32_t things) {
    Near *from = k->near, *to = k->near_sorted;
    for (int by = 1; by >= 0; by--) {
        uint16_t *first = k->near_first;
        memset(first, 0, (things + 1) * sizeof *first);
        for (uint32_t n = 0; n < k->near_count; n++) first[(by ? from[n].b : from[n].a) + 1]++;
        for (uint32_t i = 1; i <= things; i++) first[i] = (uint16_t)(first[i] + first[i - 1]);
        for (uint32_t n = 0; n < k->near_count; n++) to[first[by ? from[n].b : from[n].a]++] = from[n];
        Near *swap = from;
        from = to;
        to = swap;
    }
}

uint32_t find_near(const World *w, WorldWork *k, float margin) {
    enum { LARGE = BINS * BINS, NOT_HERE };
    uint32_t large = 0, small = 0;
    memset(k->bin_first, 0, sizeof k->bin_first);
    for (uint32_t i = 0; i < w->count; i++) {
        const Body *b = &w->bodies[i];
        k->bin_of[i] = NOT_HERE;
        if (!(b->flags & (BODY_SOLID | BODY_SENSOR))) continue;
        k->bound_x[i] = b->at[0];
        k->bound_z[i] = b->at[2];
        k->bound[i] = b->reach + k->travelled[i];
        k->bin_of[i] = LARGE;
        if (k->bound[i] + margin * 0.5f > BIN_SIZE * 0.5f) {
            k->large[large++] = (uint16_t)i;
            continue;
        }
        k->bin_of[i] = (uint16_t)bin(bin_at(b->at[0]), bin_at(b->at[2]));
        k->bin_first[k->bin_of[i] + 2]++;                          // two further on: see below
        k->small[small++] = (uint16_t)i;
    }
    for (uint32_t i = 2; i < BINS * BINS + 2; i++) k->bin_first[i] = (uint16_t)(k->bin_first[i] + k->bin_first[i - 1]);
    for (uint32_t n = 0; n < small; n++) {                         // bin n begins at first[n + 1] and grows, until that is where n + 1 begins
        const uint32_t i = k->small[n], at = k->bin_first[k->bin_of[i] + 1]++;
        k->bin_items[at] = (uint16_t)i;
        k->bin_x[at] = k->bound_x[i];
        k->bin_z[at] = k->bound_z[i];
        k->bin_reach[at] = k->bound[i];
    }

    k->near_count = k->near_refused = 0;
    for (uint32_t s = 0; s < small; s++) {                         // small with small, each pair once
        const uint32_t a = k->small[s];
        const float x = k->bound_x[a], z = k->bound_z[a], mine = k->bound[a] + margin;
        for (int32_t n = 0; n < 9; n++) {
            const uint32_t from = bin(bin_at(x) + n % 3 - 1, bin_at(z) + n / 3 - 1);
            for (uint32_t c = k->bin_first[from]; c < k->bin_first[from + 1]; c++) {
                const float dx = k->bin_x[c] - x, dz = k->bin_z[c] - z, reach = k->bin_reach[c] + mine;
                if (dx * dx + dz * dz <= reach * reach && k->bin_items[c] > a) add_near(w, k, a, k->bin_items[c]);
            }
        }
    }
    for (uint32_t n = 0; n < large; n++) {                         // large with small, and with the large ones after it
        const uint32_t a = k->large[n];
        const Body *b = &w->bodies[a];
        const float mine = k->bound[a] + margin;
        for (uint32_t c = 0; c < small; c++) {
            const float dx = k->bin_x[c] - k->bound_x[a], dz = k->bin_z[c] - k->bound_z[a], reach = k->bin_reach[c] + mine;
            if (dx * dx + dz * dz > reach * reach) continue;
            if (body_near(b, k->bin_x[c], k->bin_z[c], k->bin_reach[c] + margin + k->travelled[a])) add_near(w, k, a, k->bin_items[c]);
        }
        for (uint32_t c = n + 1; c < large; c++) {
            const uint32_t other = k->large[c];
            if (body_near(b, k->bound_x[other], k->bound_z[other], k->bound[other] + margin + k->travelled[a])) add_near(w, k, a, other);
        }
    }
    sort_near(k, w->count);
    return k->near_count;
}

// ---- pushing apart ----
// Everybody who overlaps moves apart, the heavier one less, a few rounds of half the way. Then each walks from where it was to
// where it was pushed, so nobody is pushed through a wall. True when somebody came further than PUSH_MOST, out of a wall.
static bool push_apart(World *w, WorldWork *k) {
    uint32_t count = 0;
    bool far = false;
    for (uint32_t n = 0; n < k->near_count; n++) {
        const uint32_t i = k->near[n].a, j = k->near[n].b;
        const Body *a = &w->bodies[i], *b = &w->bodies[j];
        if (!(a->flags & b->flags & BODY_SOLID) || (a->flags | b->flags) & (BODY_GHOST | BODY_WALL)) continue;
        const float dx = a->at[0] - b->at[0], dz = a->at[2] - b->at[2], reach = a->reach + b->reach + PUSH_MOST;
        if (dx * dx + dz * dz > reach * reach) continue;
        const float wa = w->things[i].weight, wb = w->things[j].weight, share = !gives_way(a) ? 0 : !gives_way(b) ? 1 : wb / (wa + wb);
        const bool circles = w->things[i].shape == SHAPE_CIRCLE && w->things[j].shape == SHAPE_CIRCLE;
        k->pushes[count++] = (Push){(uint16_t)i, (uint16_t)j, share, circles ? a->radius + b->radius : -1};
    }
    for (uint32_t i = 0; i < w->count; i++) {
        k->push_x[i] = w->bodies[i].at[0];
        k->push_z[i] = w->bodies[i].at[2];
    }
    for (int round = 0; round < PUSH_ROUNDS; round++)
        for (uint32_t n = 0; n < count; n++) {
            const Push *p = &k->pushes[n];
            const uint32_t i = p->a, j = p->b;
            const float dx = k->push_x[i] - k->push_x[j], dz = k->push_z[i] - k->push_z[j], square = dx * dx + dz * dz;
            float nx, nz, gap;
            if (p->reach >= 0) {
                if (square >= p->reach * p->reach) continue;
                const float away = sqrtf(square);
                gap = away - p->reach;
                nx = away > 0 ? dx / away : 0;
                nz = away > 0 ? dz / away : 0;
            } else {
                Body a = w->bodies[i], b = w->bodies[j];
                a.at[0] = k->push_x[i], a.at[2] = k->push_z[i], b.at[0] = k->push_x[j], b.at[2] = k->push_z[j];
                if ((gap = pair_gap(&a, &b, &nx, &nz)) >= 0) continue;
            }
            if (square < 1e-10f) {                                 // at the same place: any direction, but not the same for all
                const uint16_t angle = (uint16_t)(w->ids[i] * 40503u + w->ids[j] * 10007u);
                nx = (float)cos_q15(angle) / 32768;
                nz = (float)sin_q15(angle) / 32768;
            }
            const float half = clampf(gap * 0.5f, -PUSH_MOST / PUSH_ROUNDS, 0);      // both are slowed down, so the shares stay right
            k->push_x[i] -= nx * half * p->share;
            k->push_z[i] -= nz * half * p->share;
            k->push_x[j] += nx * half * (1 - p->share);
            k->push_z[j] += nz * half * (1 - p->share);
        }
    for (uint32_t i = 0; i < w->count; i++) {
        if (!gives_way(&w->bodies[i]) || w->things[i].parent) continue;
        float x = w->things[i].at[0], z = w->things[i].at[2], dx = k->push_x[i] - x, dz = k->push_z[i] - z, square = dx * dx + dz * dz;
        if (square > PUSH_MOST * PUSH_MOST) {
            const float less = PUSH_MOST / sqrtf(square);
            dx *= less;
            dz *= less;
        }
        // A wall may have come to it, also when nobody pushed. But where it was found clear of these very walls, the lines below
        // would change nothing.
        if (square == 0 && w->bodies[i].clear_of == w->walls_hash && !k->forget) continue;
        float when;
        bool clear;
        slide(w, i, NO_THING, &x, &z, dx, dz, false, 0, NULL, &when, &clear);
        dx = x - w->things[i].at[0];
        dz = z - w->things[i].at[2];
        far |= dx * dx + dz * dz > PUSH_MOST * PUSH_MOST * 1.01f;
        put_at(w, i, x, z, clear);
    }
    return far;
}

// ---- touches ----
// Did they come as close as `margin` since the step began, and when? One flies, the other one stands still, as seen by the other
// one. `gap` is how far they are apart now: whoever came a shorter way than that cannot have touched. If they were together from
// the start and that is not `known`, one of them is new here: a shot at somebody who stands right in front.
static bool met(const Body *a, const Body *b, bool known, float margin, float gap, float *when, float *nx, float *nz) {
    const bool swap = a->half_x + a->half_z > 0 && b->half_x + b->half_z == 0;      // the one that flies counts as a circle
    if (swap) {
        const Body *c = a;
        a = b;
        b = c;
    }
    const float dx = a->at[0] - a->was[0] - (b->at[0] - b->was[0]), dz = a->at[2] - a->was[2] - (b->at[2] - b->was[2]);
    const float x = a->at[0] - dx, z = a->at[2] - dz, radius = moving_radius(a) + margin;
    float mx, mz;
    if (gap > margin && dx * dx + dz * dz < (gap - margin) * (gap - margin) * 0.99f) return false;
    if (!known && body_gap(b, x, z, &mx, &mz) <= radius) *when = 0;
    else if (!body_sweep(b, x, z, dx, dz, radius, when, &mx, &mz)) return false;
    *nx = swap ? -mx : mx;
    *nz = swap ? -mz : mz;
    return true;
}

static bool before(uint32_t a, uint32_t b, uint32_t c, uint32_t d) { return a < c || (a == c && b < d); }

static void add_touch(World *w, uint32_t a, uint32_t b, float when, float nx, float nz, bool began) {
    if (w->touch_count == MAX_TOUCHES) w->refused++;               // cannot happen: both lists of pairs fit
    else w->touches[w->touch_count++] = (Touch){a, b, when, nx, nz, began};
}

// By `when`; those at the same time keep their order by a, then b. Sorted runs become longer until there is one.
static void sort_touches(World *w, WorldWork *k) {
    Touch *from = w->touches, *to = k->touches;
    const uint32_t count = w->touch_count;
    for (uint32_t run = 1; run < count; run *= 2) {
        for (uint32_t at = 0; at < count; at += 2 * run) {
            const uint32_t middle = at + run < count ? at + run : count, end = at + 2 * run < count ? at + 2 * run : count;
            uint32_t a = at, b = middle;
            for (uint32_t n = at; n < end; n++) to[n] = a < middle && (b == end || from[a].when <= from[b].when) ? from[a++] : from[b++];
        }
        Touch *swap = from;
        from = to;
        to = swap;
    }
    if (from != w->touches) memcpy(w->touches, from, count * sizeof *from);
}

// The pairs that may touch, once for pushing and for touches: the margin holds what pushing can still add.
static void find_pairs(World *w, WorldWork *k) {
    for (uint32_t i = 0; i < w->count; i++) {
        const Body *b = &w->bodies[i];
        const float dx = b->at[0] - b->was[0], dz = b->at[2] - b->was[2], *v = w->things[i].velocity;
        k->travelled[i] = sqrtf(dx * dx + dz * dz);
        if (k->hit_wall[i] != UINT16_MAX) k->travelled[i] += sqrtf(v[0] * v[0] + v[2] * v[2]) * TICK;     // it may have come back from there
    }
    find_near(w, k, 2 * NEAR_SOLID + 2.1f * PUSH_MOST);
}

static void find_touches(World *w, WorldWork *k) {
    w->refused += k->near_refused;
    uint32_t old = 0, count = 0;
    for (uint32_t n = 0; n < k->near_count; n++) {
        const uint32_t i = k->near[n].a, j = k->near[n].b, a = w->ids[i], b = w->ids[j];
        const Body *p = &w->bodies[i], *q = &w->bodies[j];
        while (old < w->pair_count && before(w->pairs[old].a, w->pairs[old].b, a, b)) {
            add_touch(w, w->pairs[old].a, w->pairs[old].b, 0, 0, 0, false);
            old++;
        }
        const bool known = old < w->pair_count && w->pairs[old].a == a && w->pairs[old].b == b, solid = p->flags & q->flags & BODY_SOLID;
        old += known;
        const float margin = !solid ? 0 : known ? 2 * NEAR_SOLID : NEAR_SOLID;
        const bool hit = k->hit_wall[i] == j || k->hit_wall[j] == i;
        float nx, nz, when = 1, gap = pair_gap(p, q, &nx, &nz);
        bool touch = gap <= margin || hit;
        if (hit) when = k->hit_when[k->hit_wall[i] == j ? i : j];
        else if (!known || !touch) {                               // when did it begin, or did one fly past the other?
            const bool on_the_way = (touch || !(solid && (p->flags | q->flags) & BODY_WALL)) && met(p, q, known, margin, gap, &when, &nx, &nz);
            touch |= on_the_way;
        }
        if (touch && count == MAX_PAIRS) {
            w->refused++;
            touch = false;
        }
        if (touch) {
            k->pairs[count].a = a;
            k->pairs[count++].b = b;
        }
        if (touch != known) add_touch(w, a, b, touch ? when : 0, touch ? nx : 0, touch ? nz : 0, touch);
    }
    for (; old < w->pair_count; old++) add_touch(w, w->pairs[old].a, w->pairs[old].b, 0, 0, 0, false);
    memcpy(w->pairs, k->pairs, count * sizeof *k->pairs);
    w->pair_count = count;
    sort_touches(w, k);
}

// ---- clocks ----
static void clocks(Thing *t) {
    if (t->flash_ticks > 0) t->flash_ticks--;
    if (t->fade_ticks > 0) t->fade_ticks--;
    if (t->clip_left > 0) {
        t->clip_left -= TICK;
        if (t->clip_left <= 0) {
            memset(t->clip_was, 0, sizeof t->clip_was);
            t->clip_left = t->clip_was_time = 0;
        }
    }
    const bool sheet = t->frames > 1 && t->frame_rate > 0;
    if (!t->clip[0] && !sheet && t->clip_length == 0) return;
    float length = t->clip_length > 0 ? t->clip_length : sheet && !t->clip[0] ? (float)t->frames / t->frame_rate : 0;
    t->clip_time += t->clip_speed * TICK;
    if (length > 0 && t->clip_time >= length) {
        const float times = t->clip_time / length;
        t->clip_time = !t->clip_loop ? length : times < 1e6f ? clampf(t->clip_time - length * (float)(int32_t)times, 0, length) : 0;
    }
    if (t->clip_time > 1e6f) t->clip_time = 1e6f;
}

static void move_by_velocity(World *w, WorldWork *k, uint32_t i) {
    Thing *t = &w->things[i];
    float *v = t->velocity;
    if (t->parent || (v[0] == 0 && v[1] == 0 && v[2] == 0)) return;
    float x = t->at[0], z = t->at[2];
    bool clear = false;
    if (gives_way(&w->bodies[i])) k->hit_wall[i] = (uint16_t)slide(w, i, NO_THING, &x, &z, v[0] * TICK, v[2] * TICK, true, t->bounce, v, &k->hit_when[i], &clear);
    else x += v[0] * TICK, z += v[2] * TICK;
    t->at[1] = clampf(t->at[1] + v[1] * TICK, -WORLD_FAR, WORLD_FAR);
    put_at(w, i, x, z, clear);
    const float keep = 1 / (1 + t->drag * TICK);
    for (int n = 0; n < 3; n++) v[n] = t->drag > 0 && absf(v[n]) < 1e-3f ? 0 : clampf(v[n] * keep, -100, 100);   // a bounce may round up
}

// A wall came to its place by (dx, dz). As it sees it, everybody else came by the opposite way, so whoever is in its way walks
// against it, slides along it, and ends in front of it. That way they then go in the room, where other walls may stop them.
static void take_along(World *w, uint32_t wall, float dx, float dz) {
    const Body *b = &w->bodies[wall];
    const Walls only = {1, {(uint16_t)wall}};
    const float half = sqrtf(dx * dx + dz * dz) * 0.5f;
    for (uint32_t i = 0; i < w->count; i++) {
        const Body *me = &w->bodies[i];
        if (!gives_way(me) || w->things[i].parent || (b->flags & BODY_LOW && me->flags & BODY_FLIES)) continue;
        const float radius = moving_radius(me), from_x = me->at[0], from_z = me->at[2];
        float x = from_x + dx, z = from_z + dz, t, nx, nz;
        if (!body_near(b, from_x + dx * 0.5f, from_z + dz * 0.5f, radius + half + 2 * SKIN)) continue;
        if (!body_sweep(b, x, z, -dx, -dz, radius + SKIN, &t, &nx, &nz)) continue;
        walk(w, &only, radius, &x, &z, -dx, -dz, true, 0, NULL, &t);
        const float go_x = x - from_x, go_z = z - from_z;
        bool clear;
        x = from_x;
        z = from_z;
        slide(w, i, wall, &x, &z, go_x, go_z, true, 0, NULL, &t, &clear);
        put_at(w, i, x, z, clear);
    }
}

// ---- a step ----
bool world_begin(World *w) {
    camera_begin(w);
    w->touch_count = 0;
    for (uint32_t i = 0; i < w->count; i++) {
        Body *b = &w->bodies[i];
        memcpy(b->was, b->at, sizeof b->was);
        b->was_turn = b->turn;
        b->was_shown = b->shown;
        b->flags &= ~(uint32_t)BODY_NEW;
    }
    if (w->camera.freeze == 0) return true;
    w->camera.freeze--;
    return false;
}

void world_tick(World *w, WorldWork *k) {
    w->tick++;
    memset(k->hit_wall, 0xFF, sizeof k->hit_wall);
    for (uint32_t i = 0; i < w->count; i++) {
        Thing *t = &w->things[i];
        clocks(t);
        if (absf(t->turn) > 360) {                                 // so that a thing may spin forever
            t->turn -= 360 * (float)(int32_t)(t->turn / 360);
            refresh(w, i);
        }
        if (t->fade_from) body_faded(w, i);
        if (t->fixed) move_by_velocity(w, k, i);                   // fixed things first, so that everybody else meets walls that stand
    }
    refresh_children(w);
    for (uint32_t n = 0; n < w->wall_count; n++) {
        const Body *b = &w->bodies[w->walls[n]];
        const float dx = b->at[0] - b->was[0], dz = b->at[2] - b->was[2];
        if (dx != 0 || dz != 0) take_along(w, w->walls[n], dx, dz);
    }
    for (uint32_t i = 0; i < w->count; i++)
        if (!w->things[i].fixed) move_by_velocity(w, k, i);
    refresh_children(w);
    find_pairs(w, k);
    const bool far = push_apart(w, k);
    refresh_children(w);
    if (far) find_pairs(w, k);
    find_touches(w, k);
    camera_tick(w);
    if (k->forget) {                                               // as if it was saved and loaded here
        refresh_all(w);
        k->walls_ready = false;
    }
}
