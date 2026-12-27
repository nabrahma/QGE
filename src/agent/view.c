// `qge look`: one image or model by itself, on one picture that says everything: all pictures of a sheet, a model from eight sides and in
// its animations, the black shape, the real size. Nothing is played and no graphics card is needed.
#include "agent/inner.h"
#include "assets/model_blob.h"
#include "text/text.h"
#include <math.h>
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

enum { VIEW_W = 1200, VIEW_H = 1500, GAP = 8, LABEL = 20, LABELS = 256, CELLS = 48, SIDES = 8, MOMENTS = 6, CLIPS = 8 };
static const uint32_t PAPER = 0xFF1C1814, DARK = 0xFF2A2420, LIGHT = 0xFFB8C4C8, INK = 0xFFC2D8E2, FAINT = 0xFF8A8480, LINE = 0xFF5C5450;    // red in the low byte
static struct {
    uint32_t *px, h;                                       // VIEW_W wide; h: used so far
    struct { char text[96]; uint32_t x, y, color; } labels[LABELS];
    uint32_t  label_count;
} V;

static void label(uint32_t x, uint32_t y, uint32_t color, const char *format, ...) __attribute__((format(printf, 4, 5)));
static void label(uint32_t x, uint32_t y, uint32_t color, const char *format, ...) {
    if (V.label_count == LABELS) return;
    va_list arguments;
    va_start(arguments, format);
    vsnprintf(V.labels[V.label_count].text, sizeof V.labels[0].text, format, arguments);
    va_end(arguments);
    V.labels[V.label_count].x = x, V.labels[V.label_count].y = y, V.labels[V.label_count++].color = color;
}
static void box(uint32_t x, uint32_t y, uint32_t w, uint32_t h, uint32_t color) {
    for (uint32_t r = y; r < y + h && r < VIEW_H; r++) for (uint32_t c = x; c < x + w && c < VIEW_W; c++) V.px[(size_t)r * VIEW_W + c] = color;
}
static uint32_t over(uint32_t below, uint32_t above) {
    const uint32_t a = above >> 24;
    uint32_t out = 0xFF000000u;
    for (int k = 0; k < 24; k += 8) out |= ((above >> k & 0xFF) * a + (below >> k & 0xFF) * (255 - a) + 127) / 255 << k;
    return out;
}

// ---- an image ----
typedef struct { const uint32_t *px; uint32_t sheet, w, h, columns, count; } Sheet;     // sheet: pixels from line to line
typedef enum { AS_IT_IS, AS_SHAPE } How_seen;
static uint32_t texel(const Sheet *s, uint32_t n, uint32_t x, uint32_t y) { return s->px[(size_t)(n / s->columns * s->h + y) * s->sheet + n % s->columns * s->w + x]; }
static void put_picture(const Sheet *s, uint32_t n, uint32_t x0, uint32_t y0, uint32_t w, uint32_t h, How_seen how) {      // w, h: how large it is shown
    for (uint32_t y = 0; y < h && y0 + y < VIEW_H; y++)
        for (uint32_t x = 0; x < w && x0 + x < VIEW_W; x++) {
            uint32_t *to = &V.px[(size_t)(y0 + y) * VIEW_W + x0 + x];
            if (w >= s->w) {
                const uint32_t c = texel(s, n, x * s->w / w, y * s->h / h);
                *to = over(*to, how == AS_SHAPE ? c & 0xFF000000u : c);
                continue;
            }
            uint32_t sum[4] = {0}, many = 0;               // smaller than it is: the middle of all that falls together
            for (uint32_t v = y * s->h / h; v < (y + 1) * s->h / h + (s->h < h); v++) for (uint32_t u = x * s->w / w; u < (x + 1) * s->w / w; u++) {
                const uint32_t c = texel(s, n, u, v), a = c >> 24;
                for (int k = 0; k < 3; k++) sum[k] += (c >> (8 * k) & 0xFF) * a / 255;
                sum[3] += a, many++;
            }
            if (!many || !sum[3]) continue;
            const uint32_t a = sum[3] / many;
            uint32_t c = a << 24;
            if (how == AS_IT_IS && a) for (int k = 0; k < 3; k++) { const uint32_t v = sum[k] / many * 255 / a; c |= (v > 255 ? 255 : v) << (8 * k); }
            *to = over(*to, c);
        }
}
// How many times as large, whole numbers for small pictures, so that every pixel stays a square.
static void fit(uint32_t w, uint32_t h, uint32_t room_w, uint32_t room_h, uint32_t most, uint32_t *out_w, uint32_t *out_h) {
    uint32_t times = room_w / w < room_h / h ? room_w / w : room_h / h;
    if (times > most) times = most;
    if (times) { *out_w = w * times, *out_h = h * times; return; }
    const float s = fminf((float)room_w / (float)w, (float)room_h / (float)h);
    *out_w = (uint32_t)((float)w * s), *out_h = (uint32_t)((float)h * s);
    if (!*out_w) *out_w = 1;
    if (!*out_h) *out_h = 1;
}
static int by_number(const void *a, const void *b) { const uint32_t x = *(const uint32_t *)a, y = *(const uint32_t *)b; return (x > y) - (x < y); }

