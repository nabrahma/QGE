// The tests that need Vulkan run only with --gpu=1, and `./check full` fails if one of them reports itself skipped.
#include "gpu/gpu.h"
#include "base/test.h"
#include <SDL3/SDL.h>
#include <math.h>

#define SHADERS QGE_BUILD "/shaders"
#define RELOAD QGE_BUILD "/reload"

// ---- programmer mistakes ----
static GpuBuffer mistake_buffer;
static GpuPipeline mistake_pipeline;
static void late_pipeline(void) { gpu_pipeline("test_quad"); }
static void late_buffer(void) { gpu_buffer(16, "late"); }
static void upload_past_the_end(void) { gpu_upload(mistake_buffer, 16, "0123456789abcdef", 16); }
static void draw_without_its_buffer(void) { gpu_draw(&(GpuDraw){.pipe = mistake_pipeline, .vertex_count = 4, .instance_count = 1}, NULL, 0); }
static void second_frame(void) { uint32_t w, h; gpu_begin(&w, &h); }

TEST(gpu_mistakes_assert) {
    uint32_t w, h;
    CHECK(gpu_init(GPU_NULL, NULL, ""));
    mistake_buffer = gpu_buffer(16, "small");
    mistake_pipeline = gpu_pipeline("test_quad");
    gpu_seal();
    CHECK(test_asserts(late_pipeline));                  // PRD R6
    CHECK(test_asserts(late_buffer));
    CHECK(gpu_begin(&w, &h));
    CHECK(test_asserts(second_frame));
    CHECK(test_asserts(upload_past_the_end));
    gpu_pass_begin(&(GpuPass){0});
    CHECK(test_asserts(draw_without_its_buffer));
    gpu_pass_end();
    gpu_end();
    gpu_shutdown();
}

// ---- the null backend ----
TEST(gpu_null_logs_every_call) {
    uint32_t w, h, zero = 0;
    CHECK(gpu_init(GPU_NULL, NULL, ""));
    GpuBuffer quads = gpu_buffer(320, "quads");
    GpuTexture paper = gpu_texture(64, 32, 2, GPU_RGBA8, true, "paper"), glyphs = gpu_texture(8, 4, 1, GPU_R8, false, "glyphs");
    GpuPipeline pipe = gpu_pipeline("test_quad");
    gpu_upload(quads, 0, &zero, 4);
    gpu_seal();
    CHECK(strcmp(gpu_null_log(), "buffer quads, 320 bytes\n"
                                 "texture paper, 64x32x2 RGBA8, target\n"
                                 "texture glyphs, 8x4x1 R8\n"
                                 "pipeline test_quad\n"
                                 "upload quads at 0, 4 bytes\n"
                                 "seal\n") == 0);
    gpu_frame_size(640, 480);
    CHECK(gpu_begin(&w, &h) && w == 640 && h == 480);
    gpu_upload(quads, 32, &zero, 4);
    gpu_upload_texture(glyphs, 0, 1, 2, 2, 2, &zero);
    gpu_pass_begin(&(GpuPass){.clear = {0.25f, 0.5f, 1, 1}});
    float constants[4] = {0};
    gpu_draw(&(GpuDraw){.pipe = pipe, .buffers = {quads}, .vertex_count = 4, .instance_count = 7, .first_instance = 3}, constants, sizeof constants);
    gpu_pass_end();
    gpu_pass_begin(&(GpuPass){.color = paper, .keep = true});
    gpu_pass_end();
    CHECK_EQ(gpu_draw_count(), 1);
    gpu_end();
    CHECK(strcmp(gpu_null_log(), "begin 640x480\n"
                                 "upload quads at 32, 4 bytes\n"
                                 "upload glyphs layer 0, 2x2 at 1 2\n"
                                 "pass window, clear 0.25 0.5 1 1\n"
                                 "draw test_quad, 4 vertices, instances 3 to 10, constants 16 bytes quads\n"
                                 "end pass\n"
                                 "pass paper, keep\n"
                                 "end pass\n"
                                 "end\n") == 0);
    CHECK(gpu_begin(&w, &h));
    CHECK_EQ(gpu_draw_count(), 0);
    for (int i = 0; i < 2000; i++) gpu_upload(quads, 0, &zero, 4);     // more text than the log holds
    CHECK(strlen(gpu_null_log()) < 20000);
    gpu_end();
    CHECK_EQ(gpu_timings(NULL, NULL, 0), 0);
    CHECK(!gpu_readback(paper, (uint8_t[64 * 32 * 4]){0}, 64 * 32 * 4));
    gpu_shutdown();
}

