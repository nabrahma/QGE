#include "base/test.h"
#include "text/text.h"
#include "text/font_blob.h"
#include "text/font_use.h"       // the steps of the fuzz target, so they also run where there is no libFuzzer
#include <math.h>
#define STBTT_STATIC
#define STB_TRUETYPE_IMPLEMENTATION
#include "stb_truetype.h"

// ---- helpers ----
typedef struct { uint8_t *data; size_t size; } File;

static File read_file(const char *path) {
    File file = {0};
    FILE *f = fopen(path, "rb");
    if (!f) { printf("cannot open %s\n", path); return file; }
    fseek(f, 0, SEEK_END);
    file.size = (size_t)ftell(f);
    rewind(f);
    file.data = malloc(file.size);
    if (!file.data || fread(file.data, 1, file.size, f) != file.size) file.size = 0;
    fclose(f);
    return file;
}

static File font;                 // the shipping font, cooked by this build
static Arena arena;
static DrawList list;

// A fresh text module with the shipping font, and an empty draw list.
static bool begin(void) {
    static _Alignas(16) uint8_t memory[TEXT_ARENA_BYTES], list_memory[1 << 20];
    if (!font.data) font = read_file(QGE_TEST_FONT);
    arena = arena_make(memory, sizeof memory);
    Arena a = arena_make(list_memory, sizeof list_memory);
    bool ok = font.size && draw_list_init(&list, &a, 4096, 64, 8) && text_init(&arena, font.data, font.size);
    CHECK(ok);
    return ok;
}

static float width_of(const char *s, float size) { return text_layout(s, size, 0)->width; }

static uint32_t encode(char *out, uint32_t c) {
    if (c < 0x80) { out[0] = (char)c; return 1; }
    uint32_t n = c < 0x800 ? 2 : c < 0x10000 ? 3 : 4;
    for (uint32_t i = n; i-- > 1; c >>= 6) out[i] = (char)(0x80 | (c & 0x3F));
    out[0] = (char)((0xF00u >> n & 0xF0) | c);
    return n;
}

// From samples/switchboard/shift_data.lua.
static const struct { const char *name, *number, *about, *small_print; } PEOPLE[] = {
    {"Ada Finch", "114", "Baker, Mill Lane", ""},           {"Tom Reyes", "207", "Oakhaven Mill", "Night foreman"},
    {"Tom Reyes", "270", "Oakhaven Mill", "Dismissed in March"}, {"Ilse Marr", "331", "Wife of Dr. Marr", ""},
    {"Dr. H. Marr", "332", "Physician", ""},                {"Peter Voss", "415", "Railway station", ""},
    {"June Okafor", "428", "School, headmistress", ""},     {"Sam Pell", "503", "Garage, Station Road", ""},
    {"Rosa Lind", "519", "Flower shop", ""},                {"Eli Crane", "602", "Church warden", ""},
    {"Mae Holt", "644", "Post office", ""},                 {"Walter Dunn", "710", "Night watch, quarry", ""},
};
static const struct { const char *text; int want; } CALLS[] = {
    {"The bakery, please. It's about a cake.", 1},          {"Get me the doctor's wife. Not the doctor.", 4},
    {"Tom Reyes at the mill. The one still working there.", 2}, {"Whoever watches the quarry at night.", 12},
    {"Anyone. I just want to hear who picks up.", 0},       {"Tom again. The other Tom. He'll know why.", 3},
};
enum { PERSON_COUNT = sizeof PEOPLE / sizeof *PEOPLE, CALL_COUNT = sizeof CALLS / sizeof *CALLS };

// ---- the font ----
TEST(text_font_loads_into_its_arena) {
    if (!begin()) return;
    CHECK(text_font_valid(font.data, font.size));
    DrawSources s = {.sprite_w = 7};
    text_sources(&s);
    CHECK(s.glyph_bitmaps && s.glyph_msdf && s.curves && s.bands);
    CHECK_EQ(s.sprite_w, 7);
    uint64_t content_hash;                              // the cook tool must write the same bytes on every system
    memcpy(&content_hash, font.data + 16, sizeof content_hash);
    test_digest("text_cooked_font", content_hash);

    static _Alignas(16) uint8_t small[1 << 20];
    Arena a = arena_make(small, sizeof small);
    CHECK(!text_init(&a, font.data, font.size));
    CHECK(!text_layout("not ready", 20, 0));
    text_draw(&list, NULL, 0, 0, ~0u, 0, 0, TEXT_AUTO);
    CHECK_EQ(list.inst_count, 0);
}

TEST(text_bad_fonts_are_refused) {
    File good = read_file(QGE_SOURCE "/tests/corpus/text_font_fuzz/small.qgeb");
    CHECK(good.size && use_font(good.data, good.size));
    if (!good.size) return;
    enum { HEADERS = 40 + sizeof(FontBlob) };
    for (size_t size = 0; size < good.size; size += size < HEADERS + 64 ? 4 : 4099) {
        uint8_t *cut = malloc(size + 1);                // of exactly this size, so AddressSanitizer sees a read past the end
        memcpy(cut, good.data, size);
        CHECK(!text_font_valid(cut, size));
        free(cut);
    }

    // A little less of everything: the last list, curve or glyph is now just outside, while the bytes there are still good.
    FontBlob *f = (void *)(good.data + 40);
    uint32_t *const counts[] = {&f->band_words, &f->curve_floats, &f->msdf_h, &f->bitmap_h};
    for (int i = 0; i < 4; i++) {
        const uint32_t old = *counts[i];
        *counts[i] -= i == 0 ? 1 : i == 1 ? 6 : 4;
        CHECK(!text_font_valid(good.data, good.size));
        *counts[i] = old;
    }
    FontBitmap *bitmaps = (void *)((uint8_t *)&f->bitmaps + f->bitmaps);
    for (uint32_t i = 0; i < f->glyph_count * FONT_BITMAP_SIZES; i++) {
        const uint16_t old = bitmaps[i].x;
        if (!bitmaps[i].w) continue;
        bitmaps[i].x = (uint16_t)(f->bitmap_w - 4 * bitmaps[i].w);              // the four phases just fit
        CHECK(text_font_valid(good.data, good.size));
        bitmaps[i].x++;
        CHECK(!text_font_valid(good.data, good.size));
        bitmaps[i].x = old;
        const uint8_t h = bitmaps[i].h;
        bitmaps[i].h = 0;                               // found by fuzzing: a width without a height
        CHECK(!text_font_valid(good.data, good.size));
        bitmaps[i].h = h;
    }

    static const uint32_t VALUES[] = {0, 1, 3, 0x7FFF, 0xFFFF, 0x10000, 0x7FFFFFFF, 0x80000000, 0xFFFFFFFF, 0x7FC00000};
    Pcg32 r;
    pcg32_seed(&r, 7, 1);
    int accepted = 0;
    for (uint32_t i = 0; i < 1200; i++) {               // first every number of the two headers, then numbers anywhere
        uint32_t old, value, word = i / 12, at = word < HEADERS / 4 ? word * 4 : pcg32_below(&r, (uint32_t)good.size / 4) * 4;
        memcpy(&old, good.data + at, 4);
        value = i % 12 < 10 ? VALUES[i % 12] : i % 12 == 10 ? old + 1 : old - 1;
        memcpy(good.data + at, &value, 4);
        if (text_font_valid(good.data, good.size) && (word < HEADERS / 4 || i % 16 == 0)) accepted += use_font(good.data, good.size);
        memcpy(good.data + at, &old, 4);
    }
    CHECK(accepted > 0);
    CHECK(use_font(good.data, good.size));
    free(good.data);
}

