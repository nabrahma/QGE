// The land of a room that is seen from the side: its cells become a picture of distances, and one rectangle draws it. A distance can be
// rounded, made rough and given an edge of any width in the shader, at every size (Improved Alpha-Tested Magnification, C. Green,
// SIGGRAPH 2007). The distances are true ones to the lines around the land, so nothing has to be drawn for its corners.
#include "draw3d/inside.h"
#include <math.h>
#include <string.h>

#define FAR_LAND 3.0f                                // metres: the most that a distance says
#define FINE_LAND 0.5f                               // and in the channel for what is near, which is six times as exact
enum { TEXELS_LAND = 1 << 20 };                      // of one land at most

static struct {
    GpuTexture  field;
    GpuPipeline pipe;
    float      *near[2];                             // for each texel the square of the way to the nearest line: of the land, of the platforms
    uint8_t    *bytes;                               // 4 for each
    struct { uint64_t mark; uint32_t w, h, fine; } in[VIEWS_3D];     // what lies in each layer. fine: texels for a metre
} f;

size_t land3d_arena(void) { return (size_t)TEXELS_LAND * (2 * sizeof(float) + 4) + 64; }
size_t land3d_gpu(void) { return (size_t)LAND_FIELD * LAND_FIELD * 4 * VIEWS_3D; }

bool land3d_init(Arena *a) {
    memset(&f, 0, sizeof f);
    for (int i = 0; i < 2; i++) f.near[i] = arena_push(a, TEXELS_LAND * sizeof(float), 16);
    f.bytes = arena_push(a, TEXELS_LAND * 4, 16);
    f.pipe = gpu_pipeline("land");
    f.field = gpu_texture(LAND_FIELD, LAND_FIELD, VIEWS_3D, GPU_RGBA8, false, "land");
    return f.near[0] && f.near[1] && f.bytes && f.pipe.id && f.field.id;
}

// ---- the lines around it ----
// Outside of its frame the land goes on as it is at the border.
static uint32_t cell_of(const Land3D *l, int32_t x, int32_t y) {
    x = x < 0 ? 0 : x >= (int32_t)l->w ? (int32_t)l->w - 1 : x;
    y = y < 0 ? 0 : y >= (int32_t)l->h ? (int32_t)l->h - 1 : y;
    return l->cells[(uint32_t)y * l->w + (uint32_t)x];
}
static void sides_of(uint32_t kind, float *left, float *right) {      // how high the solid part of a cell is on both sides
    static const float SIDES[LAND_KINDS_3D][2] = {{0, 0}, {1, 1}, {0, 0}, {0, 1}, {1, 0}, {0, 0.5f}, {0.5f, 1}, {1, 0.5f}, {0.5f, 0}};
    *left = SIDES[kind][0], *right = SIDES[kind][1];
}
static bool is_solid(uint32_t kind) { return kind == LAND_SOLID_3D; }
static bool is_low(uint32_t kind) { return kind == LAND_LOW_3D; }
static bool is_slope(uint32_t kind) { return kind > LAND_LOW_3D; }

typedef struct { const Land3D *l; uint32_t w, h, fine; } Field;

// From (x0, y0) to (x1, y1), in cells.
static void line(const Field *k, int which, float x0, float y0, float x1, float y1) {
    const float per = (float)k->fine, low_x = fminf(x0, x1) - FAR_LAND, high_x = fmaxf(x0, x1) + FAR_LAND, low_y = fminf(y0, y1) - FAR_LAND, high_y = fmaxf(y0, y1) + FAR_LAND;
    const int32_t fx = (int32_t)fmaxf(low_x * per, 0), tx = (int32_t)fminf(high_x * per, (float)k->w - 1), fy = (int32_t)fmaxf(low_y * per, 0), ty = (int32_t)fminf(high_y * per, (float)k->h - 1);
    const float dx = x1 - x0, dy = y1 - y0, square = dx * dx + dy * dy, over = square > 0 ? 1 / square : 0;
    for (int32_t y = fy; y <= ty; y++) {
        const float py = ((float)y + 0.5f) / per - y0;
        float *row = f.near[which] + (size_t)y * k->w;
        for (int32_t x = fx; x <= tx; x++) {
            const float px = ((float)x + 0.5f) / per - x0, along = clamp3f((px * dx + py * dy) * over, 0, 1), ax = px - along * dx, ay = py - along * dy, away = ax * ax + ay * ay;
            row[x] = away < row[x] ? away : row[x];
        }
    }
}

