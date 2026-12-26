// Models: src/draw3d draws every part of a model once for all of its copies.
// mesh.hlsl is the whole thing. mesh_depth.hlsl defines ONLY_DEPTH: the same vertex stage, so that both find exactly the same depth.
#ifdef ONLY_DEPTH
#define TEXTURES 1
#else
#define TEXTURES 5
#define SHADOW_MAP 1
#define LAMP_MAP 2
#endif
#include "world.hlsli"
[[vk::binding(2, 0)]] StructuredBuffer<float4> joints;       // three rows per matrix
[[vk::binding(3, 0)]] ByteAddressBuffer corners;             // ModelVertex, 40 bytes
[[vk::binding(0, 2)]] Texture2DArray image;
[[vk::binding(0, 2)]] SamplerState   image_sampler;

#ifndef ONLY_DEPTH
[[vk::binding(4, 2)]] Texture2DArray baked_light;
[[vk::binding(4, 2)]] SamplerState   baked_sampler;
#endif

struct Part { uint view, flags; float2 square; float4 color, glow; };      // flags: of the model's part. glow.w: 1 = glow is the strength of baked light
static const uint CUTOUT = 1, PART_UNLIT = 4;
[[vk::binding(0, 1)]] cbuffer VertexPart { Part v_part; };
[[vk::binding(0, 3)]] cbuffer FragmentPart { Part part; };

struct Varying {
    float4 position : SV_Position;
    [[vk::location(0)]] float3 at : TEXCOORD0;
    [[vk::location(1)]] float3 normal : TEXCOORD1;
    [[vk::location(2)]] float2 uv : TEXCOORD2;
    [[vk::location(3)]] float4 color : TEXCOORD3;
    [[vk::location(4)]] nointerpolation float4 flash : TEXCOORD4;
    [[vk::location(5)]] nointerpolation uint flags : TEXCOORD5;
    [[vk::location(6)]] nointerpolation float2 glow_baked : TEXCOORD6;
    [[vk::location(7)]] float2 light_uv : TEXCOORD7;
};

#include "skin.hlsli"

Varying vs_main(uint index : SV_VertexID, uint copy : SV_InstanceID) {
    Item item = v_items[copy];
    Corner c = corner_at(index, item);
    Varying o;
    o.position = to_clip(v_part.view, c.at);
    o.at = c.at;
    o.normal = c.normal;
    o.uv = c.uv;
    o.color = c.color * v_part.color * item.tint;
    o.color.a = item.tint.a;
    o.flash = item.flash;
    o.flags = item.flags;
    o.glow_baked = float2(item.glow, item.baked);
    o.light_uv = c.light_uv;
    return o;
}

// part.square: the size of the image when its texels stay square, or 0
float4 texel_of(float2 uv) {
    return part.square.x > 0 ? image.SampleGrad(image_sampler, float3(squared(uv, part.square), 0), ddx(uv), ddy(uv)) : image.Sample(image_sampler, float3(uv, 0));
}

#ifdef ONLY_DEPTH
float4 fs_main(Varying v) : SV_Target0 {                     // no colour is written, and the lighting must not be here: NVIDIA's compiler crashes when all of it is for nothing
    if ((part.flags & CUTOUT) && texel_of(v.uv).a < 0.5) discard;
    return 0;
}
#else
#ifdef TOLD
// A way as two numbers from 0 to 1: the eight sides of an octahedron, unfolded into a square.
float2 pack(float3 n) {
    n /= abs(n.x) + abs(n.y) + abs(n.z);
    float2 e = n.z >= 0 ? n.xy : (1 - abs(n.yx)) * float2(n.x < 0 ? -1 : 1, n.y < 0 ? -1 : 1);
    return e * 0.5 + 0.5;
}
struct Told { float4 light : SV_Target0, about : SV_Target1; };           // about: see `told` in around.hlsli
Told fs_main(Varying v, bool front : SV_IsFrontFace) {
#else
float4 fs_main(Varying v, bool front : SV_IsFrontFace) : SV_Target0 {
#endif
    float4 texel = texel_of(v.uv);
    if (part.flags & CUTOUT) {
        if (texel.a < 0.5) discard;
        texel.rgb /= texel.a;                                            // it is stored multiplied
    }
    float3 color = v.color.rgb * texel.rgb, own = color * v.glow_baked.x;
    if (!((v.flags & UNLIT) || (part.flags & PART_UNLIT))) {
        float3 n = unit(front ? v.normal : -v.normal);
        float sun = in_sun(part.view, v.at, n);
        if (part.glow.w > 0) {
            float3 baked = baked_light.Sample(baked_sampler, float3(v.light_uv, 0)).rgb * part.glow.rgb * v.glow_baked.y;
            color *= baked_on(part.view, v.at, n, sun, baked);
        } else color *= light_on(part.view, v.at, n, sun, 0);
        if (v.flags & FIGURE) color += rim_on(part.view, n, to_eye(part.view, v.at), sun);
    }
    color += (part.glow.w > 0 ? 0 : part.glow.rgb) + own;
    color = lerp(color, v.flash.rgb, v.flash.a);
    color = lerp(color, views[part.view].fog.rgb, fog_at(part.view, v.at));
#ifdef TOLD
    bool own_light = (v.flags & UNLIT) || (part.flags & PART_UNLIT);
    Told o;
    o.light = held(float4(color * v.color.a, v.color.a));
    o.about = float4(pack(unit(front ? v.normal : -v.normal)), (v.flags & FIGURE) ? 1 : 0, own_light ? 0 : 1 / (1 + v.glow_baked.x));
    return o;
#else
    return held(float4(color * v.color.a, v.color.a));
#endif
}
#endif
