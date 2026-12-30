// The Document screen: the sheet in the middle, drawn by the code of the game, and what the mouse does on it. Places on the paper are
// whole units. The mouse is a fraction of one at 800 %, so it is rounded in one place, paper_x and paper_y, and nothing else is.
#include "editor/ed.h"
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

enum { BAR = 34, RULER = 18, NEAR = 6, HANDLE = 8, GRID_STEP = 10, MOST_HELPERS = 600 };           // units of the interface; GRID_STEP: of the paper
enum { TOOLS_W = PEN_COUNT * 28 + 6 + 28 + 6, VIEWS_W = 3 * 28 + 6 + 62 + 6 };      // the two bars over the sheet
#define PICKED UI_ACCENT
#define GUIDE  UI_RGB(0x5C9DF0)
#define CHIP   UI_RGBA(0x14, 0x15, 0x18, 200)

// ---- from the paper to the window and back ----
static float at_x(const PaperView *v, const PaperTab *t, float x) { return v->shown.x + t->x + x * t->scale; }
static float at_y(const PaperView *v, const PaperTab *t, float y) { return v->shown.y + t->y + y * t->scale; }
static int32_t paper_x(const PaperView *v, const PaperTab *t, float x) { return (int32_t)floorf((x - v->shown.x - t->x) / t->scale + 0.5f); }
static int32_t paper_y(const PaperView *v, const PaperTab *t, float y) { return (int32_t)floorf((y - v->shown.y - t->y) / t->scale + 0.5f); }
static Rect rect_of(const PaperView *v, const PaperTab *t, const int32_t box[4]) {
    const float x = at_x(v, t, (float)box[0]), y = at_y(v, t, (float)box[1]);
    return (Rect){x, y, (float)(box[2] - box[0]) * t->scale, (float)(box[3] - box[1]) * t->scale};
}
static float smallest(const Editor *e) { return 0.02f / e->scale; }
static float largest(const Editor *e) { return 64 / e->scale; }     // 64 pixels for one unit of the paper: a letter of size 6 fills the screen

void ed_sheet_place(Editor *e, int32_t *x, int32_t *y) {
    const PaperTab *t = ed_paper_open(e);
    *x = t ? paper_x(&e->paper, t, e->ui.x) : 0, *y = t ? paper_y(&e->paper, t, e->ui.y) : 0;
}

void ed_sheet_draw(Editor *e) {
    const PaperView *v = &e->paper;
    const PaperTab *t = ed_paper_open(e);
    const float s = e->scale;
    const bool lens = v->lens && ui_inside(v->shown, e->ui.x, e->ui.y);
    SheetLook look = {.docs = v->docs, .desk = v->desk, .pictures = e->room.pictures, .ground = UI_RGB(0x2B2D32), .nearer = v->nearer, .unit = s};
    if (lens) look.ring = 150 * s, look.x = (e->ui.x - v->shown.x) * s, look.y = (e->ui.y - v->shown.y) * s;
    sheet_draw(&look, (PlatView){t->scale * s, t->x * s, t->y * s}, v->width, v->height, &e->desk, &e->lens);
}

static bool two_rows(const PaperView *v) { return v->shown.w < RULER + TOOLS_W + VIEWS_W + 28; }              // a small window: one bar below the other
void ed_sheet_show(Editor *e) {
    PaperView *v = ed_paper(e);
    PaperTab *t = ed_paper_open(e);
    if (!v || v->shown.w < 1) return;
    const float top = RULER + 8 + BAR + 14 + (two_rows(v) ? BAR + 6 : 0), below = 40;    // the bars; a hint
    const float w = (float)v->parts[0].size[0], h = (float)v->parts[0].size[1], room_w = v->shown.w - RULER - 48, room_h = fmaxf(v->shown.h - top - below, 40);
    t->scale = fminf(fmaxf(fminf(fminf(room_w / w, room_h / h), 2 / e->scale * fmaxf(e->scale, 1)), smallest(e)), largest(e));
    t->x = roundf(RULER + (v->shown.w - RULER - w * t->scale) * 0.5f);
    t->y = roundf(top + (room_h - h * t->scale) * 0.5f);
    t->placed = true;
}
static void zoom(Editor *e, const PaperView *v, PaperTab *t, float steps, float x, float y) {       // the place under the mouse stays under it
    const float scale = fminf(fmaxf(t->scale * powf(1.18f, steps), smallest(e)), largest(e)), f = scale / t->scale;
    const float mx = x - v->shown.x, my = y - v->shown.y;
    t->x = mx + (t->x - mx) * f, t->y = my + (t->y - my) * f;
    t->scale = scale;
}
static void keep_near(const PaperView *v, PaperTab *t) {   // a corner of the paper is always to be seen
    const float w = (float)v->parts[0].size[0] * t->scale, h = (float)v->parts[0].size[1] * t->scale, edge = 40;
    t->x = fminf(fmaxf(t->x, RULER + edge - w), v->shown.w - edge);
    t->y = fminf(fmaxf(t->y, RULER + edge - h), v->shown.h - edge);
}

// ---- what lies where ----
static bool letters(DocBlockKind kind) { return kind == DOC_TEXT || kind == DOC_FIELD; }
static bool hit(const PaperView *v, const PaperTab *t, uint32_t block, float x, float y, float more) {
    int32_t box[4];
    ed_paper_box(v, block, true, box);
    Rect r = rect_of(v, t, box);
    if (v->kinds[block] == DOC_LINE) {                     // beside it, not in the box around it
        const DocPart *p = &v->parts[block];
        const float ax = at_x(v, t, (float)p->at[0]), ay = at_y(v, t, (float)p->at[1]), dx = at_x(v, t, (float)p->to[0]) - ax, dy = at_y(v, t, (float)p->to[1]) - ay;
        const float along = fminf(fmaxf(((x - ax) * dx + (y - ay) * dy) / fmaxf(dx * dx + dy * dy, 1e-6f), 0), 1);
        return hypotf(ax + dx * along - x, ay + dy * along - y) <= (float)p->width * t->scale * 0.5f + 4 + more;
    }
    return ui_inside(ui_inset(r, -more - (r.w < 8 || r.h < 8 ? 3 : 0)), x, y);
}
// The topmost one, and behind a chosen one the next, when a click goes to the same place again. Something large and empty, such as a frame
// around everything, is only hit where nothing else is.
static uint32_t under(const PaperView *v, const PaperTab *t, float x, float y, uint32_t below) {
    uint32_t first = 0, large = 0;
    bool passed = !below;
    const float whole = (float)v->parts[0].size[0] * (float)v->parts[0].size[1];
    for (uint32_t i = v->page_to[t->page]; i-- > v->page_from[t->page];) {
        if (!hit(v, t, i, x, y, 0)) continue;
        const DocPart *p = &v->parts[i];
        const bool see_through = v->kinds[i] == DOC_REGION || (v->kinds[i] == DOC_BOX && !(p->color & 255));
        if ((see_through && !below) || (!letters(v->kinds[i]) && v->kinds[i] != DOC_LINE && (float)p->size[0] * (float)p->size[1] > whole * 0.6f)) {
            if (!large) large = i;
            if (!below) continue;
        }
        if (!first) first = i;
        if (passed) return i;
        if (i == below) passed = true;
    }
    return first ? first : large;
}

