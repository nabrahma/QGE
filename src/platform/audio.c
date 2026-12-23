// The mixer. It adds up whole numbers and divides once at the end, so every compiler makes the same sound.
#include "platform/internal.h"
#include <assert.h>
#include <stdatomic.h>
#include <string.h>

enum { MAX_VOICES = 16, PLAY_QUEUE = 64, MIX_BLOCK = 256 };
typedef struct { uint32_t name, frames; const int16_t *samples; } Sound;
typedef struct { const int16_t *at; uint32_t left; } Voice;

static struct {
    bool     on, device;
    Sound    sounds[MAX_SOUNDS];                 // main thread
    uint32_t sound_count;

    Voice            queue[PLAY_QUEUE];          // from the main thread to the audio thread, without a lock
    _Atomic uint32_t played, taken;              // each written by one side only
    _Atomic uint32_t refused;

    Voice    voices[MAX_VOICES];                 // audio thread
    uint32_t voice_count;
} audio;

bool audio_init(bool with_device) {
    assert(!audio.on);
    memset(&audio, 0, sizeof audio);
    audio.on = true;
    audio.device = with_device && speakers_open(false);   // without speakers the game goes on; plat_error says why
    return true;
}

void audio_shutdown(void) {
    if (audio.device) speakers_close();          // waits for the audio thread
    audio.on = audio.device = false;
}

bool audio_add_sound(uint32_t name, const int16_t *mono, uint32_t frames) {
    assert(audio.on);
    if (!mono || frames == 0) return plat_fail("sound", "no samples");
    if (audio.sound_count == MAX_SOUNDS) return plat_fail("sound", "no room for more sounds");
    for (uint32_t i = 0; i < audio.sound_count; i++)
        if (audio.sounds[i].name == name) return plat_fail("sound", "the name is taken");
    audio.sounds[audio.sound_count++] = (Sound){name, frames, mono};
    return true;
}

void audio_change_sound(uint32_t name, const int16_t *mono, uint32_t frames) {
    if (!mono || frames == 0) return;
    for (uint32_t i = 0; i < audio.sound_count; i++)
        if (audio.sounds[i].name == name) audio.sounds[i] = (Sound){name, frames, mono};
}

static void refuse(void) { atomic_fetch_add_explicit(&audio.refused, 1, memory_order_relaxed); }
uint32_t audio_refused(void) { return atomic_load_explicit(&audio.refused, memory_order_relaxed); }

void audio_play(uint32_t name) {
    if (!audio.on) return;
    for (uint32_t i = 0; i < audio.sound_count; i++) {
        if (audio.sounds[i].name != name) continue;
        uint32_t played = atomic_load_explicit(&audio.played, memory_order_relaxed);
        if (played - atomic_load_explicit(&audio.taken, memory_order_acquire) == PLAY_QUEUE) { refuse(); return; }
        audio.queue[played % PLAY_QUEUE] = (Voice){audio.sounds[i].samples, audio.sounds[i].frames};
        atomic_store_explicit(&audio.played, played + 1, memory_order_release);
        return;
    }
}

// Runs on the audio thread: no lock, no allocation, no system call.
void audio_mix(float *stereo, uint32_t frames) {
    uint32_t taken = atomic_load_explicit(&audio.taken, memory_order_relaxed);
    uint32_t played = atomic_load_explicit(&audio.played, memory_order_acquire);
    for (; taken != played; taken++) {
        if (audio.voice_count < MAX_VOICES) audio.voices[audio.voice_count++] = audio.queue[taken % PLAY_QUEUE];
        else refuse();
    }
    atomic_store_explicit(&audio.taken, taken, memory_order_release);

    while (frames > 0) {
        int32_t sum[MIX_BLOCK] = {0};            // 16 voices of 16 bits need 20
        uint32_t block = frames < MIX_BLOCK ? frames : MIX_BLOCK;
        for (uint32_t v = 0; v < audio.voice_count;) {
            Voice *voice = &audio.voices[v];
            uint32_t n = voice->left < block ? voice->left : block;
            for (uint32_t i = 0; i < n; i++) sum[i] += voice->at[i];
            voice->at += n;
            voice->left -= n;
            if (voice->left == 0) *voice = audio.voices[--audio.voice_count];
            else v++;
        }
        for (uint32_t i = 0; i < block; i++) {
            int32_t s = sum[i] < -32768 ? -32768 : sum[i] > 32767 ? 32767 : sum[i];
            stereo[2 * i] = stereo[2 * i + 1] = (float)s / 32768.0f;   // exact
        }
        stereo += 2 * block;
        frames -= block;
    }
}
