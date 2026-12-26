// Models and images as `qge cook` writes them, made here: for tests that have no files of their own. base/test.h comes first.
#ifndef QGE_COOKED_H
#define QGE_COOKED_H
#include "assets/assets.h"
#include "platform/platform.h"
#define HEAD FIGURE_HEAD                                   // the editor has a HEAD of its own
#include "draw3d/test_model.h"
#undef HEAD

static inline void cooked_blob(const char *path, BlobType type, const void *cpu, size_t cpu_bytes, const void *gpu, size_t gpu_bytes) {
    const size_t gpu_at = (sizeof(BlobHeader) + cpu_bytes + BLOB_ALIGN - 1) / BLOB_ALIGN * BLOB_ALIGN, total = gpu_at + gpu_bytes;
    uint8_t *out = calloc(1, total);
    memcpy(out + sizeof(BlobHeader), cpu, cpu_bytes);
    if (gpu_bytes) memcpy(out + gpu_at, gpu, gpu_bytes);
    BlobHeader h = {.magic = BLOB_MAGIC, .type = (uint32_t)type, .version = BLOB_VERSION, .total_size = (uint32_t)total, .cpu_size = (uint32_t)cpu_bytes,
                    .gpu_offset = (uint32_t)gpu_at, .gpu_size = (uint32_t)gpu_bytes};
    h.content_hash = hash_bytes(HASH_START, out + sizeof h, total - sizeof h);
    memcpy(out, &h, sizeof h);
    CHECK(plat_write_file(path, out, total));
    free(out);
}
static inline void cooked_figure(const char *path, const Outfit *outfit) {                 // with a skeleton and clips
    Maker *m = maker_new();
    uint8_t *blob;
    figure_make(m, outfit);
    const size_t bytes = maker_blob(m, &blob);
    cooked_blob(path, BLOB_MODEL, blob, bytes, NULL, 0);
    free(blob);
    free(m);
}
static inline void cooked_image(const char *path, uint32_t w, uint32_t h, uint32_t columns, uint32_t rows) {                 // colours that say where one is
    uint8_t *rgba = malloc((size_t)w * h * 4);
    for (uint32_t i = 0; i < w * h; i++) memcpy(rgba + i * 4, (const uint8_t[4]){(uint8_t)(i % w * 255 / w), (uint8_t)(i / w * 255 / h), 90, 255}, 4);
    const ImageBlob image = {w, h, columns, rows, 0};
    cooked_blob(path, BLOB_IMAGE, &image, sizeof image, rgba, (size_t)w * h * 4);
    free(rgba);
}
#endif
