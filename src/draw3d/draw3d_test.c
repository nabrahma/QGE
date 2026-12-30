// Formulas worked out by hand against what the GPU draws. The tests that need Vulkan have "gpu" in their name and run with --gpu=1.
#include "draw3d/test_model.h"
#include "base/test.h"

#define SHADERS QGE_BUILD "/shaders"
static Arena memory;
static List3D list, second;
static GpuTexture target, target2;
static uint8_t *pixels;
enum { W = 640, H = 512, PIXELS = W * H * 4 };       // of the target. The textures behind it are larger, as in the editor
static const Sizes3D SMALL = {.vertices = 1 << 16, .indices = 1 << 18, .clip_bytes = 1 << 20, .image_bytes = 16 << 20, .w = 2 * W + 6, .h = 2 * H + 3};

static bool open_with(GpuBackend backend, const Sizes3D *sizes) {
    if (!gpu_init(backend, NULL, SHADERS)) return false;
    const size_t bytes = sizes3d_arena(sizes) + (6u << 20);
    memory = arena_make(malloc(bytes), bytes);
    pixels = malloc(PIXELS);
    const bool ok = pixels && draw3d_init(&memory, sizes) && list3d_init(&list, &memory) && list3d_init(&second, &memory);
    target = gpu_texture(W, H, 1, GPU_RGBA8, true, "target");
    target2 = gpu_texture(W, H, 1, GPU_RGBA8, true, "target 2");
    CHECK(ok && target.id && target2.id);
    CHECK_EQ(memory.pos <= bytes, 1);
    return ok && target.id && target2.id;
}

static void close_all(void) {
    gpu_shutdown();
    free(memory.base);
    free(pixels);
}

static bool on_gpu(void) {
    if (!test_option("gpu", 0)) {
        printf("  skipped, needs --gpu=1\n");
        return false;
    }
    if (open_with(GPU_OFFSCREEN, &SMALL)) return true;
    printf("  skipped: %s %s\n", gpu_error(), draw3d_error());
    return false;
}

// Nothing that would change a colour, so that one number can be compared.
static void plain_look(List3D *l) {
    list3d_clear(l);
    l->look = (Look3D){.sun_way = {0, -1, 0}, .exposure = 1};
    l->camera = (Camera3D){.distance = 5, .tilt = 1.57079633f, .angle = 0.6f};
}

static const uint8_t *shoot(const List3D *l, float scale, bool stairs) {
    CHECK(gpu_begin(NULL, NULL));
    draw3d_upload(&(View3D){.list = l, .target = target, .w = W, .h = H, .scale = scale, .stairs = stairs}, 1);
    draw3d_draw(0);
    gpu_end();
    CHECK(gpu_readback(target, pixels, PIXELS));
    return pixels;
}
static const uint8_t *pixel(uint32_t x, uint32_t y) { return pixels + ((size_t)y * W + x) * 4; }

// ---- the formulas of shaders/world.hlsli and finish.hlsl, written again ----
static float saturate(float v) { return clamp3f(v, 0, 1); }
static float smooth(float a, float b, float v) {
    const float t = saturate((v - a) / (b - a));
    return t * t * (3 - 2 * t);
}
static void warm(float t, float out[3]) { out[0] = t + 0.45f * t * (1 - t), out[1] = t + 0.05f * t * (1 - t), out[2] = t - 0.25f * t * (1 - t); }

static void light_reference(const Look3D *k, const Lamp3D *lamps, uint32_t lamp_count, const float p[3], const float n[3], float sun, float out[3]) {
    const float width = 1 - 0.85f * k->edge;
    float to_sun[3] = {-k->sun_way[0], -k->sun_way[1], -k->sun_way[2]}, w[3];
    unit3(to_sun);
    warm(smooth(0, width, dot3(n, to_sun)) * sun, w);
    for (int i = 0; i < 3; i++) out[i] = k->ground[i] + (k->sky[i] - k->ground[i]) * (0.5f + 0.5f * n[1]) + k->sun[i] * w[i];
    for (uint32_t l = 0; l < lamp_count; l++) {
        float d[3] = {lamps[l].at[0] - p[0], lamps[l].at[1] - p[1], lamps[l].at[2] - p[2]};
        const float far = unit3(d), part = far / lamps[l].reach;
        if (part >= 1) continue;
        const float end = 1 - part * part * part * part, strength = end * end / (1 + far * far);
        warm(smooth(-0.3f * (1 - lamps[l].shadow), width, dot3(n, d)), w);
        for (int i = 0; i < 3; i++) out[i] += lamps[l].light[i] * w[i] * strength;
    }
}

static float worst_channel(const uint8_t *got, const float want[3]) {
    float worst = 0;
    for (int i = 0; i < 3; i++) worst = max3f(worst, fabsf((float)got[i] - want[i]));
    return worst;
}

static float random_part(Pcg32 *r) { return (float)pcg32_below(r, 100001) / 100000; }
static float random_from(Pcg32 *r, float low, float high) { return low + (high - low) * random_part(r); }
static void random_spot(Pcg32 *r, const float low[3], const float high[3], float out[3]) {
    for (int i = 0; i < 3; i++) out[i] = random_from(r, low[i], high[i]);
}

// ---- places and the camera ----
TEST(draw3d_places_and_camera) {
    const float at[3] = {3, 1, -2}, size[3] = {2, 3, 4};
    float out[3];
    Place3D p = place3d(at, 1.57079633f, size);
    place3d_point(&p, (const float[3]){0, 1, 1}, out);              // forward is +z, a quarter turn makes it +x
    CHECK(fabsf(out[0] - 7) < 1e-5f && fabsf(out[1] - 4) < 1e-5f && fabsf(out[2] + 2) < 1e-5f);
    const Place3D q = place3d((const float[3]){0, 5, 0}, 0, NULL), both = place3d_mul(&q, &p);
    place3d_point(&both, (const float[3]){0, 1, 1}, out);
    CHECK(fabsf(out[1] - 9) < 1e-5f);

    Camera3D c = {.at = {1, 2, 3}, .distance = 10, .turn = 1.57079633f, .angle = 0.7f};      // the eye went to +x
    float from[3], way[3], px, py;
    camera3d_ray(&c, 400, 300, 800, 600, from, way);
    CHECK(fabsf(from[0] - 11) < 1e-4f && fabsf(from[2] - 3) < 1e-4f && fabsf(way[0] + 1) < 1e-5f);
    c.turn = 0, c.tilt = 1.57079633f;                               // straight down: the top of the picture is -z
    camera3d_ray(&c, 400, 0, 800, 600, from, way);
    CHECK(way[1] < -0.9f && way[2] < -0.1f);
    CHECK(!camera3d_pixel(&c, (const float[3]){1, 13, 3}, 800, 600, &px, &py));                // behind the eye

    Pcg32 r;
    pcg32_seed(&r, 1, 3);
    float worst = 0;
    for (int i = 0; i < 2000; i++) {
        for (int k = 0; k < 3; k++) c.at[k] = random_from(&r, -9, 9);
        c.distance = random_from(&r, 0, 30);
        c.turn = random_from(&r, -7, 7);
        c.tilt = random_from(&r, -1.6f, 1.6f);
        c.angle = i % 2 ? random_from(&r, 0.1f, 2) : 0;
        c.height = random_from(&r, 1, 40);
        const float x = random_from(&r, 0, 1280), y = random_from(&r, 0, 720), far = random_from(&r, 0.5f, 60);
        camera3d_ray(&c, x, y, 1280, 720, from, way);
        for (int k = 0; k < 3; k++) from[k] += way[k] * far;
        CHECK(camera3d_pixel(&c, from, 1280, 720, &px, &py));
        worst = max3f(worst, max3f(fabsf(px - x), fabsf(py - y)));
    }
    CHECK(worst < 0.05f);
}

// The shadow map moves in whole texels and keeps its size: a corner of the world stays on the same place inside its texel.
TEST(draw3d_shadow_stands_still) {
    Pcg32 r;
    pcg32_seed(&r, 2, 3);
    Look3D look = look3d_default();
    float texel_before = 0, worst = 0, phase[2] = {0, 0};
    for (int i = 0; i < 500; i++) {
        const float at_x = random_from(&r, -20, 20), at_z = random_from(&r, -20, 20);
        const Camera3D c = {.at = {at_x, 0, at_z}, .distance = 17, .turn = 0.4f, .tilt = 0.82f, .angle = 0.52f};
        float rows[3][4], texel;
        sun_numbers(&c, 16.0f / 9, &look, rows, &texel);
        const float point[4] = {1.234f, 0, 5.678f, 1};
        for (int k = 0; k < 2; k++) {
            const float t = (rows[k][0] * point[0] + rows[k][1] * point[1] + rows[k][2] * point[2] + rows[k][3]) * 2048, f = t - floorf(t);
            if (i > 0) worst = max3f(worst, min3f(fabsf(f - phase[k]), 1 - fabsf(f - phase[k])));
            else phase[k] = f;
        }
        CHECK(i == 0 || texel == texel_before);
        texel_before = texel;
        // Everything the camera sees of the ground is inside, with room for the filter.
        for (int k = 0; k < 4; k++) {
            float from[3], way[3];
            camera3d_ray(&c, k & 1 ? 1280.0f : 0, k & 2 ? 720.0f : 0, 1280, 720, from, way);
            const float far = -from[1] / way[1], q[3] = {from[0] + way[0] * far, 0, from[2] + way[2] * far};
            const float u = dot3(rows[0], q) + rows[0][3], v = dot3(rows[1], q) + rows[1][3], z = dot3(rows[2], q) + rows[2][3];
            CHECK(u > 0.02f && u < 0.98f && v > 0.02f && v < 0.98f && z > 0 && z < 1);
        }
    }
    printf("  a texel is %.1f mm, the largest move inside it %.3f texels\n", (double)texel_before * 1000, (double)worst);
    CHECK(worst < 0.02f);
}

// ---- models ----
static size_t figure_blob(uint8_t **blob, const Outfit *o) {
    Maker *m = maker_new();
    figure_make(m, o);
    const size_t bytes = maker_blob(m, blob);
    free(m);
    return bytes;
}

static size_t box_blob(uint8_t **blob, float size, uint32_t image_side) {        // image_side 0 = no image
    Maker *m = maker_new();
    uint8_t *texels = calloc(1, (size_t)image_side * image_side * 4 + 4);
    memset(texels, 200, (size_t)image_side * image_side * 4);
    maker_part(m, "box", image_side ? maker_image(m, texels, image_side, image_side) : -1, 0, 0, 0, 0);
    maker_box(m, 0, 0, 0, size, size, size, 0);
    const size_t bytes = maker_blob(m, blob);
    free(texels);
    free(m);
    return bytes;
}

// Two pictures by their keys, 0 = nobody shares it. Every part shows its own.
static size_t pictured_blob(uint8_t **blob, uint32_t key, uint32_t other) {
    static const uint8_t texels[16 * 16 * 4];
    Maker *m = maker_new();
    const uint32_t keys[2] = {key, other};
    for (int i = 0; i < 2; i++) {
        const int32_t image = maker_image(m, texels, 16, 16);
        m->images[image].key = keys[i];
        maker_part(m, "one", image, 0, 0, 0, 0);
        maker_box(m, 0, (float)i, 0, 1, 1, 1, 0);
    }
    const size_t bytes = maker_blob(m, blob);
    free(m);
    return bytes;
}

// A kit of a hundred models with one sheet of textures holds that sheet once.
TEST(draw3d_models_share_their_images) {
    CHECK(open_with(GPU_NULL, &SMALL));
    enum { KEYS = 6, LIVE = 12 };
    uint8_t *blobs[KEYS][KEYS];
    size_t sizes[KEYS][KEYS];
    for (uint32_t a = 0; a < KEYS; a++) for (uint32_t b = 0; b < KEYS; b++) sizes[a][b] = pictured_blob(&blobs[a][b], a, b);
    const size_t one = 16 * 16 * 16 / 3;
    const Handle first = draw3d_model(blobs[1][2], sizes[1][2]), again = draw3d_model(blobs[2][1], sizes[2][1]), twice = draw3d_model(blobs[1][1], sizes[1][1]);
    CHECK(first && again && twice && draw3d_use().images == 2 && draw3d_use().image_bytes == 2 * one);
    CHECK(draw3d_model_replace(first, blobs[3][3], sizes[3][3]) && draw3d_use().images == 3);
    CHECK(draw3d_model_replace(again, blobs[3][3], sizes[3][3]) && draw3d_use().images == 2);         // nobody shows the second one any more
    CHECK(draw3d_model_replace(twice, blobs[0][0], sizes[0][0]) && draw3d_use().images == 3);         // and those without a key stay alone
    draw3d_forget();
    CHECK(draw3d_use().images == 0 && draw3d_use().image_bytes == 0);

    Pcg32 r;
    pcg32_seed(&r, 11, 3);
    Handle kept[LIVE] = {0};
    uint32_t shown[LIVE][2];
    for (int step = 0; step < 2000; step++) {
        const uint32_t i = pcg32_below(&r, LIVE), a = pcg32_below(&r, KEYS), b = pcg32_below(&r, KEYS);
        if (kept[i]) CHECK(draw3d_model_replace(kept[i], blobs[a][b], sizes[a][b]));
        else CHECK((kept[i] = draw3d_model(blobs[a][b], sizes[a][b])) != 0);
        shown[i][0] = a, shown[i][1] = b;
        uint32_t wanted = 0;
        bool found[KEYS] = {0};
        for (int k = 0; k < LIVE; k++) for (int n = 0; kept[k] && n < 2; n++) {
            wanted += shown[k][n] == 0 || !found[shown[k][n]];
            found[shown[k][n]] = true;
        }
        if (draw3d_use().images != wanted || draw3d_use().image_bytes != wanted * one) { CHECK_EQ(draw3d_use().images, wanted); break; }
    }
    for (uint32_t a = 0; a < KEYS; a++) for (uint32_t b = 0; b < KEYS; b++) free(blobs[a][b]);
    close_all();
}

TEST(draw3d_refuses_damaged_models) {
    CHECK(open_with(GPU_NULL, &SMALL));
    uint8_t *good, *bad;
    const size_t bytes = figure_blob(&good, &HERO_OUTFIT);
    bad = malloc(bytes);
    CHECK(model_check(good, bytes) == NULL);
    for (size_t cut = 0; cut < bytes; cut += 4 + cut / 16) CHECK(model_check(good, cut) != NULL);
#define BREAK(what) do { memcpy(bad, good, bytes); ModelBlob *b = (ModelBlob *)bad; what; const char *why = model_check(bad, bytes); CHECK(why != NULL); if (!why) printf("  accepted: %s\n", #what); } while (0)
    BREAK(b->version = 1);
    BREAK(b->vertex_count = 0);
    BREAK(b->part_count = MODEL_MAX_PARTS + 1);
    BREAK(b->vertices = 0);
    BREAK(b->vertices += 2);
    BREAK(b->indices = (uint32_t)bytes - 4);
    BREAK(b->joints = 0xFFFFFFFC);
    BREAK(b->low[1] = NAN);
    BREAK(((ModelVertex *)(bad + b->vertices))[7].position[0] = INFINITY);
    BREAK(((ModelVertex *)(bad + b->vertices))[7].joints[1] = 15);
    BREAK(((ModelVertex *)(bad + b->vertices))[7].weights[2] += 1);
    BREAK(((uint32_t *)(bad + b->indices))[5] = b->vertex_count);
    BREAK(((ModelPart *)(bad + b->parts))[1].first_index = b->index_count);
    BREAK(((ModelPart *)(bad + b->parts))[2].image = 0);
    BREAK(((ModelPart *)(bad + b->parts))[0].flags = 8);
    BREAK(memset(((ModelPart *)(bad + b->parts))[0].name, 'x', MODEL_NAME));
    BREAK(((ModelJoint *)(bad + b->joints))[3].parent = 3);
    BREAK(((ModelClip *)(bad + b->clips))[0].frames = 0);
    BREAK(((ModelClip *)(bad + b->clips))[2].poses += 4096);
    BREAK(((ModelPose *)(bad + ((ModelClip *)(bad + b->clips))[0].poses))[9].scale = NAN);
#undef BREAK
    // Random damage. What is still accepted must load and move without touching anything it should not (the sanitizers watch).
    Pcg32 r;
    pcg32_seed(&r, 3, 3);
    int accepted = 0;
    for (int i = 0; i < 3000; i++) {
        memcpy(bad, good, bytes);
        for (uint32_t k = pcg32_below(&r, 3) + 1; k > 0; k--) {
            const uint32_t at = pcg32_below(&r, 2) ? pcg32_below(&r, sizeof(ModelBlob) / 4) * 4 : pcg32_below(&r, (uint32_t)bytes / 4) * 4;
            uint32_t v = pcg32_below(&r, 3) ? pcg32_next(&r) : pcg32_below(&r, 64);
            memcpy(bad + at, &v, 4);
        }
        const Handle h = draw3d_model(bad, bytes);
        CHECK(h != 0 || draw3d_error()[0] != 0);
        if (!h) continue;
        accepted++;
        Pose3D pose;
        list3d_clear(&list);
        pose3d_sample(h, 1, 0.3f, true, &pose);
        CHECK(add3d_model(&list, &(Model3D){.model = h, .place = place3d((const float[3]){0, 0, 0}, 0, NULL), .pose = &pose}));
        Hit3D hit;
        list3d_hit(&list, (const float[3]){0, 1, 5}, (const float[3]){0, 0, -1}, &hit);
        draw3d_forget();
    }
    printf("  %d of 3000 damaged models were harmless\n", accepted);
    CHECK(accepted > 0);
    free(good), free(bad);
    close_all();
}

TEST(draw3d_pools_refuse_and_reuse) {
    Sizes3D tiny = SMALL;
    tiny.vertices = 4096, tiny.image_bytes = 1 << 20;
    CHECK(open_with(GPU_NULL, &tiny));
    const Use3D empty = draw3d_use();
    CHECK(empty.models == 0 && empty.vertices > 500 && empty.vertices < 3000);
    uint8_t *blobs[3];
    size_t sizes[3];
    Handle all[MODELS_3D + 1] = {0}, images[IMAGES_3D + 1] = {0};
    for (int i = 0; i < 3; i++) sizes[i] = box_blob(&blobs[i], 1 + (float)i, i == 2 ? 64 : 0);
    int n = 0;
    while (n <= MODELS_3D && (all[n] = draw3d_model(blobs[0], sizes[0]))) n++;
    printf("  %d boxes, then: %s\n", n, draw3d_error());
    CHECK_EQ(n, (4096 - empty.vertices) / 24);
    CHECK_EQ(draw3d_use().refused, 1);
    CHECK(!draw3d_model_replace(MODEL_BOX, blobs[0], sizes[0]));                       // the shapes are not for replacing
    CHECK(draw3d_model_replace(all[1], blobs[2], sizes[2]));                           // in its own place, although nothing else is free
    Model3DInfo info;
    CHECK(draw3d_model_info(all[1], &info) && info.high[1] == 3 && info.triangles == 12);
    CHECK(draw3d_model_info(all[2], &info) && info.high[1] == 1);
    CHECK_EQ(draw3d_use().images, 1);
    CHECK(!draw3d_model_replace(all[1], blobs[2], sizes[2] - 4) && draw3d_model_info(all[1], &info) && info.high[1] == 3);
    draw3d_forget();
    CHECK(!draw3d_model_info(all[1], &info) && draw3d_use().models == 0 && draw3d_use().image_bytes == 0 && draw3d_use().vertices == empty.vertices);
    CHECK(!add3d_model(&list, &(Model3D){.model = all[1]}) && list.refused == 1);

    uint8_t *texels = calloc(1, 256 * 256 * 4);
    n = 0;
    while (n <= IMAGES_3D && (images[n] = draw3d_image(texels, 256, 256, 0))) n++;
    CHECK_EQ(n, 3);                                 // 1 MiB, 341 KiB each with the smaller levels
    CHECK(draw3d_image_replace(images[2], texels, 128, 64, 0));
    uint32_t w, h;
    CHECK(draw3d_image_size(images[2], &w, &h) && w == 128 && h == 64);
    CHECK(!draw3d_image_replace(images[2], texels, 1024, 1024, 0) && draw3d_image_size(images[2], &w, &h) && w == 128);
    CHECK(!draw3d_image(texels, 0, 5, 0) && !draw3d_image(texels, IMAGE_SIDE_3D + 1, 1, 0));
    draw3d_forget();
    CHECK(!draw3d_image_size(images[0], &w, &h));

    // A thousand random steps. Every model must still be the box that was put there, whatever came and went around it.
    Pcg32 r;
    pcg32_seed(&r, 4, 3);
    Handle live[24] = {0};
    int kind[24] = {0};
    for (int step = 0; step < 1000; step++) {
        const uint32_t i = pcg32_below(&r, 24);
        const int k = (int)pcg32_below(&r, 3);
        if (!live[i]) live[i] = draw3d_model(blobs[k], sizes[k]);
        else CHECK(draw3d_model_replace(live[i], blobs[k], sizes[k]));
        kind[i] = k;
        if (step % 50) continue;
        for (int j = 0; j < 24; j++) {
            if (!live[j]) continue;
            const Model *m = model_find(live[j]);
            const ModelBlob *b = (const ModelBlob *)blobs[kind[j]];
            CHECK(m && memcmp(model_vertex_data(m), blobs[kind[j]] + b->vertices, b->vertex_count * sizeof(ModelVertex)) == 0);
            CHECK(m && memcmp(model_index_data(m), blobs[kind[j]] + b->indices, b->index_count * 4) == 0);
        }
    }
    for (int i = 0; i < 3; i++) free(blobs[i]);
    free(texels);
    close_all();
}

