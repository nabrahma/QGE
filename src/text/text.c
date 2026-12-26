#include "text/text.h"
#include "text/font_blob.h"
#include "text/shaper.h"
#include <assert.h>
#include <math.h>
#include <string.h>

// The same 40 bytes as BlobHeader in assets.h, which this module may not include. The cook tool checks that they match.
typedef struct {
    uint32_t magic, type, version, total_size;
    uint64_t content_hash;
    uint32_t cpu_size, gpu_offset, gpu_size, pad;
} Header;
enum { MAGIC = 0x42454751, TYPE_FONT = 1, HEADER_BYTES = 40 };
_Static_assert(sizeof(Header) == HEADER_BYTES, "Header");

enum { MAX_ATLAS = 16384, MAX_LISTED = 1 << 22 };       // curves in all lists together: bounds the work of checking a bad file
enum { MAX_SHAPED = 4 * TEXT_MAX_BYTES, TABLE = 2 * TEXT_MAX_RUNS };

// ---- checking a font ----
typedef struct {
    ShaperFont        shaper;
    const FontBitmap *bitmaps;
    DrawSources       sources;
} Font;

// An array of the CPU part, from an offset that is relative to its own address. NULL unless it lies fully inside.
static const void *array_at(const uint8_t *blob, size_t end, const int32_t *rel, size_t count, size_t size, size_t align) {
    int64_t start = (const uint8_t *)rel - blob + (int64_t)*rel;
    if (start < HEADER_BYTES || start % (int64_t)align || start > (int64_t)end || count * size > end - (size_t)start) return NULL;
    return blob + start;
}

static const void *gpu_at(const uint8_t *gpu, size_t gpu_size, uint32_t offset, uint64_t bytes) {
    return offset % 4 == 0 && offset <= gpu_size && bytes <= gpu_size - offset ? gpu + offset : NULL;
}

static bool good_scale(uint32_t bits) {
    float f;
    memcpy(&f, &bits, 4);
    return f >= 0 && f < 1e6f;                          // also refuses NaN
}

static bool outline_ok(const uint32_t *bands, uint32_t words, uint32_t record, uint32_t curves, uint32_t *listed) {
    if (record >= words || words - record < 3) return false;
    const uint32_t *r = bands + record;
    uint32_t rows = r[0] & 0xFFFF, columns = r[0] >> 16, left = words - record;
    if (!rows || !columns || rows > FONT_OUTLINE_BANDS || columns > FONT_OUTLINE_BANDS || left < 3 + rows + columns) return false;
    if (!good_scale(r[1]) || !good_scale(r[2])) return false;
    for (uint32_t b = 0; b < rows + columns; b++) {
        uint32_t count = r[3 + b] & 0xFFFF, at = r[3 + b] >> 16;
        *listed += count;
        if (at > left || count > left - at || *listed > MAX_LISTED) return false;
        for (uint32_t i = 0; i < count; i++)
            if (r[at + i] >= curves) return false;
    }
    return true;
}

