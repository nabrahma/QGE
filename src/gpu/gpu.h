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
typedef enum {
    GPU_RGBA8, GPU_R8,                                     // the numbers as they are stored
    GPU_BC7_SRGB,                                          // packed, for pool textures: 16 bytes for 4 by 4 texels, sRGB
    GPU_RGBA8_SRGB,                                        // the same bytes; the shader reads linear light
    GPU_RGBA16F,                                           // light brighter than 1
    GPU_D32F,                                              // depth, 0 near to 1 far; always a target
} GpuFormat;
typedef enum {
    GPU_SMOOTH,                                            // linear between texels and levels, clamped at the edge
    GPU_REPEAT,                                            // the same, repeated, and sharper on slanted ground
    GPU_NEAREST,                                           // whole texels, clamped: pixel art
    GPU_SHADOW,                                            // compares with a depth texture: SamplerComparisonState, 1 = not farther away
} GpuSampler;
typedef struct {
    const char *name;                                      // what gpu_timings calls it, a constant; NULL = by its target
    GpuTexture color;                                      // id 0 = the window
    float      clear[4];
    bool       keep;                                       // do not clear, neither colour nor depth
    GpuTexture depth;                                      // id 0 = none; cleared to 1
    GpuTexture extra;                                      // a second colour of the same size, SV_Target1, cleared to zeros; id 0 = none
    bool       depth_only;                                 // there is no colour target, not even the window
    uint32_t   w, h;                                       // draw into this part, from the top left corner; 0 = all of it. A clear always clears everything
} GpuPass;
typedef struct {
    GpuPipeline pipe;
    GpuBuffer   buffers[6];                                // read-only storage, bound to both stages in this order
    GpuTexture  textures[6];                               // sampled in the fragment stage
    uint32_t    vertex_count, instance_count, first_instance;
    uint8_t     samplers[6];                               // GpuSampler of each texture
    GpuBuffer   indices;                                   // from gpu_index_buffer; id 0 = none. Then vertex_count is not used and
    uint32_t    first_index, index_count;                  // SV_VertexID is the index plus first_vertex
    int32_t     first_vertex;
} GpuDraw;

bool        gpu_init(GpuBackend backend, void *window, const char *shader_folder);    // folder of the .spv files
void        gpu_shutdown(void);
const char *gpu_error(void);
GpuBuffer   gpu_buffer(size_t bytes, const char *name);
GpuBuffer   gpu_index_buffer(size_t bytes, const char *name);               // uint32_t
GpuTexture  gpu_texture(uint32_t w, uint32_t h, uint32_t layers, GpuFormat format, bool target, const char *name);
// Room for pictures that a project loads later: `count` textures with the ids first, first + 1, ... Each has one layer and
// smaller levels, and is 1x1 until gpu_resize gives it a size. After an upload gpu_shrink fills the smaller levels.
GpuTexture  gpu_texture_pool(uint32_t count, GpuFormat format, const char *name);
bool        gpu_resize(GpuTexture t, uint32_t w, uint32_t h);           // between frames, also later; its content is lost. False: no memory, and it stays as it was
bool        gpu_resize_as(GpuTexture t, uint32_t w, uint32_t h, GpuFormat format);     // the same, and it holds GPU_BC7_SRGB or the format of the pool from now on
bool        gpu_resize_sheet(GpuTexture t, uint32_t w, uint32_t h, uint32_t layers);   // the same, and it has so many layers and no smaller levels from now on
bool        gpu_resize_buffer(GpuBuffer b, size_t bytes);                         // between frames, also later; its content is lost. False: no memory, and it stays as it was
void        gpu_memory_limit(size_t bytes);            // of all textures together, for tests of what happens when there is no more; 0 = none
GpuPipeline gpu_pipeline(const char *name);                // a line of the table in gpu.c: its shader, what it binds, blending, depth
void        gpu_seal(void);                                // loading is over
uint32_t    gpu_reload_shaders(void);                      // development: new pipelines whose .spv changed, swapped now; a bad one keeps the old

// Waits until the graphics card has room for another frame. gpu_begin would wait too, but then the input of the frame has grown old:
// whoever calls this before looking at the mouse and the keys answers them a frame sooner. Without a window it does nothing.
void        gpu_await(void);
bool        gpu_begin(uint32_t *w, uint32_t *h);           // size of color.id 0; NULL if not wanted. false: nothing to draw to right now (minimised window), or gpu_lost
bool        gpu_lost(void);                                // the last gpu_begin or gpu_end failed, and not because the window is small: the driver was restarted or updated, or the card is gone. gpu_error says how.
                                                           // Once is no reason to end, but nothing brings a lost card back into this program
void        gpu_lose(bool lost);                           // for tests: as if the card were gone, or there again
bool        gpu_missing(void);                             // after a gpu_init that failed: this computer has no card with a driver for Vulkan, or none that can do enough
// Uploads: between gpu_begin and the first pass, or between frames (then each one is submitted by itself, so that is for
// loading a project, not for a running game). The rest of the target keeps its content.
void        gpu_upload(GpuBuffer dst, size_t offset, const void *src, size_t bytes);  // whole multiples of 4
void        gpu_upload_texture(GpuTexture dst, uint32_t layer, uint32_t x, uint32_t y, uint32_t w, uint32_t h, const void *pixels);
void        gpu_shrink(GpuTexture t);                      // like an upload: the smaller levels of a pool texture from the full size
void        gpu_upload_packed(GpuTexture t, const void *blocks);               // all levels of a GPU_BC7_SRGB texture, packed_bytes of them (base/base.h)
void        gpu_pass_begin(const GpuPass *pass);
void        gpu_draw(const GpuDraw *draw, const void *constants, size_t bytes);       // the same constants for both stages
void        gpu_region(uint32_t x, uint32_t y, uint32_t w, uint32_t h);              // inside a pass: the draws that follow fill only this part of its target
void        gpu_pass_end(void);
void        gpu_end(void);
bool        gpu_readback(GpuTexture src, void *dst, size_t bytes);                    // waits; tests and screenshots only. id 0 = the last frame, as the player saw it
void        gpu_wait(void);                                // between frames, until the GPU has finished everything: measurements
// SDL 3.4 has no timestamps, so this is done by hand: while measuring, each pass is sent alone and waited for. A frame then takes longer
// than it does otherwise, but one sees which part of it costs what. `ms` is what a pass takes beyond an empty one. Between frames.
void        gpu_measure(bool on);
uint32_t    gpu_timings(const char **names, float *ms, uint32_t cap);                 // of the last frame that was measured; passes with one name count together
uint32_t    gpu_draw_count(void);                          // draws since gpu_begin
void        gpu_frame_size(uint32_t w, uint32_t h);        // without a window: the size of color.id 0, 1280x720 until set
const char *gpu_device_name(void);
const char *gpu_driver_name(void);                         // with its version: "llvmpipe Mesa 25.0.7", "" when nobody knows
const char *gpu_null_log(void);                            // null backend: one line per call, of loading or of the current frame
#endif
