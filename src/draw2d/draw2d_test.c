// Tests with `gpu` in their name need Vulkan and run with --gpu=1. No golden images: truth is supersampling, a numeric blur or
// the CPU raster. Two images for people are left in build/images/.
#include "draw2d/draw2d.h"
#include "base/test.h"
#include <math.h>

enum { LIST_INSTS = 6000, LIST_XFORMS = 64, LIST_CLIPS = 32 };
static _Alignas(64) uint8_t memory[2][LIST_INSTS * 200];
static const DrawSources no_sources;

static DrawList new_list(int slot, uint32_t insts, uint32_t xforms, uint32_t clips) {
    Arena a = arena_make(memory[slot], sizeof memory[slot]);
    DrawList l;
    CHECK(draw_list_init(&l, &a, insts, xforms, clips));
    return l;
}

// ---- lists ----
TEST(draw2d_full_lists_refuse) {
    DrawList l = new_list(0, 3, 2, 2);
    for (int i = 0; i < 5; i++) draw_inst(&l, K_RECT, 0, 0, (float)i, 0, 1, 1, 0xFFFFFFFF)->radius = 1;      // the last two land in the dummy
    CHECK_EQ(l.inst_count, 3);
    CHECK_EQ(l.refused, 2);
    CHECK_EQ(draw_xform(&l, 0, 0, 0, 1, 0, 0), 1);
    CHECK_EQ(draw_xform(&l, 0, 0, 0, 1, 0, 0), 0);
    uint16_t paper = draw_clip(&l, 1, 0, 0, 10, 10, 0, 0);
    CHECK_EQ(paper, 1);
    CHECK_EQ(draw_clip(&l, 1, 2, 2, 5, 5, 0, paper), paper);        // still inside the paper
    CHECK_EQ(l.refused, 4);
    draw_list_finish(&l);
    CHECK(l.sorted[2].x == 2);
    draw_list_clear(&l);
    CHECK_EQ(l.inst_count + l.refused + l.sorted_count, 0);
    CHECK(l.xform_count == 1 && l.clip_count == 1);

    uint8_t small[256];
    Arena a = arena_make(small, sizeof small);
    CHECK(!draw_list_init(&l, &a, 100, 1, 1));
}

TEST(draw2d_sort_is_stable) {
    static const uint32_t masks[] = {0, 3, 0xFF, 0x1F00, 0xFF0000FF, 0xFFFFFFFF};
    DrawList l = new_list(0, LIST_INSTS, 4, 4);
    Pcg32 r;
    pcg32_seed(&r, 1, 1);
    for (size_t m = 0; m < sizeof masks / sizeof *masks; m++) {
        draw_list_clear(&l);
        for (uint32_t i = 0; i < LIST_INSTS; i++) {
            draw_depth(&l, pcg32_next(&r) & masks[m]);
            draw_inst(&l, K_RECT, 0, 0, 0, 0, 1, 1, l.depth)->spare = i;
        }
        draw_list_finish(&l);
        uint32_t wrong = 0;
        for (uint32_t i = 1; i < LIST_INSTS; i++) {
            const Inst *a = &l.sorted[i - 1], *b = &l.sorted[i];
            wrong += a->color > b->color || (a->color == b->color && a->spare >= b->spare);
        }
        CHECK_EQ(wrong, 0);
        uint64_t sum = 0;
        for (uint32_t i = 0; i < LIST_INSTS; i++) sum += l.sorted[i].spare;     // nothing lost, nothing twice
        CHECK_EQ(sum, (uint64_t)LIST_INSTS * (LIST_INSTS - 1) / 2);
    }
}

TEST(draw2d_xform_turns_clockwise) {
    DrawList l = new_list(0, 1, 16, 1);
    const float *m = l.xforms[draw_xform(&l, 100, 50, 16384, 2, 10, 20)].m;     // a quarter turn, exact
    CHECK(m[0] * 10 + m[1] * 20 + m[2] == 100 && m[3] * 10 + m[4] * 20 + m[5] == 50);
    CHECK(m[0] * 11 + m[1] * 20 + m[2] == 100 && m[3] * 11 + m[4] * 20 + m[5] == 52);      // right became down
    float worst = 0;
    for (uint32_t a = 0; a < 65536; a += 7) {
        l.xform_count = 1;
        m = l.xforms[draw_xform(&l, 0, 0, (uint16_t)a, 1, 0, 0)].m;
        double turn = a * (6.283185307179586 / 65536);
        worst = fmaxf(worst, fmaxf((float)fabs(m[0] - cos(turn)), (float)fabs(m[3] - sin(turn))));
    }
    CHECK(worst < 5e-7f);
}

static DrawList *mistake_list;
static void fifth_nested_clip(void) {
    uint16_t c = 0;
    for (int i = 0; i < 5; i++) c = draw_clip(mistake_list, 0, 0, 0, 1, 1, 0, c);
}
static void unknown_xform(void) { draw_inst(mistake_list, K_RECT, 9, 0, 0, 0, 1, 1, 0); }
static void upload_unfinished(void) { draw2d_upload(&(const DrawList *){mistake_list}, 1); }

