// What one sees first: the projects, and the dialog that makes a new one.
#include "editor/ed.h"
#include <math.h>
#include <stdio.h>
#include <string.h>

const char *const ED_TEMPLATES[][3] = {
    {"desk", "Desk game", "Papers, stamps and a lens. A whole shift to start from."},
    {"empty", "Empty", "One script with every function a game needs."},
};

// Every project gets a colour and two letters, so that one finds it without reading.
static void tile(Rect r, const char *name) {
    static const uint32_t COLORS[] = {UI_RGB(0x7A5A2B), UI_RGB(0x2F6B4F), UI_RGB(0x35588A), UI_RGB(0x7B3F4A), UI_RGB(0x5B4A86), UI_RGB(0x3F6E78)};
    char letters[12];
    size_t n = 0;
    bool start = true;
    for (const char *c = name; *c && n < 8;) {
        size_t bytes = 1;
        while ((c[bytes] & 0xC0) == 0x80 && bytes < 4) bytes++;
        bool gap = *c == ' ' || *c == '-' || *c == '_' || *c == '.';
        if (start && !gap) {
            for (size_t i = 0; i < bytes; i++) letters[n++] = bytes == 1 && c[i] >= 'a' && c[i] <= 'z' ? (char)(c[i] - 32) : c[i];
            if (n > bytes) break;                          // two are enough
        }
        start = gap;
        c += bytes;
    }
    letters[n] = 0;
    ui_fill(r, COLORS[hash_name(name) % (sizeof COLORS / sizeof *COLORS)], 8);
    ui_text_font(r, FONT_BOLD, 14, letters, UI_RGB(0xF3EEE2), UI_CENTRE);
}

static void forget(Editor *e, uint32_t i) {                // the list, not the project
    memmove(e->recent[i], e->recent[i + 1], (e->recent_count - i - 1) * sizeof e->recent[0]);
    memmove(&e->recent_there[i], &e->recent_there[i + 1], (e->recent_count - i - 1) * sizeof e->recent_there[0]);
    e->recent_count--;
    ed_save_settings(e);
}

static void end_of_path(const char *path, float w, char *out, size_t cap) {       // the end says more than the beginning
    const char *at = path;
    ed_copy(out, cap, path);
    while (ui_width(FONT_TEXT, 12, out) > w) {
        const char *next = strchr(at + 1, '/');
        if (!next) return;
        at = next;
        snprintf(out, cap, "\xE2\x80\xA6%s", at);
    }
}

static void project_list(Editor *e, Rect r) {
    enum { ROW = 58 };
    ui_header((Rect){r.x - 10, r.y, r.w, 18}, "YOUR PROJECTS");
    ui_cut_top(&r, 28);
    if (!e->recent_count) {
        Rect box = ui_cut_top(&r, 190);
        ui_frame(box, UI_LINE, 10, 1);
        ed_empty(box, ICON_FOLDER_PLUS, "No projects yet", "Press New project. It takes a minute, and then you can play it.");
        return;
    }
    if (!e->ask) {
        if (ui_key(UK_DOWN, 0)) e->recent_at = (e->recent_at + 1) % (int)e->recent_count;
        if (ui_key(UK_UP, 0)) e->recent_at = (e->recent_at + (int)e->recent_count - (e->recent_at >= 0)) % (int)e->recent_count;
    }
    int wanted = e->recent_at >= 0 && !e->ask && ui_key(UK_ENTER, 0) ? e->recent_at : -1, gone = -1;
    if (e->recent_at >= 0) ui_scroll_to("projects", (float)(e->recent_at * ROW), ROW);
    Rect rows = ui_scroll(r, "projects", (float)(e->recent_count * ROW));
    for (uint32_t i = 0; i < e->recent_count; i++) {
        char name[ED_PATH], shown[ED_PATH + 8];
        ed_copy(name, sizeof name, e->recent[i]);
        if (name[0]) name[strlen(name) - 1] = 0;
        Rect row = {rows.x, rows.y + (float)(i * ROW), rows.w, ROW - 6};
        ui_push_number(i);
        Rect cross = {row.x + row.w - 38, row.y + 12, 28, 28};
        bool there = e->recent_there[i];
        UiMouse off = ui_mouse(ui_id("forget"), cross), m = ui_mouse(ui_id("project"), row);
        ui_tip(ui_id("forget"), cross, "Take it off this list. The folder stays");
        ui_pop();
        if (off.clicked) gone = (int)i;
        ui_fill(row, (int)i == e->recent_at ? UI_CHOSEN : m.over ? UI_RAISED : UI_PANEL, ROUND);
        if (m.over && there) ui_set_cursor(UI_CURSOR_HAND);
        if (m.clicked) wanted = (int)i;
        ui_cut_left(&row, 8);
        tile(ui_middle(ui_cut_left(&row, 36), 36, 36), ed_file_name(name));
        ui_cut_left(&row, 14), ui_cut_right(&row, 44);
        ui_text_font((Rect){row.x, row.y + 7, row.w, 20}, FONT_BOLD, 14, ed_file_name(name), there ? UI_TEXT : UI_FAINT, UI_LEFT);
        end_of_path(name, row.w, shown, sizeof shown);
        ui_text_font((Rect){row.x, row.y + 27, row.w, 18}, FONT_TEXT, 12, there ? shown : "This folder is not there any more", there ? UI_DIM : UI_RED, UI_LEFT);
        if (off.over) ui_fill(cross, UI_HOVER, 5);
        if (m.over || off.over) ui_icon(cross, ICON_X, 15, off.over ? UI_TEXT : UI_FAINT);
    }
    ui_scroll_end();
    if (gone >= 0) forget(e, (uint32_t)gone);
    else if (wanted >= 0 && !e->recent_there[wanted]) ed_status(e, SAY_BAD, "This folder is not there any more");
    else if (wanted >= 0) ed_leave(e, THEN_OPEN, e->recent[wanted]);
}

