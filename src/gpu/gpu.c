// The checks, tables and order of calls that every backend shares, and the null backend: it draws nothing and writes one
// line of text per call, so a test can compare what a frame did without a GPU.
#include "gpu/gpu_backend.h"
#include <assert.h>
#include <stdarg.h>
#include <stdio.h>
#include <string.h>

// What each shader in shaders/ binds. SDL wants these counts before it sees the shader.
static const PipelineInfo known_pipelines[] = {
    {.name = "desk", .buffers = 5, .textures = 3},              // insts xforms clips curves bands, glyph bitmaps, glyph fields, sprites
    {.name = "picture", .textures = 1},
    {.name = "test_quad", .buffers = 1},
    {.name = "test_unbound"},    // wrong on purpose: gpu_test.c gives it test_quad's shader to prove that validation is on
    // gpu_test.c: a depth buffer, and light brighter than 1
    {.name = "test_cube", .buffers = 1, .format = GPU_RGBA16F, .blend = BLEND_OFF, .depth = DEPTH_WRITE, .triangles = true, .cull = true},
    {.name = "test_cube_depth", .buffers = 1, .shader = "test_depth", .format = GPU_D32F, .depth = DEPTH_WRITE, .triangles = true},
    {.name = "test_cube_hidden", .buffers = 1, .shader = "test_cube", .format = GPU_RGBA16F, .blend = BLEND_HIDDEN, .depth = DEPTH_WRITE, .triangles = true},
    {.name = "test_cube_add", .buffers = 1, .shader = "test_cube", .format = GPU_RGBA16F, .blend = BLEND_ADD, .depth = DEPTH_TEST, .triangles = true},
    {.name = "test_sample", .textures = 2, .blend = BLEND_OFF},
    // draw3d. Buffers: views items joints corners. Textures: an image, the shadow maps of the sun and of the lamps, what lamps throw, light baked in Blender
    {.name = "mesh", .buffers = 4, .textures = 5, .format = GPU_RGBA16F, .blend = BLEND_OFF, .depth = DEPTH_WRITE, .triangles = true, .cull = true},
    {.name = "mesh_open", .shader = "mesh", .buffers = 4, .textures = 5, .format = GPU_RGBA16F, .blend = BLEND_OFF, .depth = DEPTH_WRITE, .triangles = true},
    {.name = "mesh_depth", .buffers = 4, .textures = 1, .format = GPU_RGBA16F, .blend = BLEND_HIDDEN, .depth = DEPTH_WRITE, .triangles = true},
    {.name = "mesh_fade", .shader = "mesh", .buffers = 4, .textures = 5, .format = GPU_RGBA16F, .depth = DEPTH_TEST, .triangles = true},
    {.name = "mesh_shadow", .buffers = 4, .textures = 1, .format = GPU_D32F, .depth = DEPTH_WRITE, .triangles = true},
    {.name = "sprite", .buffers = 2, .textures = 4, .format = GPU_RGBA16F, .depth = DEPTH_WRITE},
    {.name = "land", .buffers = 1, .textures = 6, .format = GPU_RGBA16F, .depth = DEPTH_WRITE},      // distances, the maps as above, the image of its border and the one inside
    {.name = "sprite_lying", .shader = "sprite", .buffers = 2, .textures = 4, .format = GPU_RGBA16F, .depth = DEPTH_TEST},
    {.name = "sprite_shadow", .buffers = 2, .textures = 1, .format = GPU_D32F, .depth = DEPTH_WRITE},
    {.name = "mesh_lamp", .buffers = 5, .textures = 1, .format = GPU_D32F, .depth = DEPTH_WRITE, .triangles = true},          // one buffer more: which items
    {.name = "sprite_lamp", .buffers = 3, .textures = 1, .format = GPU_D32F, .depth = DEPTH_WRITE},
    {.name = "lamp_clear", .format = GPU_D32F, .depth = DEPTH_SET},
    {.name = "lamp_picture", .textures = 1, .blend = BLEND_OFF},
    {.name = "spark", .buffers = 2, .format = GPU_RGBA16F, .depth = DEPTH_TEST},
    {.name = "spark_image", .buffers = 2, .textures = 1, .format = GPU_RGBA16F, .depth = DEPTH_TEST},
    {.name = "band", .buffers = 2, .format = GPU_RGBA16F, .depth = DEPTH_TEST},
    {.name = "mark", .buffers = 2, .format = GPU_RGBA16F, .depth = DEPTH_TEST},
    {.name = "line", .buffers = 2, .textures = 1},                       // on the finished picture; the texture is the scene's depth
    {.name = "mesh_told", .buffers = 4, .textures = 5, .format = GPU_RGBA16F, .blend = BLEND_OFF, .depth = DEPTH_WRITE, .triangles = true, .cull = true, .extra = true},
    {.name = "mesh_told_open", .shader = "mesh_told", .buffers = 4, .textures = 5, .format = GPU_RGBA16F, .blend = BLEND_OFF, .depth = DEPTH_WRITE, .triangles = true, .extra = true},
    {.name = "contact", .buffers = 1, .textures = 3, .blend = BLEND_OFF},             // around.hlsli: depth, what mesh_told says, contact so far
    {.name = "contact_soft", .buffers = 1, .textures = 3, .blend = BLEND_OFF},
    {.name = "ink", .buffers = 1, .textures = 3, .format = GPU_RGBA16F, .blend = BLEND_TIMES},
    {.name = "bloom_down", .textures = 1, .format = GPU_RGBA16F, .blend = BLEND_OFF},
    {.name = "bloom_up", .textures = 1, .format = GPU_RGBA16F, .blend = BLEND_ADD},
    {.name = "finish", .textures = 2, .blend = BLEND_OFF},
};
enum { NAME_CAP = 24, LOG_CAP = 16384, MAX_CONSTANTS = 256, MAX_TIMINGS = 16 };

