// style.txt: what all pictures and models of a game have in common. Somebody who joins later, or an agent that never saw the others, keeps
// to it because `qge check` says where a file does not. Nothing is a rule that nobody wrote down.
#include "agent/inner.h"
#include "assets/model_blob.h"
#include "world/world.h"
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

enum { STYLE_BYTES = 64 * 1024, LINE = 512 };

static const char *const KEYS[3] = {"pixels, light, outline", "colors, edges, size, height", "colors, triangles, height"};
static void unknown(const TextLine *l, int section) {
    mistake("style.txt:%u: there is no %.*s here. There are %s", l->number, (int)l->key_bytes, l->key, KEYS[section]);
}
static bool whole(const char *text, uint32_t most, uint32_t *out) {
    int64_t n;
    if (!parse_whole(text, strlen(text), 1, most, &n)) return false;
    *out = (uint32_t)n;
    return true;
}

static void read_rule(StyleRule *r, const TextLine *l, const char *value) {
    const char *at = value, *end = value + strlen(value), *dots;
    if (text_is(l->key, l->key_bytes, "colors")) {
        if (strcmp(value, "palette") == 0) r->palette = true;
        else if (r->models || !whole(value, 65536, &r->colors)) mistake("style.txt:%u: colors is `palette`%s", l->number, r->models ? "" : ", or how many an image may have, such as 24");
    } else if (!r->models && text_is(l->key, l->key_bytes, "edges")) {
        if (strcmp(value, "hard") == 0) r->hard = true;
        else if (strcmp(value, "soft") != 0) mistake("style.txt:%u: edges is hard, where a pixel is there or not, or soft", l->number);
        else r->hard = false;
    } else if (!r->models && text_is(l->key, l->key_bytes, "size")) {
        char w[LINE];
        const char *x = strchr(value, 'x');
        snprintf(w, sizeof w, "%.*s", x ? (int)(x - value) : 0, value);
        if (!x || !whole(w, 16384, &r->w) || !whole(x + 1, 16384, &r->h)) mistake("style.txt:%u: size is the width and height of one picture, such as size = 32x48", l->number);
    } else if (r->models && text_is(l->key, l->key_bytes, "triangles")) {
        if (!whole(value, 1000000, &r->triangles)) mistake("style.txt:%u: triangles is the most that a model may have, such as triangles = 3000", l->number);
    } else if (text_is(l->key, l->key_bytes, "height")) {
        dots = strstr(value, "..");
        const char *rest = dots ? dots + 2 : value;
        const bool fine = text_number(&at, dots ? dots : end, &r->low) && text_number(&rest, end, &r->high) && r->low > 0 && r->high >= r->low;
        if (!fine) mistake("style.txt:%u: height is from the lowest to the highest in %s, such as height = %s", l->number, r->models ? "metres" : "pixels", r->models ? "1.5..2.2" : "40..56"), r->high = 0;
    } else unknown(l, 1 + r->models);
}

