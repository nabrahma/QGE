// The slow CPU reference for shaders/desk.hlsl. Functions with the same name do the same maths in the same order; change both
// together. Only + - * / and square roots, so every compiler gives the same image.
#include "draw2d/draw2d.h"
#include "draw2d/turn.h"
#include <assert.h>
#include <math.h>

typedef struct { float x, y; } Vec2;
typedef struct { float r, g, b, a; } Color;        // premultiplied

static float saturate(float v) { return v < 0 ? 0 : v > 1 ? 1 : v; }
static float mix(float a, float b, float t) { return a + (b - a) * t; }

// ---- shapes ----
// How much of a pixel at p a rounded box around the origin covers. Everything in pixels, h is half the size.
// A distance field is right for round corners and 0.24 wrong at sharp ones, where the product of both axes is exact. Between
// them the weight and the slightly larger radius are fitted: at most 0.06 from 32x32 supersampling at any radius above 0.
static float box_coverage(Vec2 p, Vec2 h, float radius) {
    float ax = fabsf(p.x) - h.x, ay = fabsf(p.y) - h.y;
    float sharp = saturate(fminf(0.5f - ax, 2 * h.x)) * saturate(fminf(0.5f - ay, 2 * h.y));
    float limit = fminf(h.x, h.y), r2 = fminf(radius, limit);
    r2 *= r2;
    float r = fminf(sqrtf(r2 + 0.35f), limit);
    float qx = ax + r, qy = ay + r, ox = fmaxf(qx, 0), oy = fmaxf(qy, 0);
    float distance = sqrtf(ox * ox + oy * oy) + fminf(fmaxf(qx, qy), 0) - r;
    return mix(sharp, saturate(0.5f - distance), fminf(1.02f * r2 / (r2 + 0.15f), 1));
}

// A line of `width` pixels, `inset` pixels inside a box's edge. Thinner than a pixel, it stays one wide and gets fainter.
static float ring_coverage(Vec2 p, Vec2 h, float radius, float inset, float width) {
    float wide = fmaxf(width, 1), in = inset + wide;
    float outer = box_coverage(p, (Vec2){h.x - inset, h.y - inset}, fmaxf(radius - inset, 0));
    float inner = fminf(h.x, h.y) > in ? box_coverage(p, (Vec2){h.x - in, h.y - in}, fmaxf(radius - in, 0)) : 0;
    return fmaxf(outer - inner, 0) * fminf(width, 1);
}

static float erf_approx(float x) {                  // Abramowitz and Stegun 7.1.27, off by 0.0005 at most
    float a = fabsf(x), t = 1 + (0.278393f + (0.230389f + (0.000972f + 0.078108f * a) * a) * a) * a;
    t *= t;
    float e = 1 - 1 / (t * t);
    return x < 0 ? -e : e;
}

// A rounded box under a Gaussian blur. For a sharp box the product of both axes is exact, for a large radius the distance to
// a rounder box is close. Mixed, they stay within 0.04 of a real blur, 0.065 for small circles.
static float shadow_coverage(Vec2 p, Vec2 h, float radius, float sigma) {
    float k = 0.70710678f / fmaxf(sigma, 0.25f);
    float across = erf_approx((p.x + h.x) * k) - erf_approx((p.x - h.x) * k), down = erf_approx((p.y + h.y) * k) - erf_approx((p.y - h.y) * k);
    float limit = fminf(h.x, h.y), r2 = fminf(radius, limit), s2 = sigma * sigma;
    r2 *= r2;
    float r = fminf(sqrtf(r2 + 4 * s2), limit);
    float qx = fabsf(p.x) - h.x + r, qy = fabsf(p.y) - h.y + r, ox = fmaxf(qx, 0), oy = fmaxf(qy, 0);
    float distance = sqrtf(ox * ox + oy * oy) + fminf(fmaxf(qx, qy), 0) - r;
    return mix(0.25f * across * down, 0.5f - 0.5f * erf_approx(distance * k), r2 / (r2 + 0.5f * s2 + 1e-6f));
}

// ---- ink ----
static float lattice(int32_t x, int32_t y, uint32_t seed) {             // 0 to 1, the same on every GPU
    uint32_t h = (uint32_t)x * 0x8da6b343u ^ (uint32_t)y * 0xd8163841u ^ seed;
    h = (h ^ h >> 16) * 0x7feb352du;
    h = (h ^ h >> 15) * 0x846ca68bu;
    return (float)((h ^ h >> 16) & 0xFFFF) / 65535.0f;
}

