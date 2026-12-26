// From lists to a picture. For each view: the shadow map, the scene into a texture of light, the glow, and the tone curve into the
// target with the lines on top. All views share the textures: a small picture uses their upper left corner.
#include "draw3d/inside.h"
#include <assert.h>
#include <string.h>

enum { SHADOW_SIZE = 2048, GLOW_STEPS = 6, FLAT_BACK = 200, FLAT_AHEAD = 1000 };
static const float NEAR_PLANE = 0.1f, FAR_PLANE = 1000;

typedef struct {                                    // struct View in shaders/world.hlsli
    float   clip[4][4], sun_clip[3][4];
    float   eye[4], forward[4], right[4], up[4], sun_way[4], sun[4], sky[4], ground[4], fog[4], more[4], lens[4];
    GpuLamp lamps[LAMPS_3D];
    uint32_t tiles[TILES_3D];                       // see lamp_tiles in seen.c
} GpuView;
_Static_assert(sizeof(GpuView) == 3360 + 4 * TILES_3D && sizeof(GpuView) % 16 == 0, "GpuView");
typedef struct { uint32_t view, flags; float square[2], color[4], glow[4]; } PartConstants;
typedef struct { uint32_t view, square; float size[2]; } SheetConstants;
typedef struct { uint32_t view, pad; float size[2], used[2], pad2[2]; } LineConstants;
typedef struct { float to_source[2], texel[2], limit[2], a, b, c[4], d[4], e[4], f[4], g, pad[3]; } PostConstants;

typedef struct { uint32_t view; float reach, amount, thick, size[2], one[2], half_size[2], half_one[2], ink, ink_room, line_width, pad; } AroundConstants;       // struct Around in shaders/around.hlsli

typedef struct { PartConstants part; float clip[4][4]; } LampPartConstants;
typedef struct { float clip[4][4], lamp[4]; uint32_t view, pad[3]; } LampSheetConstants;
typedef enum { RUN_MODELS, RUN_FADED, RUN_STANDING, RUN_LYING, RUN_SPARKS, RUN_BANDS, RUN_LAND } RunKind;
// One or a few draws. slot: of the model or image. The first `casting` throw a shadow, and the first `unseen` of those do nothing else,
// because they stand beside the picture.
typedef struct { RunKind kind; uint32_t slot, first, count, casting, unseen; } Run;
typedef struct {
    uint32_t   w, h, target_w, target_h, first_mark, mark_count, first_line, line_count;
    uint32_t   first_run, solid_runs, run_count;    // solid runs, then lying sprites, then everything from far to near
    uint32_t   lying_runs;
    bool       shadow, stairs;
    float      background[3], bloom, exposure, vignette, contact, ink, ink_room, saturation, contrast, dark_tint[3], bright_tint[3];
    GpuTexture target;
    Seen3DCount seen;
    Land3D     land;                                // its cells are in the texture by now
} ViewState;

enum { MAX_RUNS = VIEWS_3D * (ITEMS_3D + SPARKS_3D + BANDS_3D + 1), LAND_KEY = ITEMS_3D + SPARKS_3D + BANDS_3D };
static struct {
    Sizes3D     sizes;
    GpuPipeline mesh, mesh_open, mesh_fade, mesh_depth, mesh_shadow, standing, lying, sprite_shadow, spark, spark_image, mark, line, down, up, finish, told, told_open, contact_pipe, contact_soft, ink, band, mesh_lamp, sprite_lamp, lamp_clear, lamp_picture;
    GpuBuffer   views, items, joints, sparks, bands, marks, lines;
    GpuTexture  light, depth, shadow, glow[GLOW_STEPS], about, contact[2], lamp_map, lamp_pictures;           // about: see around.hlsli. contact: half the size, as found and smoothed
    GpuItem    *item_room;                          // things of one list in the order they are drawn
    GpuSpark   *spark_room;
    GpuBand    *band_room;
    SortKey    *keys, *keys_tmp;
    Run        *runs;
    uint8_t     seen[ITEMS_3D], for_lamps[ITEMS_3D];
    uint32_t    where[ITEMS_3D];                    // of each thing of a list among `items`, UINT32_MAX = it is not there
    bool        lamp_map_used;
    uint32_t    view_count;
    ViewState   view[VIEWS_3D];
} d;

// ---- starting ----
Sizes3D sizes3d_default(void) {
    return (Sizes3D){.vertices = 2u << 20, .indices = 6u << 20, .clip_bytes = 48u << 20, .image_bytes = 768u << 20, .w = 1920, .h = 1080};
}

size_t sizes3d_arena(const Sizes3D *s) {
    return s->vertices * sizeof(ModelVertex) + s->indices * sizeof(uint32_t) + s->clip_bytes + (MODELS_3D + MODEL_SHAPES) * sizeof(Model) + ITEMS_3D * sizeof(GpuItem) +
           SPARKS_3D * sizeof(GpuSpark) + BANDS_3D * sizeof(GpuBand) + 2 * (LAND_KEY + 1) * sizeof(SortKey) + MAX_RUNS * sizeof(Run) + lamps_arena() + land3d_arena() + 1024;
}

size_t sizes3d_gpu(const Sizes3D *s) {
    const size_t pixels = (size_t)s->w * s->h;
    return s->vertices * sizeof(ModelVertex) + s->indices * sizeof(uint32_t) + s->image_bytes + pixels * (8 + 4 + 4 + 2) + pixels * 8 / 3 + (size_t)SHADOW_SIZE * SHADOW_SIZE * 4 + lamps_gpu() + land3d_gpu() +
           VIEWS_3D * (sizeof(GpuView) + ITEMS_3D * sizeof(GpuItem) + LIST_JOINTS_3D * sizeof(Place3D) + SPARKS_3D * sizeof(GpuSpark) + BANDS_3D * sizeof(GpuBand) + MARKS_3D * sizeof(GpuMark) + LINES_3D * sizeof(GpuLine));
}

