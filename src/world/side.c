// One step of a room that is seen from the side. Here everything is as in the room itself: x to the right, y up. Whoever moves is an upright
// box that stands on `at`; first it goes to the side, then up or down, as in most games that run and jump. On a slope only the middle
// of its feet counts, so nobody floats above one or sticks out of it (Guide to implementing 2D platformers, R. Monteiro, 2012). What
// moves takes along whoever stands on it and pushes whoever is in its way (Celeste and TowerFall physics, M. Thorson).
#include "world/inner.h"
#include <math.h>
#include <string.h>

#define PART 0.45f                        // metres: a longer way is gone in parts, so that no slope is missed
#define NUDGE 0.2f                        // metres that a head may be beside the edge of a ceiling and still get past it
#define SIDE_REACH 0.02f                  // metres: this near one touches a wall

typedef struct { float left, right, bottom, top; } Frame;
typedef struct {
    World   *w;
    uint32_t i, but;                      // its index; and that of a wall that is none for now
    float    x, y, half, high;            // where its feet are, half as wide, how high
    bool     falls_through, was_on_ground;
    uint8_t  contact;
    uint32_t on;                          // the id of what it stands on, 0 = the land
    uint32_t wall_count;
    uint16_t walls[MAX_THINGS];           // those near enough to matter
} Mover;

static int32_t floor_of(float v) {
    const int32_t n = (int32_t)v;
    return (float)n > v ? n - 1 : n;
}

static uint8_t cell(const World *w, int32_t x, int32_t y) {
    const Land *l = &w->land;
    x -= l->x, y -= l->y;
    return x < 0 || y < 0 || x >= (int32_t)l->w || y >= (int32_t)l->h ? LAND_NONE : l->cells[(uint32_t)y * l->w + (uint32_t)x];
}
static bool is_slope(uint8_t kind) { return kind >= LAND_UP; }

static Frame frame_of(const Body *b) {
    const float wide = b->half_x + b->radius, high = b->half_z + b->radius;
    return (Frame){b->mid[0] - wide, b->mid[0] + wide, -b->mid[1] - high, -b->mid[1] + high};
}

static bool walks(const World *w, uint32_t i) { return (w->bodies[i].flags & (BODY_SOLID | BODY_STILL)) == BODY_SOLID && !w->things[i].parent; }

static void mover_begin(Mover *m, World *w, uint32_t i, float reach) {
    const Thing *t = &w->things[i];
    const Body *b = &w->bodies[i];
    m->w = w, m->i = i, m->but = NO_THING;
    m->x = t->at[0], m->y = t->at[1], m->half = b->half_x + b->radius, m->high = 2 * (b->half_z + b->radius);
    m->falls_through = t->drops > 0 || t->flies;
    m->was_on_ground = (t->contact & CONTACT_GROUND) != 0;
    m->contact = t->contact, m->on = t->stands_on;
    m->wall_count = 0;
    reach += 2;
    for (uint32_t n = 0; n < w->wall_count; n++) {
        const Body *wall = &w->bodies[w->walls[n]];
        const Frame f = frame_of(wall);
        if (wall->root == b->root || f.left > m->x + m->half + reach || f.right < m->x - m->half - reach || f.bottom > m->y + m->high + reach || f.top < m->y - reach) continue;
        m->walls[m->wall_count++] = w->walls[n];
    }
}

static void mover_end(const Mover *m) {
    Thing *t = &m->w->things[m->i];
    t->at[0] = clampf(m->x, -WORLD_FAR, WORLD_FAR);
    t->at[1] = clampf(m->y, -WORLD_FAR, WORLD_FAR);
    t->contact = m->contact;
    t->stands_on = m->on;
    body_moved(m->w, m->i);
}

// ---- the ground ----
typedef struct { float top; uint32_t on; bool any, slope; } Ground;

// How high the ground in column c is where it is nearest to the column of his middle.
static float near_side(uint8_t kind, int32_t c, int32_t middle) {
    float left, right;
    land_sides(kind, &left, &right);
    return c == middle ? 0 : c < middle ? right : left;
}

