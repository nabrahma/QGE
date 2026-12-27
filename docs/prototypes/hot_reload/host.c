// Host: owns persistent memory; loads a uniquely named COPY of the module; swaps at a frame boundary.
#define _GNU_SOURCE
#include "game_api.h"
#include <dlfcn.h>
#include <elf.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include <unistd.h>
#include <sys/wait.h>
#define MEM_CAP 4096
#define MAX_FIELDS 256
typedef struct { void *lib; GameApi api; FieldDesc fields[MAX_FIELDS]; char path[256]; } Module;
static double now_ms(void){ struct timespec t; clock_gettime(CLOCK_MONOTONIC,&t); return t.tv_sec*1e3+t.tv_nsec*1e-6; }
static int copy_file(const char *src,const char *dst){ FILE *a=fopen(src,"rb"),*b=a?fopen(dst,"wb"):NULL; if(!b){ if(a)fclose(a); return 0; }
    char buf[65536]; size_t n; int ok=1; while((n=fread(buf,1,sizeof buf,a))>0) if(fwrite(buf,1,n,b)!=n) ok=0;
    fclose(a); if(fclose(b)!=0) ok=0; return ok; }
// A half-written .so passes dlopen's header checks and then dies with SIGBUS on the first touch of a missing page,
// so reject incomplete images first. Linkers put the section header table last, which makes this a cheap length check.
static int image_complete(const char *path){ Elf64_Ehdr h; FILE *f=fopen(path,"rb"); if(!f) return 0;
    int ok=fread(&h,sizeof h,1,f)==1&&!memcmp(h.e_ident,ELFMAG,SELFMAG); fseek(f,0,SEEK_END); long n=ftell(f); fclose(f);
    return ok&&h.e_shoff+(uint64_t)h.e_shnum*h.e_shentsize<=(uint64_t)n; }
static int g_validate=1;
static int module_load(Module *m,const char *src,int version){
    memset(m,0,sizeof *m);
    snprintf(m->path,sizeof m->path,"./live_%d_%d.so",(int)getpid(),version);   // unique name: loader caches by path/inode, Windows locks the file
    if(!copy_file(src,m->path)) return 0;
    if(g_validate&&!image_complete(m->path)) return 0;
    m->lib=dlopen(m->path,RTLD_NOW|RTLD_LOCAL); if(!m->lib){ fprintf(stderr,"%s\n",dlerror()); return 0; }
    GetGameApiFn get; *(void**)&get=dlsym(m->lib,"get_game_api"); if(!get) return 0;
    const GameApi *a=get(); if(a->api_version!=GAME_API_VERSION||a->mem_size>MEM_CAP||a->field_count>MAX_FIELDS) return 0;
    m->api=*a; memcpy(m->fields,a->fields,a->field_count*sizeof(FieldDesc)); return 1; }
static void module_unload(Module *m){ if(m->lib) dlclose(m->lib); unlink(m->path); m->lib=NULL; }
typedef enum { KEEP, MIGRATED } ReloadKind;
// Same hash: keep bytes. Different hash: init a fresh block, then copy fields matching by (name,type,size).
static ReloadKind module_swap(Module *cur,Module *next,uint8_t *mem){
    ReloadKind k=KEEP;
    if(cur->api.layout_hash!=next->api.layout_hash){
        uint8_t fresh[MEM_CAP]; next->api.init(fresh);
        for(uint32_t i=0;i<next->api.field_count;i++) for(uint32_t j=0;j<cur->api.field_count;j++){
            const FieldDesc *n=&next->fields[i],*o=&cur->fields[j];
            if(n->name_hash==o->name_hash&&n->type_hash==o->type_hash&&n->size==o->size) memcpy(fresh+n->offset,mem+o->offset,n->size); }
        memcpy(mem,fresh,next->api.mem_size); k=MIGRATED; }
    Module old=*cur; *cur=*next; module_unload(&old); return k; }
static uint32_t get_u32(const Module *m,const uint8_t *mem,const char *name){ uint32_t h=2166136261u,v=0xdeadbeef; for(const char*s=name;*s;s++) h=(h^(uint8_t)*s)*16777619u;
    for(uint32_t i=0;i<m->api.field_count;i++) if(m->fields[i].name_hash==h) memcpy(&v,mem+m->fields[i].offset,4); return v; }
