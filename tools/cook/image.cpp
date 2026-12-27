// .png and .jpg to an ImageBlob: RGBA8, not premultiplied, the top row first, and once more packed for the 3D room when that is worth it.
#define _Static_assert static_assert
extern "C" {
#include "assets/assets.h"
}
#include "cook.h"
#include <climits>
#include <cstring>
#define STB_IMAGE_IMPLEMENTATION
#define STB_IMAGE_STATIC
#define STBI_ONLY_PNG
#define STBI_ONLY_JPEG
#define STBI_NO_STDIO
#define STBI_NO_LINEAR
#define STBI_NO_SIMD   // the same pixels on every system
#include "stb/stb_image.h"

static uint32_t u32(const uint8_t *p) { return static_cast<uint32_t>(p[0]) << 24 | static_cast<uint32_t>(p[1] << 16 | p[2] << 8 | p[3]); }

static uint32_t crc32(const uint8_t *data, size_t bytes) {   // of PNG and zip
    uint32_t crc = 0xFFFFFFFF;
    for (size_t i = 0; i < bytes; i++) {
        crc ^= data[i];
        for (int k = 0; k < 8; k++) crc = crc >> 1 ^ (0xEDB88320 & (0 - (crc & 1)));
    }
    return ~crc;
}

// stb_image shows what it can of a damaged file. An artist wants to hear about it instead.
static const char *damage(const uint8_t *file, size_t bytes) {
    if (bytes >= 8 && std::memcmp(file, "\x89PNG\r\n\x1a\n", 8) == 0) {
        for (size_t at = 8; at + 12 <= bytes;) {
            const size_t length = u32(file + at);
            if (length > bytes - at - 12) return "is cut off";
            if (crc32(file + at + 4, length + 4) != u32(file + at + 8 + length)) return "is damaged";
            if (std::memcmp(file + at + 4, "IEND", 4) == 0) return nullptr;
            at += 12 + length;
        }
        return "is cut off";
    }
    if (bytes >= 3 && std::memcmp(file, "\xFF\xD8\xFF", 3) == 0) {
        for (size_t at = bytes - 1; at > 2; at--)
            if (file[at] == 0xD9 && file[at - 1] == 0xFF) return nullptr;
        return "is cut off";
    }
    return "is not a PNG or JPEG picture";
}

bool read_picture(const uint8_t *file, size_t bytes, uint32_t &width, uint32_t &height, Bytes &rgba, std::string &error) {
    int w = 0, h = 0, channels = 0;
    if (bytes > INT_MAX) { error = "is too large"; return false; }
    if (const char *why = damage(file, bytes)) { error = why; return false; }
    if (!stbi_info_from_memory(file, static_cast<int>(bytes), &w, &h, &channels)) { error = std::string("cannot be read: ") + stbi_failure_reason(); return false; }
    if (w > 16384 || h > 16384) { error = "is larger than 16384 pixels"; return false; }
    stbi_uc *pixels = stbi_load_from_memory(file, static_cast<int>(bytes), &w, &h, &channels, 4);
    if (!pixels) { error = std::string("cannot be read: ") + stbi_failure_reason(); return false; }
    rgba.assign(pixels, pixels + static_cast<size_t>(w) * static_cast<size_t>(h) * 4);
    stbi_image_free(pixels);
    width = static_cast<uint32_t>(w);
    height = static_cast<uint32_t>(h);
    return true;
}

// A camera that was held upright writes the picture as it lay in the camera, and a mark beside it that says how to turn it. Whatever shows
// photos obeys that; here only the pixels count, so somebody has to hear why his photo lies on its side. Any bytes are safe input.
static bool to_be_turned(const Bytes &file) {
    for (size_t at = 2; at + 4 <= file.size() && file[at] == 0xFF && file[at + 1] != 0xDA;) {
        const size_t bytes = static_cast<size_t>(file[at + 2] << 8 | file[at + 3]), end = at + 2 + bytes, tiff = at + 10;
        if (bytes < 2 || end > file.size()) return false;
        if (file[at + 1] == 0xE1 && bytes >= 16 && std::memcmp(&file[at + 4], "Exif\0\0", 6) == 0) {
            const bool little = file[tiff] == 'I';
            const auto u16 = [&](size_t p) { return static_cast<size_t>(p + 2 > end ? 0 : little ? file[p] | file[p + 1] << 8 : file[p] << 8 | file[p + 1]); };
            const size_t first = tiff + (little ? u16(tiff + 4) | u16(tiff + 6) << 16 : u16(tiff + 4) << 16 | u16(tiff + 6));
            for (size_t i = 0, count = u16(first); i < count; i++)
                if (u16(first + 2 + i * 12) == 0x112) return u16(first + 2 + i * 12 + 8) >= 2 && u16(first + 2 + i * 12 + 8) <= 8;
            return false;
        }
        at = end;
    }
    return false;
}

// Small ones save nothing. And a picture that would lose what an eye sees, as pixel art and thin strokes with many alphas do, stays
// exact: 42 decibels are where that begins. Painted pictures lose less, 50 decibels.
bool worth_packing(uint32_t w, uint32_t h, double noise) { return w * h >= 128 * 128 && noise <= 4; }

bool cook_image(const Source &source, Cooked &out, std::string &error) {
    ImageBlob image = {0, 0, source.columns, source.rows, 0};
    if (!read_picture(source.bytes.data(), source.bytes.size(), image.width, image.height, out.gpu, error)) return false;
    if (source.bytes[0] == 0xFF && to_be_turned(source.bytes)) out.warnings.push_back("lies on its side: the camera only noted how to turn it. Open it, turn it and save it");
    if (image.width % image.columns || image.height % image.rows) {
        error = "is " + std::to_string(image.width) + " by " + std::to_string(image.height) + " pixels, which cannot be cut into "
              + std::to_string(image.columns) + " by " + std::to_string(image.rows) + " pictures of the same size";
        return false;
    }
    double noise = 0;
    if (worth_packing(image.width, image.height, 0)) {
        const Bytes packed = pack_picture(out.gpu, image.width, image.height, true, &noise);
        image.packed = worth_packing(image.width, image.height, noise);
        if (image.packed) out.gpu.insert(out.gpu.end(), packed.begin(), packed.end());
    }
    out.cpu.resize(sizeof image);
    std::memcpy(out.cpu.data(), &image, sizeof image);
    return true;
}
