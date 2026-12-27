// The compiler settings the engine relies on are checked here, next to the code that needs them.
#include "base/base.h"
#include <assert.h>
#include <limits.h>
#include <stdio.h>
#include <string.h>

#ifdef __FAST_MATH__
#error "-ffast-math is not allowed: replays would differ between compilers (PRD R1)"
#endif
_Static_assert(CHAR_BIT == 8 && sizeof(void *) == 8, "QGE needs a 64-bit machine");

// ---- arenas ----
#if defined(__has_feature)
#if __has_feature(address_sanitizer)
#define QGE_ASAN 1
#endif
#endif
#if defined(__SANITIZE_ADDRESS__) || defined(QGE_ASAN)
void __asan_poison_memory_region(void const volatile *p, size_t n);
void __asan_unpoison_memory_region(void const volatile *p, size_t n);
#define POISON(p, n) __asan_poison_memory_region((p), (n))
#define UNPOISON(p, n) __asan_unpoison_memory_region((p), (n))
#else
#define POISON(p, n) ((void)(p), (void)(n))
#define UNPOISON(p, n) ((void)(p), (void)(n))
#endif

Arena arena_make(void *memory, size_t bytes) {
    POISON(memory, bytes);
    return (Arena){.base = memory, .cap = bytes};
}

void *arena_push(Arena *a, size_t bytes, size_t align) {
    assert(align && (align & (align - 1)) == 0);
    size_t start = a->pos + (size_t)(-(uintptr_t)(a->base + a->pos) & (align - 1));
    if (start > a->cap || a->cap - start < bytes) return NULL;
    a->pos = start + bytes;
    if (a->pos > a->peak) a->peak = a->pos;
    UNPOISON(a->base + start, bytes);
    return a->base + start;
}

void *arena_push_zero(Arena *a, size_t bytes, size_t align) {
    void *p = arena_push(a, bytes, align);
    if (p) memset(p, 0, bytes);
    return p;
}

void arena_pop_to(Arena *a, size_t pos) {
    assert(pos <= a->pos);
#ifndef NDEBUG
    UNPOISON(a->base + pos, a->pos - pos);   // alignment gaps are still poisoned
    memset(a->base + pos, 0xDD, a->pos - pos);
#endif
    POISON(a->base + pos, a->pos - pos);
    a->pos = pos;
}

enum { ARENA_ALIGN = 64 };
static size_t round_up(size_t n) { return (n + ARENA_ALIGN - 1) & ~(size_t)(ARENA_ALIGN - 1); }

size_t memory_bytes(const MemorySizes *s) {
    return round_up(s->permanent) + round_up(s->level) + 2 * round_up(s->frame) + 2 * round_up(s->scratch) + ARENA_ALIGN;
}

bool memory_init(Memory *m, void *block, size_t bytes, const MemorySizes *s) {
    if (!block || bytes < memory_bytes(s)) return false;
    uint8_t *at = (uint8_t *)block + (size_t)(-(uintptr_t)block & (ARENA_ALIGN - 1));
    Arena *const arenas[] = {&m->permanent, &m->level, &m->frame[0], &m->frame[1], &m->scratch[0], &m->scratch[1]};
    const size_t sizes[] = {s->permanent, s->level, s->frame, s->frame, s->scratch, s->scratch};
    for (size_t i = 0; i < sizeof arenas / sizeof *arenas; i++) {
        *arenas[i] = arena_make(at, round_up(sizes[i]));
        at += round_up(sizes[i]);
    }
    m->frame_index = 0;
    return true;
}

Arena *memory_frame(Memory *m) { return &m->frame[m->frame_index]; }

void memory_next_frame(Memory *m) {
    m->frame_index ^= 1;
    arena_pop_to(memory_frame(m), 0);
}

Scratch scratch_begin(Memory *m, const Arena *result) {
    Arena *a = &m->scratch[result == &m->scratch[0]];
    return (Scratch){a, a->pos};
}

void scratch_end(Scratch s) { arena_pop_to(s.arena, s.pos); }

// ---- generational handles ----
// Past `count`, dense_to_slot is the list of free slots.
void pool_init(ItemPool *p) {
    p->count = 0;
    p->cap = ITEM_CAP;
    for (uint32_t i = 0; i < ITEM_CAP; i++) {
        p->dense_to_slot[i] = (uint16_t)i;
        p->slot_to_dense[i] = 0;
        p->gen[i] = 1;
    }
}