TEST(draw3d_lists_refuse_and_count) {
    CHECK(open_with(GPU_NULL, &SMALL));
    const Handle hero = figure_load(&HERO_OUTFIT);
    Pose3D pose;
    CHECK(pose3d_sample(hero, 0, 0, true, &pose));
    const Place3D here = place3d((const float[3]){0, 0, 0}, 0, NULL);
    const Model3D box = {.model = MODEL_BOX, .place = here}, figure = {.model = hero, .place = here, .pose = &pose};
    for (int i = 0; i < ITEMS_3D; i++) CHECK(add3d_model(&list, &box));
    CHECK(!add3d_model(&list, &box) && !add3d_sprite(&list, &(Sprite3D){0}));
    for (int i = 0; i < LAMPS_3D; i++) CHECK(add3d_lamp(&list, &(Lamp3D){.reach = 1}));
    CHECK(!add3d_lamp(&list, &(Lamp3D){.reach = 1}));
    for (int i = 0; i < SPARKS_3D; i++) CHECK(add3d_spark(&list, &(Spark3D){0}));
    CHECK(!add3d_spark(&list, &(Spark3D){0}));
    for (int i = 0; i < MARKS_3D; i++) CHECK(add3d_mark(&list, &(Mark3D){0}));
    CHECK(!add3d_mark(&list, &(Mark3D){0}));
    const float zero[3] = {0, 0, 0};
    for (int i = 0; i < LINES_3D; i++) CHECK(add3d_line(&list, zero, zero, 0, 1, false));
    CHECK(!add3d_line(&list, zero, zero, 0, 1, false));
    CHECK_EQ(list.refused, 6);
    CHECK_EQ(list.item_count, ITEMS_3D);

    // The largest list draws, and everything in it is drawn: 1,024 boxes are one draw.
    CHECK(gpu_begin(NULL, NULL));
    draw3d_upload(&(View3D){.list = &list, .target = target, .w = W, .h = H}, 1);
    draw3d_draw(0);
    gpu_end();
    CHECK(strstr(gpu_null_log(), "instances 0 to 1024") && strstr(gpu_null_log(), "instances 0 to 4096") && strstr(gpu_null_log(), "instances 0 to 8192"));

    list3d_clear(&list);
    uint32_t figures = 0;
    while (add3d_model(&list, &figure)) figures++;
    CHECK_EQ(figures, ITEMS_3D);                    // 15 joints each: the things run out first
    list3d_clear(&list);
    pose.count = 3;                                 // the pose of another model
    CHECK(!add3d_model(&list, &figure));
    CHECK(add3d_model(&list, &(Model3D){.model = hero, .place = here, .fade = 1}) && list.item_count == 0);      // gone, and nothing went wrong
    close_all();
}

// The order of passes and draws, without a GPU.
TEST(draw3d_null_frame) {
    CHECK(open_with(GPU_NULL, &SMALL));
    list.look.sun[0] = list.look.sun[1] = list.look.sun[2] = 0;
    list.look.bloom = 0;
    add3d_model(&list, &(Model3D){.model = MODEL_BOX, .place = place3d((const float[3]){0, 0, 0}, 0, NULL)});
    CHECK(gpu_begin(NULL, NULL));
    draw3d_upload(&(View3D){.list = &list, .target = target, .w = 320, .h = 256}, 1);
    draw3d_draw(0);
    gpu_end();
    const char *log = gpu_null_log();
    CHECK(!strstr(log, "shadow map,") && strstr(log, "pass light and depth, 320x256 of it"));
    CHECK_EQ(gpu_draw_count(), 2);                  // the box and the finish

    list.look = look3d_default();
    add3d_model(&list, &(Model3D){.model = MODEL_SPHERE, .place = place3d((const float[3]){0, 0, 0}, 0, NULL), .fade = 0.5f});
    add3d_mark(&list, &(Mark3D){.radius = 1});
    add3d_spark(&list, &(Spark3D){.at = {0, 0, -5}});
    add3d_spark(&list, &(Spark3D){.at = {0, 0, 5}});
    add3d_line(&list, (const float[3]){0, 0, 0}, (const float[3]){1, 0, 0}, 0, 1, true);
    CHECK(gpu_begin(NULL, NULL));
    draw3d_upload(&(View3D){.list = &list, .target = target, .w = W, .h = H}, 1);
    draw3d_draw(0);
    gpu_end();
    static const char *const ORDER[] = {"pass nothing and shadow map", "draw mesh_shadow", "draw mesh_shadow", "pass light and depth", "draw mesh,", "draw mark", "draw spark", "draw mesh_depth",
                                        "draw mesh_fade", "draw spark", "pass glow", "draw bloom_down", "draw bloom_up", "pass target", "draw finish", "draw line", "end\n"};
    for (size_t i = 0; i < sizeof ORDER / sizeof *ORDER; i++) {
        const char *next = strstr(log, ORDER[i]);
        CHECK(next != NULL);
        if (!next) { printf("  missing: %s\n", ORDER[i]); break; }
        log = next + 1;
    }
    close_all();
}

// ---- poses ----
TEST(draw3d_poses) {
    CHECK(open_with(GPU_NULL, &SMALL));
    const Handle hero = figure_load(&HERO_OUTFIT);
    const int32_t walk = draw3d_clip(hero, "walk"), hand = draw3d_joint(hero, "hand.R");
    CHECK(walk == 1 && hand == HAND_R && draw3d_clip(hero, "fly") == -1 && draw3d_clip_name(hero, 3) == NULL);
    CHECK(fabsf(draw3d_clip_seconds(hero, walk) - 0.7f) < 1e-6f);
    Pose3D a, b, c;
    Place3D skin[JOINTS_3D], place;

    // At rest every corner stays where it was modelled.
    CHECK(!pose3d_sample(hero, -1, 0, true, &a) && a.count == FIGURE_JOINTS);
    pose_skin(model_find(hero), &a, skin);
    const Place3D one = place3d((const float[3]){0, 0, 0}, 0, NULL);
    for (int j = 0; j < FIGURE_JOINTS; j++) for (int i = 0; i < 12; i++) CHECK(fabsf(skin[j].m[i] - one.m[i]) < 1e-5f);

    // A clip repeats, holds its last frame, and lies between its frames.
    CHECK(pose3d_sample(hero, walk, 0.1f, true, &a) && pose3d_sample(hero, walk, 0.1f + 0.7f * 3, true, &b) && pose3d_sample(hero, walk, -0.6f, true, &c));
    for (int j = 0; j < FIGURE_JOINTS; j++) for (int i = 0; i < 4; i++) {
        CHECK(fabsf(a.joints[j].rotation[i] - b.joints[j].rotation[i]) < 1e-3f);
        CHECK(fabsf(a.joints[j].rotation[i] - c.joints[j].rotation[i]) < 1e-3f);
    }
    pose3d_sample(hero, walk, 99, false, &a), pose3d_sample(hero, walk, 0.7f, false, &b);
    CHECK(memcmp(&a.joints[LEG_L], &b.joints[LEG_L], sizeof a.joints[0]) == 0);
    pose3d_sample(hero, walk, 3.0f / 30, true, &a), pose3d_sample(hero, walk, 4.0f / 30, true, &b), pose3d_sample(hero, walk, 3.5f / 30, true, &c);
    const float middle = (a.joints[LEG_L].rotation[0] + b.joints[LEG_L].rotation[0]) / 2;
    CHECK(fabsf(c.joints[LEG_L].rotation[0] - middle) < 1e-3f);

    // Blending: both ends, and q and -q are the same turn.
    c = a;
    pose3d_blend(&c, &b, 0);
    CHECK(fabsf(c.joints[LEG_L].rotation[0] - a.joints[LEG_L].rotation[0]) < 1e-6f);
    pose3d_blend(&c, &b, 1);
    CHECK(fabsf(c.joints[LEG_L].rotation[0] - b.joints[LEG_L].rotation[0]) < 1e-6f);
    for (int i = 0; i < 4; i++) b.joints[LEG_L].rotation[i] = -a.joints[LEG_L].rotation[i];
    c = a;
    pose3d_blend(&c, &b, 0.5f);
    for (int i = 0; i < 4; i++) CHECK(fabsf(c.joints[LEG_L].rotation[i] - a.joints[LEG_L].rotation[i]) < 1e-6f);

    // The place of a hand by hand: shoulder a quarter turn forward, elbow straight.
    pose3d_sample(hero, -1, 0, true, &a);
    a.joints[ARM_R].rotation[0] = -0.70710678f, a.joints[ARM_R].rotation[3] = 0.70710678f;       // y towards -z, so the arm points to +z
    CHECK(pose3d_joint(hero, &a, hand, &place) && !pose3d_joint(hero, &a, 99, &place) && pose3d_joint(hero, &a, hand, &place));
    float at[3];
    place3d_point(&place, (const float[3]){0, 0, 0}, at);
    printf("  the hand is at %.3f %.3f %.3f\n", (double)at[0], (double)at[1], (double)at[2]);
    CHECK(fabsf(at[0] + 0.39f) < 1e-3f && fabsf(at[1] - (1.38f + 0.03f)) < 1e-3f && fabsf(at[2] - (1.38f - 0.89f)) < 1e-3f);
    close_all();
}

// Layers, adding and aiming, against the same with matrices in the space of the whole model.
TEST(draw3d_poses_in_parts) {
    CHECK(open_with(GPU_NULL, &SMALL));
    const Handle hero = figure_load(&HERO_OUTFIT);
    const Model *m = model_find(hero);
    Pcg32 r;
    pcg32_seed(&r, 3, 9);
    float most = 0;
    for (int round = 0; round < 200; round++) {
        Pose3D a, b, first, c;
        const int32_t one_clip = (int32_t)pcg32_below(&r, 3), other_clip = (int32_t)pcg32_below(&r, 3);
        const float one_time = random_part(&r), other_time = random_part(&r), part = random_part(&r);
        pose3d_sample(hero, one_clip, one_time, true, &a);
        pose3d_sample(hero, other_clip, other_time, true, &b);

        c = a;
        pose3d_over(hero, &c, &b, ARM_R, part);
        for (int j = 0; j < FIGURE_JOINTS; j++) {
            Pose3D one = a;
            if (j == ARM_R || j == FOREARM_R || j == HAND_R) pose3d_blend(&one, &b, part);
            CHECK(memcmp(&c.joints[j], &one.joints[j], sizeof one.joints[j]) == 0);         // near to each other, both ways are one
        }
        // A staff that turns from one side to the other, past half a circle from the other clip: it goes on turning, and never jumps.
        Pose3D left = a, right = a, was = {0};
        const float open = random_from(&r, 1.7f, 3.0f);
        left.joints[HAND_L].rotation[1] = -eng_sinf(open / 2), left.joints[HAND_L].rotation[3] = eng_cosf(open / 2), left.joints[HAND_L].rotation[0] = left.joints[HAND_L].rotation[2] = 0;
        for (int k = 0; k <= 60; k++) {
            const float now = (float)k / 60 * 3.0f;
            right.joints[HAND_L].rotation[1] = eng_sinf(now / 2), right.joints[HAND_L].rotation[3] = eng_cosf(now / 2), right.joints[HAND_L].rotation[0] = right.joints[HAND_L].rotation[2] = 0;
            c = left, pose3d_over(hero, &c, &right, -1, 0.3f);
            if (k) CHECK(fabsf(c.joints[HAND_L].rotation[1] - was.joints[HAND_L].rotation[1]) < 0.2f);
            was = c;
        }
        c = a, pose3d_over(hero, &c, &b, -1, 1), first = a, pose3d_blend(&first, &b, 1);
        CHECK(memcmp(c.joints, first.joints, FIGURE_JOINTS * sizeof *c.joints) == 0);

        // From a moment to itself nothing is added; on top of the first moment, all of it is the later one.
        c = a, pose3d_add(hero, &c, &b, &b, -1, 1);
        for (int j = 0; j < FIGURE_JOINTS; j++) for (int k = 0; k < 4; k++) most = max3f(most, fabsf(c.joints[j].rotation[k] - a.joints[j].rotation[k]));
        c = a, pose3d_add(hero, &c, &b, &a, -1, 1);
        Place3D is[JOINTS_3D], want[JOINTS_3D];
        pose_matrices(m, &c, is), pose_matrices(m, &b, want);
        for (int j = 0; j < FIGURE_JOINTS; j++) for (int k = 0; k < 12; k++) most = max3f(most, fabsf(is[j].m[k] - want[j].m[k]));
        c = a, pose3d_add(hero, &c, &b, &a, -1, 0);
        for (int j = 0; j < FIGURE_JOINTS; j++) for (int k = 0; k < 4; k++) most = max3f(most, fabsf(c.joints[j].rotation[k] - a.joints[j].rotation[k]));

        // The aim: the joint keeps its place, and its own axes are turned as those of a thing would be.
        const float turn = random_from(&r, -3, 3), pitch = random_from(&r, -1.5f, 1.5f), s = eng_sinf(turn), k = eng_cosf(turn), t = eng_sinf(pitch), q = eng_cosf(pitch);
        c = a, pose3d_aim(hero, &c, HEAD, turn, pitch);
        pose_matrices(m, &a, want), pose_matrices(m, &c, is);
        const Place3D by = {{k, s * t, s * q, 0, 0, q, -t, 0, -s, k * t, k * q, 0}};       // around y after around x
        Place3D old = want[HEAD];
        for (int i = 0; i < 3; i++) old.m[i * 4 + 3] = 0;
        Place3D turned = place3d_mul(&by, &old);
        for (int i = 0; i < 3; i++) turned.m[i * 4 + 3] = want[HEAD].m[i * 4 + 3];
        for (int i = 0; i < 12; i++) most = max3f(most, fabsf(is[HEAD].m[i] - turned.m[i]));
        for (int i = 0; i < 12; i++) CHECK(is[SPINE].m[i] == want[SPINE].m[i]);
    }
    CHECK(most < 2e-4f);
    Pose3D same, before;
    pose3d_sample(hero, 0, 0, true, &same), before = same;
    pose3d_over(hero, &same, &before, 99, 1), pose3d_aim(hero, &same, 99, 1, 1), pose3d_aim(hero, &same, -1, 1, 1), pose3d_add(hero, &same, &before, &before, 99, 1);
    CHECK(memcmp(&same, &before, sizeof same.joints[0] * FIGURE_JOINTS) == 0);
    close_all();
}

// ---- rays ----
static void random_room(List3D *l, Pcg32 *r, Handle figure, Handle image, uint32_t things) {
    list3d_clear(l);
    for (uint32_t i = 0; i < things; i++) {
        const float x = random_from(r, -4, 4), z = random_from(r, -4, 4), at[3] = {x, 0, z}, turn = random_from(r, -4, 4);
        float size[3];
        for (int k = 0; k < 3; k++) size[k] = random_from(r, 0.5f, 1.4f);
        // Colours that the tone curve leaves far apart: 5 steps each of red, green and blue.
        const uint32_t id = i + 1, color = 0xFF000000u | (40 + 45 * (id % 5)) | (40 + 45 * (id / 5 % 5)) << 8 | (40 + 45 * (id / 25 % 5)) << 16;
        if (i % 4 == 3) {
            add3d_sprite(l, &(Sprite3D){.image = image, .at = {at[0], 0.01f, at[2]}, .width = size[0], .height = size[1] * 1.5f, .turn = random_from(r, -0.5f, 0.5f), .tint = color, .flags = UNLIT_3D, .id = id});
            continue;
        }
        Pose3D pose;
        const int32_t clip = (int32_t)pcg32_below(r, 3);
        pose3d_sample(figure, clip, random_part(r) * 2, true, &pose);
        const bool person = i % 4 == 0;
        add3d_model(l, &(Model3D){.model = person ? figure : MODEL_BOX + pcg32_below(r, MODEL_SHAPES), .place = place3d(at, turn, size), .pose = person ? &pose : NULL, .flash = color, .flags = UNLIT_3D, .id = id});
    }
}

TEST(draw3d_rays_against_every_triangle) {
    CHECK(open_with(GPU_NULL, &SMALL));
    const Handle hero = figure_load(&HERO_OUTFIT);
    Pcg32 r;
    pcg32_seed(&r, 5, 3);
    int hits = 0;
    for (int round = 0; round < 12; round++) {
        random_room(&list, &r, hero, 0, 36);
        list.refused = 0;
        for (int i = 0; i < 60; i++) {
            float from[3], way[3];
            for (int k = 0; k < 3; k++) from[k] = k == 1 ? random_from(&r, 0.2f, 8) : random_from(&r, -8, 8);
            for (int k = 0; k < 3; k++) way[k] = (k == 1 ? random_from(&r, 0, 1.5f) : random_from(&r, -4, 4)) - from[k];
            unit3(way);
            Hit3D hit;
            const bool any = list3d_hit(&list, from, way, &hit);
            float nearest = 1e9f, normal[3];
            for (uint32_t k = 0; k < list.item_count; k++) if (!list.items[k].sprite) model_hit(&list, &list.items[k], from, way, false, &nearest, normal);     // the slow reference
            CHECK(any == (nearest < 1e9f) && (!any || hit.distance == nearest));
            hits += any;
            CHECK(!any || (dot3(hit.normal, way) <= 0 && fabsf(sqrtf(dot3(hit.normal, hit.normal)) - 1) < 1e-4f));
        }
    }
    printf("  %d of 720 rays hit something\n", hits);
    CHECK(hits > 200 && hits < 700);

    list3d_clear(&list);                            // by hand: a box of 2 m, 3 m to the left
    add3d_model(&list, &(Model3D){.model = MODEL_BOX, .place = place3d((const float[3]){-3, 0, 0}, 0, (const float[3]){2, 2, 2}), .id = 77});
    Hit3D hit;
    CHECK(list3d_hit(&list, (const float[3]){5, 1, 0}, (const float[3]){-1, 0, 0}, &hit) && hit.id == 77 && !hit.sprite);
    CHECK(fabsf(hit.distance - 7) < 1e-4f && fabsf(hit.at[0] + 2) < 1e-4f && fabsf(hit.normal[0] - 1) < 1e-4f);
    CHECK(!list3d_hit(&list, (const float[3]){5, 2.1f, 0}, (const float[3]){-1, 0, 0}, &hit));
    CHECK(!list3d_hit(&list, (const float[3]){-3, 1, 0}, (const float[3]){-1, 0, 0}, &hit));        // from inside one sees out
    close_all();
}

static uint32_t id_at(int x, int y) {                // what a ray through the middle of a pixel of `list` hits
    float from[3], way[3];
    Hit3D hit;
    camera3d_ray(&list.camera, (float)x + 0.5f, (float)y + 0.5f, W, H, from, way);
    return list3d_hit(&list, from, way, &hit) ? hit.id : 0;
}

// The strongest test: a pixel must show the thing that a ray through it hits first. So the camera, the order of depth, sprites
// between models, back faces and skinning on the GPU all agree with the CPU.
TEST(draw3d_gpu_shows_what_rays_hit) {
    if (!on_gpu()) return;
    const Handle hero = figure_load(&HERO_OUTFIT);
    const uint8_t white[4] = {255, 255, 255, 255};
    const Handle image = draw3d_image(white, 1, 1, IMAGE_NEAREST);
    Pcg32 r;
    pcg32_seed(&r, 6, 3);
    for (int round = 0; round < 4; round++) {
        plain_look(&list);
        const float turn = random_from(&r, -3, 3), tilt = random_from(&r, 0.2f, 1.2f);
        list.camera = (Camera3D){.at = {0, 0.5f, 0}, .distance = 14, .turn = turn, .tilt = tilt, .angle = round < 3 ? 0.6f : 0, .height = 9};
        random_room(&list, &r, hero, image, 60);
        CHECK_EQ(list.refused, 0);
        uint32_t colors[61][3] = {{0}};
        shoot(&list, 1, true);
        for (uint32_t i = 1; i <= 60; i++) {
            float light[3], out[3];
            light3d(0xFF000000u | (40 + 45 * (i % 5)) | (40 + 45 * (i / 5 % 5)) << 8 | (40 + 45 * (i / 25 % 5)) << 16, 1, light);
            screen_reference(light, 1, out);
            for (int k = 0; k < 3; k++) colors[i][k] = (uint32_t)(out[k] + 0.5f);
        }
        int wrong = 0, inside = 0, hit = 0;
        for (int y = 2; y < H; y += 4) for (int x = 2; x < W; x += 4) {      // a ray for each of these pixels; half a million would take minutes
            const uint32_t id = id_at(x, y);
            const uint8_t *p = pixel((uint32_t)x, (uint32_t)y);
            hit += id > 0;
            bool same = true, alone = true;
            for (int k = 0; k < 3; k++) same &= abs((int)p[k] - (int)colors[id][k]) <= 2;
            if (same) continue;
            wrong++;
            for (int k = 0; k < 9; k++) alone &= id_at(x + k % 3 - 1, y + k / 3 - 1) == id;
            inside += alone;                        // wrong although no edge is near
        }
        printf("  round %d: %d pixels show a thing, %d differ at an edge, %d elsewhere\n", round, hit, wrong - inside, inside);
        CHECK(hit > 3000 && wrong < hit / 200 && inside == 0);
    }
    close_all();
}

