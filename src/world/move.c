// One tick: speeds, sliding along walls, pushing apart, touches, clocks. Everything is visited by rising id (PRD R10).
#include "world/inner.h"
#include <math.h>
#include <string.h>

#define STEP_LENGTH 0.1f                  // longer ways are walked in parts, so that a pillar is walked around and not past;
#define STEP_OF_RADIUS 0.125f             // small things take smaller parts, because they turn sharper around a corner
#define PUSH_MOST 0.1f                    // metres per tick that others can push a thing: a crowd gives way, it does not burst
#define NEAR_SOLID 0.01f                  // two solid things touch when they are this close, and let go at twice that
enum { MOST_PARTS = 32, PUSH_ROUNDS = 4, OUT_ROUNDS = 8 };

// ---- walls ----
typedef struct { uint32_t count; uint16_t index[MAX_THINGS]; } Walls;

// All walls that the thing can meet on a way of this length.
static void walls_near(const World *w, uint32_t i, float x, float z, float length, Walls *near) {
    const Body *me = &w->bodies[i];
    near->count = 0;
    for (uint32_t k = 0; k < w->wall_count; k++) {
        const Body *b = &w->bodies[w->walls[k]];
        float dx = b->at[0] - x, dz = b->at[2] - z, reach = b->reach + me->reach + length + 2 * SKIN;
        if (dx * dx + dz * dz > reach * reach || b->root == me->root) continue;
        if ((b->flags & BODY_LOW) && (me->flags & BODY_FLIES)) continue;
        near->index[near->count++] = w->walls[k];
    }
}

// Things move as circles, a box as the largest circle inside it.
static float moving_radius(const Body *b) {
    return b->flags & BODY_SHAPE ? b->radius + (b->half_x < b->half_z ? b->half_x : b->half_z) : 0;
}

// Out of the wall it is deepest in, until it is in none. A door that closes on somebody, a dash that ends in a pit.
static bool push_out(const World *w, const Walls *near, float radius, float *x, float *z) {
    bool pushed = false;
    for (int round = 0; round < OUT_ROUNDS; round++) {
        float worst = radius + SKIN * 0.5f, out_x = 0, out_z = 0;
        for (uint32_t k = 0; k < near->count; k++) {
            float nx, nz, gap = body_gap(&w->bodies[near->index[k]], *x, *z, &nx, &nz);
            if (gap < worst) worst = gap, out_x = nx, out_z = nz;
        }
        if (out_x == 0 && out_z == 0) return pushed;
        *x += out_x * (radius + SKIN - worst);
        *z += out_z * (radius + SKIN - worst);
        pushed = true;
    }
    return pushed;
}

// Walks by (dx, dz) and slides where a wall is in the way. `velocity` loses what points into the walls it met, or comes back
// from them. Returns the first wall it met, or NO_THING.
static uint32_t slide(const World *w, uint32_t i, float *x, float *z, float dx, float dz, float bounce, float velocity[3]) {
    float length = sqrtf(dx * dx + dz * dz), radius = moving_radius(&w->bodies[i]);
    Walls near;
    walls_near(w, i, *x, *z, length, &near);
    if (near.count == 0) {
        *x += dx;
        *z += dz;
        return NO_THING;
    }
    bool blocked = false;
    for (uint32_t k = 0; k < near.count && !blocked; k++) {
        float t, nx, nz;
        blocked = body_sweep(&w->bodies[near.index[k]], *x, *z, dx, dz, radius + SKIN, &t, &nx, &nz);
    }
    if (!blocked) {
        *x += dx;
        *z += dz;
        push_out(w, &near, radius, x, z);
        return NO_THING;
    }
    uint32_t met = NO_THING;
    int parts = 1;
    const float stride = clampf(radius * STEP_OF_RADIUS, STEP_LENGTH * 0.2f, STEP_LENGTH);
    if (bounce == 0) parts = length < stride * (MOST_PARTS - 1) ? (int)(length / stride) + 1 : MOST_PARTS;
    for (int part = 0; part < parts && length > 0; part++) {
        float go_x = dx / (float)parts, go_z = dz / (float)parts, planes[4][2];
        int count = 0;
        for (int turn = 0; turn < 8; turn++) {
            float first = 2, nx = 0, nz = 0;
            uint32_t wall = 0;
            for (uint32_t k = 0; k < near.count; k++) {
                float t, mx, mz;
                if (body_sweep(&w->bodies[near.index[k]], *x, *z, go_x, go_z, radius + SKIN, &t, &mx, &mz) && t < first)
                    first = t, nx = mx, nz = mz, wall = near.index[k];
            }
            if (first > 1) {
                *x += go_x;
                *z += go_z;
                break;
            }
            if (met == NO_THING) met = wall;
            *x += go_x * first;
            *z += go_z * first;
            go_x *= 1 - first;
            go_z *= 1 - first;
            if (first > 0) count = 0;                              // it got somewhere: the walls before are behind it
            float into = go_x * nx + go_z * nz;
            go_x -= nx * into * (1 + bounce);
            go_z -= nz * into * (1 + bounce);
            if (velocity) {
                into = velocity[0] * nx + velocity[2] * nz;
                if (into < 0) velocity[0] -= nx * into * (1 + bounce), velocity[2] -= nz * into * (1 + bounce);
            }
            bool corner = count == 4;
            for (int k = 0; k < count; k++) corner |= go_x * planes[k][0] + go_z * planes[k][1] < 0;
            if (corner) break;                                     // between two walls there is no way on
            planes[count][0] = nx;
            planes[count++][1] = nz;
        }
    }
    push_out(w, &near, radius, x, z);
    return met;
}

