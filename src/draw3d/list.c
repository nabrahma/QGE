// One frame as a list: places, the camera, everything that add3d_ takes, and what a ray hits in it. No GPU here.
#include "draw3d/inside.h"
#include <assert.h>
#include <string.h>

enum { FLAT_BACK = 200 };                           // a flat camera also sees this many metres behind its eye

// ---- places and colours ----
Place3D place3d(const float at[3], float turn, const float size[3]) {
    const float s = eng_sinf(turn), c = eng_cosf(turn), one[3] = {1, 1, 1};
    if (!size) size = one;
    return (Place3D){{c * size[0], 0, s * size[2], at[0], 0, size[1], 0, at[1], -s * size[0], 0, c * size[2], at[2]}};
}

Place3D place3d_mul(const Place3D *outer, const Place3D *inner) {
    Place3D r;
    for (int y = 0; y < 3; y++) for (int x = 0; x < 4; x++) {
        const float *o = &outer->m[y * 4];
        r.m[y * 4 + x] = o[0] * inner->m[x] + o[1] * inner->m[4 + x] + o[2] * inner->m[8 + x] + (x == 3 ? o[3] : 0);
    }
    return r;
}

void place3d_point(const Place3D *p, const float in[3], float out[3]) {
    const float x = in[0], y = in[1], z = in[2];
    for (int i = 0; i < 3; i++) out[i] = p->m[i * 4] * x + p->m[i * 4 + 1] * y + p->m[i * 4 + 2] * z + p->m[i * 4 + 3];
}

static float linear(uint32_t color, int channel) {
    const float v = (float)(color >> (8 * channel) & 255) / 255;
    return v <= 0.04045f ? v / 12.92f : powf((v + 0.055f) / 1.055f, 2.4f);
}

void light3d(uint32_t color, float strength, float out[3]) { for (int i = 0; i < 3; i++) out[i] = linear(color, i) * strength; }

static void tint_of(uint32_t color, float fade, float out[4]) {
    if (color == 0) color = 0xFFFFFFFF;
    light3d(color, 1, out);
    out[3] = (float)(color >> 24) / 255 * (1 - clamp3f(fade, 0, 1));
}

static void flash_of(uint32_t color, float out[4]) {
    light3d(color, 1, out);
    out[3] = (float)(color >> 24) / 255;
}

// ---- the camera ----
Axes3D camera_axes(const Camera3D *c) {
    const float s = eng_sinf(c->turn), co = eng_cosf(c->turn), ts = eng_sinf(c->tilt), tc = eng_cosf(c->tilt);
    Axes3D a = {.right = {co, 0, -s}, .up = {-s * ts, tc, -co * ts}, .forward = {-s * tc, -ts, -co * tc}};
    for (int i = 0; i < 3; i++) a.eye[i] = c->at[i] - a.forward[i] * c->distance;
    if (c->angle > 0) a.tan_half = eng_sinf(c->angle * 0.5f) / eng_cosf(c->angle * 0.5f);
    return a;
}

void camera3d_ray(const Camera3D *c, float px, float py, float w, float h, float from[3], float way[3]) {
    const Axes3D a = camera_axes(c);
    const float half = a.tan_half > 0 ? a.tan_half : c->height * 0.5f, x = (2 * px / w - 1) * half * w / h, y = (1 - 2 * py / h) * half;
    for (int i = 0; i < 3; i++) {
        const float side = a.right[i] * x + a.up[i] * y;
        way[i] = a.tan_half > 0 ? a.forward[i] + side : a.forward[i];
        from[i] = a.tan_half > 0 ? a.eye[i] : a.eye[i] + side - a.forward[i] * FLAT_BACK;
    }
    unit3(way);
}

bool camera3d_pixel(const Camera3D *c, const float at[3], float w, float h, float *px, float *py) {
    const Axes3D a = camera_axes(c);
    const float d[3] = {at[0] - a.eye[0], at[1] - a.eye[1], at[2] - a.eye[2]}, depth = dot3(d, a.forward);
    *px = *py = 0;
    if (a.tan_half > 0 && depth <= 1e-4f) return false;
    const float half = a.tan_half > 0 ? a.tan_half * depth : c->height * 0.5f;
    *px = (dot3(d, a.right) / (half * w / h) + 1) * 0.5f * w;
    *py = (1 - dot3(d, a.up) / half) * 0.5f * h;
    return true;
}

