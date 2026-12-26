// Shaping, line breaking and glyph instances. A text is laid out once in document units, so zooming never re-wraps it.
//
// Lines break after spaces and after hyphens and dashes inside a word, and anywhere in a word only when the word alone
// is too long for a line. Spaces at the end of a line hang over and do not count. There are no ligatures. \r is dropped,
// a tab is a space, and a character the font does not have (or a broken UTF-8 byte) is drawn as an empty box and counted.
// Chinese and Japanese come from letters of their own, whatever the font: text_letters. A line may end between any two of them, but no
// line starts with a full stop or ends with an opening bracket.
#ifndef QGE_TEXT_H
#define QGE_TEXT_H
#include "base/base.h"
#include "draw2d/draw2d.h"
#include "text/letters.h"

// Pixels per em decide how a glyph is drawn: baked bitmaps below 16, MSDF to 512, curves under the lens.
enum { TEXT_BITMAP_BELOW = 16, TEXT_MSDF_UP_TO = 512, TEXT_MAX_BYTES = 1024 };
enum { TEXT_MAX_RUNS = 4096, TEXT_MAX_GLYPHS = 131072, TEXT_CACHE_BYTES = 512 * 1024 };  // the cache: texts, their glyphs, their letters
enum { TEXT_ARENA_BYTES = 4 << 20, TEXT_ARENA_BYTES_FONTS = 8 << 20 };                                 // what text_init may take
typedef enum { TEXT_AUTO, TEXT_OUTLINE } TextMode;
enum { FONT_TEXT, FONT_CODE, FONT_BOLD, FONT_ICONS, TEXT_MAX_FONTS };                  // the order in which text_init_fonts gets them; a game needs the first two

enum { TEXT_LETTER = 0x8000 };                                             // in `glyph`: a letter, not one of the font
typedef struct { uint16_t glyph, line; float x, y; } TextGlyph;            // pen position in document units; y is the baseline; spaces are left out
typedef struct {
    const TextGlyph *glyphs;
    uint32_t         glyph_count, line_count;
    uint32_t         font;
    float            size, width, height;                                  // widest line; line_count * line height
} TextRun;

// A cooked font with its BlobHeader; false if malformed, whatever the bytes. Layout and drawing never look at the blob again,
// only the pointers from text_sources do. The blob is aligned to 4 bytes or better. Needs TEXT_ARENA_BYTES at most.
bool           text_init(Arena *permanent, const void *font_blob, size_t bytes);
typedef struct { const void *blob; size_t bytes; } TextFont;
bool           text_init_fonts(Arena *permanent, const TextFont *fonts, uint32_t count);   // needs TEXT_ARENA_BYTES_FONTS
// The letters that this game needs, from `qge cook`; NULL = none. Between frames, and draw2d_letters follows. Unlike a font the blob has to stay
// until others take its place. False if malformed, and there are none.
bool           text_letters(const void *blob, size_t bytes);
void           text_language(const char *code);                                       // whose way of writing them: "ja", "zh-CN", "zh-TW". Any other: that of the game
bool           text_font_valid(const void *font_blob, size_t bytes);                  // the check alone, for the asset loader
void           text_sources(DrawSources *out);                                        // the atlases and curves for draw2d_init; leaves the sprites alone
// Cached by string, size and width. The top of the first line is y = 0. NULL when the text is too long or the cache is full.
const TextRun *text_layout(const char *utf8, float size, float wrap_width);           // wrap_width 0 = one line per \n
const TextRun *text_layout_font(uint32_t font, const char *utf8, float size, float wrap_width);   // NULL also for a font that is not there
// Every line in the middle or at the right end of wrap_width. Without one, x = 0 is the middle or the right end of every line.
enum { TEXT_LEFT, TEXT_MIDDLE, TEXT_RIGHT };
const TextRun *text_layout_aligned(uint32_t font, const char *utf8, float size, float wrap_width, uint32_t align);
// (x, y) is the top left corner. A NULL run draws nothing, so the result of text_layout can be passed on unchecked.
void           text_draw(DrawList *l, const TextRun *run, float x, float y, uint32_t color, uint16_t xform, uint16_t clip, TextMode mode);
// Where a caret stands in the same layout: before each character, by rising byte, and behind the last one of every \n and of the text. y is
// line times the height of a line. Returns how many, 0 = more than `cap`, or a text that cannot be laid out. Not cached: for one text at a time.
typedef struct { uint32_t byte, line; float x; } TextPlace;
uint32_t       text_places(uint32_t font, const char *utf8, float size, float wrap_width, uint32_t align, TextPlace *out, uint32_t cap);
void           text_forget(void);                                                     // empties the cache, between frames
void           text_make_room(void);                                                  // before every frame: the same, once the cache is half full

typedef struct {
    uint32_t runs, glyphs, bytes;                                          // now in the cache
    uint32_t missing, refused;                                             // since text_init: characters without a glyph, texts not laid out
} TextStats;
TextStats      text_stats(void);

// K_BITMAP_GLYPH and K_MSDF: the instance's rectangle shows exactly the texels in `uv`, with empty texels inside the edge.
//
// K_OUTLINE: the rectangle is the glyph's box with a margin of 1/32 em, `param` is the size of one em in local units, and
// uv[0] | uv[1] << 16 is the word in `bands` where the glyph's record starts, uv[2] | uv[3] << 16 the first curve of its font. A point p of the
// rectangle has the coverage text_outline_coverage(src, uv, (p.x - x) / param, (p.y - y) / param, px_per_unit * param).
//   curves  6 floats per quadratic curve: x1 y1 x2 y2 x3 y3, in ems from the rectangle's top left corner, y down.
//           A straight line repeats its last point.
//   bands   one record per glyph:
//             word 0             rows | columns << 16, each 1 to 16. The box is cut into equal rows and equal columns.
//             word 1, word 2     float bits: rows per em, columns per em
//             rows + columns     words, rows first: number of curves | offset of the list in words from word 0 << 16
//             lists              curve numbers. Rows: by falling largest x. Columns: by falling largest y.
// This is the slow reference for shaders/slug.hlsli, after Slug by Eric Lengyel.
float          text_outline_coverage(const DrawSources *src, const uint16_t uv[4], float em_x, float em_y, float px_per_em);
#endif
