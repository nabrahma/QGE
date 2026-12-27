// Draws a test room with everything src/draw3d can do, for people to look at. No window, no files: the room is made in code.
//   room_shots <output folder> [part of a name]
#include "draw3d/test_model.h"

enum { MAX_W = 1920, MAX_H = 1080 };
static const int SIZES[][2] = {{1280, 720}, {1920, 1080}};
typedef struct { const char *name; Camera3D camera; bool editor; } Shot;
static const Shot SHOTS[] = {
    {"game", {.at = {0.4f, 0.6f, -0.6f}, .distance = 17, .turn = 0.42f, .tilt = 0.82f, .angle = 0.52f}, false},
    {"close", {.at = {0.2f, 1.0f, 0.2f}, .distance = 6.2f, .turn = -0.5f, .tilt = 0.32f, .angle = 0.72f}, false},
    {"flat", {.at = {0, 0, -0.5f}, .distance = 20, .turn = 0.7853982f, .tilt = 0.7f, .height = 13}, true},
};

// ---- painted images ----
static float hash2(int x, int y) {
    uint32_t h = (uint32_t)x * 374761393u + (uint32_t)y * 668265263u;
    h = (h ^ (h >> 13)) * 1274126177u;
    return (float)((h ^ (h >> 16)) & 0xFFFF) / 65535;
}
static float noise(float x, float y, int wrap) {    // smooth, repeats after `wrap`
    const int ix = (int)floorf(x), iy = (int)floorf(y);
    float fx = x - (float)ix, fy = y - (float)iy;
    fx = fx * fx * (3 - 2 * fx), fy = fy * fy * (3 - 2 * fy);
#define AT(a, b) hash2((((a) % wrap) + wrap) % wrap, (((b) % wrap) + wrap) % wrap)
    const float top = AT(ix, iy) * (1 - fx) + AT(ix + 1, iy) * fx, low = AT(ix, iy + 1) * (1 - fx) + AT(ix + 1, iy + 1) * fx;
#undef AT
    return top * (1 - fy) + low * fy;
}
static float brush(float u, float v) {              // strokes: noise that is longer in one direction
    return noise(u * 8, v * 24, 8 * 3) * 0.45f + noise(u * 32, v * 16, 32) * 0.3f + noise(u * 64, v * 64, 64) * 0.25f;
}
static void put(uint8_t *out, float r, float g, float b, float a) {
    const float c[4] = {r, g, b, a};
    for (int i = 0; i < 4; i++) out[i] = (uint8_t)(clamp3f(c[i], 0, 1) * 255 + 0.5f);
}
static float box_distance(float x, float y, float w, float h, float r) {    // of a rounded rectangle around 0, negative inside
    const float dx = fabsf(x) - w + r, dy = fabsf(y) - h + r;
    return sqrtf(max3f(dx, 0) * max3f(dx, 0) + max3f(dy, 0) * max3f(dy, 0)) + min3f(max3f(dx, dy), 0) - r;
}

// Slabs in rows, each with its own shade, a light and a dark edge, and worn paint. columns x rows of them.
static uint8_t *slabs(int size, int columns, int rows, bool shifted, const float low[3], const float high[3], float gap) {
    uint8_t *image = malloc((size_t)size * (size_t)size * 4);
    for (int y = 0; y < size; y++) for (int x = 0; x < size; x++) {
        const float u = ((float)x + 0.5f) / (float)size, v = ((float)y + 0.5f) / (float)size;
        const int row = (int)(v * (float)rows);
        const float cu = u * (float)columns + (shifted && row % 2 ? 0.5f : 0);
        const int column = (int)cu % columns;
        const float fx = cu - floorf(cu) - 0.5f, fy = v * (float)rows - (float)row - 0.5f, aspect = (float)rows / (float)columns;
        const float wobble = (noise(u * 24, v * 24, 24) - 0.5f) * 0.03f;
        const float d = box_distance(fx * aspect, fy, 0.5f * aspect - gap, 0.5f - gap, 0.07f) + wobble;
        const float shade = hash2(column * 7 + 3, row * 13 + 5), paint = brush(u, v);
        float t = 0.18f + 0.45f * shade + 0.42f * (paint - 0.5f) + 0.25f * (noise(u * 4, v * 4, 4) - 0.5f);
        const float edge = clamp3f(1 + d / 0.09f, 0, 1);        // 1 at the rim of the slab
        t += edge * edge * (fy < -0.3f || fx < -0.38f ? 0.22f : -0.16f);
        const float mortar = clamp3f(d / 0.018f + 0.5f, 0, 1);
        float c[3];
        const float hue = hash2(column * 5 + 1, row * 11 + 2) - 0.5f, tone[3] = {1 + 0.16f * hue, 1, 1 - 0.20f * hue};     // some slabs are warmer than others
        for (int k = 0; k < 3; k++) c[k] = (low[k] + (high[k] - low[k]) * clamp3f(t, 0, 1)) * tone[k] * (1 - 0.55f * mortar);
        put(&image[(y * size + x) * 4], c[0], c[1], c[2], 1);
    }
    return image;
}

