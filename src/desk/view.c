// Turns a session into instances. Two lists: the whole desk, and what the lens shows of it, magnified.
#include "desk/session.h"
#include "text/text.h"
#include <math.h>
#include <string.h>

#define RGBA(r, g, b, a) ((uint32_t)(r) | (uint32_t)(g) << 8 | (uint32_t)(b) << 16 | (uint32_t)(a) << 24)

static const uint32_t INK = RGBA(43, 38, 33, 255);
static const uint32_t RED = RGBA(176, 38, 32, 235);
static const uint32_t BRASS = RGBA(176, 141, 78, 255), PANEL = RGBA(24, 20, 18, 255), PALE = RGBA(226, 216, 194, 255);
static const uint32_t SHADE = RGBA(8, 6, 5, 120);

enum { LENS_RING = 9 };
enum { DEPTH_DESK, DEPTH_FLASH = DEPTH_DESK, DEPTH_UNDER, DEPTH_PAPERS, DEPTH_SCRIPT = DEPTH_PAPERS + MAX_PAPERS, DEPTH_LENS_SHADE, DEPTH_TOOL, DEPTH_MESSAGE };

// Where one list draws: a view of the canvas, a circle of interest in pixels, and a clip that everything is inside of.
typedef struct {
    DrawList *list;
    PlatView  view;
    float     x, y, reach;              // pixels; anything farther from x, y than `reach` is left out
    uint16_t  clip;
    TextMode  mode;
} Target;

// Whose papers they are: a running game, or the editor with one paper alone.
typedef struct {
    const DocSet    *docs;
    const DeskState *desk;
    Pictures        *pictures;
} Papers;
static Papers papers_of(const Session *s) { return (Papers){&s->docs, &s->desk, s->pictures}; }

typedef struct { float x, y, share; uint16_t angle; } PaperPlace;                  // the middle in canvas units; share: 1 = full size

static float to_px(float canvas, float scale, float offset) { return canvas * scale + offset; }

static bool in_reach(const Target *t, float px, float py, float radius) {
    float dx = px - t->x, dy = py - t->y, r = t->reach + radius;
    return dx * dx + dy * dy <= r * r;
}

static float half_diagonal(float w, float h) { return (w + h) * 0.5f; }   // never too small, and no square root

// Local paper coordinates to pixels, for leaving out what cannot be seen.
static void local_to_px(const Target *t, const PaperPlace *at, const DocDef *doc, float x, float y, float *px, float *py) {
    float s = (float)sin_q15(at->angle) / 32768, c = (float)cos_q15(at->angle) / 32768;
    float dx = (x - (float)doc->w * 0.5f) * at->share, dy = (y - (float)doc->h * 0.5f) * at->share;
    *px = to_px(at->x + dx * c - dy * s, t->view.scale, t->view.x);
    *py = to_px(at->y + dx * s + dy * c, t->view.scale, t->view.y);
}

_Static_assert(ALIGN_LEFT == (int)TEXT_LEFT && ALIGN_MIDDLE == (int)TEXT_MIDDLE && ALIGN_RIGHT == (int)TEXT_RIGHT, "a document says it as the text module does");
static void draw_letters(const Target *t, uint16_t xform, uint16_t clip, const PaperPlace *at, const DocDef *doc, const char *text, const DocItem *it) {
    const TextRun *run = text_layout_aligned(it->font == DOC_TYPED ? FONT_CODE : FONT_TEXT, text, (float)it->size, (float)it->w, it->align);
    if (!run) return;
    float px, py;
    const float left = (float)it->x + ((float)it->w - run->width) * 0.5f * (float)it->align;
    local_to_px(t, at, doc, left + run->width * 0.5f, (float)it->y + run->height * 0.5f, &px, &py);
    if (in_reach(t, px, py, half_diagonal(run->width, run->height) * at->share * t->view.scale))
        text_draw(t->list, run, (float)it->x, (float)it->y, script_color(it->color), xform, clip, t->mode);
}

static void draw_rule(const Target *t, uint16_t xform, uint16_t clip, const DocItem *it, float y) {        // the thin line below a region or a field
    draw_inst(t->list, K_RECT, xform, clip, (float)it->x, y, (float)it->w, 1.5f, script_color(it->kind == DOC_REGION ? it->color : it->edge_color));
}

