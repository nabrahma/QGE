// Damaged models must be refused, or be harmless. The input is a list of changes to a small valid model: six bytes each, the place
// (counted in words) and the new word. So the fuzzer gets past the header at once. An input that begins with 0xFF is a file itself.
#include "draw3d/test_model.h"

int LLVMFuzzerTestOneInput(const uint8_t *data, size_t size);
int LLVMFuzzerTestOneInput(const uint8_t *data, size_t size) {
    static uint8_t *good, *bad;
    static size_t bytes;
    static Arena arena;
    static List3D list;
    if (!good) {
        const Sizes3D sizes = {.vertices = 1 << 14, .indices = 1 << 16, .clip_bytes = 1 << 18, .image_bytes = 1 << 22, .w = 64, .h = 64};
        const size_t need = sizes3d_arena(&sizes) + (2u << 20);
        arena = arena_make(malloc(need), need);
        if (!gpu_init(GPU_NULL, NULL, "") || !draw3d_init(&arena, &sizes) || !list3d_init(&list, &arena)) abort();
        const uint8_t texels[4 * 4] = {255, 0, 0, 255, 0, 255, 0, 0, 0, 0, 255, 255, 9, 9, 9, 9};
        Maker *m = maker_new();
        maker_joint(m, "low", -1, 0, 0, 0), maker_joint(m, "top", 0, 0, 1, 0);
        maker_part(m, "one", maker_image(m, texels, 2, 2), MODEL_CUTOUT, 0, 0, 0);
        maker_box(m, 0, 0, 0, 1, 1, 1, 0);
        m->joint = m->next_joint = 1;
        maker_part(m, "two", -1, MODEL_TWO_SIDED, 0, 0, 0);
        maker_box(m, 0, 1, 0, 1, 1, 1, 0);
        m->clip_count = 1, m->clips[0].frames = 2;
        for (int f = 0; f < 2; f++) for (int j = 0; j < 2; j++) m->clips[0].poses[f][j] = (ModelPose){.position = {0, (float)j, 0}, .rotation = {0, (int16_t)(f * 9000), 0, 32000}, .scale = 1};
        bytes = maker_blob(m, &good);
        bad = malloc(bytes);
        free(m);
        if (model_check(good, bytes)) abort();
    }
    Handle h;
    if (size > 0 && data[0] == 0xFF) {
        uint8_t *file = malloc(size);
        memcpy(file, data + 1, size - 1);
        h = draw3d_model(file, size - 1);
        free(file);
    } else {
        memcpy(bad, good, bytes);
        for (; size >= 6; data += 6, size -= 6) memcpy(bad + (size_t)(data[0] | data[1] << 8) % (bytes / 4) * 4, data + 2, 4);
        h = draw3d_model(bad, bytes);
    }
    if (!h) return 0;
    Pose3D pose;
    Hit3D hit;
    list3d_clear(&list);
    pose3d_sample(h, 0, 0.02f, true, &pose);
    add3d_model(&list, &(Model3D){.model = h, .place = place3d((const float[3]){0, 0, 0}, 0, NULL), .pose = &pose});
    list3d_hit(&list, (const float[3]){0, 1, 5}, (const float[3]){0, 0, -1}, &hit);
    draw3d_forget();
    return 0;
}