static uint32_t half_of(uint32_t n) { return (n + 1) / 2; }

bool draw3d_init(Arena *a, const Sizes3D *s) {
    memset(&d, 0, sizeof d);
    d.sizes = *s;
    if (!models_init(a, s) || !lamps_init(a) || !land3d_init(a)) return false;
    d.item_room = arena_push(a, ITEMS_3D * sizeof(GpuItem), 16);
    d.spark_room = arena_push(a, SPARKS_3D * sizeof(GpuSpark), 16);
    d.band_room = arena_push(a, BANDS_3D * sizeof(GpuBand), 16);
    d.keys = arena_push(a, (LAND_KEY + 1) * sizeof(SortKey), 16);
    d.keys_tmp = arena_push(a, (LAND_KEY + 1) * sizeof(SortKey), 16);
    d.runs = arena_push(a, MAX_RUNS * sizeof(Run), 16);
    if (!d.item_room || !d.spark_room || !d.band_room || !d.keys || !d.keys_tmp || !d.runs) return false;

    const struct { GpuPipeline *to; const char *name; } pipes[] = {
        {&d.mesh, "mesh"}, {&d.mesh_open, "mesh_open"}, {&d.mesh_fade, "mesh_fade"}, {&d.mesh_depth, "mesh_depth"}, {&d.mesh_shadow, "mesh_shadow"},
        {&d.standing, "sprite"}, {&d.lying, "sprite_lying"}, {&d.sprite_shadow, "sprite_shadow"}, {&d.spark, "spark"}, {&d.spark_image, "spark_image"}, {&d.mark, "mark"}, {&d.line, "line"},
        {&d.down, "bloom_down"}, {&d.up, "bloom_up"}, {&d.finish, "finish"},
        {&d.told, "mesh_told"}, {&d.told_open, "mesh_told_open"}, {&d.contact_pipe, "contact"}, {&d.contact_soft, "contact_soft"}, {&d.ink, "ink"}, {&d.band, "band"},
        {&d.mesh_lamp, "mesh_lamp"}, {&d.sprite_lamp, "sprite_lamp"}, {&d.lamp_clear, "lamp_clear"}, {&d.lamp_picture, "lamp_picture"}};
    for (size_t i = 0; i < sizeof pipes / sizeof *pipes; i++) if (!(*pipes[i].to = gpu_pipeline(pipes[i].name)).id) return false;
    const struct { GpuBuffer *to; size_t each; const char *name; } buffers[] = {
        {&d.views, sizeof(GpuView), "views"}, {&d.items, ITEMS_3D * sizeof(GpuItem), "items"}, {&d.joints, LIST_JOINTS_3D * sizeof(Place3D), "joints"},
        {&d.sparks, SPARKS_3D * sizeof(GpuSpark), "sparks"}, {&d.bands, BANDS_3D * sizeof(GpuBand), "bands"}, {&d.marks, MARKS_3D * sizeof(GpuMark), "marks"}, {&d.lines, LINES_3D * sizeof(GpuLine), "lines"}};
    for (size_t i = 0; i < sizeof buffers / sizeof *buffers; i++) if (!(*buffers[i].to = gpu_buffer(VIEWS_3D * buffers[i].each, buffers[i].name)).id) return false;
    d.light = gpu_texture(s->w, s->h, 1, GPU_RGBA16F, true, "light");
    d.depth = gpu_texture(s->w, s->h, 1, GPU_D32F, true, "depth");
    d.shadow = gpu_texture(SHADOW_SIZE, SHADOW_SIZE, 1, GPU_D32F, true, "shadow map");
    d.lamp_map = gpu_texture(LAMP_ACROSS_3D * LAMP_SIDE_3D, LAMP_DOWN_3D * LAMP_SIDE_3D, 1, GPU_D32F, true, "lamp shadows");
    d.lamp_pictures = gpu_texture(4 * LAMP_SIDE_3D, 2 * LAMP_SIDE_3D, 1, GPU_RGBA8, true, "lamp pictures");
    d.about = gpu_texture(s->w, s->h, 1, GPU_RGBA8, true, "about");
    for (int i = 0; i < 2; i++) d.contact[i] = gpu_texture(half_of(s->w), half_of(s->h), 1, GPU_RGBA8, true, "contact");
    bool ok = d.light.id && d.depth.id && d.shadow.id && d.about.id && d.contact[0].id && d.contact[1].id && d.lamp_map.id && d.lamp_pictures.id;
    for (uint32_t i = 0, w = s->w, h = s->h; i < GLOW_STEPS; i++) {
        w = half_of(w), h = half_of(h);
        ok &= (d.glow[i] = gpu_texture(w, h, 1, GPU_RGBA16F, true, "glow")).id != 0;
    }
    return ok;
}

static bool set_size(uint32_t w, uint32_t h) {
    d.sizes.w = w, d.sizes.h = h;
    bool ok = gpu_resize(d.light, w, h) && gpu_resize(d.depth, w, h) && gpu_resize(d.about, w, h);
    for (int i = 0; i < 2; i++) ok = ok && gpu_resize(d.contact[i], half_of(w), half_of(h));
    for (uint32_t i = 0; ok && i < GLOW_STEPS; i++) {
        w = half_of(w), h = half_of(h);
        ok = gpu_resize(d.glow[i], w, h);
    }
    return ok;
}

bool draw3d_resize(uint32_t w, uint32_t h) {
    uint32_t old_w = d.sizes.w, old_h = d.sizes.h;
    if (set_size(w, h)) return true;
    while (!set_size(old_w, old_h) && (old_w > 1 || old_h > 1)) old_w = half_of(old_w), old_h = half_of(old_h);      // all of them must have one size
    return false;
}

// ---- the numbers of a view ----
static void row(float out[4], const float way[3], float scale, float rest) {
    for (int i = 0; i < 3; i++) out[i] = way[i] * scale;
    out[3] = rest;
}