// ---- light ----
// A ground of 40 m that fills the picture, and the light that one pixel must have.
static void ground(List3D *l, uint32_t tint, uint32_t flags) {
    add3d_model(l, &(Model3D){.model = MODEL_PLANE, .place = place3d((const float[3]){0, 0, 0}, 0, (const float[3]){40, 1, 40}), .tint = tint, .flags = flags | NO_SHADOW_3D});
}

TEST(draw3d_gpu_light_at_known_angles) {
    if (!on_gpu()) return;
    float worst = 0;
    const float up[3] = {0, 1, 0}, zero[3] = {0, 0, 0};
    for (int angle = 0; angle <= 100; angle += 10) for (int edge = 0; edge <= 2; edge++) {
        plain_look(&list);
        const float a = (float)angle * 0.0174532925f;
        list.look = (Look3D){.sun_way = {eng_sinf(a) * 3, -eng_cosf(a) * 3, 0}, .sun = {0.9f, 0.7f, 0.5f}, .sky = {0.10f, 0.15f, 0.25f}, .ground = {0.2f, 0, 0}, .edge = (float)edge / 2, .exposure = 1};
        ground(&list, 0xFFC0D0E0, 0);
        shoot(&list, 1, false);
        float color[3], light[3], want[3];
        light_reference(&list.look, NULL, 0, zero, up, 1, light);
        light3d(0xFFC0D0E0, 1, color);
        for (int i = 0; i < 3; i++) light[i] *= color[i];
        screen_reference(light, 1, want);
        const float d = worst_channel(pixel(W / 2, H / 2), want);
        worst = max3f(worst, d);
        if (d > 1.6f) printf("  %d degrees, edge %d: %d %d %d, not %.1f %.1f %.1f\n", angle, edge, pixel(320, 256)[0], pixel(320, 256)[1], pixel(320, 256)[2], (double)want[0], (double)want[1], (double)want[2]);
    }
    printf("  the largest difference to the formula is %.2f of 255\n", (double)worst);
    CHECK(worst <= 1.6f);                           // half a step of noise, half of rounding, and the texture of light has 11 bits
    close_all();
}

TEST(draw3d_gpu_lamps_at_known_distances) {
    if (!on_gpu()) return;
    plain_look(&list);
    list.camera.distance = 12;
    list.look.sky[2] = 0.02f;
    list.look.edge = 0.4f;
    ground(&list, 0xFFFFFFFF, 0);
    add3d_lamp(&list, &(Lamp3D){.at = {-1.5f, 1.2f, 0}, .reach = 4, .light = {2, 1, 0.4f}});
    add3d_lamp(&list, &(Lamp3D){.at = {2, 0.4f, 1}, .reach = 2, .light = {0.2f, 0.6f, 1.5f}});
    shoot(&list, 1, false);
    float worst = 0;
    int dark = 0;
    for (uint32_t y = 8; y < H; y += 16) for (uint32_t x = 8; x < W; x += 16) {
        float from[3], way[3], light[3], want[3];
        camera3d_ray(&list.camera, (float)x + 0.5f, (float)y + 0.5f, (float)W, (float)H, from, way);
        const float far = -from[1] / way[1], p[3] = {from[0] + way[0] * far, 0, from[2] + way[2] * far};
        light_reference(&list.look, list.lamps, list.lamp_count, p, (const float[3]){0, 1, 0}, 1, light);
        screen_reference(light, 1, want);
        worst = max3f(worst, worst_channel(pixel(x, y), want));
        dark += light[0] < 1e-4f;                   // beyond the reach of both nothing at all arrives
    }
    printf("  the largest difference to the formula is %.2f of 255, %d points are out of reach\n", (double)worst, dark);
    CHECK(worst <= 1.8f && dark > 20);

    // 32 lamps, each over its own spot: every one is used.
    plain_look(&list);
    list.camera.distance = 20;
    ground(&list, 0xFFFFFFFF, 0);
    for (int i = 0; i < 32; i++) add3d_lamp(&list, &(Lamp3D){.at = {(float)(i % 8) * 1.5f - 5.25f, 0.3f, (float)(i / 8) * 1.5f - 2.25f}, .reach = 0.7f, .light = {0.5f, 0.5f, 0.5f}});
    shoot(&list, 1, false);
    for (int i = 0; i < 32; i++) {
        float px, py;
        camera3d_pixel(&list.camera, (const float[3]){list.lamps[i].at[0], 0, list.lamps[i].at[2]}, (float)W, (float)H, &px, &py);
        CHECK(pixel((uint32_t)px, (uint32_t)py)[1] > 100);
    }
    close_all();
}

TEST(draw3d_gpu_tone_curve) {
    if (!on_gpu()) return;
    static const uint32_t COLORS[] = {0xFFFFFFFF, 0xFF808080, 0xFF2040F0, 0xFFF0A010, 0xFF101010, 0xFF00C000};
    float worst = 0;
    for (int c = 0; c < 6; c++) for (float exposure = 0.05f; exposure < 40; exposure *= 2.1f) {
        plain_look(&list);
        list.look.exposure = exposure;
        ground(&list, COLORS[c], UNLIT_3D);
        shoot(&list, 1, false);
        float light[3], want[3];
        light3d(COLORS[c], 1, light);
        screen_reference(light, exposure, want);
        worst = max3f(worst, worst_channel(pixel(100, 300), want));
    }
    printf("  the largest difference to the formula is %.2f of 255\n", (double)worst);
    CHECK(worst <= 1.6f);

    // Glow only moves light around: a picture of one colour stays that colour. And the corners get darker as they should.
    plain_look(&list);
    list.look.bloom = 0.5f;
    ground(&list, 0xFF6090C0, UNLIT_3D);
    shoot(&list, 1, false);
    float light[3], want[3];
    light3d(0xFF6090C0, 1, light);
    screen_reference(light, 1, want);
    for (uint32_t y = 0; y < H; y += 73) for (uint32_t x = 0; x < W; x += 71) CHECK(worst_channel(pixel(x, y), want) <= 2);
    CHECK(worst_channel(pixel(0, 0), want) <= 2 && worst_channel(pixel(W - 1, H - 1), want) <= 2);
    list.look.bloom = 0, list.look.vignette = 0.5f;
    shoot(&list, 1, false);
    CHECK(worst_channel(pixel(W / 2, H / 2), want) <= 1.6f);
    screen_reference(light, 0.5f * 1.002f, want);
    CHECK(worst_channel(pixel(0, 0), want) <= 2);
    close_all();
}

// The mood of a room: colours, contrast, and a glass before the dark and the bright parts, as the formula in finish.hlsl says it.
TEST(draw3d_gpu_mood) {
    if (!on_gpu()) return;
    static const uint32_t COLORS[] = {0xFFE8E0D0, 0xFF808080, 0xFF2040F0, 0xFFF0A010, 0xFF202830, 0xFF00C000};
    static const struct { float color, contrast, dark[3], bright[3]; } MOODS[] = {
        {-1, 0, {0}, {0}}, {0.6f, 0, {0}, {0}}, {0, 0.5f, {0}, {0}}, {0, -0.5f, {0}, {0}}, {0, 0, {0.5f, 0.4f, 0}, {0, 0.1f, 0.3f}}, {-0.4f, 0.2f, {0.3f, 0.2f, 0}, {0, 0, 0.2f}}, {-7, 9, {-3, 0, 0}, {0, 0, 0}}};
    float worst = 0;
    for (int c = 0; c < 6; c++) for (int m = 0; m < 7; m++) {
        plain_look(&list);
        ground(&list, COLORS[c], UNLIT_3D);
        list.look.more_color = MOODS[m].color, list.look.more_contrast = MOODS[m].contrast;
        memcpy(list.look.dark_off, MOODS[m].dark, sizeof MOODS[m].dark), memcpy(list.look.bright_off, MOODS[m].bright, sizeof MOODS[m].bright);
        shoot(&list, 1, false);
        float light[3], plain[3], want[3];
        light3d(COLORS[c], 1, light);
        screen_reference(light, 1, plain);
        const float strong = 1 + fminf(fmaxf(MOODS[m].color, -1), 1), hard = 1 + fminf(fmaxf(MOODS[m].contrast, -1), 1);
        const float bright = (0.2126f * plain[0] + 0.7152f * plain[1] + 0.0722f * plain[2]) / 255, part = bright * bright * (3 - 2 * bright);
        for (int i = 0; i < 3; i++) {
            const float dark = 1 - fmaxf(MOODS[m].dark[i], 0), light_part = 1 - MOODS[m].bright[i];
            const float x = ((bright + (plain[i] / 255 - bright) * strong) - 0.45f) * hard + 0.45f;
            want[i] = 255 * fminf(fmaxf(x * (dark + (light_part - dark) * part), 0), 1);
        }
        worst = max3f(worst, worst_channel(pixel(100, 300), want));
    }
    printf("  the largest difference to the formula is %.2f of 255\n", (double)worst);
    CHECK(worst <= 1.6f);
    close_all();
}

TEST(draw3d_gpu_fog_by_distance) {
    if (!on_gpu()) return;
    float worst = 0;
    for (int flat = 0; flat < 2; flat++) for (int d = 1; d <= 13; d += 2) {
        const float thin = d % 4 == 1 ? 0 : 0.25f;  // how much shows through
        plain_look(&list);
        list.look.fog_thin = thin, list.look.behind[0] = 0.9f;                    // this one is behind the ground and counts for nothing
        list.look.fog[0] = 0.1f, list.look.fog[1] = 0.2f, list.look.fog[2] = 0.4f, list.look.fog_from = 3, list.look.fog_to = 11;
        list.camera.distance = (float)d;
        if (flat) list.camera.angle = 0, list.camera.height = 5;
        ground(&list, 0xFF4080FF, UNLIT_3D);
        shoot(&list, 1, false);
        for (uint32_t x = 20; x < W; x += 150) {
            float from[3], way[3], light[3], want[3], px, py;
            camera3d_ray(&list.camera, (float)x + 0.5f, 256.5f, (float)W, (float)H, from, way);
            camera3d_pixel(&list.camera, from, 1, 1, &px, &py);
            const float t = smooth(3, 11, flat ? (float)d : -from[1] / way[1]) * (1 - thin);     // a flat camera measures straight ahead
            light3d(0xFF4080FF, 1, light);
            for (int i = 0; i < 3; i++) light[i] += (list.look.fog[i] - light[i]) * t;
            screen_reference(light, 1, want);
            worst = max3f(worst, worst_channel(pixel(x, 256), want));
        }
    }
    printf("  the largest difference to the formula is %.2f of 255\n", (double)worst);
    CHECK(worst <= 1.8f);
    list3d_clear(&list);                            // nothing there: the colour of the fog
    shoot(&list, 1, false);
    float want[3];
    screen_reference(list.look.fog, 1, want);
    CHECK(worst_channel(pixel(5, 5), want) <= 1.6f);                             // the last one was thick, as d was 13
    float mixed[3];                                 // through thin fog: a part of what is behind it
    list.look.fog_thin = 0.5f, list.look.behind[1] = 0.6f;
    for (int i = 0; i < 3; i++) mixed[i] = (list.look.fog[i] + list.look.behind[i]) / 2;
    shoot(&list, 1, false);
    screen_reference(mixed, 1, want);
    CHECK(worst_channel(pixel(5, 5), want) <= 1.6f);
    list.look.fog_to = 0;                           // no fog: `fog` alone is what one sees where nothing is
    shoot(&list, 1, false);
    screen_reference(list.look.fog, 1, want);
    CHECK(worst_channel(pixel(5, 5), want) <= 1.6f);
    close_all();
}

// The sun straight above, a plate in the air: across the edge of its shadow light grows as the 5x5 tent says.
TEST(draw3d_gpu_shadow_edge) {
    if (!on_gpu()) return;
    plain_look(&list);
    const float sun[3] = {0.6f, 0.6f, 0.6f};
    memcpy(list.look.sun, sun, sizeof sun);
    list.camera = (Camera3D){.at = {1, 0, 0}, .distance = 1.2f, .tilt = 1.57079633f, .angle = 0.4f};
    ground(&list, 0xFFFFFFFF, 0);
    add3d_model(&list, &(Model3D){.model = MODEL_BOX, .place = place3d((const float[3]){-1, 2, 0}, 0, (const float[3]){4, 0.1f, 6})});       // ends at x = 1, above the eye
    shoot(&list, 1, true);
    float rows[3][4], texel, worst = 0, left = 0, right = 0;
    sun_numbers(&list.camera, (float)W / (float)H, &list.look, rows, &texel);
    for (uint32_t x = 0; x < W; x++) {
        float from[3], way[3], light[3], want[3], sum = 0;
        camera3d_ray(&list.camera, (float)x + 0.5f, 200.5f, (float)W, (float)H, from, way);
        const float p[3] = {from[0] - way[0] * from[1] / way[1], 0, from[2] - way[2] * from[1] / way[1]};
        // Texels whose middle is under the plate are dark. Weights 1 2 3 2 1 slide with the point.
        const float t = (rows[0][0] * p[0] + rows[0][3]) * 2048 - 0.5f, first = floorf(t), s = t - first;
        const float weight[6] = {1 - s, 2 - s, 3 - s, 2 + s, 1 + s, s};
        for (int k = 0; k < 6; k++) {
            const float middle = ((first + (float)k - 2 + 0.5f) / 2048 - rows[0][3]) / rows[0][0];
            sum += middle > 1 ? weight[k] / 9 : 0;
        }
        light_reference(&list.look, NULL, 0, p, (const float[3]){0, 1, 0}, sum, light);
        screen_reference(light, 1, want);
        worst = max3f(worst, worst_channel(pixel(x, 200), want));
        if (sum == 0) left = p[0];
        if (sum < 0.999f) right = p[0];
    }
    printf("  a texel is %.1f mm, the soft edge goes from %.3f m to %.3f m, the largest difference is %.2f of 255\n", (double)texel * 1000, (double)left, (double)right, (double)worst);
    CHECK(worst <= 4);                              // the sampler mixes with 8 bits
    CHECK(left < 1 && right > 1 && right - left < 7 * texel);
    CHECK(pixel(0, 200)[0] < 10);
    close_all();
}

// An empty floor in a slanted sun has nothing that could shade it, so it is one even colour. The edge of a shadow is wide, and a floor
// that is compared with one depth only shades itself in rings.
TEST(draw3d_gpu_floor_does_not_shade_itself) {
    if (!on_gpu()) return;
    for (int step = 0; step < 12; step++) {
        plain_look(&list);
        const float sun[3] = {0.6f, 0.6f, 0.6f}, height = 0.35f + 0.1f * (float)step, turn = 0.7f * (float)step;
        memcpy(list.look.sun, sun, sizeof sun);
        const float way[3] = {eng_cosf(height) * eng_sinf(turn), -eng_sinf(height), eng_cosf(height) * eng_cosf(turn)};     // where the light goes
        memcpy(list.look.sun_way, way, sizeof way);
        list.camera = (Camera3D){.at = {0.3f, 0, 0.2f}, .distance = 18, .tilt = 0.96f, .turn = 0.3f * (float)step, .angle = 0.5f};
        add3d_model(&list, &(Model3D){.model = MODEL_PLANE, .place = place3d((const float[3]){0, 0, 0}, 0, (const float[3]){40, 1, 40})});       // unlike `ground` it throws a shadow
        shoot(&list, 1, true);
        float light[3], want[3], worst = 0;
        light_reference(&list.look, NULL, 0, (const float[3]){0}, (const float[3]){0, 1, 0}, 1, light);
        screen_reference(light, 1, want);
        for (uint32_t y = 0; y < H; y += 3) for (uint32_t x = 0; x < W; x++) worst = max3f(worst, worst_channel(pixel(x, y), want));
        if (worst > 1.6f) printf("  sun %.2f above the floor, turned by %.2f: %.1f of 255\n", (double)height, (double)turn, (double)worst);
        CHECK(worst <= 1.6f);                       // half a step of noise, half of rounding, and the texture of light has 11 bits
    }
    close_all();
}

// Boxes of a posed figure and stretched shapes, lit: each pixel has the light of the normal that the ray finds.
TEST(draw3d_gpu_normals_follow_the_pose) {
    if (!on_gpu()) return;
    Maker *m = maker_new();
    maker_part(m, "boxes", -1, 0, 0, 0, 0);
    maker_joint(m, "low", -1, 0, 0, 0), maker_joint(m, "middle", 0, 0, 1, 0), maker_joint(m, "top", 1, 0, 2, 0);
    for (int j = 0; j < 3; j++) m->joint = m->next_joint = (uint8_t)j, maker_box(m, 0, (float)j, 0, 0.9f - 0.2f * (float)j, 0.9f, 0.7f, 0);
    m->clip_count = 1, m->clips[0].frames = 1;
    for (int j = 0; j < 3; j++) {
        ModelPose *p = &m->clips[0].poses[0][j];
        *p = (ModelPose){.position = {0, j ? 1 : 0, 0}, .scale = j == 1 ? 0.8f : 1};
        maker_turn(p, 0.35f, 0.5f, 0.3f);
    }
    const Handle tower = maker_load(m);
    plain_look(&list);
    list.camera = (Camera3D){.at = {0, 1.2f, 0}, .distance = 7, .turn = 0.5f, .tilt = 0.5f, .angle = 0.7f};
    list.look = (Look3D){.sun_way = {-0.5f, -0.8f, -0.4f}, .sun = {0.7f, 0.6f, 0.5f}, .sky = {0.1f, 0.15f, 0.25f}, .ground = {0.12f, 0.05f, 0.02f}, .edge = 0.3f, .exposure = 1};
    Pose3D pose;
    CHECK(pose3d_sample(tower, 0, 0, true, &pose));
    for (int i = 0; i < 3; i++) add3d_model(&list, &(Model3D){.model = tower, .place = place3d((const float[3]){(float)i * 2 - 2, 0, 0}, (float)i, (const float[3]){1, i == 1 ? 0.5f : 1, i == 2 ? 1.6f : 1}), .pose = &pose, .flags = NO_SHADOW_3D, .id = 1});
    shoot(&list, 1, true);
    int wrong = 0, seen = 0;
    float worst = 0;
    for (uint32_t y = 2; y < H - 2; y += 3) for (uint32_t x = 2; x < W - 2; x += 3) {
        float from[3], way[3], light[3], want[3];
        Hit3D hit, around[4];
        camera3d_ray(&list.camera, (float)x + 0.5f, (float)y + 0.5f, (float)W, (float)H, from, way);
        if (!list3d_hit(&list, from, way, &hit)) continue;
        bool edge = false;
        for (int k = 0; k < 4; k++) {
            camera3d_ray(&list.camera, (float)x + (k & 1 ? 1.5f : -0.5f), (float)y + (k & 2 ? 1.5f : -0.5f), (float)W, (float)H, from, way);
            edge |= !list3d_hit(&list, from, way, &around[k]) || dot3(around[k].normal, hit.normal) < 0.999f;
        }
        if (edge) continue;
        light_reference(&list.look, NULL, 0, hit.at, hit.normal, 1, light);
        screen_reference(light, 1, want);
        const float d = worst_channel(pixel(x, y), want);
        worst = max3f(worst, d);
        seen++, wrong += d > 3;
    }
    printf("  %d pixels, the largest difference to the formula is %.2f of 255\n", seen, (double)worst);
    CHECK(seen > 2000 && wrong == 0);               // normals have 8 bits per part
    close_all();
}

