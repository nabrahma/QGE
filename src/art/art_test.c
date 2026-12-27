#include "art/art.h"
#include "base/test.h"
#include <math.h>

static const char KIT[] =
    "function art.wave(t) return art.sin((t % 1) * 360) end\n";
static char warned[1024];
static void on_warning(void *context, const char *text) { (void)context; snprintf(warned + strlen(warned), sizeof warned - strlen(warned), "%s\n", text); }
static const void *no_model(void *context, const char *name) { (void)context, (void)name; return NULL; }

static ArtPalette colors(void) {
    ArtPalette p;
    char why[ART_WHY];
    art_palette_clear(&p);
    CHECK(art_palette_add(&p, "ink", 3, "#100c1c #302048", 15, why));
    CHECK(art_palette_add(&p, "skin", 4, "#703038 #c06850 #f0b080", 23, why));
    return p;
}
static Art *art_of(const char *text) {                     // one script, hero.lua
    static ArtFile file;
    static ArtHost host;
    warned[0] = 0;
    file = (ArtFile){"hero.lua", text, strlen(text)};
    host = (ArtHost){.model = no_model, .warn = on_warning, .kit = KIT, .kit_bytes = sizeof KIT - 1, .palette = colors()};
    return art_open(&host, &file, 1);
}
static bool fails_with(const char *text, const char *why) {
    Art *a = art_of(text);
    ArtPicture p;
    const bool failed = art_read(a, 0) < 0 || !art_picture(a, 0, &p), right = failed && strstr(art_error(a), why) != NULL;
    if (!right) printf("  wanted %s, but it says %s\n", why, failed ? art_error(a) : "nothing");
    art_close(a);
    return right;
}
static uint64_t hash_of(const uint32_t *rgba, size_t count) {
    uint64_t h = 1469598103934665603u;
    for (size_t i = 0; i < count; i++) h = (h ^ rgba[i]) * 1099511628211u;
    return h;
}

TEST(art_reads_ramps_and_says_what_is_wrong) {
    ArtPalette p = colors();
    char why[ART_WHY];
    CHECK_EQ(p.count, 6);
    CHECK_EQ(p.ramps[1].first, 3);
    CHECK_EQ(p.rgba[3], 0xFF383070);                       // red in the low byte
    CHECK_EQ(art_palette_find(&p, "skin", 4), 1);
    CHECK_EQ(art_palette_find(&p, "ski", 3), -1);
    CHECK_EQ(art_palette_exact(&p, 0x00383070), 3);
    CHECK_EQ(art_palette_exact(&p, 0x00383071), 0);
    CHECK_EQ(art_nearest_ramp(&p, 0xFF80A0E0), 1);         // a light brown
    CHECK_EQ(art_nearest_ramp(&p, 0xFF301818), 0);
    CHECK(!art_palette_add(&p, "skin", 4, "#000000", 7, why) && strstr(why, "two ramps"));
    CHECK(!art_palette_add(&p, "a1", 2, "#000000", 7, why) && strstr(why, "letters only"));
    CHECK(!art_palette_add(&p, "a", 1, "#0000", 5, why) && strstr(why, "#rrggbb"));
    CHECK(!art_palette_add(&p, "a", 1, "", 0, why) && strstr(why, "no colours"));
    CHECK(art_distance(0xFF000000, 0xFFFFFFFF) > 0.9f && art_distance(0xFF383070, 0xFF383070) < 1e-6f);
}

