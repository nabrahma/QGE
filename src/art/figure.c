// A model from Blender as a small picture. Each pixel asks 16 places in it and takes what most of them say, so no colour is ever a mixture,
// and the light on a triangle changes only when it has clearly turned, or a figure that breathes would flicker.
#include "art/art.h"
#include "assets/model_blob.h"
#include <math.h>
#include <string.h>

enum { FINE = 4, ENOUGH = 6, KEEP_ENOUGH = 2 };            // places along each side of a pixel; how many of the 16 have to be filled
typedef struct { float m[12]; } Move;                      // three rows of four
typedef struct { float x, y, z; } Corner;
typedef struct { float depth; uint32_t triangle; } Place;  // triangle: from 1, 0 = nothing. depth: larger is nearer

static const void *part_of(const ModelBlob *m, uint32_t offset) { return (const char *)m + offset; }

static Move mul(const Move *a, const Move *b) {            // first b
    Move r;
    for (int i = 0; i < 3; i++)
        for (int k = 0; k < 4; k++) r.m[i * 4 + k] = a->m[i * 4] * b->m[k] + a->m[i * 4 + 1] * b->m[4 + k] + a->m[i * 4 + 2] * b->m[8 + k] + (k == 3 ? a->m[i * 4 + 3] : 0);
    return r;
}
static Move move_of(const float p[3], const float turn[4], const float s[3]) {
    const float n = sqrtf(turn[0] * turn[0] + turn[1] * turn[1] + turn[2] * turn[2] + turn[3] * turn[3]), by = n > 1e-6f ? 1 / n : 0;
    const float x = turn[0] * by, y = turn[1] * by, z = turn[2] * by, w = n > 1e-6f ? turn[3] * by : 1;
    return (Move){{(1 - 2 * (y * y + z * z)) * s[0], 2 * (x * y - w * z) * s[1], 2 * (x * z + w * y) * s[2], p[0],
                   2 * (x * y + w * z) * s[0], (1 - 2 * (x * x + z * z)) * s[1], 2 * (y * z - w * x) * s[2], p[1],
                   2 * (x * z - w * y) * s[0], 2 * (y * z + w * x) * s[1], (1 - 2 * (x * x + y * y)) * s[2], p[2]}};
}

int32_t art_figure_clip(const void *model, const char *name) {
    const ModelBlob *m = model;
    const ModelClip *clips = part_of(m, m->clips);
    for (uint32_t i = 0; i < m->clip_count; i++) if (strcmp(clips[i].name, name) == 0) return (int32_t)i;
    return -1;
}

// Where the joints carry the corners, at this moment of the clip.
static void skin_of(const ModelBlob *m, int32_t clip, float seconds, Move skin[MODEL_MAX_JOINTS]) {
    const ModelJoint *joints = part_of(m, m->joints);
    const ModelClip *c = clip >= 0 && (uint32_t)clip < m->clip_count ? (const ModelClip *)part_of(m, m->clips) + clip : NULL;
    Move world[MODEL_MAX_JOINTS];
    float at = c ? seconds * MODEL_CLIP_HZ : 0;
    const float last = c ? (float)(c->frames - 1) : 0;
    at = !(at > 0) ? 0 : at > last ? last : at;
    const uint32_t frame = (uint32_t)at, next = c && frame + 1 < c->frames ? frame + 1 : frame;
    const float part = at - (float)frame;
    for (uint32_t i = 0; i < m->joint_count; i++) {
        Move here;
        if (c) {
            const ModelPose *a = (const ModelPose *)part_of(m, c->poses) + (size_t)frame * m->joint_count + i, *b = (const ModelPose *)part_of(m, c->poses) + (size_t)next * m->joint_count + i;
            float p[3], q[4], s[3], same = 0;
            for (int k = 0; k < 4; k++) same += (float)a->rotation[k] * (float)b->rotation[k];
            for (int k = 0; k < 3; k++) p[k] = a->position[k] + (b->position[k] - a->position[k]) * part, s[k] = a->scale + (b->scale - a->scale) * part;
            for (int k = 0; k < 4; k++) q[k] = (float)a->rotation[k] * (1 - part) + (float)b->rotation[k] * (same < 0 ? -part : part);
            here = move_of(p, q, s);
        } else here = move_of(joints[i].position, joints[i].rotation, joints[i].scale);
        world[i] = joints[i].parent >= 0 ? mul(&world[joints[i].parent], &here) : here;
        Move back;
        memcpy(back.m, joints[i].inverse_bind, sizeof back.m);
        skin[i] = mul(&world[i], &back);
    }
}