static bool font_check(Font *out, const void *font_blob, size_t bytes) {
    const uint8_t *blob = font_blob;
    Header h;
    if (!blob || bytes < HEADER_BYTES + sizeof(FontBlob)) return false;
    assert((uintptr_t)blob % 4 == 0);
    memcpy(&h, blob, sizeof h);
    if (h.magic != MAGIC || h.type != TYPE_FONT || h.total_size > bytes || h.gpu_offset % 4) return false;
    if (h.gpu_offset < HEADER_BYTES + sizeof(FontBlob) || h.gpu_offset > h.total_size || h.gpu_size > h.total_size - h.gpu_offset) return false;

    const FontBlob *f = (const void *)(blob + HEADER_BYTES);
    if (f->version != FONT_VERSION || f->glyph_count - 1 >= FONT_MAX_GLYPHS || f->char_count - 1 >= FONT_MAX_CHARS) return false;
    if (f->left_classes - 1 >= FONT_MAX_CLASSES || f->right_classes - 1 >= FONT_MAX_CLASSES || f->left_classes * f->right_classes > FONT_MAX_KERNS) return false;
    if (f->units_per_em < 16 || f->units_per_em > 16384 || f->ascent > 32767 || f->line_height - 1 >= 65535) return false;
    if (f->bitmap_w - 1 >= MAX_ATLAS || f->bitmap_h - 1 >= MAX_ATLAS || f->msdf_w - 1 >= MAX_ATLAS || f->msdf_h - 1 >= MAX_ATLAS) return false;
    if (f->curve_floats % FONT_CURVE_FLOATS) return false;

    ShaperFont s = {.units_per_em = f->units_per_em, .ascent = f->ascent, .line_height = f->line_height, .glyph_count = f->glyph_count,
                    .char_count = f->char_count, .left_classes = f->left_classes, .right_classes = f->right_classes};
    const size_t end = h.gpu_offset, n = f->glyph_count;
    s.glyphs = array_at(blob, end, &f->glyphs, n, sizeof(FontGlyph), 4);
    s.chars = array_at(blob, end, &f->chars, f->char_count, sizeof(FontChar), 4);
    s.left_class = array_at(blob, end, &f->left_class, n, 1, 1);
    s.right_class = array_at(blob, end, &f->right_class, n, 1, 1);
    s.kerns = array_at(blob, end, &f->kerns, (size_t)f->left_classes * f->right_classes, 2, 2);
    const FontBitmap *bitmaps = array_at(blob, end, &f->bitmaps, n * FONT_BITMAP_SIZES, sizeof(FontBitmap), 2);
    const uint8_t *gpu = blob + h.gpu_offset;
    DrawSources d = {.bitmap_w = f->bitmap_w, .bitmap_h = f->bitmap_h, .msdf_w = f->msdf_w, .msdf_h = f->msdf_h,
                     .curve_floats = f->curve_floats, .band_words = f->band_words, .outline = text_outline_coverage};
    d.glyph_bitmaps = gpu_at(gpu, h.gpu_size, f->bitmap, (uint64_t)f->bitmap_w * f->bitmap_h);
    d.glyph_msdf = gpu_at(gpu, h.gpu_size, f->msdf, 4 * (uint64_t)f->msdf_w * f->msdf_h);
    d.curves = gpu_at(gpu, h.gpu_size, f->curves, 4 * (uint64_t)f->curve_floats);
    d.bands = gpu_at(gpu, h.gpu_size, f->bands, 4 * (uint64_t)f->band_words);
    if (!s.glyphs || !s.chars || !s.left_class || !s.right_class || !s.kerns || !bitmaps) return false;
    if (!d.glyph_bitmaps || !d.glyph_msdf || !d.curves || !d.bands) return false;

    for (uint32_t i = 0; i < f->char_count; i++) {
        const FontChar *c = &s.chars[i];
        if (c->glyph >= n || c->codepoint > 0x10FFFF || (i && c->codepoint <= c[-1].codepoint)) return false;
    }
    for (uint32_t i = 0; i < f->curve_floats; i++)
        if (!(fabsf(d.curves[i]) <= 64)) return false;  // also refuses NaN
    uint32_t listed = 0;
    for (size_t g = 0; g < n; g++) {
        const FontGlyph *a = &s.glyphs[g];
        if (s.left_class[g] >= f->left_classes || s.right_class[g] >= f->right_classes) return false;
        if (a->w && (a->w <= 2 * FONT_MSDF_PADDING || a->h <= 2 * FONT_MSDF_PADDING || a->x + a->w > (int)f->msdf_w || a->y + a->h > (int)f->msdf_h)) return false;
        if (a->outline_w && !outline_ok(d.bands, f->band_words, a->outline, f->curve_floats / FONT_CURVE_FLOATS, &listed)) return false;
        for (int size = 0; size < FONT_BITMAP_SIZES; size++) {
            const FontBitmap *b = &bitmaps[g * FONT_BITMAP_SIZES + (size_t)size];
            if (!b->w != !b->h || b->x + FONT_BITMAP_PHASES * b->w > (int)f->bitmap_w || b->y + b->h > (int)f->bitmap_h) return false;
        }
    }
    *out = (Font){s, bitmaps, d};
    return true;
}

bool text_font_valid(const void *font_blob, size_t bytes) {
    Font font;
    return font_check(&font, font_blob, bytes);
}

