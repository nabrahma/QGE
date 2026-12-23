// Coverage of a glyph straight from its curves: the Slug algorithm by Eric Lengyel, "GPU-Centered Font Rendering Directly
// from Glyph Outlines", JCGT 6(2), 2017. Adapted from SlugPixelShader.hlsl in https://github.com/EricLengyel/Slug, commit
// e8c5f6dfdf04c7d855cd4a6d00325a96e72e701d, to read plain buffers. src/text/text.h describes them; src/text/outline.c is the
// readable reference. Functions with the same name do the same maths in the same order; change both together.
//
// Copyright (c) 2017 Eric Lengyel
//
// Permission is hereby granted, free of charge, to any person obtaining a copy
// of this software and associated documentation files (the "Software"), to deal
// in the Software without restriction, including without limitation the rights
// to use, copy, modify, merge, publish, distribute, sublicense, and/or sell
// copies of the Software, and to permit persons to whom the Software is
// furnished to do so, subject to the following conditions:
//
// The above copyright notice and this permission notice shall be included in all
// copies or substantial portions of the Software.
//
// THE SOFTWARE IS PROVIDED "AS IS", WITHOUT WARRANTY OF ANY KIND, EXPRESS OR
// IMPLIED, INCLUDING BUT NOT LIMITED TO THE WARRANTIES OF MERCHANTABILITY,
// FITNESS FOR A PARTICULAR PURPOSE AND NONINFRINGEMENT. IN NO EVENT SHALL THE
// AUTHORS OR COPYRIGHT HOLDERS BE LIABLE FOR ANY CLAIM, DAMAGES OR OTHER
// LIABILITY, WHETHER IN AN ACTION OF CONTRACT, TORT OR OTHERWISE, ARISING FROM,
// OUT OF OR IN CONNECTION WITH THE SOFTWARE OR THE USE OR OTHER DEALINGS IN THE
// SOFTWARE.

float largest(float a, float b, float c) { return max(a, max(b, c)); }

// Which roots of the curve count, from nothing but the signs of its three control points: bit 0 the first, bit 8 the second.
uint root_code(float a, float b, float c) {
    uint shift = asuint(a) >> 31 | (asuint(b) >> 31) << 1 | (asuint(c) >> 31) << 2;
    return (0x2E74u >> shift) & 0x0101u;
}

// Where the curve p q r crosses the ray: `across` (y) is zero there, and the result is `along` (x) for the two roots.
float2 solve(float2 p, float2 q, float2 r) {
    float2 a = p - q * 2 + r, b = p - q;
    float t1, t2;
    if (abs(a.y) < 1.0 / 65536) t1 = t2 = p.y * 0.5 / b.y;     // nearly straight
    else {
        float d = sqrt(max(b.y * b.y - a.y * p.y, 0));
        t1 = (b.y - d) / a.y;
        t2 = (b.y + d) / a.y;
    }
    return float2((a.x * t1 - b.x * 2) * t1 + p.x, (a.x * t2 - b.x * 2) * t2 + p.x);
}

uint band_index(float position, float bands_per_em, uint count) {
    return uint(clamp(position * bands_per_em, 0, float(count - 1)));
}

// One ray and the curves of its band. x: the winding as seen from the right end, y: how close the nearest edge is.
// The loop has one way out on purpose: with `break` and `continue` in it, Mesa's software renderer (lavapipe) never leaves it.
float2 cast(StructuredBuffer<float> curves, StructuredBuffer<uint> bands, uint record, uint first_curve, uint list, float2 at, float px_per_em, bool vertical) {
    float coverage = 0, weight = 0;
    uint first = record + (list >> 16), count = list & 0xFFFF;
    for (uint i = 0; i < count; i++) {
        uint c = (first_curve + bands[first + i]) * 6;
        float2 p = float2(curves[c], curves[c + 1]) - at, q = float2(curves[c + 2], curves[c + 3]) - at, r = float2(curves[c + 4], curves[c + 5]) - at;
        if (vertical) { p = p.yx; q = q.yx; r = r.yx; }
        if (largest(p.x, q.x, r.x) * px_per_em < -0.5) {
            count = 0;                                         // sorted: the rest is behind too
        } else {
            uint code = root_code(p.y, q.y, r.y);
            float2 hit = code ? solve(p, q, r) * px_per_em : 0;
            if (code & 1) {
                coverage += saturate(hit.x + 0.5);
                weight = max(weight, saturate(1 - abs(hit.x) * 2));
            }
            if (code > 1) {
                coverage -= saturate(hit.y + 0.5);
                weight = max(weight, saturate(1 - abs(hit.y) * 2));
            }
        }
    }
    return float2(coverage, weight);
}

// record: uv[0] | uv[1] << 16 of the instance. at: ems from the top left corner of its rectangle, y down.
float slug_coverage(StructuredBuffer<float> curves, StructuredBuffer<uint> bands, uint record, uint first_curve, float2 at, float px_per_em) {
    uint rows = bands[record] & 0xFFFF, columns = bands[record] >> 16;
    uint row = band_index(at.y, asfloat(bands[record + 1]), rows), column = band_index(at.x, asfloat(bands[record + 2]), columns);
    float2 h = cast(curves, bands, record, first_curve, bands[record + 3 + row], at, px_per_em, false);
    float2 v = cast(curves, bands, record, first_curve, bands[record + 3 + rows + column], at, px_per_em, true);
    return saturate(max(abs(h.x * h.y - v.x * v.y) / max(h.y + v.y, 1.0 / 65536), min(abs(h.x), abs(v.x))));
}
