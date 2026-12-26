// Everything on the desk as one array of instances in painter's order, drawn with one instanced call.
// draw2d_raster is the slow CPU reference for shaders/desk.hlsl.
#ifndef QGE_DRAW2D_H
#define QGE_DRAW2D_H
#include "base/base.h"
#include "gpu/gpu.h"

enum { K_RECT, K_BITMAP_GLYPH, K_MSDF, K_OUTLINE, K_SPRITE, K_STAMP, K_SHADOW };
// K_RECT    `color` fills, `border` is a line of width `param` along the inside of the edge, 0 = none. Both may be transparent.
// K_SPRITE  `color` multiplies the texels, `radius` rounds the corners.
// K_STAMP   only the frame of a stamp, in the style of extra[3]. `param` is the width of its heavy line, `radius` its corner;
//           0 takes one from the height. The word is glyph instances.
// K_SHADOW  `param` is the softness, two standard deviations of a Gaussian blur. It reaches 1.5 * param outside the rectangle.
enum { ART_CONNECT = 1, ART_REFUSE = 2 };       // a double line, a thick line
enum {                                          // Inst.flags, for every kind
    FLAG_INK = 1,                               // breaks up like stamped ink. extra: seed low, seed high, pressure (255 = full ink)
};                                              // The pattern lives in local units, so instances with one xform and one seed share it

typedef struct {
    float    x, y, w, h;            // rectangle in local units, before the transform
    uint16_t uv[4];                 // atlas rectangle in texels: x0 y0 x1 y1. K_OUTLINE: see text.h
    uint32_t color, border;         // R in the low byte, A in the high one; the shader premultiplies
    uint16_t xform, clip, tex;      // side-table indices and texture array layer
    uint8_t  kind, flags;
    float    radius, param;         // corner radius; border width, MSDF range in local units, or shadow softness
    uint16_t extra[4];              // K_STAMP: seed low, seed high, pressure, art
    uint16_t angle, pad;            // rotation about the rectangle's centre, 65536 = one turn
    uint32_t spare;
} Inst;
typedef struct { float m[6]; float px_per_unit; float pad; } Xform;      // px = (m0 x + m1 y + m2, m3 x + m4 y + m5)
typedef struct {
    float    inv[6];                // pixel to clip-local; the clip is a rounded box around its origin
    float    hx, hy, radius, px_per_unit;
    uint16_t parent, mask_layer;    // parent 0 = none; at most 4 nested
    uint32_t flags;
} Clip;
_Static_assert(sizeof(Inst) == 64, "Inst");
_Static_assert(sizeof(Xform) == 32, "Xform");
_Static_assert(sizeof(Clip) == 48, "Clip");

typedef struct { uint32_t depth, index; } DrawKey;
typedef struct {
    Inst    *insts, *sorted;
    DrawKey *keys, *keys_tmp;
    Xform   *xforms;
    Clip    *clips;
    uint32_t inst_count, inst_cap, xform_count, xform_cap, clip_count, clip_cap;
    uint32_t depth;                 // given to every instance added from now on
    uint32_t refused;               // things that did not fit (PRD R4)
    uint32_t sorted_count;          // draw_list_finish ran on this many
} DrawList;

bool     draw_list_init(DrawList *l, Arena *a, uint32_t insts, uint32_t xforms, uint32_t clips);
void     draw_list_clear(DrawList *l);                      // xform 0 = identity, clip 0 = none, depth 0
void     draw_depth(DrawList *l, uint32_t depth);           // larger is nearer to the viewer
// Local (pivot_x, pivot_y) lands on pixel (px, py), turned by `angle` (65536 = one turn, clockwise), `scale` pixels per unit.
uint16_t draw_xform(DrawList *l, float px, float py, uint16_t angle, float scale, float pivot_x, float pivot_y);
uint16_t draw_clip(DrawList *l, uint16_t xform, float x, float y, float w, float h, float radius, uint16_t parent);   // `parent` when full
Inst    *draw_inst(DrawList *l, uint8_t kind, uint16_t xform, uint16_t clip, float x, float y, float w, float h, uint32_t color);   // never NULL; a dummy when full
void     draw_list_finish(DrawList *l);                     // stable sort by depth into `sorted`

typedef struct { const uint8_t *bitmaps, *msdf; uint32_t bitmap_w, bitmap_h, msdf_w, msdf_h; } GlyphAtlas;
typedef struct DrawSources {                                // what the kinds sample; NULL parts are simply not drawn
    const uint8_t *glyph_bitmaps;  uint32_t bitmap_w, bitmap_h;                  // R8
    const uint8_t *glyph_msdf;     uint32_t msdf_w, msdf_h;                      // RGBA8
    const GlyphAtlas *more_glyphs; uint32_t more_count;                          // of further fonts: Inst.tex 1, 2, ... The ones above are 0
    const uint8_t *sprites;        uint32_t sprite_w, sprite_h, sprite_layers;   // RGBA8, not premultiplied
    const float   *curves;         uint32_t curve_floats;                        // text.h describes the layout
    const uint32_t *bands;         uint32_t band_words;
    // The Chinese and Japanese letters of a game: another layer behind the fonts, and more of the curves and bands. They may change.
    const uint8_t *letter_bitmaps; uint32_t letter_w, letter_h;                  // R8
    const float   *letter_curves;  uint32_t letter_curve_floats;
    const uint32_t *letter_bands;  uint32_t letter_band_words;
    // For the CPU raster, which is not allowed to know src/text: how much of a pixel the glyph at `uv` covers.
    float         (*outline)(const struct DrawSources *src, const uint16_t uv[4], float em_x, float em_y, float px_per_em);
} DrawSources;

enum { DRAW2D_FONTS = 8 };                                  // at most, with the letters
enum { DRAW2D_LISTS = 6 };                                  // per frame: the desk and the lens, and more in the editor
bool     draw2d_init(uint32_t max_insts, uint32_t max_xforms, uint32_t max_clips, const DrawSources *src);   // load time: pipeline, buffers, textures. The limits hold for all lists of a frame together
// Between frames, and only when draw2d_init got no sprites: what K_SPRITE samples from now on, layers of side x side texels, RGBA8 and not
// premultiplied. square: whole texels, for pixel art. False: no memory on the graphics card, and it stays as it was.
bool     draw2d_sheet(const uint8_t *rgba, uint32_t side, uint32_t layers, bool square);
// Between frames: other letters than before. False: no memory on the graphics card, and the caller tries again without any before it draws.
bool     draw2d_letters(const DrawSources *src);
void     draw2d_upload(const DrawList *const *lists, uint32_t count);    // after gpu_begin, before the pass; lists are finished
void     draw2d_draw(uint32_t list, uint32_t w, uint32_t h);             // inside a pass; one draw call per list
// Inside a pass: the part (u0, v0) to (u1, v1) of a texture in a rectangle of pixels of the target, which is w x h.
bool     draw2d_picture_init(void);                         // load time; a game does not need it
void     draw2d_picture(GpuTexture t, float x, float y, float width, float height, float u0, float v0, float u1, float v1, uint32_t w, uint32_t h);
void     draw2d_raster(const DrawList *l, const DrawSources *src, uint8_t *rgba, uint32_t w, uint32_t h);    // onto what is already there
#endif
