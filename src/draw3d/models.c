// Models and images: checking them, and the pools they live in.
//
// A pool is one large array. Every model has a range in it; a new one takes the first gap that is large enough. There are at most
// MODELS_3D of them, so looking for a gap is a walk over a short list, and nothing is ever moved.
#include "draw3d/inside.h"
#include <assert.h>
#include <stdarg.h>
#include <stdio.h>
#include <string.h>

enum { SLOTS = MODELS_3D + MODEL_SHAPES, STRIP_BYTES = IMAGE_SIDE_3D * 4 * 32,
       IMAGE_SLOTS = IMAGES_3D + MODEL_MAX_IMAGES };       // the new images of a model go into free places before its old ones leave

static struct {
    Sizes3D      sizes;
    ModelVertex *vertices;
    uint32_t    *indices;
    uint8_t     *bytes;
    Model       *models;                            // slot 0 is the first shape
    Image        images[IMAGE_SLOTS];
    GpuBuffer    gpu_vertices, gpu_indices;
    GpuTexture   gpu_images, white;                 // the first of the pool
    size_t       image_bytes;
    uint32_t     refused, content;                  // content: see content3d
    bool         square;                            // draw3d_square
    uint8_t      strip[STRIP_BYTES];                // rows on their way to the GPU
    uint8_t      encode[4097];                      // linear light to an sRGB byte
    float        decode[256];
    char         error[160];
} p;

__attribute__((format(printf, 1, 2))) static bool refuse(const char *format, ...) {
    va_list args;
    va_start(args, format);
    vsnprintf(p.error, sizeof p.error, format, args);
    va_end(args);
    p.refused++;
    return false;
}

const char *draw3d_error(void) { return p.error; }
uint32_t content3d(void) { return p.content; }

// ---- checking ----
static bool range_ok(size_t bytes, uint32_t offset, uint32_t count, size_t each) {
    return offset % 4 == 0 && offset >= sizeof(ModelBlob) && offset <= bytes && count <= (bytes - offset) / each;
}

bool sane3d(const float *v, size_t n) {
    for (size_t i = 0; i < n; i++) if (!(v[i] > -1e6f && v[i] < 1e6f)) return false;
    return true;
}

static bool ended(const char *name) { return memchr(name, 0, MODEL_NAME) != NULL; }

