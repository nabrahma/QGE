// The checks, tables and order of calls that every backend shares, and the null backend: it draws nothing and writes one
// line of text per call, so a test can compare what a frame did without a GPU.
#include "gpu/gpu_backend.h"
#include <assert.h>
#include <stdarg.h>
#include <stdio.h>
#include <string.h>

// What each shader in shaders/ binds. SDL wants these counts before it sees the shader.
static const PipelineInfo known_pipelines[] = {
    {"desk", 5, 3},              // insts xforms clips curves bands, glyph bitmaps, glyph fields, sprites
    {"picture", 0, 1},
    {"test_quad", 1, 0},
    {"test_unbound", 0, 0},      // wrong on purpose: gpu_test.c gives it test_quad's shader to prove that validation is on
};
enum { NAME_CAP = 24, LOG_CAP = 16384, MAX_CONSTANTS = 256 };

typedef struct { size_t bytes; char name[NAME_CAP]; } BufferInfo;
typedef struct { uint32_t w, h, layers; GpuFormat format; bool target; char name[NAME_CAP]; } TextureInfo;

static struct {
    bool open, sealed, in_frame, in_pass, had_pass;
    GpuBackend backend;
    uint32_t wanted_w, wanted_h;                        // of the next frame, when there is no window
    uint32_t frame_w, frame_h;                          // of the current or the last frame
    uint32_t target;                                    // the texture the current pass draws to
    uint32_t buffer_count, texture_count, pipeline_count, draws;
    BufferInfo buffers[MAX_BUFFERS + 1];                // entry 0 stays empty
    TextureInfo textures[MAX_TEXTURES + 1];
    const PipelineInfo *pipelines[MAX_PIPELINES + 1];
    size_t log_length;
    char log[LOG_CAP];
} g;
static char error[256];                                 // outlives gpu_shutdown, so a failed gpu_init can be explained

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
    g.backend = backend;
    g.wanted_w = 1280;
    g.wanted_h = 720;
    g.open = backend == GPU_NULL || sdl_init(window, shader_folder);
    return g.open;
}

void gpu_shutdown(void) {
    if (g.open && g.backend != GPU_NULL) sdl_shutdown();
    memset(&g, 0, sizeof g);
}

const char *gpu_device_name(void) { return g.open && g.backend != GPU_NULL ? sdl_device_name() : "none"; }

static void check_loading(void) {
    assert(g.open && !g.in_frame);
    assert(!g.sealed && "buffers, textures and pipelines are made while loading (PRD R6)");
}

GpuBuffer gpu_buffer(size_t bytes, const char *name) {
    check_loading();
    assert(bytes > 0 && bytes % 4 == 0 && bytes <= UINT32_MAX);
    if (g.buffer_count == MAX_BUFFERS) {
        gpu_fail("no room for buffer %s, the limit is %d", name, MAX_BUFFERS);
        return (GpuBuffer){0};
    }
    uint32_t id = g.buffer_count + 1;
    if (g.backend != GPU_NULL && !sdl_buffer(id, bytes, name)) return (GpuBuffer){0};
    g.buffer_count = id;
    g.buffers[id].bytes = bytes;
    snprintf(g.buffers[id].name, NAME_CAP, "%s", name);
    record("buffer %s, %zu bytes\n", name, bytes);
    return (GpuBuffer){id};
}

GpuTexture gpu_texture(uint32_t w, uint32_t h, uint32_t layers, GpuFormat format, bool target, const char *name) {
    check_loading();
    assert(w > 0 && h > 0 && layers > 0);
    assert((!target || format == GPU_RGBA8) && "pipelines are built for RGBA8 targets");
    if (g.texture_count == MAX_TEXTURES) {
        gpu_fail("no room for texture %s, the limit is %d", name, MAX_TEXTURES);
        return (GpuTexture){0};
    }
    uint32_t id = g.texture_count + 1;
    if (g.backend != GPU_NULL && !sdl_texture(id, w, h, layers, format, target, name)) return (GpuTexture){0};
    g.texture_count = id;
    g.textures[id] = (TextureInfo){.w = w, .h = h, .layers = layers, .format = format, .target = target};
    snprintf(g.textures[id].name, NAME_CAP, "%s", name);
    record("texture %s, %ux%ux%u %s%s\n", name, w, h, layers, format == GPU_R8 ? "R8" : "RGBA8", target ? ", target" : "");
    return (GpuTexture){id};
}