static void view_image(const char *name, const Blob *b, const Style *style) {
    const ImageBlob *i = b->content;
    const Sheet s = {(const uint32_t *)(const void *)b->pixels, i->width, i->width / i->columns, i->height / i->rows, i->columns, i->columns * i->rows};
    const uint32_t shown = s.count < CELLS ? s.count : CELLS;
    // Cells as large as they can be, all on half of the page.
    uint32_t columns = 1, w = 0, h = 0;
    for (uint32_t c = 1; c <= shown && c <= 12; c++) {
        const uint32_t rows = (shown + c - 1) / c, room_w = (VIEW_W - GAP) / c - GAP, room_h = (VIEW_H / 2) / rows - GAP - LABEL;
        uint32_t cw, ch;
        if (room_h > VIEW_H) continue;
        fit(s.w, s.h, room_w, room_h, 16, &cw, &ch);
        if (cw > w) columns = c, w = cw, h = ch;
    }
    if (i->rows > 1 && i->columns <= 12 && shown == s.count) {      // the rows of a sheet mean something: directions, animations
        uint32_t cw, ch;
        fit(s.w, s.h, (VIEW_W - GAP) / i->columns - GAP, (VIEW_H / 2) / i->rows - GAP - LABEL, 16, &cw, &ch);
        if (cw * 3 >= w * 2) columns = i->columns, w = cw, h = ch;
    }
    uint32_t y = V.h;
    for (uint32_t n = 0; n < shown; n++) {
        const uint32_t x = GAP + n % columns * (w + GAP), at = y + n / columns * (h + GAP + LABEL);
        label(x, at, INK, "%u", n);
        box(x, at + LABEL, w, h, DARK);
        put_picture(&s, n, x, at + LABEL, w, h, AS_IT_IS);
    }
    y += (shown + columns - 1) / columns * (h + GAP + LABEL) + GAP;
    // On light, as a black shape, and at its real size: what the player sees is none of the large ones.
    uint32_t x = GAP, bw, bh;
    fit(s.w, s.h, 220, 220, 8, &bw, &bh);
    label(x, y, FAINT, "on light"), box(x, y + LABEL, bw, bh, LIGHT), put_picture(&s, 0, x, y + LABEL, bw, bh, AS_IT_IS), x += bw + 2 * GAP;
    label(x, y, FAINT, "its shape"), box(x, y + LABEL, bw, bh, LIGHT), put_picture(&s, 0, x, y + LABEL, bw, bh, AS_SHAPE), x += bw + 2 * GAP;
    if (shown > 1) {                                       // where it slides, the shapes lie apart
        label(x, y, FAINT, "all over each other"), box(x, y + LABEL, bw, bh, LIGHT);
        for (uint32_t n = 0; n < shown; n++)
            for (uint32_t v = 0; v < bh; v++) for (uint32_t u = 0; u < bw; u++)
                if (texel(&s, n, u * s.w / bw, v * s.h / bh) >> 24 > 127) { uint32_t *to = &V.px[(size_t)(y + LABEL + v) * VIEW_W + x + u]; *to = over(*to, 0x40000000u); }
        x += (bw > 140 ? bw : 140) + 2 * GAP;
    }
    uint32_t low = bh, real_w = 0;
    if (s.h <= 220) {
        for (uint32_t n = 0; n < shown && real_w + s.w + 4 < 260; n++) put_picture(&s, n, x + real_w, y + LABEL, s.w, s.h, AS_IT_IS), real_w += s.w + 4;
        label(x, y, FAINT, "real size");
        x += (real_w > 90 ? real_w : 90) + 2 * GAP;
        low = s.h > low ? s.h : low;
    }
    // Its colours, the most used first.
    const size_t all = (size_t)i->width * i->height;
    uint32_t *px = malloc(all * 4), count = 0, soft = 0, foreign = 0;
    typedef struct { uint32_t many, color; } Used;
    Used most[32] = {{0}};
    for (size_t k = 0; px && k < all; k++) px[k] = s.px[k] >> 24 ? s.px[k] : 0, soft += s.px[k] >> 24 && s.px[k] >> 24 < 255;
    if (px) qsort(px, all, 4, by_number);
    for (size_t k = 0, next; px && k < all; k = next) {
        for (next = k + 1; next < all && px[next] == px[k];) next++;
        if (!px[k]) continue;
        count++, foreign += style->palette.ramp_count && !art_palette_exact(&style->palette, px[k]);
        Used u = {(uint32_t)(next - k), px[k]};
        for (size_t m = 0; m < 32; m++) if (u.many > most[m].many) { const Used was = most[m]; most[m] = u; u = was; }
    }
    free(px);
    label(x, y, FAINT, "%u colours", count);
    for (uint32_t m = 0; m < 32 && most[m].many; m++) {
        const uint32_t sx = x + m % 8 * 22, sy = y + LABEL + m / 8 * 22;
        box(sx, sy, 20, 20, most[m].color | 0xFF000000u);
        if (style->palette.ramp_count && !art_palette_exact(&style->palette, most[m].color)) box(sx + 6, sy + 6, 8, 8, 0xFFFF00FFu);      // a foreign one
    }
    V.h = y + LABEL + low + GAP;
    char pixels[96] = "";
    if (style->pixels > 0) snprintf(pixels, sizeof pixels, ", %.2f m high with %g pixels for a metre", (double)((float)s.h / style->pixels), (double)style->pixels);
    say("image %s: %u picture%s of %u x %u%s, %u colours%s", name, s.count, s.count == 1 ? "" : "s", s.w, s.h, pixels, count, soft ? ", some of it half see-through" : "");
    if (shown < s.count) say("  the first %u of them are shown", shown);
    if (foreign) say("  %u of the colours are not in the palette of style.txt: those with a pink dot", foreign);
}

