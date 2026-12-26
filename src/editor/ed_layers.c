// The left side of the Document screen: what is on the page, in the order it is drawn, and the pages as small sheets. And the menu of
// the right button, which the sheet and the list share.
#include "editor/ed.h"
#include <math.h>
#include <stdio.h>
#include <string.h>

enum { SMALL_W = 48, SMALL_MOST = 68, NUMBER = 16, BETWEEN = 10 };                      // of a small page; the line with its number; between two

// ---- what is on the page ----
static void choose_until(Editor *e, const PaperTab *t, uint32_t block) {                 // from the one that was chosen last
    const uint32_t from = t->chosen_count ? t->chosen[t->chosen_count - 1] : block;
    ed_paper_choose(e, 0, false);
    for (uint32_t i = from; i != block; i += from < block ? 1 : UINT32_MAX) ed_paper_choose(e, i, true);
    ed_paper_choose(e, block, true);
}

static void list(Editor *e, PaperView *v, PaperTab *t, Rect inside) {
    const uint32_t from = v->page_from[t->page], count = v->page_to[t->page] - from;
    const float row_h = LINE;
    if (v->show_row) {
        if (v->show_row >= from && v->show_row < from + count) ui_scroll_to("rows", (float)(v->show_row - from) * row_h, row_h);
        v->show_row = 0;
    }
    if (!count) ui_paragraph(ui_inset(inside, 12), "Nothing yet. What is drawn first stands first, and lies below the others.", UI_FAINT);
    const Rect rows = ui_scroll(inside, "rows", (float)count * row_h + row_h), seen = ui_visible();
    uint32_t before = UINT32_MAX;                          // where the dragged ones shall go
    float mark = -1;
    for (uint32_t i = 0; i < count; i++) {
        const uint32_t block = from + i;
        const Rect line = {rows.x + 4, rows.y + (float)i * row_h, rows.w - 8, row_h};
        if (line.y + row_h < seen.y || line.y > seen.y + seen.h) continue;
        const char *icon;
        uint32_t color;
        char name[SCRIPT_NAME_MAX + 40];
        const bool chosen = ed_paper_chosen(t, block), fits = ed_paper_fits(v, block);
        ed_paper_look(v, block, &icon, &color);
        ed_paper_name(v, block, name, sizeof name);
        ui_push_number(i);
        const UiRow hit = ui_row(line, "row", 0, icon, fits ? color : UI_RED, name, chosen, -2);
        ui_note(name, line);
        if (!fits) ui_tip(ui_id("row"), line, v->kinds[block] == DOC_FIELD ? "Its example does not fit" : "This text does not fit on the paper");
        ui_pop();
        if (v->dragged) {
            bool over = false;
            const bool lower = e->ui.y > line.y + row_h * 0.5f, dropped = ui_drop(line, DRAG_ITEM, &over) != NULL;
            if (over) mark = line.y + (lower ? row_h : 0);
            if (dropped) before = block + lower;
        } else if (hit.dragged) {
            if (!chosen) ed_paper_choose(e, block, false);
            v->dragged = block;
            ui_drag(DRAG_ITEM, t->chosen_count > 1 ? "several things" : name, icon);
        }
        if (hit.right) {
            if (!chosen) ed_paper_choose(e, block, false);
            v->menu_wanted = true;
        }
        if (hit.twice && !ui_mods()) ed_type_in_place(e, block, false);
        else if (hit.clicked && !ui_mods() && chosen && t->chosen_count > 1) v->row_press = block;          // it may be a drag of all of them
        else if (hit.clicked && ui_mods() & UI_SHIFT) choose_until(e, t, block);
        else if (hit.clicked) ed_paper_choose(e, block, (ui_mods() & UI_CTRL) != 0);
    }
    if (v->dragged) {                                      // the free place below the last one
        bool over = false;
        const Rect rest = {rows.x + 4, rows.y + (float)count * row_h, rows.w - 8, fmaxf(seen.y + seen.h - rows.y - (float)count * row_h, row_h)};
        if (ui_drop(rest, DRAG_ITEM, &over)) before = from + count;
        if (over) mark = rest.y;
    }
    if (mark >= 0) ui_fill((Rect){rows.x + 6, mark - 1, rows.w - 12, 2}, UI_ACCENT, 1);
    ui_scroll_end();
    const UiMouse free = ui_mouse(ui_id("below"), inside);
    if (free.right && !v->menu_wanted) v->menu_wanted = true;
    if (free.clicked) ed_paper_choose(e, 0, false);
    if (before != UINT32_MAX) ed_paper_order(e, before);
    if (!ui_held(1)) {
        if (v->row_press && !v->dragged) ed_paper_choose(e, v->row_press, false);
        v->dragged = v->row_press = 0;
    }
}