static void camera_view(const Camera3D *c, float aspect, GpuView *v) {
    const Axes3D a = camera_axes(c);
    const bool flat = a.tan_half <= 0;
    const float half = flat ? max3f(c->height, 1e-3f) * 0.5f : a.tan_half, ahead = -dot3(a.forward, a.eye);
    row(v->clip[0], a.right, 1 / (half * aspect), -dot3(a.right, a.eye) / (half * aspect));
    row(v->clip[1], a.up, 1 / half, -dot3(a.up, a.eye) / half);
    if (flat) {
        const float depth = FLAT_BACK + FLAT_AHEAD;
        row(v->clip[2], a.forward, 1 / depth, (ahead + FLAT_BACK) / depth);
        v->clip[3][3] = 1;
        v->lens[2] = depth, v->lens[3] = -FLAT_BACK;
    } else {
        const float far = FAR_PLANE / (FAR_PLANE - NEAR_PLANE);
        row(v->clip[2], a.forward, far, ahead * far - NEAR_PLANE * far);
        row(v->clip[3], a.forward, 1, ahead);
        v->lens[2] = NEAR_PLANE * far, v->lens[3] = far;
    }
    v->lens[0] = half * aspect, v->lens[1] = half;
    row(v->eye, a.eye, 1, flat);
    row(v->forward, a.forward, 1, 0);
    row(v->right, a.right, 1, 0);
    row(v->up, a.up, 1, 0);
}

// What the shadow map covers: a circle around the ground that the camera sees. Its size depends on the shape of the view and not on
// where it is, and comes in steps, so a camera that follows somebody never changes the size of a texel.
static void seen_ground(const Camera3D *c, float aspect, float middle[3], float *radius) {
    const float most = 2 * c->distance + 8;
    float corner[4][3];
    middle[0] = middle[1] = middle[2] = 0;
    for (int i = 0; i < 4; i++) {
        float from[3], way[3];
        camera3d_ray(c, (float)(i & 1) * aspect, (float)(i >> 1), aspect, 1, from, way);
        const float down = way[1] < -1e-3f ? (c->at[1] - from[1]) / way[1] : -1;
        float far = down > 0 ? down : 1e9f;
        const float d0[3] = {c->at[0] - from[0], c->at[1] - from[1], c->at[2] - from[2]};
        far = min3f(far, dot3(d0, way) + most);             // a view to the horizon ends somewhere
        for (int k = 0; k < 3; k++) corner[i][k] = from[k] + way[k] * far, middle[k] += corner[i][k] * 0.25f;
    }
    float need = 0;
    for (int i = 0; i < 4; i++) {
        const float e[3] = {corner[i][0] - middle[0], corner[i][1] - middle[1], corner[i][2] - middle[2]};
        need = max3f(need, sqrtf(dot3(e, e)));
    }
    need += 1;                                              // things at the border are taller than the ground
    for (*radius = 2; *radius < need; *radius *= 1.189207115f) {}
}

void sun_numbers(const Camera3D *c, float aspect, const Look3D *look, float rows[3][4], float *texel_size) {
    float to_sun[3] = {-look->sun_way[0], -look->sun_way[1], -look->sun_way[2]}, right[3], up[3], middle[3], radius;
    unit3(to_sun);
    seen_ground(c, aspect, middle, &radius);
    cross3((const float[3]){0, 1, 0}, to_sun, right);
    if (dot3(right, right) < 1e-6f) right[0] = 1, right[1] = right[2] = 0;
    unit3(right);
    cross3(to_sun, right, up);
    // The map moves in whole texels: a corner of the world always falls on the same place inside its texel, and edges stand still.
    const float texel = 2 * radius / SHADOW_SIZE, scale = 0.5f / radius;
    const float x = floorf(dot3(middle, right) / texel) * texel, y = floorf(dot3(middle, up) / texel) * texel;
    const float above = 60, depth = 2 * radius + above + 20, top = floorf(dot3(middle, to_sun)) + radius + above;      // tall things outside the circle throw shadows into it
    row(rows[0], right, scale, 0.5f - x * scale);
    row(rows[1], up, -scale, 0.5f + y * scale);
    row(rows[2], to_sun, -1 / depth, top / depth);
    *texel_size = texel;
}

_Static_assert(sizeof(Look3D) % sizeof(float) == 0, "Look3D is nothing but floats");
static void look_view(const List3D *l, float aspect, GpuView *v, ViewState *state) {
    // Nobody counts what is wrong here, so one number that is none takes the usual value instead of a black picture.
    enum { NUMBERS = sizeof(Look3D) / sizeof(float) };
    const Look3D usual = look3d_default();
    float number[NUMBERS], other[NUMBERS];
    memcpy(number, &l->look, sizeof number);
    memcpy(other, &usual, sizeof other);
    for (int i = 0; i < NUMBERS; i++) if (!sane3d(&number[i], 1)) number[i] = other[i];
    Look3D clean;
    memcpy(&clean, number, sizeof clean);
    clean.fog_thin = clean.fog_to > 0 ? clamp3f(clean.fog_thin, 0, 1) : 0;
    for (int i = 0; i < 3; i++) {                                  // the empty picture has these colours without any shader
        clean.fog[i] = clamp3f(clean.fog[i], 0, MOST_LIGHT_3D);
        state->background[i] = clean.fog[i] + (clamp3f(clean.behind[i], 0, MOST_LIGHT_3D) - clean.fog[i]) * clean.fog_thin;
    }
    const Look3D *look = &clean;
    state->shadow = look->sun[0] > 0 || look->sun[1] > 0 || look->sun[2] > 0;
    float to_sun[3] = {-look->sun_way[0], -look->sun_way[1], -look->sun_way[2]}, texel;
    unit3(to_sun);
    sun_numbers(&l->camera, aspect, look, v->sun_clip, &texel);
    row(v->sun_way, to_sun, 1, state->shadow ? texel : 0);
    row(v->sun, look->sun, 1, 1 - 0.85f * clamp3f(look->edge, 0, 1));
    row(v->sky, look->sky, 1, look->rim);
    row(v->ground, look->ground, 1, 1 - look->fog_thin);
    row(v->fog, look->fog, 1, look->fog_to > 0 ? 1 / max3f(look->fog_to - look->fog_from, 1e-3f) : 0);
    v->more[0] = look->fog_from, v->more[1] = (float)l->lamp_count, v->more[2] = 1.0f / SHADOW_SIZE, v->more[3] = SHADOW_SIZE;
    state->contact = clamp3f(look->contact, 0, 1), state->ink = clamp3f(look->ink, 0, 1), state->ink_room = clamp3f(look->ink_room, 0, 1);
    state->bloom = clamp3f(look->bloom, 0, 1), state->exposure = look->exposure, state->vignette = clamp3f(look->vignette, 0, 1);
    state->saturation = 1 + clamp3f(look->more_color, -1, 1), state->contrast = 1 + clamp3f(look->more_contrast, -1, 1);
    for (int i = 0; i < 3; i++) state->dark_tint[i] = 1 - clamp3f(look->dark_off[i], 0, 1), state->bright_tint[i] = 1 - clamp3f(look->bright_off[i], 0, 1);
}