static uint8_t *planks(int size, const float low[3], const float high[3]) {
    uint8_t *image = malloc((size_t)size * (size_t)size * 4);
    for (int y = 0; y < size; y++) for (int x = 0; x < size; x++) {
        const float u = ((float)x + 0.5f) / (float)size, v = ((float)y + 0.5f) / (float)size, p = v * 4;
        const int plank = (int)p;
        const float f = p - (float)plank, grain = noise(u * 5 + (float)plank * 3.7f, v * 48, 48);
        float t = 0.25f + 0.35f * hash2(plank, 9) + 0.5f * (grain - 0.4f);
        t *= clamp3f(min3f(f, 1 - f) * 14, 0.25f, 1);
        const float frame = min3f(min3f(u, 1 - u), min3f(v, 1 - v));
        if (frame < 0.11f) t = 0.5f + 0.3f * (noise(u * 30, v * 30, 30) - 0.5f) - (frame > 0.095f ? 0.4f : 0);
        put(&image[(y * size + x) * 4], low[0] + (high[0] - low[0]) * t, low[1] + (high[1] - low[1]) * t, low[2] + (high[2] - low[2]) * t, 1);
    }
    return image;
}

static uint8_t *rug(int w, int h) {
    uint8_t *image = malloc((size_t)w * (size_t)h * 4);
    for (int y = 0; y < h; y++) for (int x = 0; x < w; x++) {
        const float px = (float)x + 0.5f - (float)w / 2, py = (float)y + 0.5f - (float)h / 2, worn = brush((float)x / (float)w, (float)y / (float)h);
        const float d = box_distance(px, py, (float)w / 2 - 6, (float)h / 2 - 6, 10) + (worn - 0.5f) * 5;
        float c[3] = {0.10f, 0.24f, 0.30f};         // cool and dark: the hero and the warnings are red
        const float diamond = fabsf(fmodf(fabsf(px) + 40, 80) - 40) + fabsf(fmodf(fabsf(py) + 40, 80) - 40);
        if (d < -44 && diamond < 15) c[0] = 0.72f, c[1] = 0.50f, c[2] = 0.27f;
        if (d > -36 && d < -26) c[0] = 0.74f, c[1] = 0.52f, c[2] = 0.29f;
        if (d > -14) c[0] = 0.07f, c[1] = 0.11f, c[2] = 0.20f;
        for (int k = 0; k < 3; k++) c[k] *= 0.72f + 0.5f * worn;
        put(&image[(y * w + x) * 4], c[0], c[1], c[2], clamp3f(0.5f - d, 0, 1));
    }
    return image;
}

// Two frames of a small spirit: a flame with a face.
static uint8_t *spirit(int size) {
    uint8_t *image = malloc((size_t)size * 2 * (size_t)size * 4);
    for (int y = 0; y < size; y++) for (int x = 0; x < size * 2; x++) {
        const int frame = x / size;
        const float u = ((float)(x % size) + 0.5f) / (float)size * 2 - 1, v = 1 - ((float)y + 0.5f) / (float)size;     // v: 0 at the feet
        const float sway = sinf(v * 5 + (float)frame * 2.4f) * 0.12f * v, body = 0.62f * sqrtf(max3f(1 - powf(fabsf(v - 0.34f) / 0.36f, 2.2f), 0));
        const float tip = v > 0.36f ? 0.62f * powf(max3f(1 - (v - 0.36f) / 0.60f, 0), 0.8f) : 0, width = max3f(body, tip);
        const float d = fabsf(u - sway) - width, a = v < 0.02f ? 0 : clamp3f(-d * (float)size * 0.4f, 0, 1), depth = clamp3f(-d / 0.5f, 0, 1);
        float c[3] = {0.22f + 0.35f * depth, 0.42f + 0.45f * depth, 0.62f + 0.32f * depth};
        const float light = clamp3f(0.75f + 0.35f * v - 0.3f * (u - sway) + 0.2f * (brush(u, v) - 0.5f), 0, 1.2f);
        for (int k = 0; k < 3; k++) c[k] *= light;
        for (int side = -1; side <= 1; side += 2) {
            const float ex = (u - sway - (float)side * 0.2f) / 0.085f, ey = (v - 0.42f) / 0.075f;
            if (ex * ex + ey * ey < 1) c[0] = 0.07f, c[1] = 0.06f, c[2] = 0.16f;
        }
        const float mx = (u - sway) / 0.13f, my = (v - 0.27f) / 0.05f;
        if (mx * mx + my * my < 1 && my < 0.3f) c[0] = 0.07f, c[1] = 0.06f, c[2] = 0.16f;
        put(&image[(y * size * 2 + x) * 4], c[0], c[1], c[2], a);
    }
    return image;
}

