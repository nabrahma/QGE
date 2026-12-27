// The mixer without a sound card: what it hands to the speakers is looked at sample by sample.
#include "platform/platform.h"
#include "base/base.h"
#include "base/test.h"
#include "platform/internal.h"
#include <math.h>
#include <string.h>

enum { SECOND = AUDIO_HZ, TICK = AUDIO_HZ / 60 };
static float heard[2 * 4 * SECOND];

static int32_t left(uint32_t i) { return (int32_t)(heard[2 * i] * 32768); }
static int32_t right(uint32_t i) { return (int32_t)(heard[2 * i + 1] * 32768); }

// A device asks for any number of samples at a time.
static void mix(uint32_t frames) {
    for (uint32_t at = 0, n; at < frames; at += n) {
        n = 1 + (at * 7 + 300) % 700;
        if (n > frames - at) n = frames - at;
        audio_mix(heard + 2 * at, n);
    }
}

static void fill(int16_t *samples, uint32_t frames, int16_t value) {
    for (uint32_t i = 0; i < frames; i++) samples[i] = value;
}

static void sine(int16_t *samples, uint32_t frames, uint32_t periods, int32_t loud) {
    for (uint32_t i = 0; i < frames; i++) samples[i] = (int16_t)(sin_q15((uint16_t)((uint64_t)i * periods * 65536 / frames)) * loud / 32768);
}

static char last_line[256];
static void keep_line(const char *text) { snprintf(last_line, sizeof last_line, "%s", text); }

TEST(audio_volume_and_side) {
    static int16_t samples[8];
    fill(samples, 8, 20000);
    CHECK(audio_init(false) && audio_add_sound(1, samples, 8));
    const struct { AudioPlay play; int32_t left, right; } cases[] = {
        {{.name = 1, .volume = 1, .pitch = 1}, 20000, 20000},
        {{.name = 1, .volume = 0.5f, .pitch = 1}, 10000, 10000},
        {{.name = 1, .volume = 1, .pitch = 1, .side = -1}, 20000, 0},
        {{.name = 1, .volume = 1, .pitch = 1, .side = 1}, 0, 20000},
        {{.name = 1, .volume = 0.5f, .pitch = 1, .side = 0.75f}, 2500, 10000},
        {{.name = 1, .volume = 7, .pitch = 1, .side = -9}, 20000, 0},              // the nearest value that exists
        {{.name = 1, .volume = -1, .pitch = 1}, 0, 0},
        {{.name = 1, .volume = NAN, .pitch = 1}, 0, 0},
        {{.name = 2, .volume = 1, .pitch = 1}, 0, 0},                              // no such sound
        {{.name = 1, .volume = 1, .pitch = NAN, .side = NAN, .vary = NAN}, 20000, 0},
    };
    for (uint32_t i = 0; i < sizeof cases / sizeof cases[0]; i++) {
        audio_play_with(&cases[i].play);
        mix(64);
        CHECK_EQ(left(3), cases[i].left);
        CHECK_EQ(right(3), cases[i].right);
        CHECK(left(60) == 0 && right(60) == 0);
    }
    for (int i = 0; i < 100; i++) audio_play_with(&(AudioPlay){.name = 1, .pitch = 1});     // silent ones take nobody's place
    CHECK_EQ(audio_refused(), 0);
    audio_shutdown();
}

// Counts how often a sound swings, and how long it lasts.
static void count_swings(uint32_t frames, uint32_t *swings, uint32_t *length) {
    *swings = *length = 0;
    for (uint32_t i = 1; i < frames; i++) {
        *swings += left(i - 1) < 0 && left(i) >= 0;
        if (left(i)) *length = i;
    }
}

TEST(audio_pitch_changes_a_sine) {
    static int16_t samples[SECOND];
    sine(samples, SECOND, 480, 20000);
    CHECK(audio_init(false) && audio_add_sound(1, samples, SECOND));
    for (uint32_t tenth = 5; tenth <= 20; tenth += 5) {
        audio_play_with(&(AudioPlay){.name = 1, .volume = 1, .pitch = (float)tenth / 10});
        mix(3 * SECOND);
        uint32_t swings, length, want = SECOND * 10 / tenth;
        count_swings(3 * SECOND, &swings, &length);
        CHECK(swings >= 479 && swings <= 480);                  // the same swings in less time: that is a higher tone
        CHECK(length + 60 > want && length <= want);
        int32_t loudest = 0;
        for (uint32_t i = 0; i < want; i++) loudest = left(i) > loudest ? left(i) : loudest;
        CHECK(loudest > 19900 && loudest <= 20000);
    }
    audio_play(1);
    mix(SECOND);
    for (uint32_t i = 0; i < SECOND; i++) if (left(i) != samples[i]) { CHECK_EQ(left(i), samples[i]); break; }   // as recorded: not one sample differs
    audio_shutdown();
}

