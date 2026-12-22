// Shared by host and game module. Plain C, no pointers into the module are stored in GameMem.
#ifndef GAME_API_H
#define GAME_API_H
#include <stdint.h>
#include <stddef.h>
typedef struct { const char *name; uint32_t name_hash, type_hash, offset, size; } FieldDesc;
typedef struct {
    uint32_t api_version;               // bump when this table itself changes
    uint32_t mem_size, field_count;
    uint64_t layout_hash;               // over (name, type, offset, size) of every field
    const FieldDesc *fields;            // lives in the module: host must copy it before unload
    void (*init)(void *mem);
    void (*update)(void *mem, float dt);
    const char *(*label)(void);         // returns a string literal: dangling after unload
} GameApi;
#define GAME_API_VERSION 1u
typedef const GameApi *(*GetGameApiFn)(void);
#endif