// ---- images ----
static uint32_t times(uint32_t color, uint32_t by) {            // so see-through ink stays see-through
    return (color & 0xFFFFFF) | ((color >> 24) * by / 255) << 24;
}
// An image in a rectangle of local units, turned around its middle. One that nobody has is a bright box with its name.
static Inst *draw_picture(Pictures *from, const Target *t, uint16_t xform, uint16_t clip, const char *name, const float at[4], float px_per_unit, int32_t frame, int32_t columns, int32_t rows, bool flip, uint32_t color, float corner) {
    PictureCut cut;
    const float w = at[2] < 0 ? -at[2] : at[2];
    if (!pictures_find(from, name, frame, columns, rows, w * px_per_unit, flip, &cut)) {
        Inst *box = draw_inst(t->list, K_RECT, xform, clip, at[0], at[1], at[2], at[3], times(ART_MISSING_COLOR, color >> 24));
        box->radius = corner;
        float size = at[3] * 0.5f < 28 ? at[3] * 0.5f : 28;
        const TextRun *run = text_layout(name, 28, 0);
        if (run && run->width * size > (w - 8) * 28) size = (w - 8) * 28 / run->width;
        if (size >= 4) run = text_layout(name, size, 0);
        if (run && size >= 4) text_draw(t->list, run, at[0] + (at[2] - run->width) * 0.5f, at[1] + (at[3] - run->height) * 0.5f, INK, xform, clip, t->mode);
        return box;
    }
    Inst *i = draw_inst(t->list, K_SPRITE, xform, clip, at[0], at[1], at[2], at[3], color);
    memcpy(i->uv, cut.uv, sizeof i->uv);
    i->radius = corner;
    return i;
}

static void draw_item(const Papers *s, const Target *t, uint16_t xform, uint16_t clip, const PaperPlace *at, const DocDef *doc, const Paper *p, const DocItem *it) {
    const float x = (float)it->x, y = (float)it->y, w = (float)it->w, h = (float)it->h;
    switch (it->kind) {
    case DOC_TEXT: draw_letters(t, xform, clip, at, doc, it->text, it); break;
    case DOC_FIELD: {
        const uint16_t key = desk_field_key(it->text);
        if (it->underline) draw_rule(t, xform, clip, it, y + (float)it->size * 1.36f);                       // as high as a line of the font
        for (uint32_t k = 0; k < s->desk->field_count; k++)
            if (s->desk->fields[k].paper_id == p->id && s->desk->fields[k].field == key) draw_letters(t, xform, clip, at, doc, s->desk->fields[k].text, it);
        break;
    }
    case DOC_REGION:
        if (it->underline) draw_rule(t, xform, clip, it, y + h + 1);
        break;
    case DOC_BOX: {
        Inst *box = draw_inst(t->list, K_RECT, xform, clip, x, y, w, h, script_color(it->color));
        box->radius = (float)it->corner;
        box->param = (float)it->edge;
        box->border = script_color(it->edge_color);
        break;
    }
    case DOC_LINE: {
        const float length = sqrtf(w * w + h * h), wide = (float)it->size;
        Inst *line = draw_inst(t->list, K_RECT, xform, clip, x + (w - length) * 0.5f, y + (h - wide) * 0.5f, length, wide, script_color(it->color));
        line->angle = (uint16_t)(int32_t)floorf(eng_atan2f(h, w) * (65536 / 6.283185307f) + 0.5f);
        break;
    }
    case DOC_PICTURE: {
        const char *picture = desk_shown_picture(s->desk, p, it);
        float px, py;
        local_to_px(t, at, doc, x + w * 0.5f, y + h * 0.5f, &px, &py);
        if (picture[0] && in_reach(t, px, py, half_diagonal(w, h) * at->share * t->view.scale))
            draw_picture(s->pictures, t, xform, clip, picture, (const float[4]){x, y, w, h}, at->share * t->view.scale, it->frame, 0, 0, it->flip, script_color(it->color), (float)it->corner);
        break;
    }
    case DOC_PAPER: case DOC_PAGE: case DOC_BLOCKS: break;
    }
}

// What a stamp prints whose name is gone since a reload.
static const StampDef UNKNOWN_STAMP = {.name = "?", .text = "?", .frame = FRAME_SINGLE, .h = STAMP_HEIGHT, .size = STAMP_SIZE, .color = 0x2B2621EB};