const char *model_check(const void *blob, size_t bytes) {
    const uint8_t *at = blob;
    if (!blob || (uintptr_t)blob % 4 != 0 || bytes < sizeof(ModelBlob)) return "it is not a model";
    const ModelBlob *b = blob;
    if (b->version != MODEL_VERSION) return "it was made by another version of QGE";
    if (b->vertex_count == 0 || b->vertex_count > MODEL_MAX_VERTICES || b->index_count == 0 || b->index_count > MODEL_MAX_INDICES ||
        b->part_count == 0 || b->part_count > MODEL_MAX_PARTS || b->image_count > MODEL_MAX_IMAGES || b->joint_count > MODEL_MAX_JOINTS ||
        b->clip_count > MODEL_MAX_CLIPS || (b->clip_count > 0 && b->joint_count == 0)) return "it has too much or too little of something";
    if (!range_ok(bytes, b->vertices, b->vertex_count, sizeof(ModelVertex)) || !range_ok(bytes, b->indices, b->index_count, 4) ||
        !range_ok(bytes, b->parts, b->part_count, sizeof(ModelPart)) || !range_ok(bytes, b->images, b->image_count, sizeof(ModelImage)) ||
        !range_ok(bytes, b->joints, b->joint_count, sizeof(ModelJoint)) || !range_ok(bytes, b->clips, b->clip_count, sizeof(ModelClip))) return "a table lies outside of it";
    if (!sane3d(b->low, 3) || !sane3d(b->high, 3)) return "its box is not a number";

    const ModelVertex *v = (const ModelVertex *)(at + b->vertices);
    for (uint32_t i = 0; i < b->vertex_count; i++) {
        if (!sane3d(v[i].position, 3) || !sane3d(v[i].uv, 2)) return "a corner is not a number";
        uint32_t sum = 0;
        for (int k = 0; k < 4; k++) {
            if (v[i].joints[k] >= b->joint_count && (v[i].joints[k] || b->joint_count)) return "a corner hangs on a joint that does not exist";
            sum += v[i].weights[k];
        }
        if (sum != (b->joint_count ? 255u : 0u)) return "the weights of a corner do not add up";
    }
    const uint32_t *index = (const uint32_t *)(at + b->indices);
    for (uint32_t i = 0; i < b->index_count; i++) if (index[i] >= b->vertex_count) return "a triangle uses a corner that does not exist";
    const ModelPart *part = (const ModelPart *)(at + b->parts);
    for (uint32_t i = 0; i < b->part_count; i++) {
        if (part[i].index_count % 3 != 0 || part[i].first_index > b->index_count || part[i].index_count > b->index_count - part[i].first_index) return "a part lies outside of its triangles";
        if (part[i].image < -1 || part[i].image >= (int32_t)b->image_count || part[i].light < -1 || part[i].light >= (int32_t)b->image_count || part[i].flags > (MODEL_CUTOUT | MODEL_TWO_SIDED | MODEL_UNLIT)) return "a part uses an image that does not exist";
        if (!sane3d(part[i].color, 4) || !sane3d(part[i].glow, 3) || !ended(part[i].name)) return "a part has a broken colour or name";
    }
    const ModelImage *image = (const ModelImage *)(at + b->images);
    for (uint32_t i = 0; i < b->image_count; i++) {
        if (image[i].width == 0 || image[i].width > MODEL_MAX_IMAGE_SIZE || image[i].height == 0 || image[i].height > MODEL_MAX_IMAGE_SIZE) return "an image has an impossible size";
        const size_t need = image[i].packed ? packed_bytes(image[i].width, image[i].height) : (size_t)image[i].width * image[i].height * 4;
        if (image[i].packed > 1 || !range_ok(bytes, image[i].pixels, (uint32_t)(need / 4), 4)) return "an image lies outside of it";
    }
    const ModelJoint *joint = (const ModelJoint *)(at + b->joints);
    for (uint32_t i = 0; i < b->joint_count; i++) {
        if (joint[i].parent < -1 || joint[i].parent >= (int32_t)i) return "its skeleton is out of order";
        if (!sane3d(joint[i].inverse_bind, 12) || !sane3d(joint[i].position, 3) || !sane3d(joint[i].rotation, 4) || !sane3d(joint[i].scale, 3) || !ended(joint[i].name)) return "a joint is broken";
    }
    const ModelClip *clip = (const ModelClip *)(at + b->clips);
    for (uint32_t i = 0; i < b->clip_count; i++) {
        if (clip[i].frames == 0 || clip[i].frames > MODEL_MAX_FRAMES || !ended(clip[i].name)) return "a clip is empty, too long or has no name";
        if (!range_ok(bytes, clip[i].poses, clip[i].frames * b->joint_count, sizeof(ModelPose))) return "a clip lies outside of it";
        const ModelPose *pose = (const ModelPose *)(at + clip[i].poses);
        for (uint32_t k = 0; k < clip[i].frames * b->joint_count; k++) if (!sane3d(pose[k].position, 3) || !sane3d(&pose[k].scale, 1)) return "a clip is broken";
    }
    return NULL;
}

// ---- the pools ----
typedef enum { POOL_VERTICES, POOL_INDICES, POOL_BYTES } Pool;
static Range3D *range_of(Model *m, Pool pool) { return pool == POOL_VERTICES ? &m->vertices : pool == POOL_INDICES ? &m->indices : &m->bytes; }

// The first gap of `need`, as if the model in slot `replaced` were gone. UINT32_MAX = there is none.
static uint32_t find_gap(Pool pool, uint32_t cap, uint32_t need, uint32_t replaced) {
    uint32_t at = 0;
    for (;;) {
        // The first range that begins at or after `at`, and whether one covers `at`.
        uint32_t next = cap;
        bool covered = false;
        for (uint32_t i = 0; i < SLOTS && !covered; i++) {
            if (!p.models[i].used || i == replaced) continue;
            const Range3D *r = range_of(&p.models[i], pool);
            if (r->count == 0) continue;
            if (at >= r->first && at < r->first + r->count) at = r->first + r->count, covered = true;
            else if (r->first >= at && r->first < next) next = r->first;
        }
        if (covered) continue;
        if (next - at >= need) return at;
        if (next == cap) return UINT32_MAX;
        at = next;
    }
}

static size_t image_cost(uint32_t w, uint32_t h, bool packed) { return packed ? packed_bytes(w, h) : (size_t)w * h * 16 / 3; }      // a third more for the smaller levels
static size_t image_costs(const Image *i) { return image_cost(i->w, i->h, i->flags & IMAGE_PACKED); }

// The images of a model, each once although several parts may show it.
static uint32_t images_of(const Model *m, uint32_t slots[MODEL_MAX_IMAGES]) {
    uint32_t n = 0;
    for (uint32_t i = 0; i < 2 * m->part_count; i++) {
        const int32_t image = i & 1 ? m->parts[i / 2].light : m->parts[i / 2].image;
        uint32_t k = 0;
        while (k < n && (int32_t)slots[k] != image) k++;
        if (image >= 0 && k == n) slots[n++] = (uint32_t)image;
    }
    return n;
}