TEST(gpu_full_tables_refuse) {
    CHECK(gpu_init(GPU_NULL, NULL, ""));
    CHECK_EQ(gpu_pipeline("no_such_shader").id, 0);
    CHECK(strstr(gpu_error(), "no_such_shader") != NULL);
    uint32_t buffers = 0, textures = 0;
    while (buffers < 1000 && gpu_buffer(16, "b").id) buffers++;
    while (textures < 1000 && gpu_texture(1, 1, 1, GPU_R8, false, "t").id) textures++;
    CHECK_EQ(buffers, 32);
    CHECK_EQ(textures, 32);
    CHECK(strstr(gpu_error(), "no room") != NULL);
    gpu_shutdown();
}

// ---- on a GPU ----
enum { W = 256, H = 192, QUADS = 1000, PIXELS = W * H * 4 };
typedef struct { float x, y, w, h; uint32_t color, pad[3]; } Quad;     // as in shaders/test_quad.hlsl

static uint8_t image[PIXELS], expected[PIXELS];
static Quad quads[QUADS];
static GpuBuffer quad_buffer;
static GpuPipeline quad_pipe;

static bool start(const char *folder) {
    if (!test_option("gpu", 0)) {
        printf("  skipped, needs --gpu=1\n");
        return false;
    }
    if (gpu_init(GPU_OFFSCREEN, NULL, folder)) {
        quad_buffer = gpu_buffer(sizeof quads, "quads");
        quad_pipe = gpu_pipeline("test_quad");
        if (quad_pipe.id) {
            gpu_frame_size(W, H);
            printf("  on %s\n", gpu_device_name());
            return true;
        }
    }
    printf("  skipped: %s\n", gpu_error());
    gpu_shutdown();
    return false;
}

static bool draw_quads(const Quad *q, uint32_t first, uint32_t count) {
    uint32_t w, h;
    if (!gpu_begin(&w, &h)) return false;
    if (count) gpu_upload(quad_buffer, first * sizeof *q, q, count * sizeof *q);
    gpu_pass_begin(&(GpuPass){.clear = {0.2f, 0.4f, 0.6f, 1}});
    float constants[4] = {2.0f / (float)w, 2.0f / (float)h};
    if (count) gpu_draw(&(GpuDraw){.pipe = quad_pipe, .buffers = {quad_buffer}, .vertex_count = 4, .instance_count = count, .first_instance = first}, constants, sizeof constants);
    gpu_pass_end();
    gpu_end();
    return true;
}

// Slow reference: painter's order, rounded to 8 bits after every layer as the target does.
static void reference(const Quad *q, uint32_t count, uint8_t *out) {
    for (int y = 0; y < H; y++) for (int x = 0; x < W; x++) {
        float d[4] = {51, 102, 153, 255};
        for (uint32_t i = 0; i < count; i++) {
            float px = (float)x, py = (float)y;
            if (px < q[i].x || px >= q[i].x + q[i].w || py < q[i].y || py >= q[i].y + q[i].h) continue;
            float a = (float)(q[i].color >> 24) / 255.0f;
            for (int c = 0; c < 4; c++) d[c] = floorf((c == 3 ? 255.0f : (float)(q[i].color >> (8 * c) & 255)) * a + d[c] * (1 - a) + 0.5f);
        }
        for (int c = 0; c < 4; c++) out[(y * W + x) * 4 + c] = (uint8_t)d[c];
    }
}

static int max_difference(const uint8_t *a, const uint8_t *b, size_t n) {
    int worst = 0;
    for (size_t i = 0; i < n; i++) worst = SDL_max(worst, abs(a[i] - b[i]));
    return worst;
}

static void random_quads(void) {
    Pcg32 r;
    pcg32_seed(&r, 5, 1);
    for (int i = 0; i < QUADS; i++)
        quads[i] = (Quad){(float)pcg32_below(&r, W - 40), (float)pcg32_below(&r, H - 40), (float)(4 + pcg32_below(&r, 36)), (float)(4 + pcg32_below(&r, 36)),
                          (pcg32_next(&r) & 0xFFFFFF) | 128u << 24, {0}};
}

TEST(gpu_clear_is_exact) {
    if (!start(SHADERS)) return;
    CHECK(draw_quads(NULL, 0, 0) && gpu_readback((GpuTexture){0}, image, PIXELS));
    int wrong = 0;
    for (int i = 0; i < W * H; i++) wrong += image[i * 4] != 51 || image[i * 4 + 1] != 102 || image[i * 4 + 2] != 153 || image[i * 4 + 3] != 255;
    CHECK_EQ(wrong, 0);
    gpu_shutdown();
}