// Between two samples there is a line, and the last one has nobody behind it. What lies there in memory is loud here, and not heard.
TEST(audio_pitch_ends_with_the_last_sample) {
    static int16_t quiet[100 + 8];
    fill(quiet, 100, 0);
    fill(quiet + 100, 8, 30000);
    CHECK(audio_init(false) && audio_add_sound(1, quiet, 100));
    for (int i = 0; i < 40; i++) {
        audio_play_with(&(AudioPlay){.name = 1, .volume = 1, .pitch = 0.5f + 0.0375f * (float)i});
        mix(300);
        for (uint32_t k = 0; k < 300; k++) CHECK(left(k) == 0 && right(k) == 0);
    }
    audio_shutdown();
}

TEST(audio_vary_is_a_little_different_each_time) {
    static int16_t samples[2000];
    fill(samples, 2000, 20000);
    CHECK(audio_init(false) && audio_add_sound(1, samples, 2000));
    uint32_t longest = 0, shortest = UINT32_MAX, softest = UINT32_MAX, loudest = 0, equal = 0, before = 0;
    uint64_t digest = HASH_START;
    for (int i = 0; i < 300; i++) {
        audio_play_with(&(AudioPlay){.name = 1, .volume = 1, .pitch = 1, .vary = 0.4f});
        mix(2600);
        uint32_t loud = (uint32_t)left(100), length = 0;
        while (left(length)) length++;
        CHECK(left(2500) == 0);
        if (length > longest) longest = length;
        if (length < shortest) shortest = length;
        if (loud > loudest) loudest = loud;
        if (loud < softest) softest = loud;
        equal += length == before;
        before = length;
        digest = hash_bytes(digest, heard, 2 * 2600 * sizeof heard[0]);
    }
    CHECK(longest <= 2223 && longest > 2180);                   // a tenth lower: 2222
    CHECK(shortest >= 1818 && shortest < 1840);                 // a tenth higher: 1818
    CHECK(softest >= 16000 && softest < 16200 && loudest <= 20000 && loudest > 19800);
    CHECK(equal < 10);
    test_digest("audio_vary", digest);
    audio_shutdown();
}

TEST(audio_music_has_no_seam) {
    static int16_t samples[4801];                               // no multiple of any block
    sine(samples, 4801, 40, 26000);
    CHECK(audio_init(false) && audio_add_sound(1, samples, 4801));
    CHECK(audio_music(1, 1, 0));
    mix(3 * SECOND);
    int32_t steepest = 0;
    for (uint32_t i = 1; i < 4801; i++) steepest = abs(samples[i] - samples[i - 1]) > steepest ? abs(samples[i] - samples[i - 1]) : steepest;
    uint32_t wrong = 0;
    for (uint32_t i = 0; i < 3 * SECOND; i++) {
        wrong += left(i) != samples[i % 4801] || right(i) != left(i);
        if (i) wrong += abs(left(i) - left(i - 1)) > steepest;
    }
    CHECK_EQ(wrong, 0);
    audio_shutdown();
}