Look3D look3d_default(void) {
    return (Look3D){.sun_way = {-0.55f, -1, -0.35f}, .sun = {1.95f, 1.5f, 1.02f}, .sky = {0.27f, 0.33f, 0.52f}, .ground = {0.15f, 0.10f, 0.11f},
                    .edge = 0.3f, .rim = 0.6f, .fog = {0.10f, 0.11f, 0.15f}, .fog_from = 25, .fog_to = 90, .bloom = 0.05f, .exposure = 1, .vignette = 0.25f};
}

// ---- how large things are ----
// The most that a matrix makes anything longer, rounded up. Exact for turns with one scale.
float stretch3(const Place3D *p) {
    float worst = 0;
    for (int a = 0; a < 3; a++) {
        float sum = 0;
        for (int b = 0; b < 3; b++) sum += fabsf(p->m[a] * p->m[b] + p->m[4 + a] * p->m[4 + b] + p->m[8 + a] * p->m[8 + b]);
        worst = max3f(worst, sum);
    }
    return sqrtf(worst);
}

// In the space of the model. A little more than its corners need.
static void posed_box(const Model *m, const Place3D *skin, float low[3], float high[3]) {
    if (!skin) {
        memcpy(low, m->low, sizeof m->low);
        memcpy(high, m->high, sizeof m->high);
    } else {
        for (int i = 0; i < 3; i++) low[i] = 1e9f, high[i] = -1e9f;
        for (uint32_t j = 0; j < m->joint_count; j++) {
            if (m->reach[j] < 0) continue;                  // nothing hangs on it
            float at[3];
            place3d_point(&skin[j], m->middle[j], at);
            const float r = m->reach[j] * stretch3(&skin[j]);
            for (int i = 0; i < 3; i++) low[i] = min3f(low[i], at[i] - r), high[i] = max3f(high[i], at[i] + r);
        }
    }
    for (int i = 0; i < 3; i++) low[i] -= 1e-3f, high[i] += 1e-3f;
}

static Box3D box_of(const Place3D *p, const float low[3], const float high[3]) {
    const float middle[3] = {(low[0] + high[0]) * 0.5f, (low[1] + high[1]) * 0.5f, (low[2] + high[2]) * 0.5f};
    Box3D b;
    place3d_point(p, middle, b.at);
    for (int side = 0; side < 3; side++) for (int i = 0; i < 3; i++) b.half[side][i] = p->m[i * 4 + side] * (high[side] - low[side]) * 0.5f;
    return b;
}

// ---- lists ----
bool list3d_init(List3D *l, Arena *a) {
    *l = (List3D){.look = look3d_default(), .camera = {.distance = 18, .tilt = 0.87f, .angle = 0.6f}};
    l->items = arena_push(a, ITEMS_3D * sizeof(Item3D), 16);
    l->joints = arena_push(a, LIST_JOINTS_3D * sizeof(Place3D), 16);
    l->sparks = arena_push(a, SPARKS_3D * sizeof(GpuSpark), 16);
    l->marks = arena_push(a, MARKS_3D * sizeof(GpuMark), 16);
    l->lines = arena_push(a, LINES_3D * sizeof(GpuLine), 16);
    l->bands = arena_push(a, BANDS_3D * sizeof(GpuBand), 16);
    return l->items && l->joints && l->sparks && l->marks && l->lines && l->bands;
}

void list3d_clear(List3D *l) { l->item_count = l->lamp_count = l->band_count = l->spark_count = l->mark_count = l->line_count = l->joint_count = l->refused = 0, l->land = (Land3D){0}; }

static bool refuse(List3D *l) {
    l->refused++;
    return false;
}

