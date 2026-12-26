// The widgets. Each one asks ui_mouse what happened to its rectangle, draws itself, and says what the person did.
#include "ui/ui_state.h"
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#define ui ui_state

enum { ICON_ROOM = 24 };                                                 // one rule for icons beside words: a box of 16, then 8

// ---- buttons ----
static bool button(Rect r, const char *label, uint32_t back, uint32_t hover, uint32_t text) {
    UiId id = ui_id(label);
    ui_note(label, r);
    UiMouse m = ui_mouse(id, r);
    if (m.over) ui_set_cursor(UI_CURSOR_HAND);
    ui_fill(r, m.held && m.over ? ui_fade(hover, 0.7f) : m.over ? hover : back, 4);
    ui_text(ui_inset(r, 2), label, text, UI_CENTRE);
    return m.clicked;
}
bool ui_button(Rect r, const char *label) { return button(r, label, UI_RAISED, UI_HOVER, UI_TEXT); }
bool ui_button_main(Rect r, const char *label) { return button(r, label, UI_ACCENT, UI_RGB(0xE9B758), UI_ON); }

bool ui_button_look(Rect r, const char *icon, const char *label, const UiLook *look) {
    ui_note(label, r);
    UiMouse m = ui_mouse(ui_id(label), r);
    if (m.over) ui_set_cursor(UI_CURSOR_HAND);
    ui_fill(r, m.held && m.over ? ui_fade(look->hover, 0.7f) : m.over ? look->hover : look->back, 4);
    Rect inside = ui_middle(r, fminf(ui_width(FONT_TEXT, UI_SIZE, label) + ICON_ROOM + 1, r.w - 8), r.h);
    if (look->keys) {                                                    // both ends are used
        ui_text_font((Rect){r.x, r.y, r.w - 16, r.h}, FONT_TEXT, 12, look->keys, ui_fade(look->text, 0.7f), UI_RIGHT);
        inside.x = r.x + 16;
    }
    Rect box = ui_cut_left(&inside, ICON_ROOM);
    box.w = 16;
    if (look->dot) ui_fill(ui_middle(box, 8, 8), look->icon, 4);
    else ui_icon(box, icon, 15, look->icon);
    ui_text(inside, label, look->text, UI_LEFT);
    return m.clicked;
}
bool ui_button_icon(Rect r, const char *icon, const char *label, bool main) {
    static const UiLook MAIN = {UI_ACCENT, UI_RGB(0xE9B758), UI_ON, UI_ON, NULL, false}, PLAIN = {UI_RAISED, UI_HOVER, UI_TEXT, UI_TEXT, NULL, false};
    return ui_button_look(r, icon, label, main ? &MAIN : &PLAIN);
}

bool ui_icon_button(Rect r, const char *icon, const char *tip, bool on) {
    ui_note(tip, r);
    UiId id = ui_id(tip);
    UiMouse m = ui_mouse(id, r);
    if (on || m.over) ui_fill(r, UI_HOVER, 4);
    ui_icon(r, icon, 16, on || m.over ? UI_TEXT : UI_DIM);
    ui_tip(id, r, tip);
    return m.clicked;
}

bool ui_tab(Rect r, const char *icon, const char *label, bool on) { return ui_tab_color(r, icon, label, on, 0); }
bool ui_tab_color(Rect r, const char *icon, const char *label, bool on, uint32_t own) {
    ui_note(label, r);
    UiMouse m = ui_mouse(ui_id(label), r);
    if (on) ui_fill(r, UI_RAISED, 4);
    else if (m.over) ui_fill(r, ui_fade(UI_HOVER, 0.5f), 4);
    uint32_t color = own ? own : on ? UI_ACCENT : m.over ? UI_TEXT : UI_DIM;
    float width = ui_width(FONT_TEXT, UI_SIZE, label) + (icon ? ICON_ROOM : 0);
    Rect inside = ui_middle(r, fminf(width, r.w - 8), r.h);
    if (icon) ui_icon((Rect){inside.x, inside.y, 16, inside.h}, icon, 15, color), ui_cut_left(&inside, ICON_ROOM);
    ui_text(inside, label, own ? own : on ? UI_TEXT : color, UI_LEFT);
    return m.pressed;
}

// ---- a stop for the keyboard ----
static void into_view(Rect r) {                                          // Tab went to a widget that is scrolled away
    const Scroll *s = ui.scroll_count ? &ui.scrolls[ui.scroll_count - 1] : NULL;
    if (!s || s->layer != ui.layer || (r.y >= s->view.y && r.y + r.h <= s->view.y + s->view.h)) return;
    ui.scroll_to.id = s->id;
    ui.scroll_to.y = r.y - s->view.y + ui_keep(s->id)->now - 20;
    ui.scroll_to.h = r.h + 40;
}
// Tab goes through fields and through these. Returns the key that such a widget can use, or 0.
static uint16_t stop(UiId id, Rect r) {
    if (ui.tab_forward && ui.focus != id) ui.focus_next = id, ui.tab_forward = false;
    if (ui.focus_next == id) ui.focus_next = 0, ui_set_focus(id), into_view(r);
    uint16_t key = 0;
    if (ui.lost == id) ui.lost = 0;
    if (ui.focus == id) {
        ui.focus_seen = true, ui.focus_layer = ui.layer;
        for (uint32_t i = 0; i < ui.in.count; i++) {
            UiEvent *e = &ui.in.events[i];
            if (e->used || (e->kind != UI_KEY && e->kind != UI_TYPED)) continue;
            if (e->kind == UI_TYPED) { e->used = true; continue; }
            if (e->mods & ~UI_SHIFT || e->key >= UK_F1) continue;                // a shortcut of the program
            e->used = true;
            if (e->key == UK_TAB && e->mods & UI_SHIFT) ui.focus_next = ui.last_field, ui.tab_back = !ui.last_field;
            else if (e->key == UK_TAB) ui.tab_forward = true;
            else if (e->key == UK_ESCAPE) ui_set_focus(0), ui.lost = 0;
            else key = e->key;
        }
        ui.focus_at = r;
        ui_frame(ui_inset(r, -1), UI_ACCENT, 5, 1);
    }
    ui.last_field = id;
    return key;
}
static uint32_t shown_color(void) { return ui.shown == UI_GIVEN ? UI_TEXT : UI_FAINT; }
void ui_show_as(UiShown how) { ui.shown = how; }