// ---- pages ----
static uint32_t ink(uint32_t rgba) { return __builtin_bswap32(rgba); }           // of a document: 0xRRGGBBAA
static void small_page(const PaperView *v, uint32_t page, Rect r) {              // only so much that one knows which one it is
    const float s = r.w / (float)v->parts[0].size[0];
    const uint32_t head = v->page_head[page];
    ui_fill(r, head && v->given[head] & ed_doc_given(DOC_PAGE, "color") ? ink(v->parts[head].color) : ink(v->parts[0].color), 2);
    ui_clip(r);
    uint32_t drawn = 0;
    for (uint32_t i = v->page_from[page]; i < v->page_to[page] && drawn < 80; i++, drawn++) {
        const DocPart *p = &v->parts[i];
        const float x = r.x + (float)p->at[0] * s, y = r.y + (float)p->at[1] * s;
        switch (v->kinds[i]) {
        case DOC_BOX: ui_fill((Rect){x, y, (float)p->size[0] * s, (float)p->size[1] * s}, ink(p->color), 0); break;
        case DOC_PICTURE: ui_fill((Rect){x, y, (float)p->size[0] * s, (float)p->size[1] * s}, UI_RGBA(0x5A, 0x60, 0x6A, 170), 0); break;
        case DOC_REGION: ui_frame((Rect){x, y, (float)p->size[0] * s, (float)p->size[1] * s}, UI_RGBA(0x3F, 0x90, 0x48, 150), 0, 1); break;
        case DOC_LINE: ui_line(x, y, r.x + (float)p->to[0] * s, r.y + (float)p->to[1] * s, fmaxf((float)p->width * s, 0.7f), ink(p->color)); break;
        case DOC_TEXT: case DOC_FIELD: {
            const float letters = (float)p->letters, room = p->width ? (float)p->width : (float)v->parts[0].size[0];
            const float wide = fminf((float)(strlen(p->text) < 3 ? 3 : strlen(p->text)) * letters * 0.5f, room);
            const float left = p->width ? ((float)p->width - wide) * 0.5f * (float)p->align : -wide * 0.5f * (float)p->align;
            ui_fill((Rect){x + left * s, y + letters * 0.35f * s, wide * s, fmaxf(letters * 0.55f * s, 1)}, ui_fade(ink(p->color), 0.65f), 0);
            break;
        }
        case DOC_PAPER: case DOC_PAGE: case DOC_BLOCKS: break;
        }
    }
    ui_unclip();
    ui_frame(r, UI_RGBA(0, 0, 0, 60), 2, 1);
}

static float page_high(const PaperView *v) { return fminf(fmaxf(roundf(SMALL_W * (float)v->parts[0].size[1] / (float)v->parts[0].size[0]), 20), SMALL_MOST); }
static uint32_t pages_across(float w) { return (uint32_t)fmaxf(floorf((w - 2 * EDGE + BETWEEN) / (SMALL_W + BETWEEN)), 1); }

static void pages(Editor *e, PaperView *v, PaperTab *t, Rect inside) {
    const float high = page_high(v), cell = high + NUMBER + 6;
    const uint32_t across = pages_across(inside.w), lines = (v->page_count + across - 1) / across;
    const Rect rows = ui_scroll(inside, "pages", (float)lines * cell + 4);
    uint32_t show = UINT32_MAX, moved = UINT32_MAX, before = 0;
    const float real = roundf(high * (float)v->parts[0].size[0] / (float)v->parts[0].size[1]), wide = fminf(real, SMALL_W);
    for (uint32_t i = 0; i < v->page_count; i++) {
        const Rect all = {rows.x + EDGE + (float)(i % across) * (SMALL_W + BETWEEN), rows.y + 4 + (float)(i / across) * cell, SMALL_W, cell - 4};
        const Rect r = {roundf(all.x + (SMALL_W - wide) * 0.5f), all.y, wide, high};
        char name[24];
        ed_text(name, sizeof name, "Page %u", i + 1);
        ui_push_number(i);
        const UiMouse m = ui_mouse(ui_id("page"), all);
        ui_pop();
        ui_note(name, all);
        const bool front = i == t->page;
        if (front || m.over) ui_frame(ui_inset(r, -3), front ? UI_ACCENT : UI_HOVER, 4, 2);
        small_page(v, i, r);
        ed_text(name, sizeof name, "%u", i + 1);
        ui_text_font((Rect){all.x, r.y + high + 2, SMALL_W, NUMBER}, FONT_TEXT, 11, name, front ? UI_ACCENT : UI_FAINT, UI_CENTRE);
        if (v->page_dragged) {
            bool over = false;
            const bool behind = e->ui.x > all.x + SMALL_W * 0.5f, dropped = ui_drop((Rect){all.x - BETWEEN * 0.5f, all.y, SMALL_W + BETWEEN, all.h}, DRAG_PAGE, &over) != NULL;
            if (over) ui_fill((Rect){behind ? all.x + SMALL_W + BETWEEN * 0.5f - 1 : all.x - BETWEEN * 0.5f - 1, all.y, 2, high}, UI_ACCENT, 1);
            if (dropped) moved = v->page_dragged - 1, before = i + behind;
        } else if (m.held && fabsf(e->ui.x - v->last_x) + fabsf(e->ui.y - v->last_y) > 5 && v->page_count > 1) {
            char what[24];
            ed_text(what, sizeof what, "Page %u", i + 1);
            v->page_dragged = i + 1;
            ui_drag(DRAG_PAGE, what, ICON_BOOK_OPEN);
        }
        if (m.pressed) show = i, v->last_x = e->ui.x, v->last_y = e->ui.y;
        if (m.right) show = i, v->page_menu = true;
    }
    ui_scroll_end();
    if (show != UINT32_MAX) {                              // and its own heading is what the inspector shows
        ed_paper_page(e, show);
        ed_paper_choose(e, v->page_head[show], false);
    }
    if (moved != UINT32_MAX) ed_page_move(e, moved, before);
    if (!ui_held(1)) v->page_dragged = 0;
}

