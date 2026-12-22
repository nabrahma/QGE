// Proves the riskiest assumption behind module M5: SDL3 GPU can render without a window on lavapipe,
// read pixels back, and blend one instanced draw in instance order. C17, SDL 3.4.22, Vulkan backend.
// Validation messages go to stdout from the Vulkan layer, not through SDL's log. run.sh scans for them.
#include <SDL3/SDL.h>
#include <math.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#ifdef PLANT_BUG            // undeclared storage buffer: validation must report it
#define VS_STORAGE 0
#else
#define VS_STORAGE 1
#endif
enum { W = 256, H = 192, MAXQ = 1000 };
typedef struct { float x, y, w, h; uint32_t color, pad[3]; } Inst;
_Static_assert(sizeof(Inst) == 32, "matches quad.hlsl");
#define CHECK(c) do { if (!(c)) { fprintf(stderr, "FAIL line %d: %s | SDL: %s\n", __LINE__, #c, SDL_GetError()); exit(1); } } while (0)

static SDL_GPUDevice *dev;
static uint64_t fnv(const void *p, size_t n) { const uint8_t *b = p; uint64_t h = 14695981039346656037ull; while (n--) h = (h ^ *b++) * 1099511628211ull; return h; }
static int validation_messages;
static void SDLCALL on_log(void *u, int cat, SDL_LogPriority pr, const char *msg) {
    (void)u; if (cat == SDL_LOG_CATEGORY_GPU && pr >= SDL_LOG_PRIORITY_WARN) { validation_messages++; fprintf(stderr, "GPU log: %s\n", msg); }
}
static SDL_GPUShader *shader(const char *path, const char *entry, SDL_GPUShaderStage stage, int sbufs, int ubufs) {
    size_t n; void *code = SDL_LoadFile(path, &n); CHECK(code);
    SDL_GPUShader *s = SDL_CreateGPUShader(dev, &(SDL_GPUShaderCreateInfo){ .code = code, .code_size = n, .entrypoint = entry,
        .format = SDL_GPU_SHADERFORMAT_SPIRV, .stage = stage, .num_storage_buffers = (Uint32)sbufs, .num_uniform_buffers = (Uint32)ubufs });
    SDL_free(code); CHECK(s); return s;
}
static SDL_GPUTexture *target; static SDL_GPUGraphicsPipeline *pipe; static SDL_GPUBuffer *buf;
static SDL_GPUTransferBuffer *up, *down;