// ---- state ----
typedef struct {
    uint32_t         units_per_em, ascent, line_height;
    const FontGlyph *glyphs;                            // our own copies: the asset system may replace the blob
    const FontBitmap *bitmaps;
    uint32_t         first_word, first_curve;           // of this font in the joined outlines
} Face;

typedef struct {
    TextRun  run;
    uint32_t hash, text, bytes;                         // the key: string, size and width
    float    wrap_width;
    uint32_t align;
} Entry;

static struct {
    uint32_t     face_count;                            // 0 = not ready
    Face         faces[TEXT_MAX_FONTS];
    GlyphAtlas   atlases[TEXT_MAX_FONTS - 1];
    DrawSources  sources;

    Entry       *entries;
    uint16_t    *table;                                 // hash table of entry numbers + 1, open addressing
    TextGlyph   *pool;
    char        *text;
    TextStats    stats;

    uint32_t    *characters;                            // work space for one line of input
    ShapedGlyph *shaped;
} T;

// The outlines of all fonts behind each other. One font stays where it is.
static bool join_outlines(Arena *permanent, const Font *fonts, uint32_t count) {
    uint32_t floats = 0, words = 0;
    for (uint32_t i = 0; i < count; i++) floats += fonts[i].sources.curve_floats, words += fonts[i].sources.band_words;
    float *curves = PUSH_ARRAY(permanent, float, floats);
    uint32_t *bands = PUSH_ARRAY(permanent, uint32_t, words);
    if (!curves || !bands) return false;
    floats = words = 0;
    for (uint32_t i = 0; i < count; i++) {
        const DrawSources *s = &fonts[i].sources;
        T.faces[i].first_curve = floats / FONT_CURVE_FLOATS;
        T.faces[i].first_word = words;
        memcpy(curves + floats, s->curves, s->curve_floats * sizeof *curves);
        memcpy(bands + words, s->bands, s->band_words * sizeof *bands);
        floats += s->curve_floats, words += s->band_words;
        if (i) T.atlases[i - 1] = (GlyphAtlas){s->glyph_bitmaps, s->glyph_msdf, s->bitmap_w, s->bitmap_h, s->msdf_w, s->msdf_h};
    }
    T.sources.curves = curves, T.sources.curve_floats = floats;
    T.sources.bands = bands, T.sources.band_words = words;
    T.sources.more_glyphs = T.atlases, T.sources.more_count = count - 1;
    return true;
}

static bool add_face(Arena *permanent, const Font *font, Face *face) {
    const ShaperFont *s = &font->shaper;
    FontGlyph *glyphs = PUSH_ARRAY(permanent, FontGlyph, s->glyph_count);
    FontBitmap *bitmaps = PUSH_ARRAY(permanent, FontBitmap, s->glyph_count * FONT_BITMAP_SIZES);
    if (!glyphs || !bitmaps) return false;
    memcpy(glyphs, s->glyphs, sizeof *glyphs * s->glyph_count);
    memcpy(bitmaps, font->bitmaps, sizeof *bitmaps * s->glyph_count * FONT_BITMAP_SIZES);
    *face = (Face){.units_per_em = s->units_per_em, .ascent = s->ascent, .line_height = s->line_height, .glyphs = glyphs, .bitmaps = bitmaps};
    return true;
}

bool text_init(Arena *permanent, const void *font_blob, size_t bytes) {
    return text_init_fonts(permanent, &(TextFont){font_blob, bytes}, 1);
}

bool text_init_fonts(Arena *permanent, const TextFont *blobs, uint32_t count) {
    memset(&T, 0, sizeof T);
    assert(count > 0 && count <= TEXT_MAX_FONTS);
    Font fonts[TEXT_MAX_FONTS];
    ShaperFont shapes[TEXT_MAX_FONTS];
    for (uint32_t i = 0; i < count; i++) {
        if (!font_check(&fonts[i], blobs[i].blob, blobs[i].bytes) || !add_face(permanent, &fonts[i], &T.faces[i])) return false;
        shapes[i] = fonts[i].shaper;
        if (i == 0) T.sources = fonts[0].sources;
    }
    if (count > 1 && !join_outlines(permanent, fonts, count)) return false;
    T.entries = PUSH_ARRAY(permanent, Entry, TEXT_MAX_RUNS);
    T.table = PUSH_ARRAY(permanent, uint16_t, TABLE);
    T.pool = PUSH_ARRAY(permanent, TextGlyph, TEXT_MAX_GLYPHS);
    T.text = PUSH_ARRAY(permanent, char, TEXT_CACHE_BYTES);
    T.characters = PUSH_ARRAY(permanent, uint32_t, TEXT_MAX_BYTES);
    T.shaped = PUSH_ARRAY(permanent, ShapedGlyph, MAX_SHAPED);
    if (!T.entries || !T.table || !T.pool || !T.text || !T.characters || !T.shaped) return false;
    if (!shaper_init(permanent, shapes, count)) return false;
    T.face_count = count;
    return true;
}

