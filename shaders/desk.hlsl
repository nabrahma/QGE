// Everything on the desk in one instanced draw: a quad per Inst in painter's order, shaded by kind.
// src/draw2d/raster.c is the readable reference. Functions with the same name do the same maths in the same order; change both
// together. draw2d_gpu_matches_the_raster compares the images.

struct Inst {                                       // 64 bytes, as in draw2d.h
    float4 rect;                                    // x y w h
    uint2  uv;                                      // x0 | y0 << 16, x1 | y1 << 16
    uint   color, border;
    uint   xform_clip, tex_kind_flags;
    float  radius, param;
    uint2  extra;                                   // seed, pressure | art << 16
    uint   angle, spare;
};
struct Xform { float4 m0; float2 m4; float px_per_unit, pad; };
struct Clip { float4 inv0; float2 inv4; float2 half_size; float radius, px_per_unit; uint parent_mask, flags; };

// SDL fixes the sets: 0 vertex resources, 1 vertex constants, 2 fragment resources (textures first), 3 fragment constants.
[[vk::binding(0, 0)]] StructuredBuffer<Inst>  v_insts;
[[vk::binding(1, 0)]] StructuredBuffer<Xform> v_xforms;
[[vk::binding(0, 2)]] Texture2DArray bitmap_texture;
[[vk::binding(0, 2)]] SamplerState   bitmap_sampler;
[[vk::binding(1, 2)]] Texture2DArray msdf_texture;
[[vk::binding(1, 2)]] SamplerState   msdf_sampler;
[[vk::binding(2, 2)]] Texture2DArray sprite_texture;
[[vk::binding(2, 2)]] SamplerState   sprite_sampler;
[[vk::binding(3, 2)]] StructuredBuffer<Inst>  insts;
[[vk::binding(4, 2)]] StructuredBuffer<Xform> xforms;
[[vk::binding(5, 2)]] StructuredBuffer<Clip>  clips;
[[vk::binding(6, 2)]] StructuredBuffer<float> curves;     // text.h describes both
[[vk::binding(7, 2)]] StructuredBuffer<uint>  bands;
#include "slug.hlsli"

struct FrameData {
    float2 pixel;                                   // 2 / the target's size
    uint   first_xform, first_clip;                 // where this list's tables start
    float2 bitmap_size, msdf_size, sprite_size, pad;
};
[[vk::binding(0, 1)]] cbuffer VertexFrame { FrameData v_frame; };
[[vk::binding(0, 3)]] cbuffer FragmentFrame { FrameData frame; };

static const uint K_RECT = 0, K_BITMAP_GLYPH = 1, K_MSDF = 2, K_OUTLINE = 3, K_SPRITE = 4, K_STAMP = 5, K_SHADOW = 6;
static const uint FLAG_INK = 1, ART_CONNECT = 1;

struct Varying {
    float4 position : SV_Position;
    [[vk::location(0)]] nointerpolation float3 inv_x : TEXCOORD0;      // pixel to rectangle, in units, origin at its centre
    [[vk::location(1)]] nointerpolation float3 inv_y : TEXCOORD1;
    [[vk::location(2)]] nointerpolation float4 turn_half : TEXCOORD2;  // cos, sin, half size in units
    [[vk::location(3)]] nointerpolation float2 thin_ppu : TEXCOORD3;   // how faint a widened hairline gets, pixels per unit
    [[vk::location(4)]] nointerpolation uint   index : TEXCOORD4;
};

// ---- vertex stage ----
// Cosine and sine of angle / 65536 turns. sin() may be wrong by 1/2048, half a pixel at the edge of a large paper.
float2 turn(uint angle) {
    uint quarter = (angle + 8192) >> 14;
    float t = float(int(angle) - int(quarter << 14)) * 9.58737992e-5;
    float t2 = t * t;
    float sine = t * (1 + t2 * (-1.66666667e-1 + t2 * (8.33333333e-3 + t2 * -1.98412698e-4)));
    float cosine = 1 + t2 * (-0.5 + t2 * (4.16666667e-2 + t2 * (-1.38888889e-3 + t2 * 2.48015873e-5)));
    switch (quarter & 3) {
    case 0: return float2(cosine, sine);
    case 1: return float2(-sine, cosine);
    case 2: return float2(-cosine, -sine);
    default: return float2(sine, -cosine);
    }
}

