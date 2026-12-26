// Lamps that throw shadows, spotlights, and the pictures that these throw. What the graphics card has to know of each lamp, and which
// squares of the map of shadows have to be drawn.
//
// A lamp that shines all around has six sides, a spotlight has one. Each side is a square of the map. Most of a room stands still, so
// a square stays as it is until something in front of its lamp moves: it is found again by a hash of all that it shows.
#include "draw3d/inside.h"
#include <string.h>

enum { WHICH_3D = 16384, RUNS_LAMP = 4096 };        // things in all squares of one view, and draws
static const float RIM = (float)LAMP_SIDE_3D / (LAMP_SIDE_3D - 6);         // a side sees three texels more than it needs, so that a soft edge never looks beside the square

typedef struct { uint64_t key; uint32_t frame; } Kept;       // what is in a place, and when it was needed last; key 0 = nobody can use it again

static struct {
    GpuBuffer  which;
    uint32_t  *room;                                // [WHICH_3D], items in the order of the squares
    LampRun   *runs;                                // [VIEWS_3D][RUNS_LAMP]
    SortKey   *keys, *tmp;                          // [ITEMS_3D]
    LampSide   sides[VIEWS_3D][LAMP_PLACES_3D];
    uint32_t   side_count[VIEWS_3D];
    LampPicture pictures[VIEWS_3D][LAMP_PICTURES_3D];
    uint32_t   picture_count[VIEWS_3D];
    Kept       place[LAMP_PLACES_3D], picture[LAMP_PICTURES_3D];
    uint32_t   frame;
} s;

size_t lamps_arena(void) { return WHICH_3D * sizeof *s.room + VIEWS_3D * RUNS_LAMP * sizeof *s.runs + 2 * ITEMS_3D * sizeof(SortKey) + 64; }
size_t lamps_gpu(void) {
    return (size_t)LAMP_SIDE_3D * LAMP_SIDE_3D * 4 * (LAMP_PLACES_3D + LAMP_PICTURES_3D) + VIEWS_3D * WHICH_3D * sizeof *s.room;
}

bool lamps_init(Arena *a) {
    memset(&s, 0, sizeof s);
    s.room = arena_push(a, WHICH_3D * sizeof *s.room, 16);
    s.runs = arena_push(a, VIEWS_3D * RUNS_LAMP * sizeof *s.runs, 16);
    s.keys = arena_push(a, ITEMS_3D * sizeof *s.keys, 16);
    s.tmp = arena_push(a, ITEMS_3D * sizeof *s.tmp, 16);
    s.which = gpu_buffer(VIEWS_3D * WHICH_3D * sizeof *s.room, "lamp things");
    return s.room && s.runs && s.keys && s.tmp && s.which.id;
}

GpuBuffer lamps_which(void) { return s.which; }
const LampSide *lamps_sides(uint32_t view, uint32_t *count) { *count = s.side_count[view]; return s.sides[view]; }
const LampPicture *lamps_pictures(uint32_t view, uint32_t *count) { *count = s.picture_count[view]; return s.pictures[view]; }
const LampRun *lamps_runs(uint32_t view) { return s.runs + view * RUNS_LAMP; }

// Before the first view of a frame. What was asked for and never drawn is not there.
void lamps_frame(void) {
    s.frame++;
    for (uint32_t v = 0; v < VIEWS_3D; v++) {
        for (uint32_t i = 0; i < s.side_count[v]; i++) if (s.sides[v][i].draw) s.place[s.sides[v][i].place].key = 0;
        for (uint32_t i = 0; i < s.picture_count[v]; i++) s.picture[s.pictures[v][i].place].key = 0;
        s.side_count[v] = s.picture_count[v] = 0;
    }
}
void lamps_drawn(uint32_t view) {
    for (uint32_t i = 0; i < s.side_count[view]; i++) s.sides[view][i].draw = false;
    s.picture_count[view] = 0;
}

