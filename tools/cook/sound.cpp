// .wav with 16-bit samples, or .ogg with Vorbis, to a SoundBlob: at 48 kHz, in two channels if the file has two that
// differ, otherwise in one. What lasts longer than ten seconds, such as music, is packed: src/base/qoa.c.
// All in whole numbers, so every system gives the same samples: straight lines between samples to go up
// in rate, the exact average over each new sample's time to go down.
#define _Static_assert static_assert
extern "C" {
#include "assets/assets.h"
#include "base/base.h"
}
#include "cook.h"
#include <algorithm>
#include <climits>
#include <cmath>
#include <cstring>
#include <math.h>      // before the names below are changed, and stb_vorbis wants it too
#include <stdlib.h>

// ---- stb_vorbis ----
// It works with floats, and only these three functions could make them differ between systems. Every other step is exact.
static double same_sin(double x) {   // for the angles stb_vorbis asks for, up to a few turns
    const double turns = std::floor(x * 0.63661977236758134308 + 0.5);   // quarter turns
    const double r = x - turns * 1.57079632679489655800, r2 = r * r;
    const long quarter = static_cast<long>(turns) & 3;
    double sum = 0;
    if (quarter & 1)
        for (int n = 18; n >= 0; n -= 2) sum = 1 - r2 / ((n + 1) * (n + 2)) * sum;
    else
        for (int n = 19; n >= 1; n -= 2) sum = 1 - r2 / ((n + 1) * (n + 2)) * sum;
    const double value = quarter & 1 ? sum : sum * r;
    return quarter & 2 ? -value : value;
}
static double same_cos(double x) { return same_sin(x + 1.57079632679489655800); }
static double whole_power(double base, int times) {
    double value = 1;
    while (times-- > 0) value *= base;
    return value;
}
#pragma GCC diagnostic push
#pragma GCC diagnostic ignored "-Wall"
#pragma GCC diagnostic ignored "-Wextra"
#pragma GCC diagnostic ignored "-Wshadow"
#define STB_VORBIS_NO_STDIO
#define STB_VORBIS_NO_PUSHDATA_API
#define STB_VORBIS_NO_INTEGER_CONVERSION
#define STB_VORBIS_NO_COMMENTS
#define sin same_sin
#define cos same_cos
#define pow whole_power
#undef M_PI
#define M_PI 3.14159265358979323846   // Windows has none, and stb_vorbis would take a shorter one there
#include "stb/stb_vorbis.c"
#undef sin
#undef cos
#undef pow
#undef L
#undef C
#undef R
#pragma GCC diagnostic pop

static const int64_t HZ = 48000, MOST_SECONDS = 600, PACKED_FROM = 10 * HZ;
// Two channels stay apart. One is itself, and more than two are added up in the first one and divided once, at the end.
struct Samples {
    int64_t channels = 0, rate = 0;
    std::vector<int64_t> parts[2];
    size_t ears() const { return channels == 2 ? 2 : 1; }
};

static uint32_t u16(const uint8_t *p) { return static_cast<uint32_t>(p[0] | p[1] << 8); }
static uint32_t u32(const uint8_t *p) { return u16(p) | u16(p + 2) << 16; }
static int64_t divide(int64_t a, int64_t b) { return (a >= 0 ? a + b / 2 : a - b / 2) / b; }   // to the nearest, halves away from 0

static const char *read_wav(const Bytes &source, Samples &out) {
    const uint8_t *file = source.data();
    if (source.size() < 12 || std::memcmp(file, "RIFF", 4) != 0 || std::memcmp(file + 8, "WAVE", 4) != 0) return "is not a WAV file";
    const uint8_t *format = nullptr, *data = nullptr;
    size_t data_bytes = 0;
    for (size_t at = 12; at + 8 <= source.size() && !data;) {
        const size_t bytes = u32(file + at + 4), left = source.size() - at - 8;
        if (bytes > left) return "is cut off";
        if (std::memcmp(file + at, "fmt ", 4) == 0) {
            if (bytes < 16) return "has a damaged format";
            format = file + at + 8;
            const uint32_t kind = u16(format) == 0xFFFE && bytes >= 26 ? u16(format + 24) : u16(format);
            if (kind != 1 || u16(format + 14) != 16) return "must hold 16-bit PCM samples";
        } else if (std::memcmp(file + at, "data", 4) == 0) {
            data = file + at + 8;
            data_bytes = bytes;
        }
        at += 8 + bytes + (bytes & 1);
    }
    if (!format || !data) return "has no samples";
    out.channels = u16(format + 2);
    out.rate = u32(format + 4);
    if (out.channels < 1 || out.channels > 8) return "must have 1 to 8 channels";
    const int64_t frames = static_cast<int64_t>(data_bytes) / (2 * out.channels);
    for (size_t ear = 0; ear < out.ears(); ear++) out.parts[ear].resize(static_cast<size_t>(frames));
    for (int64_t i = 0; i < frames; i++)
        for (int64_t c = 0; c < out.channels; c++) out.parts[out.channels == 2 ? c : 0][static_cast<size_t>(i)] += static_cast<int16_t>(u16(data + 2 * (i * out.channels + c)));
    return nullptr;
}