uint32_t pool_find(const ItemPool *p, Handle h) {
    uint32_t slot = h & 0xFFFFu, gen = h >> 16;
    if (gen == 0 || slot >= ITEM_CAP || p->gen[slot] != gen) return ITEM_NONE;
    uint32_t d = p->slot_to_dense[slot];
    return d < p->count && p->dense_to_slot[d] == slot ? d : ITEM_NONE;   // a free slot's next handle is not live yet
}

Handle pool_add(ItemPool *p) {
    if (p->count == p->cap) return 0;
    uint32_t d = p->count++, slot = p->dense_to_slot[d];
    p->slot_to_dense[slot] = (uint16_t)d;
    p->x[d] = p->y[d] = 0;
    p->sprite[d] = 0;
    return slot | (uint32_t)p->gen[slot] << 16;
}

bool pool_remove(ItemPool *p, Handle h) {
    uint32_t d = pool_find(p, h);
    if (d == ITEM_NONE) return false;
    uint32_t last = --p->count, slot = h & 0xFFFFu, moved = p->dense_to_slot[last];
    p->x[d] = p->x[last];
    p->y[d] = p->y[last];
    p->sprite[d] = p->sprite[last];
    p->dense_to_slot[d] = (uint16_t)moved;
    p->slot_to_dense[moved] = (uint16_t)d;
    p->dense_to_slot[last] = (uint16_t)slot;
    if (++p->gen[slot] == 0) {   // out of generations: retire the slot, or old handles would come back to life
        uint32_t end = --p->cap;
        p->dense_to_slot[last] = p->dense_to_slot[end];
        p->dense_to_slot[end] = (uint16_t)slot;
    }
    return true;
}

// ---- random numbers ----
uint32_t pcg32_next(Pcg32 *r) {
    uint64_t old = r->state;
    r->state = old * 6364136223846793005ull + r->inc;
    uint32_t x = (uint32_t)(((old >> 18) ^ old) >> 27), turn = (uint32_t)(old >> 59);
    return x >> turn | x << (-turn & 31);
}

void pcg32_seed(Pcg32 *r, uint64_t seed, uint64_t stream) {
    r->state = 0;
    r->inc = stream << 1 | 1;
    pcg32_next(r);
    r->state += seed;
    pcg32_next(r);
}

uint32_t pcg32_below(Pcg32 *r, uint32_t n) {
    assert(n > 0);
    uint32_t reject = -n % n, x;   // the numbers that would make small results likelier
    do x = pcg32_next(r); while (x < reject);
    return x % n;
}

// ---- hashing ----
uint64_t hash_bytes(uint64_t hash, const void *data, size_t bytes) {
    const uint8_t *p = data;
    for (size_t i = 0; i < bytes; i++) hash = (hash ^ p[i]) * 1099511628211ull;
    return hash;
}

uint32_t hash_name(const char *name) {
    uint32_t hash = 2166136261u;
    for (; *name; name++) hash = (hash ^ (uint8_t)*name) * 16777619u;
    return hash;
}

// ---- text files of ours ----
static bool blank(char c) { return c == ' ' || c == '\t' || c == '\r'; }

bool text_line(const char **at, const char *end, TextLine *line) {
    while (*at < end) {
        const char *from = *at, *to = memchr(from, '\n', (size_t)(end - from));
        *at = to ? to + 1 : end;
        if (!to) to = end;
        if (line->number++ == 0 && to - from >= 3 && memcmp(from, "\xEF\xBB\xBF", 3) == 0) from += 3;             // the mark that Notepad and PowerShell put before UTF-8
        while (from < to && blank(*from)) from++;
        while (to > from && blank(to[-1])) to--;
        if (from == to || *from == '#') continue;
        line->key = line->value = NULL;
        line->key_bytes = line->value_bytes = 0;
        line->section = *from == '[' && to[-1] == ']' && to - from > 2;
        if (line->section) {
            line->key = from + 1;
            line->key_bytes = (uint32_t)(to - from - 2);
            return true;
        }
        const char *equals = memchr(from, '=', (size_t)(to - from));
        if (!equals || equals == from) return true;
        const char *key_end = equals, *value = equals + 1;
        while (key_end > from && blank(key_end[-1])) key_end--;
        while (value < to && blank(*value)) value++;
        line->key = from;
        line->key_bytes = (uint32_t)(key_end - from);
        line->value = value;
        line->value_bytes = (uint32_t)(to - value);
        return true;
    }
    return false;
}

