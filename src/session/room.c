// The room as a picture: every thing of a World as a model, a sprite and a lamp in a List3D. It only looks at the world, and
// nothing in here reaches the rules, so it may use what the simulation may not.
#include "session/room.h"
#include <math.h>
#include <string.h>

#define DEGREE 0.0174532925f
#define TICK_SECONDS (1.0f / SIM_HZ)
#define FOOT_MOST 0.45f                             // metres that a foot goes up or down for the ground
#define LINE_EDGE 0.06f                             // metres: the bright edge of a mark that is a line

// ---- places ----
static const float ONE[3] = {1, 1, 1};
static Place3D placed(const float at[3], float turn, float pitch, float roll, const float scale[3]) {
    const float size[3] = {scale[0] > 1e-3f ? scale[0] : 1e-3f, scale[1] > 1e-3f ? scale[1] : 1e-3f, scale[2] > 1e-3f ? scale[2] : 1e-3f};
    if (pitch == 0 && roll == 0) return place3d(at, turn * DEGREE, size);
    // First its size, then the roll around the way it looks, then the pitch, and then it turns.
    const float sp = eng_sinf(pitch * DEGREE), cp = eng_cosf(pitch * DEGREE), sr = eng_sinf(roll * DEGREE), cr = eng_cosf(roll * DEGREE);
    const Place3D turned = place3d(at, turn * DEGREE, NULL);
    const Place3D leaned = {{cr * size[0], -sr * size[1], 0, 0, cp * sr * size[0], cp * cr * size[1], -sp * size[2], 0, sp * sr * size[0], sp * cr * size[1], cp * size[2], 0}};
    return place3d_mul(&turned, &leaned);
}

// 0xRRGGBBAA of the scene as draw3d has it, red in the low byte. How solid it is goes another way.
static uint32_t solid(uint32_t rgba) { return 0xFF000000u | rgba >> 24 | (rgba >> 8 & 0xFF00) | (rgba << 8 & 0xFF0000); }

static Handle shape_of(const char *name) {
    static const char *const SHAPES[MODEL_SHAPES] = {"box", "sphere", "cylinder", "cone", "capsule", "plane", "wedge"};     // from MODEL_BOX on
    for (uint32_t i = 0; i < MODEL_SHAPES; i++)
        if (strcmp(name, SHAPES[i]) == 0) return MODEL_BOX + i;
    return 0;
}

// The model of a thing: a file of the project goes before a built-in shape of the same name. 0 = it has none, or the file is missing.
static Handle model_of(const RoomArt *art, const Thing *t) {
    if (!t->model[0]) return 0;
    const ArtFile *f = art ? art_find(art, t->model, false) : NULL;
    return f ? f->handle : shape_of(t->model);
}

// A clip, and another one that goes in step with it: both are at the same part of their way, so that a foot of the one is on the
// ground when it is in the other. False: the figure is as it was modelled.
static bool clips_of(RoomArt *art, const char *model_name, Handle model, const char *clip, const char *with, float share, float time, bool loop, Pose3D *pose) {
    const int32_t one = clip[0] ? draw3d_clip(model, clip) : -1, other = with[0] && share > 0 ? draw3d_clip(model, with) : -1;
    if (one < 0 && clip[0] && art) art_missing(art, "clip", clip, model_name);
    if (other < 0 && with[0] && art) art_missing(art, "clip", with, model_name);
    if (!pose3d_sample(model, one, time, loop, pose)) return false;
    const float seconds = draw3d_clip_seconds(model, one);
    Pose3D second;
    if (other >= 0 && pose3d_sample(model, other, seconds > 0 ? time / seconds * draw3d_clip_seconds(model, other) : 0, loop, &second)) pose3d_over(model, pose, &second, -1, share);
    return true;
}

static int32_t joint_of(RoomArt *art, const Thing *t, Handle model, const char *name) {
    const int32_t joint = draw3d_joint(model, name);
    if (joint < 0 && art) art_missing(art, "joint", name, t->model);
    return joint;
}

