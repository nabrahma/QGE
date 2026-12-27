// The SDL3 GPU backend, Vulkan only, with a window or without one. gpu.c has checked every argument already.
//
// "The window" (color.id 0) is always an RGBA8 texture of our own. gpu_end copies it to the swapchain, which SDL keeps in a
// linear format. So a screenshot is what the player saw, and frames are the same with and without a window.
#include "gpu/gpu_backend.h"
#include "platform/platform.h"
#include <SDL3/SDL.h>
#include <string.h>

enum {
    STAGING_BYTES = 8 << 20,        // one transfer buffer; SDL cycles it when it is full or a new frame starts
    FRAMES_IN_FLIGHT = 2,           // SDL's own limit with a window
};

typedef struct { SDL_GPUGraphicsPipeline *pipe; uint64_t hash; } Pipeline;   // hash of both .spv files

static struct {
    SDL_GPUDevice *device;
    SDL_Window *window;
    SDL_GPUSampler *samplers[GPU_SHADOW + 1];       // by GpuSampler
    SDL_GPUBuffer *buffers[MAX_BUFFERS + 1];
    SDL_GPUTexture *textures[ALL_TEXTURES + 1];     // 0 is the window's texture
    Pipeline pipelines[MAX_PIPELINES + 1];
    uint32_t frame_w, frame_h;                      // of textures[0]

    SDL_GPUTransferBuffer *staging, *download;
    size_t staged, download_bytes;

    SDL_GPUCommandBuffer *commands;                 // of the current frame, or of one upload while loading
    SDL_GPUCommandBuffer *last;                     // while measuring: holds the swapchain and is sent at the end, the parts go before it
    SDL_GPUCopyPass *copy;
    SDL_GPURenderPass *pass;
    SDL_GPUTexture *swapchain;
    bool in_frame;
    SDL_GPUFence *fences[FRAMES_IN_FLIGHT];         // offscreen only: there is no swapchain to wait for
    uint32_t frame;
    char folder[1024], device_name[128], driver_name[256];
} s;

static bool failed(const char *what) {
    gpu_fail("%s: %s", what, SDL_GetError());
    return false;
}

static SDL_PropertiesID named(const char *property, const char *name) {   // validation messages show these names
    SDL_PropertiesID properties = SDL_CreateProperties();
    SDL_SetStringProperty(properties, property, name);
    return properties;
}

// ---- loading ----
static SDL_GPUSampler *make_sampler(GpuSampler kind) {
    SDL_GPUFilter filter = kind == GPU_NEAREST ? SDL_GPU_FILTER_NEAREST : SDL_GPU_FILTER_LINEAR;
    SDL_GPUSamplerAddressMode edge = kind == GPU_REPEAT ? SDL_GPU_SAMPLERADDRESSMODE_REPEAT : SDL_GPU_SAMPLERADDRESSMODE_CLAMP_TO_EDGE;
    return SDL_CreateGPUSampler(s.device, &(SDL_GPUSamplerCreateInfo){
        .min_filter = filter, .mag_filter = filter, .address_mode_u = edge, .address_mode_v = edge, .address_mode_w = edge,
        .mipmap_mode = kind == GPU_NEAREST ? SDL_GPU_SAMPLERMIPMAPMODE_NEAREST : SDL_GPU_SAMPLERMIPMAPMODE_LINEAR,
        .max_lod = kind == GPU_SMOOTH || kind == GPU_REPEAT ? 16.0f : 0.0f,
        .enable_anisotropy = kind == GPU_REPEAT, .max_anisotropy = 4,
        .enable_compare = kind == GPU_SHADOW, .compare_op = SDL_GPU_COMPAREOP_LESS_OR_EQUAL});
}

