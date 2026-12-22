// Own CPU measurement: cost to build a UI instance buffer and to bin it into 16 px tiles. No GPU involved.
// gcc -O2 -march=x86-64-v2 batch_bench.c -o batch_bench -lm && ./batch_bench
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
typedef struct{float x,y,w,h; uint16_t uv[4]; uint32_t color,border; uint16_t xform,clip,tex; uint8_t kind,flags; float radius,param; uint16_t radii4_or_seed[4]; uint32_t _spare[2];}Inst; // 48 used + 16 spare
typedef struct{float x,y,w,h;uint32_t color;uint16_t glyph,xform,clip;uint8_t kind,layer;uint32_t seq;}Item;
_Static_assert(sizeof(Inst)==64,"Inst must stay 64 bytes");
static double now(){struct timespec t;clock_gettime(CLOCK_MONOTONIC,&t);return t.tv_sec*1e3+t.tv_nsec*1e-6;}
static int cd(const void*a,const void*b){double x=*(double*)a,y=*(double*)b;return(x>y)-(x<y);}
static uint32_t s=1;static uint32_t r(){s^=s<<13;s^=s>>17;s^=s<<5;return s;}
static uint16_t uvt[4096][4];
int main(){int Ns[]={1000,10000,100000};for(int q=0;q<3;q++){int N=Ns[q];
  Item*it=malloc(N*sizeof*it);Inst*o=aligned_alloc(64,N*sizeof*o);uint64_t*k=malloc(N*8),*t=malloc(N*8);
  for(int i=0;i<4096;i++)for(int j=0;j<4;j++)uvt[i][j]=r();
  for(int i=0;i<N;i++){it[i]=(Item){r()%1900,r()%1060,12+r()%8,16+r()%8,r(),r()%4096,r()%64,r()%32,r()%6,r()%16,i};}
  double T[4][501];uint64_t sum=0,refs=0;
  for(int n=0;n<501;n++){double a=now();
    for(int i=0;i<N;i++)k[i]=(uint64_t)it[i].layer<<32|i; // layer, then submission order
    uint32_t c[257]={0};for(int i=0;i<N;i++)c[(k[i]>>32)+1]++;for(int i=0;i<256;i++)c[i+1]+=c[i];for(int i=0;i<N;i++)t[c[k[i]>>32]++]=k[i];
    double b=now();
    for(int i=0;i<N;i++){const Item*e=&it[(uint32_t)t[i]];Inst v={e->x,e->y,e->w,e->h,{0},e->color,0,e->xform,e->clip,0,e->kind,0,4.f,0,{0},{0}};memcpy(v.uv,uvt[e->glyph],8);o[i]=v;}
    double d=now();
    static uint32_t cnt[120*68+1];memset(cnt,0,sizeof cnt);refs=0;
    for(int i=0;i<N;i++){int x0=(int)o[i].x>>4,y0=(int)o[i].y>>4,x1=(int)(o[i].x+o[i].w)>>4,y1=(int)(o[i].y+o[i].h)>>4;if(x1>119)x1=119;if(y1>67)y1=67;for(int y=y0;y<=y1;y++)for(int x=x0;x<=x1;x++){cnt[y*120+x]++;refs++;}}
    double e=now();T[0][n]=b-a;T[1][n]=d-b;T[2][n]=e-d;T[3][n]=e-a;sum+=o[n%N].color+cnt[n%8160];}
  for(int j=0;j<4;j++)qsort(T[j],501,8,cd);
  printf("N=%6d  bytes=%8zu  median ms: layer-sort %.4f  write %.4f  tile-count(1920x1080,16px) %.4f  total %.4f (p99 %.4f)  tile refs/inst %.2f  [%llu]\n",N,N*sizeof(Inst),T[0][250],T[1][250],T[2][250],T[3][250],T[3][495],(double)refs/N,(unsigned long long)(sum&1));
  free(it);free(o);free(k);free(t);}}
