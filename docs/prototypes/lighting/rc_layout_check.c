// rc_ref.c : CPU ground truth for 2D radiance cascades (public domain / CC0).
// Brute-force ray casting vs cascade merge, analytic scene (circles, boxes), opaque, 1 channel.
// Output of both = mean radiance over the circle of directions ("fluence" / 2pi).
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <math.h>
#include <time.h>
#define TAU 6.283185307179586f
typedef struct { int box; float x,y,rx,ry,L; } Prim;      // circle uses rx
typedef struct { const char*name; int n; Prim p[8]; } Scene;
typedef struct { float L, T; } RT;                        // radiance, transmittance (0 or 1 at trace time)
static long g_rays;

static int span(const Prim*p,float ox,float oy,float dx,float dy,float*a,float*b){
  if(p->box){
    float ix=1.f/(fabsf(dx)<1e-9f?1e-9f:dx), iy=1.f/(fabsf(dy)<1e-9f?1e-9f:dy);
    float x0=(p->x-p->rx-ox)*ix,x1=(p->x+p->rx-ox)*ix,y0=(p->y-p->ry-oy)*iy,y1=(p->y+p->ry-oy)*iy;
    *a=fmaxf(fminf(x0,x1),fminf(y0,y1)); *b=fminf(fmaxf(x0,x1),fmaxf(y0,y1)); return *b>=*a;
  }
  float mx=p->x-ox,my=p->y-oy,t=mx*dx+my*dy,d2=mx*mx+my*my-t*t,r2=p->rx*p->rx;
  if(d2>r2){return 0;}
  float h=sqrtf(r2-d2); *a=t-h;*b=t+h; return 1;
}
// nearest hit in [t0,t1]; a start inside a solid counts as a hit at t0
static RT trace(const Scene*s,float ox,float oy,float dx,float dy,float t0,float t1){
  float best=1e30f; RT r={0,1};
  for(int i=0;i<s->n;i++){ float a,b; if(!span(&s->p[i],ox,oy,dx,dy,&a,&b)) continue;
    float t=fmaxf(a,t0); if(t<=b&&t<=t1&&t<best){best=t;r.L=s->p[i].L;r.T=0;} }
  return r;
}
static int inside(const Scene*s,float x,float y){
  for(int i=0;i<s->n;i++){const Prim*p=&s->p[i];
    if(p->box? (fabsf(x-p->x)<=p->rx&&fabsf(y-p->y)<=p->ry) : hypotf(x-p->x,y-p->y)<=p->rx) return 1;} return 0; }
static float brute(const Scene*s,float x,float y,int n){
  double a=0; for(int k=0;k<n;k++){float th=(k+.5f)*TAU/n; a+=trace(s,x,y,cosf(th),sinf(th),0,1e9f).L;} return (float)(a/n); }

typedef struct { int n0; int br; float t0; int fix; } Cfg; // rays in c0, angular branching, c0 interval, bilinear fix
static int iclamp(int v,int lo,int hi){return v<lo?lo:v>hi?hi:v;}
// Cascade i: probes N/2^i squared at (p+.5)*2^i ; rays n0*br^i ; interval length t0*br^i, starts where i-1 ended.
// Stored value is pre-averaged: after merging, each group of br rays is collapsed, so stored rays = rays/br.
static float* cascade(const Scene*s,int N,Cfg c,int*ncas,long*texels){
  float diag=1.4143f*N; int C=0; float end=0,len=c.t0; while(end<diag&&(N>>C)>=2){end+=len;len*=c.br;C++;}
  *ncas=C; *texels=0; RT*up=0; int upW=0,upR=0;
  for(int i=C-1;i>=0;i--){
    int W=N>>i,R=c.n0; float sp=(float)(1<<i),L=c.t0,a=0; for(int k=0;k<i;k++){a+=L;L*=c.br;R*=c.br;}
    float b=(i==C-1)?1e9f:a+L; int SR=i?R/c.br:1; // cascade 0 collapses to 1 value = fluence
    RT*cur=calloc((size_t)W*W*SR,sizeof(RT)); *texels+=(long)W*W*SR;
    for(int y=0;y<W;y++)for(int x=0;x<W;x++){
      float px=(x+.5f)*sp,py=(y+.5f)*sp; float gx=(x+.5f)*.5f-.5f,gy=(y+.5f)*.5f-.5f;
      int x0=(int)floorf(gx),y0=(int)floorf(gy); float fx=gx-x0,fy=gy-y0;
      for(int r=0;r<R;r++){ float th=(r+.5f)*TAU/R,dx=cosf(th),dy=sinf(th); RT o={0,0};
        if(!up){o=trace(s,px,py,dx,dy,a,b);g_rays++;}
        else { RT near={0,1}; if(!c.fix){near=trace(s,px+0,py,dx,dy,a,b);g_rays++;}
          for(int k=0;k<4;k++){ int ux=iclamp(x0+(k&1),0,upW-1),uy=iclamp(y0+(k>>1),0,upW-1);
            float w=((k&1)?fx:1-fx)*((k>>1)?fy:1-fy); RT f=up[((size_t)uy*upW+ux)*upR+r];
            if(c.fix){ // end the near ray exactly where the far ray of that upper probe begins
              float qx=(ux+.5f)*sp*2+dx*b-(px+dx*a),qy=(uy+.5f)*sp*2+dy*b-(py+dy*a),l=hypotf(qx,qy);
              near=trace(s,px+dx*a,py+dy*a,qx/l,qy/l,0,l);g_rays++; }
            o.L+=w*(near.L+near.T*f.L); o.T+=w*near.T*f.T; } }
        RT*d=&cur[((size_t)y*W+x)*SR+(i?r/c.br:0)]; float q=1.f/(i?c.br:R); d->L+=q*o.L; d->T+=q*o.T; } }
    free(up); up=cur; upW=W; upR=SR; }
  float*out=malloc(sizeof(float)*N*N); for(int i=0;i<N*N;i++) out[i]=up[i].L; free(up); return out;
}
static double now(void){struct timespec t;clock_gettime(CLOCK_MONOTONIC,&t);return t.tv_sec+1e-9*t.tv_nsec;}
#define N 256