// On stairs and ramps the clip alone would leave one foot in the air and the other one in the stone. The figure itself goes up a slope;
// here every foot goes as much higher or lower as the ground under it is, and the body comes down as far as the lower leg needs.
static bool set_feet(const World *w, const Thing *t, float alpha, Handle model, Pose3D *pose) {
    const uint32_t index = w->floor_count ? world_index(w, t->id) : NO_THING;
    if (index == NO_THING || t->parent || w->bodies[index].flags & BODY_ROOTED || t->pitch != 0 || t->roll != 0) return false;
    const Place p = world_place(w, index, alpha);
    const float ground = world_floor(w, p.at[0], p.at[2], false, NULL), near = 1 - fmaxf(p.at[1] - ground, 0) / 0.3f;
    float at[FEET_3D][3], to[FEET_3D][3], tilt[FEET_3D][4], drop = 0, lowest = 1e9f, most = 0;
    const uint32_t count = near > 0 && p.scale[1] > 1e-3f ? pose3d_feet(model, pose, at) : 0;       // who jumps has other worries
    const Place3D place = placed(p.at, p.turn, 0, 0, p.scale);
    const float s = eng_sinf(p.turn * DEGREE), c = eng_cosf(p.turn * DEGREE);
    for (uint32_t i = 0; i < count; i++) lowest = fminf(lowest, at[i][1]);
    for (uint32_t i = 0; i < count; i++) {
        float foot[3], slope[2];
        place3d_point(&place, at[i], foot);
        const float higher = world_floor(w, foot[0], foot[2], true, slope) - ground;       // a step is level, so there the slope is 0
        const float up = fmaxf(-FOOT_MOST, fminf(higher, FOOT_MOST)) * near, planted = fmaxf(0, 1 - (at[i][1] - lowest) * p.scale[1] / 0.25f);
        drop = fminf(drop, up * planted), most = fmaxf(most, fmaxf(fabsf(up), fabsf(slope[0]) + fabsf(slope[1])));
        to[i][0] = at[i][0], to[i][1] = at[i][1] + up / p.scale[1], to[i][2] = at[i][2];
        // While a foot carries, its sole lies on the ground: turned from straight up to (-x, 1, -z), as the figure sees it.
        const float part = near * planted, x = (slope[0] * c - slope[1] * s) * part, z = (slope[0] * s + slope[1] * c) * part;
        const float n = sqrtf(x * x + z * z + 1), whole = sqrtf((n + 1) * (n + 1) + x * x + z * z);
        tilt[i][0] = -z / whole, tilt[i][1] = 0, tilt[i][2] = x / whole, tilt[i][3] = (n + 1) / whole;
    }
    if (most < 1e-3f) return false;
    pose3d_shift(model, pose, (const float[3]){0, drop / p.scale[1], 0});
    for (uint32_t i = 0; i < count; i++) pose3d_step(model, pose, i, to[i], tilt[i]);
    return true;
}

// How the figure stands at this moment. False: `pose` is how it was modelled. A clip glides between two ticks like a place, for in slow
// time a tick is long enough to be seen. First the clip with those it came from, the oldest first; then the layers; the aim last, so
// that a head looks where it should, whatever the body does.
static bool pose_moved(RoomArt *art, const World *w, const Thing *t, float clip_time, float alpha, Handle model, Pose3D *pose) {
    Figure f;
    if (!world_figure_at(w, t->id, alpha, &f)) return clips_of(art, t->model, model, t->clip, "", 0, clip_time, t->clip_loop, pose);
    bool moves = clips_of(art, t->model, model, t->clip, f.with, f.share, clip_time, t->clip_loop, pose);
    if (moves) {
        Pose3D sum, one;
        bool any = false;
        for (int k = CLIP_PASTS - 1; k >= 0; k--) {                // each one is hidden by the next as far as that one has come
            const ClipPast *p = &f.past[k];
            if (!p->clip[0] || !clips_of(art, t->model, model, p->clip, p->with, p->share, p->time, p->loop, &one)) continue;
            if (any) pose3d_over(model, &one, &sum, -1, f.past[k + 1].left / f.past[k + 1].whole);
            sum = one, any = true;
        }
        if (any) pose3d_over(model, pose, &sum, -1, f.past[0].left / f.past[0].whole);
    }
    for (uint32_t k = 0; k < CLIP_LAYERS && f.layers[k].clip[0]; k++) {
        const ClipLayer *l = &f.layers[k];
        const int32_t from = l->from[0] ? joint_of(art, t, model, l->from) : -1;
        Pose3D over, calm;
        if ((l->from[0] && from < 0) || !clips_of(art, t->model, model, l->clip, "", 0, l->time, l->loop, &over)) continue;
        if (l->add) {                                              // a flinch begins with the blow and ends calm, so its end is what counts as nothing
            pose3d_sample(model, draw3d_clip(model, l->clip), 1e6f, false, &calm);
            pose3d_add(model, pose, &over, &calm, from, l->shown);
        } else pose3d_over(model, pose, &over, from, l->shown);
        moves = true;
    }
    const int32_t aim = f.aim[0] ? joint_of(art, t, model, f.aim) : -1;
    if (aim >= 0) pose3d_aim(model, pose, aim, f.aim_turn * DEGREE, f.aim_pitch * DEGREE);
    return moves || aim >= 0;
}
static bool pose_of(RoomArt *art, const World *w, const Thing *t, float clip_time, float alpha, Handle model, Pose3D *pose) {
    const bool moves = pose_moved(art, w, t, clip_time, alpha, model, pose);
    return set_feet(w, t, alpha, model, pose) || moves;
}

