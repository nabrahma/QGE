// Moving, turning and scaling: with the handles, with G, R and S, and with the arrow keys. While something is held, the World is changed in every frame,
// always from where the things stood when it began: so nothing adds up, and Esc has a place to go back to. Letting go writes the
// scene as one step of undo. Handles are drawn by the interface over the picture: they keep their size and are never hidden.
#include "editor/ed.h"
#include <math.h>
#include <stdio.h>
#include <string.h>

#define RADIAN 0.017453293f
static const float RING = 0.86f, SQUARE_FROM = 0.26f, SQUARE_TO = 0.51f;                        // of the arm
static const float FREE = 10, NEAR = 8;                    // units on the screen. FREE: the middle belongs to the thing itself
static const float ON_EDGE = 0.17f;                        // under ten degrees a plane is seen from its edge
static const float LEAST = 0.05f;                          // metres, or times as large: the step for small things
// The numbers in here are those of the World, with y upwards. Whoever builds a room reads and types others, as in Blender: z is up, and y goes
// into the picture. So the axis 1 is called z, and the axis 2 is called y and points away from the eye, to where the World counts down.
static const char AXIS_NAMES[3] = {'x', 'z', 'y'};
static const int AS_READ[3] = {0, 2, 1};                   // x, y, z
static const uint32_t AXIS_COLORS[3] = {UI_RGB(0xE5605A), UI_RGB(0x5C9DF0), UI_RGB(0x63B56A)};
#define HOT_COLOR UI_RGB(0xF7E3B0)

static float dot(const float a[3], const float b[3]) { return a[0] * b[0] + a[1] * b[1] + a[2] * b[2]; }
static float round_to(float value, float step) { return step > 0 ? roundf(value / step) * step : value; }
static float tidy(float value) { return roundf(value * 1000) / 1000; }                          // millimetres: nobody wants 1.2499998 in a file
bool ed_snaps(const Editor *e) { return e->snap != ((ui_mods() & UI_CTRL) != 0); }              // Ctrl is the other way round, as long as it is held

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
    PropValue v = world_value(of, x, y, z);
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
    const float axes[3][3] = {{c_, 0, -s_}, {0, 1, 0}, {-s_, 0, -c_}};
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
        if (facing == 0) at[2] -= a;
        else at[0] += a;
        if (facing == 1) at[2] -= b;
        else at[1] += b;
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
    return grab == GRAB_Z && ed_over_chosen(e, w, t, x, y, &middle_x, &middle_y, &tall) && hypotf(x - middle_x, y - middle_y) < fmaxf(14, tall * 0.35f);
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

static void remember(Editor *e, const Frame *f, Tool how, uint32_t leader) {                     // who goes, and from where
    Move *m = &e->scene.move;
    const SceneTab *t = ed_scene(e);
    const World *w = e->scene.world;
    m->how = how;
    m->facing = ed_facing(e);
    memcpy(m->middle, f->at, sizeof m->middle);
    memcpy(m->axis, f->axis, sizeof m->axis);
    m->unit = f->unit;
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
        m->lean[i][0] = one->pitch, m->lean[i][1] = one->turn, m->lean[i][2] = one->roll;
        m->round[i] = w->bodies[index].turn;
        m->given[i] = one->given;
        m->low = fminf(m->low, m->at[i][1]);
    }
    m->text[0] = m->typed[0] = 0;
    m->turned = 0;
    m->still = true;
    m->by_keys = m->copied = false;
}

bool ed_grab(Editor *e, Grab grab, uint32_t leader, float height) {
    SceneView *s = &e->scene;
    Move *m = &s->move;
    Frame f;
    if (!current_frame(e, s->world, ed_scene(e), &f)) return false;
    remember(e, &f, grab == GRAB_RING ? TOOL_TURN : s->tool == TOOL_SCALE && grab != GRAB_GROUND ? TOOL_SCALE : TOOL_MOVE, leader);
    m->grab = grab;
    m->height = height;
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
    const float step = ed_snaps(e) ? e->snap_by : 0, *start = m->at[m->leader];
    float by[3] = {0};
    for (int k = 0; k < 3 && m->grab == GRAB_GROUND; k++) if (k != m->facing) by[k] = to[k] - m->from[k];
    if (m->grab != GRAB_GROUND) by[m->grab - GRAB_X] = m->grab == GRAB_Y ? m->from[0] - to[0] : to[0] - m->from[0];
    for (int k = 0; k < 3; k++)                            // onto the grid of the room: the one that is held, and the others as far
        if (by[k] != 0) by[k] = (step > 0 ? round_to(start[k] + by[k], step) : tidy(start[k] + by[k])) - start[k];
    for (uint32_t i = 0; i < m->count; i++) {
        float at[3];
        for (int k = 0; k < 3; k++) at[k] = fminf(fmaxf(m->at[i][k] + by[k], -WORLD_FAR), WORLD_FAR);
        set_place(e, s->world, m->ids[i], at);
    }
    by[2] = -by[2];
    for (int k = 0; k < 3; k++) say_axis(m->text, sizeof m->text, AXIS_NAMES[AS_READ[k]], by[AS_READ[k]]);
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
    const float step = ed_snaps(e) ? e->snap_turn : 0, start = m->count != 1 ? 0 : ed_side(e) ? -m->lean[0][2] : m->lean[0][1];     // a roll goes the other way round
    m->turned = m->turned + whole_turn(to - m->from[0] - m->turned);                             // more than half a turn is one, too
    float by = step > 0 ? round_to(start + m->turned, step) - start : roundf(m->turned * 10) / 10, sine, cosine;
    world_direction(by, &sine, &cosine);
    for (uint32_t i = 0; i < m->count; i++) {
        const float x = m->at[i][0] - m->middle[0], z = m->at[i][2] - m->middle[2], y = m->at[i][1] - m->middle[1];
        if (ed_side(e)) {
            const float to_there[3] = {tidy(m->middle[0] + x * cosine + y * sine), tidy(m->middle[1] + y * cosine - x * sine), m->at[i][2]};
            if (m->count > 1) set_place(e, s->world, m->ids[i], to_there);
            ed_set(s->world, m->ids[i], "roll", (double)tidy(whole_turn(m->lean[i][2] - by)), 0, 0);
            continue;
        }
        const float at[3] = {tidy(m->middle[0] + x * cosine + z * sine), m->at[i][1], tidy(m->middle[2] + z * cosine - x * sine)};
        if (m->count > 1) set_place(e, s->world, m->ids[i], at);
        ed_set(s->world, m->ids[i], "turn", (double)tidy(whole_turn(m->lean[i][1] + by)), 0, 0);
    }
    m->shown = by;
    m->still = by == 0;
    ed_text(m->text, sizeof m->text, "turn %+g\xC2\xB0", (double)tidy(by) + 0.0);               // + 0.0: nobody turns by -0
}

