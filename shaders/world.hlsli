// What the shaders of src/draw3d share: the numbers of one picture, and light. The formulas are explained in docs/modules/draw3d.md,
// and src/draw3d/draw3d_test.c works them out again in C. Change both together.
//
#include "held.hlsli"
// Define TEXTURES before including this: how many textures the fragment stage has, because SDL counts buffers after them.
struct Lamp {                                       // GpuLamp in src/draw3d/draw3d.c
    float4 at_reach, light;                         // light.w: how dark its shadows are, 0 = it throws none
    float4 way_open, right_soft, up_tan;            // a spotlight: where it shines, the cosine at its edge (-2 = it shines all around), 1 / the width of that edge, half its width a metre away
    uint2  tiles;                                   // a byte for each side: its place in the map of shadows + 1, 0 = nothing stands there. The seventh: 1 = the baked light has this lamp in it already
    uint   picture;                                 // what it throws: a place in the pictures of lamps + 1, 0 = plain light
    float  near;                                    // metres around it where nothing throws a shadow
};
struct View {                                       // GpuView in src/draw3d/draw3d.c
    float4 clip[4];                                 // rows: world to clip space
    float4 sun_clip[3];                             // rows: world to the shadow map's u, v and depth
    float4 eye;                                     // w: 1 = flat, all rays go the same way
    float4 forward, right, up;
    float4 sun_way;                                 // towards the sun; w: metres per texel of the shadow map, 0 = no shadow
    float4 sun;                                     // w: how wide the end of light is, see `lit`
    float4 sky, ground;                             // w: rim; how thick the fog gets, 0 to 1
    float4 fog;                                     // w: 1 / the metres it takes to become full, 0 = no fog
    float4 more;                                    // where fog begins, number of lamps, 1 / size of the shadow map, its size
    float4 lens;                                    // half of what is seen across and up, for a metre away or in metres when flat; two numbers that turn depth into metres
    Lamp   lamps[32];
    uint   tiles[576];                              // 32 across, 18 down: one bit for each lamp that may reach what shows there, see seen.c
};
struct Item {                                       // GpuItem in src/draw3d/inside.h
    float4 row0, row1, row2;
    float4 tint, flash, part;
    uint   joints, flags;
    float  glow;
    float  baked;                                   // how much of the light baked into it still shines
};
static const uint FIGURE = 1, UNLIT = 2, LYING = 8, SHINE = 32, FLAT = 64;     // Item.flags, as in draw3d.h

[[vk::binding(0, 0)]] StructuredBuffer<View> v_views;
[[vk::binding(1, 0)]] StructuredBuffer<Item> v_items;
#ifdef TEXTURES
[[vk::binding(TEXTURES, 2)]] StructuredBuffer<View> views;
#endif

// normalize() makes a vector of length 0 into something that is no number. Such normals exist: in files, on a sphere pressed flat, and
// on what hangs on a joint of size 0. They point up here.
float3 unit(float3 v) {
    float n = dot(v, v);
    return n > 1e-30 ? v / sqrt(n) : float3(0, 1, 0);
}

// Pixel art: where a texel is larger than a pixel it is a square of one colour, and only the last pixel before the next one is mixed.
// Taking whole texels alone would make them of unequal width, and they would crawl when the camera moves. The gradients have to be
// those of the uv from before: when texels are smaller than pixels, the smaller levels of the image count as always.
float2 squared(float2 uv, float2 size) {
    float2 t = uv * size, seam = floor(t + 0.5);
    return (seam + clamp((t - seam) / max(fwidth(t), 1e-6), -0.5, 0.5)) / size;
}

float4 to_clip(uint view, float3 p) {
    float4 q = float4(p, 1);
    return float4(dot(v_views[view].clip[0], q), dot(v_views[view].clip[1], q), dot(v_views[view].clip[2], q), dot(v_views[view].clip[3], q));
}

// Towards the eye by `metres`, so that things lying on the ground win against it.
float3 lift(uint view, float3 p, float metres) {
    float3 way = v_views[view].eye.w > 0 ? -v_views[view].forward.xyz : unit(v_views[view].eye.xyz - p);
    return p + way * metres;
}

