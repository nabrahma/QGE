// Pictures for the graphics card in a quarter of the memory: BC7, which every PC card reads by itself. 16 bytes for 4 by 4 texels.
// Two of its eight modes are enough for painted pictures. Mode 6: one line of 16 colours with alpha for the whole block. Mode 1: two
// lines of 8 colours, each for a part of the block, which keeps an ink line beside a colour clean. The numbers of the format are in the
// Khronos Data Format Specification; the table of parts was read out of a decoder and cook_test.py checks every one of them again.
#define _Static_assert static_assert
extern "C" {
#include "assets/assets.h"
}
#include "cook.h"
#include <algorithm>
#include <cmath>
#include <cstring>
#include <thread>

namespace {

struct Texel { float v[4]; };

// Bit n of a part is texel n, and PARTS[...] says where the second line paints. LAST: the texel of it whose index has one bit less.
constexpr uint16_t PARTS[64] = {
    0xCCCC, 0x8888, 0xEEEE, 0xECC8, 0xC880, 0xFEEC, 0xFEC8, 0xEC80, 0xC800, 0xFFEC, 0xFE80, 0xE800, 0xFFE8, 0xFF00, 0xFFF0, 0xF000,
    0xF710, 0x008E, 0x7100, 0x08CE, 0x008C, 0x7310, 0x3100, 0x8CCE, 0x088C, 0x3110, 0x6666, 0x366C, 0x17E8, 0x0FF0, 0x718E, 0x399C,
    0xAAAA, 0xF0F0, 0x5A5A, 0x33CC, 0x3C3C, 0x55AA, 0x9696, 0xA55A, 0x73CE, 0x13C8, 0x324C, 0x3BDC, 0x6996, 0xC33C, 0x9966, 0x0660,
    0x0272, 0x04E4, 0x4E40, 0x2720, 0xC936, 0x936C, 0x39C6, 0x639C, 0x9336, 0x9CC6, 0x817E, 0xE718, 0xCCF0, 0x0FCC, 0x7744, 0xEE22};
constexpr uint8_t LAST[64] = {
    15, 15, 15, 15, 15, 15, 15, 15, 15, 15, 15, 15, 15, 15, 15, 15, 15, 2, 8, 2, 2, 8, 8, 15, 2, 8, 2, 2, 8, 8, 2, 2,
    15, 15, 6, 8, 2, 8, 15, 15, 2, 8, 2, 2, 2, 15, 15, 6, 6, 2, 6, 8, 15, 15, 2, 2, 15, 15, 15, 15, 15, 2, 2, 15};
constexpr int WEIGHTS_3[8] = {0, 9, 18, 27, 37, 46, 55, 64};
constexpr int WEIGHTS_4[16] = {0, 4, 9, 13, 17, 21, 26, 30, 34, 38, 43, 47, 51, 55, 60, 64};

struct Bits {
    uint8_t *out;
    uint32_t at = 0;
    void put(uint32_t value, uint32_t count) {
        for (uint32_t i = 0; i < count; i++, at++) out[at / 8] = static_cast<uint8_t>(out[at / 8] | (value >> i & 1) << (at % 8));
    }
};

// One line of colours: which texels it paints, its two ends as they are stored, and what it costs.
struct Line {
    uint8_t ends[2][4];      // without the last bit
    uint8_t last[2];
    uint8_t index[16];
    float   error = 1e30f;
};

struct Shape { int channels, bits, steps; const int *weights; bool shared; };      // shared: both ends have the same last bit
constexpr Shape ONE = {4, 7, 16, WEIGHTS_4, false}, TWO = {3, 6, 8, WEIGHTS_3, true};

int opened(const Shape &s, int value, int last) {             // the byte a stored end stands for
    const int all = (value << 1 | last) << (7 - s.bits);
    return all | all >> (s.bits + 1);
}

// The stored value and last bit nearest to an end; with a shared bit both ends are looked at together.
void store(const Shape &s, const float ends[2][4], Line &line) {
    float best[2] = {1e30f, 1e30f}, sum[2] = {0, 0};
    uint8_t all[2][2][4] = {};
    float cost[2][2] = {};
    for (int e = 0; e < 2; e++)
        for (int last = 0; last < 2; last++) {
            for (int c = 0; c < s.channels; c++) {
                const int most = (1 << s.bits) - 1;
                const int guess = static_cast<int>(ends[e][c] * static_cast<float>(1 << s.bits) / 256);
                float least = 1e30f;
                for (int v = std::max(guess - 1, 0); v <= std::min(guess + 1, most); v++) {
                    const float d = static_cast<float>(opened(s, v, last)) - ends[e][c];
                    if (d * d < least) least = d * d, all[e][last][c] = static_cast<uint8_t>(v);
                }
                cost[e][last] += least;
            }
            sum[last] += cost[e][last];
        }
    for (int e = 0; e < 2; e++)
        for (int last = 0; last < 2; last++) {
            const float now = s.shared ? sum[last] : cost[e][last];
            if (now >= best[e]) continue;
            best[e] = now;
            line.last[e] = static_cast<uint8_t>(last);
            std::memcpy(line.ends[e], all[e][last], 4);
        }
}

// Gives every texel the nearest colour of the line. Integers, as the card does it.
void paint(const Shape &s, const Texel *texels, uint32_t mask, Line &line) {
    int colours[16][4] = {};
    for (int c = 0; c < s.channels; c++) {
        const int a = opened(s, line.ends[0][c], line.last[0]), b = opened(s, line.ends[1][c], line.last[1]);
        for (int i = 0; i < s.steps; i++) colours[i][c] = (a * (64 - s.weights[i]) + b * s.weights[i] + 32) >> 6;
    }
    float axis[4] = {}, length = 0;
    for (int c = 0; c < s.channels; c++) axis[c] = static_cast<float>(colours[s.steps - 1][c] - colours[0][c]), length += axis[c] * axis[c];
    line.error = 0;
    for (int t = 0; t < 16; t++) {
        if (!(mask >> t & 1)) continue;
        float along = 0;
        for (int c = 0; c < s.channels; c++) along += (texels[t].v[c] - static_cast<float>(colours[0][c])) * axis[c];
        const int middle = length > 0 ? static_cast<int>(std::min(std::max(along / length, 0.0f), 1.0f) * static_cast<float>(s.steps - 1) + 0.5f) : 0;
        float least = 1e30f;
        for (int i = std::max(middle - 1, 0); i <= std::min(middle + 1, s.steps - 1); i++) {
            float d = 0;
            for (int c = 0; c < s.channels; c++) d += (texels[t].v[c] - static_cast<float>(colours[i][c])) * (texels[t].v[c] - static_cast<float>(colours[i][c]));
            if (d < least) least = d, line.index[t] = static_cast<uint8_t>(i);
        }
        line.error += least;
    }
}

// The best line through some texels: along the direction in which they differ most, then moved twice to fit what they chose on it.
Line fit(const Shape &s, const Texel *texels, uint32_t mask) {
    float middle[4] = {}, spread[4][4] = {}, count = 0;
    for (int t = 0; t < 16; t++) if (mask >> t & 1) {
        for (int c = 0; c < s.channels; c++) middle[c] += texels[t].v[c];
        count += 1;
    }
    for (float &m : middle) m /= count;
    for (int t = 0; t < 16; t++) if (mask >> t & 1)
        for (int a = 0; a < s.channels; a++) for (int b = 0; b < s.channels; b++) spread[a][b] += (texels[t].v[a] - middle[a]) * (texels[t].v[b] - middle[b]);
    float axis[4] = {};
    int widest = 0;
    for (int c = 1; c < s.channels; c++) if (spread[c][c] > spread[widest][widest]) widest = c;
    for (int c = 0; c < s.channels; c++) axis[c] = spread[widest][c];
    for (int turn = 0; turn < 6; turn++) {
        float next[4] = {}, most = 0;
        for (int a = 0; a < s.channels; a++) for (int b = 0; b < s.channels; b++) next[a] += spread[a][b] * axis[b];
        for (float n : next) most = std::max(most, std::fabs(n));
        if (most <= 0) break;
        for (int c = 0; c < 4; c++) axis[c] = next[c] / most;
    }
    float length = 0, low = 1e30f, high = -1e30f;
    for (float a : axis) length += a * a;
    for (int t = 0; t < 16; t++) if (mask >> t & 1) {
        float along = 0;
        for (int c = 0; c < s.channels; c++) along += (texels[t].v[c] - middle[c]) * axis[c];
        low = std::min(low, along), high = std::max(high, along);
    }
    float ends[2][4] = {};
    for (int c = 0; c < s.channels; c++) {
        ends[0][c] = std::min(std::max(middle[c] + (length > 0 ? axis[c] * low / length : 0), 0.0f), 255.0f);
        ends[1][c] = std::min(std::max(middle[c] + (length > 0 ? axis[c] * high / length : 0), 0.0f), 255.0f);
    }
    Line best;
    for (int turn = 0; turn < 3; turn++) {
        Line now = {};
        store(s, ends, now);
        paint(s, texels, mask, now);
        if (now.error >= best.error) break;
        best = now;
        if (now.error <= 0 || turn == 2) break;
        float aa = 0, ab = 0, bb = 0, ax[4] = {}, bx[4] = {};           // the ends that suit these indices best: least squares
        for (int t = 0; t < 16; t++) if (mask >> t & 1) {
            const float b = static_cast<float>(s.weights[now.index[t]]) / 64, a = 1 - b;
            aa += a * a, ab += a * b, bb += b * b;
            for (int c = 0; c < s.channels; c++) ax[c] += a * texels[t].v[c], bx[c] += b * texels[t].v[c];
        }
        const float whole = aa * bb - ab * ab;
        if (whole < 1e-4f) break;
        for (int c = 0; c < s.channels; c++) {
            ends[0][c] = std::min(std::max((ax[c] * bb - bx[c] * ab) / whole, 0.0f), 255.0f);
            ends[1][c] = std::min(std::max((bx[c] * aa - ax[c] * ab) / whole, 0.0f), 255.0f);
        }
    }
    return best;
}

// The index of the first texel of a line is stored without its highest bit, so it has to be in the lower half: else the line is turned round.
void turn_round(const Shape &s, uint32_t mask, uint32_t first, Line &line) {
    if (line.index[first] < s.steps / 2) return;
    std::swap(line.ends[0], line.ends[1]);
    std::swap(line.last[0], line.last[1]);
    for (uint32_t t = 0; t < 16; t++) if (mask >> t & 1) line.index[t] = static_cast<uint8_t>(s.steps - 1 - line.index[t]);
}

// What is left when each part is one line: the spread that lies beside its longest direction. Without square roots, so only an estimate.
float beside(const float sums[10], float count) {
    if (count < 1) return 0;
    const float n = 1 / count;
    const float xx = sums[4] - sums[0] * sums[0] * n, yy = sums[5] - sums[1] * sums[1] * n, zz = sums[6] - sums[2] * sums[2] * n;
    const float xy = sums[7] - sums[0] * sums[1] * n, xz = sums[8] - sums[0] * sums[2] * n, yz = sums[9] - sums[1] * sums[2] * n;
    float a = xx, b = xy, c = xz;                                      // the row of the channel that differs most
    if (yy > xx && yy >= zz) a = xy, b = yy, c = yz;
    else if (zz > xx) a = xz, b = yz, c = zz;
    for (int turn = 0; turn < 2; turn++) {
        const float x = xx * a + xy * b + xz * c, y = xy * a + yy * b + yz * c, z = xz * a + yz * b + zz * c;
        const float most = std::max(std::max(std::fabs(x), std::fabs(y)), std::fabs(z));
        if (most <= 0) return 0;
        a = x / most, b = y / most, c = z / most;
    }
    const float length = a * a + b * b + c * c;
    const float along = (a * (xx * a + xy * b + xz * c) + b * (xy * a + yy * b + yz * c) + c * (xz * a + yz * b + zz * c)) / length;
    return std::max(xx + yy + zz - along, 0.0f);
}

float block(const Texel *texels, uint8_t out[16]) {
    std::memset(out, 0, 16);
    Line one = fit(ONE, texels, 0xFFFF);
    bool solid = true;
    for (int t = 0; t < 16; t++) solid &= texels[t].v[3] >= 255;
    if (solid && one.error > 32) {                  // of all 48 numbers together: under it nobody sees that two lines are nearer
        float all[10] = {}, each[16][10];
        for (int t = 0; t < 16; t++) {
            const float x = texels[t].v[0], y = texels[t].v[1], z = texels[t].v[2];
            const float now[10] = {x, y, z, 1, x * x, y * y, z * z, x * y, x * z, y * z};
            for (int i = 0; i < 10; i++) each[t][i] = now[i], all[i] += now[i];
        }
        constexpr int TRIED = 2;                                        // four are twice the time for a tenth of a decibel
        float least[TRIED] = {1e30f, 1e30f};
        int which[TRIED] = {};
        for (int p = 0; p < 64; p++) {
            float second[10] = {}, first[10];
            for (int t = 0; t < 16; t++) if (PARTS[p] >> t & 1) for (int i = 0; i < 10; i++) second[i] += each[t][i];
            for (int i = 0; i < 10; i++) first[i] = all[i] - second[i];
            float now = beside(first, first[3]) + beside(second, second[3]);
            int part = p;
            for (int i = 0; i < TRIED; i++) if (now < least[i]) std::swap(now, least[i]), std::swap(part, which[i]);
        }
        Line best[2];
        int chosen = -1;
        float error = one.error;
        for (int part : which) {
            const uint32_t mask = PARTS[part];
            Line a = fit(TWO, texels, ~mask & 0xFFFF), b = fit(TWO, texels, mask);
            if (a.error + b.error >= error) continue;
            error = a.error + b.error, chosen = part, best[0] = a, best[1] = b;
        }
        if (chosen >= 0) {
            const uint32_t mask = PARTS[chosen];
            turn_round(TWO, ~mask & 0xFFFF, 0, best[0]);
            turn_round(TWO, mask, LAST[chosen], best[1]);
            Bits bits{out};
            bits.put(1 << 1, 2);
            bits.put(static_cast<uint32_t>(chosen), 6);
            for (int c = 0; c < 3; c++) for (const Line &line : best) for (const uint8_t *end : line.ends) bits.put(end[c], 6);
            for (const Line &line : best) bits.put(line.last[0], 1);
            for (uint32_t t = 0; t < 16; t++) bits.put(best[mask >> t & 1].index[t], t == 0 || t == LAST[chosen] ? 2 : 3);
            return error;
        }
    }
    turn_round(ONE, 0xFFFF, 0, one);
    Bits bits{out};
    bits.put(1 << 6, 7);
    for (int c = 0; c < 4; c++) for (const uint8_t *end : one.ends) bits.put(end[c], 7);
    for (uint8_t last : one.last) bits.put(last, 1);
    for (uint32_t t = 0; t < 16; t++) bits.put(one.index[t], t == 0 ? 3 : 4);
    return one.error;
}

double curve(double v) { return v <= 0.04045 ? v / 12.92 : std::pow((v + 0.055) / 1.055, 2.4); }

struct Light {                  // sRGB to 16 bits of light and back, the same on every system: rounded once, then only whole numbers
    uint32_t of[256];
    Light() { for (int i = 0; i < 256; i++) of[i] = static_cast<uint32_t>(curve(i / 255.0) * 65535 + 0.5); }
    uint8_t back(uint32_t light) const {
        const uint32_t *above = std::lower_bound(of, of + 256, light);
        if (above == of) return 0;
        if (above == of + 256) return 255;
        return static_cast<uint8_t>(light - above[-1] < above[0] - light ? above - of - 1 : above - of);
    }
};

}   // namespace

