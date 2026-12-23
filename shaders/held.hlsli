// The one guard of the picture of light. Glow spreads whatever is in it over the whole screen, so every shader that writes there
// ends with `held`, and the passes after it read through it. MOST_LIGHT is MOST_LIGHT_3D in src/draw3d/inside.h: a thousand sparks
// of it on one pixel still fit into 16 bits.
static const float MOST_LIGHT = 64;

// Not a number becomes `instead`. Looked at as bits: a compiler may believe that `x != x` is never true.
float3 held(float3 light, float3 instead) {
    bool3 number = (asuint(light) & 0x7FFFFFFF) <= 0x7F800000;
    return min(max(number ? light : instead, 0), MOST_LIGHT);
}
float4 held(float4 color) {
    bool number = (asuint(color.a) & 0x7FFFFFFF) <= 0x7F800000;
    return float4(held(color.rgb, 0), number ? saturate(color.a) : 0);
}