void ed_start_screen(Editor *e, Rect r) {
    Rect bottom = ui_cut_bottom(&r, 34);
    float w = fminf(r.w - 48, 860), h = fminf(r.h - 48, 600);
    const float high = fmaxf(348, fminf(h, 28 + (float)e->recent_count * 58));                    // as high as what is on it, so that it sits in the middle
    Rect page = {r.x + (r.w - w) * 0.5f, r.y + (r.h - high) * 0.46f, w, high}, left = ui_cut_left(&page, fminf(270, w * 0.4f));
    ui_cut_left(&page, 48);

    const float x = left.x;
    ui_frame((Rect){x + 2, left.y + 4, 46, 46}, UI_ACCENT, 23, 7);
    ui_line(x + 41, left.y + 43, x + 52, left.y + 54, 8, UI_ACCENT);
    ui_text_font((Rect){x + 66, left.y - 4, left.w - 66, 62}, FONT_BOLD, 40, "QGE", UI_TEXT, UI_LEFT);
    ui_cut_top(&left, 74);
    ui_cut_top(&left, ui_paragraph(left, "Desk games, and action games seen from above. Made, played and repaired in one window.", UI_DIM) + 22);
    if (ui_button_icon(ui_cut_top(&left, 38), ICON_PLUS, "New project", true)) ed_do(e, DO_NEW_PROJECT);
    ui_cut_top(&left, 8);
    if (ui_button_icon(ui_cut_top(&left, 38), ICON_FOLDER_OPEN, "Open a folder", false)) ed_do(e, DO_OPEN_PROJECT);
    ui_cut_top(&left, 18);
    static const char *const HINTS[][2] = {{"New project", "Ctrl+Shift+N"}, {"Open a folder", "Ctrl+O"}, {"Choose from the list", "Up, Down, Enter"}, {"All keys", "F12"}};
    for (int i = 0; i < 4 && left.h > 22; i++) {
        Rect row = ui_cut_top(&left, 22);
        ui_text_font(row, FONT_TEXT, 12, HINTS[i][0], UI_FAINT, UI_LEFT);
        ui_text_font(row, FONT_TEXT, 12, HINTS[i][1], UI_FAINT, UI_RIGHT);
    }
    project_list(e, page);
    if (e->status_for > 0) ui_text(bottom, e->status, e->status_kind == SAY_BAD ? UI_RED : UI_TEXT, UI_CENTRE);
}

// ---- a new project ----
static bool name_taken(const Editor *e, const char *name) {
    char path[ED_PATH];
    return ed_join(path, sizeof path, e->ask_path, "/", name) && plat_is_folder(path);
}

void ed_ask_new_project(Editor *e) {
    ui_unfocus();
    e->ask = ASK_NEW;
    e->ask_kind = 0;
    e->ask_focus = true;
    e->ask_error[0] = 0;
    ed_copy(e->ask_path, sizeof e->ask_path, e->projects_folder);
    ed_copy(e->ask_name, sizeof e->ask_name, "My game");
    for (int i = 2; i < 100 && name_taken(e, e->ask_name); i++) snprintf(e->ask_name, sizeof e->ask_name, "My game %d", i);
}

static void desk_picture(Rect r) {                         // a sheet with a stamp, under a lens
    ui_fill(r, UI_RGB(0x2B3A35), 6);
    Rect sheet = {r.x + r.w * 0.5f - 34, r.y + 12, 52, 62};
    ui_shadow(sheet, 8);
    ui_fill(sheet, UI_RGB(0xE6DDC6), 2);
    for (int i = 0; i < 6; i++) ui_fill((Rect){sheet.x + 7, sheet.y + 8 + (float)i * 6, i % 3 == 2 ? 22 : 37, 2}, UI_RGB(0xA89E86), 1);
    ui_frame((Rect){sheet.x + 14, sheet.y + 44, 32, 12}, UI_RGB(0xB02620), 2, 2);
    ui_fill((Rect){sheet.x + 19, sheet.y + 49, 22, 2}, UI_RGB(0xB02620), 1);
    Rect lens = {sheet.x + 34, sheet.y + 4, 38, 38};
    ui_fill(lens, UI_RGB(0xF2EAD6), 19);
    for (int i = 0; i < 2; i++) ui_fill((Rect){lens.x + 9, lens.y + 12 + (float)i * 9, i ? 14 : 20, 4}, UI_RGB(0x6A624F), 2);
    ui_frame(lens, UI_ACCENT, 19, 4);
}
static void empty_picture(Rect r) {
    ui_fill(r, UI_RGB(0x16181C), 6);
    static const struct { float x, w; uint32_t color; } LINES[] = {
        {0, 46, UI_RGB(0xE0A458)}, {12, 30, UI_RGB(0x9CC7E8)}, {12, 54, UI_RGB(0x8CC98F)}, {0, 20, UI_RGB(0xE0A458)}, {0, 0, 0}, {0, 38, UI_RGB(0xE0A458)}, {0, 20, UI_RGB(0xE0A458)}};
    for (size_t i = 0; i < sizeof LINES / sizeof *LINES; i++) ui_fill((Rect){r.x + r.w * 0.5f - 40 + LINES[i].x, r.y + 15 + (float)i * 9, LINES[i].w, 4}, LINES[i].color, 2);
}