// Every line moves by what is left of its row, whole or half, and nothing else changes.
TEST(text_aligned_lines) {
    if (!begin()) return;
    static const char *const LINES[] = {"PERMIT OF ENTRY", "one", "", "Zo\xC3\xAB from the mill"};
    float wide[4];
    for (int i = 0; i < 4; i++) wide[i] = text_layout(LINES[i], 28, 0)->width;
    for (int column = 0; column <= 600; column += 600) for (uint32_t align = TEXT_LEFT; align <= TEXT_RIGHT; align++) {
        const char *all = "PERMIT OF ENTRY\none\n\nZo\xC3\xAB from the mill";
        const TextRun left = *text_layout(all, 28, (float)column), run = *text_layout_aligned(FONT_TEXT, all, 28, (float)column, align);
        CHECK(run.glyph_count == left.glyph_count && run.line_count == 4 && run.width == left.width && run.height == left.height);
        for (uint32_t i = 0; i < run.glyph_count; i++) {
            const uint32_t n = run.glyphs[i].line;
            const float want = left.glyphs[i].x + ((float)column - wide[n]) * 0.5f * (float)align;
            CHECK(fabsf(run.glyphs[i].x - want) < 0.01f && run.glyphs[i].y == left.glyphs[i].y && run.glyphs[i].glyph == left.glyphs[i].glyph);
        }
    }
    const TextRun *narrow = text_layout_aligned(FONT_TEXT, "PERMIT OF ENTRY", 28, 130, TEXT_RIGHT);          // it wraps first
    CHECK(narrow->line_count > 1 && narrow == text_layout_aligned(FONT_TEXT, "PERMIT OF ENTRY", 28, 130, TEXT_RIGHT));
    CHECK(!text_layout_aligned(FONT_TEXT, "a", 28, 0, 3));
}

TEST(text_places_for_a_caret) {                             // one before every character, where its glyph is, and one behind every paragraph
    if (!begin()) return;
    static TextPlace places[200];
    static const char *const TEXTS[] = {"", "a", "Zo\xC3\xAB  from the mill, AVA", "one\n\ntwo\r\nthree ", "a long line that has to be broken a few times before it ends"};
    for (size_t t = 0; t < sizeof TEXTS / sizeof *TEXTS; t++)
        for (int column = 0; column <= 150; column += 150) for (uint32_t align = TEXT_LEFT; align <= TEXT_RIGHT; align++) {
            const char *text = TEXTS[t];
            const TextRun *run = text_layout_aligned(FONT_TEXT, text, 28, (float)column, align);
            const uint32_t count = text_places(FONT_TEXT, text, 28, (float)column, align, places, 200);
            uint32_t n = 0, glyph = 0;
            for (const char *at = text;; at++) {
                if ((*at & 0xC0) == 0x80 || *at == '\r') continue;
                CHECK(n < count && places[n].byte == (uint32_t)(at - text));
                if (n && (uint8_t)*at > ' ') {
                    CHECK(places[n].line == run->glyphs[glyph].line && fabsf(places[n].x - run->glyphs[glyph].x) < 0.01f);
                    glyph++;
                } else glyph += (uint8_t)*at > ' ';
                n++;
                if (!*at) break;
            }
            CHECK(n == count && places[count - 1].line == run->line_count - 1 && glyph == run->glyph_count);
        }
    CHECK(text_places(FONT_TEXT, "abc", 28, 0, 0, places, 3) == 0 && text_places(FONT_TEXT, "abc", 28, 0, 0, places, 4) == 4);
}

// ---- shaping ----
static stbtt_fontinfo ttf;

// The x of every visible character as the font file itself says, read by a different program than the one in shaper.c.
static void check_positions(const uint32_t *characters, uint32_t count) {
    char text[TEXT_MAX_BYTES + 1];
    uint32_t bytes = 0, at = 0;
    for (uint32_t i = 0; i < count; i++) bytes += encode(text + bytes, characters[i]);
    text[bytes] = 0;
    const TextRun *run = text_layout(text, 1000, 0);    // 1000 units per em, so x is in font units
    CHECK(run != NULL);
    int pen = 0;
    for (uint32_t i = 0; run && i < count; i++) {
        int advance, bearing;
        if (characters[i] != ' ') {
            if (at >= run->glyph_count || run->glyphs[at].x != (float)pen) {
                printf("  \"%s\", character %u: x is not %d\n", text, i, pen);
                CHECK(!"position");
                return;
            }
            at++;
        }
        stbtt_GetCodepointHMetrics(&ttf, (int)characters[i], &advance, &bearing);
        pen += advance + (i + 1 < count ? stbtt_GetCodepointKernAdvance(&ttf, (int)characters[i], (int)characters[i + 1]) : 0);
    }
    if (run) CHECK_EQ(at, run->glyph_count);
}

