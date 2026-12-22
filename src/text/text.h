// Shaping, line breaking and glyph instances. A text is laid out once in document units, so zooming never re-wraps it.
#ifndef QGE_TEXT_H
#define QGE_TEXT_H
#include "base/base.h"
#include "draw2d/draw2d.h"

// Pixels per em decide how a glyph is drawn: baked bitmaps below 16, MSDF to 512, curves under the lens.
enum { TEXT_BITMAP_BELOW = 16, TEXT_MSDF_UP_TO = 512, TEXT_MAX_BYTES = 1024 };
typedef enum { TEXT_AUTO, TEXT_OUTLINE } TextMode;

typedef struct { uint16_t glyph, line; float x, y; } TextGlyph;            // pen position in document units; y is the baseline
typedef struct {
    const TextGlyph *glyphs;
    uint32_t         glyph_count, line_count;
    float            size, width, height;                                  // widest line; line_count * line height
} TextRun;

bool           text_init(Arena *permanent, const void *font_blob, size_t bytes);      // a cooked font; false if malformed
void           text_sources(DrawSources *out);                                        // the atlases and curves for draw2d_init
// Cached by string, size and width. The top of the first line is y = 0. NULL when the text is too long or the cache is full.
const TextRun *text_layout(const char *utf8, float size, float wrap_width);           // wrap_width 0 = one line per \n
void           text_draw(DrawList *l, const TextRun *run, float x, float y, uint32_t color, uint16_t xform, uint16_t clip, TextMode mode);
void           text_forget(void);                                                     // empties the cache, between frames
#endif