// Slots and bytes that a new version of this model could take. Only what no other model shows gets free with it.
static uint32_t images_free(uint32_t replaced_model, size_t *bytes) {
    uint32_t n = IMAGES_3D;
    *bytes = p.sizes.image_bytes - p.image_bytes;
    for (uint32_t i = 0; i < IMAGE_SLOTS; i++) n -= p.images[i].used;
    uint32_t slots[MODEL_MAX_IMAGES];
    const uint32_t count = replaced_model < SLOTS && p.models[replaced_model].used ? images_of(&p.models[replaced_model], slots) : 0;
    for (uint32_t i = 0; i < count; i++) if (p.images[slots[i]].users == 1) n++, *bytes += image_costs(&p.images[slots[i]]);
    return n;
}

static int32_t image_shared(const ModelImage *m) {     // the slot that holds the same picture already, or -1
    for (uint32_t i = 0; (m->key[0] || m->key[1]) && i < IMAGE_SLOTS; i++) {
        const Image *it = &p.images[i];
        if (it->used && it->owned && it->key[0] == m->key[0] && it->key[1] == m->key[1] && it->w == m->width && it->h == m->height && !(it->flags & IMAGE_PACKED) == !m->packed) return (int32_t)i;
    }
    return -1;
}

static void image_drop(uint32_t slot) {
    Image *i = &p.images[slot];
    p.content++;
    if (i->users > 1) { i->users--; return; }
    p.image_bytes -= image_costs(i);
    i->used = false;
    i->generation = (uint16_t)(i->generation % 0xFFFF + 1);
    gpu_resize_as((GpuTexture){p.gpu_images.id + slot}, 1, 1, GPU_RGBA8_SRGB);
}

// Colours are multiplied by alpha, as light: then the smaller levels and the edges of a cut out shape have no dark or bright seam.
// False: the GPU has no memory for it, and the slot is as it was.
static bool image_fill(uint32_t slot, const uint8_t *rgba, uint32_t w, uint32_t h, uint32_t flags, bool owned, bool cutout) {
    Image *i = &p.images[slot];
    const GpuTexture t = {p.gpu_images.id + slot};
    const bool packed = flags & IMAGE_PACKED;
    if (!gpu_resize_as(t, w, h, packed ? GPU_BC7_SRGB : GPU_RGBA8_SRGB)) return refuse("the GPU has no memory for an image of %u x %u", w, h);
    if (i->used) p.image_bytes -= image_costs(i);
    p.image_bytes += image_cost(w, h, packed);
    p.content++;
    *i = (Image){.used = true, .owned = owned, .generation = i->generation, .w = w, .h = h, .flags = flags, .users = 1};
    if (packed) {                                   // the cook tool did all that follows
        gpu_upload_packed(t, rgba);
        return true;
    }
    bool solid = true;
    for (size_t k = 0; cutout && solid && k < (size_t)w * h; k++) solid = rgba[k * 4 + 3] == 255;
    const uint32_t rows = solid ? h : STRIP_BYTES / (w * 4);
    for (uint32_t y = 0; y < h; y += rows) {
        const uint32_t n = rows < h - y ? rows : h - y;
        const uint8_t *from = rgba + (size_t)y * w * 4;
        for (size_t k = 0; !solid && k < (size_t)n * w; k++) {
            const uint8_t *texel = from + k * 4;
            const uint8_t a = texel[3];
            for (int c = 0; c < 3; c++) p.strip[k * 4 + (size_t)c] = a == 255 ? texel[c] : p.encode[(int)(p.decode[texel[c]] * (float)a * (4096.0f / 255) + 0.5f)];
            p.strip[k * 4 + 3] = a;
        }
        gpu_upload_texture(t, 0, 0, y, w, n, solid ? from : p.strip);
    }
    gpu_shrink(t);
    return true;
}

// -1 = refused, and draw3d_error says why.
static int32_t image_place(const uint8_t *rgba, uint32_t w, uint32_t h, uint32_t flags, bool owned, bool cutout) {
    for (uint32_t i = 0; i < IMAGE_SLOTS; i++) if (!p.images[i].used) return image_fill(i, rgba, w, h, flags, owned, cutout) ? (int32_t)i : -1;
    return -1;
}

static void model_drop(uint32_t slot) {
    Model *m = &p.models[slot];
    uint32_t slots[MODEL_MAX_IMAGES];
    const uint32_t count = images_of(m, slots);
    for (uint32_t i = 0; i < count; i++) image_drop(slots[i]);
    m->used = false;
    p.content++;
}

