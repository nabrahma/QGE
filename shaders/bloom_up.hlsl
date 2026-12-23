// Added to the next larger step: a 3x3 tent, weights 1 2 1.
#include "post.hlsli"
float4 fs_main(float4 pixel : SV_Position) : SV_Target0 {
    float2 uv = pixel.xy * k.to_source, t = k.texel;
    float3 sum = read(uv) * 4;
    sum += (read(uv + t * float2(-1, 0)) + read(uv + t * float2(1, 0)) + read(uv + t * float2(0, -1)) + read(uv + t * float2(0, 1))) * 2;
    sum += read(uv + t * float2(-1, -1)) + read(uv + t * float2(1, -1)) + read(uv + t * float2(-1, 1)) + read(uv + t * float2(1, 1));
    return float4(held(sum / 16, MOST_LIGHT), 0);
}
