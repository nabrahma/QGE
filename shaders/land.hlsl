// The land of a side room, from a picture of distances to its border: see src/draw3d/land.c.
#define TEXTURES 6
#define SHADOW_MAP 1
#define LAMP_MAP 2
#include "world.hlsli"
[[vk::binding(0, 2)]] Texture2DArray field;                              // distances: of the land and of its platforms, and both once more for what is near
[[vk::binding(0, 2)]] SamplerState   field_sampler;
[[vk::binding(4, 2)]] Texture2DArray edge_image;                         // three rows: floors, walls, ceilings
[[vk::binding(4, 2)]] SamplerState   edge_sampler;
[[vk::binding(5, 2)]] Texture2DArray fill_image;
[[vk::binding(5, 2)]] SamplerState   fill_sampler;
struct Land { float3 at; uint view; float2 size; float per, light; float4 color, deep; float round, rough, edge_size, fill_size; float2 edge, squares; };      // squares: 1 = those of the edge stay so. How many of the land are a metre, or 0
[[vk::binding(0, 1)]] cbuffer VertexLand { Land v_land; };
[[vk::binding(0, 3)]] cbuffer FragmentLand { Land land; };
static const float FAR = 3, FINE = 0.5, FIELD = 2048, BEYOND = 64;       // BEYOND: metres that the border goes on outside of the frame

struct Varying {
    float4 position : SV_Position;
    [[vk::location(0)]] float3 at : TEXCOORD0;
};

Varying vs_main(uint corner : SV_VertexID) {
    float2 c = float2(corner & 1, corner >> 1);
    Varying o;
    o.at = v_land.at + float3(lerp(-BEYOND, v_land.size + BEYOND, c), 0);
    o.position = to_clip(v_land.view, o.at);
    float4 behind = to_clip(v_land.view, o.at - float3(0, 0, 0.03));     // whoever stands on the same wall is in front of it
    o.position.z = behind.z / behind.w * o.position.w;
    return o;
}

// Metres to the border, below 0 inside: x the land, y its platforms.
float2 away(float2 p) {
    float2 t = clamp(p * land.per, 0.5, land.size * land.per - 0.5);
    float4 s = field.SampleLevel(field_sampler, float3(t / FIELD, land.view), 0) - 0.5;
    float2 coarse = s.xy * 2 * FAR, fine = s.zw * 2 * FINE;
    return lerp(coarse, fine, saturate((FINE * 0.9 - abs(coarse)) * 10));
}

float chance(float2 p) {
    uint2 k = uint2(int2(floor(p)) + 65536);
    uint n = k.x * 1597334677u ^ k.y * 3812015801u;
    n = (n ^ n >> 15) * 2246822519u;
    return float((n ^ n >> 13) & 65535) / 65535;
}
float noise(float2 p) {
    float2 f = frac(p), s = f * f * (3 - 2 * f);
    return lerp(lerp(chance(p), chance(p + float2(1, 0)), s.x), lerp(chance(p + float2(0, 1)), chance(p + 1), s.x), s.y);
}

// Averaged around a point a corner gets round, and a straight line stays where it is.
float border(float2 p) {
    float r = land.round * 0.7;
    float2 bent = p;
    if (land.rough > 0) bent += ((float2(noise(p * 1.3), noise(p * 1.3 + 71)) - 0.5) * 1.4 + (float2(noise(p * 4.7), noise(p * 4.7 + 37)) - 0.5) * 0.6) * land.rough;
    float d = away(bent).x;
    if (r > 0) d = (d * 2 + away(bent + float2(r, r)).x + away(bent + float2(-r, r)).x + away(bent + float2(r, -r)).x + away(bent - r).x + away(bent + float2(r, 0)).x + away(bent - float2(r, 0)).x + away(bent + float2(0, r)).x + away(bent - float2(0, r)).x) / 10;
    return min(d, away(p).y);
}

// The band along the border. `deep`: 0 at its outer side, 1 at its inner one.
float4 band(float along, float deep, float row, float2 dx, float2 dy) {
    if (deep <= 0 || deep >= 1) return 0;
    float third = land.edge.y / 3, inset = 0.5 / third;
    float2 uv = float2(along * third / land.edge.x, (row + clamp(deep, inset, 1 - inset)) / 3);
    if (land.squares.x > 0) uv = squared(uv, land.edge);
    float scale = 1 / land.edge_size;
    return edge_image.SampleGrad(edge_sampler, float3(uv, 0), float2(length(dx) * third / land.edge.x, 0) * scale, float2(0, length(dy) / 3) * scale);
}

float4 fs_main(Varying v) : SV_Target0 {
    float2 p = v.at.xy - land.at.xy, dx = ddx(p), dy = ddy(p);
    if (land.squares.y > 0) p = squared(p / land.size, land.size * land.squares.y) * land.size;      // pixel art: its slopes and corners are made of the same squares as its images
    float2 about = away(p);
    float quick = min(about.x, about.y), reach = min(land.round + land.rough * 2 + land.edge_size + 0.3, FAR - 0.1);
    if (quick > reach) discard;                                          // most of a picture is far from the border, and this is all it costs there
    bool deep_in = quick < -max(reach, 2.1);
    float d = deep_in ? quick : border(p), soft = max(length(dx), 1e-5), cover = saturate(0.5 - d / soft), inner = max(-d, 0);
    if (d > land.edge_size * 0.25 + soft) discard;
    float2 way = 0;                                                      // where the border looks to
    if (!deep_in) {
        const float step = 0.09;
        way = float2(border(p + float2(step, 0)) - border(p - float2(step, 0)), border(p + float2(0, step)) - border(p - float2(0, step)));
        way = dot(way, way) > 1e-10 ? normalize(way) : float2(0, 1);
    }

    float3 color = land.color.rgb;
    if (land.fill_size > 0) {
        float4 painted = fill_image.SampleGrad(fill_sampler, float3(float2(p.x, -p.y) / land.fill_size, 0), dx / land.fill_size, dy / land.fill_size);
        color *= painted.rgb + (1 - painted.a);
    }
    float3 deep = land.deep.rgb;
    float dark = smoothstep(0.1, 2.0, inner) * land.deep.a;
    float edge_near = exp(-inner * 2.5);
    float3 n = normalize(float3(way * edge_near, 0.75));                 // it bends over towards its border, so a lamp beside it lights its rim
    float sun = in_sun(land.view, v.at, n);
    float3 light = light_on(land.view, v.at, n, sun, 0);
    color = lerp(color, deep, dark) * light;
    color += land.light * views[land.view].sky.rgb * smoothstep(0.14, 0.0, abs(inner - 0.04)) * saturate(way.y * 1.4 - 0.2);
    float4 result = float4(color, 1) * cover;
    if (land.edge_size > 0 && !deep_in) {
        float in_band = 0.25 - d / land.edge_size;
        float up = smoothstep(0.35, 0.7, way.y), down = smoothstep(0.35, 0.7, -way.y);
        float4 e = band(p.x / land.edge_size, in_band, 0, dx, dy) * up + band(p.x / land.edge_size, 1 - in_band, 2, dx, dy) * down + band(p.y / land.edge_size, in_band, 1, dx, dy) * (1 - up - down);
        result = float4(e.rgb * light, e.a) + result * (1 - e.a);
    }
    if (result.a < 1.0 / 255) discard;
    result.rgb = lerp(result.rgb, views[land.view].fog.rgb * result.a, fog_at(land.view, v.at));
    return held(result);
}
