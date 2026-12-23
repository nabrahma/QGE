// kb_text_shape says of itself that it is not safe with untrusted fonts. So it never sees one: the tables below are written
// here, from numbers that text.c has checked, and hold only what the game needs: characters, advances and kerning.
#include "text/shaper.h"
#include <assert.h>
#include <string.h>

#define KB_TEXT_SHAPE_NO_CRT              // no malloc and no files: kb can only use the memory it is given
#define KB_TEXT_SHAPE_IMPLEMENTATION
#include "kb_text_shape.h"

enum { RUN_MEMORY = 512 * 1024, SCRATCH_MEMORY = 256 * 1024 };   // for TEXT_MAX_BYTES characters; font_fuzz and a test check it

static struct {
    kbts_font          fonts[SHAPER_FONTS];
    kbts_shape_config *configs[SHAPER_FONTS];
    uint8_t           *run_memory, *scratch_memory;
} S;

// ---- the font for kb ----
typedef struct { uint8_t *at, *end; } Writer;
static void put16(Writer *w, uint32_t v) {
    assert(w->end - w->at >= 2 && v <= 0xFFFF);
    *w->at++ = (uint8_t)(v >> 8);
    *w->at++ = (uint8_t)v;
}
static void put32(Writer *w, uint32_t v) { put16(w, v >> 16); put16(w, v & 0xFFFF); }
static void put_tag(Writer *w, const char *tag) { for (int i = 0; i < 4; i++) *w->at++ = (uint8_t)tag[i]; }

enum { TABLES = 6, HEAD = 54, HHEA = 36, MAXP = 32, PAIRS_AT = 64 };   // PAIRS_AT: from the start of GPOS to its only subtable

static size_t gpos_size(const ShaperFont *f) {
    return PAIRS_AT + 16 + 2 * f->left_classes * f->right_classes + 10 + 2 * (6 + 2 * f->glyph_count);
}
static size_t cmap_size(const ShaperFont *f) { return 28 + 12 * f->char_count; }
static size_t sfnt_size(const ShaperFont *f) {
    return 12 + 16 * TABLES + HEAD + 2 + HHEA + MAXP + 4 * f->glyph_count + cmap_size(f) + gpos_size(f) + 2;   // each table ends at 4 bytes
}

// One feature, kern, in one script, DFLT, with one table of pairs by class.
static void write_gpos(Writer *w, const ShaperFont *f) {
    const uint8_t *start = w->at;
    put32(w, 0x00010000);
    put16(w, 10); put16(w, 30); put16(w, 44);                           // offsets of the three lists
    put16(w, 1); put_tag(w, "DFLT"); put16(w, 8);                       // scripts
    put16(w, 4); put16(w, 0);
    put16(w, 0); put16(w, 0xFFFF); put16(w, 1); put16(w, 0);
    put16(w, 1); put_tag(w, "kern"); put16(w, 8);                       // features
    put16(w, 0); put16(w, 1); put16(w, 0);
    put16(w, 1); put16(w, 4);                                           // lookups
    put16(w, 2); put16(w, 0); put16(w, 1); put16(w, PAIRS_AT - 48);
    while (w->at < start + PAIRS_AT) put16(w, 0);

    uint32_t coverage = 16 + 2 * f->left_classes * f->right_classes, left = coverage + 10, right = left + 6 + 2 * f->glyph_count;
    put16(w, 2); put16(w, coverage);
    put16(w, 4); put16(w, 0);                                           // the pair changes the advance of its left glyph
    put16(w, left); put16(w, right);
    put16(w, f->left_classes); put16(w, f->right_classes);
    for (uint32_t i = 0; i < f->left_classes * f->right_classes; i++) put16(w, (uint16_t)f->kerns[i]);
    put16(w, 2); put16(w, 1); put16(w, 0); put16(w, f->glyph_count - 1); put16(w, 0);
    for (int side = 0; side < 2; side++) {
        const uint8_t *class_of = side ? f->right_class : f->left_class;
        put16(w, 1); put16(w, 0); put16(w, f->glyph_count);
        for (uint32_t g = 0; g < f->glyph_count; g++) put16(w, class_of[g]);
    }
}

static void write_cmap(Writer *w, const ShaperFont *f) {
    put16(w, 0); put16(w, 1);
    put16(w, 3); put16(w, 10); put32(w, 12);                            // Windows, full Unicode
    put16(w, 12); put16(w, 0); put32(w, 16 + 12 * f->char_count); put32(w, 0); put32(w, f->char_count);
    for (uint32_t i = 0; i < f->char_count; i++) {
        put32(w, f->chars[i].codepoint);
        put32(w, f->chars[i].codepoint);
        put32(w, f->chars[i].glyph);
    }
}