// The place that shows this already, or the one that was not used for the longest time. Counts from 1; 0 = all are taken in this frame.
static uint32_t place_of(Kept *kept, uint32_t count, uint64_t key, bool *is_new) {
    uint32_t best = 0;
    for (uint32_t i = 1; key && !best && i <= count; i++) if (kept[i - 1].key == key) best = i;
    *is_new = best == 0;
    for (uint32_t i = 1; *is_new && i <= count; i++) if (kept[i - 1].frame < (best ? kept[best - 1].frame : s.frame)) best = i;
    if (best) kept[best - 1] = (Kept){key, s.frame};
    return best;
}

// ---- the numbers of a lamp ----
typedef struct { float axis[3], right[3], up[3], half; } Side;
static uint32_t side_count(const Lamp3D *l) { return l->angle > 0 ? 1 : 6; }

// Of a spotlight, or one of the six: along x, -x, y, -y, z, -z, as `past` in world.hlsli has it.
static Side side_of(const Lamp3D *l, uint32_t k) {
    Side a = {.half = 1};
    if (l->angle <= 0) {
        a.axis[k / 2] = k & 1 ? -1 : 1, a.right[(k / 2 + 1) % 3] = 1, a.up[(k / 2 + 2) % 3] = 1;
        return a;
    }
    const float half = clamp3f(l->angle, 0.02f, 2.6f) * 0.5f;
    a.half = eng_sinf(half) / eng_cosf(half);
    memcpy(a.axis, l->way, sizeof a.axis);
    if (!(dot3(a.axis, a.axis) > 1e-12f)) a.axis[1] = -1;                  // no way was said: down
    unit3(a.axis);
    const float along = dot3(l->right, a.axis);
    for (int i = 0; i < 3; i++) a.right[i] = l->right[i] - a.axis[i] * along;
    if (dot3(a.right, a.right) < 1e-6f) cross3(a.axis, (const float[3]){0, 1, 0}, a.right);
    if (dot3(a.right, a.right) < 1e-6f) a.right[0] = 1, a.right[1] = a.right[2] = 0;
    unit3(a.right);
    cross3(a.right, a.axis, a.up);
    return a;
}

static float near_of(const Lamp3D *l) { return clamp3f(l->gap, 0.02f, max3f(l->reach * 0.5f, 0.02f)); }

static void row4(float out[4], const float way[3], float scale, float rest) {
    for (int i = 0; i < 3; i++) out[i] = way[i] * scale;
    out[3] = rest;
}
static void clip_of(const Lamp3D *l, const Side *a, float clip[4][4]) {
    const float half = a->half * RIM, near = near_of(l), far = l->reach / (l->reach - near), ahead = dot3(a->axis, l->at);
    row4(clip[0], a->right, 1 / half, -dot3(a->right, l->at) / half);
    row4(clip[1], a->up, -1 / half, dot3(a->up, l->at) / half);           // down on the map is up here, so that the shader needs no sign
    row4(clip[2], a->axis, far, -ahead * far - far * near);
    row4(clip[3], a->axis, 1, -ahead);
}

static float box_along(const Box3D *b, const float n[3]) { return fabsf(dot3(b->half[0], n)) + fabsf(dot3(b->half[1], n)) + fabsf(dot3(b->half[2], n)) + 0.01f; }

static bool in_reach(const Lamp3D *l, const Box3D *b) {                    // of the ball around the box
    const float d[3] = {b->at[0] - l->at[0], b->at[1] - l->at[1], b->at[2] - l->at[2]};
    const float r = l->reach + sqrtf(dot3(b->half[0], b->half[0]) + dot3(b->half[1], b->half[1]) + dot3(b->half[2], b->half[2]))
                  + sqrtf(dot3(b->half[0], b->half[0])) + sqrtf(dot3(b->half[1], b->half[1])) + sqrtf(dot3(b->half[2], b->half[2]));      // more than it can be
    return dot3(d, d) <= r * r;
}
static bool in_side(const Lamp3D *l, const Side *a, const Box3D *b) {
    const float d[3] = {b->at[0] - l->at[0], b->at[1] - l->at[1], b->at[2] - l->at[2]}, half = a->half * RIM;
    if (dot3(d, a->axis) + box_along(b, a->axis) < 0) return false;
    for (int k = 0; k < 4; k++) {
        const float *side = k & 2 ? a->up : a->right, sign = k & 1 ? -1.0f : 1.0f;
        const float n[3] = {a->axis[0] * half + side[0] * sign, a->axis[1] * half + side[1] * sign, a->axis[2] * half + side[2] * sign};
        if (dot3(d, n) + box_along(b, n) < 0) return false;
    }
    return true;
}

