// Checks a cooked model, number by number. cook uses the same code on what it wrote.
#include "assets/model_blob.h"
#include "base/base.h"
#include <math.h>
#include <string.h>

typedef struct { const uint8_t *bytes; size_t size; } Bytes;

// An array of `count` items at `offset`, inside of the model and at an address that fits. NULL when it is not.
static const void *array(const Bytes *b, uint32_t offset, uint64_t count, size_t item) {
    return offset % 4 == 0 && offset >= sizeof(ModelBlob) && offset <= b->size && count * item <= b->size - offset ? b->bytes + offset : NULL;
}
static bool sane(const float *v, int count, float most) {
    for (int i = 0; i < count; i++)
        if (!(fabsf(v[i]) <= most)) return false;           // also when it is not a number
    return true;
}
static bool named(const char name[MODEL_NAME]) { return memchr(name, 0, MODEL_NAME) != NULL; }

bool model_valid(const void *model, size_t bytes) {
    const Bytes b = {model, bytes};
    ModelBlob h;
    if (!model || (uintptr_t)model % 4 != 0 || bytes < sizeof h) return false;
    memcpy(&h, model, sizeof h);
    if (h.version != MODEL_VERSION || h.vertex_count - 1 >= MODEL_MAX_VERTICES || h.index_count - 1 >= MODEL_MAX_INDICES || h.index_count % 3 != 0) return false;
    if (h.part_count - 1 >= MODEL_MAX_PARTS || h.image_count > MODEL_MAX_IMAGES || h.joint_count > MODEL_MAX_JOINTS || h.clip_count > MODEL_MAX_CLIPS) return false;
    if (h.clip_count > 0 && h.joint_count == 0) return false;
    if (!sane(h.low, 3, 1e9f) || !sane(h.high, 3, 1e9f)) return false;
    for (int i = 0; i < 3; i++) if (h.low[i] > h.high[i]) return false;
    const ModelVertex *vertices = array(&b, h.vertices, h.vertex_count, sizeof *vertices);
    const uint32_t *indices = array(&b, h.indices, h.index_count, sizeof *indices);
    const ModelPart *parts = array(&b, h.parts, h.part_count, sizeof *parts);
    const ModelImage *images = array(&b, h.images, h.image_count, sizeof *images);
    const ModelJoint *joints = array(&b, h.joints, h.joint_count, sizeof *joints);
    const ModelClip *clips = array(&b, h.clips, h.clip_count, sizeof *clips);
    if (!vertices || !indices || !parts || !images || !joints || !clips) return false;

    for (uint32_t i = 0; i < h.vertex_count; i++) {
        const ModelVertex *v = &vertices[i];
        uint32_t sum = 0;
        for (int k = 0; k < 4; k++) {
            sum += v->weights[k];
            if (v->joints[k] >= h.joint_count && v->joints[k] != 0) return false;
        }
        if (sum != (h.joint_count ? 255u : 0u) || !sane(v->position, 3, 1e9f) || !sane(v->uv, 2, 1e9f)) return false;
    }
    for (uint32_t i = 0; i < h.index_count; i++) if (indices[i] >= h.vertex_count) return false;
    for (uint32_t i = 0; i < h.part_count; i++) {
        const ModelPart *p = &parts[i];
        if (p->index_count == 0 || p->index_count % 3 != 0 || p->first_index % 3 != 0) return false;
        if (p->first_index > h.index_count || p->index_count > h.index_count - p->first_index) return false;
        if (p->image < -1 || p->image >= (int32_t)h.image_count || p->light < -1 || p->light >= (int32_t)h.image_count || p->flags > (MODEL_CUTOUT | MODEL_TWO_SIDED | MODEL_UNLIT) || !named(p->name)) return false;
        if (!sane(p->color, 4, 1e6f) || !sane(p->glow, 3, 1e6f)) return false;
        for (int k = 0; k < 7; k++) if ((k < 4 ? p->color[k] : p->glow[k - 4]) < 0) return false;
    }
    for (uint32_t i = 0; i < h.image_count; i++) {
        const ModelImage *image = &images[i];
        if (image->width - 1 >= MODEL_MAX_IMAGE_SIZE || image->height - 1 >= MODEL_MAX_IMAGE_SIZE) return false;
        if (image->packed > 1) return false;
        if (!(image->packed ? array(&b, image->pixels, packed_bytes(image->width, image->height), 1) : array(&b, image->pixels, (uint64_t)image->width * image->height, 4))) return false;
    }
    for (uint32_t i = 0; i < h.joint_count; i++) {
        const ModelJoint *j = &joints[i];
        if (j->parent < -1 || j->parent >= (int32_t)i || !named(j->name)) return false;
        if (!sane(j->inverse_bind, 12, 1e12f) || !sane(j->position, 3, 1e9f) || !sane(j->rotation, 4, 1.01f) || !sane(j->scale, 3, 1e9f)) return false;
        const float *q = j->rotation, length = q[0] * q[0] + q[1] * q[1] + q[2] * q[2] + q[3] * q[3];
        if (!(length > 0.99f && length < 1.01f)) return false;
    }
    for (uint32_t i = 0; i < h.clip_count; i++) {
        const ModelClip *c = &clips[i];
        if (c->frames - 1 >= MODEL_MAX_FRAMES || !named(c->name)) return false;
        const ModelPose *poses = array(&b, c->poses, (uint64_t)c->frames * h.joint_count, sizeof *poses);
        if (!poses) return false;
        for (uint32_t k = 0; k < c->frames * h.joint_count; k++) {
            const int16_t *q = poses[k].rotation;
            float length = 0;
            for (int n = 0; n < 4; n++) length += (float)q[n] * (float)q[n] / (32767.0f * 32767.0f);
            if (!sane(poses[k].position, 3, 1e9f) || !sane(&poses[k].scale, 1, 1e9f) || !(length > 0.99f && length < 1.01f)) return false;
        }
    }
    return true;
}
