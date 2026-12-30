// The picture of the scene: its camera, what lies over it, and what the mouse does in it. It is drawn by the code that draws the
// game, from the World of ed_scene.c. Everything on top is lines in the same list, or widgets over the hole in the interface.
#include "editor/ed.h"
#include <math.h>
#include <stdio.h>
#include <string.h>

#define RADIAN 0.017453293f
static const char FLY_KEYS[] = "wsadeq";                   // forwards, back, left, right, up, down
static const float TURN_PER_UNIT = 0.4f * RADIAN;          // of the mouse. This, the steps and the keys are Blender's: whoever builds rooms knows them already
static const float ZOOM_STEP = 1.2f, TURN_STEP = 15 * RADIAN, PUSH_STEP = 32, GLIDE = 0.2f;     // GLIDE: seconds
static const float ANGLE = 35 * RADIAN;                    // of a view that nobody gave another one
enum { ICON_SIZE = 24, BAR = 34, MAX_HITS = 32 };

// The views along an axis. The room stands upright in all of them.
static const struct { float turn, tilt; const char *name; ViewFrom other; int axis; } AXES[VIEW_COUNT] = {
    [VIEW_ABOVE] = {0, 90, "From above", VIEW_BELOW, 1}, [VIEW_BELOW] = {0, -90, "From below", VIEW_ABOVE, 1},
    [VIEW_FRONT] = {0, 0, "From the front", VIEW_BACK, 2}, [VIEW_BACK] = {180, 0, "From behind", VIEW_FRONT, 2},
    [VIEW_RIGHT] = {90, 0, "From the right", VIEW_LEFT, 0}, [VIEW_LEFT] = {-90, 0, "From the left", VIEW_RIGHT, 0},
};
static ViewFrom usual_axis(const Editor *e) { return ed_side(e) ? VIEW_FRONT : VIEW_ABOVE; }    // where the plan of a room is seen from

// ---- vectors ----
static float dot(const float a[3], const float b[3]) { return a[0] * b[0] + a[1] * b[1] + a[2] * b[2]; }
static void along(float out[3], const float from[3], const float way[3], float far) {
    for (int i = 0; i < 3; i++) out[i] = from[i] + way[i] * far;
}
static void axes(const Camera3D *c, float right[3], float up[3], float back[3]) {        // of the picture; back: from what it looks at to the eye
    const float st = sinf(c->turn), ct = cosf(c->turn), sp = sinf(c->tilt), cp = cosf(c->tilt);
    right[0] = ct, right[1] = 0, right[2] = -st;
    up[0] = -st * sp, up[1] = cp, up[2] = -ct * sp;
    back[0] = st * cp, back[1] = sp, back[2] = ct * cp;
}
void ed_view_ray(const Editor *e, float x, float y, float from[3], float way[3]) {
    const SceneView *s = &e->scene;
    camera3d_ray(&s->seen, x * e->scale - s->pixels_x, y * e->scale - s->pixels_y, (float)s->width, (float)s->height, from, way);
}
bool ed_on_ground(const float from[3], const float way[3], float height, float out[3]) {
    const float far = fabsf(way[1]) > 1e-5f ? (height - from[1]) / way[1] : -1;
    if (!(far > 0) || far > 4 * WORLD_FAR) return false;
    along(out, from, way, far);
    return true;
}
bool ed_view_spot(const Editor *e, const float at[3], float *x, float *y) {
    const SceneView *s = &e->scene;
    if (!camera3d_pixel(&s->seen, at, (float)s->width, (float)s->height, x, y)) return false;
    *x = (*x + s->pixels_x) / e->scale, *y = (*y + s->pixels_y) / e->scale;
    return true;
}

bool ed_on_facing(const float from[3], const float way[3], int facing, float level, float out[3]) {
    const float far = fabsf(way[facing]) > 1e-4f ? (level - from[facing]) / way[facing] : -1;
    if (!(far > 0) || far > 4 * WORLD_FAR) return false;
    along(out, from, way, far);
    return true;
}
int ed_facing(const Editor *e) {
    const SceneTab *t = e->tabs[e->tab].scene;
    return t && t->from >= VIEW_ABOVE ? AXES[t->from].axis : ed_side(e) ? 2 : 1;
}

// ---- the camera ----
static float high_of(const Camera3D *c) { return c->angle > 0 ? 2 * c->distance * tanf(c->angle * 0.5f) : c->height; }          // metres from the lower to the upper edge, where it looks
static void make_flat(Camera3D *c) { c->height = high_of(c), c->angle = 0; }
static void make_deep(Camera3D *c, float angle) {          // what it looks at stays as large
    if (c->angle <= 0) c->distance = c->height / (2 * tanf(angle * 0.5f)), c->angle = angle;
}
static float metres_per_unit(const Editor *e) {            // where it looks
    return high_of(&e->scene.seen) / fmaxf(e->scene.shown.h, 1);
}

// A thing that is nothing but a mark on the ground: then the mark is what one sees and clicks.
static bool only_mark(const Thing *t) { return t->mark != SIGN_NONE && !t->model[0] && !t->sprite[0] && t->mark_radius > 0 && (t->mark_color & 255) != 0; }

static void box_of(const Editor *e, const World *w, uint32_t i, Place3D *place, float low[3], float high[3]) {                // around what one sees of it
    if (room_box(w, i, e->room.art, place, low, high)) return;
    if (only_mark(&w->things[i])) {                        // as room.c lays it down: the scale does not change it
        const Thing *t = &w->things[i];
        const float half = t->mark == SIGN_ARC ? t->mark_open * 0.5f * RADIAN : 180 * RADIAN;      // to each side of where it looks
        const float far = t->mark_radius;
        if (w->scene.side) {                               // there it stands upright
            *place = place3d((const float[3]){place->m[3], place->m[7] + w->bodies[i].half_z + w->bodies[i].radius, place->m[11]}, 0, (const float[3]){1, 1, 1});
            low[0] = low[1] = -far, high[0] = high[1] = far, low[2] = 0, high[2] = 0.02f;
            return;
        }
        const float wide = t->mark == SIGN_LINE ? t->mark_width * 0.5f : half < 90 * RADIAN ? far * sinf(half) : far;
        *place = place3d((const float[3]){place->m[3], place->m[7], place->m[11]}, world_place(w, i, 1).turn * RADIAN, (const float[3]){1, 1, 1});
        low[0] = -wide, low[1] = 0, low[2] = t->mark == SIGN_LINE ? 0 : fminf(far * cosf(half), 0);
        high[0] = wide, high[1] = 0.02f, high[2] = far;
        return;
    }
    Place p = world_place(w, i, 1);                        // nothing: then its shape on the ground, or a small cube where it would be drawn
    const Thing *t = &w->things[i];
    if (t->shape == SHAPE_NONE) p.at[0] = place->m[3], p.at[1] = place->m[7], p.at[2] = place->m[11];
    const float round = t->shape == SHAPE_CIRCLE ? t->radius : 0.25f;
    *place = place3d(p.at, p.turn * RADIAN, p.scale);
    low[0] = t->shape == SHAPE_BOX ? t->size[0] * -0.5f : -round, low[1] = 0, low[2] = t->shape == SHAPE_BOX ? t->size[2] * -0.5f : -round;
    high[0] = -low[0], high[1] = t->shape == SHAPE_BOX ? t->size[1] : t->kind[0] ? 1.7f / fmaxf(p.scale[1], 0.01f) : 0.5f, high[2] = -low[2];
}
static void corner_of(const Place3D *place, const float low[3], const float high[3], int n, float out[3]) {
    place3d_point(place, (const float[3]){n & 1 ? high[0] : low[0], n & 2 ? high[1] : low[1], n & 4 ? high[2] : low[2]}, out);
}

static bool bounds(const Editor *e, const World *w, const SceneTab *t, float low[3], float high[3]) {         // of the chosen things, or of all
    for (int k = 0; k < 3; k++) low[k] = 1e9f, high[k] = -1e9f;
    if (w->scene.side && w->land.w && !t->chosen_count) {  // the land, and what stands far behind it does not count
        low[0] = (float)w->land.x, low[1] = (float)w->land.y, high[0] = low[0] + (float)w->land.w, high[1] = low[1] + (float)w->land.h, low[2] = high[2] = 0;
        return true;
    }
    for (uint32_t i = 0; i < w->count; i++) {
        if (t->chosen_count ? !ed_chosen(t, w->things[i].id) : (w->bodies[i].flags & BODY_HIDDEN) != 0) continue;
        Place3D place;
        float a[3], b[3], corner[3];
        box_of(e, w, i, &place, a, b);
        for (int n = 0; n < 8; n++) {
            corner_of(&place, a, b, n, corner);
            for (int k = 0; k < 3; k++) low[k] = fminf(low[k], corner[k]), high[k] = fmaxf(high[k], corner[k]);
        }
    }
    return low[0] <= high[0];
}

static void glide_to(SceneTab *t, Camera3D to) {
    t->glide_from = t->camera, t->glide_to = to;
    t->glide = 0;
    if (to.angle > 0) make_deep(&t->glide_from, to.angle);
    const float round = 2 * 3.14159265f;                   // the short way around
    t->glide_from.turn += roundf((to.turn - t->glide_from.turn) / round) * round;
}
static void glide(SceneTab *t, float seconds) {
    if (t->glide >= 1) return;
    t->glide = fminf(t->glide + seconds / GLIDE, 1);
    const float k = t->glide * t->glide * (3 - 2 * t->glide);
    const Camera3D *a = &t->glide_from;
    Camera3D b = t->glide_to, *c = &t->camera;
    if (t->glide >= 1) {
        *c = b;
        return;
    }
    if (a->angle > 0) make_deep(&b, a->angle);             // it loses its perspective at the very end, when that is a small step
    for (int i = 0; i < 3; i++) c->at[i] = a->at[i] + (b.at[i] - a->at[i]) * k;
    c->distance = a->distance + (b.distance - a->distance) * k;
    c->turn = a->turn + (b.turn - a->turn) * k, c->tilt = a->tilt + (b.tilt - a->tilt) * k;
    c->angle = a->angle + (b.angle - a->angle) * k, c->height = a->height + (b.height - a->height) * k;
}
static void arrive(SceneTab *t) { if (t->glide < 1) t->camera = t->glide_to, t->glide = 1; }    // at once, for the next hand is already there
void ed_view_still(Editor *e) {
    SceneTab *t = ed_scene(e);
    arrive(t);
    if (t->from != VIEW_GAME) e->scene.seen = t->camera;
}
static void look_around(Editor *e, SceneTab *t) {          // the hand takes the camera from wherever it is now
    arrive(t);
    if (t->from == VIEW_GAME) t->camera = e->scene.seen, t->from = VIEW_FREE;
}
static void turn_free(SceneTab *t, bool deep) {            // turning ends a view along an axis. deep: also for somebody who wanted no perspective
    t->from = VIEW_FREE;
    if (deep) t->flat = false;
    if (!t->flat) make_deep(&t->camera, ANGLE);
}

// Looks at the middle of a box from where all of it is seen, and `loose` times as far away. From above the height does that.
static void fit(const Editor *e, Camera3D *c, const float low[3], const float high[3], float loose) {
    const SceneView *s = &e->scene;
    const float tall = tanf((c->angle > 0 ? c->angle : ANGLE) * 0.5f), wide = tall * (s->height > 0 ? (float)s->width / (float)s->height : 1.6f);
    float r[3], u[3], b[3], far = 1;
    axes(c, r, u, b);
    for (int k = 0; k < 3; k++) c->at[k] = (low[k] + high[k]) * 0.5f;
    for (int n = 0; n < 8; n++) {
        const float to[3] = {(n & 1 ? high[0] : low[0]) - c->at[0], (n & 2 ? high[1] : low[1]) - c->at[1], (n & 4 ? high[2] : low[2]) - c->at[2]};
        const float beside = fmaxf(fabsf(dot(to, r)) / wide, fabsf(dot(to, u)) / tall);
        far = fmaxf(far, beside + (c->angle > 0 ? dot(to, b) : 0));
    }
    c->distance = fminf(far * loose, WORLD_FAR);
    c->height = 2 * c->distance * tall;
}

