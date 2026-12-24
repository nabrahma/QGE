// The widgets. Each one asks ui_mouse what happened to its rectangle, draws itself, and says what the person did.
#include "ui/ui_state.h"
#include <math.h>
#include <stdio.h>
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

bool ui_check(Rect r, const char *label, bool *value) {
    ui_note(label, r);
    UiMouse m = ui_mouse(ui_id(label), r);
    if (m.clicked) *value = !*value;
    Rect box = ui_middle(ui_cut_left(&r, 20), 15, 15);
    ui_fill(box, *value ? UI_ACCENT : UI_FIELD, 4);
    if (!*value) ui_frame(box, m.over ? UI_DIM : UI_LINE, 4, 1);
    if (*value) ui_icon(box, ICON_CHECK, 13, UI_ON);
    ui_text(r, label, m.over ? UI_TEXT : UI_DIM, UI_LEFT);
    return m.clicked;
}

void ui_header(Rect r, const char *label) {
    ui_text_font((Rect){r.x + 10, r.y, r.w - 10, r.h}, FONT_BOLD, 12, label, UI_FAINT, UI_LEFT);
}

// ---- one line of text ----
static void typed_into(char *text, uint32_t cap, const char *add) {      // instead of what is chosen
    uint32_t n = (uint32_t)strlen(text), from = ui.field.caret, to = ui.field.anchor, more = 0;
    char clean[FIELD_BYTES];
    if (from > to) from = ui.field.anchor, to = ui.field.caret;
    for (const char *c = add; *c && more + 1 < sizeof clean; c++)
        if ((uint8_t)*c >= 32) clean[more++] = *c;                       // a line break cannot be in one line
    if (n - (to - from) + more >= cap) return;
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
        else ui_text(inside, *text ? text : hint ? hint : "", *text ? UI_TEXT : UI_FAINT, UI_LEFT);
        ui.last_field = id;
        return result;
    }

    ui.focus_seen = true;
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

