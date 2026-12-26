// Sparks and smoke: soft round spots that face the camera, drawn out along their tail. They light nothing and nothing lights them.
// spark_image.hlsl defines PAINTED: a picture instead of the spot.
#include "world.hlsli"
#ifdef PAINTED
[[vk::binding(0, 2)]] Texture2DArray image;
[[vk::binding(0, 2)]] SamplerState   image_sampler;
#endif
struct Spark { float4 at_size, tail_glow; uint color; float cover, turn, pad0; float4 part; };
[[vk::binding(1, 0)]] StructuredBuffer<Spark> sparks;
struct Constants { uint view, pad0, pad1, pad2; };
[[vk::binding(0, 1)]] cbuffer VertexConstants { Constants v_c; };
[[vk::binding(0, 3)]] cbuffer FragmentConstants { Constants c; };

struct Varying {
    float4 position : SV_Position;
    [[vk::location(0)]] float2 local : TEXCOORD0;            // in radii, along and across the tail
    [[vk::location(1)]] float3 at : TEXCOORD1;
    [[vk::location(2)]] nointerpolation float4 color : TEXCOORD2;
    [[vk::location(3)]] nointerpolation float2 length_cover : TEXCOORD3;   // of the straight part, in radii
#ifdef PAINTED
    [[vk::location(4)]] float2 uv : TEXCOORD4;
#endif
};

float3 light_of(uint color) {
    float3 v = float3(color & 255, (color >> 8) & 255, (color >> 16) & 255) / 255.0;
    return lerp(v / 12.92, pow((v + 0.055) / 1.055, 2.4), step(0.04045, v));
}

Varying vs_main(uint corner : SV_VertexID, uint index : SV_InstanceID) {
    Spark s = sparks[index];
    float2 k = float2(corner & 1, corner >> 1) * 2 - 1;
    float radius = max(s.at_size.w * 0.5, 1e-4);
    float3 right = v_views[v_c.view].right.xyz, up = v_views[v_c.view].up.xyz, tail = s.tail_glow.xyz;
    float2 flat_tail = float2(dot(tail, right), dot(tail, up));      // as the camera sees it
    float reach = length(flat_tail);
    float2 along = reach > 1e-5 ? flat_tail / reach : float2(cos(s.turn), sin(s.turn)), side = float2(-along.y, along.x);
    float2 at = side * k.y * radius + along * (k.x > 0 ? reach + radius : -radius);
    Varying o;
    // The tail also leads away from or towards the camera; its end lies where the end of the real one is.
    o.at = s.at_size.xyz + right * at.x + up * at.y + v_views[v_c.view].forward.xyz * (k.x > 0 ? dot(tail, v_views[v_c.view].forward.xyz) : 0);
    o.position = to_clip(v_c.view, o.at);
    o.local = float2(k.x > 0 ? reach / radius + 1 : -1, k.y);
    float alpha = (s.color >> 24) / 255.0;
    o.color = held(float4(light_of(s.color) * s.tail_glow.w, alpha));     // before it fades out to its edge, or a very bright one gets larger
    o.length_cover = float2(reach / radius, s.cover);
#ifdef PAINTED
    o.uv = lerp(s.part.xy, s.part.zw, float2(corner & 1, 1 - (corner >> 1)));
#endif
    return o;
}

float4 fs_main(Varying v) : SV_Target0 {
#ifdef PAINTED
    float4 texel = image.Sample(image_sampler, float3(v.uv, 0)) * v.color.a;             // stored multiplied
    float fog = fog_at(c.view, v.at), solid = texel.a * v.length_cover.y;
    return held(float4(texel.rgb * v.color.rgb * (1 - fog) + views[c.view].fog.rgb * solid * fog, solid));
#else
    float2 d = float2(v.local.x - clamp(v.local.x, 0, v.length_cover.x), v.local.y);
    float t = saturate(1 - dot(d, d));
    // A spark that flies is brightest in front, where it is now.
    float fade = v.length_cover.x > 0 ? 1 - 0.85 * saturate(v.local.x / v.length_cover.x) : 1;
    float a = t * t * v.color.a * fade, away = 1 - fog_at(c.view, v.at);
    float3 color = v.color.rgb * a * away + views[c.view].fog.rgb * a * v.length_cover.y * (1 - away);
    return held(float4(color, a * v.length_cover.y));        // alpha 0 adds, alpha a covers
#endif
}