static int fails=0;
#define CHECK(c) do{ int ok_=(c); printf("  %-4s %s\n",ok_?"ok":"FAIL",#c); if(!ok_) fails++; }while(0)

int main(int argc,char **argv){
    setvbuf(stdout,NULL,_IONBF,0);
    if(argc==3&&!strcmp(argv[1],"bench")){                // compile command given: edit->running latency
        static uint8_t mem[MEM_CAP]; Module cur,next; int n=21; double tc[64],tr[64],tm[64];
        if(system(argv[2])!=0||!module_load(&cur,"./game.so",0)) return 1; cur.api.init(mem);
        for(int i=0;i<n;i++){ double a=now_ms(); if(system(argv[2])!=0) return 1; double b=now_ms();
            if(!module_load(&next,"./game.so",i+1)) return 1; double c=now_ms(); module_swap(&cur,&next,mem); double d=now_ms(); cur.api.update(mem,1/60.f);
            tc[i]=b-a; tr[i]=c-b; tm[i]=d-c; }
        #define SORT(x) for(int i=0;i<n;i++) for(int j=i+1;j<n;j++) if(x[j]<x[i]){ double t=x[i]; x[i]=x[j]; x[j]=t; }
        SORT(tc) SORT(tr) SORT(tm)
        printf("compile+link median %.1f ms (min %.1f, max %.1f) | copy+dlopen+dlsym median %.3f ms | swap+dlclose median %.3f ms\n",tc[n/2],tc[0],tc[n-1],tr[n/2],tm[n/2]);
        CHECK(get_u32(&cur,mem,"frame")==(uint32_t)n); module_unload(&cur); return fails; }
    static uint8_t mem[MEM_CAP]; Module cur,next;
    if(!module_load(&cur,"./v1.so",0)) return 1; cur.api.init(mem);
    for(int i=0;i<10;i++) cur.api.update(mem,1/60.f);
    printf("T1 code-only change keeps state\n"); if(!module_load(&next,"./v2.so",1)) return 1;
    CHECK(module_swap(&cur,&next,mem)==KEEP); cur.api.update(mem,1/60.f);
    CHECK(get_u32(&cur,mem,"frame")==20); CHECK(get_u32(&cur,mem,"gold")==100);
    printf("T2 swapped fields: sizeof is equal, layout hash differs\n"); if(!module_load(&next,"./v3_swapped.so",2)) return 1;
    CHECK(next.api.mem_size==cur.api.mem_size); CHECK(next.api.layout_hash!=cur.api.layout_hash);
    { uint32_t wrong; memcpy(&wrong,mem+next.fields[4].offset,4); printf("  note: size-only check would read gold=%u instead of 100\n",wrong); }
    CHECK(module_swap(&cur,&next,mem)==MIGRATED); CHECK(get_u32(&cur,mem,"gold")==100); CHECK(get_u32(&cur,mem,"docs_stamped")==7);
    printf("T3 field added in the middle\n"); if(!module_load(&next,"./v4_added.so",3)) return 1;
    CHECK(module_swap(&cur,&next,mem)==MIGRATED); CHECK(get_u32(&cur,mem,"frame")==20); CHECK(get_u32(&cur,mem,"combo")==0); CHECK(get_u32(&cur,mem,"gold")==100);
    printf("T4 truncated module is rejected, old code keeps running\n"); CHECK(!module_load(&next,"./broken.so",4)); unlink(next.path);
    { pid_t q=fork(); if(!q){ g_validate=0; module_load(&next,"./broken.so",5); _exit(0); } int s2; waitpid(q,&s2,0);
      if(WIFSIGNALED(s2)) printf("  note: without the length check, dlopen of the same file kills the process with signal %d\n",WTERMSIG(s2)); }
    cur.api.update(mem,1/60.f); CHECK(get_u32(&cur,mem,"frame")>20);
    printf("T5 string literal from an unloaded module is a dangling pointer\n"); const char *lit=cur.api.label(); printf("  before: \"%s\"\n",lit); fflush(stdout);
    pid_t p=fork(); if(!p){ module_unload(&cur); volatile char c=lit[0]; (void)c; _exit(0); } int st; waitpid(p,&st,0);
    if(WIFSIGNALED(st)) printf("  after dlclose: child killed by signal %d\n",WTERMSIG(st)); CHECK(WIFSIGNALED(st));
    module_unload(&cur); printf("%s\n",fails?"FAILED":"ALL PASSED"); return fails; }