static void show(Editor *e, bool all) {
    const World *w = ed_scene_world(e);
    SceneTab *t = ed_scene(e);
    float low[3], high[3];
    if (!w) return;
    const uint32_t chosen = t->chosen_count;
    if (all) t->chosen_count = 0;
    const bool there = bounds(e, w, t, low, high);
    t->chosen_count = chosen;
    if (!there) return;
    look_around(e, t);
    e->looked |= 32;
    Camera3D to = t->camera;
    all = all || !chosen;
    fit(e, &to, low, high, all ? 1.06f : 1.8f);            // with room around it for the handles, and to see where it stands
    if (!all) to.distance = fmaxf(to.distance, 4), to.height = fmaxf(to.height, 2.5f);
    glide_to(t, to);
}
void ed_view_show(Editor *e) { show(e, false); }
void ed_view_all(Editor *e) { show(e, true); }

static void look_along(Editor *e, SceneTab *t, ViewFrom from, float more_turn) {                 // more_turn: the picture goes round, in degrees
    arrive(t);
    if (t->from == VIEW_FREE) t->before = t->camera;
    look_around(e, t);
    t->from = from;
    Camera3D to = t->camera;
    make_flat(&to);
    to.turn = (AXES[from].turn + more_turn) * RADIAN, to.tilt = AXES[from].tilt * RADIAN;
    glide_to(t, to);
}
void ed_view_from(Editor *e, ViewFrom from) {
    SceneTab *t = ed_scene(e);
    if (!t || !ed_scene_world(e)) return;
    if (t->from != from && from >= VIEW_ABOVE) { look_along(e, t, from, 0); return; }
    if (t->from != from && from == VIEW_GAME) {
        arrive(t);
        if (t->from == VIEW_FREE) t->before = t->camera;
        t->from = from;
        return;
    }
    if (t->from == VIEW_FREE) return;                      // the same button again: back
    Camera3D to = t->before;
    const bool game = t->from == VIEW_GAME;
    look_around(e, t);
    if (!game) {                                           // only turned back, for somebody may have pushed or zoomed
        const float angle = to.angle;
        memcpy(to.at, t->camera.at, sizeof to.at);
        to.height = high_of(&t->camera), to.angle = 0;
        if (angle > 0) make_deep(&to, angle);
    }
    t->from = VIEW_FREE;
    glide_to(t, to);
}

static void first_look(Editor *e, const World *w, SceneTab *t) {          // all of it, from where the game looks
    const Camera3D game = room_camera(w, 1, 1920, 1080);
    float low[3], high[3];
    t->camera = (Camera3D){.distance = 16, .turn = game.turn, .tilt = w->scene.side ? 0 : fminf(fmaxf(game.tilt, 25 * RADIAN), 89 * RADIAN), .angle = ANGLE};
    const uint32_t chosen = t->chosen_count;
    t->chosen_count = 0;
    if (bounds(e, w, t, low, high)) fit(e, &t->camera, low, high, 1.03f);
    t->chosen_count = chosen;
    t->placed = true;
    t->glide = 1;
}

static void turn_to(Camera3D *c, const float around[3], float turn, float tilt) {                // `around` stays where it is in the picture
    float r[3], u[3], b[3], from[3];
    axes(c, r, u, b);
    for (int i = 0; i < 3; i++) from[i] = c->at[i] - around[i];
    const float x = dot(from, r), y = dot(from, u), z = dot(from, b);
    c->turn = turn, c->tilt = tilt;
    axes(c, r, u, b);
    for (int i = 0; i < 3; i++) c->at[i] = around[i] + r[i] * x + u[i] * y + b[i] * z;
}
static void turn_camera(Camera3D *c, const float around[3], float dx, float dy) {
    turn_to(c, around, c->turn - dx, fminf(fmaxf(c->tilt + dy, -89.9f * RADIAN), 89.9f * RADIAN));
}
static void keep_inside(Camera3D *c) {
    for (int i = 0; i < 3; i++) c->at[i] = c->at[i] == c->at[i] ? fminf(fmaxf(c->at[i], -WORLD_FAR), WORLD_FAR) : 0;
}

static void fly(Editor *e, SceneTab *t) {                  // the keys, while the right button is held
    SceneView *s = &e->scene;
    for (uint32_t i = 0; i < e->ui.count; i++) {
        UiEvent *v = &e->events[i];
        const char *at = v->key && v->key < 128 && (v->kind == UI_KEY || v->kind == UI_KEY_UP) ? strchr(FLY_KEYS, v->key) : NULL;
        if (!at) continue;
        const uint8_t bit = (uint8_t)(1u << (at - FLY_KEYS));
        if (v->kind == UI_KEY_UP) s->fly &= (uint8_t)~bit;
        else if (s->hand == HAND_LOOK) s->fly |= bit, s->flown = v->used = true;
    }
    if (s->hand != HAND_LOOK) s->fly = 0;
    if (!s->fly) return;
    turn_free(t, true);                                    // without perspective nothing would come nearer
    float r[3], u[3], b[3], way[3] = {0};
    axes(&t->camera, r, u, b);
    for (int k = 0; k < 6; k++) {
        if (!(s->fly >> k & 1)) continue;
        const float *axis = k < 2 ? b : k < 4 ? r : u, sign = k == 0 || k == 2 || k == 5 ? -1.0f : 1.0f;
        for (int i = 0; i < 3; i++) way[i] += axis == u ? (i == 1 ? sign : 0) : axis[i] * sign;                  // up is up, wherever one looks
    }
    const float speed = fminf(fmaxf(t->camera.distance * 0.8f, 3), 40) * s->fly_speed * (ui_mods() & UI_SHIFT ? 3 : 1) * fminf(e->seconds, 0.1f);
    along(t->camera.at, t->camera.at, way, speed);
    keep_inside(&t->camera);
}

// ---- who is under the mouse ----
static void drawn_at(const Editor *e, const World *w, uint32_t i, float out[3]) {
    const Place3D place = room_place(w, i, e->room.art, 1);
    out[0] = place.m[3], out[1] = place.m[7], out[2] = place.m[11];
}
static bool has_picture(const Thing *t) { return t->model[0] || t->sprite[0]; }
static bool icon_place(const Editor *e, const World *w, uint32_t i, Rect *out) {                  // of a thing without a picture
    const Thing *t = &w->things[i];
    if (has_picture(t) || (only_mark(t) && t->lamp_range <= 0) || (w->bodies[i].flags & BODY_HIDDEN)) return false;
    float at[3], x, y;
    drawn_at(e, w, i, at);
    at[1] += t->lamp_range > 0 ? t->lamp_height : 0.2f;
    if (!ed_view_spot(e, at, &x, &y) || !ui_inside(e->scene.shown, x, y)) return false;
    *out = (Rect){x - ICON_SIZE * 0.5f, y - ICON_SIZE * 0.5f, ICON_SIZE, ICON_SIZE};
    return true;
}

static uint32_t under(Editor *e, const World *w, float x, float y, uint32_t out[MAX_HITS]);
bool ed_over_chosen(const Editor *e, const World *w, const SceneTab *t, float x, float y, float *middle_x, float *middle_y, float *tall) {
    uint32_t hits[MAX_HITS];
    if (!under((Editor *)e, w, x, y, hits) || !ed_chosen(t, hits[0])) return false;                   // it only makes the list of the picture anew
    const uint32_t i = world_index(w, hits[0]);
    Place3D place;
    float low[3], high[3], at[3], ends[2][2];
    box_of(e, w, i, &place, low, high);
    for (int n = 0; n < 2; n++) {
        place3d_point(&place, (const float[3]){(low[0] + high[0]) * 0.5f, n ? high[1] : low[1], (low[2] + high[2]) * 0.5f}, at);
        if (!ed_view_spot(e, at, &ends[n][0], &ends[n][1])) return false;
    }
    *tall = hypotf(ends[1][0] - ends[0][0], ends[1][1] - ends[0][1]);
    place3d_point(&place, (const float[3]){(low[0] + high[0]) * 0.5f, (low[1] + high[1]) * 0.5f, (low[2] + high[2]) * 0.5f}, at);
    return ed_view_spot(e, at, middle_x, middle_y);
}

static bool mark_hit(const Editor *e, const World *w, uint32_t i, const float from[3], const float way[3], float *distance) {
    const Thing *t = &w->things[i];
    Place3D place;
    float low[3], high[3], at[3];
    if (!only_mark(t) || (w->bodies[i].flags & BODY_HIDDEN)) return false;
    box_of(e, w, i, &place, low, high);
    if (w->scene.side ? !ed_on_stage(e, from, way, place.m[11], at) : !ed_on_ground(from, way, place.m[7], at)) return false;
    // In its own directions: forward is the way it looks. A thin line can be hit a few pixels beside it.
    float sine = 0, cosine = 1;
    if (w->scene.side) world_direction(t->turn != 0 ? t->turn : t->flip ? -90 : 90, &sine, &cosine);        // as room.c turns it
    const float x = at[0] - place.m[3], z = w->scene.side ? place.m[7] - at[1] : at[2] - place.m[11];
    const float beside = w->scene.side ? x * cosine - z * sine : x * place.m[0] + z * place.m[8], forward = w->scene.side ? x * sine + z * cosine : x * place.m[2] + z * place.m[10];
    const float far = hypotf(x, z), near = 5 * metres_per_unit(e), thick = fmaxf(t->mark_width * 0.5f, near);
    *distance = hypotf(hypotf(at[0] - from[0], at[1] - from[1]), at[2] - from[2]);
    if (t->mark == SIGN_LINE) return forward > -near && forward < t->mark_radius + near && fabsf(beside) < thick;
    if (t->mark == SIGN_RING) return fabsf(far - t->mark_radius + t->mark_width * 0.5f) < thick;
    return far < t->mark_radius && (t->mark != SIGN_ARC || fabsf(atan2f(beside, forward)) <= t->mark_open * 0.5f * RADIAN);
}

// Everybody on the way of the ray, the nearest first; icons before all, for they are drawn on top.
static uint32_t under(Editor *e, const World *w, float x, float y, uint32_t out[MAX_HITS]) {
    float from[3], way[3], best = 1e9f;
    uint32_t count = 0;
    for (uint32_t i = 0; i < w->count; i++) {
        Rect icon;
        if (!icon_place(e, w, i, &icon) || !ui_inside(icon, x, y)) continue;
        const float dx = icon.x + ICON_SIZE * 0.5f - x, dy = icon.y + ICON_SIZE * 0.5f - y;
        if (count < MAX_HITS) out[count++] = w->things[i].id;
        if (dx * dx + dy * dy < best) {                    // the one whose middle is nearest
            best = dx * dx + dy * dy;
            const uint32_t swap = out[0];
            out[0] = out[count - 1], out[count - 1] = swap;
        }
    }
    ed_view_ray(e, x, y, from, way);
    room_picture(&e->room.list, w, 1, e->room.art, &e->scene.seen, 0);
    const uint32_t icons = count;
    float start[3], far[MAX_HITS], gone = 0;               // how far away each of them is
    memcpy(start, from, sizeof start);
    Hit3D hit;
    for (int tries = 0; tries < 256 && count < MAX_HITS && list3d_hit(&e->room.list, from, way, &hit); tries++) {
        bool known = false;
        for (uint32_t i = 0; i < count; i++) known |= out[i] == hit.id;
        gone += hit.distance + 0.002f;
        if (!known) far[count] = gone, out[count++] = hit.id;
        along(from, from, way, hit.distance + 0.002f);     // on behind it
    }
    for (uint32_t i = 0; i < w->count; i++) {
        float distance;
        if (!mark_hit(e, w, i, start, way, &distance)) continue;
        distance -= 0.1f;                                  // it lies on the floor, so it comes before that
        uint32_t at = icons;
        while (at < count && far[at] < distance) at++;
        if (at == MAX_HITS) continue;
        count += count < MAX_HITS;
        for (uint32_t k = count - 1; k > at; k--) out[k] = out[k - 1], far[k] = far[k - 1];
        out[at] = w->things[i].id, far[at] = distance;
    }
    return count;
}

