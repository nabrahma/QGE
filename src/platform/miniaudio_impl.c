// miniaudio, which only drives the speakers: audio.c does the mixing. Everything else it can do is switched off.
#include "platform/internal.h"
#include <stdatomic.h>
#include <stdlib.h>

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

bool speakers_open(bool silent) {
    // miniaudio's null device is named only for `silent`, or a machine without speakers would look like it has some.
    static const ma_backend real[] = {ma_backend_wasapi, ma_backend_pulseaudio, ma_backend_alsa}, none[] = {ma_backend_null};
    ma_context_config c = ma_context_config_init();
    c.allocationCallbacks = (ma_allocation_callbacks){NULL, counted_malloc, counted_realloc, counted_free};
    ma_result result = ma_context_init(silent ? none : real, silent ? 1 : 3, &c, &context);
    if (result != MA_SUCCESS) return plat_fail("no sound", ma_result_description(result));

    ma_device_config d = ma_device_config_init(ma_device_type_playback);
    d.playback.format = ma_format_f32;
    d.playback.channels = 2;
    d.sampleRate = AUDIO_HZ;
    d.dataCallback = on_audio;
    d.noPreSilencedOutputBuffer = MA_TRUE;   // audio_mix writes every sample
    d.noClip = MA_TRUE;                      // and stays between -1 and 1
    result = ma_device_init(&context, &d, &device);
    if (result == MA_SUCCESS) {
        result = ma_device_start(&device);
        if (result == MA_SUCCESS) return true;
        ma_device_uninit(&device);
    }
    ma_context_uninit(&context);
    return plat_fail("no speakers", ma_result_description(result));
}

void speakers_close(void) {
    ma_device_uninit(&device);
    ma_context_uninit(&context);
}
