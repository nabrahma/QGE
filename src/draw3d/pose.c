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
static float dot4(const float a[4], const float b[4]) { return a[0] * b[0] + a[1] * b[1] + a[2] * b[2] + a[3] * b[3]; }
static void joint_mix(Joint3D *a, const Joint3D *b, float part, bool turned) {     // turned: -q of the one goes with q of the other
    const float other = turned ? -part : part;
    for (int i = 0; i < 3; i++) a->position[i] += (b->position[i] - a->position[i]) * part;
    for (int i = 0; i < 4; i++) a->rotation[i] = a->rotation[i] * (1 - part) + b->rotation[i] * other;
    a->scale += (b->scale - a->scale) * part;
    quaternion_unit(a->rotation);
}

static void joint_blend(Joint3D *a, const Joint3D *b, float part) { joint_mix(a, b, part, dot4(a->rotation, b->rotation) < 0); }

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

// Which joints are moved: a parent always stands before its children, so one pass is enough.
static uint64_t joints_from(const Model *m, int32_t from) {
    if (from < 0) return ~0ull;
    const ModelJoint *joint = model_joint_data(m);
    uint64_t bits = 0;
    for (uint32_t i = (uint32_t)from; i < m->joint_count; i++)
        if (i == (uint32_t)from || (joint[i].parent >= 0 && bits >> joint[i].parent & 1)) bits |= 1ull << i;
    return bits;
}
_Static_assert(JOINTS_3D <= 64, "one bit for each joint");

void pose3d_over(Handle model, Pose3D *pose, const Pose3D *other, int32_t from, float part) {
    const Model *m = model_find(model);
    if (!m || from >= (int32_t)m->joint_count || pose->count != m->joint_count || other->count != m->joint_count) return;
    const uint64_t bits = joints_from(m, from);
    part = clamp3f(part, 0, 1);
    // Two clips that both move can be half a circle apart, and then the shorter way is another one in every tick: a staff snaps around.
    // So the way is the one that does not pass the back of the joint, seen from how it was modelled. That stays the same.
    for (uint32_t i = 0; i < m->joint_count; i++) {
        if (!(bits >> i & 1)) continue;
        const float *rest = model_joint_data(m)[i].rotation;
        joint_mix(&pose->joints[i], &other->joints[i], part, dot4(pose->joints[i].rotation, rest) * dot4(other->joints[i].rotation, rest) < 0);
    }
}

static void turn_mul(const float a[4], const float b[4], float out[4]) {   // first b, then a. out may be one of them
    const float x = a[3] * b[0] + a[0] * b[3] + a[1] * b[2] - a[2] * b[1], y = a[3] * b[1] - a[0] * b[2] + a[1] * b[3] + a[2] * b[0];
    const float z = a[3] * b[2] + a[0] * b[1] - a[1] * b[0] + a[2] * b[3], w = a[3] * b[3] - a[0] * b[0] - a[1] * b[1] - a[2] * b[2];
    out[0] = x, out[1] = y, out[2] = z, out[3] = w;
}
static void turn_back(const float q[4], float out[4]) { out[0] = -q[0], out[1] = -q[1], out[2] = -q[2], out[3] = q[3]; }

void pose3d_add(Handle model, Pose3D *pose, const Pose3D *moment, const Pose3D *calm, int32_t from, float part) {
    const Model *m = model_find(model);
    if (!m || from >= (int32_t)m->joint_count || pose->count != m->joint_count || moment->count != m->joint_count || calm->count != m->joint_count) return;
    const uint64_t bits = joints_from(m, from);
    part = clamp3f(part, 0, 1);
    for (uint32_t i = 0; i < m->joint_count; i++) {
        if (!(bits >> i & 1)) continue;
        Joint3D *j = &pose->joints[i];
        const Joint3D *now = &moment->joints[i], *was = &calm->joints[i];
        for (int k = 0; k < 3; k++) j->position[k] += (now->position[k] - was->position[k]) * part;
        if (was->scale > 1e-6f) j->scale *= 1 + (now->scale / was->scale - 1) * part;
        float by[4];
        turn_back(was->rotation, by);
        turn_mul(by, now->rotation, by);                           // in the space of the joint itself, so that an arm bends the same way wherever it is
        const float side = by[3] < 0 ? -part : part;
        for (int k = 0; k < 3; k++) by[k] *= side;
        by[3] = by[3] * side + 1 - part;
        quaternion_unit(by);
        turn_mul(j->rotation, by, j->rotation);
        quaternion_unit(j->rotation);
    }
}

void pose3d_shift(Handle model, Pose3D *pose, const float by[3]) {
    const Model *m = model_find(model);
    if (!m || pose->count != m->joint_count) return;
    for (uint32_t i = 0; i < m->joint_count; i++) if (model_joint_data(m)[i].parent < 0) for (int k = 0; k < 3; k++) pose->joints[i].position[k] += by[k];
}

