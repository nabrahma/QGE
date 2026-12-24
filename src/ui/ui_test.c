#include "base/test.h"
#include "ui/icons.h"
#include "ui/ui.h"
#include <math.h>

// ---- a robot at the mouse and the keyboard ----
static DrawList list;
static UiEvent events[32];
static UiInput input;
static char clipboard[4096];
static void copy(const char *text) { snprintf(clipboard, sizeof clipboard, "%s", text); }
static const char *paste(void) { return clipboard; }

static void *load(const char *name, size_t *bytes) {
    char path[512];
    snprintf(path, sizeof path, "%s/assets/fonts/%s.blob", QGE_BUILD, name);
    FILE *f = fopen(path, "rb");
    if (!f) { printf("cannot open %s\n", path); return NULL; }
    fseek(f, 0, SEEK_END);
    *bytes = (size_t)ftell(f);
    rewind(f);
    void *data = malloc(*bytes);
    if (!data || fread(data, 1, *bytes, f) != *bytes) *bytes = 0;
    fclose(f);
    return data;
}

static bool begin(void) {
    static _Alignas(16) uint8_t memory[TEXT_ARENA_BYTES_FONTS], lists[24 << 20];
    static TextFont fonts[TEXT_MAX_FONTS];
    static const char *const NAMES[TEXT_MAX_FONTS] = {"noto-sans", "jetbrains-mono", "noto-sans-semibold", "lucide"};
    for (int i = 0; i < TEXT_MAX_FONTS; i++)
        if (!fonts[i].blob) fonts[i].blob = load(NAMES[i], &fonts[i].bytes);
    Arena text = arena_make(memory, sizeof memory), a = arena_make(lists, sizeof lists);
    bool ok = text_init_fonts(&text, fonts, TEXT_MAX_FONTS) && draw_list_init(&list, &a, 65536, 64, 4096);
    CHECK(ok);
    ui_start(copy, paste);
    input = (UiInput){.events = events, .w = 1200, .h = 800, .scale = 1, .seconds = 0.016f, .x = 5, .y = 795};
    clipboard[0] = 0;
    return ok;
}

typedef void Page(void);
static void frame(Page *page) {
    draw_list_clear(&list);
    text_make_room();
    ui_begin(&list, &input);
    page();
    ui_end();
    CHECK_EQ(list.refused, 0);
    input.count = 0;
}
static UiEvent *event(uint8_t kind) {
    UiEvent *e = &events[input.count++];
    *e = (UiEvent){.kind = kind, .x = input.x, .y = input.y};
    return e;
}
static void move(Page *page, float x, float y) { input.x = x, input.y = y; frame(page); }
static void down(Page *page, uint8_t button, uint8_t clicks) { UiEvent *e = event(UI_BUTTON); e->button = button, e->clicks = clicks; frame(page); }
static void up(Page *page, uint8_t button) { event(UI_BUTTON_UP)->button = button; frame(page); }
static void click(Page *page, float x, float y) { move(page, x, y); down(page, 1, 1); up(page, 1); }
static void press(Page *page, uint16_t key, uint8_t mods) { UiEvent *e = event(UI_KEY); e->key = key, e->mods = mods; frame(page); }
static void type(Page *page, const char *text) {                          // as the system reports it: one character at a time
    for (; *text; text++) {
        char one[2] = {*text, 0};
        if (*text == '\n') { press(page, UK_ENTER, 0); continue; }
        event(UI_TYPED)->text = one;
        frame(page);
    }
}

// ---- buttons, fields, menus ----
static int clicks, menu_clicks, below_clicks;
static bool checked, dialog_open;
static uint32_t choice;
static float number = 10, slider = 0.5f, colour[3] = {1, 0, 0}, split = 300;
static char name[32] = "old", other[32] = "";
static UiEdit name_result, last_name_result;
static bool steady;
static const char *dropped;
static char dropped_text[64];