TEST(art_lights_along_a_ramp) {
    enum { W = 24, H = 24 };
    const ArtPalette p = colors();
    uint8_t px[W * H] = {0};
    ArtCanvas c;
    art_canvas_start(&c, &p, W, H, px, 12, 12, (const float[3]){-0.7f, -0.7f, 0.1f});
    art_shape(&c, &(ArtShape){.kind = ART_OVAL, .a = {0, 0, 9, 9}}, (ArtInk){0, 1});
    CHECK_EQ(px[12 * W + 0], 0);
    CHECK_EQ(px[7 * W + 7], 5);                            // towards the light
    CHECK_EQ(px[17 * W + 17], 3);                          // away from it
    uint32_t count = 0;
    for (size_t i = 0; i < sizeof px; i++) {
        count += px[i] != 0;
        CHECK(px[i] == 0 || (px[i] >= 3 && px[i] <= 5));
    }
    CHECK(count > 240 && count < 270);                     // 81 pi
    art_tone(&c, 5, 5, 4, 9);
    CHECK_EQ(px[17 * W + 17], 5);                          // brighter, and never out of the ramp
    art_outline(&c, 1);
    uint32_t rim = 0;
    for (size_t i = 0; i < sizeof px; i++) rim += px[i] == 1;
    CHECK(rim > 40 && rim < 70);
    CHECK_EQ(c.spilled[0] + c.spilled[1] + c.spilled[2] + c.spilled[3], 0);
    art_shape(&c, &(ArtShape){.kind = ART_BOX, .a = {8, 0, 7, 2}}, (ArtInk){2, -1});
    CHECK_EQ(c.spilled[1], 6);                             // three of its seven columns are beyond the right edge
}

TEST(art_mirrors_and_turns) {
    enum { W = 32, H = 16 };
    const ArtPalette p = colors();
    uint8_t px[W * H] = {0};
    ArtCanvas c;
    const ArtShape s = {.kind = ART_LIMB, .a = {3, -5, 12, 4, 3, 1}};
    art_canvas_start(&c, &p, W, H, px, 16, 8, (const float[3]){0, -0.7f, 0.7f});
    art_shape(&c, &s, (ArtInk){4, -1});
    CHECK(art_canvas_move(&c, 0, 0, 0, -1, 1));
    art_shape(&c, &s, (ArtInk){4, -1});
    for (uint32_t y = 0; y < H; y++) for (uint32_t x = 0; x < W; x++) CHECK_EQ(px[y * W + x], px[y * W + W - 1 - x]);
    CHECK(!art_canvas_move(&c, 0, 0, 0, 0, 1));
    memset(px, 0, sizeof px);
    art_canvas_start(&c, &p, W, H, px, 16, 8, (const float[3]){0, -0.7f, 0.7f});
    art_canvas_move(&c, 2, 1, 90, 1, 1);                   // to the right becomes down
    art_shape(&c, &(ArtShape){.kind = ART_BOX, .a = {0, 0, 4, 1}}, (ArtInk){3, -1});
    uint32_t count = 0;
    for (uint32_t y = 9; y < 13; y++) CHECK_EQ(px[y * W + 17], 3);
    for (size_t i = 0; i < sizeof px; i++) count += px[i] != 0;
    CHECK_EQ(count, 4);
}

TEST(art_scripts_draw_the_same_everywhere) {
    static const char SCRIPT[] =
        "local function wave(p, t) p:with({ y = -8, turn = 40 * art.wave(t) }, function() p:limb(0, 0, 0, 7, 3, 2, 'skin') end)\n"
        "  p:stamp(-2, -14, { '.s.', 's#s' }, { s = 'skin2', ['#'] = 'ink1' })\n"
        "  p:fill(-6, -4, 12, 3, function(x, y) return 'skin', art.noise(x * 0.3, y * 0.3, 2) end) end\n"
        "return { b = { size = { 20, 18 }, anchor = { 10, 17 }, frames = 10, loop = true, outline = 'own', draw = wave },\n"
        "         a = { size = { 9, 7 }, draw = function(p) p:ring(0, -3.5, 4, 3, 1, 'ink2') end } }\n";
    uint64_t digest[2];
    for (int round = 0; round < 2; round++) {
        Art *a = art_of(SCRIPT);
        ArtPicture p;
        CHECK_EQ(art_read(a, 0), 2);
        CHECK(strcmp(art_name(a, 0), "a") == 0 && strcmp(art_name(a, 1), "b") == 0);
        CHECK(art_picture(a, 0, &p) && p.w == 9 && p.h == 7 && p.frames == 1 && !p.loop);
        digest[round] = hash_of(p.rgba, 9 * 7);
        CHECK(art_picture(a, 1, &p) && p.columns == 8 && p.rows == 2 && p.loop);
        digest[round] ^= hash_of(p.rgba, (size_t)(p.w * p.columns) * (p.h * p.rows));
        const ArtPalette colours = colors();
        for (size_t i = 0; i < (size_t)(p.w * p.columns) * (p.h * p.rows); i++) CHECK(p.rgba[i] == 0 || art_palette_exact(&colours, p.rgba[i]));
        CHECK_EQ(warned[0], 0);
        art_close(a);
    }
    CHECK_EQ(digest[0], digest[1]);
    test_digest("art_scripts", digest[0]);
}

