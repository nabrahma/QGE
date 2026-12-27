// Models made in code, for the tests, the benchmark and tests/shots/room_shots.c, until real ones come from tools/cook. Not part of the engine.
// A Maker collects corners, parts, joints and clips; maker_blob writes them as a ModelBlob, exactly as cook does. At the end what finish.hlsl does with light, for tests that compare pixels.
#ifndef QGE_TEST_MODEL_H
#define QGE_TEST_MODEL_H
#include "draw3d/inside.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

enum { MAKER_VERTICES = 60000, MAKER_INDICES = 200000, MAKER_CLIPS = 4, MAKER_FRAMES = 64 };
typedef struct {
    ModelVertex v[MAKER_VERTICES];
    uint32_t    i[MAKER_INDICES], vn, in;
    ModelPart   parts[MODEL_MAX_PARTS];
    uint32_t    part_count;
    struct { const uint8_t *rgba; uint32_t w, h, key; bool packed; } images[MODEL_MAX_IMAGES];      // packed: rgba is packed_bytes of BC7
    uint32_t    image_count;
    ModelJoint  joints[MODEL_MAX_JOINTS];
    float       joint_at[MODEL_MAX_JOINTS][3];      // in the model, at rest; no joint is turned at rest
    uint32_t    joint_count;
    struct { char name[MODEL_NAME]; uint32_t frames; ModelPose poses[MAKER_FRAMES][MODEL_MAX_JOINTS]; } clips[MAKER_CLIPS];
    uint32_t    clip_count;
    uint32_t    color;                              // of the corners made from now on, linear bytes
    uint8_t     joint, next_joint;                  // corners hang on `joint`; the end of a limb is shared with next_joint
    float       tile;                               // metres per repeat of the image; 0 = uv from 0 to 1
} Maker;

static inline Maker *maker_new(void) {
    Maker *m = calloc(1, sizeof *m);
    m->color = 0xFFFFFFFF;
    return m;
}

static inline void maker_paint(Maker *m, uint32_t srgb) {   // a colour as a person picks it
    float light[3];
    light3d(srgb, 255, light);
    m->color = (uint32_t)(light[0] + 0.5f) | (uint32_t)(light[1] + 0.5f) << 8 | (uint32_t)(light[2] + 0.5f) << 16 | 0xFF000000u;
}

static inline void maker_part(Maker *m, const char *name, int32_t image, uint32_t flags, float glow_r, float glow_g, float glow_b) {      // triangles from now on belong to it
    ModelPart *p = &m->parts[m->part_count++];
    *p = (ModelPart){.first_index = m->in, .color = {1, 1, 1, 1}, .glow = {glow_r, glow_g, glow_b}, .image = image, .light = -1, .flags = flags};
    snprintf(p->name, sizeof p->name, "%s", name);
}

static inline int32_t maker_image(Maker *m, const uint8_t *rgba, uint32_t w, uint32_t h) {
    m->images[m->image_count].rgba = rgba, m->images[m->image_count].w = w, m->images[m->image_count].h = h;
    return (int32_t)m->image_count++;
}

static inline uint32_t maker_corner(Maker *m, const float at[3], const float normal[3], float u, float v, float share) {
    float n[3] = {normal[0], normal[1], normal[2]};
    unit3(n);
    if (m->vn == MAKER_VERTICES) return printf("Maker is full\n"), exit(1), 0;
    ModelVertex *c = &m->v[m->vn];
    *c = (ModelVertex){.position = {at[0], at[1], at[2]}, .normal = {(int8_t)lrintf(n[0] * 127), (int8_t)lrintf(n[1] * 127), (int8_t)lrintf(n[2] * 127), 0}, .uv = {u, v}, .color = m->color};
    if (m->joint_count) {
        const uint8_t other = (uint8_t)(share * 255 + 0.5f);
        c->joints[0] = m->joint, c->joints[1] = other ? m->next_joint : 0;
        c->weights[0] = (uint8_t)(255 - other), c->weights[1] = other;
    }
    return m->vn++;
}