// An empty text may be NULL, and memcmp does not take that.
bool text_is(const char *text, uint32_t bytes, const char *word) { return strlen(word) == bytes && (!bytes || memcmp(text, word, bytes) == 0); }

// Digits as one whole number, times or divided by one power of ten: two exact steps and one rounding, so every system agrees.
bool text_number(const char **at, const char *end, float *out) {
    static const double TEN[] = {1, 1e1, 1e2, 1e3, 1e4, 1e5, 1e6, 1e7, 1e8, 1e9, 1e10, 1e11, 1e12, 1e13, 1e14, 1e15, 1e16, 1e17, 1e18, 1e19, 1e20, 1e21, 1e22};
    const char *p = *at;
    while (p < end && blank(*p)) p++;
    bool minus = p < end && *p == '-', digits = false;
    if (p < end && (*p == '-' || *p == '+')) p++;
    uint64_t whole = 0;
    int power = 0, used = 0;
    for (bool point = false; p < end; p++) {
        if (*p == '.' && !point) { point = true; continue; }
        if (*p < '0' || *p > '9') break;
        digits = true;
        if (used < 15) {
            whole = whole * 10 + (uint64_t)(*p - '0');
            used += whole > 0;
            power -= point;
        } else power += !point;
        if (power > 1000 || power < -1000) return false;
    }
    if (!digits) return false;
    if (p + 1 < end && (*p == 'e' || *p == 'E')) {
        const char *q = p + 1;
        bool down = *q == '-';
        int more = 0;
        if (*q == '-' || *q == '+') q++;
        if (q < end && *q >= '0' && *q <= '9') {
            for (; q < end && *q >= '0' && *q <= '9' && more < 1000; q++) more = more * 10 + (*q - '0');
            power += down ? -more : more;
            p = q;
        }
    }
    double value = (double)whole;
    if (whole && (power > 40 || power < -60)) return false;            // larger or smaller than any number we use
    for (; power > 0; power -= power > 22 ? 22 : power) value *= TEN[power > 22 ? 22 : power];
    for (; power < 0; power += power < -22 ? 22 : -power) value /= TEN[power < -22 ? 22 : -power];
    if (value > 3e38) return false;
    *out = (float)(minus ? -value : value);
    *at = p;
    return true;
}

void text_put_number(char *out, uint32_t cap, float value) {
    char text[32];
    if (!(value - value == 0)) value = 0;                              // not a number, or endless
    if (value == 0) value = 0;                                         // no minus zero
    for (int digits = 6; digits <= 9; digits++) {
        const char *at = text;
        float back = 0;
        snprintf(text, sizeof text, "%.*g", digits, (double)value);
        if (text_number(&at, text + strlen(text), &back) && back == value) break;
    }
    snprintf(out, cap, "%s", text);
}

// ---- trigonometry ----
// round(sin(i * pi / 512) * 32768): a quarter of the 1024 steps, the rest is symmetry.
static const uint16_t QUARTER_SINE[257] = {
    0, 201, 402, 603, 804, 1005, 1206, 1407, 1608, 1809, 2009, 2210, 2411, 2611, 2811, 3012,
    3212, 3412, 3612, 3812, 4011, 4211, 4410, 4609, 4808, 5007, 5205, 5404, 5602, 5800, 5998, 6195,
    6393, 6590, 6787, 6983, 7180, 7376, 7571, 7767, 7962, 8157, 8351, 8546, 8740, 8933, 9127, 9319,
    9512, 9704, 9896, 10088, 10279, 10469, 10660, 10850, 11039, 11228, 11417, 11605, 11793, 11980, 12167, 12354,
    12540, 12725, 12910, 13095, 13279, 13463, 13646, 13828, 14010, 14192, 14373, 14553, 14733, 14912, 15091, 15269,
    15447, 15624, 15800, 15976, 16151, 16326, 16500, 16673, 16846, 17018, 17190, 17361, 17531, 17700, 17869, 18037,
    18205, 18372, 18538, 18703, 18868, 19032, 19195, 19358, 19520, 19681, 19841, 20001, 20160, 20318, 20475, 20632,
    20788, 20943, 21097, 21251, 21403, 21555, 21706, 21856, 22006, 22154, 22302, 22449, 22595, 22740, 22884, 23028,
    23170, 23312, 23453, 23593, 23732, 23870, 24008, 24144, 24279, 24414, 24548, 24680, 24812, 24943, 25073, 25202,
    25330, 25457, 25583, 25708, 25833, 25956, 26078, 26199, 26320, 26439, 26557, 26674, 26791, 26906, 27020, 27133,
    27246, 27357, 27467, 27576, 27684, 27791, 27897, 28002, 28106, 28209, 28311, 28411, 28511, 28610, 28707, 28803,
    28899, 28993, 29086, 29178, 29269, 29359, 29448, 29535, 29622, 29707, 29792, 29875, 29957, 30038, 30118, 30196,
    30274, 30350, 30425, 30499, 30572, 30644, 30715, 30784, 30853, 30920, 30986, 31050, 31114, 31177, 31238, 31298,
    31357, 31415, 31471, 31527, 31581, 31634, 31686, 31737, 31786, 31834, 31881, 31927, 31972, 32015, 32058, 32099,
    32138, 32177, 32214, 32251, 32286, 32319, 32352, 32383, 32413, 32442, 32470, 32496, 32522, 32546, 32568, 32590,
    32610, 32629, 32647, 32664, 32679, 32693, 32706, 32718, 32729, 32738, 32746, 32753, 32758, 32762, 32766, 32767,
    32768,
};

