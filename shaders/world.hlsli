// What the shaders of src/draw3d share: the numbers of one picture, and light. The formulas are explained in docs/modules/draw3d.md,
// and src/draw3d/draw3d_test.c works them out again in C. Change both together.
//
#include "held.hlsli"
// Define TEXTURES before including this: how many textures the fragment stage has, because SDL counts buffers after them.
struct Lamp { float4 at_reach, light; };
struct View {                                       // GpuView in src/draw3d/draw3d.c
    float4 clip[4];                                 // rows: world to clip space
    float4 sun_clip[3];                             // rows: world to the shadow map's u, v and depth
    float4 eye;                                     // w: 1 = flat, all rays go the same way
    float4 forward, right, up;
    float4 sun_way;                                 // towards the sun; w: metres per texel of the shadow map, 0 = no shadow
    float4 sun;                                     // w: how wide the end of light is, see `lit`
    float4 sky, ground;                             // w: rim; how thick the fog gets, 0 to 1
    float4 fog;                                     // w: 1 / the metres it takes to become full, 0 = no fog
    float4 more;                                    // where fog begins, number of lamps, 1 / size of the shadow map, its size
    float4 lens;                                    // half of what is seen across and up, for a metre away or in metres when flat; two numbers that turn depth into metres
    Lamp   lamps[32];
    uint   tiles[576];                              // 32 across, 18 down: one bit for each lamp that may reach what shows there, see seen.c
};
struct Item {                                       // GpuItem in src/draw3d/inside.h
    float4 row0, row1, row2;
    float4 tint, flash, part;
    uint   joints, flags;
    float  glow;
    uint   pad;
};
static const uint FIGURE = 1, UNLIT = 2, LYING = 8, SHINE = 32;     // Item.flags, as in draw3d.h

[[vk::binding(0, 0)]] StructuredBuffer<View> v_views;
[[vk::binding(1, 0)]] StructuredBuffer<Item> v_items;
#ifdef TEXTURES
[[vk::binding(TEXTURES, 2)]] StructuredBuffer<View> views;
#endif

// normalize() makes a vector of length 0 into something that is no number. Such normals exist: in files, on a sphere pressed flat, and
// on what hangs on a joint of size 0. They point up here.
float3 unit(float3 v) {
    float n = dot(v, v);
    return n > 1e-30 ? v / sqrt(n) : float3(0, 1, 0);
}

// Pixel art: where a texel is larger than a pixel it is a square of one colour, and only the last pixel before the next one is mixed.
// Taking whole texels alone would make them of unequal width, and they would crawl when the camera moves. The gradients have to be
// those of the uv from before: when texels are smaller than pixels, the smaller levels of the image count as always.
float2 squared(float2 uv, float2 size) {
    float2 t = uv * size, seam = floor(t + 0.5);
    return (seam + clamp((t - seam) / max(fwidth(t), 1e-6), -0.5, 0.5)) / size;
}

float4 to_clip(uint view, float3 p) {
    float4 q = float4(p, 1);
    return float4(dot(v_views[view].clip[0], q), dot(v_views[view].clip[1], q), dot(v_views[view].clip[2], q), dot(v_views[view].clip[3], q));
}

// Towards the eye by `metres`, so that things lying on the ground win against it.
float3 lift(uint view, float3 p, float metres) {
    float3 way = v_views[view].eye.w > 0 ? -v_views[view].forward.xyz : unit(v_views[view].eye.xyz - p);
    return p + way * metres;
}

#ifdef TEXTURES
// ---- light ----
// How much light arrives where the surface turns away from it. `wrap`: how far it reaches around the edge. The end of light is
// warm: red goes a little further than blue, and the shade is whatever colour the sky has.
float lit(float toward, float wrap, float width) {
    float t = saturate((toward + wrap) / (width + wrap));
    return t * t * (3 - 2 * t);
}
float3 warm(float t) { return t + t * (1 - t) * float3(0.45, 0.05, -0.25); }

float fog_at(uint view, float3 p) {
    float3 d = p - views[view].eye.xyz;
    float away = views[view].eye.w > 0 ? dot(d, views[view].forward.xyz) : length(d);
    float t = saturate((away - views[view].more.x) * views[view].fog.w);
    return t * t * (3 - 2 * t) * views[view].ground.w;
}

float3 to_eye(uint view, float3 p) {
    return views[view].eye.w > 0 ? -views[view].forward.xyz : unit(views[view].eye.xyz - p);
}

#ifdef SHADOW_MAP
[[vk::binding(SHADOW_MAP, 2)]] Texture2DArray shadow_map;
[[vk::binding(SHADOW_MAP, 2)]] SamplerComparisonState shadow_sampler;