// ---- sprites, order, marks, lines ----
TEST(draw3d_gpu_sprite_rectangle) {
    if (!on_gpu()) return;
    const uint8_t two[2 * 2 * 4] = {255, 0, 0, 255, 0, 255, 0, 255, 0, 0, 255, 255, 255, 255, 255, 255};
    const Handle image = draw3d_image(two, 2, 2, IMAGE_NEAREST);
    for (int round = 0; round < 6; round++) {
        plain_look(&list);
        list.camera = (Camera3D){.at = {0, 0, 0}, .distance = 8, .turn = (float)round, .tilt = 0.25f * (float)round, .angle = round == 5 ? 0 : 0.6f, .height = 9};
        const Axes3D a = camera_axes(&list.camera);
        const Sprite3D s = {.image = image, .at = {0.7f, 0, -0.4f}, .width = 1.3f, .height = 2.1f, .flags = UNLIT_3D};
        add3d_sprite(&list, &s);
        shoot(&list, 1, true);
        // It is parallel to the screen: its foot gives the place, its distance the size, and nothing else matters.
        const float d[3] = {s.at[0] - a.eye[0], s.at[1] - a.eye[1], s.at[2] - a.eye[2]};
        const float per_metre = (float)H / 2 / (a.tan_half > 0 ? dot3(d, a.forward) * a.tan_half : list.camera.height / 2);
        const float middle = (float)W / 2 + dot3(d, a.right) * per_metre, low = (float)H / 2 - dot3(d, a.up) * per_metre;
        const float want[4] = {middle - 0.65f * per_metre, low - 2.1f * per_metre, middle + 0.65f * per_metre, low};
        uint32_t box[4] = {W, H, 0, 0};
        for (uint32_t y = 0; y < H; y++) for (uint32_t x = 0; x < W; x++) {
            const uint8_t *p = pixel(x, y);
            if (p[0] + p[1] + p[2] < 60) continue;
            box[0] = x < box[0] ? x : box[0], box[1] = y < box[1] ? y : box[1], box[2] = x + 1 > box[2] ? x + 1 : box[2], box[3] = y + 1 > box[3] ? y + 1 : box[3];
        }
        for (int i = 0; i < 4; i++) {
            CHECK(fabsf((float)box[i] - want[i]) <= 1);
            if (fabsf((float)box[i] - want[i]) > 1) printf("  round %d, side %d: %u, not %.1f\n", round, i, box[i], (double)want[i]);
        }
        const uint32_t x0 = (uint32_t)(want[0] + 4), x1 = (uint32_t)(want[2] - 4), y0 = (uint32_t)(want[1] + 4), y1 = (uint32_t)(want[3] - 4);
        CHECK(pixel(x0, y0)[0] > 200 && pixel(x0, y0)[1] < 60 && pixel(x1, y0)[1] > 200 && pixel(x0, y1)[2] > 200 && pixel(x1, y1)[0] > 200);
    }
    // Lying, with the top towards -z, seen from above. Mirrored, left and right change places.
    plain_look(&list);
    add3d_sprite(&list, &(Sprite3D){.image = image, .width = 2, .height = 2, .flags = UNLIT_3D | LYING_3D});
    shoot(&list, 1, true);
    CHECK(pixel(300, 200)[0] > 200 && pixel(300, 200)[1] < 60 && pixel(340, 200)[1] > 200 && pixel(300, 300)[2] > 200);
    plain_look(&list);
    add3d_sprite(&list, &(Sprite3D){.image = image, .width = 2, .height = 2, .flags = UNLIT_3D | LYING_3D | MIRROR_3D});
    shoot(&list, 1, true);
    CHECK(pixel(300, 200)[1] > 200 && pixel(340, 200)[0] > 200 && pixel(340, 200)[1] < 60);
    close_all();
}

static void over(float under[3], uint32_t color, float alpha) {
    float light[3];
    light3d(color, 1, light);
    for (int i = 0; i < 3; i++) under[i] += (light[i] - under[i]) * alpha;
}

TEST(draw3d_gpu_blends_from_far_to_near) {
    if (!on_gpu()) return;
    const uint8_t half[4] = {255, 255, 255, 128};
    const Handle image = draw3d_image(half, 1, 1, 0);
    for (int swap = 0; swap < 2; swap++) {
        plain_look(&list);
        list.camera = (Camera3D){.at = {0, 0.5f, 0}, .distance = 6, .angle = 0.3f};
        for (int k = 0; k < 4; k++) switch (swap ? 3 - k : k) {        // whatever the order of adding
        case 0: add3d_model(&list, &(Model3D){.model = MODEL_BOX, .place = place3d((const float[3]){0, -5, -4}, 0, (const float[3]){20, 20, 1}), .tint = 0xFF804020, .flags = UNLIT_3D}); break;
        case 1: add3d_model(&list, &(Model3D){.model = MODEL_BOX, .place = place3d((const float[3]){0, -1, -2}, 0, (const float[3]){3, 3, 1}), .tint = 0xFF2080F0, .fade = 0.6f, .flags = UNLIT_3D}); break;
        case 2: add3d_sprite(&list, &(Sprite3D){.image = image, .at = {0, -1, 0}, .width = 3, .height = 3, .tint = 0xFF40F040, .flags = UNLIT_3D}); break;
        default: add3d_spark(&list, &(Spark3D){.at = {0, 0.5f, 2}, .size = 1, .color = 0x80FFFFFF, .cover = 1}); break;
        }
        shoot(&list, 1, true);
        float light[3], want[3];
        light3d(0xFF804020, 1, light);
        over(light, 0xFF2080F0, 0.4f);              // only the front of the box: its back does not show through
        over(light, 0xFF40F040, 128.0f / 255);
        screen_reference(light, 1, want);
        CHECK(worst_channel(pixel(W / 2 + 250, H / 2), want) <= 2);
        over(light, 0xFFFFFFFF, 128.0f / 255);      // the middle of the spark
        screen_reference(light, 1, want);
        CHECK(worst_channel(pixel(W / 2, H / 2), want) <= 2.5f);
    }
    plain_look(&list);                              // light is added, and a flash covers
    ground(&list, 0xFF404040, UNLIT_3D);
    add3d_spark(&list, &(Spark3D){.at = {0, 0.5f, 0}, .size = 1, .color = 0xFF2040A0, .glow = 0.5f});
    add3d_model(&list, &(Model3D){.model = MODEL_BOX, .place = place3d((const float[3]){1.2f, 0, 0}, 0, (const float[3]){0.6f, 0.6f, 0.6f}), .tint = 0xFF000001, .flash = 0x80FFFFFF, .flags = UNLIT_3D});
    shoot(&list, 1, true);
    float light[3], more[3], want[3], px, py;
    light3d(0xFF404040, 1, light), light3d(0xFF2040A0, 0.5f, more);
    for (int i = 0; i < 3; i++) light[i] += more[i];
    screen_reference(light, 1, want);
    CHECK(worst_channel(pixel(W / 2, H / 2), want) <= 2);
    camera3d_pixel(&list.camera, (const float[3]){1.2f, 0.6f, 0}, (float)W, (float)H, &px, &py);
    for (int i = 0; i < 3; i++) light[i] = 128.0f / 255;
    screen_reference(light, 1, want);
    CHECK(worst_channel(pixel((uint32_t)px, (uint32_t)py), want) <= 2);
    close_all();
}

TEST(draw3d_gpu_marks_and_lines) {
    if (!on_gpu()) return;
    plain_look(&list);
    const Mark3D ring = {.kind = MARK_RING, .radius = 1, .width = 0.2f, .color = 0xFFFFFFFF}, arc = {.kind = MARK_ARC, .at = {0, 0, 0}, .radius = 0.7f, .width = 0.02f, .turn = 1.57079633f, .open = 1, .fill = 0.5f, .color = 0xFF0000FF};
    add3d_mark(&list, &ring), add3d_mark(&list, &arc);
    shoot(&list, 1, true);
    const float per_metre = (float)H / 2 / (5 * eng_sinf(0.3f) / eng_cosf(0.3f)), cx = (float)W / 2, cy = (float)H / 2;
#define SEEN(x, z) pixel((uint32_t)(cx + (x) * per_metre), (uint32_t)(cy + (z) * per_metre))       /* metres on the ground, seen from above */
    CHECK(SEEN(0.9f, 0)[1] > 200 && SEEN(0, -0.9f)[1] > 200 && SEEN(0.75f, 0)[1] < 5 && SEEN(1.05f, 0)[1] < 5);
    CHECK(SEEN(0.2f, 0)[0] > SEEN(0.5f, 0)[0] + 20 && SEEN(0.5f, 0)[0] > 40);                       // filled to a half
    CHECK(SEEN(-0.3f, 0)[0] < 5 && SEEN(0, 0.4f)[0] < 5);                                          // it opens to +x only
    CHECK(SEEN(0.4f * eng_cosf(0.45f), 0.4f * eng_sinf(0.45f))[0] > 40 && SEEN(0.4f * eng_cosf(0.55f), 0.4f * eng_sinf(0.55f))[0] < 5);    // half of 1 to each side

    // Lines keep their colour under fog, exposure and glow, are as wide as they say, and hide behind things unless they are on top.
    plain_look(&list);
    list.look = look3d_default();
    list.look.exposure = 3, list.look.fog_from = 0, list.look.fog_to = 2;
    list.camera = (Camera3D){.at = {0, 0.5f, 0}, .distance = 6, .angle = 0.3f};
    add3d_model(&list, &(Model3D){.model = MODEL_BOX, .place = place3d((const float[3]){0, 0, 0}, 0, NULL)});
    add3d_line(&list, (const float[3]){-1, 0.7f, -1}, (const float[3]){1, 0.7f, -1}, 0xFF20C040, 3, false);
    add3d_line(&list, (const float[3]){-1, 0.3f, -1}, (const float[3]){1, 0.3f, -1}, 0xFFC04020, 5, true);
    add3d_line(&list, (const float[3]){0, 0.5f, 0.6f}, (const float[3]){0, 0.5f, 40}, 0xFFFFFFFF, 3, true);       // through the eye and behind it
    for (int scale = 1; scale <= 2; scale++) {
        shoot(&list, (float)scale / 2, false);
        int wide = 0, hidden = 0, top = 0;
        float px, py;
        camera3d_pixel(&list.camera, (const float[3]){0.8f, 0.7f, -1}, (float)W, (float)H, &px, &py);
        for (int y = -8; y <= 8; y++) wide += memcmp(pixel((uint32_t)px, (uint32_t)((int)py + y)), (const uint8_t[3]){0x40, 0xC0, 0x20}, 3) == 0;
        for (int y = -8; y <= 8; y++) hidden += memcmp(pixel(W / 2 + 30, (uint32_t)((int)py + y)), (const uint8_t[3]){0x40, 0xC0, 0x20}, 3) == 0;
        camera3d_pixel(&list.camera, (const float[3]){0, 0.3f, -1}, (float)W, (float)H, &px, &py);
        for (int y = -8; y <= 8; y++) top += memcmp(pixel(W / 2 + 30, (uint32_t)((int)py + y)), (const uint8_t[3]){0x20, 0x40, 0xC0}, 3) == 0;
        CHECK(wide >= 2 && wide <= 3 && hidden == 0 && top >= 4 && top <= 5);
    }
    close_all();
}

// ---- pictures of any size ----
TEST(draw3d_gpu_views_do_not_disturb_each_other) {
    if (!on_gpu()) return;
    const Handle hero = figure_load(&HERO_OUTFIT);
    Pcg32 r;
    pcg32_seed(&r, 9, 3);
    const uint8_t white[4] = {255, 255, 255, 255};
    const Handle image = draw3d_image(white, 1, 1, 0);
    for (int k = 0; k < 2; k++) {
        List3D *l = k ? &second : &list;
        random_room(l, &r, hero, image, 40);
        for (uint32_t i = 0; i < l->item_count; i++) l->items[i].gpu.flags = 0;
        add3d_lamp(l, &(Lamp3D){.at = {0, 2, 0}, .reach = 6, .light = {4, 2, 1}});
        add3d_spark(l, &(Spark3D){.at = {0, 1, 3}, .size = 1, .color = 0xFF40A0FF, .glow = 4});
        add3d_mark(l, &(Mark3D){.kind = MARK_DISC, .at = {2, 0, 2}, .radius = 1, .color = 0xFF40A0FF});
        add3d_line(l, (const float[3]){-3, 0, 0}, (const float[3]){3, 1, 0}, 0xFFFFFFFF, 2, true);
    }
    // The second list alone, then as the second picture of a frame, smaller than the first.
    const uint32_t w = 200, h = 151;
    uint8_t *alone = malloc(PIXELS);
    CHECK(gpu_begin(NULL, NULL));
    draw3d_upload(&(View3D){.list = &second, .target = target2, .w = w, .h = h}, 1);
    draw3d_draw(0);
    gpu_end();
    CHECK(gpu_readback(target2, alone, PIXELS));
    const View3D both[2] = {{.list = &list, .target = target, .w = W, .h = H}, {.list = &second, .target = target2, .w = w, .h = h}};
    CHECK(gpu_begin(NULL, NULL));
    draw3d_upload(both, 2);
    draw3d_draw(0);
    draw3d_draw(1);
    gpu_end();
    CHECK(gpu_readback(target2, pixels, PIXELS));
    int different = 0, drawn = 0;
    for (size_t i = 0; i < PIXELS; i++) different += pixels[i] != alone[i];
    for (uint32_t y = 0; y < H; y++) for (uint32_t x = 0; x < W; x++) {
        if (x < w && y < h) drawn += pixel(x, y)[0] > 60;
        else if (pixel(x, y)[0] || pixel(x, y)[1] || pixel(x, y)[2]) different++;         // the rest of the target is black
    }
    CHECK_EQ(different, 0);
    CHECK(drawn > 1000);

    // Other scales show the same picture, only coarser or finer. One that does not fit becomes coarser, not cut off.
    shoot(&list, 1, false);
    memcpy(alone, pixels, PIXELS);
    static const float SCALES[] = {0.5f, 0.77f, 2};
    for (int s = 0; s < 3; s++) {
        shoot(&list, SCALES[s], false);
        double sum = 0;
        for (size_t i = 0; i < PIXELS; i++) sum += fabs((double)pixels[i] - alone[i]);
        const double mean = sum / (double)PIXELS;
        printf("  scale %.2f: %.2f of 255 away from scale 1 on average\n", (double)SCALES[s], mean);
        CHECK(mean < 3.5);
    }
    // After draw3d_resize a picture that is smaller than the textures is still the same.
    draw3d_resize(1300, 700);
    shoot(&list, 1, false);
    int far = 0;
    for (size_t i = 0; i < PIXELS; i++) far += abs((int)pixels[i] - (int)alone[i]) > 2;
    CHECK(far < 400);                               // glow and smoothing read between texels at other places in the texture
    free(alone);
    close_all();
}

// Smoothing must bring edges closer to what 64 rays per pixel see, and leave everything else alone.
TEST(draw3d_gpu_smooths_edges) {
    if (!on_gpu()) return;
    plain_look(&list);
    list.camera = (Camera3D){.at = {0, 0.5f, 0}, .distance = 6, .angle = 0.4f};
    const float s = eng_sinf(0.15f), c = eng_cosf(0.15f);       // leaning by 9 degrees: each step of the stairs is 6 or 7 pixels long
    add3d_model(&list, &(Model3D){.model = MODEL_BOX, .place = {{c, -s, 0, 0, s, c, 0, 0, 0, 0, 1, 0}}, .flags = UNLIT_3D});
    float *cover = calloc(W * H, sizeof *cover), error[2] = {0, 0};
    for (int y = 100; y < 420; y++) for (int x = 100; x < 540; x++) {
        float from[3], way[3];
        Hit3D hit;
        int inside = 0;
        for (int k = 0; k < 4; k++) {               // the corners first: most pixels are all in or all out
            camera3d_ray(&list.camera, (float)x + (float)(k & 1), (float)y + (float)(k >> 1), W, H, from, way);
            inside += list3d_hit(&list, from, way, &hit);
        }
        if (inside > 0 && inside < 4) {
            inside = 0;
            for (int k = 0; k < 64; k++) {
                camera3d_ray(&list.camera, (float)x + ((float)(k % 8) + 0.5f) / 8, (float)y + ((float)(k / 8) + 0.5f) / 8, W, H, from, way);
                inside += list3d_hit(&list, from, way, &hit);
            }
            cover[y * W + x] = (float)inside / 64;
        } else {
            cover[y * W + x] = inside ? 1 : 0;
        }
    }
    float want[3];                                  // white, after the tone curve
    screen_reference((const float[3]){1, 1, 1}, 1, want);
    const float white = powf((want[1] / 255 + 0.055f) / 1.055f, 2.4f);
    int changed = 0;
    for (int smoothed = 0; smoothed < 2; smoothed++) {
        shoot(&list, 1, !smoothed);
        for (int y = 101; y < 419; y++) for (int x = 101; x < 539; x++) {
            const float got = (float)pixel((uint32_t)x, (uint32_t)y)[1] / 255, light = got <= 0.04045f ? got / 12.92f : powf((got + 0.055f) / 1.055f, 2.4f);
            float low = 1, high = 0;
            for (int k = 0; k < 9; k++) low = min3f(low, cover[(y + k / 3 - 1) * W + x + k % 3 - 1]), high = max3f(high, cover[(y + k / 3 - 1) * W + x + k % 3 - 1]);
            if (low < high) error[smoothed] += fabsf(light / white - cover[y * W + x]);
            else changed += smoothed && fabsf(light / white - low) > 0.02f;
        }
    }
    printf("  the sum of errors along the edges falls from %.0f to %.0f, %d pixels elsewhere changed\n", (double)error[0], (double)error[1], changed);
    CHECK(error[1] < error[0] * 0.5f && changed == 0);
    free(cover);
    close_all();
}

TEST(draw3d_gpu_images_on_models) {
    if (!on_gpu()) return;
    uint8_t texels[4 * 4 * 4];
    for (int i = 0; i < 16; i++) texels[i * 4] = (uint8_t)(i * 16), texels[i * 4 + 1] = (uint8_t)(255 - i * 16), texels[i * 4 + 2] = 90, texels[i * 4 + 3] = i % 5 == 0 ? 0 : 255;
    for (int cutout = 0; cutout < 2; cutout++) {
        Maker *m = maker_new();
        maker_part(m, "sheet", maker_image(m, texels, 4, 4), (cutout ? MODEL_CUTOUT : 0) | MODEL_UNLIT, 0, 0, 0);
        maker_face(m, (const float[3]){-1, 0, 1}, (const float[3]){1, 0, 1}, (const float[3]){1, 0, -1}, (const float[3]){-1, 0, -1});
        const Handle sheet = maker_load(m);
        plain_look(&list);
        ground(&list, 0xFFFFFFFF, UNLIT_3D);
        add3d_model(&list, &(Model3D){.model = sheet, .place = place3d((const float[3]){0, 0.01f, 0}, 0, NULL)});
        shoot(&list, 1, true);
        float worst = 0;
        for (int i = 0; i < 16; i++) {              // the middle of each texel, where the filter changes nothing
            float px, py, light[3], want[3];
            camera3d_pixel(&list.camera, (const float[3]){(float)(i % 4) * 0.5f - 0.75f, 0.01f, (float)(i / 4) * 0.5f - 0.75f}, (float)W, (float)H, &px, &py);
            const bool hole = cutout && texels[i * 4 + 3] == 0;
            light3d(hole ? 0xFFFFFFFF : 0xFF000000u | texels[i * 4] | (uint32_t)texels[i * 4 + 1] << 8 | (uint32_t)texels[i * 4 + 2] << 16, 1, light);
            screen_reference(light, 1, want);
            worst = max3f(worst, worst_channel(pixel((uint32_t)px, (uint32_t)py), want));
        }
        printf("  %s: the largest difference is %.2f of 255\n", cutout ? "cut out" : "solid", (double)worst);
        CHECK(worst <= 4);                          // a pixel is not exactly on the middle
    }
    close_all();
}

