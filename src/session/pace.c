// A steady picture. Two things spoil one: a clock that is read a little earlier or later in every frame although the screen is as regular
// as can be, and a graphics card that cannot keep up. Only numbers go in and come out, so tests can play every kind of screen.
#include "session/pace.h"
#include <math.h>

static const float LEVELS[] = {1, 0.85f, 0.72f, 0.61f, 0.52f};      // of each side: 100, 72, 52, 37 and 27 of a hundred pixels
enum { LAST_LEVEL = sizeof LEVELS / sizeof *LEVELS - 1, LOOKS_AT = 40, TOO_MANY = 12, GOOD_FIRST = 600, GOOD_MOST = 36000, TRIES = 120 };

uint64_t pace_time(Pace *p, uint64_t passed_ns, float refreshes) {
    const double each = refreshes > 20 && refreshes < 1000 ? 1e9 / (double)refreshes : 0, passed = (double)passed_ns, count = each > 0 ? floor(passed / each + 0.5) : 0;
    // As long as the screen showed the last picture, if that is about what the clock says. What the two differ by is paid back over the next
    // frames, so in the long run it is the time of the clock; a screen that is a little slower than it claims costs a millisecond or two, once.
    if (count >= 1 && count <= 4 && fabs(passed - count * each) < each * 0.25) {
        p->owed += passed - count * each;
        const double back = p->owed / 8;
        p->owed -= back;
        return (uint64_t)(count * each + back + 0.5);
    }
    const double all = passed + p->owed;                             // a variable screen, or something took long: the clock is right
    p->owed = all < 0 ? all : 0;
    return all > 0 ? (uint64_t)(all + 0.5) : 0;
}

float pace_scale(const Pace *p) { return LEVELS[p->level]; }

bool pace_quality(Pace *p, uint64_t passed_ns, uint64_t busy_ns, float refreshes) {
    // 60 pictures a second are enough, and on a slower screen as many as it shows.
    const double wanted = refreshes > 20 && refreshes < 60 ? 1e9 / (double)refreshes : 1e9 / 60;
    if (passed_ns > 1000000000) { p->frames = p->late = 0; return false; }                   // the window was dragged, or the computer slept
    // Late, and not because of the processor: it had nothing to do for most of the time.
    const bool late = (double)passed_ns > wanted * 1.25 && busy_ns * 2 < passed_ns;
    p->late += late;
    p->frames++;
    p->good = late ? 0 : p->good + 1;
    const uint32_t before = p->level;
    if (p->late >= TOO_MANY) {
        if (p->tried && p->since < TRIES) p->patience = p->patience * 2 < GOOD_MOST ? p->patience * 2 : GOOD_MOST;     // the better picture was too much: ask less often
        if (p->level < LAST_LEVEL) p->level++;
        p->tried = false, p->since = p->good = 0;
    } else if (p->level > 0 && p->good >= (p->patience ? p->patience : GOOD_FIRST)) {
        if (!p->patience) p->patience = GOOD_FIRST;
        p->level--;
        p->tried = true, p->since = p->good = 0;
    } else p->since++;
    if (p->frames == LOOKS_AT || p->level != before) p->frames = p->late = 0;
    return p->level != before;
}
