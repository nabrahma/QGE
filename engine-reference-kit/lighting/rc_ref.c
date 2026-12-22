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
int main(void){
  Scene S[3]={
   {"open: 1 disc light r=8, no occluder",1,{{0,128,128,8,8,1}}},
   {"room: 3 lights (r 6..10), 4 occluders",7,{{0,50,60,10,10,1},{0,200,70,8,8,.8f},{0,140,215,6,6,1.5f},
      {1,100,100,6,30,0},{1,170,130,25,5,0},{0,75,170,14,14,0},{1,200,185,5,25,0}}},
   {"stress: 2 tiny lights r=1, 4 occluders",6,{{0,50,60,1,1,8},{0,200,70,1,1,8},{1,100,100,6,30,0},{1,170,130,25,5,0},{0,75,170,14,14,0},{1,200,185,5,25,0}}}};
  Cfg cf[]={{4,4,1.f,0},{4,4,1.f,1},{4,4,2.f,0},{4,4,2.f,1},{16,4,4.f,0},{16,4,4.f,1},{8,2,2.f,0},{8,2,2.f,1},{16,2,4.f,0},{16,2,4.f,1}};
  int fail=0; double T0=now();
  // unit test 1: brute force vs closed form for a disc in the open: asin(r/d)/pi
  double mx=0; for(int d=12;d<120;d+=7){float ref=asinf(8.f/d)/(TAU/2),v=brute(&S[0],128+d,128,65536);mx=fmax(mx,fabs(v-ref)/ref);}
  printf("[T1] brute vs asin(r/d)/pi, max rel err = %.5f %s\n",mx,mx<2e-3?"PASS":(fail=1,"FAIL"));
  for(int s=0;s<3;s++){ static float ref[N*N]; static char ok[N*N]; double tb=now(); int step=4,cnt=0; double mean=0;
    for(int y=0;y<N;y++)for(int x=0;x<N;x++){ int i=y*N+x; ok[i]=(x%step==1&&y%step==2&&!inside(&S[s],x+.5f,y+.5f));
      if(ok[i]){ref[i]=brute(&S[s],x+.5f,y+.5f,8192);mean+=ref[i];cnt++;} }
    mean/=cnt; printf("\nscene %s | ref: %d px x 8192 rays %.2fs, mean %.4f\n",S[s].name,cnt,now()-tb,mean);
    printf("%-34s %3s %9s %8s %8s %8s %8s %6s\n","config","cas","rays/px","texel/px","RMSE/mean","p50 rel","p95 rel","sec");
    for(unsigned k=0;k<sizeof cf/sizeof*cf;k++){ int nc;long tx; g_rays=0; double t=now(); float*o=cascade(&S[s],N,cf[k],&nc,&tx); t=now()-t;
      static float e[N*N]; int m=0; double se=0; for(int i=0;i<N*N;i++) if(ok[i]){double d=o[i]-ref[i];se+=d*d;e[m++]=(float)(fabs(d)/fmax(ref[i],.01*mean));}
      for(int g=m/2;g>0;g/=2)for(int i=g;i<m;i++){float v=e[i];int j=i;for(;j>=g&&e[j-g]>v;j-=g)e[j]=e[j-g];e[j]=v;}
      char nm[64]; snprintf(nm,64,"n0=%d branch=%dx t0=%.0f %s",cf[k].n0,cf[k].br,cf[k].t0,cf[k].fix?"bilinear-fix":"vanilla");
      printf("%-34s %3d %9.1f %8.2f %8.4f %8.4f %8.4f %6.2f\n",nm,nc,(double)g_rays/(N*N),(double)tx/(N*N),sqrt(se/m)/mean,e[m/2],e[(int)(m*.95)],t);
      free(o);} }
  // unit test 2: linearity in emission, the property that makes per-lamp baked layers valid
  Scene A=S[1],B=S[1]; for(int i=0;i<3;i++){ if(i)A.p[i].L=0; else B.p[i].L=0; }
  int nc;long tx; Cfg c=cf[4]; float*a=cascade(&A,N,c,&nc,&tx),*b=cascade(&B,N,c,&nc,&tx),*ab=cascade(&S[1],N,c,&nc,&tx); double d=0;
  for(int i=0;i<N*N;i++) d=fmax(d,fabs(a[i]+b[i]-ab[i]));
  printf("\n[T2] |RC(lampA)+RC(lampB,C)-RC(all)| max = %.2e %s\n",d,d<1e-5?"PASS":(fail=1,"FAIL"));
  // unit test 3: bitwise determinism
  float*ab2=cascade(&S[1],N,c,&nc,&tx); int same=!memcmp(ab,ab2,sizeof(float)*N*N); printf("[T3] bitwise repeatable: %s\n",same?"PASS":(fail=1,"FAIL"));
  printf("total %.1fs\n",now()-T0); return fail; }