void ed_new_dialog(Editor *e) {
    Rect r;
    if (!ui_dialog("New project", 560, 442, &r)) return;
    if (ui_key(UK_UP, 0) || ui_key(UK_DOWN, 0)) e->ask_kind = (e->ask_kind + 1) % TEMPLATE_COUNT;
    if (ui_key('o', UI_CTRL)) e->folder_for = FOLDER_NEW, plat_ask_folder();
    Rect cards = ui_cut_top(&r, 158), buttons = ui_cut_bottom(&r, 32);
    const float w = (cards.w - 12) / TEMPLATE_COUNT;
    for (uint32_t i = 0; i < TEMPLATE_COUNT; i++) {
        Rect card = {cards.x + (float)i * (w + 12), cards.y, w, cards.h}, picture = {card.x + 6, card.y + 6, w - 12, 86};
        UiMouse m = ui_mouse(ui_id(ED_TEMPLATES[i][0]), card);
        if (m.pressed) e->ask_kind = i, e->ask_focus = true;
        if (m.over) ui_set_cursor(UI_CURSOR_HAND);
        ui_fill(card, m.over ? UI_HOVER : UI_RAISED, 8);
        if (i == 0) desk_picture(picture);
        else empty_picture(picture);
        ui_text_font((Rect){card.x + 12, card.y + 97, w - 24, 20}, FONT_BOLD, 14, ED_TEMPLATES[i][1], UI_TEXT, UI_LEFT);
        const TextRun *run = text_layout(ED_TEMPLATES[i][2], 12, w - 24);
        if (run) text_draw(ui_list(), run, card.x + 12, card.y + 117, UI_DIM, ui_xform(), ui_clip_index(), TEXT_AUTO);
        if (e->ask_kind == i) ui_frame(card, UI_ACCENT, 8, 2);
    }
    ui_cut_top(&r, 16);
    ui_text_font(ui_cut_top(&r, 20), FONT_TEXT, 12, "Name", UI_DIM, UI_LEFT);
    if (e->ask_focus) ui_focus("name");
    e->ask_focus = false;
    if (ui_field(ui_cut_top(&r, 30), "name", e->ask_name, sizeof e->ask_name, "Name of the game") == UI_CHANGED) e->ask_error[0] = 0;
    ui_cut_top(&r, 10);
    ui_text_font(ui_cut_top(&r, 20), FONT_TEXT, 12, "In the folder", UI_DIM, UI_LEFT);
    Rect line = ui_cut_top(&r, 30);
    if (ui_button(ui_cut_right(&line, 96), "Choose")) e->folder_for = FOLDER_NEW, plat_ask_folder();
    ui_tip(ui_id("Choose"), (Rect){line.x + line.w, line.y, 96, 30}, "Another folder (Ctrl+O)");
    ui_cut_right(&line, 8);
    ui_field(line, "folder", e->ask_path, sizeof e->ask_path, "Where new projects go");
    ui_cut_top(&r, 6);
    if (e->ask_error[0]) ui_text_font(ui_cut_top(&r, 18), FONT_TEXT, 12, e->ask_error, UI_RED, UI_LEFT);

    bool yes = ui_button_main(ui_cut_right(&buttons, 110), "Create") || ed_pressed(e, UK_ENTER);
    ui_cut_right(&buttons, 8);
    bool no = ui_button(ui_cut_right(&buttons, 92), "Cancel") || ed_pressed(e, UK_ESCAPE);
    if (no) e->ask = ASK_NOTHING, e->focus_code = true;
    else if (yes) {
        // The project that is open may have unsaved work, and that question comes first. Then this one is made and opened.
        char name[NAME_BYTES], parent[ED_PATH];
        ed_copy(name, sizeof name, e->ask_name);
        ed_copy(parent, sizeof parent, e->ask_path);
        if (e->has_project && ed_unsaved(e)) snprintf(e->ask_error, sizeof e->ask_error, "Save the open project first (Ctrl+Shift+S)");
        else if (ed_new_project(e, parent, name, e->ask_kind)) e->ask = ASK_NOTHING;
        else e->ask_focus = true;
    }
    ui_popup_end();
}