// Skinning keeps a corner inside the hull of where each of its joints would carry it, so a ball per joint bounds every pose.
static void bound_joints(Model *m) {
    float low[JOINTS_3D][3], high[JOINTS_3D][3];
    const ModelVertex *v = model_vertex_data(m);
    for (int j = 0; j < JOINTS_3D; j++) for (int i = 0; i < 3; i++) low[j][i] = 1e9f, high[j][i] = -1e9f;
    for (uint32_t c = 0; c < m->vertices.count; c++) for (int k = 0; k < 4; k++) for (int i = 0; v[c].weights[k] && i < 3; i++) {
        low[v[c].joints[k]][i] = min3f(low[v[c].joints[k]][i], v[c].position[i]);
        high[v[c].joints[k]][i] = max3f(high[v[c].joints[k]][i], v[c].position[i]);
    }
    for (int j = 0; j < JOINTS_3D; j++) {
        m->reach[j] = -1;
        for (int i = 0; i < 3; i++) m->middle[j][i] = (low[j][i] + high[j][i]) * 0.5f;
    }
    for (uint32_t c = 0; c < m->vertices.count; c++) for (int k = 0; k < 4; k++) {
        if (v[c].weights[k] == 0) continue;
        const uint8_t j = v[c].joints[k];
        const float d[3] = {v[c].position[0] - m->middle[j][0], v[c].position[1] - m->middle[j][1], v[c].position[2] - m->middle[j][2]};
        m->reach[j] = max3f(m->reach[j], sqrtf(dot3(d, d)));
    }
}

// ---- legs ----
static bool has(const char *name, const char *part) {              // capital letters or small ones
    for (; *name; name++) {
        size_t i = 0;
        while (part[i] && (name[i] >= 'A' && name[i] <= 'Z' ? name[i] + 32 : name[i]) == part[i]) i++;
        if (!part[i]) return true;
    }
    return false;
}
static bool is_tool(const char *n) { return has(n, "ik") || has(n, "pole") || has(n, "roll") || has(n, "ctrl") || has(n, "target") || has(n, "twist"); }
static bool is_shin(const char *n) { return (has(n, "shin") || has(n, "calf") || has(n, "lowerleg") || has(n, "lower_leg") || has(n, "leg_lower")) && !is_tool(n); }
static bool is_foot(const char *n) { return (has(n, "foot") || has(n, "paw") || has(n, "hoof")) && !has(n, "toe") && !is_tool(n); }

static void find_legs(Model *m) {
    const ModelJoint *joint = model_joint_data(m);
    m->foot_count = 0;
    for (uint32_t j = 0; j < m->joint_count && m->foot_count < FEET_3D; j++) {
        int32_t foot = is_foot(joint[j].name) ? (int32_t)j : -1, knee = foot >= 0 ? joint[j].parent : is_shin(joint[j].name) ? (int32_t)j : -1;
        if (knee < 0 || (foot >= 0 && is_foot(joint[knee].name))) continue;            // part of a foot is not another one
        for (uint32_t k = j + 1; foot < 0 && k < m->joint_count; k++)                  // a shin with a foot, or in two pieces: counted there
            for (int32_t up = joint[k].parent; up >= 0; up = joint[up].parent) if (up == (int32_t)j && (is_foot(joint[k].name) || is_shin(joint[k].name))) knee = -1;
        if (knee < 0) continue;
        while (is_shin(joint[knee].name) && joint[knee].parent >= 0 && is_shin(joint[joint[knee].parent].name)) knee = joint[knee].parent;
        int32_t hip = joint[knee].parent;
        while (hip >= 0 && joint[hip].parent >= 0 && has(joint[hip].name, "thigh") && has(joint[joint[hip].parent].name, "thigh")) hip = joint[hip].parent;
        if (hip < 0 || joint[hip].parent < 0) continue;                                // a leg hangs on something
        float end[3] = {0};
        if (foot < 0) {                                                                // the lowest corners that hang on the shin
            const ModelVertex *v = model_vertex_data(m);
            float low = 1e9f, count = 0, sum[3] = {0};
            for (int pass = 0; pass < 2; pass++) for (uint32_t c = 0; c < m->vertices.count; c++) for (int k = 0; k < 4; k++) {
                if (v[c].joints[k] != j || v[c].weights[k] < 128) continue;
                if (!pass) low = min3f(low, v[c].position[1]);
                else if (v[c].position[1] < low + 0.03f) for (int i = 0; i < 3; i++) sum[i] += v[c].position[i], count += i == 0;
            }
            if (count == 0) continue;
            for (int i = 0; i < 3; i++) sum[i] /= count;
            place3d_point((const Place3D *)joint[knee].inverse_bind, sum, end);
        }
        m->feet[m->foot_count].hip = (int16_t)hip, m->feet[m->foot_count].knee = (int16_t)knee, m->feet[m->foot_count].foot = (int16_t)foot;
        memcpy(m->feet[m->foot_count++].end, end, sizeof end);
    }
}

