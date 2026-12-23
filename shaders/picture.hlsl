// A texture in a rectangle: what a view of the editor or the world was drawn into.
struct Place { float4 rect, uv; };                    // corners in clip space; the part of the texture
[[vk::binding(0, 1)]] cbuffer VertexPlace { Place place; };
[[vk::binding(0, 2)]] Texture2DArray source;
[[vk::binding(0, 2)]] SamplerState   smooth;

struct Varying {
    float4 position : SV_Position;
    [[vk::location(0)]] float2 uv : TEXCOORD0;
};

Varying vs_main(uint corner : SV_VertexID) {
    float2 at = float2(corner & 1, corner >> 1);
    Varying o;
    o.position = float4(lerp(place.rect.xy, place.rect.zw, at), 0, 1);
    o.uv = lerp(place.uv.xy, place.uv.zw, at);
    return o;
}

float4 fs_main(Varying v) : SV_Target0 { return float4(source.SampleLevel(smooth, float3(v.uv, 0), 0).rgb, 1); }