static inline void maker_triangle(Maker *m, uint32_t a, uint32_t b, uint32_t c) {
    if (m->in + 3 > MAKER_INDICES) { printf("Maker is full\n"); exit(1); }
    m->i[m->in++] = a, m->i[m->in++] = b, m->i[m->in++] = c;
    m->parts[m->part_count - 1].index_count += 3;
}

static inline void maker_face(Maker *m, const float a[3], const float b[3], const float c[3], const float d[3]) {      // counterclockwise from outside
    const float *corner[4] = {a, b, c, d};
    float e[3], f[3], n[3];
    for (int k = 0; k < 3; k++) e[k] = b[k] - a[k], f[k] = d[k] - a[k];
    cross3(e, f, n);
    const float w = sqrtf(dot3(e, e)), h = sqrtf(dot3(f, f)), u = m->tile > 0 ? w / m->tile : 1, v = m->tile > 0 ? h / m->tile : 1;
    const float uv[4][2] = {{0, v}, {u, v}, {u, 0}, {0, 0}};
    uint32_t i[4];
    for (int k = 0; k < 4; k++) i[k] = maker_corner(m, corner[k], n, uv[k][0], uv[k][1], 0);
    maker_triangle(m, i[0], i[1], i[2]);
    maker_triangle(m, i[0], i[2], i[3]);
}

// A box with slanted edges: they catch the light, which a sharp edge never does. at: the middle of its lower face.
static inline void maker_box(Maker *m, float x, float y, float z, float w, float h, float d, float bevel) {
    const float hw = w / 2, hd = d / 2, b = bevel;
    float p[8][3][3];                               // corner, and which axis its point is pulled in along
    for (int i = 0; i < 8; i++) for (int k = 0; k < 3; k++) {
        const float sx = i & 1 ? 1 : -1, sz = i & 2 ? 1 : -1, top = i & 4 ? 1 : 0;
        p[i][k][0] = x + sx * (hw - (k == 0 ? 0 : b));
        p[i][k][1] = y + (top > 0 ? h - (k == 1 ? 0 : b) : (k == 1 ? 0 : b));
        p[i][k][2] = z + sz * (hd - (k == 2 ? 0 : b));
    }
    maker_face(m, p[2][2], p[3][2], p[7][2], p[6][2]);
    maker_face(m, p[1][2], p[0][2], p[4][2], p[5][2]);
    maker_face(m, p[3][0], p[1][0], p[5][0], p[7][0]);
    maker_face(m, p[0][0], p[2][0], p[6][0], p[4][0]);
    maker_face(m, p[6][1], p[7][1], p[5][1], p[4][1]);
    maker_face(m, p[0][1], p[1][1], p[3][1], p[2][1]);
    if (bevel <= 0) return;
    const float tile = m->tile;
    m->tile = 0;
    maker_face(m, p[6][2], p[7][2], p[7][1], p[6][1]);
    maker_face(m, p[5][2], p[4][2], p[4][1], p[5][1]);
    maker_face(m, p[7][0], p[5][0], p[5][1], p[7][1]);
    maker_face(m, p[4][0], p[6][0], p[6][1], p[4][1]);
    maker_face(m, p[3][2], p[3][0], p[7][0], p[7][2]);
    maker_face(m, p[2][0], p[2][2], p[6][2], p[6][0]);
    maker_face(m, p[1][0], p[1][2], p[5][2], p[5][0]);
    maker_face(m, p[0][2], p[0][0], p[4][0], p[4][2]);
    for (int i = 0; i < 8; i++) {
        const bool swap = ((i & 1) != 0) ^ ((i & 2) != 0) ^ ((i & 4) != 0);
        float e[3], f[3], n[3];
        const float *a = p[i][0], *c = swap ? p[i][1] : p[i][2], *g = swap ? p[i][2] : p[i][1];
        for (int k = 0; k < 3; k++) e[k] = c[k] - a[k], f[k] = g[k] - a[k];
        cross3(e, f, n);
        const uint32_t first = maker_corner(m, a, n, 0, 0, 0);
        maker_corner(m, c, n, 1, 0, 0);
        maker_corner(m, g, n, 0, 1, 0);
        maker_triangle(m, first, first + 1, first + 2);
    }
    m->tile = tile;
}