TEST(gpu_quads_match_the_reference) {
    if (!start(SHADERS)) return;
    random_quads();
    reference(quads, QUADS, expected);
    CHECK(draw_quads(quads, 0, QUADS) && gpu_readback((GpuTexture){0}, image, PIXELS));
    int worst = max_difference(image, expected, PIXELS);
    printf("  largest difference %d of 255\n", worst);
    CHECK(worst <= 2);

    uint64_t hash = hash_bytes(HASH_START, image, PIXELS);
    int different = 0;
    for (int i = 0; i < 100; i++) {
        CHECK(draw_quads(quads, 0, QUADS) && gpu_readback((GpuTexture){0}, image, PIXELS));
        different += hash_bytes(HASH_START, image, PIXELS) != hash;
    }
    CHECK_EQ(different, 0);

    CHECK(draw_quads(quads + 300, 300, 200) && gpu_readback((GpuTexture){0}, image, PIXELS));     // first_instance
    reference(quads + 300, 200, expected);
    CHECK(max_difference(image, expected, PIXELS) <= 2);
    gpu_shutdown();
}

TEST(gpu_uploads_arrive_whole) {      // more than the staging buffer holds, in layers and pieces
    enum { SIDE = 1600, BYTES = SIDE * SIDE * 4 };
    if (!start(SHADERS)) return;
    GpuTexture big = gpu_texture(SIDE, SIDE, 1, GPU_RGBA8, false, "big"), small = gpu_texture(7, 5, 3, GPU_R8, false, "small");
    uint8_t *sent = malloc(BYTES), *got = malloc(BYTES);
    CHECK(big.id && small.id && sent && got);
    for (int i = 0; i < BYTES; i++) sent[i] = (uint8_t)((unsigned)i * 2654435761u >> 24);
    gpu_upload_texture(big, 0, 0, 0, SIDE, SIDE, sent);                     // while loading
    gpu_seal();
    CHECK(gpu_readback(big, got, BYTES) && memcmp(sent, got, BYTES) == 0);

    uint32_t w, h;
    uint8_t texels[35], back[35];
    memset(texels, 9, sizeof texels);
    CHECK(gpu_begin(&w, &h));                                               // in a frame, over what is there
    gpu_upload_texture(small, 0, 0, 0, 7, 5, texels);
    gpu_upload_texture(small, 2, 0, 0, 7, 5, sent);
    gpu_upload_texture(small, 0, 3, 1, 2, 2, (uint8_t[]){1, 2, 3, 4});
    gpu_upload_texture(big, 0, 0, 800, SIDE, 800, sent);
    gpu_end();
    texels[1 * 7 + 3] = 1, texels[1 * 7 + 4] = 2, texels[2 * 7 + 3] = 3, texels[2 * 7 + 4] = 4;
    CHECK(gpu_readback(small, back, sizeof back) && memcmp(texels, back, sizeof back) == 0);
    CHECK(gpu_readback(big, got, BYTES) && memcmp(sent, got, BYTES / 2) == 0 && memcmp(sent, got + BYTES / 2, BYTES / 2) == 0);
    free(sent);
    free(got);
    gpu_shutdown();
}

TEST(gpu_draws_into_its_own_textures) {      // how tests/shots.c takes pictures: no window, larger than the default frame
    enum { BIG_W = 3840, BIG_H = 2160 };
    if (!start(SHADERS)) return;
    GpuTexture target = gpu_texture(BIG_W, BIG_H, 1, GPU_RGBA8, true, "shot");
    CHECK(gpu_begin(NULL, NULL));
    gpu_pass_begin(&(GpuPass){.clear = {0, 0, 1, 1}});
    gpu_pass_end();
    gpu_end();
    GpuTexture later = gpu_texture(16, 16, 1, GPU_RGBA8, true, "between frames, before gpu_seal");
    gpu_seal();
    Quad q = {BIG_W - 2, BIG_H - 2, 2, 2, 0xFF00FF00, {0}};
    uint8_t *got = malloc(BIG_W * BIG_H * 4);
    CHECK(later.id && got && gpu_begin(NULL, NULL));
    gpu_upload(quad_buffer, 0, &q, sizeof q);
    gpu_pass_begin(&(GpuPass){.color = target, .clear = {1, 0, 0, 1}});
    gpu_draw(&(GpuDraw){.pipe = quad_pipe, .buffers = {quad_buffer}, .vertex_count = 4, .instance_count = 1}, (float[4]){2.0f / BIG_W, 2.0f / BIG_H}, 16);
    gpu_pass_end();
    gpu_end();
    CHECK(gpu_readback(target, got, BIG_W * BIG_H * 4));
    const uint8_t *last = got + (BIG_W * BIG_H - 1) * 4;
    CHECK(got[0] == 255 && got[1] == 0 && got[2] == 0 && last[0] == 0 && last[1] == 255);
    free(got);
    gpu_shutdown();
}