size_t art_figure_bytes(const void *model, uint32_t w, uint32_t h) {
    const ModelBlob *m = model;
    return (size_t)w * h * FINE * FINE * sizeof(Place) + (size_t)m->vertex_count * sizeof(Corner) + (size_t)(m->index_count / 3) * (sizeof(float[3]) + 1) + 64;
}

typedef struct { const ModelBlob *m; Place *places; Corner *corners; float (*normals)[3]; uint8_t *ramps; uint32_t w, h; } Seen;    // w, h: in fine places; ramps: of each triangle, 255 = not known yet

static bool look(const ArtFigure *f, float x0, float y0, uint32_t w, uint32_t h, void *memory, size_t bytes, Seen *s) {
    const ModelBlob *m = f->model;
    if (bytes < art_figure_bytes(m, w, h) || !(f->scale > 0)) return false;
    *s = (Seen){.m = m, .places = memory, .w = w * FINE, .h = h * FINE};
    s->corners = (Corner *)(void *)(s->places + (size_t)s->w * s->h);
    s->normals = (float (*)[3])(void *)(s->corners + m->vertex_count);
    s->ramps = (uint8_t *)(s->normals + m->index_count / 3);
    memset(s->ramps, 255, m->index_count / 3);
    for (size_t i = 0; i < (size_t)s->w * s->h; i++) s->places[i] = (Place){-1e30f, 0};
    Move skin[MODEL_MAX_JOINTS];
    if (m->joint_count) skin_of(m, f->clip, f->seconds, skin);
    const float turn = f->turn * 0.017453292f, down = f->pitch * 0.017453292f, st = eng_sinf(turn), ct = eng_cosf(turn), sd = eng_sinf(down), cd = eng_cosf(down), fine = f->scale * FINE;
    const ModelVertex *v = part_of(m, m->vertices);
    const uint32_t *index = part_of(m, m->indices);
    for (uint32_t i = 0; i < m->vertex_count; i++) {
        float p[3] = {v[i].position[0], v[i].position[1], v[i].position[2]};
        if (m->joint_count) {
            float q[3] = {0, 0, 0};
            for (int k = 0; k < 4; k++) {
                if (!v[i].weights[k]) continue;
                const float *t = skin[v[i].joints[k]].m, part = (float)v[i].weights[k] / 255;
                for (int r = 0; r < 3; r++) q[r] += (t[r * 4] * p[0] + t[r * 4 + 1] * p[1] + t[r * 4 + 2] * p[2] + t[r * 4 + 3]) * part;
            }
            if (v[i].weights[0] | v[i].weights[1] | v[i].weights[2] | v[i].weights[3]) memcpy(p, q, sizeof p);
        }
        const float x = p[0] * ct + p[2] * st, z = p[2] * ct - p[0] * st;                // it looks along +z, and turned by 90 to the right
        s->corners[i] = (Corner){x * fine + x0 * FINE, y0 * FINE - (p[1] * cd - z * sd) * fine, p[1] * sd + z * cd};
    }
    for (uint32_t t = 0; t < m->index_count / 3; t++) {
        const Corner a = s->corners[index[t * 3]], b = s->corners[index[t * 3 + 1]], c = s->corners[index[t * 3 + 2]];
        float *n = s->normals[t];
        const float ux = (b.x - a.x) / fine, uy = (b.y - a.y) / fine, uz = b.z - a.z, vx = (c.x - a.x) / fine, vy = (c.y - a.y) / fine, vz = c.z - a.z;
        n[0] = uy * vz - uz * vy, n[1] = uz * vx - ux * vz, n[2] = ux * vy - uy * vx;
        const float size = sqrtf(n[0] * n[0] + n[1] * n[1] + n[2] * n[2]), side = n[2] < 0 ? -1 : 1;      // whichever side is seen is lit
        for (int k = 0; k < 3; k++) n[k] = size > 1e-12f ? n[k] / size * side : k == 2;
        const float area = (b.x - a.x) * (c.y - a.y) - (b.y - a.y) * (c.x - a.x);
        if (!(fabsf(area) > 1e-6f)) continue;
        const float left = fmaxf(fminf(fminf(a.x, b.x), c.x), 0), right = fminf(fmaxf(fmaxf(a.x, b.x), c.x), (float)s->w - 1), top = fmaxf(fminf(fminf(a.y, b.y), c.y), 0), low = fminf(fmaxf(fmaxf(a.y, b.y), c.y), (float)s->h - 1);
        if (!(left <= right && top <= low)) continue;
        for (uint32_t y = (uint32_t)top; y <= (uint32_t)low; y++)
            for (uint32_t x = (uint32_t)left; x <= (uint32_t)right; x++) {
                const float px = (float)x + 0.5f, py = (float)y + 0.5f;
                const float wb = ((px - a.x) * (c.y - a.y) - (py - a.y) * (c.x - a.x)) / area, wc = ((b.x - a.x) * (py - a.y) - (b.y - a.y) * (px - a.x)) / area, wa = 1 - wb - wc;
                if (wa < 0 || wb < 0 || wc < 0) continue;
                const float depth = a.z * wa + b.z * wb + c.z * wc;
                Place *to = &s->places[(size_t)y * s->w + x];
                if (depth > to->depth) *to = (Place){depth, t + 1};
            }
    }
    return true;
}