// An outline turned around the way from a to b. outline: how far along (0 = a, 1 = b), radius. flat: squeezed towards the front, 1 = round.
static inline void maker_turned(Maker *m, const float a[3], const float b[3], const float (*outline)[2], uint32_t n, uint32_t around, float flat) {
    float way[3] = {b[0] - a[0], b[1] - a[1], b[2] - a[2]}, side[3], front[3];
    const float length = unit3(way);
    cross3(way, fabsf(way[2]) > 0.9f ? (const float[3]){0, 1, 0} : (const float[3]){0, 0, 1}, side);
    unit3(side);
    cross3(side, way, front);                       // side, way, front: a right-handed set, as x, y, z
    const uint32_t first = m->vn;
    for (uint32_t r = 0; r < n; r++) {
        const uint32_t before = r > 0 ? r - 1 : 0, after = r + 1 < n ? r + 1 : r;
        const float dy = (outline[after][0] - outline[before][0]) * length, dr = outline[after][1] - outline[before][1];
        const float share = m->next_joint != m->joint ? clamp3f((outline[r][0] - 0.75f) * 2, 0, 1) : 0;
        for (uint32_t k = 0; k <= around; k++) {
            const float t = (float)(k % around) * 6.28318531f / (float)around, s = eng_sinf(t), c = eng_cosf(t);
            float at[3], normal[3];
            for (int i = 0; i < 3; i++) {
                at[i] = a[i] + way[i] * outline[r][0] * length + (side[i] * s + front[i] * c * flat) * outline[r][1];
                normal[i] = (side[i] * s * flat + front[i] * c) * dy - way[i] * dr * flat;
            }
            maker_corner(m, at, normal, (float)k / (float)around * (m->tile > 0 ? 4 : 1), outline[r][0] * (m->tile > 0 ? length / m->tile : 1), share);
        }
    }
    for (uint32_t r = 0; r + 1 < n; r++) for (uint32_t k = 0; k < around; k++) {
        const uint32_t p = first + r * (around + 1) + k, q = p + around + 1;
        if (outline[r][1] > 0) maker_triangle(m, p, p + 1, q + 1);
        if (outline[r + 1][1] > 0) maker_triangle(m, p, q + 1, q);
    }
}

static inline void maker_limb(Maker *m, const float a[3], const float b[3], float ra, float rb) {       // round at both ends
    const float d[3] = {b[0] - a[0], b[1] - a[1], b[2] - a[2]}, length = sqrtf(dot3(d, d));
    float outline[10][2];
    for (int i = 0; i < 5; i++) {
        const float t = ((float)i / 4 - 1) * 1.57079633f, u = (float)i / 4 * 1.57079633f;
        outline[i][0] = eng_sinf(t) * ra / length, outline[i][1] = i == 0 ? 0 : eng_cosf(t) * ra;
        outline[5 + i][0] = 1 + eng_sinf(u) * rb / length, outline[5 + i][1] = i == 4 ? 0 : eng_cosf(u) * rb;
    }
    maker_turned(m, a, b, (const float (*)[2])outline, 10, 12, 1);
}

static inline void maker_ball(Maker *m, float x, float y, float z, float r, float flat) {
    float outline[9][2];
    for (int i = 0; i < 9; i++) {
        const float t = ((float)i / 8) * 3.14159265f;
        outline[i][0] = 0.5f - eng_cosf(t) * 0.5f, outline[i][1] = i == 0 || i == 8 ? 0 : eng_sinf(t) * r;
    }
    maker_turned(m, (const float[3]){x, y - r, z}, (const float[3]){x, y + r, z}, (const float (*)[2])outline, 9, 16, flat);
}

// Darkens the corners from number `first` on, from `low` times at height y0 to `high` times at y1: what painters do to walls.
static inline void maker_shade(Maker *m, uint32_t first, float y0, float low, float y1, float high) {
    for (uint32_t i = first; i < m->vn; i++) {
        const float k = low + (high - low) * clamp3f((m->v[i].position[1] - y0) / (y1 - y0), 0, 1);
        uint32_t c = 0xFF000000u;
        for (int b = 0; b < 3; b++) c |= (uint32_t)((float)(m->v[i].color >> (8 * b) & 255) * k + 0.5f) << (8 * b);
        m->v[i].color = c;
    }
}

