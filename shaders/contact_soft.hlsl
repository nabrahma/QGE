// The mean of 4 x 4 pixels of contact.hlsl, of those that lie on the same surface.
#define TEXTURES 3
#include "around.hlsli"
float4 fs_main(float4 pixel : SV_Position) : SV_Target0 {
    float2 cell = floor(pixel.xy), at = cell * 2 + 0.5;
    float d = depth_at(at);
    if (d >= 1) return 1;
    float3 p = seen(at, d), n = facing(told_at(at).rg);
    float sum = 0, all = 0, near = 0.02 + 0.01 * p.z * views[k.view].lens.y;
    for (int y = -2; y < 2; y++) for (int x = -2; x < 2; x++) {
        float2 other = clamp(cell + float2(x, y), 0, k.half_size - 1), there = other * 2 + 0.5;
        float weight = 1e-4 + saturate(1 - abs(dot(seen(there, depth_at(there)) - p, n)) / near);
        sum += weight * contact.SampleLevel(contact_sampler, float3((other + 0.5) * k.half_one, 0), 0).r;
        all += weight;
    }
    return float4((sum / all).xxx, 1);
}