// ---- numbers that are none, and too much light ----
TEST(draw3d_lists_refuse_what_is_no_number) {
    CHECK(open_with(GPU_NULL, &SMALL));
    const uint8_t white[4] = {255, 255, 255, 255};
    const Handle hero = figure_load(&HERO_OUTFIT), image = draw3d_image(white, 1, 1, 0);
    const Place3D here = place3d((const float[3]){0, 0, 0}, 0, NULL);
    static const float BAD[3] = {NAN, INFINITY, -2e6f};
    uint32_t tried = 0;
    for (int b = 0; b < 3; b++) {
        const float bad = BAD[b];
        Model3D m = {.model = MODEL_BOX, .place = here};
        m.place.m[6] = bad, CHECK(!add3d_model(&list, &m)), tried++;
        m = (Model3D){.model = MODEL_BOX, .place = here, .fade = bad}, CHECK(!add3d_model(&list, &m)), tried++;
        m = (Model3D){.model = MODEL_BOX, .place = here, .glow = bad}, CHECK(!add3d_model(&list, &m)), tried++;
        CHECK(!add3d_sprite(&list, &(Sprite3D){.image = image, .width = 1, .height = 1, .glow = bad})), tried++;
        Pose3D pose;
        pose3d_sample(hero, 0, 0, true, &pose);
        pose.joints[FIGURE_JOINTS - 1].scale = bad;
        m = (Model3D){.model = hero, .place = here, .pose = &pose}, CHECK(!add3d_model(&list, &m)), tried++;
        for (int k = 0; k < 11; k++) {
            float v[11] = {0, 0, 0, 1, 1, 0, 0, 1, 1, 0, 0};
            v[k] = bad;
            CHECK(!add3d_sprite(&list, &(Sprite3D){.image = image, .at = {v[0], v[1], v[2]}, .width = v[3], .height = v[4], .part = {v[5], v[6], v[7], v[8]}, .turn = v[9], .fade = v[10]})), tried++;
            CHECK(k > 8 || !add3d_spark(&list, &(Spark3D){.at = {v[0], v[1], v[2]}, .size = v[3], .tail = {v[4], v[5], v[6]}, .glow = v[7], .cover = v[8]})), tried += k <= 8;
            CHECK(k > 6 || !add3d_lamp(&list, &(Lamp3D){.at = {v[0], v[1], v[2]}, .reach = v[3], .light = {v[4], v[5], v[6]}})), tried += k <= 6;
            CHECK(k > 6 || !add3d_line(&list, (const float[3]){v[0], v[1], v[2]}, (const float[3]){v[3], v[4], v[5]}, 0, v[6], false)), tried += k <= 6;
        }
        for (int k = 0; k < 12; k++) {
            float v[12] = {0};
            v[k] = bad;
            CHECK(!add3d_mark(&list, &(Mark3D){.at = {v[0], v[1], v[2]}, .to = {v[3], v[4], v[5]}, .radius = v[6], .width = v[7], .turn = v[8], .open = v[9], .fill = v[10], .glow = v[11]})), tried++;
        }
    }
    CHECK(!add3d_model(&list, &(Model3D){.model = MODEL_BOX})), tried++;               // a place that was forgotten
    CHECK_EQ(list.refused, tried);
    CHECK_EQ(list.item_count + list.spark_count + list.lamp_count + list.line_count + list.mark_count, 0);
    close_all();
}

// A lit scene with glow, and one thing more in its middle. Returns the darkest green in the outer third, and how many pixels there differ from `before`.
static int border_changes(const uint8_t *before, int *darkest) {
    int changed = 0;
    *darkest = 255;
    for (uint32_t y = 0; y < H; y += 3) for (uint32_t x = 0; x < W; x += 3) {
        if (x > W / 6 && x < W * 5 / 6 && y > H / 6 && y < H * 5 / 6) continue;
        const int now = pixel(x, y)[1];
        *darkest = now < *darkest ? now : *darkest;
        changed += abs(now - (int)before[(y * W + x) * 4 + 1]) > 6;
    }
    return changed;
}

TEST(draw3d_gpu_bad_numbers_stay_where_they_are) {
    if (!on_gpu()) return;
    Maker *m = maker_new();                         // corners whose normal is 0 0 0
    maker_part(m, "none", -1, 0, 0, 0, 0);
    maker_box(m, 0, 0, 0, 1, 1, 1, 0);
    for (uint32_t i = 0; i < m->vn; i++) memset(m->v[i].normal, 0, 4);
    const Handle no_normals = maker_load(m), hero = figure_load(&HERO_OUTFIT);
    Handle glowing[2];
    for (int i = 0; i < 2; i++) {
        m = maker_new();
        const float glow = i ? 900000.0f : MOST_LIGHT_3D;
        maker_part(m, "glow", -1, 0, glow, glow, glow);
        maker_box(m, 0, 0, 0, 0.3f, 0.3f, 0.3f, 0);
        glowing[i] = maker_load(m);
    }
    uint8_t *empty = malloc(PIXELS), *most = malloc(PIXELS);
    for (int what = -1; what < 10; what++) {
        plain_look(&list);
        list.look = look3d_default();
        list.look.fog_to = 0, list.look.vignette = 0;
        ground(&list, 0xFF8090A0, 0);
        const Place3D here = place3d((const float[3]){0, 0, 0}, 0, NULL), flat = place3d((const float[3]){0, 0.5f, 0}, 0, (const float[3]){1, 0, 1});
        Pose3D pose;
        pose3d_sample(hero, 0, 0, true, &pose);
        pose.joints[HEAD].scale = 0;                // the usual way to hide a part
        switch (what) {
        case 0: add3d_model(&list, &(Model3D){.model = no_normals, .place = here, .flags = FIGURE_3D}); break;
        case 1: add3d_model(&list, &(Model3D){.model = hero, .place = here, .pose = &pose, .flags = FIGURE_3D}); break;
        case 2: add3d_model(&list, &(Model3D){.model = MODEL_SPHERE, .place = flat, .flags = FIGURE_3D}); break;
        case 3: case 4: add3d_model(&list, &(Model3D){.model = glowing[what - 3], .place = here}); break;
        case 5: case 6: add3d_spark(&list, &(Spark3D){.at = {0, 0.5f, 0}, .size = 0.4f, .color = 0xFFFFFFFF, .glow = what == 5 ? MOST_LIGHT_3D : 900000}); break;
        case 7: case 8: add3d_mark(&list, &(Mark3D){.radius = 0.2f, .width = 0.1f, .color = 0xFFFFFFFF, .glow = what == 7 ? MOST_LIGHT_3D : 900000}); break;
        case 9: list.look.sun[1] = NAN, list.look.fog[0] = INFINITY, list.look.exposure = NAN; break;
        default: break;
        }
        CHECK_EQ(list.refused, 0);
        shoot(&list, 1, false);
        if (what < 0) memcpy(empty, pixels, PIXELS);
        int darkest;
        const int changed = border_changes(empty, &darkest);
        if (changed || darkest < 60) printf("  case %d: %d border pixels changed, the darkest is %d\n", what, changed, darkest);
        CHECK(changed == 0 && darkest >= 60);
        if (what == 0 || what == 2) CHECK(pixel(W / 2, H / 2)[1] > 100);      // the thing itself is lit as if it lay on the ground, and not black
        // Light ends at one brightness: more of it is the same picture, to the byte.
        if (what == 3 || what == 5 || what == 7) memcpy(most, pixels, PIXELS);
        if (what == 4 || what == 6 || what == 8) CHECK(memcmp(most, pixels, PIXELS) == 0);
    }
    // All sparks at once on one spot are more than 16 bits hold. That is a white spot, not a black picture.
    plain_look(&list);
    list.look = look3d_default();
    list.look.fog_to = 0, list.look.vignette = 0;
    ground(&list, 0xFF8090A0, 0);
    for (int i = 0; i < SPARKS_3D; i++) add3d_spark(&list, &(Spark3D){.at = {0, 0.5f, 0}, .size = 0.4f, .color = 0xFFFFFFFF, .glow = 900000});
    shoot(&list, 1, false);
    int darkest;
    border_changes(empty, &darkest);
    CHECK(darkest >= 60 && pixel(W / 2, H / 2)[0] > 240 && pixel(W / 2, H / 2)[2] > 240);
    free(empty), free(most);
    close_all();
}

// ---- memory that runs out ----
TEST(draw3d_gpu_keeps_the_old_without_memory) {
    if (!on_gpu()) return;
    uint8_t *red = malloc(64 * 64 * 4), *large = calloc(1, 512 * 512 * 4);
    for (int i = 0; i < 64 * 64; i++) memcpy(red + i * 4, (const uint8_t[4]){255, 0, 0, 255}, 4);
    Handle model = 0;
    uint8_t *big = NULL;
    size_t big_bytes = 0;
    for (int k = 0; k < 2; k++) {                   // the second has an image that fits and one that does not
        Maker *m = maker_new();
        maker_part(m, "sheet", maker_image(m, red, 64, 64), MODEL_UNLIT, 0, 0, 0);
        maker_face(m, (const float[3]){-1, 0, 1}, (const float[3]){1, 0, 1}, (const float[3]){1, 0, -1}, (const float[3]){-1, 0, -1});
        if (k) {
            maker_part(m, "large", maker_image(m, large, 512, 512), MODEL_UNLIT, 0, 0, 0);
            maker_face(m, (const float[3]){-1, 1, 1}, (const float[3]){1, 1, 1}, (const float[3]){1, 1, -1}, (const float[3]){-1, 1, -1});
            big_bytes = maker_blob(m, &big);
            free(m);
        } else {
            model = maker_load(m);
        }
    }
    const Handle image = draw3d_image(red, 64, 64, 0);
    CHECK(model && image && big);
    const Use3D before = draw3d_use();
    gpu_memory_limit(1);                            // full: whatever is larger than before is refused
    CHECK(!draw3d_model_replace(model, big, big_bytes) && strstr(draw3d_error(), "memory"));
    CHECK(!draw3d_model(big, big_bytes) && !draw3d_image(large, 512, 512, 0) && !draw3d_image_replace(image, large, 512, 512, 0));
    CHECK(!draw3d_resize(SMALL.w * 2, SMALL.h * 2));
    const Use3D after = draw3d_use();
    CHECK(after.images == before.images && after.image_bytes == before.image_bytes && after.models == before.models && after.vertices == before.vertices);
    CHECK_EQ(after.refused, before.refused + 4);
    for (int k = 0; k < 2; k++) {                   // both are what they were, and the picture is whole
        plain_look(&list);
        if (k) add3d_sprite(&list, &(Sprite3D){.image = image, .width = 2, .height = 2, .flags = UNLIT_3D | LYING_3D});
        else add3d_model(&list, &(Model3D){.model = model, .place = place3d((const float[3]){0, 0, 0}, 0, NULL)});
        shoot(&list, 1, true);
        CHECK(pixel(W / 2, H / 2)[0] > 200 && pixel(W / 2, H / 2)[1] < 60);
    }
    gpu_memory_limit(0);
    CHECK(draw3d_model_replace(model, big, big_bytes) && draw3d_resize(SMALL.w + 10, SMALL.h));
    CHECK_EQ(draw3d_use().images, 3);
    free(red), free(large), free(big);
    close_all();
}

// ---- what stayed green without the feature ----
TEST(draw3d_gpu_rim_and_glow) {
    if (!on_gpu()) return;
    Maker *m = maker_new();
    maker_part(m, "glow", -1, 0, 0.30f, 0.12f, 0.05f);
    maker_paint(m, 0xFF406080);
    maker_face(m, (const float[3]){-9, 0, 9}, (const float[3]){9, 0, 9}, (const float[3]){9, 0, -9}, (const float[3]){-9, 0, -9});
    const uint32_t paint = m->v[0].color;
    const Handle sheet = maker_load(m);
    float worst = 0, least = 1;
    for (int figure = 0; figure < 2; figure++) {
        plain_look(&list);
        list.look = (Look3D){.sun_way = {0.2f, -1, 0.1f}, .sun = {0.3f, 0.25f, 0.2f}, .sky = {0.10f, 0.15f, 0.25f}, .edge = 0.3f, .rim = 0.8f, .exposure = 1};
        list.camera = (Camera3D){.distance = 6, .tilt = 0.3f, .angle = 0.4f};       // so low that the edge of a figure would be as slanted
        add3d_model(&list, &(Model3D){.model = sheet, .place = place3d((const float[3]){0, 0, 0}, 0, NULL), .flags = NO_SHADOW_3D | (figure ? FIGURE_3D : 0)});
        shoot(&list, 1, true);
        for (uint32_t y = H / 2; y < H; y += 30) for (uint32_t x = 20; x < W; x += 100) {
            float from[3], way[3], light[3], color[3], want[3];
            camera3d_ray(&list.camera, (float)x + 0.5f, (float)y + 0.5f, W, H, from, way);
            const float rim = figure ? 0.8f * smooth(0.35f, 1, 1 + way[1]) : 0;      // the normal is up: n.v is -way.y
            light_reference(&list.look, NULL, 0, from, (const float[3]){0, 1, 0}, 1, light);
            for (int i = 0; i < 3; i++) {
                color[i] = (float)(paint >> (8 * i) & 255) / 255;
                light[i] = light[i] * color[i] + rim * (list.look.sky[i] + list.look.sun[i] * 0.5f) + (const float[3]){0.30f, 0.12f, 0.05f}[i];
            }
            screen_reference(light, 1, want);
            worst = max3f(worst, worst_channel(pixel(x, y), want));
            if (figure) least = min3f(least, rim);
        }
    }
    printf("  the largest difference to the formula is %.2f of 255, the weakest rim is %.2f\n", (double)worst, (double)least);
    CHECK(worst <= 1.8f && least > 0.1f);
    close_all();
}

// Colour x (light + glow), for a model, a sprite that lies and one that is unlit. No glow is the picture without the field.
TEST(draw3d_gpu_glow_of_a_thing) {
    if (!on_gpu()) return;
    const uint8_t white[4] = {255, 255, 255, 255};
    const Handle image = draw3d_image(white, 1, 1, 0);
    const float up[3] = {0, 1, 0};
    float worst = 0;
    for (int kind = 0; kind < 3; kind++) for (int step = 0; step <= 6; step++) {
        const float glow = (float)step * 0.4f - 0.4f;              // the first one is below 0, and that is none
        plain_look(&list);
        list.look = (Look3D){.sun_way = {0.2f, -1, 0.1f}, .sun = {0.3f, 0.25f, 0.2f}, .sky = {0.10f, 0.15f, 0.25f}, .edge = 0.3f, .exposure = 1};
        list.camera = (Camera3D){.distance = 6, .tilt = 1.2f, .angle = 0.4f};
        const uint32_t tint = 0xFF4080C0;
        if (kind == 1) add3d_sprite(&list, &(Sprite3D){.image = image, .width = 40, .height = 40, .tint = tint, .glow = glow, .flags = LYING_3D | NO_SHADOW_3D});
        else add3d_model(&list, &(Model3D){.model = MODEL_PLANE, .place = place3d((const float[3]){0, 0, 0}, 0, (const float[3]){40, 1, 40}), .tint = tint, .glow = glow, .flags = NO_SHADOW_3D | (kind == 2 ? UNLIT_3D : 0)});
        shoot(&list, 1, true);
        float light[3] = {1, 1, 1}, color[3], want[3];
        if (kind < 2) light_reference(&list.look, NULL, 0, (const float[3]){0, 0, 0}, up, 1, light);
        light3d(tint, 1, color);
        for (int i = 0; i < 3; i++) light[i] = color[i] * (light[i] + max3f(glow, 0));
        screen_reference(light, 1, want);
        worst = max3f(worst, worst_channel(pixel(W / 2, H / 2), want));
    }
    printf("  the largest difference to the formula is %.2f of 255\n", (double)worst);
    CHECK(worst <= 1.8f);
    close_all();
}

TEST(draw3d_gpu_sprites_in_light_and_shadow) {
    if (!on_gpu()) return;
    uint8_t texels[8 * 8 * 4];                      // white, with a hole in the upper half
    for (int i = 0; i < 64; i++) memset(&texels[i * 4], i / 8 < 4 && i % 8 >= 2 && i % 8 < 6 ? 0 : 255, 4);
    const Handle image = draw3d_image(texels, 8, 8, IMAGE_NEAREST);
    float worst = 0;
    int seen = 0;
    for (int turn = 0; turn < 3; turn++) {
        plain_look(&list);
        list.look = (Look3D){.sun_way = {-0.7f, -0.8f, -0.5f}, .sun = {0.5f, 0.45f, 0.4f}, .sky = {0.1f, 0.12f, 0.2f}, .ground = {0.08f, 0.04f, 0.02f}, .edge = 0.4f, .exposure = 1};
        list.camera = (Camera3D){.at = {0, 0.6f, 0}, .distance = 7, .turn = (float)turn - 1, .tilt = 0.5f, .angle = 0.6f};
        add3d_lamp(&list, &(Lamp3D){.at = {-1.5f, 1, 1}, .reach = 5, .light = {0.4f, 0.5f, 0.9f}});
        ground(&list, 0xFFFFFFFF, 0);
        add3d_sprite(&list, &(Sprite3D){.image = image, .width = 2, .height = 2});
        shoot(&list, 1, true);
        const Axes3D a = camera_axes(&list.camera);
        for (int k = 0; k < 40; k++) {              // on the sprite: an upright, slightly round thing, and its own shadow does not touch it
            const float across = -0.9f + 0.2f * (float)(k % 10), up = 0.12f + 0.2f * (float)(k / 10);
            if (up > 0.45f && fabsf(across) < 0.6f) continue;
            float at[3], p[3], n[3], light[3], want[3], px, py;
            for (int i = 0; i < 3; i++) at[i] = a.right[i] * across + a.up[i] * up * 2, p[i] = a.right[i] * across + (i == 1 ? up * 2 : 0);
            camera3d_pixel(&list.camera, at, W, H, &px, &py);
            float ahead[3] = {-a.forward[0], 0, -a.forward[2]};
            unit3(ahead);
            for (int i = 0; i < 3; i++) n[i] = a.right[i] * across * 0.6f + ahead[i] * 0.7f + (i == 1 ? 0.5f : 0);
            unit3(n);
            light_reference(&list.look, list.lamps, 1, p, n, 1, light);
            screen_reference(light, 1, want);
            worst = max3f(worst, worst_channel(pixel((uint32_t)px, (uint32_t)py), want));
        }
        // On the ground: a point is dark where the way to the sun goes through the image, turned to the sun, and not through its hole.
        float to_sun[3] = {0.7f, 0.8f, 0.5f};
        const float side = sqrtf(to_sun[0] * to_sun[0] + to_sun[2] * to_sun[2]), s[2] = {to_sun[0] / side, to_sun[2] / side};
        for (int k = 0; k < 400; k++) {
            const float far = 0.1f + 0.1f * (float)(k / 20), across = -1.4f + 0.147f * (float)(k % 20), height = far * to_sun[1] / side, u = fabsf(across);
            const float p[3] = {-s[0] * far + s[1] * across, 0, -s[1] * far - s[0] * across};
            const float borders[5] = {fabsf(u - 1), height < 2.1f && height > 0.9f ? fabsf(u - 0.5f) : 1, fabsf(height - 2), u < 0.6f ? fabsf(height - 1) : 1, height};
            bool near = false;
            for (int i = 0; i < 5; i++) near |= borders[i] < 0.09f;      // the soft edge
            float px, py, light[3], want[3], from[3], way[3];
            Hit3D hit;
            if (near || !camera3d_pixel(&list.camera, p, W, H, &px, &py) || px < 1 || py < 1 || px > W - 2 || py > H - 2) continue;
            camera3d_ray(&list.camera, floorf(px) + 0.5f, floorf(py) + 0.5f, W, H, from, way);
            if (list3d_hit(&list, from, way, &hit) && hit.sprite) continue;
            const bool dark = u < 1 && height < 2 && !(u < 0.5f && height > 1);
            light_reference(&list.look, list.lamps, 1, p, (const float[3]){0, 1, 0}, dark ? 0 : 1, light);
            screen_reference(light, 1, want);
            const float d = worst_channel(pixel((uint32_t)px, (uint32_t)py), want);
            CHECK(d <= 4);
            if (d > 4) printf("  turn %d, across %.2f, height %.2f, %s: %.1f away\n", turn, (double)across, (double)height, dark ? "dark" : "bright", (double)d);
            seen += dark ? 1 : 1000;
        }
    }
    printf("  on the sprite the largest difference is %.2f of 255; on the ground %d dark and %d bright points are right\n", (double)worst, seen % 1000, seen / 1000);
    CHECK(worst <= 3 && seen % 1000 > 60 && seen / 1000 > 60);
    close_all();
}

TEST(draw3d_gpu_holes_let_the_sun_through) {
    if (!on_gpu()) return;
    uint8_t texels[4 * 4 * 4];
    for (int i = 0; i < 16; i++) memset(&texels[i * 4], i % 4 < 2 ? 0 : 255, 4);             // the left half is a hole
    Maker *m = maker_new();
    maker_part(m, "sheet", maker_image(m, texels, 4, 4), MODEL_CUTOUT | MODEL_TWO_SIDED, 0, 0, 0);
    maker_face(m, (const float[3]){-1, 0, 1}, (const float[3]){1, 0, 1}, (const float[3]){1, 0, -1}, (const float[3]){-1, 0, -1});
    const Handle sheet = maker_load(m);
    plain_look(&list);
    list.look.sun[0] = list.look.sun[1] = list.look.sun[2] = 0.6f;
    list.camera = (Camera3D){.distance = 3, .tilt = 1.57079633f, .angle = 0.8f};
    ground(&list, 0xFFFFFFFF, 0);
    add3d_model(&list, &(Model3D){.model = sheet, .place = place3d((const float[3]){0, 4, 0}, 0, NULL)});      // above the eye: only its shadow is seen
    shoot(&list, 1, true);
    float px, py;
    camera3d_pixel(&list.camera, (const float[3]){-0.5f, 0, 0}, W, H, &px, &py);
    CHECK(pixel((uint32_t)px, (uint32_t)py)[1] > 150);
    camera3d_pixel(&list.camera, (const float[3]){0.6f, 0, 0}, W, H, &px, &py);
    CHECK(pixel((uint32_t)px, (uint32_t)py)[1] < 5);
    close_all();
}