// ---- a model ----
static bool view_model(const char *name, const Blob *b, const Options *o) {
    const ModelBlob *m = b->content;
    const ModelClip *clips = (const ModelClip *)(const void *)((const char *)m + m->clips);
    const ModelPart *parts = (const ModelPart *)(const void *)((const char *)m + m->parts);
    const float high = m->high[1] - m->low[1], wide = fmaxf(fmaxf(m->high[0] - m->low[0], m->high[2] - m->low[2]), 0.01f), reach = fmaxf(wide, high);
    const bool one = o->clip != NULL;
    const int32_t only = one ? art_figure_clip(m, o->clip) : -1;
    if (one && only < 0) {
        Nearest near;
        nearest_start(&near, o->clip, strlen(o->clip));
        for (uint32_t i = 0; i < m->clip_count; i++) nearest_try(&near, clips[i].name, strlen(clips[i].name));
        mistake("%s has no animation %s%s%s", name, o->clip, nearest_found(&near) ? ". Did you mean " : "", nearest_found(&near) ? nearest_found(&near) : "");
        return false;
    }
    const uint32_t cell = (VIEW_W - GAP) / 4 - GAP, small = (VIEW_W - GAP) / MOMENTS - GAP;
    const size_t room = art_figure_bytes(m, cell, cell);
    void *memory = malloc(room);
    if (!memory) { mistake("not enough memory"); return false; }
    // From eight sides, a little from above. The feet stand on a line, one stroke is a metre.
    ArtFigure f = {.model = m, .clip = -1, .pitch = 12, .scale = (float)cell * 0.8f / reach};
    const uint32_t sides = one ? 0 : SIDES;
    for (uint32_t i = 0; i < sides; i++) {
        const uint32_t x = GAP + i % 4 * (cell + GAP), y = V.h + i / 4 * (cell + GAP + LABEL);
        f.turn = (float)i * 45;
        const float x0 = (float)cell / 2, y0 = (float)cell * 0.9f + m->low[1] * f.scale;
        label(x, y, INK, "turn %u%s", i * 45, i == 0 ? ", from the front" : i == 2 ? ", looks right" : "");
        box(x, y + LABEL, cell, cell, DARK);
        box(x, y + LABEL + (uint32_t)((float)cell * 0.9f), cell, 1, LINE);
        for (float at = 0; at <= reach * 1.2f && f.scale > 4; at += 1) box(x + 2, y + LABEL + (uint32_t)fmaxf((float)cell * 0.9f - at * f.scale, 0), 8, 1, FAINT);
        art_figure_view(&f, V.px + (size_t)(y + LABEL) * VIEW_W + x, VIEW_W, cell, cell, x0, y0, false, memory, room);
    }
    V.h += sides / 4 * (cell + GAP + LABEL);
    // Its animations, seen from half the side, and the black shape under a single one.
    f.turn = 60, f.scale = (float)small * 0.72f / reach;
    uint32_t shown = 0;
    for (uint32_t c = 0; c < m->clip_count && shown < CLIPS && V.h + small + LABEL + GAP < VIEW_H; c++) {
        if (one && (int32_t)c != only) continue;
        const float length = (float)(clips[c].frames - 1) / MODEL_CLIP_HZ;
        for (uint32_t row = 0; row < (one ? 3u : 1u); row++) {     // alone: from the front, from the side, and as a shape
            f.clip = (int32_t)c, f.turn = !one ? 60 : row == 0 ? 0 : 90;
            for (uint32_t k = 0; k < MOMENTS; k++) {
                const uint32_t x = GAP + k * (small + GAP);
                f.seconds = length * (float)k / (MOMENTS - 1);
                if (k == 0) label(x, V.h, INK, "%s, %.2f s%s", clips[c].name, (double)length, !one ? "" : row == 0 ? ", front" : row == 1 ? ", side" : ", its shape");
                else label(x, V.h, FAINT, "%.2f", (double)f.seconds);
                box(x, V.h + LABEL, small, small, row == 2 ? LIGHT : DARK);
                box(x, V.h + LABEL + (uint32_t)((float)small * 0.88f), small, 1, LINE);
                art_figure_view(&f, V.px + (size_t)(V.h + LABEL) * VIEW_W + x, VIEW_W, small, small, (float)small / 2, (float)small * 0.88f + m->low[1] * f.scale, row == 2, memory, room);
            }
            V.h += small + LABEL + GAP;
        }
        shown++;
    }
    free(memory);
    char list[512] = "";
    size_t used = 0;
    for (uint32_t i = 0; i < m->part_count && used < sizeof list - 48; i++) used += (size_t)snprintf(list + used, sizeof list - used, "%s%s", i ? ", " : "", parts[i].name);
    say("model %s: %.2f m high, %.2f wide and %.2f deep, %u triangles, %u joint%s", name, (double)high, (double)(m->high[0] - m->low[0]), (double)(m->high[2] - m->low[2]), m->index_count / 3, m->joint_count,
        m->joint_count == 1 ? "" : "s");
    say("  materials: %s", list);
    if (fabsf(m->low[1]) > 0.05f * high) say("  its lowest point is at %.2f m, so it %s", (double)m->low[1], m->low[1] < 0 ? "sinks into the ground" : "hangs in the air");
    if (!one && shown < m->clip_count) say("  %u of its %u animations are shown. `qge look %s --clip <name>` shows one, large", shown, m->clip_count, name);
    return true;
}

