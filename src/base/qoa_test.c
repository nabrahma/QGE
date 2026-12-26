// The sound format against its specification and against the samples that went in.
#include "base/base.h"
#include "base/test.h"
#include <math.h>
#include <stdlib.h>
#include <string.h>

enum { FRAMES = 3 * QOA_FRAME + 1234 };
static int16_t music[FRAMES * 2], back[(FRAMES + QOA_SLICE) * 2];
static uint8_t file[FRAMES * 2 + 4096];

// Two instruments that wander, a drum now and then, and a little noise: other left than right.
static void make_music(uint32_t channels) {
    Pcg32 r;
    pcg32_seed(&r, 5, 5);
    float drum = 0;
    for (uint32_t i = 0; i < FRAMES; i++) for (uint32_t c = 0; c < channels; c++) {
        if (c == 0) drum = i % 6000 == 0 ? 1 : drum * 0.999f;
        const float noise = (float)pcg32_below(&r, 2001) / 1000 - 1, tone = (float)sin_q15((uint16_t)(i * (300 + 151 * c))) / 32768, high = (float)sin_q15((uint16_t)(i * 1807)) / 32768;
        music[i * channels + c] = (int16_t)(32767 * (0.35f * tone + 0.15f * high + 0.3f * drum * noise + 0.002f * noise));
    }
}
static void read_all(uint32_t frames, uint32_t channels) {
    QoaReader r = {0};
    int16_t out[QOA_SLICE][2];
    for (uint32_t s = 0; s * QOA_SLICE < frames; s++) {
        qoa_slice(&r, file, channels, s, out);
        memcpy(back + s * QOA_SLICE * 2, out, sizeof out);
    }
}

TEST(qoa_sounds_like_what_went_in) {
    for (uint32_t channels = 1; channels <= 2; channels++) {
        make_music(channels);
        const size_t bytes = qoa_bytes(FRAMES, channels);
        CHECK(bytes < sizeof file && bytes < (size_t)FRAMES * channels * 2 * 21 / 100);
        file[bytes] = 0xA5;
        qoa_encode(music, FRAMES, channels, file);
        CHECK_EQ(file[bytes], 0xA5);
        read_all(FRAMES, channels);
        double wrong = 0, loud = 0;
        for (uint32_t i = 0; i < FRAMES; i++) for (uint32_t c = 0; c < channels; c++) {
            const double a = music[i * channels + c], b = back[i * 2 + c];
            wrong += (a - b) * (a - b), loud += a * a;
        }
        const double far = 10 * log10(loud / wrong);
        printf("  %u channels: %zu bytes, the difference is %.1f dB below the music\n", channels, bytes, far);
        CHECK(far > 25);                                   // the drum is noise, which nobody can guess. Ember Hall's music comes to 45 and 58
        if (channels == 1) for (uint32_t i = 0; i < FRAMES; i++) CHECK(back[2 * i] == back[2 * i + 1]);
        test_digest(channels == 1 ? "qoa_mono" : "qoa_stereo", hash_bytes(HASH_START, file, bytes));
    }
}

// A file made by hand after the specification, sample by sample.
TEST(qoa_by_the_specification) {
    uint8_t *p = file;
    const int32_t past[4] = {100, -200, 300, -400}, weight[4] = {0, 1000, -8192, 16384};
    memset(file, 0, 64);
    memcpy(p, "qoaf\0\0\0\24", 8), memcpy(p + 8, "\1\0\xBB\x80\0\24\0\40", 8);
    for (int i = 0; i < 4; i++) p[16 + 2 * i] = (uint8_t)((uint16_t)past[i] >> 8), p[17 + 2 * i] = (uint8_t)past[i], p[24 + 2 * i] = (uint8_t)((uint16_t)weight[i] >> 8), p[25 + 2 * i] = (uint8_t)weight[i];
    static const uint32_t CODES[20] = {0, 1, 2, 3, 4, 5, 6, 7, 7, 6, 5, 4, 3, 2, 1, 0, 6, 6, 7, 1};
    uint64_t bits = 9;                                     // the size: round(10 ^ 2.75) = 562
    for (int i = 0; i < 20; i++) bits = bits << 3 | CODES[i];
    for (int i = 0; i < 8; i++) p[32 + i] = (uint8_t)(bits >> (56 - 8 * i));
    CHECK_EQ(qoa_bytes(20, 1), 40);
    QoaReader r = {0};
    int16_t out[QOA_SLICE][2];
    qoa_slice(&r, file, 1, 0, out);
    double history[4] = {100, -200, 300, -400}, weights[4] = {0, 1000, -8192, 16384};
    static const double FACTOR[8] = {0.75, -0.75, 2.5, -2.5, 4.5, -4.5, 7, -7};
    for (int i = 0; i < 20; i++) {
        double sum = 0;
        for (int k = 0; k < 4; k++) sum += history[k] * weights[k];
        const double exact = 562 * FACTOR[CODES[i]], step = exact < 0 ? -floor(-exact + 0.5) : floor(exact + 0.5);
        double sample = floor(sum / 8192) + step;
        sample = sample < -32768 ? -32768 : sample > 32767 ? 32767 : sample;
        CHECK_EQ(out[i][0], (int)sample);
        for (int k = 0; k < 4; k++) weights[k] += history[k] < 0 ? -floor(step / 16) : floor(step / 16);
        history[0] = history[1], history[1] = history[2], history[2] = history[3], history[3] = sample;
    }
}

// Any order of slices gives the same samples, every length has its size, and damaged files give some noise and nothing worse.
TEST(qoa_in_any_order_and_damaged) {
    Pcg32 random;
    pcg32_seed(&random, 9, 1);
    make_music(2);
    qoa_encode(music, FRAMES, 2, file);
    read_all(FRAMES, 2);
    QoaReader r = {0};
    int16_t out[QOA_SLICE][2];
    const uint32_t slices = (FRAMES + QOA_SLICE - 1) / QOA_SLICE;
    for (int i = 0, at = 0; i < 300; i++) {
        at = (int)(pcg32_below(&random, 3) ? ((uint32_t)at + pcg32_below(&random, 4)) % slices : pcg32_below(&random, slices));
        qoa_slice(&r, file, 2, (uint32_t)at, out);
        CHECK(memcmp(out, back + at * QOA_SLICE * 2, sizeof out) == 0);
    }
    for (uint32_t frames = 1; frames < 2 * QOA_FRAME; frames += 1 + pcg32_below(&random, 700)) {
        const size_t bytes = qoa_bytes(frames, 1);
        uint8_t *exact = malloc(bytes);                    // so that one byte too many is seen by the sanitizers
        qoa_encode(music, frames, 1, exact);
        r = (QoaReader){0};
        for (uint32_t s = 0; s * QOA_SLICE < frames; s++) qoa_slice(&r, exact, 1, s, out);
        for (size_t k = 0; k < bytes; k++) exact[k] = (uint8_t)pcg32_below(&random, 256);
        r = (QoaReader){0};
        for (uint32_t s = 0; s * QOA_SLICE < frames; s++) qoa_slice(&r, exact, 1, s, out);
        free(exact);
    }
}