// ---- handles ----
// 0 to 7 from the upper left corner on, clockwise. A line has its two ends, a text only its width.
static bool handle_at(const PaperView *v, const PaperTab *t, uint32_t block, int n, float *x, float *y) {
    static const float X[8] = {0, 0.5f, 1, 1, 1, 0.5f, 0, 0}, Y[8] = {0, 0, 0, 0.5f, 1, 1, 1, 0.5f};
    const DocPart *p = &v->parts[block];
    int32_t box[4];
    if (v->kinds[block] >= DOC_PAPER) return false;
    if (v->kinds[block] == DOC_LINE) {
        *x = at_x(v, t, (float)(n ? p->to[0] : p->at[0])), *y = at_y(v, t, (float)(n ? p->to[1] : p->at[1]));
        return n == 0 || n == 4;
    }
    if (letters(v->kinds[block]) && (n != 3 && (n != 7 || !p->width))) return false;
    ed_paper_box(v, block, true, box);
    const Rect r = rect_of(v, t, box);
    if (!letters(v->kinds[block]) && ((r.w < 36 && (n == 1 || n == 5)) || (r.h < 36 && (n == 3 || n == 7)))) return false;                      // they would lie on each other
    *x = r.x + r.w * X[n], *y = r.y + r.h * Y[n];
    return true;
}
static uint32_t held_by_handles(const PaperView *v, const PaperTab *t) {        // one alone has them
    return t->chosen_count == 1 && v->kinds[t->chosen[0]] < DOC_PAPER && !v->typing ? t->chosen[0] : 0;
}
static int handle_under(const PaperView *v, const PaperTab *t, float mx, float my) {
    const uint32_t block = held_by_handles(v, t);
    int best = -1;
    float near = 9, x, y;
    for (int n = 0; block && n < 8; n++) {
        if (!handle_at(v, t, block, n, &x, &y)) continue;
        const float far = fmaxf(fabsf(x - mx), fabsf(y - my));
        if (far < near) near = far, best = n;
    }
    return best;
}
static UiCursor cursor_of(const PaperView *v, uint32_t block, int n) {
    if (v->kinds[block] == DOC_LINE) return UI_CURSOR_MOVE;
    return n == 3 || n == 7 ? UI_CURSOR_SIZE_X : n == 1 || n == 5 ? UI_CURSOR_SIZE_Y : UI_CURSOR_MOVE;
}

// ---- steps: other edges and middles first, then the grid ----
static bool steps_on(const Editor *e) { return e->snap && !(ui_mods() & UI_CTRL); }
typedef struct { int32_t at, from, to; } Edge;             // a place on one axis, and where on the other one it belongs to
static bool nearest(const PaperView *v, const PaperTab *t, int axis, const int32_t *mine, int count, int32_t *by, Edge *out) {
    const float reach = (float)NEAR / t->scale;
    float best = reach + 0.01f;
    for (uint32_t i = v->page_from[t->page]; i <= v->page_to[t->page]; i++) {
        int32_t box[4] = {0, 0, v->parts[0].size[0], v->parts[0].size[1]};       // the paper itself is the last one
        if (i < v->page_to[t->page]) {
            if (ed_paper_chosen(t, i) || i == v->carried) continue;
            ed_paper_box(v, i, true, box);
        }
        const int32_t places[3] = {box[axis], box[axis + 2], (box[axis] + box[axis + 2]) / 2};
        for (int p = 0; p < 3; p++)
            for (int k = 0; k < count; k++) {
                const float far = fabsf((float)(places[p] - mine[k])) + (p == 2 ? 0.3f : 0);             // an edge before a middle
                if (far >= best || (p == 2) != (k == 2 && count == 3)) continue;                         // edges to edges, middles to middles
                best = far;
                *by = places[p] - mine[k];
                *out = (Edge){places[p], box[!axis], box[!axis + 2]};
            }
    }
    return best <= reach;
}
static int32_t on_grid(int32_t n) { return (int32_t)floorf((float)n / GRID_STEP + 0.5f) * GRID_STEP; }
static void show_guide(PaperView *v, int axis, const Edge *edge, int32_t low, int32_t high) {
    v->guide[axis].on = true;
    v->guide[axis].down = axis == 0;
    v->guide[axis].at = edge->at;
    v->guide[axis].from = edge->from < low ? edge->from : low;
    v->guide[axis].to = edge->to > high ? edge->to : high;
}
static void no_guides(PaperView *v) { v->guide[0].on = v->guide[1].on = false; }
static int32_t snapped(const Editor *e, PaperView *v, const PaperTab *t, int axis, int32_t at, int32_t other) {             // one place, such as an edge that is dragged
    int32_t by = 0;
    Edge edge = {0};
    if (!steps_on(e)) return at;
    if (nearest(v, t, axis, &at, 1, &by, &edge)) return show_guide(v, axis, &edge, other, other), at + by;
    return on_grid(at);
}
static int32_t within(int32_t n, int32_t low, int32_t high) { return n < low ? low : n > high ? high : n; }

// ---- typing on the paper ----
static bool one_line(DocBlockKind kind) { return kind == DOC_REGION || kind == DOC_PICTURE; }                                  // their name is typed
static const char *typed_prop(DocBlockKind kind) { return kind == DOC_TEXT ? "text" : kind == DOC_FIELD ? "example" : "name"; }
void ed_type_in_place(Editor *e, uint32_t block, bool fresh) {
    PaperView *v = ed_paper(e);
    if (!v || v->kinds[block] >= DOC_PAPER || v->kinds[block] == DOC_BOX || v->kinds[block] == DOC_LINE) return;
    const DocPart *p = &v->parts[block];
    const char *text = one_line(v->kinds[block]) ? p->name : p->text;
    if (!v->ahead) {                                       // from here on it is one step, whatever is typed
        ed_paper_new(v);
        if (!ed_paper_try(e)) return;
        text = one_line(v->kinds[block]) ? v->parts[block].name : v->parts[block].text;
    }
    doc_set(&v->typed, text, (uint32_t)strlen(text));
    doc_choose(&v->typed, 0, v->typed.length);
    v->typing = block;
    v->typed_new = fresh;
    v->typed_focus = true;                                 // typing() asks for it: here the names of a list or a menu may stand before this one
    v->typed_wrong = false;
    v->typed_kept = v->typed.version;
}

static DocPart fresh_part;                                 // of the one that is being typed for the first time: tried again with every letter
static uint64_t fresh_given;
static bool take_typed(Editor *e, PaperView *v) {          // the text so far onto the paper
    const DocBlockKind kind = v->kinds[v->typing];
    char text[SCRIPT_LINE_MAX + 1];
    const size_t most = one_line(kind) ? SCRIPT_NAME_MAX : kind == DOC_FIELD ? SCRIPT_TEXT_MAX : SCRIPT_LINE_MAX;
    if (v->typed.length > most) {
        ed_text(v->error.message, sizeof v->error.message, "there is room for %d letters here", (int)most);
        return false;
    }
    ed_copy(text, sizeof text, v->typed.text);
    if (one_line(kind)) text[strcspn(text, "\n")] = 0;
    if (one_line(kind) && !text[0]) return true;           // a name is never empty: the last one stays
    const uint32_t block = v->typing;
    if (v->typed_new) {
        DocPart part = fresh_part;
        ed_copy(one_line(kind) ? part.name : part.text, one_line(kind) ? sizeof part.name : sizeof part.text, text);
        return ed_paper_add(e, kind, &part, fresh_given, one_line(kind) ? part.name : kind == DOC_FIELD ? part.name : NULL) != 0;
    }
    ed_paper_new(v);
    ed_paper_set(v, block, typed_prop(kind), &(PropValue){.text = text, .bytes = (uint32_t)strlen(text)});
    return ed_paper_try(e);
}
void ed_typing_ends(Editor *e, bool keep) {
    PaperView *v = &e->paper;
    const uint32_t block = v->typing;
    const bool fresh = v->typed_new, wrong = v->typed_wrong;
    char name[64];
    v->typing = 0;
    v->typed_new = v->typed_focus = v->typed_wrong = false;
    if (!block) return;
    const bool empty = v->kinds[block] == DOC_TEXT && !v->parts[block].text[0];
    if (wrong && keep) {                                   // a name that cannot be: the old one, and why
        ed_paper_back(e);
        ed_paper_refuse(e);
        return;
    }
    if ((!keep && !fresh) || (fresh && empty)) { ed_paper_back(e); return; }                     // an empty text that was just drawn was not meant
    if (empty) { ed_paper_back(e), ed_paper_choose(e, block, false), ed_paper_delete(e); return; }
    ed_paper_name(v, block, name, sizeof name);
    ed_paper_done(e, fresh ? "added %s" : "typed %s", name);
}

