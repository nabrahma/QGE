// Moving, turning and scaling with the mouse and the arrow keys. While something is held, the World is changed in every frame,
// always from where the things stood when it began: so nothing adds up, and Esc has a place to go back to. Letting go writes the
// scene as one step of undo. Handles are drawn by the interface over the picture: they keep their size and are never hidden.
#include "editor/ed.h"
#include <math.h>
#include <stdio.h>
#include <string.h>

#define RADIAN 0.017453293f
static const float RING = 0.86f, SQUARE_FROM = 0.26f, SQUARE_TO = 0.51f;                        // of the arm
static const float FREE = 10, NEAR = 8;                    // units on the screen. FREE: the middle belongs to the thing itself
static const float LEAST = 0.05f;                          // metres, or times as large: the step for small things
static const uint32_t AXIS_COLORS[3] = {UI_RGB(0xE5605A), UI_RGB(0x63B56A), UI_RGB(0x5C9DF0)};
#define HOT_COLOR UI_RGB(0xF7E3B0)

static float dot(const float a[3], const float b[3]) { return a[0] * b[0] + a[1] * b[1] + a[2] * b[2]; }
static float round_to(float value, float step) { return step > 0 ? roundf(value / step) * step : value; }
static float tidy(float value) { return roundf(value * 1000) / 1000; }                          // millimetres: nobody wants 1.2499998 in a file
static bool snaps(const Editor *e) { return e->snap && !(ui_mods() & UI_CTRL); }

// ---- places in the room, and in the space of a parent ----
void ed_place_in(const World *w, uint32_t parent, const float room[3], float out[3]) {
    memcpy(out, room, 3 * sizeof *out);
    const uint32_t up = parent ? world_index(w, parent) : NO_THING;
    if (up == NO_THING) return;
    const Body *b = &w->bodies[up];                        // the way back of place_of in world.c
    const float x = room[0] - b->at[0], z = room[2] - b->at[2];
    out[0] = (x * b->cosine - z * b->sine) / b->scale[0];
    out[1] = (room[1] - b->at[1]) / b->scale[1];
    out[2] = (x * b->sine + z * b->cosine) / b->scale[2];
    for (int i = 0; i < 3; i++) out[i] = tidy(out[i]);
}

void ed_set(World *w, uint32_t id, const char *prop, double x, double y, double z) {             // a number, or three
    const int32_t p = prop_find(id ? &THING_TABLE : &SCENE_TABLE, prop, (uint32_t)strlen(prop));
    const Prop *of = &(id ? &THING_TABLE : &SCENE_TABLE)->props[p];
    PropValue v = {.n = {x, y, z}};
    for (int i = 0; i < 3; i++) v.n[i] = fmin(fmax(v.n[i], (double)of->low), (double)of->high);
    world_set(w, id, (uint32_t)p, &v, NULL);
}
// The rules keep every child upright, and `bodies` has the places of the rules. The picture leans with the parent and goes with a joint.
// Whoever takes hold of a thing takes what is seen.
static bool leans(const World *w, uint32_t index, const Place3D *space) {
    float seen[3];
    const float *m = space->m;
    place3d_point(space, w->things[index].at, seen);
    for (int k = 0; k < 3; k++)
        if (fabsf(seen[k] - w->bodies[index].at[k]) > 1e-3f) return true;
    return fabsf(m[1]) > 1e-4f || fabsf(m[4]) > 1e-4f || fabsf(m[6]) > 1e-4f || fabsf(m[9]) > 1e-4f || m[5] < 0;
}
void ed_seen_at(const Editor *e, const World *w, uint32_t index, float out[3]) {
    const Place3D space = room_space(w, index, e->room.art);
    if (leans(w, index, &space)) place3d_point(&space, w->things[index].at, out);
    else memcpy(out, w->bodies[index].at, 3 * sizeof *out);
}
void ed_at_for(const Editor *e, const World *w, uint32_t id, const float room[3], float out[3]) {
    const uint32_t index = world_index(w, id);
    const Place3D space = room_space(w, index, e->room.art);
    if (!leans(w, index, &space)) { ed_place_in(w, w->things[index].parent, room, out); return; }
    const float *m = space.m, x = room[0] - m[3], y = room[1] - m[7], z = room[2] - m[11];
    const float a = m[5] * m[10] - m[6] * m[9], b = m[6] * m[8] - m[4] * m[10], c = m[4] * m[9] - m[5] * m[8], all = m[0] * a + m[1] * b + m[2] * c;
    if (fabsf(all) < 1e-9f) return;                        // flat as paper: it has no way back, and `out` stays
    out[0] = tidy((a * x + (m[2] * m[9] - m[1] * m[10]) * y + (m[1] * m[6] - m[2] * m[5]) * z) / all);
    out[1] = tidy((b * x + (m[0] * m[10] - m[2] * m[8]) * y + (m[2] * m[4] - m[0] * m[6]) * z) / all);
    out[2] = tidy((c * x + (m[1] * m[8] - m[0] * m[9]) * y + (m[0] * m[5] - m[1] * m[4]) * z) / all);
}
static void set_place(const Editor *e, World *w, uint32_t id, const float room[3]) {
    float at[3];
    memcpy(at, world_thing(w, id)->at, sizeof at);
    ed_at_for(e, w, id, room, at);
    ed_set(w, id, "at", (double)at[0], (double)at[1], (double)at[2]);
}

