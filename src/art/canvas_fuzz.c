// A script may ask for any shape at any place, however mad its numbers are. The input is a list of such wishes: a byte that says which, and
// six numbers. Nothing outside of the canvas is written, and every pixel is a colour of the palette or nothing.
#include "art/art.h"
#include <stdlib.h>
#include <string.h>

int LLVMFuzzerTestOneInput(const uint8_t *data, size_t size);
static float number(const uint8_t *at) {                   // mostly near the canvas, sometimes far away
    const int16_t n = (int16_t)(at[0] | at[1] << 8);
    return n > 30000 || n < -30000 ? (float)n * 30 : (float)n / 256;
}
int LLVMFuzzerTestOneInput(const uint8_t *data, size_t size) {
    enum { W = 37, H = 29, WISH = 13 };
    ArtPalette p;
    char why[ART_WHY];
    art_palette_clear(&p);
    if (!art_palette_add(&p, "skin", 4, "#200000 #800000 #ff8080", 23, why) || !art_palette_add(&p, "ink", 3, "#000000", 7, why)) abort();
    uint8_t *px = calloc(W, H);
    if (!px) return 0;
    ArtCanvas c;
    art_canvas_start(&c, &p, W, H, px, 18, 14, (const float[3]){-0.5f, -0.7f, 0.5f});
    for (uint32_t wishes = 0; size >= WISH && wishes < 200; data += WISH, size -= WISH, wishes++) {
        ArtShape s = {.kind = (ArtKind)(data[0] % 5)};
        for (int i = 0; i < 6; i++) s.a[i] = number(data + 1 + i * 2);
        s.points = s.a, s.count = 3;
        const ArtInk ink = {(uint8_t)(data[0] / 16 % p.count), data[0] & 8 ? (int8_t)(data[0] >> 4 & 1) : -1};
        c.dither = data[0] >> 7;
        switch (data[0] % 11) {
        case 5: art_line(&c, s.a[0], s.a[1], s.a[2], s.a[3], ink.color); break;
        case 6: art_dot(&c, s.a[0], s.a[1], ink.color); break;
        case 7: art_tone(&c, s.a[0], s.a[1], s.a[2], s.a[3]); break;
        case 8: art_outline(&c, ink.color); break;
        case 9: art_clean(&c, NULL); break;
        case 10: art_canvas_move(&c, s.a[0], s.a[1], s.a[2], s.a[3] / 16, s.a[4] / 16); break;
        default: art_shape(&c, &s, ink);
        }
    }
    for (size_t i = 0; i < W * H; i++) if (px[i] >= p.count) abort();
    free(px);
    return 0;
}
