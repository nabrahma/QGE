// The frame, the mouse, names, clips and everything that lies on top. The widgets are in widgets.c.
#include "ui/ui_state.h"
#include <assert.h>
#include <math.h>
#include <string.h>

static const float BLINK = 0.53f, TIP_AFTER = 0.45f;        // seconds

Ui ui_state;
#define ui ui_state

// ---- rectangles ----
static float at_most(float a, float b) { return a < b ? a : b; }
Rect ui_cut_left(Rect *r, float size) {
    size = at_most(size, r->w);
    Rect part = {r->x, r->y, size, r->h};
    r->x += size, r->w -= size;
    return part;
}
Rect ui_cut_right(Rect *r, float size) {
    size = at_most(size, r->w);
    r->w -= size;
    return (Rect){r->x + r->w, r->y, size, r->h};
}
Rect ui_cut_top(Rect *r, float size) {
    size = at_most(size, r->h);
    Rect part = {r->x, r->y, r->w, size};
    r->y += size, r->h -= size;
    return part;
}
Rect ui_cut_bottom(Rect *r, float size) {
    size = at_most(size, r->h);
    r->h -= size;
    return (Rect){r->x, r->y + r->h, r->w, size};
}
Rect ui_inset(Rect r, float by) {
    float w = r.w - 2 * by, h = r.h - 2 * by;
    return (Rect){r.x + by, r.y + by, w > 0 ? w : 0, h > 0 ? h : 0};
}
Rect ui_middle(Rect r, float w, float h) { return (Rect){r.x + (r.w - w) * 0.5f, r.y + (r.h - h) * 0.5f, w, h}; }
bool ui_inside(Rect r, float x, float y) { return x >= r.x && y >= r.y && x < r.x + r.w && y < r.y + r.h; }

static Rect overlap(Rect a, Rect b) {
    float x0 = fmaxf(a.x, b.x), y0 = fmaxf(a.y, b.y), x1 = fminf(a.x + a.w, b.x + b.w), y1 = fminf(a.y + a.h, b.y + b.h);
    return (Rect){x0, y0, fmaxf(x1 - x0, 0), fmaxf(y1 - y0, 0)};
}

// ---- names ----
void ui_push(const void *what, uint32_t bytes) {
    assert(ui.id_count < MAX_ID_STACK);
    uint64_t h = hash_bytes(HASH_START ^ ui.ids[ui.id_count - 1], what, bytes);
    ui.ids[ui.id_count++] = (UiId)(h ^ h >> 32) | 1;                 // never 0
}
void ui_push_number(uint32_t n) { ui_push(&n, sizeof n); }
void ui_pop(void) {
    assert(ui.id_count > 1);
    ui.id_count--;
}
UiId ui_id(const char *name) {
    ui_push(name, (uint32_t)strlen(name));
    return ui.ids[--ui.id_count];
}

Kept *ui_keep(UiId id) {
    uint32_t at = id % MAX_KEPT;
    for (uint32_t i = 0; i < MAX_KEPT; i++, at = (at + 1) % MAX_KEPT) {
        if (ui.kept[at].id == id) return &ui.kept[at];
        if (!ui.kept[at].id) break;
    }
    if (ui.kept[at].id) memset(ui.kept, 0, sizeof ui.kept);          // full: everybody starts at the top again
    ui.kept[at] = (Kept){.id = id};
    return &ui.kept[at];
}

// ---- a frame ----
void ui_start(void (*copy)(const char *text), const char *(*paste)(void)) {
    memset(&ui, 0, sizeof ui);
    ui.copy = copy;
    ui.paste = paste;
}

static void close_from(int i) {
    if (i < ui.open_count) ui.open_count = i;
}

enum { NOBODYS = -2 };                                     // -1 is the list of the code field

// Which layer the mouse is on: the topmost thing under it, and nothing below a dialog.
static int layer_under(float x, float y) {
    if (!ui.open_count && ui.cover.w > 0 && ui_inside(ui.cover, x, y)) return -1;   // nobody's but the code field's
    for (int i = ui.open_count; i-- > 0;)
        if (ui_inside(ui.open[i].r, x, y) || ui.open[i].dialog) return i + 1;
    return 0;
}

