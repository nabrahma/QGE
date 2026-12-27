// miniaudio, which only drives the speakers: audio.c does the mixing. Everything else it can do is switched off.
#include "platform/internal.h"
#include <stdatomic.h>
#include <stdlib.h>
#include <string.h>
#include <SDL3/SDL.h>

#define MINIAUDIO_IMPLEMENTATION
#define MA_NO_DECODING
#define MA_NO_ENCODING
#define MA_NO_GENERATION
#define MA_NO_RESOURCE_MANAGER
#define MA_NO_NODE_GRAPH
#define MA_NO_ENGINE
#define MA_ENABLE_ONLY_SPECIFIC_BACKENDS
#define MA_ENABLE_WASAPI
#define MA_ENABLE_PULSEAUDIO
#define MA_ENABLE_ALSA
#define MA_ENABLE_NULL
#include "miniaudio.h"

static ma_context context;
static ma_device device;
static _Atomic uint32_t allocations;

static void *counted_malloc(size_t bytes, void *user) { (void)user; allocations++; return malloc(bytes); }
static void *counted_realloc(void *p, size_t bytes, void *user) { (void)user; allocations++; return realloc(p, bytes); }
static void counted_free(void *p, void *user) { (void)user; free(p); }
uint32_t speakers_allocations(void) { return allocations; }

static void on_audio(ma_device *d, void *out, const void *in, ma_uint32 frames) {
    (void)d;
    (void)in;
    audio_mix(out, frames);
}

static const char *trouble;                       // why there are none, for plat_error

static bool device_open(bool silent) {
    // miniaudio's null device is named only for `silent`, or a machine without speakers would look like it has some.
    static const ma_backend real[] = {ma_backend_wasapi, ma_backend_pulseaudio, ma_backend_alsa}, none[] = {ma_backend_null};
    ma_context_config c = ma_context_config_init();
    c.allocationCallbacks = (ma_allocation_callbacks){NULL, counted_malloc, counted_realloc, counted_free};
    ma_result result = ma_context_init(silent ? none : real, silent ? 1 : 3, &c, &context);
    if (result != MA_SUCCESS) { trouble = ma_result_description(result); return false; }

    ma_device_config d = ma_device_config_init(ma_device_type_playback);
    d.playback.format = ma_format_f32;
    d.playback.channels = 2;
    d.sampleRate = AUDIO_HZ;
    d.dataCallback = on_audio;
    d.noPreSilencedOutputBuffer = MA_TRUE;   // audio_mix writes every sample
    d.noClip = MA_TRUE;                      // and stays between -1 and 1
    result = ma_device_init(&context, &d, &device);
    if (result == MA_SUCCESS) return true;
    ma_context_uninit(&context);
    trouble = ma_result_description(result);
    return false;
}
static void device_close(void) {             // waits for the audio thread
    ma_device_uninit(&device);
    ma_context_uninit(&context);
}

// A headset is pulled out, a Bluetooth box falls asleep, the computer wakes up: then the device stops, and miniaudio finds the next one only
// if there is one at that moment. So a thread of its own looks after it. It opens and closes everything, for that takes up to 0.4 seconds.
// The mixer has one owner at a time. Each state can be left by one side only, and what it leaves behind the other one finds done:
//   PLAYS -> LOST    this thread: the device is closed, nobody mixes
//   LOST  -> GONE    the main thread: from now on it takes the commands itself
//   GONE  -> THERE   this thread: a device is open, and does not play yet
//   THERE -> PLAYS   the main thread has let go of the mixer, and this one starts the device; LOST when it does not start
typedef enum { PLAYS, LOST, GONE, THERE, GO } State;
enum { LOOK_MS = 500, FIRST_MS = 1000, LONGEST_MS = 16000 };              // so long between two tries, twice as long after each
static struct {
    SDL_Thread    *thread;
    SDL_Semaphore *wake, *first;
    bool           silent;
    _Atomic int    state;
    _Atomic bool   quit, pulled;             // pulled: for tests, see speakers_pull
} keeper;

static bool device_start(void) {
    const ma_result result = ma_device_start(&device);
    if (result == MA_SUCCESS) return true;
    trouble = ma_result_description(result);
    device_close();
    return false;
}
static int keep_speakers(void *nothing) {
    (void)nothing;
    int state = device_open(keeper.silent) && device_start() ? PLAYS : GONE, pause = FIRST_MS;
    atomic_store(&keeper.state, state);
    SDL_SignalSemaphore(keeper.first);
    while (!atomic_load(&keeper.quit)) {
        SDL_WaitSemaphoreTimeout(keeper.wake, state == GONE ? pause : LOOK_MS);
        state = atomic_load(&keeper.state);
        const bool pulled = atomic_load(&keeper.pulled);
        if (atomic_load(&keeper.quit)) break;
        if (state == PLAYS && (pulled || ma_device_get_state(&device) != ma_device_state_started)) device_close(), state = LOST, pause = FIRST_MS;
        else if (state == GONE && !pulled && device_open(keeper.silent)) state = THERE;
        else if (state == GONE) pause = pause * 2 < LONGEST_MS ? pause * 2 : LONGEST_MS;
        else if (state == GO) state = device_start() ? PLAYS : LOST;
        else continue;                       // it is for the main thread
        atomic_store(&keeper.state, state);
    }
    if (state == PLAYS || state == THERE || state == GO) device_close();
    return 0;
}

bool speakers_open(bool silent) {
    memset(&keeper, 0, sizeof keeper);
    keeper.silent = silent;
    keeper.wake = SDL_CreateSemaphore(0), keeper.first = SDL_CreateSemaphore(0);
    keeper.thread = keeper.wake && keeper.first ? SDL_CreateThread(keep_speakers, "qge speakers", NULL) : NULL;
    if (!keeper.thread) return plat_fail("no thread for the speakers", SDL_GetError());
    SDL_WaitSemaphore(keeper.first);
    return atomic_load(&keeper.state) == PLAYS || plat_fail("no speakers", trouble);
}
SpeakersNews speakers_news(void) {
    const int state = keeper.thread ? atomic_load(&keeper.state) : PLAYS;
    return state == LOST ? SPEAKERS_LOST : state == THERE ? SPEAKERS_THERE : SPEAKERS_NO_NEWS;
}
void speakers_answer(void) {
    atomic_store(&keeper.state, atomic_load(&keeper.state) == LOST ? GONE : GO);
    SDL_SignalSemaphore(keeper.wake);
}
void speakers_pull(bool out) {
    atomic_store(&keeper.pulled, out);
    SDL_SignalSemaphore(keeper.wake);
}

void speakers_close(void) {
    atomic_store(&keeper.quit, true);
    if (keeper.wake) SDL_SignalSemaphore(keeper.wake);
    SDL_WaitThread(keeper.thread, NULL);
    SDL_DestroySemaphore(keeper.wake), SDL_DestroySemaphore(keeper.first);
    keeper.thread = NULL, keeper.wake = keeper.first = NULL;
}
