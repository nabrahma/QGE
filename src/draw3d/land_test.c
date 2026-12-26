// The land of side rooms: its picture of distances against a slow way to the same numbers, and what the shader makes of it.
#include "draw3d/inside.h"
#include "base/test.h"
#include <math.h>
#include <stdlib.h>
#include <string.h>

static Arena memory;
static List3D list;
static GpuTexture target;
static uint8_t *pixels;
enum { W = 640, H = 512 };

static bool open_land(GpuBackend gpu) {
    const Sizes3D sizes = {.vertices = 1 << 12, .indices = 1 << 13, .clip_bytes = 1 << 10, .image_bytes = 1 << 20, .w = W, .h = H};
    if (!gpu_init(gpu, NULL, QGE_BUILD "/shaders")) return false;
    const size_t bytes = sizes3d_arena(&sizes) + (4u << 20);
    memory = arena_make(malloc(bytes), bytes);
    pixels = malloc(W * H * 4);
    CHECK(draw3d_init(&memory, &sizes) && list3d_init(&list, &memory));
    target = gpu_texture(W, H, 1, GPU_RGBA8, true, "target");
    return true;
}
static void close_land(void) {
    gpu_shutdown();
    free(memory.base), free(pixels);
}

static uint8_t cells[4096];
static Land3D land_of(const char *rows, uint32_t w) {              // from the top down, as in a scene
    static const char LETTERS[] = ".#=/\\abcd";
    const uint32_t h = (uint32_t)(strlen(rows) / w);
    for (uint32_t i = 0; i < w * h; i++) cells[(h - 1 - i / w) * w + i % w] = (uint8_t)(strchr(LETTERS, rows[i]) - LETTERS);
    return (Land3D){.cells = cells, .w = w, .h = h, .mark = 1, .color = 0xFFFFFFFFu, .deep = 0};
}

// What there is at a point, said once more and in another way. 1: land, 2: a platform.
static int what_is(const Land3D *l, float x, float y) {
    const int32_t cx = (int32_t)clamp3f(floorf(x), 0, (float)l->w - 1), cy = (int32_t)clamp3f(floorf(y), 0, (float)l->h - 1);
    const float u = x - floorf(x), v = y - floorf(y);
    switch (l->cells[(uint32_t)cy * l->w + (uint32_t)cx]) {
        case LAND_SOLID_3D: return 1;
        case LAND_LOW_3D: return v > 0.72f ? 2 : 0;
        case LAND_UP_3D: return v < u;
        case LAND_DOWN_3D: return v < 1 - u;
        case LAND_UP_1_3D: return v < u / 2;
        case LAND_UP_2_3D: return v < 0.5f + u / 2;
        case LAND_DOWN_1_3D: return v < 1 - u / 2;
        case LAND_DOWN_2_3D: return v < 0.5f - u / 2;
        default: return 0;
    }
}

TEST(land3d_distances) {
    CHECK(open_land(GPU_NULL));
    Pcg32 random;
    pcg32_seed(&random, 5, 1);
    for (int round = 0; round < 12; round++) {
        Land3D l = land_of("........................................................................", 9);
        l.w = 9, l.h = 7;
        for (uint32_t i = 0; i < l.w * l.h; i++) {                 // slopes only where rooms have them: with ground under them
            const uint32_t kind = pcg32_below(&random, 15);
            cells[i] = (uint8_t)(kind == LAND_LOW_3D && i >= 54 ? 0 : kind < 9 ? kind : kind < 12 ? 1 : 0);      // no platform at the very top: there the slow way sees no border
        }
        uint32_t fine;
        const uint8_t *got = land3d_field(&l, &fine);
        CHECK_EQ(fine, 16);
        enum { SEE = 8 };                                          // points in a texel's side for the slow way
        int wrong = 0;
        for (uint32_t n = 0; n < 40; n++) {
            const uint32_t tx = pcg32_below(&random, l.w * fine);
            const uint32_t ty = pcg32_below(&random, l.h * fine);
            const float x = ((float)tx + 0.5f) / 16, y = ((float)ty + 0.5f) / 16;
            for (int which = 1; which <= 2; which++) {
                const bool in = what_is(&l, x, y) == which;
                float nearest = 3;
                for (float dy = -3; dy <= 3; dy += 1.0f / (16 * SEE))
                    for (float dx = -3; dx <= 3; dx += 1.0f / (16 * SEE)) {
                        const float away = dx * dx + dy * dy;
                        if (away < nearest * nearest && x + dx > 0 && x + dx < 9 && y + dy > 0 && y + dy < 7 && (what_is(&l, x + dx, y + dy) == which) != in) nearest = sqrtf(away);
                    }
                const float wanted = in ? -nearest : nearest;
                const uint8_t *t = got + ((size_t)ty * l.w * fine + tx) * 4 + which - 1;
                const float coarse = ((float)t[0] / 255 - 0.5f) * 6, close = (float)t[2] / 255 - 0.5f;
                if (fabsf(coarse - wanted) > 0.045f || fabsf(close - clamp3f(wanted, -0.5f, 0.5f)) > 0.03f) {
                    if (!wrong++) printf("  round %d, %d at %.2f %.2f: %.3f and %.3f, not %.3f\n", round, which, (double)x, (double)y, (double)coarse, (double)close, (double)wanted);
                }
            }
        }
        CHECK_EQ(wrong, 0);
    }
    close_land();
}