static float height_of(Editor *e, const World *w, uint32_t id, float x, float y) {               // where the mouse took hold of it: it is dragged at that height
    float from[3], way[3];
    const int facing = ed_facing(e);
    Hit3D hit;
    ed_view_ray(e, x, y, from, way);
    for (int tries = 0; tries < 256 && list3d_hit(&e->room.list, from, way, &hit); tries++) {
        if (hit.id == id) return hit.at[facing];
        along(from, from, way, hit.distance + 0.002f);
    }
    const uint32_t i = world_index(w, id);
    float at[3];
    drawn_at(e, w, i, at);
    return at[facing] + (facing == 1 && w->things[i].lamp_range > 0 ? w->things[i].lamp_height : 0);
}

// A floor: large and flat. Whoever draws a frame begins it there, so it is not dragged before it was chosen.
static bool is_floor(const Editor *e, const World *w, uint32_t i) {
    Place3D place;
    float low[3], high[3], a[3], b[3];
    if (!room_box(w, i, e->room.art, &place, low, high)) return false;
    corner_of(&place, low, high, 0, a), corner_of(&place, low, high, 7, b);
    return fabsf(b[1] - a[1]) < 0.6f && fabsf(b[0] - a[0]) > 3 && fabsf(b[2] - a[2]) > 3;
}

static void choose_box(Editor *e, const World *w, Rect box) {
    for (uint32_t i = 0; i < w->count; i++) {
        if (w->bodies[i].flags & BODY_HIDDEN) continue;
        Place3D place;
        float low[3], high[3], at[3], x, y, sum[2] = {0};
        int inside = 0;
        box_of(e, w, i, &place, low, high);
        for (int n = 0; n < 8; n++) {
            corner_of(&place, low, high, n, at);
            if (!ed_view_spot(e, at, &x, &y)) break;
            inside += ui_inside(box, x, y);
            sum[0] += x / 8, sum[1] += y / 8;
        }
        const bool all = inside == 8, middle = ui_inside(box, sum[0], sum[1]);
        if ((is_floor(e, w, i) ? all : middle) && !ed_chosen(ed_scene(e), w->things[i].id)) ed_choose(e, w->things[i].id, true);
    }
}

// ---- the mouse ----
static bool went_down(const Editor *e, uint8_t button) {
    for (uint32_t i = 0; i < e->ui.count; i++)
        if (e->events[i].kind == UI_BUTTON && e->events[i].button == button) return true;
    return false;
}

// What lies under the mouse is what the hand means: it turns around that, and pushes and zooms as fast as that is far away. So the camera
// looks at the middle of the picture at that depth, and the picture itself does not change. Over nothing it is as deep as before.
static void take_depth(Editor *e, const World *w, SceneTab *t, float x, float y, float pivot[3]) {
    Camera3D *c = &t->camera;
    float from[3], way[3], r[3], u[3], b[3], eye[3], to[3];
    e->scene.seen = *c;
    ed_view_ray(e, x, y, from, way);
    axes(c, r, u, b);
    room_picture(&e->room.list, w, 1, e->room.art, c, 0);
    Hit3D hit;
    if (list3d_hit(&e->room.list, from, way, &hit)) memcpy(pivot, hit.at, sizeof hit.at);
    else {
        for (int i = 0; i < 3; i++) to[i] = from[i] - c->at[i];
        along(pivot, from, way, dot(to, b) / fmaxf(-dot(way, b), 0.01f));
    }
    along(eye, c->at, b, c->distance);
    for (int i = 0; i < 3; i++) to[i] = eye[i] - pivot[i];
    const float deep = dot(to, b);
    if (c->angle > 0 && deep > 0.01f && deep < 4 * WORLD_FAR) c->distance = deep, along(c->at, eye, b, -deep);
}
static void zoom_by(Camera3D *c, float times) {            // times as far away
    const float distance = c->distance;
    c->distance = fminf(fmaxf(distance * times, fminf(distance, 0.2f)), WORLD_FAR);
    if (c->angle <= 0) c->height = fminf(fmaxf(c->height * times, 0.05f), 2 * WORLD_FAR), c->distance = distance;
}
static void wheel(Editor *e, const World *w, SceneTab *t, float steps) {
    SceneView *s = &e->scene;
    float point[3];
    if (s->hand == HAND_LOOK) {
        s->fly_speed = fminf(fmaxf(s->fly_speed * powf(1.2f, steps), 0.1f), 10);
        return;
    }
    if (s->hand == HAND_TURN || s->hand == HAND_FLICK) return;                                  // it would lose what it turns around
    look_around(e, t);
    take_depth(e, w, t, e->ui.x, e->ui.y, point);
    zoom_by(&t->camera, powf(ZOOM_STEP, -steps));
}

static ViewFrom nearest_axis(const Camera3D *c, float *turn) {       // turn: how far the picture goes round, in degrees
    const int quarter = (int)roundf(c->turn / (90 * RADIAN));
    static const ViewFrom AROUND[4] = {VIEW_FRONT, VIEW_RIGHT, VIEW_BACK, VIEW_LEFT};
    const ViewFrom from = c->tilt > 45 * RADIAN ? VIEW_ABOVE : c->tilt < -45 * RADIAN ? VIEW_BELOW : AROUND[quarter & 3];
    *turn = AXES[from].axis == 1 ? 90 * (float)quarter : 0;
    return from;
}

static void take(Editor *e, const World *w, SceneTab *t, Hand hand, int button) {                // the hand has the picture until the button goes up
    SceneView *s = &e->scene;
    s->was_seen = t->camera, s->was_from = t->from;
    look_around(e, t);
    s->hand = hand, s->button = button;
    s->ball = VIEW_FREE;
    s->press_x = e->ui.x, s->press_y = e->ui.y;
    s->moved = s->flown = false;
    if (hand != HAND_LOOK) take_depth(e, w, t, e->ui.x, e->ui.y, s->pivot);
    s->loose = t->camera;
}
static void think_again(Editor *e, SceneTab *t) {          // the other button, as in Blender: the picture as it was
    t->camera = e->scene.was_seen, t->from = e->scene.was_from;
    e->scene.hand = HAND_FREE;
}

static void turning(Editor *e, SceneTab *t, float dx, float dy) {
    SceneView *s = &e->scene;
    Camera3D *c = &t->camera;
    if (s->loose.angle <= 0 && !t->flat) {     // it looks at the middle of the picture where the pivot is, so that this stays under the mouse
        float r[3], u[3], b[3], to[3];
        axes(&s->loose, r, u, b);
        for (int i = 0; i < 3; i++) to[i] = s->pivot[i] - s->loose.at[i];
        along(s->loose.at, s->loose.at, b, dot(to, b));
        make_deep(&s->loose, ANGLE);
    }
    turn_camera(&s->loose, s->pivot, dx * TURN_PER_UNIT, dy * TURN_PER_UNIT);
    keep_inside(&s->loose);
    *c = s->loose, t->from = VIEW_FREE;
    if (s->button == 3 && (ui_mods() & UI_ALT) != 0) {     // Alt while it turns: only along the axes
        float turn;
        const ViewFrom from = nearest_axis(c, &turn);
        turn_to(c, s->pivot, (AXES[from].turn + turn) * RADIAN, AXES[from].tilt * RADIAN);
        make_flat(c);
        t->before = s->loose, t->from = from;
    }
    e->looked |= 8;
}

// A short way with Alt and the middle button: the view that lies there from the axis one looks along. Only a click: that place comes to the middle.
static void flick(Editor *e, SceneTab *t, float dx, float dy, bool moved) {
    SceneView *s = &e->scene;
    if (!moved) {
        Camera3D to = t->camera;
        memcpy(to.at, s->pivot, sizeof to.at);
        keep_inside(&to);
        glide_to(t, to);
        return;
    }
    float turn;
    const ViewFrom now = nearest_axis(&t->camera, &turn);
    const float round = AXES[now].turn + turn;
    if (fabsf(dy) >= fabsf(dx) && AXES[now].axis != 1) { look_along(e, t, dy < 0 ? VIEW_ABOVE : VIEW_BELOW, round); return; }
    const float side = fabsf(dx) > fabsf(dy) ? (dx > 0 ? 90.0f : -90.0f) : (dy > 0) == (now == VIEW_ABOVE) ? 0 : 180;
    look_along(e, t, nearest_axis(&(Camera3D){.turn = (round + side) * RADIAN}, &turn), 0);
}

// ---- the number pad ----
static void orbit(Editor *e, SceneTab *t, float turn, float tilt) {
    look_around(e, t);
    turn_free(t, false);
    Camera3D to = t->camera;
    to.turn += turn, to.tilt = fminf(fmaxf(to.tilt + tilt, -90 * RADIAN), 90 * RADIAN);
    glide_to(t, to);
    e->looked |= 8;
}
static void push(Editor *e, SceneTab *t, float x, float y) {         // units of the screen
    float r[3], u[3], b[3];
    Camera3D *c = &t->camera;
    axes(c, r, u, b);
    along(c->at, c->at, r, -x * high_of(c) / fmaxf(e->scene.shown.h, 1));
    along(c->at, c->at, u, y * high_of(c) / fmaxf(e->scene.shown.h, 1));
    keep_inside(c);
    e->looked |= 32;
}
static void toggle_flat(Editor *e, SceneTab *t) {
    look_around(e, t);
    t->from = VIEW_FREE;
    t->flat = t->camera.angle > 0;
    if (t->flat) make_flat(&t->camera);
    else make_deep(&t->camera, ANGLE);
}
static bool pad_key(Editor *e, SceneTab *t, char key, bool ctrl) {
    switch (key) {
    case '1': case '3': case '7': {
        const ViewFrom from = key == '1' ? VIEW_FRONT : key == '3' ? VIEW_RIGHT : VIEW_ABOVE;
        look_along(e, t, ctrl ? AXES[from].other : from, 0);
        return true;
    }
    case '9':
        if (t->from >= VIEW_ABOVE) look_along(e, t, AXES[t->from].other, 0);
        else orbit(e, t, 180 * RADIAN, 0);
        return true;
    case '4': case '6':
        if (ctrl) look_around(e, t), push(e, t, key == '4' ? PUSH_STEP : -PUSH_STEP, 0);
        else orbit(e, t, key == '4' ? -TURN_STEP : TURN_STEP, 0);
        return true;
    case '8': case '2':
        if (ctrl) look_around(e, t), push(e, t, 0, key == '8' ? PUSH_STEP : -PUSH_STEP);
        else orbit(e, t, 0, key == '8' ? TURN_STEP : -TURN_STEP);
        return true;
    case '5': toggle_flat(e, t); return true;
    case '0': ed_view_from(e, VIEW_GAME); return true;
    case '.': ed_view_show(e); return true;
    case '+': case '-':
        look_around(e, t);
        zoom_by(&t->camera, key == '+' ? 1 / ZOOM_STEP : ZOOM_STEP);
        e->looked |= 16;
        return true;
    default: return false;
    }
}
void ed_view_keys(Editor *e) {
    if (e->scene.hand != HAND_FREE) return;
    for (uint32_t i = 0; i < e->ui.count; i++) {
        UiEvent *v = &e->events[i];
        if (v->kind != UI_KEY || !v->keypad || v->used || (v->mods & ~UI_CTRL)) continue;
        v->used = pad_key(e, ed_scene(e), v->keypad, v->mods != 0);
    }
    if (ui_key(UK_HOME, 0)) ed_view_all(e);
}