// ---- shader reload ----
static size_t read_file(const char *path, void *out, size_t cap) {
    FILE *f = fopen(path, "rb");
    size_t n = f ? fread(out, 1, cap, f) : 0;
    if (f) fclose(f);
    return n;
}
static void write_file(const char *path, const void *data, size_t n) {
    FILE *f = fopen(path, "wb");
    CHECK(f && fwrite(data, 1, n, f) == n);
    if (f) fclose(f);
}

TEST(gpu_reload_swaps_whole_shaders_only) {
    static uint32_t vertex[4096], color[4096], grey[4096];
    if (!test_option("gpu", 0)) { printf("  skipped, needs --gpu=1\n"); return; }
    size_t vertex_bytes = read_file(SHADERS "/test_quad.vert.spv", vertex, sizeof vertex);
    size_t color_bytes = read_file(SHADERS "/test_quad.frag.spv", color, sizeof color);
    size_t grey_bytes = read_file(SHADERS "/test_quad_grey.frag.spv", grey, sizeof grey);
    if (!vertex_bytes || !color_bytes || !grey_bytes) { printf("  skipped: no shaders in " SHADERS "\n"); return; }
    const char *fragment_file = RELOAD "/test_quad.frag.spv";
    write_file(RELOAD "/test_quad.vert.spv", vertex, vertex_bytes);
    write_file(fragment_file, color, color_bytes);
    if (!start(RELOAD)) return;
    gpu_seal();

    Quad q = {0, 0, W, H, 0xFF0000FF, {0}};         // opaque red over everything
    CHECK(draw_quads(&q, 0, 1) && gpu_readback((GpuTexture){0}, image, PIXELS));
    CHECK(image[0] == 255 && image[1] == 0);
    CHECK_EQ(gpu_reload_shaders(), 0);              // nothing changed

    write_file(fragment_file, grey, grey_bytes);
    CHECK_EQ(gpu_reload_shaders(), 1);
    CHECK(draw_quads(&q, 0, 1) && gpu_readback((GpuTexture){0}, image, PIXELS));
    CHECK(image[0] == 64 && image[1] == 64);

    // Broken files: half written, cut inside an instruction, not a shader, the wrong stage, empty, gone. The grey pipeline stays.
    write_file(fragment_file, color, color_bytes / 2 & ~(size_t)3);
    CHECK_EQ(gpu_reload_shaders(), 0);
    CHECK(strstr(gpu_error(), "test_quad.frag.spv") != NULL);
    write_file(fragment_file, color, color_bytes - 3);
    CHECK_EQ(gpu_reload_shaders(), 0);
    write_file(fragment_file, "float4 fs_main() : SV_Target0 { return 1; }", 43);
    CHECK_EQ(gpu_reload_shaders(), 0);
    write_file(fragment_file, vertex, vertex_bytes);
    CHECK_EQ(gpu_reload_shaders(), 0);
    write_file(fragment_file, "", 0);
    CHECK_EQ(gpu_reload_shaders(), 0);
    remove(fragment_file);
    CHECK_EQ(gpu_reload_shaders(), 0);
    CHECK(gpu_error()[0] != 0);
    CHECK(draw_quads(&q, 0, 1) && gpu_readback((GpuTexture){0}, image, PIXELS));
    CHECK(image[0] == 64 && image[1] == 64);

    // Swap after every frame while the GPU still draws the one before. The word after the version names the tool that wrote
    // the file and may be anything, so changing it makes a new file with the same meaning.
    write_file(fragment_file, color, color_bytes);
    CHECK_EQ(gpu_reload_shaders(), 1);
    CHECK_EQ(gpu_error()[0], 0);
    uint32_t swaps = 0;
    Uint64 stop = SDL_GetTicks() + (Uint64)test_option("swap_ms", 2000);
    for (uint32_t *shader = grey; swaps < 10000 && (swaps < 100 || SDL_GetTicks() < stop); swaps++) {
        shader = shader == grey ? color : grey;
        shader[2] = swaps + 1;
        write_file(fragment_file, shader, shader == grey ? grey_bytes : color_bytes);
        if (gpu_reload_shaders() != 1 || !draw_quads(&q, 0, 1)) break;
        if (swaps % 100 > 1) continue;
        CHECK(gpu_readback((GpuTexture){0}, image, PIXELS));
        CHECK_EQ(image[0], shader == grey ? 64 : 255);
    }
    printf("  %u swaps\n", swaps);
    CHECK(swaps >= 100);
    CHECK_EQ(gpu_error()[0], 0);
    gpu_shutdown();
}

