#version 460
#extension GL_EXT_nonuniform_qualifier : require
struct Inst { vec4 rect; vec4 uv; uint tex; uint color; float depth; uint flags; };
layout(set=0,binding=0,std430) readonly buffer A { Inst gInst[]; };
layout(push_constant) uniform PC { mat4 vp; vec2 screen; uint tilesX; uint nLights; } pc;
struct Light { vec2 pos; float radius; float falloff; vec3 color; float pad; };
layout(set=0,binding=1,std430) readonly buffer B { Light gLights[]; };
layout(set=0,binding=2,std430) readonly buffer T { uint gTiles[]; };
layout(set=0,binding=3) uniform texture2D gTex[64]; layout(set=0,binding=4) uniform sampler gSamp;
layout(location=0) in vec2 uv; layout(location=1) in vec2 w; layout(location=2) flat in uint i; layout(location=0) out vec4 o;
float median(vec3 v){ return max(min(v.r,v.g),min(max(v.r,v.g),v.b)); }
void main(){ Inst s=gInst[i]; vec4 t=texture(sampler2D(gTex[nonuniformEXT(s.tex)],gSamp),uv); vec4 col=vec4(s.color&255,(s.color>>8)&255,(s.color>>16)&255,s.color>>24)/255.0;
 if((s.flags&1)!=0){ float d=median(t.rgb)-0.5; float a=clamp(d/fwidth(d)+0.5,0,1); o=vec4(col.rgb*a,a)*col.a; return; }
 uint tile=uint(gl_FragCoord.y/16)*pc.tilesX+uint(gl_FragCoord.x/16); uint mask=gTiles[tile]; vec3 l=vec3(0.1);
 while(mask!=0){ uint b=findLSB(mask); mask&=mask-1; Light L=gLights[b]; float d=distance(L.pos,w); l+=L.color*pow(clamp(1-d/L.radius,0,1),L.falloff); }
 o=vec4(t.rgb*col.rgb*l,t.a)*col.a; }
