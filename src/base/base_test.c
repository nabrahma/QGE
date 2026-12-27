#include "base/base.h"
#include "base/test.h"
#include <math.h>
#include <stdlib.h>
#include <string.h>

// Positions are whole numbers of 1/16 canvas unit (PRD R2). Every compiler must round them the same way.
TEST(base_integer_rounding) {
    volatile int32_t minus_one_and_a_bit = -17;
    CHECK_EQ(minus_one_and_a_bit >> 4, -2);   // a shift rounds down
    CHECK_EQ(minus_one_and_a_bit / 16, -1);   // a division rounds towards zero

    volatile uint32_t angle = 65535;          // 16-bit turns wrap
    CHECK_EQ((uint16_t)(angle + 1), 0);
    CHECK_EQ((int16_t)(uint16_t)angle, -1);
}

TEST(base_arena_alignment_and_limits) {
    static uint8_t block[64 * 1024];
    Arena a = arena_make(block + 1, sizeof block - 1);   // a badly aligned block must not matter
    for (size_t align = 1; align <= 4096; align *= 2) {
        uint8_t *p = arena_push(&a, 3, align);
        CHECK(p && (uintptr_t)p % align == 0);
        if (p) memset(p, 1, 3);
    }
    size_t pos = a.pos;
    CHECK(arena_push(&a, a.cap - a.pos + 1, 1) == NULL);
    CHECK(arena_push(&a, SIZE_MAX, 1) == NULL);          // must not wrap around
    CHECK(arena_push(&a, SIZE_MAX - 8, 4096) == NULL);
    CHECK_EQ(a.pos, pos);                                // a refused push changes nothing
    CHECK(arena_push(&a, a.cap - a.pos, 1) != NULL);     // the last byte is usable
    CHECK_EQ(a.pos, a.cap);
    CHECK_EQ(a.peak, a.cap);
    arena_pop_to(&a, 0);
    CHECK_EQ(a.peak, a.cap);                             // peak survives, so sizes can be tuned
}

TEST(base_arena_marks_freed_memory) {
    static uint8_t block[256];
    Arena a = arena_make(block, sizeof block);
    memset(arena_push(&a, 100, 1), 7, 100);
    arena_pop_to(&a, 40);
    uint8_t *again = arena_push(&a, 60, 1);
    CHECK(again == block + 40);
    for (int i = 0; i < 60; i++) CHECK_EQ(again[i], 0xDD);
    CHECK_EQ(block[39], 7);
    int *zero = PUSH_ARRAY(&a, int, 4);
    CHECK(zero && !zero[0] && !zero[3]);
}

TEST(base_memory_frames_and_scratch) {
    MemorySizes sizes = {.permanent = 1000, .level = 1000, .frame = 500, .scratch = 300};
    size_t bytes = memory_bytes(&sizes);
    void *block = malloc(bytes);
    Memory m;
    CHECK(!memory_init(&m, block, bytes - 1, &sizes));
    CHECK(memory_init(&m, block, bytes, &sizes));
    int *last = NULL;
    for (int frame = 0; frame < 10000; frame++) {
        memory_next_frame(&m);
        int *now = arena_push(memory_frame(&m), sizeof *now, _Alignof(int));
        if (last) CHECK_EQ(*last, frame - 1);            // last frame's data is still readable
        *now = frame;
        last = now;
    }
    Scratch one = scratch_begin(&m, NULL);
    Scratch two = scratch_begin(&m, one.arena);          // a callee that returns its result in `one`
    CHECK(one.arena != two.arena);
    char *result = arena_push(one.arena, 4, 1);
    memcpy(result, "ok!", 4);
    CHECK(arena_push(two.arena, 200, 1) != NULL);
    scratch_end(two);
    CHECK(strcmp(result, "ok!") == 0);
    scratch_end(one);
    CHECK_EQ(m.scratch[0].pos + m.scratch[1].pos, 0);
    arena_pop_to(&m.frame[0], 0);
    arena_pop_to(&m.frame[1], 0);
    free(block);
}

// The slow reference: a plain list of what should be alive, searched from front to back by nobody but us.
typedef struct { Handle h; float x; uint32_t sprite; } Ref;