void gpu_resize(GpuTexture t, uint32_t w, uint32_t h) {
    assert(g.open && !g.in_frame && t.id > 0 && t.id <= g.texture_count && w > 0 && h > 0);
    TextureInfo *info = &g.textures[t.id];
    if (info->w == w && info->h == h) return;
    info->w = w;
    info->h = h;
    record("resize %s to %ux%u\n", info->name, w, h);
    if (g.backend == GPU_NULL) return;
    sdl_release_texture(t.id);
    sdl_texture(t.id, w, h, info->layers, info->format, info->target, info->name);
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
void gpu_frame_size(uint32_t w, uint32_t h) {
    assert(g.open && !g.in_frame && g.backend != GPU_SDL3 && w > 0 && h > 0);
    g.wanted_w = w;
    g.wanted_h = h;
}

bool gpu_begin(uint32_t *w, uint32_t *h) {
    assert(g.open && !g.in_frame);
    uint32_t width = g.wanted_w, height = g.wanted_h;
    if (g.backend != GPU_NULL && !sdl_begin(&width, &height)) return false;
    g.frame_w = width;
    g.frame_h = height;
    if (w) *w = width;
    if (h) *h = height;
    g.in_frame = true;
    g.had_pass = false;
    g.draws = 0;
    g.log_length = 0;
    record("begin %ux%u\n", width, height);
    return true;
}

static void check_upload(void) {
    assert(g.open);
    assert((g.in_frame ? !g.had_pass : !g.sealed) && "uploads go between gpu_begin and the first pass, or into loading");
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
    assert(dst.id > 0 && dst.id <= g.texture_count);
    const TextureInfo *t = &g.textures[dst.id];
    assert(layer < t->layers && x <= t->w && w <= t->w - x && y <= t->h && h <= t->h - y);
    record("upload %s layer %u, %ux%u at %u %u\n", t->name, layer, w, h, x, y);
    if (w > 0 && h > 0 && g.backend != GPU_NULL) sdl_upload_texture(dst.id, layer, x, y, w, h, t->format == GPU_R8 ? 1 : 4, pixels);
}

void gpu_pass_begin(const GpuPass *pass) {
    assert(g.in_frame && !g.in_pass);
    assert(pass->color.id <= g.texture_count && (pass->color.id == 0 || g.textures[pass->color.id].target));
    g.in_pass = g.had_pass = true;
    g.target = pass->color.id;
    const char *name = g.target ? g.textures[g.target].name : "window";
    if (pass->keep) record("pass %s, keep\n", name);
    else record("pass %s, clear %g %g %g %g\n", name, (double)pass->clear[0], (double)pass->clear[1], (double)pass->clear[2], (double)pass->clear[3]);
    if (g.backend != GPU_NULL) sdl_pass_begin(pass);
}

void gpu_draw(const GpuDraw *draw, const void *constants, size_t bytes) {
    assert(g.in_pass);
    assert(draw->pipe.id > 0 && draw->pipe.id <= g.pipeline_count);
    assert(bytes % 16 == 0 && bytes <= MAX_CONSTANTS);
    const PipelineInfo *info = g.pipelines[draw->pipe.id];
    for (uint32_t i = 0; i < GPU_BINDINGS; i++) {       // exactly what the shader binds, no more and no less
        assert(i < info->buffers ? draw->buffers[i].id > 0 && draw->buffers[i].id <= g.buffer_count : draw->buffers[i].id == 0);
        assert(i < info->textures ? draw->textures[i].id > 0 && draw->textures[i].id <= g.texture_count : draw->textures[i].id == 0);
        assert((draw->textures[i].id == 0 || draw->textures[i].id != g.target) && "a texture cannot be drawn to and sampled at once");
    }
    g.draws++;
    record("draw %s, %u vertices, instances %u to %u, constants %zu bytes", info->name, draw->vertex_count, draw->first_instance,
           draw->first_instance + draw->instance_count, bytes);
    for (uint32_t i = 0; i < info->buffers; i++) record(" %s", g.buffers[draw->buffers[i].id].name);
    for (uint32_t i = 0; i < info->textures; i++) record(" %s", g.textures[draw->textures[i].id].name);
    record("\n");
    if (g.backend != GPU_NULL) sdl_draw(draw, info, constants, bytes);
}

void gpu_pass_end(void) {
    assert(g.in_pass);
    g.in_pass = false;
    record("end pass\n");
    if (g.backend != GPU_NULL) sdl_pass_end();
}

void gpu_end(void) {
    assert(g.in_frame && !g.in_pass);
    g.in_frame = false;
    record("end\n");
    if (g.backend != GPU_NULL) sdl_end();
}

bool gpu_readback(GpuTexture src, void *dst, size_t bytes) {
    assert(g.open && !g.in_frame && src.id <= g.texture_count);
    const TextureInfo *t = &g.textures[src.id];
    uint32_t w = src.id ? t->w : g.frame_w, h = src.id ? t->h : g.frame_h;
    assert(bytes == (size_t)w * h * (src.id && t->format == GPU_R8 ? 1 : 4) && "the size of layer 0");
    if (g.backend == GPU_NULL || w == 0) {
        gpu_fail(w ? "the null backend has no pixels" : "no frame was drawn yet");
        return false;
    }
    return sdl_readback(src.id, w, h, dst, bytes);
}

uint32_t gpu_timings(const char **names, float *ms, uint32_t cap) {
    (void)names, (void)ms, (void)cap;
    return 0;
}

uint32_t gpu_draw_count(void) { return g.draws; }