bool ui_number(Rect r, const char *name, const char *label, uint32_t label_color, float *value, float step_size, float low, float high, bool *steady) {
    UiId id = ui_id(name);
    float before = *value;
    ui_note(name, r);
    if (steady) *steady = false;
    if (ui.focus == id || ui.focus_next == id || ui.tab_forward || ui.lost == id) {
        static char other[64];
        char *text = ui.focus == id || ui.lost == id ? ui.field.number : other;
        if (ui.focus != id && ui.lost != id) write_number(ui.field.number, sizeof ui.field.number, *value), text = ui.field.number;
        UiEdit e = field(r, id, text, sizeof ui.field.number, NULL, false);
        float typed;
        char rest;
        if (e == UI_DONE && sscanf(text, "%f%c", &typed, &rest) == 1 && typed == typed) *value = fminf(fmaxf(typed, low), high);
        return *value != before;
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
    }
    if (m.clicked && !ui.moved) ui.focus_next = id;
    ui_fill(r, UI_FIELD, 4);
    ui_frame(r, m.over || m.held ? UI_HOVER : UI_LINE, 4, 1);
    Rect inside = {r.x + 6, r.y, r.w - 12, r.h};
    if (label && *label) ui_text_font(ui_cut_left(&inside, 14), FONT_BOLD, 11, label, label_color, UI_LEFT);
    char text[64];
    write_number(text, sizeof text, *value);
    ui_text(inside, text, UI_TEXT, UI_LEFT);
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
bool ui_choice(Rect r, const char *name, const char *const *options, uint32_t count, uint32_t *value) {
    ui_note(name, r);
    ui_push(name, (uint32_t)strlen(name));
    UiMouse m = ui_mouse(ui_id("open"), r);
    bool changed = false;
    if (m.pressed) ui_open("list", r.x, r.y + r.h + 2);
    ui_fill(r, m.over ? UI_HOVER : UI_RAISED, 4);
    Rect inside = {r.x + 8, r.y, r.w - 12, r.h};
    ui_icon(ui_cut_right(&inside, 18), ICON_CHEVRON_DOWN, 14, UI_DIM);
    ui_text(inside, *value < count ? options[*value] : "", UI_TEXT, UI_LEFT);
    Rect list;
    float rows = fminf((float)count, 14);
    if (ui_popup("list", fmaxf(r.w, 140), rows * 24 + 10, &list)) {
        Rect all = ui_scroll(list, "all", (float)count * 24);
        for (uint32_t i = 0; i < count; i++) {
            ui_push_number(i);
            Rect row = ui_cut_top(&all, 24);
            UiMouse o = ui_mouse(ui_id("option"), row);
            if (o.over) ui_fill(row, UI_HOVER, 4);
            row.x += 8, row.w -= 8;
            ui_text(row, options[i], i == *value ? UI_ACCENT : UI_TEXT, UI_LEFT);
            if (o.clicked) {
                changed = *value != i;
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

bool ui_colour(Rect r, const char *name, float rgb[3]) {
    ui_push(name, (uint32_t)strlen(name));
    UiId id = ui_id("open");
    UiMouse m = ui_mouse(id, r);
    float before[3] = {rgb[0], rgb[1], rgb[2]};
    float bright = fmaxf(1, fmaxf(rgb[0], fmaxf(rgb[1], rgb[2])));       // lights may be brighter than white
    if (m.pressed) {
        ui_open("mixer", r.x, r.y + r.h + 2);
        to_hsv(rgb, ui.hsv);
        ui.hsv_id = id;
    }
    float shown[3] = {rgb[0] / bright, rgb[1] / bright, rgb[2] / bright};
    ui_fill(r, pack(shown), 4);
    ui_frame(r, m.over ? UI_DIM : UI_LINE, 4, 1);
    Rect box;
    if (ui_popup("mixer", 220, 226, &box)) {
        enum { ACROSS = 24, DOWN = 16, HUES = 36 };
        Rect square = ui_cut_top(&box, 150), hues = (ui_cut_top(&box, 6), ui_cut_top(&box, 16));
        for (int y = 0; y < DOWN; y++) for (int x = 0; x < ACROSS; x++) {
            float c[3], hsv[3] = {ui.hsv[0], ((float)x + 0.5f) / ACROSS, 1 - ((float)y + 0.5f) / DOWN};
            to_rgb(hsv, c);
            ui_fill((Rect){square.x + square.w * (float)x / ACROSS, square.y + square.h * (float)y / DOWN, square.w / ACROSS, square.h / DOWN}, pack(c), 0);
        }
        for (int x = 0; x < HUES; x++) {
            float c[3], hsv[3] = {((float)x + 0.5f) / HUES, 1, 1};
            to_rgb(hsv, c);
            ui_fill((Rect){hues.x + hues.w * (float)x / HUES, hues.y, hues.w / HUES, hues.h}, pack(c), 0);
        }
        UiMouse in_square = ui_mouse(ui_id("square"), square), in_hues = ui_mouse(ui_id("hues"), hues);
        if (in_square.held) {
            ui.hsv[1] = fminf(fmaxf((ui_mouse_x() - square.x) / square.w, 0), 1);
            float keep = fmaxf(ui.hsv[2], 1);
            ui.hsv[2] = fminf(fmaxf(1 - (ui_mouse_y() - square.y) / square.h, 0), 1) * keep;
        }
        if (in_hues.held) ui.hsv[0] = fminf(fmaxf((ui_mouse_x() - hues.x) / hues.w, 0), 0.9999f);
        if (in_square.held || in_hues.held) to_rgb(ui.hsv, rgb);
        ui_frame(ui_middle((Rect){square.x + square.w * ui.hsv[1], square.y + square.h * (1 - fminf(ui.hsv[2], 1)), 0, 0}, 12, 12), UI_RGB(0xFFFFFF), 6, 2);
        ui_frame((Rect){hues.x + hues.w * ui.hsv[0] - 3, hues.y - 1, 6, hues.h + 2}, UI_RGB(0xFFFFFF), 2, 2);
        ui_cut_top(&box, 8);
        Rect row = ui_cut_top(&box, UI_ROW);
        static const char *const NAMES[3] = {"R", "G", "B"};
        static const uint32_t COLORS[3] = {0xFF5A60E5u, 0xFF6AB563u, 0xFFF09D5Cu};
        for (int i = 0; i < 3; i++) {
            Rect part = ui_cut_left(&row, row.w / (float)(3 - i));
            if (ui_number(ui_inset(part, 1), NAMES[i], NAMES[i], COLORS[i], &rgb[i], 0.01f, 0, 50, NULL)) to_hsv(rgb, ui.hsv);
        }
        ui_popup_end();
    }
    ui_pop();
    return rgb[0] != before[0] || rgb[1] != before[1] || rgb[2] != before[2];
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
    if (ui.scroll_count < MAX_SCROLLS) ui.scrolls[ui.scroll_count++] = (Scroll){view, id, content_h};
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
