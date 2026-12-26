// Marks on the ground: a disc, a ring, an arc or a line, with a bright edge and a part that is filled. Or a soft spot.
#define TEXTURES 0
#include "world.hlsli"
struct Mark { float4 at_radius, to_width; float turn, open, fill, glow; uint color, kind; float2 slope; };
[[vk::binding(1, 0)]] StructuredBuffer<Mark> v_marks;
[[vk::binding(1, 2)]] StructuredBuffer<Mark> marks;
struct Constants { uint view, pad0, pad1, pad2; };
[[vk::binding(0, 1)]] cbuffer VertexConstants { Constants v_c; };
[[vk::binding(0, 3)]] cbuffer FragmentConstants { Constants c; };
static const uint UPRIGHT = 16, DISC = 0, RING = 1, ARC = 2, LINE = 3, SPOT = 4;

struct Varying {
    float4 position : SV_Position;
    [[vk::location(0)]] float2 local : TEXCOORD0;            // metres; y points the way of an arc or along a line
    [[vk::location(1)]] float3 at : TEXCOORD1;
    [[vk::location(2)]] nointerpolation uint index : TEXCOORD2;
};

Varying vs_main(uint corner : SV_VertexID, uint index : SV_InstanceID) {
    Mark m = v_marks[index];
    bool upright = m.kind & UPRIGHT;                         // then its second axis goes down and not towards the camera
    m.kind &= 15;
    float2 k = float2(corner & 1, corner >> 1) * 2 - 1;
    float outer = m.at_radius.w + 0.1;                       // room for the soft edge
    float3 along = upright ? float3(sin(m.turn), -cos(m.turn), 0) : float3(sin(m.turn), 0, cos(m.turn));
    float reach = 0;
    if (m.kind == LINE) {
        along = m.to_width.xyz - m.at_radius.xyz;
        reach = length(along);
        along = reach > 1e-5 ? along / reach : float3(0, 0, 1);
    }
    float3 side = upright ? float3(-along.y, along.x, 0) : normalize(float3(along.z, 0, -along.x) + float3(0, 1e-6, 0));
    Varying o;
    o.local = float2(k.x * outer, k.y > 0 ? reach + outer : -outer);
    o.at = m.at_radius.xyz + side * o.local.x + along * o.local.y;
    o.at.y += dot(o.at.xz - m.at_radius.xz, m.slope);        // only for what lies flat: a line says itself where it ends
    o.position = to_clip(v_c.view, lift(v_c.view, o.at, 0.02));
    o.index = index;
    return o;
}

float4 fs_main(Varying v) : SV_Target0 {
    Mark m = marks[v.index];
    m.kind &= 15;
    float2 p = v.local;
    float radius = m.at_radius.w, far = length(p), inside, filled;       // inside: metres to the edge, positive inside. filled: 0 at its start, 1 at the edge
    if (m.kind == LINE) {
        float reach = length(m.to_width.xyz - m.at_radius.xyz);
        inside = min(radius - abs(p.x), min(p.y, reach - p.y));
        filled = p.y / max(reach, 1e-5);
    } else {
        inside = radius - far;
        filled = far / max(radius, 1e-5);
        if (m.kind == ARC && m.open < 6.2831) {
            float half_open = m.open * 0.5;
            float2 q = float2(abs(p.x), p.y), way = float2(sin(half_open), cos(half_open));
            float beside = q.x * way.y - q.y * way.x;        // distance to the straight side, positive outside
            float past = dot(q, way) > 0 ? beside : (half_open > 1.5707 ? beside : far);
            inside = min(inside, -past);
        }
    }
    float soft = max(fwidth(inside), 1e-4), shape = saturate(inside / soft + 0.5), width = m.to_width.w;
    float band = width > 0 ? shape * (1 - saturate((inside - width) / soft + 0.5)) : 0;
    float full = saturate((m.fill - filled) / max(fwidth(filled), 1e-4) + 0.5) * (m.fill > 0 ? 1 : 0);
    float a = m.kind == RING ? band : max(band, shape * lerp(0.22, 0.55, full));
    if (m.kind == SPOT) a = saturate(1 - far * far / (radius * radius)), a *= a;
    float3 color = float3(m.color & 255, (m.color >> 8) & 255, (m.color >> 16) & 255) / 255.0;
    color = lerp(color / 12.92, pow((color + 0.055) / 1.055, 2.4), step(0.04045, color)) * m.glow;
    a *= (m.color >> 24) / 255.0 * (1 - fog_at(c.view, v.at));
    return held(float4(held(color, 0) * a, a));
}