// ---- the things in the room ----
static struct { Handle room, pillar, brazier, crate, barrel, door, sword, hero, imp, rug, spirit; } things;

static Handle make_room(void) {
    const float floor_low[3] = {0.26f, 0.27f, 0.33f}, floor_high[3] = {0.62f, 0.58f, 0.55f}, wall_low[3] = {0.20f, 0.18f, 0.28f}, wall_high[3] = {0.50f, 0.42f, 0.48f};
    uint8_t *ground = slabs(1024, 4, 4, true, floor_low, floor_high, 0.02f), *brick = slabs(512, 4, 8, true, wall_low, wall_high, 0.035f);
    Maker *m = maker_new();
    const int32_t image[2] = {maker_image(m, ground, 1024, 1024), maker_image(m, brick, 512, 512)};
    maker_part(m, "floor", image[0], 0, 0, 0, 0);
    m->tile = 5;
    maker_face(m, (const float[3]){-9, 0, 7}, (const float[3]){9, 0, 7}, (const float[3]){9, 0, -7}, (const float[3]){-9, 0, -7});
    for (int i = 0; i < 3; i++) maker_box(m, 0, 0.18f * (float)i, -5.9f - 0.2f * (float)i, 6.4f - 0.7f * (float)i, 0.18f, 2.2f - 0.4f * (float)i, 0.03f);     // steps
    maker_part(m, "walls", image[1], 0, 0, 0, 0);
    m->tile = 2.4f;
    const uint32_t walls = m->vn;
    maker_box(m, 0, 0, -7.3f, 19.2f, 3.3f, 0.6f, 0.02f), maker_box(m, -9.3f, 0, 0, 0.6f, 3.3f, 14, 0.02f), maker_box(m, 9.3f, 0, -5.4f, 0.6f, 3.3f, 3.2f, 0.02f);
    maker_shade(m, walls, 0, 1, 3.3f, 0.45f);        // the eye belongs on the ground
    maker_part(m, "stone", -1, 0, 0, 0, 0);
    m->tile = 0;
    maker_paint(m, 0xFF5C6474);
    maker_box(m, 0, 0, -6.94f, 18.6f, 0.35f, 0.16f, 0.04f), maker_box(m, -8.94f, 0, 0, 0.16f, 0.35f, 14, 0.04f);
    maker_paint(m, 0xFF50586A);
    maker_box(m, 0, 3.3f, -7.3f, 19.6f, 0.28f, 0.95f, 0.06f), maker_box(m, -9.3f, 3.3f, 0, 0.95f, 0.28f, 14.2f, 0.06f), maker_box(m, 9.3f, 3.3f, -5.4f, 0.95f, 0.28f, 3.4f, 0.06f);
    const Handle h = maker_load(m);
    free(ground), free(brick);
    return h;
}

static Handle make_pillar(void) {
    Maker *m = maker_new();
    maker_part(m, "stone", -1, 0, 0, 0, 0);
    maker_paint(m, 0xFF86929E);
    maker_box(m, 0, 0, 0, 0.95f, 0.28f, 0.95f, 0.05f);
    maker_turned(m, (const float[3]){0, 0.28f, 0}, (const float[3]){0, 3.2f, 0}, (const float[][2]){{0, 0.42f}, {0.02f, 0.44f}, {0.045f, 0.40f}, {0.06f, 0.34f}, {0.5f, 0.32f}, {0.88f, 0.28f}, {0.9f, 0.33f}, {0.92f, 0.33f}, {0.97f, 0.44f}, {1, 0.46f}}, 10, 24, 1);
    maker_box(m, 0, 3.2f, 0, 1.05f, 0.22f, 1.05f, 0.05f);
    maker_shade(m, 0, 0.6f, 1, 3.4f, 0.55f);
    return maker_load(m);
}

