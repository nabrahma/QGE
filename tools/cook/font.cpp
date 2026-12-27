// Cooks a TrueType font into src/text/font_blob.h: metrics, kerning, baked bitmaps for tiny print, distance fields
// for normal sizes and outlines for the lens. Fonts are trusted here: neither stb_truetype nor kb checks its input.
//
// The outlines are prepared for the Slug algorithm by Eric Lengyel (MIT, https://github.com/EricLengyel/Slug).
#include "font.h"

#define _Static_assert static_assert   // the engine's headers are C
#include "text/font_blob.h"

#include "msdfgen.h"

#include <algorithm>
#include <cmath>
#include <cstring>
#include <map>

#pragma GCC diagnostic push
#pragma GCC diagnostic ignored "-Wunused-function"
// qsort leaves equal rectangles in an order that depends on the C library. A stable sort does not.
template <class T> static void sort_rects(T *rects, size_t count, int (*compare)(const void *, const void *)) {
    std::stable_sort(rects, rects + count, [&](const T &a, const T &b) { return compare(&a, &b) < 0; });
}
#define STBRP_SORT(rects, count, size, compare) sort_rects(rects, (size_t)(count), compare)
#define STBRP_STATIC
#define STB_RECT_PACK_IMPLEMENTATION
#include "stb/stb_rect_pack.h"

#define STBTT_STATIC
#define STB_TRUETYPE_IMPLEMENTATION
#include "stb/stb_truetype.h"

#define KB_TEXT_SHAPE_STATIC
#define KB_TEXT_SHAPE_IMPLEMENTATION
#include "kb/kb_text_shape.h"
#pragma GCC diagnostic pop