static bool hangs_on_chosen(const World *w, const SceneTab *t, uint32_t index) {                 // then it comes along by itself
    for (uint32_t up = w->things[index].parent; up;) {
        if (ed_chosen(t, up)) return true;
        up = w->things[world_index(w, up)].parent;
    }
    return false;
}
uint32_t ed_tops(const World *w, const SceneTab *t, uint32_t out[MAX_THINGS]) {
    static uint8_t is[MAX_THINGS];                         // a thousand chosen ones, each looked for among a thousand, would be felt
    uint32_t count = 0;
    memset(is, 0, sizeof is);
    for (uint32_t i = 0; i < t->chosen_count; i++) {
        const uint32_t index = world_index(w, t->chosen[i]);
        if (index != NO_THING) is[index] = 1;
    }
    for (uint32_t i = 0; i < w->count; i++)
        if (is[i] && (!w->things[i].parent || !hangs_on_chosen(w, t, i))) out[count++] = w->things[i].id;
    return count;
}

// ---- where the handles are ----
static bool middle_of(const Editor *e, const World *w, const SceneTab *t, float out[3], float *turn) {
    uint32_t count = 0;
    out[0] = out[1] = out[2] = 0;
    for (uint32_t i = 0; i < t->chosen_count; i++) {
        const uint32_t index = world_index(w, t->chosen[i]);
        if (index == NO_THING || hangs_on_chosen(w, t, index)) continue;
        float at[3];
        ed_seen_at(e, w, index, at);
        for (int k = 0; k < 3; k++) out[k] += at[k];
        *turn = w->bodies[index].turn;
        count++;
    }
    if (!count) return false;
    for (int k = 0; k < 3; k++) out[k] /= (float)count;
    if (count > 1) *turn = 0;                              // several have no axes of their own
    return true;
}

typedef struct { float at[3], axis[3][3], long_[3], x, y, end[3][2], unit, arm; bool seen[3]; } Frame;        // arm: units on the screen, less in a small picture. unit: metres in one unit of the screen, there. long_: of each axis on the screen

