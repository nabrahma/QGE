// The mixer. It adds up whole numbers and divides once at the end, so every compiler makes the same sound.
// The main thread only writes commands into a queue; the audio thread takes them out and owns everything that sounds.
#include "platform/internal.h"
#include "base/base.h"
#include <assert.h>
#include <stdatomic.h>
#include <string.h>

enum { MAX_VOICES = 16, MUSIC_VOICES = 2, AUDIO_QUEUE = 64, MIX_BLOCK = 256 };
enum { FULL = 1 << 15,                           // volume 1
       FINE = 1 << 15,                           // a fade counts in parts of a volume step, or a slow one would not move at all
       HURRY = AUDIO_HZ / 100,                   // 10 ms: the shortest time in which music ends without a click
       LOUD = FULL * 8 / 10,                     // sums up to here are played as they are, see limited
       WHOLE = 1 << 30 };                        // the limiter does nothing
#define ONE (1ull << 32)                         // one sample, for places between two of them

typedef struct { uint32_t name, frames; const void *samples; uint8_t channels; bool packed; } Sound;             // never without a sample: audio_add_samples and audio_change_samples refuse that
typedef struct { QoaReader reader; uint32_t slice[2]; int16_t open[2][QOA_SLICE][2]; } Unpacked;     // the last two slices of a packed sound that somebody asked for; slice: their number + 1
typedef struct { Sound sound; uint64_t at, step; int32_t left, right, send_left, send_right; Unpacked open; } Voice;        // at and step in samples * ONE, the others in FULL; send: into the echo
typedef struct { Sound sound; int32_t volume; uint32_t fade; } Piece;                // fade in samples
typedef struct { bool on, ending; Sound sound; uint32_t at; int32_t level, target, step; Unpacked open; } Loop;   // levels in FULL * FINE, step per sample
typedef struct { enum { START_VOICE, START_MUSIC, NEW_SAMPLES, NEW_ECHO } kind; Sound sound; uint64_t step; int32_t left, right, send_left, send_right; Piece piece; const void *old; float amount, seconds; } Command;

static struct {
    bool     on, device, wanted;                 // device: another thread calls audio_mix. wanted: one should, but there may be no speakers now
    Sound    sounds[MAX_SOUNDS];                 // main thread
    uint32_t sound_count;
    Pcg32    chance;                             // what `vary` draws from; the game has its own and never sees this one

    Command          queue[AUDIO_QUEUE];         // from the main thread to the audio thread, without a lock
    _Atomic uint32_t sent, taken;                // each written by one side only
    _Atomic uint32_t refused, refused_name;      // refused_name: of the last one

    Voice    voices[MAX_VOICES];                 // audio thread
    uint32_t voice_count;
    Loop     music[MUSIC_VOICES];                // the one that plays and the one that is ending
    Piece    next;                               // waits until one of the two is free; no samples = nothing waits
    int32_t  softer;                             // what the limiter leaves of everything, in WHOLE
    int32_t  level[2];                           // of sounds and of music, on their way to `levels`, in FULL
} audio;
static _Atomic int32_t levels[2] = {FULL, FULL};           // as the player wants it: of the program, so it is there before anything plays

static void start(void) {
    assert(!audio.on);
    memset(&audio, 0, sizeof audio);
    pcg32_seed(&audio.chance, 1, 1);
    audio.softer = WHOLE;
    echo_clear();
    for (int i = 0; i < 2; i++) audio.level[i] = atomic_load_explicit(&levels[i], memory_order_relaxed);
    audio.on = true;
}

bool audio_init(bool with_device) {
    start();
    audio.wanted = with_device;
    audio.device = with_device && speakers_open(false);   // without speakers the game goes on; plat_error says why
    return true;
}

bool audio_init_silent(void) {
    start();
    audio.wanted = true;
    return audio.device = speakers_open(true);
}

void audio_shutdown(void) {
    if (audio.wanted) speakers_close();          // waits for the audio thread
    audio.on = audio.device = audio.wanted = false;
}

static Sound *find(uint32_t name) {
    for (uint32_t i = 0; i < audio.sound_count; i++)
        if (audio.sounds[i].name == name) return &audio.sounds[i];
    return NULL;
}

