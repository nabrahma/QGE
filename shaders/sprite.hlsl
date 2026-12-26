// Images that stand in the room and face the camera, or lie on the ground.
#define TEXTURES 4
#define SHADOW_MAP 1
#define LAMP_MAP 2
#include "world.hlsli"
[[vk::binding(0, 2)]] Texture2DArray image;
[[vk::binding(0, 2)]] SamplerState   image_sampler;

struct Sheet { uint view, square; float2 size; };            // size of the image in texels; square: they stay so
[[vk::binding(0, 1)]] cbuffer VertexSheet { Sheet v_sheet; };
[[vk::binding(0, 3)]] cbuffer FragmentSheet { Sheet sheet; };

struct Varying {
    float4 position : SV_Position;
    [[vk::location(0)]] float3 at : TEXCOORD0;               // where light meets it
    [[vk::location(1)]] float2 uv : TEXCOORD1;
    [[vk::location(2)]] float across : TEXCOORD2;            // -1 at its left edge, 1 at the right one
    [[vk::location(3)]] nointerpolation float4 part : TEXCOORD3;
    [[vk::location(4)]] nointerpolation float4 tint : TEXCOORD4;
    [[vk::location(5)]] nointerpolation float4 flash : TEXCOORD5;
    [[vk::location(6)]] nointerpolation uint flags : TEXCOORD6;
    [[vk::location(7)]] nointerpolation float3 foot : TEXCOORD7;
    [[vk::location(8)]] nointerpolation float glow : TEXCOORD8;
};

Varying vs_main(uint corner : SV_VertexID, uint index : SV_InstanceID) {
    Item item = v_items[index];
    float2 c = float2(corner & 1, corner >> 1);
    bool lying = item.flags & LYING;
    float3 foot = item.row2.xyz, offset = item.row0.xyz * (c.x - 0.5) + item.row1.xyz * (lying ? c.y - 0.5 : c.y), at = foot + offset;
    Varying o;
    if (lying) {
        o.at = at;
        o.position = to_clip(v_sheet.view, lift(v_sheet.view, at, 0.01));
    } else {
        // Drawn parallel to the screen, but with the depth of a thing that stands: where the same ray meets a nearly upright plane
        // through its foot, see sprite_edges in list.c. For light it is quite upright.
        o.at = foot + v_views[v_sheet.view].right.xyz * dot(offset, v_views[v_sheet.view].right.xyz) + float3(0, dot(offset, v_views[v_sheet.view].up.xyz), 0);
        o.position = to_clip(v_sheet.view, at);
        float3 forward = v_views[v_sheet.view].forward.xyz, ray = v_views[v_sheet.view].eye.w > 0 ? forward : unit(at - v_views[v_sheet.view].eye.xyz);
        float3 plane = forward * float3(9, 1, 9);
        float4 standing = to_clip(v_sheet.view, at + ray * (dot(foot - at, plane) / max(dot(ray, plane), 1e-3)));
        o.position.z = standing.z / standing.w * o.position.w;
    }
    o.uv = lerp(item.part.xy, item.part.zw, float2(c.x, 1 - c.y));
    o.across = c.x * 2 - 1;
    o.part = item.part;
    o.tint = item.tint;
    o.flash = item.flash;
    o.flags = item.flags;
    o.glow = item.glow;
    o.foot = item.row2.xyz;
    return o;
}

float4 fs_main(Varying v) : SV_Target0 {
    // Never past the middle of the outer texels, or the next frame of a sheet would bleed in.
    float2 inset = 0.5 / sheet.size, low = min(v.part.xy, v.part.zw) + inset, high = max(v.part.xy, v.part.zw) - inset;
    float2 uv = clamp(sheet.square ? squared(v.uv, sheet.size) : v.uv, low, high);
    float4 texel = image.SampleGrad(image_sampler, float3(uv, 0), ddx(v.uv), ddy(v.uv));
    float4 color = float4(texel.rgb * v.tint.rgb, texel.a);
    if (color.a < 1.0 / 255) discard;                        // it writes depth, so empty parts must not
    float3 own = color.rgb * v.glow;
    if (!(v.flags & UNLIT)) {
        float3 n = float3(0, 1, 0), at = v.at, eye = to_eye(sheet.view, v.at);
        float sun;
        if (v.flags & LYING) {
            sun = in_sun(sheet.view, at, n);
        } else {
            // As if it were a little round: the side towards a lamp is brighter.
            float3 facing = normalize(float3(-views[sheet.view].forward.x, 0, -views[sheet.view].forward.z) + float3(0, 1e-4, 0));
            n = v.flags & FLAT ? normalize(facing + float3(0, 0.35, 0)) : normalize(views[sheet.view].right.xyz * v.across * 0.6 + facing * 0.7 + float3(0, 0.5, 0));
            // Its own shadow comes from a copy that is turned to the sun, so look from just in front of that.
            float2 way = views[sheet.view].sun_way.xz;
            way = dot(way, way) > 1e-6 ? normalize(way) : float2(0, 1);
            float3 before = at + float3(way.x, 0, way.y) * (0.15 - dot((at - v.foot).xz, way));
            before.y = max(before.y, v.foot.y + 0.02);       // the corner of a leaning one is below the ground, where it is dark
            sun = in_sun(sheet.view, before, views[sheet.view].sun_way.xyz);
        }
        color.rgb *= light_on(sheet.view, at, n, sun, float4(v.foot, (v.flags & LYING) ? 0 : 1));
        if (v.flags & FIGURE) color.rgb += rim_on(sheet.view, n, eye, sun) * color.a;
    }
    color.rgb += own;
    color.rgb = lerp(color.rgb, v.flash.rgb * color.a, v.flash.a);
    float fog = fog_at(sheet.view, v.at);
    if (v.flags & SHINE) return held(float4(color.rgb * (1 - fog) * v.tint.a, 0));          // alpha 0 adds; fog swallows light, it does not become light
    color.rgb = lerp(color.rgb, views[sheet.view].fog.rgb * color.a, fog);
    return held(color * v.tint.a);
}