void pose3d_aim(Handle model, Pose3D *pose, int32_t joint, float turn, float pitch) {
    const Model *m = model_find(model);
    if (!m || joint < 0 || (uint32_t)joint >= m->joint_count || pose->count != m->joint_count) return;
    const ModelJoint *data = model_joint_data(m);
    float above[4] = {0, 0, 0, 1}, back[4], by[4];                 // how its parent is turned inside the model
    for (int32_t at = data[joint].parent; at >= 0; at = data[at].parent) turn_mul(pose->joints[at].rotation, above, above);
    const float yaw[4] = {0, eng_sinf(turn / 2), 0, eng_cosf(turn / 2)}, down[4] = {eng_sinf(pitch / 2), 0, 0, eng_cosf(pitch / 2)};
    turn_mul(yaw, down, by);
    turn_back(above, back);
    float *q = pose->joints[joint].rotation;
    turn_mul(above, q, q);
    turn_mul(by, q, q);
    turn_mul(back, q, q);
    quaternion_unit(q);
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

// ---- legs ----
static void turn_of(const Model *m, const Pose3D *pose, int32_t joint, float out[4]) {      // inside the model, with its parents; -1 = none
    out[0] = out[1] = out[2] = 0, out[3] = 1;
    for (; joint >= 0; joint = model_joint_data(m)[joint].parent) turn_mul(pose->joints[joint].rotation, out, out);
}
static void turn_joint(const Model *m, Pose3D *pose, int32_t joint, const float by[4]) {     // further by a turn in the space of the model
    float above[4], back[4], *q = pose->joints[joint].rotation;
    turn_of(m, pose, model_joint_data(m)[joint].parent, above);
    turn_back(above, back);
    turn_mul(above, q, q);
    turn_mul(by, q, q);
    turn_mul(back, q, q);
    quaternion_unit(q);
}
static void turn_from_to(const float from[3], const float to[3], float out[4]) {             // the shortest one; both 1 long
    cross3(from, to, out);
    out[3] = 1 + dot3(from, to);
    if (out[3] < 1e-6f) out[0] = 1, out[1] = out[2] = out[3] = 0;
    quaternion_unit(out);
}
static void leg_at(const Model *m, const Pose3D *pose, uint32_t foot, float hip[3], float knee[3], float end[3]) {
    Place3D world[JOINTS_3D];
    pose_matrices(m, pose, world);
    const int32_t ankle = m->feet[foot].foot;
    for (int i = 0; i < 3; i++) hip[i] = world[m->feet[foot].hip].m[i * 4 + 3], knee[i] = world[m->feet[foot].knee].m[i * 4 + 3];
    if (ankle >= 0) for (int i = 0; i < 3; i++) end[i] = world[ankle].m[i * 4 + 3];
    else place3d_point(&world[m->feet[foot].knee], m->feet[foot].end, end);
}

uint32_t pose3d_feet(Handle model, const Pose3D *pose, float at[FEET_3D][3]) {
    const Model *m = model_find(model);
    if (!m || pose->count != m->joint_count) return 0;
    float hip[3], knee[3];
    for (uint32_t f = 0; f < m->foot_count; f++) leg_at(m, pose, f, hip, knee, at[f]);
    return m->foot_count;
}

void pose3d_step(Handle model, Pose3D *pose, uint32_t foot, const float to[3], const float tilt[4]) {
    const Model *m = model_find(model);
    if (!m || pose->count != m->joint_count || foot >= m->foot_count) return;
    const int32_t h = m->feet[foot].hip, k = m->feet[foot].knee, f = m->feet[foot].foot;
    float hip[3], knee[3], end[3], pointed[4], thigh[3], shin[3], whole[3], way[3], axis[3];
    leg_at(m, pose, foot, hip, knee, end);
    if (f >= 0) turn_of(m, pose, f, pointed);
    for (int i = 0; i < 3; i++) thigh[i] = knee[i] - hip[i], shin[i] = end[i] - knee[i], way[i] = to[i] - hip[i];
    const float a = unit3(thigh), b = unit3(shin), far = unit3(way);
    if (!(a > 1e-4f && b > 1e-4f && far > 1e-4f)) return;
    const float reach = clamp3f(far, fabsf(a - b) + 1e-3f * (a + b), (a + b) * 0.9995f);
    cross3(thigh, shin, axis);                                     // a knee that is bent goes on bending the same way. A straight one bends forward
    if (dot3(axis, axis) < 1e-6f) cross3((const float[3]){0, 0, -1}, thigh, axis);
    if (dot3(axis, axis) < 1e-6f) axis[0] = 1, axis[1] = axis[2] = 0;
    unit3(axis);
    // The angle at the knee between both bones, as it is and as it has to be for this distance.
    const float is = clamp3f(dot3(thigh, shin), -1, 1), wanted = clamp3f((reach * reach - a * a - b * b) / (2 * a * b), -1, 1);
    const float turn = (eng_atan2f(sqrtf(1 - wanted * wanted), wanted) - eng_atan2f(sqrtf(1 - is * is), is)) * 0.5f, s = eng_sinf(turn);
    turn_joint(m, pose, k, (const float[4]){axis[0] * s, axis[1] * s, axis[2] * s, eng_cosf(turn)});
    leg_at(m, pose, foot, hip, knee, end);
    float swing[4];
    for (int i = 0; i < 3; i++) whole[i] = end[i] - hip[i];
    unit3(whole);
    turn_from_to(whole, way, swing);
    turn_joint(m, pose, h, swing);
    if (f < 0) return;
    float above[4], *q = pose->joints[f].rotation;
    if (tilt) turn_mul(tilt, pointed, pointed);
    turn_of(m, pose, model_joint_data(m)[f].parent, above);
    turn_back(above, above);
    turn_mul(above, pointed, q);
    quaternion_unit(q);
}