static void draw_stamp(const Papers *s, const Target *t, uint16_t clip, const PaperPlace *at, const DocDef *doc, const StampDef *def, const StampRec *stamp) {
    if (!def) def = &UNKNOWN_STAMP;
    PictureCut cut = {.w = 1, .h = 1};
    if (def->picture && !def->w) pictures_find(s->pictures, def->picture, 0, 0, 0, 1, false, &cut);        // as wide as the image makes it
    const TextRun *run = def->picture ? NULL : text_layout(def->text, (float)def->size, 0);
    const float h = (float)def->h, usual = h * STAMP_WIDTH / STAMP_HEIGHT, wide = (run ? run->width : 0) + h * 0.6f;
    const float w = def->w ? (float)def->w : def->picture ? h * (float)cut.w / (float)cut.h : wide > usual ? wide : usual;
    float px, py;
    local_to_px(t, at, doc, (float)stamp->x / STAMP_ONE, (float)stamp->y / STAMP_ONE, &px, &py);
    if (!in_reach(t, px, py, half_diagonal(w, h) * at->share * t->view.scale)) return;
    uint32_t color = script_color(def->color), first = t->list->inst_count;
    float scale = t->view.scale * at->share * (float)stamp->scale_8_8 / 256;
    uint16_t xform = draw_xform(t->list, px, py, (uint16_t)(at->angle + stamp->angle), scale, 0, 0);
    if (def->picture) draw_picture(s->pictures, t, xform, clip, def->picture, (const float[4]){-w * 0.5f, -h * 0.5f, w, h}, scale, 0, 0, 0, false, color, 0);
    if (def->frame != FRAME_NONE) draw_inst(t->list, K_STAMP, xform, clip, -w * 0.5f, -h * 0.5f, w, h, color);
    // Three times, half a stroke apart: a stamp has heavy letters and there is no bold font. The holes in the ink stay where
    // they are, because they belong to the place on the paper and not to the letter.
    for (int i = -1; run && i <= 1; i++)
        text_draw(t->list, run, -run->width * 0.5f + 0.9f * (float)def->size / STAMP_SIZE * (float)i, -run->height * 0.5f, color, xform, clip, t->mode);
    for (uint32_t i = first; i < t->list->inst_count; i++) {
        Inst *q = &t->list->insts[i];
        q->flags |= FLAG_INK;
        q->extra[0] = (uint16_t)stamp->seed;
        q->extra[1] = (uint16_t)(stamp->seed >> 16);
        q->extra[2] = stamp->pressure;
        q->extra[3] = def->frame;
    }
}

static uint32_t sheet_edge(uint32_t c) {                         // darker and warmer, as paper is where it was cut
    const uint32_t r = (c & 255) * 203 + 128, g = (c >> 8 & 255) * 196 + 128, b = (c >> 16 & 255) * 181 + 128;
    return RGBA(r >> 8, g >> 8, b >> 8, c >> 24);
}

static void draw_paper(const Papers *s, const Target *t, const Paper *p, const PaperPlace *at, bool lifted) {
    const DocDef *doc = desk_doc(s->docs, p->doc);
    float w = (float)doc->w, h = (float)doc->h, scale = t->view.scale * at->share;
    float px = to_px(at->x, t->view.scale, t->view.x), py = to_px(at->y, t->view.scale, t->view.y);
    if (!in_reach(t, px, py, half_diagonal(w, h) * scale + 40 * scale)) return;

    draw_depth(t->list, (uint32_t)DEPTH_PAPERS + p->z);
    float drop = lifted ? 14 : 5, soft = lifted ? 22 : 9;
    uint16_t shade = draw_xform(t->list, px + drop * 0.6f * scale, py + drop * scale, at->angle, scale, w * 0.5f, h * 0.5f);
    Inst *shadow = draw_inst(t->list, K_SHADOW, shade, t->clip, 0, 0, w, h, SHADE);
    shadow->param = soft;
    shadow->radius = doc->corner > 8 ? (float)doc->corner : 0;        // smaller ones are lost in its softness
    uint16_t xform = draw_xform(t->list, px, py, at->angle, scale, w * 0.5f, h * 0.5f);
    const uint32_t page = desk_page(p, doc);
    const char *picture = doc->page_picture[page] ? doc->page_picture[page] : doc->picture;
    const uint32_t color = script_color(doc->page_color[page] ? doc->page_color[page] : doc->color);
    Inst *sheet = draw_inst(t->list, K_RECT, xform, t->clip, 0, 0, w, h, color);
    sheet->radius = (float)doc->corner;
    sheet->param = 1.5f;
    sheet->border = sheet_edge(color);

    uint16_t clip = draw_clip(t->list, xform, 0, 0, w, h, (float)doc->corner, t->clip);
    if (picture) draw_picture(s->pictures, t, xform, t->clip, picture, (const float[4]){0, 0, w, h}, scale, 0, 0, 0, false, 0xFFFFFFFF, (float)doc->corner);
    for (uint32_t i = 0; i < doc->item_count; i++)
        if (s->docs->items[doc->first_item + i].page == page) draw_item(s, t, xform, clip, at, doc, p, &s->docs->items[doc->first_item + i]);
    for (uint32_t i = 0; i < s->desk->stamp_count; i++)
        if (s->desk->stamps[i].paper_id == p->id && s->desk->stamps[i].page == page) draw_stamp(s, t, clip, at, doc, desk_stamp(s->docs, s->desk->stamps[i].art_id), &s->desk->stamps[i]);
}