// How far any pose can take a corner from the origin of the model: each joint as far from its parent as any clip puts it, all of them in
// one line. Turning a joint changes nothing about that, and neither does mixing clips. Generous, a figure of 1.8 metres has about 2.5.
static float farthest(const Model *m) {
    float far[JOINTS_3D], size[JOINTS_3D], most = 0;
    for (int i = 0; i < 3; i++) most += max3f(m->low[i] * m->low[i], m->high[i] * m->high[i]);
    most = sqrtf(most);                                             // as it was modelled
    const ModelJoint *joint = model_joint_data(m);
    for (uint32_t j = 0; j < m->joint_count; j++) {
        const float *rest = joint[j].position;
        float off = dot3(rest, rest), scale = (joint[j].scale[0] + joint[j].scale[1] + joint[j].scale[2]) / 3;
        for (uint32_t c = 0; c < m->clip_count; c++) {
            const ModelClip *clip = model_clip(m, c);
            const ModelPose *pose = model_clip_poses(clip) + j;
            for (uint32_t f = 0; f < clip->frames; f++, pose += m->joint_count) off = max3f(off, dot3(pose->position, pose->position)), scale = max3f(scale, pose->scale);
        }
        const int32_t up = joint[j].parent;
        far[j] = (up < 0 ? 0 : far[up]) + sqrtf(off) * (up < 0 ? 1 : size[up]), size[j] = scale * (up < 0 ? 1 : size[up]);
        if (m->reach[j] < 0) continue;
        const Place3D *bind = (const Place3D *)joint[j].inverse_bind;
        float at[3];
        place3d_point(bind, m->middle[j], at);
        most = max3f(most, far[j] + size[j] * (sqrtf(dot3(at, at)) + m->reach[j] * stretch3(bind)));
    }
    return most * 1.001f;
}
float draw3d_model_reach(Handle model) {
    const Model *m = model_find(model);
    return m ? m->any_reach : 0;
}

