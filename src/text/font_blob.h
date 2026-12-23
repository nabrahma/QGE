// The cooked font. tools/cook/font.cpp writes it, text.c checks every number in it before use.
// Nothing here is a TrueType table: text.c builds the few tables the shaper reads from these checked arrays,
// so no byte of a font file ever reaches the shaper, which gives no security guarantee.
#ifndef QGE_FONT_BLOB_H
#define QGE_FONT_BLOB_H
#include <stdint.h>

enum {
    FONT_VERSION = 1,
    FONT_MAX_GLYPHS = 4096, FONT_MAX_CHARS = 8192, FONT_MAX_CLASSES = 256, FONT_MAX_KERNS = 28000,   // kerning must fit in one 64 KB OpenType subtable
    FONT_BITMAP_MIN = 4, FONT_BITMAP_SIZES = 12,                              // 4 to 15 pixels per em
    FONT_BITMAP_PHASES = 4,                                                   // baked at 0, 1/4, 1/2 and 3/4 pixel to the right
    FONT_MSDF_EM = 64, FONT_MSDF_RANGE = 8, FONT_MSDF_PADDING = 5,            // texels
    FONT_OUTLINE_BANDS = 16, FONT_CURVE_FLOATS = 6
};

// Texels, relative to the pen: the left edge, and the top edge above the baseline. Width 0 = nothing to draw.
typedef struct { uint16_t x, y; uint8_t w, h; int8_t left, top; } FontBitmap;    // phase p is at x + p * w
typedef struct {
    uint16_t x, y, w, h;              // in the MSDF atlas, padding included
    int16_t  left, top;               // of that rectangle, in texels from the pen
    int16_t  outline_left, outline_top;    // font units: where the outline's own coordinates start
    uint16_t outline_w, outline_h;    // font units
    uint32_t outline;                 // first word of its record in `bands`; text.h describes it
    uint16_t advance, pad;            // font units
} FontGlyph;
typedef struct { uint32_t codepoint, glyph; } FontChar;

// An offset is relative to its own address, like Rel in assets.h.
typedef struct {
    uint32_t version, glyph_count, char_count, left_classes, right_classes;
    uint32_t units_per_em, ascent, line_height;       // font units
    int32_t  glyphs, chars;           // FontGlyph[glyph_count], glyph 0 is .notdef; FontChar[char_count], sorted
    int32_t  bitmaps;                 // FontBitmap[glyph_count][FONT_BITMAP_SIZES]
    int32_t  left_class, right_class; // uint8_t[glyph_count]
    int32_t  kerns;                   // int16_t[left_classes][right_classes], font units added after the left glyph
    uint32_t bitmap_w, bitmap_h, msdf_w, msdf_h, curve_floats, band_words;
    uint32_t bitmap, msdf, curves, bands;             // byte offsets in the GPU part
} FontBlob;

_Static_assert(sizeof(FontBitmap) == 8, "FontBitmap");
_Static_assert(sizeof(FontGlyph) == 28, "FontGlyph");
_Static_assert(sizeof(FontChar) == 8, "FontChar");
_Static_assert(sizeof(FontBlob) == 96, "FontBlob");
#endif