bool ui_check(Rect r, const char *label, bool *value) {
    ui_note(label, r);
    const UiId id = ui_id(label);
    UiMouse m = ui_mouse(id, r);
    Rect box = ui_middle((Rect){r.x, r.y, 20, r.h}, 15, 15);
    const uint16_t key = stop(id, box);
    const bool changed = m.clicked || key == ' ' || key == UK_ENTER;
    if (changed) *value = !*value;
    const bool mixed = ui.shown == UI_MIXED && !changed, on = *value && !mixed;
    ui_cut_left(&r, 20);
    ui_fill(box, on ? ui.shown == UI_QUIET ? UI_LINE : UI_ACCENT : UI_FIELD, 4);
    if (!on) ui_frame(box, m.over ? UI_DIM : UI_LINE, 4, 1);
    if (on) ui_icon(box, ICON_CHECK, 13, ui.shown == UI_QUIET ? UI_TEXT : UI_ON);
    if (mixed) ui_fill(ui_middle(box, 7, 2), UI_DIM, 1);
    ui_text(r, label, m.over ? UI_TEXT : UI_DIM, UI_LEFT);
    return changed;
}

void ui_header(Rect r, const char *label) {
    ui_text_font((Rect){r.x + 10, r.y, r.w - 10, r.h}, FONT_BOLD, 12, label, UI_FAINT, UI_LEFT);
}

bool ui_fold(Rect r, const char *label, const char *note, bool *open) {
    ui_note(label, r);
    const UiId id = ui_id(label);
    UiMouse m = ui_mouse(id, r);
    if (m.over) ui_fill(r, ui_fade(UI_HOVER, 0.6f), 4);
    const uint16_t key = stop(id, ui_inset(r, 1));
    const bool changed = m.pressed || key == ' ' || key == UK_ENTER || (key == UK_LEFT && *open) || (key == UK_RIGHT && !*open);
    if (changed) *open = !*open;
    Rect inside = {r.x + 2, r.y, r.w - 10, r.h};
    ui_icon(ui_cut_left(&inside, 16), *open ? ICON_CHEVRON_DOWN : ICON_CHEVRON_RIGHT, 13, UI_FAINT);
    ui_cut_left(&inside, 4);
    const float after = ui_width(FONT_BOLD, UI_SIZE, label) + 14;
    if (note && *note) ui_text_font((Rect){inside.x + after, inside.y, inside.w - after, inside.h}, FONT_TEXT, 12, note, UI_FAINT, UI_RIGHT);
    ui_text_font(inside, FONT_BOLD, UI_SIZE, label, m.over || *open ? UI_TEXT : UI_DIM, UI_LEFT);
    return changed;
}

// ---- one line of text ----
static void typed_into(char *text, uint32_t cap, const char *add) {      // instead of what is chosen
    uint32_t n = (uint32_t)strlen(text), from = ui.field.caret, to = ui.field.anchor, more = 0;
    char clean[FIELD_BYTES];
    if (from > to) from = ui.field.anchor, to = ui.field.caret;
    for (const char *c = add; *c && more + 1 < sizeof clean; c++)
        if ((uint8_t)*c >= 32) clean[more++] = *c;                       // a line break cannot be in one line
    if (n - (to - from) + more >= cap) {
        if (cap <= 64) snprintf(ui.refused, sizeof ui.refused, "Not taken: at most %u letters fit here", cap - 1);
        return;
    }
    memmove(text + from + more, text + to, n - to + 1);
    memcpy(text + from, clean, more);
    ui.field.caret = ui.field.anchor = from + more;
    ui.field.changed = true;
}

static uint32_t step(const char *text, uint32_t at, int way, bool word) {
    uint32_t n = (uint32_t)strlen(text);
    for (bool found = false;;) {
        if (way < 0 ? at == 0 : at == n) return at;
        uint32_t next = at + (uint32_t)way;
        while (next > 0 && next < n && (text[next] & 0xC0) == 0x80) next += (uint32_t)way;
        char c = text[way < 0 ? next : at];
        bool letter = c != ' ' && c != '/' && c != '.' && c != '-' && c != '_';
        if (word && found && !letter) return at;
        found |= letter;
        at = next;
        if (!word) return at;
    }
}

static float x_of(const char *text, uint32_t at) {
    char part[FIELD_BYTES];
    if (at >= sizeof part) at = sizeof part - 1;
    memcpy(part, text, at);
    part[at] = 0;
    return ui_width(FONT_TEXT, UI_SIZE, part);
}

static uint32_t at_x(const char *text, float x) {
    uint32_t at = 0, best = 0;
    float distance = 1e9f;
    for (;;) {                                                           // short texts: looking at every place is fine
        float d = fabsf(x_of(text, at) - x);
        if (d > distance) return best;
        distance = d, best = at;
        uint32_t next = step(text, at, 1, false);
        if (next == at) return best;
        at = next;
    }
}

static void keep_text(char *dst, size_t cap, const char *src) {
    size_t n = strlen(src) < cap ? strlen(src) : cap - 1;
    memcpy(dst, src, n);
    dst[n] = 0;
}