void ui_begin(DrawList *l, const UiInput *in) {
    assert(in->scale > 0);
    ui.l = l;
    ui.last_x = ui.in.x, ui.last_y = ui.in.y;
    ui.in = *in;
    ui.xform = draw_xform(l, 0, 0, 0, in->scale, 0, 0);
    draw_depth(l, 0);
    ui.clips[0] = (ClipEntry){{0, 0, in->w, in->h}, 0};
    ui.clip_count = 1;
    ui.ids[0] = 1;
    ui.id_count = 1;
    ui.layer = ui.scroll_count = 0;
    ui.refused[0] = 0;
    ui.cursor = UI_CURSOR_ARROW;
    ui.busy = false;
    ui.blink += in->seconds;
    ui.focus_seen = false;
    ui.noted_count = 0;
    ui.cover = ui.next_cover;
    ui.next_cover = (Rect){0};
    ui.last_field = 0;
    ui.tab_forward = ui.tab_back = false;
    ui.tip.wanted = 0;
    for (int i = 0; i < ui.open_count; i++) ui.open[i].seen = false;

    memset(ui.pressed, 0, sizeof ui.pressed);
    memset(ui.released, 0, sizeof ui.released);
    for (uint32_t i = 0; i < in->count; i++) {
        const UiEvent *e = &in->events[i];
        if (e->kind == UI_BUTTON && e->button < 4) {
            ui.pressed[e->button] = true;
            ui.held |= (uint8_t)(1u << e->button);
            ui.clicks = e->clicks;
            ui.press_x = in->x, ui.press_y = in->y;
            ui.moved = false;
        } else if (e->kind == UI_BUTTON_UP && e->button < 4) {
            ui.released[e->button] = true;
            ui.held &= (uint8_t)~(1u << e->button);
        }
    }
    if (fabsf(in->x - ui.press_x) + fabsf(in->y - ui.press_y) > 4) ui.moved = true;
    ui.mouse_layer = layer_under(in->x, in->y);
    if (ui.pressed[1]) ui.drag.given_up = false;
    if (ui.drag.kind && ui_key(UK_ESCAPE, 0)) ui.drag.kind = 0, ui.drag.given_up = true;
    if (ui.pressed[1] || ui.pressed[2] || ui.pressed[3]) {
        ui.closed_by_press = 0;
        int keep = ui.mouse_layer;                                   // a click beside a menu closes it
        while (keep >= 0 && keep < ui.open_count && ui.open[keep].dialog) keep++;
        if (keep >= 0 && keep < ui.open_count) {
            if (ui.pressed[1]) ui.closed_by_press = ui.open[keep].id;
            close_from(keep);
        }
        if (keep >= 0) ui_set_focus(0);                              // whatever was clicked may take it back
    }
}

static void draw_tip(void) {
    if (!ui.tip.wanted || ui.held) {
        ui.tip.rest = 0;
        ui.tip.id = 0;
        return;
    }
    if (ui.tip.id != ui.tip.wanted) ui.tip.rest = 0;
    ui.tip.id = ui.tip.wanted;
    ui.tip.rest += ui.in.seconds;
    if (ui.tip.rest < TIP_AFTER) return;
    const TextRun *run = text_layout(ui.tip.text, UI_SIZE - 1, 320);
    if (!run) return;
    draw_depth(ui.l, DEPTH_TIP);
    Rect r = {ui.tip.r.x, ui.tip.r.y + ui.tip.r.h + 4, run->width + 16, run->height + 10};
    if (r.x + r.w > ui.in.w - 4) r.x = ui.in.w - 4 - r.w;
    if (r.y + r.h > ui.in.h - 4) r.y = ui.tip.r.y - r.h - 4;
    ui_shadow(r, 12);
    ui_fill(r, UI_RAISED, 4);
    ui_frame(r, UI_LINE, 4, 1);
    text_draw(ui.l, run, r.x + 8, r.y + 5, UI_TEXT, ui.xform, 0, TEXT_AUTO);
}