static bool frame_of(const Editor *e, const float at[3], float turn, Frame *f) {
    const SceneView *s = &e->scene;
    const Camera3D *c = &s->seen;
    float s_, c_, from[3], way[3];
    memcpy(f->at, at, sizeof f->at);
    if (!ed_view_spot(e, at, &f->x, &f->y)) return false;
    camera3d_ray(c, (float)s->width * 0.5f, (float)s->height * 0.5f, (float)s->width, (float)s->height, from, way);
    const float to[3] = {at[0] - from[0], at[1] - from[1], at[2] - from[2]};
    f->unit = (c->angle > 0 ? 2 * fmaxf(dot(to, way), 0.01f) * tanf(c->angle * 0.5f) : c->height) / fmaxf(s->shown.h, 1);
    f->arm = fminf(fmaxf(0.22f * fminf(s->shown.w, s->shown.h), 56), 86);
    world_direction(s->tool == TOOL_SCALE ? turn : 0, &s_, &c_);
    const float axes[3][3] = {{c_, 0, -s_}, {0, 1, 0}, {s_, 0, c_}};
    memcpy(f->axis, axes, sizeof axes);
    for (int i = 0; i < 3; i++) {
        float tip[3];
        for (int k = 0; k < 3; k++) tip[k] = at[k] + axes[i][k] * f->arm * f->unit;
        f->seen[i] = ed_view_spot(e, tip, &f->end[i][0], &f->end[i][1]);
        f->long_[i] = f->seen[i] ? hypotf(f->end[i][0] - f->x, f->end[i][1] - f->y) : 0;
        f->seen[i] = f->long_[i] > 14;                     // one that points at the eye cannot be pulled
    }
    return true;
}
// In a side room things turn like the hand of a clock, by `roll`: 0 is up there.
static bool ring_spot(const Editor *e, const Frame *f, float turn, float *x, float *y) {
    const float radius = RING * f->arm;
    float dx, dz;
    world_direction(turn, &dx, &dz);
    if (ed_side(e)) return ed_view_spot(e, (const float[3]){f->at[0] + dx * radius * f->unit, f->at[1] + dz * radius * f->unit, f->at[2]}, x, y);
    return ed_view_spot(e, (const float[3]){f->at[0] + dx * radius * f->unit, f->at[1], f->at[2] + dz * radius * f->unit}, x, y);
}

static float to_line(float x, float y, float x0, float y0, float x1, float y1) {                 // how far a point is from it
    const float dx = x1 - x0, dy = y1 - y0, all = dx * dx + dy * dy, t = all > 0 ? fminf(fmaxf(((x - x0) * dx + (y - y0) * dy) / all, 0), 1) : 0;
    return hypotf(x0 + dx * t - x, y0 + dy * t - y);
}

static void square_of(const Editor *e, const Frame *f, float out[4][2]) {                       // the handle for the ground, or for what one looks at along an axis, between the arrows
    static const float CORNER[4][2] = {{0, 0}, {1, 0}, {1, 1}, {0, 1}};
    const int facing = ed_facing(e);
    for (int k = 0; k < 4; k++) {
        const float a = (CORNER[k][0] > 0 ? SQUARE_TO : SQUARE_FROM) * f->arm * f->unit, b = (CORNER[k][1] > 0 ? SQUARE_TO : SQUARE_FROM) * f->arm * f->unit;
        float at[3];
        memcpy(at, f->at, sizeof at);
        at[facing == 0 ? 2 : 0] += a, at[facing == 1 ? 2 : 1] += b;
        ed_view_spot(e, at, &out[k][0], &out[k][1]);
    }
}
static bool in_square(float corner[4][2], float x, float y) {
    int sides = 0;
    for (int k = 0; k < 4; k++) {
        const float *a = corner[k], *b = corner[(k + 1) & 3];
        sides += (b[0] - a[0]) * (y - a[1]) - (b[1] - a[1]) * (x - a[0]) > 0 ? 1 : -1;
    }
    return sides == 4 || sides == -4;
}

// The arrow that points up lies on a figure. Who takes a hero by the belly wants to have her somewhere else in the room, and not in
// the air above it, which nobody sees from above.
static bool means_the_thing(const Editor *e, const World *w, const SceneTab *t, Grab grab, float x, float y) {
    float middle_x, middle_y, tall;
    return grab == GRAB_Y && ed_over_chosen(e, w, t, x, y, &middle_x, &middle_y, &tall) && hypotf(x - middle_x, y - middle_y) < fmaxf(14, tall * 0.35f);
}