// The highest thing to stand on between two heights. A slope may be a little above the feet, because they went into it sideways;
// a platform counts only for feet that were above it.
static Ground ground_between(const Mover *m, float low, float high, float slope_high) {
    const World *w = m->w;
    Ground g = {0};
    const int32_t middle = floor_of(m->x), from = floor_of(m->x - m->half + SKIN), to = floor_of(m->x + m->half - SKIN);
    int32_t slope_row = INT32_MIN;
    float left = 0, right = 0;
    for (int32_t r = floor_of(slope_high); r >= floor_of(low) && !g.any; r--) {
        const uint8_t kind = cell(w, middle, r);
        if (!is_slope(kind)) continue;
        land_sides(kind, &left, &right);
        const float top = (float)r + left + (right - left) * (m->x - (float)middle);
        if (top >= low && top <= slope_high) g = (Ground){top, 0, true, true}, slope_row = r;
    }
    for (int32_t r = floor_of(high); r >= floor_of(low) - 1; r--)
        for (int32_t c = from; c <= to; c++) {
            const uint8_t kind = cell(w, c, r);
            const float side = is_slope(kind) ? near_side(kind, c, middle) : 1;
            const float top = (float)r + side;
            if (kind == LAND_NONE || (side == 0 && (c == middle || near_side(cell(w, c, r - 1), c, middle) == 1)) || top > high || top < low || (g.any && top <= g.top)) continue;
            if (kind == LAND_LOW && (m->falls_through || top > m->y + 2 * SKIN)) continue;
            if (r == slope_row && c != middle && (c < middle ? left : right) >= side) continue;    // the slope that it walks on leads there
            if (cell(w, c, r + 1) == LAND_SOLID) continue;         // no surface
            g = (Ground){top, 0, true, false};
        }
    for (uint32_t n = 0; n < m->wall_count; n++) {
        const uint32_t k = m->walls[n];
        const Body *b = &w->bodies[k];
        const Frame f = frame_of(b);
        if (k == m->but || f.top > high || f.top < low || (g.any && f.top <= g.top) || f.left >= m->x + m->half - SKIN || f.right <= m->x - m->half + SKIN) continue;
        if (b->flags & BODY_LOW && (m->falls_through || f.top > m->y + 2 * SKIN)) continue;
        g = (Ground){f.top, w->ids[k], true, false};
    }
    return g;
}

// The uphill side of its feet is in the slope that its middle walks on, and where that ends in the ground behind it.
static float in_slope(const Mover *m) { return m->contact & CONTACT_SLOPE ? m->half + 2 * SIDE_REACH : 2 * SKIN; }

// Is there room for it here? What is low is no wall. above: so much over its feet does not count, because it is on a slope.
static bool free_at(const Mover *m, float x, float y, float above) {
    const float left = x - m->half + SKIN, right = x + m->half - SKIN, bottom = y + SKIN + above, top = y + m->high - SKIN;
    for (int32_t r = floor_of(bottom); r <= floor_of(top); r++)
        for (int32_t c = floor_of(left); c <= floor_of(right); c++) {
            const uint8_t kind = cell(m->w, c, r);
            if (kind == LAND_SOLID || (is_slope(kind) && (float)r > bottom)) return false;
        }
    for (uint32_t n = 0; n < m->wall_count; n++) {
        const Body *b = &m->w->bodies[m->walls[n]];
        const Frame f = frame_of(b);
        if (m->walls[n] != m->but && !(b->flags & BODY_LOW) && f.left < right && f.right > left && f.bottom < top && f.top > bottom) return false;
    }
    return true;
}

// ---- to the side ----
// How far it gets towards `way` (-1 or 1), `most` metres at most. *edge: how high what stops it is.
static float room_beside(const Mover *m, float way, float most, float above, float *edge) {
    const World *w = m->w;
    const float front = m->x + way * m->half, low = m->y + above, high = m->y + m->high - 2 * SKIN;
    float room = most;
    *edge = m->y;
    if (low >= high) return room;
    for (int32_t c = floor_of(front), last = floor_of(front + way * (most + SKIN)); way > 0 ? c <= last : c >= last; c += way > 0 ? 1 : -1) {
        const float border = (float)(way > 0 ? c : c + 1), there = (border - front) * way;
        if (there < -SKIN || there - SKIN >= room) continue;       // it is in this column already, or never comes there
        float tallest = -1e9f;
        for (int32_t r = floor_of(low); r <= floor_of(high); r++) {
            const uint8_t kind = cell(w, c, r);
            float left, right;
            if (kind == LAND_NONE || kind == LAND_LOW) continue;
            land_sides(kind, &left, &right);
            float side = way > 0 ? left : right;                   // how high the ground begins where he comes in
            if ((float)r > low + SKIN) side = 1;                   // and to his head a slope is a stone like any other
            const float top = (float)r + side;
            if (top > low && top > tallest && side > 0) tallest = top;
        }
        if (tallest <= low) continue;
        room = there - SKIN > 0 ? there - SKIN : 0;
        *edge = tallest;
        break;
    }
    for (uint32_t n = 0; n < m->wall_count; n++) {
        const uint32_t k = m->walls[n];
        const Body *b = &w->bodies[k];
        const Frame f = frame_of(b);
        if (k == m->but || b->flags & BODY_LOW || f.top <= low || f.bottom >= high) continue;
        const float there = way > 0 ? f.left - front : front - f.right;
        if (there < -SKIN * 2 || there - SKIN >= room) continue;
        room = there - SKIN > 0 ? there - SKIN : 0;
        *edge = f.top;
    }
    return room;
}