static bool open_device(bool *missing) {
    if (!s.window && !SDL_WasInit(SDL_INIT_VIDEO)) SDL_SetHint(SDL_HINT_VIDEO_DRIVER, "offscreen");
    bool video = SDL_InitSubSystem(SDL_INIT_VIDEO);
    SDL_ResetHint(SDL_HINT_VIDEO_DRIVER);
    if (!video) return failed("SDL video");
    const char *layers = SDL_getenv("VK_INSTANCE_LAYERS");       // whoever asks for Vulkan's checks gets SDL's too
    s.device = SDL_CreateGPUDevice(SDL_GPU_SHADERFORMAT_SPIRV, layers && *layers, "vulkan");
    if (!s.device) return *missing = true, failed("no Vulkan device");
    // The default swapchain is linear 8-bit colour with vsync. Both always exist, so there is nothing to fall back to.
    if (s.window && !SDL_ClaimWindowForGPUDevice(s.device, s.window)) return failed("no swapchain for the window");
    bool samplers = true;
    for (int i = 0; i <= GPU_SHADOW; i++) samplers &= (s.samplers[i] = make_sampler((GpuSampler)i)) != NULL;
    s.staging = SDL_CreateGPUTransferBuffer(s.device, &(SDL_GPUTransferBufferCreateInfo){.usage = SDL_GPU_TRANSFERBUFFERUSAGE_UPLOAD, .size = STAGING_BYTES});
    return (samplers && s.staging) || failed("GPU memory");
}

bool sdl_init(void *window, const char *shader_folder, bool *missing) {
    memset(&s, 0, sizeof s);
    s.window = window;
    if (SDL_strlcpy(s.folder, shader_folder, sizeof s.folder) >= sizeof s.folder) {
        gpu_fail("the shader folder's path is too long");
        return false;
    }
    if (!open_device(missing)) {
        sdl_shutdown();
        return false;
    }
    const SDL_PropertiesID about = SDL_GetGPUDeviceProperties(s.device);
    SDL_strlcpy(s.device_name, SDL_GetStringProperty(about, SDL_PROP_GPU_DEVICE_NAME_STRING, "unknown"), sizeof s.device_name);
    SDL_snprintf(s.driver_name, sizeof s.driver_name, "%s %s", SDL_GetStringProperty(about, SDL_PROP_GPU_DEVICE_DRIVER_NAME_STRING, "unknown"),
                 SDL_GetStringProperty(about, SDL_PROP_GPU_DEVICE_DRIVER_INFO_STRING, SDL_GetStringProperty(about, SDL_PROP_GPU_DEVICE_DRIVER_VERSION_STRING, "")));
    return true;
}

void sdl_shutdown(void) {
    if (s.device) {
        SDL_WaitForGPUIdle(s.device);
        for (int i = 0; i < FRAMES_IN_FLIGHT; i++) SDL_ReleaseGPUFence(s.device, s.fences[i]);
        for (int i = 0; i <= MAX_PIPELINES; i++) SDL_ReleaseGPUGraphicsPipeline(s.device, s.pipelines[i].pipe);
        for (int i = 0; i <= ALL_TEXTURES; i++) SDL_ReleaseGPUTexture(s.device, s.textures[i]);
        for (int i = 0; i <= MAX_BUFFERS; i++) SDL_ReleaseGPUBuffer(s.device, s.buffers[i]);
        SDL_ReleaseGPUTransferBuffer(s.device, s.staging);
        SDL_ReleaseGPUTransferBuffer(s.device, s.download);
        for (int i = 0; i <= GPU_SHADOW; i++) SDL_ReleaseGPUSampler(s.device, s.samplers[i]);
        if (s.window) SDL_ReleaseWindowFromGPUDevice(s.device, s.window);
        SDL_DestroyGPUDevice(s.device);
    }
    SDL_QuitSubSystem(SDL_INIT_VIDEO);
    memset(&s, 0, sizeof s);
}

const char *sdl_device_name(void) { return s.device_name; }
const char *sdl_driver_name(void) { return s.driver_name; }

