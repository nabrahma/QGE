// Lines of a fixed width in pixels, drawn on the finished picture: their colours stay exact, and they are sharp at every scale.
// The depth of the scene is a texture here, so a line can hide behind things although this pass has no depth of its own.
#include "world.hlsli"
struct Line { float4 from_width, to; };                      // to.w: the colour; a width below 0 is on top of everything
[[vk::binding(1, 0)]] StructuredBuffer<Line> lines;
[[vk::binding(0, 2)]] Texture2DArray depth;
[[vk::binding(0, 2)]] SamplerState   depth_sampler;
struct Constants { uint view, pad; float2 size, used; float2 pad2; };   // size of the target; which part of the depth texture is in use
[[vk::binding(0, 1)]] cbuffer VertexConstants { Constants v_c; };
[[vk::binding(0, 3)]] cbuffer FragmentConstants { Constants c; };

struct Varying {
    float4 position : SV_Position;
    [[vk::location(0)]] nointerpolation float4 color : TEXCOORD0;
    [[vk::location(1)]] noperspective float2 across : TEXCOORD1;        // pixels from the middle, half the width
    [[vk::location(2)]] nointerpolation uint on_top : TEXCOORD2;
};

Varying vs_main(uint corner : SV_VertexID, uint index : SV_InstanceID) {
    Line l = lines[index];
    float4 a = to_clip(v_c.view, lift(v_c.view, l.from_width.xyz, 0.01)), b = to_clip(v_c.view, lift(v_c.view, l.to.xyz, 0.01));
    // What is behind the eye is cut off first, or it would come out on the wrong side of the screen.
    const float near = 1e-3;
    if (a.w < near && b.w >= near) a = lerp(a, b, (near - a.w) / (b.w - a.w));
    if (b.w < near && a.w >= near) b = lerp(b, a, (near - b.w) / (a.w - b.w));
    float half_width = max(abs(l.from_width.w), 1) * 0.5, reach = half_width + 1;
    float2 pa = a.xy / a.w * v_c.size * 0.5, pb = b.xy / b.w * v_c.size * 0.5, d = pb - pa;
    float n = length(d);
    d = n > 1e-4 ? d / n : float2(1, 0);
    float side = (corner & 1) ? 1 : -1;
    float4 at = (corner >> 1) ? b : a;
    float2 move = float2(-d.y, d.x) * side * reach + d * ((corner >> 1) ? half_width : -half_width);
    Varying o;
    o.position = a.w < near && b.w < near ? float4(2, 2, 0, 1) : float4(at.xy + move / (v_c.size * 0.5) * at.w, at.zw);
    uint color = asuint(l.to.w);
    o.color = float4(color & 255, (color >> 8) & 255, (color >> 16) & 255, color >> 24) / 255.0;
    o.across = float2(side * reach, half_width);
    o.on_top = l.from_width.w < 0;
    return o;
}

float4 fs_main(Varying v) : SV_Target0 {
    if (!v.on_top && v.position.z > depth.SampleLevel(depth_sampler, float3(v.position.xy / c.size * c.used, 0), 0).r) discard;
    float a = v.color.a * saturate(v.across.y + 0.5 - abs(v.across.x));
    return float4(v.color.rgb * a, a);
}