static void click(Editor *e, const World *w, bool twice) { // the button went down over the picture
    SceneView *s = &e->scene;
    SceneTab *t = ed_scene(e);
    uint32_t hits[MAX_HITS];
    const float x = e->ui.x, y = e->ui.y;
    const uint32_t count = under(e, w, x, y, hits);
    s->press_x = x, s->press_y = y;
    s->moved = false;
    s->adds = (ui_mods() & (UI_SHIFT | UI_CTRL)) != 0;       // Ctrl as in the tree. While something is dragged it switches the steps off
    s->pressed = 0;
    s->hand = HAND_BOX;
    if (!count) return;
    if (twice) {                                           // the whole family
        const uint32_t root = w->bodies[world_index(w, hits[0])].root;
        ed_choose(e, root ? root : hits[0], false);
        s->pressed = 0, s->hand = HAND_PRESS;
        return;
    }
    // Who is chosen already stays it until the button goes up: it may be the beginning of a drag, or a click for the one behind.
    for (uint32_t i = 0; i < count && !s->pressed; i++)
        if (ed_chosen(t, hits[i])) s->pressed = hits[i];
    if (!s->pressed) {
        ed_choose(e, hits[0], s->adds);
        s->click_x = x, s->click_y = y;
        if (!is_floor(e, w, world_index(w, hits[0]))) s->hand = HAND_PRESS;
        return;
    }
    s->hand = HAND_PRESS;
}

static void let_go(Editor *e, const World *w) {
    SceneView *s = &e->scene;
    if (s->hand == HAND_BOX && s->moved) {
        if (!s->adds) ed_choose(e, 0, false);
        choose_box(e, w, (Rect){fminf(s->press_x, e->ui.x), fminf(s->press_y, e->ui.y), fabsf(e->ui.x - s->press_x), fabsf(e->ui.y - s->press_y)});
    } else if (s->hand == HAND_BOX && !s->moved) {
        uint32_t hits[MAX_HITS];
        if (!s->adds && !under(e, w, e->ui.x, e->ui.y, hits)) ed_choose(e, 0, false);
    } else if (s->hand == HAND_PRESS && !s->moved && s->pressed) {
        uint32_t hits[MAX_HITS], next = 0;
        const uint32_t count = under(e, w, s->press_x, s->press_y, hits);
        const bool same = fabsf(s->press_x - s->click_x) < 5 && fabsf(s->press_y - s->click_y) < 5;
        for (uint32_t i = 0; i < count; i++)
            if (hits[i] == s->pressed) next = same ? hits[(i + 1) % count] : hits[0];
        if (s->adds) ed_choose(e, s->pressed, true);       // with Shift it leaves the others
        else if (next) ed_choose(e, 0, false), ed_choose(e, next, false);
        s->click_x = s->press_x, s->click_y = s->press_y;
    }
}

static void mouse(Editor *e, const World *w, SceneTab *t, bool covered) {
    SceneView *s = &e->scene;
    const Rect all = s->shown;
    UiMouse m = {0};
    if (!covered || s->hand) m = ui_mouse(ui_id("room"), all);
    ui_note("room", all);
    if (fabsf(e->ui.x - s->press_x) + fabsf(e->ui.y - s->press_y) > 4) s->moved = true;
    const float dx = e->ui.x - s->last_x, dy = e->ui.y - s->last_y;
    s->last_x = e->ui.x, s->last_y = e->ui.y;
    if (ed_by_keys(e)) {                                   // see ed_grab_frame
        ui_set_cursor(UI_CURSOR_MOVE);
        return;
    }
    float r[3], u[3], b[3], pivot[3];
    Camera3D *c = &t->camera;
    const uint32_t *who = t->chosen;
    if (s->hand != HAND_HOLD) s->hot = GRAB_NONE;
    const char *file = ui_dragging(DRAG_FILE);
    if (file && (s->hand == HAND_FREE || s->hand == HAND_CARRY)) {
        bool over;
        const bool here = ui_drop(all, DRAG_FILE, &over) != NULL;
        if (over) {
            ed_carry(e, file, here);
            return;
        }
    }
    if (s->hand == HAND_CARRY) ed_carry_back(e);
    if (s->hand == HAND_FREE && s->tool != TOOL_LAND && t->chosen_count && m.over && !(ui_mods() & UI_ALT)) s->hot = ed_handles_under(e, w, t);
    if (s->hot) ui_set_cursor(UI_CURSOR_HAND);
    switch (s->hand) {
    case HAND_FREE:
        if (m.pressed && s->tool == TOOL_LAND && !(ui_mods() & UI_ALT)) ed_land_press(e);
        else if (m.pressed && s->hot && !m.twice) {
            s->press_x = e->ui.x, s->press_y = e->ui.y;
            s->moved = false;
            float seen[3];
            ed_seen_at(e, w, world_index(w, who[t->chosen_count - 1]), seen);
            if (ed_grab(e, s->hot, 0, seen[ed_facing(e)])) s->hand = HAND_HOLD, s->move.by_handle = true;
        } else if (m.pressed && !(ui_mods() & UI_ALT)) click(e, w, m.twice);
        else if (m.right) take(e, w, t, HAND_LOOK, 2);
        else if (m.pressed || (m.over && went_down(e, 3))) {                 // Alt and the left button, for a mouse without a middle one
            const uint8_t mods = ui_mods() & (UI_SHIFT | UI_CTRL);
            take(e, w, t, mods == (UI_SHIFT | UI_CTRL) ? HAND_DOLLY : mods == UI_CTRL ? HAND_ZOOM : mods ? HAND_PUSH : !m.pressed && (ui_mods() & UI_ALT) ? HAND_FLICK : HAND_TURN, m.pressed ? 1 : 3);
        }
        break;
    case HAND_LOOK:
        ui_set_cursor(UI_CURSOR_MOVE);
        if (s->moved && (dx != 0 || dy != 0)) {
            turn_free(t, true);
            axes(c, r, u, b);
            along(pivot, c->at, b, c->distance);           // the eye stays
            turn_camera(c, pivot, dx * TURN_PER_UNIT, dy * TURN_PER_UNIT);
        }
        if (ui_held(2)) break;
        s->hand = HAND_FREE;
        if (!s->moved && !s->flown) {                      // only a click: the menu of what is there
            uint32_t hits[MAX_HITS];
            if (!under(e, w, e->ui.x, e->ui.y, hits)) ed_choose(e, 0, false);
            else if (!ed_chosen(t, hits[0])) ed_choose(e, hits[0], false);
            s->menu_wanted = true;
        }
        break;
    case HAND_TURN: case HAND_PUSH: case HAND_ZOOM: case HAND_DOLLY: case HAND_FLICK:
        ui_set_cursor(UI_CURSOR_MOVE);
        if (went_down(e, 2)) {
            think_again(e, t);
            break;
        }
        if (s->hand == HAND_TURN && (s->moved || (!s->ball && t->from == VIEW_FREE))) {         // a hand that only trembles does not end a view along an axis
            const bool snaps = s->button == 3 && (ui_mods() & UI_ALT) != 0;
            if (dx != 0 || dy != 0 || snaps != (t->from != VIEW_FREE)) turning(e, t, dx, dy);
        }
        if (s->hand == HAND_PUSH && (dx != 0 || dy != 0)) push(e, t, dx, dy);
        if ((s->hand == HAND_ZOOM || (s->hand == HAND_DOLLY && c->angle <= 0)) && dy != 0) zoom_by(c, expf(dy * 5 / fmaxf(all.h, 1))), e->looked |= 16;
        else if (s->hand == HAND_DOLLY && dy != 0) {
            axes(c, r, u, b);
            along(c->at, c->at, b, c->distance * (expf(dy * 5 / fmaxf(all.h, 1)) - 1));
            keep_inside(c);
        }
        if (ui_held(s->button)) break;
        if (s->hand == HAND_FLICK) flick(e, t, e->ui.x - s->press_x, e->ui.y - s->press_y, s->moved);
        else if (s->ball && !s->moved) ed_view_from(e, t->from == s->ball ? AXES[s->ball].other : s->ball);
        s->hand = HAND_FREE;
        break;
    case HAND_HOLD:
        ui_set_cursor(UI_CURSOR_MOVE);
        if (s->moved && ui_inside(all, e->ui.x, e->ui.y)) ed_grab_moves(e);                    // outside it stays at the last place inside
        if (m.held || ui_held(1)) break;
        if (s->moved) ed_grab_done(e);
        else {                                             // only a click: it goes to what lies under the handle
            ed_grab_back(e);
            click(e, w, false);
            let_go(e, w);
        }
        s->hand = HAND_FREE;
        break;
    case HAND_PRESS:
        if (s->moved && t->chosen_count) {                 // the thing itself: over the ground
            const uint32_t id = s->pressed ? s->pressed : who[t->chosen_count - 1];
            if (ed_grab(e, GRAB_GROUND, id, height_of(e, w, id, s->press_x, s->press_y))) s->hand = HAND_HOLD, s->move.by_handle = false, ed_grab_moves(e);
            else s->hand = HAND_FREE;
            break;
        }
        // fall through
    case HAND_BOX:
        if (!m.held && !ui_held(1)) let_go(e, w), s->hand = HAND_FREE;
        break;
    case HAND_PAINT:
        ed_land_moves(e);
        if (!m.held && !ui_held(1)) ed_land_done(e);
        break;
    case HAND_CARRY:
        break;
    }
}

// ---- lines for what cannot be seen ----
static uint32_t alpha(uint32_t color, float a) { return (color & 0xFFFFFF) | (uint32_t)(255 * fminf(fmaxf(a, 0), 1)) << 24; }
#define SOLID_COLOR  UI_RGB(0xE2E0DA)                        // no blue: that belongs to z
#define SENSOR_COLOR UI_RGB(0x63C98A)
#define LOW_COLOR    UI_RGB(0xB08CF0)
#define LAMP_COLOR   UI_RGB(0xFFCB70)
#define X_COLOR      UI_RGB(0xE5605A)
#define Y_COLOR      UI_RGB(0x63B56A)
#define Z_COLOR      UI_RGB(0x5C9DF0)

static void line(Editor *e, float x0, float y0, float z0, float x1, float y1, float z1, uint32_t color, float width) {
    add3d_line(&e->room.list, (const float[3]){x0, y0, z0}, (const float[3]){x1, y1, z1}, color, width * e->scale, false);
}
// On a light floor a bright line has no contrast, on a dark one a dark line has none. So under the lines that matter lies a wider dark one.
#define DARK_LINE UI_RGBA(0x14, 0x15, 0x18, 170)
static void line_on(Editor *e, float x0, float y0, float z0, float x1, float y1, float z1, uint32_t color, float width) {
    line(e, x0, y0, z0, x1, y1, z1, alpha(DARK_LINE, 170.0f / 255 * (float)(color >> 24) / 255), width + 2);
    line(e, x0, y0, z0, x1, y1, z1, color, width);
}
void ed_line_box(Editor *e, float x0, float y0, float x1, float y1, uint32_t color) {
    line_on(e, x0, y0, 0.02f, x1, y0, 0.02f, color, 1.8f), line_on(e, x1, y0, 0.02f, x1, y1, 0.02f, color, 1.8f);
    line_on(e, x1, y1, 0.02f, x0, y1, 0.02f, color, 1.8f), line_on(e, x0, y1, 0.02f, x0, y0, 0.02f, color, 1.8f);
}

// A circle on the ground, and in a side room one on its wall.
static void circle(Editor *e, const float at[3], float radius, uint32_t color, float width, int parts) {
    const bool side = ed_side(e);
    float x = at[0] + radius, second = at[side ? 1 : 2];
    for (int i = 1; i <= parts; i++) {
        const float a = (float)i * 6.2831853f / (float)parts, to_x = at[0] + radius * cosf(a), to = at[side ? 1 : 2] + radius * sinf(a);
        if (side) line(e, x, second, at[2], to_x, to, at[2], color, width);
        else line(e, x, at[1], second, to_x, at[1], to, color, width);
        x = to_x, second = to;
    }
}

