// The memory behind Lua: one fixed block, never malloc. Private to script.
#ifndef QGE_SCRIPT_HEAP_H
#define QGE_SCRIPT_HEAP_H
#include "base/base.h"

enum { HEAP_SMALL_BINS = 32, HEAP_BINS = 43, HEAP_BLOCK_MAX = 1024 * 1024 };
typedef struct FreeBlock { struct FreeBlock *next; size_t bytes; } FreeBlock;   // `bytes` is set in runs only
typedef struct {
    uint8_t   *base;
    size_t     bytes, used, peak;
    size_t     limit;                  // requests that would raise `used` above this fail
    FreeBlock *bins[HEAP_BINS];        // free blocks of 16, 32, ... 512 bytes, then 1 KiB, 2 KiB, ... 1 MiB
    FreeBlock *runs;                   // free memory in larger pieces, which blocks are cut from
    uint64_t  *free_units;             // one bit per 16 bytes, for joining neighbours
} Heap;

void  heap_init(Heap *h, void *memory, size_t bytes);              // memory is aligned to 16
void  heap_release(Heap *h);                                       // makes all of it ordinary memory again
void *heap_realloc(Heap *h, void *p, size_t old, size_t bytes);    // what lua_Alloc wants; NULL when full; shrinking never fails
#endif