TEST(draw2d_mistakes_assert) {
    uint32_t w, h;
    DrawList l = new_list(0, 4, 4, 8);
    mistake_list = &l;
    CHECK(test_asserts(fifth_nested_clip));
    CHECK(test_asserts(unknown_xform));
    CHECK(gpu_init(GPU_NULL, NULL, "") && draw2d_init(8, 8, 8, &no_sources));
    gpu_seal();
    draw_inst(&l, K_RECT, 0, 0, 0, 0, 1, 1, 0);
    CHECK(gpu_begin(&w, &h));
    CHECK(test_asserts(upload_unfinished));
    gpu_end();
    gpu_shutdown();
}

TEST(draw2d_a_frame_is_two_draws) {
    uint32_t w, h;
    DrawList desk = new_list(0, 100, 8, 8), lens = new_list(1, 50, 8, 8);
    const DrawList *lists[] = {&desk, &lens};
    CHECK(gpu_init(GPU_NULL, NULL, "") && draw2d_init(150, 16, 16, &no_sources));
    gpu_seal();
    draw_xform(&desk, 0, 0, 0, 1, 0, 0);
    for (int i = 0; i < 90; i++) draw_inst(&desk, (uint8_t)(i % 7), 0, 0, 0, 0, 1, 1, 0);
    for (int i = 0; i < 40; i++) draw_inst(&lens, K_RECT, 0, 0, 0, 0, 1, 1, 0);
    draw_list_finish(&desk);
    draw_list_finish(&lens);
    CHECK(gpu_begin(&w, &h));
    draw2d_upload(lists, 2);
    gpu_pass_begin(&(GpuPass){0});
    draw2d_draw(0, w, h);
    draw2d_draw(1, w, h);
    CHECK_EQ(gpu_draw_count(), 2);
    gpu_pass_end();
    gpu_end();
    CHECK(strcmp(gpu_null_log(), "begin 1280x720\n"
                                 "upload insts at 0, 5760 bytes\n"
                                 "upload xforms at 0, 64 bytes\n"
                                 "upload clips at 0, 48 bytes\n"
                                 "upload insts at 5760, 2560 bytes\n"
                                 "upload xforms at 64, 32 bytes\n"
                                 "upload clips at 48, 48 bytes\n"
                                 "pass window, clear 0 0 0 0\n"
                                 "draw desk, 4 vertices, instances 0 to 90, constants 48 bytes insts xforms clips curves bands glyph bitmaps glyph fields sprites\n"
                                 "draw desk, 4 vertices, instances 90 to 130, constants 48 bytes insts xforms clips curves bands glyph bitmaps glyph fields sprites\n"
                                 "end pass\n"
                                 "end\n") == 0);
    gpu_shutdown();
}

// ---- shapes against slow truth ----
static double box_distance(double x, double y, double hw, double hh, double r) {
    double qx = fabs(x) - hw + r, qy = fabs(y) - hh + r;
    return hypot(fmax(qx, 0), fmax(qy, 0)) + fmin(fmax(qx, qy), 0) - r;
}

typedef struct { double cx, cy, hw, hh, r, border, degrees; } Box;

static bool in_box(const Box *b, double x, double y) {
    double a = b->degrees * 0.017453292519943295, c = cos(a), s = sin(a), dx = x - b->cx, dy = y - b->cy;
    double d = box_distance(dx * c + dy * s, dy * c - dx * s, b->hw, b->hh, b->r);
    return d < 0 && (b->border == 0 || d > -b->border);
}

enum { SIDE = 64 };
static uint8_t pixels[SIDE * SIDE * 4];

// Draws one white box on black and returns the largest difference to 32x32 samples per pixel. *ink: the coverage of all pixels.
static double box_error(const Box *b, double *ink, double *area) {
    DrawList l = new_list(0, 1, 2, 1);
    uint16_t angle = (uint16_t)lrint(b->degrees * 65536 / 360);
    Inst *i = draw_inst(&l, K_RECT, draw_xform(&l, (float)b->cx, (float)b->cy, angle, 1, 0, 0), 0, (float)-b->hw, (float)-b->hh, (float)b->hw * 2, (float)b->hh * 2,
                        b->border > 0 ? 0 : 0xFFFFFFFF);
    i->radius = (float)b->r;
    i->param = (float)b->border;
    i->border = 0xFFFFFFFF;
    draw_list_finish(&l);
    memset(pixels, 0, sizeof pixels);
    draw2d_raster(&l, &no_sources, pixels, SIDE, SIDE);
    double worst = 0;
    *ink = *area = 0;
    for (int y = 0; y < SIDE; y++) for (int x = 0; x < SIDE; x++) {
        double a = b->degrees * 0.017453292519943295, dx = x + 0.5 - b->cx, dy = y + 0.5 - b->cy, got = pixels[(y * SIDE + x) * 4 + 3] / 255.0, truth;
        double d = box_distance(dx * cos(a) + dy * sin(a), dy * cos(a) - dx * sin(a), b->hw, b->hh, b->r);
        if (d > 1 || (d < -1 && (b->border == 0 || d < -b->border - 1))) {
            truth = 0;
            if (d < 0 && b->border == 0) truth = 1;
        } else {
            int hits = 0;
            for (int sy = 0; sy < 32; sy++) for (int sx = 0; sx < 32; sx++) hits += in_box(b, x + (sx + 0.5) / 32, y + (sy + 0.5) / 32);
            truth = hits / 1024.0;
        }
        worst = fmax(worst, fabs(got - truth));
        *ink += got;
        *area += truth;
    }
    return worst;
}