static void circle_on(Editor *e, const float at[3], float radius, uint32_t color, float width, int parts) {
    circle(e, at, radius, alpha(DARK_LINE, 170.0f / 255 * (float)(color >> 24) / 255), width + 2, parts);
    circle(e, at, radius, color, width, parts);
}

static const uint32_t AXIS_COLORS[3] = {X_COLOR, Z_COLOR, Y_COLOR};          // in the order of the World, where the second one is up. Everybody who reads them calls that one z, as in Blender
enum { GRID = 30, GRID_PARTS = 10 };                       // cells to each side; pieces of a line, so that it can fade out
typedef struct { int facing, first, second, bold; float cell, step, half, mid[2], level; } Grid;             // facing: the axis across it. bold: every so many lines. mid: along the other two

// As fine as one can still see it, on the ground, on the wall of a side room, or behind everything that one looks at along an axis. How far
// away it is comes from the ray in the middle, and not from what the camera turns around: else it would jump when a button goes down.
static Grid grid_of(const Editor *e) {
    static const struct { float per_metre, cell; int bold; } CELLS[] = {{70, 0.25f, 4}, {11, 1, 5}, {2.2f, 5, 4}, {0.5f, 20, 5}};
    const SceneView *s = &e->scene;
    const Camera3D *c = &s->seen;
    const int usual = ed_side(e) ? 2 : 1, facing = ed_facing(e);
    Grid g = {.facing = facing, .first = facing == 0 ? 2 : 0, .second = facing == 1 ? 2 : 1, .bold = 5, .cell = 100, .level = usual == 1 ? 0.012f : 0};
    float r[3], u[3], b[3], eye[3], at[3], high = high_of(c);
    axes(c, r, u, b);
    along(eye, c->at, b, c->distance);
    memcpy(at, c->at, sizeof at);
    if (facing != usual) g.level = eye[facing] - b[facing] * 900;                                // nothing of a room is that far away
    else if (c->angle > 0) {
        const float over = fabsf(eye[facing] - g.level), way = (eye[facing] - g.level) * b[facing] > 0 ? fabsf(b[facing]) : 0;
        const float far = fmaxf(way > 0.25f ? over / way : 4 * over, 0.5f);
        along(at, eye, b, -far), high *= far / c->distance;
    }
    const float per_metre = fmaxf(s->shown.h, 1) / high;
    for (size_t i = 0; i < sizeof CELLS / sizeof *CELLS; i++)
        if (per_metre >= CELLS[i].per_metre) { g.bold = CELLS[i].bold, g.cell = CELLS[i].cell; break; }
    g.step = g.cell * (float)g.bold, g.half = g.cell * GRID;
    g.mid[0] = roundf(at[g.first] / g.step) * g.step, g.mid[1] = roundf(at[g.second] / g.step) * g.step;
    return g;
}
static void on_grid(const Grid *g, float first, float second, float out[3]) { out[g->first] = first, out[g->second] = second, out[g->facing] = g->level; }

static void grid(Editor *e) {
    const Grid g = grid_of(e);
    const bool ground = g.facing == 1 && !ed_side(e);
    for (int axis = 0; axis < 2; axis++) {                 // 0: lines along the second axis, where the first one is `at`
        for (int i = -GRID; i <= GRID; i++) {
            const float at = g.mid[axis] + (float)i * g.cell;
            const bool zero = fabsf(at) < g.cell * 0.01f, strong = fabsf(at / g.step - roundf(at / g.step)) < 0.01f;
            const uint32_t color = zero ? AXIS_COLORS[axis ? g.first : g.second] : UI_RGB(0xE2E0DA);
            for (int k = 0; k < GRID_PARTS; k++) {
                const float a = g.mid[!axis] - g.half + (float)k * 2 * g.half / GRID_PARTS, b = a + 2 * g.half / GRID_PARTS;
                const float away = hypotf((a + b) * 0.5f - g.mid[!axis], at - g.mid[axis]) / g.half, fade = 1 - away * away;
                if (fade <= 0) continue;
                float from[3], to[3];
                on_grid(&g, axis ? a : at, axis ? at : a, from), on_grid(&g, axis ? b : at, axis ? at : b, to);
                if (ground && (strong || zero)) add3d_line(&e->room.list, from, to, alpha(DARK_LINE, fade * 0.30f), 2 * e->scale, false);
                add3d_line(&e->room.list, from, to, alpha(color, fade * (zero || strong ? 0.40f : 0.16f)), (zero ? 1.5f : 1) * e->scale, false);
            }
        }
    }
}

static void shapes(Editor *e, const World *w, const SceneTab *t) {
    uint32_t count = 0;
    for (uint32_t i = 0; i < w->count; i++) count += (w->bodies[i].flags & BODY_SHAPE) != 0;
    const int parts = count < 100 ? 28 : count < 300 ? 14 : 6;             // the list has 8,192 lines
    for (uint32_t i = 0; i < w->count; i++) {
        const Body *b = &w->bodies[i];
        const bool chosen = ed_chosen(t, w->things[i].id);
        if (!(b->flags & BODY_SHAPE) || ((b->flags & BODY_HIDDEN) && !chosen) || (!(b->flags & (BODY_SOLID | BODY_SENSOR)) && !w->things[i].floor && !chosen)) continue;
        const uint32_t color = alpha(b->flags & BODY_SENSOR ? SENSOR_COLOR : b->flags & BODY_LOW ? LOW_COLOR : b->flags & BODY_SOLID ? SOLID_COLOR : UI_DIM, chosen ? 1 : 0.6f);
        const float width = chosen ? 2 : 1.3f;
        if (w->scene.side) {                               // its body hangs on the wall, and the picture may be far behind it
            const float mid[3] = {b->mid[0], -b->mid[1], 0.03f}, hx = b->half_x + b->radius, hz = b->half_z + b->radius;
            if (b->half_x <= 0 && b->half_z <= 0) { (chosen && t->chosen_count < 60 ? circle_on : circle)(e, mid, b->radius, color, width, parts); continue; }
            for (int k = 0; k < 4; k++) {
                static const float C[5][2] = {{-1, -1}, {1, -1}, {1, 1}, {-1, 1}, {-1, -1}};
                (chosen && t->chosen_count < 60 ? line_on : line)(e, mid[0] + C[k][0] * hx, mid[1] + C[k][1] * hz, mid[2], mid[0] + C[k + 1][0] * hx, mid[1] + C[k + 1][1] * hz, mid[2], color, width);
            }
            continue;
        }
        const float at[3] = {b->at[0], b->at[1] + 0.03f, b->at[2]};
        if (b->half_x <= 0 && b->half_z <= 0) {
            (chosen && t->chosen_count < 60 ? circle_on : circle)(e, at, b->radius, color, width, chosen && t->chosen_count < 20 ? 64 : parts);
            continue;
        }
        const float hx = b->half_x + b->radius, hz = b->half_z + b->radius;
        float x[4], z[4];
        for (int k = 0; k < 4; k++) {                      // turned as a thing is: 90 degrees look along +x
            const float a = k == 0 || k == 3 ? -hx : hx, c = k < 2 ? -hz : hz;
            x[k] = at[0] + a * b->cosine + c * b->sine, z[k] = at[2] - a * b->sine + c * b->cosine;
        }
        for (int k = 0; k < 4; k++) (chosen && t->chosen_count < 60 ? line_on : line)(e, x[k], at[1], z[k], x[(k + 1) & 3], at[1], z[(k + 1) & 3], color, width);
        const Thing *thing = &w->things[i];
        if (thing->floor == FLOOR_NONE) continue;          // where one stands on it: its top, or the way up from its front to its back
        const float high = at[1] + thing->size[1] * b->scale[1], front = thing->floor == FLOOR_FLAT ? high : at[1];
        for (int k = 0; k < 4; k++) {
            const int next = (k + 1) & 3;
            line(e, x[k], k < 2 ? high : front, z[k], x[next], next < 2 ? high : front, z[next], color, width);
        }
    }
}

// The picture has room for LINES_3D lines, and hundreds of things can be chosen. So with many of them each gets fewer lines: a frame with a
// dark edge, one without, only its corners, and at last its square on the ground.
static uint32_t lines_of_frame(const Editor *e, const SceneTab *t) {
    const uint32_t used = e->room.list.line_count, left = used < LINES_3D ? (LINES_3D - used) / (t->chosen_count + 1) : 0;
    return left >= 72 && t->chosen_count < 60 ? 72 : left >= 48 ? 48 : left >= 24 ? 24 : 4;
}

// The cone of a spotlight, down to the ground if it gets there.
static void cone(Editor *e, const Lamp3D *lamp, int parts) {
    const float *at = lamp->at, half = lamp->angle * 0.5f, n = sqrtf(lamp->way[0] * lamp->way[0] + lamp->way[1] * lamp->way[1] + lamp->way[2] * lamp->way[2]);
    if (n < 1e-6f) return;
    const float way[3] = {lamp->way[0] / n, lamp->way[1] / n, lamp->way[2] / n}, side[3] = {fabsf(way[1]) < 0.9f ? 0 : 1, fabsf(way[1]) < 0.9f ? 1 : 0, 0};
    float a[3] = {way[1] * side[2] - way[2] * side[1], way[2] * side[0] - way[0] * side[2], way[0] * side[1] - way[1] * side[0]}, was[3] = {0};
    const float long_a = sqrtf(a[0] * a[0] + a[1] * a[1] + a[2] * a[2]);
    for (int i = 0; i < 3; i++) a[i] /= long_a;
    const float b[3] = {way[1] * a[2] - way[2] * a[1], way[2] * a[0] - way[0] * a[2], way[0] * a[1] - way[1] * a[0]};
    for (int k = 0; k <= parts; k++) {
        const float turn = (float)k * 6.2831853f / (float)parts, c = cosf(turn) * sinf(half), s = sinf(turn) * sinf(half);
        const float to[3] = {way[0] * cosf(half) + a[0] * c + b[0] * s, way[1] * cosf(half) + a[1] * c + b[1] * s, way[2] * cosf(half) + a[2] * c + b[2] * s};
        const float down = to[1] < -1e-3f && at[1] > 0.03f ? (0.03f - at[1]) / to[1] : lamp->reach, far = down < lamp->reach ? down : lamp->reach;
        const float now[3] = {at[0] + to[0] * far, at[1] + to[1] * far, at[2] + to[2] * far};
        if (k > 0) line_on(e, was[0], was[1], was[2], now[0], now[1], now[2], alpha(LAMP_COLOR, 0.9f), 1.6f);
        if (k < parts && k % (parts / 4) == 0) line_on(e, at[0], at[1], at[2], now[0], now[1], now[2], alpha(LAMP_COLOR, 0.6f), 1.2f);
        memcpy(was, now, sizeof was);
    }
}

static void lamps(Editor *e, const World *w, const SceneTab *t) {
    enum { SUN_AND_CAMERA = 300 };
    uint32_t shining = 0;
    for (uint32_t i = 0; i < t->chosen_count; i++) {
        const uint32_t index = world_index(w, t->chosen[i]);
        shining += index != NO_THING && w->things[index].lamp_range > 0;
    }
    if (!shining) return;
    const uint32_t used = e->room.list.line_count + SUN_AND_CAMERA + 4 * t->chosen_count, left = used < LINES_3D ? (LINES_3D - used) / 2 / shining : 0;
    const bool dark = left >= 2 * 65;
    const int parts = left > 64 ? 64 : (int)left - 1;
    for (uint32_t i = 0; i < w->count && parts >= 6; i++) {
        const Thing *one = &w->things[i];
        if (one->lamp_range <= 0 || !ed_chosen(t, one->id)) continue;
        float at[3];
        drawn_at(e, w, i, at);
        const float top = at[1] + one->lamp_height;
        if (one->lamp_angle > 0) {
            const Lamp3D *shines = NULL;                            // it knows where a spotlight in a hand points to
            for (uint32_t k = 0; k < e->room.list.lamp_count && !shines; k++) if (e->room.list.lamps[k].own == one->id) shines = &e->room.list.lamps[k];
            if (shines) cone(e, shines, dark ? parts / 4 * 4 > 40 ? 40 : parts / 4 * 4 : 4);
            continue;
        }
        if (w->scene.side) {
            (dark ? circle_on : circle)(e, (const float[3]){at[0], top, 0.03f}, one->lamp_range, alpha(LAMP_COLOR, 0.9f), 1.6f, parts);
            continue;
        }
        (dark ? circle_on : circle)(e, (const float[3]){at[0], 0.03f, at[2]}, one->lamp_range, alpha(LAMP_COLOR, 0.9f), 1.6f, parts);
        (dark ? line_on : line)(e, at[0], 0.03f, at[2], at[0], top, at[2], alpha(LAMP_COLOR, 0.6f), 1.2f);
    }
}

