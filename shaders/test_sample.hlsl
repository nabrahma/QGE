// Samplers and smaller levels, for src/gpu/gpu_test.c: red, green and blue from a picture, alpha from comparing with a depth texture.
struct Ask { float2 uv; float level, depth; float2 step, pad; };
[[vk::binding(0, 2)]] Texture2DArray picture;
[[vk::binding(0, 2)]] SamplerState   picture_sampler;
[[vk::binding(1, 2)]] Texture2DArray depth;
[[vk::binding(1, 2)]] SamplerComparisonState depth_sampler;
[[vk::binding(0, 3)]] cbuffer Constants { Ask ask; };

float4 vs_main(uint corner : SV_VertexID) : SV_Position { return float4(float2(corner & 1, corner >> 1) * 2 - 1, 0, 1); }

float4 fs_main(float4 pixel : SV_Position) : SV_Target0 {
    float2 uv = ask.uv + floor(pixel.xy) * ask.step;
    float3 color = picture.SampleLevel(picture_sampler, float3(uv, 0), ask.level).rgb;
    return float4(color, depth.SampleCmpLevelZero(depth_sampler, float3(uv, 0), ask.depth));
}