#ifdef TEXTURES
// ---- light ----
// How much light arrives where the surface turns away from it. `wrap`: how far it reaches around the edge. The end of light is
// warm: red goes a little further than blue, and the shade is whatever colour the sky has.
float lit(float toward, float wrap, float width) {
    float t = saturate((toward + wrap) / (width + wrap));
    return t * t * (3 - 2 * t);
}
float3 warm(float t) { return t + t * (1 - t) * float3(0.45, 0.05, -0.25); }

float fog_at(uint view, float3 p) {
    float3 d = p - views[view].eye.xyz;
    float away = views[view].eye.w > 0 ? dot(d, views[view].forward.xyz) : length(d);
    float t = saturate((away - views[view].more.x) * views[view].fog.w);
    return t * t * (3 - 2 * t) * views[view].ground.w;
}

float3 to_eye(uint view, float3 p) {
    return views[view].eye.w > 0 ? -views[view].forward.xyz : unit(views[view].eye.xyz - p);
}

// A 5x5 tent, weights 1 2 3 2 1 in each direction, that slides with the point between texels. The sampler compares four texels at
// once and mixes them, so three taps per direction do the work of six. 0 = in the shadow, 1 = in the light. `slope`: how the depth of
// the lit surface changes across the map, for the taps reach 2.5 texels to each side.
float soft_edge(Texture2DArray map, SamplerComparisonState compares, float2 at, float depth, float2 slope, float2 size) {
    float2 t = at * size - 0.5, s = t - floor(t);
    float3 wx = float3(3 - 2 * s.x, 5, 1 + 2 * s.x), wy = float3(3 - 2 * s.y, 5, 1 + 2 * s.y);
    float3 px = float3(-2 + (2 - s.x) / wx.x, (2 + s.x) / 5, 2 + s.x / wx.z), py = float3(-2 + (2 - s.y) / wy.x, (2 + s.y) / 5, 2 + s.y / wy.z);
    float sum = 0;
    [unroll] for (int y = 0; y < 3; y++) [unroll] for (int x = 0; x < 3; x++) {
        float2 from_here = (float2(px[x], py[y]) - s) / size;
        sum += wx[x] * wy[y] * map.SampleCmpLevelZero(compares, float3(at + from_here, 0), depth + dot(slope, from_here));
    }
    return min(sum / 80.999, 1);                                         // nothing in the way is exactly 1
}

#ifdef SHADOW_MAP
[[vk::binding(SHADOW_MAP, 2)]] Texture2DArray shadow_map;
[[vk::binding(SHADOW_MAP, 2)]] SamplerComparisonState shadow_sampler;

// 0 = in the shadow, 1 = in the sun.
float in_sun(uint view, float3 p, float3 n) {
    float texel = views[view].sun_way.w;
    if (texel <= 0) return 1;
    // A slanted surface would shade itself, because one texel covers many depths: look from a little above it.
    float slant = 1 - saturate(dot(n, views[view].sun_way.xyz));
    float4 q = float4(p + n * texel * (0.8 + 2.2 * slant), 1);
    float3 at = float3(dot(views[view].sun_clip[0], q), dot(views[view].sun_clip[1], q), dot(views[view].sun_clip[2], q));
    float2 edge = abs(at.xy - 0.5);
    float border = max(edge.x, edge.y);
    if (border > 0.49 || at.z > 1) return 1;                             // outside the map everything is in the sun
    // A slanted surface has another depth where the taps reach. Compare with the depth that it has there, or
    // every floor in the sun shades itself a little and shows rings. The step above it is only for what the sampler mixes itself.
    float3 u = views[view].sun_clip[0].xyz, v = views[view].sun_clip[1].xyz, d = views[view].sun_clip[2].xyz;
    float facing = min(dot(n, d), -0.2 * length(d));                     // d goes away from the sun; nearly along the light there is no light to shade
    float2 slope = -dot(d, d) / facing * float2(dot(n, u) / dot(u, u), dot(n, v) / dot(v, v));
    float open = soft_edge(shadow_map, shadow_sampler, at.xy, at.z, slope, views[view].more.w);
    return lerp(open, 1, saturate((border - 0.44) * 20));                // and the way there is gradual
}
#endif

