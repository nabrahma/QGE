// See base.h. Written from the specification; reader and writer share how a guess is made and corrected.
#include "base/base.h"
#include <assert.h>
#include <string.h>

enum { HEAD = 8, STATE = 16, SLICES = 256, HZ = 48000 };

// How far off the guess was: one of eight steps, times one of sixteen sizes. round((s + 1) ^ 2.75) is the size.
static const int32_t SIZE[16] = {1, 7, 21, 45, 84, 138, 211, 304, 421, 562, 731, 928, 1157, 1419, 1715, 2048};
static int32_t step_of(uint32_t size, uint32_t code) {
    static const int32_t QUARTERS[4] = {3, 10, 18, 28};    // 0.75, 2.5, 4.5 and 7
    const int32_t v = (SIZE[size] * QUARTERS[code >> 1] + 2) / 4;       // halves away from zero
    return code & 1 ? -v : v;
}

static int32_t held(int64_t v) { return v < INT16_MIN ? INT16_MIN : v > INT16_MAX ? INT16_MAX : (int32_t)v; }
static int64_t guess(const int32_t past[4], const int32_t weight[4]) {
    int64_t sum = 0;                                       // 64 bits: in a damaged file the weights can be anything
    for (int i = 0; i < 4; i++) sum += (int64_t)past[i] * weight[i];
    return sum >> 13;
}
static void learn(int32_t past[4], int32_t weight[4], int32_t sample, int32_t step) {
    const int32_t delta = step >> 4;
    for (int i = 0; i < 4; i++) weight[i] += past[i] < 0 ? -delta : delta;
    past[0] = past[1], past[1] = past[2], past[2] = past[3], past[3] = sample;
}

static size_t frame_bytes(uint32_t slices, uint32_t channels) { return HEAD + (size_t)channels * (STATE + (size_t)slices * 8); }
size_t qoa_bytes(uint32_t frames, uint32_t channels) {
    const uint32_t whole = frames / QOA_FRAME, rest = (frames % QOA_FRAME + QOA_SLICE - 1) / QOA_SLICE;
    return HEAD + whole * frame_bytes(SLICES, channels) + (rest ? frame_bytes(rest, channels) : 0);
}

static uint64_t get(const uint8_t *p, int bytes) {         // the highest byte first
    uint64_t v = 0;
    for (int i = 0; i < bytes; i++) v = v << 8 | p[i];
    return v;
}
static void put(uint8_t *p, int bytes, uint64_t v) {
    for (int i = bytes; i-- > 0; v >>= 8) p[i] = (uint8_t)v;
}

// ---- reading ----
void qoa_slice(QoaReader *r, const uint8_t *file, uint32_t channels, uint32_t slice, int16_t out[QOA_SLICE][2]) {
    assert(channels >= 1 && channels <= QOA_CHANNELS);
    const uint8_t *frame = file + HEAD + slice / SLICES * frame_bytes(SLICES, channels), *slices = frame + HEAD + channels * STATE;
    // From the beginning of the frame, unless it is one of the next ones in it.
    uint32_t at = r->ready && r->next <= slice && r->next / SLICES == slice / SLICES ? r->next : slice / SLICES * SLICES;
    for (; at <= slice; at++) {
        for (uint32_t c = 0; c < channels; c++) {
            if (at % SLICES == 0)
                for (int i = 0; i < 4; i++) {
                    r->past[c][i] = (int16_t)get(frame + HEAD + c * STATE + (size_t)i * 2, 2);
                    r->weight[c][i] = (int16_t)get(frame + HEAD + c * STATE + 8 + (size_t)i * 2, 2);
                }
            const uint64_t bits = get(slices + ((size_t)(at % SLICES) * channels + c) * 8, 8);
            for (int i = 0; i < QOA_SLICE; i++) {
                const int32_t step = step_of((uint32_t)(bits >> 60), (uint32_t)(bits >> (57 - 3 * i)) & 7);
                const int32_t sample = held(guess(r->past[c], r->weight[c]) + step);
                learn(r->past[c], r->weight[c], sample, step);
                out[i][c] = (int16_t)sample;
            }
        }
    }
    if (channels == 1) for (int i = 0; i < QOA_SLICE; i++) out[i][1] = out[i][0];
    r->next = slice + 1, r->ready = true;
}

