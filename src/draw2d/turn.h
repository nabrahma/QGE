// Private to src/draw2d: small maths that draw2d.c and raster.c share. desk.hlsl has the same `turn`.
#ifndef QGE_TURN_H
#define QGE_TURN_H
#include <stdbool.h>
#include <stdint.h>

// Cosine and sine of angle / 65536 turns. The nearest quarter turn is exact, a polynomial does the rest. A GPU's own sin()
// may be wrong by 1/2048, which is half a pixel at the edge of a large paper.
static inline void turn(uint16_t angle, float *c, float *s) {
    uint32_t quarter = (angle + 8192u) >> 14;
    float t = (float)((int32_t)angle - (int32_t)(quarter << 14)) * 9.58737992e-5f;      // 2 pi / 65536
    float t2 = t * t;
    float sine = t * (1 + t2 * (-1.66666667e-1f + t2 * (8.33333333e-3f + t2 * -1.98412698e-4f)));
    float cosine = 1 + t2 * (-0.5f + t2 * (4.16666667e-2f + t2 * (-1.38888889e-3f + t2 * 2.48015873e-5f)));
    switch (quarter & 3) {
    case 0: *c = cosine, *s = sine; break;
    case 1: *c = -sine, *s = cosine; break;
    case 2: *c = -cosine, *s = -sine; break;
    default: *c = sine, *s = -cosine; break;
    }
}

static inline uint8_t premultiply(uint8_t value, uint8_t alpha, bool is_alpha) {
    return is_alpha ? alpha : (uint8_t)((value * alpha + 127) / 255);
}
#endif