void text_sources(DrawSources *out) {
    DrawSources sprites = *out;
    *out = T.sources;
    out->sprites = sprites.sprites;
    out->sprite_w = sprites.sprite_w;
    out->sprite_h = sprites.sprite_h;
    out->sprite_layers = sprites.sprite_layers;
}

TextStats text_stats(void) { return T.stats; }

void text_forget(void) {
    if (!T.face_count) return;
    memset(T.table, 0, sizeof *T.table * TABLE);
    T.stats.runs = T.stats.glyphs = T.stats.bytes = 0;
}

void text_make_room(void) {
    if (T.stats.runs > TEXT_MAX_RUNS / 2 || T.stats.glyphs > TEXT_MAX_GLYPHS / 2 || T.stats.bytes > TEXT_CACHE_BYTES / 2) text_forget();
}

// ---- layout ----

// The next character. A byte that is not part of correct UTF-8 becomes U+FFFD on its own.
static uint32_t decode(const char **at, const char *end) {
    const uint8_t *p = (const uint8_t *)*at;
    uint32_t c = p[0], n = c < 0x80 ? 0 : c >= 0xC2 && c < 0xE0 ? 1 : (c & 0xF0) == 0xE0 ? 2 : c >= 0xF0 && c < 0xF5 ? 3 : 9;
    if (n < 9 && (size_t)(end - *at) > n) {
        static const uint32_t LOWEST[4] = {0, 0x80, 0x800, 0x10000};
        uint32_t value = n ? c & (0x3Fu >> n) : c, good = 1;
        for (uint32_t i = 1; i <= n; i++) {
            good &= (p[i] & 0xC0) == 0x80;
            value = value << 6 | (p[i] & 0x3F);
        }
        if (good && value >= LOWEST[n] && value <= 0x10FFFF && (value < 0xD800 || value > 0xDFFF)) {
            *at += n + 1;
            return value;
        }
    }
    *at += 1;
    return 0xFFFD;
}

static bool is_dash(uint32_t c) { return c == '-' || c == 0x2010 || c == 0x2013 || c == 0x2014; }

// May a line end after character i? Not after a dash that starts a word, such as the minus in "-5", and not between two dashes.
static bool breaks_after(const uint32_t *c, uint32_t count, uint32_t i) {
    if (c[i] == ' ') return true;
    return is_dash(c[i]) && i > 0 && c[i - 1] != ' ' && i + 1 < count && !is_dash(c[i + 1]);
}

typedef struct { TextGlyph *out; uint32_t count, room, line, font; double limit, scale; int64_t widest; double column, push;                                          // push: 0 = left, 0.5 = middle, 1 = right
    TextPlace *places; const uint32_t *bytes; uint32_t place_count, place_cap; } Layout;                                      // places NULL: nobody asks for them. bytes: where each character begins

// How far the ink side of a glyph reaches when it is the last one of a line: kerning with the next line does not count.
static int64_t last_advance(const Face *face, const ShapedGlyph *g) { return g->advance ? face->glyphs[g->glyph].advance : 0; }