static Handle make_brazier(void) {
    Maker *m = maker_new();
    maker_part(m, "iron", -1, 0, 0, 0, 0);
    maker_paint(m, 0xFF4A4650);
    maker_turned(m, (const float[3]){0, 0, 0}, (const float[3]){0, 1.0f, 0}, (const float[][2]){{0, 0}, {0, 0.30f}, {0.06f, 0.28f}, {0.1f, 0.08f}, {0.68f, 0.06f}, {0.74f, 0.16f}, {0.95f, 0.40f}, {1, 0.42f}, {1, 0.36f}, {0.9f, 0.3f}, {0.88f, 0}}, 11, 20, 1);
    maker_part(m, "coal", -1, 0, 2.2f, 0.75f, 0.10f);
    maker_paint(m, 0xFF103060);
    for (int i = 0; i < 9; i++) {
        const float a = (float)i * 2.4f, r = i ? 0.12f + 0.02f * (float)(i % 4) : 0;
        maker_box(m, r * eng_sinf(a), 0.86f + 0.03f * (float)(i % 3), r * eng_cosf(a), 0.16f, 0.12f, 0.15f, 0.04f);
    }
    return maker_load(m);
}

static Handle make_crate(void) {
    const float low[3] = {0.20f, 0.11f, 0.07f}, high[3] = {0.72f, 0.47f, 0.26f};
    uint8_t *wood = planks(256, low, high);
    Maker *m = maker_new();
    maker_part(m, "wood", maker_image(m, wood, 256, 256), 0, 0, 0, 0);
    maker_box(m, 0, 0, 0, 1, 1, 1, 0.03f);
    const Handle h = maker_load(m);
    free(wood);
    return h;
}

static Handle make_barrel(void) {
    const float low[3] = {0.16f, 0.09f, 0.07f}, high[3] = {0.62f, 0.38f, 0.24f};
    uint8_t *wood = planks(256, low, high);
    Maker *m = maker_new();
    maker_part(m, "wood", -1, 0, 0, 0, 0);
    maker_paint(m, 0xFF2E4A78);
    maker_turned(m, (const float[3]){0, 0, 0}, (const float[3]){0, 1, 0}, (const float[][2]){{0, 0}, {0, 0.32f}, {0.25f, 0.39f}, {0.5f, 0.41f}, {0.75f, 0.39f}, {1, 0.32f}, {1, 0.28f}, {0.95f, 0.27f}, {0.95f, 0}}, 9, 20, 1);
    maker_paint(m, 0xFF5A565E);
    for (int i = 0; i < 2; i++) maker_turned(m, (const float[3]){0, i ? 0.72f : 0.2f, 0}, (const float[3]){0, i ? 0.8f : 0.28f, 0}, (const float[][2]){{0, 0.37f}, {0.05f, 0.415f}, {0.95f, 0.415f}, {1, 0.37f}}, 4, 20, 1);
    const Handle h = maker_load(m);
    free(wood);
    return h;
}

static Handle make_door(void) {                     // an arch with something behind it
    Maker *m = maker_new();
    maker_part(m, "stone", -1, 0, 0, 0, 0);
    maker_paint(m, 0xFF8E9CA8);
    for (int side = -1; side <= 1; side += 2) maker_box(m, (float)side * 1.0f, 0, 0, 0.4f, 1.6f, 0.4f, 0.05f);
    for (int i = 0; i < 11; i++) {                  // wedge stones, every second one a little larger
        const float a0 = ((float)i + 0.06f) / 11 * 3.14159265f, a1 = ((float)i + 0.94f) / 11 * 3.14159265f, inner = 0.8f, outer = i % 2 ? 1.2f : 1.27f, deep = i % 2 ? 0.2f : 0.23f;
        float p[2][4][3];
        for (int z = 0; z < 2; z++) for (int k = 0; k < 4; k++) {
            const float a = k == 0 || k == 3 ? a0 : a1, radius = k < 2 ? inner : outer;
            p[z][k][0] = eng_cosf(a) * radius, p[z][k][1] = 1.6f + eng_sinf(a) * radius, p[z][k][2] = z ? deep : -deep;
        }
        maker_face(m, p[1][0], p[1][3], p[1][2], p[1][1]), maker_face(m, p[0][0], p[0][1], p[0][2], p[0][3]);
        maker_face(m, p[1][3], p[0][3], p[0][2], p[1][2]), maker_face(m, p[1][0], p[1][1], p[0][1], p[0][0]);
        maker_face(m, p[1][0], p[0][0], p[0][3], p[1][3]), maker_face(m, p[1][1], p[1][2], p[0][2], p[0][1]);
    }
    maker_part(m, "light", -1, MODEL_UNLIT | MODEL_TWO_SIDED, 0.06f, 0.55f, 0.95f);
    maker_paint(m, 0xFF604010);
    const uint32_t middle = maker_corner(m, (const float[3]){0, 1.0f, -0.05f}, (const float[3]){0, 0, 1}, 0, 0, 0);
    uint32_t last = maker_corner(m, (const float[3]){0.82f, 0, -0.05f}, (const float[3]){0, 0, 1}, 0, 0, 0);
    for (int i = 0; i <= 16; i++) {
        const float a = (float)i / 16 * 3.14159265f;
        const uint32_t next = maker_corner(m, (const float[3]){eng_cosf(a) * 0.82f, 1.6f + eng_sinf(a) * 0.82f, -0.05f}, (const float[3]){0, 0, 1}, 0, 0, 0);
        maker_triangle(m, middle, last, next);
        last = next;
    }
    const uint32_t foot = maker_corner(m, (const float[3]){-0.82f, 0, -0.05f}, (const float[3]){0, 0, 1}, 0, 0, 0);
    maker_triangle(m, middle, last, foot), maker_triangle(m, middle, foot, middle + 1);
    return maker_load(m);
}