static UiEdit field(Rect r, UiId id, char *text, uint32_t cap, const char *hint, bool path) {
    UiMouse m = ui_mouse(id, r);
    if (m.over) ui_set_cursor(UI_CURSOR_TEXT);
    if (ui.tab_forward && ui.focus != id) ui.focus_next = id, ui.tab_forward = false;
    bool given = ui.focus_next == id;
    if (given) ui.focus_next = 0;
    if ((m.pressed || given) && ui.focus != id) {
        ui_set_focus(id);
        keep_text(ui.field.before, sizeof ui.field.before, text);
        ui.field.scroll = 0;
        ui.field.anchor = 0;
        ui.field.caret = (uint32_t)strlen(text);
        if (given) into_view(r);
    }
    UiEdit result = UI_SAME;
    if (ui.lost == id) {
        ui.lost = 0;
        result = ui.lost_changed ? UI_DONE : UI_SAME;
    }
    ui_fill(r, UI_FIELD, 4);
    Rect inside = {r.x + 7, r.y, r.w - 14, r.h};
    if (ui.focus != id) {
        ui_frame(r, m.over ? UI_HOVER : UI_LINE, 4, 1);
        if (path && *text) ui_text_end(inside, UI_SIZE, text, UI_TEXT);
        else ui_text(inside, *text ? text : hint ? hint : "", *text ? shown_color() : UI_FAINT, UI_LEFT);
        ui.last_field = id;
        return result;
    }

    ui.focus_seen = true, ui.focus_layer = ui.layer;
    ui.focus_at = r;
    uint32_t n = (uint32_t)strlen(text);
    if (ui.field.caret > n) ui.field.caret = n;
    if (ui.field.anchor > n) ui.field.anchor = n;
    if (m.held) {
        uint32_t at = at_x(text, ui_mouse_x() - inside.x + ui.field.scroll);
        if (m.twice) ui.field.anchor = step(text, at, -1, true), ui.field.caret = step(text, at, 1, true);
        else if (m.pressed || ui.moved) {
            ui.field.caret = at;
            if (m.pressed && !given && !(ui_mods() & UI_SHIFT)) ui.field.anchor = at;
        }
        ui_blink();
    }
    bool changed = false, done = false, back = false;
    for (uint32_t i = 0; i < ui.in.count; i++) {
        UiEvent *e = &ui.in.events[i];
        uint32_t *caret = &ui.field.caret;
        bool shift = (e->mods & UI_SHIFT) != 0, ctrl = (e->mods & (UI_CTRL | UI_ALT)) == UI_CTRL, chosen = ui.field.caret != ui.field.anchor;
        if (e->used || (e->kind != UI_KEY && e->kind != UI_TYPED)) continue;
        if (e->kind == UI_TYPED) {
            if (!ctrl) typed_into(text, cap, e->text), changed = true;
            e->used = true;
            continue;
        }
        e->used = true;
        switch (e->key) {
        case UK_LEFT: *caret = chosen && !shift && !ctrl ? (*caret < ui.field.anchor ? *caret : ui.field.anchor) : step(text, *caret, -1, ctrl); break;
        case UK_RIGHT: *caret = chosen && !shift && !ctrl ? (*caret > ui.field.anchor ? *caret : ui.field.anchor) : step(text, *caret, 1, ctrl); break;
        case UK_HOME: *caret = 0; break;
        case UK_END: *caret = (uint32_t)strlen(text); break;
        case UK_BACKSPACE:
        case UK_DELETE:
            if (!chosen) ui.field.anchor = step(text, *caret, e->key == UK_DELETE ? 1 : -1, ctrl);
            typed_into(text, cap, "");
            changed = true;
            continue;
        case UK_ENTER: done = true; continue;
        case UK_ESCAPE: back = true; continue;
        case UK_TAB:
            if (shift) ui.focus_next = ui.last_field, ui.tab_back = !ui.last_field;
            else ui.tab_forward = true;
            continue;
        default:
            if (ctrl && e->key == 'a') ui.field.anchor = 0, *caret = (uint32_t)strlen(text);
            else if (ctrl && (e->key == 'c' || e->key == 'x') && chosen) {
                uint32_t from = *caret < ui.field.anchor ? *caret : ui.field.anchor, to = *caret + ui.field.anchor - from;
                char part[FIELD_BYTES];
                uint32_t bytes = to - from < sizeof part ? to - from : sizeof part - 1;
                memcpy(part, text + from, bytes);
                part[bytes] = 0;
                if (ui.copy) ui.copy(part);
                if (e->key == 'x') typed_into(text, cap, ""), changed = true;
            } else if (ctrl && e->key == 'v' && ui.paste) typed_into(text, cap, ui.paste()), changed = true;
            else if (e->key >= UK_F1 || e->mods) e->used = false;          // a shortcut of the program
            continue;
        }
        if (!shift) ui.field.anchor = *caret;
        ui_blink();
    }
    if (changed) ui_blink();

    ui_frame(r, UI_ACCENT, 4, 1);
    float caret_x = x_of(text, ui.field.caret);
    if (caret_x - ui.field.scroll > inside.w - 2) ui.field.scroll = caret_x - inside.w + 2;
    if (caret_x - ui.field.scroll < 0) ui.field.scroll = caret_x;
    float x = inside.x - ui.field.scroll, height = UI_SIZE + 6, top = r.y + (r.h - height) * 0.5f;
    ui_clip((Rect){inside.x - 2, r.y, inside.w + 4, r.h});
    if (ui.field.anchor != ui.field.caret) {
        float a = x_of(text, ui.field.anchor), b = caret_x;
        ui_fill((Rect){x + fminf(a, b), top, fabsf(a - b), height}, UI_RGBA(0xD9, 0xA4, 0x41, 80), 2);
    }
    if (*text) ui_text((Rect){x, r.y, 1e5f, r.h}, text, UI_TEXT, UI_LEFT);
    else if (hint) ui_text(inside, hint, UI_FAINT, UI_LEFT);
    if (ui_caret_on()) ui_fill((Rect){x + caret_x, top, 1.2f, height}, UI_ACCENT, 0);
    ui_unclip();
    ui.last_field = id;

    if (back) {
        keep_text(text, cap, ui.field.before);
        ui.field.changed = false;
        ui_set_focus(0);
        ui.lost = 0;
        return UI_GIVEN_UP;
    }
    if (done) {
        ui_set_focus(0);
        ui.lost = 0;
        return UI_DONE;
    }
    return changed ? UI_CHANGED : result;
}

UiEdit ui_field(Rect r, const char *name, char *text, uint32_t cap, const char *hint) {
    ui_note(name, r);
    return field(r, ui_id(name), text, cap, hint, false);
}
UiEdit ui_field_path(Rect r, const char *name, char *text, uint32_t cap, const char *hint) {
    ui_note(name, r);
    return field(r, ui_id(name), text, cap, hint, true);
}

// ---- numbers ----
static void write_number(char *out, size_t cap, float value) {
    snprintf(out, cap, "%.3f", (double)value);
    char *end = out + strlen(out);
    while (end > out && end[-1] == '0') *--end = 0;
    if (end > out && end[-1] == '.') *--end = 0;
    if (strcmp(out, "-0") == 0) memcpy(out, "0", 2);
}