TEST(draw2d_box_matches_supersampling) {
    static const double radii[] = {0.5, 1, 2, 4, 8}, turns[] = {0, 10, 30, 45};
    double worst_round = 0, worst_sharp = 0, worst_line = 0, ink, area;
    for (int a = 0; a < 4; a++) {
        Box b = {.cx = 31.37 + a * 0.3, .cy = 32.21, .hw = 20, .hh = 9.3, .degrees = turns[a]};
        for (int r = 0; r < 5; r++) {
            b.r = radii[r];
            worst_round = fmax(worst_round, box_error(&b, &ink, &area));
            CHECK(fabs(ink / area - 1) < 0.01);
        }
        b.border = 2;
        worst_line = fmax(worst_line, box_error(&b, &ink, &area));
        b.border = b.r = 0;
        worst_sharp = fmax(worst_sharp, box_error(&b, &ink, &area));
        if (a == 0) CHECK(worst_sharp < 0.02);      // upright and sharp: exact, up to the samples' own error
    }
    printf("  largest error: rounded %.3f, sharp %.3f, border %.3f\n", worst_round, worst_sharp, worst_line);
    CHECK(worst_round <= 0.06);                     // PRD M6
    CHECK(worst_sharp <= 0.07);
    CHECK(worst_line <= 0.07);
}

TEST(draw2d_hairlines_keep_their_ink) {
    static const double widths[] = {0.05, 0.2, 0.5, 0.9}, turns[] = {0, 10, 45, 90};
    for (int w = 0; w < 4; w++) for (int a = 0; a < 4; a++) {
        double ink, area;
        Box b = {.cx = 32.3, .cy = 31.6, .hw = 25, .hh = widths[w] / 2, .degrees = turns[a]};
        box_error(&b, &ink, &area);
        if (fabs(ink / (100 * b.hh) - 1) > 0.08) printf("  width %g at %g degrees: %.3f of the ink\n", widths[w], turns[a], ink / (100 * b.hh));
        CHECK(fabs(ink / (100 * b.hh) - 1) <= 0.08);
        b = (Box){.cx = 32.3, .cy = 31.6, .hw = 20, .hh = 15, .r = 6, .degrees = turns[a], .border = widths[w]};
        box_error(&b, &ink, &area);
        double length = 4 * (20 + 15 - 2 * 6) + 6.283185 * 6;
        CHECK(fabs(ink / (length * widths[w]) - 1) <= 0.08);
    }
}

TEST(draw2d_border_lies_over_the_fill) {
    DrawList l = new_list(0, 2, 1, 1);
    Inst *i = draw_inst(&l, K_RECT, 0, 0, 4, 4, 20, 20, 0xFF0000FF);            // red with a half blue line
    i->param = 4, i->border = 0x80FF0000;
    i = draw_inst(&l, K_RECT, 0, 0, 34, 4, 20, 20, 0x00FFFFFF);                 // the lens rim: no fill, a solid line
    i->param = 4, i->border = 0xFF00FF00, i->radius = 10;
    draw_list_finish(&l);
    memset(pixels, 0, sizeof pixels);
    draw2d_raster(&l, &no_sources, pixels, SIDE, SIDE);
    const uint8_t *line = &pixels[(14 * SIDE + 5) * 4], *fill = &pixels[(14 * SIDE + 14) * 4], *rim = &pixels[(14 * SIDE + 35) * 4], *hole = &pixels[(14 * SIDE + 44) * 4];
    CHECK(line[0] == 127 && line[1] == 0 && line[2] == 128 && line[3] == 255);
    CHECK(fill[0] == 255 && fill[2] == 0 && fill[3] == 255);
    CHECK(rim[0] == 0 && rim[1] == 255 && rim[3] == 255);
    CHECK_EQ(hole[0] + hole[1] + hole[2] + hole[3], 0);
}

TEST(draw2d_shadow_matches_a_blur) {
    static const Box boxes[] = {{0, 0, 20, 13, 0, 0, 0}, {0, 0, 20, 13, 3, 0, 0}, {0, 0, 18, 18, 9, 0, 0}, {0, 0, 5, 9, 2, 0, 0}};
    static const double softness[] = {4, 10};
    double worst = 0;
    for (int n = 0; n < 8; n++) {
        const Box *b = &boxes[n / 2];
        double sigma = softness[n % 2] / 2;
        DrawList l = new_list(0, 1, 2, 1);
        Inst *i = draw_inst(&l, K_SHADOW, draw_xform(&l, 32, 32, 0, 1, 0, 0), 0, (float)-b->hw, (float)-b->hh, (float)b->hw * 2, (float)b->hh * 2, 0xFF000000);
        i->radius = (float)b->r;
        i->param = (float)softness[n % 2];
        draw_list_finish(&l);
        memset(pixels, 0, sizeof pixels);
        draw2d_raster(&l, &no_sources, pixels, SIDE, SIDE);
        for (int y = 1; y < 32; y += 3) for (int x = 1; x < 32; x += 3) {
            double sum = 0, weights = 0, step = sigma / 4;
            for (int v = -14; v <= 14; v++) for (int u = -14; u <= 14; u++) {
                double g = exp(-(u * u + v * v) / 32.0), d = box_distance(x - 31.5 + u * step, y - 31.5 + v * step, b->hw, b->hh, b->r);
                sum += g * fmin(fmax(0.5 - d / step, 0), 1);
                weights += g;
            }
            worst = fmax(worst, fabs(pixels[(y * SIDE + x) * 4 + 3] / 255.0 - sum / weights));
        }
    }
    printf("  largest difference to a Gaussian blur: %.3f\n", worst);
    CHECK(worst <= 0.07);
}