// A chessboard with far more squares than pixels is grey from afar. Without smaller levels it would be a random pattern.
TEST(draw3d_gpu_images_from_afar) {
    if (!on_gpu()) return;
    enum { SIDE = 1024 };
    uint8_t *board = malloc(SIDE * SIDE * 4);
    for (int i = 0; i < SIDE * SIDE; i++) memset(board + i * 4, (i ^ i / SIDE) & 1 ? 255 : 0, 3), board[i * 4 + 3] = 255;
    Maker *m = maker_new();
    maker_part(m, "board", maker_image(m, board, SIDE, SIDE), MODEL_UNLIT, 0, 0, 0);
    maker_face(m, (const float[3]){-1, 0, 1}, (const float[3]){1, 0, 1}, (const float[3]){1, 0, -1}, (const float[3]){-1, 0, -1});
    const Handle sheet = maker_load(m), image = draw3d_image(board, SIDE, SIDE, 0);
    float want[3];
    screen_reference((const float[3]){0.5f, 0.5f, 0.5f}, 1, want);
    for (int k = 0; k < 4; k++) {
        draw3d_square(k >= 2);                      // squares that are smaller than a pixel are no different
        plain_look(&list);
        list.camera.distance = 13.37f;
        if (k % 2) add3d_sprite(&list, &(Sprite3D){.image = image, .width = 2, .height = 2, .flags = UNLIT_3D | LYING_3D});
        else add3d_model(&list, &(Model3D){.model = sheet, .place = place3d((const float[3]){0, 0, 0}, 0.3f, NULL)});
        shoot(&list, 1, true);
        float worst = 0;
        for (uint32_t y = H / 2 - 25; y < H / 2 + 25; y++) for (uint32_t x = W / 2 - 25; x < W / 2 + 25; x++) worst = max3f(worst, worst_channel(pixel(x, y), want));
        printf("  %s: at most %.1f of 255 from grey\n", k % 2 ? "sprite" : "model", (double)worst);
        CHECK(worst < 6);
    }
    free(board);
    close_all();
}

// Texels that stay square: all of one width, and at most two mixed pixels between them, at any size and from any side. The same for an
// image of a model. Smooth ones have hardly a pixel that is not mixed.
TEST(draw3d_gpu_square_texels) {
    if (!on_gpu()) return;
    enum { SIDE = 8 };
    uint8_t board[SIDE * SIDE * 4];
    for (int i = 0; i < SIDE * SIDE; i++) memset(board + i * 4, (i ^ i / SIDE) & 1 ? 255 : 0, 3), board[i * 4 + 3] = 255;
    Maker *m = maker_new();
    maker_part(m, "board", maker_image(m, board, SIDE, SIDE), MODEL_UNLIT, 0, 0, 0);
    maker_face(m, (const float[3]){-1, 0, 1}, (const float[3]){1, 0, 1}, (const float[3]){1, 0, -1}, (const float[3]){-1, 0, -1});
    const Handle sheet = maker_load(m), image = draw3d_image(board, SIDE, SIDE, 0);
    float white[3], black[3];
    screen_reference((const float[3]){1, 1, 1}, 1, white), screen_reference((const float[3]){0, 0, 0}, 1, black);
    for (int k = 0; k < 8; k++) {
        const bool square = k >= 2;
        plain_look(&list);
        draw3d_square(square);
        list.camera.distance = 3 + 0.37f * (float)(k / 2);
        if (k % 2) add3d_sprite(&list, &(Sprite3D){.image = image, .width = 2, .height = 2, .flags = UNLIT_3D | LYING_3D});
        else add3d_model(&list, &(Model3D){.model = sheet, .place = place3d((const float[3]){0, 0, 0}, 0, NULL)});
        shoot(&list, 1, true);
        float left, right, y;                       // the middle of the third row of squares
        camera3d_pixel(&list.camera, (const float[3]){-1, 0, -0.375f}, W, H, &left, &y);
        camera3d_pixel(&list.camera, (const float[3]){1, 0, -0.375f}, W, H, &right, &y);
        const float wide = (right - left) / SIDE;
        int mixed = 0, wrong = 0;
        for (uint32_t x = (uint32_t)left + 2; x < (uint32_t)right - 2; x++) {
            const float t = ((float)x + 0.5f - left) / wide, seam = fabsf(t - floorf(t + 0.5f)) * wide;      // pixels to the next seam
            const bool light = worst_channel(pixel(x, (uint32_t)y), white) <= 2, plain = light || worst_channel(pixel(x, (uint32_t)y), black) <= 2;
            mixed += !plain;
            if (square && seam > 1.01f && (!plain || light != (((int)t ^ 2) & 1))) wrong++;
        }
        printf("  %s, %s, %.2f pixels a square: %d are mixed\n", k % 2 ? "sprite" : "model", square ? "square" : "smooth", (double)wide, mixed);
        CHECK(wrong == 0 && (square ? mixed <= 2 * (SIDE - 1) && mixed > 0 : mixed > (int)(right - left) / 2));
    }
    draw3d_forget();                                // and the next project has smooth ones again
    CHECK(!image_nearest(0));
    close_all();
}

// A model that is replaced after it was added: the matrices in the list belong to the old one.
TEST(draw3d_replaced_models_leave_the_list) {
    CHECK(open_with(GPU_NULL, &SMALL));
    uint8_t *other, *figure;                        // with as many joints, so that nothing but the check can notice
    const size_t other_bytes = figure_blob(&other, &IMP_OUTFIT), figure_bytes = figure_blob(&figure, &HERO_OUTFIT);
    const Handle solid = draw3d_model(figure, figure_bytes), faded = draw3d_model(figure, figure_bytes);
    const Place3D here = place3d((const float[3]){0, 0, 0}, 0, NULL);
    Pose3D pose;
    Hit3D hit;
    pose3d_sample(solid, 0, 0, true, &pose);
    for (int replaced = 0; replaced < 2; replaced++) {
        list3d_clear(&list);
        CHECK(add3d_model(&list, &(Model3D){.model = solid, .place = here, .pose = &pose}) && add3d_model(&list, &(Model3D){.model = faded, .place = here, .pose = &pose, .fade = 0.2f}));
        if (replaced) CHECK(draw3d_model_replace(solid, other, other_bytes) && draw3d_model_replace(faded, other, other_bytes));
        CHECK(list3d_hit(&list, (const float[3]){0, 0.8f, 5}, (const float[3]){0, 0, -1}, &hit) == !replaced);
        CHECK(gpu_begin(NULL, NULL));
        draw3d_upload(&(View3D){.list = &list, .target = target, .w = W, .h = H}, 1);
        draw3d_draw(0);
        gpu_end();
        CHECK((strstr(gpu_null_log(), "draw mesh") != NULL) == !replaced);
    }
    free(other), free(figure);
    close_all();
}

// ---- the solid scene looked at once more ----
static float grey(float x, float y, float z) {                     // of the picture where this point is, the mean of 5 x 5 pixels
    float px, py, sum = 0;
    CHECK(camera3d_pixel(&list.camera, (const float[3]){x, y, z}, (float)W, (float)H, &px, &py) && px > 3 && py > 3 && px < W - 3 && py < H - 3);
    for (int j = -2; j <= 2; j++) for (int i = -2; i <= 2; i++) sum += (float)pixel((uint32_t)(px + (float)i), (uint32_t)(py + (float)j))[1];
    return sum / 25;
}

TEST(draw3d_gpu_contact) {
    if (!on_gpu()) return;
    static uint8_t before[PIXELS];
    for (int level = 0; level < 2; level++) {                      // with perspective and without
        for (int on = 0; on < 2; on++) {
            plain_look(&list);
            list.look.sky[0] = list.look.sky[1] = list.look.sky[2] = list.look.ground[0] = list.look.ground[1] = list.look.ground[2] = 0.5f;
            list.look.contact = (float)on;
            list.camera = (Camera3D){.at = {0, 0, 1}, .distance = 14, .tilt = 0.9f, .angle = level ? 0 : 0.5f, .height = 7.5f};
            add3d_model(&list, &(Model3D){.model = MODEL_PLANE, .place = place3d((const float[3]){0, 0, 0}, 0, (const float[3]){60, 1, 60})});
            add3d_model(&list, &(Model3D){.model = MODEL_BOX, .place = place3d((const float[3]){0, 0, -1}, 0, (const float[3]){30, 3, 1})});        // a wall whose face stands at z = -0.5
            add3d_model(&list, &(Model3D){.model = MODEL_CYLINDER, .place = place3d((const float[3]){2, 0, 2}, 0, (const float[3]){0.08f, 1.8f, 0.08f})});   // a pole
            add3d_model(&list, &(Model3D){.model = MODEL_BOX, .place = place3d((const float[3]){-2.5f, 0, 2}, 0, (const float[3]){1, 1, 1}), .tint = 0xFF808080, .flags = UNLIT_3D});
            shoot(&list, 1, true);
            if (!on) memcpy(before, pixels, PIXELS);
        }
        const float open = grey(0, 0, 2.4f), corner = grey(0, 0, -0.35f), near_wall = grey(0, 0, 0), wall = grey(0, 0.1f, -0.5f), beyond = grey(0, 0, 0.9f);
        printf("  %s: the open floor %.0f, 40 cm from the wall %.0f, 15 cm %.0f, the foot of the wall %.0f\n", level ? "flat" : "perspective", (double)open, (double)near_wall, (double)corner, (double)wall);
        CHECK(corner < 0.91f * open && corner < near_wall && near_wall < 0.98f * open && wall < 0.91f * open && beyond > near_wall && beyond > 0.97f * open);
        // The open floor stays what it was, and so does what shines by itself. A thin pole hardly darkens the ground beside it.
        float px, py;
        CHECK(camera3d_pixel(&list.camera, (const float[3]){0, 0, 2.4f}, (float)W, (float)H, &px, &py));
        CHECK(abs(pixel((uint32_t)px, (uint32_t)py)[0] - before[((uint32_t)py * W + (uint32_t)px) * 4]) <= 2);
        CHECK(camera3d_pixel(&list.camera, (const float[3]){-2.5f, 0.1f, 2.5f}, (float)W, (float)H, &px, &py));
        CHECK(pixel((uint32_t)px, (uint32_t)py)[0] == before[((uint32_t)py * W + (uint32_t)px) * 4]);
        CHECK(grey(2.35f, 0, 2) > 0.95f * open);
    }
    close_all();
}

// A line lies around what stands in front, on what is behind it, and the thing itself stays as it was.
TEST(draw3d_gpu_ink) {
    if (!on_gpu()) return;
    static uint8_t before[PIXELS];
    const float at[2] = {-0.8f, 0.8f};                             // a figure, and a thing that is none
    for (int round = 0; round < 4; round++) {                      // no lines, around figures, around everything else, no figure and nothing behind it
        plain_look(&list);
        list.look.fog[0] = list.look.fog[1] = list.look.fog[2] = 0.4f;
        list.look.ink = round & 1 ? 1 : 0, list.look.ink_room = round == 2 ? 1 : 0;
        if (round < 3) ground(&list, 0xFFB0B0B0, UNLIT_3D);
        for (int i = 0; i < 2; i++)
            add3d_model(&list, &(Model3D){.model = MODEL_CYLINDER, .place = place3d((const float[3]){at[i], 0, 0}, 0, (const float[3]){0.8f, 0.6f, 0.8f}), .tint = 0xFF4060C0, .flags = UNLIT_3D | (i ? 0 : FIGURE_3D)});
        shoot(&list, 1, true);
        if (!round) memcpy(before, pixels, PIXELS);
        for (int i = 0; i < 2; i++) {
            float px = 0, py = 0, edge = 0;
            CHECK(camera3d_pixel(&list.camera, (const float[3]){at[i], 0.6f, 0}, (float)W, (float)H, &px, &py) && camera3d_pixel(&list.camera, (const float[3]){at[i], 0.6f, 0.4f}, (float)W, (float)H, &px, &edge));
            // Down from the middle of the lid: its colour, then a dark line of about a pixel, then the ground.
            uint32_t dark = 0, first = 0;
            for (uint32_t y = (uint32_t)py; y < (uint32_t)edge + 12; y++) if (pixel((uint32_t)px, y)[1] < 40) first = dark++ ? first : y;
            const bool wanted = i ? round == 2 : round == 1 || round == 3;
            CHECK(wanted ? dark >= 1 && dark <= 3 && fabsf((float)first - edge) <= 2 : dark == 0);
            if (round) for (uint32_t y = (uint32_t)py; y < (uint32_t)edge - 1; y++) CHECK(memcmp(pixel((uint32_t)px, y), before + ((size_t)y * W + (uint32_t)px) * 4, 4) == 0);
        }
    }
    close_all();
}

// The graphics card reads the packed pictures of tools/cook/pack_picture.cpp by itself. So it is asked what the table of parts there
// means: 64 blocks with black in the first part and white in the second, except where an index has one bit less.
TEST(draw3d_gpu_packed_pictures) {
    static const uint16_t PARTS[64] = {
        0xCCCC, 0x8888, 0xEEEE, 0xECC8, 0xC880, 0xFEEC, 0xFEC8, 0xEC80, 0xC800, 0xFFEC, 0xFE80, 0xE800, 0xFFE8, 0xFF00, 0xFFF0, 0xF000,
        0xF710, 0x008E, 0x7100, 0x08CE, 0x008C, 0x7310, 0x3100, 0x8CCE, 0x088C, 0x3110, 0x6666, 0x366C, 0x17E8, 0x0FF0, 0x718E, 0x399C,
        0xAAAA, 0xF0F0, 0x5A5A, 0x33CC, 0x3C3C, 0x55AA, 0x9696, 0xA55A, 0x73CE, 0x13C8, 0x324C, 0x3BDC, 0x6996, 0xC33C, 0x9966, 0x0660,
        0x0272, 0x04E4, 0x4E40, 0x2720, 0xC936, 0x936C, 0x39C6, 0x639C, 0x9336, 0x9CC6, 0x817E, 0xE718, 0xCCF0, 0x0FCC, 0x7744, 0xEE22};
    static const uint8_t LAST[64] = {
        15, 15, 15, 15, 15, 15, 15, 15, 15, 15, 15, 15, 15, 15, 15, 15, 15, 2, 8, 2, 2, 8, 8, 15, 2, 8, 2, 2, 8, 8, 2, 2,
        15, 15, 6, 8, 2, 8, 15, 15, 2, 8, 2, 2, 2, 15, 15, 6, 6, 2, 6, 8, 15, 15, 2, 2, 15, 15, 15, 15, 15, 2, 2, 15};
    if (!on_gpu()) return;
    static uint8_t blocks[64 * 16 * 2];
    CHECK(packed_bytes(32, 32) <= sizeof blocks);
    memset(blocks, 0, sizeof blocks);
    for (uint32_t p = 0; p < 64; p++) {
        uint8_t *out = blocks + p * 16;
        uint32_t at = 0;
#define BITS(value, count) for (uint32_t k = 0; k < (count); k++, at++) out[at / 8] |= (uint8_t)(((uint32_t)(value) >> k & 1) << (at % 8))
        BITS(2, 2);
        BITS(p, 6);
        for (int c = 0; c < 3; c++) { BITS(0, 6); BITS(0, 6); BITS(0, 6); BITS(63, 6); }        // black to black, black to white
        BITS(2, 2);                                                                             // the last bits: 0 for the first line, 1 for the second
        BITS(0xFFFFFFFF, 32);
        BITS(0x3FFF, 14);
#undef BITS
    }
    const Handle image = draw3d_image(blocks, 32, 32, IMAGE_PACKED | IMAGE_NEAREST);
    CHECK(image && draw3d_use().image_bytes == packed_bytes(32, 32));
    plain_look(&list);
    ground(&list, 0xFF000000, UNLIT_3D);
    add3d_sprite(&list, &(Sprite3D){.image = image, .at = {0, 0.1f, 0}, .width = 2.4f, .height = 2.4f, .flags = LYING_3D | UNLIT_3D});
    shoot(&list, 1, true);
    int left = W, right = 0, top = H, bottom = 0;                      // of the white: every edge of the picture has some
    for (int y = 0; y < H; y++) for (int x = 0; x < W; x++) if (pixel(x, y)[1] > 200) left = x < left ? x : left, right = x > right ? x : right, top = y < top ? y : top, bottom = y > bottom ? y : bottom;
    CHECK(right - left > 150 && bottom - top > 150);
    uint32_t wrong = 0;
    for (uint32_t p = 0; p < 64; p++) for (uint32_t t = 0; t < 16; t++) {
        const uint32_t x = p % 8 * 4 + t % 4, y = p / 8 * 4 + t / 4;
        const int light = pixel(left + (int)(((float)x + 0.5f) * (float)(right + 1 - left) / 32), top + (int)(((float)y + 0.5f) * (float)(bottom + 1 - top) / 32))[1];
        wrong += PARTS[p] >> t & 1 ? (t == LAST[p] ? light < 60 || light > 150 : light < 220) : light > 8;
    }
    CHECK_EQ(wrong, 0);
    CHECK(draw3d_image_replace(image, (const uint8_t[16]){255, 0, 0, 255, 255, 0, 0, 255, 255, 0, 0, 255, 255, 0, 0, 255}, 2, 2, 0));       // and back to an exact one
    shoot(&list, 1, true);
    CHECK(pixel(W / 2, H / 2)[0] > pixel(W / 2, H / 2)[1] + 100);
    close_all();
}

// A sprite that shines adds its colours, and its black parts are not there. A painted spark is its picture.
TEST(draw3d_gpu_shine_and_painted_sparks) {
    if (!on_gpu()) return;
    const uint8_t two[2 * 4] = {80, 160, 40, 255, 0, 0, 0, 255};
    const Handle image = draw3d_image(two, 2, 1, IMAGE_NEAREST);
    float behind[3], own[3], want[3];
    light3d(0xFF303030, 1, behind), light3d(0xFF28A050, 1, own);
    for (int kind = 0; kind < 2; kind++) {
        plain_look(&list);
        ground(&list, 0xFF303030, UNLIT_3D);
        if (kind) add3d_spark(&list, &(Spark3D){.at = {0, 0.1f, 0}, .size = 2, .color = 0xFFFFFFFF, .image = image});
        else add3d_sprite(&list, &(Sprite3D){.image = image, .at = {0, 0.1f, 0}, .width = 2, .height = 2, .flags = LYING_3D | SHINE_3D});
        CHECK_EQ(list.refused, 0);
        shoot(&list, 1, true);
        for (int i = 0; i < 3; i++) want[i] = behind[i] + own[i];
        screen_reference(want, 1, want);
        CHECK(worst_channel(pixel(W / 2 - 50, H / 2), want) <= 2);
        screen_reference(behind, 1, want);
        CHECK(worst_channel(pixel(W / 2 + 50, H / 2), want) <= 1);
    }
    // One that covers hides what is behind it.
    plain_look(&list);
    ground(&list, 0xFF303030, UNLIT_3D);
    add3d_spark(&list, &(Spark3D){.at = {0, 0.1f, 0}, .size = 2, .color = 0xFFFFFFFF, .image = image, .cover = 1, .part = {0, 0, 0.5f, 1}});
    shoot(&list, 1, true);
    screen_reference(own, 1, want);
    CHECK(worst_channel(pixel(W / 2 + 50, H / 2), want) <= 2);
    CHECK(!add3d_spark(&list, &(Spark3D){.size = 1, .image = 12345}) && list.refused == 1);
    close_all();
}

// ---- what is left out ----
static Camera3D any_camera(Pcg32 *r) {
    Camera3D c = {.distance = random_from(r, 0, 25)};
    random_spot(r, (const float[3]){-8, 0, -8}, (const float[3]){8, 2, 8}, c.at);
    c.turn = random_from(r, -7, 7);
    c.tilt = random_from(r, -0.4f, 1.57f);
    c.angle = random_from(r, 0.2f, 1.6f);
    if (pcg32_below(r, 3) == 0) c.angle = 0, c.height = random_from(r, 2, 20);
    return c;
}

static Pose3D any_pose(Handle who, Pcg32 *r) {              // two clips mixed, over a part of the body too, and a turned head
    Pose3D a, b;
    int32_t clip[2];
    float seconds[2];
    for (int i = 0; i < 2; i++) {
        clip[i] = (int32_t)pcg32_below(r, 3) - 1;
        seconds[i] = random_from(r, 0, 3);
    }
    pose3d_sample(who, clip[0], seconds[0], true, &a);
    pose3d_sample(who, clip[1], seconds[1], true, &b);
    const bool all = pcg32_below(r, 2) != 0;
    const float part = random_part(r);
    const int32_t from = (int32_t)pcg32_below(r, a.count);
    const int32_t head = (int32_t)pcg32_below(r, a.count);
    if (all) pose3d_blend(&a, &b, part);
    else pose3d_over(who, &a, &b, from, part);
    const float turn = random_from(r, -3, 3);
    const float up = random_from(r, -1, 1);
    pose3d_aim(who, &a, head, turn, up);
    return a;
}