// Two pieces of a single loudness each: everything that can be heard is what the fades do.
TEST(audio_music_fades_and_is_never_louder) {
    static int16_t calm[9000], fight[9000];
    fill(calm, 9000, 20000);
    fill(fight, 9000, 20000);
    CHECK(audio_init(false) && audio_add_sound(1, calm, 9000) && audio_add_sound(2, fight, 9000));
    CHECK(audio_music(1, 0.5f, 60));
    mix(2 * SECOND);
    CHECK_EQ(left(0), 0);
    CHECK(left(SECOND / 2) > 4950 && left(SECOND / 2) < 5050);
    CHECK(left(SECOND - 10) > 9950 && left(SECOND + 10) == 10000 && left(2 * SECOND - 1) == 10000);
    for (uint32_t i = 1; i < 2 * SECOND; i++) CHECK(left(i) >= left(i - 1) && left(i) <= 10000);

    CHECK(audio_music(2, 1, 30));                               // from half to full: at no moment both of them add up to more
    mix(SECOND);
    for (uint32_t i = 1; i < SECOND; i++) CHECK(left(i) + 4 >= left(i - 1) && left(i) <= 20000);
    CHECK(left(0) >= 9998 && left(SECOND / 2 + 10) == 20000);

    CHECK(audio_music(1, 1, 60));                               // both equally loud: nothing is heard of the change
    mix(2 * SECOND);
    for (uint32_t i = 0; i < 2 * SECOND; i++) CHECK(left(i) >= 19996 && left(i) <= 20000);

    CHECK(audio_music(1, 0.25f, 60));                           // the same piece: only softer
    mix(2 * SECOND);
    for (uint32_t i = 1; i < 2 * SECOND; i++) CHECK(left(i) <= left(i - 1));
    CHECK_EQ(left(2 * SECOND - 1), 5000);

    CHECK(audio_music(0, 1, 60));                               // silence, and the voice is free
    mix(2 * SECOND);
    CHECK(left(SECOND / 2) > 2400 && left(SECOND / 2) < 2600 && left(SECOND + 10) == 0);
    CHECK(audio_music(0, 1, 0) && audio_music(77, 1, 0));       // nothing to end, and no such piece
    mix(100);
    CHECK_EQ(left(99), 0);
    CHECK(audio_music(1, 1, 0));                                // without a fade it starts at once
    mix(SECOND);
    CHECK(left(0) == 20000 && left(SECOND - 1) == 20000);
    CHECK(audio_music(0, 1, 0));                                // and ends in a hundredth of a second, so that nothing clicks
    mix(SECOND);
    CHECK(left(100) > 10000 && left(SECOND / 100 + 2) == 0);
    for (uint32_t i = 1; i < SECOND; i++) CHECK(abs(left(i) - left(i - 1)) < 60);
    audio_shutdown();
}

// Every sample says where in the piece it is.
TEST(audio_music_goes_on_at_the_same_moment) {
    static int16_t calm[10000], fight[10000], other[7000];
    for (int i = 0; i < 10000; i++) calm[i] = (int16_t)(i + 1), fight[i] = (int16_t)(-i - 1);
    for (int i = 0; i < 7000; i++) other[i] = (int16_t)(19000 + i);        // all of it below where the limiter begins
    CHECK(audio_init(false) && audio_add_sound(1, calm, 10000) && audio_add_sound(2, fight, 10000) && audio_add_sound(3, other, 7000));
    CHECK(audio_music(1, 1, 0));
    mix(12345);
    CHECK(audio_music(2, 1, 10));
    mix(10 * TICK + 10);
    mix(1);
    CHECK_EQ(left(0), -((12345 + 10 * TICK + 10) % 10000 + 1));
    CHECK(audio_music(3, 1, 10));                               // another length: from its beginning
    mix(10 * TICK);
    mix(10);
    CHECK_EQ(left(5), 19000 + (10 * TICK + 5) % 7000);

    CHECK(audio_music(1, 1, 600));                              // back again before it is over
    mix(5 * SECOND / 2);
    CHECK(audio_music(3, 1, 6));
    mix(6 * TICK + 10);
    mix(1);
    CHECK_EQ(left(0), 19000 + (10 * TICK + 10 + 5 * SECOND / 2 + 6 * TICK + 10) % 7000);   // it never stopped

    // A third piece while the first two change over: the softer one makes room, and nothing jumps.
    fill(calm, 10000, 10000);
    fill(fight, 10000, 10000);
    fill(other, 7000, 10000);
    CHECK(audio_music(1, 1, 60) && audio_music(3, 1, 60));
    mix(SECOND / 5);
    CHECK(audio_music(1, 1, 60));
    mix(SECOND / 5);
    CHECK(audio_music(2, 1, 60));
    mix(3 * SECOND);
    for (uint32_t i = 1; i < 3 * SECOND; i++) CHECK(abs(left(i) - left(i - 1)) < 30 && left(i) <= 10000);
    CHECK_EQ(left(3 * SECOND - 1), 10000);
    for (uint32_t i = 0; i < 200; i++) CHECK(audio_music(i % 3 + 1, 1, i % 40) && (mix(i * 13 % 900 + 1), true));     // a mad script
    CHECK(audio_music(2, 1, 6));
    mix(SECOND);
    CHECK_EQ(left(SECOND - 1), 10000);

    CHECK(audio_music(2, 0, 6));                                // volume 0 is not the end: it goes on and is there again
    mix(SECOND);
    CHECK_EQ(left(SECOND - 1), 0);
    fight[(SECOND / 100 + 2) % 10000] = 0;
    CHECK(audio_music(2, 1, 0));
    mix(SECOND);
    CHECK_EQ(left(SECOND - 1), 10000);
    audio_shutdown();
}