// Takes a checked model apart. Everything that can fail is looked at before anything is changed.
static bool model_place(uint32_t slot, const ModelBlob *b) {
    const uint8_t *at = (const uint8_t *)b;
    uint32_t poses = 0;
    const ModelClip *clips = (const ModelClip *)(at + b->clips);
    for (uint32_t i = 0; i < b->clip_count; i++) poses += clips[i].frames * b->joint_count;
    const uint32_t clip_at = b->joint_count * (uint32_t)sizeof(ModelJoint), pose_at = clip_at + b->clip_count * (uint32_t)sizeof(ModelClip);
    const uint64_t bytes = pose_at + (uint64_t)poses * sizeof(ModelPose);
    const uint32_t vertex = find_gap(POOL_VERTICES, p.sizes.vertices, b->vertex_count, slot), index = find_gap(POOL_INDICES, p.sizes.indices, b->index_count, slot);
    const uint32_t byte = bytes > p.sizes.clip_bytes ? UINT32_MAX : find_gap(POOL_BYTES, (uint32_t)p.sizes.clip_bytes, (uint32_t)bytes, slot);
    if (vertex == UINT32_MAX || index == UINT32_MAX) return refuse("there is no room for its %u corners and %u triangles", b->vertex_count, b->index_count / 3);
    if (byte == UINT32_MAX) return refuse("there is no room for its clips, %llu bytes", (unsigned long long)bytes);
    const ModelImage *image = (const ModelImage *)(at + b->images);
    size_t image_need = 0, image_room;
    uint32_t image_slots = 0;
    int32_t placed[MODEL_MAX_IMAGES] = {0};
    bool wanted[MODEL_MAX_IMAGES] = {0}, cutout[MODEL_MAX_IMAGES] = {0};
    const ModelPart *part = (const ModelPart *)(at + b->parts);
    for (uint32_t i = 0; i < b->part_count; i++) if (part[i].image >= 0) wanted[part[i].image] = true, cutout[part[i].image] |= (part[i].flags & MODEL_CUTOUT) != 0;
    for (uint32_t i = 0; i < b->part_count; i++) if (part[i].light >= 0) wanted[part[i].light] = true;
    uint32_t old[MODEL_MAX_IMAGES];
    const uint32_t old_count = p.models[slot].used ? images_of(&p.models[slot], old) : 0;
    for (uint32_t i = 0; i < b->image_count; i++) {
        const int32_t there = wanted[i] ? image_shared(&image[i]) : -1;
        bool only_old = false;                                      // then images_free counted it as free
        for (uint32_t k = 0; there >= 0 && k < old_count; k++) only_old |= old[k] == (uint32_t)there && p.images[there].users == 1;
        if (wanted[i] && (there < 0 || only_old)) image_need += image_cost(image[i].width, image[i].height, image[i].packed), image_slots++;
    }
    if (images_free(slot, &image_room) < image_slots || image_room < image_need) return refuse("there is no room for its %u images", image_slots);

    for (uint32_t i = 0; i < b->image_count; i++) {
        placed[i] = wanted[i] ? image_shared(&image[i]) : -1;
        bool counted = false;                                       // twice the same picture in one model is one user
        for (uint32_t k = 0; k < i; k++) counted |= placed[i] >= 0 && placed[k] == placed[i];
        if (placed[i] >= 0) p.images[placed[i]].users += !counted;
        else if (wanted[i] && (placed[i] = image_place(at + image[i].pixels, image[i].width, image[i].height, image[i].packed ? IMAGE_PACKED : 0, true, cutout[i])) >= 0)
            memcpy(p.images[placed[i]].key, image[i].key, sizeof image[i].key);
        if (!wanted[i] || placed[i] >= 0) continue;
        while (i-- > 0) {                                           // no memory: as if nothing had been tried
            bool again = false;
            for (uint32_t k = 0; k < i; k++) again |= placed[k] == placed[i];
            if (placed[i] >= 0 && !again) image_drop((uint32_t)placed[i]);
        }
        return false;
    }
    Model *m = &p.models[slot];
    if (m->used) model_drop(slot);
    p.content++;
    *m = (Model){.used = true, .version = (uint16_t)(m->version + 1), .generation = m->generation, .vertices = {vertex, b->vertex_count}, .indices = {index, b->index_count},
                 .bytes = {byte, (uint32_t)bytes}, .part_count = b->part_count, .joint_count = b->joint_count, .clip_count = b->clip_count, .joints = byte, .clips = byte + clip_at};
    memcpy(m->low, b->low, sizeof m->low);
    memcpy(m->high, b->high, sizeof m->high);
    memcpy(m->parts, part, b->part_count * sizeof *part);
    for (uint32_t i = 0; i < b->part_count; i++) {
        if (part[i].image >= 0) m->parts[i].image = placed[part[i].image];
        if (part[i].light >= 0) m->parts[i].light = placed[part[i].light];
    }
    memcpy(p.vertices + vertex, at + b->vertices, b->vertex_count * sizeof(ModelVertex));
    memcpy(p.indices + index, at + b->indices, b->index_count * sizeof(uint32_t));
    memcpy(p.bytes + byte, at + b->joints, clip_at);
    ModelClip *own = (ModelClip *)(p.bytes + byte + clip_at);
    uint32_t to = byte + pose_at;
    for (uint32_t i = 0; i < b->clip_count; i++) {
        own[i] = clips[i];
        own[i].poses = to;
        memcpy(p.bytes + to, at + clips[i].poses, clips[i].frames * b->joint_count * sizeof(ModelPose));
        to += clips[i].frames * b->joint_count * (uint32_t)sizeof(ModelPose);
    }
    if (b->joint_count) bound_joints(m), find_legs(m);
    m->any_reach = farthest(m);
    gpu_upload(p.gpu_vertices, vertex * sizeof(ModelVertex), p.vertices + vertex, b->vertex_count * sizeof(ModelVertex));
    gpu_upload(p.gpu_indices, index * sizeof(uint32_t), p.indices + index, b->index_count * sizeof(uint32_t));
    return true;
}

// ---- handles ----
// Shapes are 1 to MODEL_SHAPES. Loaded things are slot + 1 | generation << 16, and a generation is never 0.
uint32_t model_slot(Handle h) { return (h & 0xFFFF) - 1; }
const Model *model_find(Handle h) {
    const uint32_t slot = model_slot(h);
    return p.models && slot < SLOTS && p.models[slot].used && p.models[slot].generation == h >> 16 ? &p.models[slot] : NULL;
}
const Model *model_at(uint32_t slot) { return &p.models[slot]; }
uint32_t image_slot(Handle h) { return (h & 0xFFFF) - 1; }
const Image *image_find(Handle h) {
    const uint32_t slot = image_slot(h);
    return slot < IMAGE_SLOTS && p.images[slot].used && !p.images[slot].owned && p.images[slot].generation == h >> 16 ? &p.images[slot] : NULL;
}
GpuTexture image_texture(int32_t slot) { return slot < 0 ? p.white : (GpuTexture){p.gpu_images.id + (uint32_t)slot}; }
bool image_nearest(int32_t slot) { return slot >= 0 && (p.square || (p.images[slot].flags & IMAGE_NEAREST)); }
void draw3d_square(bool on) { p.square = on; }
void image_texels(uint32_t slot, float size[2]) { size[0] = (float)p.images[slot].w, size[1] = (float)p.images[slot].h; }
GpuBuffer model_vertices(void) { return p.gpu_vertices; }
GpuBuffer model_indices(void) { return p.gpu_indices; }
const ModelVertex *model_vertex_data(const Model *m) { return p.vertices + m->vertices.first; }
const uint32_t *model_index_data(const Model *m) { return p.indices + m->indices.first; }
const ModelPose *model_clip_poses(const ModelClip *c) { return (const ModelPose *)(p.bytes + c->poses); }
const ModelJoint *model_joint_data(const Model *m) { return (const ModelJoint *)(p.bytes + m->joints); }