static float new_size(float was, float times, float step) { // a built-in shape is a metre large, so this is its size in metres
    if (step > 0 && was < step * 2) step = LEAST;
    return fmaxf(step > 0 ? round_to(was * times, step) : tidy(was * times), step > 0 ? step : 0.01f);
}
static float times_in_steps(float times, float step) { return fmaxf(step > 0 ? round_to(times, step) : roundf(times * 100) / 100, 0.01f); }

// So many times as large along each of the axes: those of the room, or its own. Several come nearer to each other or go apart along the
// room, and each has the axis of its own that lies closest.
static void scale_by(Editor *e, uint8_t axes, bool own, float times) {
    World *w = e->scene.world;
    const Move *m = &e->scene.move;
    for (uint32_t i = 0; i < m->count; i++) {
        float size[3], at[3];
        memcpy(size, m->scale[i], sizeof size);
        memcpy(at, m->at[i], sizeof at);
        const bool aside = !own && ((int)roundf(m->round[i] / 90) & 1) != 0;
        for (int k = 0; k < 3; k++) {
            if (!(axes >> k & 1)) continue;
            const float base = k == 1 ? m->low : m->middle[k];
            const int mine = k == 1 || !aside ? k : 2 - k;
            size[mine] = tidy(size[mine] * times);
            if (!own) at[k] = tidy(base + (at[k] - base) * times);
        }
        if (m->count > 1 && !own) set_place(e, w, m->ids[i], at);
        ed_set(w, m->ids[i], "scale", (double)size[0], (double)size[1], (double)size[2]);
    }
}

static void scale_all(Editor *e, float to) {
    Move *m = &e->scene.move;
    const bool all = m->grab == GRAB_ALL;
    float times = fmaxf(all ? 1 + to * 0.01f : fabsf(m->from[0]) > 1e-4f ? to / m->from[0] : 1, 0.01f);
    if (all || m->count > 1) {
        times = times_in_steps(times, ed_snaps(e) ? 0.1f : 0);
        scale_by(e, all ? 7 : (uint8_t)(1u << (m->grab - GRAB_X)), false, times);
        ed_text(m->text, sizeof m->text, "%.0f %%", (double)(times * 100));
    } else {
        float size[3];
        memcpy(size, m->scale[0], sizeof size);
        float *one = &size[m->grab - GRAB_X];
        *one = new_size(*one, times, ed_snaps(e) ? e->snap_by : 0);
        ed_set(e->scene.world, m->ids[0], "scale", (double)size[0], (double)size[1], (double)size[2]);
        ed_text(m->text, sizeof m->text, "%c %g", AXIS_NAMES[m->grab - GRAB_X], (double)tidy(*one));
    }
    m->still = times == 1;
}