TEST(base_pool_matches_reference) {
    static ItemPool pool;
    static Ref live[ITEM_CAP];
    static Handle stale[8192];
    uint32_t live_count = 0, stale_count = 0;
    Pcg32 r;
    pcg32_seed(&r, 1, 1);
    pool_init(&pool);
    for (uint32_t op = 0; op < 1000000; op++) {
        uint32_t phase = op / 50000 % 2, kind = pcg32_below(&r, 10);   // grow, then shrink, so both ends are reached
        if (kind < (phase ? 3u : 6u)) {
            Handle h = pool_add(&pool);
            CHECK((h != 0) == (live_count < ITEM_CAP));
            if (!h) continue;
            uint32_t d = pool_find(&pool, h);
            CHECK(d != ITEM_NONE);
            live[live_count] = (Ref){h, (float)op, op * 7};
            pool.x[d] = (float)op;
            pool.sprite[d] = op * 7;
            live_count++;
        } else if (kind < 9 && live_count) {
            uint32_t i = pcg32_below(&r, live_count);
            CHECK(pool_remove(&pool, live[i].h));
            CHECK(!pool_remove(&pool, live[i].h));
            stale[stale_count++ % 8192] = live[i].h;
            live[i] = live[--live_count];
        } else if (live_count) {
            Ref ref = live[pcg32_below(&r, live_count)];
            uint32_t d = pool_find(&pool, ref.h);
            CHECK(d < pool.count && pool.x[d] == ref.x && pool.sprite[d] == ref.sprite);
        }
        CHECK_EQ(pool.count, live_count);
        if (stale_count) CHECK(pool_find(&pool, stale[pcg32_below(&r, stale_count < 8192 ? stale_count : 8192)]) == ITEM_NONE);
    }
    for (uint32_t i = 0; i < live_count; i++) CHECK(pool_find(&pool, live[i].h) < live_count);
    for (uint32_t i = 0; i < (stale_count < 8192 ? stale_count : 8192); i++) CHECK_EQ(pool_find(&pool, stale[i]), ITEM_NONE);
}

TEST(base_pool_rejects_every_other_handle) {
    static ItemPool pool;
    pool_init(&pool);
    Handle h = pool_add(&pool);
    uint32_t accepted = 0;
    for (uint32_t slot = 0; slot < 65536; slot += 1 + slot / 16)
        for (uint32_t gen = 0; gen < 65536; gen++) accepted += pool_find(&pool, slot | gen << 16) != ITEM_NONE;
    CHECK_EQ(accepted, 1);   // also not the handle the next pool_add will return
    CHECK_EQ(pool_find(&pool, h), 0);
}

TEST(base_pool_retires_worn_out_slots) {
    static ItemPool pool;
    pool_init(&pool);
    Handle first = pool_add(&pool);
    pool_remove(&pool, first);
    for (uint32_t i = 1; i < 65535; i++) pool_remove(&pool, pool_add(&pool));
    CHECK_EQ(pool.cap, ITEM_CAP - 1);
    uint32_t added = 0;
    for (Handle h; (h = pool_add(&pool)) != 0; added++) CHECK((h & 0xFFFF) != (first & 0xFFFF));
    CHECK_EQ(added, ITEM_CAP - 1);
    CHECK_EQ(pool_find(&pool, first), ITEM_NONE);
}

TEST(base_pcg32_reference_output) {
    // The first numbers printed by pcg32-demo from pcg-random.org, seed 42, stream 54.
    static const uint32_t want[] = {0xa15c02b7, 0x7b47f409, 0xba1d3330, 0x83d2f293, 0xbfa4784b, 0xcbed606e};
    Pcg32 r;
    pcg32_seed(&r, 42, 54);
    for (int i = 0; i < 6; i++) CHECK_EQ(pcg32_next(&r), want[i]);

    uint32_t seen[7] = {0};
    for (int i = 0; i < 70000; i++) seen[pcg32_below(&r, 7)]++;
    for (int i = 0; i < 7; i++) CHECK(seen[i] > 9500 && seen[i] < 10500);
    CHECK_EQ(pcg32_below(&r, 1), 0);

    // 3/4 of the 32-bit range: a plain % would return the lowest third half of the time.
    uint32_t low = 0;
    for (int i = 0; i < 30000; i++) low += pcg32_below(&r, 0xC0000000u) < 0x40000000u;
    CHECK(low > 9600 && low < 10400);
}

TEST(base_hash_reference_output) {
    // From the FNV authors' test suite.
    CHECK(hash_bytes(HASH_START, "", 0) == 0xcbf29ce484222325ull);
    CHECK(hash_bytes(HASH_START, "a", 1) == 0xaf63dc4c8601ec8cull);
    CHECK(hash_bytes(HASH_START, "foobar", 6) == 0x85944171f73967e8ull);
    CHECK(hash_bytes(hash_bytes(HASH_START, "foo", 3), "bar", 3) == 0x85944171f73967e8ull);
    CHECK_EQ(hash_name(""), 0x811c9dc5u);
    CHECK_EQ(hash_name("foobar"), 0xbf9cf968u);
}