// ---- order ----
// Least significant byte first, as in draw2d.c: equal keys keep their order.
SortKey *sort3d(SortKey **keys, SortKey **tmp, uint32_t n) {
    uint32_t differ = 0;
    for (uint32_t i = 1; i < n; i++) differ |= (*keys)[i].key ^ (*keys)[0].key;
    for (uint32_t shift = 0; shift < 32; shift += 8) {
        if (!(differ >> shift & 255)) continue;
        uint32_t start[257] = {0};
        for (uint32_t i = 0; i < n; i++) start[((*keys)[i].key >> shift & 255) + 1]++;
        for (uint32_t b = 0; b < 255; b++) start[b + 1] += start[b];
        for (uint32_t i = 0; i < n; i++) (*tmp)[start[(*keys)[i].key >> shift & 255]++] = (*keys)[i];
        SortKey *swap = *keys;
        *keys = *tmp;
        *tmp = swap;
    }
    return *keys;
}
static void sort_keys(uint32_t n) { sort3d(&d.keys, &d.keys_tmp, n); }

static uint32_t rising(float v) {                   // a whole number that grows as the float does
    uint32_t bits;
    memcpy(&bits, &v, sizeof bits);
    return bits >> 31 ? ~bits : bits | 0x80000000u;
}

static void item_out(uint32_t view, const List3D *l, uint32_t index, uint32_t to) {
    const Item3D *t = &l->items[index];
    d.where[index] = view * ITEMS_3D + to;
    d.item_room[to] = t->gpu;
    if (t->gpu.joints) d.item_room[to].joints += view * LIST_JOINTS_3D;          // the lists share one buffer
}

static Run *run_add(ViewState *v, RunKind kind, uint32_t slot, uint32_t first) {
    Run *r = &d.runs[v->first_run + v->run_count++];
    *r = (Run){.kind = kind, .slot = slot, .first = first};
    return r;
}