static bool usable(const AudioSamples *s) { return s->data && s->frames > 0 && s->frames <= INT32_MAX && (s->channels == 1 || s->channels == 2); }
static Sound sound_of(uint32_t name, const AudioSamples *s) { return (Sound){name, s->frames, s->data, (uint8_t)s->channels, s->packed}; }

bool audio_add_samples(uint32_t name, const AudioSamples *samples) {
    assert(audio.on);
    if (!usable(samples)) return plat_fail("sound", "no samples");
    if (audio.sound_count == MAX_SOUNDS) return plat_fail("sound", "no room for more sounds");
    if (find(name)) return plat_fail("sound", "the name is taken");
    audio.sounds[audio.sound_count++] = sound_of(name, samples);
    return true;
}
bool audio_add_sound(uint32_t name, const int16_t *mono, uint32_t frames) { return audio_add_samples(name, &(AudioSamples){mono, frames, 1, false}); }

static void refuse(uint32_t name) {
    atomic_store_explicit(&audio.refused_name, name, memory_order_relaxed);
    atomic_fetch_add_explicit(&audio.refused, 1, memory_order_relaxed);
}
uint32_t    audio_refused_name(void) { return atomic_load_explicit(&audio.refused_name, memory_order_relaxed); }
uint32_t    audio_refused(void) { return atomic_load_explicit(&audio.refused, memory_order_relaxed); }

static void take_commands(void);

// Music and the echo go on where they were. Sounds that began before or meanwhile are over: nobody wants to hear them all at once later.
void audio_look(void) {
    if (!audio.on || !audio.wanted) return;
    const SpeakersNews news = speakers_news();
    if (news == SPEAKERS_NO_NEWS) return;
    take_commands();                             // nobody else does, in both cases
    audio.voice_count = 0;
    audio.device = news == SPEAKERS_THERE;
    speakers_answer();
    plat_log(audio.device ? "qge: there are speakers again" : "qge: the speakers are gone. The game goes on in silence until there are some again");
}

// The number of the command, counted from 1; 0 = the queue is full.
static uint32_t send(const Command *command) {
    uint32_t sent = atomic_load_explicit(&audio.sent, memory_order_relaxed);
    if (!audio.device && sent - atomic_load_explicit(&audio.taken, memory_order_relaxed) == AUDIO_QUEUE) take_commands();    // nobody else would
    if (sent - atomic_load_explicit(&audio.taken, memory_order_acquire) == AUDIO_QUEUE) return 0;
    audio.queue[sent % AUDIO_QUEUE] = *command;
    atomic_store_explicit(&audio.sent, sent + 1, memory_order_release);
    return sent + 1;
}

// Anything that is no number becomes the lowest.
static float   between(float v, float low, float high) { return !(v > low) ? low : v > high ? high : v; }
static int32_t volume_of(float v) { return (int32_t)(between(v, 0, 1) * FULL + 0.5f); }
static float   by_chance(void) { return (float)pcg32_below(&audio.chance, 65537) / 65536.0f; }   // 0 to 1

void audio_levels(float sounds, float music) {
    atomic_store_explicit(&levels[0], volume_of(sounds), memory_order_relaxed);
    atomic_store_explicit(&levels[1], volume_of(music), memory_order_relaxed);
}

void audio_play_with(const AudioPlay *play) {
    const Sound *sound = audio.on ? find(play->name) : NULL;
    if (!sound || (audio.wanted && !audio.device)) return;             // nobody hears it, and it would wait for the speakers
    float pitch = between(play->pitch, 0.25f, 4), volume = between(play->volume, 0, 1), side = between(play->side, -1, 1), vary = between(play->vary, 0, 1), send_to = between(play->echo, 0, 1);
    if (vary > 0) {
        float higher = by_chance() * 2 - 1;
        float softer = by_chance();
        pitch *= 1 + 0.25f * vary * higher;
        volume *= 1 - 0.5f * vary * softer, send_to *= 1 - 0.5f * vary * softer;
    }
    Command c = {.kind = START_VOICE, .sound = *sound, .step = (uint64_t)((double)pitch * (double)ONE)};
    c.left = volume_of(volume * (side > 0 ? 1 - side : 1));           // in the middle both ears hear all of it
    c.right = volume_of(volume * (side < 0 ? 1 + side : 1));
    c.send_left = volume_of(send_to * (side > 0 ? 1 - side : 1));     // and where it comes from is heard in the echo too
    c.send_right = volume_of(send_to * (side < 0 ? 1 + side : 1));
    if ((c.left || c.right) && !send(&c)) refuse(sound->name);       // one that nobody hears takes no voice
}