TEST(text_kerning_is_that_of_the_font) {
    File file = read_file(QGE_SOURCE "/assets/fonts/noto-sans.ttf");
    if (!file.size || !begin() || !stbtt_InitFont(&ttf, file.data, 0)) { CHECK(!"font file"); return; }
    CHECK(width_of("AV", 100) < width_of("A", 100) + width_of("V", 100) - 1);
    static const char LEFT[] = "AFLPTVWYabfkorvwy-.,\"' 17";
    uint32_t c[256];
    for (const char *left = LEFT; *left; left++) {      // each of these before and after all of ASCII
        uint32_t n = 0;
        for (uint32_t right = ' '; right < 0x7F; right++) { c[n++] = (uint8_t)*left; c[n++] = right; }
        check_positions(c, n);
    }
    for (uint32_t left = 0x410; left < 0x450; left += 5) {
        uint32_t n = 0;
        for (uint32_t right = 0x410; right < 0x450; right++) { c[n++] = left; c[n++] = right; }
        check_positions(c, n);
    }
    free(file.data);
}

TEST(text_positions_are_equal_everywhere) {
    if (!begin()) return;
    uint64_t hash = HASH_START;
    for (int i = 0; i < PERSON_COUNT + CALL_COUNT; i++) {
        const TextRun *run = i < PERSON_COUNT ? text_layout(PEOPLE[i].about, 24, 130) : text_layout(CALLS[i - PERSON_COUNT].text, 32, 540);
        hash = hash_bytes(hash, run->glyphs, run->glyph_count * sizeof *run->glyphs);
        hash = hash_bytes(hash, &run->width, 2 * sizeof(float));
    }
    test_digest("text_positions", hash);
}

// ---- lines ----

// The visible characters of a text with | where a new line starts.
static const char *lines(const char *text, float width) {
    static char out[2 * TEXT_MAX_BYTES];
    const TextRun *run = text_layout(text, 20, width);
    uint32_t n = 0, line = 0, g = 0;
    for (const char *p = text; *p; p++) {
        if (strchr(" \t\r\n", *p)) continue;
        for (; g < run->glyph_count && line < run->glyphs[g].line; line++) out[n++] = '|';
        out[n++] = *p;
        g++;
    }
    for (; line + 1 < run->line_count; line++) out[n++] = '|';
    out[n] = 0;
    CHECK_EQ(g, run->glyph_count);
    return out;
}

static void check_lines(const char *text, const char *as_wide_as, const char *expected) {
    const char *got = lines(text, as_wide_as ? width_of(as_wide_as, 20) : 0);
    if (strcmp(got, expected)) printf("  \"%s\" became \"%s\", not \"%s\"\n", text, got, expected);
    CHECK(strcmp(got, expected) == 0);
}

TEST(text_breaks_lines_at_spaces_and_hyphens) {
    if (!begin()) return;
    check_lines("one two three", "one two three", "onetwothree");
    check_lines("one two three", "one two", "onetwo|three");
    check_lines("one two three", "one tw", "one|two|three");
    check_lines("one    two", "one", "one|two");
    check_lines("one    ", "one", "one");               // spaces at the end hang over
    check_lines("one\ttwo\r\nthree", "one tw", "one|two|three");
    check_lines("a well-known man", "a well-kn", "awell-|known|man");
    check_lines("minus -55", "minus -", "minus|-55");
    check_lines("aaa--bbb", "aaa--", "aaa--|bbb");
    check_lines("aaa--bbb", "bbb-", "aaa-|-bbb");       // only because nothing else fits
    check_lines("a\n\nb\n", NULL, "a||b|");
    check_lines("", NULL, "");
    check_lines("an incomprehensible word", "incomp", "an|incomp|rehensi|ble|word");
    check_lines("wide", ".", "w|i|d|e");                // always at least one character
    const TextRun *empty = text_layout("", 20, 0);
    CHECK(empty->line_count == 1 && empty->height > 20 && empty->width == 0);
}

// Where the lines must start, found by measuring pieces of the text, each laid out alone.
static uint32_t next_line(const char *s, uint32_t start, uint32_t n, float width) {
    char piece[128];
    uint32_t best = 0, longest = start + 1;
    for (uint32_t end = start + 1; end <= n; end++) {
        memcpy(piece, s + start, end - start);
        piece[end - start] = 0;
        if (text_stats().runs > TEXT_MAX_RUNS - 2) text_forget();
        if (width_of(piece, 20) > width) break;
        longest = end;
        bool dash = s[end - 1] == '-' && end - 1 > 0 && s[end - 2] != ' ' && end < n && s[end] != '-';
        if (end == n || (s[end - 1] == ' ' && s[end] != ' ') || dash) best = end;
    }
    return best ? best : longest;
}

TEST(text_line_breaks_match_measured_pieces) {
    if (!begin()) return;
    Pcg32 r;
    pcg32_seed(&r, 3, 1);
    for (int round = 0; round < 40; round++) {
        char s[64], piece[64];
        const uint32_t n = 20 + pcg32_below(&r, 40);
        for (uint32_t i = 0; i < n; i++) s[i] = "AVTo.Wyeimr-  - "[pcg32_below(&r, 16)];
        s[n] = 0;
        const float width = 15 + (float)pcg32_below(&r, 200);
        text_forget();
        TextGlyph got[64];
        const TextRun *run = text_layout(s, 20, width);
        const uint32_t count = run->glyph_count, line_count = run->line_count;
        memcpy(got, run->glyphs, count * sizeof *got);

        uint32_t line = 0, at = 0;
        bool same = true;
        for (uint32_t start = 0; start < n; line++) {
            uint32_t end = next_line(s, start, n, width);
            memcpy(piece, s + start, end - start);
            piece[end - start] = 0;
            run = text_layout(piece, 20, 0);
            for (uint32_t i = 0; i < run->glyph_count; i++, at++)
                same = same && at < count && got[at].line == line && got[at].glyph == run->glyphs[i].glyph && got[at].x == run->glyphs[i].x;
            start = end;
        }
        if (!same || at != count || line != line_count) printf("  \"%s\" at width %g\n", s, (double)width);
        CHECK(same && at == count && line == line_count);
    }
}