// Solid models by kind, so that all copies of one are one draw, the ones that throw a shadow first. Then sprites on the ground from
// low to high. Then everything one can see through, sparks too, from far to near. `frame` decides who is in there at all.
static void order(const List3D *l, uint32_t view, uint32_t first_run, const Seen3D *frame) {
    ViewState *v = &d.view[view];
    v->first_run = first_run, v->run_count = 0;
    const uint32_t first_item = view * ITEMS_3D, first_spark = view * SPARKS_3D;
    const Axes3D a = camera_axes(&l->camera);
    uint32_t n = 0, out = 0;
    uint8_t *seen = d.seen;                                 // SEEN_ITSELF and SEEN_SHADOW of each
    Run *r = NULL;
    v->seen = (Seen3DCount){.items = l->item_count, .sparks = l->spark_count};
    lamps_want(l, d.for_lamps);
    for (uint32_t i = 0; i < l->item_count; i++) d.where[i] = UINT32_MAX;
    for (uint32_t i = 0; i < l->item_count; i++) {
        const Item3D *t = &l->items[i];
        const bool casts = !(t->gpu.flags & NO_SHADOW_3D) && t->gpu.tint[3] >= 0.5f;       // half gone: no shadow any more
        seen[i] = (uint8_t)(seen_box(frame, &t->box) & (casts ? SEEN_ITSELF | SEEN_SHADOW : SEEN_ITSELF));
        v->seen.seen += (seen[i] & SEEN_ITSELF) != 0, v->seen.shadows += (seen[i] & SEEN_SHADOW) != 0;
    }

    for (uint32_t i = 0; i < l->item_count; i++) {
        const Item3D *t = &l->items[i];
        const uint32_t group = seen[i] == SEEN_SHADOW ? 0 : seen[i] & SEEN_SHADOW ? 1 : 2;
        if (!t->see_through && seen[i]) d.keys[n++] = (SortKey){model_slot(t->handle) << 2 | group, i};
    }
    sort_keys(n);
    for (uint32_t i = 0; i < n; i++) {
        const Item3D *t = &l->items[d.keys[i].index];
        const Model *m = model_find(t->handle);
        if (!m || m->version != t->version) continue;        // replaced since it was added: its joints may not fit any more
        if (!r || r->slot != model_slot(t->handle)) r = run_add(v, RUN_MODELS, model_slot(t->handle), first_item + out);
        r->count++;
        r->casting += (seen[d.keys[i].index] & SEEN_SHADOW) != 0;
        r->unseen += seen[d.keys[i].index] == SEEN_SHADOW;
        item_out(view, l, d.keys[i].index, out++);
    }
    v->solid_runs = v->run_count;

    n = 0, r = NULL;
    for (uint32_t i = 0; i < l->item_count; i++) if (l->items[i].sprite && l->items[i].gpu.flags & LYING_3D && seen[i] & SEEN_ITSELF) d.keys[n++] = (SortKey){rising(l->items[i].gpu.row[2][1]), i};
    sort_keys(n);
    for (uint32_t i = 0; i < n; i++) {
        const Item3D *t = &l->items[d.keys[i].index];
        if (!image_find(t->handle)) continue;
        if (!r || r->slot != image_slot(t->handle)) r = run_add(v, RUN_LYING, image_slot(t->handle), first_item + out);
        r->count++;
        item_out(view, l, d.keys[i].index, out++);
    }
    v->lying_runs = v->run_count - v->solid_runs;

    n = 0, r = NULL;
    if (l->land.w) d.keys[n++] = (SortKey){~rising(dot3((const float[3]){l->land.at[0], l->land.at[1], l->land.at[2] - 0.03f}, a.forward)), LAND_KEY};
    for (uint32_t i = 0; i < l->item_count; i++) {
        const Item3D *t = &l->items[i];
        if (!t->see_through || !seen[i] || (t->sprite && t->gpu.flags & LYING_3D)) continue;
        const float at[3] = {t->sprite ? t->gpu.row[2][0] : t->gpu.row[0][3], t->sprite ? t->gpu.row[2][1] : t->gpu.row[1][3], t->sprite ? t->gpu.row[2][2] : t->gpu.row[2][3]};
        d.keys[n++] = (SortKey){~rising(dot3(at, a.forward)), i};
    }
    const GpuSpark *spark = l->sparks;
    for (uint32_t i = 0; i < l->spark_count; i++) if (seen_spark(frame, &spark[i])) d.keys[n++] = (SortKey){~rising(dot3(spark[i].at, a.forward)), ITEMS_3D + i};
    const GpuBand *band = l->bands;
    for (uint32_t i = 0; i < l->band_count; i++) {
        const float middle[3] = {(band[i].at[0] + band[i].to2[0]) * 0.5f, (band[i].at[1] + band[i].to2[1]) * 0.5f, (band[i].at[2] + band[i].to2[2]) * 0.5f};
        if (seen_band(frame, &band[i])) d.keys[n++] = (SortKey){~rising(dot3(middle, a.forward)), ITEMS_3D + SPARKS_3D + i};
    }
    sort_keys(n);
    uint32_t sparks = 0, bands = 0;
    for (uint32_t i = 0; i < n; i++) {
        if (d.keys[i].index == LAND_KEY) {
            r = run_add(v, RUN_LAND, 0, 0), r->count = 1;
            continue;
        }
        if (d.keys[i].index >= ITEMS_3D + SPARKS_3D) {
            if (!r || r->kind != RUN_BANDS) r = run_add(v, RUN_BANDS, 0, view * BANDS_3D + bands);
            r->count++;
            d.band_room[bands++] = band[d.keys[i].index - ITEMS_3D - SPARKS_3D];
            continue;
        }
        if (d.keys[i].index >= ITEMS_3D) {
            const GpuSpark *s = &spark[d.keys[i].index - ITEMS_3D];
            if (s->image && !image_find(s->image)) continue;
            const uint32_t slot = s->image ? image_slot(s->image) + 1 : 0;        // 0 = round spots, which need no image
            if (!r || r->kind != RUN_SPARKS || r->slot != slot) r = run_add(v, RUN_SPARKS, slot, first_spark + sparks);
            r->count++;
            d.spark_room[sparks++] = *s;
            continue;
        }
        const Item3D *t = &l->items[d.keys[i].index];
        const Model *m = t->sprite ? NULL : model_find(t->handle);
        if (t->sprite ? !image_find(t->handle) : !m || m->version != t->version) continue;
        const RunKind kind = t->sprite ? RUN_STANDING : RUN_FADED;
        const uint32_t slot = t->sprite ? image_slot(t->handle) : model_slot(t->handle);
        const bool casts = seen[d.keys[i].index] & SEEN_SHADOW, only_casts = seen[d.keys[i].index] == SEEN_SHADOW;
        // A faded model is drawn alone. Sprites of one image stay one draw while all or none of them throw a shadow, and show.
        if (!r || kind == RUN_FADED || r->kind != kind || r->slot != slot || (r->casting > 0) != casts || (r->unseen > 0) != only_casts) r = run_add(v, kind, slot, first_item + out);
        r->count++;
        r->casting += casts;
        r->unseen += only_casts;
        item_out(view, l, d.keys[i].index, out++);
    }
    v->seen.sparks_seen = sparks;
    for (uint32_t i = 0; i < l->item_count; i++) {                 // what nobody sees, but its shadow in the light of a lamp
        const Item3D *t = &l->items[i];
        const Model *m = t->sprite ? NULL : model_find(t->handle);
        if (d.for_lamps[i] && d.where[i] == UINT32_MAX && (t->sprite ? image_find(t->handle) != NULL : m && m->version == t->version)) item_out(view, l, i, out++);
    }
    gpu_upload(d.items, first_item * sizeof(GpuItem), d.item_room, out * sizeof(GpuItem));
    gpu_upload(d.sparks, first_spark * sizeof(GpuSpark), d.spark_room, sparks * sizeof(GpuSpark));
    gpu_upload(d.bands, view * BANDS_3D * sizeof(GpuBand), d.band_room, bands * sizeof(GpuBand));
}