TEST(audio_music_has_its_own_voices) {
    static int16_t samples[SECOND], piece[SECOND];
    fill(samples, SECOND, 100);
    fill(piece, SECOND, 10000);
    CHECK(audio_init(false) && audio_add_sound(1, samples, SECOND) && audio_add_sound(2, piece, SECOND));
    CHECK(audio_music(2, 1, 0));
    for (int i = 0; i < 20; i++) audio_play(1);
    mix(100);
    CHECK_EQ(left(50), 11600);
    CHECK_EQ(audio_refused(), 4);
    audio_shutdown();
    CHECK(audio_music(2, 1, 0) && audio_done(5));               // no sound at all is no reason to ask forever
}

// Without speakers nobody mixes, so nobody else takes the commands: whoever sends one does it, and none is ever refused.
TEST(audio_without_speakers_never_gets_stuck) {
    static int16_t a[100], b[100];
    fill(a, 100, 1000);
    fill(b, 100, 2000);
    CHECK(audio_init(false) && audio_add_sound(1, a, 100));
    for (int i = 0; i < 100; i++) {
        for (int k = 0; k < 70; k++) audio_play(1);                 // more than the queue holds
        const uint32_t ticket = audio_change_sound(1, i % 2 ? a : b, 100);
        CHECK(ticket && audio_done(ticket));
        for (int k = 0; k < 70; k++) CHECK(audio_music(1, 1, (uint32_t)k));
    }
    audio_shutdown();
}

// With speakers the queue fills when somebody sends faster than they take. The caller hears of it, and asks again.
TEST(audio_queue_is_full_for_a_moment) {
    static int16_t piece[1000];
    fill(piece, 1000, 100);
    CHECK(audio_init_silent() && audio_add_sound(1, piece, 1000));
    uint32_t sent = 0;
    while (sent < 10000000 && audio_music(1, 1, 0)) sent++;
    CHECK(sent >= 64 && sent < 10000000);
    bool again = false;
    for (int i = 0; i < 500 && !again; i++, plat_sleep_ns(2000000)) again = audio_change_sound(1, piece, 999) != 0;
    CHECK(again);
    audio_shutdown();
}

// A piece that ends keeps its own fade, whatever is asked of the new one meanwhile: another volume in every tick, or at once.
TEST(audio_music_that_ends_keeps_its_fade) {
    static int16_t old[6000], none[6000];
    fill(old, 6000, 10000);
    for (int slow = 0; slow < 3; slow++) {
        CHECK(audio_init(false) && audio_add_sound(1, old, 6000) && audio_add_sound(2, none, 6000));
        CHECK(audio_music(1, 1, 0) && (mix(TICK), true) && audio_music(2, 0.5f, 30));
        for (int tick = 1; tick <= 40; tick++) {
            mix(TICK);
            const int32_t want = tick < 30 ? 10000 - tick * 10000 / 30 : 0;
            CHECK(abs(left(TICK - 1) - want) < 20);
            if (slow) CHECK(audio_music(2, 0.5f + 0.01f * (float)(tick % 2), slow == 1 ? 30 : 0));
        }
        audio_shutdown();
    }
    // Silence is asked of everybody: what was ending slowly ends with the rest.
    CHECK(audio_init(false) && audio_add_sound(1, old, 6000) && audio_add_sound(2, none, 6000));
    CHECK(audio_music(1, 1, 0) && (mix(TICK), true) && audio_music(2, 1, 600) && (mix(TICK), true) && audio_music(0, 0, 6));
    mix(7 * TICK);
    CHECK(left(3 * TICK) > 4000 && left(7 * TICK - 1) == 0);
    CHECK(audio_music(1, 1, 0) && (mix(TICK), true) && audio_music(2, 1, 30) && (mix(15 * TICK), true) && audio_music(0, 0, 600));
    mix(16 * TICK);
    CHECK(left(5 * TICK) > 2000 && left(16 * TICK - 1) == 0);      // and what was ending soon still ends soon
    audio_shutdown();
}

// ---- the limiter ----
// The same in fractions: how loud a peak may stay, and the whole of it softer until it has let go again.
static double bent(double peak) { return peak <= 26214 ? peak : 26214 + 6554 * (peak - 26214) / (peak - 26214 + 6554); }