static Handle make_sword(void) {                    // points along +z, held at 0 0 0
    Maker *m = maker_new();
    maker_part(m, "hilt", -1, 0, 0, 0, 0);
    maker_paint(m, 0xFF2C3A58);
    maker_limb(m, (const float[3]){0, 0, -0.12f}, (const float[3]){0, 0, 0.12f}, 0.026f, 0.024f);
    maker_paint(m, 0xFF4FB4E8);
    maker_box(m, 0, -0.03f, 0.14f, 0.3f, 0.06f, 0.05f, 0.012f), maker_ball(m, 0, 0, -0.15f, 0.04f, 1);
    maker_part(m, "blade", -1, 0, 0.25f, 0.06f, 0.02f);
    maker_paint(m, 0xFFE8E0D8);
    maker_turned(m, (const float[3]){0, 0, 0.16f}, (const float[3]){0, 0, 1.15f}, (const float[][2]){{0, 0.05f}, {0.1f, 0.055f}, {0.8f, 0.045f}, {1, 0}}, 4, 4, 0.3f);
    return maker_load(m);
}

static bool make_things(void) {
    uint8_t *cloth = rug(640, 400), *ghost = spirit(256);
    things.room = make_room(), things.pillar = make_pillar(), things.brazier = make_brazier(), things.crate = make_crate(), things.barrel = make_barrel();
    things.door = make_door(), things.sword = make_sword(), things.hero = figure_load(&HERO_OUTFIT), things.imp = figure_load(&IMP_OUTFIT);
    things.rug = draw3d_image(cloth, 640, 400, 0), things.spirit = draw3d_image(ghost, 512, 256, 0);
    free(cloth), free(ghost);
    return things.room && things.pillar && things.brazier && things.crate && things.barrel && things.door && things.sword && things.hero && things.imp && things.rug && things.spirit;
}

// ---- the picture ----
static void model(List3D *l, Handle h, float x, float y, float z, float turn, float size, uint32_t flags) {
    add3d_model(l, &(Model3D){.model = h, .place = place3d((const float[3]){x, y, z}, turn, (const float[3]){size, size, size}), .flags = flags});
}

static void figure(List3D *l, Model3D what, const char *clip, float seconds, const char *other, float part, float x, float z, float turn, float size, Handle held) {
    Pose3D pose, second;
    pose3d_sample(what.model, draw3d_clip(what.model, clip), seconds, true, &pose);
    if (other && pose3d_sample(what.model, draw3d_clip(what.model, other), seconds, true, &second)) pose3d_blend(&pose, &second, part);
    what.pose = &pose;
    what.place = place3d((const float[3]){x, 0, z}, turn, (const float[3]){size, size, size});
    what.flags |= FIGURE_3D;
    add3d_model(l, &what);
    add3d_mark(l, &(Mark3D){.kind = MARK_SPOT, .at = {x, 0, z}, .radius = 0.62f * size, .color = (uint32_t)(150 * (1 - what.fade)) << 24});
    Place3D hand;
    if (!held || !pose3d_joint(what.model, &pose, draw3d_joint(what.model, "hand.R"), &hand)) return;
    hand = place3d_mul(&what.place, &hand);
    const Place3D grip = place3d((const float[3]){0, -0.04f, 0.02f}, 0, NULL);
    add3d_model(l, &(Model3D){.model = held, .place = place3d_mul(&hand, &grip), .flags = FIGURE_3D});
}