static bool read_number(const char *text, float low, float high, float *out) {
    char point[64], most[24], *comma, *end;
    snprintf(point, sizeof point, "%s", text);
    if ((comma = strchr(point, ',')) != NULL && !strchr(point, '.')) *comma = '.';               // 1,5 is how half of the world writes it
    const double n = strtod(point, &end);
    while (*end == ' ') end++;
    if (end == point || *end || strpbrk(point, "xXnN") || !(n > -1e12 && n < 1e12)) {            // also inf and 1e99: a slip of the hand, and no wish
        if (*text) snprintf(ui.refused, sizeof ui.refused, "Not taken: %.24s is no number", text);
        return false;
    }
    *out = fminf(fmaxf((float)n, low), high);
    write_number(most, sizeof most, *out);
    if ((float)n < low || (float)n > high) snprintf(ui.refused, sizeof ui.refused, "%s is the %s here", most, (float)n < low ? "least" : "most");               // as a float: 0.05 is less than 0.05f
    return true;
}
const char *ui_refused(void) { return ui.refused; }

bool ui_number(Rect r, const char *name, const char *label, uint32_t label_color, float *value, float step_size, float low, float high, bool *steady) {
    UiId id = ui_id(name);
    const float before = *value;
    const bool mixed = ui.shown == UI_MIXED;
    ui_note(name, r);
    if (steady) *steady = false;
    if (ui.focus == id || ui.focus_next == id || ui.tab_forward || ui.lost == id) {
        static char other[64];
        char *text = ui.focus == id || ui.lost == id ? ui.field.number : other;
        if (ui.focus != id && ui.lost != id) {
            write_number(ui.field.number, sizeof ui.field.number, *value), text = ui.field.number;
            if (mixed) *text = 0;
        }
        UiEdit e = field(r, id, text, sizeof ui.field.number, NULL, false);
        const bool good = e == UI_DONE && read_number(text, low, high, value);
        return *value != before || (mixed && good);
    }
    UiMouse m = ui_mouse(id, r);
    if (m.over || m.held) ui_set_cursor(UI_CURSOR_SIZE_X);
    if (m.pressed) ui.number_drag = id, ui.number_start = *value, ui.number_moved = 0;
    if (m.held && ui.moved && ui.number_drag == id) {
        float speed = ui_mods() & UI_SHIFT ? 0.1f : ui_mods() & UI_CTRL ? 10 : 1;
        ui.number_moved += m.dx * speed;
        float steps = truncf(ui.number_moved / 4);
        *value = fminf(fmaxf(roundf((ui.number_start + steps * step_size) / step_size * 10) / 10 * step_size, low), high);
        if (steady) *steady = true;
        if (ui_key(UK_ESCAPE, 0)) {                                      // it was not meant
            *value = ui.number_start;
            ui.number_drag = 0;
            if (steady) *steady = false;
        }
    }
    if (m.clicked && !ui.moved) ui.focus_next = id;
    ui_fill(r, UI_FIELD, 4);
    ui_frame(r, m.over || m.held ? UI_HOVER : UI_LINE, 4, 1);
    const bool tight = r.w < 60;                                         // three of them in a narrow panel
    Rect inside = {r.x + (tight ? 4 : 6), r.y, r.w - (tight ? 5 : 12), r.h};
    if (label && *label) ui_text_font(ui_cut_left(&inside, tight ? 10 : 14), FONT_BOLD, tight ? 10 : 11, label, label_color, UI_LEFT);
    char text[64];
    write_number(text, sizeof text, *value);
    const char *shown = mixed && *value == before ? label && *label ? "\xE2\x80\x93" : "mixed" : text;
    ui_text_font(inside, FONT_TEXT, ui_width(FONT_TEXT, UI_SIZE, shown) > inside.w ? 11 : UI_SIZE, shown, shown_color(), UI_LEFT);      // smaller letters before "-14..."
    ui.last_field = id;
    return *value != before;
}

bool ui_slider(Rect r, const char *name, float *value, float low, float high) {
    UiMouse m = ui_mouse(ui_id(name), r);
    float before = *value, at;
    if (m.over || m.held) ui_set_cursor(UI_CURSOR_HAND);
    if (m.held) *value = low + fminf(fmaxf((ui_mouse_x() - r.x - 6) / (r.w - 12), 0), 1) * (high - low);
    at = high > low ? fminf(fmaxf((*value - low) / (high - low), 0), 1) : 0;
    Rect line = {r.x + 6, r.y + r.h * 0.5f - 2, r.w - 12, 4};
    ui_fill(line, UI_FIELD, 2);
    ui_fill((Rect){line.x, line.y, line.w * at, 4}, UI_ACCENT, 2);
    ui_fill(ui_middle((Rect){line.x + line.w * at - 6, r.y, 12, r.h}, 12, 12), m.held || m.over ? UI_RGB(0xF4C871) : UI_ACCENT, 6);
    return *value != before;
}

// ---- choices ----
// Under its button, or above it when there is no room below. The list goes along when the button does.
static bool popup_at(const char *name_in, Rect button, float w, float h, Rect *inside) {
    const UiId id = ui_id(name_in);
    for (int i = 0; i < ui.open_count; i++) {
        if (ui.open[i].id != id) continue;
        const float below = button.y + button.h + 2, above = button.y - h - 2;
        ui.open[i].y = below + h <= ui.in.h - 4 || above < 4 ? below : above;
        ui.open[i].x = button.x + w > ui.in.w - 4 ? button.x + button.w - w : button.x;
    }
    return ui_popup(name_in, w, h, inside);
}
bool ui_choice(Rect r, const char *name, const char *const *options, uint32_t count, uint32_t *value) {
    ui_note(name, r);
    ui_push(name, (uint32_t)strlen(name));
    UiMouse m = ui_mouse(ui_id("open"), r);
    if (m.pressed) ui_open("list", r.x, r.y + r.h + 2);
    ui_fill(r, m.over ? UI_HOVER : UI_RAISED, 4);
    const uint16_t key = stop(ui_id("open"), r);
    const bool back = key == UK_UP || key == UK_LEFT, on = key == UK_DOWN || key == UK_RIGHT || key == UK_ENTER || key == ' ';
    bool changed = (back || on) && count > 1;
    if (changed) *value = *value >= count ? 0 : (*value + (back ? count - 1 : 1)) % count;
    Rect inside = {r.x + 8, r.y, r.w - 12, r.h};
    ui_icon(ui_cut_right(&inside, 18), ICON_CHEVRON_DOWN, 14, UI_DIM);
    ui_text(inside, ui.shown == UI_MIXED ? "mixed" : *value < count ? options[*value] : "", shown_color(), UI_LEFT);
    Rect list;
    float rows = fminf((float)count, 14);
    if (popup_at("list", r, fmaxf(r.w, 140), rows * 24 + 10, &list)) {
        Rect all = ui_scroll(list, "all", (float)count * 24);
        for (uint32_t i = 0; i < count; i++) {
            ui_push_number(i);
            Rect row = ui_cut_top(&all, 24);
            ui_note(options[i], row);
            UiMouse o = ui_mouse(ui_id("option"), row);
            if (o.over) ui_fill(row, UI_HOVER, 4);
            row.x += 8, row.w -= 8;
            ui_text(row, options[i], i == *value && ui.shown != UI_MIXED ? UI_ACCENT : UI_TEXT, UI_LEFT);
            if (o.clicked) {
                changed = *value != i || ui.shown == UI_MIXED;
                *value = i;
                ui_close();
            }
            ui_pop();
        }
        ui_scroll_end();
        ui_popup_end();
    }
    ui_pop();
    return changed;
}