void ui_end(void) {
    assert(ui.id_count == 1 && ui.clip_count == 1 && ui.scroll_count == 0 && ui.layer == 0 && "something was not ended");
    if (ui.tab_back && ui.last_field) ui.focus_next = ui.last_field;   // Shift and Tab in the first field: the last one
    if (ui.drag.kind) {
        if (ui.held & 2) {
            ui.busy = true;
            draw_depth(ui.l, DEPTH_DRAG);
            Rect r = {ui.in.x + 12, ui.in.y + 8, ui_width(FONT_TEXT, UI_SIZE, ui.drag.label) + 40, UI_ROW};
            ui_shadow(r, 14);
            ui_fill(r, UI_HOVER, 5);
            ui_frame(r, UI_ACCENT, 5, 1);
            ui_icon(ui_cut_left(&r, 28), ui.drag.icon, 15, UI_ACCENT);
            ui_text(r, ui.drag.label, UI_TEXT, UI_LEFT);
        } else {
            ui.drag.kind = 0;
        }
    }
    draw_tip();
    int kept = 0;                                                    // a menu that nobody drew is gone
    while (kept < ui.open_count && ui.open[kept].seen) kept++;
    close_from(kept);
    if (!(ui.held & 0xE)) ui.active = 0;
    if (ui.focus && (!ui.focus_seen || ui.focus_layer > ui.open_count)) ui_set_focus(0);
    ui.shown = UI_GIVEN;
    if (ui.active || ui.focus_next || ui.lost) ui.busy = true;
    if (ui.lost && ++ui.lost_age > 1) ui.lost = 0;                   // it was drawn once since, or is gone
}

UiCursor ui_cursor(void) { return ui.cursor; }
bool ui_wants_text(void) { return ui.focus != 0; }
bool ui_wants_keys(void) { return ui.focus != 0 || ui.open_count > 0; }
bool ui_busy(void) { return ui.busy; }
float ui_rest(void) {
    if (ui.busy) return 0;
    float rest = 1e6f;
    if (ui.focus) rest = BLINK - fmodf(ui.blink, BLINK);
    if (ui.tip.id && ui.tip.rest < TIP_AFTER) rest = fminf(rest, TIP_AFTER - ui.tip.rest);
    return rest;
}

bool ui_eat(UiEvent *e) {
    if (e->used) return false;
    e->used = true;
    return true;
}
bool ui_key(uint16_t key, uint8_t mods) {
    for (uint32_t i = 0; i < ui.in.count; i++) {
        UiEvent *e = &ui.in.events[i];
        if (e->kind == UI_KEY && e->key == key && e->mods == mods && ui_eat(e)) return true;
    }
    return false;
}

// ---- the mouse ----
bool ui_hit(Rect r) {
    return ui.layer == ui.mouse_layer && ui_inside(r, ui.in.x, ui.in.y) && ui_inside(ui.clips[ui.clip_count - 1].r, ui.in.x, ui.in.y);
}

UiMouse ui_mouse(UiId id, Rect r) {
    UiMouse m = {0};
    m.over = ui_hit(r) && (!ui.active || ui.active == id) && !ui.drag.kind;
    if (m.over && ui.pressed[1]) {
        ui.active = id;
        m.pressed = true;
        m.twice = ui.clicks == 2;
    }
    m.right = m.over && ui.pressed[2];
    if (ui.active == id) {
        m.held = (ui.held & 2) != 0;
        m.dx = ui.in.x - ui.last_x, m.dy = ui.in.y - ui.last_y;
        if (m.pressed) m.dx = m.dy = 0;
        if (ui.released[1]) {
            m.released = true;
            m.clicked = ui_hit(r) && !ui.drag.kind && !ui.drag.given_up;
            ui.active = 0;
        }
    }
    return m;
}

void  ui_set_cursor(UiCursor cursor) { ui.cursor = cursor; }
float ui_mouse_x(void) { return ui.in.x; }
float ui_mouse_y(void) { return ui.in.y; }
bool  ui_held(int button) { return (ui.held >> button & 1) != 0; }
uint8_t ui_mods(void) {
    return ui.in.count ? ui.in.events[ui.in.count - 1].mods : ui.in.mods;
}

void ui_take_mouse(void) { ui.mouse_layer = NOBODYS; }

float ui_wheel(Rect r) {
    float steps = 0;
    if (!ui_hit(r)) return 0;
    for (uint32_t i = 0; i < ui.in.count; i++) {
        UiEvent *e = &ui.in.events[i];
        if (e->kind == UI_WHEEL && ui_eat(e)) steps += e->y;
    }
    return steps;
}

void ui_tip(UiId id, Rect r, const char *text) {
    if (!text || !*text || !ui_hit(r) || ui.drag.kind) return;
    ui.tip.wanted = id;
    ui.tip.r = r;
    size_t n = strlen(text);
    n = n < sizeof ui.tip.text ? n : sizeof ui.tip.text - 1;
    memcpy(ui.tip.text, text, n);
    ui.tip.text[n] = 0;
}