static Grab hit_handles(const Editor *e, const Frame *f, float x, float y) {
    const Tool tool = e->scene.tool;
    if (tool == TOOL_TURN) {
        float x0, y0, x1, y1;
        bool last = ring_spot(e, f, 0, &x0, &y0);
        for (int i = 1; i <= 48; i++) {
            const bool now = ring_spot(e, f, (float)i * 7.5f, &x1, &y1);
            if (last && now && to_line(x, y, x0, y0, x1, y1) < NEAR) return GRAB_RING;
            last = now, x0 = x1, y0 = y1;
        }
        return GRAB_NONE;
    }
    if (tool == TOOL_SCALE && hypotf(x - f->x, y - f->y) < NEAR + 2) return GRAB_ALL;
    Grab best = GRAB_NONE;
    float near = NEAR;
    for (int i = 0; i < 3; i++) {
        if (!f->seen[i]) continue;
        const float part = (FREE + 4) / f->long_[i], more = 1 + 13 / f->long_[i];
        const float away = to_line(x, y, f->x + (f->end[i][0] - f->x) * part, f->y + (f->end[i][1] - f->y) * part, f->x + (f->end[i][0] - f->x) * more, f->y + (f->end[i][1] - f->y) * more);
        if (away < near) near = away, best = (Grab)(GRAB_X + i);
    }
    if (best || tool != TOOL_MOVE) return best;
    float corner[4][2];
    square_of(e, f, corner);
    return in_square(corner, x, y) ? GRAB_GROUND : GRAB_NONE;
}

static bool current_frame(const Editor *e, const World *w, const SceneTab *t, Frame *f) {
    float at[3], turn = 0;
    return middle_of(e, w, t, at, &turn) && frame_of(e, at, turn, f);
}
Grab ed_handles_under(const Editor *e, const World *w, const SceneTab *t) {
    Frame f;
    if (!current_frame(e, w, t, &f)) return GRAB_NONE;
    const Grab grab = hit_handles(e, &f, e->ui.x, e->ui.y);
    return means_the_thing(e, w, t, grab, e->ui.x, e->ui.y) ? GRAB_NONE : grab;
}

// ---- holding one ----
static bool along_axis(const float from[3], const float way[3], const float at[3], const float axis[3], float *out) {      // where on the axis the ray passes it
    const float d = dot(axis, way), below = 1 - d * d;
    if (below < 1e-4f) return false;
    const float to[3] = {from[0] - at[0], from[1] - at[1], from[2] - at[2]};
    *out = (dot(to, axis) - d * dot(to, way)) / below;
    return fabsf(*out) < 4 * WORLD_FAR;
}

// What the mouse points at, in the measure of the handle: metres along an axis, a place on the ground, degrees.
static bool measure(const Editor *e, float x, float y, float out[3]) {
    const Move *m = &e->scene.move;
    float from[3], way[3];
    ed_view_ray(e, x, y, from, way);
    switch (m->grab) {
    case GRAB_X: case GRAB_Y: case GRAB_Z: return along_axis(from, way, m->middle, m->axis[m->grab - GRAB_X], &out[0]);
    case GRAB_GROUND: return ed_on_facing(from, way, m->facing, m->height, out);
    case GRAB_RING:
        if (ed_side(e)) {
            if (!ed_on_stage(e, from, way, m->middle[2], out)) return false;
            out[0] = world_turn_to(out[0] - m->middle[0], out[1] - m->middle[1]);
            return true;
        }
        if (!ed_on_facing(from, way, 1, m->middle[1], out)) return false;
        out[0] = world_turn_to(out[0] - m->middle[0], out[2] - m->middle[2]);
        return true;
    case GRAB_ALL: out[0] = x - e->scene.press_x - (y - e->scene.press_y); return true;
    case GRAB_NONE: break;
    }
    return false;
}

bool ed_grab(Editor *e, Grab grab, uint32_t leader, float height) {
    SceneView *s = &e->scene;
    Move *m = &s->move;
    const SceneTab *t = ed_scene(e);
    const World *w = s->world;
    Frame f;
    if (!current_frame(e, w, t, &f)) return false;
    m->grab = grab;
    m->height = height, m->facing = ed_facing(e);
    memcpy(m->middle, f.at, sizeof m->middle);
    memcpy(m->axis, f.axis, sizeof m->axis);
    m->arm = f.arm * f.unit;
    m->count = ed_tops(w, t, m->ids);
    m->leader = 0;
    for (uint32_t up = leader ? leader : t->chosen[t->chosen_count - 1]; up; up = world_thing(w, up)->parent)      // who is held, or the one that takes it along
        for (uint32_t i = 0; i < m->count; i++)
            if (m->ids[i] == up) m->leader = i;
    m->low = 1e9f;
    for (uint32_t i = 0; i < m->count; i++) {
        const uint32_t index = world_index(w, m->ids[i]);
        const Thing *one = &w->things[index];
        ed_seen_at(e, w, index, m->at[i]);
        memcpy(m->scale[i], one->scale, sizeof m->scale[i]);
        m->turn[i] = w->scene.side ? one->roll : one->turn;
        m->round[i] = w->bodies[index].turn;
        m->low = fminf(m->low, m->at[i][1]);
    }
    m->text[0] = 0;
    m->still = true;
    if (!measure(e, s->press_x, s->press_y, m->from)) return false;
    ed_scene_begin(e);
    return true;
}

