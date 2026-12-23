// Measures the shipping font against exact coverage: ./check text. The method is that of engine-reference-kit/text/coverage_test.cpp,
// but it reads the cooked font and goes through text_layout and text_draw, for every character in it.
//
//   font_check <font.ttf> <cooked font>
#define _Static_assert static_assert   // the engine's headers are C
extern "C" {
#include "assets/assets.h"
#include "text/font_blob.h"
#include "text/text.h"
}

#include <algorithm>
#include <atomic>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <thread>
#include <vector>

#define STBTT_STATIC
#define STB_TRUETYPE_IMPLEMENTATION
#include "stb/stb_truetype.h"

using Bytes = std::vector<uint8_t>;
static Bytes read_file(const char *path) {
    Bytes bytes;
    if (FILE *f = std::fopen(path, "rb")) {
        uint8_t block[65536];
        for (size_t n; (n = std::fread(block, 1, sizeof block, f)) > 0;) bytes.insert(bytes.end(), block, block + n);
        std::fclose(f);
    }
    return bytes;
}

// ---- what the shader does with one instance ----
static float clamp01(float v) { return v > 0 ? (v < 1 ? v : 1) : 0; }

static float msdf_coverage(const DrawSources &src, const Inst &inst, float u, float v, float px_per_unit) {
    float x = u - 0.5f, y = v - 0.5f, fx = x - std::floor(x), fy = y - std::floor(y), s[3];
    int x0 = int(std::floor(x)), y0 = int(std::floor(y));
    auto texel = [&](int tx, int ty, int c) {
        tx = std::clamp(tx, 0, int(src.msdf_w) - 1), ty = std::clamp(ty, 0, int(src.msdf_h) - 1);
        return float(src.glyph_msdf[(size_t(ty) * src.msdf_w + size_t(tx)) * 4 + size_t(c)]) / 255;
    };
    for (int c = 0; c < 3; c++)
        s[c] = (texel(x0, y0, c) * (1 - fx) + texel(x0 + 1, y0, c) * fx) * (1 - fy) + (texel(x0, y0 + 1, c) * (1 - fx) + texel(x0 + 1, y0 + 1, c) * fx) * fy;
    float median = std::max(std::min(s[0], s[1]), std::min(std::max(s[0], s[1]), s[2]));
    return clamp01(std::max(inst.param * px_per_unit, 1.0f) * (median - 0.5f) + 0.5f);
}

static float coverage(const DrawSources &src, const Inst &inst, float x, float y, float px_per_unit) {
    float grow = 0.5f / px_per_unit;                      // the vertex shader adds half a pixel on every side
    if (x < inst.x - grow || y < inst.y - grow || x > inst.x + inst.w + grow || y > inst.y + inst.h + grow) return 0;
    if (inst.kind == K_OUTLINE) return text_outline_coverage(&src, inst.uv, (x - inst.x) / inst.param, (y - inst.y) / inst.param, px_per_unit * inst.param);
    float u = float(inst.uv[0]) + (x - inst.x) / inst.w * float(inst.uv[2] - inst.uv[0]);
    float v = float(inst.uv[1]) + (y - inst.y) / inst.h * float(inst.uv[3] - inst.uv[1]);
    return msdf_coverage(src, inst, u, v, px_per_unit);
}

// ---- the measurement ----
struct Result {
    double error = 0;
    long edges = 0, wrong = 0;
    void add(const Result &r) { error += r.error, edges += r.edges, wrong += r.wrong; }
    double percent() const { return edges ? 100.0 * double(wrong) / double(edges) : 0; }
};
struct Shape {
    uint32_t codepoint;
    stbtt_vertex *vertices;
    int count;
    Inst field, outline;                                  // drawn at 1000 units per em with the pen at (0, 0)
};

static void to_utf8(uint32_t c, char *out) {
    if (c < 0x80) *out++ = char(c);
    else if (c < 0x800) *out++ = char(0xC0 | c >> 6), *out++ = char(0x80 | (c & 63));
    else *out++ = char(0xE0 | c >> 12), *out++ = char(0x80 | (c >> 6 & 63)), *out++ = char(0x80 | (c & 63));
    *out = 0;
}

// Compares one glyph at one size with stb_truetype's exact areas. An edge pixel is one that is neither empty nor full,
// or that is off by more than 0.02; a wrong one is off by more than 0.25.
static void measure(const stbtt_fontinfo &font, const DrawSources &src, const Shape &s, int px_per_em, Result &field, Result &outline) {
    float scale = stbtt_ScaleForMappingEmToPixels(&font, float(px_per_em)), px_per_unit = float(px_per_em) / 1000;
    int x0, y0, x1, y1;
    float left = std::min(s.outline.x, s.field.x) * px_per_unit, top = std::min(s.outline.y, s.field.y) * px_per_unit;
    float right = std::max(s.outline.x + s.outline.w, s.field.x + s.field.w) * px_per_unit, bottom = std::max(s.outline.y + s.outline.h, s.field.y + s.field.h) * px_per_unit;
    x0 = int(std::floor(left)) - 1, y0 = int(std::floor(top)) - 1, x1 = int(std::ceil(right)) + 1, y1 = int(std::ceil(bottom)) + 1;
    int w = x1 - x0, h = y1 - y0;
    std::vector<unsigned char> truth(size_t(w) * size_t(h));
    stbtt__bitmap target = {w, h, w, truth.data()};
    stbtt_Rasterize(&target, 0.01f, s.vertices, s.count, scale, scale, 0, 0, x0, y0, 1, nullptr);
    for (int y = 0; y < h; y++)
        for (int x = 0; x < w; x++) {
            float want = float(truth[size_t(y) * size_t(w) + size_t(x)]) / 255;
            float px = (float(x0 + x) + 0.5f) / px_per_unit, py = (float(y0 + y) + 0.5f) / px_per_unit;
            for (const Inst *inst : {&s.field, &s.outline}) {
                if (inst == &s.field && px_per_em > TEXT_MSDF_UP_TO) continue;
                float off = std::fabs(coverage(src, *inst, px, py, px_per_unit) - want);
                if (!(want > 0 && want < 1) && off <= 0.02f) continue;
                Result &r = inst == &s.field ? field : outline;
                r.edges++;
                r.error += off;
                r.wrong += off > 0.25f;
            }
        }
}