bool sdl_buffer(uint32_t id, size_t bytes, bool indices, const char *name) {
    SDL_PropertiesID properties = named(SDL_PROP_GPU_BUFFER_CREATE_NAME_STRING, name);
    SDL_GPUBuffer *made = SDL_CreateGPUBuffer(s.device, &(SDL_GPUBufferCreateInfo){
        .usage = indices ? SDL_GPU_BUFFERUSAGE_INDEX : SDL_GPU_BUFFERUSAGE_GRAPHICS_STORAGE_READ, .size = (Uint32)bytes, .props = properties});
    SDL_DestroyProperties(properties);
    if (!made) return failed(name);
    SDL_ReleaseGPUBuffer(s.device, s.buffers[id]);          // as with a texture
    s.buffers[id] = made;
    return true;
}

static SDL_GPUTextureFormat sdl_format(GpuFormat f) {
    switch (f) {
    case GPU_RGBA8:      return SDL_GPU_TEXTUREFORMAT_R8G8B8A8_UNORM;
    case GPU_R8:         return SDL_GPU_TEXTUREFORMAT_R8_UNORM;
    case GPU_RGBA8_SRGB: return SDL_GPU_TEXTUREFORMAT_R8G8B8A8_UNORM_SRGB;
    case GPU_BC7_SRGB:   return SDL_GPU_TEXTUREFORMAT_BC7_RGBA_UNORM_SRGB;
    case GPU_RGBA16F:    return SDL_GPU_TEXTUREFORMAT_R16G16B16A16_FLOAT;
    case GPU_D32F:       return SDL_GPU_TEXTUREFORMAT_D32_FLOAT;
    }
    return SDL_GPU_TEXTUREFORMAT_INVALID;
}

bool sdl_texture(uint32_t id, uint32_t w, uint32_t h, uint32_t layers, uint32_t levels, GpuFormat format, bool target, const char *name) {
    SDL_PropertiesID properties = named(SDL_PROP_GPU_TEXTURE_CREATE_NAME_STRING, name);
    SDL_GPUTextureUsageFlags usage = SDL_GPU_TEXTUREUSAGE_SAMPLER;
    if (format == GPU_D32F) usage |= SDL_GPU_TEXTUREUSAGE_DEPTH_STENCIL_TARGET;
    else if (target || (levels > 1 && format != GPU_BC7_SRGB)) usage |= SDL_GPU_TEXTUREUSAGE_COLOR_TARGET;     // SDL draws the smaller levels
    SDL_GPUTexture *made = SDL_CreateGPUTexture(s.device, &(SDL_GPUTextureCreateInfo){
        .type = SDL_GPU_TEXTURETYPE_2D_ARRAY,
        .format = sdl_format(format), .usage = usage, .width = w, .height = h, .layer_count_or_depth = layers, .num_levels = levels, .props = properties});
    SDL_DestroyProperties(properties);
    if (!made) return failed(name);
    SDL_ReleaseGPUTexture(s.device, s.textures[id]);    // SDL waits until no frame uses it
    s.textures[id] = made;
    return true;
}

// ---- pipelines ----
// Drivers crash on broken SPIR-V. The build runs spirv-val on every file; this catches the rest: a file that is half written,
// or not a shader at all. The words must form whole instructions, and one of them must be the entry point.
static bool spirv_complete(const uint32_t *words, size_t bytes, uint32_t stage, const char *entry) {
    size_t count = bytes / 4, entry_words = strlen(entry) / 4 + 1;
    if (bytes % 4 != 0 || count < 5 || words[0] != 0x07230203u) return false;
    bool found = false;
    for (size_t at = 5; at < count;) {
        size_t length = words[at] >> 16;
        if (length == 0 || length > count - at) return false;
        bool entry_point = (words[at] & 0xFFFF) == 15 && length >= 3 + entry_words && words[at + 1] == stage;   // OpEntryPoint stage id name
        found |= entry_point && strncmp((const char *)&words[at + 3], entry, entry_words * 4) == 0;
        at += length;
    }
    return found;
}

typedef struct { void *code; size_t bytes; char path[1100]; } ShaderFile;