TEST(art_scripts_say_where_they_are_wrong) {
    CHECK(fails_with("return { size = { 8, 8 },\n draw = function(p)\n  p:box(0, 0, 2, 2, 'skn') end }", "hero.lua:3: there is no colour skn. The palette has ink, skin"));
    CHECK(fails_with("return { size = { 8, 8 },\n draw = function(p) p:box(0, 0, 2, 2, 'skin4') end }", "hero.lua:2: there is no colour skin4: skin goes from skin1"));
    CHECK(fails_with("return { size = { 8, 8 }, draw = function(p) p:line(0, 0, 2, 2, 'skin') end }", "say which step of skin"));
    CHECK(fails_with("return { size = { 8, 8 }, draw = function(p) p:dot(0, 0, '#c06851') end }", "is not in the palette. The nearest there is skin2"));
    CHECK(fails_with("return { size = { 8, 8 }, drwa = function() end }", "a picture has no drwa. It has size, draw"));
    CHECK(fails_with("return { size = { 8, 8.5 }, draw = function() end }", "whole numbers up to 512"));
    CHECK(fails_with("return { size = { 8, 8 }, turns = { 90 }, draw = function() end }", "there is no `model`"));
    CHECK(fails_with("return { size = { 8, 8 }, model = 'knight', pixels = 9 }", "there is no art/models/knight.glb"));
    CHECK(fails_with("return { size = { 8, 8 }, draw = function() while true do end end }", "Is there a loop without an end?"));
    CHECK(fails_with("return { size = { 8, 8 }, draw = function() local t = {} while true do t[#t + 1] = ('x'):rep(1e6) .. #t end end }", "memory"));
    CHECK(fails_with("return 5", "it has to end with"));
    CHECK(fails_with("return { ['Big Hero'] = { size = { 8, 8 } } }", "small letters"));
    CHECK(fails_with("x = os.time()", "'os'"));               // no clock, no chance of its own, no files
    CHECK(fails_with("math.random()", "'random'"));
    CHECK(fails_with("local p\nreturn { a = { size = { 8, 8 }, draw = function(q) p = q end }, b = { size = { 8, 8 }, draw = function() end } }, p:dot(1, 1, 'ink1')", "hero.lua:2"));
}

TEST(art_scripts_are_warned) {
    ArtPicture p;
    Art *a = art_of("return { size = { 8, 8 }, frames = 4, loop = true, draw = function(p, t) p:box(-2 + 4 * t, -4, 6, 2, 'ink1') end }");
    CHECK_EQ(art_read(a, 0), 1);
    CHECK(art_picture(a, 0, &p));
    CHECK(strstr(warned, "right edge") != NULL);
    art_close(a);
    a = art_of("return { size = { 8, 8 }, frames = 4, draw = function(p, t) end }");
    CHECK(art_read(a, 0) == 1 && art_picture(a, 0, &p) && warned[0]);
    art_close(a);
}