#ifdef LAMP_MAP
[[vk::binding(LAMP_MAP, 2)]] Texture2DArray lamp_map;                    // LAMP_ACROSS x LAMP_DOWN squares, one for each side of a lamp
[[vk::binding(LAMP_MAP, 2)]] SamplerComparisonState lamp_sampler;
[[vk::binding(LAMP_MAP + 1, 2)]] Texture2DArray lamp_pictures;           // 4 x 2 squares: what spotlights throw, as the root of its light
[[vk::binding(LAMP_MAP + 1, 2)]] SamplerState   lamp_picture_sampler;
static const float LAMP_SIDE = 512, LAMP_EDGE = 3;                       // texels of a square, and those at its rim that belong to the next side
static const uint LAMP_ACROSS = 8, LAMP_DOWN = 6;

// How much of a lamp's light reaches p, which faces n: 1 = nothing is in the way. The map around it has six sides, seen along one axis
// each; the two axes after that one go across and up. A spotlight has one. Depth on the map is a straight line along any flat surface,
// so the comparison can follow the surface to every tap, as with the sun.
float past(Lamp l, float3 p, float3 n) {
    float3 from = p - l.at_reach.xyz, axis, right, up;
    bool spot = l.way_open.w > -1.5;
    float half = spot ? l.up_tan.w : 1;
    half *= LAMP_SIDE / (LAMP_SIDE - 2 * LAMP_EDGE);
    float slant = 1 - saturate(-dot(n, from) / max(length(from), 1e-6));
    from += n * (2 * half / LAMP_SIDE * length(from) * (0.8 + 2.2 * slant));
    uint side = 0;
    if (spot) {
        axis = l.way_open.xyz, right = l.right_soft.xyz, up = l.up_tan.xyz;
    } else {
        float3 a = abs(from);
        uint k = a.x >= a.y && a.x >= a.z ? 0 : a.y >= a.z ? 1 : 2;
        float s = from[k] < 0 ? -1 : 1;
        side = k * 2 + (s < 0);
        axis = float3(k == 0, k == 1, k == 2) * s, right = float3(k == 2, k == 0, k == 1), up = float3(k == 1, k == 2, k == 0);
    }
    uint place = (side < 4 ? l.tiles.x >> (8 * side) : l.tiles.y >> (8 * (side - 4))) & 255;
    float away = dot(from, axis);
    if (place == 0 || away <= l.near) return 1;
    place -= 1;
    float2 at = float2(dot(from, right), dot(from, up)) / (half * away);
    if (any(abs(at) >= 1)) return 1;
    float far = l.at_reach.w / (l.at_reach.w - l.near), z = far - far * l.near / away;
    float3 m = float3(dot(n, right), dot(n, up), dot(n, axis));          // the surface as this side of the lamp sees it
    float level = dot(m, float3(at * half * away, away));
    level = min(level, -0.05 * away);                                    // nearly along the light there is hardly any light to shade
    float2 all = float2(LAMP_ACROSS, LAMP_DOWN);
    float2 slope = -far * l.near * half * m.xy / level * 2 * all;        // of the depth, across the whole map
    float2 uv = (float2(place % LAMP_ACROSS, place / LAMP_ACROSS) + at * 0.5 + 0.5) / all;
    float2 size = all * LAMP_SIDE, rim = 2.6 / size, corner = float2(place % LAMP_ACROSS, place / LAMP_ACROSS) / all;
    float2 inside = clamp(uv, corner + rim, corner + 1 / all - rim);     // a spotlight's own rim: no tap may see another square
    return lerp(1, soft_edge(lamp_map, lamp_sampler, inside, z + dot(slope, inside - uv), slope, size), l.light.w);
}

// What a spotlight's picture lets through, and the soft edge of a cone without one.
float3 thrown(Lamp l, float3 way) {                                      // way: from the lamp, of length 1
    float along = dot(way, l.way_open.xyz);
    if (l.picture == 0) {
        float t = saturate((along - l.way_open.w) * l.right_soft.w);
        return t * t * (3 - 2 * t);
    }
    if (along <= 0.01) return 0;
    float2 at = float2(dot(way, l.right_soft.xyz), -dot(way, l.up_tan.xyz)) / (l.up_tan.w * along);
    if (any(abs(at) >= 1)) return 0;
    uint place = l.picture - 1;
    float3 root = lamp_pictures.SampleLevel(lamp_picture_sampler, float3((float2(place % 4, place / 4) + clamp(at * 0.5 + 0.5, 0.001, 0.999)) / float2(4, 2), 0), 0).rgb;
    return root * root;
}
#endif

