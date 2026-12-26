// Building a list of instances, sorting it, and handing it to the GPU as one draw. What an instance looks like is in
// raster.c and, with the same maths, in shaders/desk.hlsl.
#include "draw2d/draw2d.h"
#include "draw2d/turn.h"
#include <assert.h>
#include <stdlib.h>
#include <string.h>

// ---- lists ----
bool draw_list_init(DrawList *l, Arena *a, uint32_t insts, uint32_t xforms, uint32_t clips) {
    assert(xforms > 0 && xforms <= 65536 && clips > 0 && clips <= 65536);      // 16-bit indices, entry 0 is taken
    *l = (DrawList){.inst_cap = insts, .xform_cap = xforms, .clip_cap = clips};
    l->insts = arena_push(a, sizeof(Inst) * ((size_t)insts + 1), 64);          // the last one is the dummy
    l->sorted = arena_push(a, sizeof(Inst) * insts, 64);
    l->keys = arena_push(a, sizeof(DrawKey) * insts, _Alignof(DrawKey));
    l->keys_tmp = arena_push(a, sizeof(DrawKey) * insts, _Alignof(DrawKey));
    l->xforms = arena_push(a, sizeof(Xform) * xforms, _Alignof(Xform));
    l->clips = arena_push(a, sizeof(Clip) * clips, _Alignof(Clip));
    if (!l->insts || !l->sorted || !l->keys || !l->keys_tmp || !l->xforms || !l->clips) return false;
    draw_list_clear(l);
    return true;
}

void draw_list_clear(DrawList *l) {
    l->inst_count = l->sorted_count = l->depth = l->refused = 0;
    l->xforms[0] = (Xform){.m = {1, 0, 0, 0, 1, 0}, .px_per_unit = 1};
    l->clips[0] = (Clip){0};
    l->xform_count = l->clip_count = 1;
}

void draw_depth(DrawList *l, uint32_t depth) { l->depth = depth; }

uint16_t draw_xform(DrawList *l, float px, float py, uint16_t angle, float scale, float pivot_x, float pivot_y) {
    if (l->xform_count == l->xform_cap) {
        l->refused++;
        return 0;
    }
    float c, s;
    turn(angle, &c, &s);
    c *= scale, s *= scale;
    l->xforms[l->xform_count] = (Xform){.m = {c, -s, px - (c * pivot_x - s * pivot_y), s, c, py - (s * pivot_x + c * pivot_y)}, .px_per_unit = scale};
    return (uint16_t)l->xform_count++;
}

uint16_t draw_clip(DrawList *l, uint16_t xform, float x, float y, float w, float h, float radius, uint16_t parent) {
    assert(xform < l->xform_count && parent < l->clip_count);
    int nested = 1;
    for (uint16_t p = parent; p; p = l->clips[p].parent) nested++;
    assert(nested <= 4 && "the shader stops after four");
    if (l->clip_count == l->clip_cap) {
        l->refused++;
        return parent;                              // too much shows, but nothing outside the parent
    }
    const float *m = l->xforms[xform].m;
    float det = m[0] * m[4] - m[1] * m[3];
    if (det == 0) det = 1;                          // scale 0: the clip has no pixels and nothing in it does
    float a = m[4] / det, b = -m[1] / det, c = -m[3] / det, d = m[0] / det;
    l->clips[l->clip_count] = (Clip){
        .inv = {a, b, -(a * m[2] + b * m[5]) - (x + w * 0.5f), c, d, -(c * m[2] + d * m[5]) - (y + h * 0.5f)},
        .hx = w * 0.5f, .hy = h * 0.5f, .radius = radius, .px_per_unit = l->xforms[xform].px_per_unit, .parent = parent};
    return (uint16_t)l->clip_count++;
}

Inst *draw_inst(DrawList *l, uint8_t kind, uint16_t xform, uint16_t clip, float x, float y, float w, float h, uint32_t color) {
    assert(kind <= K_SHADOW && xform < l->xform_count && clip < l->clip_count);
    uint32_t i = l->inst_count;                     // the dummy sits at inst_cap
    if (i < l->inst_cap) {
        l->keys[i] = (DrawKey){.depth = l->depth, .index = i};
        l->inst_count++;
    } else {
        l->refused++;
    }
    l->insts[i] = (Inst){.x = x, .y = y, .w = w, .h = h, .color = color, .xform = xform, .clip = clip, .kind = kind};
    return &l->insts[i];
}