void ed_layers_dock(Editor *e, Rect r) {
    char title[40] = "ON THE PAPER";
    const Tab *tab = ed_tab(e);
    PaperView *v = tab && ed_as_sheet(tab) ? ed_paper(e) : NULL;
    if (!v) {
        ed_panel(r, title);
        return;
    }
    PaperTab *t = ed_paper_open(e);
    ui_push("layers", 6);
    const uint32_t across = pages_across(r.w);
    const float wanted = HEAD + 8 + (float)((v->page_count + across - 1) / across) * (page_high(v) + NUMBER + 6);
    Rect below = ui_cut_bottom(&r, fminf(wanted, roundf(r.h * 0.45f)));
    ui_cut_bottom(&r, GAP);
    const uint32_t count = v->page_to[t->page] - v->page_from[t->page];
    if (count && v->page_count > 1) ed_text(title, sizeof title, "ON PAGE %u  %u", t->page + 1, count);
    else if (count) ed_text(title, sizeof title, "ON THE PAPER  %u", count);
    list(e, v, t, ed_panel(r, title));
    v = ed_paper(e);                                       // a drop may have changed the text
    if (v) {
        const Rect inside = ed_panel(below, "PAGES"), add = {below.x + below.w - 32, below.y + 3, 26, 26};
        if (ed_tool(add, ICON_PLUS, "Add a page behind this one", false, v->page_count < DOC_PAGES)) ed_page_add(e);
        else pages(e, v, t, inside);
    }
    ui_pop();
}

// ---- the menus ----
static const char *const ALIGN_TIPS[LINE_UP_COUNT] = {"Left edges in line", "Middles in line, one below the other", "Right edges in line", "Upper edges in line", "Middles in line, side by side", "Lower edges in line",
                                                      "The same room between them, across", "The same room between them, down"};
static void align_icon(Rect r, LineUp how, uint32_t color) {                     // a rule and two bars, or three bars
    const float x = roundf(r.x + r.w * 0.5f) - 7, y = roundf(r.y + r.h * 0.5f) - 7;
    const bool down = how == SPREAD_DOWN || (how >= LINE_UP_TOP && how <= LINE_UP_BOTTOM);       // how the places are counted
    const int side = how % 3;
    if (how >= SPREAD_ACROSS) {
        for (int i = 0; i < 3; i++) ui_fill(down ? (Rect){x + 2, y + (float)i * 5.5f, 10, 3} : (Rect){x + (float)i * 5.5f, y + 2, 3, 10}, color, 0.5f);
        return;
    }
    const float at = side == 0 ? 0.5f : side == 1 ? 7 : 13.5f;
    if (down) ui_line(x, y + at, x + 14, y + at, 1, color);
    else ui_line(x + at, y, x + at, y + 14, 1, color);
    for (int i = 0; i < 2; i++) {
        const float length = i ? 6 : 10, from = side == 0 ? 2 : side == 1 ? 7 - length * 0.5f : 12 - length, across = i ? 8.5f : 2.5f;
        ui_fill(down ? (Rect){x + across, y + from, 3, length} : (Rect){x + from, y + across, length, 3}, color, 0.5f);
    }
}
void ed_align_bar(Editor *e, Rect r) {                     // eight in a row, for the menu and the inspector
    const PaperTab *t = ed_paper_open(e);
    const float wide = floorf(fminf(r.w / LINE_UP_COUNT, 30));
    for (int i = 0; i < LINE_UP_COUNT; i++) {
        const Rect one = ui_cut_left(&r, wide);
        const bool on = i < SPREAD_ACROSS ? t->chosen_count > 0 : t->chosen_count > 2;
        const UiId id = ui_id(ALIGN_TIPS[i]);
        const UiMouse m = ui_mouse(id, one);
        ui_note(ALIGN_TIPS[i], one);
        ui_tip(id, one, ALIGN_TIPS[i]);
        if (on && m.over) ui_fill(ui_inset(one, 1), UI_HOVER, 4);
        align_icon(one, (LineUp)i, !on ? UI_RGB(0x44474D) : m.over ? UI_TEXT : UI_DIM);
        if (on && m.clicked) ed_paper_line_up(e, (LineUp)i);
    }
}