static uint32_t part_at(const ModelBlob *m, uint32_t triangle) {
    const ModelPart *parts = part_of(m, m->parts);
    for (uint32_t i = 0; i < m->part_count; i++) if (triangle * 3 >= parts[i].first_index && triangle * 3 < parts[i].first_index + parts[i].index_count) return i;
    return 0;
}

// The colour of a triangle before light falls on it: of its material, its corners and the middle of its picture.
static uint32_t byte_of(float light) {                     // the way back from light_of of canvas.c, close enough for looking
    light = light < 0 ? 0 : light > 1 ? 1 : light;
    const float r = sqrtf(light), c = 0.585122381f * r + 0.783140355f * sqrtf(r) - 0.368262736f * sqrtf(sqrtf(r));
    return (uint32_t)((c < 0 ? 0 : c > 1 ? 1 : c) * 255 + 0.5f);
}
static uint32_t own_color(const ModelBlob *m, uint32_t part, uint32_t triangle) {
    const ModelPart *p = (const ModelPart *)part_of(m, m->parts) + part;
    const ModelVertex *v = part_of(m, m->vertices);
    const uint32_t *index = (const uint32_t *)part_of(m, m->indices) + triangle * 3;
    float c[3] = {p->color[0] + p->glow[0], p->color[1] + p->glow[1], p->color[2] + p->glow[2]}, uv[2] = {0, 0};
    uint32_t bytes[3];
    for (int k = 0; k < 3; k++) {
        float tint = 0;
        for (int i = 0; i < 3; i++) tint += (float)(v[index[i]].color >> (8 * k) & 0xFF) / 765;
        bytes[k] = byte_of(c[k] * tint);
    }
    for (int i = 0; i < 3; i++) uv[0] += v[index[i]].uv[0] / 3, uv[1] += v[index[i]].uv[1] / 3;
    if (p->image >= 0) {
        const ModelImage *image = (const ModelImage *)part_of(m, m->images) + p->image;
        if (!image->packed && uv[0] > -1e4f && uv[0] < 1e4f && uv[1] > -1e4f && uv[1] < 1e4f) {
            const uint32_t x = (uint32_t)((uv[0] - floorf(uv[0])) * (float)image->width) % image->width, y = (uint32_t)((uv[1] - floorf(uv[1])) * (float)image->height) % image->height;
            const uint8_t *texel = (const uint8_t *)part_of(m, image->pixels) + ((size_t)y * image->width + x) * 4;
            for (int k = 0; k < 3; k++) bytes[k] = bytes[k] * texel[k] / 255;
        }
    }
    return bytes[0] | bytes[1] << 8 | bytes[2] << 16 | 0xFF000000u;
}