static bool load_shader(ShaderFile *file, const char *name, const char *extension, uint32_t stage, const char *entry) {
    SDL_snprintf(file->path, sizeof file->path, "%s/%s.%s.spv", s.folder, name, extension);
    int64_t bytes = plat_file_size(file->path);              // next to the program, or packed into it
    file->bytes = bytes > 0 ? (size_t)bytes : 0;
    file->code = SDL_malloc(file->bytes + 1);
    if (!file->code || bytes < 0 || plat_read_file(file->path, file->code, file->bytes) != bytes) {
        gpu_fail("shader: %s", plat_error());
        return false;
    }
    if (spirv_complete(file->code, file->bytes, stage, entry)) return true;
    gpu_fail("%s is not a complete SPIR-V shader with the entry point %s", file->path, entry);
    return false;
}

static SDL_GPUShader *make_shader(const ShaderFile *file, const PipelineInfo *info, SDL_GPUShaderStage stage, const char *entry) {
    SDL_GPUShader *shader = SDL_CreateGPUShader(s.device, &(SDL_GPUShaderCreateInfo){
        .code = file->code, .code_size = file->bytes, .entrypoint = entry, .format = SDL_GPU_SHADERFORMAT_SPIRV, .stage = stage,
        .num_samplers = stage == SDL_GPU_SHADERSTAGE_FRAGMENT ? info->textures : 0, .num_storage_buffers = info->buffers, .num_uniform_buffers = 1});
    if (!shader) failed(file->path);
    return shader;
}

static SDL_GPUGraphicsPipeline *make_pipeline(const ShaderFile *vertex, const ShaderFile *fragment, const PipelineInfo *info) {
    SDL_GPUShader *vs = make_shader(vertex, info, SDL_GPU_SHADERSTAGE_VERTEX, "vs_main");
    SDL_GPUShader *fs = make_shader(fragment, info, SDL_GPU_SHADERSTAGE_FRAGMENT, "fs_main");
    SDL_GPUGraphicsPipeline *pipe = NULL;
    if (vs && fs) {
        bool color = info->format != GPU_D32F, depth = info->depth != DEPTH_NONE;
        const bool times = info->blend == BLEND_TIMES;
        SDL_GPUBlendFactor front = times ? SDL_GPU_BLENDFACTOR_ZERO : SDL_GPU_BLENDFACTOR_ONE;
        SDL_GPUBlendFactor behind = times ? SDL_GPU_BLENDFACTOR_SRC_COLOR : info->blend == BLEND_ADD ? SDL_GPU_BLENDFACTOR_ONE : SDL_GPU_BLENDFACTOR_ONE_MINUS_SRC_ALPHA;
        SDL_GPUBlendFactor behind_alpha = times ? SDL_GPU_BLENDFACTOR_ONE : behind;             // how solid the picture is stays as it was
        SDL_GPUColorTargetDescription targets[2] = {{.format = color ? sdl_format(info->format) : SDL_GPU_TEXTUREFORMAT_INVALID,
            .blend_state = {.enable_blend = info->blend == BLEND_OVER || info->blend == BLEND_ADD || times, .enable_color_write_mask = info->blend == BLEND_HIDDEN,
                            .src_color_blendfactor = front, .dst_color_blendfactor = behind, .color_blend_op = SDL_GPU_BLENDOP_ADD,
                            .src_alpha_blendfactor = front, .dst_alpha_blendfactor = behind_alpha, .alpha_blend_op = SDL_GPU_BLENDOP_ADD}},
            {.format = sdl_format(GPU_RGBA8)}};
        pipe = SDL_CreateGPUGraphicsPipeline(s.device, &(SDL_GPUGraphicsPipelineCreateInfo){.vertex_shader = vs, .fragment_shader = fs,
            .primitive_type = info->triangles ? SDL_GPU_PRIMITIVETYPE_TRIANGLELIST : SDL_GPU_PRIMITIVETYPE_TRIANGLESTRIP,
            .rasterizer_state = {.cull_mode = info->cull ? SDL_GPU_CULLMODE_BACK : SDL_GPU_CULLMODE_NONE, .front_face = SDL_GPU_FRONTFACE_COUNTER_CLOCKWISE,
                                 .enable_depth_clip = true},
            .depth_stencil_state = {.compare_op = info->depth == DEPTH_SET ? SDL_GPU_COMPAREOP_ALWAYS : SDL_GPU_COMPAREOP_LESS_OR_EQUAL, .enable_depth_test = depth, .enable_depth_write = info->depth >= DEPTH_WRITE},
            .target_info = {.color_target_descriptions = targets, .num_color_targets = color ? 1 + info->extra : 0,
                            .depth_stencil_format = depth ? SDL_GPU_TEXTUREFORMAT_D32_FLOAT : SDL_GPU_TEXTUREFORMAT_INVALID, .has_depth_stencil_target = depth}});
        if (!pipe) failed(info->name);
    }
    SDL_ReleaseGPUShader(s.device, vs);
    SDL_ReleaseGPUShader(s.device, fs);
    return pipe;
}

