// Memory, handles, random numbers, hashing and trigonometry. Every module may include this.
#ifndef QGE_BASE_H
#define QGE_BASE_H
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#ifdef __cplusplus
#define _Static_assert static_assert                      // tools/cook reads this header too, and g++ does not know the word of C
#endif

// ---- arenas ----
// An arena hands out memory by moving `pos` and frees everything by moving it back. Builds with asserts
// fill freed memory with 0xDD, and AddressSanitizer reports any use of it.
typedef struct { uint8_t *base; size_t pos, cap, peak; } Arena;   // one owner thread each
_Static_assert(sizeof(Arena) == 32, "Arena");

Arena arena_make(void *memory, size_t bytes);
void *arena_push(Arena *a, size_t bytes, size_t align);   // not cleared; NULL when full; align is a power of two
void *arena_push_zero(Arena *a, size_t bytes, size_t align);
void  arena_pop_to(Arena *a, size_t pos);                 // frees everything pushed since a->pos was `pos`
#define PUSH_ARRAY(arena, type, count) ((type *)arena_push_zero((arena), sizeof(type) * (count), _Alignof(type)))

typedef struct {
    Arena    permanent;     // lives as long as the program
    Arena    level;         // until the game or the scene changes
    Arena    frame[2];      // memory_next_frame swaps them, so last frame's data stays readable
    Arena    scratch[2];    // for one function: scratch_begin, scratch_end
    uint32_t frame_index;
} Memory;
typedef struct { size_t permanent, level, frame, scratch; } MemorySizes;   // bytes; frame and scratch count twice

size_t memory_bytes(const MemorySizes *sizes);                             // what memory_init needs
bool   memory_init(Memory *m, void *block, size_t bytes, const MemorySizes *sizes);
Arena *memory_frame(Memory *m);                                            // this frame's arena
void   memory_next_frame(Memory *m);

typedef struct { Arena *arena; size_t pos; } Scratch;
Scratch scratch_begin(Memory *m, const Arena *result);   // never the arena the caller returns its result in
void    scratch_end(Scratch s);

// ---- generational handles ----
// Live items are dense in 0..count. Removing one moves the last item into its place, so sort by a
// stable key before the order matters. A handle to a removed item is never valid again.
enum { ITEM_CAP = 4096 };
#define ITEM_NONE UINT32_MAX
typedef uint32_t Handle;                                          // slot | generation << 16; 0 is invalid
typedef struct {
    float    x[ITEM_CAP], y[ITEM_CAP];
    uint32_t sprite[ITEM_CAP];
    uint16_t dense_to_slot[ITEM_CAP], slot_to_dense[ITEM_CAP], gen[ITEM_CAP];
    uint32_t count, cap;                                          // cap shrinks when a slot runs out of generations
} ItemPool;
_Static_assert(sizeof(ItemPool) == 18 * ITEM_CAP + 8, "ItemPool");

void     pool_init(ItemPool *p);
Handle   pool_add(ItemPool *p);                    // 0 when full
uint32_t pool_find(const ItemPool *p, Handle h);   // dense index or ITEM_NONE
bool     pool_remove(ItemPool *p, Handle h);       // false for a stale handle

// ---- random numbers: PCG32, one stream per system ----
typedef struct { uint64_t state, inc; } Pcg32;
void     pcg32_seed(Pcg32 *r, uint64_t seed, uint64_t stream);
uint32_t pcg32_next(Pcg32 *r);
uint32_t pcg32_below(Pcg32 *r, uint32_t n);        // 0 to n-1, all equally likely; n > 0

// ---- hashing: FNV-1a. Hash named fields, never whole structs: padding bytes differ between builds. ----
#define HASH_START 14695981039346656037ull
uint64_t hash_bytes(uint64_t hash, const void *data, size_t bytes);
uint32_t hash_name(const char *name);              // 32 bits, for names stored in saves