static void page_widgets(void) {
    static const char *const OPTIONS[] = {"one", "two", "three"};
    if (ui_button((Rect){10, 10, 100, 26}, "Press")) clicks++;
    if (ui_button((Rect){200, 100, 100, 26}, "Below")) below_clicks++;
    ui_check((Rect){10, 40, 100, 26}, "Check", &checked);
    ui_choice((Rect){10, 70, 100, 26}, "choice", OPTIONS, 3, &choice);
    ui_number((Rect){10, 170, 100, 26}, "number", "X", UI_RED, &number, 0.5f, 0, 100, &steady);
    ui_slider((Rect){10, 200, 112, 26}, "slider", &slider, 0, 1);
    name_result = ui_field((Rect){10, 230, 200, 26}, "name", name, sizeof name, NULL);
    if (name_result) last_name_result = name_result;
    ui_field((Rect){10, 260, 200, 26}, "other", other, sizeof other, "hint");
    ui_colour((Rect){10, 290, 60, 26}, "colour", colour, NULL);
    ui_splitter((Rect){split - 3, 400, 6, 200}, "split", true, &split, 1, 200, 500);
    if (ui_row((Rect){600, 10, 200, 24}, "thing", 0, ICON_BOX, UI_DIM, "Thing", false, -1).dragged) ui_drag(7, "assets/models/hero.glb", ICON_BOX);
    const char *what = ui_drop((Rect){600, 300, 200, 200}, 7, NULL);
    if (what) snprintf(dropped_text, sizeof dropped_text, "%s", what), dropped = dropped_text;
    if (ui_button((Rect){300, 10, 80, 26}, "Menu")) ui_open("menu", 300, 36);
    Rect r;
    if (ui_popup("menu", 200, 100, &r)) {
        if (ui_item(&r, ICON_SAVE, "Save", "Ctrl+S", true)) menu_clicks++;
        ui_item_line(&r);
        if (ui_item(&r, NULL, "Never", "", false)) menu_clicks += 100;
        ui_popup_end();
    }
    if (dialog_open && ui_dialog("Question", 400, 200, &r)) {
        if (ui_button(ui_cut_bottom(&r, 26), "Close")) dialog_open = false, ui_close();
        ui_popup_end();
    }
}

TEST(ui_buttons_and_menus) {
    if (!begin()) return;
    clicks = menu_clicks = below_clicks = 0, checked = dialog_open = false, choice = 0;
    click(page_widgets, 50, 20);
    CHECK_EQ(clicks, 1);
    move(page_widgets, 50, 20);
    down(page_widgets, 1, 1);
    move(page_widgets, 500, 600);                                         // let go somewhere else: no click
    up(page_widgets, 1);
    CHECK_EQ(clicks, 1);
    event(UI_BUTTON)->button = 1;                                         // down and up between two frames
    input.x = 50, input.y = 20;
    event(UI_BUTTON_UP)->button = 1;
    frame(page_widgets);
    CHECK_EQ(clicks, 2);
    click(page_widgets, 50, 50);
    CHECK(checked);

    click(page_widgets, 50, 80);                                          // a list of choices, on top of the button "Below"
    frame(page_widgets);
    click(page_widgets, 50, 70 + 28 + 5 + 24 + 12);                       // the second line
    CHECK_EQ(choice, 1);
    CHECK(!ui_wants_keys());

    click(page_widgets, 340, 20);
    frame(page_widgets);
    CHECK(ui_wants_keys());
    click(page_widgets, 340, 36 + 5 + 26 + 9 + 13);                       // a line that is switched off
    CHECK_EQ(menu_clicks, 0);
    click(page_widgets, 340, 36 + 5 + 13);
    CHECK_EQ(menu_clicks, 1);
    CHECK(!ui_wants_keys());

    click(page_widgets, 340, 20);                                         // a click beside it closes it
    click(page_widgets, 900, 700);
    CHECK(!ui_wants_keys());
    click(page_widgets, 340, 20);                                         // and so does its own button
    CHECK(ui_wants_keys());
    click(page_widgets, 340, 20);
    CHECK(!ui_wants_keys());
    click(page_widgets, 340, 20);
    press(page_widgets, UK_ESCAPE, 0);
    CHECK(!ui_wants_keys());

    dialog_open = true;                                                   // nothing below a dialog can be reached
    frame(page_widgets);
    click(page_widgets, 50, 20);
    CHECK_EQ(clicks, 2);
    click(page_widgets, 600, 800 / 2 + 100 - 20 - 13);
    CHECK(!dialog_open);
    click(page_widgets, 50, 20);
    CHECK_EQ(clicks, 3);
}

