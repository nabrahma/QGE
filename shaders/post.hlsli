#include "held.hlsli"
// Passes over the whole picture. A texture may be larger than the part in use, so every read is held inside that part.
struct Constants {
    float2 to_source;                                        // a pixel of the target to uv in the source
    float2 texel, limit;                                     // of the source: one texel, and the uv of the last one's middle
    float  a, b;                                             // what each pass says
    float4 c, d, e;
};
[[vk::binding(0, 2)]] Texture2DArray source;
[[vk::binding(0, 2)]] SamplerState   source_sampler;
[[vk::binding(0, 3)]] cbuffer FragmentConstants { Constants k; };

float4 vs_main(uint corner : SV_VertexID) : SV_Position { return float4(float2(corner & 1, corner >> 1) * 2 - 1, 0, 1); }

// Nothing but numbers is ever written, so what is none here was too much light on one pixel.
float3 read(float2 uv) { return held(source.SampleLevel(source_sampler, float3(clamp(uv, k.texel * 0.5, k.limit), 0), 0).rgb, MOST_LIGHT); }