// Lays out one paragraph, the text between two \n, on as many lines as it needs.
static bool layout_paragraph(Layout *l, const uint32_t *characters, uint32_t count) {
    const Face *face = &T.faces[l->font];
    uint32_t n = count ? shaper_run(l->font, characters, count, T.shaped, MAX_SHAPED) : 0;
    if (n == UINT32_MAX) return false;
    const ShapedGlyph *g = T.shaped;
    uint32_t start = 0;
    do {
        int64_t pen = 0;
        uint32_t end = start, wrap_at = start;
        while (end < n) {                               // take one character with its accents at a time
            const uint32_t first = end;
            const bool space = characters[g[first].cluster] == ' ';
            int64_t width = pen;
            do {
                width = pen + last_advance(face, &g[end]);
                pen += g[end++].advance;
            } while (end < n && (g[end].cluster == g[first].cluster || g[end].advance == 0));
            if (!space && first > start && (double)width > l->limit) { end = first; break; }
            if (breaks_after(characters, count, g[end - 1].cluster)) wrap_at = end;
        }
        if (end < n && wrap_at > start) end = wrap_at;
        pen = 0;
        const uint32_t first = l->count;
        int64_t wide = 0;
        for (uint32_t i = start; i < end; pen += g[i++].advance) {
            if (characters[g[i].cluster] == ' ') continue;
            if (l->count == l->room) return false;
            T.stats.missing += g[i].glyph == 0;
            l->out[l->count++] = (TextGlyph){(uint16_t)g[i].glyph, (uint16_t)l->line, (float)((double)(pen + g[i].x) * l->scale),
                                             (float)((double)((int64_t)l->line * face->line_height + face->ascent - g[i].y) * l->scale)};
            if (pen + last_advance(face, &g[i]) > wide) wide = pen + last_advance(face, &g[i]);
        }
        if (wide > l->widest) l->widest = wide;
        if (l->places) {
            const double shift = l->push > 0 ? (l->column - (double)wide * l->scale) * l->push : 0;
            pen = 0;
            for (uint32_t i = start; i <= end; i++) {
                if (i < end || start == end || end == n) {               // behind the last character of a paragraph the caret can stand, too
                    if (l->place_count == l->place_cap) return false;
                    if (i == start || i == end || g[i].cluster != g[i - 1].cluster)
                        l->places[l->place_count++] = (TextPlace){l->bytes[i < n ? g[i].cluster : count], l->line, (float)((double)pen * l->scale + shift)};
                }
                if (i < end) pen += g[i].advance;
            }
        }
        for (uint32_t i = first; l->push > 0 && i < l->count; i++) l->out[i].x += (float)((l->column - (double)wide * l->scale) * l->push);
        l->line++;
        start = end;
    } while (start < n);
    return true;
}

const TextRun *text_layout(const char *utf8, float size, float wrap_width) { return text_layout_font(FONT_TEXT, utf8, size, wrap_width); }

const TextRun *text_layout_font(uint32_t font, const char *utf8, float size, float wrap_width) { return text_layout_aligned(font, utf8, size, wrap_width, TEXT_LEFT); }

uint32_t text_places(uint32_t font, const char *utf8, float size, float wrap_width, uint32_t align, TextPlace *out, uint32_t cap) {
    static uint32_t bytes[TEXT_MAX_BYTES + 2];
    const char *end = utf8 + strlen(utf8);
    if (font >= T.face_count || align > TEXT_RIGHT || end - utf8 > TEXT_MAX_BYTES || !(size > 0 && size <= 4096)) return 0;
    if (!(wrap_width > 0)) wrap_width = 0;
    const double scale = (double)size / T.faces[font].units_per_em;
    const uint32_t missing = T.stats.missing;
    // The glyphs go behind those of the cache, and nobody keeps them.
    Layout l = {.font = font, .out = T.pool + T.stats.glyphs, .room = TEXT_MAX_GLYPHS - T.stats.glyphs, .scale = scale, .limit = wrap_width ? wrap_width / scale + 0.5 : INFINITY,
                .column = wrap_width, .push = align * 0.5, .places = out, .bytes = bytes, .place_cap = cap};
    uint32_t count = 0;
    bool ok = true;
    for (const char *at = utf8; ok;) {
        const uint32_t from = (uint32_t)(at - utf8);
        const uint32_t c = at < end ? decode(&at, end) : 0;
        if (c == '\r') continue;
        bytes[count] = from;
        if (c && c != '\n') { T.characters[count++] = c == '\t' ? ' ' : c; continue; }
        ok = layout_paragraph(&l, T.characters, count);
        count = 0;
        if (!c) break;
    }
    T.stats.missing = missing;
    return ok ? l.place_count : 0;
}