// ---- the cache and its limits ----
TEST(text_is_laid_out_once) {
    if (!begin()) return;
    const TextRun *a = text_layout("INCOMING CALL", 28, 540);
    const size_t used = arena.pos;
    CHECK(a == text_layout("INCOMING CALL", 28, 540));
    CHECK(a != text_layout("INCOMING CALL", 28, 541));
    CHECK(a != text_layout("INCOMING CALL", 29, 540));
    CHECK(a != text_layout("INCOMING CALl", 28, 540));
    CHECK(text_layout("x", 20, 0) == text_layout("x", 20, -1));
    CHECK_EQ(text_stats().runs, 5);
    CHECK_EQ(text_stats().refused, 0);

    char s[TEXT_MAX_BYTES + 2];
    uint32_t added = 0;
    for (; added < 2 * TEXT_MAX_RUNS; added++) {
        snprintf(s, sizeof s, "text %u", added);
        if (!text_layout(s, 20, 0)) break;
    }
    CHECK_EQ(added, TEXT_MAX_RUNS - 5);
    CHECK_EQ(text_stats().refused, 1);
    CHECK(a == text_layout("INCOMING CALL", 28, 540));  // what is in the cache still works
    text_forget();
    CHECK(text_layout("INCOMING CALL", 28, 540) != NULL);
    CHECK_EQ(text_stats().runs, 1);

    memset(s, 'n', sizeof s);
    s[TEXT_MAX_BYTES + 1] = 0;
    CHECK(!text_layout(s, 20, 0));                      // one byte too long
    CHECK(!text_layout("size", 0, 0) && !text_layout("size", NAN, 0) && !text_layout("size", INFINITY, 0));
    s[TEXT_MAX_BYTES] = 0;
    text_forget();
    for (added = 0; text_layout(s, 20, (float)(added + 1)); added++) {}
    CHECK_EQ(added, TEXT_MAX_GLYPHS / TEXT_MAX_BYTES);
    CHECK_EQ(arena.pos, used);                          // nothing is allocated after text_init
}

TEST(text_unknown_characters_are_boxes) {
    if (!begin()) return;
    const TextRun *run = text_layout("\xE6\x97\xA5\xE6\x9C\xAC\xE8\xAA\x9E\xE3\x81\xAE\xE6\x89\x8B\xE7\xB4\x99", 20, 0);   // six Japanese characters
    CHECK_EQ(run->glyph_count, 6);
    CHECK_EQ(text_stats().missing, 6);
    for (uint32_t i = 0; i < run->glyph_count; i++) CHECK_EQ(run->glyphs[i].glyph, 0);
    for (int scale = 0; scale < 3; scale++) {           // drawn as boxes by every method
        draw_list_clear(&list);
        text_draw(&list, run, 0, 0, ~0u, draw_xform(&list, 0, 0, 0, scale == 0 ? 0.5f : scale == 1 ? 2 : 50, 0, 0), 0, TEXT_AUTO);
        CHECK_EQ(list.inst_count, 6);
    }
    run = text_layout("\xE6\x97\xA5\xE6\x9C\xAC\xE8\xAA\x9E\xE3\x81\xAE\xE6\x89\x8B\xE7\xB4\x99", 20, run->width / 2);
    CHECK_EQ(run->line_count, 2);
    CHECK_EQ(text_stats().missing, 12);
    static const struct { const char *text; uint32_t boxes; } BROKEN[] = {
        {"\xFF", 1}, {"a\x80" "b", 1}, {"\xC0\x80", 2}, {"\xE3\x81", 2}, {"\xED\xA0\x80", 3}, {"\xF4\x90\x80\x80", 4}, {"\xF0\x9F\x98\x80", 1}, {"\xC3\xA9", 0},
    };
    for (size_t i = 0; i < sizeof BROKEN / sizeof *BROKEN; i++) {
        uint32_t before = text_stats().missing;
        CHECK(text_layout(BROKEN[i].text, 20, 0) != NULL);
        CHECK_EQ(text_stats().missing - before, BROKEN[i].boxes);
    }
}

// ---- Chinese and Japanese ----
static File letters;                                       // of tests/corpus/text_letters_fuzz
static bool begin_letters(void) {
    if (!begin()) return false;
    if (!letters.data) letters = read_file(QGE_SOURCE "/tests/corpus/text_letters_fuzz/small.qgeb");
    const bool ok = letters.size && text_letters(letters.data, letters.size);
    text_language("");
    CHECK(ok);
    return ok;
}

TEST(text_letters_stand_beside_the_font) {
    if (!begin_letters()) return;
    const TextRun *run = text_layout("r日本r", 1000, 0);
    const float r = width_of("r", 1000);
    CHECK(run && run->glyph_count == 4 && text_stats().missing == 0);
    CHECK(!(run->glyphs[0].glyph & TEXT_LETTER) && run->glyphs[1].glyph & TEXT_LETTER && run->glyphs[2].glyph & TEXT_LETTER && run->glyphs[0].glyph == run->glyphs[3].glyph);
    CHECK(run->glyphs[1].glyph != run->glyphs[2].glyph);
    CHECK(run->glyphs[2].x == run->glyphs[1].x + 1000 && run->glyphs[3].x == run->glyphs[1].x + 2000);       // one em each
    CHECK(run->width > 2000 + r && run->width < 2000 + 2.2f * r);
    for (int k = 0; k < 4; k++) {                          // small, middle, large, lens: with letters and without
        draw_list_clear(&list);
        text_draw(&list, text_layout("r日本r", 20, 0), 3, 3, ~0u, draw_xform(&list, 0, 0, 0, (float[]){0.5f, 2, 40, 1}[k], 0, 0), 0, k == 3 ? TEXT_OUTLINE : TEXT_AUTO);
        CHECK_EQ(list.inst_count, 4);
    }
    CHECK(text_letters(NULL, 0));
    text_layout("r日本r", 20, 0);
    CHECK_EQ(text_stats().missing, 2);
    CHECK(!text_letters(font.data, font.size));            // a font is none, and letters are no font
    CHECK(!text_init(&arena, letters.data, letters.size));
}

TEST(text_letters_have_the_form_of_the_language) {
    static const struct { const char *code; LetterForm form; } CODES[] = {
        {"ja", LETTERS_JAPANESE}, {"ja-JP", LETTERS_JAPANESE}, {"zh", LETTERS_SIMPLIFIED}, {"zh-CN", LETTERS_SIMPLIFIED}, {"zh_Hans", LETTERS_SIMPLIFIED}, {"zh-TW", LETTERS_TRADITIONAL},
        {"ZH-HK", LETTERS_TRADITIONAL}, {"zh-Hant-MO", LETTERS_TRADITIONAL}, {"", LETTERS_AS_WRITTEN}, {"de", LETTERS_AS_WRITTEN}, {"jam", LETTERS_AS_WRITTEN}, {"zha", LETTERS_AS_WRITTEN},
    };
    for (size_t i = 0; i < sizeof CODES / sizeof *CODES; i++) CHECK_EQ(letter_form(CODES[i].code), CODES[i].form);
    if (!begin_letters()) return;
    uint16_t glyph[4];
    static const char *const LANGUAGES[] = {"", "ja", "zh-CN", "zh-TW"};
    for (int i = 0; i < 4; i++) text_language(LANGUAGES[i]), glyph[i] = text_layout("直", 20, 0)->glyphs[0].glyph;
    CHECK(glyph[0] == glyph[1] && glyph[1] != glyph[2]);   // the game is a Japanese one
    text_language("");
}