bool add3d_model(List3D *l, const Model3D *m) {
    const Model *model = model_find(m->model);
    const bool posed = model && m->pose && model->joint_count > 0;
    if (!model || l->item_count == ITEMS_3D || (posed && (m->pose->count != model->joint_count || l->joint_count + model->joint_count > LIST_JOINTS_3D))) return refuse(l);
    // A place of nothing but zeros was forgotten. One number that is none would be spread over the whole picture by the glow.
    bool placed = false;
    for (int k = 0; k < 12; k++) placed |= m->place.m[k] != 0;
    if (!placed || !sane3d(m->place.m, 12) || !sane3d(&m->fade, 1) || !sane3d(&m->glow, 1) || !sane3d(&m->baked_off, 1) || (posed && !sane3d(m->pose->joints[0].position, m->pose->count * sizeof(Joint3D) / sizeof(float)))) return refuse(l);
    Item3D *i = &l->items[l->item_count];
    *i = (Item3D){.handle = m->model, .id = m->id, .version = model->version};
    memcpy(i->gpu.row, m->place.m, sizeof i->gpu.row);
    tint_of(m->tint, m->fade, i->gpu.tint);
    flash_of(m->flash, i->gpu.flash);
    i->gpu.flags = m->flags & (FIGURE_3D | UNLIT_3D | NO_SHADOW_3D);
    i->gpu.glow = m->glow > 0 ? m->glow : 0, i->gpu.baked = 1 - clamp3f(m->baked_off, 0, 1);
    if (i->gpu.tint[3] <= 0) return true;           // gone
    i->see_through = i->gpu.tint[3] < 1;
    if (posed) {
        pose_skin(model, m->pose, &l->joints[l->joint_count]);
        i->gpu.joints = l->joint_count + 1;
        l->joint_count += model->joint_count;
    }
    float low[3], high[3];
    posed_box(model, posed ? &l->joints[i->gpu.joints - 1] : NULL, low, high);
    i->box = box_of(&m->place, low, high);
    l->item_count++;
    return true;
}

// A standing sprite is drawn parallel to the screen, so that it looks as it was painted from every camera. Only its depth is that of
// something upright: shaders/sprite.hlsl and sprite_hit take it from a plane through its foot. So it hides behind things, and hides
// them, as if it stood there, and does not sink into the wall behind it. That plane leans back a little (7 degrees for a camera that
// looks down by 47), and the more the steeper the camera is: seen from straight above it is parallel to the screen too.
void sprite_edges(const Axes3D *a, const Sprite3D *s, float right[3], float up[3]) {
    const float sine = eng_sinf(s->turn), cosine = eng_cosf(s->turn);
    if (s->flags & LYING_3D) {
        right[0] = cosine * s->width, right[1] = 0, right[2] = -sine * s->width;
        up[0] = -sine * s->height, up[1] = 0, up[2] = -cosine * s->height;
        return;
    }
    for (int i = 0; i < 3; i++) {
        right[i] = (a->right[i] * cosine - a->up[i] * sine) * s->width;
        up[i] = (a->right[i] * sine + a->up[i] * cosine) * s->height;
    }
}

bool add3d_sprite(List3D *l, const Sprite3D *s) {
    const Image *image = image_find(s->image);
    if (!image || l->item_count == ITEMS_3D || !sane3d((const float[]){s->at[0], s->at[1], s->at[2], s->width, s->height, s->turn, s->fade, s->glow}, 8) || !sane3d(s->part, 4)) return refuse(l);
    Item3D *i = &l->items[l->item_count];
    *i = (Item3D){.handle = s->image, .id = s->id, .sprite = true, .see_through = true};
    const Axes3D axes = camera_axes(&l->camera);
    float right[3], up[3];
    sprite_edges(&axes, s, right, up);
    for (int k = 0; k < 3; k++) i->gpu.row[0][k] = right[k], i->gpu.row[1][k] = up[k], i->gpu.row[2][k] = s->at[k];
    i->gpu.row[0][3] = s->width, i->gpu.row[1][3] = s->height;
    tint_of(s->tint, s->fade, i->gpu.tint);
    flash_of(s->flash, i->gpu.flash);
    const bool whole = s->part[0] == 0 && s->part[1] == 0 && s->part[2] == 0 && s->part[3] == 0;
    const float all[4] = {0, 0, 1, 1}, *part = whole ? all : s->part;
    const bool mirror = s->flags & MIRROR_3D;
    i->gpu.part[0] = part[mirror ? 2 : 0], i->gpu.part[1] = part[1], i->gpu.part[2] = part[mirror ? 0 : 2], i->gpu.part[3] = part[3];
    i->gpu.flags = s->flags | (s->flags & SHINE_3D ? UNLIT_3D | NO_SHADOW_3D : 0);
    i->gpu.glow = s->glow > 0 ? s->glow : 0;
    // Its shadow is that of a copy which is turned to the sun, so a ball around the foot it is.
    const float reach = sqrtf(s->width * s->width * 0.25f + s->height * s->height);
    i->box = (Box3D){.at = {s->at[0], s->at[1], s->at[2]}, .half = {{reach, 0, 0}, {0, reach, 0}, {0, 0, reach}}};
    l->item_count += i->gpu.tint[3] > 0;
    return true;
}

