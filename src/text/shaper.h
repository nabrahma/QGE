// The only door to kb_text_shape. It gets a small font that shaper.c builds from checked numbers, and a fixed block of memory.
#ifndef QGE_TEXT_SHAPER_H
#define QGE_TEXT_SHAPER_H
#include "base/base.h"
#include "text/font_blob.h"

typedef struct {                          // already checked: every glyph and class below its count, characters ascending
    uint32_t         units_per_em, ascent, line_height, glyph_count, char_count, left_classes, right_classes;
    const FontGlyph *glyphs;
    const FontChar  *chars;
    const uint8_t   *left_class, *right_class;
    const int16_t   *kerns;
} ShaperFont;
typedef struct { uint32_t glyph, cluster; int32_t x, y, advance; } ShapedGlyph;   // font units; cluster = index of the character

enum { SHAPER_FONTS = 4 };
bool     shaper_init(Arena *permanent, const ShaperFont *fonts, uint32_t count);   // false when the arena is too small
// Left to right, in the order of the characters. Returns the number of glyphs, or UINT32_MAX when `out` or kb's memory is full.
uint32_t shaper_run(uint32_t font, const uint32_t *characters, uint32_t count, ShapedGlyph *out, uint32_t cap);
#endif