void audio_play(uint32_t name) { audio_play_with(&(AudioPlay){.name = name, .volume = 1, .pitch = 1}); }

bool audio_music(uint32_t name, float volume, uint32_t fade_ticks) {
    enum { LONGEST = 10 * 60 * 60 };             // ten minutes, so that the samples fit into 32 bits
    if (!audio.on) return true;
    const Sound *sound = name ? find(name) : NULL;                    // one that is not there is silence
    uint32_t ticks = fade_ticks < LONGEST ? fade_ticks : LONGEST;
    Command c = {.kind = START_MUSIC, .piece = {.volume = volume_of(volume), .fade = ticks * (AUDIO_HZ / 60)}};
    if (sound) c.piece.sound = *sound;
    return send(&c) != 0;
}

bool audio_echo(float amount, float seconds) {
    return !audio.on || send(&(Command){.kind = NEW_ECHO, .amount = between(amount, 0, 1), .seconds = between(seconds, 0.3f, 10)}) != 0;
}

// Other samples under the same name, while everything sounds.
uint32_t audio_change_samples(uint32_t name, const AudioSamples *samples) {
    Sound *sound = audio.on ? find(name) : NULL;
    if (!sound || !usable(samples)) return 0;
    Command c = {.kind = NEW_SAMPLES, .old = sound->samples, .sound = sound_of(name, samples)};
    uint32_t ticket = send(&c);
    if (!ticket) return 0;
    *sound = c.sound;
    if (!audio.device) take_commands();          // nobody else would
    return ticket;
}
uint32_t audio_change_sound(uint32_t name, const int16_t *mono, uint32_t frames) { return audio_change_samples(name, &(AudioSamples){mono, frames, 1, false}); }

bool audio_done(uint32_t ticket) { return !audio.on || (int32_t)(atomic_load_explicit(&audio.taken, memory_order_acquire) - ticket) >= 0; }

// ---- the audio thread: no lock, no allocation, no system call ----
static void fade_to(Loop *m, int32_t volume, uint32_t frames) {
    m->target = volume * FINE;                   // 1 << 30 at most
    int32_t way = m->target > m->level ? m->target - m->level : m->level - m->target;
    m->step = way / (int32_t)frames + 1;
}

static void end_music(Loop *m, uint32_t frames) {
    fade_to(m, 0, frames);
    m->ending = true;                            // volume 0 is something else: such a piece goes on, and nobody hears it
}

static void start_music(const Piece *piece) {
    Loop *same = NULL, *empty = NULL, *other = NULL;
    for (int i = 0; i < MUSIC_VOICES; i++) {
        Loop *m = &audio.music[i];
        if (!m->on) empty = m;
        else if (m->sound.samples == piece->sound.samples) same = m;
        else if (!other || m->target > other->target || (m->target == other->target && m->level > other->level)) other = m;
    }
    uint32_t fade = piece->fade > HURRY ? piece->fade : HURRY;
    audio.next = (Piece){0};
    for (int i = 0; i < MUSIC_VOICES; i++) {     // whatever else sounds ends
        Loop *m = &audio.music[i];
        if (!m->on || m == same) continue;
        const int32_t step = m->ending ? m->step : 0;
        if (step && same) continue;              // something is asked of the one that goes on: that is nothing to the one that ends
        end_music(m, fade);
        if (m->step < step) m->step = step;      // and no other wish makes it end later
    }
    if (!piece->sound.samples) return;
    if (same) {                                  // also one that was already ending: it turns round
        same->ending = false;
        fade_to(same, piece->volume, fade);
    } else if (empty) {
        *empty = (Loop){.on = true, .sound = piece->sound};
        if (other && other->sound.frames == piece->sound.frames) empty->at = other->at;
        fade_to(empty, piece->volume, fade);
        if (!other && piece->fade == 0) empty->level = empty->target;  // nothing clicks when it starts at its own beginning
    } else {                                     // a third one: the softer of the two makes room for it at once
        audio.next = *piece;
        end_music(other == &audio.music[0] ? &audio.music[1] : &audio.music[0], HURRY);
    }
}