// Where the picture of a thing is. What hangs on a joint follows the joint, and so does everything that hangs on that.
static bool on_joint(const World *w, uint32_t i) {
    for (int depth = 0; depth < MAX_DEPTH && w->things[i].parent; depth++) {
        if (w->things[i].joint[0]) return true;
        i = world_index(w, w->things[i].parent);
        if (i == NO_THING) return false;
    }
    return false;
}
// Does anything that it hangs on lean, at this moment or in the tick before?
static bool on_leaning(const World *w, uint32_t i) {
    for (int depth = 0; depth < MAX_DEPTH && w->things[i].parent; depth++) {
        i = world_index(w, w->things[i].parent);
        if (i == NO_THING) return false;
        const Thing *t = &w->things[i];
        const Glide *was = &w->bodies[i].from;
        if (t->pitch != 0 || t->roll != 0 || was->pitch != 0 || was->roll != 0) return true;
    }
    return false;
}
// How far a sprite leans on the screen: with everything that it hangs on, as models do.
static float leans(const World *w, uint32_t i, float alpha, float roll) {
    if (!on_leaning(w, i) || on_joint(w, i)) return roll;
    for (int depth = 0; depth < MAX_DEPTH && w->things[i].parent; depth++) {
        i = world_index(w, w->things[i].parent);
        if (i == NO_THING) break;
        roll += world_place(w, i, alpha).roll;
    }
    return roll;
}
// The rules keep everything upright: where a child is, is a way over the ground of its parent. Here this way is measured, and gone
// again from the parent as it is seen. Scales are multiplied along each thing's own sides, as in the rules, so nothing gets skewed.
static Place3D leaned_place(const World *w, uint32_t i, float alpha, int depth) {
    const Place p = world_place(w, i, alpha);
    const uint32_t up = depth < MAX_DEPTH && w->things[i].parent ? world_index(w, w->things[i].parent) : NO_THING;
    if (up == NO_THING) return placed(p.at, p.turn, p.pitch, p.roll, ONE);
    const Place holder = world_place(w, up, alpha);
    const float s = eng_sinf(holder.turn * DEGREE), c = eng_cosf(holder.turn * DEGREE), x = p.at[0] - holder.at[0], z = p.at[2] - holder.at[2];
    const float way[3] = {x * c - z * s, p.at[1] - holder.at[1], x * s + z * c};
    const Place3D outer = leaned_place(w, up, alpha, depth + 1), inner = placed(way, p.turn - holder.turn, p.pitch, p.roll, ONE);
    return place3d_mul(&outer, &inner);
}

// The space of the one that holds it, as it is seen: `at` of the thing counts from there. The room itself when nobody holds it.
static Place3D place_of(RoomArt *art, const World *w, uint32_t i, float alpha, int depth);
static Place3D space_of(RoomArt *art, const World *w, uint32_t i, float alpha, int depth) {
    const Thing *t = &w->things[i];
    const uint32_t holder = t->parent ? world_index(w, t->parent) : NO_THING;
    if (holder == NO_THING) return placed((const float[3]){0}, 0, 0, 0, ONE);
    Place3D outer = place_of(art, w, holder, alpha, depth + 1);
    const Handle model = model_of(art, &w->things[holder]);
    if (t->joint[0] && model > MODEL_SHAPES) {
        const int32_t joint = draw3d_joint(model, t->joint);
        Pose3D pose;
        Place3D hand;
        if (joint < 0 && art) art_missing(art, "joint", t->joint, w->things[holder].model);
        const Place held = world_place(w, holder, alpha);
        pose_of(art, w, &w->things[holder], held.clip_time, alpha, model, &pose);
        if (joint >= 0 && pose3d_joint(model, &pose, joint, &hand)) outer = place3d_mul(&outer, &hand);
    }
    return outer;
}
Place3D room_space(const World *w, uint32_t index, RoomArt *art) { return space_of(art, w, index, 1, 0); }

// The only one who knows where a thing is drawn. Everything here asks it, and so do the editor and qge.to_screen.
static Place3D place_of(RoomArt *art, const World *w, uint32_t i, float alpha, int depth) {
    const Thing *t = &w->things[i];
    if (depth < MAX_DEPTH && on_joint(w, i)) {
        const Place3D outer = space_of(art, w, i, alpha, depth), inner = placed(t->at, t->turn, t->pitch, t->roll, t->scale);
        return place3d_mul(&outer, &inner);
    }
    const Place p = world_place(w, i, alpha);
    if (!on_leaning(w, i)) return placed(p.at, p.turn, p.pitch, p.roll, p.scale);
    const Place3D place = leaned_place(w, i, alpha, 0);
    const Place3D size = placed((const float[3]){0}, 0, 0, 0, p.scale);
    return place3d_mul(&place, &size);
}
Place3D room_place(const World *w, uint32_t index, RoomArt *art, float alpha) { return place_of(art, w, index, alpha, 0); }

// ---- things ----
static uint32_t flash_of(const Thing *t) {
    if (t->flash_ticks <= 0) return 0;
    const uint32_t strength = (t->flash & 255) * (uint32_t)(t->flash_ticks < 3 ? t->flash_ticks : 3) / 3;     // it does not end from one tick to the next
    return strength << 24 | (solid(t->flash) & 0xFFFFFF);
}

// `left` in all of these: how much of a fading thing is still there, 1 = all of it.
static float see_through(const Thing *t, float left) { return 1 - (float)(t->tint & 255) / 255 * left; }

// Finding out how a figure stands is most of the work of a picture. Whoever is not in it can stand as he likes, so nobody asks. How
// far a flinch on top of a clip can carry an arm is known to nobody beforehand, so those are always looked at.
static bool can_show(const List3D *l, const World *w, const Thing *t, Handle model, const Place3D *place) {
    const Figure *f = world_figure(w, t->id);
    for (int k = 0; f && k < CLIP_LAYERS; k++) if (f->layers[k].clip[0] && f->layers[k].add) return true;
    float most = 0;                                                // of how much the place makes it larger, rounded up
    for (int a = 0; a < 3; a++) {
        float sum = 0;
        for (int b = 0; b < 3; b++) sum += fabsf(place->m[a] * place->m[b] + place->m[4 + a] * place->m[4 + b] + place->m[8 + a] * place->m[8 + b]);
        most = fmaxf(most, sum);
    }
    return list3d_sees(l, (const float[3]){place->m[3], place->m[7], place->m[11]}, draw3d_model_reach(model) * sqrtf(most) + (w->floor_count ? FOOT_MOST : 0));
}