TEST(text_quotes_belong_to_those_beside_them) {
    if (!begin_letters()) return;
    #define IS_LETTER(text, i) (text_layout(text, 20, 0)->glyphs[i].glyph & TEXT_LETTER)
    CHECK(IS_LETTER("日“r”", 1) && IS_LETTER("日“r”", 3) && IS_LETTER("“日”", 0) && IS_LETTER("日……", 1));
    CHECK(!IS_LETTER("“r”", 0) && !IS_LETTER("Tom’s 日", 3) && IS_LETTER("Tom’s 日", 5));
    CHECK(!IS_LETTER("“r”\n日", 0));                       // every paragraph for itself
    #undef IS_LETTER
}

TEST(text_letters_break_as_they_should) {
    static const struct { uint32_t before, after; bool may; } PAIRS[] = {
        {0x65E5, 0x672C, true}, {0x65E5, 0x3002, false}, {0x3002, 0x65E5, true}, {0x300C, 0x65E5, false}, {0x65E5, 0x300C, true}, {0x65E5, 0x300D, false}, {0x30A2, 0x30FC, false},
        {0x65E5, 0x3063, false}, {0x65E5, 'A', true}, {'A', 0x65E5, true}, {0x65E5, ',', false}, {'(', 0x65E5, false}, {0x65E5, ' ', false}, {0x65E5, 0x2026, false}, {0xFF08, 0x65E5, false},
    };
    for (size_t i = 0; i < sizeof PAIRS / sizeof *PAIRS; i++) CHECK_EQ(line_may_break(PAIRS[i].before, PAIRS[i].after), PAIRS[i].may);
    if (!begin_letters()) return;
    static const char TEXT[] = "日本「日本、アア。」直日「直」。rrr rr日、本本……日「「直」」日";
    for (float width = 60; width < 700; width += 7) {      // the widest pair that may not be cut has six letters
        TextPlace places[128];
        const TextRun *run = text_layout(TEXT, 10, width);
        const uint32_t count = text_places(FONT_TEXT, TEXT, 10, width, TEXT_LEFT, places, 128);
        CHECK(run && count > 1 && run->width <= width + 0.01f);
        for (uint32_t i = 1; i < count; i++) {
            if (places[i].line == places[i - 1].line) continue;
            const char *after = TEXT + places[i].byte, *before = TEXT + places[i - 1].byte, *const end = TEXT + sizeof TEXT - 1;
            if (*before == ' ') continue;
            CHECK(line_may_break(text_decode(&before, end), text_decode(&after, end)));
        }
    }
    CHECK_EQ(text_layout("\u3000日本", 10, 0)->glyph_count, 2);   // the wide space has no ink, but it is as wide as a letter
    CHECK(text_layout("\u3000日本", 10, 0)->width == 30 && text_layout("日本\u3000", 10, 0)->width == 20);
}

TEST(text_bad_letters_are_refused) {
    if (!begin_letters()) return;
    File bad = read_file(QGE_SOURCE "/tests/corpus/text_letters_fuzz/small.qgeb"), under = read_file(QGE_SOURCE "/tests/corpus/text_font_fuzz/small.qgeb");
    CHECK(bad.size && under.size && use_letters(under.data, under.size, bad.data, bad.size));
    Pcg32 r;
    pcg32_seed(&r, 3, 1);
    int accepted = 0;
    for (uint32_t i = 0; i < 1500; i++) {
        const uint32_t words = 40 / 4 + sizeof(FontBlob) / 4, at = 4 * (i < 4 * words ? i / 4 : pcg32_below(&r, (uint32_t)bad.size / 4));
        const uint32_t value = (uint32_t[]){0, 1, 0xFFFFFFFF, pcg32_next(&r)}[i % 4];
        uint32_t old;
        memcpy(&old, bad.data + at, 4);
        memcpy(bad.data + at, &value, 4);
        accepted += use_letters(under.data, under.size, bad.data, bad.size);
        memcpy(bad.data + at, &old, 4);
    }
    CHECK(accepted > 0);
    begin();                                               // nobody reads the letters after they are gone
    free(bad.data);
    free(under.data);
}

TEST(text_longest_texts_of_any_script_fit) {
    if (!begin()) return;
    static const uint32_t RANGES[][2] = {               // scripts that the shaper reorders, joins, splits or reads right to left
        {0x20, 0x7E}, {0xA0, 0x17F}, {0x300, 0x36F}, {0x400, 0x4FF}, {0x590, 0x5FF}, {0x600, 0x6FF}, {0x900, 0x97F}, {0xE00, 0xE7F}, {0x1100, 0x11FF},
        {0x1780, 0x17FF}, {0x2000, 0x206F}, {0x3040, 0x30FF}, {0xAC00, 0xD7A3}, {0xFE00, 0xFE0F}, {0x1F1E6, 0x1F64F}, {0x20, 0x10FFFF},
    };
    enum { RANGE_COUNT = sizeof RANGES / sizeof *RANGES };
    Pcg32 r;
    pcg32_seed(&r, 11, 1);
    for (int round = 0; round < 2 * RANGE_COUNT; round++) {
        char s[TEXT_MAX_BYTES + 8];
        uint32_t n = 0;
        while (n + 4 <= TEXT_MAX_BYTES) {               // the second time around, letters between them
            const uint32_t *range = RANGES[round >= RANGE_COUNT && n % 3 ? 0 : round % RANGE_COUNT];
            uint32_t c = range[0] + pcg32_below(&r, range[1] - range[0] + 1);
            if (c < 0xD800 || c > 0xDFFF) n += encode(s + n, c);
        }
        s[n] = 0;
        text_forget();
        const TextRun *run = text_layout(s, 20, round & 1 ? 0 : 300);
        CHECK(run != NULL);
        for (uint32_t i = 0; run && i < run->glyph_count; i++)
            if (!(run->glyphs[i].x >= -20 && run->glyphs[i].x <= run->width + 20 && run->glyphs[i].line < run->line_count)) { CHECK(!"glyph outside its text"); break; }
        if (run && !(round & 1)) CHECK(run->width <= 300.01f);
    }
    CHECK_EQ(text_stats().refused, 0);
}