TEST(base_integer_sine) {
    uint64_t digest = HASH_START;
    for (uint32_t a = 0; a < 65536; a++) {
        int32_t s = sin_q15((uint16_t)a), c = cos_q15((uint16_t)a);
        double turn = (double)(((a + 32) >> 6) & 1023) * 6.283185307179586 / 1024;
        CHECK(fabs(s - sin(turn) * 32768) <= 0.5001 && fabs(c - cos(turn) * 32768) <= 0.5001);
        digest = hash_bytes(hash_bytes(digest, &s, 4), &c, 4);
    }
    CHECK_EQ(sin_q15(16384), 32768);
    CHECK_EQ(cos_q15(16384), 0);
    CHECK_EQ(sin_q15(49152), -32768);
    CHECK_EQ(cos_q15(32768), -32768);
    test_digest("base_integer_sine", digest);
}

typedef struct { uint32_t first, step; uint64_t digest[256]; } Sweep;
static void sweep_part(void *ctx, uint32_t begin, uint32_t end) {
    Sweep *w = ctx;
    for (uint32_t part = begin; part < end; part++) {
        uint64_t h = HASH_START;
        for (uint32_t low = w->first; low < 1u << 24; low += w->step) {
            uint32_t bits = part << 24 | low;
            float x, out[2];
            memcpy(&x, &bits, 4);
            out[0] = eng_sinf(x);
            out[1] = eng_cosf(x);
            uint64_t both;
            memcpy(&both, out, 8);
            h = (h ^ both) * 1099511628211ull;
        }
        w->digest[part] = h;
    }
}

// Every 251st float of all 2^32. `engine_tests --filter=base_float_sine --step=1` takes them all.
TEST(base_float_sine) {
    static Sweep w;
    w.step = (uint32_t)test_option("step", 251);
    parallel_for(256, 1, sweep_part, &w);
    test_digest("base_float_sine", hash_bytes(HASH_START, w.digest, sizeof w.digest));

    double worst = 0;
    for (int i = -200000; i <= 200000; i++) {
        float x = (float)i * 0.01f;
        worst = fmax(worst, fmax(fabs(eng_sinf(x) - sin(x)), fabs(eng_cosf(x) - cos(x))));
    }
    CHECK(worst < 1e-7);
    CHECK(eng_sinf(NAN) == 0 && eng_cosf(NAN) == 1 && eng_sinf(INFINITY) == 0 && eng_cosf(-3e38f) == 1);
}

static void mark_range(void *ctx, uint32_t begin, uint32_t end) {
    uint8_t *seen = ctx;
    CHECK(begin < end && end - begin <= 7 && begin % 7 == 0);
    for (uint32_t i = begin; i < end; i++) seen[i]++;
}
// Every pair of 1,500 numbers of all sizes, and a fine circle. The system's double atan2 is the reference for the value,
// the digest for the bits.
TEST(base_float_arctangent) {
    enum { NUMBERS = 1500 };
    static float numbers[NUMBERS];
    Pcg32 r;
    pcg32_seed(&r, 5, 1);
    for (int i = 0; i < NUMBERS; i++) {
        uint32_t bits = pcg32_next(&r);
        if ((bits >> 23 & 255) == 255) bits &= 0x7FFFFF;         // very small instead of infinite
        memcpy(&numbers[i], &bits, 4);
        if (i % 2) numbers[i] = (float)((int32_t)pcg32_below(&r, 2000001) - 1000000) * 0.001f;
        if (i < 20) numbers[i] = (float)(i - 10);
    }
    uint64_t digest = HASH_START;
    double worst = 0;
    for (int i = 0; i < NUMBERS; i++)
        for (int k = 0; k < NUMBERS; k++) {
            float y = numbers[i], x = numbers[k], angle = eng_atan2f(y, x);
            digest = hash_bytes(digest, &angle, sizeof angle);
            if (y == 0 && x <= 0) continue;                       // the system tells 0 from -0 there, we do not
            double right = atan2((double)y, (double)x);
            worst = fmax(worst, fabs(right) > 1e-30 ? fabs(angle - right) / fabs(right) : 0);
        }
    for (int i = -100000; i <= 100000; i++) {
        float turn = (float)i * 3.1415926e-5f, back = eng_atan2f(eng_sinf(turn), eng_cosf(turn));
        digest = hash_bytes(digest, &back, sizeof back);
        CHECK(fabsf(back - turn) < 4e-7f);
    }
    CHECK(worst < 6.1e-8);                                        // half of the last bit of a float
    CHECK(eng_atan2f(0, 0) == 0 && eng_atan2f(0, 1) == 0 && eng_atan2f(NAN, 1) == 0 && eng_atan2f(1, INFINITY) == 0);
    CHECK(eng_atan2f(1, 0) == 1.57079637f && eng_atan2f(-1, 0) == -1.57079637f && eng_atan2f(0, -1) == 3.14159274f);
    test_digest("base_float_arctangent", digest);
}