bool sdl_reload(uint32_t id, const PipelineInfo *info) {
    ShaderFile vertex = {0}, fragment = {0};
    Pipeline made = {0};
    const char *shader = info->shader ? info->shader : info->name;
    if (load_shader(&vertex, shader, "vert", 0, "vs_main") && load_shader(&fragment, shader, "frag", 4, "fs_main")) {
        made.hash = hash_bytes(hash_bytes(HASH_START, vertex.code, vertex.bytes), fragment.code, fragment.bytes);
        if (made.hash != s.pipelines[id].hash) made.pipe = make_pipeline(&vertex, &fragment, info);
    }
    SDL_free(vertex.code);
    SDL_free(fragment.code);
    if (!made.pipe) return false;
    SDL_ReleaseGPUGraphicsPipeline(s.device, s.pipelines[id].pipe);      // SDL frees it when no frame uses it any more
    s.pipelines[id] = made;
    return true;
}

bool sdl_pipeline(uint32_t id, const PipelineInfo *info) { return sdl_reload(id, info); }

// ---- uploads ----
static bool begin_copy(void) {
    if (!s.commands) s.commands = SDL_AcquireGPUCommandBuffer(s.device);
    if (s.commands && !s.copy) s.copy = SDL_BeginGPUCopyPass(s.commands);
    return s.copy || failed("upload");
}

static void end_copy(void) {
    if (s.copy) SDL_EndGPUCopyPass(s.copy);
    s.copy = NULL;
}

static void end_upload(void) {
    if (s.in_frame) return;                         // the frame submits it
    end_copy();
    if (s.commands && !SDL_SubmitGPUCommandBuffer(s.commands)) failed("upload");
    s.commands = NULL;
}

// Copies bytes into the staging buffer and returns their offset there. A full buffer is swapped for a fresh one by SDL.
static uint32_t stage(const void *src, size_t bytes) {
    size_t at = (s.staged + 15) & ~(size_t)15;
    if (at + bytes > STAGING_BYTES) at = 0;
    uint8_t *mapped = SDL_MapGPUTransferBuffer(s.device, s.staging, at == 0);
    if (mapped) memcpy(mapped + at, src, bytes);
    else failed("upload");
    SDL_UnmapGPUTransferBuffer(s.device, s.staging);
    s.staged = at + bytes;
    return (uint32_t)at;
}

void sdl_upload(uint32_t id, size_t offset, const void *src, size_t bytes) {
    if (!begin_copy()) return;
    for (size_t done = 0; done < bytes;) {
        size_t part = SDL_min(bytes - done, (size_t)STAGING_BYTES);
        uint32_t at = stage((const uint8_t *)src + done, part);
        // The target is not cycled: a fresh one would lose what this upload leaves alone. SDL orders the copy after the last frame.
        SDL_UploadToGPUBuffer(s.copy, &(SDL_GPUTransferBufferLocation){.transfer_buffer = s.staging, .offset = at},
                              &(SDL_GPUBufferRegion){.buffer = s.buffers[id], .offset = (Uint32)(offset + done), .size = (Uint32)part}, false);
        done += part;
    }
    end_upload();
}