Varying vs_main(uint corner : SV_VertexID, uint index : SV_InstanceID) {
    Inst i = v_insts[index];
    Xform t = v_xforms[v_frame.first_xform + (i.xform_clip & 0xFFFF)];
    uint kind = (i.tex_kind_flags >> 16) & 255;
    float ppu = t.px_per_unit;
    float2 size = i.rect.zw * ppu, half_size = i.rect.zw * 0.5;
    float grow = 0.5 / ppu, thin = 1;               // the edge fades over one pixel, half of it outside
    if (kind == K_SHADOW) {
        grow += 1.5 * i.param;
    } else {
        thin = min(size.x, 1) * min(size.y, 1);
        half_size = max(half_size, 0.5 / ppu);
    }
    float2 cs = turn(i.angle & 0xFFFF);
    float a = t.m0.x * cs.x + t.m0.y * cs.y, b = t.m0.y * cs.x - t.m0.x * cs.y;
    float c = t.m0.w * cs.x + t.m4.x * cs.y, d = t.m4.x * cs.x - t.m0.w * cs.y;
    float2 centre = i.rect.xy + i.rect.zw * 0.5;
    float2 px = float2(t.m0.x * centre.x + t.m0.y * centre.y + t.m0.z, t.m0.w * centre.x + t.m4.x * centre.y + t.m4.y);
    float det = a * d - b * c;

    Varying o;
    float2 e = (float2(corner & 1, corner >> 1) * 2 - 1) * (half_size + grow);
    float2 at = px + float2(a * e.x + b * e.y, c * e.x + d * e.y);
    o.position = float4(at.x * v_frame.pixel.x - 1, 1 - at.y * v_frame.pixel.y, 0, 1);
    if (!(ppu > 0) || det == 0) {                   // no size: all four corners in one place
        o.position = float4(0, 0, 0, 1);
        det = 1;
    }
    o.inv_x = float3(d / det, -b / det, 0);
    o.inv_x.z = -(o.inv_x.x * px.x + o.inv_x.y * px.y);
    o.inv_y = float3(-c / det, a / det, 0);
    o.inv_y.z = -(o.inv_y.x * px.x + o.inv_y.y * px.y);
    o.turn_half = float4(cs, half_size);
    o.thin_ppu = float2(thin, ppu);
    o.index = index;
    return o;
}

// ---- shapes: see raster.c for why they look like this ----
float box_coverage(float2 p, float2 h, float radius) {
    float2 a = abs(p) - h;
    float2 axes = saturate(min(0.5 - a, 2 * h));
    float sharp = axes.x * axes.y;
    float limit = min(h.x, h.y), r2 = min(radius, limit);
    r2 *= r2;
    float r = min(sqrt(r2 + 0.35), limit);
    float2 q = a + r, o = max(q, 0);
    float distance = sqrt(o.x * o.x + o.y * o.y) + min(max(q.x, q.y), 0) - r;
    return lerp(sharp, saturate(0.5 - distance), min(1.02 * r2 / (r2 + 0.15), 1));
}

float ring_coverage(float2 p, float2 h, float radius, float inset, float width) {
    float wide = max(width, 1), inside = inset + wide;
    float outer = box_coverage(p, h - inset, max(radius - inset, 0));
    float inner = min(h.x, h.y) > inside ? box_coverage(p, h - inside, max(radius - inside, 0)) : 0;
    return max(outer - inner, 0) * min(width, 1);
}

float erf_approx(float x) {
    float a = abs(x), t = 1 + (0.278393 + (0.230389 + (0.000972 + 0.078108 * a) * a) * a) * a;
    t *= t;
    float e = 1 - 1 / (t * t);
    return x < 0 ? -e : e;
}

