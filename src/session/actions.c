// What the player wants in a room: the mouse, the keys or a gamepad as actions, a way to go and a point to aim at.
// Everything here is part of the simulation, so the camera is the one of the world without its shake, and never the drawn one.
#include "session/inner.h"
#include <math.h>

enum { ACTIONS_ALL = (1 << ACTION_COUNT) - 1 };
#define PAD_AIM 5.0f                    // metres from the hero to where a gamepad aims
#define AIM_FAR 200.0f                  // a cursor on the horizon aims this far

static uint8_t held_actions(const InputFrame *in) {
    static const struct { uint8_t action; uint16_t key; } KEYS[] = {
        {ACTION_ATTACK, KEY_ATTACK}, {ACTION_SPECIAL, KEY_SPECIAL}, {ACTION_DASH, KEY_LENS}, {ACTION_USE, KEY_USE},
        {ACTION_FIRST, KEY_CONNECT}, {ACTION_SECOND, KEY_REFUSE}, {ACTION_MENU, KEY_MENU}, {ACTION_JUMP, KEY_JUMP},
    };
    uint8_t held = 0;
    for (size_t i = 0; i < sizeof KEYS / sizeof *KEYS; i++) held |= in->keys & KEYS[i].key ? KEYS[i].action : 0;
    held |= in->buttons & BUTTON_LEFT ? ACTION_ATTACK : 0;
    held |= in->buttons & BUTTON_RIGHT ? ACTION_SPECIAL : 0;
    return held;
}

// What a desk game knows of keys and sticks, too: what is held now. When it began the game remembers itself, for a desk saves nothing of it.
void steer_input(const InputFrame *in, ScriptInput *out) {
    out->down = held_actions(in);
    out->steer_x = (float)in->move_x / 127, out->steer_y = (float)in->move_y / 127;
    out->gamepad = (in->keys & KEY_PAD) != 0;
    out->wheel = input_wheel(in);
}

// A stick, right and down, as a way on the ground of the room: up is always away from the camera.
static void on_ground(float turn, int8_t x, int8_t y, float *out_x, float *out_z) {
    float s, c;
    world_direction(turn, &s, &c);
    const float right = (float)x / 127, down = (float)y / 127;
    float gx = right * c + down * s, gz = down * c - right * s;
    const float length = sqrtf(gx * gx + gz * gz);
    if (length > 1) gx /= length, gz /= length;
    *out_x = gx;
    *out_z = gz;
}

static float in_room(float v) { return v > WORLD_FAR ? WORLD_FAR : v < -WORLD_FAR ? -WORLD_FAR : v; }

// The ray through a point of the canvas, down to the ground at height 0. The 1080 units of the canvas are as high as the angle of
// the camera, in every window: a taller one shows more above and below.
static void aim_at_cursor(const WorldView *v, const InputFrame *in, float *x, float *z) {
    float st, ct, sp, cp, sa, ca;
    world_direction(v->turn, &st, &ct);
    world_direction(v->pitch, &sp, &cp);
    world_direction(v->angle * 0.5f, &sa, &ca);
    const float half = sa / ca, u = ((float)in->cursor_x / 16 - 960) / 540 * half, w = (540 - (float)in->cursor_y / 16) / 540 * half;
    const float forward[3] = {-st * cp, -sp, -ct * cp}, right[3] = {ct, 0, -st}, up[3] = {-st * sp, cp, -ct * sp};
    float from[3], way[3];
    for (int i = 0; i < 3; i++) {
        const float side = right[i] * u + up[i] * w;
        from[i] = v->at[i] - forward[i] * v->distance + (v->flat ? side * v->distance : 0);
        way[i] = forward[i] + (v->flat ? 0 : side);
    }
    const float flat_way = sqrtf(way[0] * way[0] + way[2] * way[2]);
    float t = way[1] < 0 ? from[1] / -way[1] : -1;             // how often `way` goes into the way down
    // Without perspective nothing is behind the eye: a point that starts under the ground goes back up to it.
    const bool horizon = !(way[1] < 0) || (t < 0 && !v->flat) || fabsf(t) * flat_way > AIM_FAR;
    if (horizon) t = flat_way > 1e-6f ? AIM_FAR / flat_way : 0;
    *x = in_room(from[0] + way[0] * t);
    *z = in_room(from[2] + way[2] * t);
}

// In a side room: down to the plane on which he is.
static float depth_of_play(const World *w) {
    const uint32_t hero = world_index(w, world_followed(w));
    return hero == NO_THING ? 0 : w->bodies[hero].at[2];
}
static void aim_in_picture(const WorldView *v, float plane, const InputFrame *in, float *x, float *z) {
    float sa, ca;
    world_direction(v->angle * 0.5f, &sa, &ca);
    const float half = sa / ca * (v->flat ? v->distance : v->distance + v->at[2] - plane);
    *x = in_room(v->at[0] + ((float)in->cursor_x / 16 - 960) / 540 * half);
    *z = in_room(-(v->at[1] + (540 - (float)in->cursor_y / 16) / 540 * half));
}

static void aim_with_pad(const World *w, const WorldView *v, const InputFrame *in, const ScriptInput *now, float *x, float *z) {
    const uint32_t hero = world_index(w, world_followed(w));
    const Place at = hero == NO_THING ? (Place){.at = {v->at[0], v->at[1], v->at[2]}, .turn = v->turn + 180} : world_place(w, hero, 1);
    const bool side = w->scene.side && hero != NO_THING;
    float ax, az;
    on_ground(v->turn, in->aim_x, in->aim_y, &ax, &az);
    if (!in->aim_x && !in->aim_y) ax = now->move_x, az = now->move_z;
    const float length = sqrtf(ax * ax + az * az);
    if (length > 0) ax /= length, az /= length;
    else if (side) world_direction(world_looks(w, hero), &ax, &az);
    else world_direction(at.turn, &ax, &az);                   // nobody pushes anything: straight ahead
    *x = in_room((side ? w->bodies[hero].mid[0] : at.at[0]) + ax * PAD_AIM);
    *z = in_room((side ? w->bodies[hero].mid[1] : at.at[2]) + az * PAD_AIM);
}

void room_input(const World *w, const InputFrame *in, Actions *a, ScriptInput *out) {
    const uint8_t held = held_actions(in);
    out->down = held;
    out->went_down = held & (uint8_t)~a->held;
    out->went_up = a->held & (uint8_t)~held;
    a->held = held;
    a->went_down |= out->went_down;
    a->went_up |= out->went_up;
    const WorldView v = world_view(w, 1);
    on_ground(v.turn, in->move_x, in->move_y, &out->move_x, &out->move_z);
    out->aims = true;
    out->side = w->scene.side;
    out->gamepad = (in->keys & KEY_PAD) != 0;
    if (in->keys & KEY_PAD) aim_with_pad(w, &v, in, out, &out->aim_x, &out->aim_z);
    else if (w->scene.side) aim_in_picture(&v, depth_of_play(w), in, &out->aim_x, &out->aim_z);
    else aim_at_cursor(&v, in, &out->aim_x, &out->aim_z);
}

// Kinds stand still while the room does, but what was pressed meanwhile is told to them afterwards.
void room_input_for_kinds(Actions *a, bool frozen, ScriptInput *in) {
    if (frozen) return;
    in->went_down = a->went_down;
    in->went_up = a->went_up;
    a->went_down = a->went_up = 0;
}

bool actions_ok(const Actions *a) { return !((a->held | a->went_down | a->went_up) & ~ACTIONS_ALL) && !a->zero; }