static void say_axis(char *text, size_t cap, char axis, float by) {
    if (by == 0) return;
    const size_t n = strlen(text);
    snprintf(text + n, cap - n, "%s%c %+g", n ? "   " : "", axis, (double)tidy(by));
}

static void move_all(Editor *e, const float to[3]) {
    SceneView *s = &e->scene;
    Move *m = &s->move;
    const float step = snaps(e) ? e->snap_by : 0, *start = m->at[m->leader];
    float by[3] = {0};
    for (int k = 0; k < 3 && m->grab == GRAB_GROUND; k++) if (k != m->facing) by[k] = to[k] - m->from[k];
    if (m->grab != GRAB_GROUND) by[m->grab - GRAB_X] = to[0] - m->from[0];
    for (int k = 0; k < 3; k++)                            // onto the grid of the room: the one that is held, and the others as far
        if (by[k] != 0) by[k] = (step > 0 ? round_to(start[k] + by[k], step) : tidy(start[k] + by[k])) - start[k];
    for (uint32_t i = 0; i < m->count; i++) {
        float at[3];
        for (int k = 0; k < 3; k++) at[k] = fminf(fmaxf(m->at[i][k] + by[k], -WORLD_FAR), WORLD_FAR);
        set_place(e, s->world, m->ids[i], at);
    }
    for (int k = 0; k < 3; k++) say_axis(m->text, sizeof m->text, (char)('x' + k), by[k]);
    m->still = !m->text[0];
    if (m->still) ed_copy(m->text, sizeof m->text, "+0");
}

static float whole_turn(float degrees) {                   // -180 to 180, 180 itself stays
    const float t = degrees - roundf(degrees / 360) * 360;
    return t <= -180 ? t + 360 : t;
}

static void turn_all(Editor *e, float to) {
    SceneView *s = &e->scene;
    Move *m = &s->move;
    const float step = snaps(e) ? e->snap_turn : 0, start = m->count != 1 ? 0 : ed_side(e) ? -m->turn[0] : m->turn[0];     // a roll goes the other way round
    m->turned = m->turned + whole_turn(to - m->from[0] - m->turned);                             // more than half a turn is one, too
    float by = step > 0 ? round_to(start + m->turned, step) - start : roundf(m->turned * 10) / 10, sine, cosine;
    world_direction(by, &sine, &cosine);
    for (uint32_t i = 0; i < m->count; i++) {
        const float x = m->at[i][0] - m->middle[0], z = m->at[i][2] - m->middle[2], y = m->at[i][1] - m->middle[1];
        if (ed_side(e)) {
            const float to_there[3] = {tidy(m->middle[0] + x * cosine + y * sine), tidy(m->middle[1] + y * cosine - x * sine), m->at[i][2]};
            if (m->count > 1) set_place(e, s->world, m->ids[i], to_there);
            ed_set(s->world, m->ids[i], "roll", (double)tidy(whole_turn(m->turn[i] - by)), 0, 0);
            continue;
        }
        const float at[3] = {tidy(m->middle[0] + x * cosine + z * sine), m->at[i][1], tidy(m->middle[2] + z * cosine - x * sine)};
        if (m->count > 1) set_place(e, s->world, m->ids[i], at);
        ed_set(s->world, m->ids[i], "turn", (double)tidy(whole_turn(m->turn[i] + by)), 0, 0);
    }
    m->shown = by;
    m->still = by == 0;
    ed_text(m->text, sizeof m->text, "turn %+g\xC2\xB0", (double)tidy(by));
}