// ---- colours ----
static void to_hsv(const float c[3], float hsv[3]) {
    float high = fmaxf(c[0], fmaxf(c[1], c[2])), low = fminf(c[0], fminf(c[1], c[2])), d = high - low, h = 0;
    if (d > 0) h = high == c[0] ? fmodf((c[1] - c[2]) / d + 6, 6) : high == c[1] ? (c[2] - c[0]) / d + 2 : (c[0] - c[1]) / d + 4;
    hsv[0] = h / 6, hsv[1] = high > 0 ? d / high : 0, hsv[2] = high;
}
static void to_rgb(const float hsv[3], float c[3]) {
    for (int i = 0; i < 3; i++) {
        float k = fmodf((float)(5 - 2 * i) + hsv[0] * 6, 6);
        c[i] = hsv[2] - hsv[2] * hsv[1] * fmaxf(0, fminf(fminf(k, 4 - k), 1));
    }
}
static uint32_t pack(const float c[3]) {
    uint32_t out = 0xFF000000u;
    for (int i = 0; i < 3; i++) out |= (uint32_t)(fminf(fmaxf(c[i], 0), 1) * 255 + 0.5f) << 8 * i;
    return out;
}

static void chequers(Rect r) {                                           // behind what one can see through
    ui_fill(r, UI_RGB(0x9A9A9A), 4);
    const float side = r.h * 0.5f;
    for (int i = 0; (float)i * side < r.w - 1; i++) {
        const float x = (float)i * side;
        ui_fill((Rect){r.x + x, r.y + (i % 2 ? side : 0), fminf(side, r.w - x), side}, UI_RGB(0x5E5E5E), 0);
    }
}

// The colours of the mixer go over into each other in steps of two units, with their edges on whole pixels, so that no line shows.
static Rect slice(Rect r, int i, int count, bool down) {
    const float s = ui.in.scale, from = down ? r.y : r.x, all = down ? r.h : r.w;
    const float a = roundf((from + all * (float)i / (float)count) * s) / s, b = roundf((from + all * (float)(i + 1) / (float)count) * s) / s;
    return down ? (Rect){r.x, a, r.w, b - a} : (Rect){a, r.y, b - a, r.h};
}
static void on_pixels(Rect *r) {
    const float s = ui.in.scale, x = roundf(r->x * s) / s, y = roundf(r->y * s) / s;
    *r = (Rect){x, y, roundf((r->x + r->w) * s) / s - x, roundf((r->y + r->h) * s) / s - y};
}
enum { ACROSS = 115, DOWN = 75 };

// The square for colour and brightness, the strip of hues, and for a see-through colour one more. Changes ui.hsv and *alpha.
static bool mixer(Rect *box, float *alpha, bool *steady) {
    Rect square = ui_cut_top(box, 150), hues = (ui_cut_top(box, 6), ui_cut_top(box, 16));
    on_pixels(&square), on_pixels(&hues);
    for (int x = 0; x < ACROSS; x++) {
        float c[3], hsv[3] = {ui.hsv[0], ((float)x + 0.5f) / ACROSS, 1}, hue[3] = {((float)x + 0.5f) / ACROSS, 1, 1};
        to_rgb(hsv, c);
        ui_fill(slice(square, x, ACROSS, false), pack(c), 0);
        to_rgb(hue, c);
        ui_fill(slice(hues, x, ACROSS, false), pack(c), 0);
    }
    for (int y = 0; y < DOWN; y++) ui_fill(slice(square, y, DOWN, true), ui_fade(0xFF000000u, ((float)y + 0.5f) / DOWN), 0);          // darker downwards
    UiMouse in_square = ui_mouse(ui_id("square"), square), in_hues = ui_mouse(ui_id("hues"), hues), in_alpha = {0};
    ui_note("shades", square);
    ui_note("hues", hues);
    if (in_square.held) {
        ui.hsv[1] = fminf(fmaxf((ui_mouse_x() - square.x) / square.w, 0), 1);
        float keep = fmaxf(ui.hsv[2], 1);
        ui.hsv[2] = fminf(fmaxf(1 - (ui_mouse_y() - square.y) / square.h, 0), 1) * keep;
    }
    if (in_hues.held) ui.hsv[0] = fminf(fmaxf((ui_mouse_x() - hues.x) / hues.w, 0), 0.9999f);
    ui_frame(ui_middle((Rect){square.x + square.w * ui.hsv[1], square.y + square.h * (1 - fminf(ui.hsv[2], 1)), 0, 0}, 12, 12), UI_RGB(0xFFFFFF), 6, 2);
    ui_frame((Rect){hues.x + hues.w * ui.hsv[0] - 3, hues.y - 1, 6, hues.h + 2}, UI_RGB(0xFFFFFF), 2, 2);
    if (alpha) {
        Rect strip = (ui_cut_top(box, 6), ui_cut_top(box, 16));
        float c[3];
        to_rgb(ui.hsv, c);
        on_pixels(&strip);
        chequers(strip);
        for (int x = 0; x < ACROSS; x++) ui_fill(slice(strip, x, ACROSS, false), ui_fade(pack(c), ((float)x + 0.5f) / ACROSS), 0);
        in_alpha = ui_mouse(ui_id("alpha"), strip);
        ui_note("alpha", strip);
        if (in_alpha.held) *alpha = fminf(fmaxf((ui_mouse_x() - strip.x) / strip.w, 0), 1);
        ui_frame((Rect){strip.x + strip.w * *alpha - 3, strip.y - 1, 6, strip.h + 2}, UI_RGB(0xFFFFFF), 2, 2);
    }
    ui_cut_top(box, 8);
    const bool held = in_square.held || in_hues.held || in_alpha.held;
    if (held && steady) *steady = true;
    return held;
}
static void patch(Rect r, uint32_t color, bool over) {                   // left half as it covers, all of it as it is seen through
    if (ui.shown == UI_MIXED) {
        ui_fill(r, UI_FIELD, 4);
        ui_fill(ui_middle(r, 7, 2), UI_DIM, 1);
    } else {
        if (color >> 24 < 255) chequers(r);
        ui_fill(r, color, 4);
        if (color >> 24 < 255) ui_fill((Rect){r.x, r.y, r.w * 0.5f, r.h}, color | 0xFF000000u, 4);
    }
    ui_frame(r, over ? UI_DIM : UI_LINE, 4, 1);
}
static const uint32_t RGB_COLORS[4] = {0xFF5A60E5u, 0xFF6AB563u, 0xFFF09D5Cu, 0xFFA89F99u};
static const char *const RGB_NAMES[4] = {"R", "G", "B", "A"};