static inline uint8_t maker_joint(Maker *m, const char *name, int32_t parent, float x, float y, float z) {
    ModelJoint *j = &m->joints[m->joint_count];
    const float zero[3] = {0, 0, 0}, *p = parent >= 0 ? m->joint_at[parent] : zero;
    *j = (ModelJoint){.parent = parent, .inverse_bind = {1, 0, 0, -x, 0, 1, 0, -y, 0, 0, 1, -z}, .position = {x - p[0], y - p[1], z - p[2]}, .rotation = {0, 0, 0, 1}, .scale = {1, 1, 1}};
    snprintf(j->name, sizeof j->name, "%s", name);
    m->joint_at[m->joint_count][0] = x, m->joint_at[m->joint_count][1] = y, m->joint_at[m->joint_count][2] = z;
    return (uint8_t)m->joint_count++;
}

// Turns around x, then z, then y; radians.
static inline void maker_turn(ModelPose *p, float x, float y, float z) {
    const float sx = eng_sinf(x / 2), cx = eng_cosf(x / 2), sy = eng_sinf(y / 2), cy = eng_cosf(y / 2), sz = eng_sinf(z / 2), cz = eng_cosf(z / 2);
    const float a[4] = {cz * sx, sz * sx, sz * cx, cz * cx};                       // z after x
    const float q[4] = {cy * a[0] + sy * a[2], cy * a[1] + sy * a[3], cy * a[2] - sy * a[0], cy * a[3] - sy * a[1]};   // y after that
    for (int i = 0; i < 4; i++) p->rotation[i] = (int16_t)lrintf(q[i] * 32767);
}

static inline uint32_t maker_image_bytes(const Maker *m, uint32_t i) { return m->images[i].packed ? (uint32_t)packed_bytes(m->images[i].w, m->images[i].h) : m->images[i].w * m->images[i].h * 4; }
static inline size_t maker_blob(const Maker *m, uint8_t **out) {
    uint64_t need = sizeof(ModelBlob) + m->vn * sizeof(ModelVertex) + m->in * 4u + m->part_count * sizeof(ModelPart) + m->image_count * sizeof(ModelImage) +
                    m->joint_count * sizeof(ModelJoint) + m->clip_count * sizeof(ModelClip);
    for (uint32_t i = 0; i < m->clip_count; i++) need += m->clips[i].frames * m->joint_count * sizeof(ModelPose);
    for (uint32_t i = 0; i < m->image_count; i++) need += maker_image_bytes(m, i);
    uint8_t *b = calloc(1, need);
    uint32_t at = sizeof(ModelBlob);
    ModelBlob *head = (ModelBlob *)b;
    *head = (ModelBlob){.version = MODEL_VERSION, .vertex_count = m->vn, .index_count = m->in, .part_count = m->part_count, .image_count = m->image_count,
                        .joint_count = m->joint_count, .clip_count = m->clip_count, .low = {1e6f, 1e6f, 1e6f}, .high = {-1e6f, -1e6f, -1e6f}};
    for (uint32_t i = 0; i < m->vn; i++) for (int k = 0; k < 3; k++) {
        head->low[k] = min3f(head->low[k], m->v[i].position[k]);
        head->high[k] = max3f(head->high[k], m->v[i].position[k]);
    }
#define PUT(field, data, bytes) do { size_t n = (bytes); head->field = at; if (n) memcpy(b + at, data, n); at += (uint32_t)n; } while (0)
    PUT(vertices, m->v, m->vn * sizeof(ModelVertex));
    PUT(indices, m->i, m->in * 4u);
    PUT(parts, m->parts, m->part_count * sizeof(ModelPart));
    PUT(joints, m->joints, m->joint_count * sizeof(ModelJoint));
    head->images = at, at += m->image_count * (uint32_t)sizeof(ModelImage);
    head->clips = at, at += m->clip_count * (uint32_t)sizeof(ModelClip);
#undef PUT
    for (uint32_t i = 0; i < m->clip_count; i++) {
        ModelClip *c = (ModelClip *)(b + head->clips) + i;
        c->frames = m->clips[i].frames, c->poses = at;
        memcpy(c->name, m->clips[i].name, sizeof c->name);
        for (uint32_t f = 0; f < c->frames; f++, at += m->joint_count * (uint32_t)sizeof(ModelPose)) memcpy(b + at, m->clips[i].poses[f], m->joint_count * sizeof(ModelPose));
    }
    for (uint32_t i = 0; i < m->image_count; i++) {
        const uint32_t bytes = maker_image_bytes(m, i);
        ((ModelImage *)(b + head->images))[i] = (ModelImage){.width = m->images[i].w, .height = m->images[i].h, .pixels = at, .packed = m->images[i].packed, .key = {m->images[i].key, 0}};
        memcpy(b + at, m->images[i].rgba, bytes);
        at += bytes;
    }
    *out = b;
    return need;
}