TEST(base_parallel_for_covers_everything_once) {
    for (uint32_t count = 0; count < 50; count++) {
        uint8_t seen[50] = {0};
        parallel_for(count, 7, mark_range, seen);
        for (uint32_t i = 0; i < 50; i++) CHECK_EQ(seen[i], i < count);
    }
}

// ---- text files of ours ----
// Notepad and PowerShell put a mark before UTF-8. It is no part of the first word.
TEST(base_text_begins_with_a_mark) {
    const char text[] = "\xEF\xBB\xBFtitle = Zoe\n\xEF\xBB\xBFname = x\n", *at = text, *end = text + sizeof text - 1;
    TextLine l = {0};
    CHECK(text_line(&at, end, &l) && text_is(l.key, l.key_bytes, "title") && text_is(l.value, l.value_bytes, "Zoe") && l.number == 1);
    CHECK(text_line(&at, end, &l) && !text_is(l.key, l.key_bytes, "name"));                  // only there
    at = text, l = (TextLine){0};
    CHECK(!text_line(&at, text + 3, &l) && at == text + 3);
    at = text, l = (TextLine){0};
    CHECK(text_line(&at, text + 2, &l) && !l.key);         // half a mark is a word like another
}

TEST(base_text_lines) {
    static const char TEXT[] = "# remark\n[thing]\r\n  name =  Zoe the brave \n\nat=0 -1.5 2e-3\nnonsense\nempty =\n[ ]\n= 3";
    const char *at = TEXT, *end = TEXT + sizeof TEXT - 1;
    TextLine l = {0};
    CHECK(text_line(&at, end, &l) && l.section && text_is(l.key, l.key_bytes, "thing") && l.number == 2);
    CHECK(text_line(&at, end, &l) && !l.section && text_is(l.key, l.key_bytes, "name") && text_is(l.value, l.value_bytes, "Zoe the brave"));
    CHECK(text_line(&at, end, &l) && text_is(l.key, l.key_bytes, "at") && l.number == 5);
    float n[3];
    const char *v = l.value;
    for (int i = 0; i < 3; i++) CHECK(text_number(&v, l.value + l.value_bytes, &n[i]));
    CHECK(n[0] == 0 && n[1] == -1.5f && n[2] == 0.002f && !text_number(&v, l.value + l.value_bytes, &n[0]));
    CHECK(text_line(&at, end, &l) && !l.key && l.number == 6);
    CHECK(text_line(&at, end, &l) && text_is(l.key, l.key_bytes, "empty") && l.value_bytes == 0);
    CHECK(text_is(NULL, 0, "") && !text_is(NULL, 0, "a") && !text_is("a", 1, ""));
    CHECK(text_line(&at, end, &l) && l.section);
    CHECK(text_line(&at, end, &l) && !l.key);
    CHECK(!text_line(&at, end, &l));
}

TEST(base_text_numbers_come_back_exactly) {
    Pcg32 r;
    pcg32_seed(&r, 3, 9);
    uint64_t digest = HASH_START;
    for (int i = 0; i < 200000; i++) {
        uint32_t bits = pcg32_next(&r);
        float value, back = 0;
        memcpy(&value, &bits, 4);
        if (!(value - value == 0) || (value != 0 && (value > 1e30f || value < -1e30f || (value < 1e-30f && value > -1e-30f)))) continue;
        if (i % 2) value = (float)((int)(bits % 200001) - 100000) / 1000;                 // what people type
        char text[32];
        text_put_number(text, sizeof text, value);
        const char *at = text;
        if (!text_number(&at, text + strlen(text), &back) || back != value) { CHECK(!"a number changed"); printf("%s\n", text); return; }
        digest = hash_bytes(digest, text, strlen(text));
    }
    test_digest("text_numbers", digest);
    static const char *const BAD[] = {"", "-", ".", "x", "1e99", "- 1"};
    for (int i = 0; i < 6; i++) {
        const char *at = BAD[i];
        float n;
        CHECK(!text_number(&at, at + strlen(at), &n));
    }
}