bool ui_colour(Rect r, const char *name, float rgb[3], bool *steady) {
    ui_note(name, r);
    ui_push(name, (uint32_t)strlen(name));
    UiId id = ui_id("open");
    UiMouse m = ui_mouse(id, r);
    float before[3] = {rgb[0], rgb[1], rgb[2]};
    float bright = fmaxf(1, fmaxf(rgb[0], fmaxf(rgb[1], rgb[2])));       // lights may be brighter than white
    if (steady) *steady = false;
    if (m.pressed) {
        ui_open("mixer", r.x, r.y + r.h + 2);
        to_hsv(rgb, ui.hsv);
        ui.hsv_id = id;
    }
    float shown[3] = {rgb[0] / bright, rgb[1] / bright, rgb[2] / bright};
    patch(r, pack(shown), m.over);
    Rect box;
    if (popup_at("mixer", r, 240, 226, &box)) {
        if (mixer(&box, NULL, steady)) to_rgb(ui.hsv, rgb);
        Rect row = ui_cut_top(&box, UI_ROW);
        ui.shown = ui.shown == UI_MIXED ? UI_GIVEN : ui.shown;
        for (int i = 0; i < 3; i++) {
            Rect part = ui_cut_left(&row, row.w / (float)(3 - i));
            bool on = false;
            if (ui_number(ui_inset(part, 1), RGB_NAMES[i], RGB_NAMES[i], RGB_COLORS[i], &rgb[i], 0.01f, 0, 50, &on)) to_hsv(rgb, ui.hsv);
            if (on && steady) *steady = true;
        }
        ui_popup_end();
    }
    ui_pop();
    return rgb[0] != before[0] || rgb[1] != before[1] || rgb[2] != before[2];
}

static bool hex_of(const char *text, uint32_t *rgba) {                   // rgb, rrggbb or rrggbbaa, with or without #
    while (*text == ' ' || *text == '#') text++;
    uint32_t n = 0, v = 0;
    for (; n < 8; n++) {
        const char c = text[n];
        const int digit = c >= '0' && c <= '9' ? c - '0' : c >= 'a' && c <= 'f' ? c - 'a' + 10 : c >= 'A' && c <= 'F' ? c - 'A' + 10 : -1;
        if (digit < 0) break;
        v = v << 4 | (uint32_t)digit;
    }
    for (const char *rest = text + n; *rest; rest++)
        if (*rest != ' ') return false;
    if (n == 3) v = ((v >> 8) * 0x11) << 16 | ((v >> 4 & 15) * 0x11) << 8 | (v & 15) * 0x11;
    if (n == 3 || n == 6) v = v << 8 | 0xFF;
    if (n != 3 && n != 6 && n != 8) return false;
    *rgba = v;
    return true;
}
static uint32_t swapped(uint32_t c) { return c >> 24 | (c >> 8 & 0xFF00) | (c << 8 & 0xFF0000) | c << 24; }     // files say 0xRRGGBBAA, the lists 0xAABBGGRR

bool ui_colour_hex(Rect r, const char *name, uint32_t *rgba, bool *steady) {
    ui_push(name, (uint32_t)strlen(name));
    const uint32_t before = *rgba;
    Rect swatch = ui_cut_left(&r, 34);
    ui_cut_left(&r, 4);
    const UiId id = ui_id("open");
    UiMouse m = ui_mouse(id, swatch);
    const bool mixed = ui.shown == UI_MIXED;
    bool typed = false;
    if (steady) *steady = false;
    if (m.pressed) ui_open("mixer", swatch.x, swatch.y + swatch.h + 2), ui.hsv_id = 0;
    patch(swatch, swapped(*rgba), m.over);
    Rect box;
    if (popup_at("mixer", swatch, 240, 236, &box)) {
        float c[3] = {(float)(*rgba >> 24) / 255, (float)(*rgba >> 16 & 255) / 255, (float)(*rgba >> 8 & 255) / 255}, now[3], alpha = (float)(*rgba & 255) / 255;
        to_rgb(ui.hsv, now);
        if (ui.hsv_id != id || pack(now) != pack(c)) to_hsv(c, ui.hsv), ui.hsv_id = id;                 // it changed from outside. Otherwise the hue of a grey is kept
        if (mixer(&box, &alpha, steady)) {
            to_rgb(ui.hsv, c);
            *rgba = swapped(pack(c) & 0xFFFFFFu) | (uint32_t)(alpha * 255 + 0.5f);
        }
        Rect row = ui_cut_top(&box, UI_ROW);
        ui.shown = mixed ? UI_GIVEN : ui.shown;
        for (int i = 0; i < 4; i++) {
            Rect part = ui_cut_left(&row, row.w / (float)(4 - i));
            float v = (float)(*rgba >> (24 - 8 * i) & 255);
            bool on = false;
            if (ui_number(ui_inset(part, 1), RGB_NAMES[i], RGB_NAMES[i], RGB_COLORS[i], &v, 1, 0, 255, &on)) *rgba = (*rgba & ~(0xFFu << (24 - 8 * i))) | (uint32_t)(v + 0.5f) << (24 - 8 * i);
            if (on && steady) *steady = true;
        }
        ui_popup_end();
        ui.shown = mixed ? UI_MIXED : ui.shown;
    }
    const UiId field_id = ui_id("hex");
    static char other[16];
    char *text = ui.focus == field_id || ui.lost == field_id ? ui.field.number : other;
    if (text == other) {
        if (mixed) *other = 0;
        else if ((*rgba & 255) == 255) snprintf(other, sizeof other, "#%06x", *rgba >> 8);
        else snprintf(other, sizeof other, "#%08x", *rgba);
    }
    ui_note(name, r);
    const UiEdit edit = field(r, field_id, text, 16, mixed ? "mixed" : NULL, false);
    if (text == other && ui.focus == field_id) memcpy(ui.field.number, other, sizeof other);
    if (edit == UI_DONE) typed = hex_of(text, rgba);
    ui_pop();
    return *rgba != before || (mixed && typed);
}