// ---- all of them, side by side and as large as in the game: does this look like one game? ----
static uint32_t view_all(const Options *o, const Style *style, const char *images, const char *models) {
    enum { MOST = 200 };
    static char names[2][128 * 1024];
    uint32_t count = 0, x = GAP, row = 0;
    const float metre = style->pixels > 0 ? style->pixels * (style->pixels >= 48 ? 1 : style->pixels >= 24 ? 2 : 3) : 64;    // pixels on this picture
    for (int k = 0; k < 2; k++) {
        const char *folder = k ? models : images;
        if (plat_list_files(folder, ".blob", names[k], sizeof names[k]) <= 0) continue;
        for (char *at = names[k], *end; (end = strchr(at, '\n')) != NULL && count < MOST; at = end + 1) {
            *end = 0;
            Blob b;
            if (!blob_read(path_join(folder, "/", at).text, k ? BLOB_MODEL : BLOB_IMAGE, &b)) continue;
            end[-5] = 0;
            uint32_t w, h;
            const ImageBlob *i = b.content;
            const ModelBlob *m = b.content;
            const Sheet s = k ? (Sheet){0} : (Sheet){(const uint32_t *)(const void *)b.pixels, i->width, i->width / i->columns, i->height / i->rows, i->columns, i->columns * i->rows};
            float shrink = 1;
            if (k) {
                w = (uint32_t)(fmaxf(m->high[0] - m->low[0], m->high[2] - m->low[2]) * metre * 1.3f) + 8, h = (uint32_t)((m->high[1] - m->low[1]) * metre * 1.15f) + 8;
                shrink = fminf(1, fminf(280 / (float)w, 280 / (float)h));
                w = (uint32_t)((float)w * shrink) + 1, h = (uint32_t)((float)h * shrink) + 1;
            } else {
                const float by = style->pixels > 0 ? metre / style->pixels : 1;
                w = (uint32_t)((float)s.w * by), h = (uint32_t)((float)s.h * by);
                if (w > 280 || h > 280) { shrink = 0.5f; fit(s.w, s.h, 280, 280, 1, &w, &h); }
            }
            const uint32_t cell = w > 90 ? w : 90;
            if (x + cell + GAP > VIEW_W) x = GAP, V.h += row + LABEL + GAP, row = 0;
            if (V.h + LABEL + h + GAP > VIEW_H) { blob_free(&b); say("  there was no room for %s and what comes after it", at); return count; }
            label(x, V.h, shrink < 1 ? FAINT : INK, "%.14s%s", at, shrink < 1 ? " (small)" : "");
            box(x, V.h + LABEL, w, h, DARK);
            if (k) {
                const size_t room = art_figure_bytes(m, w, h);
                void *memory = malloc(room);
                const ArtFigure f = {.model = m, .clip = -1, .pitch = 12, .turn = 35, .scale = metre * shrink};
                if (memory) art_figure_view(&f, V.px + (size_t)(V.h + LABEL) * VIEW_W + x, VIEW_W, w, h, (float)w / 2, (float)h * 0.95f + m->low[1] * f.scale, false, memory, room);
                free(memory);
            } else put_picture(&s, 0, x, V.h + LABEL, w, h, AS_IT_IS);
            if (h > row) row = h;
            x += cell + GAP, count++;
            blob_free(&b);
        }
    }
    V.h += row + LABEL + GAP;
    if (count) say("%u of the images and models of %s, %s. (small): it was too large for that", count, o->given_count == 0 ? "this game" : o->folder, style->pixels > 0 ? "each as large as in the game" : "models with 64 pixels for a metre, images pixel by pixel");
    return count;
}