static void typing(Editor *e, PaperView *v, const PaperTab *t) {
    static TextPlace places[TEXT_MAX_BYTES + 2];
    const DocBlockKind kind = v->kinds[v->typing];
    int32_t box[4];
    ed_paper_box(v, v->typing, true, box);
    const Rect r = rect_of(v, t, box);
    const DocPart *p = &v->parts[v->typing];
    const bool plain = one_line(kind);                     // no letters of the paper: a small field in the middle of it
    const uint32_t font = plain ? FONT_TEXT : p->font == DOC_TYPED ? FONT_CODE : FONT_TEXT;
    const float size = plain ? UI_SIZE : (float)p->letters, share = plain ? 1 : t->scale;
    const uint32_t count = text_places(font, v->typed.text, size, plain ? 0 : (float)p->width, plain ? TEXT_LEFT : p->align, places, TEXT_MAX_BYTES + 2);
    const TextRun *run = text_layout_font(font, "X", size, 0);
    const float high = run ? run->height * share : 16;
    Rect in = plain ? ui_middle(r, fmaxf(count ? places[count - 1].x + 24 : 0, 80), 26) : r;
    const float x0 = plain ? in.x + 8 : at_x(v, t, (float)p->at[0]), y0 = plain ? in.y + (in.h - high) * 0.5f : at_y(v, t, (float)p->at[1]);

    // The mouse: the nearest place in the line it is in.
    const UiMouse m = ui_mouse(ui_id("typed text"), ui_inset(in, -4));
    if (m.over) ui_set_cursor(UI_CURSOR_TEXT);
    if (m.held && count) {
        const uint32_t line = (uint32_t)fminf(fmaxf((e->ui.y - y0) / high, 0), (float)places[count - 1].line);
        float best = 1e9f;
        for (uint32_t i = 0; i < count; i++) {
            const float far = fabsf(x0 + places[i].x * share - e->ui.x);
            if (places[i].line != line || far >= best) continue;
            best = far;
            v->typed.caret = places[i].byte;
        }
        if (m.pressed && !(ui_mods() & UI_SHIFT)) v->typed.anchor = v->typed.caret;
        if (m.twice) v->typed.anchor = 0, v->typed.caret = v->typed.length;
        ui_focus("on the paper");
    }

    if (plain) {
        ui_fill(in, UI_FIELD, 4);
        ui_text_font((Rect){in.x + 8, in.y, in.w, in.h}, FONT_TEXT, UI_SIZE, v->typed.text, UI_TEXT, UI_LEFT);
    }
    ui_frame(ui_inset(in, -3), v->typed_wrong ? UI_RED : PICKED, 3, 1.5f);
    const uint32_t from = v->typed.caret < v->typed.anchor ? v->typed.caret : v->typed.anchor, to = v->typed.caret + v->typed.anchor - from;
    for (uint32_t i = 0; i < count; i++) {
        const float x = x0 + places[i].x * share, y = y0 + (float)places[i].line * high;
        if (places[i].byte >= from && places[i].byte < to && i + 1 < count) {
            const float wide = places[i + 1].line == places[i].line ? (places[i + 1].x - places[i].x) * share : 5;
            ui_fill((Rect){x, y, wide, high}, UI_RGBA(0x5C, 0x9D, 0xF0, 90), 0);
        }
        if (places[i].byte == v->typed.caret && ui_caret()) ui_fill((Rect){x - 1, y, 2, high}, plain ? UI_TEXT : UI_RGB(0x2A6BD0), 0);
    }

    static char before[TYPED_CAP + 1];
    const uint32_t bytes = v->typed.length, caret = v->typed.caret, anchor = v->typed.anchor;
    memcpy(before, v->typed.text, bytes);
    if (v->typed_focus) v->typed_focus = false, ui_focus("on the paper");
    const UiEdit edit = ui_typing("on the paper", in, &v->typed, !plain);
    if (edit == UI_CHANGED) {
        const bool ok = take_typed(e, v), long_one = v->typed.length > bytes && !plain;
        v->typed_wrong = !ok;
        if (!ok) ed_paper_refuse(e);
        if (!ok && (long_one || v->typed.length > SCRIPT_NAME_MAX)) {                 // only this letter was too many. A name may be wrong on its way to a right one
            ed_replace_text(&v->typed, before, bytes);
            v->typed.caret = caret, v->typed.anchor = anchor;
            v->typed_wrong = plain && !take_typed(e, v);
        }
    }
    if (edit == UI_DONE || edit == UI_GIVEN_UP) ed_typing_ends(e, edit == UI_DONE);
}

// ---- drawing something new ----
static const DocBlockKind MADE_BY[PEN_COUNT] = {DOC_BLOCKS, DOC_TEXT, DOC_FIELD, DOC_PICTURE, DOC_BOX, DOC_LINE, DOC_REGION};
static const char *const NAMED[PEN_COUNT] = {NULL, NULL, "name", "picture", NULL, NULL, "place"};
static bool make(Editor *e, PaperView *v, const PaperTab *t, bool last) {        // from where the button went down to where the mouse is
    const DocBlockKind kind = MADE_BY[v->pen];
    const int32_t w = v->parts[0].size[0], h = v->parts[0].size[1];
    int32_t to[2] = {paper_x(v, t, e->ui.x), paper_y(v, t, e->ui.y)}, from[2] = {v->grab_x, v->grab_y};
    DocPart p;
    uint64_t given = 0;
    doc_part_start(&p, kind);
    no_guides(v);
    for (int i = 0; i < 2 && v->moved; i++) to[i] = within(snapped(e, v, t, i, to[i], from[!i]), 0, i ? h : w);
    if (kind == DOC_LINE) {
        if (!v->moved) to[0] = within(from[0] + 200, 0, w), to[1] = from[1];
        else if (ui_mods() & UI_SHIFT) {                   // level, upright or slanting
            const int32_t dx = to[0] - from[0], dy = to[1] - from[1], ax = dx < 0 ? -dx : dx, ay = dy < 0 ? -dy : dy, most = ax > ay ? ax : ay;
            to[0] = ax * 5 < ay * 2 ? from[0] : from[0] + (dx < 0 ? -most : most), to[1] = ay * 5 < ax * 2 ? from[1] : from[1] + (dy < 0 ? -most : most);
            to[0] = within(to[0], 0, w), to[1] = within(to[1], 0, h);
        }
        if (to[0] == from[0] && to[1] == from[1]) to[0] = from[0] < w ? from[0] + 1 : from[0] - 1;
        memcpy(p.at, from, sizeof from), memcpy(p.to, to, sizeof to);
        ed_text(v->label, sizeof v->label, "%d", (int)roundf(hypotf((float)(to[0] - from[0]), (float)(to[1] - from[1]))));
        return ed_paper_add(e, kind, &p, given, NULL) != 0;
    }
    if (!v->moved) {                                       // only a click: the usual size, around it
        static const int32_t USUAL[DOC_BLOCKS][2] = {[DOC_PICTURE] = {160, 200}, [DOC_BOX] = {200, 120}, [DOC_REGION] = {240, 90}};
        to[0] = from[0] + USUAL[kind][0], to[1] = from[1] + USUAL[kind][1];
        if (!letters(kind))
            for (int i = 0; i < 2; i++) {
                const int32_t side = i ? h : w, size = USUAL[kind][i] < side ? USUAL[kind][i] : side;
                from[i] = within(from[i], 0, side - size), to[i] = from[i] + size;
            }
    } else if (ui_mods() & UI_SHIFT && !letters(kind)) {   // as high as it is wide
        const int32_t dx = to[0] - from[0], dy = to[1] - from[1], ax = dx < 0 ? -dx : dx, ay = dy < 0 ? -dy : dy, most = ax > ay ? ax : ay;
        to[0] = within(from[0] + (dx < 0 ? -most : most), 0, w), to[1] = within(from[1] + (dy < 0 ? -most : most), 0, h);
    }
    for (int i = 0; i < 2; i++) {
        p.at[i] = from[i] < to[i] ? from[i] : to[i];
        p.size[i] = from[i] < to[i] ? to[i] - from[i] : from[i] - to[i];
        if (p.size[i] < 1) p.size[i] = 1;
        if (p.at[i] + p.size[i] > (i ? h : w)) p.at[i] = (i ? h : w) - p.size[i];
    }
    if (letters(kind)) {
        if (v->moved && p.size[0] >= 20) p.width = p.size[0], given = ed_doc_given(kind, "width");
        p.at[1] = within(p.at[1], 0, h > p.letters ? h - p.letters : 0);
        if (p.letters > h) p.letters = h;
        v->label[0] = 0;
        if (p.width) ed_text(v->label, sizeof v->label, "%d wide", p.width);
    } else ed_text(v->label, sizeof v->label, "%d x %d", p.size[0], p.size[1]);
    if (last && letters(kind)) fresh_part = p, fresh_given = given;
    if (kind == DOC_FIELD) given |= ed_doc_given(kind, "example"), ed_copy(p.text, sizeof p.text, "example");
    if (kind == DOC_FIELD) fresh_given = given;
    if (kind == DOC_TEXT) ed_copy(p.text, sizeof p.text, "Text");
    if (kind == DOC_PICTURE) given |= ed_doc_given(kind, "name");
    if (kind == DOC_REGION) given |= ed_doc_given(kind, "underline"), p.underline = 0;
    return ed_paper_add(e, kind, &p, given, NAMED[v->pen]) != 0;
}
static void made(Editor *e, PaperView *v, PaperTab *t) {   // the button came up
    if (!make(e, v, t, true)) {
        ed_paper_back(e);
        ed_paper_refuse(e);
        return;
    }
    const uint32_t block = t->chosen[0];
    const DocBlockKind kind = v->kinds[block];
    char name[64];
    v->pen = PEN_CHOOSE;
    if (kind == DOC_TEXT) {                                // go on with the keyboard
        ed_type_in_place(e, block, true);
        return;
    }
    ed_paper_name(v, block, name, sizeof name);
    ed_paper_done(e, "added %s", name);
    if (kind == DOC_FIELD || kind == DOC_REGION) ed_copy(v->first_field, sizeof v->first_field, "name");         // what scripts call it comes first
}