namespace {

struct CharRange { uint32_t first, last; };
const CharRange RANGES[] = {
    {0x20, 0x7E},                                     // ASCII
    {0xA0, 0xAC}, {0xAE, 0xFF},                       // Latin-1 without the soft hyphen, which is invisible
    {0x100, 0x17F}, {0x218, 0x21B},                   // Latin Extended-A, Romanian comma letters
    {0x400, 0x482}, {0x48A, 0x4FF},                   // Cyrillic without its combining marks
    {0x2010, 0x2027}, {0x2030, 0x203A},               // dashes, quotes, bullet, ellipsis, primes
    {0x20AC, 0x20AC}, {0x20BD, 0x20BD}, {0x2116, 0x2116}, {0x2122, 0x2122}, {0x2212, 0x2212},   // euro, rouble, numero, trade mark, minus
    {0xE000, 0xE07F},                                 // the icons of lucide.ttf, see tools/make/icons.py
};

bool is_cyrillic(uint32_t c) { return c >= 0x400 && c <= 0x52F; }
bool is_latin(uint32_t c) {
    return (c >= 'A' && c <= 'Z') || (c >= 'a' && c <= 'z') || c == 0xAA || c == 0xBA || (c >= 0xC0 && c <= 0x24F && c != 0xD7 && c != 0xF7);
}

struct Glyph {
    int id;                                           // in the font file
    uint32_t codepoint;                               // one that shows it
    std::vector<stbtt_vertex> shape;                  // font units, y up
    int x0 = 0, y0 = 0, x1 = 0, y1 = 0;               // of the control points
};

template <class T> void append(Bytes &out, const T *items, size_t count) {
    const uint8_t *from = reinterpret_cast<const uint8_t *>(items);
    out.insert(out.end(), from, from + sizeof(T) * count);
}

// Copies an array behind the FontBlob at the start of `out` and points `rel`, a field of that FontBlob, at it.
template <class T> void append_array(Bytes &out, int32_t FontBlob::*rel, const std::vector<T> &items) {
    out.resize((out.size() + 3) & ~size_t(3));
    FontBlob *font = reinterpret_cast<FontBlob *>(out.data());
    font->*rel = int32_t(out.size() - size_t(reinterpret_cast<uint8_t *>(&(font->*rel)) - out.data()));
    append(out, items.data(), items.size());
}

uint32_t append_gpu(Bytes &out, const void *data, size_t bytes) {
    out.resize((out.size() + 15) & ~size_t(15));
    uint32_t at = uint32_t(out.size());
    append(out, static_cast<const uint8_t *>(data), bytes);
    return at;
}

// 2048 texels for a whole font, less for the few characters of a test font.
int atlas_width(const std::vector<stbrp_rect> &rects) {
    int64_t area = 0, width = 128;
    for (const stbrp_rect &r : rects) area += int64_t(r.w) * r.h;
    while (width < 2048 && width * width < area) width *= 2;
    return int(width);
}

// Places rectangles in an image of this width and returns its height, or 0 if they do not fit.
int pack(std::vector<stbrp_rect> &rects, int width) {
    const int limit = 16384;
    stbrp_context context;
    std::vector<stbrp_node> nodes(static_cast<size_t>(width));
    stbrp_init_target(&context, width, limit, nodes.data(), width);
    if (!stbrp_pack_rects(&context, rects.data(), int(rects.size()))) return 0;
    int height = 0;
    for (const stbrp_rect &r : rects) height = std::max(height, r.y + r.h);
    return (height + 3) & ~3;
}

// ---- kerning ----

// The shaper is the only one that reads the font's own kerning. Every pair is shaped alone, between two unknown
// characters, and the result is a table. Ligatures stay off: in the game a letter always looks the same.
struct PairShaper {
    Bytes bytes;                                      // kb swaps them in place, so this is a copy
    kbts_font font;
    kbts_shape_config *config[2];                     // Latin, Cyrillic
    kbts_glyph_config *no_ligatures[2];
    kbts_shape_scratchpad *scratchpad[2];
    kbts_glyph_storage storage;
};

bool load(PairShaper &s, const Bytes &source) {
    s.bytes = source;
    s.font = kbts_FontFromMemory(s.bytes.data(), int(s.bytes.size()), 0, nullptr, nullptr);
    if (!kbts_FontIsValid(&s.font)) return false;
    kbts_feature_override off = {KBTS_FOURCC('l', 'i', 'g', 'a'), 0};
    for (int i = 0; i < 2; i++) {
        s.config[i] = kbts_CreateShapeConfig(&s.font, i ? KBTS_SCRIPT_CYRILLIC : KBTS_SCRIPT_LATIN, KBTS_LANGUAGE_DONT_KNOW, nullptr, nullptr);
        if (!s.config[i]) return false;
        s.no_ligatures[i] = kbts_CreateGlyphConfig(s.config[i], &off, 1, nullptr, nullptr);
        s.scratchpad[i] = kbts_CreateShapeScratchpad(s.config[i], nullptr, nullptr);
        if (!s.no_ligatures[i] || !s.scratchpad[i]) return false;
    }
    return kbts_InitializeGlyphStorage(&s.storage, nullptr, nullptr);
}

void unload(PairShaper &s) {
    kbts_FreeAllGlyphs(&s.storage);
    for (int i = 0; i < 2; i++) {
        kbts_DestroyShapeScratchpad(s.scratchpad[i]);
        kbts_DestroyGlyphConfig(s.no_ligatures[i]);
        kbts_DestroyShapeConfig(s.config[i]);
    }
    kbts_FreeFont(&s.font);
}

// Fills `row` with the kerning between `left` and every other glyph.
bool shape_pairs(PairShaper &s, const std::vector<Glyph> &glyphs, size_t left, int advance, std::vector<int> &row) {
    const int nobody = 0xF8FF;                        // private use: no glyph, so no rule applies
    const uint32_t a = glyphs[left].codepoint;
    for (int script = 0; script < 2; script++) {
        std::vector<size_t> asked;
        kbts_ClearActiveGlyphs(&s.storage);
        for (size_t right = 1; right < glyphs.size(); right++) {
            uint32_t b = glyphs[right].codepoint;
            bool cyrillic = is_cyrillic(a) || is_cyrillic(b), latin = is_latin(a) || is_latin(b);
            if (cyrillic != bool(script) || (cyrillic && latin)) continue;   // letters of two scripts are never kerned
            asked.push_back(right);
            for (int c : {int(a), int(b), nobody}) kbts_PushGlyph(&s.storage, &s.font, c, s.no_ligatures[script], 0);
        }
        if (asked.empty()) continue;
        kbts_glyph_iterator it;
        if (kbts_ShapeDirect(s.scratchpad[script], &s.storage, KBTS_DIRECTION_LTR, &it) != KBTS_SHAPE_ERROR_NONE) return false;
        for (size_t right : asked) {
            kbts_glyph *g[3];
            for (kbts_glyph *&one : g)
                if (!kbts_GlyphIteratorNext(&it, &one)) return false;
            if (g[0]->Id != glyphs[left].id || g[1]->Id != glyphs[right].id || g[2]->Id != 0) return false;   // something was replaced
            if (g[0]->OffsetX || g[0]->OffsetY || g[1]->OffsetX || g[1]->OffsetY) return false;               // or moved
            row[right] = g[0]->AdvanceX - advance;
        }
    }
    return true;
}

// Gives glyphs with equal rows of the table the same class. Class 0 is a row of zeros.
uint32_t classify(const std::vector<std::vector<int>> &rows, std::vector<uint8_t> &class_of, std::vector<size_t> &example) {
    std::map<std::vector<int>, uint32_t> classes;
    classes[std::vector<int>(rows[0].size())] = 0;
    example.assign(1, 0);                             // .notdef, glyph 0, has no kerning
    class_of.clear();
    for (size_t i = 0; i < rows.size(); i++) {
        auto [at, is_new] = classes.emplace(rows[i], uint32_t(classes.size()));
        if (is_new) example.push_back(i);
        class_of.push_back(uint8_t(at->second));
    }
    return uint32_t(classes.size());
}

struct KernTable {
    std::vector<uint8_t> left_class, right_class;
    std::vector<int16_t> kerns;
    uint32_t left_classes = 0, right_classes = 0;
};

bool cook_kerning(const Bytes &source, const std::vector<Glyph> &glyphs, const std::vector<FontGlyph> &metrics, KernTable &out, std::string &error) {
    size_t n = glyphs.size();
    PairShaper shaper;
    if (!load(shaper, source)) { error = "the shaper cannot read this font"; return false; }
    std::vector<std::vector<int>> rows(n, std::vector<int>(n)), columns(n, std::vector<int>(n));
    bool ok = true;
    for (size_t left = 1; left < n && ok; left++) ok = shape_pairs(shaper, glyphs, left, metrics[left].advance, rows[left]);
    unload(shaper);
    if (!ok) { error = "this font does more to a pair of letters than plain kerning"; return false; }
    for (size_t left = 0; left < n; left++)
        for (size_t right = 0; right < n; right++) columns[right][left] = rows[left][right];

    std::vector<size_t> left_example, right_example;
    out.left_classes = classify(rows, out.left_class, left_example);
    out.right_classes = classify(columns, out.right_class, right_example);
    if (out.left_classes > FONT_MAX_CLASSES || out.right_classes > FONT_MAX_CLASSES || out.left_classes * out.right_classes > FONT_MAX_KERNS) {
        error = "too many kerning classes: " + std::to_string(out.left_classes) + " by " + std::to_string(out.right_classes);
        return false;
    }
    for (size_t left : left_example)
        for (size_t right : right_example) out.kerns.push_back(int16_t(rows[left][right]));
    return true;
}

// ---- bitmaps for tiny print ----

struct Image {
    int w = 0, h = 0;
    Bytes pixels;
};

// Small letters are clearest when their tops and bottoms fall between two pixels. So every size is stretched or
// squeezed a little in height, until the letter x is a whole number of pixels tall.
double fitted_height(int x_height, int units_per_em, int size) {
    double tall = double(x_height) * size / units_per_em;
    return x_height > 0 && tall >= 1 ? std::floor(tall + 0.5) / tall : 1.0;
}

bool cook_bitmaps(const std::vector<Glyph> &glyphs, int units_per_em, int x_height, int phases, std::vector<FontBitmap> &table, Image &atlas) {
    const int border = 1;                             // empty texels inside each rectangle, for bilinear filtering
    std::vector<stbrp_rect> rects;
    table.assign(glyphs.size() * FONT_BITMAP_SIZES, FontBitmap{});
    for (size_t g = 0; g < glyphs.size(); g++) {
        for (int s = 0; s < FONT_BITMAP_SIZES && !glyphs[g].shape.empty(); s++) {
            int size = FONT_BITMAP_MIN + s;
            double sx = double(size) / units_per_em, sy = sx * fitted_height(x_height, units_per_em, size);
            int x0 = int(std::floor(glyphs[g].x0 * sx)) - border, y0 = int(std::floor(glyphs[g].y0 * sy)) - border;
            int x1 = int(std::ceil(glyphs[g].x1 * sx + 1 - 1.0 / phases)) + border, y1 = int(std::ceil(glyphs[g].y1 * sy)) + border;
            if (x1 - x0 > 255 || y1 - y0 > 255 || x0 < -128 || y1 > 127) return false;
            size_t i = g * FONT_BITMAP_SIZES + size_t(s);
            table[i] = {0, 0, uint8_t(x1 - x0), uint8_t(y1 - y0), int8_t(x0), int8_t(y1)};
            rects.push_back({int(i), (x1 - x0) * phases, y1 - y0, 0, 0, 0});
        }
    }
    atlas.w = atlas_width(rects);
    atlas.h = pack(rects, atlas.w);
    if (!atlas.h) return false;
    atlas.pixels.assign(size_t(atlas.w) * size_t(atlas.h), 0);
    for (const stbrp_rect &r : rects) {
        FontBitmap &b = table[size_t(r.id)];
        const Glyph &glyph = glyphs[size_t(r.id) / FONT_BITMAP_SIZES];
        int size = FONT_BITMAP_MIN + r.id % FONT_BITMAP_SIZES;
        float sx = float(size) / float(units_per_em), sy = float(double(sx) * fitted_height(x_height, units_per_em, size));
        b.x = uint16_t(r.x);
        b.y = uint16_t(r.y);
        for (int phase = 0; phase < phases; phase++) {
            stbtt__bitmap target = {b.w, b.h, atlas.w, &atlas.pixels[size_t(r.y) * size_t(atlas.w) + size_t(r.x + phase * b.w)]};
            stbtt_Rasterize(&target, 0.02f, const_cast<stbtt_vertex *>(glyph.shape.data()), int(glyph.shape.size()), sx, sy,
                            float(phase) / float(phases), 0, b.left, -b.top, 1, nullptr);
        }
    }
    return true;
}

// ---- distance fields ----

msdfgen::Shape to_msdfgen(const Glyph &glyph) {
    using namespace msdfgen;
    Shape shape;
    Contour *contour = nullptr;
    Point2 at;
    for (const stbtt_vertex &v : glyph.shape) {
        Point2 to(v.x, v.y);
        if (v.type == STBTT_vmove) contour = &shape.addContour();
        else if (at != to) contour->addEdge(v.type == STBTT_vline ? EdgeHolder(at, to) : EdgeHolder(at, Point2(v.cx, v.cy), to));
        at = to;
    }
    return shape;
}

// TrueType draws the outside of a letter clockwise. Lucide's icons go the other way round, and without this they come out as a
// filled box with a hole in the shape of the icon.
bool goes_the_wrong_way(const Glyph &glyph) {
    double twice_area = 0, x = 0, y = 0;
    for (const stbtt_vertex &v : glyph.shape) {
        if (v.type != STBTT_vmove) twice_area += x * v.y - v.x * y;
        x = v.x, y = v.y;
    }
    return twice_area > 0;
}

// The GPU samples between texels in straight lines, which cuts the corners of a curved edge: small dots came out up to half
// a pixel too small at 512 pixels per em. Moving every texel by half of the largest such error leaves half of it.
// The second difference measures it. Where that is large there is a corner or a middle line, not a curve: left alone.
void straighten(msdfgen::Bitmap<float, 3> &field) {
    const msdfgen::Bitmap<float, 3> from = field;
    const float limit = 0.4f / FONT_MSDF_RANGE;        // of a texel
    for (int y = 1; y + 1 < from.height(); y++)
        for (int x = 1; x + 1 < from.width(); x++)
            for (int c = 0; c < 3; c++) {
                float here = 2 * from(x, y)[c], xx = from(x - 1, y)[c] - here + from(x + 1, y)[c], yy = from(x, y - 1)[c] - here + from(x, y + 1)[c];
                if (std::fabs(xx) < limit && std::fabs(yy) < limit) field(x, y)[c] -= (xx + yy) / 16;
            }
}

bool cook_msdf(const std::vector<Glyph> &glyphs, int units_per_em, std::vector<FontGlyph> &table, Image &atlas) {
    using namespace msdfgen;
    const double scale = double(FONT_MSDF_EM) / units_per_em;
    std::vector<stbrp_rect> rects;
    for (size_t g = 0; g < glyphs.size(); g++) {
        if (glyphs[g].shape.empty()) continue;
        int x0 = int(std::floor(glyphs[g].x0 * scale)) - FONT_MSDF_PADDING, x1 = int(std::ceil(glyphs[g].x1 * scale)) + FONT_MSDF_PADDING;
        int y0 = int(std::floor(glyphs[g].y0 * scale)) - FONT_MSDF_PADDING, y1 = int(std::ceil(glyphs[g].y1 * scale)) + FONT_MSDF_PADDING;
        table[g].left = int16_t(x0);
        table[g].top = int16_t(y1);
        rects.push_back({int(g), x1 - x0, y1 - y0, 0, 0, 0});
    }
    atlas.w = atlas_width(rects);
    atlas.h = pack(rects, atlas.w);
    if (!atlas.h) return false;
    atlas.pixels.assign(size_t(atlas.w) * size_t(atlas.h) * 4, 0);
    for (const stbrp_rect &r : rects) {
        FontGlyph &glyph = table[size_t(r.id)];
        glyph.x = uint16_t(r.x);
        glyph.y = uint16_t(r.y);
        glyph.w = uint16_t(r.w);
        glyph.h = uint16_t(r.h);
        Shape shape = to_msdfgen(glyphs[size_t(r.id)]);
        shape.normalize();
        if (goes_the_wrong_way(glyphs[size_t(r.id)])) shape.orientContours();
        edgeColoringSimple(shape, 3.0);
        Bitmap<float, 3> field(r.w, r.h);
        Vector2 origin(-glyph.left / scale, (r.h - glyph.top) / scale);
        generateMSDF(field, shape, SDFTransformation(Projection(scale, origin), Range(FONT_MSDF_RANGE / scale)));
        straighten(field);
        for (int y = 0; y < r.h; y++) {               // msdfgen starts at the bottom, the atlas at the top
            uint8_t *to = &atlas.pixels[(size_t(r.y + r.h - 1 - y) * size_t(atlas.w) + size_t(r.x)) * 4];
            for (int x = 0; x < r.w; x++, to += 4) {
                for (int c = 0; c < 3; c++) to[c] = uint8_t(std::min(std::max(field(x, y)[c], 0.0f), 1.0f) * 255.0f + 0.5f);
                to[3] = 255;
            }
        }
    }
    return true;
}

// ---- outlines for the lens ----

struct Curve { float x1, y1, x2, y2, x3, y3; };       // ems, from the top left corner of the glyph's box, y down
static_assert(sizeof(Curve) == FONT_CURVE_FLOATS * sizeof(float));

uint32_t float_bits(float f) {
    uint32_t bits;
    std::memcpy(&bits, &f, 4);
    return bits;
}

// Cuts the box into `count` equal bands and lists the curves that touch each. `y_axis`: bands are rows, crossed by
// horizontal rays, so curves are sorted by their largest x and flat lines are left out.
std::vector<std::vector<uint32_t>> make_bands(const std::vector<Curve> &curves, float extent, uint32_t count, bool y_axis) {
    struct Span { float low, high, reach; uint32_t curve; };
    std::vector<Span> spans;
    for (uint32_t i = 0; i < curves.size(); i++) {
        const Curve &c = curves[i];
        auto [x_low, x_high] = std::minmax({c.x1, c.x2, c.x3});
        auto [y_low, y_high] = std::minmax({c.y1, c.y2, c.y3});
        Span span = y_axis ? Span{y_low, y_high, x_high, i} : Span{x_low, x_high, y_high, i};
        if (span.low != span.high) spans.push_back(span);
    }
    std::stable_sort(spans.begin(), spans.end(), [](const Span &a, const Span &b) { return a.reach > b.reach; });
    const float overlap = 1.0f / 1024, thickness = extent / float(count);
    std::vector<std::vector<uint32_t>> bands(count);
    for (uint32_t b = 0; b < count; b++)
        for (const Span &s : spans)
            if (s.high >= float(b) * thickness - overlap && s.low <= float(b + 1) * thickness + overlap) bands[b].push_back(s.curve);
    return bands;
}

// The number of bands with the shortest longest list, because the slowest pixels set the price of the lens.
std::vector<std::vector<uint32_t>> best_bands(const std::vector<Curve> &curves, float extent, bool y_axis) {
    std::vector<std::vector<uint32_t>> best;
    size_t best_longest = SIZE_MAX;
    for (uint32_t count = 1; count <= FONT_OUTLINE_BANDS; count++) {
        auto bands = make_bands(curves, extent, count, y_axis);
        size_t longest = 0;
        for (auto &band : bands) longest = std::max(longest, band.size());
        if (longest < best_longest) best = std::move(bands), best_longest = longest;
    }
    return best;
}

// Slug's data, in two plain arrays. src/text/text.h describes the layout.
bool cook_outlines(const std::vector<Glyph> &glyphs, int units_per_em, std::vector<FontGlyph> &table, std::vector<Curve> &curves, std::vector<uint32_t> &words) {
    const int margin = (units_per_em + 31) / 32;      // room for the soft edge down to 16 pixels per em
    for (size_t g = 0; g < glyphs.size(); g++) {
        const Glyph &glyph = glyphs[g];
        if (glyph.shape.empty()) continue;
        const int left = glyph.x0 - margin, top = glyph.y1 + margin;
        auto x = [&](int units) { return float(units - left) / float(units_per_em); };
        auto y = [&](int units) { return float(top - units) / float(units_per_em); };
        FontGlyph &out = table[g];
        out.outline_left = int16_t(left);
        out.outline_top = int16_t(top);
        out.outline_w = uint16_t(glyph.x1 + margin - left);
        out.outline_h = uint16_t(top - (glyph.y0 - margin));
        out.outline = uint32_t(words.size());

        std::vector<Curve> own;
        int px = 0, py = 0;
        for (const stbtt_vertex &v : glyph.shape) {
            if (v.type == STBTT_vcurve) own.push_back({x(px), y(py), x(v.cx), y(v.cy), x(v.x), y(v.y)});
            else if (v.type == STBTT_vline && (px != v.x || py != v.y)) own.push_back({x(px), y(py), x(v.x), y(v.y), x(v.x), y(v.y)});
            px = v.x;
            py = v.y;
        }
        const float width = float(out.outline_w) / float(units_per_em), height = float(out.outline_h) / float(units_per_em);
        const auto rows = best_bands(own, height, true), columns = best_bands(own, width, false);
        const size_t record = words.size();
        words.push_back(uint32_t(rows.size() | columns.size() << 16));
        words.push_back(float_bits(float(rows.size()) / height));
        words.push_back(float_bits(float(columns.size()) / width));
        size_t entry = words.size();
        words.resize(entry + rows.size() + columns.size());
        for (const auto *bands : {&rows, &columns}) {
            const std::vector<uint32_t> *last = nullptr;
            for (const auto &band : *bands) {
                if (last && *last == band) words[entry] = words[entry - 1];   // the same list again
                else {
                    size_t at = words.size() - record;
                    if (at > 0xFFFF || band.size() > 0xFFFF) return false;
                    words[entry] = uint32_t(band.size() | at << 16);
                    for (uint32_t curve : band) words.push_back(uint32_t(curves.size()) + curve);
                }
                entry++;
                last = &band;
            }
        }
        curves.insert(curves.end(), own.begin(), own.end());
    }
    return true;
}

// The outline of a glyph as it stands in the file, and how far the pen moves after it. false: `error` says why.
bool read_glyph(const stbtt_fontinfo &info, Glyph &glyph, FontGlyph &out, std::string &error) {
    stbtt_vertex *vertices = nullptr;
    int count = stbtt_GetGlyphShape(&info, glyph.id, &vertices), advance = 0, bearing = 0;
    glyph.shape.assign(vertices, vertices + count);
    stbtt_FreeShape(&info, vertices);
    glyph.x0 = glyph.y0 = INT32_MAX;
    glyph.x1 = glyph.y1 = INT32_MIN;
    auto grow = [&](int x, int y) {
        glyph.x0 = std::min(glyph.x0, x), glyph.x1 = std::max(glyph.x1, x);
        glyph.y0 = std::min(glyph.y0, y), glyph.y1 = std::max(glyph.y1, y);
    };
    for (const stbtt_vertex &v : glyph.shape) {
        if (v.type == STBTT_vcubic) { error = "cubic outlines are not supported, use a .ttf"; return false; }
        grow(v.x, v.y);
        if (v.type == STBTT_vcurve) grow(v.cx, v.cy);
    }
    stbtt_GetGlyphHMetrics(&info, glyph.id, &advance, &bearing);
    out.advance = uint16_t(advance);
    return true;
}

// All that is made of the outlines, and the blob. `table` has the advances already.
bool finish(const stbtt_fontinfo &info, FontKind kind, int x_height, const std::vector<Glyph> &glyphs, const std::vector<FontChar> &chars, const KernTable &kerning,
            std::vector<FontGlyph> &table, Cooked &out, std::string &error) {
    const int units_per_em = ttUSHORT(info.data + info.head + 18);
    std::vector<FontBitmap> bitmaps;
    std::vector<Curve> curves;
    std::vector<uint32_t> bands;
    Image bitmap_atlas, msdf_atlas;
    if (!cook_bitmaps(glyphs, units_per_em, x_height, font_phases(kind), bitmaps, bitmap_atlas)) { error = "the small bitmaps do not fit in their atlas"; return false; }
    if (kind == FONT_LETTERS) msdf_atlas.w = msdf_atlas.h = 1, msdf_atlas.pixels.assign(4, 0);
    else if (!cook_msdf(glyphs, units_per_em, table, msdf_atlas)) { error = "the distance fields do not fit in their atlas"; return false; }
    if (!cook_outlines(glyphs, units_per_em, table, curves, bands)) { error = "a glyph has too many curves"; return false; }

    int ascent, descent, line_gap;
    stbtt_GetFontVMetrics(&info, &ascent, &descent, &line_gap);
    FontBlob font = {};
    font.version = FONT_VERSION;
    font.kind = kind;
    font.glyph_count = uint32_t(glyphs.size());
    font.char_count = uint32_t(chars.size());
    font.left_classes = kerning.left_classes;
    font.right_classes = kerning.right_classes;
    font.units_per_em = uint32_t(units_per_em);
    font.ascent = uint32_t(ascent);
    font.line_height = uint32_t(ascent - descent + line_gap);
    font.bitmap_w = uint32_t(bitmap_atlas.w);
    font.bitmap_h = uint32_t(bitmap_atlas.h);
    font.msdf_w = uint32_t(msdf_atlas.w);
    font.msdf_h = uint32_t(msdf_atlas.h);
    font.curve_floats = uint32_t(curves.size() * FONT_CURVE_FLOATS);
    font.band_words = uint32_t(bands.size());
    out.gpu.clear();
    font.bitmap = append_gpu(out.gpu, bitmap_atlas.pixels.data(), bitmap_atlas.pixels.size());
    font.msdf = append_gpu(out.gpu, msdf_atlas.pixels.data(), msdf_atlas.pixels.size());
    font.curves = append_gpu(out.gpu, curves.data(), curves.size() * sizeof(Curve));
    font.bands = append_gpu(out.gpu, bands.data(), bands.size() * sizeof(uint32_t));
    out.cpu.clear();
    append(out.cpu, &font, 1);
    append_array(out.cpu, &FontBlob::glyphs, table);
    append_array(out.cpu, &FontBlob::chars, chars);
    append_array(out.cpu, &FontBlob::bitmaps, bitmaps);
    append_array(out.cpu, &FontBlob::left_class, kerning.left_class);
    append_array(out.cpu, &FontBlob::right_class, kerning.right_class);
    append_array(out.cpu, &FontBlob::kerns, kerning.kerns);
    return true;
}

} // namespace