// ---- clips and order ----
TEST(draw2d_nested_clips_do_not_leak) {
    static const double turns[] = {0, 10, 45, 90};
    enum { S = 128 };
    static uint8_t image[S * S * 4];
    static const Box clips[3] = {{0, 0, 40, 30, 6, 0, 0}, {-12, 5, 24, 20, 0, 0, 0}, {-8, -4, 20, 14, 9, 0, 0}};      // in paper units
    for (int a = 0; a < 4; a++) {
        double turn = turns[a] * 0.017453292519943295, c = cos(turn), s = sin(turn);
        DrawList l = new_list(0, 4, 4, 8);
        uint16_t paper = draw_xform(&l, 64.3f, 63.8f, (uint16_t)lrint(turns[a] * 65536 / 360), 1.25f, 0, 0), clip = 0;
        for (int i = 0; i < 3; i++) {
            const Box *b = &clips[i];
            clip = draw_clip(&l, paper, (float)(b->cx - b->hw), (float)(b->cy - b->hh), (float)b->hw * 2, (float)b->hh * 2, (float)b->r, clip);
        }
        draw_inst(&l, K_RECT, paper, clip, -500, -500, 1000, 1000, 0xFFFFFFFF);
        draw_inst(&l, K_SHADOW, paper, clip, -30, -30, 60, 60, 0xFFFFFFFF)->param = 100;
        draw_list_finish(&l);
        memset(image, 0, sizeof image);
        draw2d_raster(&l, &no_sources, image, S, S);
        int leaked = 0, missing = 0;
        for (int y = 0; y < S; y++) for (int x = 0; x < S; x++) {
            double dx = (x + 0.5 - 64.3) / 1.25, dy = (y + 0.5 - 63.8) / 1.25, u = dx * c + dy * s, v = dy * c - dx * s, outside = -1e9;
            for (int i = 0; i < 3; i++) outside = fmax(outside, 1.25 * box_distance(u - clips[i].cx, v - clips[i].cy, clips[i].hw, clips[i].hh, clips[i].r));
            uint8_t got = image[(y * S + x) * 4 + 3];
            leaked += outside > 1 && got != 0;
            missing += outside < -1 && got != 255;
        }
        CHECK_EQ(leaked, 0);
        CHECK_EQ(missing, 0);
    }
}

// ---- one scene with every kind ----
enum { SCENE_W = 512, SCENE_H = 320, SCENE_BYTES = SCENE_W * SCENE_H * 4, GLYPH_W = 48, GLYPH_H = 64, LETTERS = 9 };
static const char letters[LETTERS + 1] = "CONETRFUS";
static const uint8_t letter_rows[LETTERS][7] = {      // 5x7 pixels, the high bit is the left one
    {14, 17, 16, 16, 16, 17, 14}, {14, 17, 17, 17, 17, 17, 14}, {17, 25, 25, 21, 19, 19, 17}, {31, 16, 16, 30, 16, 16, 31}, {31, 4, 4, 4, 4, 4, 4},
    {30, 17, 17, 30, 20, 18, 17}, {31, 16, 16, 30, 16, 16, 16}, {17, 17, 17, 17, 17, 17, 14}, {15, 16, 16, 14, 1, 1, 30}};
static uint8_t bitmaps[LETTERS * 12 * 16], fields[LETTERS * GLYPH_W * GLYPH_H * 4], sprites[2 * 32 * 32 * 4];
static DrawSources sources;

static void make_sources(void) {
    if (sources.sprites) return;
    for (int n = 0; n < LETTERS; n++) {
        for (int y = 0; y < GLYPH_H; y++) for (int x = 0; x < GLYPH_W; x++) {        // letters 40x56 with a border of 4; distance to the nearest edge
            float inside = -1e9f, near = 1e9f;
            for (int r = -1; r < 8; r++) for (int c = -1; c < 6; c++) {
                bool ink = r >= 0 && r < 7 && c >= 0 && c < 5 && (letter_rows[n][r] >> (4 - c) & 1);
                float d = (float)box_distance(x + 0.5 - (c * 8 + 8), y + 0.5 - (r * 8 + 8), 4, 4, 0);
                if (ink) inside = fmaxf(inside, -d);
                else near = fminf(near, d);
            }
            float d = inside > 0 ? near : inside;
            uint8_t *t = &fields[(y * LETTERS * GLYPH_W + n * GLYPH_W + x) * 4];
            t[0] = t[1] = t[2] = t[3] = (uint8_t)lrintf(fminf(fmaxf(d / 8 + 0.5f, 0), 1) * 255);
            t[n % 3] = (uint8_t)(t[0] > 128 ? 255 : 0);            // one channel lies, the median must not care
        }
        for (int y = 0; y < 14; y++) for (int x = 0; x < 10; x++)
            bitmaps[(y + 1) * LETTERS * 12 + n * 12 + x + 1] = letter_rows[n][y / 2] >> (4 - x / 2) & 1 ? 255 : 0;
    }
    for (int y = 0; y < 32; y++) for (int x = 0; x < 32; x++) {
        float d = hypotf((float)x - 15.5f, (float)y - 15.5f);
        uint8_t *a = &sprites[(y * 32 + x) * 4], *b = a + 32 * 32 * 4;
        a[0] = (uint8_t)(x * 8), a[1] = (uint8_t)(y * 8), a[2] = 90, a[3] = d < 15 ? 255 : 0;      // a disc whose outside has colours too
        b[0] = b[1] = b[2] = (uint8_t)((x / 4 + y / 4) % 2 ? 230 : 60), b[3] = (uint8_t)(255 - x * 6);
    }
    sources = (DrawSources){.glyph_bitmaps = bitmaps, .bitmap_w = LETTERS * 12, .bitmap_h = 16, .glyph_msdf = fields, .msdf_w = LETTERS * GLYPH_W, .msdf_h = GLYPH_H,
                            .sprites = sprites, .sprite_w = 32, .sprite_h = 32, .sprite_layers = 2};
}