TEST(ui_fields_and_numbers) {
    if (!begin()) return;
    snprintf(name, sizeof name, "old");
    other[0] = 0;
    number = 10, slider = 0.5f, split = 300, last_name_result = UI_SAME;
    click(page_widgets, 100, 243);
    CHECK(ui_wants_text());
    press(page_widgets, 'a', UI_CTRL);
    type(page_widgets, "New name");
    CHECK(strcmp(name, "New name") == 0 && last_name_result == UI_CHANGED);
    press(page_widgets, UK_BACKSPACE, UI_CTRL);
    CHECK(strcmp(name, "New ") == 0);
    press(page_widgets, UK_HOME, 0);
    press(page_widgets, UK_DELETE, 0);
    CHECK(strcmp(name, "ew ") == 0);
    press(page_widgets, UK_ESCAPE, 0);                                    // back to what it was
    CHECK(strcmp(name, "old") == 0 && last_name_result == UI_GIVEN_UP && !ui_wants_text());

    click(page_widgets, 100, 243);
    press(page_widgets, UK_END, UI_SHIFT);
    press(page_widgets, 'a', UI_CTRL);
    press(page_widgets, 'x', UI_CTRL);
    CHECK(name[0] == 0 && strcmp(clipboard, "old") == 0);
    press(page_widgets, 'v', UI_CTRL);
    press(page_widgets, 'v', UI_CTRL);
    CHECK(strcmp(name, "oldold") == 0);
    type(page_widgets, "1234567890123456789012345678901234567890");       // stops when it is full
    CHECK_EQ(strlen(name), sizeof name - 1);
    last_name_result = UI_SAME;
    press(page_widgets, UK_TAB, 0);                                       // to the next field; this one is done
    type(page_widgets, "x");
    CHECK(strcmp(other, "x") == 0 && last_name_result == UI_DONE);
    press(page_widgets, UK_TAB, UI_SHIFT);
    frame(page_widgets);
    CHECK_EQ(strlen(name), sizeof name - 1);
    press(page_widgets, 'a', UI_CTRL);
    type(page_widgets, "a\n");
    CHECK(strcmp(name, "a") == 0 && last_name_result == UI_DONE && !ui_wants_text());

    move(page_widgets, 60, 183);                                          // a number is dragged...
    down(page_widgets, 1, 1);
    for (int i = 1; i <= 8; i++) move(page_widgets, 60 + (float)i * 5, 183);
    CHECK(steady);
    up(page_widgets, 1);
    CHECK_EQ((int)(number * 10), 150);                                    // 40 units, 4 for a step of 0.5
    move(page_widgets, 60, 183);
    down(page_widgets, 1, 1);
    input.mods = UI_SHIFT;                                                // held without an event of its own: a tenth as fast
    for (int i = 1; i <= 8; i++) move(page_widgets, 60 + (float)i * 10, 183);
    input.mods = 0;
    up(page_widgets, 1);
    CHECK_EQ((int)(number * 10), 160);
    click(page_widgets, 60, 183);                                         // ...or typed
    frame(page_widgets);
    CHECK(ui_wants_text());
    press(page_widgets, 'a', UI_CTRL);
    type(page_widgets, "2.25\n");
    CHECK_EQ((int)(number * 100), 225);
    click(page_widgets, 60, 183);
    frame(page_widgets);
    press(page_widgets, 'a', UI_CTRL);
    type(page_widgets, "nonsense\n");
    CHECK_EQ((int)(number * 100), 225);
    click(page_widgets, 60, 183);
    frame(page_widgets);
    press(page_widgets, 'a', UI_CTRL);
    type(page_widgets, "1000\n");
    CHECK_EQ((int)number, 100);

    move(page_widgets, 16, 213);
    down(page_widgets, 1, 1);
    CHECK(slider == 0);
    move(page_widgets, 500, 213);
    CHECK(slider == 1);
    up(page_widgets, 1);
    move(page_widgets, 300, 500);
    CHECK_EQ(ui_cursor(), UI_CURSOR_SIZE_X);
    down(page_widgets, 1, 1);
    move(page_widgets, 340, 500);
    move(page_widgets, 900, 500);
    CHECK_EQ((int)split, 500);
    up(page_widgets, 1);

    click(page_widgets, 30, 300);                                         // the colour: blue is two thirds along the hues
    frame(page_widgets);
    click(page_widgets, 10 + 5 + 210 * 0.667f, 318 + 5 + 156 + 8);
    CHECK(colour[2] > 0.95f && colour[0] < 0.05f);

    dropped = NULL;
    move(page_widgets, 700, 20);
    down(page_widgets, 1, 1);
    move(page_widgets, 700, 100);
    move(page_widgets, 700, 400);
    up(page_widgets, 1);
    CHECK(dropped && strcmp(dropped, "assets/models/hero.glb") == 0);
}