// ---- an image out of the list of files ----
static void carry(Editor *e, PaperView *v, const PaperTab *t, const char *path, bool let_go) {
    char name[PATH_IN];
    uint32_t w = 0, h = 0;
    v->hand = SHEET_CARRY;
    if (!ed_image_name(path, name) || strlen(name) >= ASSET_NAME) {
        if (let_go) v->hand = SHEET_FREE, ed_status(e, SAY_BAD, "Only images can lie on a paper: files in assets/images");
        return;
    }
    const char *is;
    for (uint32_t i = 0; (is = pictures_name(e->room.pictures, i, &w, &h)) != NULL; i++)
        if (strcmp(is, name) == 0) break;
    if (!is || !w || !h) w = h = 160;
    DocPart p;
    doc_part_start(&p, DOC_PICTURE);
    ed_copy(p.picture, sizeof p.picture, name);
    const int32_t side[2] = {v->parts[0].size[0], v->parts[0].size[1]};
    const float share = fminf(fminf((float)side[0] * 0.5f / (float)w, (float)side[1] * 0.5f / (float)h), 1);     // never more than half the paper
    p.size[0] = within((int32_t)((float)w * share + 0.5f), 1, side[0]), p.size[1] = within((int32_t)((float)h * share + 0.5f), 1, side[1]);
    no_guides(v);
    int32_t mid[2] = {paper_x(v, t, e->ui.x), paper_y(v, t, e->ui.y)};
    for (int i = 0; i < 2; i++) {
        int32_t at = mid[i] - p.size[i] / 2;
        if (steps_on(e)) at = on_grid(at);
        p.at[i] = within(at, 0, side[i] - p.size[i]);
    }
    v->carried = ed_paper_add(e, DOC_PICTURE, &p, ed_doc_given(DOC_PICTURE, "picture"), NULL);
    if (!let_go) return;
    v->hand = SHEET_FREE;
    const bool there = v->carried != 0;
    v->carried = 0;
    if (there) ed_paper_done(e, "added %s", ed_file_name(name));
    else ed_paper_refuse(e);
}

// ---- moving and sizing ----
static void move(Editor *e, PaperView *v, const PaperTab *t) {
    int32_t x = paper_x(v, t, e->ui.x) - v->grab_x, y = paper_y(v, t, e->ui.y) - v->grab_y;
    if (ui_mods() & UI_SHIFT) {                            // only along one axis
        if (abs(x) > abs(y)) y = 0;
        else x = 0;
    }
    int32_t all[4] = {INT32_MAX, INT32_MAX, INT32_MIN, INT32_MIN}, box[4];
    for (uint32_t i = 0; i < t->chosen_count; i++) {
        ed_paper_box(v, t->chosen[i], true, box);
        for (int k = 0; k < 2; k++) {
            if (box[k] < all[k]) all[k] = box[k];
            if (box[k + 2] > all[k + 2]) all[k + 2] = box[k + 2];
        }
    }
    for (int k = 0; k < 2; k++) all[k] -= k ? v->shift_y : v->shift_x, all[k + 2] -= k ? v->shift_y : v->shift_x;          // where they were in the beginning
    no_guides(v);
    int32_t *const by[2] = {&x, &y};
    for (int axis = 0; axis < 2 && steps_on(e); axis++) {
        if (!*by[axis] && (ui_mods() & UI_SHIFT)) continue;
        const int32_t low = all[axis] + *by[axis], high = all[axis + 2] + *by[axis], mine[3] = {low, high, (low + high) / 2};
        int32_t more = 0;
        Edge edge = {0};
        if (nearest(v, t, axis, mine, 3, &more, &edge)) *by[axis] += more, show_guide(v, axis, &edge, all[!axis] + *by[!axis], all[!axis + 2] + *by[!axis]);
        else *by[axis] += on_grid(low) - low;
    }
    if (ed_paper_shift(e, &x, &y)) v->shift_x = x, v->shift_y = y;
    ed_text(v->label, sizeof v->label, "%d, %d", all[0] + v->shift_x, all[1] + v->shift_y);
}

static DocPart sized_from;                                 // as it was when the handle was taken
static void size(Editor *e, PaperView *v, const PaperTab *t) {
    const uint32_t block = t->chosen[0];
    const DocBlockKind kind = v->kinds[block];
    const int32_t side[2] = {v->parts[0].size[0], v->parts[0].size[1]};
    const DocPart *was = &sized_from;
    int32_t to[2] = {paper_x(v, t, e->ui.x), paper_y(v, t, e->ui.y)};
    const int n = v->handle;
    no_guides(v);
    ed_paper_new(v);
    if (kind == DOC_LINE) {
        const int32_t *other = n ? was->at : was->to;
        for (int i = 0; i < 2; i++) to[i] = within(snapped(e, v, t, i, to[i], other[!i]), 0, side[i]);
        if (ui_mods() & UI_SHIFT) {
            const int32_t dx = to[0] - other[0], dy = to[1] - other[1];
            if (abs(dx) > abs(dy)) to[1] = other[1];
            else to[0] = other[0];
        }
        ed_paper_set(v, block, n ? "to" : "at", &(PropValue){.n = {to[0], to[1]}});
        ed_text(v->label, sizeof v->label, "%d", (int)roundf(hypotf((float)(to[0] - other[0]), (float)(to[1] - other[1]))));
        ed_paper_try(e);
        return;
    }
    if (letters(kind)) {                                   // how wide it may be
        int32_t box[4];
        ed_paper_box(v, block, true, box);
        const int32_t x = within(snapped(e, v, t, 0, to[0], was->at[1]), 0, side[0]);
        const int32_t left = n == 7 ? x : was->at[0], right = n == 7 ? was->at[0] + was->width : x;
        if (n == 3 && !was->width && was->align) { v->label[0] = 0; return; }                    // it hangs around its place: the inspector gives it a width
        if (right - left < 4) return;
        if (n == 7) ed_paper_set(v, block, "at", &(PropValue){.n = {left, was->at[1]}});
        ed_paper_set(v, block, "width", &(PropValue){.n = {right - left}});
        ed_text(v->label, sizeof v->label, "%d wide", right - left);
        ed_paper_try(e);
        return;
    }
    int32_t low[2] = {was->at[0], was->at[1]}, high[2] = {was->at[0] + was->size[0], was->at[1] + was->size[1]};
    const int way[2] = {n == 0 || n == 6 || n == 7 ? -1 : n >= 2 && n <= 4 ? 1 : 0, n <= 2 ? -1 : n >= 4 && n <= 6 ? 1 : 0};
    for (int i = 0; i < 2; i++) {
        if (!way[i]) continue;
        const int32_t at = within(snapped(e, v, t, i, to[i], low[!i]), 0, side[i]);
        if (way[i] < 0) low[i] = at < high[i] ? at : high[i] - 1;
        else high[i] = at > low[i] ? at : low[i] + 1;
    }
    if (ui_mods() & UI_SHIFT && way[0] && way[1]) {        // it keeps its shape: the side that went farther counts, as far as the paper goes
        const float wide = (float)(high[0] - low[0]) / (float)was->size[0], tall = (float)(high[1] - low[1]) / (float)was->size[1];
        float share = fmaxf(wide, tall);
        for (int i = 0; i < 2; i++) {
            const float room = way[i] < 0 ? (float)high[i] : (float)(side[i] - low[i]);
            share = fminf(share, room / (float)was->size[i]);
        }
        for (int i = 0; i < 2; i++) {
            int32_t s = (int32_t)((float)was->size[i] * share + 0.5f);
            s = within(s, 1, way[i] < 0 ? high[i] : side[i] - low[i]);
            if (way[i] < 0) low[i] = high[i] - s;
            else high[i] = low[i] + s;
        }
        no_guides(v);
    }
    if (way[0] < 0 || way[1] < 0) ed_paper_set(v, block, "at", &(PropValue){.n = {low[0], low[1]}});
    ed_paper_set(v, block, "size", &(PropValue){.n = {high[0] - low[0], high[1] - low[1]}});
    ed_text(v->label, sizeof v->label, "%d x %d", high[0] - low[0], high[1] - low[1]);
    ed_paper_try(e);
}

