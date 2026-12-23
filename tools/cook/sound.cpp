// .wav with 16-bit samples to a SoundBlob: one channel at 48 kHz.
// All in whole numbers, so every system gives the same samples: straight lines between samples to go up
// in rate, the exact average over each new sample's time to go down.
#define _Static_assert static_assert
extern "C" {
#include "assets/assets.h"
}
#include "cook.h"
#include <algorithm>
#include <cstring>

static const int64_t HZ = 48000;
static uint32_t u16(const uint8_t *p) { return static_cast<uint32_t>(p[0] | p[1] << 8); }
static uint32_t u32(const uint8_t *p) { return u16(p) | u16(p + 2) << 16; }
static int64_t divide(int64_t a, int64_t b) { return (a >= 0 ? a + b / 2 : a - b / 2) / b; }   // to the nearest, halves away from 0

bool cook_sound(const Bytes &source, Cooked &out, std::string &error) {
    auto refuse = [&](const char *why) { error = why; return false; };
    const uint8_t *file = source.data();
    if (source.size() < 12 || std::memcmp(file, "RIFF", 4) != 0 || std::memcmp(file + 8, "WAVE", 4) != 0) return refuse("is not a WAV file");
    const uint8_t *format = nullptr, *data = nullptr;
    size_t data_bytes = 0;
    for (size_t at = 12; at + 8 <= source.size() && !data;) {
        const size_t bytes = u32(file + at + 4), left = source.size() - at - 8;
        if (bytes > left) return refuse("is cut off");
        if (std::memcmp(file + at, "fmt ", 4) == 0) {
            if (bytes < 16) return refuse("has a damaged format");
            format = file + at + 8;
            const uint32_t kind = u16(format) == 0xFFFE && bytes >= 26 ? u16(format + 24) : u16(format);
            if (kind != 1 || u16(format + 14) != 16) return refuse("must hold 16-bit PCM samples");
        } else if (std::memcmp(file + at, "data", 4) == 0) {
            data = file + at + 8;
            data_bytes = bytes;
        }
        at += 8 + bytes + (bytes & 1);
    }
    if (!format || !data) return refuse("has no samples");
    const int64_t channels = u16(format + 2), rate = u32(format + 4);
    if (channels < 1 || channels > 8) return refuse("must have 1 to 8 channels");
    if (rate < 1000 || rate > 384000) return refuse("must have a sample rate from 1,000 to 384,000");
    const int64_t frames = static_cast<int64_t>(data_bytes) / (2 * channels);
    if (frames == 0) return refuse("has no samples");
    if (frames / rate > 600) return refuse("is longer than ten minutes");

    std::vector<int64_t> sum(static_cast<size_t>(frames));   // over the channels; divided once, at the end
    for (int64_t i = 0; i < frames; i++)
        for (int64_t c = 0; c < channels; c++) sum[static_cast<size_t>(i)] += static_cast<int16_t>(u16(data + 2 * (i * channels + c)));
    auto at = [&](int64_t i) { return sum[static_cast<size_t>(std::min(i, frames - 1))]; };

    const int64_t count = std::max<int64_t>(1, (frames * HZ + rate / 2) / rate);
    out.gpu.resize(static_cast<size_t>(count) * 2);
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
        const uint16_t sample = static_cast<uint16_t>(divide(total, weight * channels));
        out.gpu[static_cast<size_t>(i) * 2] = static_cast<uint8_t>(sample);
        out.gpu[static_cast<size_t>(i) * 2 + 1] = static_cast<uint8_t>(sample >> 8);
    }
    const SoundBlob sound = {static_cast<uint32_t>(count), static_cast<uint32_t>(HZ)};
    out.cpu.resize(sizeof sound);
    std::memcpy(out.cpu.data(), &sound, sizeof sound);
    return true;
}
