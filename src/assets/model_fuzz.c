// Any bytes may arrive in model_valid. In a model that it accepts, whoever draws may follow every number without looking.
#include "assets/assets.h"
#include "assets/model_blob.h"
#include <stdlib.h>
#include <string.h>

int LLVMFuzzerTestOneInput(const uint8_t *data, size_t size);

static float draw(const uint8_t *model) {
    const ModelBlob *m = (const ModelBlob *)model;
    const ModelVertex *vertices = (const ModelVertex *)(model + m->vertices);
    const uint32_t *indices = (const uint32_t *)(model + m->indices);
    const ModelJoint *joints = (const ModelJoint *)(model + m->joints);
    float sum = 0;
    for (uint32_t p = 0; p < m->part_count; p++) {
        const ModelPart *part = (const ModelPart *)(model + m->parts) + p;
        sum += (float)strlen(part->name);
        for (uint32_t i = 0; i < part->index_count; i++) {
            const ModelVertex *v = &vertices[indices[part->first_index + i]];
            sum += v->position[0];
            for (int k = 0; k < 4 && m->joint_count; k++) sum += joints[v->joints[k]].inverse_bind[k] * v->weights[k];
        }
        if (part->image < 0) continue;
        const ModelImage *image = (const ModelImage *)(model + m->images) + part->image;
        for (uint32_t i = 0; i < (image->packed ? packed_bytes(image->width, image->height) / 4 : image->width * image->height); i++) sum += (float)((const uint32_t *)(model + image->pixels))[i];
    }
    for (uint32_t c = 0; c < m->clip_count; c++) {
        const ModelClip *clip = (const ModelClip *)(model + m->clips) + c;
        const ModelPose *poses = (const ModelPose *)(model + clip->poses);
        sum += (float)strlen(clip->name);
        for (uint32_t i = 0; i < clip->frames * m->joint_count; i++) sum += poses[i].scale + poses[i].rotation[3];
    }
    float place[MODEL_MAX_JOINTS];
    for (uint32_t j = 0; j < m->joint_count; j++) {
        place[j] = joints[j].position[0] + (joints[j].parent < 0 ? 0 : place[joints[j].parent]);
        sum += place[j] + (float)strlen(joints[j].name);
    }
    return sum;
}

int LLVMFuzzerTestOneInput(const uint8_t *data, size_t size) {
    uint8_t *model = malloc(size + !size);                  // AddressSanitizer guards its exact end
    memcpy(model, data, size);
    if (model_valid(model, size)) {
        volatile float sum = draw(model);
        (void)sum;
    }
    free(model);
    return 0;
}
