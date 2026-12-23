// ./check bench runs this. PRD M6: building 10,000 instances, the sort included, takes under 0.5 ms at the median.
#include "draw2d/draw2d.h"
#include "base/test.h"
#include <time.h>

enum { INSTS = 10000, PAPERS = 32, ROUNDS = 1001 };
static _Alignas(64) uint8_t memory[(INSTS + 64) * (2 * sizeof(Inst) + 2 * sizeof(DrawKey))];
static float times[ROUNDS];

static int by_time(const void *a, const void *b) {
    float x = *(const float *)a, y = *(const float *)b;
    return (x > y) - (x < y);
}

static double now_ms(void) {
    struct timespec t;
    timespec_get(&t, TIME_UTC);
    return (double)t.tv_sec * 1e3 + (double)t.tv_nsec * 1e-6;
}

TEST(draw2d_bench_build_and_sort) {
    Arena a = arena_make(memory, sizeof memory);
    DrawList l;
    CHECK(draw_list_init(&l, &a, INSTS, PAPERS + 1, PAPERS + 1));
    uint64_t kept = 0;                              // so that the work cannot be left out
    for (int round = 0; round < ROUNDS; round++) {
        double start = now_ms();
        draw_list_clear(&l);
        for (uint32_t p = 0; p < PAPERS; p++) {     // papers arrive in an order that has nothing to do with their depth
            draw_depth(&l, 10 + (p * 13 + (uint32_t)round) % PAPERS);
            uint16_t xform = draw_xform(&l, (float)p * 40, 300, (uint16_t)(p * 900), 0.7f, 100, 100), clip = draw_clip(&l, xform, 0, 0, 400, 500, 3, 0);
            for (uint32_t n = 0; n < INSTS / PAPERS + 1 && l.inst_count < INSTS; n++) {
                Inst *i = draw_inst(&l, K_MSDF, xform, clip, (float)(n % 40) * 9, (float)(n / 40) * 20, 12, 18, 0xFF302820);
                i->uv[0] = (uint16_t)(n % 32 * 32), i->uv[1] = 0, i->uv[2] = (uint16_t)(i->uv[0] + 30), i->uv[3] = 40;
                i->param = 2.25f;
            }
        }
        draw_list_finish(&l);
        times[round] = (float)(now_ms() - start);
        kept += l.sorted[round].clip;
    }
    CHECK(l.sorted_count == INSTS && l.refused == 0 && kept > 0);
    qsort(times, ROUNDS, sizeof *times, by_time);
    printf("  %d instances built and sorted: median %.3f ms, p99 %.3f ms\n", INSTS, (double)times[ROUNDS / 2], (double)times[ROUNDS * 99 / 100]);
    CHECK(times[ROUNDS / 2] < 0.5f);
}