TEST(audio_loud_is_softer_and_never_cut) {
    static int16_t samples[SECOND], quiet[SECOND];
    sine(samples, SECOND, 200, 32000);
    sine(quiet, SECOND, 440, 1500);
    CHECK(audio_init(false) && audio_add_sound(1, samples, SECOND) && audio_add_sound(2, quiet, SECOND));
    for (int i = 0; i < 16; i++) audio_play_with(&(AudioPlay){.name = 1, .volume = 1, .pitch = 1, .side = i < 8 ? 0 : 0.5f});
    mix(SECOND);
    double gain = 1, worst = 0, off = 0;
    for (uint32_t i = 0; i < SECOND; i++) {
        const double r = 16 * samples[i], l = 8 * samples[i] + 8 * (samples[i] / 2), peak = fabs(r);
        gain = fmin(1, gain * (1 + 1.0 / 32768));
        gain = fmin(gain, peak > 0 ? bent(peak) / peak : 1);
        worst = fmax(worst, fmax(fabs(l * gain - left(i)), fabs(r * gain - right(i))));
        CHECK(abs(left(i)) < 32768 && abs(right(i)) < 32768 && heard[2 * i] < 1 && heard[2 * i + 1] > -1);
        // After its first swing it is a clean sine again, only softer. What was cut off had flat tops and corners.
        if (i > SECOND / 200) off = fmax(off, fabs(right(i) - 32700 * (double)samples[i] / 32000) / 32700);
    }
    CHECK(worst < 20 && off < 0.02);
    printf("  16 full sounds: at most %.1f away from the slow limiter, %.1f %% from a clean sine\n", worst, off * 100);

    // It lets go slowly: no sixtieth of a second is much louder than the one before, and in the end it is out of the way.
    CHECK(audio_music(2, 1, 0));
    mix(4 * SECOND);
    int32_t before = 0;
    for (uint32_t tick = 1; tick < 240; tick++) {
        int32_t most = 0;
        for (uint32_t i = tick * TICK; i < (tick + 1) * TICK; i++) most = abs(left(i)) > most ? abs(left(i)) : most;
        if (before) CHECK(most * 100 <= before * 104 + 200 && most + 30 >= before);
        before = most;
    }
    CHECK_EQ(left(4 * SECOND - 109), quiet[SECOND - 109]);
    audio_shutdown();
}

// Whatever stays below 0.8 comes out as it went in, bit for bit, however much there is of it.
TEST(audio_quiet_is_not_touched) {
    static int16_t samples[SECOND];
    Pcg32 r;
    pcg32_seed(&r, 3, 3);
    for (int i = 0; i < SECOND; i++) samples[i] = (int16_t)(((int32_t)pcg32_below(&r, 2 * 1638 + 1) - 1638));
    samples[7] = 1638;                                          // 16 times this is 26208, the most that is still quiet
    CHECK(audio_init(false) && audio_add_sound(1, samples, SECOND));
    for (int i = 0; i < 16; i++) audio_play(1);
    mix(SECOND);
    uint32_t wrong = 0;
    for (uint32_t i = 0; i < SECOND; i++) wrong += left(i) != 16 * samples[i] || right(i) != left(i);
    CHECK_EQ(wrong, 0);
    audio_shutdown();
}

// The samples lie in memory of exactly their size, and it is given back as soon as the mixer allows it: the sanitizers see every step too far.
typedef struct { int16_t *now, *old; uint32_t ticket; } Changing;
static bool change(Changing *c, uint32_t name, uint32_t frames, int16_t value) {
    if (c->old && !audio_done(c->ticket)) return false;
    free(c->old);
    c->old = NULL;
    int16_t *samples = malloc(frames * sizeof *samples);
    fill(samples, frames, value);
    if (!c->now) {
        CHECK(audio_add_sound(name, samples, frames));
        c->now = samples;
        return true;
    }
    c->ticket = audio_change_sound(name, samples, frames);
    if (!c->ticket) { free(samples); return false; }
    c->old = c->now;
    c->now = samples;
    return true;
}

