// For font_fuzz.c and text_test.c only: any bytes given to text_init must be refused or be safe to use, however they are used.
#ifndef QGE_FONT_USE_H
#define QGE_FONT_USE_H
#include "text/text.h"
#include <stdlib.h>
#include <string.h>

// Everything the shader and the raster trust: texels inside the atlas, and an outline that can be evaluated anywhere.
static void use_instance(const DrawSources *s, const Inst *i) {
    if (i->kind == K_OUTLINE) {
        for (int k = 0; k < 9; k++) {
            float c = text_outline_coverage(s, i->uv, (float)(k % 3 - 1) * 0.7f, (float)(k / 3 - 1) * 1e6f, k & 1 ? 5000.0f : 0.5f);
            if (!(c >= 0 && c <= 1)) abort();
        }
        return;
    }
    uint32_t w = i->kind == K_MSDF ? s->msdf_w : i->tex ? s->letter_w : s->bitmap_w, h = i->kind == K_MSDF ? s->msdf_h : i->tex ? s->letter_h : s->bitmap_h;
    if (i->uv[0] >= i->uv[2] || i->uv[1] >= i->uv[3] || i->uv[2] > w || i->uv[3] > h) abort();
}

// letters: over the font, NULL = none.
static bool use_letters(const uint8_t *data, size_t size, const uint8_t *letters, size_t letter_bytes) {
    static _Alignas(16) uint8_t memory[TEXT_ARENA_BYTES + (1 << 18)];
    Arena arena = arena_make(memory, sizeof memory);
    DrawList list;
    if (!draw_list_init(&list, &arena, 512, 8, 8)) abort();
    if (!text_init(&arena, data, size)) return false;
    if (letters && !text_letters(letters, letter_bytes)) return false;
    DrawSources sources = {0};
    text_sources(&sources);
    if (letters) data = letters, size = letter_bytes;

    char wild[200];                                     // the last bytes of the file are also a text
    size_t n = size < sizeof wild - 1 ? size : sizeof wild - 1;
    memcpy(wild, data + size - n, n);
    wild[n] = 0;
    const char *texts[] = {"r-r. \xC3\xAC r\n\xD0\xB3\xD0\xB3.r Ada", wild, "r「日本、直」。日“r”……\u3000直ア"};
    static const float SCALES[] = {0.2f, 0.5f, 1, 40};
    static const char *const LANGUAGES[] = {"", "zh", "ja", "zh-TW"};
    for (int t = 0; t < (letters ? 6 : 2); t++) {
        text_language(LANGUAGES[t < 2 ? 0 : t - 2]);
        const TextRun *run = text_layout(texts[t < 2 ? t : 2], 20, t && t < 4 ? 0 : 60);
        for (int k = 0; k < 4; k++) {
            draw_list_clear(&list);
            text_draw(&list, run, 3, 4, ~0u, draw_xform(&list, 10, 10, k == 1 ? 5000 : 0, SCALES[k], 0, 0), 0, k == 2 ? TEXT_OUTLINE : TEXT_AUTO);
            for (uint32_t i = 0; i < list.inst_count; i++) use_instance(&sources, &list.insts[i]);
        }
    }
    text_language("");
    return true;
}
#define use_font(data, size) use_letters(data, size, NULL, 0)
#endif
