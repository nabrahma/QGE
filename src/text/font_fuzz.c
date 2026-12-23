// Any bytes given to text_init must be refused or be safe to use, however they are used afterwards.
// text_test.c includes this file, so that the same steps also run where there is no libFuzzer.
#include "text/text.h"
#include <stdlib.h>
#include <string.h>

int LLVMFuzzerTestOneInput(const uint8_t *data, size_t size);

// Everything the shader and the raster trust: texels inside the atlas, and an outline that can be evaluated anywhere.
static void use_instance(const DrawSources *s, const Inst *i) {
    if (i->kind == K_OUTLINE) {
        for (int k = 0; k < 9; k++) {
            float c = text_outline_coverage(s, i->uv, (float)(k % 3 - 1) * 0.7f, (float)(k / 3 - 1) * 1e6f, k & 1 ? 5000.0f : 0.5f);
            if (!(c >= 0 && c <= 1)) abort();
        }
        return;
    }
    uint32_t w = i->kind == K_MSDF ? s->msdf_w : s->bitmap_w, h = i->kind == K_MSDF ? s->msdf_h : s->bitmap_h;
    if (i->uv[0] >= i->uv[2] || i->uv[1] >= i->uv[3] || i->uv[2] > w || i->uv[3] > h) abort();
}

static bool use_font(const uint8_t *data, size_t size) {
    static _Alignas(16) uint8_t memory[TEXT_ARENA_BYTES + (1 << 18)];
    Arena arena = arena_make(memory, sizeof memory);
    DrawList list;
    if (!draw_list_init(&list, &arena, 512, 8, 8)) abort();
    if (!text_init(&arena, data, size)) return false;
    DrawSources sources = {0};
    text_sources(&sources);

    char wild[200];                                     // the last bytes of the file are also a text
    size_t n = size < sizeof wild - 1 ? size : sizeof wild - 1;
    memcpy(wild, data + size - n, n);
    wild[n] = 0;
    const char *texts[] = {"r-r. \xC3\xAC r\n\xD0\xB3\xD0\xB3.r Ada", wild};
    static const float SCALES[] = {0.2f, 0.5f, 1, 40};
    for (int t = 0; t < 2; t++) {
        const TextRun *run = text_layout(texts[t], 20, t ? 0 : 60);
        for (int k = 0; k < 4; k++) {
            draw_list_clear(&list);
            text_draw(&list, run, 3, 4, ~0u, draw_xform(&list, 10, 10, k == 1 ? 5000 : 0, SCALES[k], 0, 0), 0, k == 2 ? TEXT_OUTLINE : TEXT_AUTO);
            for (uint32_t i = 0; i < list.inst_count; i++) use_instance(&sources, &list.insts[i]);
        }
    }
    return true;
}

int LLVMFuzzerTestOneInput(const uint8_t *data, size_t size) {
    use_font(data, size);
    return 0;
}
