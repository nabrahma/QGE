// haar_ref.c : sparse Haar vs 4x4 block compression (BC4-style) on one baked lamp layer. Public domain / CC0.
// Image = analytic soft/hard shadowed lamp irradiance, 512x512, values in [0,1], 1 channel.
#include <stdio.h>
#include <stdlib.h>
#include <math.h>
#include <string.h>
#define N 512
#define LG 9
static float I[N*N],H[N*N],R[N*N],t[N];
static int occl(float x,float y,float lx,float ly){ // segment vs 4 boxes
  static const float b[4][4]={{180,120,40,8},{330,260,10,70},{120,330,50,12},{400,400,24,24}};
  for(int i=0;i<4;i++){ float dx=lx-x,dy=ly-y,a=0,c=1; float ix=1/(fabsf(dx)<1e-6f?1e-6f:dx),iy=1/(fabsf(dy)<1e-6f?1e-6f:dy);
    float x0=(b[i][0]-b[i][2]-x)*ix,x1=(b[i][0]+b[i][2]-x)*ix,y0=(b[i][1]-b[i][3]-y)*iy,y1=(b[i][1]+b[i][3]-y)*iy;
    a=fmaxf(a,fmaxf(fminf(x0,x1),fminf(y0,y1)));c=fminf(c,fminf(fmaxf(x0,x1),fmaxf(y0,y1))); if(c>=a) return 1;} return 0;}
static void make(float rad,int floorTex){ for(int y=0;y<N;y++)for(int x=0;x<N;x++){ float v=0; int S=rad>0?64:4;
  for(int s=0;s<S;s++){ float a=6.2831853f*(s+.5f)/S*7,q=rad*sqrtf((s+.5f)/S),jx=((s&1)+.5f)*.5f,jy=(((s>>1)&1)+.5f)*.5f;
    if(!occl(x+jx,y+jy,256+q*cosf(a),230+q*sinf(a))) v+=1.f/S; }
  float dx=x+.5f-256,dy=y+.5f-230,h=60; v*=powf(h*h/(dx*dx+dy*dy+h*h),1.5f);
  if(floorTex){ v*=.6f+.4f*(((x*73856093u)^(y*19349663u))%1000)/1000.f; }
  I[y*N+x]=v; } }
static void fwd(void){ memcpy(H,I,sizeof I); for(int n=N;n>1;n/=2){
  for(int y=0;y<n;y++){for(int i=0;i<n/2;i++){float a=H[y*N+2*i],b=H[y*N+2*i+1];t[i]=(a+b)*M_SQRT1_2;t[n/2+i]=(a-b)*M_SQRT1_2;} for(int i=0;i<n;i++)H[y*N+i]=t[i];}
  for(int x=0;x<n;x++){for(int i=0;i<n/2;i++){float a=H[2*i*N+x],b=H[(2*i+1)*N+x];t[i]=(a+b)*M_SQRT1_2;t[n/2+i]=(a-b)*M_SQRT1_2;} for(int i=0;i<n;i++)H[i*N+x]=t[i];}}}
static void inv(void){ for(int n=2;n<=N;n*=2){
  for(int x=0;x<n;x++){for(int i=0;i<n/2;i++){float a=R[i*N+x],b=R[(n/2+i)*N+x];t[2*i]=(a+b)*M_SQRT1_2;t[2*i+1]=(a-b)*M_SQRT1_2;} for(int i=0;i<n;i++)R[i*N+x]=t[i];}
  for(int y=0;y<n;y++){for(int i=0;i<n/2;i++){float a=R[y*N+i],b=R[y*N+n/2+i];t[2*i]=(a+b)*M_SQRT1_2;t[2*i+1]=(a-b)*M_SQRT1_2;} for(int i=0;i<n;i++)R[y*N+i]=t[i];}}}
static int cmp(const void*a,const void*b){float x=*(float*)a,y=*(float*)b;return x<y?1:x>y?-1:0;}
static double psnr(double*mx){double s=0;*mx=0;for(int i=0;i<N*N;i++){double d=fabs(R[i]-I[i]);s+=d*d;if(d>*mx)*mx=d;}return s>0?-10*log10(s/(N*N)):999;}
static void bc4(void){ for(int by=0;by<N;by+=4)for(int bx=0;bx<N;bx+=4){float lo=9,hi=-9; for(int k=0;k<16;k++){float v=I[(by+k/4)*N+bx+k%4];lo=fminf(lo,v);hi=fmaxf(hi,v);}
  lo=floorf(lo*255)/255;hi=ceilf(hi*255)/255; for(int k=0;k<16;k++){int i=(by+k/4)*N+bx+k%4; float q=hi>lo?roundf((I[i]-lo)/(hi-lo)*7)/7:0;R[i]=lo+q*(hi-lo);}}}
static float c[N*N];
int main(void){ const char*nm[]={"hard shadow, point lamp","soft shadow, disc lamp r=12","hard shadow x noisy floor albedo"};
  for(int m=0;m<3;m++){ make(m==1?12.f:0.f,m==2); fwd(); double mx; memcpy(R,H,sizeof H); inv(); double p=psnr(&mx);
    printf("\n%s | round-trip max err %.1e %s\n",nm[m],mx,mx<1e-4?"PASS":"FAIL"); (void)p;
    for(int i=0;i<N*N;i++){ c[i]=fabsf(H[i]); }
    qsort(c,N*N,4,cmp);
    double pc[]={.0025,.005,.01,.02,.05,.10}; for(int k=0;k<6;k++){ int K=(int)(pc[k]*N*N); float th=c[K-1]; int kept=0; for(int i=0;i<N*N;i++){int g=fabsf(H[i])>=th;R[i]=g?H[i]:0;kept+=g;} inv(); p=psnr(&mx);
      printf("  haar keep %5.2f%% (%6d) @16b coeff+8b index = %.2f bpp  PSNR %.1f dB  max err %.3f\n",100.*kept/(N*N),kept,24.*kept/(N*N),p,mx);}
    bc4(); p=psnr(&mx); printf("  BC4-style 4x4 min/max, 3-bit idx         = 4.00 bpp  PSNR %.1f dB  max err %.3f\n",p,mx); }
  printf("\nper-texel point decode, full-depth 2D Haar: 1+3*log2(%d) = %d coefficient lookups (x4 for bilinear, unless cached); 8x8 local Haar: 10; BC: 1 fetch\n",N,1+3*LG); return 0; }
