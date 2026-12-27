// Whatever model_valid accepts can become pixels: no number in it leads anywhere else. The last byte says how one looks at it, and
// all of it is the inside of a model file, as in assets/model_fuzz.c. Seed: the robot, in tests/corpus/art_figure_fuzz.
#include "art/art.h"
#include "assets/model_blob.h"
#include <stdlib.h>
#include <string.h>

int LLVMFuzzerTestOneInput(const uint8_t *data, size_t size);
int LLVMFuzzerTestOneInput(const uint8_t *data, size_t size) {
    enum { W = 40, H = 40 };
    const uint8_t how = size ? data[size - 1] : 0;         // of the last byte, so that the seed is a plain file
    uint8_t *model = malloc(size ? size : 1);
    if (!model) return 0;
    if (size) memcpy(model, data, size);
    const ModelBlob *m = (const ModelBlob *)(const void *)model;
    if (!model_valid(model, size) || m->vertex_count > 20000 || m->index_count > 60000) { free(model); return 0; }
    ArtPalette palette;
    char why[ART_WHY];
    art_palette_clear(&palette);
    if (!art_palette_add(&palette, "red", 3, "#200000 #800000 #ff8080", 23, why)) abort();
    const size_t need = art_figure_bytes(m, W, H);
    void *memory = malloc(need);
    uint8_t *px = calloc(W, H), *bands = malloc(m->index_count / 3 + 1);
    uint32_t *rgba = calloc(W * H, 4);
    if (!memory || !px || !bands || !rgba) abort();
    memset(bands, 255, m->index_count / 3 + 1);
    ArtCanvas c;
    art_canvas_start(&c, &palette, W, H, px, 20, 36, (const float[3]){-0.5f, -0.7f, 0.5f});
    ArtFigure f = {.model = m, .clip = m->clip_count ? (int32_t)(how % m->clip_count) : -1, .seconds = (float)how / 64, .turn = (float)how * 5, .pitch = 20, .scale = 12, .lines = true, .keep = 2, .bands = bands};
    memset(f.ramp, -1, sizeof f.ramp);
    if (!art_figure(&c, &f, memory, need) || !art_figure_view(&f, rgba, W, W, H, 20, 36, false, memory, need)) abort();
    for (size_t i = 0; i < W * H; i++) if (px[i] >= palette.count) abort();
    free(memory), free(px), free(bands), free(rgba), free(model);
    return 0;
}