void sdl_upload_texture(uint32_t id, uint32_t layer, uint32_t x, uint32_t y, uint32_t w, uint32_t h, uint32_t texel_bytes, const void *pixels) {
    if (!begin_copy()) return;
    size_t row = (size_t)w * texel_bytes;
    for (uint32_t done = 0; done < h;) {
        uint32_t rows = SDL_min(h - done, (uint32_t)(STAGING_BYTES / row));
        uint32_t at = stage((const uint8_t *)pixels + done * row, rows * row);
        SDL_UploadToGPUTexture(s.copy, &(SDL_GPUTextureTransferInfo){.transfer_buffer = s.staging, .offset = at},
                               &(SDL_GPUTextureRegion){.texture = s.textures[id], .layer = layer, .x = x, .y = y + done, .w = w, .h = rows, .d = 1}, false);
        done += rows;
    }
    end_upload();
}

void sdl_upload_blocks(uint32_t id, uint32_t level, uint32_t w, uint32_t h, const void *blocks) {
    if (!begin_copy()) return;
    const size_t row = (size_t)((w + 3) / 4) * 16;
    const uint32_t down = (h + 3) / 4;
    for (uint32_t done = 0; done < down;) {
        const uint32_t rows = SDL_min(down - done, (uint32_t)(STAGING_BYTES / row));
        const uint32_t at = stage((const uint8_t *)blocks + done * row, rows * row);
        SDL_UploadToGPUTexture(s.copy, &(SDL_GPUTextureTransferInfo){.transfer_buffer = s.staging, .offset = at},
                               &(SDL_GPUTextureRegion){.texture = s.textures[id], .mip_level = level, .y = done * 4, .w = w, .h = SDL_min(rows * 4, h - done * 4), .d = 1}, false);
        done += rows;
    }
    end_upload();
}

void sdl_shrink(uint32_t id) {
    if (!begin_copy()) return;                      // for the command buffer; SDL draws the levels between copy passes
    end_copy();
    SDL_GenerateMipmapsForGPUTexture(s.commands, s.textures[id]);
    end_upload();
}

// ---- frames ----
static bool frame_texture(uint32_t w, uint32_t h) {
    if (s.textures[0] && s.frame_w == w && s.frame_h == h) return true;
    if (!sdl_texture(0, w, h, 1, 1, GPU_RGBA8, true, "window")) return false;
    s.frame_w = w;
    s.frame_h = h;
    return true;
}

void sdl_await(void) { if (s.window) SDL_WaitForGPUSwapchain(s.device, s.window); }

bool sdl_begin(uint32_t *w, uint32_t *h, bool in_parts, bool *lost) {
    *lost = true;
    s.commands = SDL_AcquireGPUCommandBuffer(s.device);
    if (!s.commands) return failed("begin");
    if (s.window) {
        bool ok = SDL_WaitAndAcquireGPUSwapchainTexture(s.commands, s.window, &s.swapchain, w, h);
        if (!ok) failed("swapchain");
        if (!ok || !s.swapchain) {                  // minimised or hidden: not an error
            SDL_CancelGPUCommandBuffer(s.commands);
            s.commands = NULL;
            *lost = !ok;
            return false;
        }
    } else if (s.fences[s.frame % FRAMES_IN_FLIGHT]) {
        SDL_GPUFence **oldest = &s.fences[s.frame % FRAMES_IN_FLIGHT];
        SDL_WaitForGPUFences(s.device, true, oldest, 1);
        SDL_ReleaseGPUFence(s.device, *oldest);
        *oldest = NULL;
    }
    if (!frame_texture(*w, *h)) {
        SDL_SubmitGPUCommandBuffer(s.commands);     // a command buffer with a swapchain texture cannot be cancelled
        s.commands = NULL;
        return false;
    }
    if (in_parts && (s.last = s.commands, s.commands = SDL_AcquireGPUCommandBuffer(s.device)) == NULL) s.commands = s.last, s.last = NULL;
    *lost = false;
    s.in_frame = true;
    s.staged = STAGING_BYTES;                       // the first upload cycles the staging buffer
    return true;
}