// Least significant byte first, skipping the bytes that are the same everywhere. Every pass keeps the order of equal keys.
void draw_list_finish(DrawList *l) {
    uint32_t n = l->inst_count, differ = 0;
    bool in_order = true;
    for (uint32_t i = 1; i < n; i++) {
        differ |= l->keys[i].depth ^ l->keys[0].depth;
        in_order &= l->keys[i - 1].depth <= l->keys[i].depth;
    }
    for (uint32_t shift = 0; !in_order && shift < 32; shift += 8) {
        if (!(differ >> shift & 255)) continue;
        uint32_t start[257] = {0};
        for (uint32_t i = 0; i < n; i++) start[(l->keys[i].depth >> shift & 255) + 1]++;
        for (uint32_t b = 0; b < 255; b++) start[b + 1] += start[b];
        for (uint32_t i = 0; i < n; i++) l->keys_tmp[start[l->keys[i].depth >> shift & 255]++] = l->keys[i];
        DrawKey *swap = l->keys;
        l->keys = l->keys_tmp;
        l->keys_tmp = swap;
    }
    for (uint32_t i = 0; i < n; i++) l->sorted[i] = l->insts[l->keys[i].index];
    l->sorted_count = n;
}

// ---- drawing ----
typedef struct { uint32_t first_inst, count, first_xform, first_clip; } Range;
typedef struct {                                    // cbuffer Frame in desk.hlsl
    float    pixel[2];                              // 2 / the target's size
    uint32_t first_xform, first_clip;
    float    bitmap_size[2], msdf_size[2], sprite_size[2], pad[2];
} Frame;
_Static_assert(sizeof(Frame) == 48, "Frame");

static struct {
    GpuPipeline pipe, picture;
    GpuBuffer insts, xforms, clips, curves, bands;
    GpuTexture bitmaps, msdf, sprites;
    uint32_t max_insts, max_xforms, max_clips, list_count;
    Range lists[DRAW2D_LISTS];
    Frame frame;
    bool square, own_sprites;                       // own_sprites: from draw2d_init
} d;

// A part that is missing becomes a zero: the shader still binds it and gets no coverage from it.
static GpuTexture source_texture(const uint8_t *data, uint32_t w, uint32_t h, uint32_t layers, GpuFormat format, float size[2], const char *name) {
    static const uint8_t nothing[4];
    if (!data) data = nothing, w = h = layers = 1;
    size[0] = (float)w, size[1] = (float)h;
    GpuTexture t = gpu_texture(w, h, layers, format, false, name);
    size_t layer_bytes = (size_t)w * h * (format == GPU_R8 ? 1 : 4);
    for (uint32_t i = 0; t.id && i < layers; i++) gpu_upload_texture(t, i, 0, 0, w, h, data + i * layer_bytes);
    return t;
}

// One layer per font. All layers have the size of the largest one; positions are texels, so nothing else changes. The letters are the last
// layer of the bitmaps, and have no distance field.
static bool glyph_texture(GpuTexture t, const DrawSources *src, bool bitmap, float size[2]) {
    static const uint8_t nothing[4];
    const uint32_t fonts = src->more_count + 1, layers = fonts + (bitmap && src->letter_bitmaps);
    GlyphAtlas all[DRAW2D_FONTS] = {{src->glyph_bitmaps, src->glyph_msdf, src->bitmap_w, src->bitmap_h, src->msdf_w, src->msdf_h}};
    assert(fonts < DRAW2D_FONTS);
    for (uint32_t i = 1; i < fonts; i++) all[i] = src->more_glyphs[i - 1];
    all[fonts] = (GlyphAtlas){.bitmaps = src->letter_bitmaps, .bitmap_w = src->letter_w, .bitmap_h = src->letter_h};
    uint32_t w = 1, h = 1;
    for (uint32_t i = 0; i < layers; i++) {
        const uint32_t aw = bitmap ? all[i].bitmap_w : all[i].msdf_w, ah = bitmap ? all[i].bitmap_h : all[i].msdf_h;
        w = w > aw ? w : aw, h = h > ah ? h : ah;
    }
    size[0] = (float)w, size[1] = (float)h;
    if (!gpu_resize_sheet(t, w, h, layers)) return false;
    for (uint32_t i = 0; i < layers; i++) {
        const uint8_t *from = bitmap ? all[i].bitmaps : all[i].msdf;
        if (from) gpu_upload_texture(t, i, 0, 0, bitmap ? all[i].bitmap_w : all[i].msdf_w, bitmap ? all[i].bitmap_h : all[i].msdf_h, from);
        else if (layers == 1) gpu_upload_texture(t, 0, 0, 0, 1, 1, nothing);
    }
    return true;
}

