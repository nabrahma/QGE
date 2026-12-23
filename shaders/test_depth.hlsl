// test_cube.hlsl for a pass that has only depth: a colour that nobody takes is a warning of Vulkan's.
struct Corner { float4 position, color; };
[[vk::binding(0, 0)]] StructuredBuffer<Corner> corners;
float4 vs_main(uint vertex : SV_VertexID) : SV_Position { return corners[vertex].position; }
void fs_main() {}