static void hand_down(PaperView *v, const PaperTab *t, float x, float y) {
    v->press_x = x, v->press_y = y;
    v->grab_x = paper_x(v, t, x), v->grab_y = paper_y(v, t, y);
    v->shift_x = v->shift_y = 0;
    v->moved = false;
    v->label[0] = 0;
}
static bool went_down(const Editor *e, uint8_t button) {
    for (uint32_t i = 0; i < e->ui.count; i++)
        if (e->events[i].kind == UI_BUTTON && e->events[i].button == button) return true;
    return false;
}
static void choose_box(Editor *e, const PaperView *v, const PaperTab *t) {
    const Rect box = {fminf(v->press_x, e->ui.x), fminf(v->press_y, e->ui.y), fabsf(e->ui.x - v->press_x), fabsf(e->ui.y - v->press_y)};
    if (!v->adds) ed_paper_choose(e, 0, false);
    for (uint32_t i = v->page_from[t->page]; i < v->page_to[t->page]; i++) {
        int32_t at[4];
        ed_paper_box(v, i, true, at);
        const Rect r = rect_of(v, t, at);
        if (r.x >= box.x && r.y >= box.y && r.x + r.w <= box.x + box.w && r.y + r.h <= box.y + box.h && !ed_paper_chosen(t, i)) ed_paper_choose(e, i, true);
    }
}

static void step_name(Editor *e, PaperView *v, const PaperTab *t, const char *format) {
    char name[64];
    if (t->chosen_count == 1) ed_paper_name(v, t->chosen[0], name, sizeof name);
    else ed_text(name, sizeof name, "%u things", t->chosen_count);
    if (format[0] == 'm') ed_paper_done(e, "moved %s", name);
    else ed_paper_done(e, "sized %s", name);
}

static void mouse(Editor *e, PaperView *v, PaperTab *t, bool covered) {
    const Rect all = v->shown;
    const float x = e->ui.x, y = e->ui.y, dx = x - v->last_x, dy = y - v->last_y;
    v->last_x = x, v->last_y = y;
    UiMouse m = {0};
    if (!covered || v->hand) m = ui_mouse(ui_id("sheet"), all);
    ui_note("sheet", all);
    if (fabsf(x - v->press_x) + fabsf(y - v->press_y) > 3) v->moved = true;
    if (v->hand == SHEET_FREE) v->hot = 0, v->hot_handle = -1;

    const char *file = ui_dragging(DRAG_FILE);
    if (file && (v->hand == SHEET_FREE || v->hand == SHEET_CARRY) && !v->typing) {
        bool over;
        const bool here = ui_drop(all, DRAG_FILE, &over) != NULL;
        if (over) { carry(e, v, t, file, here); return; }
    }
    if (v->hand == SHEET_CARRY) {                          // it left the sheet, or Esc
        v->hand = SHEET_FREE;
        v->carried = 0;
        no_guides(v);
        ed_paper_back(e);
    }
    if (v->hand == SHEET_FREE && m.over && went_down(e, 3)) v->hand = SHEET_PUSH, hand_down(v, t, x, y);
    if (v->hand == SHEET_PUSH) {
        ui_set_cursor(UI_CURSOR_MOVE);
        t->x += dx, t->y += dy;
        keep_near(v, t);
        if (!ui_held(3)) v->hand = SHEET_FREE;
        return;
    }
    if (v->lens || v->bare || v->typing) return;           // looking only; what is typed has a mouse of its own

    switch (v->hand) {
    case SHEET_FREE: {
        if (!m.over) break;
        if (v->pen != PEN_CHOOSE) {
            ui_set_cursor(UI_CURSOR_MOVE);
            if (m.right) { v->pen = PEN_CHOOSE; break; }
            if (!m.pressed) break;
            hand_down(v, t, x, y);
            no_guides(v);
            v->grab_x = within(snapped(e, v, t, 0, v->grab_x, v->grab_y), 0, v->parts[0].size[0]);
            v->grab_y = within(snapped(e, v, t, 1, v->grab_y, v->grab_x), 0, v->parts[0].size[1]);
            no_guides(v);
            t->chosen_count = 0;
            v->hand = SHEET_DRAW;
            break;
        }
        v->hot_handle = handle_under(v, t, x, y);
        if (v->hot_handle < 0) v->hot = under(v, t, x, y, 0);
        else ui_set_cursor(cursor_of(v, t->chosen[0], v->hot_handle));
        if (m.right) {
            const uint32_t block = under(v, t, x, y, 0);
            if (!block || !ed_paper_chosen(t, block)) ed_paper_choose(e, block, false);
            v->menu_wanted = true;
            break;
        }
        if (!m.pressed) break;
        v->adds = (ui_mods() & (UI_SHIFT | UI_CTRL)) != 0;
        if (v->hot_handle >= 0 && !m.twice) {
            hand_down(v, t, x, y);
            v->handle = v->hot_handle;
            sized_from = v->parts[t->chosen[0]];
            v->hand = SHEET_SIZE;
            break;
        }
        hand_down(v, t, x, y);
        v->pressed = 0;
        if (m.twice && t->chosen_count == 1 && hit(v, t, t->chosen[0], x, y, 4)) { ed_type_in_place(e, t->chosen[0], false); break; }
        for (uint32_t i = 0; i < t->chosen_count && !v->pressed; i++)
            if (v->kinds[t->chosen[i]] < DOC_PAPER && hit(v, t, t->chosen[i], x, y, 0)) v->pressed = t->chosen[i];              // it stays chosen until the button comes up: this may be a drag
        v->hand = v->pressed || v->hot ? SHEET_PRESS : SHEET_BOX;
        if (!v->pressed && v->hot) ed_paper_choose(e, v->hot, v->adds);
        break;
    }
    case SHEET_PRESS:
        if (v->moved && t->chosen_count && !(v->adds && !ed_paper_chosen(t, v->pressed ? v->pressed : v->hot))) {
            v->hand = SHEET_MOVE;
            move(e, v, t);
            break;
        }
        if (m.held || ui_held(1)) break;
        v->hand = SHEET_FREE;
        if (v->pressed && v->adds) ed_paper_choose(e, v->pressed, true);
        else if (v->pressed) {                             // the one behind it, when it was alone already
            const uint32_t next = t->chosen_count == 1 ? under(v, t, x, y, v->pressed) : under(v, t, x, y, 0);
            ed_paper_choose(e, next, false);
        }
        break;
    case SHEET_BOX:
        if (m.held || ui_held(1)) break;
        v->hand = SHEET_FREE;
        if (v->moved) choose_box(e, v, t);
        else if (!v->adds) ed_paper_choose(e, 0, false);
        break;
    case SHEET_MOVE:
        ui_set_cursor(UI_CURSOR_MOVE);
        move(e, v, t);
        if (m.held || ui_held(1)) break;
        v->hand = SHEET_FREE;
        no_guides(v);
        step_name(e, v, t, "moved");
        break;
    case SHEET_SIZE:
        ui_set_cursor(cursor_of(v, t->chosen[0], v->handle));
        if (v->moved) size(e, v, t);
        if (m.held || ui_held(1)) break;
        v->hand = SHEET_FREE;
        no_guides(v);
        step_name(e, v, t, "sized");
        break;
    case SHEET_DRAW:
        if (v->moved && !make(e, v, t, false)) ed_paper_back(e);
        if (m.held || ui_held(1)) break;
        v->hand = SHEET_FREE;
        no_guides(v);
        made(e, v, t);
        break;
    case SHEET_PUSH: case SHEET_CARRY: break;
    }
}

