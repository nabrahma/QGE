struct Inst { float4 rect; float4 uv; uint tex; uint color; float depth; uint flags; };
struct Light { float2 pos; float radius; float falloff; float3 color; float pad; };
[[vk::binding(0,0)]] StructuredBuffer<Inst> gInst;
[[vk::binding(1,0)]] StructuredBuffer<Light> gLights;
[[vk::binding(2,0)]] StructuredBuffer<uint> gTiles;
[[vk::binding(3,0)]] Texture2D gTex[64];
[[vk::binding(4,0)]] SamplerState gSamp;
struct PC { float4x4 vp; float2 screen; uint tilesX; uint nLights; };
[[vk::push_constant]] PC pc;
struct V { float4 p : SV_Position; float2 uv : TEXCOORD0; float2 w : TEXCOORD1; nointerpolation uint i : TEXCOORD2; };
[shader("vertex")] V vsMain(uint vid : SV_VertexID, uint iid : SV_InstanceID) {
  Inst s = gInst[iid]; float2 c = float2(vid & 1, vid >> 1); V o;
  o.w = s.rect.xy + c * s.rect.zw; o.p = mul(pc.vp, float4(o.w, s.depth, 1)); o.uv = lerp(s.uv.xy, s.uv.zw, c); o.i = iid; return o; }
float median(float3 v) { return max(min(v.r, v.g), min(max(v.r, v.g), v.b)); }
[shader("fragment")] float4 psMain(V v) : SV_Target {
  Inst s = gInst[v.i]; float4 t = gTex[NonUniformResourceIndex(s.tex)].Sample(gSamp, v.uv);
  float4 col = float4(s.color & 255, (s.color >> 8) & 255, (s.color >> 16) & 255, s.color >> 24) / 255.0;
  if (s.flags & 1) { float d = median(t.rgb) - 0.5; float a = saturate(d / fwidth(d) + 0.5); return float4(col.rgb * a, a) * col.a; }
  uint tile = uint(v.p.y / 16) * pc.tilesX + uint(v.p.x / 16); uint mask = gTiles[tile]; float3 l = 0.1;
  [loop] while (mask) { uint b = firstbitlow(mask); mask &= mask - 1; Light L = gLights[b]; float d = distance(L.pos, v.w); l += L.color * pow(saturate(1 - d / L.radius), L.falloff); }
  return float4(t.rgb * col.rgb * l, t.a) * col.a; }