float shadow_coverage(float2 p, float2 h, float radius, float sigma) {
    float k = 0.70710678 / max(sigma, 0.25);
    float across = erf_approx((p.x + h.x) * k) - erf_approx((p.x - h.x) * k), down = erf_approx((p.y + h.y) * k) - erf_approx((p.y - h.y) * k);
    float limit = min(h.x, h.y), r2 = min(radius, limit), s2 = sigma * sigma;
    r2 *= r2;
    float r = min(sqrt(r2 + 4 * s2), limit);
    float2 q = abs(p) - h + r, o = max(q, 0);
    float distance = sqrt(o.x * o.x + o.y * o.y) + min(max(q.x, q.y), 0) - r;
    return lerp(0.25 * across * down, 0.5 - 0.5 * erf_approx(distance * k), r2 / (r2 + 0.5 * s2 + 1e-6));
}

// ---- ink ----
float lattice(int2 at, uint seed) {
    uint h = uint(at.x) * 0x8da6b343u ^ uint(at.y) * 0xd8163841u ^ seed;
    h = (h ^ (h >> 16)) * 0x7feb352du;
    h = (h ^ (h >> 15)) * 0x846ca68bu;
    return float((h ^ (h >> 16)) & 0xFFFF) / 65535.0;
}

float noise(float2 at, uint seed) {
    float2 f = floor(at), t = at - f;
    int2 i = int2(f);
    t = t * t * (3 - 2 * t);
    float top = lerp(lattice(i, seed), lattice(i + int2(1, 0), seed), t.x), bottom = lerp(lattice(i + int2(0, 1), seed), lattice(i + int2(1, 1), seed), t.x);
    return lerp(top, bottom, t.y);
}

float ring_depth(float2 p, float2 h, float radius, float inset, float width) {
    float r = min(radius, min(h.x, h.y));
    float2 q = abs(p) - h + r, o = max(q, 0);
    float depth = r - sqrt(o.x * o.x + o.y * o.y) - min(max(q.x, q.y), 0) - inset;
    return min(depth, width - depth);
}

float ink_coverage(float2 at, uint seed, float pressure, float depth, float px_per_unit) {
    float light = 1 - saturate(pressure / 255), rim = 1 - saturate(depth / 1.4);
    float patch = noise(float2(0.8 * at.x + 0.6 * at.y, 0.8 * at.y - 0.6 * at.x) / 11, seed);
    float speck = 0.6 * noise(at / 2.2, seed + 1) + 0.4 * noise(float2(0.6 * at.x + 0.8 * at.y, 0.6 * at.y - 0.8 * at.x) / 1.3, seed + 2);
    float missing = 0.10 + 0.55 * light + 0.30 * (patch - 0.5) - 0.06 * rim;
    float edge = min(max(2.5 * px_per_unit, 5), 40);
    float tone = 1 - (0.10 + 0.6 * light) * patch * (1 - 0.8 * rim);
    return saturate((speck - missing) * edge + 0.5) * tone;
}

// ---- glyphs and sprites ----
float2 atlas_position(Inst i, float2 unit, float2 half_size) {
    float2 a = float2(i.uv.x & 0xFFFF, i.uv.x >> 16), b = float2(i.uv.y & 0xFFFF, i.uv.y >> 16);
    float2 at = lerp(a, b, unit / (2 * half_size) + 0.5);
    return min(max(at, min(a, b) + 0.5), max(a, b) - 0.5);
}

float median(float3 s) { return max(min(s.r, s.g), min(max(s.r, s.g), s.b)); }

// at: the pixel's position in the instance's own units, from the top left corner of its rectangle, before its rotation.
float outline_coverage(Inst i, float2 at, float px_per_unit) {
    return slug_coverage(curves, bands, i.uv.x, i.uv.y, at / i.param, px_per_unit * i.param);
}

// ---- fragment stage ----
float clip_coverage(uint c, float2 px) {
    float coverage = 1;
    for (int n = 0; c != 0 && n < 4; n++) {
        Clip k = clips[frame.first_clip + c];
        float2 p = float2(k.inv0.x * px.x + k.inv0.y * px.y + k.inv0.z, k.inv0.w * px.x + k.inv4.x * px.y + k.inv4.y) * k.px_per_unit;
        coverage *= box_coverage(p, k.half_size * k.px_per_unit, k.radius * k.px_per_unit);
        c = k.parent_mask & 0xFFFF;
    }
    return coverage;
}