// ---- writing: every size is tried for every slice, and the one that comes nearest stays ----
static uint32_t code_of(int64_t off, uint32_t size) {      // the step that is nearest to `off`
    const int64_t far = off < 0 ? -off : off, s = SIZE[size];
    const uint32_t which = 8 * far < 13 * s ? 0 : 2 * far < 7 * s ? 1 : 4 * far < 23 * s ? 2 : 3;      // halfway between 0.75, 2.5, 4.5 and 7
    return which << 1 | (off < 0);
}

typedef struct { int32_t past[4], weight[4]; } Guesser;
static uint64_t best_slice(Guesser *g, const int16_t *samples, uint32_t count, uint32_t channels, uint32_t *size) {
    int64_t least = INT64_MAX;
    uint64_t best = 0;
    Guesser after = *g;
    const uint32_t first = *size;                          // most slices keep the size of the one before
    for (uint32_t k = 0; k < 16; k++) {
        const uint32_t s = (first + k) % 16;
        Guesser now = *g;
        uint64_t bits = s;
        int64_t wrong = 0;
        for (uint32_t i = 0; i < count && wrong < least; i++) {
            const int32_t want = samples[i * channels];
            const int64_t from = guess(now.past, now.weight);
            const uint32_t code = code_of(want - from, s);
            const int32_t step = step_of(s, code), sample = held(from + step);
            int64_t heavy = 0;                             // weights that grow would not fit into the next frame's 16 bits
            for (int w = 0; w < 4; w++) heavy += (int64_t)now.weight[w] * now.weight[w];
            heavy = (heavy >> 18) - 0x8ff;
            if (heavy < 0) heavy = 0;
            wrong += (int64_t)(want - sample) * (want - sample) + heavy * heavy;
            learn(now.past, now.weight, sample, step);
            bits = bits << 3 | code;
        }
        if (wrong >= least) continue;
        least = wrong, best = bits << 3 * (QOA_SLICE - count), after = now, *size = s;
    }
    *g = after;
    return best;
}

void qoa_encode(const int16_t *samples, uint32_t frames, uint32_t channels, uint8_t *out) {
    assert(frames > 0 && channels >= 1 && channels <= QOA_CHANNELS);
    Guesser g[QOA_CHANNELS];
    uint32_t size[QOA_CHANNELS] = {0};
    for (uint32_t c = 0; c < channels; c++) g[c] = (Guesser){.weight = {0, 0, -(1 << 13), 1 << 14}};       // twice the last one less the one before: a straight line
    memcpy(out, "qoaf", 4), put(out + 4, 4, frames);
    out += HEAD;
    for (uint32_t at = 0; at < frames; at += QOA_FRAME) {
        const uint32_t count = frames - at < QOA_FRAME ? frames - at : QOA_FRAME, slices = (count + QOA_SLICE - 1) / QOA_SLICE;
        put(out, 1, channels), put(out + 1, 3, HZ), put(out + 4, 2, count), put(out + 6, 2, frame_bytes(slices, channels));
        out += HEAD;
        for (uint32_t c = 0; c < channels; c++, out += STATE)
            for (int i = 0; i < 4; i++) {
                put(out + i * 2, 2, (uint16_t)g[c].past[i]), put(out + 8 + i * 2, 2, (uint16_t)g[c].weight[i]);
                g[c].weight[i] = (int16_t)g[c].weight[i];  // as whoever reads it will have it
            }
        for (uint32_t s = 0; s < slices; s++)
            for (uint32_t c = 0; c < channels; c++, out += 8) {
                const uint32_t from = s * QOA_SLICE, n = count - from < QOA_SLICE ? count - from : QOA_SLICE;
                put(out, 8, best_slice(&g[c], samples + ((size_t)at + from) * channels + c, n, channels, &size[c]));
            }
    }
}