bool cook_font_characters(const Bytes &source, const std::vector<uint32_t> &characters, Cooked &out, std::string &error) {
    stbtt_fontinfo info;
    if (source.size() < 12 || !stbtt_InitFont(&info, source.data(), 0)) { error = "not a TrueType font"; return false; }
    const int units_per_em = ttUSHORT(info.data + info.head + 18);
    if (units_per_em < 16 || units_per_em > 16384) { error = "units per em out of range"; return false; }

    std::vector<Glyph> glyphs(1);                     // .notdef
    std::vector<FontChar> chars;
    glyphs[0].id = 0;
    glyphs[0].codepoint = 0;
    std::map<std::pair<int, bool>, uint32_t> seen;    // a glyph that two scripts share is kerned with each on its own
    for (uint32_t c : characters) {
        int id = stbtt_FindGlyphIndex(&info, int(c));
        if (!id) continue;
        auto [at, is_new] = seen.emplace(std::pair(id, is_cyrillic(c)), uint32_t(glyphs.size()));
        if (is_new) glyphs.emplace_back(), glyphs.back().id = id, glyphs.back().codepoint = c;
        chars.push_back({c, at->second});
    }
    std::sort(chars.begin(), chars.end(), [](const FontChar &a, const FontChar &b) { return a.codepoint < b.codepoint; });
    if (chars.empty() || chars.size() > FONT_MAX_CHARS || glyphs.size() > FONT_MAX_GLYPHS) { error = "no known characters, or too many"; return false; }

    std::vector<FontGlyph> table(glyphs.size(), FontGlyph{});
    int x_height = 0;
    for (size_t g = 0; g < glyphs.size(); g++) {
        if (!read_glyph(info, glyphs[g], table[g], error)) return false;
        if (glyphs[g].codepoint == 'x') x_height = glyphs[g].y1;
    }
    KernTable kerning;
    if (!cook_kerning(source, glyphs, table, kerning, error)) return false;
    return finish(info, FONT_LATIN, x_height, glyphs, chars, kerning, table, out, error);
}