// A 5x5 tent, weights 1 2 3 2 1 in each direction, that slides with the point between texels. The sampler compares four texels at
// once and mixes them, so three taps per direction do the work of six. 0 = in the shadow, 1 = in the sun.
float in_sun(uint view, float3 p, float3 n) {
    float texel = views[view].sun_way.w;
    if (texel <= 0) return 1;
    // A slanted surface would shade itself, because one texel covers many depths: look from a little above it.
    float slant = 1 - saturate(dot(n, views[view].sun_way.xyz));
    float4 q = float4(p + n * texel * (0.8 + 2.2 * slant), 1);
    float3 at = float3(dot(views[view].sun_clip[0], q), dot(views[view].sun_clip[1], q), dot(views[view].sun_clip[2], q));
    float2 edge = abs(at.xy - 0.5);
    float border = max(edge.x, edge.y);
    if (border > 0.49 || at.z > 1) return 1;                             // outside the map everything is in the sun
    float size = views[view].more.w, one = views[view].more.z;
    float2 t = at.xy * size - 0.5, first = floor(t), s = t - first;
    float3 wx = float3(3 - 2 * s.x, 5, 1 + 2 * s.x), wy = float3(3 - 2 * s.y, 5, 1 + 2 * s.y);
    float3 px = float3(-2 + (2 - s.x) / wx.x, (2 + s.x) / 5, 2 + s.x / wx.z), py = float3(-2 + (2 - s.y) / wy.x, (2 + s.y) / 5, 2 + s.y / wy.z);
    // The taps reach 2.5 texels to each side, where a slanted surface has another depth. Compare with the depth that it has there, or
    // every floor in the sun shades itself a little and shows rings. The step above it is only for what the sampler mixes itself.
    float3 u = views[view].sun_clip[0].xyz, v = views[view].sun_clip[1].xyz, d = views[view].sun_clip[2].xyz;
    float facing = min(dot(n, d), -0.2 * length(d));                     // d goes away from the sun; nearly along the light there is no light to shade
    float2 slope = -dot(d, d) / facing * float2(dot(n, u) / dot(u, u), dot(n, v) / dot(v, v));
    float sum = 0;
    [unroll] for (int y = 0; y < 3; y++) [unroll] for (int x = 0; x < 3; x++) {
        float2 from_here = (float2(px[x], py[y]) - s) * one;
        sum += wx[x] * wy[y] * shadow_map.SampleCmpLevelZero(shadow_sampler, float3(at.xy + from_here, 0), at.z + dot(slope, from_here));
    }
    return lerp(sum / 81, 1, saturate((border - 0.44) * 20));            // and the way there is gradual
}
#endif

// Which lamps to ask. What is not in the picture, like the corner of a sprite, is in no tile and asks all of them.
uint lamps_at(uint view, float3 p) {
    float4 q = float4(p, 1);
    float2 at = float2(dot(views[view].clip[0], q), dot(views[view].clip[1], q)) / dot(views[view].clip[3], q) * float2(0.5, -0.5) + 0.5;
    if (!(all(at >= 0) && all(at < 1))) return views[view].more.y > 31 ? 0xFFFFFFFF : (1u << uint(views[view].more.y)) - 1;
    uint2 tile = uint2(at * float2(32, 18));
    return views[view].tiles[tile.y * 32 + tile.x];
}

// Everything that falls on a surface; multiply it with the surface's colour.
float3 light_on(uint view, float3 p, float3 n, float sun) {
    float width = views[view].sun.w;
    float3 sum = lerp(views[view].ground.rgb, views[view].sky.rgb, 0.5 + 0.5 * n.y);
    sum += views[view].sun.rgb * warm(lit(dot(n, views[view].sun_way.xyz), 0, width) * sun);
    for (uint left = lamps_at(view, p); left; left &= left - 1) {
        uint i = firstbitlow(left);
        float3 d = views[view].lamps[i].at_reach.xyz - p;
        float far2 = dot(d, d), reach = views[view].lamps[i].at_reach.w, part = far2 / (reach * reach);
        if (part >= 1) continue;
        float end = 1 - part * part;
        sum += views[view].lamps[i].light.rgb * warm(lit(dot(n, d) / sqrt(max(far2, 1e-6)), 0.3, width)) * (end * end / (1 + far2));
    }
    return sum;
}

// The edge of a figure catches the sky, more at the top. Not multiplied with its colour: a dark coat gets the same line as a white one.
float3 rim_on(uint view, float3 n, float3 v, float sun) {
    float t = smoothstep(0.35, 1.0, 1 - saturate(dot(n, v)));            // narrower, and it would fall between the pixels
    return views[view].sky.w * t * (0.3 + 0.7 * saturate(n.y)) * (views[view].sky.rgb + views[view].sun.rgb * 0.5 * sun);
}
#endif