// The wood reaches as far as the target does, however far the lens is zoomed; the mat is part of the canvas.
static uint32_t darker(uint32_t c) {                            // the edge of the mat
    const uint32_t r = (c & 255) * 174 + 128, g = (c >> 8 & 255) * 174 + 128, b = (c >> 16 & 255) * 174 + 128;
    return RGBA(r >> 8, g >> 8, b >> 8, c >> 24);
}
static void draw_desk(const Session *s, const Target *t, float half_w, float half_h) {
    const DeskDef *desk = &s->docs.desk;
    draw_depth(t->list, DEPTH_DESK);
    draw_inst(t->list, K_RECT, 0, t->clip, t->x - half_w, t->y - half_h, 2 * half_w, 2 * half_h, script_color(desk->color) | 0xFF000000u);
    if (!desk->has_mat && !desk->picture) return;
    uint16_t xform = draw_xform(t->list, t->view.x, t->view.y, 0, t->view.scale, 0, 0);
    if (desk->picture) draw_picture(s->pictures, t, xform, t->clip, desk->picture, (const float[4]){0, 0, CANVAS_W, CANVAS_H}, t->view.scale, 0, 0, 0, false, 0xFFFFFFFF, 0);
    if (!desk->has_mat) return;
    Inst *mat = draw_inst(t->list, K_RECT, xform, t->clip, 36, 36, CANVAS_W - 72, CANVAS_H - 72, script_color(desk->mat));
    mat->radius = 18;
    mat->param = 4;
    mat->border = darker(script_color(desk->mat));
}

// In the middle or to the right, every line has its own beginning.
static void draw_lines(const DrawCommand *c, const char *text, const Target *t, uint16_t xform) {
    const TextRun *all = text_layout(text, (float)c->size, 0);
    if (!all) return;
    const float high = all->height / (float)all->line_count;
    char line[SCRIPT_LINE_MAX + 1];
    for (uint32_t n = 0; ; n++) {
        const size_t bytes = strcspn(text, "\n");
        memcpy(line, text, bytes);                                 // never longer than what api_draw_text let through
        line[bytes] = 0;
        const TextRun *run = text_layout(line, (float)c->size, 0);
        if (run) text_draw(t->list, run, aligned(c, run->width), (float)c->y + (float)n * high, c->color, xform, t->clip, t->mode);
        if (!text[bytes]) return;
        text += bytes + 1;
    }
}

static void draw_command_image(const Session *s, const Target *t, uint16_t xform, const DrawCommand *c) {
    const char *name = s->command_text + c->text;
    PictureCut own = {.w = 100, .h = 100};
    float w = (float)c->w, h = (float)c->h;
    if (!c->w || !c->h) pictures_find(s->pictures, name, c->frame, c->columns, c->rows, 1, false, &own);
    if (!c->w) w = c->h ? h * (float)own.w / (float)own.h : (float)own.w;
    if (!c->h) h = w * (float)own.h / (float)own.w;
    draw_picture(s->pictures, t, xform, t->clip, name, (const float[4]){(float)c->x, (float)c->y, w, h}, t->view.scale, c->frame, c->columns, c->rows, c->flip, c->color, 0)->angle = c->angle;
}