// The slow way: every corner of a model, one by one.
static bool corner_shows(const Camera3D *c, const float at[3]) {
    float x, y;
    const Axes3D a = camera_axes(c);
    const float d[3] = {at[0] - a.eye[0], at[1] - a.eye[1], at[2] - a.eye[2]};
    if (dot3(d, a.forward) < (a.tan_half > 0 ? 0.1f : -200)) return false;
    return camera3d_pixel(c, at, 160, 90, &x, &y) && x >= 0 && x <= 160 && y >= 0 && y <= 90;
}

TEST(draw3d_seen_keeps_what_shows) {
    if (!open_with(GPU_NULL, &SMALL)) return;
    const Handle who[2] = {figure_load(&HERO_OUTFIT), figure_load(&IMP_OUTFIT)};
    Pcg32 r;
    pcg32_seed(&r, 5, 5);
    uint32_t shown = 0, kept = 0, shadows = 0, kept_shadows = 0, all = 0;
    for (int round = 0; round < 300; round++) {
        list3d_clear(&list);
        list.look = look3d_default();
        list.look.sun_way[0] = random_from(&r, -2, 2);
        list.look.sun_way[2] = random_from(&r, -2, 2);
        list.camera = any_camera(&r);
        list3d_frame(&list, 16.0f / 9);
        const Handle h = who[round & 1];
        const Pose3D pose = any_pose(h, &r);
        float at[3];
        random_spot(&r, (const float[3]){-25, 0, -25}, (const float[3]){25, 3, 25}, at);
        const float size = random_from(&r, 0.3f, 2);
        const float turn = random_from(&r, -3, 3);
        const Place3D place = place3d(at, turn, (const float[3]){size, size, size});
        CHECK(add3d_model(&list, &(Model3D){.model = h, .place = place, .pose = &pose}));
        const uint32_t got = seen_box(&list.seen, &list.items[0].box);
        const Model *m = model_find(h);
        const ModelVertex *v = model_vertex_data(m);
        float sun[3] = {list.look.sun_way[0], list.look.sun_way[1], list.look.sun_way[2]}, far = 0;
        unit3(sun);
        bool shows = false, throws = false;
        for (uint32_t k = 0; k < m->vertices.count; k += 3) {
            float in[3] = {0}, out[3];
            for (int j = 0; j < 4; j++) {
                float part[3];
                if (!v[k].weights[j]) continue;
                place3d_point(&list.joints[v[k].joints[j]], v[k].position, part);
                for (int i = 0; i < 3; i++) in[i] += part[i] * (float)v[k].weights[j] / 255;
            }
            far = max3f(far, sqrtf(dot3(in, in)));
            place3d_point(&place, in, out);
            shows |= corner_shows(&list.camera, out);
            for (float way = 0; way < 12 && !throws; way += 0.37f) throws = corner_shows(&list.camera, (const float[3]){out[0] + sun[0] * way, out[1] + sun[1] * way, out[2] + sun[2] * way});
        }
        CHECK(far <= draw3d_model_reach(h));
        CHECK(!shows || got & SEEN_ITSELF);
        CHECK(!throws || got & SEEN_SHADOW);
        CHECK(!got || list3d_sees(&list, at, draw3d_model_reach(h) * size));       // the early question never says no to what is drawn
        all++, shown += shows, kept += (got & SEEN_ITSELF) != 0, shadows += throws, kept_shadows += (got & SEEN_SHADOW) != 0;
    }
    printf("  of %u figures %u show and %u are kept; %u throw a shadow into the picture and %u are kept for that\n", all, shown, kept, shadows, kept_shadows);
    printf("  the reach of the hero is %.2f m and of the imp %.2f m\n", (double)draw3d_model_reach(who[0]), (double)draw3d_model_reach(who[1]));
    CHECK(shown > 20 && kept < shown * 2 && kept < all / 2);
    close_all();
}

TEST(draw3d_lamp_tiles_forget_nobody) {
    if (!open_with(GPU_NULL, &SMALL)) return;
    static uint32_t tiles[TILES_3D];
    Pcg32 r;
    pcg32_seed(&r, 9, 1);
    uint32_t reached = 0, asked = 0, points = 0;
    for (int round = 0; round < 400; round++) {
        list3d_clear(&list);
        list.camera = any_camera(&r);
        for (int i = 0; i < LAMPS_3D; i++) {
            Lamp3D lamp = {.light = {1, 1, 1}};
            random_spot(&r, (const float[3]){-15, 0, -15}, (const float[3]){15, 4, 15}, lamp.at);
            lamp.reach = random_from(&r, 0.2f, 7);
            CHECK(add3d_lamp(&list, &lamp));
        }
        lamp_tiles(&list, 16.0f / 9, false, tiles);
        for (int k = 0; k < 200; k++) {
            const float px = random_part(&r) * 159.99f, py = random_part(&r) * 89.99f, far = random_from(&r, 0.1f, 40);
            float from[3], way[3];
            camera3d_ray(&list.camera, px, py, 160, 90, from, way);
            const float along = list.camera.angle > 0 ? far : 200 - 20 + far, p[3] = {from[0] + way[0] * along, from[1] + way[1] * along, from[2] + way[2] * along};
            const uint32_t mask = tiles[(uint32_t)(py / 5) * TILES_ACROSS + (uint32_t)(px / 5)];
            for (uint32_t i = 0; i < LAMPS_3D; i++) {
                const float d[3] = {list.lamps[i].at[0] - p[0], list.lamps[i].at[1] - p[1], list.lamps[i].at[2] - p[2]};
                const bool lit = dot3(d, d) < list.lamps[i].reach * list.lamps[i].reach;
                CHECK(!lit || mask >> i & 1);
                reached += lit, asked += mask >> i & 1;
            }
            points++;
        }
    }
    printf("  of 32 lamps %.2f reach a point and %.2f are asked\n", (double)reached / points, (double)asked / points);
    CHECK(asked < points * LAMPS_3D / 2);
    close_all();
}

// The same pictures with and without leaving anything out, byte for byte: figures, sprites, half see-through things, sparks and lamps
// all around the picture, a low sun, and cameras of every kind. A real card is allowed one step of 255 in a few places. Which square of
// the map a lamp gets depends on the pictures before, and a sixth of the map is no exact number: the last bit of where the card looks
// for the shadow differs, also between two pictures with nothing left out (an RTX 3060: one byte in 18 million).
TEST(draw3d_gpu_leaves_out_only_what_nobody_sees) {
    if (!on_gpu()) return;
    const Handle who[2] = {figure_load(&HERO_OUTFIT), figure_load(&IMP_OUTFIT)};
    uint8_t dots[8 * 8 * 4];
    for (int i = 0; i < 64; i++) memcpy(&dots[i * 4], (const uint8_t[4]){(uint8_t)(i * 4), 200, 90, (i + i / 8) % 3 ? 255 : 0}, 4);
    const Handle image = draw3d_image(dots, 8, 8, 0);
    uint8_t *whole = malloc(PIXELS);
    Pcg32 r;
    pcg32_seed(&r, 3, 8);
    uint32_t items = 0, seen = 0, shadows = 0;
    float lamps = 0;
    enum { ROUNDS = 14 };
    for (int round = 0; round < ROUNDS; round++) {
        list3d_clear(&list);
        list.look = look3d_default();
        list.look.sun_way[0] = random_from(&r, -2, 2);
        list.look.sun_way[2] = random_from(&r, -2, 2);
        list.look.contact = round & 1 ? 0.8f : 0, list.look.ink = round & 2 ? 1 : 0;
        list.camera = any_camera(&r);
        list.camera.tilt = random_from(&r, 0.3f, 1.4f);
        list.camera.distance = random_from(&r, 4, 20);
        add3d_model(&list, &(Model3D){.model = MODEL_PLANE, .place = place3d((const float[3]){0, 0, 0}, 0, (const float[3]){80, 1, 80}), .tint = 0xFF8090A0});
        for (int i = 0; i < 60; i++) {
            float at[3], size[3] = {1, 1, 1};
            random_spot(&r, (const float[3]){-22, 0, -22}, (const float[3]){22, 0, 22}, at);
            at[1] = i % 9 ? 0 : 1.5f;
            size[1] = random_from(&r, 0.5f, 3);
            const Pose3D pose = any_pose(who[i & 1], &r);
            const float fade = i % 5 == 0 ? random_part(&r) : 0;
            if (i % 3 == 0) add3d_model(&list, &(Model3D){.model = MODEL_BOX + (uint32_t)i % 5, .place = place3d(at, (float)i, size), .fade = fade, .flags = i % 4 ? 0 : NO_SHADOW_3D});
            else if (i % 3 == 1) add3d_model(&list, &(Model3D){.model = who[i & 1], .place = place3d(at, (float)i, NULL), .pose = &pose, .fade = fade, .flags = FIGURE_3D});
            else add3d_sprite(&list, &(Sprite3D){.image = image, .at = {at[0], at[1], at[2]}, .width = 1.4f, .height = size[1], .turn = i % 4 ? 0 : 0.5f, .fade = fade, .flags = i % 7 ? 0 : LYING_3D});
        }
        for (int i = 0; i < 200; i++) {
            Spark3D spark = {.color = 0x90FFC060, .cover = i & 1 ? 1 : 0, .image = i % 3 ? 0 : image, .turn = (float)i};
            random_spot(&r, (const float[3]){-20, 0, -20}, (const float[3]){20, 3, 20}, spark.at);
            random_spot(&r, (const float[3]){-2, 0.3f, -2}, (const float[3]){2, 0.3f, 2}, spark.tail);
            spark.size = random_from(&r, 0.05f, 1);
            add3d_spark(&list, &spark);
        }
        for (int i = 0; i < 40; i++) {
            float at[6][3], to[6][3];
            for (int k = 0; k < 6; k++) random_spot(&r, (const float[3]){-20, 0, -20}, (const float[3]){20, 3, 20}, at[k]), random_spot(&r, (const float[3]){-20, 0, -20}, (const float[3]){20, 3, 20}, to[k]);
            add3d_band(&list, &(Band3D){.at = (const float (*)[3])at, .to = i & 1 ? (const float (*)[3])to : NULL, .count = 6, .width = 0.5f, .color = 0x60C0A0FF, .cover = i & 2 ? 0.5f : 0});
        }
        for (int i = 0; i < LAMPS_3D; i++) {
            Lamp3D lamp = {.light = {2, 1, 0.5f}};
            random_spot(&r, (const float[3]){-18, 1.4f, -18}, (const float[3]){18, 1.4f, 18}, lamp.at);
            lamp.reach = random_from(&r, 1, 7);
            if (i < 14) lamp.shadow = 0.5f + 0.5f * (float)(i & 1), lamp.gap = 0.1f, lamp.angle = i < 10 ? 0.3f + 0.2f * (float)i : 0, lamp.way[0] = (float)(i % 3 - 1), lamp.way[1] = -1;
            add3d_lamp(&list, &lamp);
        }
        CHECK_EQ(list.refused, 0);
        for (int pass = 0; pass < 2; pass++) {
            CHECK(gpu_begin(NULL, NULL));
            draw3d_upload(&(View3D){.list = &list, .target = target, .w = W, .h = H, .whole = pass == 0}, 1);
            draw3d_draw(0);
            gpu_end();
            CHECK(gpu_readback(target, pass ? pixels : whole, PIXELS));
        }
        const Seen3DCount n = draw3d_seen(0);
        items += n.items, seen += n.seen, shadows += n.shadows, lamps += n.lamps;
        uint32_t differ = 0;
        int most = 0;
        for (int i = 0; i < PIXELS; i++) differ += whole[i] != pixels[i], most = abs(whole[i] - pixels[i]) > most ? abs(whole[i] - pixels[i]) : most;
        if (differ) printf("  picture %d: %u bytes differ by up to %d\n", round, differ, most);
        CHECK(differ == 0 || (!strstr(gpu_driver_name(), "llvmpipe") && differ <= 4 && most == 1));
    }
    printf("  of %u things %u were drawn and %u into the shadow map; a pixel asked %.1f of 32 lamps\n", items, seen, shadows, (double)lamps / ROUNDS);
    CHECK(seen < items / 2 && shadows < items);
    free(whole);
    close_all();
}

// ---- legs ----
TEST(draw3d_legs_reach_the_ground) {
    if (!open_with(GPU_NULL, &SMALL)) return;
    const Handle who = figure_load(&HERO_OUTFIT);
    const int32_t walk = draw3d_clip(who, "walk");
    float at[FEET_3D][3], now[FEET_3D][3];
    Pose3D pose;
    pose3d_sample(who, -1, 0, true, &pose);
    CHECK_EQ(pose3d_feet(who, &pose, at), 2);
    CHECK(at[0][1] < 0.15f && at[1][1] < 0.15f && at[0][0] * at[1][0] < 0);
    Pcg32 r;
    pcg32_seed(&r, 6, 6);
    float worst = 0, other = 0;
    for (int round = 0; round < 2000; round++) {
        pose3d_sample(who, walk, random_from(&r, 0, 2), true, &pose);
        pose3d_feet(who, &pose, at);
        const uint32_t foot = round & 1;
        // Up by a high step, or down by as much as a bent knee gives back.
        float to[3];
        random_spot(&r, (const float[3]){-0.05f, -0.02f, -0.1f}, (const float[3]){0.05f, 0.4f, 0.1f}, to);
        for (int i = 0; i < 3; i++) to[i] += at[foot][i];
        const Pose3D before = pose;
        pose3d_step(who, &pose, foot, to, NULL);
        pose3d_feet(who, &pose, now);
        const Model *m = model_find(who);
        float hip[3], miss[3] = {now[foot][0] - to[0], now[foot][1] - to[1], now[foot][2] - to[2]};
        Place3D place;
        pose3d_joint(who, &pose, m->feet[foot].hip, &place);
        for (int i = 0; i < 3; i++) hip[i] = place.m[i * 4 + 3] - to[i], other = max3f(other, fabsf(now[!foot][i] - at[!foot][i]));
        const float far = sqrtf(dot3(miss, miss)), leg = sqrtf(dot3(hip, hip));
        if (leg < 0.785f) worst = max3f(worst, far);
        for (uint32_t j = 0; j < pose.count; j++) {                 // nothing but the leg moves, and no bone gets longer
            const bool of_leg = (int32_t)j == m->feet[foot].hip || (int32_t)j == m->feet[foot].knee || (int32_t)j == m->feet[foot].foot;
            CHECK(memcmp(pose.joints[j].position, before.joints[j].position, sizeof(float[3])) == 0 && pose.joints[j].scale == before.joints[j].scale);
            CHECK(of_leg || memcmp(&pose.joints[j], &before.joints[j], sizeof(Joint3D)) == 0);
        }
    }
    printf("  an ankle comes to within %.4f mm of its place, the other one moves by %.4f mm\n", (double)worst * 1000, (double)other * 1000);
    CHECK(worst < 5e-4f && other == 0);
    // A place that no leg reaches: it points there, and everything stays a number.
    pose3d_sample(who, walk, 0.3f, true, &pose);
    pose3d_step(who, &pose, 0, (const float[3]){0, -50, 0}, NULL), pose3d_step(who, &pose, 1, (const float[3]){0, 3, 0}, NULL);
    pose3d_step(who, &pose, 9, (const float[3]){0, 0, 0}, NULL);
    CHECK(sane3d(pose.joints[0].position, pose.count * 8u));
    // Shifting takes the feet along, and nothing else changes.
    pose3d_feet(who, &pose, at), pose3d_shift(who, &pose, (const float[3]){0.1f, -0.2f, 0.3f}), pose3d_feet(who, &pose, now);
    for (int f = 0; f < 2; f++) CHECK(fabsf(now[f][0] - at[f][0] - 0.1f) < 1e-5f && fabsf(now[f][1] - at[f][1] + 0.2f) < 1e-5f && fabsf(now[f][2] - at[f][2] - 0.3f) < 1e-5f);
    float none[FEET_3D][3];
    CHECK_EQ(pose3d_feet(MODEL_BOX, &pose, none), 0);
    close_all();
}

// ---- shadows of lamps, spotlights, baked light ----
static bool lamp_sees(const Lamp3D *lamp, const float p[3]) {      // a ray from the lamp: does it get to p?
    float way[3] = {p[0] - lamp->at[0], p[1] - lamp->at[1], p[2] - lamp->at[2]};
    const float far = unit3(way);
    Hit3D hit;
    return !list3d_hit(&list, lamp->at, way, &hit) || hit.distance > far - 0.02f;
}

// The part of a spotlight that gets to p, without shadows.
static float cone(const Lamp3D *lamp, const float p[3]) {
    if (lamp->angle <= 0) return 1;
    float way[3] = {p[0] - lamp->at[0], p[1] - lamp->at[1], p[2] - lamp->at[2]}, to[3] = {lamp->way[0], lamp->way[1], lamp->way[2]};
    unit3(way), unit3(to);
    const float half = lamp->angle * 0.5f, open = eng_cosf(half);
    return smooth(open, open + max3f(eng_cosf(half * (1 - lamp->soft)) - open, 1e-3f), dot3(way, to));
}

// Boxes, a figure and a floor around lamps of both kinds. Each pixel that is not at the edge of a shadow has the light of the formula, and
// a ray from the lamp says which.
TEST(draw3d_gpu_lamp_shadows_are_where_rays_say) {
    if (!on_gpu()) return;
    Pcg32 r;
    pcg32_seed(&r, 5, 12);
    uint32_t lit = 0, dark = 0, wrong = 0;
    float worst = 0;
    for (int round = 0; round < 10; round++) {
        plain_look(&list);
        for (int i = 0; i < 3; i++) list.look.sky[i] = list.look.ground[i] = 0.05f;
        list.look.edge = 0.5f;
        list.camera = (Camera3D){.distance = 11, .turn = (float)round, .tilt = 0.9f, .angle = round % 3 ? 0.7f : 0, .height = 9};
        add3d_model(&list, &(Model3D){.model = MODEL_PLANE, .place = place3d((const float[3]){0, 0, 0}, 0, (const float[3]){30, 1, 30})});
        for (int i = 0; i < 9; i++) {
            float at[3], size[3];
            random_spot(&r, (const float[3]){-4, 0, -4}, (const float[3]){4, 0, 4}, at);
            random_spot(&r, (const float[3]){0.3f, 0.3f, 0.3f}, (const float[3]){1, 2.4f, 1}, size);
            if (at[0] * at[0] + at[2] * at[2] < 1.2f) at[0] += 2;
            add3d_model(&list, &(Model3D){.model = i % 3 ? MODEL_BOX : MODEL_WEDGE, .place = place3d(at, (float)i, size)});
        }
        Lamp3D lamp = {.at = {0, 1.4f, 0}, .reach = 9, .light = {2, 2, 2}, .shadow = round % 5 == 4 ? 0.6f : 1, .gap = 0.05f};
        if (round & 1) lamp.at[1] = 4, lamp.at[0] = -2, lamp.angle = 1.6f, lamp.soft = 0.2f, lamp.way[0] = 0.5f, lamp.way[1] = -1, lamp.way[2] = 0.2f;
        CHECK(add3d_lamp(&list, &lamp));
        shoot(&list, 1, true);
        for (uint32_t y = 6; y < H; y += 5) for (uint32_t x = 6; x < W; x += 5) {
            float from[3], way[3], a[3], b[3], light[3], want[3];
            Hit3D hit;
            camera3d_ray(&list.camera, (float)x + 0.5f, (float)y + 0.5f, (float)W, (float)H, from, way);
            if (!list3d_hit(&list, from, way, &hit)) continue;
            const float d[3] = {lamp.at[0] - hit.at[0], lamp.at[1] - hit.at[1], lamp.at[2] - hit.at[2]}, far = sqrtf(dot3(d, d));
            if (dot3(d, hit.normal) / far < 0.12f) continue;                // nearly along the surface: hardly any light
            const float texel = 2 * far / LAMP_SIDE_3D * 1.45f * (lamp.angle > 0 ? 1.1f : 1), reach = 4 * texel * far / dot3(d, hit.normal) + 0.03f;
            cross3(hit.normal, fabsf(hit.normal[1]) < 0.9f ? (const float[3]){0, 1, 0} : (const float[3]){1, 0, 0}, a);
            unit3(a);
            cross3(hit.normal, a, b);
            int seen = 0, tried = 0;
            for (int k = 0; k < 49; k++) {                        // close enough together that no slit of light is missed
                float p[3];
                for (int i = 0; i < 3; i++) p[i] = hit.at[i] + hit.normal[i] * 0.004f + (a[i] * (float)(k % 7 - 3) + b[i] * (float)(k / 7 - 3)) * reach / 3;
                seen += lamp_sees(&lamp, p), tried++;
            }
            if (seen != 0 && seen != tried) continue;                       // the edge of a shadow
            const float through = cone(&lamp, hit.at) * (seen ? 1 : 1 - lamp.shadow);
            Lamp3D left = lamp;
            for (int i = 0; i < 3; i++) left.light[i] *= through;
            light_reference(&list.look, &left, 1, hit.at, hit.normal, 1, light);
            screen_reference(light, 1, want);
            const float off = worst_channel(pixel(x, y), want);
            worst = max3f(worst, off);
            if (off > 6 && wrong++ < 6) printf("  round %d, %u %u: %d, not %.0f, seen %d of %d, normal %.2f %.2f %.2f, %.2f m away\n", round, x, y, pixel(x, y)[0], (double)want[0], seen, tried, (double)hit.normal[0], (double)hit.normal[1], (double)hit.normal[2], (double)far);
            lit += seen > 0, dark += seen == 0;
        }
    }
    printf("  %u lit points, %u in shadows, %u wrong, the largest difference is %.1f of 255\n", lit, dark, wrong, (double)worst);
    CHECK(lit > 5000 && dark > 3000 && wrong == 0);
    close_all();
}

