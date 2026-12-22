#include "game_api.h"
#include <string.h>
#ifndef STEP
#define STEP 1
#endif
// Single source of truth for the persistent state: X-macro -> struct + reflection table.
#if defined(LAYOUT_ADDED)              // new field in the middle: size changes
#define FIELDS(X) X(uint32_t,frame) X(uint32_t,combo) X(float,player_x) X(float,player_y) X(uint32_t,gold) X(uint32_t,docs_stamped)
#elif defined(LAYOUT_SWAPPED)          // same sizeof, two fields swapped: a size check cannot see it
#define FIELDS(X) X(uint32_t,frame) X(float,player_x) X(float,player_y) X(uint32_t,docs_stamped) X(uint32_t,gold)
#else
#define FIELDS(X) X(uint32_t,frame) X(float,player_x) X(float,player_y) X(uint32_t,gold) X(uint32_t,docs_stamped)
#endif
#define DECL(t,n) t n;
typedef struct { FIELDS(DECL) } GameMem;

static uint32_t fnv32(const char *s){ uint32_t h=2166136261u; while(*s){ h=(h^(uint8_t)*s++)*16777619u; } return h; }
static uint64_t mix(uint64_t h, uint32_t v){ for(int i=0;i<4;i++){ h=(h^((v>>(8*i))&255u))*1099511628211ull; } return h; }

static void game_init(void *m){ GameMem *g=m; memset(g,0,sizeof *g); g->gold=100; g->docs_stamped=7; }
static void game_update(void *m, float dt){ GameMem *g=m; g->frame+=STEP; g->player_x+=dt*60.0f; }
static const char *game_label(void){ return "game module build step"; }

#define DESC(t,n) { #n, 0, 0, (uint32_t)offsetof(GameMem,n), (uint32_t)sizeof(t) },
#define TYPE(t,n) #t,
static FieldDesc g_fields[] = { FIELDS(DESC) };
static const char *g_types[] = { FIELDS(TYPE) };
static GameApi g_api;

__attribute__((visibility("default"))) const GameApi *get_game_api(void){
    uint32_t n=(uint32_t)(sizeof g_fields/sizeof g_fields[0]); uint64_t h=14695981039346656037ull;
    for(uint32_t i=0;i<n;i++){ FieldDesc *f=&g_fields[i]; f->name_hash=fnv32(f->name); f->type_hash=fnv32(g_types[i]);
        h=mix(h,f->name_hash); h=mix(h,f->type_hash); h=mix(h,f->offset); h=mix(h,f->size); }
    g_api=(GameApi){ GAME_API_VERSION,(uint32_t)sizeof(GameMem),n,h,g_fields,game_init,game_update,game_label };
    return &g_api;
}
#ifdef FAT_MODULE
#include "fat.inc"                     // synthetic extra code to emulate a larger unity build
#endif