static void draw_script(const Session *s, const Target *t, uint32_t depth, uint32_t from, uint32_t end) {
    draw_depth(t->list, depth);
    const uint16_t xform = draw_xform(t->list, t->view.x, t->view.y, 0, t->view.scale, 0, 0);
    for (uint32_t i = from; i < end; i++) {
        const DrawCommand *c = &s->commands[i];
        if (c->what == DRAWS_IMAGE) {
            draw_command_image(s, t, xform, c);
        } else if (c->align != ALIGN_LEFT) {
            draw_lines(c, s->command_text + c->text, t, xform);
        } else if (c->what == DRAWS_RECT) {
            draw_inst(t->list, K_RECT, xform, t->clip, (float)c->x, (float)c->y, (float)c->w, (float)c->h, c->color);
        } else {
            const TextRun *run = text_layout(s->command_text + c->text, (float)c->size, 0);
            if (run) text_draw(t->list, run, (float)c->x, (float)c->y, c->color, xform, t->clip, t->mode);
        }
    }
}

// The chosen stamp hangs at the lower right of the cursor, where it hides nothing the player points at. With the lens
// that is the lower right of its ring.
static void draw_tool(const StampDef *stamp, DrawList *l, float scale, float px, float py) {
    const uint32_t color = stamp->picture && stamp->color == 0xFFFFFFFF ? PANEL : script_color(stamp->color) | 0xFF000000u;
    const uint32_t light = 3 * (color & 255) + 6 * (color >> 8 & 255) + (color >> 16 & 255);     // of 2550
    const TextRun *run = text_layout(stamp->text, 24, 0);
    const float w = run && run->width > 112 ? run->width + 20 : 132;
    draw_depth(l, DEPTH_TOOL);
    uint16_t xform = draw_xform(l, px, py, 0, scale, 0, 0);
    draw_inst(l, K_SHADOW, xform, 0, 22, 26, w, 36, SHADE)->param = 7;
    Inst *tag = draw_inst(l, K_RECT, xform, 0, 20, 22, w, 36, color);
    tag->radius = 6;
    tag->param = 2;
    tag->border = PALE;
    if (run) text_draw(l, run, 20 + w * 0.5f - run->width * 0.5f, 40 - run->height * 0.5f, light > 1500 ? INK : PALE, xform, 0, TEXT_AUTO);
}

static void draw_notice(DrawList *l, PlatView view, const char *text) {
    const TextRun *run = text_layout(text, 28, 1560);
    if (!run) return;
    draw_depth(l, DEPTH_MESSAGE);
    uint16_t xform = draw_xform(l, view.x, view.y, 0, view.scale, 0, 0);
    float w = run->width + 56, h = run->height + 24, x = (CANVAS_W - w) * 0.5f, y = CANVAS_H - 56 - h;
    Inst *panel = draw_inst(l, K_RECT, xform, 0, x, y, w, h, PANEL);
    panel->radius = 10;
    panel->param = 2;
    panel->border = BRASS;
    text_draw(l, run, x + 28, y + 12, PALE, xform, 0, TEXT_AUTO);
}

static void draw_error(const Session *s, const Target *t) {
    draw_depth(t->list, DEPTH_MESSAGE);
    uint16_t xform = draw_xform(t->list, t->view.x, t->view.y, 0, t->view.scale, 0, 0);
    const TextRun *title = text_layout(s->paused ? "The game is paused. Fix the script and save it to go on."
                                                 : "The new script was not loaded. The old one is still running.", 28, 1560);
    const TextRun *text = text_layout(s->error, 24, 1560);
    float h = 60 + (title ? title->height : 0) + (text ? text->height : 0);
    Inst *panel = draw_inst(t->list, K_RECT, xform, 0, 140, 60, 1640, h, PANEL);
    panel->radius = 10;
    panel->param = 3;
    panel->border = RED;
    if (title) text_draw(t->list, title, 180, 80, PALE, xform, 0, TEXT_AUTO);
    if (title && text) text_draw(t->list, text, 180, 96 + title->height, RGBA(240, 170, 150, 255), xform, 0, TEXT_AUTO);
}