typedef struct { size_t bytes; bool indices; char name[NAME_CAP]; } BufferInfo;
typedef struct { uint32_t w, h, layers; GpuFormat format; bool target, levels; char name[NAME_CAP]; } TextureInfo;
typedef struct { const char *name; float ms; } Timing;

static struct {
    bool open, sealed, in_frame, in_pass, had_pass;
    bool measures, had_first;                           // had_first: the uploads of this frame were timed
    float empty_ms;                                     // what sending nothing takes
    uint32_t timing_count;
    Timing timings[MAX_TIMINGS];
    GpuBackend backend;
    bool   lost, loses;                                 // loses: gpu_lose
    size_t texture_bytes, texture_limit;                // limit 0 = none
    uint32_t wanted_w, wanted_h;                        // of the next frame, when there is no window
    uint32_t frame_w, frame_h;                          // of the current or the last frame
    GpuPass pass;                                       // the current one
    uint32_t buffer_count, texture_count, pool_count, pipeline_count, draws;
    BufferInfo buffers[MAX_BUFFERS + 1];                // entry 0 stays empty
    TextureInfo textures[ALL_TEXTURES + 1];             // first those of gpu_texture, after MAX_TEXTURES those of the pools
    const PipelineInfo *pipelines[MAX_PIPELINES + 1];
    size_t log_length;
    char log[LOG_CAP];
} g;
static char error[256];                                 // outlives gpu_shutdown, so a failed gpu_init can be explained
static bool missing;

void gpu_fail(const char *format, ...) {
    va_list args;
    va_start(args, format);
    vsnprintf(error, sizeof error, format, args);
    va_end(args);
}

const char *gpu_error(void) { return error; }

__attribute__((format(printf, 1, 2))) static void record(const char *format, ...) {
    if (g.backend != GPU_NULL) return;
    va_list args;
    va_start(args, format);
    int n = vsnprintf(g.log + g.log_length, LOG_CAP - g.log_length, format, args);
    va_end(args);
    if (n > 0 && (size_t)n < LOG_CAP - g.log_length) g.log_length += (size_t)n;
    else g.log[g.log_length] = 0;                       // full: drop what does not fit
}

const char *gpu_null_log(void) { return g.log; }

// ---- loading ----
bool gpu_init(GpuBackend backend, void *window, const char *shader_folder) {
    assert(!g.open && "gpu_init twice");
    assert((backend == GPU_SDL3) == (window != NULL));
    memset(&g, 0, sizeof g);
    error[0] = 0;
    missing = false;
    g.backend = backend;
    g.wanted_w = 1280;
    g.wanted_h = 720;
    g.open = backend == GPU_NULL || sdl_init(window, shader_folder, &missing);
    return g.open;
}