// Those of the fonts and behind them those of the letters.
static bool source_buffer(GpuBuffer b, const void *data, uint32_t words, const void *more, uint32_t more_words) {
    static const uint32_t nothing[4];
    if (!gpu_resize_buffer(b, data ? ((size_t)words + more_words) * 4 : sizeof nothing)) return false;
    gpu_upload(b, 0, data ? data : nothing, data ? words * 4u : sizeof nothing);
    if (data && more) gpu_upload(b, words * 4u, more, more_words * 4u);
    return true;
}

bool draw2d_letters(const DrawSources *src) {
    return glyph_texture(d.bitmaps, src, true, d.frame.bitmap_size) && source_buffer(d.curves, src->curves, src->curve_floats, src->letter_curves, src->letter_curve_floats) &&
           source_buffer(d.bands, src->bands, src->band_words, src->letter_bands, src->letter_band_words);
}

bool draw2d_init(uint32_t max_insts, uint32_t max_xforms, uint32_t max_clips, const DrawSources *src) {
    memset(&d, 0, sizeof d);
    d.max_insts = max_insts, d.max_xforms = max_xforms, d.max_clips = max_clips;
    d.pipe = gpu_pipeline("desk");
    d.insts = gpu_buffer(sizeof(Inst) * max_insts, "insts");
    d.xforms = gpu_buffer(sizeof(Xform) * max_xforms, "xforms");
    d.clips = gpu_buffer(sizeof(Clip) * max_clips, "clips");
    d.curves = gpu_buffer(16, "curves");
    d.bands = gpu_buffer(16, "bands");
    d.bitmaps = gpu_texture_pool(1, GPU_R8, "glyph bitmaps");
    d.msdf = gpu_texture_pool(1, GPU_RGBA8, "glyph fields");
    if (!d.curves.id || !d.bands.id || !d.bitmaps.id || !d.msdf.id || !glyph_texture(d.msdf, src, false, d.frame.msdf_size) || !draw2d_letters(src)) return false;

    // The sampler blends neighbouring texels, which is only right when they are premultiplied.
    size_t bytes = (size_t)src->sprite_w * src->sprite_h * src->sprite_layers * 4;
    uint8_t *premultiplied = src->sprites ? malloc(bytes) : NULL;
    if (src->sprites && !premultiplied) return false;
    for (size_t i = 0; premultiplied && i < bytes; i++) premultiplied[i] = premultiply(src->sprites[i], src->sprites[i | 3], (i & 3) == 3);
    d.own_sprites = src->sprites != NULL;
    if (d.own_sprites) {
        d.sprites = source_texture(premultiplied, src->sprite_w, src->sprite_h, src->sprite_layers, GPU_RGBA8, d.frame.sprite_size, "sprites");
    } else if ((d.sprites = gpu_texture_pool(1, GPU_RGBA8, "sprites")).id) {        // draw2d_sheet gives it another size
        gpu_upload_texture(d.sprites, 0, 0, 0, 1, 1, (const uint8_t[4]){0});
        d.frame.sprite_size[0] = d.frame.sprite_size[1] = 1;
    }
    free(premultiplied);
    return d.pipe.id && d.insts.id && d.xforms.id && d.clips.id && d.curves.id && d.bands.id && d.bitmaps.id && d.msdf.id && d.sprites.id;
}