static void write_sfnt(uint8_t *out, size_t bytes, const ShaperFont *f) {
    Writer directory = {out, out + 12 + 16 * TABLES}, w = {directory.end, out + bytes};
    put32(&directory, 0x00010000);
    put16(&directory, TABLES); put16(&directory, 64); put16(&directory, 2); put16(&directory, 32);
    for (int t = 0; t < TABLES; t++) {
        static const char *const TAGS[TABLES] = {"GPOS", "cmap", "head", "hhea", "hmtx", "maxp"};
        const uint8_t *start = w.at;
        switch (t) {
        case 0: write_gpos(&w, f); break;
        case 1: write_cmap(&w, f); break;
        case 2:
            for (int i = 0; i < HEAD / 2; i++) put16(&w, i == 0 ? 1 : i == 9 ? f->units_per_em : 0);
            break;
        case 3:
            for (int i = 0; i < HHEA / 2; i++) put16(&w, i == 0 ? 1 : i == 2 ? f->ascent : i == 17 ? f->glyph_count : 0);
            break;
        case 4:
            for (uint32_t g = 0; g < f->glyph_count; g++) { put16(&w, f->glyphs[g].advance); put16(&w, 0); }
            break;
        default:
            for (int i = 0; i < MAXP / 2; i++) put16(&w, i == 0 ? 1 : i == 2 ? f->glyph_count : 0);
            break;
        }
        put_tag(&directory, TAGS[t]);
        put32(&directory, 0);
        put32(&directory, (uint32_t)(start - out));
        put32(&directory, (uint32_t)(w.at - start));
        while ((w.at - out) % 4) put16(&w, 0);
    }
}

static bool add_font(Arena *permanent, const ShaperFont *f, uint32_t index) {
    kbts_font *font = &S.fonts[index];
    // kb copies what it needs into a block of its own, so the tables may sit in the memory that shaping uses later.
    kbts_load_font_state state = {0};
    int work_bytes = 0, font_bytes = 0;
    size_t bytes = sfnt_size(f);
    if (bytes > RUN_MEMORY) return false;
    write_sfnt(S.run_memory, bytes, f);
    if (kbts_LoadFont(font, &state, S.run_memory, (int)bytes, 0, &work_bytes, &font_bytes) != KBTS_LOAD_FONT_ERROR_NEED_TO_CREATE_BLOB) return false;
    void *kept = arena_push(permanent, (size_t)font_bytes, 16);
    if (!kept || work_bytes > SCRATCH_MEMORY) return false;
    kbts_PlaceBlob(font, &state, S.scratch_memory, kept);
    if (!kbts_FontIsValid(font)) return false;

    int config_bytes = kbts_SizeOfShapeConfig(font, KBTS_SCRIPT_LATIN, KBTS_LANGUAGE_DONT_KNOW);
    void *config = arena_push(permanent, (size_t)config_bytes, 16);
    if (!config) return false;
    S.configs[index] = kbts_PlaceShapeConfig(font, KBTS_SCRIPT_LATIN, KBTS_LANGUAGE_DONT_KNOW, config);   // Cyrillic shapes the same way
    return S.configs[index] != NULL;
}

bool shaper_init(Arena *permanent, const ShaperFont *fonts, uint32_t count) {
    memset(&S, 0, sizeof S);
    S.run_memory = arena_push(permanent, RUN_MEMORY, 16);
    S.scratch_memory = arena_push(permanent, SCRATCH_MEMORY, 16);
    if (!S.run_memory || !S.scratch_memory) return false;
    for (uint32_t i = 0; i < count; i++)
        if (!add_font(permanent, &fonts[i], i)) return false;
    return true;
}

uint32_t shaper_run(uint32_t font, const uint32_t *characters, uint32_t count, ShapedGlyph *out, uint32_t cap) {
    kbts_glyph_storage storage;
    kbts_InitializeGlyphStorageFixedMemory(&storage, S.run_memory, RUN_MEMORY);
    kbts_shape_scratchpad *scratchpad = kbts_PlaceShapeScratchpadFixedMemory(S.configs[font], S.scratch_memory, SCRATCH_MEMORY);
    for (uint32_t i = 0; i < count; i++)
        if (!kbts_PushGlyph(&storage, &S.fonts[font], (int)characters[i], NULL, (int)i)) return UINT32_MAX;
    kbts_glyph_iterator it;
    if (!scratchpad || kbts_ShapeDirect(scratchpad, &storage, KBTS_DIRECTION_LTR, &it) != KBTS_SHAPE_ERROR_NONE) return UINT32_MAX;
    uint32_t made = 0;
    for (kbts_glyph *g; kbts_GlyphIteratorNext(&it, &g); made++) {
        if (made == cap) return UINT32_MAX;
        out[made] = (ShapedGlyph){g->Id, (uint32_t)g->UserIdOrCodepointIndex, g->OffsetX, g->OffsetY, g->AdvanceX};
    }
    return made;
}
