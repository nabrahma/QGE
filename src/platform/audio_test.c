// The mixer without a sound card: what it hands to the speakers is looked at sample by sample.
#include "platform/platform.h"
#include "base/test.h"
#include "platform/internal.h"
#include <math.h>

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
    sine(samples, 4801, 40, 30000);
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
    for (int i = 0; i < 7000; i++) other[i] = (int16_t)(20000 + i);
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
    CHECK_EQ(left(5), 20000 + (10 * TICK + 5) % 7000);

    CHECK(audio_music(1, 1, 600));                              // back again before it is over
    mix(5 * SECOND / 2);
    CHECK(audio_music(3, 1, 6));
    mix(6 * TICK + 10);
    mix(1);
    CHECK_EQ(left(0), 20000 + (10 * TICK + 10 + 5 * SECOND / 2 + 6 * TICK + 10) % 7000);   // it never stopped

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
    for (int i = 0; i < 64; i++) CHECK(audio_music(2, 1, 0));
    CHECK(!audio_music(0, 1, 0));                               // the queue is full: the caller asks again
    CHECK_EQ(audio_change_sound(1, piece, SECOND), 0);
    audio_shutdown();
    CHECK(audio_music(2, 1, 0) && audio_done(5));               // no sound at all is no reason to ask forever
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