// ---- drawing ----
static const char REQUEST[] = "Tom Reyes at the mill. The one still working there. \xD0\x96\xD0\xB4\xD1\x91\xD0\xBC \xC3\xA0 l'h\xC3\xB4tel.";

TEST(text_zoom_never_wraps_again) {
    if (!begin()) return;
    static const struct { int w, h; } SCREENS[] = {{1280, 720}, {1280, 800}, {1920, 1080}, {2560, 1440}, {3840, 2160}};
    const TextRun *run = text_layout(REQUEST, 32, 540);
    CHECK_EQ(run->line_count, 2);
    uint64_t hash = HASH_START;
    for (int i = 0; i < 5 + 60; i++) {                  // the five screens, then a slow zoom to 60 times
        float scale = i < 5 ? fminf((float)SCREENS[i].w / 1920, (float)SCREENS[i].h / 1080) : 0.2f * powf(1.1f, (float)(i - 5));
        draw_list_clear(&list);
        uint16_t xform = draw_xform(&list, 100.3f, 50.7f, 0, scale, 0, 0);
        CHECK(text_layout(REQUEST, 32, 540) == run);
        text_draw(&list, run, 40, 110, ~0u, xform, 0, TEXT_AUTO);
        CHECK_EQ(list.inst_count, run->glyph_count);
        const float slack = 32 * 0.12f + 1.5f / scale;  // side bearings, padding and pixel rounding
        for (uint32_t g = 0; g < list.inst_count; g++) {
            const Inst *inst = &list.insts[g];
            const TextGlyph *at = &run->glyphs[g];
            if (inst->x < 40 + at->x - slack || inst->x > 40 + at->x + slack || inst->y > 110 + at->y || inst->y < 110 + at->y - 40 - slack) { CHECK(!"glyph moved"); break; }
        }
        if (i < 5) hash = hash_bytes(hash, list.insts, list.inst_count * sizeof(Inst));
    }
    test_digest("text_instances", hash);
}

TEST(text_method_follows_pixels_per_em) {
    if (!begin()) return;
    static const struct { float px; TextMode mode; uint8_t kind; } CASES[] = {
        {4, TEXT_AUTO, K_BITMAP_GLYPH}, {15.9f, TEXT_AUTO, K_BITMAP_GLYPH}, {16, TEXT_AUTO, K_MSDF}, {512, TEXT_AUTO, K_MSDF},
        {513, TEXT_AUTO, K_OUTLINE}, {6, TEXT_OUTLINE, K_OUTLINE}, {100, TEXT_OUTLINE, K_OUTLINE},
    };
    DrawSources s = {0};
    text_sources(&s);
    for (size_t i = 0; i < sizeof CASES / sizeof *CASES; i++)
        for (int size = 1; size <= 64; size *= 8) {     // the size on paper does not matter, only pixels
            draw_list_clear(&list);
            text_draw(&list, text_layout("Ag. \xD0\x96", (float)size, 0), 5, 5, 0xFF102030, draw_xform(&list, 9, 9, 100, CASES[i].px / (float)size, 0, 0), 0, CASES[i].mode);
            CHECK_EQ(list.inst_count, 4);
            for (uint32_t g = 0; g < list.inst_count; g++) {
                CHECK_EQ(list.insts[g].kind, CASES[i].kind);
                CHECK_EQ(list.insts[g].color, 0xFF102030);
                use_instance(&s, &list.insts[g]);
            }
        }
}

static bool whole(float v) { return fabsf(v - floorf(v + 0.5f)) < 1.0f / 64; }

TEST(text_small_upright_glyphs_sit_on_pixels) {
    if (!begin()) return;
    for (int i = 0; i < 48; i++) {
        const float scale = 0.7f + 0.11f * (float)i;    // 4 to 35 pixels per em
        draw_list_clear(&list);
        uint16_t xform = draw_xform(&list, 200 + 0.13f * (float)i, 90 + 0.29f * (float)i, 0, scale, 0, 0);
        text_draw(&list, text_layout("Dismissed in March", 6, 0), 11.7f, 3.1f, ~0u, xform, 0, TEXT_AUTO);
        const float *m = list.xforms[xform].m;
        for (uint32_t g = 0; g < list.inst_count; g++) {
            const Inst *inst = &list.insts[g];
            const float left = m[0] * inst->x + m[2], top = m[4] * inst->y + m[5];
            if (inst->kind == K_BITMAP_GLYPH) {         // one texel is one pixel
                CHECK(whole(left) && whole(top));
                CHECK(fabsf(inst->w * scale - (float)(inst->uv[2] - inst->uv[0])) < 0.01f && fabsf(inst->h * scale - (float)(inst->uv[3] - inst->uv[1])) < 0.01f);
            }
        }
        // All baselines are the same whole pixel: 'D' and 'M' have flat feet, so their rectangles end at the same height.
        CHECK(list.inst_count == 16);
        const Inst *d = &list.insts[0], *big_m = &list.insts[11];
        CHECK(fabsf((d->y + d->h - big_m->y - big_m->h) * scale) < 0.01f);
    }
}

TEST(text_small_glyphs_use_the_nearest_quarter_pixel) {
    if (!begin()) return;
    int first_u = 0, width = 0, first_x = 0;
    for (int i = 0; i < 100; i++) {
        draw_list_clear(&list);
        text_draw(&list, text_layout("l", 10, 0), 20 + 0.01f * (float)i, 5, ~0u, 0, 0, TEXT_AUTO);
        const Inst *inst = &list.insts[0];
        if (i == 0) { first_u = inst->uv[0]; first_x = (int)inst->x; width = inst->uv[2] - inst->uv[0]; }
        const int quarters = (i * 4 + 50) / 100;
        if (i % 25 == 12 || i % 25 == 13) continue;     // halfway between two
        CHECK_EQ(inst->uv[0], first_u + quarters % 4 * width);
        CHECK_EQ(inst->x, first_x + quarters / 4);
    }
}