TEST(audio_new_samples_under_what_plays) {
    Changing effect = {0}, music = {0}, ending = {0};
    CHECK(audio_init(false));
    CHECK(change(&effect, 1, 5000, 1000) && change(&music, 2, 5000, 10000) && change(&ending, 3, 3000, 10000));
    audio_play(1);
    CHECK(audio_music(2, 1, 0));
    mix(4000);
    CHECK_EQ(left(3999), 11000);
    CHECK(change(&effect, 1, 4500, 2000) && change(&music, 2, 4100, 5000));             // both go on where they were, in the new samples
    mix(600);
    CHECK(left(0) == 7000 && left(499) == 7000 && left(500) == 5000 && left(599) == 5000);
    audio_play(1);
    mix(1000);
    CHECK(change(&effect, 1, 1000, 1000) && change(&music, 2, 1, 5000));                // shorter than the place they are at
    mix(100);
    CHECK(left(0) == 5000 && left(99) == 5000);
    CHECK(!audio_change_sound(1, NULL, 0) && !audio_change_sound(1, music.now, 0) && !audio_change_sound(9, music.now, 1));   // an empty file changes nothing
    audio_play(1);
    CHECK(audio_music(3, 1, 60));
    mix(300);
    for (uint32_t i = 0; i < 400; i++) {                                                // all three voices of the music, any length, any moment
        CHECK(change(&effect, 1, 1 + i * 37 % 900, 1000) && change(&music, 2, 1 + i * 53 % 4000, 5000) && change(&ending, 3, 1 + i * 71 % 3000, 5000));
        audio_play_with(&(AudioPlay){.name = 1, .volume = 0.1f, .pitch = 0.5f + (float)(i % 16) / 10, .vary = 1});
        if (i % 9 == 0) CHECK(audio_music(2 + i / 9 % 2, 1, i % 50));
        mix(1 + i * 91 % 1500);
    }
    audio_shutdown();
    Changing *all[] = {&effect, &music, &ending};
    for (int i = 0; i < 3; i++) free(all[i]->now), free(all[i]->old);
}

// The same with a real audio thread: miniaudio's null device calls the mixer, no sound card is needed.
TEST(audio_new_samples_while_the_thread_mixes) {
    Changing effect = {0}, music = {0};
    CHECK(audio_init_silent());
    CHECK(change(&effect, 1, 5000, 1000) && change(&music, 2, 5000, 10000));
    CHECK(audio_music(2, 1, 0));
    uint32_t changed = 0;
    for (uint32_t i = 0; i < 150; i++) {
        audio_play(1);
        changed += change(&effect, 1, 1 + i * 37 % 900, 1000);
        changed += change(&music, 2, 1 + i * 53 % 4000, 5000);
        plat_sleep_ns(2000000);
    }
    CHECK(changed > 20);
    audio_shutdown();
    free(effect.now), free(effect.old), free(music.now), free(music.old);
}

// The headset is pulled out and put back in: the game goes on, and so does its music.
static bool look_until(const char *what) {
    for (int i = 0; i < 1000 && !strstr(last_line, what); i++, plat_sleep_ns(5000000)) audio_look();
    return strstr(last_line, what) != NULL;
}
TEST(audio_speakers_come_back) {
    static int16_t piece[SECOND], hit[SECOND];
    fill(piece, SECOND, 100);
    fill(hit, SECOND, 100);
    last_line[0] = 0;
    plat_log_into(keep_line);
    CHECK(audio_init_silent() && audio_add_sound(1, piece, SECOND) && audio_add_sound(2, hit, SECOND) && audio_music(1, 1, 0));
    for (int round = 0; round < 3; round++) {
        audio_look();
        speakers_pull(true);
        CHECK(look_until("the speakers are gone"));
        for (int i = 0; i < 200; i++) audio_play(2), CHECK(audio_music(1, 1, (uint32_t)i));
        const uint32_t ticket = audio_change_sound(2, hit, SECOND - 1);
        CHECK(ticket && audio_done(ticket));                    // live reload goes on, too
        CHECK_EQ(audio_refused(), 0);                           // none of them is worth a line in the log
        speakers_pull(false);
        CHECK(look_until("there are speakers again"));
        const uint32_t now = audio_change_sound(1, piece, SECOND);
        bool taken = false;
        for (int i = 0; i < 400 && !taken; i++, plat_sleep_ns(5000000)) taken = audio_done(now);
        CHECK(now && taken);                                    // somebody mixes
    }
    speakers_pull(true);                                        // and the game may end at any moment of it
    audio_shutdown();
    plat_log_into(NULL);
}