// ---- a choice out of many ----
static bool has_letters(const char *text, const char *part) {            // without looking at capitals
    for (; *text; text++) {
        size_t n = 0;
        while (part[n] && (text[n] | 32) == (part[n] | 32)) n++;
        if (!part[n]) return true;
    }
    return !*part;
}

bool ui_pick(Rect r, const char *name, const char *icon, uint32_t color, const char *text, const char *hint) {
    ui_note(name, r);
    ui_push(name, (uint32_t)strlen(name));
    const UiId id = ui_id("open");
    UiMouse m = ui_mouse(id, r);
    ui_fill(r, m.over ? UI_HOVER : UI_RAISED, 4);
    const uint16_t key = stop(id, r);
    if (m.pressed || key == UK_ENTER || key == ' ' || key == UK_DOWN) {
        ui_open("picks", r.x, r.y + r.h + 2);
        ui.pick.text[0] = 0;
        ui.pick.at = 0;
        ui.pick.fresh = true;
    }
    Rect inside = {r.x + 8, r.y, r.w - 12, r.h};
    ui_icon(ui_cut_right(&inside, 18), ICON_CHEVRON_DOWN, 14, UI_DIM);
    if (icon) inside.x -= 3, ui_icon(ui_cut_left(&inside, 18), icon, 14, ui.shown == UI_QUIET ? ui_fade(color, 0.6f) : color), ui_cut_left(&inside, 4);
    const bool mixed = ui.shown == UI_MIXED;
    ui_text(inside, mixed ? "mixed" : *text ? text : hint, *text && !mixed ? shown_color() : UI_FAINT, UI_LEFT);
    const bool open = ui_is_open("picks");
    ui_pop();
    return open;
}

int ui_pick_list(Rect r, const char *name, UiPick *items, uint32_t count, int now, float picture) {
    enum { MOST = 1024 };
    static uint16_t fits[MOST];
    const float line = picture > 0 ? picture + 8 : 24;
    const char *chosen_text = now >= 0 ? items[now].name : "";
    int taken = -1;
    uint32_t found = 0;
    ui_push(name, (uint32_t)strlen(name));
    for (uint32_t i = 0; i < count; i++) {
        items[i].picture = items[i].seen = (Rect){0};
        if (found < MOST && has_letters(items[i].name, ui.pick.text)) fits[found++] = (uint16_t)i;
    }
    if (ui.pick.fresh)
        for (uint32_t i = 0; i < found; i++)
            if ((int)fits[i] == now) ui.pick.at = i;
    const float most = picture > 0 ? 8 : 14, high = (count < 2 ? 1 : fminf((float)count, most)) * line;     // as high as at first while one types
    Rect box;
    if (popup_at("picks", r, fmaxf(r.w, 240), high + 44, &box)) {
        const bool fresh = ui.pick.fresh;
        if (fresh) ui_focus("search");
        ui.pick.fresh = false;
        if (found && ui_key(UK_DOWN, 0)) ui.pick.at = (ui.pick.at + 1) % found, ui_scroll_to("all", (float)ui.pick.at * line, line);
        if (found && ui_key(UK_UP, 0)) ui.pick.at = (ui.pick.at + found - 1) % found, ui_scroll_to("all", (float)ui.pick.at * line, line);
        if (fresh) ui_scroll_to("all", (float)ui.pick.at * line, line);
        const UiEdit edit = ui_field(ui_inset(ui_cut_top(&box, 30), 1), "search", ui.pick.text, sizeof ui.pick.text, *chosen_text ? chosen_text : "Search");
        ui_cut_top(&box, 4);
        if (edit == UI_CHANGED) ui.pick.at = 0, ui_scroll_to("all", 0, line);
        if (edit == UI_GIVEN_UP) ui_close();
        if (edit == UI_DONE && found && !ui_held(1)) taken = fits[ui.pick.at < found ? ui.pick.at : 0];
        if (!found) ui_text((Rect){box.x + 8, box.y, box.w - 16, 24}, count ? "Nothing has these letters" : "There is nothing yet", UI_FAINT, UI_LEFT);
        Rect all = ui_scroll(box, "all", (float)found * line);
        const Rect seen = ui_visible();
        for (uint32_t i = 0; i < found; i++) {
            Rect row = {all.x, all.y + (float)i * line, all.w, line};
            if (row.y + line < seen.y || row.y > seen.y + seen.h) continue;
            UiPick *item = &items[fits[i]];
            ui_push_number(fits[i]);
            UiMouse o = ui_mouse(ui_id("pick"), row);
            ui_note(item->name, row);
            if (i == ui.pick.at) ui_fill(row, UI_CHOSEN, 4);
            else if (o.over) ui_fill(row, ui_fade(UI_HOVER, 0.6f), 4);
            if (o.clicked) taken = fits[i];
            ui_cut_left(&row, picture > 0 ? 5 : 8);
            if (picture > 0) {
                const Rect place = ui_middle(ui_cut_left(&row, picture), picture, picture);
                ui_fill(place, UI_FIELD, 4);
                item->picture = place;
                const float top = fmaxf(place.y, seen.y), end = fminf(place.y + place.h, seen.y + seen.h);
                item->seen = end > top ? (Rect){place.x, top, place.w, end - top} : (Rect){0};
                if (item->icon) ui_icon(place, item->icon, 18, item->color);
                ui_cut_left(&row, 10);
            } else if (item->icon) ui_icon(ui_cut_left(&row, 24), item->icon, 15, item->color);
            if (item->note && *item->note) ui_cut_right(&row, 8), ui_text(row, item->note, UI_FAINT, UI_RIGHT);
            ui_text(row, item->name, (int)fits[i] == now ? UI_ACCENT : UI_TEXT, UI_LEFT);
            ui_pop();
        }
        ui_scroll_end();
        if (taken >= 0) {
            ui_unfocus();
            ui.lost = 0;
            ui_close();
        }
        ui_popup_end();
    }
    ui_pop();
    return taken;
}