// Which lamps to ask. What is not in the picture, like the corner of a sprite, is in no tile and asks all of them.
uint lamps_at(uint view, float3 p) {
    float4 q = float4(p, 1);
    float2 at = float2(dot(views[view].clip[0], q), dot(views[view].clip[1], q)) / dot(views[view].clip[3], q) * float2(0.5, -0.5) + 0.5;
    if (!(all(at >= 0) && all(at < 1))) return views[view].more.y > 31 ? 0xFFFFFFFF : (1u << uint(views[view].more.y)) - 1;
    uint2 tile = uint2(at * float2(32, 18));
    return views[view].tiles[tile.y * 32 + tile.x];
}

// Sun, sky and ground.
float3 day_on(uint view, float3 n, float sun) {
    return lerp(views[view].ground.rgb, views[view].sky.rgb, 0.5 + 0.5 * n.y) + views[view].sun.rgb * warm(lit(dot(n, views[view].sun_way.xyz), 0, views[view].sun.w) * sun);
}

// All lamps. `foot`: where a standing sprite stands; w 0 = it is none. Its shadow is that of a copy turned to the lamp, so its own light
// is looked for just in front of that. `less`: what shadows take out of light that is baked into the surface.
float3 lamps_on(uint view, float3 p, float3 n, float4 foot, bool baked, out float3 less) {
    float width = views[view].sun.w;
    float3 sum = 0;
    less = 0;
    for (uint left = lamps_at(view, p); left; left &= left - 1) {
        uint i = firstbitlow(left);
        float3 d = views[view].lamps[i].at_reach.xyz - p;
        float far2 = dot(d, d), reach = views[view].lamps[i].at_reach.w, part = far2 / (reach * reach);
        if (part >= 1) continue;
        float end = 1 - part * part, dark = views[view].lamps[i].light.w;
        float3 way = d / sqrt(max(far2, 1e-6)), arrives = views[view].lamps[i].light.rgb * warm(lit(dot(n, way), 0.3 * (1 - dark), width)) * (end * end / (1 + far2));
#ifdef LAMP_MAP
        Lamp l = views[view].lamps[i];
        bool there = baked && (l.tiles.y >> 16 & 1);
        if (there && dark <= 0) continue;
        if (l.way_open.w > -1.5) arrives *= thrown(l, -way);
        if (dark > 0 && any(arrives > 0)) {
            float3 at = p, facing = n;
            if (foot.w > 0) {
                float2 to_lamp = l.at_reach.xz - foot.xz;
                facing = float3(dot(to_lamp, to_lamp) > 1e-6 ? normalize(to_lamp) : float2(0, 1), 0).xzy;
                at += facing * (0.15 - dot(at - foot.xyz, facing));
                at.y = max(at.y, foot.y + 0.02);
            }
            float open = past(l, at, facing);
            less += there ? arrives * (1 - open) : 0;
            arrives *= open;
        }
        if (there) continue;
#endif
        sum += arrives;
    }
    return sum;
}

// Everything that falls on a surface; multiply it with the surface's colour.
float3 light_on(uint view, float3 p, float3 n, float sun, float4 foot) {
    float3 less;
    return day_on(view, n, sun) + lamps_on(view, p, n, foot, false, less);
}

// Light baked in Blender has everything that stands still in it, sun and shadows too. What moves takes its shadow out of that: as much
// light as it keeps away, but never below what sky and ground give. After Unity's subtractive mode.
float3 baked_on(uint view, float3 p, float3 n, float sun, float3 baked) {
    float3 less, lamps = lamps_on(view, p, n, 0, true, less);
    less += day_on(view, n, 1) - day_on(view, n, sun);
    float3 shade = lerp(views[view].ground.rgb, views[view].sky.rgb, 0.5 + 0.5 * n.y);
    return lamps + min(baked, max(baked - less, shade));
}

// The edge of a figure catches the sky, more at the top. Not multiplied with its colour: a dark coat gets the same line as a white one.
float3 rim_on(uint view, float3 n, float3 v, float sun) {
    float t = smoothstep(0.35, 1.0, 1 - saturate(dot(n, v)));            // narrower, and it would fall between the pixels
    return views[view].sky.w * t * (0.3 + 0.7 * saturate(n.y)) * (views[view].sky.rgb + views[view].sun.rgb * 0.5 * sun);
}
#endif