void ui_note(const char *label, Rect r) {
    if (ui.noted_count == MAX_NOTED) return;
    ui.noted[ui.noted_count].label = hash_name(label);
    ui.noted[ui.noted_count++].r = overlap(r, ui.clips[ui.clip_count - 1].r);
}
bool ui_find(const char *label, Rect *r) {
    uint32_t wanted = hash_name(label);
    for (uint32_t i = ui.noted_count; i-- > 0;) {                    // the last one lies on top
        if (ui.noted[i].label != wanted || ui.noted[i].r.w <= 0 || ui.noted[i].r.h <= 0) continue;
        *r = ui.noted[i].r;
        return true;
    }
    return false;
}

// ---- the keyboard ----
void ui_set_focus(UiId id) {
    if (ui.focus == id) return;
    if (ui.focus) {
        ui.lost = ui.focus;
        ui.lost_age = 0;
        ui.lost_changed = ui.field.changed;
    }
    ui.focus = id;
    ui.field.changed = false;
    ui_blink();
}
void ui_focus(const char *name) { ui.focus_next = ui_id(name); }
bool ui_has_focus(const char *name) { return ui.focus == ui_id(name); }
bool ui_focus_inside(Rect r) { return ui.focus && ui_inside(r, ui.focus_at.x + ui.focus_at.w * 0.5f, ui.focus_at.y + ui.focus_at.h * 0.5f); }
void ui_unfocus(void) { ui_set_focus(0); }
void ui_caret_to_end(void) { ui.field.anchor = ui.field.caret; }
void ui_blink(void) { ui.blink = 0; }
bool ui_caret_on(void) { return fmodf(ui.blink, 2 * BLINK) < BLINK; }

// ---- clips ----
void ui_clip(Rect r) {
    assert(ui.clip_count < MAX_CLIP_STACK);
    ClipEntry *outer = &ui.clips[ui.clip_count - 1];
    Rect inner = overlap(r, outer->r);
    // Upright rectangles inside each other are one rectangle, so the shader's limit of four never matters.
    ui.clips[ui.clip_count++] = (ClipEntry){inner, draw_clip(ui.l, ui.xform, inner.x, inner.y, inner.w, inner.h, 0, 0)};
}
void ui_unclip(void) {
    assert(ui.clip_count > 1);
    ui.clip_count--;
}
Rect      ui_visible(void) { return ui.clips[ui.clip_count - 1].r; }
DrawList *ui_list(void) { return ui.l; }
uint16_t  ui_xform(void) { return ui.xform; }
uint16_t  ui_clip_index(void) { return ui.clips[ui.clip_count - 1].index; }

// ---- drawing ----
uint32_t ui_fade(uint32_t color, float alpha) { return (color & 0xFFFFFF) | (uint32_t)((float)(color >> 24) * alpha + 0.5f) << 24; }

static bool seen(Rect r) {
    Rect v = ui.clips[ui.clip_count - 1].r;
    return r.x < v.x + v.w && r.y < v.y + v.h && r.x + r.w > v.x && r.y + r.h > v.y;
}
static float snap(float v) { return floorf(v * ui.in.scale + 0.5f) / ui.in.scale; }   // edges on whole pixels are sharp
static Rect snapped(Rect r) {
    float x = snap(r.x), y = snap(r.y);
    return (Rect){x, y, snap(r.x + r.w) - x, snap(r.y + r.h) - y};
}

void ui_fill(Rect r, uint32_t color, float radius) {
    if (!seen(r)) return;
    r = snapped(r);
    draw_inst(ui.l, K_RECT, ui.xform, ui_clip_index(), r.x, r.y, r.w, r.h, color)->radius = radius;
}
void ui_frame(Rect r, uint32_t color, float radius, float width) {
    if (!seen(r)) return;
    r = snapped(r);
    Inst *i = draw_inst(ui.l, K_RECT, ui.xform, ui_clip_index(), r.x, r.y, r.w, r.h, 0);
    i->radius = radius;
    i->border = color;
    i->param = snap(width) > 0 ? snap(width) : 1 / ui.in.scale;
}
void ui_shadow(Rect r, float soft) {
    draw_inst(ui.l, K_SHADOW, ui.xform, ui_clip_index(), r.x, r.y + soft * 0.35f, r.w, r.h, UI_RGBA(0, 0, 0, 130))->param = soft;
}
void ui_line(float x0, float y0, float x1, float y1, float width, uint32_t color) {
    float dx = x1 - x0, dy = y1 - y0, length = sqrtf(dx * dx + dy * dy);
    Inst *i = draw_inst(ui.l, K_RECT, ui.xform, ui_clip_index(), (x0 + x1 - length) * 0.5f, (y0 + y1 - width) * 0.5f, length, width, color);
    i->angle = (uint16_t)(int32_t)(atan2f(dy, dx) * 10430.378f);     // drawing only
    i->radius = width * 0.5f;
}