TEST(land3d_takes_only_what_it_can_draw) {
    CHECK(open_land(GPU_NULL));
    Land3D l = land_of("..#.##=.", 4);
    CHECK(set3d_land(&list, &l) && list.land.w == 4 && set3d_land(&list, NULL) && !list.land.w);
    cells[3] = LAND_KINDS_3D;
    CHECK(!set3d_land(&list, &l) && !list.land.w && list.refused == 1);
    cells[3] = 0, l.at[1] = NAN;
    CHECK(!set3d_land(&list, &l));
    l.at[1] = 0, l.w = 5000;
    CHECK(!set3d_land(&list, &l));
    l.w = 4;
    CHECK(set3d_land(&list, &l));
    list3d_clear(&list);
    CHECK(!list.land.w);
    uint32_t fine;                                                 // the largest one that a room can have, and a long one
    static uint8_t many[32768];
    memset(many, 1, sizeof many);
    land3d_field(&(Land3D){.cells = many, .w = 256, .h = 128}, &fine);
    CHECK_EQ(fine, 4);
    land3d_field(&(Land3D){.cells = many, .w = 2048, .h = 16}, &fine);
    CHECK_EQ(fine, 1);
    land3d_field(&(Land3D){.cells = many, .w = 80, .h = 40}, &fine);
    CHECK_EQ(fine, 16);
    close_land();
}

static const uint8_t *at(float x, float y) {                       // metres, of a picture that is 10 wide and 8 high
    return pixels + ((size_t)((8 - y) * 64) * W + (size_t)(x * 64)) * 4;
}
static void shoot(void) {
    list.look = (Look3D){.sun_way = {0, 0, -1}, .sun = {1, 1, 1}, .exposure = 1, .fog = {1, 0, 0}};
    list.camera = (Camera3D){.at = {5, 4, 0}, .distance = 20, .angle = 2 * atanf(4.0f / 20)};
    CHECK(gpu_begin(NULL, NULL));
    draw3d_upload(&(View3D){.list = &list, .target = target, .w = W, .h = H, .scale = 1}, 1);
    draw3d_draw(0);
    gpu_end();
    CHECK(gpu_readback(target, pixels, W * H * 4));
}

TEST(land3d_gpu_is_where_the_cells_are) {
    if (!test_option("gpu", 0)) { printf("  skipped, needs --gpu=1\n"); return; }
    if (!open_land(GPU_OFFSCREEN)) { printf("  skipped: %s\n", gpu_error()); return; }
    Land3D l = land_of(".........." "...===...." ".........." "......####" "......####" "#../######" "##########" "##########", 10);
    CHECK(set3d_land(&list, &l));
    shoot();
    int wrong = 0;
    for (float y = 0.05f; y < 8; y += 0.1f)
        for (float x = 0.05f; x < 10; x += 0.1f) {
            const bool in = what_is(&l, x, y) != 0;
            bool edge = false;                                     // next to the border it may be either
            for (int i = 0; i < 9; i++) edge |= (what_is(&l, x + (float)(i % 3 - 1) * 0.04f, y + (float)(i / 3 - 1) * 0.04f) != 0) != in;
            if (!edge && (at(x, y)[1] > 100) != in && !wrong++) printf("  at %.2f %.2f: %d %d %d\n", (double)x, (double)y, at(x, y)[0], at(x, y)[1], at(x, y)[2]);
        }
    CHECK_EQ(wrong, 0);
    // Another cell and another number: another picture. The same number: nothing is made anew.
    cells[7 * 10 + 9] = 1;
    list3d_clear(&list), set3d_land(&list, &l), shoot();
    CHECK(at(9.5f, 7.5f)[1] < 100);
    l.mark = 2;
    list3d_clear(&list), set3d_land(&list, &l), shoot();
    CHECK(at(9.5f, 7.5f)[1] > 100);
    // Deep inside it is as dark as it is told, and round corners take the corner away and leave straight lines.
    l.deep = 0xFF000000u, l.round = 0.5f;
    list3d_clear(&list), set3d_land(&list, &l), shoot();
    CHECK(at(8, 0.1f)[1] < 40 && at(8, 4.9f)[1] > 100 && at(6.05f, 4.95f)[1] < 60 && at(8, 5.06f)[1] < 60);
    close_land();
}

TEST(land3d_gpu_lies_between_what_is_behind_and_before) {
    if (!test_option("gpu", 0)) { printf("  skipped, needs --gpu=1\n"); return; }
    if (!open_land(GPU_OFFSCREEN)) { printf("  skipped: %s\n", gpu_error()); return; }
    Land3D l = land_of("..........................................................######################", 10);
    CHECK(set3d_land(&list, &l));
    static uint8_t white[16];
    memset(white, 255, sizeof white);
    const Handle image = draw3d_image(white, 2, 2, 0);
    const float z[3] = {-2, 0, 2};
    for (int i = 0; i < 3; i++) {
        Sprite3D s = {.image = image, .at = {2 + 3 * (float)i, 0.5f, z[i]}, .width = 1, .height = 1, .tint = 0xFFFF0000u, .flags = FLAT_3D};
        CHECK(add3d_sprite(&list, &s));
    }
    shoot();
    CHECK(at(2.1f, 1)[1] > 100 && at(5, 1)[1] < 60 && at(8, 1)[1] < 60);          // the land hides the first, and the one on its own plane stands before it
    close_land();
}
