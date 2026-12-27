// Glyph coverage: SDF / MSDF atlas vs direct-Bezier (Slug-style) vs exact-area truth. CPU only, no GPU timing.
// Truth  : stb_truetype v2 rasteriser (exact area) at target size, flatness 0.01 px.
// MSDF   : msdfgen core, 8-bit quantised, manual bilinear, README screenPxRange formula with max(...,1).
// Direct : CPU port of maths in EricLengyel/Slug SlugPixelShader.hlsl (MIT, (c) 2017 Eric Lengyel),
//          brute force over all curves (no bands), control points rounded to 16-bit float as README advises.
#define STB_TRUETYPE_IMPLEMENTATION
#include "stb_truetype.h"
#include "msdfgen.h"
#include <vector>
#include <cstdio>
#include <cmath>
#include <algorithm>
#include <cstring>
#include <cstdint>
using namespace msdfgen; using std::vector;
struct Q{float x1,y1,x2,y2,x3,y3;};
static float h(float v){return (float)(_Float16)v;}
static float sat(float v){return v<0?0:v>1?1:v;}
static uint32_t sgn(float f){uint32_t u;memcpy(&u,&f,4);return u>>31;}
static uint32_t rootCode(float a,float b,float c){uint32_t s=sgn(a)|(sgn(b)<<1)|(sgn(c)<<2);return (0x2E74u>>s)&0x0101u;}
static float slug(const vector<Q>&q,float X,float Y,float ppem){
  float xc=0,xw=0,yc=0,yw=0;
  for(auto&k:q){float ax=k.x1-X,ay=k.y1-Y,bx=k.x2-X,by=k.y2-Y,cx=k.x3-X,cy=k.y3-Y;
    auto solve=[&](float px,float py,float qx,float qy,float rx,float ry,float&r0,float&r1){ // cross axis = py
      float a0=px-2*qx+rx,a1=py-2*qy+ry,b0=px-qx,b1=py-qy;float d=sqrtf(std::max(b1*b1-a1*py,0.f));
      float t1=(b1-d)/a1,t2=(b1+d)/a1;if(fabsf(a1)<1.f/65536)t1=t2=py*0.5f/b1;
      r0=(a0*t1-2*b0)*t1+px;r1=(a0*t2-2*b0)*t2+px;};
    uint32_t c=rootCode(ay,by,cy);float r,s;
    if(c){solve(ax,ay,bx,by,cx,cy,r,s);r*=ppem;s*=ppem;
      if(c&1){xc+=sat(r+.5f);xw=std::max(xw,sat(1-fabsf(r)*2));}
      if(c>1){xc-=sat(s+.5f);xw=std::max(xw,sat(1-fabsf(s)*2));}}
    c=rootCode(ax,bx,cx);
    if(c){solve(ay,ax,by,bx,cy,cx,r,s);r*=ppem;s*=ppem;
      if(c&1){yc-=sat(r+.5f);yw=std::max(yw,sat(1-fabsf(r)*2));}
      if(c>1){yc+=sat(s+.5f);yw=std::max(yw,sat(1-fabsf(s)*2));}}}
  return sat(std::max(fabsf(xc*xw+yc*yw)/std::max(xw+yw,1.f/65536),std::min(fabsf(xc),fabsf(yc))));}
struct Atlas{int w,h,n;double S,tx,ty,range;vector<float>p;};
static float samp(const Atlas&a,double ex,double ey,double ppem){
  double u=(ex+a.tx)*a.S-.5,v=(ey+a.ty)*a.S-.5;int x=(int)floor(u),y=(int)floor(v);double fx=u-x,fy=v-y;float m[3];
  auto T=[&](int i,int j,int c){i=std::clamp(i,0,a.w-1);j=std::clamp(j,0,a.h-1);return a.p[(j*a.w+i)*a.n+c];};
  for(int c=0;c<a.n;c++)m[c]=(float)((1-fy)*((1-fx)*T(x,y,c)+fx*T(x+1,y,c))+fy*((1-fx)*T(x,y+1,c)+fx*T(x+1,y+1,c)));
  float sd=a.n==1?m[0]:std::max(std::min(m[0],m[1]),std::min(std::max(m[0],m[1]),m[2]));
  double spr=std::max(a.range*ppem/a.S,1.0);return sat((float)(spr*(sd-.5)+.5));}