// The width of a text with the spaces at its end, which text_layout leaves out.
float ui_width(uint32_t font, float size, const char *text) {
    size_t n = strlen(text);
    if (!n) return 0;
    const TextRun *run = text_layout_font(font, text, size, 0);
    float width = run ? run->width : 0;
    size_t spaces = 0;
    while (spaces < n && text[n - 1 - spaces] == ' ') spaces++;
    if (spaces) {
        const TextRun *one = text_layout_font(font, "||", size, 0), *two = text_layout_font(font, "| |", size, 0);
        if (one && two) width += (two->width - one->width) * (float)spaces;
    }
    return width;
}

void ui_text_font(Rect r, uint32_t font, float size, const char *text, uint32_t color, UiAlign align) {
    if (!*text || r.w <= 0 || !seen(r)) return;
    const TextRun *run = text_layout_font(font, text, size, 0);
    if (!run) return;
    char cut[TEXT_MAX_BYTES + 1];
    if (run->width > r.w + 0.5f && r.w > 0) {                        // the longest beginning that fits with three dots
        size_t low = 0, high = strlen(text);
        if (high > TEXT_MAX_BYTES - 4) high = TEXT_MAX_BYTES - 4;
        while (low < high) {
            size_t middle = (low + high + 1) / 2;
            while (middle > low && (text[middle] & 0xC0) == 0x80) middle--;
            if (middle == low) break;
            memcpy(cut, text, middle);
            memcpy(cut + middle, "\xE2\x80\xA6", 4);
            const TextRun *shorter = text_layout_font(font, cut, size, 0);
            if (shorter && shorter->width <= r.w) low = middle;
            else high = middle - 1;
        }
        memcpy(cut, text, low);
        memcpy(cut + low, "\xE2\x80\xA6", 4);
        run = text_layout_font(font, cut, size, 0);
        if (!run) return;
        align = UI_LEFT;
    }
    float x = align == UI_LEFT ? r.x : align == UI_RIGHT ? r.x + r.w - run->width : r.x + (r.w - run->width) * 0.5f;
    text_draw(ui.l, run, x, r.y + (r.h - run->height) * 0.5f, color, ui.xform, ui_clip_index(), TEXT_AUTO);
}
void ui_text(Rect r, const char *text, uint32_t color, UiAlign align) { ui_text_font(r, FONT_TEXT, UI_SIZE, text, color, align); }

void ui_text_end(Rect r, float size, const char *text, uint32_t color) {
    char out[1024];
    const char *at = text;
    if (ui_width(FONT_TEXT, size, text) > r.w) {
        for (const char *next; (next = strchr(at + 1, '/')) != NULL;) {     // whole folders go, as few as possible
            size_t n = strlen(at = next);
            if (n + 4 > sizeof out) continue;
            memcpy(out, "\xE2\x80\xA6", 3);
            memcpy(out + 3, at, n + 1);
            if (ui_width(FONT_TEXT, size, out) <= r.w) break;
        }
    }
    ui_text_font(r, FONT_TEXT, size, at == text ? text : out, color, UI_LEFT);
}

float ui_paragraph(Rect r, const char *text, uint32_t color) {
    const TextRun *run = text_layout(text, UI_SIZE, r.w);
    if (!run) return 0;
    text_draw(ui.l, run, r.x, r.y, color, ui.xform, ui_clip_index(), TEXT_AUTO);
    return run->height;
}

void ui_icon(Rect r, const char *icon, float size, uint32_t color) {
    if (!icon || !*icon || !seen(r)) return;
    const TextRun *run = text_layout_font(FONT_ICONS, icon, size, 0);
    if (run) text_draw(ui.l, run, snap(r.x + (r.w - run->width) * 0.5f), snap(r.y + (r.h - run->height) * 0.5f), color, ui.xform, ui_clip_index(), TEXT_AUTO);
}

// ---- things on top ----
static int find_open(UiId id) {
    for (int i = 0; i < ui.open_count; i++)
        if (ui.open[i].id == id) return i;
    return -1;
}