void gpu_shutdown(void) {
    if (g.open && g.backend != GPU_NULL) sdl_shutdown();
    memset(&g, 0, sizeof g);
}

const char *gpu_device_name(void) { return g.open && g.backend != GPU_NULL ? sdl_device_name() : "none"; }
const char *gpu_driver_name(void) { return g.open && g.backend != GPU_NULL ? sdl_driver_name() : ""; }
bool gpu_missing(void) { return missing; }
bool gpu_lost(void) { return g.lost || g.loses; }
void gpu_lose(bool lost) { g.loses = lost; }

static void check_loading(void) {
    assert(g.open && !g.in_frame);
    assert(!g.sealed && "buffers, textures and pipelines are made while loading (PRD R6)");
}

static const char *format_name(GpuFormat f) {
    switch (f) {
    case GPU_RGBA8:      return "RGBA8";
    case GPU_R8:         return "R8";
    case GPU_RGBA8_SRGB: return "sRGB";
    case GPU_BC7_SRGB:   return "BC7";
    case GPU_RGBA16F:    return "RGBA16F";
    case GPU_D32F:       return "D32F";
    }
    return "?";
}

static uint32_t texel_bytes(GpuFormat f) { return f == GPU_R8 ? 1 : f == GPU_RGBA16F ? 8 : 4; }

static bool known_texture(uint32_t id) {
    return (id > 0 && id <= g.texture_count) || (id > MAX_TEXTURES && id <= MAX_TEXTURES + g.pool_count);
}

// Down to the level where the shorter side has one texel: SDL 3.4 shrinks a side of one texel to zero, which Vulkan forbids.
static uint32_t level_count(const TextureInfo *t) {
    uint32_t n = 1;
    for (uint32_t side = t->w < t->h ? t->w : t->h; t->levels && side > 1; side >>= 1) n++;
    return n;
}

// Makes the texture that `now` describes in the place of the one that is there. False: that one stays.
static size_t texture_bytes(const TextureInfo *t) {        // of the full size
    return (size_t)t->w * t->h * t->layers * texel_bytes(t->format) / (t->format == GPU_BC7_SRGB ? 4 : 1);
}
static bool make_texture(uint32_t id, const TextureInfo *now) {
    const size_t was = texture_bytes(&g.textures[id]), bytes = texture_bytes(now);
    if (g.texture_limit && g.texture_bytes - was + bytes > g.texture_limit) {
        gpu_fail("%s: no memory for %ux%u, the limit of gpu_memory_limit is reached", now->name, now->w, now->h);
        return false;
    }
    if (g.backend != GPU_NULL && !sdl_texture(id, now->w, now->h, now->layers, level_count(now), now->format, now->target, now->name)) return false;
    g.texture_bytes += bytes - was;
    g.textures[id] = *now;
    return true;
}

void gpu_memory_limit(size_t bytes) { g.texture_limit = bytes; }

static GpuBuffer make_buffer(size_t bytes, bool indices, const char *name) {
    check_loading();
    assert(bytes > 0 && bytes % 4 == 0 && bytes <= UINT32_MAX);
    if (g.buffer_count == MAX_BUFFERS) {
        gpu_fail("no room for buffer %s, the limit is %d", name, MAX_BUFFERS);
        return (GpuBuffer){0};
    }
    uint32_t id = g.buffer_count + 1;
    if (g.backend != GPU_NULL && !sdl_buffer(id, bytes, indices, name)) return (GpuBuffer){0};
    g.buffer_count = id;
    g.buffers[id].bytes = bytes;
    g.buffers[id].indices = indices;
    snprintf(g.buffers[id].name, NAME_CAP, "%s", name);
    record("buffer %s, %zu bytes%s\n", name, bytes, indices ? " of indices" : "");
    return (GpuBuffer){id};
}

bool gpu_resize_buffer(GpuBuffer b, size_t bytes) {
    assert(g.open && !g.in_frame && b.id > 0 && b.id <= g.buffer_count && bytes > 0 && bytes % 4 == 0);
    BufferInfo *info = &g.buffers[b.id];
    if (info->bytes == bytes) return true;
    if (bytes > UINT32_MAX) { gpu_fail("%s: %zu bytes are too many for one buffer", info->name, bytes); return false; }
    if (g.backend != GPU_NULL && !sdl_buffer(b.id, bytes, info->indices, info->name)) return false;
    info->bytes = bytes;
    record("resize %s to %zu bytes\n", info->name, bytes);
    return true;
}