// ---- what lies over the sheet ----
static float tick_of(const PaperTab *t) {                  // between the numbers of the rulers
    static const float STEPS[] = {1, 2, 5, 10, 20, 50, 100, 200, 500, 1000, 2000, 5000};
    for (size_t i = 0; i < sizeof STEPS / sizeof *STEPS; i++)
        if (STEPS[i] * t->scale >= 52) return STEPS[i];
    return 5000;
}
static void rulers(const Editor *e, const PaperView *v, const PaperTab *t) {
    const Rect all = v->shown, top = {all.x, all.y, all.w, RULER}, left = {all.x, all.y, RULER, all.h};
    const float step = tick_of(t), small = step / (step == 2 || step == 20 || step == 200 || step == 2000 ? 4 : 5);
    char text[16];
    ui_fill(top, UI_PANEL, 0), ui_fill(left, UI_PANEL, 0);
    for (int axis = 0; axis < 2; axis++) {                 // the part that the paper has, and what is chosen
        const float from = axis ? at_y(v, t, 0) : at_x(v, t, 0), to = axis ? at_y(v, t, (float)v->parts[0].size[1]) : at_x(v, t, (float)v->parts[0].size[0]);
        const float low = (axis ? all.y : all.x) + RULER, high = axis ? all.y + all.h : all.x + all.w;
        const Rect clip = axis ? (Rect){all.x, low, RULER, high - low} : (Rect){low, all.y, high - low, RULER};
        ui_clip(clip);
        ui_fill(axis ? (Rect){all.x, from, RULER, to - from} : (Rect){from, all.y, to - from, RULER}, UI_RAISED, 0);
        int32_t span[2] = {INT32_MAX, INT32_MIN}, box[4];
        for (uint32_t i = 0; i < t->chosen_count && v->kinds[t->chosen[0]] < DOC_PAPER; i++) {
            ed_paper_box(v, t->chosen[i], true, box);
            if (box[axis] < span[0]) span[0] = box[axis];
            if (box[axis + 2] > span[1]) span[1] = box[axis + 2];
        }
        if (span[1] >= span[0]) {
            const float a = axis ? at_y(v, t, (float)span[0]) : at_x(v, t, (float)span[0]), b = axis ? at_y(v, t, (float)span[1]) : at_x(v, t, (float)span[1]);
            ui_fill(axis ? (Rect){all.x + RULER - 3, a, 3, fmaxf(b - a, 1)} : (Rect){a, all.y + RULER - 3, fmaxf(b - a, 1), 3}, PICKED, 0);
        }
        const float first = floorf((low - from) / t->scale / small) * small;
        for (float at = first; from + at * t->scale < high; at += small) {
            const bool number = fabsf(at / step - roundf(at / step)) < 0.01f;
            const float where = floorf(from + at * t->scale) + 0.5f;
            const float length = number ? RULER : 5;
            const uint32_t color = number ? UI_LINE : ui_fade(UI_LINE, 0.8f);
            if (axis) ui_line(all.x + RULER - length, where, all.x + RULER, where, 1, color);
            else ui_line(where, all.y + RULER - length, where, all.y + RULER, 1, color);
            if (!number) continue;
            ed_text(text, sizeof text, "%d", (int)roundf(at));
            if (axis) ui_text_font((Rect){all.x + 1, where + 1, RULER + 8, 12}, FONT_TEXT, strlen(text) > 3 ? 8 : 9.5f, text, UI_FAINT, UI_LEFT);
            else ui_text_font((Rect){where + 3, all.y + 1, 40, 12}, FONT_TEXT, 10, text, UI_FAINT, UI_LEFT);
        }
        const float mouse = axis ? e->ui.y : e->ui.x;
        if (ui_inside(all, e->ui.x, e->ui.y)) ui_line(axis ? all.x : mouse, axis ? mouse : all.y, axis ? all.x + RULER : mouse, axis ? mouse : all.y + RULER, 1, PICKED);
        ui_unclip();
    }
    ui_fill((Rect){all.x, all.y, RULER, RULER}, UI_PANEL, 0);
    ui_line(all.x + RULER, all.y + RULER, all.x + all.w, all.y + RULER, 1, UI_LINE);
    ui_line(all.x + RULER, all.y + RULER, all.x + RULER, all.y + all.h, 1, UI_LINE);
}

static void grid(const PaperView *v, const PaperTab *t) {
    float cell = GRID_STEP;
    while (cell * t->scale < 8) cell *= cell == 10 ? 5 : 2;
    const Rect all = v->shown, paper = rect_of(v, t, (const int32_t[4]){0, 0, v->parts[0].size[0], v->parts[0].size[1]});
    const float left = fmaxf(paper.x, all.x + RULER), right = fminf(paper.x + paper.w, all.x + all.w), top = fmaxf(paper.y, all.y + RULER), bottom = fminf(paper.y + paper.h, all.y + all.h);
    for (int axis = 0; axis < 2; axis++) {
        const float from = axis ? paper.y : paper.x, low = axis ? top : left, high = axis ? bottom : right;
        for (float i = fmaxf(ceilf((low - from) / t->scale / cell), 1); from + i * cell * t->scale < high; i++) {
            const float at = floorf(from + i * cell * t->scale) + 0.5f;
            const uint32_t color = UI_RGBA(0x20, 0x40, 0x70, fmodf(i, cell == 10 ? 10 : 2) < 0.5f ? 40 : 18);
            if (axis) ui_line(left, at, right, at, 1, color);
            else ui_line(at, top, at, bottom, 1, color);
        }
    }
}

static void tag(Rect over, const char *text, uint32_t color, const Rect *all) { // a small name above something, at its right end: what is printed there mostly stands at the left
    const float w = ui_width(FONT_TEXT, 11, text) + 8;
    Rect r = {over.w > w ? over.x + over.w + 1 - w : over.x - 1, over.y - 15, w, 14};
    if (r.y < all->y + RULER + 1) r.y = over.y + 1;
    ui_fill(r, CHIP, 3);
    ui_text_font((Rect){r.x + 4, r.y, w, r.h}, FONT_TEXT, 11, text, color, UI_LEFT);
}
static void helpers(const PaperView *v, const PaperTab *t) {                    // what the game does not show: fields, regions, empty pictures
    uint32_t drawn = 0;
    for (uint32_t i = v->page_from[t->page]; i < v->page_to[t->page] && drawn < MOST_HELPERS; i++) {
        const DocBlockKind kind = v->kinds[i];
        const bool field = kind == DOC_FIELD, wrong = letters(kind) && !ed_paper_fits(v, i), empty = kind == DOC_PICTURE && !v->parts[i].picture[0];
        if (!field && kind != DOC_REGION && !wrong && !empty) continue;
        int32_t box[4];
        char text[SCRIPT_NAME_MAX + 40];
        ed_paper_box(v, i, true, box);
        const Rect r = rect_of(v, t, box);
        if (r.x > v->shown.x + v->shown.w || r.y > v->shown.y + v->shown.h || r.x + r.w < v->shown.x || r.y + r.h < v->shown.y) continue;
        const uint32_t color = wrong ? UI_RED : field ? UI_RGB(0x3E78C8) : kind == DOC_REGION ? UI_RGB(0x3F9048) : UI_RGB(0x6B6F76);
        ui_fill(r, ui_fade(color, 0.07f), 0);
        ui_frame(r, ui_fade(color, 0.85f), 0, wrong ? 1.5f : 1);
        if (kind == DOC_REGION) ed_text(text, sizeof text, v->parts[i].value ? "%s = %d" : "%s", v->parts[i].name, v->parts[i].value);
        else if (kind == DOC_TEXT) ed_copy(text, sizeof text, "does not fit");
        else ed_text(text, sizeof text, wrong ? "%s: does not fit" : "%s", v->parts[i].name);
        const bool room_inside = (kind == DOC_REGION || !v->parts[i].text[0]) && kind != DOC_TEXT && r.h > 15 && r.w > ui_width(FONT_TEXT, 12, text) + 12;
        if (room_inside) ui_text_font((Rect){r.x + 6, r.y, r.w, fminf(r.h, 26)}, FONT_TEXT, 12, text, color, UI_LEFT);
        else if (r.w > 24 || wrong) tag(r, text, wrong ? UI_RGB(0xF0A39F) : field ? UI_RGB(0x9DC0F2) : kind == DOC_REGION ? UI_RGB(0x9AD6A0) : UI_DIM, &v->shown);
        drawn++;
    }
}