// ---- outlines ----
TEST(text_outline_bands_leave_nothing_out) {
    if (!begin()) return;
    DrawSources s = {0};
    text_sources(&s);
    static uint32_t all[3 + 2 + 4096];                  // the same glyph with one row and one column that hold every curve
    Pcg32 r;
    pcg32_seed(&r, 5, 1);
    uint64_t hash = HASH_START;
    float worst = 0;
    draw_list_clear(&list);
    const TextRun *run = text_layout("Rag&8@%\xC3\xA5\xD0\x96\xD1\x84\xD1\x89-.", 100, 0);
    text_draw(&list, run, 0, 0, ~0u, 0, 0, TEXT_OUTLINE);
    CHECK_EQ(list.inst_count, run->glyph_count);
    for (uint32_t g = 0; g < list.inst_count; g++) {
        const Inst *inst = &list.insts[g];
        const uint32_t *record = s.bands + (inst->uv[0] | (uint32_t)inst->uv[1] << 16);
        const uint32_t rows = record[0] & 0xFFFF, columns = record[0] >> 16;
        uint32_t first = ~0u, last = 0;                 // a glyph's curves are neighbours in the buffer
        for (uint32_t b = 0; b < rows + columns; b++)
            for (uint32_t i = 0; i < (record[3 + b] & 0xFFFF); i++) {
                uint32_t c = record[(record[3 + b] >> 16) + i];
                first = c < first ? c : first;
                last = c > last ? c : last;
            }
        const uint32_t n = last - first + 1;
        CHECK(n <= 2048);
        all[0] = 1 | 1 << 16;
        all[1] = all[2] = 0;
        all[3] = n | 5 << 16;
        all[4] = n | (5 + n) << 16;
        for (int axis = 0; axis < 2; axis++)            // sorted by their furthest point, by insertion
            for (uint32_t i = 0; i < n; i++) {
                const float *p = s.curves + 6 * (size_t)(first + i) + axis;
                float key = fmaxf(p[0], fmaxf(p[2], p[4]));
                uint32_t *sorted = all + 5 + (uint32_t)axis * n, at = i;
                for (; at > 0; at--) {
                    const float *q = s.curves + 6 * (size_t)sorted[at - 1] + axis;
                    if (fmaxf(q[0], fmaxf(q[2], q[4])) >= key) break;
                    sorted[at] = sorted[at - 1];
                }
                sorted[at] = first + i;
            }
        DrawSources slow = s;
        slow.bands = all;
        const uint16_t record_0[4] = {0};
        for (int i = 0; i < 120; i++) {
            const float x = (float)pcg32_below(&r, 4096) / 4096 * inst->w / 100, y = (float)pcg32_below(&r, 4096) / 4096 * inst->h / 100;
            const float px = (float)(8 << pcg32_below(&r, 9));
            const float a = text_outline_coverage(&s, inst->uv, x, y, px), b = text_outline_coverage(&slow, record_0, x, y, px);
            worst = fmaxf(worst, fabsf(a - b));
            hash = hash_bytes(hash, &a, sizeof a);
        }
    }
    CHECK(worst < 1e-4f);
    test_digest("text_outline_coverage", hash);
}

TEST(text_outline_fills_the_area_of_the_glyph) {
    if (!begin()) return;
    DrawSources s = {0};
    text_sources(&s);
    draw_list_clear(&list);
    text_draw(&list, text_layout("I8\xD0\x96g", 1, 0), 0, 0, ~0u, 0, 0, TEXT_OUTLINE);
    for (uint32_t g = 0; g < list.inst_count; g++) {
        const Inst *inst = &list.insts[g];
        const uint32_t *record = s.bands + (inst->uv[0] | (uint32_t)inst->uv[1] << 16);
        static uint8_t seen[65536];
        memset(seen, 0, sizeof seen);
        double area = 0, covered = 0;                   // Green's theorem over every curve once, in square ems
        for (uint32_t b = 0; b < (record[0] & 0xFFFF) + (record[0] >> 16); b++)
            for (uint32_t i = 0; i < (record[3 + b] & 0xFFFF); i++) {
                uint32_t c = record[(record[3 + b] >> 16) + i];
                if (seen[c]++) continue;
                const float *p = s.curves + 6 * (size_t)c;
                double x1 = p[0], y1 = p[1], x2 = p[2], y2 = p[3], x3 = p[4], y3 = p[5];
                area += (2 * (x1 * y2 - x2 * y1) + 2 * (x2 * y3 - x3 * y2) + (x1 * y3 - x3 * y1)) / 6;
            }
        enum { EM = 64 };
        for (int y = 0; y < (int)(inst->h * EM); y++)
            for (int x = 0; x < (int)(inst->w * EM); x++)
                covered += (double)text_outline_coverage(&s, inst->uv, ((float)x + 0.5f) / EM, ((float)y + 0.5f) / EM, EM) / (EM * EM);
        if (fabs(covered / fabs(area) - 1) > 0.01) printf("  glyph %u covers %g, its area is %g\n", g, covered, fabs(area));
        CHECK(fabs(covered / fabs(area) - 1) <= 0.01);
    }
}

// ---- on a GPU ----
enum { PAGE_W = 960, PAGE_H = 540, PAGE_BYTES = PAGE_W * PAGE_H * 4 };