static float noise(float x, float y, uint32_t seed) {                   // smooth, features about one unit large
    float fx = floorf(x), fy = floorf(y), tx = x - fx, ty = y - fy;
    int32_t ix = (int32_t)fx, iy = (int32_t)fy;
    tx = tx * tx * (3 - 2 * tx), ty = ty * ty * (3 - 2 * ty);
    float top = mix(lattice(ix, iy, seed), lattice(ix + 1, iy, seed), tx), bottom = mix(lattice(ix, iy + 1, seed), lattice(ix + 1, iy + 1, seed), tx);
    return mix(top, bottom, ty);
}

// How deep inside a line of ring_coverage a pixel is: its distance to the nearer side, negative outside. In pixels.
static float ring_depth(Vec2 p, Vec2 h, float radius, float inset, float width) {
    float r = fminf(radius, fminf(h.x, h.y)), qx = fabsf(p.x) - h.x + r, qy = fabsf(p.y) - h.y + r, ox = fmaxf(qx, 0), oy = fmaxf(qy, 0);
    float depth = r - sqrtf(ox * ox + oy * oy) - fminf(fmaxf(qx, qy), 0) - inset;
    return fminf(depth, width - depth);
}

// What a rubber stamp leaves: patches where it pressed less, and there specks without ink. Ink pools along the edges, so they
// come out stronger; `depth` is the distance to the nearest edge where a kind knows it. x, y and depth in local units.
static float ink_coverage(float x, float y, uint32_t seed, float pressure, float depth, float px_per_unit) {
    float light = 1 - saturate(pressure / 255), rim = 1 - saturate(depth / 1.4f);
    float patch = noise((0.8f * x + 0.6f * y) / 11, (0.8f * y - 0.6f * x) / 11, seed);              // turned, so no grid shows
    float speck = 0.6f * noise(x / 2.2f, y / 2.2f, seed + 1) + 0.4f * noise((0.6f * x + 0.8f * y) / 1.3f, (0.6f * y - 0.8f * x) / 1.3f, seed + 2);
    float missing = 0.10f + 0.55f * light + 0.30f * (patch - 0.5f) - 0.06f * rim;
    float edge = fminf(fmaxf(2.5f * px_per_unit, 5), 40);                                            // sharp under the lens, calm from afar
    float tone = 1 - (0.10f + 0.6f * light) * patch * (1 - 0.8f * rim);
    return saturate((speck - missing) * edge + 0.5f) * tone;
}

// ---- what the kinds sample ----
typedef struct { const uint8_t *texels; uint32_t w, h, channels; bool premultiply; } Image;

static float texel(const Image *t, int32_t x, int32_t y, uint32_t channel) {
    x = x < 0 ? 0 : x >= (int32_t)t->w ? (int32_t)t->w - 1 : x;
    y = y < 0 ? 0 : y >= (int32_t)t->h ? (int32_t)t->h - 1 : y;
    const uint8_t *p = t->texels + ((size_t)y * t->w + (size_t)x) * t->channels;
    return (float)(t->premultiply ? premultiply(p[channel], p[3], channel == 3) : p[channel]) / 255.0f;
}

static float sample(const Image *t, Vec2 at, uint32_t channel) {        // bilinear and clamped, as the sampler does it
    float fx = floorf(at.x - 0.5f), fy = floorf(at.y - 0.5f), tx = at.x - 0.5f - fx, ty = at.y - 0.5f - fy;
    int32_t x = (int32_t)fx, y = (int32_t)fy;
    return mix(mix(texel(t, x, y, channel), texel(t, x + 1, y, channel), tx), mix(texel(t, x, y + 1, channel), texel(t, x + 1, y + 1, channel), tx), ty);
}

// Where in the atlas a pixel falls. Half a texel inside the rectangle, or a neighbour in the atlas would shine through.
static Vec2 atlas_position(const Inst *i, Vec2 p, Vec2 h) {
    float x0 = i->uv[0], y0 = i->uv[1], x1 = i->uv[2], y1 = i->uv[3];
    float x = mix(x0, x1, p.x / (2 * h.x) + 0.5f), y = mix(y0, y1, p.y / (2 * h.y) + 0.5f);
    return (Vec2){fminf(fmaxf(x, fminf(x0, x1) + 0.5f), fmaxf(x0, x1) - 0.5f), fminf(fmaxf(y, fminf(y0, y1) + 0.5f), fmaxf(y0, y1) - 0.5f)};
}

static GlyphAtlas glyph_atlas(const DrawSources *src, uint32_t font) {
    if (font && font <= src->more_count) return src->more_glyphs[font - 1];
    if (font && font == src->more_count + 1) return (GlyphAtlas){.bitmaps = src->letter_bitmaps, .bitmap_w = src->letter_w, .bitmap_h = src->letter_h};
    return (GlyphAtlas){src->glyph_bitmaps, src->glyph_msdf, src->bitmap_w, src->bitmap_h, src->msdf_w, src->msdf_h};
}

static float median(float r, float g, float b) { return fmaxf(fminf(r, g), fminf(fmaxf(r, g), b)); }