bool art_figure(ArtCanvas *c, const ArtFigure *f, void *memory, size_t bytes) {
    const ModelBlob *m = f->model;
    const ArtPalette *palette = c->palette;
    Seen s;
    if (!look(f, c->to[2], c->to[5], c->w, c->h, memory, bytes, &s)) return false;
    static float depth[ART_SIDE * ART_SIDE];
    uint8_t keep[ART_COLORS] = {0};
    for (uint32_t y = 0; y < c->h; y++)
        for (uint32_t x = 0; x < c->w; x++) {
            uint8_t colors[FINE * FINE], best = 0;
            float depths[FINE * FINE];
            uint32_t n = 0, kept = 0, kept_as = 0, most = 0, last = 0, last_part = 0;
            for (uint32_t i = 0; i < FINE * FINE; i++) {
                const Place *p = &s.places[(size_t)(y * FINE + i / FINE) * s.w + x * FINE + i % FINE];
                if (!p->triangle) continue;
                const uint32_t t = p->triangle - 1, part = t == last && n ? last_part : part_at(m, t);
                last = t, last_part = part;
                if (s.ramps[t] == 255) s.ramps[t] = (uint8_t)(f->ramp[part] >= 0 ? (uint32_t)f->ramp[part] : art_nearest_ramp(palette, own_color(m, part, t)));
                const uint32_t ramp = s.ramps[t];
                const ArtRamp *r = &palette->ramps[ramp];
                const float *normal = s.normals[t], lit = (0.5f + 0.5f * (normal[0] * c->light[0] + normal[1] * c->light[1] + normal[2] * c->light[2])) * (float)r->count;
                int32_t step = (int32_t)lit;
                if (f->bands) {                            // it was here in the last picture: stay, unless the light is well past the border
                    const uint8_t was = f->bands[t];
                    if (was < r->count && lit > (float)was - 0.25f && lit < (float)was + 1.25f) step = was;
                }
                if (((const ModelPart *)part_of(m, m->parts))[part].flags & MODEL_UNLIT) step = r->count - 1;
                step = step < 0 ? 0 : step >= r->count ? r->count - 1 : step;
                if (f->bands) f->bands[t] = (uint8_t)step;
                colors[n] = (uint8_t)(r->first + step), depths[n++] = p->depth;
                if (f->keep >> part & 1) kept++, kept_as = colors[n - 1], keep[kept_as] = 1;
            }
            float *far = &depth[(size_t)y * c->w + x];
            *far = -1e30f;
            if (kept < KEEP_ENOUGH && n < ENOUGH) continue;
            for (uint32_t i = 0; i < n; i++) {
                uint32_t votes = 0;
                for (uint32_t k = 0; k < n; k++) votes += colors[k] == colors[i];
                if (votes > most) most = votes, best = colors[i];
                *far = fmaxf(*far, depths[i]);
            }
            art_put(c, (int32_t)x, (int32_t)y, kept >= KEEP_ENOUGH ? (uint8_t)kept_as : best);
        }
    art_clean(c, keep);
    if (!f->lines) return true;
    const float jump = 3 / f->scale;                       // an arm in front of the body: three pixels nearer
    for (uint32_t y = 0; y < c->h; y++)
        for (uint32_t x = 0; x < c->w; x++) {
            const size_t i = (size_t)y * c->w + x;
            if (depth[i] < -1e29f || keep[c->px[i]]) continue;
            const float near_by = fmaxf(fmaxf(x ? depth[i - 1] : -1e30f, x + 1 < c->w ? depth[i + 1] : -1e30f), fmaxf(y ? depth[i - c->w] : -1e30f, y + 1 < c->h ? depth[i + c->w] : -1e30f));
            if (near_by > depth[i] + jump && c->px[i] > palette->ramps[palette->ramp[c->px[i]]].first) c->px[i]--;
        }
    return true;
}

bool art_figure_view(const ArtFigure *f, uint32_t *rgba, uint32_t pitch, uint32_t w, uint32_t h, float x0, float y0, bool black, void *memory, size_t bytes) {
    const ModelBlob *m = f->model;
    Seen s;
    if (!look(f, x0, y0, w, h, memory, bytes, &s)) return false;
    const float light[3] = {-0.45f, -0.65f, 0.61f};
    for (uint32_t y = 0; y < h; y++)
        for (uint32_t x = 0; x < w; x++) {
            uint32_t *to = &rgba[(size_t)y * pitch + x], sum[3] = {0, 0, 0}, last = 0, color = 0;
            for (uint32_t i = 0; i < FINE * FINE; i++) {
                const Place *p = &s.places[(size_t)(y * FINE + i / FINE) * s.w + x * FINE + i % FINE];
                if (p->triangle && p->triangle != last) last = p->triangle, color = own_color(m, part_at(m, p->triangle - 1), p->triangle - 1);
                const float *n = p->triangle ? s.normals[p->triangle - 1] : light;
                const float lit = black ? 0 : 0.45f + 0.55f * fmaxf(0.5f + 0.5f * (n[0] * light[0] + n[1] * light[1] + n[2] * light[2]), 0);
                const uint32_t here = p->triangle ? color : *to;
                for (int k = 0; k < 3; k++) sum[k] += p->triangle ? (uint32_t)((float)(here >> (8 * k) & 0xFF) * lit) : here >> (8 * k) & 0xFF;
            }
            *to = sum[0] / 16 | sum[1] / 16 << 8 | sum[2] / 16 << 16 | 0xFF000000u;
        }
    return true;
}