static void put_at(World *w, uint32_t i, float x, float z) {
    Thing *t = &w->things[i];
    t->at[0] = clampf(x, -WORLD_FAR, WORLD_FAR);
    t->at[2] = clampf(z, -WORLD_FAR, WORLD_FAR);
    body_moved(w, i);
}

bool world_move(World *w, uint32_t id, float dx, float dz) {
    uint32_t i = world_index(w, id);
    if (i == NO_THING || w->things[i].parent) return false;
    if (!(absf(dx) <= 2 * WORLD_FAR && absf(dz) <= 2 * WORLD_FAR)) return false;   // also not a number
    float x = w->things[i].at[0], z = w->things[i].at[2];
    uint32_t met = NO_THING;
    if ((w->bodies[i].flags & (BODY_SOLID | BODY_STILL)) == BODY_SOLID) met = slide(w, i, &x, &z, dx, dz, 0, NULL);
    else x += dx, z += dz;
    put_at(w, i, x, z);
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

#define BIN_SIZE 2.0f                     // metres. Things whose circle fits into half a bin can only meet the bins around theirs
static int32_t bin_at(float v) { return (int32_t)(v / BIN_SIZE + 4096); }
static uint32_t bin(int32_t x, int32_t z) { return (uint32_t)(x & (BINS - 1)) | (uint32_t)(z & (BINS - 1)) * BINS; }

static void add_near(const World *w, WorldWork *k, uint32_t a, uint32_t b, float margin) {
    if (b <= a) return;
    float dx = k->bound_x[a] - k->bound_x[b], dz = k->bound_z[a] - k->bound_z[b], reach = k->bound[a] + k->bound[b] + margin;
    if (dx * dx + dz * dz > reach * reach || !pair_matters(w, a, b)) return;
    if (k->near_count == MAX_NEAR) k->near_refused++;
    else k->near[k->near_count++] = (Near){(uint16_t)a, (uint16_t)b};
}

uint32_t find_near(const World *w, WorldWork *k, float margin) {
    enum { LARGE = BINS * BINS, NOT_HERE };
    uint32_t large = 0;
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
    }
    for (uint32_t i = 2; i < BINS * BINS + 2; i++) k->bin_first[i] = (uint16_t)(k->bin_first[i] + k->bin_first[i - 1]);
    for (uint32_t i = 0; i < w->count; i++)                        // bin n begins at first[n + 1] and grows, until that is where n + 1 begins
        if (k->bin_of[i] < LARGE) k->bin_items[k->bin_first[k->bin_of[i] + 1]++] = (uint16_t)i;

    k->near_count = k->near_refused = 0;
    for (uint32_t a = 0; a < w->count; a++) {
        const uint32_t first = k->near_count;
        if (k->bin_of[a] == NOT_HERE) continue;
        if (k->bin_of[a] == LARGE) {
            for (uint32_t b = a + 1; b < w->count; b++)
                if (k->bin_of[b] != NOT_HERE) add_near(w, k, a, b, margin);
            continue;
        }
        for (int32_t n = 0; n < 9; n++) {
            const uint32_t from = bin(bin_at(k->bound_x[a]) + n % 3 - 1, bin_at(k->bound_z[a]) + n / 3 - 1);
            for (uint32_t c = k->bin_first[from]; c < k->bin_first[from + 1]; c++) add_near(w, k, a, k->bin_items[c], margin);
        }
        for (uint32_t c = 0; c < large; c++) add_near(w, k, a, k->large[c], margin);
        for (uint32_t c = first + 1; c < k->near_count; c++) {     // the bins came one after the other: sort the few of this thing
            const Near one = k->near[c];
            uint32_t to = c;
            for (; to > first && k->near[to - 1].b > one.b; to--) k->near[to] = k->near[to - 1];
            k->near[to] = one;
        }
    }
    return k->near_count;
}

