// ./check bench runs this. PRD G15: 100 moving figures, 32 lamps and 4,096 sparks at 1920x1080 in under 12 ms.
// The whole frame is measured by waiting for the GPU, so CPU and GPU never work at the same time here: a game does better.
// Another GPU: VK_LOADER_DRIVERS_SELECT='*amd*' for the built-in Radeon of our PC.
#include "draw3d/test_model.h"
#include "base/test.h"
#include <time.h>

enum { ROUNDS = 300, FIGURES = 100 };
static float cpu[ROUNDS], whole[ROUNDS];

static int by_time(const void *a, const void *b) {
    const float x = *(const float *)a, y = *(const float *)b;
    return (x > y) - (x < y);
}

static double now_ms(void) {
    struct timespec t;
    timespec_get(&t, TIME_UTC);
    return (double)t.tv_sec * 1e3 + (double)t.tv_nsec * 1e-6;
}

static void crowd(List3D *l, Handle hero, Handle imp, int frame) {
    const float time = (float)frame / 60;
    list3d_clear(l);
    l->camera = (Camera3D){.at = {0.01f * (float)frame, 0.5f, 0}, .distance = 17, .turn = 0.4f, .tilt = 0.82f, .angle = 0.52f};
    l->look = look3d_default();
    add3d_model(l, &(Model3D){.model = MODEL_PLANE, .place = place3d((const float[3]){0, 0, 0}, 0, (const float[3]){40, 1, 40}), .tint = 0xFF708090});
    for (int i = 0; i < 40; i++) add3d_model(l, &(Model3D){.model = MODEL_BOX + (uint32_t)i % 4, .place = place3d((const float[3]){(float)(i % 10) * 2 - 9, 0, (float)(i / 10) * 4 - 7}, (float)i, NULL), .tint = 0xFF506080});
    for (int i = 0; i < FIGURES; i++) {
        Pose3D pose, other;
        const Handle who = i % 5 ? imp : hero;
        pose3d_sample(who, 1, time + (float)i * 0.13f, true, &pose);
        pose3d_sample(who, 0, time + (float)i * 0.07f, true, &other);
        pose3d_blend(&pose, &other, 0.3f);
        add3d_model(l, &(Model3D){.model = who, .place = place3d((const float[3]){(float)(i % 10) * 1.3f - 6, 0, (float)(i / 10) * 1.1f - 5}, (float)i, NULL), .pose = &pose, .flags = FIGURE_3D});
    }
    for (int i = 0; i < LAMPS_3D; i++) add3d_lamp(l, &(Lamp3D){.at = {(float)(i % 8) * 2 - 7, 1.5f, (float)(i / 8) * 3 - 4.5f}, .reach = 5, .light = {2, 1, 0.5f}});
    for (int i = 0; i < SPARKS_3D; i++) {
        const float a = (float)i * 2.4f + time, r = 0.1f * (float)(i % 70);
        add3d_spark(l, &(Spark3D){.at = {r * eng_sinf(a), 0.3f + 0.01f * (float)(i % 190), r * eng_cosf(a)}, .size = 0.12f, .tail = {0.1f, 0.1f, 0}, .color = 0x80408FFF, .glow = 2});
    }
}

TEST(draw3d_bench_crowd) {
    Sizes3D sizes = sizes3d_default();
    const size_t bytes = sizes3d_arena(&sizes) + (4u << 20);
    Arena arena = arena_make(malloc(bytes), bytes);
    List3D list;
    if (!gpu_init(GPU_OFFSCREEN, NULL, QGE_BUILD "/shaders") || !draw3d_init(&arena, &sizes) || !list3d_init(&list, &arena)) {
        printf("  skipped: %s\n", gpu_error());
        gpu_shutdown();
        free(arena.base);
        return;
    }
    const Handle hero = figure_load(&HERO_OUTFIT), imp = figure_load(&IMP_OUTFIT);
    Model3DInfo info;
    draw3d_model_info(hero, &info);
    const GpuTexture target = gpu_texture(1920, 1080, 1, GPU_RGBA8, true, "target");
    gpu_seal();
    for (int i = -20; i < ROUNDS; i++) {            // the first ones fill caches
        const double start = now_ms();
        crowd(&list, hero, imp, i + 20);
        CHECK(gpu_begin(NULL, NULL));
        draw3d_upload(&(View3D){.list = &list, .target = target, .w = 1920, .h = 1080}, 1);
        draw3d_draw(0);
        gpu_end();
        const double sent = now_ms();
        gpu_wait();
        if (i >= 0) cpu[i] = (float)(sent - start), whole[i] = (float)(now_ms() - start);
    }
    CHECK_EQ(list.refused, 0);
    qsort(cpu, ROUNDS, sizeof *cpu, by_time);
    qsort(whole, ROUNDS, sizeof *whole, by_time);
    printf("  on %s: %d figures of %u triangles and %u joints, %d lamps, %d sparks, %u draws, 1920x1080\n", gpu_device_name(), FIGURES, info.triangles, info.joints, LAMPS_3D, SPARKS_3D, gpu_draw_count());
    printf("  CPU: median %.2f ms, p99 %.2f ms. Whole frame, waiting for the GPU: best %.2f ms, median %.2f ms, p99 %.2f ms\n", (double)cpu[ROUNDS / 2], (double)cpu[ROUNDS * 99 / 100],
           (double)whole[0], (double)whole[ROUNDS / 2], (double)whole[ROUNDS * 99 / 100]);      // the best one is what counts when the PC is busy with other things
    printf("  memory: %.0f MB on the GPU, %.0f MB in the arena\n", (double)sizes3d_gpu(&sizes) / 1e6, (double)sizes3d_arena(&sizes) / 1e6);
    CHECK(whole[ROUNDS / 2] < 12);
    gpu_shutdown();
    free(arena.base);
}