static void fire(List3D *l, Pcg32 *r, float x, float y, float z, int count) {
#define R() ((float)pcg32_below(r, 10000) / 10000)
    for (int i = 0; i < count; i++) {
        const float t = R(), a = R() * 6.28f, spread = 0.2f * (1 - 0.6f * t) * sqrtf(R());
        add3d_spark(l, &(Spark3D){.at = {x + spread * eng_sinf(a), y + 0.75f * t * (0.5f + R()), z + spread * eng_cosf(a)}, .size = 0.34f * (1 - 0.75f * t), .tail = {0, 0.12f, 0},
                                  .color = t < 0.35f ? 0x5038B8FF : t < 0.7f ? 0x401878FF : 0x381838E8, .glow = 1.7f});
    }
    for (int i = 0; i < count / 4; i++) {           // embers that got away
        const float t = R(), a = R() * 6.28f, far = 0.1f + 0.7f * t;
        add3d_spark(l, &(Spark3D){.at = {x + far * eng_sinf(a), y + 0.4f + 2.2f * t, z + far * eng_cosf(a)}, .size = 0.035f, .tail = {0.02f * eng_sinf(a), -0.08f, 0}, .color = 0xFF3C90FF, .glow = 9 * (1 - t)});
    }
    for (int i = 0; i < count / 8; i++) {           // smoke hides a little
        const float t = R();
        add3d_spark(l, &(Spark3D){.at = {x + 0.3f * (R() - 0.5f) + 0.3f * t, y + 1.0f + 1.8f * t, z + 0.3f * (R() - 0.5f)}, .size = 0.5f + 0.7f * t, .color = (uint32_t)(40 * (1 - t)) << 24 | 0x40383A, .cover = 1});
    }
}