void draw3d_upload(const View3D *views, uint32_t count) {
    assert(count <= VIEWS_3D && d.finish.id && "draw3d_init comes first");
    uint32_t runs = 0;
    lamps_frame();
    for (uint32_t i = 0; i < count; i++) {
        const View3D *view = &views[i];
        const List3D *l = view->list;
        ViewState *v = &d.view[i];
        assert(view->w > 0 && view->h > 0);
        const float aspect = (float)view->w / (float)view->h;
        float scale = view->scale > 0 ? view->scale : 1;
        scale = min3f(scale, min3f((float)d.sizes.w / (float)view->w, (float)d.sizes.h / (float)view->h));     // coarser rather than nothing
        *v = (ViewState){.target = view->target, .target_w = view->w, .target_h = view->h, .stairs = view->stairs, .w = (uint32_t)((float)view->w * scale + 0.5f), .h = (uint32_t)((float)view->h * scale + 0.5f)};
        v->w = v->w < 1 ? 1 : v->w > d.sizes.w ? d.sizes.w : v->w;
        v->h = v->h < 1 ? 1 : v->h > d.sizes.h ? d.sizes.h : v->h;
        GpuView numbers = {0};
        camera_view(&l->camera, aspect, &numbers);
        look_view(l, aspect, &numbers, v);
        Seen3D seen;
        seen_make(&seen, &l->camera, view->whole ? 0 : aspect, &l->look);
        seen.shadows = v->shadow;
        order(l, i, runs, &seen);
        land3d_upload(l, i);
        v->land = l->land;
        lamps_make(l, i, &seen, view->whole, d.where, numbers.lamps, &v->seen);
        lamp_tiles(l, aspect, view->whole, numbers.tiles);
        uint32_t asked = 0;
        for (uint32_t k = 0; k < TILES_3D; k++) asked += (uint32_t)__builtin_popcount(numbers.tiles[k]);
        v->seen.lamps = (float)asked / TILES_3D;
        runs += v->run_count;
        v->first_mark = i * MARKS_3D, v->mark_count = l->mark_count;
        v->first_line = i * LINES_3D, v->line_count = l->line_count;
        gpu_upload(d.views, i * sizeof numbers, &numbers, sizeof numbers);
        gpu_upload(d.joints, i * LIST_JOINTS_3D * sizeof(Place3D), l->joints, l->joint_count * sizeof(Place3D));
        gpu_upload(d.marks, v->first_mark * sizeof(GpuMark), l->marks, l->mark_count * sizeof(GpuMark));
        gpu_upload(d.lines, v->first_line * sizeof(GpuLine), l->lines, l->line_count * sizeof(GpuLine));
    }
    d.view_count = count;
}

Seen3DCount draw3d_seen(uint32_t view) { return view < VIEWS_3D ? d.view[view].seen : (Seen3DCount){0}; }

// ---- passes ----
static PartConstants part_constants(const ModelPart *p, uint32_t view) {
    PartConstants c = {.view = view, .flags = p->flags, .color = {p->color[0], p->color[1], p->color[2], p->color[3]}, .glow = {p->glow[0], p->glow[1], p->glow[2], p->light >= 0}};
    if (image_nearest(p->image)) image_texels((uint32_t)p->image, c.square);
    return c;
}

static void draw_model(GpuPipeline solid, GpuPipeline open, uint32_t view, const Run *r, uint32_t first, uint32_t count, bool lit) {
    const Model *m = model_at(r->slot);
    for (uint32_t i = 0; i < m->part_count; i++) {
        const ModelPart *p = &m->parts[i];
        if (p->index_count == 0) continue;
        const PartConstants c = part_constants(p, view);
        GpuDraw draw = {.pipe = p->flags & MODEL_TWO_SIDED ? open : solid, .buffers = {d.views, d.items, d.joints, model_vertices()}, .indices = model_indices(),
                        .textures = {image_texture(p->image)}, .samplers = {GPU_REPEAT},
                        .first_index = m->indices.first + p->first_index, .index_count = p->index_count, .first_vertex = (int32_t)m->vertices.first,
                        .first_instance = r->first + first, .instance_count = count};
        if (lit) {
            draw.textures[1] = d.shadow, draw.textures[2] = d.lamp_map, draw.textures[3] = d.lamp_pictures, draw.textures[4] = image_texture(p->light);
            draw.samplers[1] = draw.samplers[2] = GPU_SHADOW, draw.samplers[3] = draw.samplers[4] = GPU_SMOOTH;
        }
        gpu_draw(&draw, &c, sizeof c);
    }
}

static void draw_sprites(GpuPipeline pipe, uint32_t view, const Run *r, bool lit) {
    const GpuTexture image = image_texture((int32_t)r->slot);
    const bool square = image_nearest((int32_t)r->slot);
    SheetConstants c = {.view = view, .square = square};
    image_texels(r->slot, c.size);
    GpuDraw draw = {.pipe = pipe, .buffers = {d.views, d.items}, .textures = {image}, .samplers = {square && !lit ? GPU_NEAREST : GPU_SMOOTH},      // in light the shader keeps them square
                    .vertex_count = 4, .first_instance = r->first + (lit ? r->unseen : 0), .instance_count = r->count - (lit ? r->unseen : 0)};
    if (lit) {
        draw.textures[1] = d.shadow, draw.textures[2] = d.lamp_map, draw.textures[3] = d.lamp_pictures;
        draw.samplers[1] = draw.samplers[2] = GPU_SHADOW, draw.samplers[3] = GPU_SMOOTH;
    }
    gpu_draw(&draw, &c, sizeof c);
}

