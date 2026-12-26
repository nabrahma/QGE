// The picture that a spotlight throws, into its square of all such pictures. Eight bits are enough for the root of light.
[[vk::binding(0, 2)]] Texture2DArray source;
[[vk::binding(0, 2)]] SamplerState   smooth;
struct Varying { float4 position : SV_Position; [[vk::location(0)]] float2 uv : TEXCOORD0; };
Varying vs_main(uint corner : SV_VertexID) {
    float2 at = float2(corner & 1, corner >> 1);
    Varying o;
    o.position = float4(at.x * 2 - 1, 1 - at.y * 2, 0, 1);
    o.uv = at;
    return o;
}
float4 fs_main(Varying v) : SV_Target0 { return float4(sqrt(saturate(source.Sample(smooth, float3(v.uv, 0)).rgb)), 1); }     // its colours are multiplied with alpha already