bool style_parse(const char *text, size_t bytes, Style *out) {
    memset(out, 0, sizeof *out);
    art_palette_clear(&out->palette);
    const uint32_t before = mistakes();
    enum { NOWHERE, STYLE, PALETTE, RULE } where = NOWHERE;
    const char *at = text;
    out->there = true;
    for (TextLine l = {0}; text_line(&at, text + bytes, &l);) {
        char value[LINE], why[ART_WHY];
        if (l.section) {                                   // [images hero*]: the word, then which
            char head[LINE];
            snprintf(head, sizeof head, "%.*s", (int)l.key_bytes, l.key);
            char *which = strchr(head, ' ');
            if (which) for (*which++ = 0; *which == ' ';) which++;
            const bool images = strcmp(head, "images") == 0, models = strcmp(head, "models") == 0;
            where = NOWHERE;
            if (strcmp(head, "style") == 0 && !which) where = STYLE;
            else if (strcmp(head, "palette") == 0 && !which) where = PALETTE;
            else if ((images || models) && out->rule_count < STYLE_RULES && (!which || strlen(which) < sizeof out->rules[0].of)) {
                StyleRule *r = &out->rules[out->rule_count++];
                *r = (StyleRule){.models = models, .line = l.number};
                snprintf(r->of, sizeof r->of, "%.63s", which && *which ? which : "*");
                where = RULE;
            } else mistake("style.txt:%u: there is no part [%.*s]. There are [style], [palette], [images], [images hero*], [models] and [models hero*], at most %d of the last four", l.number, (int)l.key_bytes, l.key, STYLE_RULES);
            continue;
        }
        if (!l.key) { mistake("style.txt:%u: a line is `name = value`, or # and a remark", l.number); continue; }
        if (l.value_bytes >= sizeof value && where != PALETTE) { mistake("style.txt:%u: this line is too long", l.number); continue; }
        snprintf(value, sizeof value, "%.*s", (int)(l.value_bytes < sizeof value ? l.value_bytes : sizeof value - 1), l.value);
        const char *number = value, *end = value + strlen(value);
        switch (where) {
        case PALETTE:
            if (!art_palette_add(&out->palette, l.key, l.key_bytes, l.value, l.value_bytes, why)) mistake("style.txt:%u: %s", l.number, why);
            break;
        case RULE: read_rule(&out->rules[out->rule_count - 1], &l, value); break;
        case STYLE:
            if (text_is(l.key, l.key_bytes, "pixels")) {
                if (!text_number(&number, end, &out->pixels) || !(out->pixels > 0 && out->pixels <= 1024)) mistake("style.txt:%u: pixels is how many of an image are one metre, such as pixels = 24", l.number), out->pixels = 0;
            } else if (text_is(l.key, l.key_bytes, "light")) {
                bool fine = text_number(&number, end, &out->light[0]) && text_number(&number, end, &out->light[1]);
                if (fine) text_number(&number, end, &out->light[2]);
                if (!fine) mistake("style.txt:%u: light is where it comes from, to the right and down, such as light = -1 -2 for the upper left", l.number);
            } else if (text_is(l.key, l.key_bytes, "outline")) snprintf(out->outline, sizeof out->outline, "%.31s", value);
            else unknown(&l, 0);
            break;
        case NOWHERE: mistake("style.txt:%u: this belongs to no part. Write [style], [palette] or [images] above it", l.number); break;
        }
    }
    if (!out->palette.ramp_count)
        for (uint32_t i = 0; i < out->rule_count; i++) if (out->rules[i].palette) { mistake("style.txt:%u: colors = palette, and there is no [palette]", out->rules[i].line); break; }
    return mistakes() == before;
}

bool style_read(const char *folder, Style *out) {
    static char text[STYLE_BYTES];
    const Path file = path_join(folder, "/style.txt", "");
    const int64_t bytes = plat_read_file(file.text, text, sizeof text);
    if (bytes < 0) {
        style_parse("", 0, out);
        out->there = false;
        if (plat_file_size(file.text) < 0) return true;
        mistake("style.txt: it cannot be read, or is larger than %d KB", STYLE_BYTES / 1024);
        return false;
    }
    return !is_wide("style.txt", text, (size_t)bytes) && style_parse(text, (size_t)bytes, out);
}

// ---- files ----
bool blob_read(const char *path, BlobType type, Blob *out) {
    *out = (Blob){0};
    const int64_t bytes = plat_file_size(path);
    uint8_t *file = bytes > (int64_t)sizeof(BlobHeader) ? malloc((size_t)bytes) : NULL;
    if (!file || plat_read_file(path, file, (size_t)bytes) != bytes || !blob_valid(file, (size_t)bytes, type)) { free(file); return false; }
    const BlobHeader *h = (const BlobHeader *)(const void *)file;
    *out = (Blob){.file = file, .content = file + sizeof *h, .pixels = file + h->gpu_offset, .bytes = h->cpu_size};
    if (type != BLOB_MODEL || model_valid(out->content, h->cpu_size)) return true;
    blob_free(out);
    return false;
}
void blob_free(Blob *b) { free(b->file); *b = (Blob){0}; }

static bool fits(const char *pattern, const char *name) {  // * stands for any letters
    for (; *pattern && *pattern != '*'; pattern++, name++) if (*pattern != *name) return false;
    if (!*pattern) return !*name;
    for (;; name++) { if (fits(pattern + 1, name)) return true; if (!*name) return false; }
}
// All rules that are about this file, a later one over an earlier one.
static bool rule_of(const Style *s, bool models, const char *name, StyleRule *out) {
    bool any = false;
    *out = (StyleRule){.models = models};
    for (uint32_t i = 0; i < s->rule_count; i++) {
        const StyleRule *r = &s->rules[i];
        if (r->models != models || !fits(r->of, name)) continue;
        any = true;
        out->palette |= r->palette, out->hard |= r->hard;
        if (r->colors) out->colors = r->colors;
        if (r->w) out->w = r->w, out->h = r->h;
        if (r->triangles) out->triangles = r->triangles;
        if (r->high > 0) out->low = r->low, out->high = r->high;
    }
    return any;
}