static void lines_around(const Field *k) {
    const Land3D *l = k->l;
    const int32_t w = (int32_t)l->w, h = (int32_t)l->h;
    for (int32_t y = 0; y < h; y++) {                              // level ones, as long as they go: between a row and the one above it
        for (int32_t x = 0, from = -1; y + 1 < h && x <= w; x++) {
            const bool edge = x < w && is_solid(cell_of(l, x, y)) != (is_solid(cell_of(l, x, y + 1)) || is_slope(cell_of(l, x, y + 1)));
            if (edge && from < 0) from = x;
            if (!edge && from >= 0) line(k, 0, (float)from, (float)y + 1, (float)x, (float)y + 1), from = -1;
        }
        for (int32_t x = 0, from = -1; x <= w; x++) {              // platforms
            const bool low = x < w && is_low(cell_of(l, x, y));
            if (low && from < 0) from = x;
            if (low || from < 0) continue;
            const float top = (float)y + 1, bottom = top - PLATFORM_3D, x0 = (float)from, x1 = (float)x;
            line(k, 1, x0, top, x1, top), line(k, 1, x0, bottom, x1, bottom);
            if (from > 0) line(k, 1, x0, bottom, x0, top);
            if (x < w) line(k, 1, x1, bottom, x1, top);
            from = -1;
        }
        for (int32_t x = 0; x < w; x++) {
            float left, right;
            if (!is_slope(cell_of(l, x, y))) continue;
            sides_of(cell_of(l, x, y), &left, &right);
            line(k, 0, (float)x, (float)y + left, (float)x + 1, (float)y + right);
        }
    }
    for (int32_t x = 1; x < w; x++) {                              // upright ones, between a column and the one before it
        float from = -1, to = -1;
        for (int32_t y = 0; y <= h; y++) {
            float a = 0, b = 0, none;
            if (y < h) sides_of(cell_of(l, x - 1, y), &none, &a), sides_of(cell_of(l, x, y), &b, &none);
            const float low = (float)y + fminf(a, b), high = (float)y + fmaxf(a, b);
            if (high > low && low == to) { to = high; continue; }
            if (from >= 0) line(k, 0, (float)x, from, (float)x, to);
            from = high > low ? low : -1, to = high > low ? high : -1;
        }
    }
}

static uint8_t to_byte(float metres, float most) { return (uint8_t)(clamp3f(metres / most * 0.5f + 0.5f, 0, 1) * 255 + 0.5f); }

// Four bytes for each texel, rows from the bottom up: the ways to the land and to the platforms, and both once more for what is near.
const uint8_t *land3d_field(const Land3D *l, uint32_t *fine) {
    Field k = {.l = l};
    for (k.fine = 16; k.fine > 1 && (l->w * k.fine > LAND_FIELD || l->h * k.fine > LAND_FIELD || (size_t)l->w * l->h * k.fine * k.fine > TEXELS_LAND);) k.fine /= 2;
    k.w = l->w * k.fine, k.h = l->h * k.fine, *fine = k.fine;
    const size_t count = (size_t)k.w * k.h;
    for (int which = 0; which < 2; which++) for (size_t i = 0; i < count; i++) f.near[which][i] = FAR_LAND * FAR_LAND;
    lines_around(&k);
    for (uint32_t y = 0; y < k.h; y++)
        for (uint32_t x = 0; x < k.w; x++) {
            const size_t i = (size_t)y * k.w + x;
            const uint32_t kind = l->cells[y / k.fine * l->w + x / k.fine];
            const float in_x = ((float)(x % k.fine) + 0.5f) / (float)k.fine, in_y = ((float)(y % k.fine) + 0.5f) / (float)k.fine;
            float left, right;
            sides_of(kind, &left, &right);
            const bool solid = in_y < left + (right - left) * in_x, low = is_low(kind) && in_y > 1 - PLATFORM_3D;
            const float land = sqrtf(f.near[0][i]) * (solid ? -1 : 1), platform = sqrtf(f.near[1][i]) * (low ? -1 : 1);
            f.bytes[i * 4] = to_byte(land, FAR_LAND), f.bytes[i * 4 + 1] = to_byte(platform, FAR_LAND);
            f.bytes[i * 4 + 2] = to_byte(land, FINE_LAND), f.bytes[i * 4 + 3] = to_byte(platform, FINE_LAND);
        }
    return f.bytes;
}