static void word(DrawList *l, const char *text, uint8_t kind, uint16_t xform, uint16_t clip, float x, float y, float size, uint32_t color, const Inst *ink) {
    for (; *text; text++, x += size * 0.75f) {
        const char *at = strchr(letters, *text);
        if (!at) continue;
        uint16_t n = (uint16_t)(at - letters);
        Inst *i = draw_inst(l, kind, xform, clip, x, y, kind == K_MSDF ? size * 0.75f : 12, kind == K_MSDF ? size : 16, color);
        if (kind == K_MSDF) i->uv[0] = (uint16_t)(n * GLYPH_W), i->uv[2] = (uint16_t)(i->uv[0] + GLYPH_W), i->uv[3] = GLYPH_H;
        else i->uv[0] = (uint16_t)(n * 12), i->uv[2] = (uint16_t)(i->uv[0] + 12), i->uv[3] = 16;
        i->param = size * 8 / GLYPH_H;
        if (ink) i->flags = ink->flags, memcpy(i->extra, ink->extra, sizeof i->extra);
    }
}

static void stamp(DrawList *l, uint16_t paper, uint16_t clip, float x, float y, uint16_t art, uint32_t seed, uint16_t pressure) {      // 176 x 52
    uint32_t color = art == ART_CONNECT ? 0xE6603A1E : 0xE62A28B4;
    Inst *frame = draw_inst(l, K_STAMP, paper, clip, x, y, 176, 52, color);
    frame->flags = FLAG_INK;
    frame->extra[0] = (uint16_t)seed, frame->extra[1] = (uint16_t)(seed >> 16), frame->extra[2] = pressure, frame->extra[3] = art;
    const char *text = art == ART_CONNECT ? "CONNECT" : "REFUSE";
    word(l, text, K_MSDF, paper, clip, x + 88 - (float)strlen(text) * 10.5f, y + 12, 28, color, frame);
}

enum { LENS_X = 200, LENS_Y = 160, LENS_R = 130 };

static void build_scene(DrawList *l, float zoom) {                          // a zoom above 1 draws only what the lens shows
    draw_list_clear(l);
    const float fx = LENS_X, fy = LENS_Y;
    uint16_t lens = zoom > 1 ? draw_clip(l, 0, fx - LENS_R, fy - LENS_R, 2 * LENS_R, 2 * LENS_R, LENS_R, 0) : 0;
    if (lens) draw_inst(l, K_RECT, 0, lens, 0, 0, SCENE_W, SCENE_H, 0xFF554433);
    for (int n = 0; n < 2; n++) {
        draw_depth(l, (uint32_t)(2 - n));                           // the first paper lies on top
        float px = n ? 330 : 175, py = n ? 175 : 150;
        uint16_t paper = draw_xform(l, fx + (px - fx) * zoom, fy + (py - fy) * zoom, n ? 2200 : 64400, zoom, 120, 120);
        uint16_t sheet = draw_clip(l, paper, 0, 0, 240, 240, 3, lens), photo = draw_clip(l, paper, 14, 150, 70, 70, 12, sheet), inner = draw_clip(l, paper, 20, 140, 100, 70, 0, photo);
        Inst *i = draw_inst(l, K_SHADOW, paper, lens, 2, 6, 240, 240, 0x70000000);
        i->param = 18, i->radius = 3;
        i = draw_inst(l, K_RECT, paper, lens, 0, 0, 240, 240, n ? 0xFFC8DCE6 : 0xFFE2F0F5);
        i->radius = 3, i->border = 0xFF96A8B0, i->param = 1;
        word(l, "NOTE TO CENTER", K_MSDF, paper, sheet, 14, 12, 20, 0xFF302820, NULL);
        word(l, "STOR TO COST", K_BITMAP_GLYPH, paper, sheet, 14, 40, 16, 0xFF504038, NULL);
        for (int r = 0; r < 6; r++) draw_inst(l, K_RECT, paper, sheet, 14, 64 + (float)r * 13, 260, r % 2 ? 1 : 0.35f, 0xFF806040);      // rules, over the edge
        i = draw_inst(l, K_SPRITE, paper, inner, 10, 145, 80, 80, 0xFFFFFFFF);
        i->tex = 0, i->uv[2] = i->uv[3] = 32, i->angle = 3000;
        i = draw_inst(l, K_SPRITE, paper, sheet, 95, 160, 48, 48, 0xC0FFFFFF);
        i->tex = 1, i->uv[2] = i->uv[3] = 32, i->radius = 8;
        i = draw_inst(l, K_RECT, paper, sheet, 160, 165, 60, 40, 0x604090E0);
        i->radius = 20, i->border = 0xB02030A0, i->param = 5, i->angle = 5000;
        draw_inst(l, K_OUTLINE, paper, sheet, 10, 10, 50, 50, 0xFFFFFFFF);          // nothing until src/text gives it curves
        stamp(l, paper, sheet, 40, 70, ART_CONNECT, 77 + (uint32_t)n, 230);
        stamp(l, paper, sheet, n ? 100 : 48, 128, ART_REFUSE, 0x12345678, n ? 255 : 180);
    }
    if (lens) {                                                     // its rim: a border without a fill
        draw_depth(l, 9);
        Inst *i = draw_inst(l, K_RECT, 0, 0, fx - LENS_R - 3, fy - LENS_R - 3, 2 * LENS_R + 6, 2 * LENS_R + 6, 0);
        i->radius = LENS_R + 3, i->border = 0xFF203040, i->param = 7;
    }
    draw_list_finish(l);
}