GpuBuffer gpu_buffer(size_t bytes, const char *name) { return make_buffer(bytes, false, name); }
GpuBuffer gpu_index_buffer(size_t bytes, const char *name) { return make_buffer(bytes, true, name); }

GpuTexture gpu_texture(uint32_t w, uint32_t h, uint32_t layers, GpuFormat format, bool target, const char *name) {
    check_loading();
    assert(w > 0 && h > 0 && layers > 0);
    assert((!target || format == GPU_RGBA8 || format == GPU_RGBA16F || format == GPU_D32F) && "no pipeline draws into this format");
    assert((target || format != GPU_D32F) && "depth cannot be uploaded");
    if (g.texture_count == MAX_TEXTURES) {
        gpu_fail("no room for texture %s, the limit is %d", name, MAX_TEXTURES);
        return (GpuTexture){0};
    }
    uint32_t id = g.texture_count + 1;
    TextureInfo info = {.w = w, .h = h, .layers = layers, .format = format, .target = target};
    snprintf(info.name, NAME_CAP, "%s", name);
    if (!make_texture(id, &info)) return (GpuTexture){0};
    g.texture_count = id;
    record("texture %s, %ux%ux%u %s%s\n", name, w, h, layers, format_name(format), target ? ", target" : "");
    return (GpuTexture){id};
}

GpuTexture gpu_texture_pool(uint32_t count, GpuFormat format, const char *name) {
    check_loading();
    assert(count > 0 && (format == GPU_RGBA8 || format == GPU_RGBA8_SRGB || format == GPU_R8));
    if (count > MAX_POOL - g.pool_count) {
        gpu_fail("no room for %u textures %s, the pools together hold %d", count, name, MAX_POOL);
        return (GpuTexture){0};
    }
    uint32_t first = MAX_TEXTURES + g.pool_count + 1;
    for (uint32_t id = first; id < first + count; id++) {
        TextureInfo info = {.w = 1, .h = 1, .layers = 1, .format = format, .levels = true};
        snprintf(info.name, NAME_CAP, "%s", name);
        if (!make_texture(id, &info)) return (GpuTexture){0};
        g.pool_count++;
    }
    record("pool of %u textures %s, %s\n", count, name, format_name(format));
    return (GpuTexture){first};
}

static bool resize(uint32_t id, const TextureInfo *info) {
    const TextureInfo *old = &g.textures[id];
    if (info->w == old->w && info->h == old->h && info->format == old->format && info->layers == old->layers && info->levels == old->levels) return true;
    if (!make_texture(id, info)) return false;
    record("resize %s to %ux%u%s", info->name, info->w, info->h, info->format == GPU_BC7_SRGB ? ", BC7" : "");
    if (info->layers > 1) record(", %u layers", info->layers);
    record("\n");
    return true;
}

bool gpu_resize(GpuTexture t, uint32_t w, uint32_t h) { return gpu_resize_as(t, w, h, g.textures[t.id].format); }

bool gpu_resize_as(GpuTexture t, uint32_t w, uint32_t h, GpuFormat format) {
    assert(g.open && !g.in_frame && known_texture(t.id) && w > 0 && h > 0);
    TextureInfo info = g.textures[t.id];
    assert((format == info.format || (info.levels && (format == GPU_BC7_SRGB || format == GPU_RGBA8_SRGB))) && "only pool textures change what they hold");
    info.w = w, info.h = h, info.format = format;
    return resize(t.id, &info);
}

bool gpu_resize_sheet(GpuTexture t, uint32_t w, uint32_t h, uint32_t layers) {
    assert(g.open && !g.in_frame && t.id > MAX_TEXTURES && known_texture(t.id) && w > 0 && h > 0 && layers > 0);
    TextureInfo info = g.textures[t.id];
    info.w = w, info.h = h, info.layers = layers, info.levels = false;
    return resize(t.id, &info);
}