TEST(text_gpu_matches_the_raster) {
    if (!test_option("gpu", 0)) { printf("  skipped, needs --gpu=1\n"); return; }
    if (!begin_letters()) return;
    DrawSources s = {0};
    text_sources(&s);
    if (!gpu_init(GPU_OFFSCREEN, NULL, QGE_BUILD "/shaders") || !draw2d_init(4096, 64, 8, &s)) {
        printf("  skipped: %s\n", gpu_error());
        gpu_shutdown();
        return;
    }
    gpu_seal();
    gpu_frame_size(PAGE_W, PAGE_H);
    // Baked bitmaps, distance fields and curves, upright and turned. The last one is the lens at its closest.
    static const struct { const char *name; TextMode mode; uint16_t angle; float scale; } PAGES[] = {
        {"small", TEXT_AUTO, 0, 0.5f}, {"normal", TEXT_AUTO, 0, 1}, {"turned", TEXT_AUTO, 700, 1},
        {"lens", TEXT_OUTLINE, 700, 4}, {"close", TEXT_OUTLINE, 700, 24},
    };
    static uint8_t cpu[PAGE_BYTES], gpu[PAGE_BYTES];
    for (uint32_t k = 0; k < sizeof PAGES / sizeof *PAGES; k++) {
        draw_list_clear(&list);
        draw_inst(&list, K_RECT, 0, 0, 0, 0, PAGE_W, PAGE_H, 0xFFCDE3EC);
        uint16_t page = draw_xform(&list, 20, 20, PAGES[k].angle, PAGES[k].scale, 0, 0);
        for (uint32_t i = 0; i < PERSON_COUNT; i++) {
            text_draw(&list, text_layout(PEOPLE[i].name, 30, 0), 0, 40 * (float)i, 0xFF21262B, page, 0, PAGES[k].mode);
            text_draw(&list, text_layout(PEOPLE[i].about, 24, 0), 260, 40 * (float)i, 0xFF4A2C22, page, 0, PAGES[k].mode);
            text_draw(&list, text_layout(PEOPLE[i].small_print, 16, 0), 640, 40 * (float)i, 0xFF21262B, page, 0, PAGES[k].mode);
            text_draw(&list, text_layout("「直日本、」", 14 + (float)i, 0), 420, 40 * (float)i, 0xFF21262B, page, 0, PAGES[k].mode);
        }
        CHECK_EQ(list.refused, 0);
        draw_list_finish(&list);
        const DrawList *lists[] = {&list};
        CHECK(gpu_begin(NULL, NULL));
        draw2d_upload(lists, 1);
        gpu_pass_begin(&(GpuPass){.clear = {0, 0, 0, 1}});
        draw2d_draw(0, PAGE_W, PAGE_H);
        gpu_pass_end();
        gpu_end();
        CHECK(gpu_readback((GpuTexture){0}, gpu, PAGE_BYTES));
        memset(cpu, 0, sizeof cpu);
        draw2d_raster(&list, &s, cpu, PAGE_W, PAGE_H);
        int largest = 0, ink = 0;
        for (int i = 0; i < PAGE_BYTES; i++) {
            if (i % 4 == 3) continue;
            largest = abs(cpu[i] - gpu[i]) > largest ? abs(cpu[i] - gpu[i]) : largest;
            ink += gpu[i] < 128;
        }
        printf("  %s: largest difference %d of 255\n", PAGES[k].name, largest);
        CHECK(largest <= 6);
        CHECK(ink > 3000);                                  // two empty pages would be equal too
        char path[512];
        snprintf(path, sizeof path, QGE_BUILD "/images/text_%s_gpu.ppm", PAGES[k].name);
        FILE *f = fopen(path, "wb");
        CHECK(f != NULL);
        if (!f) continue;
        fprintf(f, "P6\n%d %d\n255\n", PAGE_W, PAGE_H);
        for (int i = 0; i < PAGE_BYTES; i += 4) fwrite(gpu + i, 1, 3, f);
        fclose(f);
    }
    gpu_shutdown();
}

// ---- other languages ----

// A text as a translator might return it: with accents, and at least 40% longer in Cyrillic, where letters are wide.
static const char *longer(const char *s) {
    static char out[4][512];
    static int turn;
    char *to = out[turn = (turn + 1) % 4];
    static const char PLAIN[] = "aeiouncszAEIOU";
    static const uint16_t ACCENT[] = {0xE5, 0xE9, 0xEE, 0xF6, 0xFC, 0xF1, 0xE7, 0x161, 0x17E, 0xC4, 0xCA, 0xCF, 0xD6, 0xDC};
    static const uint16_t MORE[] = {' ', 0x441, 0x44A, 0x435, 0x448, 0x44C, ' ', 0x435, 0x449, 0x451, ' ', 0x43C, 0x44F, 0x433, 0x43A, 0x438, 0x445};
    uint32_t n = 0, length = (uint32_t)strlen(s);
    for (uint32_t i = 0; i < length; i++) {
        const char *plain = strchr(PLAIN, s[i]);
        n += encode(to + n, plain ? ACCENT[plain - PLAIN] : (uint8_t)s[i]);
    }
    for (uint32_t i = 0; 5 * i < 2 * length; i++) n += encode(to + n, MORE[i % (sizeof MORE / sizeof *MORE)]);
    to[n] = 0;
    return to;
}

static float check_box(const char *what, const char *text, float size, float wrap, float w, float h) {
    const TextRun *run = text_layout(longer(text), size, wrap);
    if (run->width > w || run->height > h)
        printf("  %s, 40%% longer than \"%s\": %g x %g in a box of %g x %g\n", what, text, (double)run->width, (double)run->height, (double)w, (double)h);
    CHECK(run->width <= w && run->height <= h);
    return run->width;
}

// The boxes are those of samples/switchboard/docs.lua and of the report in samples/switchboard/main.lua: from the text's corner to the edge of the paper,
// the next column or the next row.
TEST(text_longer_languages_fit_the_papers) {
    if (!begin()) return;
    char s[256];
    check_box("directory title", "OAKHAVEN DIRECTORY", 40, 0, 880 - 60, 70);
    for (int i = 0; i < PERSON_COUNT; i++) {
        snprintf(s, sizeof s, "%s   %s", PEOPLE[i].number, PEOPLE[i].name);
        check_box("directory name", s, 30, 0, 480 - 60, 70);
        check_box("directory about", PEOPLE[i].about, 24, 0, 880 - 480, 70);
        check_box("directory small print", PEOPLE[i].small_print, 6, 0, 880 - 480, 40);
    }
    check_box("slip title", "INCOMING CALL", 28, 0, 620 - 40, 70);
    for (int i = 0; i < CALL_COUNT; i++) check_box("slip request", CALLS[i].text, 32, 540, 540, 300 - 110);

    // The report draws the player's answer and the right one on one line that cannot wrap. In English every line fits. 40% longer,
    // the longest wrong answer is 52 units too wide, which only a change of the game can solve.
    enum { REPORT = 1460 - 520, TOO_WIDE = 53 };
    float widest = 0;
    check_box("report title", "END OF SHIFT", 48, 0, REPORT, 90);
    for (int i = 0; i < CALL_COUNT; i++)
        for (int k = 0; k <= PERSON_COUNT; k++) {       // answer 0 is "refused"
            const int want = CALLS[i].want;
            int n = k ? snprintf(s, sizeof s, "Call %d: %s %s", i + 1, PEOPLE[k - 1].name, PEOPLE[k - 1].number) : snprintf(s, sizeof s, "Call %d: refused", i + 1);
            if (want != k && want) snprintf(s + n, sizeof s - (size_t)n, "   should be %s %s", PEOPLE[want - 1].name, PEOPLE[want - 1].number);
            else if (want != k) snprintf(s + n, sizeof s - (size_t)n, "   should be refused");
            text_forget();
            CHECK(width_of(s, 28) <= REPORT);
            widest = fmaxf(widest, check_box("report line", s, 28, 0, REPORT + TOO_WIDE, 70));
        }
    printf("  the widest report line, 40%% longer, needs %g of %d units\n", (double)widest, REPORT);
}