// ---- images ----
static uint32_t nearest_of(const ArtPalette *p, uint32_t rgba) {
    uint32_t best = 1;
    for (uint32_t i = 2; i < p->count; i++) if (art_distance(p->rgba[i], rgba) < art_distance(p->rgba[best], rgba)) best = i;
    return best;
}
static int by_color(const void *a, const void *b) { const uint32_t x = *(const uint32_t *)a, y = *(const uint32_t *)b; return (x > y) - (x < y); }
static uint32_t enlarged(const uint32_t *px, uint32_t w, uint32_t h) {                  // every pixel is a square of so many: somebody saved it larger than it is
    for (uint32_t n = 8; n > 1; n--) {
        if (w % n || h % n || w / n < 4 || h / n < 4) continue;
        bool same = true;
        for (uint32_t y = 0; y < h && same; y++) for (uint32_t x = 0; x < w && same; x++) same = px[(size_t)y * w + x] == px[(size_t)(y - y % n) * w + (x - x % n)];
        if (same) return n;
    }
    return 1;
}
static void check_image(const Style *s, const StyleRule *r, const char *name, const Blob *b) {
    const ImageBlob *i = b->content;
    const uint32_t w = i->width / i->columns, h = i->height / i->rows;
    const size_t n = (size_t)i->width * i->height;
    uint32_t *px = malloc(n * 4);
    if (!px) return;
    memcpy(px, b->pixels, n * 4);
    size_t soft = 0, soft_at = 0, foreign = 0, foreign_at = 0;
    for (size_t k = 0; k < n; k++) {
        const uint32_t alpha = px[k] >> 24;
        if (!alpha) { px[k] = 0; continue; }
        if (alpha != 255 && !soft++) soft_at = k;
        if (r->palette && !art_palette_exact(&s->palette, px[k]) && !foreign++) foreign_at = k;
    }
    const uint32_t flat = enlarged(px, i->width, i->height);
    if (flat > 1 && n > 1 && (s->pixels > 0 || r->hard || r->palette)) {
        bool any = false;                                  // an image of one colour is no enlarged one
        for (size_t k = 1; k < n && !any; k++) any = px[k] != px[0];
        if (any) mistake("assets/images/%s: each of its pixels is a square of %u x %u, so it was saved enlarged. Save it at %u x %u", name, flat, flat, i->width / flat, i->height / flat);
    }
    if (r->w && (w != r->w || h != r->h)) mistake("assets/images/%s: a picture is %u x %u, and style.txt wants %u x %u", name, w, h, r->w, r->h);
    if (r->high > 0 && ((float)h < r->low || (float)h > r->high)) mistake("assets/images/%s: a picture is %u pixels high, and style.txt wants %g to %g", name, h, (double)r->low, (double)r->high);
    if (r->hard && soft) mistake("assets/images/%s: %zu pixels are half see-through, the first at %zu %zu, and style.txt wants hard edges", name, soft, soft_at % i->width, soft_at / i->width);
    if (foreign) {
        const uint32_t c = px[foreign_at], near_by = nearest_of(&s->palette, c);
        const ArtRamp *ramp = &s->palette.ramps[s->palette.ramp[near_by]];
        mistake("assets/images/%s: %zu pixels have a colour that is not in the palette, the first at %zu %zu: #%02x%02x%02x. The nearest is %s%u", name, foreign, foreign_at % i->width, foreign_at / i->width,
                c & 0xFF, c >> 8 & 0xFF, c >> 16 & 0xFF, ramp->name, near_by - ramp->first + 1);
    }
    if (r->colors) {
        uint32_t count = 0;
        qsort(px, n, 4, by_color);
        for (size_t k = 0; k < n; k++) count += px[k] && (!k || px[k] != px[k - 1]);
        if (count > r->colors) mistake("assets/images/%s: it has %u colours, and style.txt allows %u", name, count, r->colors);
    }
    free(px);
}