// Two channels stay in their ears, with a side, with another pitch and as music.
TEST(audio_two_channels) {
    static int16_t both[2 * 400];
    for (int i = 0; i < 400; i++) both[2 * i] = 12000, both[2 * i + 1] = -8000;
    CHECK(audio_init(false) && audio_add_samples(1, &(AudioSamples){both, 400, 2, false}) && !audio_add_samples(2, &(AudioSamples){both, 400, 3, false}));
    static const struct { float side, pitch; int32_t left, right; } cases[] = {{0, 1, 12000, -8000}, {-0.5f, 1, 12000, -4000}, {1, 1, 0, -8000}, {0, 0.5f, 12000, -8000}, {0, 3, 12000, -8000}};
    for (size_t i = 0; i < sizeof cases / sizeof *cases; i++) {
        audio_play_with(&(AudioPlay){.name = 1, .volume = 1, .pitch = cases[i].pitch, .side = cases[i].side});
        mix(1000);
        CHECK_EQ(left(100), cases[i].left);
        CHECK_EQ(right(100), cases[i].right);
        CHECK(left(999) == 0 && right(999) == 0);
    }
    CHECK(audio_music(1, 0.5f, 0));
    mix(1000);
    CHECK(left(999) == 6000 && right(999) == -4000);
    audio_shutdown();
}

// A packed sound is heard exactly like its samples, however it is played: from the start, over its end, faster, slower, and when
// it takes the place of another one in the middle of a piece.
TEST(audio_packed_is_the_same_sound) {
    enum { FRAMES = QOA_FRAME + 777 };
    static int16_t samples[FRAMES * 2], open[(FRAMES + QOA_SLICE) * 2];
    static uint8_t packed[FRAMES * 2];
    static float first[2 * 2 * SECOND];
    for (uint32_t i = 0; i < FRAMES; i++) samples[2 * i] = (int16_t)(sin_q15((uint16_t)(i * 700)) / 3), samples[2 * i + 1] = (int16_t)(sin_q15((uint16_t)(i * 411)) / 4);
    CHECK(qoa_bytes(FRAMES, 2) <= sizeof packed);
    qoa_encode(samples, FRAMES, 2, packed);
    QoaReader r = {0};
    for (uint32_t s = 0; s * QOA_SLICE < FRAMES; s++) qoa_slice(&r, packed, 2, s, (int16_t (*)[2])(void *)(open + s * QOA_SLICE * 2));
    const AudioSamples kinds[2] = {{open, FRAMES, 2, false}, {packed, FRAMES, 2, true}};
    static int16_t other[2 * FRAMES];
    for (int part = 0; part < 6; part++) for (int kind = 0; kind < 2; kind++) {
        CHECK(audio_init(false) && audio_add_samples(1, &kinds[kind]) && audio_add_samples(2, &(AudioSamples){other, FRAMES, 2, false}));
        if (part < 4) audio_play_with(&(AudioPlay){.name = 1, .volume = 1, .pitch = (const float[]){1, 0.37f, 1.9f, 4}[part], .side = 0.2f});
        else CHECK(audio_music(part == 4 ? 1 : 2, 1, 0));
        if (part == 5) {                                           // silence of the same length plays, and the piece comes in its place
            mix(4321);
            CHECK(audio_change_samples(2, &kinds[kind]));
        }
        mix(2 * SECOND);
        if (kind == 0) memcpy(first, heard, sizeof first);
        else CHECK(memcmp(first, heard, sizeof first) == 0);
        CHECK(left(1234) != 0 || right(1234) != 0);
        audio_shutdown();
    }
}

// ---- the echo of a room ----
// One clap in a room, and what one hears of it alone: with the echo less without it. Then the measure of room acoustics, after Schroeder:
// how much is still to come at each moment, in decibels, and how fast that falls.
static float dry[2 * 4 * SECOND];
static float wet_level(uint32_t from, uint32_t to) {
    double sum = 0;
    for (uint32_t i = 2 * from; i < 2 * to; i++) sum += (double)heard[i] * (double)heard[i];
    return (float)sum;
}
static void clap(float amount, float seconds, float side, float echo) {
    static int16_t noise[480];
    Pcg32 r;
    pcg32_seed(&r, 5, 5);
    int32_t soft = 0;                                               // as most sounds are: more of the low tones
    for (int i = 0; i < 480; i++) soft += ((int32_t)pcg32_below(&r, 60001) - 30000 - soft) / 4, noise[i] = (int16_t)soft;
    CHECK(audio_init(false) && audio_add_sound(1, noise, 480) && audio_echo(amount, seconds));
    audio_play_with(&(AudioPlay){.name = 1, .volume = 1, .pitch = 1, .side = side, .echo = echo});
    mix(4 * SECOND);
    audio_shutdown();
}