bool cook_letters(const uint8_t *source, size_t bytes, const uint8_t set[LETTER_SET], LetterForm as_written, uint32_t forms, Cooked &out, std::vector<uint32_t> &unknown, std::string &error) {
    stbtt_fontinfo info[LETTER_FORMS];                // three fonts in one file with the same outlines. They differ in which one a character has
    for (int f = 1; f < LETTER_FORMS; f++) {
        const int at = bytes < 12 ? -1 : stbtt_GetFontOffsetForIndex(source, f - 1);
        if (at < 0 || !stbtt_InitFont(&info[f], source, at)) { error = "is not the file that tools/make/letters.py makes"; return false; }
    }
    std::vector<Glyph> glyphs(1);
    std::vector<FontChar> chars;
    glyphs[0].id = 0;
    glyphs[0].codepoint = 0;
    std::map<int, uint32_t> seen;
    const auto glyph_of = [&](int id, uint32_t c) {
        const auto [at, is_new] = seen.emplace(id, uint32_t(glyphs.size()));
        if (is_new) glyphs.emplace_back(), glyphs.back().id = id, glyphs.back().codepoint = c;
        return at->second;
    };
    for (uint32_t c = 0x80; c < LETTER_SET * 8; c++) {
        if (!letters_has(set, c)) continue;
        const int id = stbtt_FindGlyphIndex(&info[as_written], int(c));
        if (!id) { unknown.push_back(c); continue; }
        chars.push_back({c, glyph_of(id, c)});
        for (uint32_t f = 1; f < LETTER_FORMS; f++) {
            const int other = forms >> f & 1 ? stbtt_FindGlyphIndex(&info[f], int(c)) : id;
            if (other != id) chars.push_back({c | f << 24, glyph_of(other, c)});
        }
    }
    std::sort(chars.begin(), chars.end(), [](const FontChar &a, const FontChar &b) { return a.codepoint < b.codepoint; });
    if (glyphs.size() > FONT_MAX_LETTERS) { error = "the game has more than " + std::to_string(FONT_MAX_LETTERS) + " different letters"; return false; }

    std::vector<FontGlyph> table(glyphs.size(), FontGlyph{});
    for (size_t g = 0; g < glyphs.size(); g++)
        if (!read_glyph(info[1], glyphs[g], table[g], error)) return false;
    KernTable none;
    none.left_class.assign(glyphs.size(), 0);
    none.right_class = none.left_class;
    none.kerns.assign(1, 0);
    none.left_classes = none.right_classes = 1;
    return finish(info[1], FONT_LETTERS, 0, glyphs, chars, none, table, out, error);
}

bool cook_font(const Source &source, Cooked &out, std::string &error) {
    std::vector<uint32_t> characters;
    for (const CharRange &range : RANGES)
        for (uint32_t c = range.first; c <= range.last; c++) characters.push_back(c);
    return cook_font_characters(source.bytes, characters, out, error);
}