// True when a wall stopped it.
static bool go_beside(Mover *m, float dx) {
    if (dx == 0) return false;
    const float way = dx > 0 ? 1 : -1, step = m->w->things[m->i].climbs;
    float left = dx * way;
    for (int part = 0; left > 0 && part < 64; part++) {
        const float wish = left < PART ? left : PART;
        float edge, got = room_beside(m, way, wish, in_slope(m), &edge);
        if (got < wish && edge - m->y <= step && edge > m->y && free_at(m, m->x + way * (got + 4 * SKIN), edge, 0)) {       // up a small step
            m->x += way * (got + 4 * SKIN);
            m->y = edge;
            left -= got + 4 * SKIN;
            continue;
        }
        const float x = m->x, over = in_slope(m);
        m->x += way * got;
        left -= got;
        if (m->was_on_ground) {                                    // along the ground, up and down with it
            const float most = wish + 2 * SIDE_REACH;
            const Ground g = ground_between(m, m->y - most, m->y + over, m->y + most);
            if (g.any) {
                if (g.top > m->y && !free_at(m, m->x, g.top, g.slope ? m->half + 2 * SIDE_REACH : 0)) {      // its head would be in the ceiling
                    m->x = x;
                    return true;
                }
                m->y = g.top, m->on = g.on;
                m->contact = (uint8_t)((m->contact & ~CONTACT_SLOPE) | (g.slope ? CONTACT_SLOPE : 0));
            } else {
                m->contact &= (uint8_t)~CONTACT_SLOPE;
            }
        } else {                                                   // in the air, into a slope: it lifts him
            const float most = wish + 2 * SIDE_REACH;
            const bool over_one = is_slope(cell(m->w, floor_of(x), floor_of(m->y + SKIN)));       // and over the end of it, if it was over it already
            Ground g = ground_between(m, m->y, over_one ? m->y + most : m->y, m->y + most);
            g.slope |= over_one;
            const int32_t row = floor_of(m->y + SKIN);             // or into the stone at the end of one, where he was over it with one foot
            if (cell(m->w, floor_of(m->x), row) == LAND_SOLID) g = (Ground){(float)row + 1, 0, true, true};
            if (g.slope && g.top > m->y) {
                if (!free_at(m, m->x, g.top, m->half + 2 * SIDE_REACH)) {
                    m->x = x;
                    return true;
                }
                m->y = g.top;
            }
        }
        if (got < wish) return true;
    }
    return false;
}

// ---- up and down ----
static float room_above(const Mover *m, float x, float most) {
    const World *w = m->w;
    const float head = m->y + m->high, left = x - m->half + SKIN, right = x + m->half - SKIN;
    float room = most;
    for (int32_t r = floor_of(head - SKIN * 2); r <= floor_of(head + most + SKIN); r++) {
        const float there = (float)r - head;
        if (there < -SKIN * 2 || there - SKIN >= room) continue;
        for (int32_t c = floor_of(left); c <= floor_of(right); c++) {
            const uint8_t kind = cell(w, c, r);
            if (kind == LAND_NONE || kind == LAND_LOW) continue;
            room = there - SKIN > 0 ? there - SKIN : 0;
            break;
        }
    }
    for (uint32_t n = 0; n < m->wall_count; n++) {
        const Body *b = &w->bodies[m->walls[n]];
        const Frame f = frame_of(b);
        const float there = f.bottom - head;
        if (m->walls[n] == m->but || b->flags & BODY_LOW || f.left >= right || f.right <= left || there < -SKIN * 2 || there - SKIN >= room) continue;
        room = there - SKIN > 0 ? there - SKIN : 0;
    }
    return room;
}