static int check_coverage(const Bytes &ttf, const Bytes &blob) {
    std::vector<uint8_t> memory(TEXT_ARENA_BYTES + (1 << 20));
    Arena arena = arena_make(memory.data(), memory.size());
    DrawList list;
    if (!text_init(&arena, blob.data(), blob.size()) || !draw_list_init(&list, &arena, 16, 4, 2)) { std::printf("the cooked font does not load\n"); return 1; }
    DrawSources src = {};
    text_sources(&src);
    stbtt_fontinfo font;
    stbtt_InitFont(&font, ttf.data(), 0);

    const FontBlob *f = reinterpret_cast<const FontBlob *>(blob.data() + sizeof(BlobHeader));
    const FontChar *chars = reinterpret_cast<const FontChar *>(rel_get(&f->chars));
    std::vector<Shape> all, few;
    for (uint32_t i = 0; i < f->char_count; i++) {
        char text[8];
        to_utf8(chars[i].codepoint, text);
        const TextRun *run = text_layout(text, 1000, 0);
        if (!run) { text_forget(); run = text_layout(text, 1000, 0); }
        if (!run || !run->glyph_count) continue;          // a space
        Shape s = {};
        s.codepoint = chars[i].codepoint;
        s.count = stbtt_GetCodepointShape(&font, int(s.codepoint), &s.vertices);
        draw_list_clear(&list);
        uint16_t small = draw_xform(&list, 0, 0, 0, 0.1f, 0, 0);
        text_draw(&list, run, 0, -run->glyphs[0].y, 0, small, 0, TEXT_AUTO);
        text_draw(&list, run, 0, -run->glyphs[0].y, 0, small, 0, TEXT_OUTLINE);
        if (list.inst_count != 2) continue;
        s.field = list.insts[0];
        s.outline = list.insts[1];
        all.push_back(s);
        if (std::strchr("Rg8&WeaS", int(s.codepoint)) || s.codepoint == '@' || s.codepoint == 0x416 || s.codepoint == 0x2116 || s.codepoint == 0x151) few.push_back(s);
    }

    std::printf("%zu glyphs, above 512 pixels per em %zu of them. Mean error over edge pixels | edge pixels off by more than 0.25\n", all.size(), few.size());
    std::printf("%6s | %-32s | %-32s\n", "px/em", "distance field, limit 1%", "outline, limit 0.1%");
    bool ok = true;
    for (int px_per_em : {16, 24, 32, 48, 64, 128, 256, 512, 1024, 2048, 4096}) {
        const std::vector<Shape> &shapes = px_per_em > TEXT_MSDF_UP_TO ? few : all;
        std::vector<Result> fields(shapes.size()), outlines(shapes.size());
        std::atomic<size_t> next{0};
        std::vector<std::thread> threads;
        for (int t = 0; t < 4; t++)
            threads.emplace_back([&] {
                for (size_t i; (i = next++) < shapes.size();) measure(font, src, shapes[i], px_per_em, fields[i], outlines[i]);
            });
        for (std::thread &t : threads) t.join();
        Result total[2];
        std::printf("%6d", px_per_em);
        for (int method = 0; method < 2; method++) {
            const std::vector<Result> &results = method ? outlines : fields;
            size_t worst = 0;
            for (size_t i = 0; i < shapes.size(); i++) {
                total[method].add(results[i]);
                if (results[i].percent() > results[worst].percent()) worst = i;
            }
            bool counts = method ? px_per_em >= 24 : px_per_em <= TEXT_MSDF_UP_TO;
            double percent = total[method].percent();
            if (counts && percent >= (method ? 0.1 : 1.0)) ok = false;
            if (!total[method].edges) std::printf(" | %-32s", "-");
            else std::printf(" | %.4f %7.3f%%  U+%04X %6.2f%%%s", total[method].error / double(total[method].edges), percent, shapes[worst].codepoint, results[worst].percent(), counts ? " " : "*");
        }
        std::printf("\n");
    }
    std::printf("U+ is the worst glyph. * is outside the range of the gate.\n");
    return ok ? 0 : 1;
}

int main(int argc, char **argv) {
    if (argc != 3) {
        std::fprintf(stderr, "usage: font_check <font.ttf> <cooked font>\n");
        return 2;
    }
    Bytes ttf = read_file(argv[1]), blob = read_file(argv[2]);
    if (ttf.empty() || blob.empty()) {
        std::fprintf(stderr, "cannot read %s\n", ttf.empty() ? argv[1] : argv[2]);
        return 1;
    }
    return check_coverage(ttf, blob);
}