// Every page of an Ogg file has a checksum, but stb_vorbis does not look at it here. nullptr = the file is whole.
static const char *ogg_damage(const Bytes &file, bool &has_end) {
    uint32_t table[256];
    for (uint32_t i = 0; i < 256; i++) {
        table[i] = i << 24;
        for (int k = 0; k < 8; k++) table[i] = table[i] << 1 ^ (table[i] >> 31 ? 0x04C11DB7 : 0);
    }
    has_end = false;
    for (size_t at = 0, page; at < file.size(); at += page) {
        const uint8_t *p = file.data() + at;
        const size_t left = file.size() - at;
        if (std::memcmp(p, "OggS", std::min<size_t>(left, 4)) != 0) return at ? "is damaged" : "is not an Ogg file";
        if (left < 27 || left < 27u + p[26]) return "is cut off";
        page = 27u + p[26];
        for (size_t i = 0; i < p[26]; i++) page += p[27 + i];
        if (left < page) return "is cut off";
        uint32_t crc = 0;
        for (size_t i = 0; i < page; i++) crc = crc << 8 ^ table[crc >> 24 ^ (i >= 22 && i < 26 ? 0 : p[i])];
        if (crc != u32(p + 22)) return "is damaged";
        if (u32(p + 14) != u32(file.data() + 14)) return "holds more than one stream, only plain Vorbis sounds are used";
        const uint8_t *packet = p + 27 + p[26];
        if (at == 0 && page >= 27u + p[26] + 8 && std::memcmp(packet, "OpusHead", 8) == 0) return "is an Opus sound, save it as Ogg Vorbis";
        if (at == 0 && (page < 27u + p[26] + 7 || std::memcmp(packet, "\x01vorbis", 7) != 0)) return "is not an Ogg Vorbis sound";
        has_end = (p[5] & 4) != 0;
    }
    return file.empty() ? "is not an Ogg file" : nullptr;
}

static const char *read_ogg(const Bytes &source, Samples &out, std::vector<std::string> &warnings) {
    bool has_end = false;
    if (source.size() > INT_MAX) return "is too large";
    if (const char *why = ogg_damage(source, has_end)) return why;
    int problem = 0;
    stb_vorbis *vorbis = stb_vorbis_open_memory(source.data(), static_cast<int>(source.size()), &problem, nullptr);
    if (!vorbis) return "is damaged, or a kind of Vorbis from before 2004";
    const stb_vorbis_info info = stb_vorbis_get_info(vorbis);
    out.channels = info.channels;
    out.rate = info.sample_rate;
    float **parts;
    for (int n; (n = stb_vorbis_get_frame_float(vorbis, nullptr, &parts)) > 0;) {
        for (int i = 0; i < n; i++) {
            int64_t sum[2] = {0, 0};
            for (int c = 0; c < info.channels; c++) {
                const float v = std::floor(parts[c][i] * 32768.0f + 0.5f);
                sum[info.channels == 2 ? c : 0] += v >= 32767 ? 32767 : v > -32768 ? static_cast<int64_t>(v) : -32768;   // also when it is not a number
            }
            for (size_t ear = 0; ear < out.ears(); ear++) out.parts[ear].push_back(sum[ear]);
        }
        if (static_cast<int64_t>(out.parts[0].size()) / std::max<int64_t>(out.rate, 1) > MOST_SECONDS) break;
    }
    problem = stb_vorbis_get_error(vorbis);
    stb_vorbis_close(vorbis);
    if (problem) return "is damaged";
    if (!has_end) warnings.push_back("has no end mark, so it may be cut off");
    return nullptr;
}

bool cook_sound(const Source &source, Cooked &out, std::string &error) {
    auto refuse = [&](const char *why) { error = why; return false; };
    Samples in;
    if (const char *why = source.ending == ".ogg" ? read_ogg(source.bytes, in, out.warnings) : read_wav(source.bytes, in)) return refuse(why);
    const int64_t frames = static_cast<int64_t>(in.parts[0].size()), rate = in.rate, share = in.channels == 2 ? 1 : in.channels;
    if (rate < 1000 || rate > 384000) return refuse("must have a sample rate from 1,000 to 384,000");
    if (frames == 0) return refuse("has no samples");
    if (frames / rate > MOST_SECONDS) return refuse("is longer than ten minutes");

    const size_t ears = in.ears() == 2 && in.parts[0] != in.parts[1] ? 2 : 1;       // the same twice is once
    const int64_t count = std::max<int64_t>(1, (frames * HZ + rate / 2) / rate);
    std::vector<int16_t> samples(static_cast<size_t>(count) * ears);
    for (size_t ear = 0; ear < ears; ear++) {
        auto at = [&](int64_t i) { return in.parts[ear][static_cast<size_t>(std::min(i, frames - 1))]; };
        for (int64_t i = 0; i < count; i++) {   // one source sample lasts HZ units of time, one new sample lasts `rate`
            const int64_t start = i * rate, end = start + rate;
            int64_t total = 0, weight = 0;
            if (rate <= HZ) {
                const int64_t between = start % HZ;
                total = at(start / HZ) * (HZ - between) + at(start / HZ + 1) * between;
                weight = HZ;
            } else {
                for (int64_t t = start; t < end;) {
                    const int64_t next = std::min(end, (t / HZ + 1) * HZ);
                    total += at(t / HZ) * (next - t);
                    t = next;
                }
                weight = rate;
            }
            samples[static_cast<size_t>(i) * ears + ear] = static_cast<int16_t>(divide(total, weight * share));
        }
    }
    const SoundBlob sound = {static_cast<uint32_t>(count), static_cast<uint32_t>(HZ), static_cast<uint32_t>(ears), count > PACKED_FROM ? 1u : 0u};
    if (sound.packed) {
        out.gpu.resize(qoa_bytes(sound.frames, sound.channels));
        qoa_encode(samples.data(), sound.frames, sound.channels, out.gpu.data());
    } else {
        for (const int16_t sample : samples) {
            out.gpu.push_back(static_cast<uint8_t>(static_cast<uint16_t>(sample)));
            out.gpu.push_back(static_cast<uint8_t>(static_cast<uint16_t>(sample) >> 8));
        }
    }
    out.cpu.resize(sizeof sound);
    std::memcpy(out.cpu.data(), &sound, sizeof sound);
    return true;
}