// ---- the list ----
bool set3d_land(List3D *l, const Land3D *land) {
    l->land = (Land3D){0};
    if (!land || !land->cells || !land->w || !land->h || land->w > LAND_FIELD || land->h > LAND_FIELD || (size_t)land->w * land->h > TEXELS_LAND) return !land;
    const float numbers[] = {land->at[0], land->at[1], land->at[2], land->round, land->rough, land->light, land->edge_size, land->fill_size};
    if (!sane3d(numbers, 8)) { l->refused++; return false; }
    for (size_t i = 0; i < (size_t)land->w * land->h; i++) if (land->cells[i] >= LAND_KINDS_3D) { l->refused++; return false; }
    l->land = *land;
    return true;
}

void land3d_upload(const List3D *l, uint32_t view) {
    const Land3D *land = &l->land;
    if (land->w && (f.in[view].mark != land->mark || f.in[view].w != land->w || f.in[view].h != land->h || !f.in[view].fine)) {
        uint32_t fine;
        const uint8_t *bytes = land3d_field(land, &fine);
        gpu_upload_texture(f.field, view, 0, 0, land->w * fine, land->h * fine, bytes);
        f.in[view].mark = land->mark, f.in[view].w = land->w, f.in[view].h = land->h, f.in[view].fine = fine;
    }
}

typedef struct { float at[3]; uint32_t view; float size[2], per, light, color[4], deep[4], round, rough, edge_size, fill_size, edge[2], squares[2]; } LandConstants;       // struct Land in shaders/land.hlsl
_Static_assert(sizeof(LandConstants) == 96, "as in land.hlsl");

void land3d_draw(const Land3D *land, uint32_t view, GpuBuffer views, const GpuTexture maps[3]) {
    const Image *edge = land->edge ? image_find(land->edge) : NULL, *fill = land->fill ? image_find(land->fill) : NULL;
    LandConstants c = {.view = view, .at = {land->at[0], land->at[1], land->at[2]}, .size = {(float)land->w, (float)land->h}, .per = (float)f.in[view].fine, .light = land->light,
                       .round = land->round, .rough = land->rough, .edge_size = edge ? land->edge_size : 0, .fill_size = fill ? land->fill_size : 0};
    light3d(land->color, 1, c.color), light3d(land->deep, 1, c.deep);
    c.deep[3] = (float)(land->deep >> 24) / 255;
    if (edge) image_texels(image_slot(land->edge), c.edge), c.squares[0] = image_nearest((int32_t)image_slot(land->edge));
    if (fill && image_nearest((int32_t)image_slot(land->fill))) {
        float texels[2];
        image_texels(image_slot(land->fill), texels);
        c.squares[1] = texels[0] / land->fill_size;
    }
    gpu_draw(&(GpuDraw){.pipe = f.pipe, .buffers = {views}, .vertex_count = 4, .instance_count = 1,
                        .textures = {f.field, maps[0], maps[1], maps[2], image_texture(edge ? (int32_t)image_slot(land->edge) : -1), image_texture(fill ? (int32_t)image_slot(land->fill) : -1)},
                        .samplers = {GPU_SMOOTH, GPU_SHADOW, GPU_SHADOW, GPU_SMOOTH, GPU_REPEAT, GPU_REPEAT}}, &c, sizeof c);
}