static void add_model(List3D *l, const World *w, RoomArt *art, const Thing *t, const Place *p, const Place3D *place, float alpha, uint32_t flags) {
    Pose3D pose;
    Model3D m = {.model = model_of(art, t), .place = *place, .tint = solid(t->tint), .fade = see_through(t, p->shown), .glow = t->glow,
                 .flash = flash_of(t), .baked_off = 1 - t->baked, .flags = flags, .id = t->id};
    if (!m.model) {
        if (art) art_missing(art, "model", t->model, "");
        m.model = MODEL_BOX, m.tint = ART_MISSING_COLOR, m.flags |= UNLIT_3D, m.fade = 1 - p->shown, m.glow = 0;
    } else if (m.model > MODEL_SHAPES && !can_show(l, w, t, m.model, place)) {
        if (t->clip[0] && art && draw3d_clip(m.model, t->clip) < 0) art_missing(art, "clip", t->clip, t->model);        // that is worth knowing all the same
        return;
    } else if (m.model > MODEL_SHAPES && pose_of(art, w, t, p->clip_time, alpha, m.model, &pose)) {
        m.pose = &pose;
    }
    const uint32_t refused = l->refused;
    if (add3d_model(l, &m) || !m.pose) return;
    m.pose = NULL;                                                 // no more joints fit: better stiff than not there
    if (add3d_model(l, &m)) l->refused = refused;
}

static void add_sprite(List3D *l, RoomArt *art, const Thing *t, const Place *p, const float at[3], float camera_turn, uint32_t flags) {
    const ArtFile *f = art ? art_find(art, t->sprite, true) : NULL;
    const bool lies = t->sprite_way == SPRITE_LIES;
    if (!f || !f->handle) {
        if (art) art_missing(art, "image", t->sprite, "");
        const float size = t->sprite_height, scale[3] = {p->scale[0] * size * 0.5f, p->scale[1] * (lies ? 0.05f : size), p->scale[2] * size * 0.5f};
        add3d_model(l, &(Model3D){.model = MODEL_BOX, .place = placed(at, p->turn, 0, 0, scale), .tint = ART_MISSING_COLOR, .fade = 1 - p->shown, .flags = UNLIT_3D | NO_SHADOW_3D, .id = t->id});
        return;
    }
    // A sheet that says in its name how it is cut needs no columns and rows in the scene.
    Thing cut;
    const bool by_name = t->columns == 1 && t->rows == 1 && f->columns * f->rows > 1;
    if (by_name) {
        cut = *t;
        cut.columns = (int32_t)f->columns, cut.rows = (int32_t)f->rows;
        t = &cut;
    }
    const float aspect = (float)f->w * (float)t->rows / ((float)f->h * (float)t->columns);
    // A roll leans a model to the left on the screen, and a sprite does the same, whose own numbers count to the right.
    Sprite3D s = {.image = f->handle, .at = {at[0], at[1], at[2]}, .width = t->sprite_height * aspect * p->scale[0], .height = t->sprite_height * p->scale[lies ? 2 : 1],
                  .turn = (lies ? p->turn : -p->roll) * DEGREE, .tint = solid(t->tint), .fade = see_through(t, p->shown), .glow = t->glow, .flash = flash_of(t),
                  .flags = flags | (lies ? LYING_3D : 0) | (t->flip ? MIRROR_3D : 0) | (t->shine ? SHINE_3D : 0), .id = t->id};
    sheet3d(s.part, (uint32_t)t->columns, (uint32_t)t->rows, (uint32_t)thing_frame(t, p->turn, camera_turn));
    add3d_sprite(l, &s);
}

// The sign of a thing: flat where the thing is, and turned with it. Its size is its own, so that a warning of two metres is two
// metres, however large whoever threatens was made.
static void add_sign(List3D *l, const World *w, const Thing *t, const Place *p, const Place3D *place, float turn, bool follows) {
    Mark3D m = {.kind = (MarkKind3D)(t->mark - SIGN_DISC), .at = {place->m[3], place->m[7], place->m[11]}, .radius = p->mark_radius, .width = t->mark_width,
                .turn = turn, .open = t->mark_open * DEGREE, .fill = p->mark_fill, .glow = 1 + t->mark_glow};
    m.color = (uint32_t)((float)(t->mark_color & 255) * p->shown + 0.5f) << 24 | (solid(t->mark_color) & 0xFFFFFF);
    if (w->scene.side) {                                           // upright, and from the middle of its shape: a blow does not come out of the feet
        const uint32_t index = world_index(w, t->id);
        m.upright = true;
        m.turn = turn = (p->turn != 0 ? p->turn : t->flip ? -90 : 90) * DEGREE;
        m.at[1] += w->bodies[index].half_z + w->bodies[index].radius;
        m.at[2] += 0.02f;
    }
    if (m.kind == MARK_LINE) {
        const float along = eng_cosf(turn) * m.radius;
        m.to[0] = m.at[0] + eng_sinf(turn) * m.radius, m.to[1] = m.at[1] - (m.upright ? along : 0), m.to[2] = m.at[2] + (m.upright ? 0 : along);
        m.radius = t->mark_width / 2, m.width = LINE_EDGE;
        if (follows) m.to[1] += world_floor(w, m.to[0], m.to[2], false, NULL) - world_floor(w, m.at[0], m.at[2], false, NULL);
    } else if (follows) world_floor(w, m.at[0], m.at[2], false, m.slope);
    add3d_mark(l, &m);
}