// The next smaller level: four texels as light. All of it is multiplied by alpha already.
static Bytes smaller(const Light &light, const Bytes &from, uint32_t w, uint32_t h) {
    const uint32_t to_w = std::max(w / 2, 1u), to_h = std::max(h / 2, 1u);
    Bytes out(static_cast<size_t>(to_w) * to_h * 4);
    for (uint32_t y = 0; y < to_h; y++)
        for (uint32_t x = 0; x < to_w; x++) {
            uint32_t sum[4] = {};
            for (uint32_t k = 0; k < 4; k++) {
                const uint8_t *t = &from[(static_cast<size_t>(std::min(y * 2 + k / 2, h - 1)) * w + std::min(x * 2 + (k & 1), w - 1)) * 4];
                for (int c = 0; c < 3; c++) sum[c] += light.of[t[c]];
                sum[3] += t[3];
            }
            uint8_t *t = &out[(static_cast<size_t>(y) * to_w + x) * 4];
            for (int c = 0; c < 3; c++) t[c] = light.back((sum[c] + 2) / 4);
            t[3] = static_cast<uint8_t>((sum[3] + 2) / 4);
        }
    return out;
}

Bytes pack_picture(const Bytes &rgba, uint32_t w, uint32_t h, bool cut_out, double *noise) {
    static const Light light;
    Bytes now = rgba, out(packed_bytes(w, h));
    for (size_t i = 0; i < now.size(); i += 4) {
        const uint32_t a = cut_out ? now[i + 3] : 255;
        if (a < 255) for (size_t c = 0; c < 3; c++) now[i + c] = light.back((light.of[now[i + c]] * a + 127) / 255);
        if (!cut_out) now[i + 3] = 255;
    }
    uint8_t *to = out.data();
    for (uint32_t level = packed_levels(w, h), first = level; level > 0; level--) {
        const uint32_t across = (w + 3) / 4, down = (h + 3) / 4, workers = std::min(std::max(std::thread::hardware_concurrency(), 1u), std::min(down / 8 + 1, 16u));
        std::vector<double> errors(down);                               // a row each, so that the sum does not depend on who was first
        const auto rows = [&](uint32_t first_row) {
            for (uint32_t row = first_row; row < down; row += workers)
                for (uint32_t column = 0; column < across; column++) {
                    Texel texels[16];
                    for (uint32_t t = 0; t < 16; t++) {
                        const uint8_t *from = &now[(static_cast<size_t>(std::min(row * 4 + t / 4, h - 1)) * w + std::min(column * 4 + t % 4, w - 1)) * 4];
                        for (int c = 0; c < 4; c++) texels[t].v[c] = from[c];
                    }
                    errors[row] += block(texels, to + (static_cast<size_t>(row) * across + column) * 16);
                }
        };
        std::vector<std::thread> others;
        for (uint32_t i = 1; i < workers; i++) others.emplace_back(rows, i);
        rows(0);
        for (std::thread &one : others) one.join();
        to += static_cast<size_t>(across) * down * 16;
        double error = 0;
        for (double row : errors) error += row;
        if (level == first && noise) *noise = error / (static_cast<double>((w + 3) / 4) * ((h + 3) / 4) * 16 * (cut_out ? 4 : 3));
        if (level > 1) now = smaller(light, now, w, h);
        w = std::max(w / 2, 1u), h = std::max(h / 2, 1u);
    }
    return out;
}