static uint32_t bytes_of(const float light[3]) {           // of a material, as a colour that people write
    uint32_t c = 0xFF000000u;
    for (int k = 0; k < 3; k++) {
        const float v = fminf(fmaxf(light[k], 0), 1), byte = v <= 0.0031308f ? v * 12.92f : 1.055f * powf(v, 1 / 2.4f) - 0.055f;
        c |= (uint32_t)(byte * 255 + 0.5f) << (8 * k);
    }
    return c;
}
static void check_model(const Style *s, const StyleRule *r, const char *name, const Blob *b) {
    const ModelBlob *m = b->content;
    const float high = m->high[1] - m->low[1];
    if (r->triangles && m->index_count / 3 > r->triangles) mistake("assets/models/%s: it has %u triangles, and style.txt allows %u. In Blender: the Decimate modifier, or fewer segments", name, m->index_count / 3, r->triangles);
    if (r->high > 0 && (high < r->low || high > r->high)) mistake("assets/models/%s: it is %.2f metres high, and style.txt wants %g to %g", name, (double)high, (double)r->low, (double)r->high);
    if (!r->palette) return;
    const ModelPart *parts = (const ModelPart *)(const void *)((const char *)m + m->parts);
    for (uint32_t i = 0; i < m->part_count; i++) {
        if (parts[i].image >= 0) continue;                 // its colours are in a picture
        const uint32_t c = bytes_of(parts[i].color), near_by = nearest_of(&s->palette, c);
        const ArtRamp *ramp = &s->palette.ramps[s->palette.ramp[near_by]];
        if (art_distance(c, s->palette.rgba[near_by]) > 0.03f)
            mistake("assets/models/%s: the material %s is #%02x%02x%02x, which is not in the palette. The nearest is %s%u, #%02x%02x%02x", name, parts[i].name, c & 0xFF, c >> 8 & 0xFF, c >> 16 & 0xFF,
                    ramp->name, near_by - ramp->first + 1, s->palette.rgba[near_by] & 0xFF, s->palette.rgba[near_by] >> 8 & 0xFF, s->palette.rgba[near_by] >> 16 & 0xFF);
    }
}

void style_check(const char *folder, const Style *s) {
    static char names[128 * 1024];
    if (!s->there) return;
    bool used[STYLE_RULES] = {false};
    for (int models = 0; models < 2; models++) {
        const Path cooked = path_join(folder, models ? "/.qge/cooked/models" : "/.qge/cooked/images", "");
        if (plat_list_files(cooked.text, ".blob", names, sizeof names) <= 0) continue;
        for (char *at = names, *end; (end = strchr(at, '\n')) != NULL; at = end + 1) {
            *end = 0;
            const Path file = path_join(cooked.text, "/", at);
            end[-5] = 0;                                   // without .blob
            StyleRule r;
            for (uint32_t i = 0; i < s->rule_count; i++) used[i] |= s->rules[i].models == models && fits(s->rules[i].of, at);
            Blob b;
            if (!rule_of(s, models, at, &r) || !blob_read(file.text, models ? BLOB_MODEL : BLOB_IMAGE, &b)) continue;
            if (models) check_model(s, &r, at, &b);
            else check_image(s, &r, at, &b);
            blob_free(&b);
        }
    }
    for (uint32_t i = 0; i < s->rule_count; i++)
        if (!used[i] && strcmp(s->rules[i].of, "*") != 0) warning("style.txt:%u: no %s is called %s", s->rules[i].line, s->rules[i].models ? "model" : "image", s->rules[i].of);
}

// Pixels of two sizes side by side are what gives cheap pixel art away. How large they are follows from the height that somebody gave a sprite.
void style_check_room(const Style *s, const World *w, const char *folder) {
    if (!(s->pixels > 0)) return;
    char seen[32][ASSET_NAME];
    uint32_t seen_count = 0;
    for (uint32_t i = 0; i < w->count; i++) {
        const Thing *t = &w->things[i];
        bool before = false;
        for (uint32_t k = 0; k < seen_count; k++) before |= strcmp(seen[k], t->sprite) == 0;
        if (!t->sprite[0] || before || seen_count == 32 || !(t->sprite_height > 0)) continue;
        memcpy(seen[seen_count++], t->sprite, ASSET_NAME);
        Blob b;
        if (!blob_read(path_join(path_join(folder, "/.qge/cooked/images/", t->sprite).text, ".blob", "").text, BLOB_IMAGE, &b)) continue;
        const ImageBlob *image = b.content;
        const float h = (float)image->height / (float)(t->rows > 0 ? (uint32_t)t->rows : image->rows), high = t->sprite_height * t->scale[1], here = h / high;
        // What stands far behind looks smaller, so its pixels are the same on the screen when it is larger by as much.
        const float away = w->scene.side && !w->scene.camera_flat && w->scene.camera_distance - t->at[2] > 1 ? w->scene.camera_distance / (w->scene.camera_distance - t->at[2]) : 1, wanted = s->pixels * away;
        if (fabsf(here / s->pixels - 1) > 0.02f && fabsf(here / wanted - 1) > 0.02f)
            warning("the sprite %s is %g pixels high and %g metres, so a metre has %.1f, and style.txt says %g. sprite_height = %.4g makes its pixels as large as the others%s", t->sprite, (double)h, (double)high,
                    (double)here, (double)s->pixels, (double)(h / wanted / t->scale[1]), away < 0.98f ? " from here" : "");
        blob_free(&b);
    }
}