GpuPipeline gpu_pipeline(const char *name) {
    check_loading();
    const PipelineInfo *info = NULL;
    for (size_t i = 0; i < sizeof known_pipelines / sizeof *known_pipelines; i++)
        if (strcmp(known_pipelines[i].name, name) == 0) info = &known_pipelines[i];
    if (!info || g.pipeline_count == MAX_PIPELINES) {
        gpu_fail(info ? "no room for pipeline %s" : "pipeline %s is not listed in gpu.c", name);
        return (GpuPipeline){0};
    }
    uint32_t id = g.pipeline_count + 1;
    if (g.backend != GPU_NULL && !sdl_pipeline(id, info)) return (GpuPipeline){0};
    g.pipeline_count = id;
    g.pipelines[id] = info;
    record("pipeline %s\n", name);
    return (GpuPipeline){id};
}

void gpu_seal(void) {
    assert(g.open && !g.in_frame);
    g.sealed = true;
    record("seal\n");
}

uint32_t gpu_reload_shaders(void) {
    assert(g.open && !g.in_frame && "shaders are swapped between frames");
    if (g.backend == GPU_NULL) return 0;
    uint32_t swapped = 0;
    error[0] = 0;
    for (uint32_t id = 1; id <= g.pipeline_count; id++) swapped += sdl_reload(id, g.pipelines[id]);
    return swapped;
}

// ---- frames ----
// Everything that was recorded goes out by itself, and its time counts for `name`. NULL: it only has to be over before the next one starts.
static void take_time(const char *name) {
    const float ms = sdl_flush() - g.empty_ms;
    if (!name) return;
    uint32_t i = 0;
    while (i < g.timing_count && strcmp(g.timings[i].name, name) != 0) i++;
    if (i == MAX_TIMINGS) return;
    if (i == g.timing_count) g.timings[g.timing_count++] = (Timing){.name = name};
    g.timings[i].ms += ms > 0 ? ms : 0;
}

void gpu_frame_size(uint32_t w, uint32_t h) {
    assert(g.open && !g.in_frame && g.backend != GPU_SDL3 && w > 0 && h > 0);
    g.wanted_w = w;
    g.wanted_h = h;
}

void gpu_await(void) {
    assert(g.open && !g.in_frame);
    if (g.backend == GPU_SDL3) sdl_await();
}

bool gpu_begin(uint32_t *w, uint32_t *h) {
    assert(g.open && !g.in_frame);
    uint32_t width = g.wanted_w, height = g.wanted_h;
    g.lost = false;
    if (g.loses) { gpu_fail("gpu_lose was called"); return false; }
    if (g.backend != GPU_NULL && !sdl_begin(&width, &height, g.measures, &g.lost)) return false;
    g.frame_w = width;
    g.frame_h = height;
    if (w) *w = width;
    if (h) *h = height;
    g.in_frame = true;
    g.had_pass = g.had_first = false;
    g.draws = 0;
    if (g.measures) {                                      // the fastest of a few that hold nothing
        g.timing_count = 0, g.empty_ms = 1e9f;
        for (int i = 0; i < 4; i++) { const float ms = sdl_flush(); if (ms < g.empty_ms) g.empty_ms = ms; }
    }
    g.log_length = 0;
    record("begin %ux%u\n", width, height);
    return true;
}

static void check_upload(void) {
    assert(g.open);
    assert(!(g.in_frame && g.had_pass) && "uploads go between gpu_begin and the first pass, or between frames");
}

void gpu_upload(GpuBuffer dst, size_t offset, const void *src, size_t bytes) {
    check_upload();
    assert(dst.id > 0 && dst.id <= g.buffer_count);
    assert(offset % 4 == 0 && bytes % 4 == 0);
    assert(offset <= g.buffers[dst.id].bytes && bytes <= g.buffers[dst.id].bytes - offset);
    record("upload %s at %zu, %zu bytes\n", g.buffers[dst.id].name, offset, bytes);
    if (bytes > 0 && g.backend != GPU_NULL) sdl_upload(dst.id, offset, src, bytes);
}

void gpu_upload_texture(GpuTexture dst, uint32_t layer, uint32_t x, uint32_t y, uint32_t w, uint32_t h, const void *pixels) {
    check_upload();
    assert(known_texture(dst.id) && g.textures[dst.id].format != GPU_D32F && g.textures[dst.id].format != GPU_BC7_SRGB);
    const TextureInfo *t = &g.textures[dst.id];
    assert(layer < t->layers && x <= t->w && w <= t->w - x && y <= t->h && h <= t->h - y);
    record("upload %s layer %u, %ux%u at %u %u\n", t->name, layer, w, h, x, y);
    if (w > 0 && h > 0 && g.backend != GPU_NULL) sdl_upload_texture(dst.id, layer, x, y, w, h, texel_bytes(t->format), pixels);
}