// What belongs to the room and not to a thing: bright while nothing is chosen, for then its values stand in the inspector.
static float strength(const SceneTab *t) { return t->chosen_count ? 0.35f : 0.9f; }

static bool sun_place(const World *w, float out[3]) {      // above the origin, on the side it shines from
    const Scene *s = &w->scene;
    if (s->sun[0] <= 0 && s->sun[1] <= 0 && s->sun[2] <= 0) return false;
    const float turn = s->sun_turn * RADIAN, high = s->sun_height * RADIAN, far = 4;
    out[0] = far * sinf(turn) * cosf(high), out[1] = far * sinf(high), out[2] = far * cosf(turn) * cosf(high);
    return true;
}
static void sun(Editor *e, const World *w, const SceneTab *t) {
    float at[3];
    if (!sun_place(w, at)) return;
    const uint32_t color = alpha(LAMP_COLOR, strength(t));
    const float turn = w->scene.sun_turn * RADIAN, high = w->scene.sun_height * RADIAN;
    const float side[3] = {cosf(turn), 0, -sinf(turn)}, up[3] = {-sinf(turn) * sinf(high), cosf(high), -cosf(turn) * sinf(high)};
    for (int k = -1; k <= 1; k++) {                        // three rays with a point, as long as it is far
        float from[3], to[3], a[3], b[3];
        along(from, at, side, 0.4f * (float)k);
        const float far = 4 - (k ? 0.7f : 0.15f);
        for (int i = 0; i < 3; i++) to[i] = from[i] - at[i] * (far / 4);
        line_on(e, from[0] - at[0] * 0.09f, from[1] - at[1] * 0.09f, from[2] - at[2] * 0.09f, to[0], to[1], to[2], color, k ? 1.2f : 1.8f);
        for (int i = 0; i < 3; i++) a[i] = to[i] + at[i] * 0.06f + up[i] * 0.09f, b[i] = to[i] + at[i] * 0.06f - up[i] * 0.09f;
        line_on(e, to[0], to[1], to[2], a[0], a[1], a[2], color, k ? 1.2f : 1.8f);
        line_on(e, to[0], to[1], to[2], b[0], b[1], b[2], color, k ? 1.2f : 1.8f);
    }
}

static void camera(Editor *e, const World *w, const SceneTab *t) {         // as a small pyramid whose open side looks into the room
    const Camera3D game = room_camera(w, 1, 1920, 1080);
    float from[3], way[3], corner[4][3], eye[3], r[3], u[3], b[3], tip[3], off = 0;
    axes(&e->scene.seen, r, u, b);
    along(eye, e->scene.seen.at, b, e->scene.seen.distance);
    for (int k = 0; k < 4; k++) {
        camera3d_ray(&game, k == 0 || k == 3 ? 0 : 1920, k < 2 ? 0 : 1080, 1920, 1080, from, way);
        along(corner[k], from, way, 1);
    }
    for (int i = 0; i < 3; i++) off += (from[i] - eye[i]) * (from[i] - eye[i]);
    const float near = fminf(fmaxf((sqrtf(off) - 2) / 4, 0), 1);             // just before one's own eye it would only be in the way
    const uint32_t color = alpha(UI_RGB(0xE2E0DA), strength(t) * near);
    if (near <= 0) return;
    for (int k = 0; k < 4; k++) {
        const float *a = corner[k], *c = corner[(k + 1) & 3];
        line_on(e, a[0], a[1], a[2], c[0], c[1], c[2], color, 1.4f);
        if (game.angle > 0) line_on(e, from[0], from[1], from[2], a[0], a[1], a[2], color, 1.4f);
    }
    axes(&game, r, u, b);
    for (int i = 0; i < 3; i++) tip[i] = (corner[0][i] + corner[1][i]) * 0.5f + u[i] * 0.23f;     // this side is up
    line_on(e, corner[0][0], corner[0][1], corner[0][2], tip[0], tip[1], tip[2], color, 1.4f);
    line_on(e, corner[1][0], corner[1][1], corner[1][2], tip[0], tip[1], tip[2], color, 1.4f);
}

void ed_frame_thing(Editor *e, const World *w, uint32_t index, uint32_t color, uint32_t lines) {              // the corners of the box around it, with at most so many
    Place3D place;
    float low[3], high[3], a[3], b[3], mid[3];
    box_of(e, w, index, &place, low, high);
    for (int k = 0; k < 4 && lines < 24; k++) {            // the ones on the ground go 0, 1, 5, 4
        static const int GROUND[] = {0, 1, 5, 4};
        corner_of(&place, low, high, GROUND[k], a), corner_of(&place, low, high, GROUND[(k + 1) & 3], b);
        add3d_line(&e->room.list, a, b, color, 2 * e->scale, false);
    }
    for (int from = 0; from < 8 && lines >= 24; from++) {
        corner_of(&place, low, high, from, a);
        for (int axis = 0; axis < 3; axis++) {
            corner_of(&place, low, high, from ^ (1 << axis), b);
            float far = 0;
            for (int k = 0; k < 3; k++) far += (b[k] - a[k]) * (b[k] - a[k]);
            far = sqrtf(far);
            if (far < 0.01f) continue;
            const float part = fminf(0.25f, fmaxf(0.6f, far * 0.08f) / far);
            along(mid, a, (const float[3]){b[0] - a[0], b[1] - a[1], b[2] - a[2]}, part);
            if (lines >= 72) add3d_line(&e->room.list, a, mid, DARK_LINE, 4 * e->scale, false);
            if (lines >= 48) add3d_line(&e->room.list, a, mid, alpha(color, 0.35f), 1.5f * e->scale, true);       // through whatever stands before it
            add3d_line(&e->room.list, a, mid, color, 2 * e->scale, false);
        }
    }
}
static void frames(Editor *e, const World *w, const SceneTab *t) {
    const uint32_t lines = lines_of_frame(e, t);
    for (uint32_t n = 0; n < t->chosen_count; n++) {
        const uint32_t i = world_index(w, t->chosen[n]);
        if (i != NO_THING) ed_frame_thing(e, w, i, n + 1 == t->chosen_count ? UI_ACCENT : UI_RGB(0xE8CF9A), lines);
    }
}

void ed_view_frame(Editor *e) {
    SceneView *s = &e->scene;
    const SceneTab *t = ed_scene(e);
    if (!s->visible || !t) return;
    const World *w = ed_scene_world(e);
    if (!w) {
        s->visible = false;
        return;
    }
    if (s->clips) {                                        // the room itself does not change: this is another one, a moment later
        s->clip_time += e->seconds;
        *s->spare = *w;
        const uint32_t time = (uint32_t)prop_find(&THING_TABLE, "clip_time", 9);
        for (uint32_t i = 0; i < w->count; i++) {
            const Thing *one = &w->things[i];
            if (one->clip[0] || one->frames > 1) world_set(s->spare, one->id, time, &(PropValue){.n = {(double)(one->clip_time + s->clip_time * one->clip_speed)}}, NULL);
        }
        w = s->spare;
    }
    room_picture(&e->room.list, w, 1, e->room.art, &s->seen, 0);
    w = s->world;
    if (w->scene.side && w->scene.fog_end > 0 && s->seen.distance > w->scene.camera_distance) {          // seen from further away, layers have the haze that they have in the game
        const float more = s->seen.distance - w->scene.camera_distance;
        e->room.list.look.fog_from += more, e->room.list.look.fog_to += more;
    }
    if (s->aids) grid(e), shapes(e, w, t), lamps(e, w, t);
    if (w->scene.side && (s->aids || s->tool == TOOL_LAND)) ed_land_lines(e, w);
    if (s->aids && t->from != VIEW_GAME && w->count && !w->scene.side) sun(e, w, t), camera(e, w, t);
    ed_grab_lines(e);
    frames(e, w, t);
}

bool ed_view_moves(const Editor *e) {
    const SceneView *s = &e->scene;
    if (!s->visible) return false;
    const Tab *t = &e->tabs[e->tab];
    return s->fly || s->clips || (t->scene && t->scene->glide < 1);
}

// ---- what lies over the picture ----
static bool hinted(const Editor *e) { return (e->looked >> 3 & 1) + (e->looked >> 4 & 1) + (e->looked >> 5 & 1) < 2; }           // until somebody has used two of the three
#define CHIP UI_RGBA(0x14, 0x15, 0x18, 180)                // under small letters: they can be read on every floor
static Rect turner_of(const Editor *e);
static void numbers(Editor *e, ViewFrom from) {            // metres, where the strong lines of the grid leave the picture
    static const uint32_t COLORS[3] = {UI_RGB(0xEFA7A3), UI_RGB(0x9DC0F2), UI_RGB(0xA6D8AB)};
    const SceneView *s = &e->scene;
    const Grid g = grid_of(e);
    const Rect in = {s->shown.x + 10, s->shown.y + 48, s->shown.w - 20, s->shown.h - (from != VIEW_FREE ? 92 : hinted(e) ? 84 : 60)};     // what stands at the lower edge covers no number
    const Rect corner = ui_inset(turner_of(e), -20);       // and what turns the picture covers none
    Rect taken[2 * GRID];
    int count = 0;
    for (int axis = 0; axis < 2; axis++) {
        for (int i = -GRID / g.bold; i <= GRID / g.bold; i++) {
            const float at = g.mid[axis] + (float)i * g.step;
            float best_x = 0, best_y = 0, best = -1e9f;
            for (int k = 0; k <= 48; k++) {                // the last place along the line that is still in the picture: the first axis at the bottom, the second at the left
                const float other = g.mid[!axis] + g.half * 0.8f * ((float)k / 24 - 1);
                float x, y, point[3];
                on_grid(&g, axis ? other : at, axis ? at : other, point);
                if (!ed_view_spot(e, point, &x, &y) || !ui_inside(in, x, y) || ui_inside(corner, x, y)) continue;
                const float score = axis ? -x : y;
                if (score > best) best = score, best_x = x, best_y = y;
            }
            // A line that leaves the picture at its side has its number among those of the other axis.
            bool free = best > -1e8f && (axis || (best_x > in.x + 20 && best_x < in.x + in.w - 20));
            const Rect here = {best_x - 24, best_y - 8, 48, 16};
            for (int k = 0; k < count; k++) free = free && (fabsf(taken[k].x - here.x) > 34 || fabsf(taken[k].y - here.y) > 24);
            if (!free) continue;
            if (count < (int)(sizeof taken / sizeof *taken)) taken[count++] = here;
            char text[24];
            ed_text(text, sizeof text, "%g", (double)((axis ? g.second : g.first) == 2 && at != 0 ? -at : at));                 // y grows into the picture
            ui_fill(ui_middle(here, ui_width(FONT_TEXT, 12, text) + 8, 16), CHIP, 4);
            ui_text_font(here, FONT_TEXT, 12, text, fabsf(at) < 0.001f ? UI_TEXT : COLORS[axis ? g.second : g.first], UI_CENTRE);
        }
    }
}

// ---- the axes in the corner: they show which way x, y and z point, turn the picture, and lead to the views along them ----
enum { TURNER = 88, TURNER_ARM = 30, BALL = 9, ROUND_BUTTON = 28, ROUND_BUTTONS = 3 };
static Rect card_of(const SceneView *s) { return (Rect){roundf(s->shown.x + s->shown.w * 0.5f - 175), s->shown.y + 56, 350, 136}; }