// A room with nothing in it but its own floor and walls has no shadows, from any height.
TEST(draw3d_gpu_lamps_do_not_shade_a_bare_floor) {
    if (!on_gpu()) return;
    for (int step = 0; step < 14; step++) {
        plain_look(&list);
        list.camera = (Camera3D){.at = {0.3f, 0, 0.2f}, .distance = 9, .tilt = 0.96f, .turn = 0.3f * (float)step, .angle = 0.7f};
        add3d_model(&list, &(Model3D){.model = MODEL_PLANE, .place = place3d((const float[3]){0, 0, 0}, 0, (const float[3]){40, 1, 40})});
        Lamp3D lamp = {.at = {0.4f, 0.15f + 0.3f * (float)(step / 2), -0.3f}, .reach = 8, .light = {1.5f, 1.5f, 1.5f}, .shadow = 1};
        if (step & 1) lamp.angle = 2, lamp.way[0] = 1, lamp.way[1] = -0.8f, lamp.way[2] = 0.3f, lamp.soft = 1;
        add3d_lamp(&list, &lamp);
        shoot(&list, 1, true);
        float worst = 0;
        for (uint32_t y = 0; y < H; y += 3) for (uint32_t x = 0; x < W; x += 2) {
            float from[3], way[3], light[3], want[3];
            camera3d_ray(&list.camera, (float)x + 0.5f, (float)y + 0.5f, (float)W, (float)H, from, way);
            const float far = -from[1] / way[1], p[3] = {from[0] + way[0] * far, 0, from[2] + way[2] * far}, d[3] = {lamp.at[0] - p[0], lamp.at[1], lamp.at[2] - p[2]};
            if (lamp.at[1] / sqrtf(dot3(d, d)) < 0.06f) continue;           // the depth of a surface so nearly along the light is not followed any more
            Lamp3D left = lamp;
            for (int i = 0; i < 3; i++) left.light[i] *= cone(&lamp, p);
            light_reference(&list.look, &left, 1, p, (const float[3]){0, 1, 0}, 1, light);
            screen_reference(light, 1, want);
            worst = max3f(worst, worst_channel(pixel(x, y), want));
        }
        if (worst > 1.8f) printf("  a lamp %.2f m above the floor: %.1f of 255\n", (double)lamp.at[1], (double)worst);
        CHECK(worst <= 1.8f);
    }
    close_all();
}

// A square of the map stays while nothing in front of its lamp moves, and the picture is that of drawing everything anew.
TEST(draw3d_gpu_lamp_shadows_are_kept) {
    if (!on_gpu()) return;
    const Handle hero = figure_load(&HERO_OUTFIT);
    uint8_t *whole = malloc(PIXELS), dots[8 * 8 * 4];
    for (int i = 0; i < 64; i++) memcpy(&dots[i * 4], (const uint8_t[4]){200, (uint8_t)(i * 4), 90, (i + i / 8) % 3 ? 255 : 0}, 4);
    Handle leaf = draw3d_image(dots, 8, 8, IMAGE_NEAREST);
    Pcg32 r;
    pcg32_seed(&r, 21, 4);
    const Pose3D pose = any_pose(hero, &r);
    uint32_t again[9] = {0}, sides[9] = {0}, most = 0;
    int far = 0;
    for (int step = 0; step < 9; step++) {
        plain_look(&list);
        list.look = look3d_default();
        list.camera = (Camera3D){.at = {0, 0, step == 2 ? 0.4f : 0}, .distance = 12, .tilt = 0.8f, .angle = 0.7f};       // 2: only the camera moves
        add3d_model(&list, &(Model3D){.model = MODEL_PLANE, .place = place3d((const float[3]){0, 0, 0}, 0, (const float[3]){40, 1, 40})});
        for (int i = 0; i < 12; i++) {
            const float at[3] = {(float)(i % 4) * 2 - 3 + (i == 5 && step >= 3 ? 0.3f : 0), 0, (float)(i / 4) * 2 - 2};                   // 3: one box moves
            if (i % 3 == 2) add3d_sprite(&list, &(Sprite3D){.image = leaf, .at = {at[0], at[1], at[2]}, .width = 0.8f, .height = 1.2f});
            else add3d_model(&list, &(Model3D){.model = MODEL_BOX, .place = place3d(at, 0.3f, (const float[3]){0.6f, 1, 0.6f})});
        }
        if (step >= 7) add3d_model(&list, &(Model3D){.model = hero, .pose = &pose, .place = place3d((const float[3]){1, 0, 3}, 0, NULL)});       // a figure is never still
        for (int i = 0; i < 3; i++) {
            const int k = step == 4 ? 2 - i : i;                                                                                     // 4: the lamps come in another order
            add3d_lamp(&list, &(Lamp3D){.at = {(float)k * 3 - 3, 1.6f, 1}, .reach = 6, .light = {2, 1.5f, 1}, .shadow = 1, .gap = 0.1f, .angle = k == 2 ? 1.5f : 0, .way = {0.2f, -1, 0}, .soft = 0.3f, .picture = k == 2 ? leaf : 0});
        }
        if (step == 6) {
            for (int i = 0; i < 64; i++) dots[i * 4 + 3] = i & 1 ? 255 : 0;
            CHECK(draw3d_image_replace(leaf, dots, 8, 8, IMAGE_NEAREST));                                                                  // 6: other holes in the leaves
        }
        CHECK_EQ(list.refused, 0);
        shoot(&list, 1, false);
        sides[step] = draw3d_seen(0).lamp_sides, again[step] = draw3d_seen(0).lamp_sides_drawn;
        CHECK(gpu_begin(NULL, NULL));
        draw3d_upload(&(View3D){.list = &list, .target = target, .w = W, .h = H, .whole = true}, 1);
        draw3d_draw(0);
        gpu_end();
        CHECK(gpu_readback(target, whole, PIXELS));
        uint32_t differ = 0;
        for (int i = 0; i < PIXELS; i++) {                                 // another square of the map rounds the last bit another way, and a texel at an edge may flip
            const int off = abs(whole[i] - pixels[i]);
            far = off > far ? off : far;
            differ += off > 0;
        }
        CHECK(differ < PIXELS / 2000);
        CHECK_EQ(draw3d_seen(0).left_out, 0);
        shoot(&list, 1, false);                                             // and back again, over what `whole` left there
        memcpy(whole, pixels, PIXELS);
        shoot(&list, 1, false);
        if (step < 7) CHECK_EQ(memcmp(whole, pixels, PIXELS), 0);           // the figure is drawn again, and into another square
        most = differ > most ? differ : most;
    }
    printf("  at most %u of %d bytes differ, by %d at most\n", most, PIXELS, far);
    CHECK(far <= 32);
    for (int i = 0; i < 9; i++) printf("  step %d: %u sides, %u drawn\n", i, sides[i], again[i]);
    CHECK(again[0] == sides[0] && again[1] == 0 && again[2] <= 2 && again[3] > 0 && again[3] < sides[3] && again[4] == 0 && again[5] == 0 && again[6] == sides[6]);
    free(whole);
    close_all();
}

// The edge of a cone, and a picture: a window of four panes on the floor.
TEST(draw3d_gpu_spotlights_throw_pictures) {
    if (!on_gpu()) return;
    uint8_t panes[64 * 64 * 4];
    for (int y = 0; y < 64; y++) for (int x = 0; x < 64; x++) {
        const bool frame = x < 4 || x > 59 || y < 4 || y > 59 || (x > 29 && x < 34) || (y > 29 && y < 34);
        memcpy(&panes[(y * 64 + x) * 4], (const uint8_t[4]){frame ? 0 : 255, frame ? 0 : x < 32 ? 255 : 0, frame ? 0 : y < 32 ? 255 : 0, 255}, 4);
    }
    const Handle window = draw3d_image(panes, 64, 64, 0);
    float worst = 0;
    for (int kind = 0; kind < 3; kind++) {                                  // a cone, the picture straight down, the picture from the side
        plain_look(&list);
        ground(&list, 0xFFFFFFFF, 0);
        Lamp3D lamp = {.at = {0, 2, 0}, .reach = 8, .light = {1.5f, 1.5f, 1.5f}, .angle = 0.9f, .soft = 0.4f, .way = {0, -1, 0}, .picture = kind ? window : 0};
        if (kind == 2) lamp.at[0] = -1, lamp.way[0] = 0.5f, lamp.way[1] = -1;
        add3d_lamp(&list, &lamp);
        shoot(&list, 1, true);
        CHECK_EQ(draw3d_seen(0).left_out, 0);
        float to[3] = {lamp.way[0], lamp.way[1], lamp.way[2]}, right[3] = {1, 0, 0}, up[3];
        unit3(to);
        if (kind == 2) cross3(to, (const float[3]){0, 1, 0}, right), unit3(right);
        cross3(right, to, up);
        for (uint32_t y = 2; y < H; y += 7) for (uint32_t x = 2; x < W; x += 7) {
            float from[3], way[3], light[3], want[3];
            camera3d_ray(&list.camera, (float)x + 0.5f, (float)y + 0.5f, (float)W, (float)H, from, way);
            const float far = -from[1] / way[1], p[3] = {from[0] + way[0] * far, 0, from[2] + way[2] * far}, d[3] = {p[0] - lamp.at[0], p[1] - lamp.at[1], p[2] - lamp.at[2]};
            const float wide = eng_sinf(0.45f) / eng_cosf(0.45f) * dot3(d, to), u = dot3(d, right) / wide * 32 + 32, v = 32 - dot3(d, up) / wide * 32;
            float through[3] = {cone(&lamp, p), 0, 0};
            through[1] = through[2] = through[0];
            if (kind) {
                const float near_line = min3f(min3f(min3f(fabsf(u - 4), fabsf(u - 60)), min3f(fabsf(u - 30), fabsf(u - 34))), min3f(min3f(fabsf(v - 4), fabsf(v - 60)), min3f(fabsf(v - 30), fabsf(v - 34))));
                if (near_line < 1.2f) continue;                             // where the picture itself is soft
                const bool frame = u < 4 || u > 60 || v < 4 || v > 60 || (u > 30 && u < 34) || (v > 30 && v < 34);
                through[0] = !frame, through[1] = !frame && u < 32, through[2] = !frame && v < 32;
            }
            Lamp3D left = lamp;
            for (int i = 0; i < 3; i++) left.light[i] *= through[i];
            light_reference(&list.look, &left, 1, p, (const float[3]){0, 1, 0}, 1, light);
            screen_reference(light, 1, want);
            const float off = worst_channel(pixel(x, y), want);
            if (off > 4 && worst <= 4) printf("  kind %d at %.2f %.2f, u %.1f v %.1f: %d %d %d, not %.0f %.0f %.0f\n", kind, (double)p[0], (double)p[2], (double)u, (double)v, pixel(x, y)[0], pixel(x, y)[1], pixel(x, y)[2], (double)want[0], (double)want[1], (double)want[2]);
            worst = max3f(worst, off);
        }
    }
    printf("  the largest difference to the formula is %.2f of 255\n", (double)worst);
    CHECK(worst <= 4);
    close_all();
}

// Eight lamps that shine all around have shadows, the ninth shines without, a spotlight after it finds no room either, and nothing else changes.
TEST(draw3d_lamps_without_room_shine_on) {
    if (!open_with(GPU_NULL, &SMALL)) return;
    for (int round = 0; round < 3; round++) {
        plain_look(&list);
        list.camera.distance = 30;
        add3d_model(&list, &(Model3D){.model = MODEL_PLANE, .place = place3d((const float[3]){0, 0, 0}, 0, (const float[3]){40, 1, 40})});
        const int count = round == 1 ? 32 : 10;
        for (int i = 0; i < count; i++) CHECK(add3d_lamp(&list, &(Lamp3D){.at = {(float)(i % 8) - 4, 1, (float)(i / 8)}, .reach = 5, .light = {1, 1, 1}, .shadow = 1, .angle = round == 1 || (round == 0 && i == 9) ? 1 : 0}));
        CHECK(gpu_begin(NULL, NULL));
        draw3d_upload(&(View3D){.list = &list, .target = target, .w = W, .h = H}, 1);
        draw3d_draw(0);
        gpu_end();
        const Seen3DCount n = draw3d_seen(0);
        CHECK_EQ(n.left_out, round == 1 ? 0 : 2);
        CHECK(n.lamp_sides >= (round == 1 ? 32u : 8u) && n.lamp_sides <= LAMP_PLACES_3D);
    }
    Lamp3D bad = {.reach = 1, .light = {1, 1, 1}};
    const uint32_t before = list.refused;
    bad.way[1] = NAN;
    CHECK(!add3d_lamp(&list, &bad));
    bad.way[1] = 0, bad.angle = INFINITY;
    CHECK(!add3d_lamp(&list, &bad) && list.refused == before + 2);
    close_all();
}

// Light that was baked in Blender: it is what it is, a lamp shines on top of it, what moves takes the sun out of it, and it can be switched off.
TEST(draw3d_gpu_baked_light) {
    if (!on_gpu()) return;
    uint8_t half[2 * 2 * 4];
    for (int i = 0; i < 4; i++) memcpy(&half[i * 4], (const uint8_t[4]){188, 137, 99, 255}, 4);
    Maker *m = maker_new();
    maker_part(m, "floor", -1, 0, 1.5f, 1.5f, 1.5f);
    maker_face(m, (const float[3]){-10, 0, 10}, (const float[3]){10, 0, 10}, (const float[3]){10, 0, -10}, (const float[3]){-10, 0, -10});
    m->parts[0].light = maker_image(m, half, 2, 2);
    const Handle floor = maker_load(m);
    float baked[3], light[3], want[3], worst = 0;
    light3d(0xFF000000u | 188 | 137 << 8 | 99 << 16, 1.5f, baked);
    for (int kind = 0; kind < 6; kind++) {                                  // 4 and 5: a lamp that is in the baked light, and somebody in front of it
        plain_look(&list);
        list.camera = (Camera3D){.at = {2, 0, 0}, .distance = 5, .tilt = 1.57079633f, .angle = 0.4f};
        for (int i = 0; i < 3; i++) list.look.sun[i] = kind == 2 ? 0.4f : 0, list.look.sky[i] = 0.1f;
        add3d_model(&list, &(Model3D){.model = floor, .place = place3d((const float[3]){0, 0, 0}, 0, NULL), .baked_off = kind == 3 ? 0.75f : 0});
        if (kind == 1) add3d_lamp(&list, &(Lamp3D){.at = {2, 1.5f, 0}, .reach = 6, .light = {0.8f, 0.4f, 0.4f}});
        if (kind == 2) add3d_model(&list, &(Model3D){.model = MODEL_BOX, .place = place3d((const float[3]){2, 6, 0}, 0, (const float[3]){8, 0.1f, 8})});       // above the camera, so that all is in its shadow
        const Lamp3D candle = {.at = {2, 5.6f, 0}, .reach = 40, .light = {4, 4, 4}, .shadow = 1, .in_baked = true};
        if (kind >= 4) add3d_lamp(&list, &candle);
        if (kind == 5) add3d_model(&list, &(Model3D){.model = MODEL_BOX, .place = place3d((const float[3]){2, 5.2f, 0}, 0, (const float[3]){1, 0.1f, 1})});
        shoot(&list, 1, true);
        const Look3D none = {.exposure = 1};
        float kept[3];
        light_reference(&none, &candle, 1, (const float[3]){2, 0, 0}, (const float[3]){0, 1, 0}, 1, kept);
        light_reference(&none, list.lamps, kind == 1,  (const float[3]){2, 0, 0}, (const float[3]){0, 1, 0}, 1, light);
        for (int i = 0; i < 3; i++) {
            float sun[3];
            warm(1, sun);
            light[i] += kind == 2 ? max3f(baked[i] - 0.4f * sun[i], 0.1f) : kind == 5 ? max3f(baked[i] - kept[i], 0.1f) : baked[i] * (kind == 3 ? 0.25f : 1);
        }
        screen_reference(light, 1, want);
        const float off = worst_channel(pixel(W / 2, H / 2), want);
        if (off > 2) printf("  kind %d: %d %d %d, not %.1f %.1f %.1f\n", kind, pixel(W / 2, H / 2)[0], pixel(W / 2, H / 2)[1], pixel(W / 2, H / 2)[2], (double)want[0], (double)want[1], (double)want[2]);
        worst = max3f(worst, off);
    }
    printf("  the largest difference is %.2f of 255\n", (double)worst);
    CHECK(worst <= 2);
    close_all();
}

// A band across the middle of the picture: as bright as the formula in band.hlsl says, along it and across it, and nothing beside it.
TEST(draw3d_gpu_bands) {
    if (!on_gpu()) return;
    float worst[2] = {0};
    for (int blade = 0; blade < 2; blade++) for (int cover = 0; cover < 2; cover++) {
        plain_look(&list);
        ground(&list, 0xFF404040, UNLIT_3D);
        float at[9][3], to[9][3];
        for (int k = 0; k < 9; k++) {
            at[k][0] = to[k][0] = 1 - (float)k * 0.25f, at[k][1] = to[k][1] = 1, at[k][2] = blade ? 0.3f : 0, to[k][2] = -0.3f;
        }
        CHECK(add3d_band(&list, &(Band3D){.at = (const float (*)[3])at, .to = blade ? (const float (*)[3])to : NULL, .count = 9, .width = 0.6f, .color = 0xC0FFFFFF, .glow = 1.5f, .cover = (float)cover}));
        CHECK(list.band_count == 8 && list.refused == 0);
        shoot(&list, 1, true);
        float floor[3];
        light3d(0xFF404040, 1, floor);
        int inside = 0;
        for (uint32_t y = 0; y < H; y += 3) for (uint32_t x = 0; x < W; x += 5) {
            float from[3], way[3], want[3], light[3];
            camera3d_ray(&list.camera, (float)x + 0.5f, (float)y + 0.5f, (float)W, (float)H, from, way);
            const float far = (1 - from[1]) / way[1], back = (1 - (from[0] + way[0] * far)) / 2, z = from[2] + way[2] * far;
            const float half = blade ? 0.3f : 0.3f * (1 - back), across = (half - z) / (2 * half), edge = min3f(half - fabsf(z), min3f(back, 1 - back) * 2);
            if (fabsf(edge) < 0.01f || (half < 0.05f && edge > 0)) continue;                    // a piece is drawn as two triangles, so where it gets thin the inside is bent
            const float middle = 1 - fabsf(across * 2 - 1), shape = blade ? across * across * saturate((1 - across) * 12) : middle * middle * (3 - 2 * middle);
            const float a = edge > 0 ? (1 - back) * (1 - back) * shape * 192 / 255 : 0;
            for (int k = 0; k < 3; k++) light[k] = floor[k] * (1 - a * (float)cover) + 1.5f * a;
            screen_reference(light, 1, want);
            worst[blade] = max3f(worst[blade], worst_channel(pixel(x, y), want));
            inside += a > 0;
        }
        CHECK(inside > 300);
    }
    printf("  the largest difference is %.1f of 255 for a blade, %.1f for a band that gets narrow\n", (double)worst[1], (double)worst[0]);
    CHECK(worst[1] < 3 && worst[0] < 18);           // a piece is two triangles, and what gets narrow is bent a little between them
    float bad[2][3] = {{0, 0, 0}, {NAN, 0, 0}};
    CHECK(!add3d_band(&list, &(Band3D){.at = (const float (*)[3])bad, .count = 2, .width = 1, .color = 0xFFFFFFFF}) && !add3d_band(&list, &(Band3D){.at = (const float (*)[3])bad, .count = 1, .width = 1}));
    static float many[BANDS_3D + 2][3];
    for (int i = 0; i < BANDS_3D + 2; i++) many[i][0] = (float)i;
    list3d_clear(&list);
    CHECK(!add3d_band(&list, &(Band3D){.at = (const float (*)[3])many, .count = BANDS_3D + 2, .width = 1}) && add3d_band(&list, &(Band3D){.at = (const float (*)[3])many, .count = BANDS_3D + 1, .width = 1}));
    CHECK(list.band_count == BANDS_3D && list.refused == 1);
    close_all();
}