static void scale_all(Editor *e, float to) {
    SceneView *s = &e->scene;
    Move *m = &s->move;
    const bool all = m->grab == GRAB_ALL;
    float times = fmaxf(all ? 1 + to * 0.01f : fabsf(m->from[0]) > 1e-4f ? to / m->from[0] : 1, 0.01f);
    if (all || m->count > 1) times = fmaxf(snaps(e) ? round_to(times, 0.1f) : roundf(times * 100) / 100, 0.01f);
    for (uint32_t i = 0; i < m->count; i++) {
        float size[3], at[3];
        memcpy(size, m->scale[i], sizeof size);
        memcpy(at, m->at[i], sizeof at);
        if (all) {
            for (int k = 0; k < 3; k++) size[k] = tidy(size[k] * times), at[k] = tidy((k == 1 ? m->low : m->middle[k]) + (at[k] - (k == 1 ? m->low : m->middle[k])) * times);
        } else if (m->count == 1) {                        // a built-in shape is a metre large, so this is its size in metres
            float *one = &size[m->grab - GRAB_X];
            const float step = !snaps(e) ? 0 : *one >= e->snap_by * 2 ? e->snap_by : LEAST;
            *one = fmaxf(step > 0 ? round_to(*one * times, step) : tidy(*one * times), step > 0 ? step : 0.01f);
            ed_text(m->text, sizeof m->text, "%c %g", 'x' + m->grab - GRAB_X, (double)tidy(*one));
        } else {                                           // several: along the room, each by the axis of its own that lies closest
            const int k = m->grab - GRAB_X;
            const bool aside = ((int)roundf(m->round[i] / 90) & 1) != 0;
            const int own = k == 1 || !aside ? k : 2 - k;
            const float base = k == 1 ? m->low : m->middle[k];
            size[own] = tidy(size[own] * times), at[k] = tidy(base + (at[k] - base) * times);
        }
        if (m->count > 1) set_place(e, s->world, m->ids[i], at);
        ed_set(s->world, m->ids[i], "scale", (double)size[0], (double)size[1], (double)size[2]);
    }
    m->still = times == 1;
    if (all || m->count > 1) ed_text(m->text, sizeof m->text, "%.0f %%", (double)(times * 100));
}

void ed_grab_moves(Editor *e) {
    Move *m = &e->scene.move;
    float to[3];
    if (!measure(e, e->ui.x, e->ui.y, to)) return;                           // over the horizon: it stays where it was
    m->text[0] = 0;
    if (e->scene.tool == TOOL_TURN && m->grab == GRAB_RING) turn_all(e, to[0]);
    else if (e->scene.tool == TOOL_SCALE && m->grab != GRAB_GROUND) scale_all(e, to[0]);
    else move_all(e, to);
}

static const char *whom(const World *w, const uint32_t *ids, uint32_t count, char *out, size_t cap) {
    if (count == 1) ed_thing_name(w, world_index(w, ids[0]), out, cap);
    else ed_text(out, cap, "%u things", count);
    return out;
}

// Whoever takes the screen away in the middle of a drag, such as F5: the thing is where one sees it, and that is a step of its own.
void ed_scene_settle(Editor *e) {
    SceneView *s = &e->scene;
    if (!s->visible || !ed_scene(e)) return;
    if (s->hand == HAND_HOLD) s->hand = HAND_FREE, ed_grab_done(e);
    if (s->hand == HAND_CARRY) ed_carry_back(e);
    if (s->hand == HAND_PAINT) ed_land_done(e);
    if (s->editing) ed_inspect_settle(e);
}

void ed_grab_done(Editor *e) {
    SceneView *s = &e->scene;
    Move *m = &s->move;
    if (m->still) {                                        // it came back to where it was: that is no change, and no line in the file
        ed_grab_back(e);
        return;
    }
    char name[ASSET_NAME + 16];
    whom(s->world, m->ids, m->count, name, sizeof name);
    ed_scene_done(e, s->tool == TOOL_TURN && m->grab == GRAB_RING ? "turned %s" : s->tool == TOOL_SCALE && m->grab != GRAB_GROUND ? "scaled %s" : "moved %s", name);
    m->grab = GRAB_NONE;
    m->turned = 0;
}
void ed_grab_back(Editor *e) {
    e->scene.move.grab = GRAB_NONE;
    e->scene.move.turned = 0;
    ed_scene_cancel(e);
}

