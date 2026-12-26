// Cooks one font by itself, for the tests of src/text. The cook tool does the same for a whole folder.
//
//   cook_font <font.ttf> <out>                  the characters of the game
//   cook_font <font.ttf> <out> 41 56 433        only these, in hexadecimal: tests/corpus/text_font_fuzz/README.md
//   cook_font letters <cjk.ttc> <out> 65E5      letters for a Japanese game with both Chinese translations
#include "../font.h"

#define _Static_assert static_assert   // the engine's headers are C
extern "C" {
#include "assets/assets.h"
}

#include <algorithm>
#include <cstdio>
#include <cstdlib>
#include <cstring>

static Bytes read_whole(const char *path) {
    Bytes bytes;
    if (FILE *f = std::fopen(path, "rb")) {
        uint8_t block[65536];
        for (size_t n; (n = std::fread(block, 1, sizeof block, f)) > 0;) bytes.insert(bytes.end(), block, block + n);
        std::fclose(f);
    }
    return bytes;
}

static Bytes make_blob(const Cooked &font) {
    BlobHeader h = {};
    h.magic = BLOB_MAGIC;
    h.type = BLOB_FONT;
    h.version = BLOB_VERSION;
    h.cpu_size = uint32_t(font.cpu.size());
    h.gpu_offset = uint32_t((sizeof h + font.cpu.size() + BLOB_ALIGN - 1) / BLOB_ALIGN * BLOB_ALIGN);
    h.gpu_size = uint32_t(font.gpu.size());
    h.total_size = h.gpu_offset + h.gpu_size;
    Bytes blob(h.total_size);
    std::copy(font.cpu.begin(), font.cpu.end(), blob.begin() + sizeof h);
    std::copy(font.gpu.begin(), font.gpu.end(), blob.begin() + h.gpu_offset);
    h.content_hash = hash_bytes(HASH_START, blob.data() + sizeof h, blob.size() - sizeof h);
    std::memcpy(blob.data(), &h, sizeof h);
    return blob;
}

int main(int argc, char **argv) {
    const bool letters = argc > 4 && std::strcmp(argv[1], "letters") == 0;
    if (letters) argc--, argv++;
    if (argc < 3) {
        std::fprintf(stderr, "usage: cook_font <font.ttf> <out> [characters in hexadecimal]\n");
        return 2;
    }
    std::vector<uint32_t> characters;
    for (int i = 3; i < argc; i++) characters.push_back(uint32_t(std::strtoul(argv[i], nullptr, 16)));
    Source ttf;
    ttf.bytes = read_whole(argv[1]);
    Cooked font;
    std::string error = "cannot read it";
    Bytes set(LETTER_SET);
    for (uint32_t c : characters) if (c < LETTER_SET * 8) set[c / 8] |= uint8_t(1u << c % 8);
    std::vector<uint32_t> unknown;
    if (ttf.bytes.empty() || !(letters ? cook_letters(ttf.bytes.data(), ttf.bytes.size(), set.data(), LETTERS_JAPANESE, 14, font, unknown, error) : characters.empty() ? cook_font(ttf, font, error) : cook_font_characters(ttf.bytes, characters, font, error))) {
        std::fprintf(stderr, "%s: %s\n", argv[1], error.c_str());
        return 1;
    }
    Bytes blob = make_blob(font);
    FILE *out = std::fopen(argv[2], "wb");
    bool written = out && std::fwrite(blob.data(), 1, blob.size(), out) == blob.size();
    if (out && std::fclose(out) != 0) written = false;
    if (!written) std::fprintf(stderr, "%s: cannot write\n", argv[2]);
    return written ? 0 : 1;
}