Handle draw3d_model(const void *blob, size_t bytes) {
    assert(p.models && "draw3d_init comes first");
    p.error[0] = 0;
    const char *wrong = model_check(blob, bytes);
    if (wrong) return refuse("%s", wrong), 0;
    for (uint32_t i = MODEL_SHAPES; i < SLOTS; i++) {
        if (p.models[i].used) continue;
        return model_place(i, blob) ? (i + 1) | (Handle)p.models[i].generation << 16 : 0;
    }
    return refuse("%d models are loaded already", MODELS_3D), 0;
}

bool draw3d_model_replace(Handle model, const void *blob, size_t bytes) {
    assert(p.models && "draw3d_init comes first");
    p.error[0] = 0;
    if (!model_find(model) || model_slot(model) < MODEL_SHAPES) return refuse("there is no such model to replace");
    const char *wrong = model_check(blob, bytes);
    return wrong ? refuse("%s", wrong) : model_place(model_slot(model), blob);
}

static bool image_size_ok(const uint8_t *rgba, uint32_t w, uint32_t h, bool packed, size_t room) {
    if (!rgba || w == 0 || h == 0 || w > IMAGE_SIDE_3D || h > IMAGE_SIDE_3D) return refuse("an image may have 1 to %d pixels a side", IMAGE_SIDE_3D);
    return image_cost(w, h, packed) <= room || refuse("there is no room for %u x %u pixels", w, h);
}

Handle draw3d_image(const uint8_t *rgba, uint32_t w, uint32_t h, uint32_t flags) {
    assert(p.models && "draw3d_init comes first");
    p.error[0] = 0;
    if (!image_size_ok(rgba, w, h, flags & IMAGE_PACKED, p.sizes.image_bytes - p.image_bytes)) return 0;
    size_t room;
    if (images_free(SLOTS, &room) == 0) return refuse("%d images are loaded already", IMAGES_3D), 0;
    const int32_t slot = image_place(rgba, w, h, flags, false, true);
    if (slot < 0) return 0;
    return ((uint32_t)slot + 1) | (Handle)p.images[slot].generation << 16;
}

bool draw3d_image_replace(Handle image, const uint8_t *rgba, uint32_t w, uint32_t h, uint32_t flags) {
    p.error[0] = 0;
    const Image *i = image_find(image);
    if (!i) return refuse("there is no such image to replace");
    if (!image_size_ok(rgba, w, h, flags & IMAGE_PACKED, p.sizes.image_bytes - p.image_bytes + image_costs(i))) return false;
    return image_fill(image_slot(image), rgba, w, h, flags, false, true);
}

void draw3d_forget(void) {
    for (uint32_t i = MODEL_SHAPES; i < SLOTS; i++) {
        if (!p.models[i].used) continue;
        model_drop(i);
        p.models[i].generation = (uint16_t)(p.models[i].generation % 0xFFFF + 1);
    }
    for (uint32_t i = 0; i < IMAGE_SLOTS; i++) while (p.images[i].used) image_drop(i);
    p.square = false;
}

// ---- asking ----
bool draw3d_model_info(Handle model, Model3DInfo *out) {
    const Model *m = model_find(model);
    *out = (Model3DInfo){0};
    if (!m) return false;
    *out = (Model3DInfo){.joints = m->joint_count, .clips = m->clip_count, .triangles = m->indices.count / 3, .parts = m->part_count};
    memcpy(out->low, m->low, sizeof out->low);
    memcpy(out->high, m->high, sizeof out->high);
    return true;
}

bool draw3d_image_size(Handle image, uint32_t *w, uint32_t *h) {
    const Image *i = image_find(image);
    *w = i ? i->w : 0, *h = i ? i->h : 0;
    return i != NULL;
}

const ModelClip *model_clip(const Model *m, uint32_t clip) { return m && clip < m->clip_count ? (const ModelClip *)(p.bytes + m->clips) + clip : NULL; }

const char *draw3d_clip_name(Handle model, uint32_t clip) {
    const ModelClip *c = model_clip(model_find(model), clip);
    return c ? c->name : NULL;
}

const char *draw3d_joint_name(Handle model, uint32_t joint) {
    const Model *m = model_find(model);
    return m && joint < m->joint_count ? model_joint_data(m)[joint].name : NULL;
}

int32_t draw3d_clip(Handle model, const char *name) {
    const char *found;
    for (uint32_t i = 0; (found = draw3d_clip_name(model, i)); i++) if (strcmp(found, name) == 0) return (int32_t)i;
    return -1;
}

