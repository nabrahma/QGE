// What a blade or a shot leaves in the air: a strip of small pieces, each drawn as four corners. Nothing lights it.
#define TEXTURES 0
#include "world.hlsli"
struct Band { float4 at_back, to_back, at2_glow, to2_cover; uint color, blade, pad0, pad1; };
[[vk::binding(1, 0)]] StructuredBuffer<Band> bands;
struct Constants { uint view, pad0, pad1, pad2; };
[[vk::binding(0, 1)]] cbuffer VertexConstants { Constants v_c; };
[[vk::binding(0, 3)]] cbuffer FragmentConstants { Constants c; };

struct Varying {
    float4 position : SV_Position;
    [[vk::location(0)]] float2 local : TEXCOORD0;            // how far back, and across: 0 to 1
    [[vk::location(1)]] float3 at : TEXCOORD1;
    [[vk::location(2)]] nointerpolation float4 color : TEXCOORD2;
    [[vk::location(3)]] nointerpolation float2 cover_blade : TEXCOORD3;
};

float3 light_of(uint color) {
    float3 v = float3(color & 255, (color >> 8) & 255, (color >> 16) & 255) / 255.0;
    return lerp(v / 12.92, pow((v + 0.055) / 1.055, 2.4), step(0.04045, v));
}

Varying vs_main(uint corner : SV_VertexID, uint index : SV_InstanceID) {
    Band b = bands[index];
    bool older = corner & 1, across = corner >> 1;
    Varying o;
    o.at = older ? (across ? b.to2_cover.xyz : b.at2_glow.xyz) : across ? b.to_back.xyz : b.at_back.xyz;
    o.position = to_clip(v_c.view, o.at);
    o.local = float2(older ? b.to_back.w : b.at_back.w, across);
    o.color = held(float4(light_of(b.color) * b.at2_glow.w, (b.color >> 24) / 255.0));
    o.cover_blade = float2(b.to2_cover.w, b.blade);
    return o;
}

float4 fs_main(Varying v) : SV_Target0 {
    float left = 1 - v.local.x, middle = 1 - abs(v.local.y * 2 - 1);
    // A blade is brightest at its tip, and the edge itself is soft. The other kind is brightest along its middle.
    float across = v.cover_blade.y > 0.5 ? v.local.y * v.local.y * saturate((1 - v.local.y) * 12) : middle * middle * (3 - 2 * middle);
    float a = left * left * across * v.color.a, away = 1 - fog_at(c.view, v.at);
    float3 color = v.color.rgb * a * away + views[c.view].fog.rgb * a * v.cover_blade.x * (1 - away);
    return held(float4(color, a * v.cover_blade.x));         // alpha 0 adds, alpha a covers
}