const TextRun *text_layout_aligned(uint32_t font, const char *utf8, float size, float wrap_width, uint32_t align) {
    if (font >= T.face_count || !utf8 || align > TEXT_RIGHT) return NULL;
    const char *terminator = memchr(utf8, 0, TEXT_MAX_BYTES + 1);
    if (!terminator || !(size > 0 && size <= 4096)) { T.stats.refused++; return NULL; }
    if (!(wrap_width > 0)) wrap_width = 0;
    const uint32_t bytes = (uint32_t)(terminator - utf8);
    uint64_t h = hash_bytes(hash_bytes(hash_bytes(HASH_START ^ font ^ align << 8, utf8, bytes), &size, 4), &wrap_width, 4);
    const uint32_t hash = (uint32_t)(h ^ h >> 32);
    uint32_t slot = hash % TABLE;
    for (; T.table[slot]; slot = (slot + 1) % TABLE) {
        const Entry *e = &T.entries[T.table[slot] - 1];
        if (e->hash == hash && e->bytes == bytes && e->run.size == size && e->run.font == font && e->wrap_width == wrap_width && e->align == align && memcmp(T.text + e->text, utf8, bytes) == 0) return &e->run;
    }
    if (T.stats.runs == TEXT_MAX_RUNS || TEXT_CACHE_BYTES - T.stats.bytes < bytes) { T.stats.refused++; return NULL; }

    const Face *face = &T.faces[font];
    const double scale = (double)size / face->units_per_em;
    // Half a font unit of tolerance: a text always fits in the width that was measured for it.
    Layout l = {.font = font, .out = T.pool + T.stats.glyphs, .room = TEXT_MAX_GLYPHS - T.stats.glyphs, .scale = scale, .limit = wrap_width ? wrap_width / scale + 0.5 : INFINITY,
                .column = wrap_width, .push = align * 0.5};
    const uint32_t missing = T.stats.missing;
    uint32_t count = 0;
    for (const char *at = utf8;;) {
        uint32_t c = at < terminator ? decode(&at, terminator) : 0;
        if (c && c != '\n') {
            if (c != '\r') T.characters[count++] = c == '\t' ? ' ' : c;
            continue;
        }
        if (!layout_paragraph(&l, T.characters, count)) { T.stats.missing = missing; T.stats.refused++; return NULL; }
        count = 0;
        if (!c) break;
    }
    Entry *e = &T.entries[T.stats.runs++];
    *e = (Entry){{l.out, l.count, l.line, font, size, (float)((double)l.widest * scale), (float)((double)(l.line * (int64_t)face->line_height) * scale)},
                 hash, T.stats.bytes, bytes, wrap_width, align};
    memcpy(T.text + e->text, utf8, bytes);
    T.stats.bytes += bytes;
    T.stats.glyphs += l.count;
    T.table[slot] = (uint16_t)T.stats.runs;
    return &e->run;
}

// ---- drawing ----
enum { SNAP_BELOW = 48 };                               // pixels per em

// The local y closest to `y` that an upright transform puts between two rows of pixels.
static float whole_pixel(const Xform *f, float y) { return (floorf(f->m[4] * y + f->m[5] + 0.5f) - f->m[5]) / f->m[4]; }

