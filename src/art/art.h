// The drawing kit: small pictures that are made by rules, for games in pixel art. A script in art/ draws them, or a model is looked at and
// made small. Every pixel is a colour of the palette or nothing, so nothing soft and no foreign colour can get in.
// No window and no graphics card, and the same bytes on every computer. docs/modules/art.md
#ifndef QGE_ART_H
#define QGE_ART_H
#include "base/base.h"

enum { ART_COLORS = 256, ART_RAMPS = 64, ART_NAME = 32, ART_WHY = 256, ART_FRAMES = 256, ART_SIDE = 512, ART_SHEET = 8192 };

// ---- colours ----
// A ramp is one material from its darkest colour to its brightest. Light moves a pixel along its ramp and never out of it.
typedef struct { char name[ART_NAME]; uint8_t first, count; } ArtRamp;                  // first: the number of its darkest colour
typedef struct {
    uint32_t rgba[ART_COLORS];                             // red in the low byte. 0 is nothing, the first colour is 1
    uint8_t  ramp[ART_COLORS];                             // which one it belongs to
    ArtRamp  ramps[ART_RAMPS];
    uint32_t count, ramp_count;                            // count: with the 0
} ArtPalette;
void     art_palette_clear(ArtPalette *p);
bool     art_palette_add(ArtPalette *p, const char *name, size_t name_bytes, const char *colors, size_t bytes, char why[ART_WHY]);     // "#2b1d2e #6b3a4a", dark to bright
int32_t  art_palette_find(const ArtPalette *p, const char *name, size_t bytes);         // a ramp, -1 = there is none
uint32_t art_palette_exact(const ArtPalette *p, uint32_t rgba);                         // the colour with these three bytes, 0 = none
float    art_distance(uint32_t a, uint32_t b);             // how different two colours look, from 0 to about 1 for black and white. Below 0.02 nobody sees it
uint32_t art_nearest_ramp(const ArtPalette *p, uint32_t rgba);

// ---- drawing ----
// Places are pixels from the anchor, x to the right and y down, and may be fractions. A pixel belongs to a shape when its middle lies in it.
typedef struct {
    const ArtPalette *palette;
    uint32_t w, h;
    uint8_t *px;                                           // w * h colours
    float    to[6], from[6];                               // where a place is on the canvas, x = to[0] * x + to[1] * y + to[2], and the way back
    float    light[3];                                     // towards it: x to the right, y down, z out of the picture. 1 long
    bool     dither;                                       // two neighbours of a ramp mix as a pattern where they meet
    uint32_t spilled[4];                                   // pixels that did not fit: left, right, top, bottom
} ArtCanvas;
typedef enum { ART_BOX, ART_OVAL, ART_RING, ART_LIMB, ART_AREA } ArtKind;
typedef struct {
    ArtKind kind;
    float   a[6];                                          // box: x y w h. oval: middle, half sizes. ring: middle, half sizes, width. limb: x1 y1 x2 y2 and how thick half of it is at both ends
    const float *points;                                   // area: x y x y ...
    uint32_t count;                                        // corners
} ArtShape;
typedef struct { uint8_t color; int8_t ramp; } ArtInk;      // ramp >= 0: lit, each pixel takes the step of this ramp that the light gives it

