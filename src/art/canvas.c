// Shapes made of whole pixels. Only + - * / and square roots, so every computer draws the same picture.
#include "art/art.h"
#include <math.h>
#include <stdio.h>
#include <string.h>

// ---- colours ----
void art_palette_clear(ArtPalette *p) { memset(p, 0, sizeof *p); p->count = 1; }

static int hex_of(char c) { return c >= '0' && c <= '9' ? c - '0' : c >= 'a' && c <= 'f' ? c - 'a' + 10 : c >= 'A' && c <= 'F' ? c - 'A' + 10 : -1; }

bool art_palette_add(ArtPalette *p, const char *name, size_t name_bytes, const char *colors, size_t bytes, char why[ART_WHY]) {
    if (!p->count) p->count = 1;
    if (name_bytes >= ART_NAME) { snprintf(why, ART_WHY, "the name of a ramp has at most %d letters", ART_NAME - 1); return false; }
    for (size_t i = 0; i < name_bytes; i++) {
        const char c = name[i];
        if (!((c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || c == '_')) { snprintf(why, ART_WHY, "%.*s: the name of a ramp has letters only, for a number behind it is a step: skin2", (int)name_bytes, name); return false; }
    }
    if (art_palette_find(p, name, name_bytes) >= 0) { snprintf(why, ART_WHY, "there are two ramps called %.*s", (int)name_bytes, name); return false; }
    if (p->ramp_count == ART_RAMPS) { snprintf(why, ART_WHY, "there are more than %d ramps", ART_RAMPS); return false; }
    ArtRamp *r = &p->ramps[p->ramp_count];
    memcpy(r->name, name, name_bytes);
    r->name[name_bytes] = 0;
    r->first = (uint8_t)p->count;
    r->count = 0;
    for (const char *at = colors, *end = colors + bytes; at < end;) {
        if (*at == ' ' || *at == '\t' || *at == ',' || *at == '#' || *at == '\n' || *at == '\r') { at++; continue; }
        uint32_t value = 0, n = 0;
        while (at + n < end && hex_of(at[n]) >= 0) value = value << 4 | (uint32_t)hex_of(at[n]), n++;
        if (n != 6 || (at + n < end && !strchr(" \t,#\n\r", at[n]))) {
            snprintf(why, ART_WHY, "%.*s: a colour is written #rrggbb, such as #b13e53", (int)(end - at < 24 ? end - at : 24), at);
            return false;
        }
        if (p->count == ART_COLORS) { snprintf(why, ART_WHY, "there are more than %d colours", ART_COLORS - 1); return false; }
        p->rgba[p->count] = (value >> 16 & 0xFF) | (value & 0xFF00) | (value & 0xFF) << 16 | 0xFF000000u;
        p->ramp[p->count++] = (uint8_t)p->ramp_count;
        r->count++;
        at += n;
    }
    if (!r->count) { snprintf(why, ART_WHY, "the ramp %.*s has no colours", (int)name_bytes, name); return false; }
    p->ramp_count++;
    return true;
}

int32_t art_palette_find(const ArtPalette *p, const char *name, size_t bytes) {
    for (uint32_t i = 0; i < p->ramp_count; i++)
        if (strlen(p->ramps[i].name) == bytes && memcmp(p->ramps[i].name, name, bytes) == 0) return (int32_t)i;
    return -1;
}

uint32_t art_palette_exact(const ArtPalette *p, uint32_t rgba) {
    for (uint32_t i = 1; i < p->count; i++) if (((p->rgba[i] ^ rgba) & 0xFFFFFF) == 0) return i;
    return 0;
}

// Oklab (Bjoern Ottosson, 2020): distances in it are about what an eye sees. Roots by Newton, light by a polynomial, so no system has its own result.
static float light_of(uint32_t byte) { const float c = (float)byte / 255; return c * (c * (c * 0.305306011f + 0.682171111f) + 0.012522878f); }
static float root3(float x) {
    if (!(x > 1e-9f)) return 0;
    float y = 1;
    for (int i = 0; i < 24; i++) y = (2 * y + x / (y * y)) / 3;
    return y;
}
static void lab_of(uint32_t rgba, float lab[3]) {
    const float r = light_of(rgba & 0xFF), g = light_of(rgba >> 8 & 0xFF), b = light_of(rgba >> 16 & 0xFF);
    const float l = root3(0.4122214708f * r + 0.5363325363f * g + 0.0514459929f * b), m = root3(0.2119034982f * r + 0.6806995451f * g + 0.1073969566f * b),
                s = root3(0.0883024619f * r + 0.2817188376f * g + 0.6299787005f * b);
    lab[0] = 0.2104542553f * l + 0.7936177850f * m - 0.0040720468f * s;
    lab[1] = 1.9779984951f * l - 2.4285922050f * m + 0.4505937099f * s;
    lab[2] = 0.0259040371f * l + 0.7827717662f * m - 0.8086757660f * s;
}
static float apart(const float a[3], const float b[3], float brightness) {
    const float l = (a[0] - b[0]) * brightness, x = a[1] - b[1], y = a[2] - b[2];
    return sqrtf(l * l + x * x + y * y);
}
float art_distance(uint32_t a, uint32_t b) {
    float x[3], y[3];
    lab_of(a, x), lab_of(b, y);
    return apart(x, y, 1);
}
uint32_t art_nearest_ramp(const ArtPalette *p, uint32_t rgba) {
    float lab[3], best = 1e9f;
    uint32_t found = 0;
    lab_of(rgba, lab);
    for (uint32_t i = 1; i < p->count; i++) {              // the kind of colour matters more than how bright it is: that is what the ramp is for
        float other[3];
        lab_of(p->rgba[i], other);
        const float d = apart(lab, other, 0.6f);
        if (d < best) best = d, found = p->ramp[i];
    }
    return found;
}

void art_smooth(uint8_t *px, uint32_t w, uint32_t h, const ArtPalette *p, uint32_t *rgba, uint32_t pitch) {
    for (uint32_t y = 0; y < h; y++) for (uint32_t x = 0; x < w; x++) rgba[(size_t)y * pitch + x] = p->rgba[px[(size_t)y * w + x]];
}

// ---- the canvas ----
void art_canvas_start(ArtCanvas *c, const ArtPalette *p, uint32_t w, uint32_t h, uint8_t *px, float anchor_x, float anchor_y, const float light[3]) {
    *c = (ArtCanvas){.palette = p, .w = w, .h = h, .px = px, .to = {1, 0, anchor_x, 0, 1, anchor_y}, .from = {1, 0, -anchor_x, 0, 1, -anchor_y}};
    const float n = sqrtf(light[0] * light[0] + light[1] * light[1] + light[2] * light[2]);
    for (int i = 0; i < 3; i++) c->light[i] = n > 1e-6f ? light[i] / n : i == 2;
    memset(px, 0, (size_t)w * h);
}

static void multiply(const float a[6], const float b[6], float out[6]) {
    const float r[6] = {a[0] * b[0] + a[1] * b[3], a[0] * b[1] + a[1] * b[4], a[0] * b[2] + a[1] * b[5] + a[2],
                        a[3] * b[0] + a[4] * b[3], a[3] * b[1] + a[4] * b[4], a[3] * b[2] + a[4] * b[5] + a[5]};
    memcpy(out, r, sizeof r);
}
bool art_canvas_move(ArtCanvas *c, float x, float y, float degrees, float scale_x, float scale_y) {
    if (!(fabsf(scale_x) > 1e-4f && fabsf(scale_y) > 1e-4f && fabsf(scale_x) < 1e4f && fabsf(scale_y) < 1e4f)) return false;
    const float radians = degrees * 0.017453292f, s = eng_sinf(radians), k = eng_cosf(radians);
    const float there[6] = {k * scale_x, -s * scale_y, x, s * scale_x, k * scale_y, y};
    const float back[6] = {k / scale_x, s / scale_x, -(k * x + s * y) / scale_x, -s / scale_y, k / scale_y, (s * x - k * y) / scale_y};
    multiply(c->to, there, c->to);
    multiply(back, c->from, c->from);
    return true;
}

// Only what is near counts as spilled: somebody who draws a sky larger than the picture means it.
void art_put(ArtCanvas *c, int32_t x, int32_t y, uint8_t color) {
    if (x >= 0 && y >= 0 && x < (int32_t)c->w && y < (int32_t)c->h) { c->px[(size_t)y * c->w + (size_t)x] = color; return; }
    if (color) c->spilled[x < 0 ? 0 : x >= (int32_t)c->w ? 1 : y < 0 ? 2 : 3]++;
}
static void on_canvas(const ArtCanvas *c, float x, float y, float *cx, float *cy) {
    *cx = c->to[0] * x + c->to[1] * y + c->to[2];
    *cy = c->to[3] * x + c->to[4] * y + c->to[5];
}
static int32_t whole(float v) { return v > -30000 && v < 30000 ? (int32_t)floorf(v) : v > 0 ? 30000 : -30000; }
void art_dot(ArtCanvas *c, float x, float y, uint8_t color) {
    float cx, cy;
    on_canvas(c, x, y, &cx, &cy);
    art_put(c, whole(cx), whole(cy), color);
}

void art_line(ArtCanvas *c, float x1, float y1, float x2, float y2, uint8_t color) {
    float ax, ay, bx, by;
    on_canvas(c, x1, y1, &ax, &ay), on_canvas(c, x2, y2, &bx, &by);
    int32_t x = whole(ax), y = whole(ay);
    const int32_t to_x = whole(bx), to_y = whole(by), dx = to_x > x ? to_x - x : x - to_x, dy = to_y > y ? to_y - y : y - to_y;
    const int32_t step_x = to_x > x ? 1 : -1, step_y = to_y > y ? 1 : -1;
    for (int32_t off = dx - dy, n = dx > dy ? dx : dy; ; n--) {
        art_put(c, x, y, color);
        if (n <= 0) return;
        const int32_t twice = 2 * off;
        if (twice > -dy) off -= dy, x += step_x;           // both at once is a diagonal step, so no pixel ever makes a corner
        if (twice < dx) off += dx, y += step_y;
    }
}

static float pattern(int32_t x, int32_t y) {               // 4 by 4 thresholds that spread evenly (Bayer, 1973)
    static const uint8_t ORDER[16] = {0, 8, 2, 10, 12, 4, 14, 6, 3, 11, 1, 9, 15, 7, 13, 5};
    return ((float)ORDER[(y & 3) * 4 + (x & 3)] + 0.5f) / 16;
}
uint8_t art_step(const ArtCanvas *c, uint32_t ramp, float tone, int32_t x, int32_t y) {
    const ArtRamp *r = &c->palette->ramps[ramp];
    if (!(tone > 0)) tone = 0;
    if (tone > 1) tone = 1;
    float at = tone * (float)r->count;
    if (c->dither) at = tone * (float)(r->count - 1) + pattern(x, y);
    int32_t step = (int32_t)at;
    if (step >= r->count) step = r->count - 1;
    return (uint8_t)(r->first + step);
}

// Is this place in the shape? And which way its surface looks there, as if it were round.
static bool inside(const ArtShape *s, float x, float y, float n[3]) {
    const float *a = s->a;
    n[0] = n[1] = 0, n[2] = 1;
    switch (s->kind) {
    case ART_BOX: {
        const float px = x - a[0], py = y - a[1];
        if (px < 0 || py < 0 || px >= a[2] || py >= a[3]) return false;
        const float edge = fminf(fminf(a[2], a[3]) * 0.25f, 2), right = a[2] - px, low = a[3] - py;      // bevelled, so that a wall has a bright and a dark side
        if (px < edge) n[0] = -0.7f; else if (right < edge) n[0] = 0.7f;
        if (py < edge) n[1] = -0.7f; else if (low < edge) n[1] = 0.7f;
        break;
    }
    case ART_OVAL: {
        if (!(a[2] > 0 && a[3] > 0)) return false;
        n[0] = (x - a[0]) / a[2], n[1] = (y - a[1]) / a[3];
        const float d = n[0] * n[0] + n[1] * n[1];
        if (d > 1) return false;
        n[2] = sqrtf(1 - d);
        break;
    }
    case ART_RING: {
        if (!(a[2] > 0 && a[3] > 0)) return false;
        const float ox = (x - a[0]) / a[2], oy = (y - a[1]) / a[3], in_x = a[2] - a[4], in_y = a[3] - a[4];
        if (ox * ox + oy * oy > 1) return false;
        if (in_x > 0 && in_y > 0) {
            const float ix = (x - a[0]) / in_x, iy = (y - a[1]) / in_y;
            if (ix * ix + iy * iy <= 1) return false;
        }
        n[0] = ox, n[1] = oy, n[2] = 0.5f;
        break;
    }
    case ART_LIMB: {
        const float dx = a[2] - a[0], dy = a[3] - a[1], long2 = dx * dx + dy * dy;
        float t = long2 > 1e-9f ? ((x - a[0]) * dx + (y - a[1]) * dy) / long2 : 0;
        t = t < 0 ? 0 : t > 1 ? 1 : t;
        const float r = a[4] + (a[5] - a[4]) * t, ox = x - (a[0] + dx * t), oy = y - (a[1] + dy * t), d = ox * ox + oy * oy;
        if (!(r > 0) || d > r * r) return false;
        n[0] = ox / r, n[1] = oy / r, n[2] = sqrtf(1 - d / (r * r));
        break;
    }
    case ART_AREA: {
        bool in = false;
        float top = 1e9f, low = -1e9f;
        for (uint32_t i = 0, k = s->count - 1; i < s->count; k = i++) {
            const float ax = s->points[i * 2], ay = s->points[i * 2 + 1], bx = s->points[k * 2], by = s->points[k * 2 + 1];
            if ((ay > y) != (by > y) && x < (bx - ax) * (y - ay) / (by - ay) + ax) in = !in;
            top = fminf(top, ay), low = fmaxf(low, ay);
        }
        if (!in) return false;
        n[1] = low > top ? (y - top) / (low - top) * 1.4f - 0.7f : 0;
        break;
    }
    }
    return true;
}

static void box_of(const ArtShape *s, float low[2], float high[2]) {
    const float *a = s->a;
    low[0] = low[1] = 1e9f, high[0] = high[1] = -1e9f;
    switch (s->kind) {
    case ART_BOX: low[0] = a[0], low[1] = a[1], high[0] = a[0] + a[2], high[1] = a[1] + a[3]; break;
    case ART_OVAL: case ART_RING: low[0] = a[0] - a[2], low[1] = a[1] - a[3], high[0] = a[0] + a[2], high[1] = a[1] + a[3]; break;
    case ART_LIMB: {
        const float r = fmaxf(a[4], a[5]);
        low[0] = fminf(a[0], a[2]) - r, low[1] = fminf(a[1], a[3]) - r, high[0] = fmaxf(a[0], a[2]) + r, high[1] = fmaxf(a[1], a[3]) + r;
        break;
    }
    case ART_AREA:
        for (uint32_t i = 0; i < s->count; i++) for (int k = 0; k < 2; k++) low[k] = fminf(low[k], s->points[i * 2 + (uint32_t)k]), high[k] = fmaxf(high[k], s->points[i * 2 + (uint32_t)k]);
        break;
    }
}

enum { NEAR_EDGE = 24 };                                   // so far outside of the picture what does not fit is still counted
void art_shape(ArtCanvas *c, const ArtShape *s, ArtInk ink) {
    float low[2], high[2], left = 1e9f, top = 1e9f, right = -1e9f, bottom = -1e9f;
    box_of(s, low, high);
    for (int i = 0; i < 4; i++) {
        float x, y;
        on_canvas(c, i & 1 ? high[0] : low[0], i & 2 ? high[1] : low[1], &x, &y);
        left = fminf(left, x), right = fmaxf(right, x), top = fminf(top, y), bottom = fmaxf(bottom, y);
    }
    const int32_t x0 = whole(fmaxf(left, -NEAR_EDGE)), y0 = whole(fmaxf(top, -NEAR_EDGE)), x1 = whole(fminf(right, (float)c->w + NEAR_EDGE)), y1 = whole(fminf(bottom, (float)c->h + NEAR_EDGE));
    // How the light falls on something that is turned with the shape. A mirrored one is lit from the same side of the picture.
    const float len_x = sqrtf(c->to[0] * c->to[0] + c->to[3] * c->to[3]), len_y = sqrtf(c->to[1] * c->to[1] + c->to[4] * c->to[4]);
    for (int32_t y = y0; y <= y1; y++)
        for (int32_t x = x0; x <= x1; x++) {
            const float px = (float)x + 0.5f, py = (float)y + 0.5f;
            float n[3];
            if (!inside(s, c->from[0] * px + c->from[1] * py + c->from[2], c->from[3] * px + c->from[4] * py + c->from[5], n)) continue;
            uint8_t color = ink.color;
            if (ink.ramp >= 0) {
                const float nx = c->to[0] / len_x * n[0] + c->to[1] / len_y * n[1], ny = c->to[3] / len_x * n[0] + c->to[4] / len_y * n[1];
                const float size = sqrtf(nx * nx + ny * ny + n[2] * n[2]);
                color = art_step(c, (uint32_t)ink.ramp, 0.5f + 0.5f * (nx * c->light[0] + ny * c->light[1] + n[2] * c->light[2]) / size, x, y);
            }
            art_put(c, x, y, color);
        }
}

static uint8_t along(const ArtPalette *p, uint8_t color, int32_t steps) {
    const ArtRamp *r = &p->ramps[p->ramp[color]];
    int32_t at = color - r->first + steps;
    at = at < 0 ? 0 : at >= r->count ? r->count - 1 : at;
    return (uint8_t)(r->first + at);
}
void art_tone(ArtCanvas *c, float x, float y, float radius, float steps) {
    float cx, cy;
    on_canvas(c, x, y, &cx, &cy);
    radius *= sqrtf(fabsf(c->to[0] * c->to[4] - c->to[1] * c->to[3]));
    if (!(radius > 0) || !(steps > -300 && steps < 300)) return;
    for (int32_t py = whole(fmaxf(cy - radius, 0)); py <= whole(fminf(cy + radius, (float)c->h - 1)); py++)
        for (int32_t px = whole(fmaxf(cx - radius, 0)); px <= whole(fminf(cx + radius, (float)c->w - 1)); px++) {
            uint8_t *at = &c->px[(size_t)py * c->w + (size_t)px];
            const float dx = (float)px + 0.5f - cx, dy = (float)py + 0.5f - cy, d = 1 - sqrtf(dx * dx + dy * dy) / radius;
            if (*at && d > 0) *at = along(c->palette, *at, (int32_t)floorf(steps * d + (c->dither ? pattern(px, py) : 0.5f)));
        }
}

static uint8_t at(const ArtCanvas *c, int32_t x, int32_t y) { return x < 0 || y < 0 || x >= (int32_t)c->w || y >= (int32_t)c->h ? 0 : c->px[(size_t)y * c->w + (size_t)x]; }
static const int8_t AROUND[8][2] = {{0, 1}, {0, -1}, {-1, 0}, {1, 0}, {-1, 1}, {1, 1}, {-1, -1}, {1, -1}};     // the first four touch with a side

void art_outline(ArtCanvas *c, uint8_t color) {
    enum { NEW = 0 };
    static uint8_t line[ART_SIDE * ART_SIDE];              // apart, or the line would get a line
    for (int32_t y = 0; y < (int32_t)c->h; y++)
        for (int32_t x = 0; x < (int32_t)c->w; x++) {
            uint8_t *to = &line[(size_t)y * c->w + (size_t)x];
            *to = NEW;
            if (at(c, x, y)) continue;
            for (int i = 0; i < 4 && !*to; i++) {
                const uint8_t beside = at(c, x + AROUND[i][0], y + AROUND[i][1]);
                if (beside) *to = color ? color : c->palette->ramps[c->palette->ramp[beside]].first;
            }
        }
    for (int32_t y = 0; y < (int32_t)c->h; y++) {          // no room for a line at the edge of the picture
        c->spilled[0] += at(c, 0, y) != 0;
        c->spilled[1] += at(c, (int32_t)c->w - 1, y) != 0;
    }
    for (int32_t x = 0; x < (int32_t)c->w; x++) c->spilled[2] += at(c, x, 0) != 0;     // below there is the ground, as a rule
    for (size_t i = 0; i < (size_t)c->w * c->h; i++) if (line[i] != NEW) c->px[i] = line[i];
}

uint32_t art_clean(ArtCanvas *c, const uint8_t *keep) {
    uint32_t changed = 0;
    for (int32_t y = 0; y < (int32_t)c->h; y++)
        for (int32_t x = 0; x < (int32_t)c->w; x++) {
            const uint8_t here = at(c, x, y);
            if (!here || (keep && keep[here])) continue;
            uint8_t seen[8];
            uint32_t same = 0, filled = 0, best = 0, votes = 0;
            for (int i = 0; i < 8; i++) {
                seen[i] = at(c, x + AROUND[i][0], y + AROUND[i][1]);
                same += seen[i] == here, filled += i < 4 && seen[i];
            }
            if (same) continue;
            for (int i = 0; i < 8; i++) {
                uint32_t n = 0;
                for (int k = 0; k < 8; k++) n += seen[k] && seen[k] == seen[i];
                if (n > votes) votes = n, best = seen[i];
            }
            c->px[(size_t)y * c->w + (size_t)x] = filled ? (uint8_t)best : 0;
            changed++;
        }
    return changed;
}