static void chosen_frames(const PaperView *v, const PaperTab *t) {
    int32_t box[4];
    if (v->hot && !ed_paper_chosen(t, v->hot)) {
        ed_paper_box(v, v->hot, true, box);
        ui_frame(ui_inset(rect_of(v, t, box), -1), ui_fade(PICKED, 0.6f), 0, 1);
    }
    for (uint32_t i = 0; i < t->chosen_count; i++) {
        const uint32_t b = t->chosen[i];
        if (b == v->typing || v->kinds[b] == DOC_PAGE) continue;
        ed_paper_box(v, b, true, box);
        const Rect r = ui_inset(rect_of(v, t, box), -1);
        if (v->kinds[b] == DOC_LINE && t->chosen_count == 1) continue;          // its two ends say enough
        ui_frame(ui_inset(r, -1), UI_RGBA(0x14, 0x15, 0x18, 120), 0, 1);
        ui_frame(r, i + 1 == t->chosen_count ? PICKED : UI_RGB(0xE8CF9A), 0, 1.5f);
    }
    const uint32_t one = held_by_handles(v, t);
    float x, y;
    for (int n = 0; one && n < 8; n++) {
        if (!handle_at(v, t, one, n, &x, &y)) continue;
        const Rect r = {roundf(x) - HANDLE * 0.5f, roundf(y) - HANDLE * 0.5f, HANDLE, HANDLE};
        ui_fill(ui_inset(r, -1), UI_RGBA(0x14, 0x15, 0x18, 170), 3);
        ui_fill(r, n == v->hot_handle || (v->hand == SHEET_SIZE && n == v->handle) ? UI_RGB(0xFFFFFF) : PICKED, 2);
    }
    for (int k = 0; k < GUIDES; k++) {
        if (!v->guide[k].on) continue;
        if (v->guide[k].down) x = floorf(at_x(v, t, (float)v->guide[k].at)) + 0.5f, ui_line(x, at_y(v, t, (float)v->guide[k].from), x, at_y(v, t, (float)v->guide[k].to), 1, GUIDE);
        else y = floorf(at_y(v, t, (float)v->guide[k].at)) + 0.5f, ui_line(at_x(v, t, (float)v->guide[k].from), y, at_x(v, t, (float)v->guide[k].to), y, 1, GUIDE);
    }
}

static void bar(Rect r) {
    ui_fill(r, UI_RGBA(0x1C, 0x1E, 0x22, 244), ROUND);
    ui_frame(r, UI_RGBA(255, 255, 255, 14), ROUND, 1);
}
static bool choice(Rect r, const char *icon, const char *tip, bool on) {        // as on the Scene screen: one of several is brass
    const UiId id = ui_id(tip);
    const UiMouse m = ui_mouse(id, r);
    ui_note(tip, r);
    ui_tip(id, r, tip);
    if (on || m.over) ui_fill(r, on ? UI_RAISED : UI_HOVER, 4);
    ui_icon(r, icon, 16, on ? UI_ACCENT : m.over ? UI_TEXT : UI_DIM);
    return m.clicked;
}
static const char *const PEN_ICONS[PEN_COUNT] = {ICON_MOUSE_POINTER_2, ICON_TYPE, ICON_TEXT_CURSOR_INPUT, ICON_IMAGE, ICON_SQUARE, ICON_MINUS, ICON_STAMP};
static const char *const PEN_TIPS[PEN_COUNT] = {"Choose and move (V)", "Text (T)", "Field: a text that the game fills (E)", "Picture (P)", "Box (B)", "Line (L)", "Region: knows when a stamp or a click hits it (R)"};
static const char PEN_KEYS[PEN_COUNT] = {'v', 't', 'e', 'p', 'b', 'l', 'r'};
static void tool_bar(Editor *e, PaperView *v, Rect r) {
    bar(r);
    r = ui_inset(r, 3);
    for (int i = 0; i < PEN_COUNT; i++)
        if (choice(ui_cut_left(&r, 28), PEN_ICONS[i], PEN_TIPS[i], v->pen == (Pen)i && !v->bare && !v->lens)) v->pen = (Pen)i, v->bare = v->lens = false;
    ui_cut_left(&r, 6);
    if (ed_tool(ui_cut_left(&r, 28), ICON_MAGNET, "In steps of 10, and to other edges (N). Hold Ctrl for none", e->snap, true)) e->snap = !e->snap;
}
static void view_bar(Editor *e, PaperView *v, PaperTab *t, Rect r) {
    char text[16];
    bar(r);
    r = ui_inset(r, 3);
    if (ed_tool(ui_cut_left(&r, 28), v->bare ? ICON_EYE_OFF : ICON_EYE, v->bare ? "Show the helpers again (G)" : "As in the game, without helpers (G)", v->bare, true)) v->bare = !v->bare;
    if (ed_tool(ui_cut_left(&r, 28), ICON_SEARCH, v->lens ? "Put the lens away (Space)" : "Look through the lens (Space)", v->lens, true)) v->lens = !v->lens;
    ui_cut_left(&r, 6);
    if (ed_tool(ui_cut_left(&r, 28), ICON_SCAN_SEARCH, "Show all of the paper (F)", false, true)) ed_sheet_show(e);
    ed_text(text, sizeof text, "%.0f%%", (double)(t->scale * e->scale * 100));
    const UiMouse m = ui_mouse(ui_id("zoom"), r);
    ui_note("zoom", r);
    ui_tip(ui_id("zoom"), r, "One unit of the paper is one pixel at 100 %. Click for that");
    if (m.over) ui_fill(r, UI_HOVER, 4);
    ui_text(r, text, UI_DIM, UI_CENTRE);
    if (m.clicked) zoom(e, v, t, logf(1 / (t->scale * e->scale)) / logf(1.18f), v->shown.x + v->shown.w * 0.5f, v->shown.y + v->shown.h * 0.5f);
}

static void hint(const Editor *e, const PaperView *v) {
    static const char *const SAYS[PEN_COUNT] = {
        NULL, "Click where the text begins, or drag how wide it may be", "Drag how wide the text may be that the game writes here", "Drag where the picture goes, or drag a file from Files onto the paper",
        "Drag a box. Shift: as high as wide", "Drag a line. Shift: straight", "Drag the place that a stamp or a click shall hit"};
    char text[160];
    if (v->typing) ed_copy(text, sizeof text, one_line(v->kinds[v->typing]) ? "Enter: done. Esc: as before" : v->typed_new ? "Enter: a new line. Ctrl+Enter, Esc, or a click beside it: done" : "Enter: a new line. Ctrl+Enter, or a click beside it: done. Esc: as before");
    else if (v->lens) ed_copy(text, sizeof text, "Wheel: nearer. Space: put the lens away");
    else if (v->bare) ed_copy(text, sizeof text, "As in the game. G: show the helpers again");
    else if (v->pen != PEN_CHOOSE) ed_copy(text, sizeof text, SAYS[v->pen]);
    else if (v->page_from[0] == v->page_to[0] && v->page_count == 1) ed_copy(text, sizeof text, "Take a tool above. Or drag an image from Files onto the paper");
    else return;
    const float most = v->shown.w - RULER - 20;
    for (char *dot; ui_width(FONT_TEXT, 12, text) + 16 > most && (dot = strrchr(text, '.')) != NULL;) *dot = 0;            // in a small window the first sentences alone
    const float w = fminf(ui_width(FONT_TEXT, 12, text) + 16, most);
    const Rect r = {roundf(v->shown.x + RULER + (v->shown.w - RULER - w) * 0.5f), v->shown.y + v->shown.h - 30, w, 20};
    (void)e;
    ui_fill(r, CHIP, 4);
    ui_text_font(ui_inset(r, 0), FONT_TEXT, 12, text, UI_RGB(0xC9C7C0), UI_CENTRE);
}