static uint8_t scene_cpu[SCENE_BYTES], scene_gpu[SCENE_BYTES];

static void clear_scene(uint8_t *image) {
    for (int i = 0; i < SCENE_W * SCENE_H; i++) memcpy(image + i * 4, (uint8_t[4]){51, 68, 85, 255}, 4);
}

static void write_image(const char *path, const uint8_t *rgba, int w, int h) {
    FILE *f = fopen(path, "wb");
    CHECK(f != NULL);
    if (!f) return;
    fprintf(f, "P6 %d %d 255\n", w, h);
    for (int i = 0; i < w * h; i++) fwrite(rgba + i * 4, 1, 3, f);
    fclose(f);
}

TEST(draw2d_raster_is_the_same_everywhere) {
    DrawList l = new_list(0, 200, 8, 8);
    make_sources();
    build_scene(&l, 1);
    CHECK_EQ(l.refused, 0);
    clear_scene(scene_cpu);
    draw2d_raster(&l, &sources, scene_cpu, SCENE_W, SCENE_H);
    test_digest("draw2d_scene", hash_bytes(HASH_START, scene_cpu, SCENE_BYTES));
    write_image(QGE_BUILD "/images/desk_cpu.ppm", scene_cpu, SCENE_W, SCENE_H);
}

TEST(draw2d_order_changes_the_image) {
    static uint8_t swapped[sizeof pixels];
    uint64_t hashes[3];
    for (int n = 0; n < 3; n++) {                   // red then blue, blue then red, blue then red with depths that turn them round
        DrawList l = new_list(0, 2, 1, 1);
        draw_depth(&l, n == 2 ? 5 : 0);
        draw_inst(&l, K_RECT, 0, 0, n ? 20 : 10, 10, 30, 30, n ? 0x80FF0000 : 0x800000FF);
        draw_depth(&l, n == 2 ? 4 : 0);
        draw_inst(&l, K_RECT, 0, 0, n ? 10 : 20, 10, 30, 30, n ? 0x800000FF : 0x80FF0000);
        draw_list_finish(&l);
        memset(swapped, 0, sizeof swapped);
        draw2d_raster(&l, &no_sources, swapped, SIDE, SIDE);
        hashes[n] = hash_bytes(HASH_START, swapped, sizeof swapped);
    }
    CHECK(hashes[0] != hashes[1]);
    CHECK(hashes[0] == hashes[2]);
}

// ---- a paper that is dragged ----
static double moving(uint8_t *out, float x, float y, bool ink) {      // returns the sum of all coverage
    DrawList l = new_list(0, 4, 2, 2);
    uint16_t paper = draw_xform(&l, x, y, 1500, 0.8f, 15, 15), sheet = draw_clip(&l, paper, 0, 0, 30, 30, 3, 0);
    draw_inst(&l, K_RECT, paper, 0, 0, 0, 30, 30, 0xFFFFFFFF)->radius = 3;
    draw_inst(&l, K_RECT, paper, sheet, 4, 8, 40, 0.4f, 0xFF000000);
    Inst *i = draw_inst(&l, K_RECT, paper, sheet, 4, 14, 20, 10, 0xFF000000);
    if (ink) i->flags = FLAG_INK, i->extra[0] = 3, i->extra[2] = 200;
    draw_list_finish(&l);
    memset(out, 0, SIDE * SIDE * 4);
    draw2d_raster(&l, &no_sources, out, SIDE, SIDE);
    double sum = 0;
    for (int n = 0; n < SIDE * SIDE; n++) sum += out[n * 4];
    return sum;
}

TEST(draw2d_moving_does_not_flicker) {
    static uint8_t a[SIDE * SIDE * 4], b[SIDE * SIDE * 4];
    int worst = 0;
    moving(a, 25.3f, 28.6f, true);                  // by whole pixels: the same picture somewhere else
    moving(b, 36.3f, 33.6f, true);
    for (int y = 0; y < SIDE - 5; y++) for (int x = 0; x < SIDE - 11; x++) {
        int d = abs(a[(y * SIDE + x) * 4] - b[((y + 5) * SIDE + x + 11) * 4]);
        worst = d > worst ? d : worst;
    }
    CHECK(worst <= 1);
    double first = moving(a, 30, 30, false), low = first, high = first;
    worst = 0;
    for (int step = 1; step <= 32; step++) {        // by 1/16 pixel: no pixel jumps, the brightness stays
        double sum = moving(step % 2 ? b : a, 30 + (float)step / 16, 30 + (float)step / 32, false);
        low = fmin(low, sum), high = fmax(high, sum);
        for (int n = 0; n < SIDE * SIDE * 4; n++) worst = abs(a[n] - b[n]) > worst ? abs(a[n] - b[n]) : worst;
    }
    printf("  1/16 pixel changes a pixel by %d of 255 at most, the sum by %.2f%%\n", worst, 100 * (high - low) / first);
    CHECK(worst <= 32);
    CHECK((high - low) / first < 0.01);
}