// ---- a figure ----
// Fifteen joints, about 1.8 m tall, with the clips "idle", "walk" and "swing". The sword goes into the joint "hand.R".
typedef struct { uint32_t skin, cloth, trim, leather, hair; bool cape, horns; float bulk; } Outfit;
enum { HIPS, SPINE, HEAD, ARM_L, FOREARM_L, HAND_L, ARM_R, FOREARM_R, HAND_R, LEG_L, SHIN_L, FOOT_L, LEG_R, SHIN_R, FOOT_R, FIGURE_JOINTS };

static inline void figure_clip(Maker *m, const char *name, uint32_t frames) {
    const uint32_t c = m->clip_count++;
    snprintf(m->clips[c].name, MODEL_NAME, "%s", name);
    m->clips[c].frames = frames;
    for (uint32_t f = 0; f < frames; f++) {
        ModelPose *p = m->clips[c].poses[f];
        const float t = (float)f / (float)(frames - 1), a = t * 6.28318531f, s = eng_sinf(a), k = eng_cosf(a);
        for (uint32_t j = 0; j < m->joint_count; j++) {
            p[j] = (ModelPose){.rotation = {0, 0, 0, 32767}, .scale = 1};
            memcpy(p[j].position, m->joints[j].position, sizeof p[j].position);
        }
        if (c == 0) {                               // breathing, knees a little bent
            p[HIPS].position[1] += -0.02f + 0.008f * s;
            maker_turn(&p[SPINE], 0.06f + 0.02f * s, 0.15f, 0);
            maker_turn(&p[HEAD], -0.03f, -0.15f, 0);
            maker_turn(&p[ARM_L], 0.15f, 0, 0.18f + 0.02f * s), maker_turn(&p[ARM_R], -0.35f, 0, -0.2f - 0.02f * s);
            maker_turn(&p[FOREARM_L], -0.45f, 0, 0), maker_turn(&p[FOREARM_R], -0.75f, 0, 0);
            maker_turn(&p[LEG_L], -0.18f, 0.15f, 0.07f), maker_turn(&p[SHIN_L], 0.25f, 0, 0), maker_turn(&p[LEG_R], 0.12f, -0.1f, -0.07f), maker_turn(&p[SHIN_R], 0.2f, 0, 0);
        } else if (c == 1) {                        // a run more than a walk
            p[HIPS].position[1] += -0.03f + 0.035f * eng_cosf(2 * a);
            maker_turn(&p[HIPS], 0, 0.12f * s, 0);
            maker_turn(&p[SPINE], 0.22f, -0.24f * s, 0), maker_turn(&p[HEAD], -0.18f, 0.12f * s, 0);
            maker_turn(&p[ARM_L], 0.8f * s, 0, 0.15f), maker_turn(&p[ARM_R], -0.8f * s, 0, -0.15f);
            maker_turn(&p[FOREARM_L], -0.9f, 0, 0), maker_turn(&p[FOREARM_R], -0.9f, 0, 0);
            maker_turn(&p[LEG_L], -0.75f * s, 0, 0), maker_turn(&p[LEG_R], 0.75f * s, 0, 0);
            maker_turn(&p[SHIN_L], 0.55f - 0.5f * k, 0, 0), maker_turn(&p[SHIN_R], 0.55f + 0.5f * k, 0, 0);
        } else {                                    // a cut from the right to the left
            const float cut = clamp3f((t - 0.25f) * 3, 0, 1), way = cut * cut * (3 - 2 * cut), swing = 1.3f - 2.6f * way;
            p[HIPS].position[1] -= 0.08f;
            maker_turn(&p[HIPS], 0, -swing * 0.3f, 0), maker_turn(&p[SPINE], 0.2f, -swing * 0.55f, 0), maker_turn(&p[HEAD], -0.1f, swing * 0.7f, 0);
            maker_turn(&p[ARM_R], -1.35f, -swing, 0), maker_turn(&p[FOREARM_R], -0.35f, 0, 0), maker_turn(&p[ARM_L], 0.5f, 0, 0.5f), maker_turn(&p[FOREARM_L], -0.8f, 0, 0);
            maker_turn(&p[LEG_L], -0.6f, 0.2f, 0), maker_turn(&p[SHIN_L], 0.6f, 0, 0), maker_turn(&p[LEG_R], 0.45f, 0, -0.1f), maker_turn(&p[SHIN_R], 0.35f, 0, 0);
        }
    }
}