// ---- pushing apart ----
static bool gives_way(const Body *b) { return (b->flags & (BODY_SOLID | BODY_STILL)) == BODY_SOLID; }

// Everybody who overlaps moves apart, the heavier one less, a few rounds of half the way. Then each walks from where it was to
// where it was pushed, so nobody is pushed through a wall.
static void push_apart(World *w, WorldWork *k) {
    memset(k->travelled, 0, w->count * sizeof *k->travelled);
    find_near(w, k, PUSH_MOST);
    memset(k->push_x, 0, w->count * sizeof *k->push_x);
    memset(k->push_z, 0, w->count * sizeof *k->push_z);
    for (int round = 0; round < PUSH_ROUNDS; round++)
        for (uint32_t n = 0; n < k->near_count; n++) {
            const uint32_t i = k->near[n].a, j = k->near[n].b;
            Body *a = &w->bodies[i], *b = &w->bodies[j];
            if (!(a->flags & b->flags & BODY_SOLID) || (a->flags | b->flags) & (BODY_GHOST | BODY_WALL)) continue;
            float nx, nz, gap = pair_gap(a, b, &nx, &nz), dx = a->at[0] - b->at[0], dz = a->at[2] - b->at[2];
            if (gap >= 0) continue;
            if (dx * dx + dz * dz < 1e-10f) {                      // at the same place: any direction, but not the same for all
                const uint16_t angle = (uint16_t)(w->ids[i] * 40503u + w->ids[j] * 10007u);
                nx = (float)cos_q15(angle) / 32768;
                nz = (float)sin_q15(angle) / 32768;
            }
            const float wa = w->things[i].weight, wb = w->things[j].weight;
            const float share = !gives_way(a) ? 0 : !gives_way(b) ? 1 : wb / (wa + wb);
            const float half = clampf(gap * 0.5f, -PUSH_MOST / PUSH_ROUNDS, 0);      // both are slowed down, so the shares stay right
            a->at[0] -= nx * half * share;
            a->at[2] -= nz * half * share;
            b->at[0] += nx * half * (1 - share);
            b->at[2] += nz * half * (1 - share);
            k->push_x[i] -= nx * half * share;
            k->push_z[i] -= nz * half * share;
            k->push_x[j] += nx * half * (1 - share);
            k->push_z[j] += nz * half * (1 - share);
        }
    for (uint32_t i = 0; i < w->count; i++) {
        if (!gives_way(&w->bodies[i]) || w->things[i].parent) continue;
        float x = w->things[i].at[0], z = w->things[i].at[2], dx = k->push_x[i], dz = k->push_z[i], square = dx * dx + dz * dz;
        if (square > PUSH_MOST * PUSH_MOST) {
            const float less = PUSH_MOST / sqrtf(square);
            dx *= less;
            dz *= less;
        }
        slide(w, i, &x, &z, dx, dz, 0, NULL);                      // also when nobody pushed: a wall may have come to it
        put_at(w, i, x, z);
    }
}

// ---- touches ----
// Did they meet between the last step and this one? One flies, the other one stands still, as seen by the other one.
static bool flew_past(const Body *a, const Body *b, float *nx, float *nz) {
    const bool swap = a->half_x + a->half_z > 0 && b->half_x + b->half_z == 0;      // the one that flies counts as a circle
    if (swap) {
        const Body *c = a;
        a = b;
        b = c;
    }
    const float dx = a->at[0] - a->was[0] - (b->at[0] - b->was[0]), dz = a->at[2] - a->was[2] - (b->at[2] - b->was[2]);
    float t;
    if (dx * dx + dz * dz < 1e-8f || !body_sweep(b, a->at[0] - dx, a->at[2] - dz, dx, dz, moving_radius(a), &t, nx, nz)) return false;
    if (swap) *nx = -*nx, *nz = -*nz;
    return true;
}