// ---- ink ----
static double ink_left(uint32_t seed, uint16_t pressure, float zoom, uint8_t *out) {      // of a solid 60x60 patch, as a share of its area
    enum { S = 240 };
    static uint8_t image[S * S * 4];
    DrawList l = new_list(0, 1, 2, 1);
    Inst *i = draw_inst(&l, K_RECT, draw_xform(&l, 0, 0, 0, zoom, 0, 0), 0, 0, 0, 60, 60, 0xFFFFFFFF);
    i->flags = FLAG_INK;
    i->extra[0] = (uint16_t)seed, i->extra[1] = (uint16_t)(seed >> 16), i->extra[2] = pressure;
    draw_list_finish(&l);
    memset(image, 0, sizeof image);
    draw2d_raster(&l, &no_sources, image, S, S);
    double sum = 0;
    int side = (int)(60 * zoom);
    for (int y = 0; y < side; y++) for (int x = 0; x < side; x++) sum += image[(y * S + x) * 4 + 3];
    if (out) memcpy(out, image, sizeof image);
    return sum / 255 / (side * side);
}

TEST(draw2d_ink_follows_pressure_and_zoom) {
    static uint8_t a[240 * 240 * 4], b[240 * 240 * 4];
    double full = ink_left(1, 255, 1, a), light = ink_left(1, 176, 1, NULL), zoomed = ink_left(1, 176, 4, NULL);
    printf("  ink left: %.2f at pressure 255, %.2f at 176, %.2f at 176 and 4x\n", full, light, zoomed);
    CHECK(full > 0.85 && full <= 1);
    CHECK(light > 0.5 && light < full - 0.1);
    CHECK(fabs(light - zoomed) < 0.05);
    ink_left(2, 255, 1, b);
    CHECK(memcmp(a, b, sizeof a) != 0);             // another seed, another pattern
    ink_left(1 | 1u << 20, 255, 1, b);
    CHECK(memcmp(a, b, sizeof a) != 0);

    // The same pattern whatever draws it: a tile over the left half, turned by a quarter, changes nothing.
    DrawList l = new_list(0, 2, 2, 1);
    for (int n = 0; n < 2; n++) {
        Inst *i = draw_inst(&l, K_RECT, 0, 0, n ? 30 : 0, 0, 30, 30, 0xFFFFFFFF);
        i->flags = FLAG_INK, i->extra[0] = 1, i->extra[2] = 255, i->angle = n ? 16384 : 0;
    }
    draw_list_finish(&l);
    memset(b, 0, sizeof b);
    draw2d_raster(&l, &no_sources, b, 240, 240);
    int different = 0;
    for (int y = 0; y < 30; y++) for (int x = 0; x < 60; x++) different += abs(a[(y * 240 + x) * 4] - b[(y * 240 + x) * 4]) > 1;
    CHECK_EQ(different, 0);
}

// ---- on a GPU ----
static double psnr(const uint8_t *a, const uint8_t *b, size_t n) {
    double sum = 0;
    for (size_t i = 0; i < n; i++) sum += (a[i] - b[i]) * (a[i] - b[i]);
    return sum == 0 ? 99 : 10 * log10(255.0 * 255.0 * (double)n / sum);
}

TEST(draw2d_gpu_matches_the_raster) {
    if (!test_option("gpu", 0)) { printf("  skipped, needs --gpu=1\n"); return; }
    make_sources();
    DrawSources without = sources;                  // the pictures come later, as those of a game do
    without.sprites = NULL, without.sprite_w = without.sprite_h = without.sprite_layers = 0;
    bool ready = gpu_init(GPU_OFFSCREEN, NULL, QGE_BUILD "/shaders") && draw2d_init(400, 16, 16, &without) && draw2d_sheet(sources.sprites, 32, 2, false);
    if (!ready) {
        printf("  skipped: %s\n", gpu_error());
        gpu_shutdown();
        return;
    }
    gpu_seal();
    gpu_frame_size(SCENE_W, SCENE_H);
    DrawList desk = new_list(0, 200, 8, 8), lens = new_list(1, 200, 8, 8);
    const DrawList *lists[] = {&desk, &lens};
    static const float zooms[] = {1, 3, 24};
    double worst = 99;
    for (int z = 0; z < 3; z++) {
        uint32_t w, h;
        build_scene(&desk, 1);
        build_scene(&lens, zooms[z]);
        CHECK(gpu_begin(&w, &h) && w == SCENE_W && h == SCENE_H);
        draw2d_upload(lists, 2);
        gpu_pass_begin(&(GpuPass){.clear = {0.2f, 68 / 255.0f, 1 / 3.0f, 1}});
        draw2d_draw(0, w, h);
        if (z) draw2d_draw(1, w, h);                // starts in the middle of every table
        gpu_pass_end();
        gpu_end();
        CHECK(gpu_readback((GpuTexture){0}, scene_gpu, SCENE_BYTES));
        clear_scene(scene_cpu);
        draw2d_raster(&desk, &sources, scene_cpu, SCENE_W, SCENE_H);
        if (z) draw2d_raster(&lens, &sources, scene_cpu, SCENE_W, SCENE_H);
        int largest = 0;
        for (int i = 0; i < SCENE_BYTES; i++) largest = abs(scene_cpu[i] - scene_gpu[i]) > largest ? abs(scene_cpu[i] - scene_gpu[i]) : largest;
        double db = psnr(scene_cpu, scene_gpu, SCENE_BYTES);
        printf("  zoom %g: %.1f dB, largest difference %d of 255\n", (double)zooms[z], db, largest);
        worst = fmin(worst, db);
        if (z == 0) write_image(QGE_BUILD "/images/desk_gpu.ppm", scene_gpu, SCENE_W, SCENE_H);
        if (z == 1) write_image(QGE_BUILD "/images/lens_gpu.ppm", scene_gpu, SCENE_W, SCENE_H);
        if (z == 2) write_image(QGE_BUILD "/images/lens_far_gpu.ppm", scene_gpu, SCENE_W, SCENE_H);
    }
    CHECK(worst > 45);                              // PRD M6
    gpu_shutdown();
}