void ed_grab_moves(Editor *e) {
    Move *m = &e->scene.move;
    float to[3];
    if (!measure(e, e->ui.x, e->ui.y, to)) return;                           // over the horizon: it stays where it was
    m->text[0] = 0;
    if (m->how == TOOL_TURN) turn_all(e, to[0]);
    else if (m->how == TOOL_SCALE) scale_all(e, to[0]);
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

static void forget_detours(Editor *e) {                    // X, and then Y after all: around X it is as it was, and the file needs no line for that
    static const char *const NAMES[4] = {"pitch", "turn", "roll", "scale"};
    World *w = e->scene.world;
    const Move *m = &e->scene.move;
    for (uint32_t i = 0; i < m->count; i++) {
        const Thing *t = world_thing(w, m->ids[i]);
        const bool same[4] = {t->pitch == m->lean[i][0], t->turn == m->lean[i][1], t->roll == m->lean[i][2], memcmp(t->scale, m->scale[i], sizeof t->scale) == 0};
        for (int k = 0; k < 4; k++) {
            const uint32_t prop = (uint32_t)prop_find(&THING_TABLE, NAMES[k], (uint32_t)strlen(NAMES[k]));
            if (same[k] && given_has(t->given, prop) && !given_has(m->given[i], prop)) world_reset(w, m->ids[i], prop);
        }
    }
}
void ed_grab_done(Editor *e) {
    SceneView *s = &e->scene;
    Move *m = &s->move;
    if (m->still && !m->copied) {                          // it came back to where it was: that is no change, and no line in the file
        ed_grab_back(e);
        return;
    }
    char name[ASSET_NAME + 16];
    whom(s->world, m->ids, m->count, name, sizeof name);
    if (m->copied) ed_copy(name, sizeof name, m->name);
    forget_detours(e);
    ed_scene_done(e, m->copied ? "duplicated %s" : m->how == TOOL_TURN ? "turned %s" : m->how == TOOL_SCALE ? "scaled %s" : "moved %s", name);
    m->grab = GRAB_NONE;
    m->turned = 0;
}
void ed_grab_back(Editor *e) {
    e->scene.move.grab = GRAB_NONE;
    e->scene.move.turned = 0;
    ed_scene_cancel(e);
}

// ---- G, R and S, as in Blender: what is chosen goes with the mouse, and no button is held ----
// X, Y and Z keep it on an axis of the room, or around it; the same again on its own one, and once more frees it. With Shift: on
// everything but that axis. A number is exactly that far.
bool ed_by_keys(const Editor *e) { return e->scene.hand == HAND_HOLD && e->scene.move.by_keys; }

static int first_axis(const Move *m) { return m->axes & 1 ? 0 : m->axes & 4 ? 2 : 1; }                // as one reads them
static int axes_of(const Move *m) { return (m->axes & 1) + (m->axes >> 1 & 1) + (m->axes >> 2 & 1); }

// Three directions of length 1. How a thing is turned, in the space of its parent: as placed() in room.c does it.
static void axes_of_lean(const float lean[3], float out[3][3]) {
    float sp, cp, st, ct, sr, cr;
    world_direction(lean[0], &sp, &cp), world_direction(lean[1], &st, &ct), world_direction(lean[2], &sr, &cr);
    const float axes[3][3] = {{ct * cr + st * sp * sr, cp * sr, ct * sp * sr - st * cr}, {st * sp * cr - ct * sr, cp * cr, st * sr + ct * sp * cr}, {st * cp, -sp, ct * cp}};
    memcpy(out, axes, sizeof axes);
}
static void axes_of_parent(const Editor *e, uint32_t index, float out[3][3]) {
    const Place3D space = room_space(e->scene.world, index, e->room.art);
    for (int k = 0; k < 3; k++) {
        const float way[3] = {space.m[k], space.m[4 + k], space.m[8 + k]}, far = sqrtf(dot(way, way));
        for (int i = 0; i < 3; i++) out[k][i] = far > 1e-6f ? way[i] / far : i == k;
    }
}
static void own_axes(const Editor *e, uint32_t i, float out[3][3]) { // of the thing ids[i] in the room, as it was turned when it began
    const Move *m = &e->scene.move;
    float outer[3][3], mine[3][3];
    axes_of_parent(e, world_index(e->scene.world, m->ids[i]), outer);
    axes_of_lean(m->lean[i], mine);
    for (int k = 0; k < 3; k++)
        for (int n = 0; n < 3; n++) out[k][n] = outer[0][n] * mine[k][0] + outer[1][n] * mine[k][1] + outer[2][n] * mine[k][2];
    for (int n = 0; n < 3; n++) out[2][n] = -out[2][n];    // it looks the other way, as in Blender
}
static void lock_axes(Editor *e) {                         // the ones that the mouse goes along
    static const float ROOM[3][3] = {{1, 0, 0}, {0, 1, 0}, {0, 0, -1}};
    Move *m = &e->scene.move;
    if (m->lock == LOCK_OWN) own_axes(e, m->leader, m->axis);
    else memcpy(m->axis, ROOM, sizeof ROOM);
    if (m->lock == LOCK_NONE && m->how == TOOL_TURN) m->axis[2][2] = 1;    // nobody said y: on the wall it is what the inspector calls roll
}

static void around(const float way[3], const float axis[3], float degrees, float out[3]) {
    float sine, cosine;
    world_direction(degrees, &sine, &cosine);
    const float along = dot(axis, way) * (1 - cosine);
    for (int i = 0; i < 3; i++) {
        const int a = (i + 1) % 3, b = (i + 2) % 3;
        out[i] = way[i] * cosine + (axis[a] * way[b] - axis[b] * way[a]) * sine + axis[i] * along;
    }
}

// Pitch, turn or roll alone, whenever one of them goes around this axis: 0 to 2, or -1. The turn first, for the rules know no other.
static int lean_around(const Editor *e, uint32_t i, const float axis[3], float inside[3], float *sign) {
    float outer[3][3], mine[3][3], sine, cosine;
    const float *lean = e->scene.move.lean[i];
    axes_of_parent(e, world_index(e->scene.world, e->scene.move.ids[i]), outer);
    for (int k = 0; k < 3; k++) inside[k] = dot(axis, outer[k]);
    axes_of_lean(lean, mine);
    world_direction(lean[1], &sine, &cosine);
    const float ways[3][3] = {{cosine, 0, -sine}, {0, 1, 0}, {mine[2][0], mine[2][1], mine[2][2]}};
    static const int ORDER[3] = {1, 0, 2};
    for (int n = 0; n < 3; n++) {
        const float same = dot(inside, ways[ORDER[n]]);
        *sign = same < 0 ? -1.0f : 1.0f;
        if (fabsf(same) > 0.999999f) return ORDER[n];      // less than a tenth of a degree beside it: more could be seen
    }
    return -1;
}
// The three numbers for a thing whose axes point there. There are always two answers, and the body on the ground only knows the turn: so
// it is the one that changes this least.
static void lean_of_axes(float axes[3][3], float was, float out[3]) {
    const float sine = fminf(fmaxf(-axes[2][1], -1), 1);
    if (fabsf(sine) > 0.99999f) {                          // it looks straight up or down: then turn and roll go around the same line
        out[0] = sine > 0 ? 90 : -90, out[1] = was;
        out[2] = sine > 0 ? was - world_turn_to(axes[1][0], axes[0][0]) : world_turn_to(-axes[1][0], axes[0][0]) - was;
        return;
    }
    const float pitch = asinf(sine) / RADIAN, turn = world_turn_to(axes[2][0], axes[2][2]), roll = world_turn_to(axes[0][1], axes[1][1]);
    const bool other = fabsf(whole_turn(turn + 180 - was)) < fabsf(whole_turn(turn - was));
    out[0] = other ? 180 - pitch : pitch, out[1] = other ? turn + 180 : turn, out[2] = other ? roll + 180 : roll;
}
static void turn_one(Editor *e, uint32_t i, const float axis[3], float by) {
    static const char *const NAMES[3] = {"pitch", "turn", "roll"};
    World *w = e->scene.world;
    const Move *m = &e->scene.move;
    float inside[3], sign, to[3];
    const int alone = lean_around(e, i, axis, inside, &sign);
    memcpy(to, m->lean[i], sizeof to);
    if (alone >= 0) to[alone] += sign * by;
    else if (by != 0) {
        float mine[3][3], turned[3][3];
        axes_of_lean(m->lean[i], mine);
        for (int k = 0; k < 3; k++) around(mine[k], inside, by, turned[k]);
        lean_of_axes(turned, m->lean[i][1], to);
    }
    const Thing *t = world_thing(w, m->ids[i]);
    const float now[3] = {t->pitch, t->turn, t->roll};
    for (int k = 0; k < 3; k++) {                          // what is as it was needs no line in the file
        const float value = to[k] == m->lean[i][k] ? to[k] : tidy(whole_turn(to[k]));
        if (value != now[k]) ed_set(w, m->ids[i], NAMES[k], (double)value, 0, 0);
    }
}

// ---- how far the mouse means ----
static bool on_plane(const float from[3], const float way[3], const float at[3], const float normal[3], float out[3]) {
    const float down = dot(way, normal), far = fabsf(down) > 1e-4f ? ((at[0] - from[0]) * normal[0] + (at[1] - from[1]) * normal[1] + (at[2] - from[2]) * normal[2]) / down : -1;
    if (!(far > 0) || far > 4 * WORLD_FAR) return false;
    for (int k = 0; k < 3; k++) out[k] = from[k] + way[k] * far;
    return true;
}
// Metres along each axis. The middle goes to where the mouse would be, had it taken hold of it there: on its axis, or on the plane of two.
static bool metres(const Editor *e, float out[3]) {
    const Move *m = &e->scene.move;
    const float x = m->spot[0] + m->gone[0], y = m->spot[1] + m->gone[1];
    float from[3], way[3], look[3], at[3];
    ed_view_ray(e, m->spot[0], m->spot[1], from, look);
    ed_view_ray(e, x, y, from, way);
    out[0] = out[1] = out[2] = 0;
    if (axes_of(m) == 1) {
        const int k = first_axis(m);
        if (fabsf(dot(m->axis[k], look)) > 0.985f) {       // it points at the eye: up is away
            out[k] = m->gone[1] * m->unit * (dot(m->axis[k], look) > 0 ? -1.0f : 1.0f);
            return true;
        }
        if (!along_axis(from, way, m->middle, m->axis[k], &out[k])) return false;
        for (int n = 0; n < 3; n++) at[n] = m->middle[n] + m->axis[k][n] * out[k];
        float there[2];
        return ed_view_spot(e, at, &there[0], &there[1]);  // over the horizon it would come back from behind
    }
    const float *across = m->axis[m->axes & 1 ? m->axes & 2 ? 2 : 1 : 0];
    if (!on_plane(from, way, m->middle, fabsf(dot(across, look)) < ON_EDGE ? look : across, at)) return false;                   // a plane that is seen from its edge has no places: then as far as it goes on the screen
    for (int k = 0; k < 3; k++) at[k] -= m->middle[k];
    for (int k = 0; k < 3; k++) out[k] = m->axes >> k & 1 ? dot(at, m->axis[k]) : 0;
    return true;
}
static uint8_t free_axes(const Editor *e) {                // the ground, the wall of a side room, or what one looks at along an axis; at the height of the eyes that is a line, and an upright plane does it
    const Move *m = &e->scene.move;
    float from[3], way[3];
    if (m->how == TOOL_SCALE) return 7;
    ed_view_ray(e, m->spot[0], m->spot[1], from, way);
    int across = m->facing;
    if (m->how == TOOL_TURN) return (uint8_t)(1u << across);
    if (fabsf(way[across]) < ON_EDGE)
        for (int k = 0; k < 3; k++) if (fabsf(way[k]) > fabsf(way[across])) across = k;
    return (uint8_t)(7 & ~(1u << across));
}

// ---- what is written beside the mouse ----
static void say_which(char *text, size_t cap, const Move *m) {       // "own x, y "
    text[0] = 0;
    if (m->lock == LOCK_NONE) return;
    if (m->lock == LOCK_OWN) ed_copy(text, cap, "own ");
    for (int k = 0, said = 0; k < 3; k++) {
        const size_t n = strlen(text);
        if (m->axes >> AS_READ[k] & 1) snprintf(text + n, cap - n, "%s%c", said++ ? ", " : "", AXIS_NAMES[AS_READ[k]]);
    }
    const size_t n = strlen(text);
    snprintf(text + n, cap - n, " ");
}

static void move_by_keys(Editor *e, bool typed, float number) {
    World *w = e->scene.world;
    Move *m = &e->scene.move;
    float by[3] = {0};
    if (typed) by[first_axis(m)] = number;
    else if (!metres(e, by)) return;
    const float step = typed || !ed_snaps(e) ? 0 : ui_mods() & UI_SHIFT ? e->snap_by / 10 : e->snap_by;
    m->still = true;
    for (int k = 0; k < 3; k++) {                          // onto the grid of the room, as with the handles
        const float *axis = m->axis[k], start = fmaxf(fmaxf(fabsf(axis[0]), fabsf(axis[1])), fabsf(axis[2])) > 0.99999f ? dot(m->at[m->leader], axis) : 0;
        if (!typed && by[k] != 0) by[k] = (step > 0 ? round_to(start + by[k], step) : tidy(start + by[k])) - start;
        if (fabsf(by[k]) < 0.0005f) by[k] = 0;
        m->still = m->still && by[k] == 0;
    }
    for (uint32_t i = 0; i < m->count; i++) {
        float axes[3][3], at[3];
        memcpy(axes, m->axis, sizeof axes);
        if (m->lock == LOCK_OWN) own_axes(e, i, axes);
        for (int n = 0; n < 3; n++) {
            const float far = axes[0][n] * by[0] + axes[1][n] * by[1] + axes[2][n] * by[2];
            at[n] = fabsf(far) < 0.0005f ? m->at[i][n] : fminf(fmaxf(tidy(m->at[i][n] + far), -WORLD_FAR), WORLD_FAR);
        }
        set_place(e, w, m->ids[i], at);
    }
    m->text[0] = 0;
    if (typed) {                                           // one number is for one axis
        ed_text(m->text, sizeof m->text, "%s%c ", m->lock == LOCK_OWN ? "own " : "", AXIS_NAMES[first_axis(m)]);
        return;
    }
    for (int k = 0; k < 3; k++) say_axis(m->text, sizeof m->text, AXIS_NAMES[AS_READ[k]], by[AS_READ[k]]);
    if (m->still) say_which(m->text, sizeof m->text, m), ed_join(m->text, sizeof m->text, m->text, "+0", "");
    else if (m->lock == LOCK_OWN) {
        char all[sizeof m->text];
        ed_copy(all, sizeof all, m->text);
        ed_join(m->text, sizeof m->text, "own ", all, "");
    }
}

static void turn_by_keys(Editor *e, bool typed, float number) {
    World *w = e->scene.world;
    Move *m = &e->scene.move;
    const int k = first_axis(m);
    float by = number, from[3], look[3], inside[3], sign;
    if (!typed) {
        const float x = m->start[0] + m->gone[0] - m->spot[0], y = m->start[1] + m->gone[1] - m->spot[1];
        if (hypotf(x, y) >= 4) {                           // on the middle itself every direction is as good
            const float now = world_turn_to(-y, x);        // against the clock, as seen
            if (m->from[1] == 0) m->from[0] = now - m->turned, m->from[1] = 1;
            m->turned += whole_turn(now - m->from[0] - m->turned);
        }
        ed_view_ray(e, m->spot[0], m->spot[1], from, look);
        by = dot(m->axis[k], look) > 0 ? -m->turned : m->turned;
        const bool fine = (ui_mods() & UI_SHIFT) != 0;
        const float step = !ed_snaps(e) ? 0 : fine ? 1 : e->snap_turn;
        const int alone = m->count == 1 ? lean_around(e, 0, m->axis[k], inside, &sign) : -1;
        const float start = alone >= 0 ? sign * m->lean[0][alone] : 0;                           // one thing comes to whole steps itself
        by = step > 0 ? round_to(start + by, step) - start : fine ? roundf(by * 100) / 100 : roundf(by * 10) / 10;
    }
    for (uint32_t i = 0; i < m->count; i++) {
        float axes[3][3], way[3], to[3];
        memcpy(axes, m->axis, sizeof axes);
        if (m->lock == LOCK_OWN) own_axes(e, i, axes);
        if (m->count > 1) {                                // around their middle
            for (int n = 0; n < 3; n++) way[n] = m->at[i][n] - m->middle[n];
            around(way, axes[k], by, to);
            for (int n = 0; n < 3; n++) to[n] = fabsf(to[n] - way[n]) < 0.0005f ? m->at[i][n] : tidy(m->middle[n] + to[n]);
            set_place(e, w, m->ids[i], to);
        }
        turn_one(e, i, axes[k], by);
    }
    m->still = by == 0;
    say_which(m->text, sizeof m->text, m);
    if (m->lock == LOCK_NONE) ed_copy(m->text, sizeof m->text, "turn ");
    const size_t n = strlen(m->text);
    if (!typed) snprintf(m->text + n, sizeof m->text - n, "%+g\xC2\xB0", (double)tidy(by) + 0.0);
}

static void scale_by_keys(Editor *e, bool typed, float number) {
    World *w = e->scene.world;
    Move *m = &e->scene.move;
    const float far = hypotf(m->start[0] + m->gone[0] - m->spot[0], m->start[1] + m->gone[1] - m->spot[1]), was = hypotf(m->start[0] - m->spot[0], m->start[1] - m->spot[1]);
    float times = fmaxf(typed ? number : 1 + (far - was) / fmaxf(was, 30), 0.01f);               // who begins on the middle itself has some way to go
    const float fine = ui_mods() & UI_SHIFT ? 0.1f : 1;
    const bool own = m->lock == LOCK_OWN;
    char text[24];
    if (m->count == 1 && axes_of(m) == 1 && !typed) {      // then its size in metres is more than how many times
        float size[3];
        const int k = first_axis(m);
        memcpy(size, m->scale[0], sizeof size);
        size[k] = new_size(size[k], times, ed_snaps(e) ? e->snap_by * fine : 0);
        ed_set(w, m->ids[0], "scale", (double)size[0], (double)size[1], (double)size[2]);
        m->still = size[k] == m->scale[0][k];
        ed_text(m->text, sizeof m->text, "%c %g", AXIS_NAMES[k], (double)tidy(size[k]));
        return;
    }
    if (!typed) times = times_in_steps(times, ed_snaps(e) ? 0.1f * fine : 0);
    scale_by(e, m->axes, own, times);
    m->still = times == 1;
    say_which(m->text, sizeof m->text, m);
    if (m->count == 1 && own) memmove(m->text, m->text + 4, strlen(m->text + 4) + 1);            // one thing has no other axes to be scaled along
    ed_text(text, sizeof text, "%g %%", (double)(roundf(times * 1000) / 10));
    if (!typed) ed_join(m->text, sizeof m->text, m->text, text, "");
}

static void follow(Editor *e) {                            // to where the mouse is now, or as far as the number says
    Move *m = &e->scene.move;
    const bool typed = m->typed[0] != 0;
    float number = m->how == TOOL_SCALE ? 1 : 0;           // "-" or "." alone is none yet, and then nothing is other than before
    const char *at = m->typed;
    if (typed) text_number(&at, at + strlen(at), &number);
    if (m->how == TOOL_TURN) turn_by_keys(e, typed, number);
    else if (m->how == TOOL_SCALE) scale_by_keys(e, typed, number);
    else move_by_keys(e, typed, number);
    if (!typed) return;
    char text[24];
    ed_text(text, sizeof text, m->how == TOOL_SCALE ? "\xC3\x97 %s|" : m->how == TOOL_TURN ? "%s|\xC2\xB0" : "%s| m", m->typed);
    ed_join(m->text, sizeof m->text, m->text, text, "");
}

// ---- beginning, the keys on the way, and the end ----
static bool start_by_keys(Editor *e, Tool how, bool copy) {
    SceneView *s = &e->scene;
    Move *m = &s->move;
    const SceneTab *t = ed_scene(e);
    char name[sizeof m->name] = "";
    Frame f;
    ed_view_still(e);
    if (!current_frame(e, s->world, t, &f)) return false;  // behind the eye
    if (copy && !ed_copies(e, name, sizeof name)) return true;       // and that was said
    if (!copy) ed_scene_begin(e);
    remember(e, &f, how, 0);
    m->grab = GRAB_ALL;
    m->by_keys = true, m->by_handle = false;
    m->copied = copy, ed_copy(m->name, sizeof m->name, name);
    m->spot[0] = f.x, m->spot[1] = f.y;
    m->start[0] = m->mouse[0] = e->ui.x, m->start[1] = m->mouse[1] = e->ui.y;
    m->gone[0] = m->gone[1] = 0;
    m->from[1] = 0;                                        // no direction yet, see turn_by_keys
    m->lock = LOCK_NONE;
    lock_axes(e);
    m->axes = free_axes(e);
    s->hand = HAND_HOLD;
    s->hot = GRAB_NONE;
    follow(e);
    return true;
}

static void give_up(Editor *e) {
    SceneView *s = &e->scene;
    const bool copied = s->move.copied;
    char name[sizeof s->move.name], text[MESSAGE_BYTES];
    ed_grab_back(e);
    s->hand = HAND_FREE;
    if (!copied) return;
    const uint32_t said = e->status_count;                 // as in Blender: the move is given up, and not the copy
    if (!ed_copies(e, name, sizeof name)) return;
    const bool called = e->status_count != said;
    if (!ed_scene_done(e, "duplicated %s", name) || called) return;
    ed_text(text, sizeof text, "Duplicated %s. The copy lies exactly where the first one is", name);
    ed_status(e, SAY_NOTE, text);
}
static void settle_down(Editor *e) {
    follow(e);
    e->scene.hand = HAND_FREE;
    ed_grab_done(e);
}

static void lock_to(Editor *e, int k, bool all_others) {
    Move *m = &e->scene.move;
    const uint8_t axes = (uint8_t)(all_others && m->how != TOOL_TURN ? 7 & ~(1u << k) : 1u << k);
    const bool only_own = m->how == TOOL_SCALE && m->count == 1;     // a size is always along the thing itself
    if (m->lock == LOCK_NONE || m->axes != axes) m->lock = only_own ? LOCK_OWN : LOCK_ROOM, m->axes = axes;
    else if (m->lock == LOCK_ROOM) m->lock = LOCK_OWN;
    else m->lock = LOCK_NONE, m->axes = free_axes(e);
    lock_axes(e);
}
static void lock_to_way(Editor *e) {                       // the middle button: the axis along which the mouse went
    Move *m = &e->scene.move;
    float best = 0;
    int axis = -1;
    if (m->how == TOOL_TURN) return;
    for (int k = 0; k < 3; k++) {
        float at[3], x, y;
        for (int n = 0; n < 3; n++) at[n] = m->middle[n] + (n == k ? 60 * m->unit : 0);
        if (!ed_view_spot(e, at, &x, &y)) continue;
        const float dx = x - m->spot[0], dy = y - m->spot[1], far = hypotf(dx, dy);
        if (far < 8) continue;                             // it points at the eye
        const float same = fabsf(dx * m->gone[0] + dy * m->gone[1]) / far;
        if (same > best) best = same, axis = k;
    }
    if (hypotf(m->gone[0], m->gone[1]) < 4 || (m->lock != LOCK_NONE && axis >= 0 && m->axes == 1u << axis)) axis = -1;
    m->lock = LOCK_NONE;
    if (axis >= 0) lock_to(e, axis, false);
    else m->axes = free_axes(e), lock_axes(e);
}

static void type_number(Move *m, uint16_t key) {
    const size_t n = strlen(m->typed);
    if (key == ',') key = '.';
    if (key == '-') {                                      // wherever one is in the number
        if (m->how == TOOL_SCALE) return;                  // there is nothing smaller than nothing
        if (n && m->typed[0] == '-') memmove(m->typed, m->typed + 1, n);
        else if (n + 1 < sizeof m->typed) memmove(m->typed + 1, m->typed, n + 1), m->typed[0] = '-';
        return;
    }
    if (n + 1 >= sizeof m->typed || (key == '.' && strchr(m->typed, '.'))) return;
    m->typed[n] = (char)key, m->typed[n + 1] = 0;
}

static bool key_on_the_way(Editor *e, const UiEvent *v) {  // false: somebody else may have it
    SceneView *s = &e->scene;
    Move *m = &s->move;
    const uint16_t key = v->keypad ? (uint16_t)(uint8_t)v->keypad : v->key;
    const bool shift = (v->mods & UI_SHIFT) != 0;
    if (key >= UK_F1 && key <= UK_F12) return false;       // F5 plays the room as one sees it
    if (v->mods & UI_CTRL) return key == 'z' || key == 'y';                                      // Ctrl+S saves it so. Nothing is there to be undone yet
    if (v->mods & UI_ALT || (v->repeat && key != UK_BACKSPACE)) return true;
    static const struct { char key; Tool how; } HOW[] = {{'g', TOOL_MOVE}, {'r', TOOL_TURN}, {'s', TOOL_SCALE}};
    for (int i = 0; i < 3; i++) {
        if (key != HOW[i].key || shift || m->how == HOW[i].how) continue;
        const bool copied = m->copied;                     // from the beginning, and the other way
        ed_grab_back(e);
        s->hand = HAND_FREE;
        start_by_keys(e, HOW[i].how, copied);
        return true;
    }
    if (key >= 'x' && key <= 'z') lock_to(e, AS_READ[key - 'x'], shift);
    else if (key == 'c' && !shift) m->lock = LOCK_NONE, m->axes = free_axes(e), lock_axes(e);
    else if ((key >= '0' && key <= '9' && !shift) || key == '.' || key == ',' || key == '-') type_number(m, key);
    else if (key == UK_BACKSPACE && m->typed[0]) m->typed[strlen(m->typed) - 1] = 0;
    else if ((key == UK_TAB && shift) || (key == 'n' && !shift)) e->snap = !e->snap;
    else if (key == UK_ENTER || key == ' ') settle_down(e);
    else if (key == UK_ESCAPE) give_up(e);
    return true;
}
static void hear(Editor *e, uint32_t from, bool buttons) {
    for (uint32_t i = from; i < e->ui.count && ed_by_keys(e); i++) {
        UiEvent *v = &e->events[i];
        if (v->used) continue;
        if (v->kind == UI_KEY) v->used = key_on_the_way(e, v);
        else if (v->kind == UI_TYPED || v->kind == UI_WHEEL) v->used = true;
        else if (v->kind != UI_BUTTON || !buttons) continue;
        else if (v->button == 1) settle_down(e);
        else if (v->button == 2) give_up(e);
        else if (v->button == 3) lock_to_way(e);
    }
}

void ed_grab_by_keys(Editor *e, Tool how, bool copy, uint32_t next) {
    const SceneTab *t = ed_scene(e);
    if (!t->chosen_count) { ed_status(e, SAY_NOTE, copy ? "Choose something first, then Shift+D makes another one" : "Choose something first, then G moves it, R turns it and S scales it"); return; }
    if (!start_by_keys(e, how, copy)) {
        if (copy) ed_duplicate(e);
        else ed_status(e, SAY_NOTE, "What is chosen lies behind you. F shows it");
        return;
    }
    hear(e, next, false);
    if (ed_by_keys(e)) follow(e);
}

void ed_grab_frame(Editor *e) {
    SceneView *s = &e->scene;
    Move *m = &s->move;
    if (!ed_by_keys(e) || !ed_scene_world(e) || !ed_by_keys(e) || !s->visible) return;           // the text may have become another one, and then nothing is held
    if (e->ask || e->palette || ui_wants_keys()) { ed_scene_settle(e); return; }
    ui_take_mouse();
    const float part = ui_mods() & UI_SHIFT ? 0.1f : 1;    // with Shift the hand is ten times as fine
    m->gone[0] += (e->ui.x - m->mouse[0]) * part, m->gone[1] += (e->ui.y - m->mouse[1]) * part;
    m->mouse[0] = e->ui.x, m->mouse[1] = e->ui.y;
    ed_view_spot(e, m->middle, &m->spot[0], &m->spot[1]);  // the window may have another size
    hear(e, 0, true);
    if (ed_by_keys(e)) follow(e);
}

// The axes that it is kept on, right through the room. Its own ones for each, as long as one can tell them apart.
void ed_grab_lines(Editor *e) {
    const Move *m = &e->scene.move;
    if (!ed_by_keys(e) || m->lock == LOCK_NONE) return;
    const uint32_t count = m->lock == LOCK_OWN ? m->count < 24 ? m->count : 24 : 1;
    for (uint32_t i = 0; i < count; i++) {
        float axes[3][3];
        const float *at = m->lock == LOCK_OWN ? m->at[i] : m->middle;
        memcpy(axes, m->axis, sizeof axes);
        if (m->lock == LOCK_OWN) own_axes(e, i, axes);
        for (int k = 0; k < 3; k++) {
            float from[3], to[3];
            if (!(m->axes >> k & 1)) continue;
            for (int n = 0; n < 3; n++) from[n] = at[n] - axes[k][n] * WORLD_FAR, to[n] = at[n] + axes[k][n] * WORLD_FAR;
            add3d_line(&e->room.list, from, to, ui_fade(AXIS_COLORS[k], 0.45f), 1.6f * e->scale, true);
            add3d_line(&e->room.list, from, to, AXIS_COLORS[k], 1.6f * e->scale, false);
        }
    }
}

void ed_grab_draw(Editor *e) {
    const Move *m = &e->scene.move;
    const Rect all = e->scene.shown;
    const float x = m->spot[0], y = m->spot[1], dx = e->ui.x - x, dy = e->ui.y - y, far = hypotf(dx, dy);
    if (m->how != TOOL_MOVE && !m->typed[0]) {
        const float seen = all.w + all.h;                  // of a thing far outside only this much: the whole way can be a million dots long
        for (float back = far > seen ? seen : far - 8; back > 6; back -= 11) {
            const float at = far - back, end = far - fmaxf(back - 6, 6);
            ui_line(x + dx * at / far, y + dy * at / far, x + dx * end / far, y + dy * end / far, 3.5f, UI_RGBA(0x14, 0x15, 0x18, 120));
            ui_line(x + dx * at / far, y + dy * at / far, x + dx * end / far, y + dy * end / far, 1.6f, HOT_COLOR);
        }
    }
    ui_fill((Rect){x - 5, y - 5, 10, 10}, UI_RGBA(0x14, 0x15, 0x18, 160), 5);
    ui_fill((Rect){x - 3.5f, y - 3.5f, 7, 7}, HOT_COLOR, 3.5f);
    static const char *const WAYS[TOOL_LAND][2] = {
        [TOOL_MOVE] = {"X, Y, Z: only along that axis. With Shift: all but that. A number: exactly so far. Click: done. Right click: back", "X, Y, Z: along an axis. Click: done. Right click: back"},
        [TOOL_TURN] = {"X, Y, Z: around that axis. A number: exactly so many degrees. Click: done. Right click: back", "X, Y, Z: around an axis. Click: done. Right click: back"},
        [TOOL_SCALE] = {"X, Y, Z: only along that axis. With Shift: all but that. A number: so many times. Click: done. Right click: back", "X, Y, Z: along an axis. Click: done. Right click: back"}};
    const char *text = WAYS[m->how][0];
    if (ui_width(FONT_TEXT, 12, text) + 40 > all.w) text = WAYS[m->how][1];
    if (ui_width(FONT_TEXT, 12, text) + 40 > all.w) return;
    const Rect r = {all.x + 12, all.y + all.h - 32, ui_width(FONT_TEXT, 12, text) + 16, 20};
    ui_fill(r, UI_RGBA(0x14, 0x15, 0x18, 210), 4);
    ui_text_font(r, FONT_TEXT, 12, text, UI_TEXT, UI_CENTRE);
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
        const uint32_t color = hot == GRAB_RING ? HOT_COLOR : AXIS_COLORS[w->scene.side ? 2 : 1];      // that of the axis it goes around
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
        const uint32_t color = hot == GRAB_GROUND ? HOT_COLOR : AXIS_COLORS[ed_facing(e)];              // that of the axis it stays at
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