// The font of the program, for the labels.
static bool letters_open(Arena *a, DrawList *l) {
    static uint32_t blob[4 * 1024 * 1024];                 // 16 MB, of which only what is read is touched
    const int64_t bytes = plat_read_file("pack:/assets/fonts/noto-sans.blob", blob, sizeof blob);
    return bytes > 0 && text_init(a, blob, (size_t)bytes) && draw_list_init(l, a, 8192, 16, 16);
}
static bool write_view(const Options *o, const char *name) {
    const size_t block = TEXT_ARENA_BYTES + 4 * 1024 * 1024;
    void *memory = malloc(block), *png = malloc(png_room(VIEW_W, VIEW_H));
    Arena a = arena_make(memory, memory ? block : 0);
    DrawList l;
    bool done = false;
    if (V.h > VIEW_H) V.h = VIEW_H;
    if (memory && png && letters_open(&a, &l)) {
        DrawSources sources = {0};
        text_sources(&sources);
        for (uint32_t i = 0; i < V.label_count; i++) text_draw(&l, text_layout(V.labels[i].text, 16, 0), (float)V.labels[i].x, (float)V.labels[i].y - 1, V.labels[i].color, 0, 0, TEXT_AUTO);
        draw_list_finish(&l);
        draw2d_raster(&l, &sources, (uint8_t *)V.px, VIEW_W, V.h);
        const Path path = o->out ? path_out(o->out) : path_out(path_join(path_join(o->folder, "/.qge/shots/look-", name).text, ".png", "").text);
        const size_t bytes = png_write((const uint8_t *)V.px, VIEW_W, V.h, png);
        done = path.text[0] && plat_write_file(path.text, png, bytes);
        if (done) say("%s", path.text);
        else mistake("%s: %s", path.text, plat_error());
        text_init(&a, "", 0);                              // it forgets the memory that goes now
    } else mistake("not enough memory for the picture");
    free(memory), free(png);
    return done;
}