// ---- lists of settings ----
static uint32_t rgba, way;
static int taken, pick_now, hex_changes;
static float mixed_number, light[3];
static bool hex_steady, on, light_steady;
static UiShown shown;
static UiPick items[300];
static char item_names[300][16];
static uint32_t item_count;
static Rect pick_seen;

static void page_settings(void) {
    static const char *const OPTIONS[] = {"none", "circle", "box"};
    ui_show_as(shown);
    if (ui_number((Rect){10, 10, 100, 26}, "mixed", "", 0, &mixed_number, 1, 0, 100, NULL)) hex_changes += 100;
    if (ui_check((Rect){10, 40, 100, 26}, "on", &on)) hex_changes += 1000;
    if (ui_choice((Rect){10, 70, 100, 26}, "way", OPTIONS, 3, &way)) hex_changes += 10000;
    if (ui_colour_hex((Rect){10, 100, 150, 26}, "tint", &rgba, &hex_steady)) hex_changes++;
    ui_colour((Rect){10, 130, 30, 26}, "light", light, &light_steady);
    const Rect r = {400, 10, 160, 26};
    if (ui_pick(r, "model", ICON_BOX, UI_DIM, pick_now >= 0 ? items[pick_now].name : "", "none")) {
        const int got = ui_pick_list(r, "model", items, item_count, pick_now, 36);
        if (got >= 0) taken = pick_now = got;
        for (uint32_t i = 0; i < item_count; i++)
            if (items[i].seen.w > 0) pick_seen = items[i].seen;
    }
    ui_show_as(UI_GIVEN);
}
static bool begin_settings(void) {
    if (!begin()) return false;
    rgba = 0x3366CCFF, way = 1, taken = pick_now = -1, hex_changes = 0, mixed_number = 5, on = false, shown = UI_GIVEN;
    light[0] = 2, light[1] = 1, light[2] = 0.5f;
    item_count = 300;
    for (int i = 0; i < 300; i++) {
        snprintf(item_names[i], sizeof item_names[i], i == 7 ? "Imp" : "crate %d", i);
        items[i] = (UiPick){.name = item_names[i], .icon = ICON_BOX, .color = UI_DIM};
    }
    frame(page_settings);
    return true;
}

TEST(ui_colours_with_their_hex) {
    if (!begin_settings()) return;
    static const struct { const char *typed; uint32_t is; } TYPED[] = {
        {"#ff8800", 0xFF8800FF}, {"0F0", 0x00FF00FF}, {" #12345678 ", 0x12345678}, {"#12345", 0x12345678}, {"red", 0x12345678}, {"", 0x12345678}, {"#ABCDEF", 0xABCDEFFF}};
    for (size_t i = 0; i < sizeof TYPED / sizeof *TYPED; i++) {
        click(page_settings, 100, 113);
        frame(page_settings);
        press(page_settings, 'a', UI_CTRL);
        press(page_settings, UK_BACKSPACE, 0);
        type(page_settings, TYPED[i].typed);
        press(page_settings, UK_ENTER, 0);
        CHECK_EQ(rgba, TYPED[i].is);
    }
    CHECK_EQ(hex_changes, 4);                                             // what is no colour changes nothing

    Rect box;                                                             // the mixer: a grey keeps its hue while one looks for a colour
    rgba = 0x808080FF;
    click(page_settings, 20, 113);
    frame(page_settings);
    CHECK(ui_find("hues", &box));
    move(page_settings, box.x + box.w * (240.0f / 360), box.y + 5);
    down(page_settings, 1, 1);
    CHECK(rgba == 0x808080FF && hex_steady);                              // held: more may come
    up(page_settings, 1);
    CHECK(!hex_steady);
    CHECK(ui_find("shades", &box));
    move(page_settings, box.x + box.w - 0.01f, box.y + 0.01f);
    down(page_settings, 1, 1);
    CHECK_EQ(rgba >> 8, 0x0000FF);
    move(page_settings, box.x + box.w * 0.5f, box.y);
    CHECK_EQ(rgba >> 8, 0x8080FF);
    up(page_settings, 1);
    CHECK(ui_find("alpha", &box));
    click(page_settings, box.x + box.w * 0.5f, box.y + 5);
    CHECK(rgba >> 8 == 0x8080FF && (rgba & 255) >= 126 && (rgba & 255) <= 129);
    rgba = 0xFF0000FF;                                                    // changed by somebody else, as by an undo
    frame(page_settings);
    CHECK(ui_find("R", &box));
    click(page_settings, box.x + 30, box.y + 13);
    frame(page_settings);
    press(page_settings, 'a', UI_CTRL);
    type(page_settings, "128\n");
    CHECK_EQ(rgba, 0x800000FF);
    press(page_settings, UK_ESCAPE, 0);

    click(page_settings, 20, 143);                                        // a light keeps how much brighter than white it is
    frame(page_settings);
    CHECK(ui_find("shades", &box));
    move(page_settings, box.x + box.w * 0.25f, box.y);
    down(page_settings, 1, 1);
    CHECK(light_steady && fabsf(light[0] - 2) < 0.01f && fabsf(light[2] - 1.5f) < 0.02f);
    up(page_settings, 1);
}