// ---- lists ----
UiRow ui_row(Rect r, const char *name, float indent, const char *icon, uint32_t icon_color, const char *label, bool chosen, int open) {
    UiId id = ui_id(name);
    UiRow row = {0};
    ui_note(name, r);
    UiMouse m = ui_mouse(id, r);
    Rect inside = {r.x + 8 + indent, r.y, r.w - 12 - indent, r.h};
    if (chosen) ui_fill(r, UI_CHOSEN, 4);
    else if (m.over) ui_fill(r, ui_fade(UI_HOVER, 0.6f), 4);
    Rect arrow = ui_cut_left(&inside, open == -2 ? 0 : 16);
    if (open >= 0) ui_icon(arrow, open ? ICON_CHEVRON_DOWN : ICON_CHEVRON_RIGHT, 13, UI_DIM);
    if (icon) ui_icon((Rect){inside.x, inside.y, 16, inside.h}, icon, 15, icon_color), ui_cut_left(&inside, ICON_ROOM);
    ui_text(inside, label, chosen ? UI_TEXT : m.over ? UI_TEXT : UI_RGB(0xC4C3BE), UI_LEFT);
    bool on_arrow = open >= 0 && ui_inside(arrow, ui.press_x, ui.press_y);
    row.toggled = m.pressed && on_arrow;
    row.clicked = m.pressed && !on_arrow;
    row.twice = m.twice && !on_arrow;
    row.right = m.right;
    row.dragged = m.held && ui.moved && !on_arrow;
    row.let_go = m.clicked && !ui.moved && !on_arrow;
    return row;
}

// ---- scrolling ----
Rect ui_scroll(Rect view, const char *name, float content_h) {
    UiId id = ui_id(name);
    Kept *k = ui_keep(id);
    float most = fmaxf(content_h - view.h, 0);
    if (ui.scroll_to.id == id) {
        if (ui.scroll_to.y < k->target) k->target = ui.scroll_to.y;
        if (ui.scroll_to.y + ui.scroll_to.h > k->target + view.h) k->target = ui.scroll_to.y + ui.scroll_to.h - view.h;
        ui.scroll_to.id = 0;
    }
    k->target = fminf(fmaxf(k->target, 0), most);
    float way = k->target - k->now;
    if (fabsf(way) < 0.5f) k->now = k->target;
    else {
        k->now += way * (1 - expf(-ui.in.seconds * 28));
        ui.busy = true;
    }
    if (k->now > most) k->now = most;
    if (ui.scroll_count < MAX_SCROLLS) ui.scrolls[ui.scroll_count++] = (Scroll){view, id, content_h, ui.layer};
    ui_clip(view);
    return (Rect){view.x, view.y - k->now, view.w - (most > 0 ? 10 : 0), content_h};
}

void ui_scroll_end(void) {
    Scroll s = ui.scrolls[--ui.scroll_count];
    Kept *k = ui_keep(s.id);
    float most = fmaxf(s.content_h - s.view.h, 0);
    k->target -= ui_wheel(s.view) * 56;
    if (most > 0) {
        float size = fmaxf(s.view.h * s.view.h / s.content_h, 24), room = s.view.h - size;
        Rect bar = {s.view.x + s.view.w - 9, s.view.y, 9, s.view.h}, knob = {bar.x + 2, bar.y + room * k->now / most, 6, size};
        ui_push(&s.id, sizeof s.id);
        UiMouse m = ui_mouse(ui_id("bar"), bar);
        ui_pop();
        if (m.held) {
            if (m.pressed && !ui_inside(knob, ui_mouse_x(), ui_mouse_y())) k->target = k->now = (ui_mouse_y() - bar.y - size * 0.5f) / room * most;
            else k->target += m.dy / room * most;
            k->target = fminf(fmaxf(k->target, 0), most);
            k->now = k->target;
        }
        ui_fill(knob, m.held || m.over ? UI_FAINT : UI_HOVER, 3);
    }
    ui_unclip();
}

void ui_scroll_to(const char *name, float y, float h) {
    ui.scroll_to.id = ui_id(name);
    ui.scroll_to.y = y;
    ui.scroll_to.h = h;
}

bool ui_splitter(Rect bar, const char *name, bool upright, float *value, float sign, float low, float high) {
    float before = *value;
    UiMouse m = ui_mouse(ui_id(name), bar);
    if (m.over || m.held) ui_set_cursor(upright ? UI_CURSOR_SIZE_X : UI_CURSOR_SIZE_Y);
    if (m.held) *value = fminf(fmaxf(*value + sign * (upright ? m.dx : m.dy), low), high);
    Rect line = upright ? (Rect){bar.x + bar.w * 0.5f - 0.5f, bar.y, 1, bar.h} : (Rect){bar.x, bar.y + bar.h * 0.5f - 0.5f, bar.w, 1};
    if (m.over || m.held) ui_fill(ui_inset(line, -0.5f), UI_ACCENT, 0);
    return *value != before;
}

// ---- menus ----
bool ui_item(Rect *r, const char *icon, const char *label, const char *keys, bool enabled) {
    Rect row = ui_cut_top(r, UI_ROW);
    ui_note(label, row);
    UiMouse m = ui_mouse(ui_id(label), row);
    if (m.over && enabled) ui_fill(row, UI_HOVER, 4);
    Rect inside = {row.x + 6, row.y, row.w - 16, row.h};
    ui_icon(ui_cut_left(&inside, 24), icon, 15, enabled ? UI_DIM : UI_LINE);
    if (keys && *keys) ui_text(inside, keys, UI_FAINT, UI_RIGHT);
    ui_text(inside, label, enabled ? UI_TEXT : UI_FAINT, UI_LEFT);
    if (!m.clicked || !enabled) return false;
    ui_close();
    return true;
}
void ui_item_line(Rect *r) {
    Rect row = ui_cut_top(r, 9);
    ui_fill((Rect){row.x + 6, row.y + 4, row.w - 12, 1}, UI_LINE, 0);
}