static bool casts(const Lamp3D *l, const Item3D *t) {
    return !(t->gpu.flags & NO_SHADOW_3D) && t->gpu.tint[3] >= 0.5f && !(t->sprite && t->gpu.flags & LYING_3D) && !(l->own && t->id == l->own);
}
static bool shaded(const Lamp3D *l) { return l->shadow > 0 && (l->light[0] > 0 || l->light[1] > 0 || l->light[2] > 0); }

// Marks what can throw a shadow in any lamp's light, for that has to be on the graphics card although nobody may see it.
void lamps_want(const List3D *l, uint8_t wanted[ITEMS_3D]) {
    memset(wanted, 0, l->item_count);
    for (uint32_t k = 0; k < l->lamp_count; k++) {
        if (!shaded(&l->lamps[k])) continue;
        for (uint32_t i = 0; i < l->item_count; i++) if (!wanted[i]) wanted[i] = casts(&l->lamps[k], &l->items[i]) && in_reach(&l->lamps[k], &l->items[i].box);
    }
}

// `where`: the place of each thing among the items of the graphics card, or UINT32_MAX when it is not there.
void lamps_make(const List3D *l, uint32_t view, const Seen3D *frame, bool whole, const uint32_t where[ITEMS_3D], GpuLamp out[LAMPS_3D], Seen3DCount *count) {
    uint32_t n = 0, room = 0, runs = 0, taken = 0;
    float beside = 0.3f;                                                   // sprites look for their light beside themselves, see lamps_on in world.hlsli
    for (uint32_t i = 0; i < l->item_count; i++) {
        const Item3D *t = &l->items[i];
        if (t->sprite) beside = max3f(beside, t->gpu.row[0][3] + t->gpu.row[1][3]);
        if (where[i] != UINT32_MAX) s.keys[n++] = (SortKey){t->sprite ? image_slot(t->handle) | 0x10000 : model_slot(t->handle), i};
    }
    const SortKey *key = sort3d(&s.keys, &s.tmp, n);                        // all copies of one model are one draw
    LampRun *run = s.runs + view * RUNS_LAMP;
    for (uint32_t k = 0; k < l->lamp_count; k++) {
        const Lamp3D *lamp = &l->lamps[k];
        GpuLamp *g = &out[k];
        *g = (GpuLamp){.at = {lamp->at[0], lamp->at[1], lamp->at[2]}, .reach = lamp->reach, .light = {lamp->light[0], lamp->light[1], lamp->light[2]}, .open = -2, .near = near_of(lamp), .place[6] = lamp->in_baked};
        if (lamp->angle > 0) {
            const Side a = side_of(lamp, 0);
            const float half = clamp3f(lamp->angle, 0.02f, 2.6f) * 0.5f;
            memcpy(g->way, a.axis, sizeof g->way);
            memcpy(g->right, a.right, sizeof g->right);
            memcpy(g->up, a.up, sizeof g->up);
            g->tan = a.half, g->open = eng_cosf(half);
            g->soft = 1 / max3f(eng_cosf(half * (1 - clamp3f(lamp->soft, 0, 1))) - g->open, 1e-3f);
            if (lamp->picture && image_find(lamp->picture)) {
                bool is_new;
                g->picture = place_of(s.picture, LAMP_PICTURES_3D, (uint64_t)lamp->picture << 32 | content3d(), &is_new);
                if (g->picture && is_new) s.pictures[view][s.picture_count[view]++] = (LampPicture){g->picture - 1, image_slot(lamp->picture)};
                count->left_out += !g->picture;
            }
        }
        if (!shaded(lamp)) continue;
        // Counted by what a lamp may need and not by what this picture needs, so that no shadow comes and goes with the camera.
        const uint32_t sides = side_count(lamp);
        if (taken + sides > LAMP_PLACES_3D) { count->left_out++; continue; }
        taken += sides;
        g->dark = clamp3f(lamp->shadow, 0, 1);
        for (uint32_t f = 0; f < sides; f++) {
            const Side a = side_of(lamp, f);
            Box3D reach = {{0}, {{0}}};                                    // where this side can throw a shadow
            for (int i = 0; i < 3; i++) {
                reach.at[i] = lamp->at[i] + a.axis[i] * lamp->reach * 0.5f, reach.half[0][i] = a.axis[i] * (lamp->reach * 0.5f + beside);
                reach.half[1][i] = a.right[i] * (lamp->reach * a.half + beside), reach.half[2][i] = a.up[i] * (lamp->reach * a.half + beside);
            }
            if (!whole && !(seen_box(frame, &reach) & SEEN_ITSELF)) continue;
            LampSide side = {.first_run = runs, .lamp = {lamp->at[0], lamp->at[1], lamp->at[2]}, .draw = true};
            clip_of(lamp, &a, side.clip);
            uint64_t hash = hash_bytes(HASH_START, side.clip, sizeof side.clip);
            const uint32_t content = content3d(), room_before = room;
            hash = hash_bytes(hash, &content, sizeof content);
            bool moves = false;
            for (uint32_t i = 0; i < n; i++) {
                const Item3D *t = &l->items[key[i].index];
                if (!casts(lamp, t) || (!whole && !(in_reach(lamp, &t->box) && in_side(lamp, &a, &t->box)))) continue;
                const bool again = side.run_count > 0 && run[runs - 1].slot == (key[i].key & 0xFFFF) && run[runs - 1].sprite == t->sprite;
                if (room == WHICH_3D || (!again && runs == RUNS_LAMP)) { count->left_out++; continue; }
                if (!again) run[runs++] = (LampRun){.slot = key[i].key & 0xFFFF, .first = view * WHICH_3D + room, .sprite = t->sprite}, side.run_count++;
                run[runs - 1].count++;
                s.room[room++] = where[key[i].index];
                moves |= t->gpu.joints != 0;
                hash = hash_bytes(hash, t->gpu.row, sizeof t->gpu.row);
                hash = hash_bytes(hash, t->gpu.part, sizeof t->gpu.part);
                hash = hash_bytes(hash, &t->handle, sizeof t->handle);
            }
            if (side.run_count == 0) continue;                             // nothing stands there
            const uint32_t place = place_of(s.place, LAMP_PLACES_3D, whole || moves ? 0 : hash | 1, &side.draw);
            if (!place) { count->left_out++; continue; }
            g->place[f] = (uint8_t)place;
            side.place = place - 1;
            count->lamp_sides++, count->lamp_sides_drawn += side.draw;
            if (side.draw) s.sides[view][s.side_count[view]++] = side;
            else runs = side.first_run, room = room_before;
        }
    }
    gpu_upload(s.which, view * WHICH_3D * sizeof *s.room, s.room, room * sizeof *s.room);
}

// A ball around everything that a lamp reaches.
void lamp_ball(const Lamp3D *l, float at[3], float *radius) {
    memcpy(at, l->at, 3 * sizeof *at);
    *radius = l->reach;
    if (l->angle <= 0) return;
    const Side a = side_of(l, 0);
    const float wide = sqrtf(1 + 2 * a.half * a.half);                     // a picture is square, and its corners reach farther than a cone
    if (wide > 1.4f) return;                                               // wider than a quarter turn
    *radius = l->reach * 0.5f * wide;
    for (int i = 0; i < 3; i++) at[i] += a.axis[i] * *radius;
}