// True when something stopped it: the ground or a ceiling.
static bool go_up(Mover *m, float dy) {
    if (dy > 0) {
        float room = room_above(m, m->x, dy);
        for (int side = -1; side <= 1 && room < dy; side += 2)     // past the edge of a ceiling, when it is only a hand's breadth
            for (float by = 0.05f; by <= NUDGE && room < dy; by += 0.05f) {
                const float x = m->x + (float)side * by;
                if (room_above(m, x, dy) < dy || !free_at(m, x, m->y, 0)) continue;
                m->x = x;
                room = dy;
            }
        m->y += room;
        return room < dy;
    }
    const Ground g = ground_between(m, m->y + dy, m->y + 2 * SKIN, m->y + PART + SIDE_REACH);
    if (!g.any) {
        m->y += dy;
        m->contact &= (uint8_t)~(CONTACT_GROUND | CONTACT_SLOPE);
        m->on = 0;
        return false;
    }
    m->y = g.top, m->on = g.on;
    m->contact = (uint8_t)((m->contact & ~CONTACT_SLOPE) | CONTACT_GROUND | (g.slope ? CONTACT_SLOPE : 0));
    return true;
}

static void feel_walls(Mover *m) {
    float edge;
    const float above = m->high * 0.25f > in_slope(m) ? m->high * 0.25f : in_slope(m);     // a kerb at its feet is no wall
    m->contact &= (uint8_t)~(CONTACT_LEFT | CONTACT_RIGHT);
    if (room_beside(m, -1, SIDE_REACH, above, &edge) < SIDE_REACH) m->contact |= CONTACT_LEFT;
    if (room_beside(m, 1, SIDE_REACH, above, &edge) < SIDE_REACH) m->contact |= CONTACT_RIGHT;
}

// ---- a step ----
// Something solid came to its place by (dx, dy). Whoever stood on it goes with it, and whoever is in it now is pushed out ahead of it.
static void take_along(World *w, uint32_t wall, float dx, float dy) {
    const Body *b = &w->bodies[wall];
    const Frame f = frame_of(b);
    const bool low = b->flags & BODY_LOW;
    for (uint32_t i = 0; i < w->count; i++) {
        Thing *t = &w->things[i];
        if (!walks(w, i) || i == wall) continue;
        const bool rides = t->contact & CONTACT_GROUND && t->stands_on == w->ids[wall];
        const Frame me = frame_of(&w->bodies[i]);
        const bool in_it = me.left < f.right - SKIN && me.right > f.left + SKIN && me.bottom < f.top - SKIN && me.top > f.bottom + SKIN;
        if (!rides && !in_it) continue;
        Mover m;
        mover_begin(&m, w, i, absf(dx) + absf(dy));
        m.but = wall;
        if (rides) {
            m.was_on_ground = false;                               // it follows the platform and not the ground
            go_beside(&m, dx);
            if (dy > 0) go_up(&m, dy);
            else m.y += dy;
            const Ground g = ground_between(&m, m.y, m.y + 2 * SKIN, m.y);
            if (g.any && dy < 0) m.y = g.top, m.on = g.on;         // the platform sinks into the ground, and he stays there
            else m.on = w->ids[wall], m.contact |= CONTACT_GROUND;
        } else if (low) {
            if (!(dy > 0) || m.falls_through || m.y < f.top - dy - 2 * SKIN) continue;     // it came up under his feet, or it is no wall
            m.y = f.top, m.on = w->ids[wall];
        } else {
            m.was_on_ground = false;
            if (dx != 0) go_beside(&m, dx > 0 ? f.right + SKIN - me.left : f.left - SKIN - me.right);
            const bool still = m.x - m.half < f.right - SKIN && m.x + m.half > f.left + SKIN;
            if (still && dy > 0 && m.y > f.top - dy - 0.1f) m.y = f.top, m.on = w->ids[wall], m.contact |= CONTACT_GROUND;
            else if (still && dy < 0) m.y = f.bottom - SKIN - m.high;
            m.but = NO_THING;
            if (!free_at(&m, m.x, m.y, in_slope(&m))) m.contact |= CONTACT_CRUSHED;
        }
        mover_end(&m);
    }
}

