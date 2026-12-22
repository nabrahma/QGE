// Instanced quads with vertex pulling. HLSL syntax, compiled with `glslc -x hlsl`.
// SDL3 GPU fixes the SPIR-V sets: vertex resources 0, vertex uniforms 1, fragment resources 2, fragment uniforms 3.
struct Inst { float4 rect; uint color; uint pad0, pad1, pad2; };   // 32 bytes, matches gpu_smoke.c
[[vk::binding(0, 0)]] StructuredBuffer<Inst> insts;
[[vk::binding(0, 1)]] cbuffer Frame { float2 inv_half_size; float2 pad; };

struct V2F { float4 pos : SV_Position; [[vk::location(0)]] nointerpolation float4 color : TEXCOORD0; };

V2F vs_main(uint vid : SV_VertexID, uint iid : SV_InstanceID) {
    Inst q = insts[iid];
    float2 corner = float2(vid & 1, (vid >> 1) & 1);               // 4-vertex triangle strip
    float2 px = q.rect.xy + corner * q.rect.zw;
    V2F o;
    o.pos = float4(px.x * inv_half_size.x - 1, 1 - px.y * inv_half_size.y, 0, 1);
    float4 c = float4(q.color & 255, (q.color >> 8) & 255, (q.color >> 16) & 255, q.color >> 24) / 255.0;
    o.color = float4(c.rgb * c.a, c.a);                            // premultiplied
    return o;
}
float4 fs_main(V2F i) : SV_Target0 { return i.color; }
