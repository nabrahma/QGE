// Half the size: thirteen reads in five overlapping squares, so that a small bright spot does not flicker when it moves.
#include "post.hlsli"
float4 fs_main(float4 pixel : SV_Position) : SV_Target0 {
    float2 uv = pixel.xy * k.to_source, t = k.texel;
    float3 middle = read(uv);
    float3 inner = read(uv + t * float2(-1, -1)) + read(uv + t * float2(1, -1)) + read(uv + t * float2(-1, 1)) + read(uv + t * float2(1, 1));
    float3 sides = read(uv + t * float2(-2, 0)) + read(uv + t * float2(2, 0)) + read(uv + t * float2(0, -2)) + read(uv + t * float2(0, 2));
    float3 corners = read(uv + t * float2(-2, -2)) + read(uv + t * float2(2, -2)) + read(uv + t * float2(-2, 2)) + read(uv + t * float2(2, 2));
    // The inner square counts half, the four outer ones an eighth each. They share the middle and the sides.
    // Only numbers were written, so what is none here was too much light on one pixel.
    return float4(held(inner * 0.125 + middle * 0.125 + sides * 0.0625 + corners * 0.03125, MOST_LIGHT), 1);
}