bool draw2d_sheet(const uint8_t *rgba, uint32_t side, uint32_t layers, bool square) {
    enum { ROWS = 256 };                            // at once
    assert(!d.own_sprites);
    uint8_t *premultiplied = malloc((size_t)side * ROWS * 4);
    if (!premultiplied) return false;
    const bool ok = gpu_resize_sheet(d.sprites, side, side, layers);
    for (uint32_t layer = 0; layer < layers; layer++) for (uint32_t y = 0; ok && y < side; y += ROWS) {
        const uint32_t rows = side - y < ROWS ? side - y : ROWS;
        const uint8_t *from = rgba + ((size_t)layer * side + y) * side * 4;
        for (size_t i = 0; i < (size_t)rows * side * 4; i++) premultiplied[i] = premultiply(from[i], from[i | 3], (i & 3) == 3);
        gpu_upload_texture(d.sprites, layer, 0, y, side, rows, premultiplied);
    }
    free(premultiplied);
    if (ok) d.frame.sprite_size[0] = d.frame.sprite_size[1] = (float)side, d.square = square;
    return ok;
}

void draw2d_upload(const DrawList *const *lists, uint32_t count) {
    assert(count <= DRAW2D_LISTS);
    Range at = {0};
    uint32_t insts = 0, xforms = 0, clips = 0;
    for (uint32_t i = 0; i < count; i++) insts += lists[i]->inst_cap, xforms += lists[i]->xform_cap, clips += lists[i]->clip_cap;
    assert(insts <= d.max_insts && xforms <= d.max_xforms && clips <= d.max_clips && "draw2d_init was told less");
    for (uint32_t i = 0; i < count; i++) {
        const DrawList *l = lists[i];
        assert(l->sorted_count == l->inst_count && "draw_list_finish comes first");
        at.count = l->sorted_count;
        d.lists[i] = at;
        gpu_upload(d.insts, at.first_inst * sizeof(Inst), l->sorted, l->sorted_count * sizeof(Inst));
        gpu_upload(d.xforms, at.first_xform * sizeof(Xform), l->xforms, l->xform_count * sizeof(Xform));
        gpu_upload(d.clips, at.first_clip * sizeof(Clip), l->clips, l->clip_count * sizeof(Clip));
        at.first_inst += l->sorted_count, at.first_xform += l->xform_count, at.first_clip += l->clip_count;
    }
    d.list_count = count;
}

void draw2d_draw(uint32_t list, uint32_t w, uint32_t h) {
    assert(list < d.list_count);
    const Range *r = &d.lists[list];
    if (r->count == 0) return;
    Frame frame = d.frame;
    frame.pixel[0] = 2.0f / (float)w, frame.pixel[1] = 2.0f / (float)h;
    frame.first_xform = r->first_xform, frame.first_clip = r->first_clip;
    gpu_draw(&(GpuDraw){.pipe = d.pipe, .buffers = {d.insts, d.xforms, d.clips, d.curves, d.bands}, .textures = {d.bitmaps, d.msdf, d.sprites}, .samplers = {GPU_SMOOTH, GPU_SMOOTH, d.square ? GPU_NEAREST : GPU_SMOOTH},
                        .vertex_count = 4, .instance_count = r->count, .first_instance = r->first_inst}, &frame, sizeof frame);
}

bool draw2d_picture_init(void) {
    d.picture = gpu_pipeline("picture");
    return d.picture.id != 0;
}

void draw2d_picture(GpuTexture t, float x, float y, float width, float height, float u0, float v0, float u1, float v1, uint32_t w, uint32_t h) {
    const float sx = 2.0f / (float)w, sy = 2.0f / (float)h;
    const float constants[8] = {x * sx - 1, 1 - y * sy, (x + width) * sx - 1, 1 - (y + height) * sy, u0, v0, u1, v1};
    gpu_draw(&(GpuDraw){.pipe = d.picture, .textures = {t}, .vertex_count = 4, .instance_count = 1}, constants, sizeof constants);
}
