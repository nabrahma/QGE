// Standing sprites as the sun sees them: turned to the sun, so that the shadow has the whole shape.
#include "world.hlsli"
[[vk::binding(0, 2)]] Texture2DArray image;
[[vk::binding(0, 2)]] SamplerState   image_sampler;
struct Sheet { uint view, pad0; float2 size; };
[[vk::binding(0, 1)]] cbuffer VertexSheet { Sheet v_sheet; };

struct Varying { float4 position : SV_Position; [[vk::location(0)]] float2 uv : TEXCOORD0; };

Varying vs_main(uint corner : SV_VertexID, uint index : SV_InstanceID) {
    Item item = v_items[index];
    float2 c = float2(corner & 1, corner >> 1);
    float2 way = v_views[v_sheet.view].sun_way.xz;
    way = dot(way, way) > 1e-6 ? normalize(way) : float2(0, 1);
    float3 right = float3(way.y, 0, -way.x);                 // the sun sees it from the front, or it would be a mirror image
    if (dot(right, v_views[v_sheet.view].right.xyz) < 0) right = -right;
    float4 q = float4(item.row2.xyz + right * (c.x - 0.5) * item.row0.w + float3(0, c.y * item.row1.w, 0), 1);
    float2 uv = float2(dot(v_views[v_sheet.view].sun_clip[0], q), dot(v_views[v_sheet.view].sun_clip[1], q));
    Varying o;
    o.position = float4(uv.x * 2 - 1, 1 - uv.y * 2, dot(v_views[v_sheet.view].sun_clip[2], q), 1);
    o.uv = lerp(item.part.xy, item.part.zw, float2(c.x, 1 - c.y));
    return o;
}

void fs_main(Varying v) { if (image.SampleLevel(image_sampler, float3(v.uv, 0), 0).a < 0.5) discard; }