// ---- lamps ----
// When there are more lamps than a picture can have, those stay whose light ends nearest to what the camera looks at. The last
// ones of them are dim, so that no lamp goes out with a jump when somebody walks away from it.
_Static_assert((int)LAND_KINDS_3D == (int)LAND_KINDS && (int)LAND_DOWN_2_3D == (int)LAND_DOWN_2, "both count the cells of a land in one way");
typedef struct { float far; uint32_t index; } NearLamp;
static bool nearer(const NearLamp *a, const NearLamp *b) { return a->far < b->far || (a->far == b->far && a->index < b->index); }

static void add_lamps(List3D *l, RoomArt *art, const World *w, float alpha) {
    NearLamp best[LAMPS_3D + 1];                                   // the nearest first; one more than fit
    uint32_t count = 0;
    for (uint32_t i = 0; i < w->count; i++) {
        const Thing *t = &w->things[i];
        if (!(t->lamp_range > 0) || !(t->lamp_power > 0) || (w->bodies[i].flags & BODY_HIDDEN)) continue;
        const Place p = world_place(w, i, alpha);
        if (p.shown <= 0) continue;
        const float dx = p.at[0] - l->camera.at[0], dz = w->scene.side ? p.at[1] - l->camera.at[1] : p.at[2] - l->camera.at[2];
        const NearLamp lamp = {sqrtf(dx * dx + dz * dz) - t->lamp_range, i};
        if (count > LAMPS_3D && !nearer(&lamp, &best[LAMPS_3D])) continue;
        uint32_t at = count > LAMPS_3D ? LAMPS_3D : count++;
        for (; at > 0 && nearer(&lamp, &best[at - 1]); at--) best[at] = best[at - 1];
        best[at] = lamp;
    }
    const float edge = count > LAMPS_3D ? best[LAMPS_3D].far : 1e9f, time = ((float)(w->tick % 3600) + alpha) * (6.2831853f / 3600);     // once around in a minute
    float shadow_edge = 1e9f;                                      // the same for shadows, of which there are fewer: where the first lamp stands that has none
    uint32_t sides = 0;
    for (uint32_t k = 0; k < count && k < LAMPS_3D && shadow_edge == 1e9f; k++) {
        const Thing *t = &w->things[best[k].index];
        if (t->lamp_shadow > 0) sides += t->lamp_angle > 0 ? 1 : 6;
        if (sides > LAMP_SHADOWS_3D) shadow_edge = best[k].far;
    }
    for (uint32_t k = 0; k < count && k < LAMPS_3D; k++) {
        const Thing *t = &w->things[best[k].index];
        const Place3D place = place_of(art, w, best[k].index, alpha, 0);
        const float own = (float)(t->id % 97) * 1.7f, dim = (edge - best[k].far) * 0.5f, left = world_place(w, best[k].index, alpha).shown;
        const float wind = 0.5f + 0.25f * eng_sinf(time * 108 + own) + 0.15f * eng_sinf(time * 226 + own * 2) + 0.1f * eng_sinf(time * 49 + own * 3);     // 0 to 1
        Lamp3D lamp = {.at = {place.m[3], place.m[7] + t->lamp_height, place.m[11]}, .reach = t->lamp_range};
        light3d(solid(t->lamp), t->lamp_power * left * (dim < 1 ? dim : 1) * (1 - 0.6f * t->lamp_flicker * wind), lamp.light);
        lamp.shadow = t->lamp_shadow * fmaxf(fminf((shadow_edge - best[k].far) * 0.5f, 1), 0), lamp.gap = t->lamp_gap, lamp.own = t->id, lamp.in_baked = t->lamp_baked;
        if (t->lamp_angle > 0) {                                   // it turns with the thing, also in a hand
            const float tilt = t->lamp_tilt * DEGREE, ahead = eng_cosf(tilt), down = eng_sinf(tilt);
            for (int i = 0; i < 3; i++) lamp.way[i] = place.m[i * 4 + 2] * ahead - place.m[i * 4 + 1] * down, lamp.right[i] = -place.m[i * 4];
            lamp.angle = t->lamp_angle * DEGREE, lamp.soft = t->lamp_soft;
            const ArtFile *f = t->lamp_picture[0] && art ? art_find(art, t->lamp_picture, true) : NULL;
            if (f && f->handle) lamp.picture = f->handle;
            else if (t->lamp_picture[0] && art) art_missing(art, "image", t->lamp_picture, "");
        }
        add3d_lamp(l, &lamp);
    }
}

// ---- the camera and the mood ----
Camera3D room_camera(const World *w, float alpha, uint32_t width, uint32_t height) {
    const WorldView v = world_view(w, alpha);
    const float turn = v.turn * DEGREE, tilt = v.pitch * DEGREE, st = eng_sinf(turn), ct = eng_cosf(turn), sp = eng_sinf(tilt), cp = eng_cosf(tilt);
    const float right[3] = {ct, 0, -st}, up[3] = {-st * sp, cp, -ct * sp};
    Camera3D c = {.distance = v.distance, .turn = turn, .tilt = tilt};
    for (int i = 0; i < 3; i++) c.at[i] = v.at[i] + right[i] * v.right + up[i] * v.up;
    c.at[0] += v.push[0], c.at[2] += v.push[1];
    // The angle counts for the 1080 units of the canvas, as aiming does. A window that is taller than 16:9 sees more above and below.
    const PlatView canvas = plat_view((int)width, (int)height);
    const float half = v.angle * 0.5f * DEGREE, tangent = eng_sinf(half) / eng_cosf(half) * ((float)height / (canvas.scale * CANVAS_H));
    if (v.flat) c.height = 2 * v.distance * tangent;
    else c.angle = 2 * eng_atan2f(tangent, 1);
    return c;
}