TEST(ui_a_choice_out_of_many) {
    if (!begin_settings()) return;
    click(page_settings, 450, 23);
    frame(page_settings);
    frame(page_settings);
    CHECK(ui_wants_text());
    CHECK(pick_seen.w == 36 && pick_seen.y > 40);                         // room for the pictures, of the visible ones only
    uint32_t places = 0;
    for (uint32_t i = 0; i < item_count; i++) places += items[i].picture.w > 0;
    CHECK(places >= 8 && places <= 10);
    type(page_settings, "iMP");
    CHECK(items[7].seen.w == 36 && items[0].picture.w == 0);
    press(page_settings, UK_ENTER, 0);
    CHECK_EQ(taken, 7);
    frame(page_settings);
    CHECK(!ui_wants_keys());

    click(page_settings, 450, 23);                                        // it opens at the one that is there, and the arrows go on from it
    frame(page_settings);
    frame(page_settings);
    press(page_settings, UK_DOWN, 0);
    press(page_settings, UK_DOWN, 0);
    press(page_settings, UK_UP, 0);
    press(page_settings, UK_ENTER, 0);
    CHECK_EQ(taken, 8);

    click(page_settings, 450, 23);
    frame(page_settings);
    CHECK(ui_wants_text());
    press(page_settings, UK_ESCAPE, 0);
    CHECK(!ui_wants_keys());                                              // at once: a window draws only when something happens, and the next key may be a shortcut
    click(page_settings, 450, 23);
    frame(page_settings);
    type(page_settings, "crate 299");
    for (int i = 0; i < 30; i++) frame(page_settings);                    // the list glides there
    Rect row;
    CHECK(ui_find("crate 299", &row));
    click(page_settings, row.x + 60, row.y + 10);
    CHECK_EQ(taken, 299);
    taken = -1;
    click(page_settings, 450, 23);
    frame(page_settings);
    type(page_settings, "nobody");
    press(page_settings, UK_ENTER, 0);
    click(page_settings, 900, 700);                                       // pressed beside it: closed, and nothing taken
    frame(page_settings);
    CHECK(taken == -1 && !ui_wants_keys());
}

