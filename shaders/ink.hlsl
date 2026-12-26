// Darkens the solid scene: where things touch, by contact.hlsl, and with lines around them, as if drawn with a pen. A line lies
// outside of what it surrounds, on whatever is behind that, so it never eats into a small figure.
#define TEXTURES 3
#include "around.hlsli"
static const float2 RING[8] = {float2(1, 0), float2(0.7071, 0.7071), float2(0, 1), float2(-0.7071, 0.7071), float2(-1, 0), float2(-0.7071, -0.7071), float2(0, -1), float2(0.7071, -0.7071)};

float4 fs_main(float4 pixel : SV_Position) : SV_Target0 {
    float2 at = pixel.xy;
    float d = depth_at(at);
    bool nothing = d >= 1;
    float4 here = told_at(at);
    float3 p = seen(at, d), n = nothing ? float3(0, 0, -1) : facing(here.rg);
    float left = 1, fog = 0;
    if (!nothing) {
        float3 world = views[k.view].eye.xyz + views[k.view].right.xyz * p.x + views[k.view].up.xyz * p.y + views[k.view].forward.xyz * p.z;
        fog = fog_at(k.view, world);
    }
    if (k.amount > 0 && !nothing) {
        // From half the size: the four nearest, those of the same surface.
        float2 cell = (at - 0.5) * 0.5, low = floor(cell), part = cell - low;
        float sum = 0, all = 0, near = 0.02 + 0.01 * p.z * views[k.view].lens.y;
        for (int i = 0; i < 4; i++) {
            float2 corner = float2(i & 1, i >> 1), other = clamp(low + corner, 0, k.half_size - 1), there = other * 2 + 0.5;
            float2 share = lerp(1 - part, part, corner);
            float weight = (share.x * share.y + 1e-3) * (1e-3 + saturate(1 - abs(dot(seen(there, depth_at(there)) - p, n)) / near));
            sum += weight * contact.SampleLevel(contact_sampler, float3((other + 0.5) * k.half_one, 0), 0).r;
            all += weight;
        }
        // Light that bounces between the surfaces: the fit of the paper for a colour that gives back a quarter, as stone and wood do.
        float open = saturate(sum / all), more = max(open, ((0.1777 * open - 0.5571) * open + 1.3791) * open);
        left = 1 - k.amount * here.a * (1 - more) * (1 - fog);
    }
    if (k.ink > 0 || k.ink_room > 0) {
        float figures = 0, others = 0, gap = 0.05 + 0.004 * p.z * views[k.view].lens.y;
        for (int i = 0; i < 8; i++) {
            float2 there = at + RING[i] * k.line_width;
            float od = depth_at(there);
            if (od >= d) continue;                           // only what stands in front has a line here
            float3 to = seen(there, od) - p;
            if (!nothing && abs(dot(to, n)) < gap) continue; // the same surface, going on
            if (told_at(there).b > 0.5) figures++;
            else others++;
        }
        left *= 1 - max(k.ink * saturate(figures * 0.4), k.ink_room * saturate(others * 0.4)) * (1 - fog);
    }
    return float4(left.xxx, 1);
}