// The squares of the map of lamp shadows that are not as they were, and the pictures that spotlights throw.
static void lamp_passes(uint32_t view) {
    uint32_t count, pictures;
    const LampSide *side = lamps_sides(view, &count);
    const LampPicture *picture = lamps_pictures(view, &pictures);
    const LampRun *runs = lamps_runs(view);
    if (count > 0) {
        gpu_pass_begin(&(GpuPass){.name = "lamp shadows", .depth = d.lamp_map, .depth_only = true, .keep = d.lamp_map_used});
        d.lamp_map_used = true;
    }
    for (uint32_t i = 0; i < count; i++) {
        gpu_region(side[i].place % LAMP_ACROSS_3D * LAMP_SIDE_3D, side[i].place / LAMP_ACROSS_3D * LAMP_SIDE_3D, LAMP_SIDE_3D, LAMP_SIDE_3D);
        gpu_draw(&(GpuDraw){.pipe = d.lamp_clear, .vertex_count = 4, .instance_count = 1}, NULL, 0);
        for (uint32_t k = 0; k < side[i].run_count; k++) {
            const LampRun *r = &runs[side[i].first_run + k];
            if (r->sprite) {
                LampSheetConstants c = {.view = view};
                memcpy(c.clip, side[i].clip, sizeof c.clip);
                memcpy(c.lamp, side[i].lamp, sizeof c.lamp);
                gpu_draw(&(GpuDraw){.pipe = d.sprite_lamp, .buffers = {d.views, d.items, lamps_which()}, .textures = {image_texture((int32_t)r->slot)},
                                    .samplers = {image_nearest((int32_t)r->slot) ? GPU_NEAREST : GPU_SMOOTH}, .vertex_count = 4, .first_instance = r->first, .instance_count = r->count}, &c, sizeof c);
                continue;
            }
            const Model *m = model_at(r->slot);
            for (uint32_t j = 0; j < m->part_count; j++) {
                const ModelPart *p = &m->parts[j];
                if (p->index_count == 0) continue;
                LampPartConstants c = {.part = part_constants(p, view)};
                memcpy(c.clip, side[i].clip, sizeof c.clip);
                gpu_draw(&(GpuDraw){.pipe = d.mesh_lamp, .buffers = {d.views, d.items, d.joints, model_vertices(), lamps_which()}, .indices = model_indices(), .textures = {image_texture(p->image)},
                                    .samplers = {GPU_REPEAT}, .first_index = m->indices.first + p->first_index, .index_count = p->index_count, .first_vertex = (int32_t)m->vertices.first,
                                    .first_instance = r->first, .instance_count = r->count}, &c, sizeof c);
            }
        }
    }
    if (count > 0) gpu_pass_end();
    if (pictures > 0) {
        gpu_pass_begin(&(GpuPass){.name = "lamp pictures", .color = d.lamp_pictures, .keep = true});
        for (uint32_t i = 0; i < pictures; i++) {
            gpu_region(picture[i].place % 4 * LAMP_SIDE_3D, picture[i].place / 4 * LAMP_SIDE_3D, LAMP_SIDE_3D, LAMP_SIDE_3D);
            gpu_draw(&(GpuDraw){.pipe = d.lamp_picture, .textures = {image_texture((int32_t)picture[i].slot)}, .samplers = {GPU_SMOOTH}, .vertex_count = 4, .instance_count = 1}, NULL, 0);
        }
        gpu_pass_end();
    }
    lamps_drawn(view);
}

static void shadow_pass(uint32_t view) {
    const ViewState *v = &d.view[view];
    gpu_pass_begin(&(GpuPass){.name = "shadows", .depth = d.shadow, .depth_only = true});
    for (uint32_t i = 0; i < v->run_count; i++) {
        const Run *r = &d.runs[v->first_run + i];
        if (r->casting == 0) continue;                             // sparks and bands among them
        if (r->kind == RUN_STANDING) draw_sprites(d.sprite_shadow, view, r, false);
        else draw_model(d.mesh_shadow, d.mesh_shadow, view, r, 0, r->casting, false);
    }
    gpu_pass_end();
}

// Looks at the solid scene once more: how much light reaches each point, then that and the lines on top of the light.
static void around_passes(uint32_t view) {
    const ViewState *v = &d.view[view];
    const uint32_t w = half_of(v->w), h = half_of(v->h);
    const AroundConstants c = {.view = view, .reach = 1.2f, .amount = v->contact, .thick = 0.8f, .size = {(float)v->w, (float)v->h}, .one = {1 / (float)d.sizes.w, 1 / (float)d.sizes.h},
        .half_size = {(float)w, (float)h}, .half_one = {1 / (float)half_of(d.sizes.w), 1 / (float)half_of(d.sizes.h)}, .ink = v->ink, .ink_room = v->ink_room,
        .line_width = max3f(1, (float)v->h / 400)};                // the same line in every size of the picture: nearly three pixels of 1080
    const struct { GpuPipeline pipe; GpuTexture from, to; } steps[] = {{d.contact_pipe, d.shadow, d.contact[0]}, {d.contact_soft, d.contact[0], d.contact[1]}, {d.ink, d.contact[1], d.light}};
    for (int i = v->contact > 0 ? 0 : 2; i < 3; i++) {             // the first has no contact yet and does not read its third texture
        gpu_pass_begin(&(GpuPass){.name = i < 2 ? "contact" : "lines", .color = steps[i].to, .keep = i == 2, .w = i == 2 ? v->w : w, .h = i == 2 ? v->h : h});
        gpu_draw(&(GpuDraw){.pipe = steps[i].pipe, .buffers = {d.views}, .textures = {d.depth, d.about, steps[i].from}, .samplers = {GPU_NEAREST, GPU_NEAREST, GPU_NEAREST},
                            .vertex_count = 4, .instance_count = 1}, &c, sizeof c);
        gpu_pass_end();
    }
}