float sdl_flush(void) {
    end_copy();
    if (!s.last) return 0;
    SDL_GPUCommandBuffer *next = SDL_AcquireGPUCommandBuffer(s.device);
    if (!next) return 0;                            // then it stays with the rest of the frame
    const uint64_t start = plat_now_ns();
    SDL_GPUFence *fence = SDL_SubmitGPUCommandBufferAndAcquireFence(s.commands);
    if (fence) SDL_WaitForGPUFences(s.device, true, &fence, 1);
    const uint64_t end = plat_now_ns();
    SDL_ReleaseGPUFence(s.device, fence);
    s.commands = next;
    return (float)(end - start) * 1e-6f;
}

void sdl_pass_begin(const GpuPass *pass) {
    end_copy();
    SDL_GPULoadOp load = pass->keep ? SDL_GPU_LOADOP_LOAD : SDL_GPU_LOADOP_CLEAR;
    SDL_GPUColorTargetInfo color[2] = {{.texture = s.textures[pass->color.id], .clear_color = {pass->clear[0], pass->clear[1], pass->clear[2], pass->clear[3]},
        .load_op = load, .store_op = SDL_GPU_STOREOP_STORE}, {.texture = s.textures[pass->extra.id], .load_op = load, .store_op = SDL_GPU_STOREOP_STORE}};
    SDL_GPUDepthStencilTargetInfo depth = {.texture = s.textures[pass->depth.id], .clear_depth = 1, .load_op = load, .store_op = SDL_GPU_STOREOP_STORE,
        .stencil_load_op = SDL_GPU_LOADOP_DONT_CARE, .stencil_store_op = SDL_GPU_STOREOP_DONT_CARE};
    s.pass = SDL_BeginGPURenderPass(s.commands, color, pass->depth_only ? 0 : pass->extra.id ? 2 : 1, pass->depth.id ? &depth : NULL);
    if (!s.pass) {
        failed("pass");
        return;
    }
    if (pass->w) sdl_region(0, 0, pass->w, pass->h);
}

void sdl_region(uint32_t x, uint32_t y, uint32_t w, uint32_t h) {
    if (!s.pass) return;
    SDL_SetGPUViewport(s.pass, &(SDL_GPUViewport){.x = (float)x, .y = (float)y, .w = (float)w, .h = (float)h, .max_depth = 1});
    SDL_SetGPUScissor(s.pass, &(SDL_Rect){.x = (int)x, .y = (int)y, .w = (int)w, .h = (int)h});
}

void sdl_draw(const GpuDraw *draw, const PipelineInfo *info, const void *constants, size_t bytes) {
    if (!s.pass) return;
    SDL_GPUBuffer *buffers[GPU_BINDINGS];
    SDL_GPUTextureSamplerBinding textures[GPU_BINDINGS];
    for (uint32_t i = 0; i < info->buffers; i++) buffers[i] = s.buffers[draw->buffers[i].id];
    for (uint32_t i = 0; i < info->textures; i++) textures[i] = (SDL_GPUTextureSamplerBinding){.texture = s.textures[draw->textures[i].id], .sampler = s.samplers[draw->samplers[i]]};
    SDL_BindGPUGraphicsPipeline(s.pass, s.pipelines[draw->pipe.id].pipe);
    if (info->buffers) {
        SDL_BindGPUVertexStorageBuffers(s.pass, 0, buffers, info->buffers);
        SDL_BindGPUFragmentStorageBuffers(s.pass, 0, buffers, info->buffers);
    }
    if (info->textures) SDL_BindGPUFragmentSamplers(s.pass, 0, textures, info->textures);
    if (bytes) {
        SDL_PushGPUVertexUniformData(s.commands, 0, constants, (Uint32)bytes);
        SDL_PushGPUFragmentUniformData(s.commands, 0, constants, (Uint32)bytes);
    }
    if (draw->indices.id) {
        SDL_BindGPUIndexBuffer(s.pass, &(SDL_GPUBufferBinding){.buffer = s.buffers[draw->indices.id]}, SDL_GPU_INDEXELEMENTSIZE_32BIT);
        SDL_DrawGPUIndexedPrimitives(s.pass, draw->index_count, draw->instance_count, draw->first_index, draw->first_vertex, draw->first_instance);
    } else {
        SDL_DrawGPUPrimitives(s.pass, draw->vertex_count, draw->instance_count, 0, draw->first_instance);
    }
}