void art_canvas_start(ArtCanvas *c, const ArtPalette *p, uint32_t w, uint32_t h, uint8_t *px, float anchor_x, float anchor_y, const float light[3]);
bool art_canvas_move(ArtCanvas *c, float x, float y, float degrees, float scale_x, float scale_y);             // everything from here on. False: a scale of nothing
void art_put(ArtCanvas *c, int32_t x, int32_t y, uint8_t color);                        // a pixel of the canvas itself
void art_dot(ArtCanvas *c, float x, float y, uint8_t color);
void art_line(ArtCanvas *c, float x1, float y1, float x2, float y2, uint8_t color);     // one pixel wide, without corners
void art_shape(ArtCanvas *c, const ArtShape *s, ArtInk ink);
void art_tone(ArtCanvas *c, float x, float y, float radius, float steps);               // what is there already gets brighter, or darker below 0
uint8_t art_step(const ArtCanvas *c, uint32_t ramp, float tone, int32_t x, int32_t y);  // tone 0 to 1 as a colour of a ramp. x, y: for the pattern
void art_outline(ArtCanvas *c, uint8_t color);             // around everything, outside. 0: each part in the darkest colour of its own ramp
uint32_t art_clean(ArtCanvas *c, const uint8_t *keep);     // single pixels that are like none of their neighbours take the colour of most of them. keep: colours that stay, or NULL
void art_smooth(uint8_t *px, uint32_t w, uint32_t h, const ArtPalette *p, uint32_t *rgba, uint32_t pitch);     // the colours of it, pitch pixels from line to line

// ---- figures: a model, seen from a side, as pixels ----
typedef struct {
    const void *model;                                     // a checked ModelBlob
    int32_t     clip;                                      // -1: at rest
    float       seconds, turn, pitch, scale;               // turn 0 looks at whoever looks, 90 to the right. pitch: degrees from which one looks down. scale: pixels for a metre
    bool        lines;                                     // what lies behind something else is darker along its edge
    int8_t      ramp[32];                                  // of each part, -1 = the nearest
    uint32_t    keep;                                      // a bit for each part that is small and must be seen, such as eyes
    uint8_t    *bands;                                     // one byte for each triangle, 255 at first: keeps the light still from picture to picture. May be NULL
} ArtFigure;
size_t art_figure_bytes(const void *model, uint32_t w, uint32_t h);                     // of memory for the next two
bool   art_figure(ArtCanvas *c, const ArtFigure *f, void *memory, size_t bytes);        // over what is there, at the anchor
// The same for looking at it: smooth, in its own colours, on what is there. rgba: w * h with pitch pixels from line to line; x, y: where its origin is
bool   art_figure_view(const ArtFigure *f, uint32_t *rgba, uint32_t pitch, uint32_t w, uint32_t h, float x, float y, bool black, void *memory, size_t bytes);
int32_t art_figure_clip(const void *model, const char *name);                           // -1 = there is none

// ---- scripts ----
typedef struct { const char *name; const char *text; size_t bytes; } ArtFile;           // "hero.lua"
typedef struct {
    void       *context;
    const void *(*model)(void *context, const char *name);                              // a checked ModelBlob, or NULL when there is none
    void      (*warn)(void *context, const char *text);
    const char *kit;                                       // the Lua part of the kit, kit/art.lua
    size_t      kit_bytes;
    ArtPalette  palette;                                   // of style.txt; count 0 = none
    float       pixels;                                    // for a metre, of style.txt; 0 = not said
    char        outline[ART_NAME];                         // of style.txt; "" = none
    float       light[3];                                  // 0 0 0 = not said
} ArtHost;
typedef struct {
    char      name[64];
    uint32_t  w, h, frames, columns, rows;                 // of one picture, and how they lie on the sheet
    bool      loop;
    uint32_t *rgba;                                        // the sheet, w * columns by h * rows; until the next art_picture or art_close
} ArtPicture;
typedef struct Art Art;
Art        *art_open(const ArtHost *host, const ArtFile *files, uint32_t count);         // NULL: no memory, or the kit is broken. The files stay where they are
int32_t     art_read(Art *a, uint32_t file);               // how many pictures it makes, 0 = it only helps others, -1 = art_error
bool        art_picture(Art *a, uint32_t n, ArtPicture *out);                           // the n-th of the file that was read last, by name. False: art_error
const char *art_name(const Art *a, uint32_t n);            // of the n-th picture
const char *art_error(const Art *a);                       // "hero.lua:12: ..."
void        art_close(Art *a);
#endif