static void render(const Inst *q, uint32_t n, uint8_t *out) {
    void *p = SDL_MapGPUTransferBuffer(dev, up, true); CHECK(p); memcpy(p, q, n * sizeof *q); SDL_UnmapGPUTransferBuffer(dev, up);
    SDL_GPUCommandBuffer *cb = SDL_AcquireGPUCommandBuffer(dev); CHECK(cb);
    SDL_GPUCopyPass *cp = SDL_BeginGPUCopyPass(cb);
    if (n) SDL_UploadToGPUBuffer(cp, &(SDL_GPUTransferBufferLocation){ .transfer_buffer = up }, &(SDL_GPUBufferRegion){ .buffer = buf, .size = n * (Uint32)sizeof *q }, true);
    SDL_EndGPUCopyPass(cp);
    SDL_GPURenderPass *rp = SDL_BeginGPURenderPass(cb, &(SDL_GPUColorTargetInfo){ .texture = target, .clear_color = { 0.2f, 0.4f, 0.6f, 1.0f },
        .load_op = SDL_GPU_LOADOP_CLEAR, .store_op = SDL_GPU_STOREOP_STORE }, 1, NULL);
    if (n) {
        SDL_BindGPUGraphicsPipeline(rp, pipe);
        SDL_BindGPUVertexStorageBuffers(rp, 0, &buf, 1);
        SDL_PushGPUVertexUniformData(cb, 0, (float[4]){ 2.0f / W, 2.0f / H }, 16);
        SDL_DrawGPUPrimitives(rp, 4, n, 0, 0);
    }
    SDL_EndGPURenderPass(rp);
    cp = SDL_BeginGPUCopyPass(cb);
    SDL_DownloadFromGPUTexture(cp, &(SDL_GPUTextureRegion){ .texture = target, .w = W, .h = H, .d = 1 }, &(SDL_GPUTextureTransferInfo){ .transfer_buffer = down });
    SDL_EndGPUCopyPass(cp);
    SDL_GPUFence *f = SDL_SubmitGPUCommandBufferAndAcquireFence(cb); CHECK(f); CHECK(SDL_WaitForGPUFences(dev, true, &f, 1)); SDL_ReleaseGPUFence(dev, f);
    p = SDL_MapGPUTransferBuffer(dev, down, false); CHECK(p); memcpy(out, p, W * H * 4); SDL_UnmapGPUTransferBuffer(dev, down);
}
// Slow reference: painter's order on the CPU, stored at 8 bits after every layer as the target does.
static void reference(const Inst *q, uint32_t n, uint8_t *out) {
    for (int y = 0; y < H; y++) for (int x = 0; x < W; x++) {
        float d[4] = { 51, 102, 153, 255 };
        for (uint32_t i = 0; i < n; i++) {
            if (x < q[i].x || x >= q[i].x + q[i].w || y < q[i].y || y >= q[i].y + q[i].h) continue;
            float a = (float)(q[i].color >> 24) / 255.0f;
            for (int c = 0; c < 4; c++) { float s = c == 3 ? 255.0f : (float)((q[i].color >> (8 * c)) & 255); d[c] = floorf(s * a + d[c] * (1 - a) + 0.5f); }
        }
        for (int c = 0; c < 4; c++) out[(y * W + x) * 4 + c] = (uint8_t)d[c];
    }
}
int main(void) {
    static uint8_t a[W * H * 4], b[W * H * 4]; static Inst q[MAXQ];
    SDL_SetLogOutputFunction(on_log, NULL); SDL_SetLogPriority(SDL_LOG_CATEGORY_GPU, SDL_LOG_PRIORITY_INFO);
    CHECK(SDL_SetHint(SDL_HINT_VIDEO_DRIVER, "offscreen")); CHECK(SDL_Init(SDL_INIT_VIDEO));
    dev = SDL_CreateGPUDevice(SDL_GPU_SHADERFORMAT_SPIRV, true, "vulkan"); CHECK(dev);
    SDL_PropertiesID pr = SDL_GetGPUDeviceProperties(dev);
    printf("SDL %d.%d.%d, %s, %s\n", SDL_MAJOR_VERSION, SDL_MINOR_VERSION, SDL_MICRO_VERSION, SDL_GetGPUDeviceDriver(dev), SDL_GetStringProperty(pr, "SDL.gpu.device.name", "?"));
    target = SDL_CreateGPUTexture(dev, &(SDL_GPUTextureCreateInfo){ .type = SDL_GPU_TEXTURETYPE_2D, .format = SDL_GPU_TEXTUREFORMAT_R8G8B8A8_UNORM,
        .usage = SDL_GPU_TEXTUREUSAGE_COLOR_TARGET, .width = W, .height = H, .layer_count_or_depth = 1, .num_levels = 1 }); CHECK(target);
    buf = SDL_CreateGPUBuffer(dev, &(SDL_GPUBufferCreateInfo){ .usage = SDL_GPU_BUFFERUSAGE_GRAPHICS_STORAGE_READ, .size = sizeof q }); CHECK(buf);
    up = SDL_CreateGPUTransferBuffer(dev, &(SDL_GPUTransferBufferCreateInfo){ .usage = SDL_GPU_TRANSFERBUFFERUSAGE_UPLOAD, .size = sizeof q }); CHECK(up);
    down = SDL_CreateGPUTransferBuffer(dev, &(SDL_GPUTransferBufferCreateInfo){ .usage = SDL_GPU_TRANSFERBUFFERUSAGE_DOWNLOAD, .size = W * H * 4 }); CHECK(down);
    SDL_GPUShader *vs = shader("quad.vert.spv", "vs_main", SDL_GPU_SHADERSTAGE_VERTEX, VS_STORAGE, 1), *fs = shader("quad.frag.spv", "fs_main", SDL_GPU_SHADERSTAGE_FRAGMENT, 0, 0);
    SDL_GPUColorTargetDescription ct = { .format = SDL_GPU_TEXTUREFORMAT_R8G8B8A8_UNORM, .blend_state = { .enable_blend = true,
        .src_color_blendfactor = SDL_GPU_BLENDFACTOR_ONE, .dst_color_blendfactor = SDL_GPU_BLENDFACTOR_ONE_MINUS_SRC_ALPHA, .color_blend_op = SDL_GPU_BLENDOP_ADD,
        .src_alpha_blendfactor = SDL_GPU_BLENDFACTOR_ONE, .dst_alpha_blendfactor = SDL_GPU_BLENDFACTOR_ONE_MINUS_SRC_ALPHA, .alpha_blend_op = SDL_GPU_BLENDOP_ADD } };
    pipe = SDL_CreateGPUGraphicsPipeline(dev, &(SDL_GPUGraphicsPipelineCreateInfo){ .vertex_shader = vs, .fragment_shader = fs,
        .primitive_type = SDL_GPU_PRIMITIVETYPE_TRIANGLESTRIP, .target_info = { .color_target_descriptions = &ct, .num_color_targets = 1 } }); CHECK(pipe);

    render(q, 0, a);
    for (int i = 0; i < W * H; i++) CHECK(a[i*4] == 51 && a[i*4+1] == 102 && a[i*4+2] == 153 && a[i*4+3] == 255);
    puts("ok clear colour exact");

    uint32_t r = 12345;
#define RND(n) ((r = r * 1664525u + 1013904223u) >> 8) % (n)
    for (int i = 0; i < MAXQ; i++) { q[i].x = (float)(RND(W - 40)); q[i].y = (float)(RND(H - 40)); q[i].w = (float)(4 + RND(36)); q[i].h = (float)(4 + RND(36)); q[i].color = (RND(0x1000000u)) | 128u << 24; }
    render(q, MAXQ, a); reference(q, MAXQ, b);
    int mx = 0; for (int i = 0; i < W * H * 4; i++) { int d = abs(a[i] - b[i]); if (d > mx) mx = d; }
    printf("1000 half-transparent quads against the CPU reference: max difference %d of 255\n", mx); CHECK(mx <= 2);
    puts("ok one draw blends in instance order");

    uint64_t h = fnv(a, sizeof a);
    for (int i = 0; i < 100; i++) { render(q, MAXQ, b); CHECK(fnv(b, sizeof b) == h); }
    printf("ok 100 repeats, same hash %016llx\n", (unsigned long long)h);

    for (int i = 0; i < MAXQ / 2; i++) { Inst t = q[i]; q[i] = q[MAXQ - 1 - i]; q[MAXQ - 1 - i] = t; }
    render(q, MAXQ, b); CHECK(fnv(b, sizeof b) != h); puts("ok reversed order changes the image");
    CHECK(validation_messages == 0); puts("ok SDL logged no GPU warnings");
    SDL_ReleaseGPUShader(dev, vs); SDL_ReleaseGPUShader(dev, fs); SDL_ReleaseGPUGraphicsPipeline(dev, pipe); SDL_ReleaseGPUBuffer(dev, buf);
    SDL_ReleaseGPUTransferBuffer(dev, up); SDL_ReleaseGPUTransferBuffer(dev, down); SDL_ReleaseGPUTexture(dev, target); SDL_DestroyGPUDevice(dev); SDL_Quit();
    puts("ALL PASSED"); return 0;
}
