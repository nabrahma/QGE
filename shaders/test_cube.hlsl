// Triangles with a place in clip space and a colour that may be brighter than 1, for src/gpu/gpu_test.c.
struct Corner { float4 position, color; };
[[vk::binding(0, 0)]] StructuredBuffer<Corner> corners;

struct Varying { float4 position : SV_Position; [[vk::location(0)]] float4 color : TEXCOORD0; };

Varying vs_main(uint vertex : SV_VertexID, uint copy : SV_InstanceID) {
    Corner c = corners[vertex];
    Varying o;
    o.position = c.position + float4(copy, 0, 0, 0);        // copies stand one apart
    o.color = c.color;
    return o;
}

float4 fs_main(Varying v) : SV_Target0 { return v.color; }