TEST(ui_settings_of_several_things) {
    if (!begin_settings()) return;
    shown = UI_MIXED;
    frame(page_settings);
    CHECK_EQ(hex_changes, 0);
    click(page_settings, 60, 23);                                         // "mixed": typing the number that the first one has is a change all the same
    frame(page_settings);
    press(page_settings, UK_ENTER, 0);
    CHECK_EQ(hex_changes, 0);
    click(page_settings, 60, 23);
    frame(page_settings);
    type(page_settings, "5\n");
    CHECK(mixed_number == 5 && hex_changes == 100);
    click(page_settings, 60, 83);
    frame(page_settings);
    click(page_settings, 60, 70 + 28 + 5 + 24 + 12);
    CHECK(way == 1 && hex_changes == 10100);
    click(page_settings, 100, 113);
    frame(page_settings);
    type(page_settings, "36c\n");
    CHECK(rgba == 0x3366CCFF && hex_changes == 10101);

    // The keyboard gets everywhere: Tab goes on, Shift+Tab back, Space and the arrows change.
    shown = UI_GIVEN, hex_changes = 0;
    click(page_settings, 60, 23);
    frame(page_settings);
    press(page_settings, UK_TAB, 0);
    press(page_settings, ' ', 0);
    CHECK(on && hex_changes == 1000);
    press(page_settings, UK_TAB, 0);
    press(page_settings, UK_DOWN, 0);
    CHECK_EQ(way, 2);
    press(page_settings, UK_RIGHT, 0);
    CHECK_EQ(way, 0);
    press(page_settings, UK_TAB, UI_SHIFT);
    frame(page_settings);
    press(page_settings, UK_ENTER, 0);
    CHECK(!on);
    for (int i = 0; i < 3; i++) press(page_settings, UK_TAB, 0);          // the kind of shape, the hex, the model
    press(page_settings, UK_ENTER, 0);
    frame(page_settings);
    type(page_settings, "imp\n");
    CHECK_EQ(taken, 7);
    click(page_settings, 60, 23);
    frame(page_settings);
    press(page_settings, UK_TAB, 0);
    press(page_settings, UK_ESCAPE, 0);
    CHECK(!ui_wants_keys());

    // Esc while a number is dragged: it was not meant.
    move(page_settings, 60, 23);
    down(page_settings, 1, 1);
    for (int i = 1; i <= 8; i++) move(page_settings, 60 + (float)i * 5, 23);
    CHECK(mixed_number == 15);
    press(page_settings, UK_ESCAPE, 0);
    CHECK(mixed_number == 5);
    move(page_settings, 200, 23);
    up(page_settings, 1);
    CHECK(mixed_number == 5);
}

static float seen_y;
static int row_clicks;
static void page_scroll(void) {
    Rect all = ui_scroll((Rect){100, 100, 200, 200}, "rows", 1000);
    seen_y = all.y;
    for (uint32_t i = 0; i < 40; i++) {
        ui_push_number(i);
        if (ui_row(ui_cut_top(&all, 25), "row", 0, NULL, 0, "Row", false, -1).clicked) row_clicks = (int)i + 1;
        ui_pop();
    }
    ui_scroll_end();
}

TEST(ui_scrolling) {
    if (!begin()) return;
    row_clicks = 0;
    move(page_scroll, 150, 150);
    click(page_scroll, 150, 90);                                          // rows outside of the view cannot be clicked
    CHECK_EQ(row_clicks, 0);
    move(page_scroll, 150, 150);
    event(UI_WHEEL)->y = -2;
    for (int i = 0; i < 60; i++) frame(page_scroll);
    CHECK_EQ((int)seen_y, 100 - 112);
    event(UI_WHEEL)->y = -100;
    for (int i = 0; i < 90; i++) frame(page_scroll);
    CHECK_EQ((int)seen_y, 100 - 800);
    click(page_scroll, 150, 290);
    CHECK_EQ(row_clicks, 40);
}

// ---- text with undo ----
static TextDoc doc;
static bool new_doc(uint32_t cap) {
    static _Alignas(16) uint8_t memory[4 << 20];
    Arena a = arena_make(memory, sizeof memory);
    bool ok = doc_init(&doc, &a, cap);
    CHECK(ok);
    return ok;
}

TEST(ui_doc_random_edits_match_a_simple_reference) {
    enum { CAP = 2000, KEPT = 400 };
    static char kept[KEPT][CAP + 1];                                      // the reference: every version as a whole
    if (!new_doc(CAP)) return;
    Pcg32 r;
    pcg32_seed(&r, 5, 1);
    int now = 0, count = 1;
    kept[0][0] = 0;
    for (int i = 0; i < 10000; i++) {
        uint32_t what = pcg32_below(&r, 10);
        if (what == 0 && now > 0) {
            CHECK(doc_undo(&doc));
            now--;
        } else if (what == 1 && now + 1 < count) {
            CHECK(doc_redo(&doc));
            now++;
        } else {
            if (now + 1 == KEPT) {                                        // start again
                doc_set(&doc, "", 0);
                now = 0, count = 1;
                CHECK(!doc_undo(&doc));
            }
            char *old = kept[now], *next = kept[now + 1], add[80];
            uint32_t length = (uint32_t)strlen(old), at = pcg32_below(&r, length + 1), remove = pcg32_below(&r, 40), n = pcg32_below(&r, 80);
            if (remove > length - at) remove = length - at;
            if (length - remove + n > CAP) n = 0;
            if (!remove && !n) continue;
            for (uint32_t k = 0; k < n; k++) add[k] = "ab \n-[=]\"'{x"[pcg32_below(&r, 12)];
            memcpy(next, old, at);
            memcpy(next + at, add, n);
            strcpy(next + at + n, old + at + remove);
            doc_step(&doc);
            CHECK(doc_edit(&doc, at, remove, add, n));
            count = ++now + 1;
        }
        if (strcmp(doc.text, kept[now]) != 0) { CHECK(!"the text differs from the reference"); return; }
        uint32_t lines = 1;
        for (const char *c = doc.text; *c; c++) lines += *c == '\n';
        CHECK_EQ(doc.line_count, lines);
    }
    CHECK(!doc_edit(&doc, 0, 0, kept[0], CAP + 1) || doc.length <= CAP);
}

