// .png to an ImageBlob: RGBA8, not premultiplied, the top row first.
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
#define STBI_NO_STDIO
#define STBI_NO_LINEAR
#include "stb/stb_image.h"

bool cook_image(const Bytes &source, Cooked &out, std::string &error) {
    int width = 0, height = 0, channels = 0;
    if (source.size() > INT_MAX) { error = "is too large"; return false; }
    stbi_uc *pixels = stbi_load_from_memory(source.data(), static_cast<int>(source.size()), &width, &height, &channels, 4);
    if (!pixels) { error = std::string("is not a PNG image: ") + stbi_failure_reason(); return false; }
    const ImageBlob image = {static_cast<uint32_t>(width), static_cast<uint32_t>(height)};
    out.cpu.resize(sizeof image);
    std::memcpy(out.cpu.data(), &image, sizeof image);
    out.gpu.assign(pixels, pixels + static_cast<size_t>(width) * static_cast<size_t>(height) * 4);
    stbi_image_free(pixels);
    return true;
}