int view_command(const Options *given) {
    Options o = *given;
    static Style style;
    if (o.given_count && plat_file_size(path_join(o.given[0], "/main.lua", "").text) >= 0 && o.given_count == 1) o.folder = o.given[0], o.given_count = 0;    // qge look my-game: all of it
    else o.folder = o.given_count == 2 ? o.given[1] : ".";
    const char *name = o.given_count ? o.given[0] : NULL;
    if (!folder_is_project(&o)) return 2;
    if (o.out && !may_write(o.out, ".png", "a picture")) return 2;
    if (o.clip && !name) return wrong_use("--clip needs the name of a model: qge look knight --clip run");
    const Path assets = path_join(o.folder, "/assets", ""), cooked = path_join(o.folder, "/.qge/cooked", ""), plain = path_join(o.folder, "/.qge/look", ""), art = path_join(o.folder, "/art/models", "");
    const Path images = path_join(cooked.text, "/images", ""), models = path_join(plain.text, "/models", ""), art_models = path_join(o.folder, "/.qge/art/models", "");
    if (!style_read(o.folder, &style)) return end_fail("style.txt has mistakes");
    if (plat_is_folder(assets.text)) {
        cook_files(assets.text, cooked.text, false, "assets");
        if (plat_is_folder(path_join(assets.text, "/models", "").text)) cook_files(assets.text, plain.text, true, "assets");
    }
    if (plat_is_folder(art.text)) cook_files(path_join(o.folder, "/art", "").text, path_join(o.folder, "/.qge/art", "").text, true, "art");
    if (mistakes()) return end_fail("no picture was made");
    memset(&V, 0, sizeof V);
    V.px = malloc((size_t)VIEW_W * VIEW_H * 4);
    if (!V.px) { mistake("not enough memory"); return end_fail("no picture was made"); }
    for (size_t i = 0; i < (size_t)VIEW_W * VIEW_H; i++) V.px[i] = PAPER;
    V.h = GAP;
    bool fine = false;
    int code = 0;
    if (!name) {
        fine = view_all(&o, &style, images.text, models.text) > 0;
        if (!fine) code = wrong_use("%s has no images and no models in assets/ yet", given->given_count ? o.folder : "this game");
    } else {
        Blob b;
        bool found = false;
        const Path places[3] = {models, art_models, images};
        for (int i = 0; i < 3 && !found; i++) {
            if (strpbrk(name, "/\\") || !blob_read(path_join(path_join(places[i].text, "/", name).text, ".blob", "").text, i < 2 ? BLOB_MODEL : BLOB_IMAGE, &b)) continue;
            found = true;
            if (i < 2) fine = view_model(name, &b, &o);
            else if (o.clip) mistake("%s is an image, and --clip is for models", name);
            else view_image(name, &b, &style), fine = true;
            blob_free(&b);
        }
        if (!found) {
            static char names[128 * 1024];
            Nearest near;
            nearest_start(&near, name, strlen(name));
            for (int i = 0; i < 3; i++) {
                if (plat_list_files(places[i].text, ".blob", names, sizeof names) < 0) continue;
                for (const char *at = names, *end; (end = strchr(at, '\n')) != NULL; at = end + 1) nearest_try(&near, at, (size_t)(end - at) - 5);
            }
            const char *meant = nearest_found(&near);
            code = wrong_use("there is no image or model %s in assets/, and no model in art/models%s%s%s", name, meant ? ". Did you mean " : "", meant ? meant : "", meant ? "?" : "");
        }
    }
    if (!code) {
        fine = fine && write_view(&o, name ? name : "all");
        code = fine ? end_ok("%ux%u, about %u tokens", VIEW_W, V.h, ((VIEW_W + 27) / 28) * ((V.h + 27) / 28)) : end_fail("no picture was made");
    }
    free(V.px);
    return code;
}
