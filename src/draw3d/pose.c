// Where the joints of a figure are: a moment of a clip, a mix of two, and the matrices that carry its corners there.
#include "draw3d/inside.h"
#include <string.h>

static void joint_at_rest(const ModelJoint *j, Joint3D *out) {
    memcpy(out->position, j->position, sizeof out->position);
    memcpy(out->rotation, j->rotation, sizeof out->rotation);
    out->scale = (j->scale[0] + j->scale[1] + j->scale[2]) / 3;
}

static void quaternion_unit(float q[4]) {
    const float n = sqrtf(q[0] * q[0] + q[1] * q[1] + q[2] * q[2] + q[3] * q[3]);
    if (!(n > 1e-6f)) { q[0] = q[1] = q[2] = 0, q[3] = 1; return; }
    for (int i = 0; i < 4; i++) q[i] /= n;
}

// The short way round, by straight lines and back to length 1. Between two frames of a clip nobody can see the difference to a slerp.
static void joint_blend(Joint3D *a, const Joint3D *b, float part) {
    const float side = a->rotation[0] * b->rotation[0] + a->rotation[1] * b->rotation[1] + a->rotation[2] * b->rotation[2] + a->rotation[3] * b->rotation[3];
    const float other = side < 0 ? -part : part;
    for (int i = 0; i < 3; i++) a->position[i] += (b->position[i] - a->position[i]) * part;
    for (int i = 0; i < 4; i++) a->rotation[i] = a->rotation[i] * (1 - part) + b->rotation[i] * other;
    a->scale += (b->scale - a->scale) * part;
    quaternion_unit(a->rotation);
}

static void joint_of_frame(const ModelPose *m, Joint3D *out) {
    memcpy(out->position, m->position, sizeof out->position);
    for (int i = 0; i < 4; i++) out->rotation[i] = (float)m->rotation[i] / 32767;
    out->scale = m->scale;
    quaternion_unit(out->rotation);
}

bool pose3d_sample(Handle model, int32_t clip, float seconds, bool loop, Pose3D *out) {
    const Model *m = model_find(model);
    out->count = m ? m->joint_count : 0;
    const ModelClip *c = m && clip >= 0 ? model_clip(m, (uint32_t)clip) : NULL;
    if (!c) {
        for (uint32_t i = 0; i < out->count; i++) {
            joint_at_rest(&model_joint_data(m)[i], &out->joints[i]);
            quaternion_unit(out->joints[i].rotation);
        }
        return false;
    }
    const float last = (float)(c->frames - 1);
    float at = seconds * MODEL_CLIP_HZ;
    if (!(at > -1e9f && at < 1e9f)) at = 0;
    if (loop && last > 0) at -= floorf(at / last) * last;
    at = clamp3f(at, 0, last);
    const uint32_t frame = (uint32_t)at, next = frame + 1 < c->frames ? frame + 1 : frame;
    const ModelPose *poses = model_clip_poses(c);
    for (uint32_t i = 0; i < m->joint_count; i++) {
        Joint3D b;
        joint_of_frame(&poses[frame * m->joint_count + i], &out->joints[i]);
        joint_of_frame(&poses[next * m->joint_count + i], &b);
        joint_blend(&out->joints[i], &b, at - (float)frame);
    }
    return true;
}

void pose3d_blend(Pose3D *pose, const Pose3D *other, float part) {
    part = clamp3f(part, 0, 1);
    for (uint32_t i = 0; i < pose->count && i < other->count; i++) joint_blend(&pose->joints[i], &other->joints[i], part);
}

static Place3D place_of_joint(const Joint3D *j) {
    const float x = j->rotation[0], y = j->rotation[1], z = j->rotation[2], w = j->rotation[3], s = j->scale;
    return (Place3D){{(1 - 2 * (y * y + z * z)) * s, 2 * (x * y - w * z) * s, 2 * (x * z + w * y) * s, j->position[0],
                      2 * (x * y + w * z) * s, (1 - 2 * (x * x + z * z)) * s, 2 * (y * z - w * x) * s, j->position[1],
                      2 * (x * z - w * y) * s, 2 * (y * z + w * x) * s, (1 - 2 * (x * x + y * y)) * s, j->position[2]}};
}

void pose_matrices(const Model *m, const Pose3D *pose, Place3D world[JOINTS_3D]) {
    const ModelJoint *joint = model_joint_data(m);
    for (uint32_t i = 0; i < m->joint_count; i++) {
        world[i] = place_of_joint(&pose->joints[i]);
        if (joint[i].parent >= 0) world[i] = place3d_mul(&world[joint[i].parent], &world[i]);
    }
}

void pose_skin(const Model *m, const Pose3D *pose, Place3D *skin) {
    Place3D world[JOINTS_3D];
    pose_matrices(m, pose, world);
    for (uint32_t i = 0; i < m->joint_count; i++) skin[i] = place3d_mul(&world[i], (const Place3D *)model_joint_data(m)[i].inverse_bind);
}

bool pose3d_joint(Handle model, const Pose3D *pose, int32_t joint, Place3D *out) {
    const Model *m = model_find(model);
    *out = place3d((float[3]){0, 0, 0}, 0, NULL);
    if (!m || joint < 0 || (uint32_t)joint >= m->joint_count || pose->count != m->joint_count) return false;
    Place3D world[JOINTS_3D];
    pose_matrices(m, pose, world);
    *out = world[joint];
    return true;
}
