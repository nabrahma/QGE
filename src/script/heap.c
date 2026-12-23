#include "script/heap.h"
#include <assert.h>
#include <string.h>

// AddressSanitizer cannot see blocks inside the big one, so tell it which bytes are in use.
#if defined(__has_feature)
#if __has_feature(address_sanitizer)
#define HEAP_ASAN 1
#endif
#endif
#if defined(__SANITIZE_ADDRESS__) || defined(HEAP_ASAN)
void __asan_poison_memory_region(void const volatile *p, size_t n);
void __asan_unpoison_memory_region(void const volatile *p, size_t n);
#define POISON(p, n) __asan_poison_memory_region((p), (n))
#define UNPOISON(p, n) __asan_unpoison_memory_region((p), (n))
#else
#define POISON(p, n) ((void)(p), (void)(n))
#define UNPOISON(p, n) ((void)(p), (void)(n))
#endif

enum { UNIT = 16, SMALL_MAX = HEAP_SMALL_BINS * UNIT };
_Static_assert(sizeof(FreeBlock) <= UNIT, "every free block has room for its list entry");

static int bin_of(size_t bytes, size_t *size) {
    if (bytes > HEAP_BLOCK_MAX) return -1;
    if (bytes <= SMALL_MAX) {
        size_t units = (bytes + UNIT - 1) / UNIT;
        *size = units * UNIT;
        return (int)units - 1;
    }
    int bin = HEAP_SMALL_BINS;
    for (*size = 2 * SMALL_MAX; *size < bytes; *size *= 2) bin++;
    return bin;
}

static void put_in_bin(Heap *h, void *p, int bin, size_t size) {
    UNPOISON(p, sizeof(FreeBlock));
    POISON((uint8_t *)p + UNIT, size - UNIT);
    FreeBlock *block = p;
    block->next = h->bins[bin];
    h->bins[bin] = block;
}

// Frees any multiple of 16 bytes. A short piece is exactly one small block.
static void put_run(Heap *h, void *p, size_t bytes) {
    size_t size;
    if (bytes <= SMALL_MAX) { put_in_bin(h, p, bin_of(bytes, &size), bytes); return; }
    UNPOISON(p, sizeof(FreeBlock));
    POISON((uint8_t *)p + UNIT, bytes - UNIT);
    FreeBlock *run = p;
    run->bytes = bytes;
    run->next = h->runs;
    h->runs = run;
}

static void *cut_from_run(Heap *h, size_t size) {
    for (FreeBlock **at = &h->runs; *at; at = &(*at)->next) {
        FreeBlock *run = *at;
        if (run->bytes < size) continue;
        size_t rest = run->bytes - size;
        *at = run->next;
        if (rest) put_run(h, (uint8_t *)run + size, rest);
        return run;
    }
    return NULL;
}

static void mark_free(Heap *h, const void *p, size_t bytes) {
    size_t unit = (size_t)((const uint8_t *)p - h->base) / UNIT;
    for (size_t end = unit + bytes / UNIT; unit < end; unit++) h->free_units[unit / 64] |= 1ull << (unit % 64);
}

// Everything has been handed out at least once. Join free neighbours, so that memory which held
// small blocks can hold large ones: a script that filled it all must not block the next reload.
static void join_neighbours(Heap *h) {
    size_t units = h->bytes / UNIT;
    memset(h->free_units, 0, (units + 63) / 64 * sizeof *h->free_units);
    for (int bin = 0; bin < HEAP_BINS; bin++) {
        size_t size = bin < HEAP_SMALL_BINS ? (size_t)(bin + 1) * UNIT : (size_t)(2 * SMALL_MAX) << (bin - HEAP_SMALL_BINS);
        for (FreeBlock *b = h->bins[bin]; b; b = b->next) mark_free(h, b, size);
        h->bins[bin] = NULL;
    }
    for (FreeBlock *run = h->runs; run; run = run->next) mark_free(h, run, run->bytes);
    h->runs = NULL;
    for (size_t unit = 0; unit < units;) {
        if (unit % 64 == 0 && h->free_units[unit / 64] == 0) { unit += 64; continue; }
        if (!(h->free_units[unit / 64] >> (unit % 64) & 1)) { unit++; continue; }
        size_t first = unit;
        while (unit < units && h->free_units[unit / 64] >> (unit % 64) & 1) unit++;
        put_run(h, h->base + first * UNIT, (unit - first) * UNIT);
    }
}

static void *take(Heap *h, int bin, size_t size) {
    FreeBlock *b = h->bins[bin];
    if (b) { h->bins[bin] = b->next; return b; }
    return cut_from_run(h, size);
}

void heap_init(Heap *h, void *memory, size_t bytes) {
    assert((uintptr_t)memory % UNIT == 0);
    UNPOISON(memory, bytes);
    size_t bitmap = (bytes / UNIT + 63) / 64 * sizeof(uint64_t);
    bitmap = (bitmap + UNIT - 1) / UNIT * UNIT;
    assert(bytes > bitmap + SMALL_MAX);
    *h = (Heap){.free_units = memory, .base = (uint8_t *)memory + bitmap, .bytes = (bytes - bitmap) / UNIT * UNIT};
    h->limit = h->bytes;
    put_run(h, h->base, h->bytes);
}

void heap_release(Heap *h) { UNPOISON(h->base, h->bytes); }

void *heap_realloc(Heap *h, void *p, size_t old, size_t bytes) {
    size_t old_size = 0, size = 0;
    int old_bin = p ? bin_of(old, &old_size) : -1;
    if (bytes == 0) {
        if (p) put_in_bin(h, p, old_bin, old_size);
        h->used -= old_size;
        return NULL;
    }
    int bin = bin_of(bytes, &size);
    if (bin < 0) return NULL;
    if (p && bin == old_bin) {
        UNPOISON(p, bytes);
        POISON((uint8_t *)p + bytes, size - bytes);
        return p;
    }
    bool shrinks = size < old_size;
    void *q = NULL;
    if (shrinks || h->used - old_size + size <= h->limit) {
        q = take(h, bin, size);
        if (!q && !shrinks) {
            join_neighbours(h);
            q = take(h, bin, size);
        }
    }
    if (!q && shrinks) {   // stay where it is and free the tail
        put_run(h, (uint8_t *)p + size, old_size - size);
        q = p;
    }
    if (!q) return NULL;
    h->used += size - old_size;
    if (h->used > h->peak) h->peak = h->used;
    UNPOISON(q, bytes);
    POISON((uint8_t *)q + bytes, size - bytes);
    if (p && q != p) {
        memcpy(q, p, old < bytes ? old : bytes);
        put_in_bin(h, p, old_bin, old_size);
    }
    return q;
}