TEST(ui_doc_knows_when_it_was_changed) {
    if (!new_doc(4096)) return;
    CHECK(doc_set(&doc, "one\ntwo\n", 8) && !doc_changed(&doc));
    CHECK_EQ(doc.line_count, 3);
    doc_step(&doc);
    doc_edit(&doc, 0, 0, "x", 1);
    CHECK(doc_changed(&doc));
    doc_undo(&doc);
    CHECK(!doc_changed(&doc));
    doc_redo(&doc);
    doc_saved(&doc);
    CHECK(!doc_changed(&doc));
    doc_undo(&doc);
    CHECK(doc_changed(&doc));
    doc_step(&doc);
    doc_edit(&doc, 0, 0, "y", 1);                                         // the saved version can never come back now
    doc_undo(&doc);
    CHECK(doc_changed(&doc));
    char big[4000];
    memset(big, 'z', sizeof big);
    for (int i = 0; i < 40000; i++) {                                     // more steps than it can remember
        doc_step(&doc);
        CHECK(doc_edit(&doc, 0, doc.length, big, (uint32_t)(i % 100)));
    }
    int undone = 0;
    while (doc_undo(&doc)) undone++;
    CHECK(undone > 50);
    uint32_t at;
    doc_set(&doc, "Alpha beta alpha", 16);
    CHECK(doc_find(&doc, "alpha", 0, false, true, &at) && at == 0);
    CHECK(doc_find(&doc, "alpha", 1, false, true, &at) && at == 11);
    CHECK(doc_find(&doc, "alpha", 0, false, false, &at) && at == 11);
    CHECK(doc_find(&doc, "alpha", 11, true, true, &at) && at == 0);
    CHECK(!doc_find(&doc, "gamma", 0, false, true, &at));
}

// ---- the code field ----
static const CodeWord WORDS[] = {{"me.x", "number", NULL}, {"me:move", "(dx, dz)", "Moves."}, {"qge.play", "(sound)", "Plays a sound."}, {"qge.random", "(n)", NULL}};
static CodeStyle style = {.words = WORDS, .word_count = 4, .size = 14, .lua = true};
static void page_code(void) { code_view((Rect){0, 0, 800, 600}, "code", &doc, &style); }

static bool start_code(const char *text) {
    if (!begin() || !new_doc(65536)) return false;
    doc_set(&doc, text, (uint32_t)strlen(text));
    frame(page_code);
    click(page_code, 400, 300);
    return true;
}
static bool is(const char *text) {
    if (strcmp(doc.text, text) == 0) return true;
    printf("--- want\n%s\n--- got\n%s\n---\n", text, doc.text);
    return false;
}

TEST(ui_code_writes_lua) {
    if (!start_code("")) return;
    type(page_code, "function game.on_tick(state)\nif state.n > 3 then\nreturn 1");
    CHECK(is("function game.on_tick(state)\n  if state.n > 3 then\n    return 1\n  end\nend"));
    for (int i = 0; i < 100; i++) press(page_code, 'z', UI_CTRL);
    CHECK(is(""));
    for (int i = 0; i < 100; i++) press(page_code, 'y', UI_CTRL);
    CHECK(is("function game.on_tick(state)\n  if state.n > 3 then\n    return 1\n  end\nend"));

    doc_set(&doc, "", 0);
    type(page_code, "local t = {\nname = \"a\"");                         // brackets and quotes come in pairs, typing past them works
    CHECK(is("local t = {\n  name = \"a\"\n}"));
    doc_set(&doc, "", 0);
    type(page_code, "f(");
    press(page_code, UK_BACKSPACE, 0);
    CHECK(is("f"));
    doc_set(&doc, "it", 2);
    press(page_code, UK_END, 0);
    type(page_code, "'s");                                                // no pair inside a word
    CHECK(is("it's"));

    doc_set(&doc, "-- [[ no\nlocal s = [==[ then\nif x then ]==] do\n", 45);   // `then` in a text opens nothing, `do` after it does
    CHECK_EQ(doc.states[1], 0);
    CHECK_EQ(doc.states[2], 3);
    CHECK_EQ(doc.states[3], 0);
}