void sheet3d(float part[4], uint32_t columns, uint32_t rows, uint32_t frame) {
    assert(columns > 0 && rows > 0);
    const uint32_t x = frame % columns, y = frame / columns % rows;
    part[0] = (float)x / (float)columns, part[1] = (float)y / (float)rows;
    part[2] = (float)(x + 1) / (float)columns, part[3] = (float)(y + 1) / (float)rows;
}

bool add3d_spark(List3D *l, const Spark3D *s) {
    if (l->spark_count == SPARKS_3D || !sane3d(s->at, 3) || !sane3d(s->tail, 3) || !sane3d((const float[]){s->size, s->glow, s->cover, s->turn}, 4)) return refuse(l);
    if (s->image && (!image_find(s->image) || !sane3d(s->part, 4))) return refuse(l);
    const bool whole = s->part[2] == 0 && s->part[3] == 0, still = s->image != 0;
    ((GpuSpark *)l->sparks)[l->spark_count++] = (GpuSpark){.at = {s->at[0], s->at[1], s->at[2]}, .size = s->size,
        .tail = {still ? 0 : s->tail[0], still ? 0 : s->tail[1], still ? 0 : s->tail[2]}, .turn = s->turn, .image = s->image,
        .part = {whole ? 0 : s->part[0], whole ? 0 : s->part[1], whole ? 1 : s->part[2], whole ? 1 : s->part[3]},
        .glow = s->glow == 0 ? 1 : s->glow, .color = s->color, .cover = clamp3f(s->cover, 0, 1)};
    return true;
}

bool add3d_band(List3D *l, const Band3D *b) {
    if (b->count < 2 || b->count - 1 > BANDS_3D - l->band_count || !sane3d((const float[]){b->width, b->glow, b->cover}, 3)) return refuse(l);
    for (uint32_t i = 0; i < b->count; i++) if (!sane3d(b->at[i], 3) || (b->to && !sane3d(b->to[i], 3))) return refuse(l);
    const Axes3D a = camera_axes(&l->camera);
    float side[3] = {0}, from[3] = {0}, to[3] = {0};
    for (uint32_t i = 0; i < b->count; i++) {
        const float *p = b->at[i], back = (float)i / (float)(b->count - 1);
        const float was_from[3] = {from[0], from[1], from[2]}, was_to[3] = {to[0], to[1], to[2]};
        if (!b->to) {                                       // across the way it goes, as the camera sees it, and never turning over between two points
            // Whatever hardly moves trembles this way and that, so the way is looked at over half a width at least.
            float way[3] = {0};
            for (uint32_t near = 1; near < b->count && dot3(way, way) < b->width * b->width * 0.25f; near++) {
                const float *next = b->at[i + near < b->count ? i + near : b->count - 1], *last = b->at[i > near ? i - near : 0];
                for (int k = 0; k < 3; k++) way[k] = last[k] - next[k];
            }
            const float eye[3] = {a.tan_half > 0 ? a.eye[0] - p[0] : -a.forward[0], a.tan_half > 0 ? a.eye[1] - p[1] : -a.forward[1], a.tan_half > 0 ? a.eye[2] - p[2] : -a.forward[2]};
            float across[3];
            cross3(way, eye, across);
            if (dot3(across, across) > 1e-12f) {
                unit3(across);
                const float turned = dot3(across, side) < 0 ? -1.0f : 1.0f;
                for (int k = 0; k < 3; k++) side[k] = across[k] * turned;
            }
        }
        const float half = b->width * 0.5f * (1 - back);
        for (int k = 0; k < 3; k++) from[k] = b->to ? p[k] : p[k] - side[k] * half, to[k] = b->to ? b->to[i][k] : p[k] + side[k] * half;
        if (i == 0) continue;
        ((GpuBand *)l->bands)[l->band_count++] = (GpuBand){.at = {was_from[0], was_from[1], was_from[2]}, .back = (float)(i - 1) / (float)(b->count - 1), .to = {was_to[0], was_to[1], was_to[2]}, .back_to = back,
            .at2 = {from[0], from[1], from[2]}, .glow = b->glow == 0 ? 1 : b->glow, .to2 = {to[0], to[1], to[2]}, .cover = clamp3f(b->cover, 0, 1), .color = b->color, .blade = b->to != NULL};
    }
    return true;
}

