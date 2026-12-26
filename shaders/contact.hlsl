// How much of the light from all sides reaches a point, by what stands around it: corners and the ground under things get darker.
// After "Practical Realtime Strategies for Accurate Indirect Occlusion" (Jimenez and others, 2016) with the bits of "Screen Space
// Indirect Lighting with Visibility Bitmask" (Therrien and others, 2023): what is thin, such as a staff, lets light through behind it.
// For two planes through the eye it walks to both sides. Each point it meets covers a part of the half circle over the surface, which
// is 32 bits here, so what is covered twice counts once.
#define TEXTURES 3
#include "around.hlsli"
static const float PI = 3.14159265;

uint covered(float from, float to) {                         // 0 to 1 along the half circle
    uint first = uint(saturate(from) * 32), count = uint(round(saturate(to - from) * 32));
    if (count == 0 || first > 31) return 0;
    return (count > 31 ? 0xFFFFFFFF : (1u << count) - 1) << first;
}

float4 fs_main(float4 pixel : SV_Position) : SV_Target0 {
    uint2 cell = uint2(pixel.xy);
    float2 at = float2(cell) * 2 + 0.5;
    float d = depth_at(at);
    if (d >= 1) return 1;
    float3 p = seen(at, d), n = facing(told_at(at).rg);
    bool level = views[k.view].eye.w > 0;
    float3 eye = level ? float3(0, 0, -1) : -normalize(p);
    p += n * 0.004 * p.z * views[k.view].lens.y;             // depth has steps: look from just above the surface
    float reach = k.reach * k.size.y / (2 * views[k.view].lens.y * (level ? 1 : p.z));       // in pixels
    if (reach < 2) return 1;
    // Sixteen turns and four steps in every square of 4 x 4 pixels. contact_soft.hlsl takes the mean of such a square, and nothing of it is left.
    float turn = (((cell.x + cell.y) & 3) * 4 + (cell.x & 3)) / 16.0, start = ((cell.y - cell.x) & 3) / 4.0 + 0.125;
    float open = 0, all = 0;
    for (int plane = 0; plane < 2; plane++) {
        float angle = (plane + turn) * PI / 2;
        float3 way = float3(cos(angle), sin(angle), 0), across = way - eye * dot(way, eye), axis = normalize(cross(across, eye));
        float3 flat_n = n - axis * dot(n, axis);             // the normal in this plane
        float share = length(flat_n);
        if (share < 1e-3) continue;
        float lean = (dot(across, flat_n) < 0 ? -1 : 1) * acos(clamp(dot(flat_n, eye) / share, -1, 1));
        uint bits = 0;
        for (int side = -1; side <= 1; side += 2) for (int step = 0; step < 4; step++) {
            float t = (step + start) / 4, far = max(t * t * reach, step + 1.5);
            float2 there = floor(at + side * far * float2(way.x, -way.y)) + 0.5;
            float3 to = seen(there, depth_at(there)) - p, behind = to - eye * k.thick;
            float length2 = dot(to, to);
            if (length2 > k.reach * k.reach || length2 < 1e-8) continue;
            float2 ends = float2(acos(clamp(dot(to, eye) / sqrt(length2), -1, 1)), acos(clamp(dot(behind, eye) / max(length(behind), 1e-4), -1, 1)));
            ends = 0.5 + 0.5 * sin(clamp(side * ends - lean, -PI / 2, PI / 2));                 // light from straight above counts most
            bits |= covered(min(ends.x, ends.y), max(ends.x, ends.y));
        }
        open += share * (1 - countbits(bits) / 32.0);
        all += share;
    }
    return float4((all > 0 ? open / all : 1).xxx, 1);
}
