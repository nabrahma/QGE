// Steady pictures: pace.c.
#ifndef QGE_SESSION_PACE_H
#define QGE_SESSION_PACE_H
#include "base/base.h"

typedef struct {
    double   owed;                                         // nanoseconds that the clock is ahead of what the game was told
    uint32_t level, frames, late, good, since, patience;   // level 0: every pixel. The others count frames
    bool     tried;                                        // it is at a better level to see whether that goes now
} Pace;                                                    // all zero is the start

// How much time the game should go on by, when the clock says `passed_ns` since the last frame. refreshes: of the screen in a second, 0 = not known.
uint64_t pace_time(Pace *p, uint64_t passed_ns, float refreshes);
// Once per frame: is the graphics card too slow for this many pixels, or could it do more again? busy_ns: how long the processor worked. True: pace_scale is another one now.
bool     pace_quality(Pace *p, uint64_t passed_ns, uint64_t busy_ns, float refreshes);
float    pace_scale(const Pace *p);                        // 0.52 to 1: pixels of the room for a pixel of the screen, in each direction
#endif