// x, y: the pixel's position in the instance's own units, from the top left corner of its rectangle, before its rotation.
static float outline_coverage(const Inst *i, float x, float y, float px_per_unit, const DrawSources *src) {
    if (!src->outline || !src->curves || !src->bands) return 0;
    return src->outline(src, i->uv, x / i->param, y / i->param, px_per_unit * i->param);
}

// ---- one instance ----
typedef struct {                                    // what vs_main hands to fs_main
    float inv[6];                                   // pixel to rectangle, in units, origin at its centre
    float cos, sin, px_per_unit;
    Vec2  half;                                     // in units; at least half a pixel, so hairlines stay visible
    float thin;                                     // and this is how much fainter they get
    float x0, y0, x1, y1;                           // the pixels it may touch
} Shape;

static bool shape(const Inst *i, const Xform *t, Shape *o) {
    float ppu = t->px_per_unit, w = i->w * ppu, h = i->h * ppu;
    if (!(ppu > 0)) return false;
    *o = (Shape){.px_per_unit = ppu, .half = {i->w * 0.5f, i->h * 0.5f}, .thin = 1};
    float grow = 0.5f / ppu;                        // the edge fades over one pixel, half of it outside
    if (i->kind == K_SHADOW) {
        grow += 1.5f * i->param;
    } else {
        o->thin = fminf(w, 1) * fminf(h, 1);
        o->half = (Vec2){fmaxf(o->half.x, 0.5f / ppu), fmaxf(o->half.y, 0.5f / ppu)};
    }
    turn(i->angle, &o->cos, &o->sin);
    const float *m = t->m;
    float a = m[0] * o->cos + m[1] * o->sin, b = m[1] * o->cos - m[0] * o->sin, c = m[3] * o->cos + m[4] * o->sin, d = m[4] * o->cos - m[3] * o->sin;
    float cx = i->x + i->w * 0.5f, cy = i->y + i->h * 0.5f;
    float px = m[0] * cx + m[1] * cy + m[2], py = m[3] * cx + m[4] * cy + m[5], det = a * d - b * c;
    if (det == 0) return false;
    o->inv[0] = d / det, o->inv[1] = -b / det, o->inv[2] = -(o->inv[0] * px + o->inv[1] * py);
    o->inv[3] = -c / det, o->inv[4] = a / det, o->inv[5] = -(o->inv[3] * px + o->inv[4] * py);
    float gx = o->half.x + grow, gy = o->half.y + grow, ex = fabsf(a) * gx + fabsf(b) * gy, ey = fabsf(c) * gx + fabsf(d) * gy;
    o->x0 = px - ex, o->x1 = px + ex, o->y0 = py - ey, o->y1 = py + ey;
    return true;
}

static float clip_coverage(const DrawList *l, uint32_t c, float px, float py) {
    float coverage = 1;
    for (int n = 0; c != 0 && n < 4; n++) {
        const Clip *k = &l->clips[c];
        float s = k->px_per_unit;
        Vec2 p = {(k->inv[0] * px + k->inv[1] * py + k->inv[2]) * s, (k->inv[3] * px + k->inv[4] * py + k->inv[5]) * s};
        coverage *= box_coverage(p, (Vec2){k->hx * s, k->hy * s}, k->radius * s);
        c = k->parent;
    }
    return coverage;
}

static Color unpack(uint32_t c) {
    float a = (float)(c >> 24) / 255.0f;
    return (Color){(float)(c & 255) / 255.0f * a, (float)(c >> 8 & 255) / 255.0f * a, (float)(c >> 16 & 255) / 255.0f * a, a};
}
static Color scale(Color c, float k) { return (Color){c.r * k, c.g * k, c.b * k, c.a * k}; }
static Color add(Color a, Color b) { return (Color){a.r + b.r, a.g + b.g, a.b + b.b, a.a + b.a}; }