void gpu_shrink(GpuTexture t) {
    check_upload();
    assert(known_texture(t.id) && g.textures[t.id].levels && g.textures[t.id].format != GPU_BC7_SRGB && "only pool textures have smaller levels, and packed ones bring theirs");
    record("shrink %s, %u levels\n", g.textures[t.id].name, level_count(&g.textures[t.id]));
    if (level_count(&g.textures[t.id]) > 1 && g.backend != GPU_NULL) sdl_shrink(t.id);
}

void gpu_upload_packed(GpuTexture t, const void *blocks) {
    check_upload();
    assert(known_texture(t.id) && g.textures[t.id].format == GPU_BC7_SRGB);
    const TextureInfo *info = &g.textures[t.id];
    record("upload %s packed, %u levels of %ux%u\n", info->name, level_count(info), info->w, info->h);
    const uint8_t *from = blocks;
    for (uint32_t level = 0, w = info->w, h = info->h; level < level_count(info); level++, w = w > 1 ? w / 2 : 1, h = h > 1 ? h / 2 : 1) {
        if (g.backend != GPU_NULL) sdl_upload_blocks(t.id, level, w, h, from);
        from += (size_t)((w + 3) / 4) * ((h + 3) / 4) * 16;
    }
}

void gpu_pass_begin(const GpuPass *pass) {
    assert(g.in_frame && !g.in_pass);
    const TextureInfo *color = &g.textures[pass->color.id], *depth = &g.textures[pass->depth.id];
    assert(pass->color.id <= g.texture_count && (pass->color.id == 0 || (color->target && color->format != GPU_D32F)));
    assert(pass->depth.id <= g.texture_count && (pass->depth.id == 0 || depth->format == GPU_D32F));
    assert(pass->depth_only ? pass->depth.id > 0 && pass->color.id == 0 : true);
    const TextureInfo *extra = &g.textures[pass->extra.id];
    assert(pass->extra.id <= g.texture_count && (pass->extra.id == 0 || (pass->color.id && extra->target && extra->format == GPU_RGBA8 && extra->w == color->w && extra->h == color->h)));
    const TextureInfo *size = pass->depth_only ? depth : color;
    uint32_t w = pass->depth_only || pass->color.id ? size->w : g.frame_w, h = pass->depth_only || pass->color.id ? size->h : g.frame_h;
    assert(pass->depth.id == 0 || (depth->w == w && depth->h == h && "colour and depth have one size"));
    assert(pass->w <= w && pass->h <= h && (pass->w == 0) == (pass->h == 0));
    g.in_pass = g.had_pass = true;
    g.pass = *pass;
    record("pass %s", pass->depth_only ? "nothing" : pass->color.id ? color->name : "window");
    if (pass->extra.id) record(" and %s", extra->name);
    if (pass->depth.id) record(" and %s", depth->name);
    if (pass->w) record(", %ux%u of it", pass->w, pass->h);
    if (pass->keep) record(", keep\n");
    else record(", clear %g %g %g %g\n", (double)pass->clear[0], (double)pass->clear[1], (double)pass->clear[2], (double)pass->clear[3]);
    if (g.measures && !g.had_first) g.had_first = true, take_time("uploads");
    if (g.backend != GPU_NULL) sdl_pass_begin(pass);
}