static Rect turner_of(const Editor *e) {                   // with its buttons; nothing where there is no room for it
    const SceneView *s = &e->scene;
    Rect r = {s->shown.x + s->shown.w - 8 - TURNER, s->shown.y + BAR + 16, TURNER, TURNER + 6 + ROUND_BUTTONS * (ROUND_BUTTON + 4)};
    const Rect land = ed_land_bar_of(e), card = card_of(s);
    if (s->tool == TOOL_LAND && land.x + land.w + 4 > r.x) r.y = land.y + land.h + 6;
    if (s->world->count == 0 && !ed_side(e) && card.x + card.w + 4 > r.x) return (Rect){0};
    const float left = s->shown.y + s->shown.h - 44 - r.y; // what stands at the lower edge
    if (left < TURNER) return (Rect){0};
    if (left < r.h || s->shown.w < 420) r.h = TURNER;      // the mouse and the keys do what the buttons do
    return r;
}

typedef struct { ViewFrom from; float x, y, deep; } Ball;
static void balls_of(const Editor *e, Rect r, Ball out[6]) {         // the farthest first
    static const ViewFrom ENDS[3][2] = {{VIEW_RIGHT, VIEW_LEFT}, {VIEW_ABOVE, VIEW_BELOW}, {VIEW_FRONT, VIEW_BACK}};
    float a[3][3];
    axes(&e->scene.seen, a[0], a[1], a[2]);
    for (int n = 0; n < 6; n++) {
        const int axis = n >> 1;
        const float way = n & 1 ? -1.0f : 1.0f;
        const Ball one = {ENDS[axis][n & 1], r.x + TURNER * 0.5f + a[0][axis] * way * TURNER_ARM, r.y + TURNER * 0.5f - a[1][axis] * way * TURNER_ARM, a[2][axis] * way};
        int at = n;
        for (; at > 0 && out[at - 1].deep > one.deep; at--) out[at] = out[at - 1];
        out[at] = one;
    }
}
static ViewFrom ball_under(const Editor *e, Rect r) {
    Ball balls[6];
    balls_of(e, r, balls);
    for (int i = 5; i >= 0; i--)
        if (hypotf(e->ui.x - balls[i].x, e->ui.y - balls[i].y) <= BALL) return balls[i].from;
    return VIEW_FREE;
}

static uint32_t between(uint32_t a, uint32_t b, float part) {        // solid colours
    uint32_t out = 0xFF000000u;
    for (int k = 0; k < 24; k += 8) out |= (uint32_t)((float)(a >> k & 255) * (1 - part) + (float)(b >> k & 255) * part + 0.5f) << k;
    return out;
}

static bool round_button(Rect r, const char *icon, const char *tip, bool on, UiMouse *m) {
    const UiId id = ui_id(tip);
    *m = ui_mouse(id, r);
    ui_note(tip, r);
    ui_tip(id, r, tip);
    ui_fill(r, m->over ? UI_RGBA(0x3A, 0x3E, 0x46, 240) : UI_RGBA(0x1C, 0x1E, 0x22, 220), ROUND_BUTTON * 0.5f);
    ui_icon(r, icon, 15, on ? UI_ACCENT : m->over ? UI_TEXT : UI_DIM);
    return m->pressed;
}

static void turner(Editor *e, const World *w, SceneTab *t) {
    static const char *const NAMES[2][3] = {{"x", "z", "y"}, {"-x", "-z", "-y"}};
    static const char *const TIPS[VIEW_COUNT] = {[VIEW_ABOVE] = "From above (7 on the number pad)", [VIEW_BELOW] = "From below (Ctrl+7)", [VIEW_FRONT] = "From the front (1)",
                                                 [VIEW_BACK] = "From behind (Ctrl+1)", [VIEW_RIGHT] = "From the right (3)", [VIEW_LEFT] = "From the left (Ctrl+3)"};
    SceneView *s = &e->scene;
    const Rect all = turner_of(e), r = {all.x, all.y, TURNER, TURNER};
    if (all.w <= 0) return;
    const float x = r.x + TURNER * 0.5f, y = r.y + TURNER * 0.5f;
    const UiId id = ui_id("the axes");
    const UiMouse m = ui_mouse(id, r);
    const bool turns = s->hand == HAND_TURN && s->button == 1 && ui_inside(r, s->press_x, s->press_y);
    const ViewFrom ball = m.over && !turns ? ball_under(e, r) : VIEW_FREE;
    ui_note("the axes", r);
    if (m.pressed && s->hand == HAND_FREE) {
        take(e, w, t, HAND_TURN, 1);
        memcpy(s->pivot, t->camera.at, sizeof s->pivot);   // nothing is under the mouse here: around the middle
        s->ball = ball;
    }
    if (m.over || turns) ui_fill(r, UI_RGBA(0x50, 0x55, 0x60, turns ? 120 : 90), TURNER * 0.5f);
    Ball balls[6];
    balls_of(e, r, balls);
    for (int i = 0; i < 6; i++) {
        const Ball *b = &balls[i];
        const int axis = AXES[b->from].axis;
        const bool front = b->from == VIEW_RIGHT || b->from == VIEW_ABOVE || b->from == VIEW_BACK, hot = ball == b->from;       // front: the end that has the letter
        const uint32_t color = between(UI_RGB(0x24262B), AXIS_COLORS[axis], 0.68f + 0.32f * b->deep);         // darker, the farther away
        const Rect at = {b->x - BALL, b->y - BALL, 2 * BALL, 2 * BALL};
        if (front) ui_line(x, y, x + (b->x - x) * 0.8f, y + (b->y - y) * 0.8f, 2, color);
        ui_fill(at, front ? color : between(UI_RGB(0x24262B), color, 0.35f), BALL);
        if (!front) ui_frame(at, color, BALL, 1.5f);
        if (hot) ui_frame(ui_inset(at, -1), UI_TEXT, BALL + 1, 1.5f);
        if (front || hot) ui_text_font((Rect){at.x, at.y - 0.5f, at.w, at.h}, FONT_BOLD, 11, NAMES[!front][axis], front ? UI_RGB(0x141518) : UI_TEXT, UI_CENTRE);
        ui_note(TIPS[b->from], at);
        if (hot) ui_tip(ui_id(TIPS[b->from]), at, TIPS[b->from]);
    }
    if (all.h <= TURNER) return;
    Rect one = {r.x + r.w - ROUND_BUTTON - 8, r.y + r.h + 6, ROUND_BUTTON, ROUND_BUTTON};
    UiMouse on;
    if (round_button(one, ICON_ZOOM_IN, "Drag up: nearer, down: farther (Wheel)", s->hand == HAND_ZOOM, &on) && s->hand == HAND_FREE) take(e, w, t, HAND_ZOOM, 1);
    one.y += ROUND_BUTTON + 4;
    if (round_button(one, ICON_HAND, "Drag: push the picture (Shift + middle mouse)", s->hand == HAND_PUSH, &on) && s->hand == HAND_FREE) take(e, w, t, HAND_PUSH, 1);
    one.y += ROUND_BUTTON + 4;
    round_button(one, ICON_BOX, "With perspective, or without (5 on the number pad)", t->flat && t->from == VIEW_FREE, &on);
    if (on.clicked) toggle_flat(e, t);
}

static void icons(Editor *e, const World *w, const SceneTab *t) {
    for (uint32_t i = 0; i < w->count; i++) {
        Rect at;
        const char *icon;
        uint32_t color;
        const bool chosen = ed_chosen(t, w->things[i].id);
        if (!icon_place(e, w, i, &at)) continue;
        ed_thing_look(w, i, &icon, &color);
        if (w->things[i].lamp_range > 0) {                 // in the colour of its light, but always to be seen
            const uint32_t c = w->things[i].lamp;
            color = UI_RGBA(127 + (c >> 25), 127 + (c >> 17 & 127), 127 + (c >> 9 & 127), 255);
        }
        ui_fill(at, UI_RGBA(0x14, 0x15, 0x18, 200), ICON_SIZE * 0.5f);
        ui_frame(at, chosen ? UI_ACCENT : UI_RGBA(255, 255, 255, 40), ICON_SIZE * 0.5f, chosen ? 2 : 1);
        ui_icon(at, icon, 14, color);
    }
}

static void game_frame(const SceneView *s, float scale) {  // what the canvas of the game shows, and around it what a player never sees
    const PlatView v = plat_view(s->width, s->height);
    const Rect all = s->shown, in = {all.x + v.x / scale, all.y + v.y / scale, CANVAS_W * v.scale / scale, CANVAS_H * v.scale / scale};
    const uint32_t dark = UI_RGBA(0, 0, 0, 130);
    ui_fill((Rect){all.x, all.y, all.w, in.y - all.y}, dark, 0);
    ui_fill((Rect){all.x, in.y + in.h, all.w, all.y + all.h - in.y - in.h}, dark, 0);
    ui_fill((Rect){all.x, in.y, in.x - all.x, in.h}, dark, 0);
    ui_fill((Rect){in.x + in.w, in.y, all.x + all.w - in.x - in.w, in.h}, dark, 0);
    ui_frame(in, UI_RGBA(0xD9, 0xA4, 0x41, 170), 0, 1);
}

static void bar(Rect r) {
    ui_fill(r, UI_RGBA(0x1C, 0x1E, 0x22, 236), ROUND);
    ui_frame(r, UI_RGBA(255, 255, 255, 14), ROUND, 1);
}

void ed_view_stand(const Editor *e, float x, float y, float out[3]) {
    const Camera3D *c = &e->scene.seen;
    const int usual = ed_side(e) ? 2 : 1;
    float from[3], way[3];
    ed_view_ray(e, x, y, from, way);
    if (ed_on_stage(e, from, way, 0, out) && (c->angle <= 0 || hypotf(out[0] - from[0], out[2] - from[2]) <= 200)) return;
    if (c->angle > 0) along(out, from, way, 10);           // it looks at the sky
    else if (!ed_on_facing(from, way, ed_facing(e), c->at[ed_facing(e)], out)) memcpy(out, c->at, 3 * sizeof *out);                  // over the ground: then where it looks
    out[usual] = 0;
}
void ed_view_middle(const Editor *e, float out[3]) {
    const SceneView *s = &e->scene;
    ed_view_stand(e, s->shown.x + s->shown.w * 0.5f, s->shown.y + s->shown.h * 0.5f, out);
    out[ed_side(e) ? 2 : 1] = 0;
}

// One of several that is chosen, such as a tool: in the colour of what is chosen everywhere. A switch that is on, such as the grid, stays grey,
// so that five lit buttons do not all look the same.
static bool choice(Rect r, const char *icon, const char *name, const char *tip, bool on) {
    const UiId id = ui_id(tip);
    const UiMouse m = ui_mouse(id, r);
    ui_note(tip, r);
    ui_tip(id, r, tip);
    if (on) ui_fill(r, UI_RGB(0x282B31), 4);
    else if (m.over) ui_fill(r, UI_HOVER, 4);
    ui_icon(ui_cut_left(&r, 28), icon, 16, on ? UI_ACCENT : m.over ? UI_TEXT : UI_DIM);
    if (name) ui_text(r, name, on || m.over ? UI_TEXT : UI_DIM, UI_LEFT);
    return m.clicked;
}
static const char *plan_of(const SceneView *s) { return s->world->scene.side ? "Front" : "Top"; }
static float views_wide(const SceneView *s) {              // with words where there is room for them
    return 152 + (s->shown.w > 700 ? ui_width(FONT_TEXT, UI_SIZE, plan_of(s)) + ui_width(FONT_TEXT, UI_SIZE, "Game") + 16 : 0);
}
static void view_bar(Editor *e, SceneTab *t, Rect r) {
    SceneView *s = &e->scene;
    bar(r);
    r = ui_inset(r, 3);
    if (ed_tool(ui_cut_left(&r, 28), ICON_GRID_3X3, "Grid, shapes, reach of lamps, camera (Shift+Alt+Z)", s->aids, true)) s->aids = !s->aids;
    if (ed_tool(ui_cut_left(&r, 28), s->clips ? ICON_PAUSE : ICON_FOOTPRINTS, s->clips ? "Hold the animations" : "Play the animations", s->clips, true)) s->clips = !s->clips, s->clip_time = 0;
    ui_cut_left(&r, 6);
    if (ed_tool(ui_cut_left(&r, 28), ICON_SCAN_SEARCH, "Show all of it, or what is chosen (F)", false, true)) ed_view_show(e);
    const bool words = s->shown.w > 700;
    const ViewFrom plan = usual_axis(e);
    if (choice(ui_cut_left(&r, words ? 36 + ui_width(FONT_TEXT, UI_SIZE, plan_of(s)) : 28), ICON_ARROW_DOWN, words ? plan_of(s) : NULL, AXES[plan].name, t->from == plan)) ed_view_from(e, plan);
    if (choice(ui_cut_left(&r, words ? 36 + ui_width(FONT_TEXT, UI_SIZE, "Game") : 28), ICON_CAMERA, words ? "Game" : NULL, "As the game sees it", t->from == VIEW_GAME)) ed_view_from(e, VIEW_GAME);
}