bool add3d_mark(List3D *l, const Mark3D *m) {
    if (l->mark_count == MARKS_3D || !sane3d(m->at, 3) || !sane3d(m->to, 3) || !sane3d((const float[]){m->radius, m->width, m->turn, m->open, m->fill, m->glow, m->slope[0], m->slope[1]}, 8)) return refuse(l);
    ((GpuMark *)l->marks)[l->mark_count++] = (GpuMark){.at = {m->at[0], m->at[1], m->at[2]}, .radius = m->radius, .to = {m->to[0], m->to[1], m->to[2]}, .width = m->width,
        .turn = m->turn, .open = m->open, .fill = clamp3f(m->fill, 0, 1), .glow = m->glow == 0 ? 1 : m->glow, .color = m->color, .kind = (uint32_t)m->kind | (m->upright ? 16u : 0), .slope = {m->slope[0], m->slope[1]}};
    return true;
}

bool add3d_lamp(List3D *l, const Lamp3D *lamp) {
    if (l->lamp_count == LAMPS_3D || !sane3d(lamp->at, 3) || !sane3d(&lamp->reach, 1) || !sane3d(lamp->light, 3) || !sane3d(lamp->way, 3) || !sane3d(lamp->right, 3) ||
        !sane3d((const float[]){lamp->shadow, lamp->gap, lamp->angle, lamp->soft}, 4)) return refuse(l);
    if (lamp->reach > 0) l->lamps[l->lamp_count++] = *lamp;
    return true;
}

bool add3d_line(List3D *l, const float from[3], const float to[3], uint32_t color, float width, bool on_top) {
    if (l->line_count == LINES_3D || !sane3d(from, 3) || !sane3d(to, 3) || !sane3d(&width, 1)) return refuse(l);
    ((GpuLine *)l->lines)[l->line_count++] = (GpuLine){.from = {from[0], from[1], from[2]}, .width = on_top ? -width : width, .to = {to[0], to[1], to[2]}, .color = color};
    return true;
}

// ---- what a ray hits ----
static bool ray_box(const float from[3], const float way[3], const float low[3], const float high[3], float nearest) {
    float enter = 0, leave = nearest;
    for (int i = 0; i < 3; i++) {
        if (way[i] == 0) {
            if (from[i] < low[i] || from[i] > high[i]) return false;
            continue;
        }
        const float a = (low[i] - from[i]) / way[i], b = (high[i] - from[i]) / way[i];
        enter = max3f(enter, min3f(a, b));
        leave = min3f(leave, max3f(a, b));
    }
    return enter <= leave;
}

static bool ray_triangle(const float from[3], const float way[3], float c[3][3], bool both_sides, float *distance) {
    const float e1[3] = {c[1][0] - c[0][0], c[1][1] - c[0][1], c[1][2] - c[0][2]}, e2[3] = {c[2][0] - c[0][0], c[2][1] - c[0][1], c[2][2] - c[0][2]};
    const float s[3] = {from[0] - c[0][0], from[1] - c[0][1], from[2] - c[0][2]};
    float p[3], q[3];
    cross3(way, e2, p);
    const float det = dot3(e1, p);
    if (both_sides ? det == 0 : det <= 0) return false;     // det > 0: the ray meets the front
    const float u = dot3(s, p) / det;
    cross3(s, e1, q);
    const float v = dot3(way, q) / det, t = dot3(e2, q) / det;
    if (!(u >= 0 && v >= 0 && u + v <= 1 && t > 0 && t < *distance)) return false;
    *distance = t;
    return true;
}

static void skinned(const ModelVertex *v, const Place3D *skin, float out[3]) {
    out[0] = out[1] = out[2] = 0;
    for (int k = 0; k < 4; k++) {
        if (v->weights[k] == 0) continue;
        float at[3];
        place3d_point(&skin[v->joints[k]], v->position, at);
        for (int i = 0; i < 3; i++) out[i] += at[i] * ((float)v->weights[k] / 255);
    }
}

static bool invert(const Place3D *p, Place3D *out) {
    const float *m = p->m;
    const float a = m[5] * m[10] - m[6] * m[9], b = m[6] * m[8] - m[4] * m[10], c = m[4] * m[9] - m[5] * m[8], det = m[0] * a + m[1] * b + m[2] * c;
    if (!(fabsf(det) > 1e-18f)) return false;
    float *o = out->m;
    o[0] = a / det, o[1] = (m[2] * m[9] - m[1] * m[10]) / det, o[2] = (m[1] * m[6] - m[2] * m[5]) / det;
    o[4] = b / det, o[5] = (m[0] * m[10] - m[2] * m[8]) / det, o[6] = (m[2] * m[4] - m[0] * m[6]) / det;
    o[8] = c / det, o[9] = (m[1] * m[8] - m[0] * m[9]) / det, o[10] = (m[0] * m[5] - m[1] * m[4]) / det;
    for (int i = 0; i < 3; i++) o[i * 4 + 3] = -(o[i * 4] * m[3] + o[i * 4 + 1] * m[7] + o[i * 4 + 2] * m[11]);
    return true;
}