static void build(List3D *l, const Shot *shot, bool night) {
    Pcg32 dice, *r = &dice;
    pcg32_seed(r, 7, 1);
    list3d_clear(l);
    l->camera = shot->camera;
    l->look = look3d_default();
    if (night) {
        const float moon[3] = {0.20f, 0.30f, 0.52f}, sky[3] = {0.050f, 0.075f, 0.150f}, ground[3] = {0.045f, 0.035f, 0.060f}, fog[3] = {0.012f, 0.016f, 0.035f};
        memcpy(l->look.sun, moon, sizeof moon), memcpy(l->look.sky, sky, sizeof sky), memcpy(l->look.ground, ground, sizeof ground), memcpy(l->look.fog, fog, sizeof fog);
        l->look.rim = 1.6f, l->look.bloom = 0.08f, l->look.vignette = 0.35f, l->look.fog_from = 14, l->look.fog_to = 60;
    }
    l->look.contact = 1, l->look.ink = 0.9f, l->look.ink_room = 0.45f;
    const float lamp = night ? 1 : 0.45f;

    model(l, things.room, 0, 0, 0, 0, 1, 0);
    for (int i = 0; i < 4; i++) model(l, things.pillar, -7.6f + (float)(i % 2) * 4.3f + (float)(i / 2) * 6.6f, 0, -6.35f, 0, 1, 0);
    model(l, things.door, 0, 0.54f, -6.6f, 0, 1.12f, 0);
    model(l, things.crate, -7.6f, 0, 1.2f, 0.25f, 1.15f, 0), model(l, things.crate, -7.9f, 0, 2.6f, -0.1f, 1, 0), model(l, things.crate, -7.7f, 1.15f, 1.35f, 0.7f, 0.75f, 0);
    model(l, things.barrel, -6.3f, 0, 1.9f, 0, 1.05f, 0), model(l, things.barrel, 7.4f, 0, -4.6f, 1, 1.1f, 0), model(l, things.barrel, 8.2f, 0, -3.9f, 2, 1, 0);
    add3d_sprite(l, &(Sprite3D){.image = things.rug, .at = {0.2f, 0, 0.3f}, .width = 6.4f, .height = 4, .flags = LYING_3D});

    // The fight.
    figure(l, (Model3D){.model = things.hero, .id = 1}, "swing", 0.26f, NULL, 0, 0, 0.4f, 0.9f, 1, things.sword);
    figure(l, (Model3D){.model = things.imp, .id = 2, .flash = 0xC0FFFFFF}, "idle", 0.4f, NULL, 0, 1.5f, 1.3f, -2.3f, 0.85f, 0);
    figure(l, (Model3D){.model = things.imp, .id = 3}, "walk", 0.1f, NULL, 0, 3.6f, -0.7f, -1.7f, 0.9f, 0);
    figure(l, (Model3D){.model = things.imp, .id = 4, .tint = 0xFF90B0FF}, "walk", 0.45f, "idle", 0.5f, -2.9f, -1.6f, 1.1f, 1.15f, 0);
    figure(l, (Model3D){.model = things.imp, .id = 5, .fade = 0.6f}, "idle", 1.2f, NULL, 0, -1.6f, 2.6f, 2.4f, 0.85f, 0);
    for (int i = 0; i < 3; i++) {
        Sprite3D s = {.image = things.spirit, .at = {2.4f + 1.5f * (float)i, 0.12f, -3.6f + 0.5f * (float)(i % 2)}, .width = 1.1f, .height = 1.1f, .flags = FIGURE_3D | (i == 1 ? MIRROR_3D : 0), .id = 10u + (uint32_t)i};
        sheet3d(s.part, 2, 1, (uint32_t)i % 2);
        add3d_sprite(l, &s);
        add3d_mark(l, &(Mark3D){.kind = MARK_SPOT, .at = {s.at[0], 0, s.at[2]}, .radius = 0.5f, .color = 0x90000000});
    }
    add3d_mark(l, &(Mark3D){.kind = MARK_RING, .at = {0, 0, 0.4f}, .radius = 0.62f, .width = 0.05f, .color = 0xE0FFE8B0, .glow = night ? 1.1f : 1.4f});
    add3d_mark(l, &(Mark3D){.kind = MARK_ARC, .at = {-2.9f, 0, -1.6f}, .radius = 2.6f, .width = 0.05f, .turn = 1.1f, .open = 1.3f, .fill = 0.6f, .color = 0xE02838FF, .glow = night ? 1.1f : 1.4f});
    add3d_mark(l, &(Mark3D){.kind = MARK_DISC, .at = {4.7f, 0, 2.4f}, .radius = 1.15f, .width = 0.05f, .fill = 0.45f, .color = 0xE020A0FF, .glow = night ? 1.1f : 1.4f});
    add3d_mark(l, &(Mark3D){.kind = MARK_LINE, .at = {3.6f, 0, -0.7f}, .to = {1.0f, 0, -2.6f}, .radius = 0.3f, .width = 0.04f, .fill = 0.35f, .color = 0xE02838FF, .glow = night ? 1.1f : 1.4f});

    // Fire, and light from it. The cut leaves sparks.
    for (int i = 0; i < 2; i++) {
        const float x = i ? 4.1f : -4.1f, z = -4.9f;
        model(l, things.brazier, x, 0, z, 0, 1, 0);
        fire(l, r, x, 0.95f, z, 160);
        add3d_lamp(l, &(Lamp3D){.at = {x, 1.7f, z + 0.1f}, .reach = 8, .light = {9 * lamp, 3.9f * lamp, 1.3f * lamp}});
    }
    model(l, things.brazier, -5.6f, 0, 4.4f, 0, 1, 0);
    fire(l, r, -5.6f, 0.95f, 4.4f, 160);
    add3d_lamp(l, &(Lamp3D){.at = {-5.6f, 1.7f, 4.4f}, .reach = 7.5f, .light = {8 * lamp, 3.4f * lamp, 1.1f * lamp}});
    add3d_lamp(l, &(Lamp3D){.at = {0, 1.9f, -5.5f}, .reach = 6, .light = {0.7f * lamp, 2.8f * lamp, 4.0f * lamp}});
    add3d_lamp(l, &(Lamp3D){.at = {0.95f, 1.1f, 1.0f}, .reach = 3, .light = {3.0f * lamp, 1.7f * lamp, 0.8f * lamp}});
    for (int i = 0; i < 70; i++) {
        const float a = -0.6f + 2.2f * R(), up = R() - 0.25f, far = 0.1f + 1.1f * R() * R();
        const float way[3] = {eng_sinf(a + 0.9f), up, eng_cosf(a + 0.9f)};
        add3d_spark(l, &(Spark3D){.at = {1.05f + way[0] * far, 1.15f + way[1] * far, 1.0f + way[2] * far}, .size = 0.018f + 0.016f * R(), .tail = {-way[0] * 0.2f, -way[1] * 0.2f, -way[2] * 0.2f},
                                  .color = 0xFF50B0FF, .glow = 7 * (1.2f - far)});
    }
    if (!shot->editor) return;
    for (int i = -9; i <= 9; i++) {                 // what the Scene screen adds
        const uint32_t color = i ? 0x30FFFFFF : 0x90FFFFFF;
        add3d_line(l, (const float[3]){(float)i, 0, -7}, (const float[3]){(float)i, 0, 7}, color, 1, false);
        if (i >= -7 && i <= 7) add3d_line(l, (const float[3]){-9, 0, (float)i}, (const float[3]){9, 0, (float)i}, color, 1, false);
    }
    const float at[3] = {-7.6f, 0.6f, 1.2f}, axis[3][3] = {{-6.1f, 0.6f, 1.2f}, {-7.6f, 2.1f, 1.2f}, {-7.6f, 0.6f, 2.7f}};
    const uint32_t color[3] = {0xFF5050F0, 0xFF60C850, 0xFFF09040};
    for (int i = 0; i < 3; i++) add3d_line(l, at, axis[i], color[i], 3, true);
    for (int i = 0; i < 4; i++) {
        const float x[5] = {-0.72f, 0.72f, 0.72f, -0.72f, -0.72f}, z[5] = {-0.72f, -0.72f, 0.72f, 0.72f, -0.72f};
        add3d_line(l, (const float[3]){-7.6f + x[i], 0, 1.2f + z[i]}, (const float[3]){-7.6f + x[i + 1], 0, 1.2f + z[i + 1]}, 0xFF40C0FF, 2, false);
    }
#undef R
}

