// Screens and graphics cards of every kind, played with numbers: is the time even, and does the picture get coarser when it must, and only then?
#include "base/test.h"
#include "session/pace.h"
#include <math.h>
#include <stdio.h>

static double noise(Pcg32 *r) { return (double)pcg32_below(r, 20001) / 10000 - 1; }          // -1 to 1

TEST(pace_makes_time_even) {
    static const float SCREENS[] = {60, 59.94f, 75, 120, 143.98f, 165, 240};
    Pcg32 r;
    pcg32_seed(&r, 3, 3);
    for (int s = 0; s < 7; s++) {
        Pace p = {0};
        const double each = 1e9 / (double)SCREENS[s];
        double clock = 0, told = 0, worst = 0, raw = 0, before = 0;
        for (int i = 1; i <= 20000; i++) {
            const double now = i * each * 1.0003 + noise(&r) * each * 0.12;                 // the screen is a little slower than it says, and the program looks early or late
            const uint64_t passed = (uint64_t)(now - before);
            const uint64_t out = pace_time(&p, passed, SCREENS[s]);
            before = now, clock += (double)passed, told += (double)out;
            if (i > 200) worst = fmax(worst, fabs((double)out - each)), raw = fmax(raw, fabs((double)passed - each));
        }
        printf("  %6.2f a second: a frame is off by %.3f ms at most, the clock by %.3f; after 20000 frames %.2f ms behind it\n", (double)SCREENS[s], worst * 1e-6, raw * 1e-6, (clock - told) * 1e-6);
        CHECK(worst < raw * 0.15 && fabs(clock - told) < each * 0.5);
    }
    // Pictures that take two refreshes are as even. A screen with a rate of its own, or none that is known, gets the clock as it is.
    Pace p = {0};
    CHECK_EQ(pace_time(&p, 33400000, 60), 33341667);
    p = (Pace){0};
    CHECK(pace_time(&p, 11000000, 60) == 11000000 && pace_time(&p, 9000000, 60) == 9000000 && pace_time(&p, 16000000, 0) == 16000000 && pace_time(&p, 0, 60) == 0);
    p = (Pace){0};
    CHECK_EQ(pace_time(&p, 400000000, 60), 400000000);                                       // a long stop is no even time
}

// A card that needs `full_ms` for every pixel of the screen. The screen waits for whole refreshes.
static uint32_t play(Pace *p, int frames, double full_ms, double screen, uint32_t *late) {
    uint32_t changes = 0;
    *late = 0;
    for (int i = 0; i < frames; i++) {
        const double scale = (double)pace_scale(p), ms = 1 + full_ms * scale * scale, shown = ceil(ms * screen / 1000 - 1e-9) * 1000 / screen;
        *late += shown > 1000 / fmin(screen, 60) * 1.1;
        changes += pace_quality(p, (uint64_t)(shown * 1e6), 2000000, (float)screen);
    }
    return changes;
}

TEST(pace_finds_what_the_card_can_do) {
    uint32_t late;
    Pace p = {0};
    CHECK(play(&p, 36000, 12, 60, &late) == 0 && late == 0 && pace_scale(&p) == 1);          // fast enough: nothing ever changes
    CHECK(play(&p, 36000, 13, 144, &late) == 0 && pace_scale(&p) == 1);                      // 72 pictures on a screen that could show 144 are fine

    p = (Pace){0};
    const uint32_t changes = play(&p, 36000, 24, 60, &late);                                 // half again too slow, for ten minutes
    printf("  too slow by half: drawn at %.2f, %u of 36000 frames late, %u changes\n", (double)pace_scale(&p), late, changes);
    CHECK(pace_scale(&p) < 1 && pace_scale(&p) > 0.7f && late < 36000 / 100 && changes < 20);
    CHECK(play(&p, 40000, 5, 60, &late) > 0 && pace_scale(&p) == 1 && late < 40);            // the fight is over: every pixel again

    p = (Pace){0};
    play(&p, 2000, 500, 60, &late);                                                          // hopeless: as coarse as it gets, and no coarser
    CHECK(pace_scale(&p) == 0.52f);

    p = (Pace){0};                                                                           // the processor is what is slow: fewer pixels would not help
    for (int i = 0; i < 1000; i++) CHECK(!pace_quality(&p, 33333333, 30000000, 60));
    CHECK(pace_scale(&p) == 1);
    for (int i = 0; i < 1000; i++) CHECK(!pace_quality(&p, i % 100 ? 16666667 : 50000000, 2000000, 60));      // now and then one is late, in every game
    CHECK(pace_scale(&p) == 1);
}