bool model_hit(const List3D *l, const Item3D *item, const float from[3], const float way[3], bool use_box, float *distance, float normal[3]) {
    const Model *m = model_find(item->handle);
    Place3D place, back;
    memcpy(&place, item->gpu.row, sizeof place);
    if (!m || m->version != item->version || !invert(&place, &back)) return false;
    float o[3], w[3], low[3], high[3];
    place3d_point(&back, from, o);                          // `way` is not made 1 long again, so distances stay those of the world
    for (int i = 0; i < 3; i++) w[i] = back.m[i * 4] * way[0] + back.m[i * 4 + 1] * way[1] + back.m[i * 4 + 2] * way[2];
    const Place3D *skin = item->gpu.joints ? &l->joints[item->gpu.joints - 1] : NULL;
    posed_box(m, skin, low, high);
    if (use_box && !ray_box(o, w, low, high, *distance)) return false;
    const ModelVertex *v = model_vertex_data(m);
    const uint32_t *index = model_index_data(m);
    bool hit = false;
    for (uint32_t p = 0; p < m->part_count; p++) for (uint32_t t = 0; t < m->parts[p].index_count; t += 3) {
        float c[3][3];
        for (int k = 0; k < 3; k++) {
            const ModelVertex *from_file = &v[index[m->parts[p].first_index + t + (uint32_t)k]];
            if (skin) skinned(from_file, skin, c[k]);
            else memcpy(c[k], from_file->position, sizeof c[k]);
        }
        if (!ray_triangle(o, w, c, m->parts[p].flags & MODEL_TWO_SIDED, distance)) continue;
        hit = true;
        float a[3], b[3], corner[3][3];
        for (int k = 0; k < 3; k++) place3d_point(&place, c[k], corner[k]);
        for (int i = 0; i < 3; i++) a[i] = corner[1][i] - corner[0][i], b[i] = corner[2][i] - corner[0][i];
        cross3(a, b, normal);
        unit3(normal);
        if (dot3(normal, way) > 0) for (int i = 0; i < 3; i++) normal[i] = -normal[i];
    }
    return hit;
}

static bool sprite_hit(const List3D *l, const Item3D *item, const float from[3], const float way[3], float *distance, float normal[3]) {
    const float *right = item->gpu.row[0], *up = item->gpu.row[1], *at = item->gpu.row[2];
    const float low = item->gpu.flags & LYING_3D ? -0.5f : 0;
    float n[3];
    cross3(right, up, n);
    const float facing = dot3(n, way), d[3] = {at[0] - from[0], at[1] - from[1], at[2] - from[2]};
    if (facing == 0) return false;
    float t = dot3(n, d) / facing;
    const float p[3] = {way[0] * t - d[0], way[1] * t - d[1], way[2] * t - d[2]};
    const float x = dot3(p, right) / dot3(right, right), y = dot3(p, up) / dot3(up, up);
    if (!(t > 0 && x >= -0.5f && x <= 0.5f && y >= low && y <= low + 1)) return false;
    if (!(item->gpu.flags & LYING_3D)) {            // the upright plane, as in the shader
        const Axes3D a = camera_axes(&l->camera);
        const float plane[3] = {a.forward[0] * 9, a.forward[1], a.forward[2] * 9};
        if (dot3(way, plane) > 0) t = dot3(d, plane) / dot3(way, plane);
    }
    if (!(t > 0 && t < *distance)) return false;
    *distance = t;
    unit3(n);
    for (int i = 0; i < 3; i++) normal[i] = facing > 0 ? -n[i] : n[i];
    return true;
}

bool list3d_hit(const List3D *l, const float from[3], const float way[3], Hit3D *out) {
    *out = (Hit3D){.distance = 1e9f};
    bool any = false;
    for (uint32_t i = 0; i < l->item_count; i++) {
        const Item3D *item = &l->items[i];
        if (!(item->sprite ? sprite_hit(l, item, from, way, &out->distance, out->normal) : model_hit(l, item, from, way, true, &out->distance, out->normal))) continue;
        any = true;
        out->id = item->id;
        out->sprite = item->sprite;
    }
    for (int i = 0; i < 3; i++) out->at[i] = from[i] + way[i] * out->distance;
    return any;
}