// A voice keeps its place. Whether there is still a sample at that place is asked at every step below.
static void new_samples(const void *old, const Sound *sound) {
    for (uint32_t v = 0; v < audio.voice_count; v++)
        if (audio.voices[v].sound.samples == old) audio.voices[v].sound = *sound, audio.voices[v].open = (Unpacked){0};
    for (int i = 0; i < MUSIC_VOICES; i++)
        if (audio.music[i].sound.samples == old) audio.music[i].sound = *sound, audio.music[i].open = (Unpacked){0};
    if (audio.next.sound.samples == old) audio.next.sound = *sound;
}

static void take_commands(void) {
    uint32_t taken = atomic_load_explicit(&audio.taken, memory_order_relaxed);
    uint32_t sent = atomic_load_explicit(&audio.sent, memory_order_acquire);
    for (; taken != sent; taken++) {
        const Command *c = &audio.queue[taken % AUDIO_QUEUE];
        switch (c->kind) {
        case START_VOICE:
            if (audio.voice_count < MAX_VOICES) audio.voices[audio.voice_count++] = (Voice){.sound = c->sound, .step = c->step, .left = c->left, .right = c->right, .send_left = c->send_left, .send_right = c->send_right};
            else refuse(c->sound.name);
            break;
        case START_MUSIC: start_music(&c->piece); break;
        case NEW_SAMPLES: new_samples(c->old, &c->sound); break;
        case NEW_ECHO: echo_set(c->amount, c->seconds); break;
        }
    }
    atomic_store_explicit(&audio.taken, taken, memory_order_release);
}

// What both ears hear at one place of a sound. In a packed one two slices stay open, for a voice looks at two samples at a time.
static const int16_t *sample_at(const Sound *s, Unpacked *open, uint32_t at, int16_t mono[2]) {
    if (s->packed) {
        const uint32_t slice = at / QOA_SLICE, place = slice % 2;
        if (open->slice[place] != slice + 1) {
            qoa_slice(&open->reader, s->samples, s->channels, slice, open->open[place]);
            open->slice[place] = slice + 1;
        }
        return open->open[place][at % QOA_SLICE];
    }
    const int16_t *samples = s->samples;
    if (s->channels == 2) return samples + (size_t)at * 2;
    mono[0] = mono[1] = samples[at];
    return mono;
}

// false: it is over
static bool mix_voice(Voice *voice, int32_t *sum, int32_t *sent, uint32_t frames) {
    uint64_t end = voice->sound.frames * ONE;
    for (uint32_t i = 0; i < frames && voice->at < end; i++, voice->at += voice->step) {
        uint32_t at = (uint32_t)(voice->at / ONE), part = (uint32_t)(voice->at % ONE / (ONE / FULL));
        static const int16_t NOTHING[2] = {0, 0};
        int16_t room[2][2];
        const int16_t *now = sample_at(&voice->sound, &voice->open, at, room[0]);
        const int16_t *following = at + 1 < voice->sound.frames ? sample_at(&voice->sound, &voice->open, at + 1, room[1]) : NOTHING;
        const int32_t l = now[0] + (following[0] - now[0]) * (int32_t)part / FULL, r = now[1] + (following[1] - now[1]) * (int32_t)part / FULL;
        sum[2 * i] += l * voice->left / FULL;
        sum[2 * i + 1] += r * voice->right / FULL;
        sent[2 * i] += l * voice->send_left / FULL;
        sent[2 * i + 1] += r * voice->send_right / FULL;
    }
    return voice->at < end;
}

