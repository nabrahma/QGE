// Coverage of a glyph straight from its curves: the Slug algorithm by Eric Lengyel, "GPU-Centered Font Rendering Directly
// from Glyph Outlines", JCGT 6(2), 2017. This is a C port of SlugPixelShader.hlsl from https://github.com/EricLengyel/Slug,
// commit e8c5f6dfdf04c7d855cd4a6d00325a96e72e701d. MIT License, Copyright (c) 2017 Eric Lengyel. The licence text is in
// shaders/slug.hlsli, which does the same on the GPU. Keep the two alike, line by line.
#include "text/text.h"
#include "text/font_blob.h"
#include <math.h>
#include <string.h>

static float clamp01(float v) { return v > 0 ? (v < 1 ? v : 1) : 0; }
static float largest(float a, float b, float c) { return fmaxf(a, fmaxf(b, c)); }
static float as_float(uint32_t bits) { float f; memcpy(&f, &bits, 4); return f; }
static uint32_t sign_bit(float f) { uint32_t bits; memcpy(&bits, &f, 4); return bits >> 31; }

// Which roots of the curve count, from nothing but the signs of its three control points: bit 0 the first, bit 8 the second.
// Every case that a tolerance would get wrong, such as a ray through the joint of two curves, falls into the right class.
static uint32_t root_code(float a, float b, float c) {
    uint32_t shift = sign_bit(a) | sign_bit(b) << 1 | sign_bit(c) << 2;
    return 0x2E74u >> shift & 0x0101u;
}

// Where the curve p q r crosses the ray: `across` is zero there, and out[] is `along` for the two roots.
static void solve(float p_along, float p_across, float q_along, float q_across, float r_along, float r_across, float out[2]) {
    float a_along = p_along - q_along * 2 + r_along, a_across = p_across - q_across * 2 + r_across;
    float b_along = p_along - q_along, b_across = p_across - q_across;
    float t1, t2;
    if (fabsf(a_across) < 1.0f / 65536) t1 = t2 = p_across * 0.5f / b_across;   // nearly straight
    else {
        float d = sqrtf(fmaxf(b_across * b_across - a_across * p_across, 0));
        t1 = (b_across - d) / a_across;
        t2 = (b_across + d) / a_across;
    }
    out[0] = (a_along * t1 - b_along * 2) * t1 + p_along;
    out[1] = (a_along * t2 - b_along * 2) * t2 + p_along;
}

static uint32_t band_index(float position, float bands_per_em, uint32_t count) {
    float band = position * bands_per_em;
    return band > 0 ? (band < (float)count ? (uint32_t)band : count - 1) : 0;
}

// One ray and the curves of its band. Returns the winding as seen from the right end, and how close the nearest edge is.
static float cast(const float *curves, const uint32_t *record, uint32_t list, float x, float y, float px_per_em, bool vertical, float *weight) {
    float coverage = 0;
    *weight = 0;
    const uint32_t *curve = record + (list >> 16);
    for (uint32_t i = 0, n = list & 0xFFFF; i < n; i++) {
        const float *c = curves + 6 * (size_t)curve[i];
        float px = c[0] - x, py = c[1] - y, qx = c[2] - x, qy = c[3] - y, rx = c[4] - x, ry = c[5] - y, at[2];
        if ((vertical ? largest(py, qy, ry) : largest(px, qx, rx)) * px_per_em < -0.5f) break;   // sorted: the rest is behind too
        uint32_t code = vertical ? root_code(px, qx, rx) : root_code(py, qy, ry);
        if (!code) continue;
        if (vertical) solve(py, px, qy, qx, ry, rx, at);
        else solve(px, py, qx, qy, rx, ry, at);
        if (code & 1) {
            coverage += clamp01(at[0] * px_per_em + 0.5f);
            *weight = fmaxf(*weight, clamp01(1 - fabsf(at[0] * px_per_em) * 2));
        }
        if (code > 1) {
            coverage -= clamp01(at[1] * px_per_em + 0.5f);
            *weight = fmaxf(*weight, clamp01(1 - fabsf(at[1] * px_per_em) * 2));
        }
    }
    return coverage;
}

float text_outline_coverage(const DrawSources *src, const uint16_t uv[4], float em_x, float em_y, float px_per_em) {
    const uint32_t word = (uint32_t)uv[0] | (uint32_t)uv[1] << 16;
    const size_t first = FONT_CURVE_FLOATS * ((size_t)uv[2] | (size_t)uv[3] << 16);
    const bool letter = word >= src->band_words;            // the letters stand behind the fonts, on the graphics card in the same buffer
    const uint32_t *record = letter ? src->letter_bands + (word - src->band_words) : src->bands + word;
    const float *curves = letter ? src->letter_curves + (first - src->curve_floats) : src->curves + first;
    uint32_t rows = record[0] & 0xFFFF, columns = record[0] >> 16;
    uint32_t row = band_index(em_y, as_float(record[1]), rows), column = band_index(em_x, as_float(record[2]), columns);
    float x_weight, y_weight;
    float x_coverage = cast(curves, record, record[3 + row], em_x, em_y, px_per_em, false, &x_weight);
    float y_coverage = -cast(curves, record, record[3 + rows + column], em_x, em_y, px_per_em, true, &y_weight);
    return clamp01(fmaxf(fabsf(x_coverage * x_weight + y_coverage * y_weight) / fmaxf(x_weight + y_weight, 1.0f / 65536),
                         fminf(fabsf(x_coverage), fabsf(y_coverage))));
}