// ---- text files of ours: "[section]" and "key = value" lines, # for remarks ----
// Points into the text; nothing is copied. A line that is neither has key NULL. False at the end.
typedef struct { const char *key, *value; uint32_t key_bytes, value_bytes, number; bool section; } TextLine;   // number: from 1
bool text_line(const char **at, const char *end, TextLine *line);        // start with line->number = 0
bool text_is(const char *text, uint32_t bytes, const char *word);
bool text_number(const char **at, const char *end, float *out);          // the next number after spaces; the same float everywhere
void text_put_number(char *out, uint32_t cap, float value);              // the shortest text that text_number reads back exactly

// ---- trigonometry ----
// For game state: a 16-bit angle, 65536 = one turn, 1024 steps. Q15: 32768 = 1.0, so quarter turns are exact.
int32_t sin_q15(uint16_t angle);
int32_t cos_q15(uint16_t angle);
// For drawing, and for the floats of src/world (PRD R10): radians, the same bits from every compiler. Outside +-1e6, and for NaN, the angle counts as 0.
float eng_sinf(float radians);
float eng_cosf(float radians);
// The angle of the direction (x, y) in radians, -pi to pi, the same bits from every compiler, so game state may use it.
// 0 when both are 0, and when one of them is NaN or infinite.
float eng_atan2f(float y, float x);

// ---- parallel_for: chunk borders depend on count and grain only ----
typedef void RangeFn(void *ctx, uint32_t begin, uint32_t end);
void parallel_for(uint32_t count, uint32_t grain, RangeFn *fn, void *ctx);   // serial until M12

// ---- packed sound: qoa.c ----
// Sound in a fifth of its size: the Quite OK Audio format (Dominic Szablewski, 2023; qoaformat.org, the specification is CC0).
// Every sample is guessed from the four before it, and 3 bits say how far off the guess was. Whole numbers only, and so
// cheap to read that the mixer does it while it plays.
//   A file: 8 bytes, then frames of 256 slices for each channel. A frame begins with 8 bytes and the state of each channel, so
//   one can begin to read at every frame. A slice is 8 bytes and has 20 samples. The slices of the channels take turns.
enum { QOA_SLICE = 20, QOA_FRAME = 256 * QOA_SLICE, QOA_CHANNELS = 2 };

size_t qoa_bytes(uint32_t frames, uint32_t channels);      // of the whole file, for frames of samples in 1 or 2 channels at 48 kHz
void   qoa_encode(const int16_t *samples, uint32_t frames, uint32_t channels, uint8_t *out);      // channels side by side; out: qoa_bytes

// Reads slices in any order, fastest one after the other. Set it to zeros first. Any bytes are safe input, as long as there are qoa_bytes of them.
typedef struct {
    uint32_t next;                                         // the slice that `past` and `weight` are ready for
    bool     ready;
    int32_t  past[QOA_CHANNELS][4], weight[QOA_CHANNELS][4];
} QoaReader;
void   qoa_slice(QoaReader *r, const uint8_t *file, uint32_t channels, uint32_t slice, int16_t out[QOA_SLICE][2]);     // one channel goes to both ears

// ---- packed pictures ----
// How large a picture is as BC7 with all its smaller levels: for the cook tool, the blobs and the graphics card.
static inline uint32_t packed_levels(uint32_t w, uint32_t h) {     // down to where the shorter side has one texel, as the GPU's own
    uint32_t n = 1;
    for (uint32_t side = w < h ? w : h; side > 1; side >>= 1) n++;
    return n;
}
static inline size_t packed_bytes(uint32_t w, uint32_t h) {        // 16 for 4 by 4 texels; what sticks out of the picture is stored too
    size_t bytes = 0;
    for (uint32_t n = packed_levels(w, h); n > 0; n--, w >>= 1, h >>= 1) bytes += (size_t)(((w ? w : 1) + 3) / 4) * (((h ? h : 1) + 3) / 4) * 16;
    return bytes;
}
#endif