void text_draw(DrawList *l, const TextRun *run, float x, float y, uint32_t color, uint16_t xform, uint16_t clip, TextMode mode) {
    if (!run) return;
    assert(xform < l->xform_count);
    const Xform *form = &l->xforms[xform];
    const Face *face = &T.faces[run->font];
    const float px = form->px_per_unit, px_per_em = px * run->size, em = run->size, unit = em / (float)face->units_per_em;
    if (!(px_per_em > 0)) return;
    const bool upright = form->m[1] == 0 && form->m[3] == 0 && form->m[0] > 0 && form->m[4] > 0;
    // Horizontal strokes of small upright text are sharp when the baseline is a whole pixel. Larger text may glide.
    const bool snap = upright && px_per_em < SNAP_BELOW && px_per_em >= FONT_BITMAP_MIN - 0.5f;

    if (mode == TEXT_OUTLINE || px_per_em > TEXT_MSDF_UP_TO) {
        for (uint32_t i = 0; i < run->glyph_count; i++) {
            const TextGlyph *g = &run->glyphs[i];
            const FontGlyph *f = &face->glyphs[g->glyph];
            if (!f->outline_w) continue;
            Inst *inst = draw_inst(l, K_OUTLINE, xform, clip, x + g->x + (float)f->outline_left * unit, y + g->y - (float)f->outline_top * unit,
                                   (float)f->outline_w * unit, (float)f->outline_h * unit, color);
            const uint32_t record = face->first_word + f->outline;
            inst->uv[0] = (uint16_t)record;
            inst->uv[1] = (uint16_t)(record >> 16);
            inst->uv[2] = (uint16_t)face->first_curve;
            inst->uv[3] = (uint16_t)(face->first_curve >> 16);
            inst->param = em;
        }
    } else if (px_per_em >= TEXT_BITMAP_BELOW) {
        // Two texels around the shape are half a pixel at the smallest size. The rest of the padding only keeps neighbours apart.
        enum { INSET = FONT_MSDF_PADDING - 2 };
        const float texel = em / FONT_MSDF_EM;
        for (uint32_t i = 0; i < run->glyph_count; i++) {
            const TextGlyph *g = &run->glyphs[i];
            const FontGlyph *f = &face->glyphs[g->glyph];
            if (!f->w) continue;
            float pen_y = snap ? whole_pixel(form, y + g->y) : y + g->y;
            Inst *inst = draw_inst(l, K_MSDF, xform, clip, x + g->x + (float)(f->left + INSET) * texel, pen_y - (float)(f->top - INSET) * texel,
                                   (float)(f->w - 2 * INSET) * texel, (float)(f->h - 2 * INSET) * texel, color);
            inst->uv[0] = (uint16_t)(f->x + INSET);
            inst->uv[1] = (uint16_t)(f->y + INSET);
            inst->uv[2] = (uint16_t)(f->x + f->w - INSET);
            inst->uv[3] = (uint16_t)(f->y + f->h - INSET);
            inst->param = FONT_MSDF_RANGE * texel;
            inst->tex = (uint16_t)run->font;
        }
    } else {
        // Upright text shows one texel on one pixel, at a quarter of a pixel horizontally: the letters keep their distances.
        int size = (int)(px_per_em + 0.5f);
        size = size < FONT_BITMAP_MIN ? FONT_BITMAP_MIN : size >= FONT_BITMAP_MIN + FONT_BITMAP_SIZES ? FONT_BITMAP_MIN + FONT_BITMAP_SIZES - 1 : size;
        const float texel = snap ? 1 / px : em / (float)size;
        for (uint32_t i = 0; i < run->glyph_count; i++) {
            const TextGlyph *g = &run->glyphs[i];
            const FontBitmap *f = &face->bitmaps[g->glyph * FONT_BITMAP_SIZES + (size - FONT_BITMAP_MIN)];
            if (!f->w) continue;
            float pen_x = x + g->x, pen_y = y + g->y;
            int phase = 0;
            if (snap) {
                float quarters = floorf((form->m[0] * pen_x + form->m[2]) * FONT_BITMAP_PHASES + 0.5f), whole = floorf(quarters / FONT_BITMAP_PHASES);
                phase = quarters - whole * FONT_BITMAP_PHASES > 0 ? (int)(quarters - whole * FONT_BITMAP_PHASES) : 0;   // 0 for NaN too
                pen_x = (whole - form->m[2]) / form->m[0];
                pen_y = whole_pixel(form, pen_y);
            }
            Inst *inst = draw_inst(l, K_BITMAP_GLYPH, xform, clip, pen_x + (float)f->left * texel, pen_y - (float)f->top * texel,
                                   f->w * texel, f->h * texel, color);
            inst->uv[0] = (uint16_t)(f->x + phase * f->w);
            inst->uv[1] = f->y;
            inst->uv[2] = (uint16_t)(f->x + (phase + 1) * f->w);
            inst->uv[3] = (uint16_t)(f->y + f->h);
            inst->tex = (uint16_t)run->font;
        }
    }
}