static inline void figure_make(Maker *m, const Outfit *o) {
    const float b = o->bulk;
    maker_joint(m, "hips", -1, 0, 0.92f, 0), maker_joint(m, "spine", HIPS, 0, 1.06f, 0), maker_joint(m, "head", SPINE, 0, 1.47f, 0);
    maker_joint(m, "arm.L", SPINE, 0.22f * b, 1.38f, 0), maker_joint(m, "forearm.L", ARM_L, 0.33f * b, 1.13f, 0), maker_joint(m, "hand.L", FOREARM_L, 0.39f * b, 0.89f, 0.03f);
    maker_joint(m, "arm.R", SPINE, -0.22f * b, 1.38f, 0), maker_joint(m, "forearm.R", ARM_R, -0.33f * b, 1.13f, 0), maker_joint(m, "hand.R", FOREARM_R, -0.39f * b, 0.89f, 0.03f);
    maker_joint(m, "leg.L", HIPS, 0.11f, 0.88f, 0), maker_joint(m, "shin.L", LEG_L, 0.12f, 0.48f, 0.01f), maker_joint(m, "foot.L", SHIN_L, 0.13f, 0.09f, -0.01f);
    maker_joint(m, "leg.R", HIPS, -0.11f, 0.88f, 0), maker_joint(m, "shin.R", LEG_R, -0.12f, 0.48f, 0.01f), maker_joint(m, "foot.R", SHIN_R, -0.13f, 0.09f, -0.01f);
#define ON(first, second) (m->joint = (uint8_t)(first), m->next_joint = (uint8_t)(second))
    maker_part(m, "body", -1, 0, 0, 0, 0);
    for (int side = 0; side < 2; side++) {
        const int leg = side ? LEG_R : LEG_L, arm = side ? ARM_R : ARM_L;
        const float s = side ? -1 : 1;
        maker_paint(m, o->leather);
        ON(leg, leg + 1), maker_limb(m, m->joint_at[leg], m->joint_at[leg + 1], 0.10f * b, 0.075f);
        ON(leg + 1, leg + 2), maker_turned(m, m->joint_at[leg + 1], m->joint_at[leg + 2], (const float[][2]){{-0.12f, 0.05f}, {-0.08f, 0.092f}, {0.05f, 0.10f}, {0.12f, 0.085f}, {0.5f, 0.088f}, {0.95f, 0.06f}, {1.1f, 0.055f}}, 7, 14, 1);
        ON(leg + 2, leg + 2), maker_limb(m, (const float[3]){s * 0.13f, 0.055f, -0.05f}, (const float[3]){s * 0.145f, 0.045f, 0.14f}, 0.062f, 0.05f);
        maker_paint(m, o->skin);
        ON(arm, arm + 1), maker_limb(m, m->joint_at[arm], m->joint_at[arm + 1], 0.072f * b, 0.055f * b);
        maker_paint(m, o->leather);
        ON(arm + 1, arm + 2), maker_turned(m, m->joint_at[arm + 1], m->joint_at[arm + 2], (const float[][2]){{-0.1f, 0.03f}, {0, 0.055f}, {0.15f, 0.06f}, {0.3f, 0.068f}, {0.85f, 0.05f}, {1, 0.045f}}, 6, 14, 1);
        maker_paint(m, o->skin);
        ON(arm + 2, arm + 2), maker_ball(m, s * 0.395f * b, 0.85f, 0.035f, 0.06f, 1);
        maker_paint(m, o->trim);                    // the shoulder piece
        ON(arm, arm), maker_turned(m, (const float[3]){s * 0.15f * b, 1.36f, 0}, (const float[3]){s * 0.33f * b, 1.43f, 0}, (const float[][2]){{0, 0.115f}, {0.25f, 0.125f}, {0.6f, 0.105f}, {0.9f, 0.055f}, {1, 0}}, 5, 16, 1);
    }
    maker_paint(m, o->cloth);
    ON(HIPS, HIPS), maker_turned(m, (const float[3]){0, 0.6f, 0}, (const float[3]){0, 1.05f, 0}, (const float[][2]){{0.02f, 0}, {0, 0.27f}, {0.04f, 0.275f}, {0.4f, 0.22f}, {1, 0.155f}}, 5, 20, 0.85f);
    ON(SPINE, SPINE), maker_turned(m, (const float[3]){0, 1.0f, 0}, (const float[3]){0, 1.5f, 0}, (const float[][2]){{0, 0.15f}, {0.3f, 0.175f * b}, {0.65f, 0.22f * b}, {0.82f, 0.19f * b}, {0.93f, 0.09f}, {1, 0.07f}}, 6, 20, 0.72f);
    maker_paint(m, o->trim);
    ON(HIPS, HIPS), maker_turned(m, (const float[3]){0, 0.98f, 0}, (const float[3]){0, 1.07f, 0}, (const float[][2]){{0, 0.16f}, {0.1f, 0.185f}, {0.9f, 0.18f}, {1, 0.155f}}, 4, 20, 0.85f);
    ON(HIPS, HIPS), maker_turned(m, (const float[3]){0, 0.6f, 0}, (const float[3]){0, 0.65f, 0}, (const float[][2]){{0, 0.272f}, {0.2f, 0.284f}, {0.9f, 0.277f}, {1, 0.262f}}, 4, 20, 0.85f);
    maker_paint(m, o->skin);
    ON(HEAD, HEAD), maker_limb(m, (const float[3]){0, 1.45f, 0}, (const float[3]){0, 1.56f, 0.01f}, 0.065f, 0.06f);
    maker_turned(m, (const float[3]){0, 1.49f, 0.035f}, (const float[3]){0, 1.80f, 0}, (const float[][2]){{0, 0}, {0.04f, 0.055f}, {0.2f, 0.098f}, {0.5f, 0.128f}, {0.75f, 0.118f}, {0.93f, 0.065f}, {1, 0}}, 7, 18, 1);
    maker_paint(m, o->hair);
    maker_turned(m, (const float[3]){0, 1.56f, -0.06f}, (const float[3]){0, 1.86f, -0.03f}, (const float[][2]){{0, 0}, {0.08f, 0.09f}, {0.35f, 0.135f}, {0.65f, 0.14f}, {0.88f, 0.09f}, {1, 0}}, 6, 16, 1);
    if (o->horns) for (int side = 0; side < 2; side++) {
        const float s = side ? -1 : 1;
        maker_paint(m, o->trim);
        maker_turned(m, (const float[3]){s * 0.08f, 1.76f, 0.03f}, (const float[3]){s * 0.2f, 1.93f, 0.05f}, (const float[][2]){{0, 0.045f}, {0.6f, 0.03f}, {1, 0.018f}}, 3, 10, 1);
        maker_turned(m, (const float[3]){s * 0.2f, 1.92f, 0.05f}, (const float[3]){s * 0.17f, 2.1f, 0.12f}, (const float[][2]){{0, 0.019f}, {1, 0}}, 2, 10, 1);
    } else {                                        // a tuft of hair to the front
        maker_turned(m, (const float[3]){0, 1.78f, -0.02f}, (const float[3]){0.03f, 1.76f, 0.17f}, (const float[][2]){{0, 0.07f}, {0.5f, 0.06f}, {1, 0}}, 3, 10, 1);
    }
    maker_part(m, "eyes", -1, MODEL_UNLIT, o->horns ? 6.0f : 0, o->horns ? 1.6f : 0, 0);
    maker_paint(m, o->horns ? 0xFF2060FF : 0xFF201818);
    for (int side = 0; side < 2; side++) maker_ball(m, side ? -0.05f : 0.05f, 1.655f, 0.128f, 0.018f, 0.7f);
    if (o->cape) {                                  // one sheet, seen from both sides
        maker_part(m, "cape", -1, MODEL_TWO_SIDED, 0, 0, 0);
        maker_paint(m, 0xFF2430B8);
        uint32_t grid[9][9];
        for (int y = 0; y < 9; y++) for (int x = 0; x < 9; x++) {
            const float u = (float)x / 4 - 1, v = (float)y / 8, spread = 0.17f + 0.2f * v, fold = 0.03f * v * eng_sinf(u * 9);
            const float at[3] = {u * spread, 1.44f - 0.98f * v, -0.13f - 0.2f * v + 0.09f * u * u * (1 - v * 0.6f) + fold}, n[3] = {u * 0.5f - 0.27f * v * eng_cosf(u * 9), 0.2f, -1};
            ON(SPINE, HIPS), grid[y][x] = maker_corner(m, at, n, u, v, clamp3f(v * 1.4f - 0.2f, 0, 1));
        }
        for (int y = 0; y < 8; y++) for (int x = 0; x < 8; x++) {
            maker_triangle(m, grid[y][x], grid[y][x + 1], grid[y + 1][x + 1]);
            maker_triangle(m, grid[y][x], grid[y + 1][x + 1], grid[y + 1][x]);
        }
    }
#undef ON
    figure_clip(m, "idle", 61), figure_clip(m, "walk", 22), figure_clip(m, "swing", 16);
}

