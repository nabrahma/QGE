// The cooked model of tools/cook/check/make_test_model.py: that it is accepted, and that nothing damaged is. Whether the
// numbers in it are right is tested by tools/cook/cook_test.py, straight against the .glb.
#include "assets/assets.h"
#include "assets/model_blob.h"
#include "base/test.h"

enum { MOST = 64 * 1024 };
static _Alignas(16) uint8_t model[MOST], copy[MOST];

static size_t read_model(void) {
    FILE *f = fopen(QGE_SOURCE "/tests/corpus/assets_model_fuzz/robot", "rb");
    size_t bytes = f ? fread(model, 1, sizeof model, f) : 0;
    if (f) fclose(f);
    CHECK(bytes > sizeof(ModelBlob) && bytes < MOST);
    return bytes;
}

TEST(assets_model_is_accepted) {
    size_t bytes = read_model();
    const ModelBlob *m = (const ModelBlob *)model;
    CHECK(model_valid(model, bytes));
    CHECK_EQ(m->part_count, 4);
    CHECK_EQ(m->clip_count, 2);
    CHECK_EQ(m->image_count, 1);
    CHECK(!model_valid(NULL, bytes) && !model_valid(model, 0) && !model_valid(model, sizeof(ModelBlob) - 1));
    memcpy(copy + 2, model, bytes);
    CHECK(!model_valid(copy + 2, bytes));                   // floats at a crooked address

    // The same as a blob, the way it comes from the disk.
    static _Alignas(16) uint8_t blob[MOST + 64];
    size_t total = (sizeof(BlobHeader) + bytes + BLOB_ALIGN - 1) / BLOB_ALIGN * BLOB_ALIGN;
    memset(blob, 0, sizeof blob);
    memcpy(blob + sizeof(BlobHeader), model, bytes);
    BlobHeader h = {.magic = BLOB_MAGIC, .type = BLOB_MODEL, .version = BLOB_VERSION, .total_size = (uint32_t)total, .cpu_size = (uint32_t)bytes, .gpu_offset = (uint32_t)total};
    h.content_hash = hash_bytes(HASH_START, blob + sizeof h, total - sizeof h);
    memcpy(blob, &h, sizeof h);
    CHECK(blob_valid(blob, total, BLOB_MODEL) && !blob_valid(blob, total, BLOB_IMAGE));
    blob[sizeof h] ^= 2;                                    // another version of the model, with a right hash
    h.content_hash = hash_bytes(HASH_START, blob + sizeof h, total - sizeof h);
    memcpy(blob, &h, sizeof h);
    CHECK(!blob_valid(blob, total, BLOB_MODEL));
}

// Every number that somebody would use as a place, a count or a size, set to what it must not be.
TEST(assets_model_damage_is_found) {
    size_t bytes = read_model();
    const ModelBlob *m = (const ModelBlob *)model;
    ModelBlob *c = (ModelBlob *)copy;
    const float nothing = (float)atof("nan");
#define REFUSED(change)                          \
    do {                                         \
        memcpy(copy, model, bytes);              \
        change;                                  \
        CHECK(!model_valid(copy, bytes));        \
    } while (0)
    REFUSED(c->version++);
    REFUSED(c->vertex_count = 0);
    REFUSED(c->vertex_count = MODEL_MAX_VERTICES + 1);
    REFUSED(c->vertex_count--);                             // an index points behind the last one
    REFUSED(c->index_count++);
    REFUSED(c->index_count -= 3);                           // the last part goes on
    REFUSED(c->part_count = 0);
    REFUSED(c->part_count = MODEL_MAX_PARTS + 1);
    REFUSED(c->image_count = 0);
    REFUSED(c->joint_count = 0);
    REFUSED(c->joint_count--);
    REFUSED(c->clip_count = MODEL_MAX_CLIPS + 1);
    uint32_t *offsets = &c->vertices;
    for (int i = 0; i < 6; i++) {
        REFUSED(offsets[i] = 0);
        REFUSED(offsets[i] += 2);
        REFUSED(offsets[i] = (uint32_t)bytes - 4);
        REFUSED(offsets[i] = UINT32_MAX - 3);
    }
    REFUSED(c->low[1] = nothing);
    REFUSED(c->high[0] = c->low[0] - 1);

    ModelVertex *vertices = (ModelVertex *)(copy + m->vertices);
    REFUSED(vertices[3].position[1] = nothing);
    REFUSED(vertices[3].uv[0] = 1e30f);
    REFUSED(vertices[3].joints[0] = (uint8_t)m->joint_count);
    REFUSED(vertices[3].weights[0]--);
    uint32_t *indices = (uint32_t *)(copy + m->indices);
    REFUSED(indices[m->index_count - 1] = m->vertex_count);
    ModelPart *parts = (ModelPart *)(copy + m->parts);
    REFUSED(parts[1].first_index = UINT32_MAX);
    REFUSED(parts[1].first_index++);
    REFUSED(parts[1].index_count = UINT32_MAX);
    REFUSED(parts[1].index_count = 0);
    REFUSED(parts[1].image = 1);
    REFUSED(parts[1].image = -2);
    REFUSED(parts[1].flags = 8);
    REFUSED(parts[1].color[2] = -1);
    REFUSED(parts[1].glow[2] = nothing);
    REFUSED(memset(parts[1].name, 'x', MODEL_NAME));
    ModelImage *images = (ModelImage *)(copy + m->images);
    REFUSED(images[0].width = 0);
    REFUSED(images[0].height = MODEL_MAX_IMAGE_SIZE + 1);
    REFUSED(images[0].pixels = (uint32_t)bytes - 60);
    REFUSED(images[0].packed = 2);
    ModelJoint *joints = (ModelJoint *)(copy + m->joints);
    REFUSED(joints[1].parent = 1);
    REFUSED(joints[1].parent = -2);
    REFUSED(joints[1].rotation[3] = 0; joints[1].rotation[0] = 0);
    REFUSED(joints[1].inverse_bind[11] = nothing);
    REFUSED(joints[1].scale[0] = nothing);
    REFUSED(memset(joints[1].name, 'x', MODEL_NAME));
    ModelClip *clips = (ModelClip *)(copy + m->clips);
    REFUSED(clips[1].frames = 0);
    REFUSED(clips[1].frames = MODEL_MAX_FRAMES);
    REFUSED(clips[1].poses += 2);
    REFUSED(clips[1].poses = (uint32_t)bytes - 24);
    ModelPose *poses = (ModelPose *)(copy + ((const ModelClip *)(model + m->clips))[1].poses);
    REFUSED(poses[5].position[0] = nothing);
    REFUSED(poses[5].scale = nothing);
    REFUSED(memset(poses[5].rotation, 0, sizeof poses[5].rotation));
#undef REFUSED
    memcpy(copy, model, bytes);
    CHECK(model_valid(copy, bytes));
    int accepted = 0;
    for (size_t size = 0; size < bytes; size += 4) accepted += model_valid(copy, size);
    CHECK_EQ(accepted, 0);                                  // the table of pictures is the last thing in it
}