// ---- the arrow keys ----
void ed_nudge(Editor *e, float right, float up, float away) {                                   // by steps, as one sees the room
    SceneView *s = &e->scene;
    const SceneTab *t = ed_scene(e);
    if (!t->chosen_count) return;
    static uint32_t ids[MAX_THINGS];
    char name[ASSET_NAME + 16];
    ed_scene_begin(e);
    const uint32_t count = ed_tops(s->world, t, ids);
    float dx, dz;
    world_direction(roundf(s->seen.turn / RADIAN / 90) * 90, &dx, &dz);                          // from what it looks at to the eye, along an axis of the room
    const bool upright = t->from >= VIEW_FRONT, side = ed_side(e) && !upright && t->from != VIEW_ABOVE && t->from != VIEW_BELOW;        // side: there the arrows go over the wall, and page up comes nearer
    if (t->from == VIEW_BELOW) away = -away;               // the picture has its other side up
    float by[3] = {side ? right * e->snap_by : (right * dz - away * dx) * e->snap_by, (side ? away : up) * e->snap_by, side ? up * e->snap_by : (-right * dx - away * dz) * e->snap_by};
    if (upright)                                           // the arrows go over the screen, and page up comes nearer
        by[0] = (right * dz + up * dx) * e->snap_by, by[1] = away * e->snap_by, by[2] = (up * dz - right * dx) * e->snap_by;
    for (uint32_t i = 0; i < count; i++) {
        float now[3];
        ed_seen_at(e, s->world, world_index(s->world, ids[i]), now);
        const float at[3] = {tidy(now[0] + by[0]), tidy(now[1] + by[1]), tidy(now[2] + by[2])};
        set_place(e, s->world, ids[i], at);
    }
    whom(s->world, ids, count, name, sizeof name);
    ed_scene_done(e, "moved %s", name);
}

// ---- drawing ----
#define EDGE_COLOR UI_RGBA(0x14, 0x15, 0x18, 120)          // around everything, for light floors and dark ones
static void head(float x, float y, float dx, float dy, float size, uint32_t color) {             // of an arrow: a filled triangle, made of lines
    const float wide = 0.9f * size / 15;
    for (int i = -7; i <= 7; i++) ui_line(x - dy * (float)i * (wide + 0.05f) - dx, y + dx * (float)i * (wide + 0.05f) - dy, x + dx * (size + 0.5f), y + dy * (size + 0.5f), 1.8f, EDGE_COLOR);
    for (int i = -6; i <= 6; i++) ui_line(x - dy * (float)i * wide, y + dx * (float)i * wide, x + dx * size, y + dy * size, 1.6f, color);
}
static void ring(const Editor *e, const Frame *f, float wide, uint32_t color) {
    float x0, y0, x1, y1;
    bool last = ring_spot(e, f, 0, &x0, &y0);
    for (int i = 1; i <= 96; i++) {
        const bool now = ring_spot(e, f, (float)i * 3.75f, &x1, &y1);
        if (last && now) {
            const float far = fmaxf(hypotf(x1 - x0, y1 - y0), 0.01f), over = wide * 0.2f / far;  // a little longer than the way, so that the bend has no gaps
            ui_line(x0 - (x1 - x0) * over, y0 - (y1 - y0) * over, x1 + (x1 - x0) * over, y1 + (y1 - y0) * over, wide, color);
        }
        last = now, x0 = x1, y0 = y1;
    }
}