static void scene_pass(uint32_t view) {
    const ViewState *v = &d.view[view];
    const Run *runs = &d.runs[v->first_run];
    const uint32_t ground = v->solid_runs + v->lying_runs, constants[4] = {view, 0, 0, 0};
    const bool around = v->contact > 0 || v->ink > 0 || v->ink_room > 0;
    GpuPass pass = {.name = "room", .color = d.light, .depth = d.depth, .extra = around ? d.about : (GpuTexture){0}, .clear = {v->background[0], v->background[1], v->background[2], 1}, .w = v->w, .h = v->h};
    gpu_pass_begin(&pass);
    for (uint32_t i = 0; i < v->solid_runs; i++) if (runs[i].count > runs[i].unseen) draw_model(around ? d.told : d.mesh, around ? d.told_open : d.mesh_open, view, &runs[i], runs[i].unseen, runs[i].count - runs[i].unseen, true);
    if (around) {                                                  // what is flat on the ground has nothing to tell
        gpu_pass_end();
        pass.extra = (GpuTexture){0}, pass.keep = true;
        gpu_pass_begin(&pass);
    }
    for (uint32_t i = v->solid_runs; i < ground; i++) draw_sprites(d.lying, view, &runs[i], true);
    if (v->mark_count > 0)                                         // on the ground, under everything that stands
        gpu_draw(&(GpuDraw){.pipe = d.mark, .buffers = {d.views, d.marks}, .vertex_count = 4, .first_instance = v->first_mark, .instance_count = v->mark_count}, constants, sizeof constants);
    if (around) {                                                  // lines and dark corners lie over carpets and signs, and under what one can see through
        gpu_pass_end();
        around_passes(view);
        gpu_pass_begin(&pass);
    }
    for (uint32_t i = ground; i < v->run_count; i++) {
        const Run *r = &runs[i];
        if (r->count == r->unseen) continue;
        switch (r->kind) {
        case RUN_FADED:                                            // first only its depth, or one would see its own inside
            draw_model(d.mesh_depth, d.mesh_depth, view, r, 0, 1, false);
            draw_model(d.mesh_fade, d.mesh_fade, view, r, 0, 1, true);
            break;
        case RUN_STANDING: draw_sprites(d.standing, view, r, true); break;
        case RUN_LAND: land3d_draw(&v->land, view, d.views, (const GpuTexture[3]){d.shadow, d.lamp_map, d.lamp_pictures}); break;
        case RUN_SPARKS:
            gpu_draw(&(GpuDraw){.pipe = r->slot ? d.spark_image : d.spark, .buffers = {d.views, d.sparks}, .textures = {r->slot ? image_texture((int32_t)r->slot - 1) : (GpuTexture){0}},
                                .samplers = {r->slot && image_nearest((int32_t)r->slot - 1) ? GPU_NEAREST : GPU_SMOOTH}, .vertex_count = 4, .first_instance = r->first, .instance_count = r->count}, constants, sizeof constants);
            break;
        case RUN_BANDS:
            gpu_draw(&(GpuDraw){.pipe = d.band, .buffers = {d.views, d.bands}, .vertex_count = 4, .first_instance = r->first, .instance_count = r->count}, constants, sizeof constants);
            break;
        case RUN_MODELS: case RUN_LYING: break;                    // they came first
        }
    }
    gpu_pass_end();
}

typedef struct { uint32_t w, h, full_w, full_h; } Part2D;      // the part in use, and the whole texture
static void post(GpuPipeline pipe, GpuTexture source, GpuTexture glow, Part2D from, float to_w, float to_h, PostConstants c) {
    c.texel[0] = 1 / (float)from.full_w, c.texel[1] = 1 / (float)from.full_h;
    c.to_source[0] = (float)from.w * c.texel[0] / to_w, c.to_source[1] = (float)from.h * c.texel[1] / to_h;
    c.limit[0] = ((float)from.w - 0.5f) * c.texel[0], c.limit[1] = ((float)from.h - 0.5f) * c.texel[1];
    gpu_draw(&(GpuDraw){.pipe = pipe, .textures = {source, glow}, .vertex_count = 4, .instance_count = 1}, &c, sizeof c);
}

void draw3d_draw(uint32_t view) {
    assert(view < d.view_count && "draw3d_upload comes first");
    const ViewState *v = &d.view[view];
    if (v->shadow) shadow_pass(view);
    lamp_passes(view);
    scene_pass(view);

    Part2D step[GLOW_STEPS + 1] = {{v->w, v->h, d.sizes.w, d.sizes.h}};
    for (int i = 0; i < GLOW_STEPS; i++) step[i + 1] = (Part2D){half_of(step[i].w), half_of(step[i].h), half_of(step[i].full_w), half_of(step[i].full_h)};
    if (v->bloom > 0) {
        for (int i = 0; i < GLOW_STEPS; i++) {
            gpu_pass_begin(&(GpuPass){.name = "glow", .color = d.glow[i], .w = step[i + 1].w, .h = step[i + 1].h});
            post(d.down, i ? d.glow[i - 1] : d.light, (GpuTexture){0}, step[i], (float)step[i + 1].w, (float)step[i + 1].h, (PostConstants){0});
            gpu_pass_end();
        }
        for (int i = GLOW_STEPS - 1; i > 0; i--) {
            gpu_pass_begin(&(GpuPass){.name = "glow", .color = d.glow[i - 1], .keep = true, .w = step[i].w, .h = step[i].h});
            post(d.up, d.glow[i], (GpuTexture){0}, step[i + 1], (float)step[i].w, (float)step[i].h, (PostConstants){0});
            gpu_pass_end();
        }
    }

    const float w = (float)v->target_w, h = (float)v->target_h;
    gpu_pass_begin(&(GpuPass){.name = "to the screen", .color = v->target, .clear = {0, 0, 0, 1}, .w = v->target_w, .h = v->target_h});
    const Part2D glow = step[1];
    post(d.finish, d.light, d.glow[0], step[0], w, h, (PostConstants){.a = v->exposure, .b = v->bloom, .c = {v->vignette, 1 / w, 1 / h, 1.0f / GLOW_STEPS},
         .e = {v->stairs ? 0.0f : 1.0f, v->dark_tint[0], v->dark_tint[1], v->dark_tint[2]}, .f = {v->bright_tint[0], v->bright_tint[1], v->bright_tint[2], v->contrast}, .g = v->saturation, .d = {(float)glow.w / (float)glow.full_w / w, (float)glow.h / (float)glow.full_h / h, ((float)glow.w - 0.5f) / (float)glow.full_w, ((float)glow.h - 0.5f) / (float)glow.full_h}});
    if (v->line_count > 0) {
        const LineConstants c = {.view = view, .size = {w, h}, .used = {(float)v->w / (float)d.sizes.w, (float)v->h / (float)d.sizes.h}};
        gpu_draw(&(GpuDraw){.pipe = d.line, .buffers = {d.views, d.lines}, .textures = {d.depth}, .samplers = {GPU_NEAREST}, .vertex_count = 4,
                            .first_instance = v->first_line, .instance_count = v->line_count}, &c, sizeof c);
    }
    gpu_pass_end();
}