static inline Handle maker_load(Maker *m) {         // and frees it
    uint8_t *blob;
    const size_t bytes = maker_blob(m, &blob);
    const Handle h = draw3d_model(blob, bytes);
    if (!h) printf("a made model was refused: %s\n", draw3d_error());
    free(blob);
    free(m);
    return h;
}

static const Outfit HERO_OUTFIT = {.skin = 0xFF86ACE0, .cloth = 0xFF4A3A8C, .trim = 0xFF4FB4E8, .leather = 0xFF2C3A58, .hair = 0xFF1C2036, .cape = true, .bulk = 1};
static const Outfit IMP_OUTFIT = {.skin = 0xFF8C6A9C, .cloth = 0xFF4C5A3C, .trim = 0xFFA8C8D8, .leather = 0xFF40343C, .hair = 0xFF503448, .horns = true, .bulk = 1.15f};

static inline Handle figure_load(const Outfit *o) {
    Maker *m = maker_new();
    figure_make(m, o);
    return maker_load(m);
}
// Light to the bytes of the screen, before the noise: Khronos PBR Neutral, then sRGB.
static inline void screen_reference(const float light[3], float exposure, float out[3]) {
    float c[3] = {light[0] * exposure, light[1] * exposure, light[2] * exposure};
    const float low = min3f(c[0], min3f(c[1], c[2])), away = low < 0.08f ? low - 6.25f * low * low : 0.04f;
    for (int i = 0; i < 3; i++) c[i] -= away;
    const float peak = max3f(c[0], max3f(c[1], c[2])), start = 0.76f;
    if (peak >= start) {
        const float d = 1 - start, pressed = 1 - d * d / (peak + d - start), g = 1 - 1 / (0.15f * (peak - pressed) + 1);
        for (int i = 0; i < 3; i++) c[i] = c[i] * pressed / peak * (1 - g) + pressed * g;
    }
    for (int i = 0; i < 3; i++) out[i] = 255 * (c[i] <= 0.0031308f ? 12.92f * c[i] : 1.055f * powf(c[i], 1 / 2.4f) - 0.055f);
}
#endif
