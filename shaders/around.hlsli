// For the passes that look at the solid scene as a whole, after it was drawn: where the point under a pixel is, and which way it
// faces. Seen from the camera: x to the right, y up, z away from the eye, in metres.
#include "world.hlsli"
[[vk::binding(0, 2)]] Texture2DArray depth;
[[vk::binding(0, 2)]] SamplerState   depth_sampler;
[[vk::binding(1, 2)]] Texture2DArray told;                   // rg: the normal. b: 1 = a figure. a: how much of its light comes from outside
[[vk::binding(1, 2)]] SamplerState   told_sampler;
[[vk::binding(2, 2)]] Texture2DArray contact;                // r: how much light reaches the point, 1 = all. Half as large as the scene
[[vk::binding(2, 2)]] SamplerState   contact_sampler;
struct Around {                                              // AroundConstants in src/draw3d/draw3d.c
    uint   view;
    float  reach, amount, thick;                             // metres that contact looks around; how much of it is shown; how deep things are taken to be
    float2 size, one;                                        // the part of the scene in use, in pixels; 1 / the size of its texture
    float2 half_size, half_one;                              // the same of `contact`
    float  ink, ink_room, line_width, pad;                   // of figures, of everything else, in pixels
};
[[vk::binding(0, 1)]] cbuffer VertexAround { Around v_k; };
[[vk::binding(0, 3)]] cbuffer FragmentAround { Around k; };

float4 vs_main(uint corner : SV_VertexID) : SV_Position { return float4(float2(corner & 1, corner >> 1) * 2 - 1, 0, 1); }

float2 inside(float2 pixel) { return clamp(pixel, 0.5, k.size - 0.5); }
float depth_at(float2 pixel) { return depth.SampleLevel(depth_sampler, float3(inside(pixel) * k.one, 0), 0).r; }
float4 told_at(float2 pixel) { return told.SampleLevel(told_sampler, float3(inside(pixel) * k.one, 0), 0); }
float away(float d) {
    float4 lens = views[k.view].lens;
    return views[k.view].eye.w > 0 ? d * lens.z + lens.w : lens.z / (lens.w - d);
}
float3 seen(float2 pixel, float d) {
    float z = away(d);
    float2 at = (inside(pixel) / k.size * 2 - 1) * float2(1, -1) * views[k.view].lens.xy;
    return float3(views[k.view].eye.w > 0 ? at : at * z, z);
}
float3 facing(float2 packed) {                               // see `pack` in mesh.hlsli
    float2 e = packed * 2 - 1;
    float3 n = float3(e, 1 - abs(e.x) - abs(e.y));
    if (n.z < 0) n.xy = (1 - abs(n.yx)) * float2(n.x < 0 ? -1 : 1, n.y < 0 ? -1 : 1);
    n = normalize(n);
    return float3(dot(n, views[k.view].right.xyz), dot(n, views[k.view].up.xyz), dot(n, views[k.view].forward.xyz));
}