// ---- a window ----
TEST(gpu_window_shows_the_same_image) {
    if (!start(SHADERS)) return;
    random_quads();
    CHECK(draw_quads(quads, 0, QUADS) && gpu_readback((GpuTexture){0}, expected, PIXELS));
    gpu_shutdown();

    // Without --window=1 this is SDL's offscreen driver, which gives Vulkan a surface that nobody sees.
    bool visible = test_option("window", 0) != 0;
    if (!visible) SDL_SetHint(SDL_HINT_VIDEO_DRIVER, "offscreen");
    CHECK(SDL_InitSubSystem(SDL_INIT_VIDEO));
    SDL_Window *window = SDL_CreateWindow("gpu_test", W, H, SDL_WINDOW_RESIZABLE);
    CHECK(window != NULL);
    if (!window || !gpu_init(GPU_SDL3, window, SHADERS)) {
        printf("  skipped: %s%s\n", window ? "" : SDL_GetError(), gpu_error());
    } else {
        quad_buffer = gpu_buffer(sizeof quads, "quads");
        quad_pipe = gpu_pipeline("test_quad");
        gpu_seal();
        for (int i = 0; i < 10; i++) {
            SDL_PumpEvents();
            CHECK(draw_quads(quads, 0, QUADS));
        }
        CHECK(gpu_readback((GpuTexture){0}, image, PIXELS) && memcmp(image, expected, PIXELS) == 0);
        if (visible) {                              // time to compare the screen with this file by eye
            FILE *f = fopen(QGE_BUILD "/images/window.ppm", "wb");
            CHECK(f != NULL);
            if (f) fprintf(f, "P6 %d %d 255\n", W, H);
            for (int i = 0; f && i < W * H; i++) fwrite(image + i * 4, 1, 3, f);
            if (f) fclose(f);
            SDL_Delay((Uint32)test_option("window", 0));
        }

        uint32_t w = 0, h = 0;
        CHECK(SDL_SetWindowSize(window, 200, 100) && SDL_SyncWindow(window));
        for (int i = 0; i < 5; i++) {
            SDL_PumpEvents();
            CHECK(gpu_begin(&w, &h));
            gpu_pass_begin(&(GpuPass){.clear = {1, 0, 0, 1}});
            gpu_pass_end();
            gpu_end();
        }
        CHECK(w == 200 && h == 100);
        CHECK(gpu_readback((GpuTexture){0}, image, 200 * 100 * 4) && image[0] == 255 && image[1] == 0);

        SDL_HideWindow(window);
        SDL_PumpEvents();
        CHECK(!gpu_begin(&w, &h));                  // nothing to draw to, and not an error
        CHECK_EQ(gpu_error()[0], 0);
        SDL_ShowWindow(window);
        SDL_PumpEvents();
        CHECK(draw_quads(quads, 0, 1));
        gpu_shutdown();
    }
    SDL_DestroyWindow(window);
    SDL_QuitSubSystem(SDL_INIT_VIDEO);
    SDL_ResetHint(SDL_HINT_VIDEO_DRIVER);
}

// ./check full runs this one alone with --plant=1 and must find Vulkan's complaint in the output.
TEST(gpu_planted_binding_bug) {
    static uint32_t code[4096];
    if (!test_option("plant", 0)) return;
    write_file(RELOAD "/test_quad.vert.spv", code, read_file(SHADERS "/test_quad.vert.spv", code, sizeof code));
    write_file(RELOAD "/test_unbound.vert.spv", code, read_file(SHADERS "/test_quad.vert.spv", code, sizeof code));
    write_file(RELOAD "/test_quad.frag.spv", code, read_file(SHADERS "/test_quad.frag.spv", code, sizeof code));
    write_file(RELOAD "/test_unbound.frag.spv", code, read_file(SHADERS "/test_quad.frag.spv", code, sizeof code));
    if (!start(RELOAD)) return;
    GpuPipeline unbound = gpu_pipeline("test_unbound");       // the shader reads a buffer, gpu.c says it has none
    printf("  planted pipeline %u\n", unbound.id);
    gpu_shutdown();
}