void ed_handles_draw(Editor *e, const World *w, const SceneTab *t) {
    const SceneView *s = &e->scene;
    const Move *m = &s->move;
    const Grab held = m->grab, hot = held ? held : s->hot;
    Frame f;
    if (!current_frame(e, w, t, &f) || (held == GRAB_GROUND && s->hand == HAND_HOLD && !m->by_handle)) return;             // the thing itself is held: nothing in its way
    if (s->tool == TOOL_TURN) {
        const uint32_t color = hot == GRAB_RING ? HOT_COLOR : AXIS_COLORS[1];
        float x1, y1;
        if (held == GRAB_RING) {                           // the part it has gone, as a fan
            const int parts = (int)fminf(fabsf(m->shown), 360) / 3;
            for (int i = 0; i <= parts; i++)
                if (ring_spot(e, &f, m->from[0] + m->shown * (float)i / fmaxf((float)parts, 1), &x1, &y1)) ui_line(f.x, f.y, x1, y1, 3, ui_fade(HOT_COLOR, 0.12f));
        }
        ring(e, &f, 6, ui_fade(EDGE_COLOR, 0.6f));
        ring(e, &f, hot == GRAB_RING ? 4.5f : 3.5f, color);
        const uint32_t first = world_index(w, t->chosen[t->chosen_count - 1]);
        if (first != NO_THING && ring_spot(e, &f, w->scene.side ? -w->things[first].roll : w->bodies[first].turn, &x1, &y1)) {      // where it looks
            ui_line(f.x, f.y, x1, y1, 2, ui_fade(color, 0.7f));
            ui_fill((Rect){x1 - 8, y1 - 8, 16, 16}, EDGE_COLOR, 8);
            ui_fill((Rect){x1 - 7, y1 - 7, 14, 14}, color, 7);
        }
        return;
    }
    if (s->tool == TOOL_MOVE) {
        float corner[4][2];
        square_of(e, &f, corner);
        const uint32_t color = hot == GRAB_GROUND ? HOT_COLOR : AXIS_COLORS[1];
        for (int k = 0; k <= 12; k++) {
            const float part = (float)k / 12;
            ui_line(corner[0][0] + (corner[1][0] - corner[0][0]) * part, corner[0][1] + (corner[1][1] - corner[0][1]) * part,
                    corner[3][0] + (corner[2][0] - corner[3][0]) * part, corner[3][1] + (corner[2][1] - corner[3][1]) * part, 2, ui_fade(color, hot == GRAB_GROUND ? 0.45f : 0.22f));
        }
        for (int k = 0; k < 4; k++) ui_line(corner[k][0], corner[k][1], corner[(k + 1) & 3][0], corner[(k + 1) & 3][1], 2, color);
    }
    for (int i = 0; i < 3; i++) {
        if (!f.seen[i]) continue;
        const bool on = hot == (Grab)(GRAB_X + i);
        const uint32_t color = on ? HOT_COLOR : AXIS_COLORS[i];
        const float dx = (f.end[i][0] - f.x) / f.long_[i], dy = (f.end[i][1] - f.y) / f.long_[i];
        const float from = s->tool == TOOL_MOVE ? FREE : 8;
        ui_line(f.x + dx * from, f.y + dy * from, f.end[i][0], f.end[i][1], 6, EDGE_COLOR);
        if (s->tool == TOOL_SCALE) ui_fill((Rect){f.end[i][0] - 7.5f, f.end[i][1] - 7.5f, 15, 15}, EDGE_COLOR, 3.5f);
        ui_line(f.x + dx * from, f.y + dy * from, f.end[i][0], f.end[i][1], on ? 4.5f : 3.5f, color);
        if (s->tool == TOOL_MOVE) head(f.end[i][0], f.end[i][1], dx, dy, f.arm < 70 ? 11 : 15, color);
        else ui_fill((Rect){f.end[i][0] - 6.5f, f.end[i][1] - 6.5f, 13, 13}, color, 2.5f);
    }
    if (s->tool == TOOL_SCALE) {
        ui_fill((Rect){f.x - 7, f.y - 7, 14, 14}, UI_RGBA(0x14, 0x15, 0x18, 160), 3.5f);
        ui_fill((Rect){f.x - 6, f.y - 6, 12, 12}, hot == GRAB_ALL ? HOT_COLOR : UI_TEXT, 2.5f);
    }
}

void ed_handles_text(const Editor *e) {                    // the change, beside the mouse
    const Move *m = &e->scene.move;
    if (!m->grab || !m->text[0]) return;
    const Rect all = e->scene.shown;
    Rect r = {e->ui.x + 18, e->ui.y + 20, ui_width(FONT_TEXT, UI_SIZE, m->text) + 20, 24};
    r.x = fminf(r.x, all.x + all.w - r.w - 6), r.y = fminf(r.y, all.y + all.h - r.h - 6);
    ui_fill(r, UI_RGBA(0x14, 0x15, 0x18, 230), 5);
    ui_frame(r, UI_RGBA(255, 255, 255, 30), 5, 1);
    ui_text(r, m->text, UI_TEXT, UI_CENTRE);
}