void gpu_draw(const GpuDraw *draw, const void *constants, size_t bytes) {
    assert(g.in_pass);
    assert(draw->pipe.id > 0 && draw->pipe.id <= g.pipeline_count);
    assert(bytes % 16 == 0 && bytes <= MAX_CONSTANTS);
    const PipelineInfo *info = g.pipelines[draw->pipe.id];
    for (uint32_t i = 0; i < GPU_BINDINGS; i++) {       // exactly what the shader binds, no more and no less
        assert(i < info->buffers ? draw->buffers[i].id > 0 && draw->buffers[i].id <= g.buffer_count : draw->buffers[i].id == 0);
        assert(i < info->textures ? known_texture(draw->textures[i].id) : draw->textures[i].id == 0);
        assert((draw->textures[i].id == 0 || (draw->textures[i].id != g.pass.color.id && draw->textures[i].id != g.pass.depth.id && draw->textures[i].id != g.pass.extra.id)) && "a texture cannot be drawn to and sampled at once");
        assert(draw->samplers[i] <= GPU_SHADOW && (draw->samplers[i] != GPU_SHADOW || g.textures[draw->textures[i].id].format == GPU_D32F));
    }
    assert(info->format == (g.pass.depth_only ? GPU_D32F : g.textures[g.pass.color.id].format) && "the pipeline was made for another target");
    assert((info->depth != DEPTH_NONE) == (g.pass.depth.id != 0) && "the pipeline and the pass disagree about depth");
    assert(info->extra == (g.pass.extra.id != 0) && "the pipeline and the pass disagree about a second colour");
    if (draw->indices.id) {
        assert(draw->indices.id <= g.buffer_count && g.buffers[draw->indices.id].indices && draw->vertex_count == 0);
        assert(((size_t)draw->first_index + draw->index_count) * 4 <= g.buffers[draw->indices.id].bytes);
    }
    g.draws++;
    if (draw->indices.id) record("draw %s, %u indices from %u, vertices from %d", info->name, draw->index_count, draw->first_index, (int)draw->first_vertex);
    else record("draw %s, %u vertices", info->name, draw->vertex_count);
    record(", instances %u to %u, constants %zu bytes", draw->first_instance, draw->first_instance + draw->instance_count, bytes);
    for (uint32_t i = 0; i < info->buffers; i++) record(" %s", g.buffers[draw->buffers[i].id].name);
    for (uint32_t i = 0; i < info->textures; i++) record(" %s", g.textures[draw->textures[i].id].name);
    record("\n");
    if (g.backend != GPU_NULL) sdl_draw(draw, info, constants, bytes);
}

void gpu_region(uint32_t x, uint32_t y, uint32_t w, uint32_t h) {
    assert(g.in_pass);
    const uint32_t id = g.pass.depth_only ? g.pass.depth.id : g.pass.color.id, all_w = id ? g.textures[id].w : g.frame_w, all_h = id ? g.textures[id].h : g.frame_h;
    assert(w > 0 && h > 0 && x <= all_w && w <= all_w - x && y <= all_h && h <= all_h - y);
    record("region %ux%u at %u %u\n", w, h, x, y);
    if (g.backend != GPU_NULL) sdl_region(x, y, w, h);
}

void gpu_pass_end(void) {
    assert(g.in_pass);
    g.in_pass = false;
    record("end pass\n");
    if (g.backend != GPU_NULL) sdl_pass_end();
    if (g.measures) take_time(g.pass.name ? g.pass.name : g.pass.color.id || g.pass.depth_only ? g.textures[g.pass.depth_only ? g.pass.depth.id : g.pass.color.id].name : "window");
}

void gpu_end(void) {
    assert(g.in_frame && !g.in_pass);
    g.in_frame = false;
    record("end\n");
    if (g.backend != GPU_NULL) g.lost = !sdl_end();
}

bool gpu_readback(GpuTexture src, void *dst, size_t bytes) {
    assert(g.open && !g.in_frame && (src.id == 0 || known_texture(src.id)));
    const TextureInfo *t = &g.textures[src.id];
    uint32_t w = src.id ? t->w : g.frame_w, h = src.id ? t->h : g.frame_h;
    assert(bytes == (size_t)w * h * texel_bytes(src.id ? t->format : GPU_RGBA8) && "the size of layer 0");
    if (g.backend == GPU_NULL || w == 0) {
        gpu_fail(w ? "the null backend has no pixels" : "no frame was drawn yet");
        return false;
    }
    return sdl_readback(src.id, w, h, dst, bytes);
}

void gpu_wait(void) {
    assert(g.open && !g.in_frame);
    if (g.backend != GPU_NULL) sdl_wait();
}

void gpu_measure(bool on) {
    assert(g.open && !g.in_frame);
    g.measures = on && g.backend != GPU_NULL;
    if (!g.measures) g.timing_count = 0;
}

uint32_t gpu_timings(const char **names, float *ms, uint32_t cap) {
    uint32_t n = g.timing_count < cap ? g.timing_count : cap;
    for (uint32_t i = 0; i < n; i++) names[i] = g.timings[i].name, ms[i] = g.timings[i].ms;
    return n;
}


uint32_t gpu_draw_count(void) { return g.draws; }
