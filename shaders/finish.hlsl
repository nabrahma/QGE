// From light to the colours of the screen: glow, exposure, darker corners, the tone curve, sRGB.
// a: exposure, b: how much glow. c: how dark the corners get, 1 / the target's size, 1 / the number of steps in the glow.
// d: a pixel to uv in the glow, and the uv of its last texel's middle. e.x: 1 = smooth the stairs along edges.
// e.yzw, f.xyz: what dark and bright parts are multiplied with. f.w: contrast, g.x: how strong the colours are.
#include "post.hlsli"
[[vk::binding(1, 2)]] Texture2DArray glow;
[[vk::binding(1, 2)]] SamplerState   glow_sampler;

// Khronos PBR Neutral: up to 0.76 a colour stays what it is, above that it is pressed together and slowly loses its colour.
float3 tone(float3 color) {
    const float start = 0.8 - 0.04, fade = 0.15;
    float low = min(color.r, min(color.g, color.b));
    color -= low < 0.08 ? low - 6.25 * low * low : 0.04;
    float peak = max(color.r, max(color.g, color.b));
    if (peak < start) return color;
    float d = 1 - start, pressed = 1 - d * d / (peak + d - start);
    color *= pressed / peak;
    return lerp(color, pressed.xxx, 1 - 1 / (fade * (peak - pressed) + 1));
}

static float3 glow_here;
static float  bright_here;
float3 shown(float2 uv) { return saturate(tone(max(lerp(min(read(uv), MOST_LIGHT), glow_here, k.b) * bright_here, 0))); }
float luma(float3 color) { return sqrt(dot(color, float3(0.3, 0.59, 0.11))); }         // about as the eye sees it
float luma_at(float2 uv) { return luma(shown(uv)); }

// Smooths stairs after the idea of FXAA (Timothy Lottes, 2009): find out which way the edge runs, walk along it in both directions
// to the ends of this step, and mix in the row across the edge by how close the nearer end is.
float3 smoothed(float2 uv) {
    float2 t = k.texel;
    float3 color = shown(uv);
    float m = luma(color), n = luma_at(uv - float2(0, t.y)), s = luma_at(uv + float2(0, t.y)), w = luma_at(uv - float2(t.x, 0)), e = luma_at(uv + float2(t.x, 0));
    float high = max(m, max(max(n, s), max(w, e))), low = min(m, min(min(n, s), min(w, e))), range = high - low;
    if (range < max(0.035, high * 0.11)) return color;
    float nw = luma_at(uv - t), se = luma_at(uv + t), ne = luma_at(uv + float2(t.x, -t.y)), sw = luma_at(uv + float2(-t.x, t.y));
    float flat_edge = abs(nw + sw - 2 * w) + 2 * abs(n + s - 2 * m) + abs(ne + se - 2 * e);
    float steep_edge = abs(nw + ne - 2 * n) + 2 * abs(w + e - 2 * m) + abs(sw + se - 2 * s);
    bool level = flat_edge >= steep_edge;                                // the edge runs from left to right
    float before = level ? n : w, after = level ? s : e;
    bool towards_before = abs(before - m) >= abs(after - m);
    float2 across = level ? float2(0, t.y) : float2(t.x, 0), along = level ? float2(t.x, 0) : float2(0, t.y);
    if (towards_before) across = -across;
    float other = towards_before ? before : after, middle = (m + other) * 0.5, step_size = abs(m - other) * 0.25;
    float far_a = 0, far_b = 0, end_a = 0, end_b = 0;
    static const float WALK[7] = {1, 1, 1, 1.5, 2, 3, 6};
    // The step ends where the two rows together are no longer half and half. Both are read as they will be seen: next to a flame, light
    // itself would be a bad measure.
    [loop] for (int i = 0; i < 7; i++) {
        far_a += WALK[i];
        end_a = (luma_at(uv - along * far_a) + luma_at(uv + across - along * far_a)) * 0.5 - middle;
        if (abs(end_a) >= step_size) break;
    }
    [loop] for (int j = 0; j < 7; j++) {
        far_b += WALK[j];
        end_b = (luma_at(uv + along * far_b) + luma_at(uv + across + along * far_b)) * 0.5 - middle;
        if (abs(end_b) >= step_size) break;
    }
    float nearer = min(far_a, far_b), end = far_a < far_b ? end_a : end_b;
    float shift = (end < 0) == (m - middle < 0) ? 0 : 0.5 - nearer / (far_a + far_b);          // only the row that sticks out moves
    // Single bright or dark pixels have no edge to walk along; they mix with their neighbours a little.
    float around = (2 * (n + s + w + e) + nw + ne + sw + se) / 12, alone = smoothstep(0, 1, saturate(abs(around - m) / range));
    shift = max(shift, alone * alone * 0.5);
    return lerp(color, shown(uv + across), shift);
}

float4 fs_main(float4 pixel : SV_Position) : SV_Target0 {
    float2 uv = pixel.xy * k.to_source, from_middle = pixel.xy * k.c.yz * 2 - 1;
    glow_here = k.b > 0 ? glow.SampleLevel(glow_sampler, float3(min(pixel.xy * k.d.xy, k.d.zw), 0), 0).rgb * k.c.w : 0;
    bright_here = k.a * (1 - k.c.x * smoothstep(0.5, 2.0, dot(from_middle, from_middle)));
    float3 color = k.e.x > 0 ? smoothed(uv) : shown(uv);
    color = lerp(color * 12.92, 1.055 * pow(max(color, 1e-6), 1 / 2.4) - 0.055, step(0.0031308, color));
    // The mood, last of all and on what the eye sees, so that the numbers mean the same in a dark room and in the sun.
    if (any(k.e.yzw != 1) || any(k.f != 1) || k.g.x != 1) {
        float bright = dot(color, float3(0.2126, 0.7152, 0.0722));
        color = lerp(bright.xxx, color, k.g.x);
        color = (color - 0.45) * k.f.w + 0.45;
        color = saturate(color * lerp(k.e.yzw, k.f.xyz, smoothstep(0, 1, bright)));
    }
    // Half a step of noise: 256 shades are too few for a dark, foggy wall.
    float noise = frac(52.9829189 * frac(dot(pixel.xy, float2(0.06711056, 0.00583715)))) - 0.5;
    return float4(color + noise / 255, 1);
}