static void snap_menu(Editor *e) {                         // how far one step goes
    Rect in;
    if (!ui_popup("snap", 220, 3 * 30 + 12, &in)) return;
    static const char *const NAMES[2] = {"Move and scale", "Turn"}, *const UNITS[2] = {"m", "\xC2\xB0"};
    Rect row = ui_cut_top(&in, 30);
    ui_check(ui_inset(row, 2), "In steps (N)", &e->snap);
    for (int i = 0; i < 2; i++) {
        row = ui_inset(ui_cut_top(&in, 30), 2);
        ui_text(ui_cut_left(&row, 110), NAMES[i], UI_DIM, UI_LEFT);
        ui_text(ui_cut_right(&row, 16), UNITS[i], UI_FAINT, UI_RIGHT);
        if (i == 0) ui_number(row, "snap metres", NULL, 0, &e->snap_by, 0.05f, 0.01f, 100, NULL);
        else ui_number(row, "snap degrees", NULL, 0, &e->snap_turn, 5, 0.1f, 180, NULL);
    }
    ui_popup_end();
}

enum { TOOLS_W = 74 + 6 + 3 * 28 + 6 + 28 + 66 + 6, NARROW_W = 28 + 6 + 3 * 28 + 6 + 28 + 20 + 6, LAND_W = 28 };      // LAND_W more in a side room
static void tool_bar(Editor *e, Rect r, bool narrow) {     // narrow: without words, so that both bars have room in the smallest window
    SceneView *s = &e->scene;
    static const char *const ICONS[TOOL_COUNT] = {ICON_MOVE, ICON_ROTATE_CW, ICON_SCALING, ICON_PENCIL}, *const TIPS[TOOL_COUNT] = {"Pull arrows to move it (W). Without them: G", "Pull a ring to turn it (W). Without it: R", "Pull cubes to scale it (W). Without them: S", "Paint the land (B)"};
    const float x = r.x;
    bar(r);
    r = ui_inset(r, 3);
    if (narrow ? ed_tool(ui_cut_left(&r, 28), ICON_PLUS, "Add", false, true) : ui_button_icon(ui_cut_left(&r, 74), ICON_PLUS, "Add", false)) ed_want_add(e), s->add_x = x, s->add_y = r.y + r.h + 8;
    ui_cut_left(&r, 6);
    for (int i = 0; i < (ed_side(e) ? TOOL_COUNT : TOOL_LAND); i++)
        if (choice(ui_cut_left(&r, 28), ICONS[i], NULL, TIPS[i], s->tool == (Tool)i)) s->tool = (Tool)i;
    ui_cut_left(&r, 6);
    if (ed_tool(ui_cut_left(&r, 28), ICON_MAGNET, "In steps (N). Hold Ctrl for the other way", e->snap, true)) e->snap = !e->snap;
    char text[32];
    if (s->tool == TOOL_TURN) ed_text(text, sizeof text, "%g\xC2\xB0", (double)e->snap_turn);
    else ed_text(text, sizeof text, "%g m", (double)e->snap_by);
    const UiMouse m = ui_mouse(ui_id("steps"), r);
    ui_note("How far one step goes", r);
    ui_tip(ui_id("steps"), r, "How far one step goes");
    if (m.over) ui_fill(r, UI_HOVER, 4);
    if (m.pressed) ui_open("snap", r.x, r.y + r.h + 6);
    ui_icon(ui_cut_right(&r, 16), ICON_CHEVRON_DOWN, 12, UI_FAINT);
    if (!narrow) ui_text(r, text, e->snap ? UI_TEXT : UI_FAINT, UI_CENTRE);
    snap_menu(e);
}

static void empty_card(Editor *e) {
    Rect in = card_of(&e->scene);
    ui_fill(in, UI_RGBA(0x17, 0x15, 0x1A, 235), ROUND);
    ui_frame(in, UI_RGBA(255, 255, 255, 14), ROUND, 1);
    ui_cut_top(&in, 12);
    ui_text_font(ui_cut_top(&in, 20), FONT_BOLD, 14, "This room is empty", UI_TEXT, UI_CENTRE);
    ui_text(ui_cut_top(&in, 20), "Begin with a floor. Then add walls, a lamp and a hero.", UI_DIM, UI_CENTRE);
    ui_cut_top(&in, 6);
    if (ui_button_icon(ui_middle(ui_cut_top(&in, 32), 144, 32), ICON_GRID_3X3, "Add a floor", true)) ed_add_recipe(e, "Floor");
    ui_cut_top(&in, 6);
    ui_text_font(ui_cut_top(&in, 18), FONT_TEXT, 12, "Or drag a file from Files into the room.", UI_FAINT, UI_CENTRE);
}

// ---- the lower edge: where one is, and what the mouse can do ----
static const char *where_from(ViewFrom from) { return from == VIEW_GAME ? "As the game sees it" : AXES[from].name; }
static Rect pill_of(const Editor *e, ViewFrom from) {
    const SceneView *s = &e->scene;
    const float w = ui_width(FONT_TEXT, UI_SIZE, where_from(from)) + ui_width(FONT_TEXT, UI_SIZE, "Back to free view") + 46;
    return (Rect){roundf(s->shown.x + (s->shown.w - w) * 0.5f), s->shown.y + s->shown.h - 40, w, 28};
}
static void back_pill(Editor *e, SceneTab *t) {
    Rect r = pill_of(e, t->from);
    const char *where = where_from(t->from);
    ui_fill(r, UI_RGBA(0x1C, 0x1E, 0x22, 236), 14);
    ui_frame(r, UI_RGBA(255, 255, 255, 24), 14, 1);
    ui_cut_left(&r, 12);
    ui_text(ui_cut_left(&r, ui_width(FONT_TEXT, UI_SIZE, where) + 8), where, UI_DIM, UI_LEFT);
    if (ui_button(ui_inset(r, 3), "Back to free view")) ed_view_from(e, t->from);
}
static void hint(Editor *e) {
    const SceneView *s = &e->scene;
    if (!hinted(e)) return;
    const char *text = s->shown.w > 560 ? "Middle mouse: turn. Shift + middle mouse: push. Wheel: nearer. F: show what is chosen" : "Middle mouse: turn. Wheel: nearer";
    const Rect r = {s->shown.x + 12, s->shown.y + s->shown.h - 30, ui_width(FONT_TEXT, 12, text) + 12, 18};
    ui_fill(r, CHIP, 4);
    ui_text_font(r, FONT_TEXT, 12, text, UI_RGB(0xC9C7C0), UI_CENTRE);
}

static Camera3D seen_from(const SceneView *s, const World *w, const SceneTab *t) { return t->from == VIEW_GAME ? room_camera(w, 1, (uint32_t)s->width, (uint32_t)s->height) : t->camera; }
void ed_view(Editor *e, Rect r) {
    SceneView *s = &e->scene;
    SceneTab *t = ed_scene(e);
    const World *w = s->world;
    const float scale = e->scale;
    s->width = (int)(r.w * scale), s->height = (int)(r.h * scale);
    if (s->width < 64 || s->height < 64) return;
    s->pixels_x = floorf(r.x * scale + 0.5f), s->pixels_y = floorf(r.y * scale + 0.5f);
    s->shown = (Rect){s->pixels_x / scale, s->pixels_y / scale, (float)s->width / scale, (float)s->height / scale};
    s->visible = true;
    if (!t->placed) first_look(e, w, t);
    glide(t, e->seconds);
    if (!ed_by_keys(e)) s->seen = seen_from(s, w, t);      // the camera of the game goes with the hero, and he with the mouse: it waits until he stands

    const bool side = ed_side(e);
    if (!side && s->tool == TOOL_LAND) s->tool = TOOL_MOVE;
    const float more = side ? LAND_W : 0;
    const bool narrow = s->shown.w < TOOLS_W + more + views_wide(s) + 3 * 8;
    const Rect right = {s->shown.x + s->shown.w - 8 - views_wide(s), s->shown.y + 8, views_wide(s), BAR}, left = {s->shown.x + 8, s->shown.y + 8, (narrow ? NARROW_W : TOOLS_W) + more, BAR};
    const bool covered = ui_inside(right, e->ui.x, e->ui.y) || ui_inside(left, e->ui.x, e->ui.y) || (!w->count && !side && ui_inside(card_of(s), e->ui.x, e->ui.y))
        || (s->tool == TOOL_LAND && ui_inside(ed_land_bar_of(e), e->ui.x, e->ui.y))
        || (w->count && t->from != VIEW_FREE && ui_inside(pill_of(e, t->from), e->ui.x, e->ui.y));
    const float steps = covered ? 0 : ui_wheel(s->shown);
    if (steps != 0) wheel(e, w, t, steps), e->looked |= 16;
    mouse(e, w, t, covered || (ui_inside(turner_of(e), e->ui.x, e->ui.y) && !went_down(e, 3)));
    fly(e, t);
    if (!ed_by_keys(e)) s->seen = seen_from(s, w, t);      // the answer is in this very frame

    ui_clip(s->shown);
    if (t->from == VIEW_GAME) game_frame(s, scale);
    else if (s->aids) numbers(e, t->from);
    icons(e, w, t);
    float at[3], x, y;
    if (s->aids && t->from != VIEW_GAME && w->count && !side && sun_place(w, at) && ed_view_spot(e, at, &x, &y) && ui_inside(s->shown, x, y))
        ui_icon((Rect){x - 10, y - 10, 20, 20}, ICON_SUN, 18, alpha(LAMP_COLOR, strength(t)));
    const bool by_keys = ed_by_keys(e);
    if (by_keys) ed_grab_draw(e);
    else if (t->chosen_count && s->tool != TOOL_LAND && s->hand != HAND_BOX && s->hand != HAND_CARRY) ed_handles_draw(e, w, t);
    if (s->hand == HAND_BOX && s->moved) {
        const Rect box = {fminf(s->press_x, e->ui.x), fminf(s->press_y, e->ui.y), fabsf(e->ui.x - s->press_x), fabsf(e->ui.y - s->press_y)};
        ui_fill(box, UI_RGBA(0xD9, 0xA4, 0x41, 30), 0);
        ui_frame(box, UI_ACCENT, 0, 1);
    }
    turner(e, w, t);
    if (!w->count && !side) empty_card(e);
    else if (by_keys) (void)0;                             // it says there what the keys do now
    else if (t->from != VIEW_FREE) back_pill(e, t);
    else hint(e);
    ed_handles_text(e);
    tool_bar(e, left, narrow);
    if (s->tool == TOOL_LAND) ed_land_bar(e);
    view_bar(e, t, right);
    ui_unclip();
    ui_frame(ui_inset(s->shown, -4), UI_BACK, ROUND + 4, 4.5f);              // round corners, as the game's picture has them
}