static float held_back(uint32_t color, int channel) {              // by a glass #RRGGBBAA. The last two digits: how much of it is there
    return (float)(255 - (color >> (24 - 8 * channel) & 255)) / 255 * (float)(color & 255) / 255;
}
static Look3D look_of(const Scene *s) {
    Look3D look = look3d_default();
    const float turn = s->sun_turn * DEGREE, high = s->sun_height * DEGREE;
    look.sun_way[0] = -eng_sinf(turn) * eng_cosf(high), look.sun_way[1] = -eng_sinf(high), look.sun_way[2] = -eng_cosf(turn) * eng_cosf(high);
    for (int i = 0; i < 3; i++) {                                  // a weak shadow is a sun that partly comes from everywhere
        look.sun[i] = s->sun[i] * s->sun_shadow;
        look.sky[i] = s->sky[i] + s->sun[i] * (1 - s->sun_shadow) * 0.6f;
        look.ground[i] = s->ground[i] + s->sun[i] * (1 - s->sun_shadow) * 0.2f;
    }
    look.edge = s->light_edge, look.rim = s->rim, look.contact = s->contact, look.ink = s->ink, look.ink_room = s->ink_room;
    // Whatever is far away goes over into one colour, and that has to be the one behind it. Fog that is thin lets something through:
    // of the far things, and of the background where nothing is.
    light3d(solid(s->fog_end > 0 ? s->fog : s->background), 1, look.fog);
    light3d(solid(s->background), 1, look.behind);
    look.fog_thin = 1 - (float)(s->fog & 255) / 255;
    look.fog_from = s->fog_start, look.fog_to = s->fog_end;
    look.bloom = s->bloom < 3 ? s->bloom / 3 : 1;                  // draw3d wants the part of the picture that is glow, and 0.05 is normal there
    look.exposure = s->exposure, look.vignette = s->vignette;
    look.more_color = s->saturation - 1, look.more_contrast = s->contrast - 1;
    for (int i = 0; i < 3; i++) {                                  // as on the screen, not as light: it is a glass before the picture
        look.dark_off[i] = held_back(s->dark_tint, i), look.bright_off[i] = held_back(s->bright_tint, i);
    }
    return look;
}

static Handle image_of(RoomArt *art, const char *name) {
    const ArtFile *f = name[0] && art ? art_find(art, name, true) : NULL;
    if (name[0] && art && (!f || !f->handle)) art_missing(art, "image", name, "");
    return f ? f->handle : 0;
}
static void add_land(List3D *l, RoomArt *art, const World *w) {
    const Scene *s = &w->scene;
    if (!s->side || !w->land.w) return;
    set3d_land(l, &(Land3D){.cells = w->land.cells, .w = w->land.w, .h = w->land.h, .mark = w->land_hash, .at = {(float)w->land.x, (float)w->land.y, 0}, .color = solid(s->land_color),
                            .deep = (solid(s->land_deep) & 0xFFFFFF) | s->land_deep << 24, .round = s->land_round, .rough = s->land_rough, .light = s->land_light,
                            .edge = image_of(art, s->land_edge), .fill = image_of(art, s->land_image), .edge_size = s->land_edge_size, .fill_size = s->land_fill_size});
}

void room_picture(List3D *l, const World *w, float alpha, RoomArt *art, const Camera3D *camera, float aspect) {
    list3d_clear(l);
    l->camera = *camera;
    l->look = look_of(&w->scene);
    list3d_frame(l, aspect);
    add_land(l, art, w);
    add_lamps(l, art, w, alpha);                                   // first, for a thing beside the picture may stand in their light
    uint32_t signs = 0;
    for (uint32_t i = 0; i < w->count; i++) signs += w->things[i].mark && !(w->bodies[i].flags & BODY_HIDDEN);
    for (uint32_t i = 0; i < w->count; i++) {
        const Thing *t = &w->things[i];
        const Body *b = &w->bodies[i];
        if ((b->flags & BODY_HIDDEN) || (!t->model[0] && !t->sprite[0])) continue;
        Place p = world_place(w, i, alpha);
        if (p.shown <= 0) continue;
        const Place3D place = place_of(art, w, i, alpha, 0);
        const float at[3] = {place.m[3], place.m[7], place.m[11]};
        const bool figure = !(b->flags & BODY_ROOTED) && (t->kind[0] || t->clip[0]);
        const uint32_t flags = (figure ? FIGURE_3D : 0) | (t->shadow && !w->scene.side ? 0 : NO_SHADOW_3D) | (w->scene.side && !figure ? FLAT_3D : 0);
        if (t->model[0]) add_model(l, w, art, t, &p, &place, alpha, flags);
        p.roll = leans(w, i, alpha, p.roll);
        if (t->sprite[0]) add_sprite(l, art, t, &p, at, camera->turn / DEGREE, flags);
        // A soft dark spot sets it on the ground, also where the sun does not reach. It gets lighter when somebody jumps. The signs
        // that the game shows are what a player has to see: in a crowd they keep their place, and spots are missing.
        float slope[2] = {0};
        const float ground = w->floor_count ? world_floor(w, at[0], at[2], false, slope) : 0, high = at[1] - ground;
        if (figure && t->shadow && !w->scene.side && !t->parent && b->reach > 0 && high < 3 && high > -0.5f) {
            if (l->mark_count + signs >= MARKS_3D) l->refused++;
            else add3d_mark(l, &(Mark3D){.kind = MARK_SPOT, .at = {at[0], ground, at[2]}, .slope = {slope[0], slope[1]}, .radius = b->reach * 1.5f, .color = (uint32_t)(130 * (1 - (high > 0 ? high : 0) / 3) * (float)(t->tint & 255) / 255 * p.shown) << 24});
        }
    }
    for (uint32_t i = 0; signs && i < w->count; i++) {             // after the spots, or the dark under a figure would lie over its own sign
        const Thing *t = &w->things[i];
        if (!t->mark || (w->bodies[i].flags & BODY_HIDDEN)) continue;
        const Place p = world_place(w, i, alpha);
        if (p.shown <= 0) continue;
        const Place3D place = place_of(art, w, i, alpha, 0);
        add_sign(l, w, t, &p, &place, on_joint(w, i) ? eng_atan2f(place.m[2], place.m[10]) : p.turn * DEGREE, w->floor_count && !(w->bodies[i].flags & BODY_ROOTED));
    }
    _Static_assert(MARKS_3D == 256 && ITEMS_3D == 1024, "the texts say so");
    if (art && signs > MARKS_3D) art_full(art, "256 marks");
    if (art && l->refused && l->item_count == ITEMS_3D) art_full(art, "1024 models and sprites");
}

