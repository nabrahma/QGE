#version 460
struct Inst { vec4 rect; vec4 uv; uint tex; uint color; float depth; uint flags; };
layout(set=0,binding=0,std430) readonly buffer A { Inst gInst[]; };
layout(push_constant) uniform PC { mat4 vp; vec2 screen; uint tilesX; uint nLights; } pc;
layout(location=0) out vec2 ouv; layout(location=1) out vec2 ow; layout(location=2) flat out uint oi;
void main(){ Inst s=gInst[gl_InstanceIndex]; vec2 c=vec2(gl_VertexIndex&1,gl_VertexIndex>>1); ow=s.rect.xy+c*s.rect.zw; gl_Position=pc.vp*vec4(ow,s.depth,1); ouv=mix(s.uv.xy,s.uv.zw,c); oi=gl_InstanceIndex; }