int32_t sin_q15(uint16_t angle) {
    uint32_t step = (((uint32_t)angle + 32) >> 6) & 1023, i = step & 255;
    switch (step >> 8) {
    case 0: return QUARTER_SINE[i];
    case 1: return QUARTER_SINE[256 - i];
    case 2: return -(int32_t)QUARTER_SINE[i];
    default: return -(int32_t)QUARTER_SINE[256 - i];
    }
}

int32_t cos_q15(uint16_t angle) { return sin_q15((uint16_t)(angle + 16384)); }

// Doubles and plain polynomials instead of libm, whose results differ between systems.
static float quarter_turns(float radians, int64_t shift) {
    double x = radians;
    if (!(x > -1e6 && x < 1e6)) x = 0;   // also NaN
    double q = x * 0.63661977236758134308;                       // 2 / pi
    int64_t n = (int64_t)(q + (q >= 0 ? 0.5 : -0.5));
    double r = (x - (double)n * 1.57079632679489655800) - (double)n * 6.12323399573676603587e-17, z = r * r;
    double s = r + r * z * (-1.0 / 6 + z * (1.0 / 120 + z * (-1.0 / 5040 + z * (1.0 / 362880 + z * (-1.0 / 39916800)))));
    double c = 1 + z * (-0.5 + z * (1.0 / 24 + z * (-1.0 / 720 + z * (1.0 / 40320 + z * (-1.0 / 3628800 + z * (1.0 / 479001600))))));
    switch ((n + shift) & 3) {
    case 0: return (float)s;
    case 1: return (float)c;
    case 2: return (float)-s;
    default: return (float)-c;
    }
}

float eng_sinf(float radians) { return quarter_turns(radians, 0); }
float eng_cosf(float radians) { return quarter_turns(radians, 1); }

// The smaller of the two numbers divided by the larger one, brought below tan(pi/8), where thirteen terms of the series
// are more than a float can hold. Division is exact in the same way everywhere, atan2f() of the system is not.
float eng_atan2f(float y, float x) {
    double a = x < 0 ? -(double)x : (double)x, b = y < 0 ? -(double)y : (double)y;
    if (!(a <= 3.5e38 && b <= 3.5e38) || (a == 0 && b == 0)) return 0;
    double t = a >= b ? b / a : a / b, add = 0;
    if (t > 0.41421356237309504880) {
        t = (t - 1) / (t + 1);
        add = 0.78539816339744830962;                            // pi / 4
    }
    double z = t * t, sum = 0;
    for (int n = 25; n >= 1; n -= 2) sum = sum * -z + 1.0 / n;
    double angle = add + t * sum;
    if (a < b) angle = 1.57079632679489661923 - angle;
    if (x < 0) angle = 3.14159265358979323846 - angle;
    return (float)(y < 0 ? -angle : angle);
}

// ---- parallel_for ----
void parallel_for(uint32_t count, uint32_t grain, RangeFn *fn, void *ctx) {
    assert(grain > 0);
    for (uint32_t begin = 0; begin < count;) {
        uint32_t end = count - begin > grain ? begin + grain : count;
        fn(ctx, begin, end);
        begin = end;
    }
}
