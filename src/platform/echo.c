// The echo of a room: a feedback delay network, after Jot and Chaigne. Sixteen lines of different lengths feed each other through a
// Hadamard matrix, which mixes everything with everything and neither adds nor takes anything. What a line gives back is a little softer
// each time, by exactly as much as its length asks for, and high tones are softer still, as walls and air take them.
// Whole numbers, as in the rest of the mixer: every compiler makes the same echo, and it ends in real silence.
#include "platform/internal.h"
#include "base/base.h"
#include <string.h>

enum { LINES = 16, ROOM = 4096, SOFT = 2, SOFT_ROOM = 1024, ONE_BITS = 30, FINER = 6, LOUDEST = 1 << 29 };       // FINER: bits below a sample of 16
#define ONE (1 << ONE_BITS)
// Primes, so that no two of them ever ring together: 21 to 81 milliseconds. All together 0.8 seconds, which is enough for a tail of five
// seconds in which nobody can tell single echoes from each other.
static const uint16_t LENGTH[LINES] = {1009, 1153, 1301, 1471, 1637, 1801, 1973, 2143, 2341, 2539, 2731, 2927, 3137, 3343, 3617, 3889};
static const uint16_t SOFTENER[2][SOFT] = {{149, 463}, {173, 509}};           // each ear on its own: one clap becomes many at once

static struct {
    int32_t  line[LINES][ROOM], low[LINES], soft[2][SOFT][SOFT_ROOM];
    struct { int32_t gain[LINES], dull[LINES], in; } now, then;              // in ONE. Another room comes in a fiftieth of a second, or it would click
    float    seconds;
    int32_t  amount, to;                                                     // in ONE
    uint32_t at, rings;                                                      // rings: for so many samples there may still be something in the lines
} echo;

// e to the power of -x. Only + * / on doubles, so it is the same everywhere.
static double fallen(double x) {
    double part = 1, sum = 1;
    x /= 64;
    for (int i = 1; i < 12; i++) part *= -x / i, sum += part;
    for (int i = 0; i < 6; i++) sum *= sum;
    return sum;
}
static double root(double v) {
    double r = v > 1 ? v : 1;
    for (int i = 0; i < 40; i++) r = 0.5 * (r + v / r);
    return r;
}

// After `seconds` it is 60 decibels softer, a thousandth. The highest tones need 0.4 of that time.
static void last(float seconds) {
    if (seconds == echo.seconds) return;
    echo.seconds = seconds;
    double kept = 0;
    for (int i = 0; i < LINES; i++) {
        const double gone = 6.907755 * LENGTH[i] / (AUDIO_HZ * (double)seconds), low = fallen(gone), high = fallen(gone * 1.5);
        echo.then.gain[i] = (int32_t)(low * ONE), echo.then.dull[i] = (int32_t)((1 - high) / (1 + high) * ONE);
        kept += (low * low + high * high) / (2 * LINES);
    }
    const double in = root((1 - kept) / kept / (LINES / 2));                 // so a long echo is not louder than a short one, only longer
    echo.then.in = (int32_t)((in < 1.9 ? in : 1.9) * ONE);
    if (!echo.rings) echo.now = echo.then;
}

void echo_clear(void) { memset(&echo, 0, sizeof echo); }

void echo_set(float amount, float seconds) {
    last(seconds);
    echo.to = (int32_t)(amount * ONE);
}

static void nearer(int32_t *now, int32_t to) { *now += (to - *now) / 1024; }
static int32_t times(int32_t v, int32_t part) { return (int32_t)((int64_t)v * part / ONE); }      // towards zero, so that everything ends

// What was sent goes in, what comes back is added to `sum`: two ears each.
void echo_mix(int32_t *sum, const int32_t *sent, uint32_t frames) {
    bool any = false;
    for (uint32_t i = 0; i < 2 * frames && !any; i++) any = sent[i] != 0;
    if (any && (echo.to || echo.amount)) echo.rings = ROOM + 4 * SOFT_ROOM;
    if (!echo.rings || (!echo.to && !echo.amount)) {
        if (echo.rings) {                                                     // the room was left: the next one with an echo begins in silence
            const float seconds = echo.seconds;
            echo_clear();
            last(seconds);
        }
        echo.amount = echo.to;
        return;
    }
    enum { STEP = ONE / (AUDIO_HZ / 10) + 1 };                              // a new amount is reached in a tenth of a second
    bool ringing = false;
    for (uint32_t f = 0; f < frames; f++, echo.at++) {
        int32_t in[2], v[LINES], out[2] = {0, 0};
        nearer(&echo.now.in, echo.then.in);
        for (int ear = 0; ear < 2; ear++) {
            int32_t x = times(sent[2 * f + ear] * (1 << FINER), echo.now.in);
            for (int k = 0; k < SOFT; k++) {                                  // two all-passes: no tone gets louder or softer in them
                int32_t *kept = &echo.soft[ear][k][echo.at % SOFT_ROOM];
                const int32_t was = echo.soft[ear][k][(echo.at - SOFTENER[ear][k]) % SOFT_ROOM], now = x - was / 8 * 5;
                *kept = now;
                x = was + now / 8 * 5;
            }
            in[ear] = x;
        }
        for (int i = 0; i < LINES; i++) {
            const int32_t x = echo.line[i][(echo.at - LENGTH[i]) % ROOM];
            nearer(&echo.now.gain[i], echo.then.gain[i]);
            nearer(&echo.now.dull[i], echo.then.dull[i]);
            echo.low[i] = (int32_t)(((int64_t)x * (ONE - echo.now.dull[i]) + (int64_t)echo.low[i] * echo.now.dull[i]) / ONE);
            v[i] = times(echo.low[i], echo.now.gain[i]);
            ringing |= v[i] != 0;
            out[i & 1] += i & 2 ? -v[i] : v[i];
        }
        for (int half = 1; half < LINES; half *= 2) for (int i = 0; i < LINES; i++) {
            if (i & half) continue;
            const int32_t a = v[i], b = v[i + half];
            v[i] = a + b, v[i + half] = a - b;
        }
        for (int i = 0; i < LINES; i++) {
            const int64_t x = (int64_t)(v[i] / 4) + (i & 4 ? -in[i & 1] : in[i & 1]);
            echo.line[i][echo.at % ROOM] = (int32_t)(x > LOUDEST / 4 ? LOUDEST / 4 : x < -LOUDEST / 4 ? -LOUDEST / 4 : x);       // 16 of them still fit into 32 bits
        }
        echo.amount = echo.amount < echo.to ? (echo.to - echo.amount > STEP ? echo.amount + STEP : echo.to) : (echo.amount - echo.to > STEP ? echo.amount - STEP : echo.to);
        for (int ear = 0; ear < 2; ear++) sum[2 * f + ear] += times(out[ear], echo.amount) / (1 << FINER);
    }
    echo.rings = ringing || any ? ROOM + 4 * SOFT_ROOM : echo.rings > frames ? echo.rings - frames : 0;
}