TEST(audio_echo_fades_as_asked) {
    clap(0, 1, 0, 1);
    memcpy(dry, heard, sizeof dry);
    const float loud = wet_level(0, SECOND);
    clap(1, 1, 0, 0);                                               // it goes on beside the ear, whatever the room is
    CHECK_EQ(memcmp(heard, dry, sizeof heard), 0);
    const float asked[] = {0.3f, 0.6f, 1, 2, 3};
    for (int k = 0; k < 5; k++) {
        clap(1, asked[k], 0, 1);
        for (uint32_t i = 0; i < 2 * 4 * SECOND; i++) heard[i] -= dry[i];
        // High tones go first, so what is measured is a little shorter than what was asked for, which holds for the low ones.
        const double all = (double)wet_level(0, 4 * SECOND);
        double rest = all;
        float at5 = 0, at25 = 0, first = 0;
        for (uint32_t i = 0; i < 4 * SECOND; i++) {
            if (first == 0 && heard[2 * i] != 0) first = (float)i / SECOND;
            rest -= (double)heard[2 * i] * (double)heard[2 * i] + (double)heard[2 * i + 1] * (double)heard[2 * i + 1];
            if (at5 == 0 && rest < all * 0.316) at5 = (float)i / SECOND;
            if (at25 == 0 && rest < all * 0.00316) at25 = (float)i / SECOND;
        }
        const float measured = (at25 - at5) * 3, louder = (float)all / loud;
        // Nobody can tell single echoes from each other when the samples of 20 ms are spread as those of noise are: 0.32 of them lie
        // outside of what is usual. Abel and Huang measure it like this.
        double usual = 0;
        uint32_t outside = 0;
        const uint32_t from = (uint32_t)(0.12f * SECOND);
        for (uint32_t i = from; i < from + 960; i++) usual += (double)heard[2 * i] * (double)heard[2 * i] / 960;
        for (uint32_t i = from; i < from + 960; i++) outside += (double)heard[2 * i] * (double)heard[2 * i] > usual;
        double both = 0;
        for (uint32_t i = SECOND / 10; i < SECOND; i++) both += (double)heard[2 * i] * (double)heard[2 * i + 1];
        const double alike = both / (double)wet_level(SECOND / 10, SECOND) * 2;
        printf("  %.1f s: measured %.2f s, begins after %.0f ms, %.2f times the sound, dense %.2f, the ears are alike %.2f\n", (double)asked[k], (double)measured, (double)first * 1000,
               (double)louder, outside / 960.0 / 0.317, alike);
        CHECK(measured > asked[k] * 0.9f && measured < asked[k] * 1.05f);
        CHECK(louder > 0.3f && louder < 1.1f && first > 0.02f && first < 0.03f);
        CHECK(outside > 960 * 0.24 && fabs(alike) < 0.25);
    }
    test_digest("audio_echo", hash_bytes(HASH_START, heard, sizeof heard));
    clap(1, 0.5f, 0, 1);
    for (uint32_t i = 2 * 2 * SECOND; i < 2 * 4 * SECOND; i++) CHECK(heard[i] == 0);        // and then it is silent, to the last bit
}

TEST(audio_echo_never_breaks) {
    static int16_t full[SECOND];
    sine(full, SECOND, 440, 32767);
    CHECK(audio_init(false) && audio_add_sound(1, full, SECOND) && audio_echo(9, 99));       // the nearest values that exist: 1 and 10 seconds
    for (int i = 0; i < 16; i++) audio_play_with(&(AudioPlay){.name = 1, .volume = 1, .pitch = 1, .echo = 1});
    mix(4 * SECOND);
    for (uint32_t i = 0; i < 2 * 4 * SECOND; i++) CHECK(heard[i] < 1 && heard[i] > -1);
    CHECK(wet_level(3 * SECOND, 4 * SECOND) > 0.1f);
    // Out of the church into the open: no click, and a tenth of a second later nothing is left of it.
    CHECK(audio_echo(0, 1));
    const float was = heard[2 * (4 * SECOND - 1)];
    mix(SECOND);
    float most = fabsf(heard[0] - was);
    for (uint32_t i = 1; i < SECOND; i++) most = fabsf(heard[2 * i] - heard[2 * i - 2]) > most ? fabsf(heard[2 * i] - heard[2 * i - 2]) : most;
    printf("  steps of up to %.3f, and %g is left\n", (double)most, (double)wet_level(SECOND / 5, SECOND));
    CHECK(most < 0.12f && wet_level(SECOND / 5, SECOND) == 0);
    CHECK(audio_echo(NAN, NAN));
    audio_shutdown();
}