static Color shade(const DrawList *l, const DrawSources *src, const Inst *i, const Shape *o, float px, float py) {
    float s = o->px_per_unit;
    Vec2 unit = {o->inv[0] * px + o->inv[1] * py + o->inv[2], o->inv[3] * px + o->inv[4] * py + o->inv[5]};
    Vec2 p = {unit.x * s, unit.y * s}, h = {o->half.x * s, o->half.y * s};
    float radius = i->radius * s, coverage = o->thin, depth = 1e6f;
    Color color = unpack(i->color);
    switch (i->kind) {
    case K_RECT: {
        float all = box_coverage(p, h, radius);
        if (i->param > 0) {                         // inside the line the fill, on the line the border over the fill
            float line = ring_coverage(p, h, radius, 0, fmaxf(i->param * s, 1)), faint = fminf(i->param * s, 1);
            Color border = scale(unpack(i->border), faint);
            color = add(scale(color, all - line * border.a), scale(border, line));
        } else {
            coverage *= all;
        }
        break;
    }
    case K_BITMAP_GLYPH: {
        GlyphAtlas a = glyph_atlas(src, i->tex);
        Image t = {a.bitmaps, a.bitmap_w, a.bitmap_h, 1, false};
        coverage *= t.texels ? sample(&t, atlas_position(i, unit, o->half), 0) * box_coverage(p, h, 0) : 0;
        break;
    }
    case K_MSDF: {
        GlyphAtlas a = glyph_atlas(src, i->tex);
        Image t = {a.msdf, a.msdf_w, a.msdf_h, 4, false};
        Vec2 at = atlas_position(i, unit, o->half);
        if (!t.texels) return (Color){0};
        float m = median(sample(&t, at, 0), sample(&t, at, 1), sample(&t, at, 2)) - 0.5f;
        coverage *= saturate(fmaxf(i->param * s, 1) * m + 0.5f) * box_coverage(p, h, 0);
        depth = m * i->param;
        break;
    }
    case K_OUTLINE:
        coverage *= outline_coverage(i, unit.x + i->w * 0.5f, unit.y + i->h * 0.5f, s, src);
        break;
    case K_SPRITE: {
        Image t = {src->sprites, src->sprite_w, src->sprite_h, 4, true};
        if (!t.texels) return (Color){0};
        t.texels += (size_t)(i->tex < src->sprite_layers ? i->tex : src->sprite_layers - 1) * t.w * t.h * 4;      // clamped, as on a GPU
        Vec2 at = atlas_position(i, unit, o->half);
        color = (Color){color.r * sample(&t, at, 0), color.g * sample(&t, at, 1), color.b * sample(&t, at, 2), color.a * sample(&t, at, 3)};
        coverage *= box_coverage(p, h, radius);
        break;
    }
    case K_STAMP: {
        float line = i->param > 0 ? i->param * s : 0.1f * i->h * s, corner = i->radius > 0 ? radius : 0.18f * i->h * s;
        float outer = i->extra[3] == ART_CONNECT ? 0.6f * line : line;
        float covered = ring_coverage(p, h, corner, 0, outer);
        depth = ring_depth(p, h, corner, 0, outer);
        if (i->extra[3] == ART_CONNECT) {           // a thin second line inside
            covered = fmaxf(covered, ring_coverage(p, h, corner, 1.1f * line, 0.3f * line));
            depth = fmaxf(depth, ring_depth(p, h, corner, 1.1f * line, 0.3f * line));
        }
        depth /= s;
        coverage *= covered;
        break;
    }
    case K_SHADOW:
        coverage *= shadow_coverage(p, h, radius, 0.5f * i->param * s);
        break;
    default: break;
    }
    if (i->flags & FLAG_INK) {                      // at the pixel's place before the xform: turned by the instance, around its centre
        float x = i->x + i->w * 0.5f + o->cos * unit.x - o->sin * unit.y, y = i->y + i->h * 0.5f + o->sin * unit.x + o->cos * unit.y;
        coverage *= ink_coverage(x, y, i->extra[0] | (uint32_t)i->extra[1] << 16, i->extra[2], depth, s);
    }
    return scale(color, coverage * clip_coverage(l, i->clip, px, py));
}

static uint8_t blend(float source, float alpha, uint8_t under) {         // to 8 bits after every layer, as the target does
    return (uint8_t)fminf(floorf(source * 255 + (float)under * (1 - alpha) + 0.5f), 255);
}

void draw2d_raster(const DrawList *l, const DrawSources *src, uint8_t *rgba, uint32_t w, uint32_t h) {
    assert(l->sorted_count == l->inst_count && "draw_list_finish comes first");
    for (uint32_t n = 0; n < l->sorted_count; n++) {
        const Inst *i = &l->sorted[n];
        Shape o;
        if (!shape(i, &l->xforms[i->xform], &o)) continue;
        uint32_t x0 = (uint32_t)fminf(fmaxf(o.x0, 0), (float)w), x1 = (uint32_t)fminf(fmaxf(o.x1 + 1, 0), (float)w);
        uint32_t y0 = (uint32_t)fminf(fmaxf(o.y0, 0), (float)h), y1 = (uint32_t)fminf(fmaxf(o.y1 + 1, 0), (float)h);
        for (uint32_t y = y0; y < y1; y++) for (uint32_t x = x0; x < x1; x++) {
            Color c = shade(l, src, i, &o, (float)x + 0.5f, (float)y + 0.5f);
            uint8_t *d = rgba + ((size_t)y * w + x) * 4;
            d[0] = blend(c.r, c.a, d[0]), d[1] = blend(c.g, c.a, d[1]), d[2] = blend(c.b, c.a, d[2]), d[3] = blend(c.a, c.a, d[3]);
        }
    }
}