static void open_at(UiId id, float x, float y, bool dialog) {
    if (ui.closed_by_press == id) {                                  // the click on its own button closes it
        ui.closed_by_press = 0;
        return;
    }
    close_from(ui.layer);                                            // others of the same layer go away
    if (ui.open_count == MAX_OPEN) return;
    ui.open[ui.open_count++] = (Open){.id = id, .x = x, .y = y, .seen = true, .dialog = dialog};
}
void ui_open(const char *name, float x, float y) { open_at(ui_id(name), x, y, false); }
bool ui_is_open(const char *name) { return find_open(ui_id(name)) >= 0; }

static void begin_layer(int i, Rect r, UiId id) {
    Open *o = &ui.open[i];
    o->seen = true;
    o->r = r;
    o->clips = ui.clip_count;
    ui.layer = i + 1;
    draw_depth(ui.l, (uint32_t)(ui.layer * DEPTH_STEP));
    assert(ui.clip_count < MAX_CLIP_STACK);
    ui.clips[ui.clip_count++] = (ClipEntry){{0, 0, ui.in.w, ui.in.h}, 0};
    ui_push(&id, sizeof id);
}

bool ui_popup(const char *name, float w, float h, Rect *inside) {
    UiId id = ui_id(name);
    int i = find_open(id);
    if (i < 0) return false;
    Open *o = &ui.open[i];
    Rect r = {o->x, o->y, w, h};
    if (r.x + w > ui.in.w - 4) r.x = ui.in.w - 4 - w;
    if (r.y + h > ui.in.h - 4) r.y = ui.in.h - 4 - h;
    if (r.x < 4) r.x = 4;
    if (r.y < 4) r.y = 4;
    begin_layer(i, r, id);
    ui_shadow(r, 22);
    ui_fill(r, UI_PANEL, 8);
    ui_frame(r, UI_LINE, 8, 1);
    *inside = ui_inset(r, 5);
    if (i + 1 == ui.open_count && ui_key(UK_ESCAPE, 0)) ui_close();
    return true;
}

bool ui_dialog(const char *title, float w, float h, Rect *inside) {
    UiId id = ui_id(title);
    int i = find_open(id);
    if (i < 0) {
        ui.closed_by_press = 0;
        open_at(id, 0, 0, true);
        i = find_open(id);
        if (i < 0) return false;
    }
    Rect all = {0, 0, ui.in.w, ui.in.h}, r = ui_middle(all, fminf(w, all.w - 20), fminf(h, all.h - 20));
    begin_layer(i, r, id);
    ui.open[i].dialog = true;
    ui_fill(all, UI_RGBA(8, 8, 10, 150), 0);
    ui_shadow(r, 40);
    ui_fill(r, UI_PANEL, 8);
    ui_frame(r, UI_LINE, 8, 1);
    Rect body = ui_inset(r, 20);
    ui_text_font(ui_cut_top(&body, 26), FONT_BOLD, 17, title, UI_TEXT, UI_LEFT);
    ui_cut_top(&body, 12);
    *inside = body;
    return true;
}

void ui_popup_end(void) {
    assert(ui.layer > 0);
    ui_pop();
    ui_unclip();
    ui.layer--;                                                      // popups are drawn inside each other
    draw_depth(ui.l, (uint32_t)(ui.layer * DEPTH_STEP));
}

void ui_close(void) { close_from(ui.layer > 0 ? ui.layer - 1 : 0); }

// ---- dragging ----
void ui_drag(uint32_t kind, const char *what, const char *icon) {
    size_t n = strlen(what);
    if (ui.drag.kind || ui.drag.given_up || n >= DRAG_BYTES) return;
    ui.drag.kind = kind;
    ui.drag.icon = icon;
    memcpy(ui.drag.what, what, n + 1);
    const char *name = strrchr(what, '/');
    name = name && name[1] ? name + 1 : what;
    n = strlen(name) < sizeof ui.drag.label ? strlen(name) : sizeof ui.drag.label - 1;
    memcpy(ui.drag.label, name, n);
    ui.drag.label[n] = 0;
}

const char *ui_dragging(uint32_t kind) { return ui.drag.kind == kind ? ui.drag.what : NULL; }

const char *ui_drop(Rect r, uint32_t kind, bool *over) {
    bool here = ui.drag.kind == kind && ui_hit(r);
    if (over) *over = here;
    if (!here || !ui.released[1]) return NULL;
    ui.drag.kind = 0;
    ui.active = 0;
    return ui.drag.what;
}