// Pictures lie side by side in a layer without a gap. This one is green and all around it is red: turned, large as below the lens,
// small and mirrored, nothing red may come in with its edge.
static DrawSources green_in_red(DrawList *l) {                       // free(sprites) afterwards
    enum { LAYER = 2048, X = 1031, Y = 1500 };                        // a layer as large as those of src/session/pictures.c
    uint8_t *texels = malloc((size_t)LAYER * LAYER * 4);
    for (uint32_t i = 0; i < LAYER * LAYER; i++) {
        const bool inside = i % LAYER >= X && i % LAYER < X + 16 && i / LAYER >= Y && i / LAYER < Y + 16;
        memcpy(texels + (size_t)i * 4, inside ? (const uint8_t[4]){0, 255, 0, 255} : (const uint8_t[4]){255, 0, 0, 255}, 4);
    }
    draw_list_clear(l);
    for (int k = 0; k < 48; k++) {
        static const float SCALES[] = {0.4f, 1, 3.7f, 6.3f};
        const uint16_t place = draw_xform(l, 25 + (float)(k % 8) * 58.3f, 30 + (float)(k / 8) * 50.7f, (uint16_t)(k * 2731), SCALES[k % 4], 0, 0);
        const float side = 44 / SCALES[k % 4] / (k % 3 ? 1 : 1.7f);
        Inst *i = draw_inst(l, K_SPRITE, place, 0, -side / 2, -side / 2, side, side, 0xFFFFFFFF);
        const int flip = k / 4 % 2 * 2;
        i->uv[flip] = X, i->uv[1] = Y, i->uv[2 - flip] = X + 16, i->uv[3] = Y + 16;
        i->angle = (uint16_t)(k % 5 * 7001);
    }
    draw_list_finish(l);
    return (DrawSources){.sprites = texels, .sprite_w = LAYER, .sprite_h = LAYER, .sprite_layers = 1};
}
static bool only_green(const uint8_t *image) {
    uint32_t green = 0, red = 0;
    for (size_t i = 0; i < SCENE_BYTES; i += 4) green += image[i + 1] > 250, red += image[i] > 0;
    if (red) printf("  %u pixels have something of their neighbour\n", red);
    return green > 20000 && !red;
}

TEST(draw2d_pictures_take_nothing_from_their_neighbours) {
    DrawList l = new_list(0, 200, 64, 8);
    const DrawSources src = green_in_red(&l);
    memset(scene_cpu, 0, SCENE_BYTES);
    draw2d_raster(&l, &src, scene_cpu, SCENE_W, SCENE_H);
    CHECK(only_green(scene_cpu));
    free((void *)src.sprites);
}

TEST(draw2d_gpu_pictures_take_nothing_from_their_neighbours) {
    if (!test_option("gpu", 0)) { printf("  skipped, needs --gpu=1\n"); return; }
    DrawList l = new_list(0, 200, 64, 8);
    const DrawSources src = green_in_red(&l);
    const bool ready = gpu_init(GPU_OFFSCREEN, NULL, QGE_BUILD "/shaders") && draw2d_init(400, 64, 16, &src);
    free((void *)src.sprites);
    if (!ready) {
        printf("  skipped: %s\n", gpu_error());
        gpu_shutdown();
        return;
    }
    gpu_seal();
    gpu_frame_size(SCENE_W, SCENE_H);
    const DrawList *lists[] = {&l};
    uint32_t w, h;
    CHECK(gpu_begin(&w, &h));
    draw2d_upload(lists, 1);
    gpu_pass_begin(&(GpuPass){.clear = {0, 0, 0, 1}});
    draw2d_draw(0, w, h);
    gpu_pass_end();
    gpu_end();
    CHECK(gpu_readback((GpuTexture){0}, scene_gpu, SCENE_BYTES));
    write_image(QGE_BUILD "/images/neighbours_gpu.ppm", scene_gpu, SCENE_W, SCENE_H);
    CHECK(only_green(scene_gpu));
    gpu_shutdown();
}