static float q8(float v){return roundf(sat(v)*255)/255;}
int main(int ac,char**av){
  for(int f=1;f<ac;f++){FILE*fp=fopen(av[f],"rb");if(!fp)return 1;fseek(fp,0,SEEK_END);long n=ftell(fp);rewind(fp);vector<unsigned char>d(n);if(fread(d.data(),1,n,fp)!=(size_t)n)return 1;fclose(fp);
   stbtt_fontinfo fi;stbtt_InitFont(&fi,d.data(),0);double em=1/stbtt_ScaleForMappingEmToPixels(&fi,1);
   const char*txt="Rg8&WeaS";struct G{vector<Q>q;stbtt_vertex*v;int nv;Atlas a[4];};vector<G>gs;
   for(const char*c=txt;*c;c++){G g;int gi=stbtt_FindGlyphIndex(&fi,*c);g.nv=stbtt_GetGlyphShape(&fi,gi,&g.v);
     Shape s;Contour*ct=nullptr;double X=0,Y=0;
     for(int i=0;i<g.nv;i++){auto&v=g.v[i];double x=v.x/em,y=v.y/em,cx=v.cx/em,cy=v.cy/em;
       if(v.type==STBTT_vmove)ct=&s.addContour();
       else if(x!=X||y!=Y){if(v.type==STBTT_vline){ct->addEdge(EdgeHolder(Point2(X,Y),Point2(x,y)));g.q.push_back({h(X),h(Y),h(x),h(y),h(x),h(y)});}
         else{ct->addEdge(EdgeHolder(Point2(X,Y),Point2(cx,cy),Point2(x,y)));g.q.push_back({h(X),h(Y),h(cx),h(cy),h(x),h(y)});}}
       X=x;Y=y;}
     s.normalize();edgeColoringSimple(s,3.0);auto b=s.getBounds();
     struct{int n;double S,r;}cfg[4]={{1,32,4},{3,32,4},{3,48,4},{3,64,8}};
     for(int k=0;k<4;k++){Atlas&a=g.a[k];a.n=cfg[k].n;a.S=cfg[k].S;a.range=cfg[k].r;double pad=(a.range/2+1)/a.S;a.tx=pad-b.l;a.ty=pad-b.b;
       a.w=(int)ceil((b.r-b.l+2*pad)*a.S);a.h=(int)ceil((b.t-b.b+2*pad)*a.S);a.p.resize(a.w*a.h*a.n);
       SDFTransformation t(Projection(a.S,Vector2(a.tx,a.ty)),Range(a.range/a.S));
       if(a.n==1){BitmapRef<float,1>r(a.p.data(),a.w,a.h);generateSDF(r,s,t);}else{BitmapRef<float,3>r(a.p.data(),a.w,a.h);generateMSDF(r,s,t);}
       for(auto&v:a.p)v=q8(v);}
     gs.push_back(std::move(g));}
   printf("\nfont %s  glyphs \"%s\"  upem %.0f\n",strrchr(av[f],'/')+1,txt,em);
   printf("mean abs coverage error over edge pixels | %% of edge pixels with error > 0.25\n%6s","ppem");
   const char*nm[5]={"SDF32r4","MSDF32r4","MSDF48r4","MSDF64r8","Slug-f16"};for(auto s:nm)printf(" | %17s",s);puts("");
   for(int pp:{8,12,16,24,32,64,128,256,512,1024,2048,4096}){double e[5]={},big[5]={};long N=0;
     for(auto&g:gs){float sc=(float)(pp/em);int x0=1<<30,y0=x0,x1=-x0,y1=-x0;
       for(auto&q:g.q){x0=std::min(x0,(int)floor(std::min({q.x1,q.x2,q.x3})*pp)-2);x1=std::max(x1,(int)ceil(std::max({q.x1,q.x2,q.x3})*pp)+2);
         y0=std::min(y0,(int)floor(-std::max({q.y1,q.y2,q.y3})*pp)-2);y1=std::max(y1,(int)ceil(-std::min({q.y1,q.y2,q.y3})*pp)+2);}
       int W=x1-x0,H=y1-y0;vector<unsigned char>t(W*H);stbtt__bitmap bm{W,H,W,t.data()};
       stbtt_Rasterize(&bm,0.01f,g.v,g.nv,sc,sc,0,0,x0,y0,1,nullptr);
       for(int y=0;y<H;y++)for(int x=0;x<W;x++){float T=t[y*W+x]/255.f;double ex=(x0+x+.5)/pp,ey=-(y0+y+.5)/pp;
         float c[5];for(int k=0;k<4;k++)c[k]=samp(g.a[k],ex,ey,pp);
         bool near=T>0&&T<1;if(!near)for(int k=0;k<4;k++)near|=fabsf(c[k]-T)>.02f;
         if(!near&&pp>1024)continue; c[4]=slug(g.q,(float)ex,(float)ey,(float)pp);
         if(!near&&fabsf(c[4]-T)<=.02f)continue; N++;for(int k=0;k<5;k++){double z=fabs(c[k]-T);e[k]+=z;big[k]+=z>.25;}}}
     printf("%6d",pp);for(int k=0;k<5;k++)printf(" | %7.4f %8.2f%%",e[k]/N,100*big[k]/N);puts("");}
  }}