static bool mix_music(Loop *m, int32_t *sum, uint32_t frames) {
    for (uint32_t i = 0; i < frames; i++) {
        if (m->at >= m->sound.frames) m->at = 0;
        int16_t room[2];
        const int16_t *now = sample_at(&m->sound, &m->open, m->at++, room);
        const int32_t level = (m->level + FINE / 2) / FINE;
        sum[2 * i] += now[0] * level / FULL;
        sum[2 * i + 1] += now[1] * level / FULL;
        if (m->level < m->target) m->level = m->target - m->level > m->step ? m->level + m->step : m->target;
        else if (m->level > m->target) m->level = m->level - m->target > m->step ? m->level - m->step : m->target;
        else if (m->ending) return false;
    }
    return true;
}

// Many loud sounds add up to more than speakers can play. Cutting that off crackles, so everything together gets softer instead,
// at once and for both ears alike: a peak above LOUD is bent so that it stays below FULL. Afterwards it lets go by 13 decibels in
// a second, so slowly that nobody hears the music swell between two blows. What stays below LOUD is not touched.
static void limit(int32_t *left, int32_t *right) {
    const int32_t l = *left < 0 ? -*left : *left, r = *right < 0 ? -*right : *right, peak = l > r ? l : r;
    if (audio.softer < WHOLE) {
        const int32_t more = (audio.softer >> 15) + 1;
        audio.softer = WHOLE - audio.softer > more ? audio.softer + more : WHOLE;
    }
    if (peak > LOUD) {
        const int64_t over = peak - LOUD, stays = LOUD + (FULL - LOUD) * over / (over + FULL - LOUD);
        const int32_t softer = (int32_t)(stays * WHOLE / peak);
        if (softer < audio.softer) audio.softer = softer;
    }
    if (audio.softer == WHOLE) return;
    *left = (int32_t)((int64_t)*left * audio.softer / WHOLE);
    *right = (int32_t)((int64_t)*right * audio.softer / WHOLE);
}

// Adds one of the two kinds to all of it, as loud as the player wants it. A new level is reached in a tenth of a second at most.
static void add_level(int32_t *sum, const int32_t *part, uint32_t frames, int kind) {
    enum { STEP = FULL / (AUDIO_HZ / 10) + 1 };
    const int32_t to = atomic_load_explicit(&levels[kind], memory_order_relaxed);
    int32_t now = audio.level[kind];
    for (uint32_t i = 0; i < frames; i++) {
        now = now < to ? to - now > STEP ? now + STEP : to : now - to > STEP ? now - STEP : to;
        for (int ear = 0; ear < 2; ear++) sum[2 * i + ear] += now == FULL ? part[2 * i + ear] : (int32_t)((int64_t)part[2 * i + ear] * now / FULL);
    }
    audio.level[kind] = now;
}

void audio_mix(float *stereo, uint32_t frames) {
    take_commands();
    while (frames > 0) {
        int32_t sum[2 * MIX_BLOCK] = {0}, sounds[2 * MIX_BLOCK] = {0}, sent[2 * MIX_BLOCK] = {0}, music[2 * MIX_BLOCK] = {0};        // 18 voices of 16 bits need 21
        uint32_t block = frames < MIX_BLOCK ? frames : MIX_BLOCK;
        for (uint32_t v = 0; v < audio.voice_count;) {
            if (mix_voice(&audio.voices[v], sounds, sent, block)) v++;
            else audio.voices[v] = audio.voices[--audio.voice_count];
        }
        echo_mix(sounds, sent, block);
        for (int i = 0; i < MUSIC_VOICES; i++)
            if (audio.music[i].on && !mix_music(&audio.music[i], music, block)) audio.music[i] = (Loop){0};
        if (audio.next.sound.samples && !(audio.music[0].on && audio.music[1].on)) {
            Piece next = audio.next;
            start_music(&next);
        }
        add_level(sum, sounds, block, 0);
        add_level(sum, music, block, 1);
        for (uint32_t i = 0; i < 2 * block; i += 2) {
            limit(&sum[i], &sum[i + 1]);
            stereo[i] = (float)sum[i] / 32768.0f;                    // exact
            stereo[i + 1] = (float)sum[i + 1] / 32768.0f;
        }
        stereo += 2 * block;
        frames -= block;
    }
}