int32_t draw3d_joint(Handle model, const char *name) {
    const char *found;
    for (uint32_t i = 0; (found = draw3d_joint_name(model, i)); i++) if (strcmp(found, name) == 0) return (int32_t)i;
    return -1;
}

float draw3d_clip_seconds(Handle model, int32_t clip) {
    const ModelClip *c = clip < 0 ? NULL : model_clip(model_find(model), (uint32_t)clip);
    return c ? (float)(c->frames - 1) / MODEL_CLIP_HZ : 0;
}

Use3D draw3d_use(void) {
    Use3D u = {.refused = p.refused, .image_bytes = p.image_bytes};
    for (uint32_t i = 0; i < SLOTS; i++) {
        const Model *m = &p.models[i];
        if (!m->used) continue;
        u.models += i >= MODEL_SHAPES, u.vertices += m->vertices.count, u.indices += m->indices.count, u.clip_bytes += m->bytes.count;
    }
    for (uint32_t i = 0; i < IMAGE_SLOTS; i++) u.images += p.images[i].used;
    return u;
}

// ---- starting ----
static bool shapes_init(void) {             // into the pools as if they had been loaded
    static Shape3D s;
    uint32_t vertex = 0, index = 0;
    for (uint32_t kind = 1; kind <= MODEL_SHAPES; kind++) {
        shape_make(&s, kind);
        if (s.vn > p.sizes.vertices - vertex || s.in > p.sizes.indices - index) return refuse("the pools are smaller than the built-in shapes");
        Model *m = &p.models[kind - 1];
        *m = (Model){.used = true, .vertices = {vertex, s.vn}, .indices = {index, s.in}, .part_count = 1, .low = {1e6f, 1e6f, 1e6f}, .high = {-1e6f, -1e6f, -1e6f}};
        m->parts[0] = (ModelPart){.index_count = s.in, .color = {1, 1, 1, 1}, .image = -1, .light = -1};
        for (uint32_t i = 0; i < s.vn; i++) for (int k = 0; k < 3; k++) {
            m->low[k] = min3f(m->low[k], s.v[i].position[k]);
            m->high[k] = max3f(m->high[k], s.v[i].position[k]);
        }
        m->any_reach = farthest(m);
        memcpy(p.vertices + vertex, s.v, s.vn * sizeof *s.v);
        memcpy(p.indices + index, s.i, s.in * sizeof *s.i);
        vertex += s.vn, index += s.in;
    }
    gpu_upload(p.gpu_vertices, 0, p.vertices, vertex * sizeof(ModelVertex));
    gpu_upload(p.gpu_indices, 0, p.indices, index * sizeof(uint32_t));
    return true;
}

bool models_init(Arena *a, const Sizes3D *s) {
    memset(&p, 0, sizeof p);
    assert(s->vertices % 4 == 0 && s->clip_bytes % 4 == 0 && s->clip_bytes <= UINT32_MAX);
    p.sizes = *s;
    p.vertices = arena_push(a, s->vertices * sizeof(ModelVertex), 16);
    p.indices = arena_push(a, s->indices * sizeof(uint32_t), 16);
    p.bytes = arena_push(a, s->clip_bytes, 16);
    p.models = PUSH_ARRAY(a, Model, SLOTS);
    if (!p.vertices || !p.indices || !p.bytes || !p.models) return refuse("the arena is too small, see sizes3d_arena");
    for (uint32_t i = 0; i < SLOTS; i++) p.models[i].generation = i >= MODEL_SHAPES;
    for (uint32_t i = 0; i < IMAGE_SLOTS; i++) p.images[i].generation = 1;
    for (int i = 0; i < 256; i++) {
        const float v = (float)i / 255;
        p.decode[i] = v <= 0.04045f ? v / 12.92f : powf((v + 0.055f) / 1.055f, 2.4f);
    }
    for (int i = 0; i <= 4096; i++) {
        const float v = (float)i / 4096;
        p.encode[i] = (uint8_t)((v <= 0.0031308f ? v * 12.92f : 1.055f * powf(v, 1 / 2.4f) - 0.055f) * 255 + 0.5f);
    }
    p.gpu_vertices = gpu_buffer(s->vertices * sizeof(ModelVertex), "model corners");
    p.gpu_indices = gpu_index_buffer(s->indices * sizeof(uint32_t), "model triangles");
    p.gpu_images = gpu_texture_pool(IMAGE_SLOTS, GPU_RGBA8_SRGB, "images");
    p.white = gpu_texture(1, 1, 1, GPU_RGBA8_SRGB, false, "white");
    if (!p.gpu_vertices.id || !p.gpu_indices.id || !p.gpu_images.id || !p.white.id) return false;
    gpu_upload_texture(p.white, 0, 0, 0, 1, 1, (const uint8_t[4]){255, 255, 255, 255});
    return shapes_init();
}