TEST(ui_code_completes) {
    if (!start_code("")) return;
    type(page_code, "qge.pl");
    press(page_code, UK_TAB, 0);
    CHECK(is("qge.play()"));
    type(page_code, "\"ring\")\nqge.ra");                                 // the closing bracket is there already
    press(page_code, UK_ENTER, 0);
    CHECK(is("qge.play(\"ring\")\nqge.random()"));
    doc_set(&doc, "", 0);
    type(page_code, "me:mo\n");
    CHECK(is("me:move()"));
    doc_set(&doc, "local distance = 1\n", 19);
    press(page_code, UK_END, UI_CTRL);
    type(page_code, "dist\n");                                            // words of the text itself
    CHECK(is("local distance = 1\ndistance"));
    doc_set(&doc, "", 0);
    type(page_code, "-- qge.pl\n");                                       // not in a comment
    CHECK(is("-- qge.pl\n"));
    type(page_code, "end\n");                                             // a finished word is no reason to stop Enter
    CHECK(is("-- qge.pl\nend\n"));
}

TEST(ui_code_changes_lines) {
    if (!start_code("a\n  b\n\nc")) return;
    press(page_code, 'a', UI_CTRL);
    press(page_code, UK_TAB, 0);
    CHECK(is("  a\n    b\n\n  c"));
    press(page_code, UK_TAB, UI_SHIFT);
    CHECK(is("a\n  b\n\nc"));
    press(page_code, '/', UI_CTRL);
    CHECK(is("-- a\n--   b\n\n-- c"));
    press(page_code, '/', UI_CTRL);
    CHECK(is("a\n  b\n\nc"));
    press(page_code, UK_HOME, UI_CTRL);
    press(page_code, UK_DOWN, UI_ALT);
    CHECK(is("  b\na\n\nc"));
    press(page_code, UK_UP, UI_ALT);
    CHECK(is("a\n  b\n\nc"));
    press(page_code, 'd', UI_CTRL);
    CHECK(is("a\na\n  b\n\nc"));
    press(page_code, 'x', UI_CTRL);                                       // nothing chosen: the whole line
    CHECK(is("a\n  b\n\nc") && strcmp(clipboard, "a\n") == 0);
    press(page_code, 'c', UI_CTRL);
    copy("x\r\ny");                                                       // from a Windows program
    press(page_code, UK_END, UI_CTRL);
    press(page_code, 'v', UI_CTRL);
    CHECK(is("a\n  b\n\ncx\ny"));
    type(page_code, "\xC3");                                              // half a character does no harm
    press(page_code, UK_BACKSPACE, 0);
    CHECK(is("a\n  b\n\ncx\ny"));
    move(page_code, 34 + 60, 10);
    down(page_code, 1, 2);
    up(page_code, 1);
    CHECK(code_jump("code", &doc, 4));
    frame(page_code);
    CHECK_EQ(doc_line_of(&doc, doc.caret), 3);
}

TEST(ui_code_list_with_the_mouse) {
    if (!start_code("")) return;
    type(page_code, "qge.");                                              // everything of qge, below the first line
    CHECK(ui_rest() > 0 && ui_rest() < 1);                                // the caret blinks, nothing else moves
    move(page_code, 34 + 100, 24 + 4 + 24 + 12);                          // the second line of the list
    down(page_code, 1, 1);
    up(page_code, 1);
    CHECK(is("qge.random()"));
    doc_set(&doc, "", 0);
    UiEvent *e = event(UI_TYPED);                                         // AltGr is Ctrl and Alt, and writes
    e->text = "@", e->mods = UI_CTRL | UI_ALT;
    frame(page_code);
    press(page_code, 'a', UI_CTRL | UI_ALT);                              // not "choose everything"
    CHECK(strcmp(doc.text, "@") == 0 && doc.caret == doc.anchor);
}
