// Private to src/gpu. gpu.c checks every argument, keeps the tables and records the null backend's log.
// gpu_sdl.c is the only file that talks to SDL. Ids start at 1 and index its tables.
#ifndef QGE_GPU_BACKEND_H
#define QGE_GPU_BACKEND_H
#include "gpu/gpu.h"

enum { GPU_BINDINGS = 6, MAX_BUFFERS = 32, MAX_TEXTURES = 32, MAX_PIPELINES = 48 };
enum { MAX_POOL = 1056, ALL_TEXTURES = MAX_TEXTURES + MAX_POOL };     // ids of pool textures come after those of gpu_texture

typedef enum {
    BLEND_OVER,                                      // premultiplied, over what is there
    BLEND_ADD,
    BLEND_OFF,                                       // replaces it
    BLEND_HIDDEN,                                    // leaves the picture alone and writes only depth
    BLEND_TIMES,                                     // what is there times this
} Blend;
typedef enum { DEPTH_NONE, DEPTH_TEST, DEPTH_WRITE, DEPTH_SET } Depth;       // none: the pass has no depth texture. Write also tests, set does not
typedef struct {
    const char *name;
    uint32_t    buffers, textures;                   // what the shader binds
    const char *shader;                              // <shader>.vert.spv and .frag.spv; NULL = the name
    GpuFormat   format;                              // of the target; GPU_D32F = a pass with depth_only
    Blend       blend;
    Depth       depth;
    bool        triangles;                           // three vertices each instead of a strip
    bool        cull;                                // back faces; the front is counterclockwise
    bool        extra;                               // writes SV_Target1 too, RGBA8: for passes with an extra target
} PipelineInfo;

void gpu_fail(const char *format, ...) __attribute__((format(printf, 1, 2)));     // sets gpu_error

bool     sdl_init(void *window, const char *shader_folder, bool *missing);        // window NULL = offscreen. missing: there is no card with Vulkan
void     sdl_shutdown(void);
const char *sdl_device_name(void);
const char *sdl_driver_name(void);
bool     sdl_buffer(uint32_t id, size_t bytes, bool indices, const char *name);              // in the place of the one that is there, as sdl_texture
// In the place of the one that is there, which is let go only when the new one exists. False: it stays.
bool     sdl_texture(uint32_t id, uint32_t w, uint32_t h, uint32_t layers, uint32_t levels, GpuFormat format, bool target, const char *name);
bool     sdl_pipeline(uint32_t id, const PipelineInfo *info);
bool     sdl_reload(uint32_t id, const PipelineInfo *info);                       // true if a new pipeline is in place
void     sdl_await(void);
bool     sdl_begin(uint32_t *w, uint32_t *h, bool in_parts, bool *lost);          // offscreen: reads them. in_parts: sdl_flush will be used. False: the window is small, or lost says that the card does not answer
float    sdl_flush(void);                                                         // sends what there is of the frame, waits for it, and says how long that took in ms
void     sdl_upload(uint32_t id, size_t offset, const void *src, size_t bytes);
void     sdl_upload_texture(uint32_t id, uint32_t layer, uint32_t x, uint32_t y, uint32_t w, uint32_t h, uint32_t texel_bytes, const void *pixels);
void     sdl_shrink(uint32_t id);
void     sdl_upload_blocks(uint32_t id, uint32_t level, uint32_t w, uint32_t h, const void *blocks);       // w, h: of the level
void     sdl_pass_begin(const GpuPass *pass);
void     sdl_draw(const GpuDraw *draw, const PipelineInfo *info, const void *constants, size_t bytes);
void     sdl_region(uint32_t x, uint32_t y, uint32_t w, uint32_t h);
void     sdl_pass_end(void);
bool     sdl_end(void);                                                           // false: the card did not take it
void     sdl_wait(void);
bool     sdl_readback(uint32_t id, uint32_t w, uint32_t h, void *dst, size_t bytes);
#endif