// ---- sparks ----
// A burst is only its numbers. Where each spark is follows from them and from the time, so nothing has to be stepped, and the same
// moment of a replay looks the same.
void sparks_start(Sparks *s, const ScriptSparks *burst, uint32_t tick, uint32_t room) {
    const Burst *last = s->next ? &s->bursts[(s->next - 1) % SPARK_BURSTS] : NULL;
    const uint32_t order = last && last->tick == tick ? last->order + 1 : 0;
    s->bursts[s->next % SPARK_BURSTS] = (Burst){.what = *burst, .tick = tick, .number = s->next, .order = order, .room = room};
    s->next++;
}

static float dice(Pcg32 *r, float low, float high) { return low + (high - low) * ((float)pcg32_below(r, 65536) / 65536); }

// The way of one spark: where it is `age` seconds after the start. The air holds it back, and it falls back to where it began.
typedef struct { float vx, vz, climb, life; } SparkWay;
static void spark_at(const ScriptSparks *k, const SparkWay *w, float age, float out[3]) {
    const float travel = age * (1 - 0.35f * (age / w->life));
    out[0] = k->x + w->vx * travel, out[1] = k->y + w->climb * age - 0.5f * k->gravity * age * age, out[2] = k->z + w->vz * travel;
}
static float spark_lands(const ScriptSparks *k, const SparkWay *w) {      // when it comes down to the ground, or 1e9
    if (k->gravity <= 0 || k->y < k->floor) return 1e9f;
    return (w->climb + sqrtf(w->climb * w->climb + 2 * k->gravity * (k->y - k->floor))) / k->gravity;
}

static bool draw_burst(List3D *l, const World *w, const Burst *b, RoomArt *art, float age, float ground);      // ground: how high it is where it began

// What the spark number `i` turns into: a burst of its own that nobody had to start.
static bool draw_into(List3D *l, const World *w, const Burst *b, RoomArt *art, const float at[3], uint32_t i, float age, float ground) {
    const ScriptSparks *k = &b->what;
    Burst small = {.what = {.x = at[0], .y = fmaxf(at[1], k->y < k->floor ? at[1] : k->floor + 0.02f), .z = at[2], .side = k->side, .floor = k->floor, .speed = k->into.speed, .up = k->into.up, .width = 360, .size = k->into.size, .seconds = k->into.seconds,
        .gravity = k->into.gravity, .glow = k->into.glow, .cover = k->into.cover, .count = k->into.count, .color = k->into.color}, .tick = b->tick, .order = (b->order + 1) * 1009 + i + 1};
    memcpy(small.what.image, k->into.image, sizeof small.what.image);
    return draw_burst(l, w, &small, art, age, ground);
}