static bool before(uint32_t a, uint32_t b, uint32_t c, uint32_t d) { return a < c || (a == c && b < d); }

static void add_touch(World *w, uint32_t a, uint32_t b, float nx, float nz, bool began) {
    if (w->touch_count == MAX_TOUCHES) w->refused++;               // cannot happen: both lists of pairs fit
    else w->touches[w->touch_count++] = (Touch){a, b, nx, nz, began};
}

static void find_touches(World *w, WorldWork *k) {
    for (uint32_t i = 0; i < w->count; i++) {
        const Body *b = &w->bodies[i];
        const float dx = b->at[0] - b->was[0], dz = b->at[2] - b->was[2], *v = w->things[i].velocity;
        k->travelled[i] = sqrtf(dx * dx + dz * dz);
        if (k->hit_wall[i] != UINT16_MAX) k->travelled[i] += sqrtf(v[0] * v[0] + v[2] * v[2]) * TICK;     // it may have come back from there
    }
    find_near(w, k, 2 * NEAR_SOLID);
    w->refused += k->near_refused;

    uint32_t old = 0, count = 0;
    for (uint32_t n = 0; n < k->near_count; n++) {
        const uint32_t i = k->near[n].a, j = k->near[n].b, a = w->ids[i], b = w->ids[j];
        const Body *p = &w->bodies[i], *q = &w->bodies[j];
        while (old < w->pair_count && before(w->pairs[old].a, w->pairs[old].b, a, b)) {
            add_touch(w, w->pairs[old].a, w->pairs[old].b, 0, 0, false);
            old++;
        }
        const bool known = old < w->pair_count && w->pairs[old].a == a && w->pairs[old].b == b, solid = p->flags & q->flags & BODY_SOLID;
        old += known;
        float nx, nz, gap = pair_gap(p, q, &nx, &nz);
        bool touch = gap <= (!solid ? 0 : known ? 2 * NEAR_SOLID : NEAR_SOLID) || k->hit_wall[i] == j || k->hit_wall[j] == i;
        if (!touch && !(solid && (p->flags | q->flags) & BODY_WALL)) touch = flew_past(p, q, &nx, &nz);
        if (touch && count == MAX_PAIRS) {
            w->refused++;
            touch = false;
        }
        if (touch) {
            k->pairs[count].a = a;
            k->pairs[count++].b = b;
        }
        if (touch != known) add_touch(w, a, b, touch ? nx : 0, touch ? nz : 0, touch);
    }
    for (; old < w->pair_count; old++) add_touch(w, w->pairs[old].a, w->pairs[old].b, 0, 0, false);
    memcpy(w->pairs, k->pairs, count * sizeof *k->pairs);
    w->pair_count = count;
}

// ---- clocks ----
static void clocks(Thing *t) {
    if (t->flash_ticks > 0) t->flash_ticks--;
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
    if (gives_way(&w->bodies[i])) k->hit_wall[i] = (uint16_t)slide(w, i, &x, &z, v[0] * TICK, v[2] * TICK, t->bounce, v);
    else x += v[0] * TICK, z += v[2] * TICK;
    t->at[1] = clampf(t->at[1] + v[1] * TICK, -WORLD_FAR, WORLD_FAR);
    put_at(w, i, x, z);
    const float keep = 1 / (1 + t->drag * TICK);
    for (int n = 0; n < 3; n++) v[n] = t->drag > 0 && absf(v[n]) < 1e-3f ? 0 : clampf(v[n] * keep, -100, 100);   // a bounce may round up
}

// ---- a step ----
bool world_begin(World *w) {
    camera_begin(w);
    w->touch_count = w->way_count = 0;
    for (uint32_t i = 0; i < w->count; i++) {
        Body *b = &w->bodies[i];
        memcpy(b->was, b->at, sizeof b->was);
        b->was_turn = b->turn;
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
        move_by_velocity(w, k, i);
    }
    refresh_children(w);
    push_apart(w, k);
    refresh_children(w);
    find_touches(w, k);
    camera_tick(w);
}