float4 unpack(uint c) {                             // to premultiplied
    float a = float(c >> 24) / 255.0;
    return float4(float3(c & 255, (c >> 8) & 255, (c >> 16) & 255) / 255.0 * a, a);
}

float4 fs_main(Varying v) : SV_Target0 {
    Inst i = insts[v.index];
    uint kind = (i.tex_kind_flags >> 16) & 255, flags = i.tex_kind_flags >> 24;
    float2 px = v.position.xy, half_size = v.turn_half.zw;
    float s = v.thin_ppu.y;
    float2 unit = float2(v.inv_x.x * px.x + v.inv_x.y * px.y + v.inv_x.z, v.inv_y.x * px.x + v.inv_y.y * px.y + v.inv_y.z);
    float2 p = unit * s, h = half_size * s;
    float radius = i.radius * s, coverage = v.thin_ppu.x, depth = 1e6;
    float4 color = unpack(i.color);
    switch (kind) {
    case K_RECT: {
        float all = box_coverage(p, h, radius);
        if (i.param > 0) {                          // inside the line the fill, on the line the border over the fill
            float edge = ring_coverage(p, h, radius, 0, max(i.param * s, 1)), faint = min(i.param * s, 1);
            float4 border = unpack(i.border) * faint;
            color = color * (all - edge * border.a) + border * edge;
        } else {
            coverage *= all;
        }
        break;
    }
    case K_BITMAP_GLYPH:
        coverage *= bitmap_texture.SampleLevel(bitmap_sampler, float3(atlas_position(i, unit, half_size) / frame.bitmap_size, i.tex_kind_flags & 0xFFFF), 0).r * box_coverage(p, h, 0);
        break;
    case K_MSDF: {
        float m = median(msdf_texture.SampleLevel(msdf_sampler, float3(atlas_position(i, unit, half_size) / frame.msdf_size, i.tex_kind_flags & 0xFFFF), 0).rgb) - 0.5;
        coverage *= saturate(max(i.param * s, 1) * m + 0.5) * box_coverage(p, h, 0);
        depth = m * i.param;
        break;
    }
    case K_OUTLINE:
        coverage *= outline_coverage(i, unit + i.rect.zw * 0.5, s);
        break;
    case K_SPRITE:
        color *= sprite_texture.SampleLevel(sprite_sampler, float3(atlas_position(i, unit, half_size) / frame.sprite_size, i.tex_kind_flags & 0xFFFF), 0);
        coverage *= box_coverage(p, h, radius);
        break;
    case K_STAMP: {
        float width = i.param > 0 ? i.param * s : 0.1 * i.rect.w * s, corner = i.radius > 0 ? radius : 0.18 * i.rect.w * s;
        float outer = i.extra.y >> 16 == ART_CONNECT ? 0.6 * width : width;
        float covered = ring_coverage(p, h, corner, 0, outer);
        depth = ring_depth(p, h, corner, 0, outer);
        if (i.extra.y >> 16 == ART_CONNECT) {       // a thin second line inside
            covered = max(covered, ring_coverage(p, h, corner, 1.1 * width, 0.3 * width));
            depth = max(depth, ring_depth(p, h, corner, 1.1 * width, 0.3 * width));
        }
        depth /= s;
        coverage *= covered;
        break;
    }
    case K_SHADOW:
        coverage *= shadow_coverage(p, h, radius, 0.5 * i.param * s);
        break;
    default: break;
    }
    if (flags & FLAG_INK) {                         // at the pixel's place before the xform: turned by the instance, around its centre
        float2 cs = v.turn_half.xy;
        float2 at = i.rect.xy + i.rect.zw * 0.5 + float2(cs.x * unit.x - cs.y * unit.y, cs.y * unit.x + cs.x * unit.y);
        coverage *= ink_coverage(at, i.extra.x, float(i.extra.y & 0xFFFF), depth, s);
    }
    return color * (coverage * clip_coverage(i.xform_clip >> 16, px));
}