void ed_layers_menu(Editor *e) {
    PaperView *v = &e->paper;
    if (v->menu_wanted) ui_open("paper menu", e->ui.x, e->ui.y);
    if (v->page_menu) ui_open("page menu", e->ui.x, e->ui.y);
    v->menu_wanted = v->page_menu = false;
    const PaperTab *t = ed_paper_open(e);
    Rect menu;
    if (ui_is_open("paper menu") && ui_popup("paper menu", 260, 11 * UI_ROW + 4 * 9 + 14, &menu)) {
        const bool some = t->chosen_count && v->kinds[t->chosen[0]] != DOC_PAGE, one = some && t->chosen_count == 1;
        const DocBlockKind kind = one ? v->kinds[t->chosen[0]] : DOC_BLOCKS;
        const char *typed = kind == DOC_FIELD ? "Type its example" : kind == DOC_REGION || kind == DOC_PICTURE ? "Type its name" : "Type its text";
        if (ui_item(&menu, ICON_PENCIL, typed, "Enter", one && kind != DOC_BOX && kind != DOC_LINE)) ed_type_in_place(e, t->chosen[0], false);
        ui_item_line(&menu);
        if (ui_item(&menu, ICON_COPY, "Copy", "Ctrl+C", some)) ed_paper_copy(e, false);
        if (ui_item(&menu, ICON_SQUARE, "Cut", "Ctrl+X", some)) ed_paper_copy(e, true);
        if (ui_item(&menu, ICON_DOWNLOAD, "Paste", "Ctrl+V", true)) ed_paper_paste(e, NULL);
        if (ui_item(&menu, ICON_LAYERS, "Duplicate", "Ctrl+D", some)) ed_paper_double(e);
        ui_item_line(&menu);
        if (ui_item(&menu, ICON_ARROW_UP, "In front of all others", "", some)) ed_paper_layer(e, 2);
        if (ui_item(&menu, ICON_CHEVRON_UP, "One nearer", "Ctrl+PageUp", some)) ed_paper_layer(e, 1);
        if (ui_item(&menu, ICON_CHEVRON_DOWN, "One farther away", "Ctrl+PageDown", some)) ed_paper_layer(e, -1);
        if (ui_item(&menu, ICON_ARROW_DOWN, "Behind all others", "", some)) ed_paper_layer(e, -2);
        ui_item_line(&menu);
        if (some) ed_align_bar(e, ui_cut_top(&menu, UI_ROW));
        else ui_text(ui_cut_top(&menu, UI_ROW), "  Nothing is chosen", UI_FAINT, UI_LEFT);
        ui_item_line(&menu);
        if (ui_item(&menu, ICON_TRASH_2, "Delete", "Del", some)) ed_paper_delete(e);
        ui_popup_end();
    }
    if (ui_is_open("page menu") && ui_popup("page menu", 220, 5 * UI_ROW + 9 + 10, &menu)) {
        const uint32_t page = t->page;
        const bool room = v->page_count < DOC_PAGES;
        if (ui_item(&menu, ICON_PLUS, "Add a page", "", room)) ed_page_add(e);
        if (ui_item(&menu, ICON_COPY, "Copy this page", "", room)) ed_page_copy(e, page);
        if (ui_item(&menu, ICON_CHEVRON_LEFT, "One to the front", "", page > 0)) ed_page_move(e, page, page - 1);
        if (ui_item(&menu, ICON_CHEVRON_RIGHT, "One to the back", "", page + 1 < v->page_count)) ed_page_move(e, page, page + 2);
        ui_item_line(&menu);
        if (ui_item(&menu, ICON_TRASH_2, "Remove this page", "", v->page_count > 1)) ed_page_remove(e, page);
        ui_popup_end();
    }
}