void sdl_pass_end(void) {
    if (s.pass) SDL_EndGPURenderPass(s.pass);
    s.pass = NULL;
}

bool sdl_end(void) {
    end_copy();
    if (s.last) {
        SDL_SubmitGPUCommandBuffer(s.commands);
        s.commands = s.last, s.last = NULL;
    }
    bool ok;
    if (s.window) {
        SDL_BlitGPUTexture(s.commands, &(SDL_GPUBlitInfo){.source = {.texture = s.textures[0], .w = s.frame_w, .h = s.frame_h},
            .destination = {.texture = s.swapchain, .w = s.frame_w, .h = s.frame_h}, .load_op = SDL_GPU_LOADOP_DONT_CARE, .filter = SDL_GPU_FILTER_NEAREST});
        ok = SDL_SubmitGPUCommandBuffer(s.commands);
    } else {
        SDL_GPUFence *fence = SDL_SubmitGPUCommandBufferAndAcquireFence(s.commands);
        s.fences[s.frame % FRAMES_IN_FLIGHT] = fence;
        ok = fence != NULL;
    }
    if (!ok) failed("submit");
    s.commands = NULL;
    s.swapchain = NULL;
    s.in_frame = false;
    s.frame++;
    return ok;
}

void sdl_wait(void) { SDL_WaitForGPUIdle(s.device); }

bool sdl_readback(uint32_t id, uint32_t w, uint32_t h, void *dst, size_t bytes) {
    if (s.download_bytes < bytes) {
        SDL_ReleaseGPUTransferBuffer(s.device, s.download);
        s.download = SDL_CreateGPUTransferBuffer(s.device, &(SDL_GPUTransferBufferCreateInfo){.usage = SDL_GPU_TRANSFERBUFFERUSAGE_DOWNLOAD, .size = (Uint32)bytes});
        s.download_bytes = s.download ? bytes : 0;
    }
    SDL_GPUCommandBuffer *commands = s.download ? SDL_AcquireGPUCommandBuffer(s.device) : NULL;
    if (!commands) return failed("readback");
    SDL_GPUCopyPass *copy = SDL_BeginGPUCopyPass(commands);
    SDL_DownloadFromGPUTexture(copy, &(SDL_GPUTextureRegion){.texture = s.textures[id], .w = w, .h = h, .d = 1}, &(SDL_GPUTextureTransferInfo){.transfer_buffer = s.download});
    SDL_EndGPUCopyPass(copy);
    SDL_GPUFence *fence = SDL_SubmitGPUCommandBufferAndAcquireFence(commands);
    bool ok = fence && SDL_WaitForGPUFences(s.device, true, &fence, 1);
    SDL_ReleaseGPUFence(s.device, fence);
    const void *mapped = ok ? SDL_MapGPUTransferBuffer(s.device, s.download, false) : NULL;
    if (!mapped) return failed("readback");
    memcpy(dst, mapped, bytes);
    SDL_UnmapGPUTransferBuffer(s.device, s.download);
    return true;
}