// qge.flash: one colour over the whole room, under papers and texts.
static void draw_flash(const Session *s, const Target *t, float w, float h) {
    const uint32_t flash = world_view(&s->world, 1).flash;
    if (!(flash & 255)) return;
    draw_depth(t->list, DEPTH_FLASH);
    draw_inst(t->list, K_RECT, 0, 0, 0, 0, w, h, RGBA(flash >> 24, flash >> 16 & 255, flash >> 8 & 255, flash & 255));
}

Camera3D drawn_camera(const Session *s, float alpha, uint32_t width, uint32_t height) {
    Camera3D camera = room_camera(&s->world, alpha, width, height);
    if (s->still > 0) {
        const WorldView v = world_view(&s->world, alpha);      // at: where it is without the shake
        for (int i = 0; i < 3; i++) camera.at[i] += (v.at[i] - camera.at[i]) * s->still;
    }
    return camera;
}

void session_draw_room(Session *s, float alpha, List3D *list, RoomArt *art, uint32_t width, uint32_t height) {
    if (s->paused) alpha = 1;
    const Camera3D camera = drawn_camera(s, alpha, width, height);
    room_picture(list, &s->world, alpha, art, &camera);
    sparks_draw(list, &s->sparks, s->desk.tick, script_room(s->script), alpha);
}

static float between(int32_t a, int32_t b, float t) { return ((float)a + (float)(b - a) * t) / POS_ONE; }

static PaperPlace place(const Session *s, uint32_t index, float alpha, int32_t cursor_x, int32_t cursor_y) {
    const Paper *now = &s->desk.papers[index], *old = now;
    const int32_t whole = desk_share(&s->desk, &s->docs, index);
    const float share = (float)whole / SHARE_ONE;
    if (s->desk.held == (int32_t)index && !s->paused) {      // the held paper follows the newest cursor, not the last tick
        float x = (float)(cursor_x + desk_grab(s->desk.grab_x, whole)) / POS_ONE, y = (float)(cursor_y + desk_grab(s->desk.grab_y, whole)) / POS_ONE;
        x = x < 0 ? 0 : x > CANVAS_W ? CANVAS_W : x;
        y = y < 0 ? 0 : y > CANVAS_H ? CANVAS_H : y;
        return (PaperPlace){x, y, share, now->angle};
    }
    for (uint32_t i = 0; i < s->before_count; i++)
        if (s->before[i].id == now->id) old = &s->before[i];
    int32_t turned = (int16_t)(now->angle - old->angle);
    return (PaperPlace){between(old->x, now->x, alpha), between(old->y, now->y, alpha), share, (uint16_t)(old->angle + (int32_t)((float)turned * alpha))};
}

// The lens: what is drawn into `lens` is nearer by `zoom` around the middle of a ring of radius r at cx, cy.
static Target begin_lens(DrawList *desk, DrawList *lens, PlatView view, float cx, float cy, float r, float zoom, float unit) {
    const PlatView near = {view.scale * zoom, cx + (view.x - cx) * zoom, cy + (view.y - cy) * zoom};   // the cursor stays where it is
    // The picture ends under the middle of the ring. At its soft edge every layer lets the ones below shine through.
    const float inside = r - LENS_RING * 0.5f * unit;
    const uint16_t circle = draw_clip(lens, 0, cx - inside, cy - inside, 2 * inside, 2 * inside, inside, 0);
    draw_depth(desk, DEPTH_LENS_SHADE);
    Inst *shade = draw_inst(desk, K_SHADOW, 0, 0, cx - r, cy - r + 14 * unit, 2 * r, 2 * r, SHADE);
    shade->radius = r;
    shade->param = 26 * unit;
    return (Target){lens, near, cx, cy, r, circle, TEXT_OUTLINE};
}
static void draw_ring(const Target *t, float unit) {
    draw_depth(t->list, DEPTH_TOOL);
    Inst *ring = draw_inst(t->list, K_RECT, 0, 0, t->x - t->reach, t->y - t->reach, 2 * t->reach, 2 * t->reach, RGBA(255, 255, 255, 0));
    ring->radius = t->reach;
    ring->param = LENS_RING * unit;
    ring->border = BRASS;
}