static bool draw_burst(List3D *l, const World *w, const Burst *b, RoomArt *art, float age, float ground) {      // false: the list is full
    const ScriptSparks *k = &b->what;
    Pcg32 r;
    pcg32_seed(&r, b->tick, b->order);
    const ArtFile *painted = k->image[0] && art ? art_find(art, k->image, true) : NULL;
    if (painted && !painted->handle) painted = NULL;
    if (k->image[0] && art && !painted) art_missing(art, "image", k->image, "");       // round spots fly instead
    for (int32_t i = 0; i < k->count; i++) {
        const float way = dice(&r, -0.5f, 0.5f), fast = dice(&r, 0.35f, 1), climb = dice(&r, 0.3f, 1), life = dice(&r, 0.5f, 1) * k->seconds, wide = dice(&r, 0.6f, 1);
        const float turn = (k->turn + way * k->width) * DEGREE;
        const float along = eng_cosf(turn) * k->speed * fast;      // towards the camera, or in a side room down
        const SparkWay goes = {.vx = eng_sinf(turn) * k->speed * fast, .vz = k->side ? 0 : along, .climb = k->up * climb - (k->side ? along : 0), .life = life};
        const float lands = k->into.count && k->into.lands ? spark_lands(k, &goes) : 1e9f, over = fminf(life, lands);
        if (age >= over) {
            if (!k->into.count || (k->into.lands && lands > life)) continue;           // it went out in the air
            float end[3];
            spark_at(k, &goes, over, end);
            if (!k->into.lands && k->y >= k->floor) end[1] = fmaxf(end[1], k->floor);
            if (age - over < k->into.seconds && !draw_into(l, w, b, art, end, (uint32_t)i, age - over, ground)) return false;
            continue;
        }
        const float gone = age / life, slow = 1 - 0.7f * gone, vy = goes.climb - k->gravity * age;
        const bool smoke = k->cover > 0.5f;                        // grows and thins out; a spark shrinks and is drawn out by its speed
        Spark3D spark = {.size = k->size * wide * (smoke ? 1 + gone : 1 - 0.8f * gone), .glow = k->glow, .cover = k->cover};
        spark_at(k, &goes, age, spark.at);
        const bool lies = spark.at[1] < k->floor + spark.size * 0.5f && k->y >= k->floor;
        if (lies) spark.at[1] = k->floor + spark.size * 0.5f;
        if (painted) {                                             // each plays the pictures of the sheet once, and no two look alike
            const uint32_t pictures = painted->columns * painted->rows, now = (uint32_t)(gone * (float)pictures);
            spark.image = painted->handle, spark.turn = way * 1.2f;
            spark.size = k->size * wide * (1 + 0.4f * gone);
            sheet3d(spark.part, painted->columns, painted->rows, now < pictures ? now : pictures - 1);
            if (i & 2) { const float left = spark.part[0]; spark.part[0] = spark.part[2], spark.part[2] = left; }
        } else if (!smoke) spark.tail[0] = -goes.vx * slow * 0.03f, spark.tail[1] = lies ? 0 : -vy * 0.03f, spark.tail[2] = -goes.vz * slow * 0.03f;
        spark.color = (uint32_t)((float)(k->color & 255) * (1 - gone * gone)) << 24 | (solid(k->color) & 0xFFFFFF);
        spark.at[1] += ground;
        if (l->spark_count == SPARKS_3D || !add3d_spark(l, &spark)) return false;
        if (k->trail > 0 && age > 0.01f) {
            enum { PIECES = 8 };
            float past[PIECES + 1][3];
            const float back = fminf(k->trail, age);
            for (int p = 0; p <= PIECES; p++) {
                spark_at(k, &goes, age - back * (float)p / PIECES, past[p]);
                if (k->y >= k->floor) past[p][1] = fmaxf(past[p][1], k->floor + spark.size * 0.5f);
                past[p][1] += ground;
            }
            const uint32_t refused = l->refused;                   // when bands are used up, the sparks themselves fly on
            if (!add3d_band(l, &(Band3D){.at = (const float (*)[3])past, .count = PIECES + 1, .width = spark.size, .color = spark.color, .glow = k->glow * 0.6f, .cover = k->cover})) l->refused = refused;
        }
    }
    return true;
}

void sparks_draw(List3D *l, const World *w, const Sparks *s, RoomArt *art, uint32_t tick, uint32_t room, float alpha) {
    const uint32_t oldest = s->next > SPARK_BURSTS ? s->next - SPARK_BURSTS : 0;
    for (uint32_t n = s->next; n-- > oldest;) {                    // the newest first: when they are too many, old ones are missing
        const Burst *b = &s->bursts[n % SPARK_BURSTS];
        const float age = ((float)(tick - b->tick) + alpha) * TICK_SECONDS;
        // Another number: a tick that was undone wrote over it.
        const float lasts = b->what.seconds + (b->what.into.count ? b->what.into.seconds : 0);
        if (b->number == n && b->room == room && tick >= b->tick && age < lasts && !draw_burst(l, w, b, art, age, world_floor(w, b->what.x, b->what.z, false, NULL))) return;
    }
}

// ---- for an editor ----
bool room_box(const World *w, uint32_t index, RoomArt *art, Place3D *place, float low[3], float high[3]) {
    const Thing *t = &w->things[index];
    *place = place_of(art, w, index, 1, 0);
    if (t->model[0]) {
        const Handle model = model_of(art, t);
        Model3DInfo info;
        draw3d_model_info(model ? model : MODEL_BOX, &info);       // the pink box is as large as a white one
        memcpy(low, info.low, sizeof info.low);
        memcpy(high, info.high, sizeof info.high);
        return true;
    }
    if (!t->sprite[0]) return false;
    const ArtFile *f = art ? art_find(art, t->sprite, true) : NULL;
    float wide = t->sprite_height;
    if (f && f->handle) {
        const bool by_name = t->columns == 1 && t->rows == 1;      // as add_sprite does it
        const float across = by_name ? (float)f->columns : (float)t->columns, down = by_name ? (float)f->rows : (float)t->rows;
        wide *= (float)f->w * down / ((float)f->h * across);
    }
    const bool lies = t->sprite_way == SPRITE_LIES;
    low[0] = wide * -0.5f, low[1] = 0, low[2] = (lies ? t->sprite_height : wide) * -0.5f;
    high[0] = -low[0], high[1] = lies ? 0 : t->sprite_height, high[2] = -low[2];
    return true;
}
