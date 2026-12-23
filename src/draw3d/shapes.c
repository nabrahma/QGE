// The shapes that need no file. Every one is a box, a wedge, or an outline that is turned around the y axis.
#include "draw3d/inside.h"
#include <assert.h>

enum { AROUND = 32, HALF = 8 };                     // steps around, and from the middle of a sphere to its top

static uint32_t corner(Shape3D *s, float x, float y, float z, float nx, float ny, float nz, float u, float v) {
    float n[3] = {nx, ny, nz};
    unit3(n);
    assert(s->vn < SHAPE_VERTICES);
    s->v[s->vn] = (ModelVertex){.position = {x, y, z}, .normal = {(int8_t)lrintf(n[0] * 127), (int8_t)lrintf(n[1] * 127), (int8_t)lrintf(n[2] * 127), 0}, .uv = {u, v}, .color = 0xFFFFFFFF};
    return s->vn++;
}

static void triangle(Shape3D *s, uint32_t a, uint32_t b, uint32_t c) {
    assert(s->in + 3 <= SHAPE_INDICES);
    s->i[s->in++] = a, s->i[s->in++] = b, s->i[s->in++] = c;
}

static void face(Shape3D *s, const float a[3], const float b[3], const float c[3], const float d[3]) {      // counterclockwise from outside
    const float e[3] = {b[0] - a[0], b[1] - a[1], b[2] - a[2]}, f[3] = {c[0] - a[0], c[1] - a[1], c[2] - a[2]};
    float n[3];
    cross3(e, f, n);
    const uint32_t first = corner(s, a[0], a[1], a[2], n[0], n[1], n[2], 0, 1);
    corner(s, b[0], b[1], b[2], n[0], n[1], n[2], 1, 1);
    corner(s, c[0], c[1], c[2], n[0], n[1], n[2], 1, 0);
    corner(s, d[0], d[1], d[2], n[0], n[1], n[2], 0, 0);
    triangle(s, first, first + 1, first + 2);
    triangle(s, first, first + 2, first + 3);
}

static void turned(Shape3D *s, const float (*ring)[4], uint32_t rings) {       // radius, y, and the normal's part outwards and up; from bottom to top
    const uint32_t first = s->vn;
    for (uint32_t r = 0; r < rings; r++) for (uint32_t i = 0; i <= AROUND; i++) {
        const float a = (float)(i % AROUND) * (6.28318531f / AROUND), sine = eng_sinf(a), cosine = eng_cosf(a);
        corner(s, sine * ring[r][0], ring[r][1], cosine * ring[r][0], sine * ring[r][2], ring[r][3], cosine * ring[r][2], (float)i / AROUND, 1 - ring[r][1]);
    }
    for (uint32_t r = 0; r + 1 < rings; r++) for (uint32_t i = 0; i < AROUND; i++) {
        const uint32_t a = first + r * (AROUND + 1) + i, b = a + AROUND + 1;
        if (ring[r][0] > 0) triangle(s, a, a + 1, b + 1);
        if (ring[r + 1][0] > 0) triangle(s, a, b + 1, b);
    }
}

void shape_make(Shape3D *s, uint32_t kind) {
    s->vn = s->in = 0;
    const float h = 0.5f;
    const float b[8][3] = {{-h, 0, h}, {h, 0, h}, {h, 0, -h}, {-h, 0, -h}, {-h, 1, h}, {h, 1, h}, {h, 1, -h}, {-h, 1, -h}};
    float ring[2 * HALF + 2][4];
    uint32_t n = 0;
    switch (kind) {
    case MODEL_BOX:
        face(s, b[0], b[1], b[5], b[4]);
        face(s, b[1], b[2], b[6], b[5]);
        face(s, b[2], b[3], b[7], b[6]);
        face(s, b[3], b[0], b[4], b[7]);
        face(s, b[4], b[5], b[6], b[7]);
        face(s, b[3], b[2], b[1], b[0]);
        break;
    case MODEL_SPHERE:
    case MODEL_CAPSULE: {
        const float radius = kind == MODEL_SPHERE ? 0.5f : 0.25f;
        for (uint32_t half = 0; half < 2; half++) for (uint32_t i = 0; i <= HALF; i++) {
            if (kind == MODEL_SPHERE && half && i == 0) continue;            // both halves share the middle
            const float a = ((float)i / HALF - (half ? 0 : 1)) * 1.57079633f, c = i == (half ? HALF : 0) ? 0 : eng_cosf(a), sine = eng_sinf(a);
            ring[n][0] = c * radius, ring[n][1] = (half ? 1 - radius : radius) + sine * radius, ring[n][2] = c, ring[n][3] = sine;
            n++;
        }
        turned(s, (const float (*)[4])ring, n);
        break;
    }
    case MODEL_CYLINDER:
        turned(s, (const float[][4]){{0, 0, 0, -1}, {h, 0, 0, -1}}, 2);
        turned(s, (const float[][4]){{h, 0, 1, 0}, {h, 1, 1, 0}}, 2);
        turned(s, (const float[][4]){{h, 1, 0, 1}, {0, 1, 0, 1}}, 2);
        break;
    case MODEL_CONE:
        turned(s, (const float[][4]){{0, 0, 0, -1}, {h, 0, 0, -1}}, 2);
        turned(s, (const float[][4]){{h, 0, 1, 0.5f}, {0, 1, 1, 0.5f}}, 2);
        break;
    case MODEL_PLANE:
        face(s, b[0], b[1], b[2], b[3]);
        break;
    case MODEL_WEDGE: {
        face(s, b[0], b[1], b[6], b[7]);
        face(s, b[2], b[3], b[7], b[6]);
        face(s, b[3], b[2], b[1], b[0]);
        uint32_t k = corner(s, b[3][0], b[3][1], b[3][2], -1, 0, 0, 0, 1);
        corner(s, b[0][0], b[0][1], b[0][2], -1, 0, 0, 1, 1);
        corner(s, b[7][0], b[7][1], b[7][2], -1, 0, 0, 0, 0);
        triangle(s, k, k + 1, k + 2);
        k = corner(s, b[1][0], b[1][1], b[1][2], 1, 0, 0, 0, 1);
        corner(s, b[2][0], b[2][1], b[2][2], 1, 0, 0, 1, 1);
        corner(s, b[6][0], b[6][1], b[6][2], 1, 0, 0, 1, 0);
        triangle(s, k, k + 1, k + 2);
        break;
    }
    default: break;
    }
}