static bool write_ppm(const char *path, const uint8_t *rgba, int w, int h) {
    FILE *f = fopen(path, "wb");
    if (!f) return false;
    fprintf(f, "P6\n%d %d\n255\n", w, h);
    for (int i = 0; i < w * h; i++) fwrite(rgba + (size_t)i * 4, 1, 3, f);
    return fclose(f) == 0;
}

int main(int argc, char **argv) {
    if (argc < 2) return printf("usage: room_shots <output folder> [part of a name]\n"), 2;
    const char *shaders = getenv("QGE_SHADERS");    // else next to this program's folder, as ./check builds it
    if (!gpu_init(GPU_OFFSCREEN, NULL, shaders ? shaders : QGE_BUILD "/shaders")) return printf("room_shots: %s\n", gpu_error()), 1;
    Sizes3D sizes = sizes3d_default();
    sizes.w = MAX_W, sizes.h = MAX_H;
    const size_t bytes = sizes3d_arena(&sizes) + (4u << 20);
    Arena arena = arena_make(malloc(bytes), bytes);
    List3D list;
    if (!draw3d_init(&arena, &sizes) || !list3d_init(&list, &arena) || !make_things()) return printf("room_shots: %s %s\n", gpu_error(), draw3d_error()), 1;
    GpuTexture targets[2];
    for (int i = 0; i < 2; i++) targets[i] = gpu_texture((uint32_t)SIZES[i][0], (uint32_t)SIZES[i][1], 1, GPU_RGBA8, true, "shot");
    gpu_seal();
    uint8_t *pixels = malloc((size_t)MAX_W * MAX_H * 4);
    for (size_t k = 0; k < sizeof SHOTS / sizeof *SHOTS; k++) for (int night = 0; night < 2; night++) for (int i = 0; i < 2; i++) {
        const int w = SIZES[i][0], h = SIZES[i][1];
        char name[64], path[512];
        snprintf(name, sizeof name, "%s-%s-%dx%d", SHOTS[k].name, night ? "night" : "day", w, h);
        if (argc > 2 && !strstr(name, argv[2])) continue;
        build(&list, &SHOTS[k], night);
        if (!gpu_begin(NULL, NULL)) return printf("room_shots: %s\n", gpu_error()), 1;
        draw3d_upload(&(View3D){.list = &list, .target = targets[i], .w = (uint32_t)w, .h = (uint32_t)h}, 1);
        draw3d_draw(0);
        gpu_end();
        snprintf(path, sizeof path, "%s/%s.ppm", argv[1], name);
        if (!gpu_readback(targets[i], pixels, (size_t)w * (size_t)h * 4) || !write_ppm(path, pixels, w, h)) return printf("room_shots: cannot write %s\n", path), 1;
        printf("%s: %u things, %u lamps, %u sparks, %u draws, %u did not fit\n", name, list.item_count, list.lamp_count, list.spark_count, gpu_draw_count(), list.refused);
    }
    const Use3D use = draw3d_use();
    printf("on %s, pools hold %u corners, %u indices, %zu bytes of images\n", gpu_device_name(), use.vertices, use.indices, use.image_bytes);
    free(pixels);
    gpu_shutdown();
    free(arena.base);
    return 0;
}
