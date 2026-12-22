// The same quads without colour. gpu_test.c reloads test_quad with this fragment shader and looks for the change.
struct Varying { float4 position : SV_Position; [[vk::location(0)]] nointerpolation float4 color : TEXCOORD0; };

Varying vs_main(uint corner : SV_VertexID) {      // never used: every file in shaders/ has both stages
    Varying o;
    o.position = float4(corner & 1, corner >> 1, 0, 1);
    o.color = 1;
    return o;
}

float4 fs_main(Varying v) : SV_Target0 { return float4(v.color.aaa * 0.25, v.color.a); }
