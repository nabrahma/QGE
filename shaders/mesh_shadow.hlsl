// Models as the sun sees them: only their depth.
#include "world.hlsli"
[[vk::binding(2, 0)]] StructuredBuffer<float4> joints;
[[vk::binding(3, 0)]] ByteAddressBuffer corners;
[[vk::binding(0, 2)]] Texture2DArray image;
[[vk::binding(0, 2)]] SamplerState   image_sampler;
struct Part { uint view, flags; float2 square; float4 color, glow; };
[[vk::binding(0, 1)]] cbuffer VertexPart { Part v_part; };
[[vk::binding(0, 3)]] cbuffer FragmentPart { Part part; };
#include "skin.hlsli"

struct Varying { float4 position : SV_Position; [[vk::location(0)]] float2 uv : TEXCOORD0; };

Varying vs_main(uint index : SV_VertexID, uint copy : SV_InstanceID) {
    Corner c = corner_at(index, v_items[copy]);
    float4 q = float4(c.at, 1);
    float2 uv = float2(dot(v_views[v_part.view].sun_clip[0], q), dot(v_views[v_part.view].sun_clip[1], q));
    Varying o;
    o.position = float4(uv.x * 2 - 1, 1 - uv.y * 2, dot(v_views[v_part.view].sun_clip[2], q), 1);
    o.uv = c.uv;
    return o;
}

void fs_main(Varying v) {
    float2 uv = part.square.x > 0 ? squared(v.uv, part.square) : v.uv;
    if ((part.flags & 1) && image.SampleGrad(image_sampler, float3(uv, 0), ddx(v.uv), ddy(v.uv)).a < 0.5) discard;
}