void sheet_draw(const SheetLook *look, PlatView view, int width, int height, DrawList *sheet, DrawList *lens) {
    draw_list_clear(sheet);
    draw_list_clear(lens);
    const Papers papers = {look->docs, look->desk, look->pictures};
    const Paper *p = &look->desk->papers[0];
    const DocDef *doc = desk_doc(look->docs, p->doc);
    const PaperPlace at = {(float)doc->w * 0.5f, (float)doc->h * 0.5f, 1, 0};
    const float w = (float)width, h = (float)height;
    Target targets[2] = {{sheet, view, w * 0.5f, h * 0.5f, half_diagonal(w, h), 0, TEXT_AUTO}};
    const uint32_t count = look->ring > 0 ? 2 : 1;
    if (count > 1) targets[1] = begin_lens(sheet, lens, view, look->x, look->y, look->ring, look->nearer, look->unit);
    for (uint32_t i = 0; i < count; i++) {
        const Target *t = &targets[i];
        draw_depth(t->list, DEPTH_DESK);
        draw_inst(t->list, K_RECT, 0, t->clip, t->x - t->reach, t->y - t->reach, 2 * t->reach, 2 * t->reach, look->ground);
        draw_paper(&papers, t, p, &at, false);
    }
    if (count > 1) draw_ring(&targets[1], look->unit);
    draw_list_finish(sheet);
    draw_list_finish(lens);
}

void session_draw(Session *s, float alpha, PlatView view, int width, int height, int16_t cursor_x, int16_t cursor_y,
                  DrawList *desk, DrawList *lens) {
    draw_list_clear(desk);
    draw_list_clear(lens);
    text_make_room();
    s->command_count = s->command_bytes = s->under_count = 0;
    s->picture.view = view, s->picture.width = width, s->picture.height = height, s->picture.alpha = alpha;
    if (s->has_scripts && !s->paused && !script_draw(s->script)) {
        session_set_error(s, script_error(s->script));
        s->paused = !s->for_player;
    }
    if (s->paused) alpha = 1;                                // no tick is coming, so nothing is on its way to one

    float cx = to_px((float)cursor_x / POS_ONE, view.scale, view.x), cy = to_px((float)cursor_y / POS_ONE, view.scale, view.y);
    float w = (float)width, h = (float)height;
    Target targets[2] = {{desk, view, w * 0.5f, h * 0.5f, half_diagonal(w, h), 0, TEXT_AUTO}};
    uint32_t target_count = 1;
    // A room is drawn before this, in 3D. Papers lie over it without the desk, and there is no lens: space is a dash in a room.
    const StampDef *in_hand = desk_in_hand(&s->desk, &s->docs);
    const bool lens_on = s->desk.lens_on && !s->has_room, tool_on = in_hand && !s->paused && (!s->has_room || s->desk.paper_count > 0);
    if (lens_on) {
        targets[target_count++] = begin_lens(desk, lens, view, cx, cy, LENS_WIDTH * 0.5f * view.scale, (float)s->desk.lens_zoom_8_8 / 256, view.scale);
    }

    const Papers papers = papers_of(s);
    for (uint32_t k = 0; k < target_count; k++) {
        const Target *t = &targets[k];
        if (s->has_room) draw_flash(s, t, w, h);
        else if (k == 0) draw_desk(s, t, w * 0.5f, h * 0.5f);
        else draw_desk(s, t, t->reach, t->reach);
        draw_script(s, t, DEPTH_UNDER, 0, s->under_count);
        draw_script(s, t, DEPTH_SCRIPT, s->under_count, s->command_count);
        for (uint32_t i = 0; i < s->desk.paper_count; i++) {
            PaperPlace at = place(s, i, alpha, cursor_x, cursor_y);
            draw_paper(&papers, t, &s->desk.papers[i], &at, s->desk.held == (int32_t)i);
        }
    }

    if (lens_on) {
        const Target *t = &targets[1];
        draw_ring(t, view.scale);
        if (tool_on) draw_tool(in_hand, lens, view.scale, cx + 0.72f * t->reach, cy + 0.72f * t->reach);
    } else if (tool_on) {
        draw_tool(in_hand, desk, view.scale, cx, cy);
    }
    if (s->error[0] && !s->for_player) draw_error(s, &targets[0]);
    if (s->notice) draw_notice(desk, view, s->notice);
    draw_list_finish(desk);
    draw_list_finish(lens);
}