// direction-first, pre-averaged layout check, mirrors the HLSL sketch
typedef struct{float r,a;}T2;
static T2 samp(const T2*t,int W,float u,float v){ u-=.5f;v-=.5f; int x=(int)floorf(u),y=(int)floorf(v); float fx=u-x,fy=v-y; T2 o={0,0};
  for(int k=0;k<4;k++){int X=iclamp(x+(k&1),0,W-1),Y=iclamp(y+(k>>1),0,W-1);float w=((k&1)?fx:1-fx)*((k>>1)?fy:1-fy);o.r+=w*t[Y*W+X].r;o.a+=w*t[Y*W+X].a;}return o;}
int main(void){
 Scene S={"room",7,{{0,50,60,10,10,1},{0,200,70,8,8,.8f},{0,140,215,6,6,1.5f},{1,100,100,6,30,0},{1,170,130,25,5,0},{0,75,170,14,14,0},{1,200,185,5,25,0}}};
 int nc;long tx;Cfg c={4,4,1.f,0};float*ref=cascade(&S,N,c,&nc,&tx);
 T2*up=0;int C=nc;
 for(int lv=C-1;lv>=1;lv--){T2*dst=calloc(N*N,sizeof(T2));unsigned T=1u<<lv;int P=N>>lv;unsigned R=4*T*T;
  float len=c.t0*T*T,a=c.t0*(T*T-1)/3.f;
  for(int iy=0;iy<N;iy++)for(int ix=0;ix<N;ix++){unsigned tx_=ix/P,ty=iy/P;int px=ix%P,py=iy%P;unsigned d=ty*T+tx_;float sr=0,sa=0;
   for(unsigned k=0;k<4;k++){unsigned r=4*d+k;float th=(r+.5f)*TAU/R;RT n=trace(&S,(px+.5f)*T,(py+.5f)*T,cosf(th),sinf(th),a,lv==C-1?1e9f:a+len);T2 o={n.L,n.T};
    if(lv<C-1){unsigned UT=2*T;int UP=P/2;float ux=(px+.5f)*.5f,uy=(py+.5f)*.5f;ux=fminf(fmaxf(ux,.5f),UP-.5f);uy=fminf(fmaxf(uy,.5f),UP-.5f);
     T2 f=samp(up,N,(r%UT)*UP+ux,(r/UT)*UP+uy);o.r+=o.a*f.r;o.a*=f.a;}
    sr+=o.r;sa+=o.a;}
   dst[iy*N+ix]=(T2){sr/4,sa/4};}
  free(up);up=dst;}
 double mx=0;for(int y=0;y<N;y++)for(int x=0;x<N;x++){float s=0;for(unsigned r=0;r<4;r++){float th=(r+.5f)*TAU/4;RT n=trace(&S,x+.5f,y+.5f,cosf(th),sinf(th),0,c.t0);
   int UP=N/2;float ux=(x+.5f)*.5f,uy=(y+.5f)*.5f;ux=fminf(fmaxf(ux,.5f),UP-.5f);uy=fminf(fmaxf(uy,.5f),UP-.5f);T2 f=samp(up,N,(r%2)*UP+ux,(r/2)*UP+uy);s+=n.L+n.T*f.r;}
   mx=fmax(mx,fabs(s/4-ref[y*N+x]));}
 printf("cascades %d max diff layout vs rc_ref %.3g\n",C,mx);}
