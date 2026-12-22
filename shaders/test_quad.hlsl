// Plain coloured quads for src/gpu/gpu_test.c. One 32-byte instance each, pulled from a buffer.
struct Quad { float4 rect; uint color; uint pad0, pad1, pad2; };
[[vk::binding(0, 0)]] StructuredBuffer<Quad> quads;
[[vk::binding(0, 1)]] cbuffer Frame { float2 pixel; float2 pad; };     // pixel: 2 / the target's size

struct Varying { float4 position : SV_Position; [[vk::location(0)]] nointerpolation float4 color : TEXCOORD0; };

Varying vs_main(uint corner : SV_VertexID, uint index : SV_InstanceID) {
    Quad q = quads[index];
    float2 px = q.rect.xy + float2(corner & 1, corner >> 1) * q.rect.zw;
    float4 color = float4(q.color & 255, (q.color >> 8) & 255, (q.color >> 16) & 255, q.color >> 24) / 255.0;
    Varying o;
    o.position = float4(px.x * pixel.x - 1, 1 - px.y * pixel.y, 0, 1);
    o.color = float4(color.rgb * color.a, color.a);                    // premultiplied
    return o;
}

float4 fs_main(Varying v) : SV_Target0 { return v.color; }
