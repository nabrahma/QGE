// The thin render interface. No SDL or Vulkan type appears here.
// Load time: buffers, textures, pipelines. Later: upload, passes, draws. gpu_pipeline after gpu_seal asserts (PRD R6).
//
// A shader is one file, shaders/<name>.hlsl, with the entry points vs_main and fs_main. SDL fixes its SPIR-V sets:
//   vertex   set 0: buffers 0, 1, ...                                    set 1: binding 0, the constants
//   fragment set 2: textures 0, 1, ..., then the buffers after them      set 3: binding 0, the constants
// Every texture is a Texture2DArray whose SamplerState has the same binding. gpu.c lists the counts per pipeline.
#ifndef QGE_GPU_H
#define QGE_GPU_H
#include "base/base.h"

typedef struct { uint32_t id; } GpuBuffer;                 // id 0 = none
typedef struct { uint32_t id; } GpuTexture;
typedef struct { uint32_t id; } GpuPipeline;
typedef enum { GPU_NULL, GPU_SDL3, GPU_OFFSCREEN } GpuBackend;       // offscreen: SDL3 without a window
typedef enum { GPU_RGBA8, GPU_R8 } GpuFormat;                         // both linear, never sRGB
typedef struct { GpuTexture color; float clear[4]; bool keep; } GpuPass;   // color.id 0 = the window; keep: do not clear
typedef struct {
    GpuPipeline pipe;
    GpuBuffer   buffers[6];                                // read-only storage, bound to both stages in this order
    GpuTexture  textures[6];                               // sampled in the fragment stage, linear filter, clamped
    uint32_t    vertex_count, instance_count, first_instance;
} GpuDraw;

bool        gpu_init(GpuBackend backend, void *window, const char *shader_folder);    // folder of the .spv files
void        gpu_shutdown(void);
const char *gpu_error(void);
GpuBuffer   gpu_buffer(size_t bytes, const char *name);
GpuTexture  gpu_texture(uint32_t w, uint32_t h, uint32_t layers, GpuFormat format, bool target, const char *name);
void        gpu_resize(GpuTexture t, uint32_t w, uint32_t h);           // between frames, also later; its content is lost
GpuPipeline gpu_pipeline(const char *name);                // <name>.vert.spv and <name>.frag.spv, premultiplied blending
void        gpu_seal(void);                                // loading is over
uint32_t    gpu_reload_shaders(void);                      // development: new pipelines whose .spv changed, swapped now; a bad one keeps the old

bool        gpu_begin(uint32_t *w, uint32_t *h);           // size of color.id 0; NULL if not wanted. false: nothing to draw to right now (minimised window)
// Uploads: between gpu_begin and the first pass, and while loading also outside a frame. The rest of the target keeps its content.
void        gpu_upload(GpuBuffer dst, size_t offset, const void *src, size_t bytes);  // whole multiples of 4
void        gpu_upload_texture(GpuTexture dst, uint32_t layer, uint32_t x, uint32_t y, uint32_t w, uint32_t h, const void *pixels);
void        gpu_pass_begin(const GpuPass *pass);
void        gpu_draw(const GpuDraw *draw, const void *constants, size_t bytes);       // the same constants for both stages
void        gpu_pass_end(void);
void        gpu_end(void);
bool        gpu_readback(GpuTexture src, void *dst, size_t bytes);                    // waits; tests and screenshots only. id 0 = the last frame, as the player saw it
uint32_t    gpu_timings(const char **names, float *ms, uint32_t cap);                 // 0: SDL 3.4 has no timestamps
uint32_t    gpu_draw_count(void);                          // draws since gpu_begin
void        gpu_frame_size(uint32_t w, uint32_t h);        // without a window: the size of color.id 0, 1280x720 until set
const char *gpu_device_name(void);
const char *gpu_null_log(void);                            // null backend: one line per call, of loading or of the current frame
#endif