static void sheet(Editor *e, Rect r) {
    PaperView *v = &e->paper;
    PaperTab *t = ed_paper_open(e);
    const float scale = e->scale;
    v->width = (int)(r.w * scale), v->height = (int)(r.h * scale);
    if (v->width < 64 || v->height < 64) return;
    v->pixels_x = floorf(r.x * scale + 0.5f), v->pixels_y = floorf(r.y * scale + 0.5f);
    v->shown = (Rect){v->pixels_x / scale, v->pixels_y / scale, (float)v->width / scale, (float)v->height / scale};
    v->visible = true;
    if (!t->placed) ed_sheet_show(e);
    const Rect tools = {v->shown.x + RULER + 8, v->shown.y + RULER + 8, TOOLS_W, BAR}, views = {v->shown.x + v->shown.w - 8 - VIEWS_W, v->shown.y + RULER + 8 + (two_rows(v) ? BAR + 6 : 0), VIEWS_W, BAR};
    const bool covered = ui_inside(tools, e->ui.x, e->ui.y) || ui_inside(views, e->ui.x, e->ui.y);
    const float steps = covered ? 0 : ui_wheel(v->shown);
    if (steps != 0 && v->lens) v->nearer = fminf(fmaxf(v->nearer * powf(1.2f, steps), 1.5f), 30);
    else if (steps != 0) zoom(e, v, t, steps, e->ui.x, e->ui.y);
    keep_near(v, t);
    mouse(e, v, t, covered);

    ui_clip(v->shown);
    if (!v->bare && !v->lens) {
        if (e->snap && t->scale * GRID_STEP > 3) grid(v, t);
        helpers(v, t);
        chosen_frames(v, t);
        if (v->hand == SHEET_BOX && v->moved) {
            const Rect box = {fminf(v->press_x, e->ui.x), fminf(v->press_y, e->ui.y), fabsf(e->ui.x - v->press_x), fabsf(e->ui.y - v->press_y)};
            ui_fill(box, UI_RGBA(0xD9, 0xA4, 0x41, 30), 0);
            ui_frame(box, PICKED, 0, 1);
        }
    }
    if (v->typing) typing(e, v, t);
    if ((v->hand == SHEET_MOVE || v->hand == SHEET_SIZE || v->hand == SHEET_DRAW) && v->moved && v->label[0]) {
        const Rect chip = {e->ui.x + 14, e->ui.y + 16, ui_width(FONT_TEXT, 12, v->label) + 12, 20};
        ui_fill(chip, CHIP, 4);
        ui_text_font(chip, FONT_TEXT, 12, v->label, UI_TEXT, UI_CENTRE);
    }
    rulers(e, v, t);
    hint(e, v);
    tool_bar(e, v, tools);
    view_bar(e, v, t, views);
    ui_unclip();
    ui_frame(ui_inset(v->shown, -4), UI_BACK, ROUND + 4, 4.5f);
}

// ---- keys ----
static void choose_next(Editor *e, const PaperView *v, const PaperTab *t, int way) {
    const uint32_t from = v->page_from[t->page], count = v->page_to[t->page] - from;
    if (!count) return;
    const uint32_t last = t->chosen_count ? t->chosen[t->chosen_count - 1] - from : way > 0 ? count - 1 : 0;
    ed_paper_choose(e, from + (last + count + (uint32_t)way) % count, false);
}
static void keys(Editor *e) {
    PaperView *v = &e->paper;
    if (e->ask || e->palette || ui_wants_keys()) return;
    if (v->hand == SHEET_MOVE || v->hand == SHEET_SIZE || v->hand == SHEET_DRAW) {
        if (ui_key(UK_ESCAPE, 0)) ed_paper_back(e), v->hand = SHEET_FREE, no_guides(v);
        return;
    }
    if (ui_key('z', UI_CTRL)) ed_undo(e, false);
    if (ui_key('y', UI_CTRL) || ui_key('z', UI_CTRL | UI_SHIFT)) ed_undo(e, true);
    const PaperTab *t = ed_paper_open(e);
    if (!ed_paper(e) || v->hand == SHEET_CARRY) return;
    if (ui_key(UK_ESCAPE, 0)) {
        if (v->lens || v->bare) v->lens = v->bare = false;
        else if (v->pen != PEN_CHOOSE) v->pen = PEN_CHOOSE;
        else ed_paper_choose(e, 0, false);
    }
    for (int i = 0; i < PEN_COUNT; i++)
        if (ui_key((uint16_t)PEN_KEYS[i], 0)) v->pen = (Pen)i, v->bare = v->lens = false;
    if (ui_key('n', 0)) e->snap = !e->snap;
    if (ui_key('g', 0)) v->bare = !v->bare;
    if (ui_key(' ', 0)) v->lens = !v->lens;
    if (ui_key('f', 0)) ed_sheet_show(e);
    if (ui_key(UK_DELETE, 0) || ui_key(UK_BACKSPACE, 0) || ui_key('x', 0)) ed_paper_delete(e);
    if (ui_key('d', UI_CTRL) || ui_key('d', UI_SHIFT)) ed_paper_double(e);
    if (ui_key('c', UI_CTRL)) ed_paper_copy(e, false);
    if (ui_key('x', UI_CTRL)) ed_paper_copy(e, true);
    if (ui_key('v', UI_CTRL)) ed_paper_paste(e, NULL);
    static const struct { uint16_t key; int32_t x, y; } ARROWS[] = {{UK_LEFT, -1, 0}, {UK_RIGHT, 1, 0}, {UK_UP, 0, -1}, {UK_DOWN, 0, 1}};
    for (size_t i = 0; i < sizeof ARROWS / sizeof *ARROWS; i++) {
        while (ui_key(ARROWS[i].key, 0)) ed_paper_push(e, ARROWS[i].x, ARROWS[i].y);
        while (ui_key(ARROWS[i].key, UI_SHIFT)) ed_paper_push(e, ARROWS[i].x * 10, ARROWS[i].y * 10);
    }
    if (ui_key(UK_PAGE_UP, 0)) t->page ? ed_paper_page(e, t->page - 1) : (void)0;
    if (ui_key(UK_PAGE_DOWN, 0)) ed_paper_page(e, t->page + 1);
    if (ui_key(UK_PAGE_UP, UI_CTRL)) ed_paper_layer(e, 1);
    if (ui_key(UK_PAGE_DOWN, UI_CTRL)) ed_paper_layer(e, -1);
    if (ui_key(UK_TAB, 0)) choose_next(e, v, t, 1);
    if (ui_key(UK_TAB, UI_SHIFT)) choose_next(e, v, t, -1);
    if (ui_key(UK_ENTER, 0) && t->chosen_count == 1) ed_type_in_place(e, t->chosen[0], false);
    if (ui_key('a', UI_CTRL)) {
        ed_paper_choose(e, 0, false);
        for (uint32_t i = v->page_from[t->page]; i < v->page_to[t->page]; i++) ed_paper_choose(e, i, true);
    }
}

// ---- the screen ----
void ed_paper_screen(Editor *e, Rect r) {
    if (e->tab_count) ed_tabs(e, &r);
    Tab *t = ed_tab(e);
    if (!t || !ed_as_sheet(t)) {
        bool docs = false;                                 // of a game that writes its papers in Lua
        for (uint32_t i = 0; i < e->entry_count; i++) docs |= strcmp(e->entries[i].path, "docs.lua") == 0;
        ui_fill(r, UI_FIELD, ROUND);
        const float y = ed_empty(r, ICON_STAMP, "No document is open", docs ? "A document is one kind of paper: a letter, a passport, a bill. Make one here, or change those in docs.lua as text."
                                 : "A document is one kind of paper: a letter, a passport, a bill. Make one, or click one in Files.", 48);
        const float x = roundf(r.x + r.w * 0.5f - (docs ? 158 : 77));
        if (ui_button_icon((Rect){x, y + 16, 154, 32}, ICON_PLUS, "New document", true)) ed_do(e, DO_NEW_PAPER);
        if (docs && ui_button_icon((Rect){x + 162, y + 16, 154, 32}, ICON_FILE_CODE, "Open docs.lua", false) && ed_open_file(e, "docs.lua", 0) >= 0) ed_screen(e, SCREEN_CODE);
        return;
    }
    ui_push("paper", 5);
    ed_banners(e, &r);
    t = ed_tab(e);
    if (t && ed_as_sheet(t)) {
        if (ed_paper(e)) {
            sheet(e, r);
            ed_layers_menu(e);
        } else {
            char text[WORLD_WHY + 64];
            ui_fill(r, UI_FIELD, ROUND);
            ed_text(text, sizeof text, "Line %u: %s", e->paper.error.line, e->paper.error.message);
            const float y = ed_empty(r, ICON_TRIANGLE_ALERT, "This document has a mistake", text, 48);
            if (ui_button_icon((Rect){roundf(r.x + r.w * 0.5f - 72), y + 16, 144, 32}, ICON_CODE, "Open as text", true)) {
                ed_open_file(e, t->path, e->paper.error.line);
                ed_show_tab(e);
            }
        }
        if (ed_tab(e) && ed_as_sheet(ed_tab(e))) keys(e);
    }
    ui_pop();
}