static void fall_and_walk(World *w, uint32_t i) {
    Thing *t = &w->things[i];
    float *v = t->velocity;
    if (!walks(w, i)) {                                            // nothing holds it, and nothing pulls it
        if (t->parent || (v[0] == 0 && v[1] == 0 && v[2] == 0)) return;
        for (int n = 0; n < 3; n++) t->at[n] = clampf(t->at[n] + v[n] * TICK, -WORLD_FAR, WORLD_FAR);
        body_moved(w, i);
    } else {
        if (!t->flies) {
            v[1] -= w->scene.gravity * t->falls * TICK;
            if (v[1] < -w->scene.fall_most) v[1] = -w->scene.fall_most;
        }
        Mover m;
        mover_begin(&m, w, i, (absf(v[0]) + absf(v[1])) * TICK);
        m.contact &= (uint8_t)(CONTACT_GROUND | CONTACT_SLOPE | CONTACT_CRUSHED);
        if (go_beside(&m, v[0] * TICK)) v[0] = absf(v[0]) * t->bounce > 0.5f ? -v[0] * t->bounce : 0;
        if (v[1] > 0) m.contact &= (uint8_t)~(CONTACT_GROUND | CONTACT_SLOPE), m.on = 0;
        if (go_up(&m, v[1] * TICK)) {
            if (v[1] > 0) m.contact |= CONTACT_ABOVE;
            v[1] = absf(v[1]) * t->bounce > 0.5f ? -v[1] * t->bounce : 0;
        }
        feel_walls(&m);
        t->at[2] = clampf(t->at[2] + v[2] * TICK, -WORLD_FAR, WORLD_FAR);
        mover_end(&m);
        if (t->drops) t->drops--;
    }
    const float keep = 1 / (1 + t->drag * TICK);
    for (int n = 0; n < 3; n++) {
        if (n == 1 && walks(w, i) && !t->flies) continue;          // the air holds nobody up: that is what fall_most is for
        v[n] = t->drag > 0 && absf(v[n]) < 1e-3f ? 0 : clampf(v[n] * keep, -100, 100);
    }
}

void side_tick(World *w, WorldWork *k) {
    (void)k;
    for (uint32_t i = 0; i < w->count; i++) {
        Thing *t = &w->things[i];
        t->contact &= (uint8_t)~CONTACT_CRUSHED;
        if (!t->fixed || t->parent) continue;
        const float *v = t->velocity;
        if (v[0] == 0 && v[1] == 0 && v[2] == 0) continue;
        for (int n = 0; n < 3; n++) t->at[n] = clampf(t->at[n] + v[n] * TICK, -WORLD_FAR, WORLD_FAR);
        body_moved(w, i);
    }
    refresh_children(w);
    for (uint32_t n = 0; n < w->wall_count; n++) {
        const Body *b = &w->bodies[w->walls[n]];
        const float dx = b->at[0] - b->was[0], dy = b->at[1] - b->was[1];
        if (dx != 0 || dy != 0) take_along(w, w->walls[n], dx, dy);
    }
    for (uint32_t i = 0; i < w->count; i++) if (!w->things[i].fixed) fall_and_walk(w, i);
    refresh_children(w);
}

bool side_move(World *w, uint32_t i, float dx, float dy) {
    Thing *t = &w->things[i];
    bool free = true;
    if (walks(w, i)) {
        Mover m;
        mover_begin(&m, w, i, absf(dx) + absf(dy));
        free = !go_beside(&m, dx);
        if (dy != 0) free = !go_up(&m, dy) && free;
        mover_end(&m);
    } else {
        t->at[0] = clampf(t->at[0] + dx, -WORLD_FAR, WORLD_FAR);
        t->at[1] = clampf(t->at[1] + dy, -WORLD_FAR, WORLD_FAR);
        body_moved(w, i);
    }
    if (w->child_count) refresh(w, i);
    return free;
}

float world_looks(const World *w, uint32_t index) {
    const float turn = w->bodies[index].turn;
    return turn != 0 ? turn : w->things[index].flip ? -90 : 90;
}

bool world_drop(World *w, uint32_t id, int32_t steps) {
    const uint32_t i = world_index(w, id);
    if (i == NO_THING || !w->scene.side) return false;
    w->things[i].drops = (uint8_t)(steps < 0 ? 0 : steps > 255 ? 255 : steps);
    return true;
}
