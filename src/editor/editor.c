// The window: what is where, the bars, the messages, the dialogs, the palette, and the loop of the program.
#include "editor/ed.h"
#include "session/app.h"
#include <math.h>
#include <stdarg.h>
#include <stdio.h>
#include <string.h>

enum { MAX_INSTS = 48 * 1024, MAX_XFORMS = 64, MAX_CLIPS = 4096, GAME_INSTS = 32 * 1024, GAME_XFORMS = 2048, GAME_CLIPS = 256 };   // the last three as in session/app.c
enum { FONT_ROOM = 24 << 20, SMALLEST_W = 800, SMALLEST_H = 460 };                   // the smallest window in units: 1280x720 at 150% still fits

static char error_text[400];
const char *editor_error(void) { return error_text; }
bool ed_fail(const char *what, const char *why) {
    ed_text(error_text, sizeof error_text, "%s%s%s", what, why && *why ? ": " : "", why ? why : "");
    return false;
}

void ed_text(char *dst, size_t cap, const char *format, ...) {
    va_list list;
    va_start(list, format);
    vsnprintf(dst, cap, format, list);
    va_end(list);
}

void ed_copy(char *dst, size_t cap, const char *src) {
    size_t n = strlen(src);
    if (n >= cap) {
        n = cap - 1;
        while (n > 0 && (src[n] & 0xC0) == 0x80) n--;
    }
    memmove(dst, src, n);
    dst[n] = 0;
}

// ---- commands: one table is the shortcuts, the palette and the page of keys ----
static const struct { const char *name, *keys, *icon; uint16_t key; uint8_t mods; bool project; } COMMANDS[COMMAND_COUNT] = {
    [DO_FILES] = {"Open a file", "Ctrl+P", ICON_SEARCH, 'p', UI_CTRL, true},
    [DO_COMMANDS] = {"All commands", "Ctrl+Shift+P", ICON_COMMAND, 'p', UI_CTRL | UI_SHIFT, true},
    [DO_GO_TO_LINE] = {"Go to line", "Ctrl+G", ICON_ARROW_RIGHT, 'g', UI_CTRL, true},
    [DO_SAVE] = {"Save", "Ctrl+S", ICON_SAVE, 's', UI_CTRL, true},
    [DO_SAVE_ALL] = {"Save everything", "Ctrl+Shift+S", ICON_SAVE, 's', UI_CTRL | UI_SHIFT, true},
    [DO_CLOSE_TAB] = {"Close the file", "Ctrl+W", ICON_X, 'w', UI_CTRL, true},
    [DO_NEXT_TAB] = {"Next file", "Ctrl+Tab", ICON_CHEVRON_RIGHT, UK_TAB, UI_CTRL, true},
    [DO_LAST_TAB] = {"File before", "Ctrl+Shift+Tab", ICON_CHEVRON_LEFT, UK_TAB, UI_CTRL | UI_SHIFT, true},
    [DO_FIND] = {"Find", "Ctrl+F", ICON_SEARCH, 'f', UI_CTRL, true},
    [DO_REPLACE] = {"Find and replace", "Ctrl+H", ICON_REPLACE, 'h', UI_CTRL, true},
    [DO_COMMENT] = {"Turn lines into remarks, or back", "Ctrl+/", ICON_CODE, 0, 0, true},      // the code field takes the key
    [DO_LARGER] = {"Larger letters", "Ctrl+Plus", ICON_ZOOM_IN, '=', UI_CTRL, true},
    [DO_SMALLER] = {"Smaller letters", "Ctrl+Minus", ICON_MINUS, '-', UI_CTRL, true},
    [DO_USUAL_SIZE] = {"Letters of the usual size", "Ctrl+0", ICON_TYPE, '0', UI_CTRL, true},
    [DO_PLAY] = {"Play", "F5", ICON_PLAY, UK_F1 + 4, 0, true},
    [DO_PAUSE] = {"Pause, or go on", "F6", ICON_PAUSE, UK_F1 + 5, 0, true},
    [DO_STEP] = {"One tick", "F7", ICON_STEP_FORWARD, UK_F1 + 6, 0, true},
    [DO_STOP] = {"Stop", "F8", ICON_SQUARE, UK_F1 + 7, 0, true},
    [DO_RESTART] = {"Play from the start", "Ctrl+F5", ICON_ROTATE_CW, UK_F1 + 4, UI_CTRL, true},
    [DO_SLOWER] = {"Slower", "F9", ICON_REWIND, UK_F1 + 8, 0, true},
    [DO_FASTER] = {"Faster", "F10", ICON_CLOCK, UK_F1 + 9, 0, true},
    [DO_BIG_PICTURE] = {"Only the picture of the game", "F11", ICON_MAXIMIZE_2, UK_F1 + 10, 0, true},
    [DO_SCENE] = {"Show Scene", "F1", ICON_CLAPPERBOARD, UK_F1, 0, true},
    [DO_PAPER] = {"Show Document", "F2", ICON_STAMP, UK_F1 + 1, 0, true},
    [DO_CODE] = {"Show Code", "F3", ICON_CODE, UK_F1 + 2, 0, true},
    [DO_GAME] = {"Show Game", "F4", ICON_GAMEPAD_2, UK_F1 + 3, 0, true},
    [DO_NEW_SCRIPT] = {"New script", "Ctrl+N", ICON_FILE_PLUS, 'n', UI_CTRL, true},
    [DO_NEW_SCENE] = {"New scene", "", ICON_CLAPPERBOARD, 0, 0, true},
    [DO_NEW_PAPER] = {"New document", "", ICON_STAMP, 0, 0, true},
    [DO_NEW_FOLDER] = {"New folder", "", ICON_FOLDER_PLUS, 0, 0, true},
    [DO_RENAME] = {"Rename the file", "", ICON_PENCIL, 0, 0, true},
    [DO_DELETE] = {"Delete the file", "", ICON_TRASH_2, 0, 0, true},
    [DO_HISTORY] = {"Earlier versions of the file", "", ICON_HISTORY, 0, 0, true},
    [DO_SHOW_FILE] = {"Show the project's folder", "", ICON_EXTERNAL_LINK, 0, 0, true},
    [DO_EXPORT] = {"Export...", "", ICON_PACKAGE, 0, 0, true},
    [DO_BOTTOM] = {"Show or hide messages", "Ctrl+J", ICON_TERMINAL, 'j', UI_CTRL, true},
    [DO_NEW_PROJECT] = {"New project", "Ctrl+Shift+N", ICON_PLUS, 'n', UI_CTRL | UI_SHIFT, false},
    [DO_OPEN_PROJECT] = {"Open a project", "Ctrl+O", ICON_FOLDER_OPEN, 'o', UI_CTRL, false},
    [DO_PROJECTS] = {"All projects", "", ICON_HOUSE, 0, 0, true},
    [DO_KEYS] = {"Keys", "F12", ICON_KEYBOARD, UK_F12, 0, false},
    [DO_QUIT] = {"Quit", "Ctrl+Q", ICON_DOOR_OPEN, 'q', UI_CTRL, false},
};

static void open_palette(Editor *e, const char *text) {
    ui_unfocus();                                          // what follows is not for the text below
    e->palette = e->palette_new = true;
    e->palette_at = 0;
    ed_copy(e->palette_text, sizeof e->palette_text, text);
    ed_all_files(e);
}

static const char *file_in_hand(const Editor *e) {         // for renaming and deleting: chosen in the tree, or on the screen
    return e->screen != SCREEN_GAME && e->tab >= 0 ? e->tabs[e->tab].path : e->chosen_file;
}

static void change_speed(Editor *e, int by) {
    int speed = (int)e->play.speed + by;
    if (speed >= 0 && speed < SPEED_COUNT) e->play.speed = (uint32_t)speed;
}

void ed_do(Editor *e, Command command) {
    if (COMMANDS[command].project && !e->has_project) return;
    const bool writing = !ed_tab(e) || (!ed_as_room(ed_tab(e)) && !ed_as_sheet(ed_tab(e)));                   // what only makes sense in a text
    switch (command) {
    case DO_FILES: open_palette(e, ""); break;
    case DO_COMMANDS: open_palette(e, ">"); break;
    case DO_GO_TO_LINE: if (ed_tab(e) && writing) open_palette(e, ":"); break;
    case DO_SAVE: if (ed_tab(e)) ed_save_tab(e, ed_tab(e)); break;
    case DO_SAVE_ALL: ed_save_all(e); break;
    case DO_CLOSE_TAB:
        if (e->screen != SCREEN_GAME && ed_tab(e)) ed_leave(e, THEN_CLOSE_TAB, ed_tab(e)->path);
        break;
    case DO_NEXT_TAB:
    case DO_LAST_TAB:
        ed_settle(e);
        if (e->tab_count) e->tab = (e->tab + (command == DO_NEXT_TAB ? 1 : e->tab_count - 1)) % e->tab_count;
        if (ed_tab(e)) ed_tab(e)->used = ++e->use_count;
        e->tabs_moved = true;
        ed_show_tab(e);
        break;
    case DO_FIND:
        if (e->screen == SCREEN_SCENE) e->scene.focus_filter = true;             // a thing, then
        else if (writing) ed_open_find(e, false);
        break;
    case DO_REPLACE: if (writing) ed_open_find(e, true); break;
    case DO_COMMENT: if (ed_tab(e) && writing) code_comment(&ed_tab(e)->doc); break;
    case DO_LARGER: e->code_size = fminf(e->code_size + 1, 32); break;
    case DO_SMALLER: e->code_size = fmaxf(e->code_size - 1, 9); break;
    case DO_USUAL_SIZE: e->code_size = 13; break;
    case DO_PLAY: ed_play(e); break;
    case DO_PAUSE: ed_pause(e, !e->play.paused); break;
    case DO_STEP: ed_step(e); break;
    case DO_STOP: ed_stop(e); break;
    case DO_RESTART: ed_restart(e); break;
    case DO_SLOWER: change_speed(e, -1); break;
    case DO_FASTER: change_speed(e, 1); break;
    case DO_BIG_PICTURE:
        e->wide = e->screen != SCREEN_GAME || !e->wide;
        ed_screen(e, SCREEN_GAME);
        break;
    case DO_SCENE: ed_screen(e, SCREEN_SCENE); break;
    case DO_PAPER: ed_screen(e, SCREEN_PAPER); break;
    case DO_CODE: ed_screen(e, SCREEN_CODE); break;
    case DO_GAME: ed_screen(e, SCREEN_GAME); break;
    case DO_NEW_SCRIPT: ed_ask_create(e, "", 0); break;
    case DO_NEW_SCENE: ed_ask_create(e, "scenes", 2); break;
    case DO_NEW_PAPER: ed_ask_create(e, "documents", 3); break;
    case DO_NEW_FOLDER: ed_ask_create(e, "", 1); break;
    case DO_RENAME: if (*file_in_hand(e)) ed_ask_rename(e, file_in_hand(e)); break;
    case DO_DELETE: if (*file_in_hand(e)) ed_ask_delete(e, file_in_hand(e)); break;
    case DO_HISTORY: if (*file_in_hand(e)) ed_ask_history(e, file_in_hand(e)); break;
    case DO_SHOW_FILE: plat_show_in_folder(e->folder); break;
    case DO_EXPORT: ed_ask_export(e); break;
    case DO_BOTTOM: *ed_bottom(e) = !*ed_bottom(e); break;
    case DO_NEW_PROJECT: ed_ask_new_project(e); break;
    case DO_OPEN_PROJECT: e->folder_for = FOLDER_OPEN; plat_ask_folder(); break;
    case DO_PROJECTS: ed_leave(e, THEN_LIST, ""); break;
    case DO_KEYS: ui_unfocus(), e->ask = ASK_KEYS; break;
    case DO_QUIT: ed_leave(e, THEN_QUIT, ""); break;
    case COMMAND_COUNT: break;
    }
}

static void shortcuts(Editor *e) {
    if (e->ask || e->palette) return;
    if (ui_key('+', UI_CTRL) || ui_key('=', UI_CTRL | UI_SHIFT) || ui_key('+', UI_CTRL | UI_SHIFT)) ed_do(e, DO_LARGER);   // where + is depends on the keyboard
    const Tab *t = e->screen == SCREEN_SCENE ? ed_tab(e) : NULL;
    const bool renames = t && ed_as_room(t) && e->scene.world;               // F2 is for the things of a room, as it is everywhere
    for (int i = 0; i < COMMAND_COUNT; i++)
        if (COMMANDS[i].key && !(renames && i == DO_PAPER) && (e->has_project || !COMMANDS[i].project) && ui_key(COMMANDS[i].key, COMMANDS[i].mods) && !ed_inspect_waits(e, (Command)i)) ed_do(e, (Command)i);
}

bool ed_pressed(const Editor *e, uint16_t key) {
    for (uint32_t i = 0; i < e->ui.count; i++)
        if (e->events[i].kind == UI_KEY && e->events[i].key == key && !e->events[i].mods && !e->events[i].repeat) return true;
    return false;
}

// ---- saying things ----
void ed_say(Editor *e, Say kind, const char *format, ...) {
    char text[MESSAGE_BYTES * 2], short_text[MESSAGE_BYTES];
    va_list list;
    va_start(list, format);
    vsnprintf(text, sizeof text, format, list);
    va_end(list);
    for (char *c = text; *c; c++)
        if ((uint8_t)*c < 32) *c = ' ';
    ed_copy(short_text, sizeof short_text, text);
    e->messages_end = true;
    if (e->message_count) {                                // the same again is one line with a number
        Message *last = &e->messages[(e->message_first + e->message_count - 1) % MAX_MESSAGES];
        if (last->kind == kind && strcmp(last->text, short_text) == 0) {
            last->times++;
            return;
        }
    }
    if (e->message_count == MAX_MESSAGES) e->message_first = (e->message_first + 1) % MAX_MESSAGES, e->message_count--;
    Message *m = &e->messages[(e->message_first + e->message_count++) % MAX_MESSAGES];
    memcpy(m->text, short_text, sizeof m->text);
    m->tip[0] = 0;
    m->kind = kind;
    m->times = 1;
}

void ed_say_tip(Editor *e, const char *tip) {
    if (e->message_count) ed_copy(e->messages[(e->message_first + e->message_count - 1) % MAX_MESSAGES].tip, ED_PATH, tip);
}

bool *ed_bottom(Editor *e) { return e->screen == SCREEN_SCENE || e->screen == SCREEN_PAPER ? &e->room_bottom_open : &e->bottom_open; }

void ed_status(Editor *e, Say kind, const char *text) {
    e->status_count++;
    e->status_tab[0] = 0;
    ed_copy(e->status, sizeof e->status, text);
    e->status_kind = kind;
    e->status_for = 4;
}

void ed_screen(Editor *e, Screen screen) {
    if (e->screen != screen) ed_settle(e), ui_unfocus();
    if (e->has_project && screen != SCREEN_GAME) ed_front(e, screen);
    e->screen = screen;
    if (screen == SCREEN_CODE) e->focus_code = true;
    if (screen != SCREEN_GAME) e->wide = false;
}

// ---- pieces ----
Rect ed_panel(Rect r, const char *title) {
    ui_fill(r, UI_PANEL, ROUND);
    if (!title) return r;
    ui_header((Rect){r.x + 2, r.y, r.w - 2, HEAD}, title);
    ui_cut_top(&r, HEAD);
    ui_cut_bottom(&r, 4);
    return r;
}

bool ed_tool(Rect r, const char *icon, const char *tip, bool on, bool enabled) {
    if (enabled) return ui_icon_button(r, icon, tip, on);
    ui_icon(r, icon, 16, UI_RGB(0x44474D));
    return false;
}

static float centred(Rect r, float y, uint32_t font, float size, const char *text, uint32_t color) {      // every line; returns the y below them. Colour 0 only measures
    const float widest = fminf(r.w - 24, 420), high = roundf(size * 1.4f);
    char line[MESSAGE_BYTES];
    while (*text) {
        size_t n = 0, end = 0;                             // as many whole words as fit
        for (;;) {
            size_t next = end + strspn(text + end, " ");
            next += strcspn(text + next, " ");
            if (next == end || next >= sizeof line) break;
            memcpy(line, text, next);
            line[next] = 0;
            if (n && ui_width(font, size, line) > widest) break;
            n = end = next;
        }
        if (!n) break;
        memcpy(line, text, n);
        line[n] = 0;
        if (color && y + high <= r.y + r.h) ui_text_font((Rect){r.x + 8, y, r.w - 16, high}, font, size, line, color, UI_CENTRE);
        y += high;
        text += n;
        text += strspn(text, " ");
    }
    return y;
}

float ed_empty(Rect r, const char *icon, const char *title, const char *text, float below) {
    float high = centred(r, centred(r, 0, FONT_BOLD, 16, title, 0), FONT_TEXT, UI_SIZE, text, 0) + 34 + 12 + 4;
    float y = r.y + fmaxf((r.h - high - below) * 0.5f, 4);
    ui_icon((Rect){r.x, y, r.w, 34}, icon, 34, UI_OFF);
    y = centred(r, y + 46, FONT_BOLD, 16, title, UI_TEXT);
    return centred(r, y + 4, FONT_TEXT, UI_SIZE, text, UI_DIM);
}

// ---- the bar at the top ----
static void ring(float x, float y, float size) {           // the lens of the desk game is our mark
    ui_frame((Rect){x, y, size, size}, UI_ACCENT, size * 0.5f, size * 0.16f);
    ui_line(x + size * 0.82f, y + size * 0.82f, x + size * 1.06f, y + size * 1.06f, size * 0.17f, UI_ACCENT);
}

static void project_menu(Editor *e) {
    Rect menu;
    uint32_t others = 0;
    for (uint32_t i = 1; i < e->recent_count; i++) others += e->recent_there[i];
    if (others > 5) others = 5;
    if (!ui_popup("project menu", 260, 10 + 8 * UI_ROW + 2 * 9 + (others ? (float)others * UI_ROW + 9 : 0), &menu)) return;
    static const Command FIRST[] = {DO_NEW_PROJECT, DO_OPEN_PROJECT, DO_PROJECTS}, LAST[] = {DO_EXPORT, DO_SHOW_FILE, DO_COMMANDS, DO_KEYS};
    for (int i = 0; i < 3; i++)
        if (ui_item(&menu, COMMANDS[FIRST[i]].icon, COMMANDS[FIRST[i]].name, COMMANDS[FIRST[i]].keys, true)) ed_do(e, FIRST[i]);
    ui_item_line(&menu);
    int wanted = -1;
    for (uint32_t i = 1, shown = 0; i < e->recent_count && shown < others; i++) {
        if (!e->recent_there[i]) continue;
        char name[ED_PATH];
        ed_copy(name, sizeof name, e->recent[i]);
        name[strlen(name) - 1] = 0;
        ui_push_number(i);
        if (ui_item(&menu, ICON_FOLDER, ed_file_name(name), "", true)) wanted = (int)i;
        ui_pop();
        shown++;
    }
    if (others) ui_item_line(&menu);
    for (size_t i = 0; i < sizeof LAST / sizeof *LAST; i++)
        if (ui_item(&menu, COMMANDS[LAST[i]].icon, COMMANDS[LAST[i]].name, COMMANDS[LAST[i]].keys, true)) ed_do(e, LAST[i]);
    if (ui_item(&menu, COMMANDS[DO_QUIT].icon, "Quit", "Ctrl+Q", true)) ed_do(e, DO_QUIT);
    ui_popup_end();
    if (wanted >= 0) ed_leave(e, THEN_OPEN, e->recent[wanted]);
}

static void top_bar(Editor *e, Rect r) {
    static const char *const NAMES[SCREEN_COUNT] = {"Scene", "Document", "Code", "Game"};
    static const char *const ICONS[SCREEN_COUNT] = {ICON_CLAPPERBOARD, ICON_STAMP, ICON_CODE, ICON_GAMEPAD_2};
    const Play *p = &e->play;
    const bool narrow = r.w < 1000;                        // then the words alone
    const float tab_w = narrow ? 76 : 108, tabs_w = tab_w * SCREEN_COUNT + 6;

    const bool room_here = ed_tab(e) && ((ed_as_room(ed_tab(e)) && e->screen == SCREEN_SCENE) || (ed_as_sheet(ed_tab(e)) && e->screen == SCREEN_PAPER));
    float name_w = fminf(ui_width(FONT_BOLD, 14, e->name), fmaxf((r.w - tabs_w) * 0.5f - (room_here ? 174 : 110), 40));
    Rect home = {r.x + GAP, r.y + 7, name_w + 66, 30};
    UiMouse m = ui_mouse(ui_id("project"), home);
    if (m.pressed) ui_open("project menu", home.x, home.y + home.h + 4);
    if (m.over || ui_is_open("project menu")) ui_fill(home, UI_RAISED, 4);
    ring(home.x + 10, home.y + 7, 14);
    ui_text_font((Rect){home.x + 36, home.y, name_w + 2, home.h}, FONT_BOLD, 14, e->name, UI_TEXT, UI_LEFT);
    ui_icon((Rect){home.x + 40 + name_w, home.y, 18, home.h}, ICON_CHEVRON_DOWN, 14, UI_DIM);
    project_menu(e);
    if (room_here) {                                       // the way back is to be seen, and says where it goes
        Rect back = {home.x + home.w + 8, r.y + 8, 56, 28};
        for (int redo = 0; redo < 2; redo++) {
            const char *what = ed_next_undo(e, redo != 0);
            char tip[CHANGE_NAME + 24];
            ed_text(tip, sizeof tip, redo ? "Redo: %s (Ctrl+Y)" : "Undo: %s (Ctrl+Z)", what ? what : "nothing");
            if (ed_tool(ui_cut_left(&back, 28), redo ? ICON_REDO_2 : ICON_UNDO_2, tip, false, what != NULL)) ed_undo(e, redo != 0);
        }
    }

    Rect box = {roundf(r.x + (r.w - tabs_w) * 0.5f), r.y + 6, tabs_w, 32};
    ui_fill(box, UI_PANEL, ROUND);
    box = ui_inset(box, 3);
    for (int i = 0; i < SCREEN_COUNT; i++) {
        Rect one = ui_cut_left(&box, tab_w);
        if (ui_tab(one, narrow ? NULL : ICONS[i], NAMES[i], (int)e->screen == i)) ed_screen(e, (Screen)i);
        ui_tip(ui_id(NAMES[i]), one, COMMANDS[DO_SCENE + i].keys);
    }

    Rect tools = {r.x, r.y + 7, r.w - GAP, 30};
    if (ed_tool(ui_cut_right(&tools, 32), ICON_CIRCLE_HELP, "All keys (F12)", false, true)) ed_do(e, DO_KEYS);
    ui_cut_right(&tools, 8);
    if (ed_tool(ui_cut_right(&tools, 32), ICON_SQUARE, "Stop (F8)", false, p->on)) ed_do(e, DO_STOP);
    if (ed_tool(ui_cut_right(&tools, 32), ICON_STEP_FORWARD, "One tick (F7)", false, p->started && !p->broken)) ed_do(e, DO_STEP);
    if (ed_tool(ui_cut_right(&tools, 32), ICON_PAUSE, p->paused ? "Go on (F6)" : "Pause (F6)", p->paused, p->started && !p->broken)) ed_do(e, DO_PAUSE);
    ui_cut_right(&tools, 6);
    Rect play = ui_cut_right(&tools, 92);
    const Tab *t = ed_tab(e);
    const bool room = e->screen == SCREEN_SCENE && t && t->scene;
    if (!p->on || (room && !ed_play_is_here(e))) {
        if (ui_button_icon(play, ICON_PLAY, "Play", true)) ed_do(e, DO_PLAY);
        ui_tip(ui_id("Play"), play, !room ? "Saves everything and starts the game (F5)" : p->on ? "Starts the game again, in this room as it is now (F5)" : "Saves everything and starts the game in this room (F5)");
    } else if (p->broken || !p->started) {
        static const UiLook RED = {UI_RGB(0x40262A), UI_RGB(0x55323A), UI_RED, UI_TEXT, NULL, false};
        if (ui_button_look(play, ICON_CIRCLE_ALERT, "Stopped", &RED)) ed_go_to_error(e, p->error);
        ui_tip(ui_id("Stopped"), play, "A mistake stopped the game. Click to see its line");
    } else if (p->paused) {
        if (ui_button_icon(play, ICON_PLAY, "Go on", true)) ed_do(e, DO_PLAY);
        ui_tip(ui_id("Go on"), play, "Plays on from this moment (F5)");
    } else {
        static const UiLook ALIVE = {UI_RAISED, UI_HOVER, UI_GREEN, UI_TEXT, NULL, true};
        if (ui_button_look(play, NULL, "Playing", &ALIVE)) ed_screen(e, SCREEN_GAME);
        ui_tip(ui_id("Playing"), play, "Shows the game (F4)");
    }
}

// ---- the line at the bottom ----
static void status_bar(Editor *e, Rect r) {
    ui_cut_left(&r, GAP + 2);
    ui_cut_right(&r, GAP + 6);
    char text[96];
    uint32_t n = e->problem_count;
    ed_text(text, sizeof text, n == 0 ? "No problems" : n == 1 ? "1 problem" : "%u problems", n);
    Rect count = ui_cut_left(&r, ui_width(FONT_TEXT, 12, text) + 32);
    UiMouse m = ui_mouse(ui_id("problem count"), count);
    if (m.over) ui_fill(count, UI_RAISED, 4);
    if (m.clicked) {
        *ed_bottom(e) = !*ed_bottom(e) || !e->show_problems;
        e->show_problems = true;
    }
    ui_icon(ui_cut_left(&count, 24), n ? ICON_CIRCLE_ALERT : ICON_CHECK, 13, n ? UI_RED : UI_FAINT);
    ui_text_font(count, FONT_TEXT, 12, text, n ? UI_RED : UI_FAINT, UI_LEFT);
    ui_cut_left(&r, 14);

    const Tab *t = ed_tab(e);
    if (e->screen == SCREEN_CODE && t) {
        const TextDoc *d = &t->doc;
        uint32_t chosen = d->caret > d->anchor ? d->caret - d->anchor : d->anchor - d->caret;
        int used = snprintf(text, sizeof text, "Line %u, column %u", doc_line_of(d, d->caret) + 1, doc_column_of(d, d->caret) + 1);
        if (chosen) ed_text(text + used, sizeof text - (size_t)used, "  (%u chosen)", chosen);
        ui_text_font(ui_cut_right(&r, 200), FONT_TEXT, 12, text, UI_DIM, UI_RIGHT);
        if (e->code_size != 13) {
            ed_text(text, sizeof text, "%.0f%%", (double)(e->code_size / 13 * 100));
            ui_text_font(ui_cut_right(&r, 50), FONT_TEXT, 12, text, UI_DIM, UI_RIGHT);
        }
    } else if (e->screen == SCREEN_GAME && e->play.started) {
        ed_text(text, sizeof text, "%d x %d   Tick %u", e->play.width, e->play.height, e->play.tick);
        ui_text_font(ui_cut_right(&r, 200), FONT_TEXT, 12, text, UI_DIM, UI_RIGHT);
    } else if (e->screen == SCREEN_PAPER && e->paper.visible && ui_inside(e->paper.shown, e->ui.x, e->ui.y)) {
        int32_t x, y;
        ed_sheet_place(e, &x, &y);
        ed_text(text, sizeof text, "%d, %d", x, y);
        ui_text_font(ui_cut_right(&r, 120), FONT_TEXT, 12, text, UI_DIM, UI_RIGHT);
    }
    if (e->status_for > 0)
        ui_text_font(r, FONT_TEXT, 12, e->status, ui_fade(e->status_kind == SAY_BAD ? UI_RED : e->status_kind == SAY_GOOD ? UI_GREEN : UI_TEXT, fminf(e->status_for * 2, 1)), UI_LEFT);
}

// ---- messages and problems ----
static void message_rows(Editor *e, Rect r) {
    const float row_h = LINE;
    if (!e->message_count) ui_text((Rect){r.x + EDGE, r.y, r.w - 20, row_h}, "What the editor does, and what qge.log writes, appears here.", UI_FAINT, UI_LEFT);
    if (e->messages_end) ui_scroll_to("messages", (float)e->message_count * row_h - row_h, row_h);
    e->messages_end = false;
    Rect rows = ui_scroll(r, "messages", (float)e->message_count * row_h), seen = ui_visible();
    for (uint32_t i = 0; i < e->message_count; i++) {
        Rect row = {rows.x + 4, rows.y + (float)i * row_h, rows.w - 8, row_h};
        if (row.y + row_h < seen.y || row.y > seen.y + seen.h) continue;
        const Message *m = &e->messages[(e->message_first + i) % MAX_MESSAGES];
        char path[PATH_IN], rest[MESSAGE_BYTES];
        uint32_t line;
        bool leads = ed_read_error(m->text, path, &line, rest) && line;
        ui_push_number(i);
        UiMouse mouse = ui_mouse(ui_id("message"), row);
        ui_pop();
        if (mouse.over && leads) ui_fill(row, ui_fade(UI_HOVER, 0.6f), 4), ui_set_cursor(UI_CURSOR_HAND);
        if (mouse.clicked && leads) ed_go_to_error(e, m->text);
        const char *icon = m->kind == SAY_BAD ? ICON_CIRCLE_ALERT : m->kind == SAY_GOOD ? ICON_CHECK : m->kind == SAY_GAME ? ICON_GAMEPAD_2 : ICON_INFO;
        uint32_t color = m->kind == SAY_BAD ? UI_RED : m->kind == SAY_GOOD ? UI_GREEN : m->kind == SAY_GAME ? UI_BLUE : UI_FAINT;
        if (m->tip[0]) ui_push_number(i), ui_tip(ui_id("message"), row, m->tip), ui_pop();
        ui_cut_left(&row, 8);
        ui_icon((Rect){row.x, row.y, 16, row.h}, icon, 14, color), ui_cut_left(&row, 24);
        if (m->times > 1) {
            char times[16];
            ed_text(times, sizeof times, "%u times", m->times);
            ui_text_font(ui_cut_right(&row, 70), FONT_TEXT, 12, times, UI_FAINT, UI_RIGHT);
        }
        ui_text(row, m->text, m->kind == SAY_BAD ? UI_RGB(0xF0A39F) : m->kind == SAY_NOTE ? UI_DIM : UI_TEXT, UI_LEFT);
    }
    ui_scroll_end();
}

static void problem_rows(Editor *e, Rect r) {
    const float row_h = 24;
    if (!e->problem_count) ui_text((Rect){r.x + EDGE, r.y, r.w - 20, row_h}, "No mistakes found. The scripts are checked while you type.", UI_FAINT, UI_LEFT);
    Rect rows = ui_scroll(r, "problems", (float)e->problem_count * row_h);
    for (uint32_t i = 0; i < e->problem_count; i++) {
        const Problem *p = &e->problems[i];
        Rect row = {rows.x + 4, rows.y + (float)i * row_h, rows.w - 8, row_h};
        ui_push_number(i);
        UiMouse m = ui_mouse(ui_id("problem"), row);
        ui_pop();
        if (m.over) ui_fill(row, ui_fade(UI_HOVER, 0.6f), 4), ui_set_cursor(UI_CURSOR_HAND);
        char where[PATH_IN + 16];
        if (p->line) ed_text(where, sizeof where, "%s, line %u", p->path, p->line);
        else ed_text(where, sizeof where, "%s", p->path);
        ui_cut_left(&row, 8);
        ui_icon((Rect){row.x, row.y, 16, row.h}, p->from == FROM_GAME ? ICON_GAMEPAD_2 : ICON_CIRCLE_ALERT, 14, UI_RED), ui_cut_left(&row, 24);
        ui_text(ui_cut_left(&row, fminf(170, row.w * 0.4f)), where, UI_DIM, UI_LEFT);
        ui_text(row, p->text, UI_TEXT, UI_LEFT);
        ui_push_number(i);
        ui_tip(ui_id("problem"), row, p->text);
        ui_pop();
        if (m.clicked) {
            ed_open_file(e, p->path, p->line ? p->line : 1);
            ed_screen(e, SCREEN_CODE);
        }
    }
    ui_scroll_end();
}

static void bottom_dock(Editor *e, Rect r) {
    Rect inside = ed_panel(r, NULL), head = ui_cut_top(&inside, HEAD);
    char problems[32];
    ui_cut_bottom(&inside, 6);
    ui_push("bottom", 6);
    if (ed_tool(ui_inset(ui_cut_right(&head, HEAD), 3), ICON_CHEVRON_DOWN, "Hide (Ctrl+J)", false, true)) *ed_bottom(e) = false;
    if (!e->show_problems && ed_tool(ui_inset(ui_cut_right(&head, HEAD), 3), ICON_TRASH_2, "Empty this list", false, e->message_count > 0)) e->message_count = 0;
    ui_cut_left(&head, 4);
    head.y += 4, head.h -= 6;
    if (ui_tab(ui_cut_left(&head, 104), ICON_TERMINAL, "Messages", !e->show_problems)) e->show_problems = false;
    ed_text(problems, sizeof problems, e->problem_count ? "Problems (%u)" : "Problems", e->problem_count);
    ui_cut_left(&head, 2);
    if (ui_tab_color(ui_cut_left(&head, 124), ICON_CIRCLE_ALERT, problems, e->show_problems, e->problem_count ? UI_RED : 0)) e->show_problems = true;
    ui_pop();
    if (e->show_problems) problem_rows(e, inside);
    else message_rows(e, inside);
}

// ---- the palette: any file, any command, any line ----
static char lower(char c) { return c >= 'A' && c <= 'Z' ? (char)(c + 32) : c; }

static int letters_in(const char *text, const char *typed) {              // in this order; more points when they stand together or start a word
    int points = 0;
    const char *at = text;
    for (const char *t = typed; *t; t++) {
        const char *from = at;
        if (*t == ' ') continue;
        while (*at && lower(*at) != lower(*t)) at++;
        if (!*at) return 0;
        bool starts = at == text || strchr("/_-. ", at[-1]);
        points += at == from ? 8 : starts ? 6 : 1;
        at++;
    }
    return points + 1;
}
static int file_points(const char *path, const char *typed) {
    int in_name = letters_in(ed_file_name(path), typed), in_path = letters_in(path, typed);
    if (!in_name && !in_path) return 0;
    int points = in_name ? in_name * 4 : in_path;
    return points * 256 / (int)(strlen(path) + 32) + 1;                   // of two that fit, the shorter one
}

enum { PALETTE_ROWS = 10 };
typedef struct { int index, points; } Hit;

static uint32_t palette_hits(Editor *e, Hit hits[PALETTE_ROWS]) {
    bool commands = e->palette_text[0] == '>';
    const char *typed = e->palette_text + commands;
    uint32_t count = 0;
    int total = commands ? COMMAND_COUNT : (int)e->all_count;
    if (e->palette_text[0] == ':') return 0;
    for (int i = 0; i < total; i++) {
        int points = commands ? letters_in(COMMANDS[i].name, typed) : e->all[i].folder ? 0 : file_points(e->all[i].path, typed);
        for (int t = 0; !commands && points && t < e->tab_count; t++)     // files that are open first
            if (t != e->tab && strcmp(e->tabs[t].path, e->all[i].path) == 0) points += *typed ? 2 : 20 + (int)(e->tabs[t].used % 1000);
        if (!points) continue;
        uint32_t at = count;
        while (at > 0 && hits[at - 1].points < points) at--;
        if (at == PALETTE_ROWS) continue;
        if (count < PALETTE_ROWS) count++;
        memmove(&hits[at + 1], &hits[at], (count - 1 - at) * sizeof *hits);
        hits[at] = (Hit){i, points};
    }
    return count;
}

static void close_palette(Editor *e) {
    e->palette = false;
    if (e->screen == SCREEN_CODE) e->focus_code = true;
}

static void palette(Editor *e) {
    if (!e->palette) return;
    if (e->palette_new) ui_open("palette", roundf((e->ui.w - 580) * 0.5f), 56);
    if (!ui_is_open("palette")) {                          // a click beside it
        close_palette(e);
        return;
    }
    Hit hits[PALETTE_ROWS];
    uint32_t count = palette_hits(e, hits);
    bool line = e->palette_text[0] == ':', commands = e->palette_text[0] == '>';
    Rect r;
    if (!ui_popup("palette", 580, 10 + 38 + (count && !line ? (float)count * LINE + 4 : 30), &r)) return;
    if (ed_pressed(e, UK_ESCAPE)) {                        // ui_popup has closed it
        ui_popup_end();
        close_palette(e);
        return;
    }
    if (ui_key(UK_DOWN, 0) && count) e->palette_at = (e->palette_at + 1) % (int)count;
    if (ui_key(UK_UP, 0) && count) e->palette_at = (e->palette_at + (int)count - 1) % (int)count;
    if (e->palette_new) ui_focus("what");
    bool first = e->palette_new;
    e->palette_new = false;
    UiEdit edit = ui_field(ui_inset(ui_cut_top(&r, 34), 1), "what", e->palette_text, sizeof e->palette_text, "Letters of a file name.  > commands   : a line");
    if (first && (line || commands)) ui_caret_to_end();                   // the sign stays when one types on
    if (edit == UI_CHANGED) {
        e->palette_at = 0;
        count = palette_hits(e, hits);
        line = e->palette_text[0] == ':', commands = e->palette_text[0] == '>';
    }
    if (e->palette_at >= (int)count) e->palette_at = 0;
    ui_cut_top(&r, 4);
    int wanted = ed_pressed(e, UK_ENTER) && count ? e->palette_at : -1;
    if (line) {
        char text[80];
        const Tab *t = ed_tab(e);
        uint32_t number = 0;
        if (sscanf(e->palette_text + 1, "%u", &number) == 1 && t) ed_text(text, sizeof text, "Enter goes to line %u", number > t->doc.line_count ? t->doc.line_count : number);
        else ed_text(text, sizeof text, "Type a line from 1 to %u", t ? t->doc.line_count : 1);
        ui_text((Rect){r.x + 10, r.y, r.w - 10, 26}, text, UI_DIM, UI_LEFT);
        if (ed_pressed(e, UK_ENTER)) {
            if (number && t) ed_open_file(e, t->path, number), ed_screen(e, SCREEN_CODE);
            ui_close();
            close_palette(e);
        }
    } else if (!count) {
        ui_text((Rect){r.x + 10, r.y, r.w - 10, 26}, "Nothing has these letters", UI_FAINT, UI_LEFT);
    }
    for (uint32_t i = 0; i < count; i++) {
        Rect row = ui_cut_top(&r, LINE);
        ui_push_number(i);
        UiMouse m = ui_mouse(ui_id("hit"), row);
        ui_pop();
        if ((int)i == e->palette_at) ui_fill(row, UI_CHOSEN, 4);
        else if (m.over) ui_fill(row, ui_fade(UI_HOVER, 0.6f), 4);
        if (m.clicked) wanted = (int)i;
        ui_cut_left(&row, 6), ui_cut_right(&row, 8);
        if (commands) {
            ui_icon(ui_cut_left(&row, 26), COMMANDS[hits[i].index].icon, 15, UI_DIM);
            ui_text(ui_cut_right(&row, 110), COMMANDS[hits[i].index].keys, UI_FAINT, UI_RIGHT);
            ui_text(row, COMMANDS[hits[i].index].name, UI_TEXT, UI_LEFT);
        } else {
            const Entry *f = &e->all[hits[i].index];
            const char *icon, *name = ed_file_name(f->path);
            uint32_t color;
            ed_look_of(f, &icon, &color);
            ui_icon(ui_cut_left(&row, 26), icon, 15, color);
            ui_text(row, name, UI_TEXT, UI_LEFT);
            if (name != f->path) {
                char in[PATH_IN];
                ed_text(in, sizeof in, "%.*s", (int)(name - f->path - 1), f->path);
                ui_cut_left(&row, ui_width(FONT_TEXT, UI_SIZE, name) + 12);
                ui_text(row, in, UI_FAINT, UI_LEFT);
            }
        }
    }
    if (wanted >= 0) ui_close();
    ui_popup_end();
    if (wanted < 0) return;
    close_palette(e);
    if (commands) ed_do(e, (Command)hits[wanted].index);
    else ed_visit(e, e->all[hits[wanted].index].path);
}

// ---- dialogs ----
static void then(Editor *e) {                              // nothing is in the way any more
    int what = e->then;
    e->then = THEN_NOTHING;
    switch (what) {
    case THEN_QUIT: e->quit = true; break;
    case THEN_LIST: ed_close_project(e); break;
    case THEN_CLOSE_TAB:                                   // the one that was asked about. Saving may have brought another one to the front
        for (int i = 0; i < e->tab_count; i++)
            if (strcmp(e->tabs[i].path, e->then_path) == 0) {
                ed_close_tab(e, i);
                break;
            }
        break;
    case THEN_OPEN: {
        char folder[ED_PATH];
        ed_copy(folder, sizeof folder, e->then_path);
        if (!ed_open_project(e, folder)) ed_status(e, SAY_BAD, e->ask_error), ed_say(e, SAY_BAD, "%s: %s", folder, e->ask_error);
        break;
    }
    default: break;
    }
}

static bool asked_about(const Editor *e, const Tab *t) { return ed_tab_changed(t) && (e->then != THEN_CLOSE_TAB || strcmp(t->path, e->then_path) == 0); }

void ed_leave(Editor *e, int what, const char *path) {
    ed_settle(e);
    e->then = what;
    ed_copy(e->then_path, sizeof e->then_path, path);
    bool unsaved = false;
    for (int i = 0; i < e->tab_count; i++) unsaved |= asked_about(e, &e->tabs[i]);
    e->ask = unsaved ? ASK_UNSAVED : ASK_NOTHING;
    e->ask_error[0] = 0;
    if (!unsaved) then(e);
    else ui_unfocus();                                     // Enter and D are answers now, and no letters for the text behind the question
}

static void end_dialog(Editor *e) {
    e->ask = ASK_NOTHING;
    if (e->screen == SCREEN_CODE) e->focus_code = true;
}

static void unsaved_dialog(Editor *e) {
    Rect r;
    uint32_t count = 0;
    for (int i = 0; i < e->tab_count; i++) count += asked_about(e, &e->tabs[i]);
    if (!ui_dialog("Save your work?", 460, 178 + (float)(count < 6 ? count : 6) * 22, &r)) return;
    Rect buttons = ui_cut_bottom(&r, 30);
    ui_text(ui_cut_top(&r, 22), count == 1 ? "This file has changes that are not saved:" : "These files have changes that are not saved:", UI_DIM, UI_LEFT);
    ui_cut_top(&r, 4);
    for (int i = 0, shown = 0; i < e->tab_count && shown < 6; i++) {
        if (!asked_about(e, &e->tabs[i])) continue;
        Rect row = ui_cut_top(&r, 22);
        Entry file = {.folder = false};
        const char *icon;
        uint32_t color;
        ed_copy(file.path, sizeof file.path, e->tabs[i].path);
        ed_look_of(&file, &icon, &color);
        ui_icon(ui_cut_left(&row, 24), icon, 14, color);
        ui_text(row, e->tabs[i].path, UI_TEXT, UI_LEFT);
        shown++;
    }
    if (e->ask_error[0]) ui_text(ui_cut_top(&r, 22), e->ask_error, UI_RED, UI_LEFT);
    bool save = ui_button_main(ui_cut_right(&buttons, 92), "Save") || ui_key(UK_ENTER, 0);
    ui_cut_right(&buttons, 8);
    bool stay = ui_button(ui_cut_right(&buttons, 92), "Cancel") || ui_key(UK_ESCAPE, 0);
    bool drop = ui_button(ui_cut_left(&buttons, 110), "Do not save") || ui_key('d', 0);
    ui_tip(ui_id("Do not save"), (Rect){buttons.x - 110, buttons.y, 110, 30}, "Loses these changes (D)");
    if (save) {
        bool ok = true;
        for (int i = 0; i < e->tab_count; i++)
            if (asked_about(e, &e->tabs[i])) ok &= ed_save_tab(e, &e->tabs[i]);
        if (ok) end_dialog(e), then(e);
        else ed_text(e->ask_error, sizeof e->ask_error, "Not everything could be saved. The files say why.");
    } else if (drop) {
        end_dialog(e);                                     // closing a tab puts its text among the earlier versions, in case this was a mistake
        then(e);
    } else if (stay) {
        e->then = THEN_NOTHING;
        end_dialog(e);
    }
    ui_popup_end();
}

static void name_dialog(Editor *e, const char *title, const char *what, const char *action, bool (*act)(Editor *)) {
    Rect r;
    if (!ui_dialog(title, 440, 192, &r)) return;
    Rect buttons = ui_cut_bottom(&r, 30);
    ui_text(ui_cut_top(&r, 22), what, UI_DIM, UI_LEFT);
    ui_cut_top(&r, 2);
    if (e->ask_focus) ui_focus("name");
    e->ask_focus = false;
    ui_field(ui_cut_top(&r, 30), "name", e->ask_name, sizeof e->ask_name, "Name");
    ui_cut_top(&r, 4);
    if (e->ask_error[0]) ui_text_font(ui_cut_top(&r, 20), FONT_TEXT, 12, e->ask_error, UI_RED, UI_LEFT);
    bool yes = ui_button_main(ui_cut_right(&buttons, 100), action) || ed_pressed(e, UK_ENTER);
    ui_cut_right(&buttons, 8);
    bool no = ui_button(ui_cut_right(&buttons, 92), "Cancel") || ed_pressed(e, UK_ESCAPE);
    if (no) end_dialog(e);
    else if (yes && act(e)) end_dialog(e);
    else if (yes) e->ask_focus = true;
    ui_popup_end();
}

static void delete_dialog(Editor *e) {
    Rect r;
    char text[PATH_IN + 80];
    if (!ui_dialog("Delete this?", 440, 172, &r)) return;
    Rect buttons = ui_cut_bottom(&r, 30);
    ed_text(text, sizeof text, plat_has_recycle_bin() ? "%s goes to the recycle bin, where you can get it back." : "%s goes to the folder .qge/trash of the project, where you can get it back.", ed_file_name(e->ask_path));
    ui_paragraph(ui_cut_top(&r, 44), text, UI_DIM);
    if (e->ask_error[0]) ui_text_font(r, FONT_TEXT, 12, e->ask_error, UI_RED, UI_LEFT);
    bool yes = ui_button_main(ui_cut_right(&buttons, 92), "Delete") || ui_key(UK_ENTER, 0);
    ui_cut_right(&buttons, 8);
    bool no = ui_button(ui_cut_right(&buttons, 92), "Cancel") || ui_key(UK_ESCAPE, 0);
    if (no || (yes && ed_delete(e))) end_dialog(e);
    ui_popup_end();
}

static void key_row(Rect row, const char *name, const char *keys) {                              // in a narrow window the name is cut off, for the keys are what one looks for
    ui_text(ui_cut_right(&row, ui_width(FONT_TEXT, UI_SIZE, keys) + 1), keys, UI_DIM, UI_RIGHT);
    ui_cut_right(&row, 8);
    ui_text(row, name, UI_TEXT, UI_LEFT);
}

static void keys_dialog(Editor *e) {
    typedef struct { const char *title, *extra[19][2]; Command commands[13]; } Group;                // COMMAND_COUNT ends a list
    static const Group GROUPS[] = {
        {"FILES", {{NULL}}, {DO_FILES, DO_SAVE, DO_SAVE_ALL, DO_CLOSE_TAB, DO_NEXT_TAB, DO_LAST_TAB, DO_NEW_SCRIPT, DO_NEW_PROJECT, DO_OPEN_PROJECT, COMMAND_COUNT}},
        {"WINDOW", {{NULL}}, {DO_SCENE, DO_PAPER, DO_CODE, DO_GAME, DO_BOTTOM, DO_LARGER, DO_SMALLER, DO_USUAL_SIZE, DO_COMMANDS, DO_KEYS, DO_QUIT, COMMAND_COUNT}},
        {"PLAYING", {{"Paused: one tick back, or on", "Left, Right"}, {"Paused: a second", "Shift+Left, Right"}, {NULL}},
         {DO_PLAY, DO_PAUSE, DO_STEP, DO_STOP, DO_RESTART, DO_SLOWER, DO_FASTER, DO_BIG_PICTURE, COMMAND_COUNT}},
        {"WRITING", {{"Complete a word", "Ctrl+Space"}, {"Undo, redo", "Ctrl+Z, Ctrl+Y"}, {"Double a line", "Ctrl+D"}, {"Move lines", "Alt+Up, Alt+Down"}, {"Indent, and back", "Tab, Shift+Tab"}, {NULL}},
         {DO_FIND, DO_REPLACE, DO_GO_TO_LINE, DO_COMMENT, COMMAND_COUNT}},
        {"BUILDING A ROOM",
         {{"Move, turn, scale with the mouse", "G, R, S"}, {"   along an axis; all but that one", "X, Y, Z; with Shift"}, {"   exactly so far; done; back", "1.5; Enter; Esc"}, {"The next handles", "W"}, {"Push by a step", "Arrows, PageUp, PageDown"},
          {"Snap on or off; for once", "N; hold Ctrl"}, {"Add something", "Shift+A"}, {"Name; the first of its values", "F2; Enter"}, {"Duplicate and move; beside it", "Shift+D; Ctrl+D"}, {"Copy, cut, paste", "Ctrl+C, X, V"}, {"Delete", "X, Del"},
          {"Hide or show; show all hidden", "H; Alt+H"}, {"Usual place, turn, size", "Alt+G, Alt+R, Alt+S"}, {"Take off its parent", "Alt+P"}, {"A value back to the usual one", "Alt+Backspace"},
          {"Choose all, nobody, the others", "A, Alt+A, Ctrl+I"}, {"Choose one more, or one less", "Shift+click"}, {"Choose the next, the last", "Tab, Shift+Tab"}, {NULL}},
         {COMMAND_COUNT}},
        {"THE VIEW OF A ROOM",
         {{"Turn", "Middle button"}, {"Push", "Shift + middle button"}, {"Nearer, farther", "Wheel, Ctrl + middle"}, {"From the front, right, above", "Pad 1, 3, 7"}, {"From the other side", "Pad 9, Ctrl + 1, 3, 7"},
          {"Turn by 15 degrees", "Pad 4, 6, 8, 2"}, {"With perspective or without", "Pad 5"}, {"As the game sees it", "Pad 0"}, {"Show who is chosen; all of it", "F; Home"}, {"Look around, and fly", "Right button + W, A, S, D"}, {"Lines and shapes", "Shift+Alt+Z"}, {NULL}},
         {COMMAND_COUNT}},
        {"LAYING OUT A PAPER",                             // on the Document screen in place of the two above
         {{"Choose, text, field, picture", "V, T, E, P"}, {"Box, line, region", "B, L, R"}, {"Move by 1, or by 10", "Arrows, Shift+Arrows"}, {"Snap on or off; not for once", "N; hold Ctrl"}, {"Keep the shape, or go straight", "Hold Shift"},
          {"Type in place", "Double click, Enter"}, {"Duplicate", "Shift+D, Ctrl+D"}, {"Copy, cut, paste", "Ctrl+C, X, V"}, {"Delete", "X, Del"}, {"Nearer, farther away", "Ctrl+PageUp, PageDown"}, {"Choose the next, the last, all", "Tab, Shift+Tab, Ctrl+A"}, {NULL}},
         {COMMAND_COUNT}},
        {"THE VIEW OF A PAPER",
         {{"Nearer, farther", "Wheel"}, {"Push", "Middle button"}, {"Show all of the paper", "F"}, {"As in the game", "G"}, {"The lens", "Space"}, {"The page before, the next page", "PageUp, PageDown"}, {NULL}},
         {COMMAND_COUNT}},
    };
    enum { GROUP_COUNT = 6, ROW = 22, TITLE = 24, HIGH = 2 * (TITLE + 10) + 29 * ROW, COLUMNS = 3, WIDE = 330, BETWEEN = 36 };
    Rect r, columns[COLUMNS];
    if (!ui_dialog("Keys", COLUMNS * WIDE + (COLUMNS - 1) * BETWEEN + 40, HIGH + 130, &r)) return;
    Rect buttons = ui_cut_bottom(&r, 30);
    ui_cut_bottom(&r, 12);
    r = ui_scroll(r, "keys", HIGH);                         // a small window shows a part
    const float wide = (r.w - (COLUMNS - 1) * BETWEEN) / COLUMNS;
    for (int i = 0; i < COLUMNS; i++) columns[i] = (Rect){roundf(r.x + (float)i * (wide + BETWEEN)), r.y, floorf(wide), r.h};
    for (int at = 0; at < GROUP_COUNT; at++) {
        const int g = at >= 4 && e->screen == SCREEN_PAPER ? at + 2 : at;
        Rect *column = &columns[at / 2], title = ui_cut_top(column, TITLE);
        ui_text_font(title, FONT_BOLD, 12, GROUPS[g].title, UI_FAINT, UI_LEFT);
        for (int i = 0; GROUPS[g].commands[i] != COMMAND_COUNT; i++) {
            key_row(ui_cut_top(column, ROW), COMMANDS[GROUPS[g].commands[i]].name, COMMANDS[GROUPS[g].commands[i]].keys);
        }
        for (int i = 0; GROUPS[g].extra[i][0]; i++) {
            key_row(ui_cut_top(column, ROW), GROUPS[g].extra[i][0], GROUPS[g].extra[i][1]);
        }
        ui_cut_top(column, 10);
    }
    ui_scroll_end();
    if (ui_button(ui_cut_right(&buttons, 92), "Close") || ui_key(UK_ESCAPE, 0) || ui_key(UK_ENTER, 0) || ui_key(UK_F12, 0)) end_dialog(e);
    ui_popup_end();
}

static void dialogs(Editor *e) {
    char text[PATH_IN + 32];
    switch (e->ask) {
    case ASK_NOTHING: break;
    case ASK_NEW: ed_new_dialog(e); break;
    case ASK_UNSAVED: unsaved_dialog(e); break;
    case ASK_KEYS: keys_dialog(e); break;
    case ASK_HISTORY: ed_history_dialog(e); break;
    case ASK_EXPORT: ed_export_dialog(e); break;
    case ASK_DELETE: delete_dialog(e); break;
    case ASK_CREATE:
        if (e->ask_path[0]) ed_text(text, sizeof text, "In the folder %s", e->ask_path);
        else ed_text(text, sizeof text, e->ask_kind ? "In the project's folder" : "Other scripts load it with require \"name\"");
        if (e->ask_kind == 2) ed_text(text, sizeof text, "An empty room, in the folder %s", e->ask_path);
        if (e->ask_kind == 3) ed_text(text, sizeof text, "An empty paper, in the folder %s", e->ask_path);
        name_dialog(e, e->ask_kind == 3 ? "New document" : e->ask_kind == 2 ? "New scene" : e->ask_kind ? "New folder" : "New script", text, "Create", ed_create);
        break;
    case ASK_RENAME:
        ed_text(text, sizeof text, "New name for %s", ed_file_name(e->ask_path));
        name_dialog(e, "Rename", text, "Rename", ed_rename);
        break;
    }
}

// ---- a frame ----
static void layout(Editor *e) {
    Rect all = {0, 0, e->ui.w, e->ui.h};
    e->play.visible = e->scene.visible = e->paper.visible = false;
    if (!e->has_project) {
        ed_start_screen(e, all);
        return;
    }
    top_bar(e, ui_cut_top(&all, 44));
    status_bar(e, ui_cut_bottom(&all, 26));
    all.x += GAP, all.w -= 2 * GAP;
    const bool wide = e->wide && e->screen == SCREEN_GAME, right = !wide && (e->screen == SCREEN_CODE || e->screen == SCREEN_GAME);
    const bool values = e->screen == SCREEN_SCENE || e->screen == SCREEN_PAPER;
    const float most = fmaxf(all.w * 0.4f, 170);
    // What nobody has chosen follows the window: more room for the middle in a small one, whole signatures in a large one.
    float left_w = e->left_w > 0 ? e->left_w : e->ui.w < 1400 ? 184 : 220, right_w = e->right_w > 0 ? e->right_w : e->ui.w < 1000 ? 264 : e->ui.w < 1900 ? 290 : 320;
    float bottom_h = e->bottom_h > 0 ? e->bottom_h : e->ui.w < 1400 ? 104 : 150;
    if (values) {                                          // first of all: a field that loses the keyboard to a press elsewhere is about who was chosen until now
        right_w = fminf(right_w, most);
        Rect dock = ui_cut_right(&all, right_w);
        if (ui_splitter(ui_cut_right(&all, GAP), "right", true, &right_w, -1, 210, most)) e->right_w = right_w;
        ed_inspect_dock(e, dock);
    }
    if (!wide) {
        left_w = fminf(left_w, most);
        Rect dock = ui_cut_left(&all, left_w);
        if (ui_splitter(ui_cut_left(&all, GAP), "left", true, &left_w, 1, 150, most)) e->left_w = left_w;
        if (values) {                                      // the things of the room above the files: from there they are dragged in
            float things_h = e->things_h > 0 ? e->things_h : dock.h * 0.6f;
            const float high = fmaxf(dock.h - 120, 100);
            things_h = fminf(things_h, high);
            if (e->screen == SCREEN_SCENE) ed_things_dock(e, ui_cut_top(&dock, things_h));
            else ed_layers_dock(e, ui_cut_top(&dock, things_h));
            if (ui_splitter(ui_cut_top(&dock, GAP), "things", false, &things_h, 1, 100, high)) e->things_h = things_h;
        }
        ed_files_dock(e, dock);
    }
    if (right) {
        right_w = fminf(right_w, most);
        Rect dock = ui_cut_right(&all, right_w);
        if (ui_splitter(ui_cut_right(&all, GAP), "right", true, &right_w, -1, 190, most)) e->right_w = right_w;
        if (e->screen == SCREEN_GAME) ed_state_dock(e, dock);
        else if (e->play.on) {
            ed_game_preview(e, ui_cut_top(&dock, roundf(dock.w * 9 / 16) + 30));
            ui_cut_top(&dock, GAP);
            ed_help_dock(e, dock);
        } else ed_help_dock(e, dock);
    }
    if (!wide && *ed_bottom(e)) {
        const float high = fmaxf(all.h * 0.6f, 80);
        bottom_h = fminf(bottom_h, high);
        Rect dock = ui_cut_bottom(&all, bottom_h);
        if (ui_splitter(ui_cut_bottom(&all, GAP), "bottom", false, &bottom_h, -1, 80, high)) e->bottom_h = bottom_h;
        bottom_dock(e, dock);
    }
    switch (e->screen) {
    case SCREEN_SCENE: ed_scene_screen(e, all); break;
    case SCREEN_PAPER: ed_paper_screen(e, all); break;
    case SCREEN_CODE: ed_code_screen(e, all); break;
    case SCREEN_GAME: ed_game_screen(e, all); break;
    case SCREEN_COUNT: break;
    }
}

static void take_input(Editor *e, const EditorInput *in) {
    e->scale = in->scale * e->zoom;
    e->seconds = e->last_ns ? fminf((float)((double)(in->now_ns - e->last_ns) * 1e-9), 2) : 0;
    e->last_ns = in->now_ns;
    e->clock += e->seconds;
    const float unit = 1 / e->scale;
    uint32_t n = in->event_count < PLAT_EVENTS ? in->event_count : PLAT_EVENTS;
    bool moved = e->ui.x != in->mouse_x * unit || e->ui.y != in->mouse_y * unit || e->ui.w != (float)in->width * unit || e->ui.h != (float)in->height * unit;
    for (uint32_t i = 0; i < n; i++) {
        const PlatEvent *p = &in->events[i];
        bool wheel = p->kind == EVENT_WHEEL;
        e->events[i] = (UiEvent){.kind = p->kind, .button = p->button, .clicks = p->clicks, .mods = p->mods, .key = p->key, .keypad = p->keypad, .repeat = p->repeat,
                                 .x = wheel ? p->x : p->x * unit, .y = wheel ? p->y : p->y * unit, .text = p->text};
    }
    e->ui = (UiInput){.events = e->events, .count = n, .x = in->mouse_x * unit, .y = in->mouse_y * unit,
                      .w = (float)in->width * unit, .h = (float)in->height * unit, .scale = e->scale, .seconds = e->seconds, .mods = in->mods};
    if (n || moved || in->in.resized) e->awake = 3;        // a widget may answer one frame later
    else if (e->awake) e->awake--;
}

static void outside(Editor *e, const EditorInput *in) {    // what comes from the system
    char folder[ED_PATH];
    if (e->folder_for && plat_folder_answer(folder, sizeof folder)) {
        if (e->folder_for == FOLDER_OPEN) ed_leave(e, THEN_OPEN, folder);
        else if (e->folder_for == FOLDER_MOVED) ed_project_moved(e, folder);
        else if (e->folder_for == FOLDER_EXPORT) ed_copy(e->export.to, sizeof e->export.to, folder);
        else ed_copy(e->ask_path, sizeof e->ask_path, folder);
        e->folder_for = FOLDER_NOBODY;
        e->awake = 3;
    }
    for (uint32_t i = 0; i < e->ui.count; i++)             // a folder was dropped on the window
        if (e->events[i].kind == UI_FILE && e->events[i].text && plat_is_folder(e->events[i].text) && !e->ask) ed_leave(e, THEN_OPEN, e->events[i].text);
    if (in->in.quit && e->ask != ASK_UNSAVED && !ed_inspect_waits(e, DO_QUIT)) ed_leave(e, THEN_QUIT, "");      // a value that is typed on the right is taken first
}

bool editor_frame(Editor *e, const EditorInput *in) {
    take_input(e, in);
    if (e->status_for > 0) e->status_for -= e->seconds;
    if (e->status_tab[0] && (!ed_tab(e) || strcmp(ed_tab(e)->path, e->status_tab) != 0)) e->status_for = 0;         // what was done in a scene is no news in another one
    draw_list_clear(&e->list);
    text_make_room();                                      // before the first text_layout of the frame, and session_draw comes after the last
    ui_begin(&e->list, &e->ui);
    ed_grab_frame(e);                                      // before anybody else gets a key or the mouse
    outside(e, in);
    shortcuts(e);
    ed_files_frame(e);
    ed_assets_frame(e);
    ed_export_frame(e);
    ed_code_frame(e);
    e->small.shown_count = 0;
    layout(e);
    if (e->scene.later >= 0) {                             // see ed_inspect_waits
        const Command command = (Command)e->scene.later;
        e->scene.later = -1;
        e->awake = 3;
        ed_do(e, command);
    }
    palette(e);
    dialogs(e);
    if (e->paper.visible && (!ed_paper(e) || !ed_paper_open(e)->placed)) e->paper.visible = false;                 // a key or a dialog has brought another file to the front since
    if (ui_refused()[0]) ed_status(e, SAY_BAD, ui_refused());
    ui_end();
    draw_list_finish(&e->list);
    ed_play_frame(e, in);
    ed_room_frame(e);
    ed_view_frame(e);
    ed_small_frame(e);
    Play *p = &e->play;
    p->room = p->visible && session_has_room(p->session);
    if (p->visible) gpu_resize(e->view, (uint32_t)p->width, (uint32_t)p->height);
    if (p->room) ed_room_size(e, p->width, p->height);
    const SceneView *s = &e->scene;
    if (s->visible) gpu_resize(e->view, (uint32_t)s->width, (uint32_t)s->height), ed_room_size(e, s->width, s->height);
    if (e->paper.visible) gpu_resize(e->view, (uint32_t)e->paper.width, (uint32_t)e->paper.height);
    if (ui_busy()) e->awake = e->awake ? e->awake : 1;
    return !e->quit;
}

// As ship_card: once is nothing, after a second the driver was restarted or the card is gone, and with it every picture of this program.
bool editor_card(Editor *e, bool lost, uint64_t now_ns) {
    static const uint64_t GONE_NS = 1000000000;
    if (!lost) {
        if (e->blind) ed_say(e, SAY_NOTE, "The graphics card answers again");
        e->blind = false;
        return true;
    }
    if (!e->blind) {
        e->blind = true;
        e->blind_ns = now_ns;
        ed_text(e->status, sizeof e->status, "the graphics card does not answer: %s", gpu_error());
        plat_log(e->status);
        ed_keep_all(e);                                    // now, for whoever sees nothing may switch the computer off
    }
    if (now_ns - e->blind_ns < GONE_NS) return true;
    e->ends_blind = true;
    e->homeless = ed_keep_all(e);                          // and what was typed since
    return false;
}

void editor_farewell(const Editor *e, char *out, size_t cap) {
    char work[ED_PATH + 200];
    if (e->homeless) ed_text(work, sizeof work, "%d of your files had changes that could not be kept, because nothing can be written into %s.", e->homeless, e->settings_folder);
    else if (ed_unsaved(e)) ed_text(work, sizeof work, "Your work is safe: what you had not saved was kept. Open the project again, and QGE asks whether you want it back.");
    else ed_text(work, sizeof work, "Your work is safe: all of it was saved.");
    ed_text(out, cap, "The graphics card stopped answering, so QGE has to end. %s\n\nThis happens when the driver of the card is updated or restarted, or when the card is too hot. Start QGE again. "
                      "If it happens often, install the newest driver of your graphics card.", work);
}

float editor_rest(const Editor *e) {
    const Play *p = &e->play;
    if (e->blind || e->awake || ed_view_moves(e) || p->goal != p->tick || (p->started && !p->paused && !p->broken)) return 0;
    float rest = ui_rest();
    if (e->has_project) rest = fminf(rest, e->look_in);
    if (e->status_for > 0) rest = fminf(rest, e->status_for < 0.6f ? 0 : e->status_for - 0.5f);
    if (e->room.clips_in > 0) rest = fminf(rest, e->room.clips_in);
    rest = fminf(rest, ed_assets_rest(e));
    if (ed_export_runs(e)) rest = fminf(rest, 0.05f);
    if (e->folder_for) rest = fminf(rest, 0.1f);           // the answer comes from another thread, without an event
    for (int i = 0; i < e->tab_count; i++) {
        if (e->tabs[i].check_in > 0) rest = fminf(rest, e->tabs[i].check_in);
        if (e->tabs[i].keep_in > 0) rest = fminf(rest, e->tabs[i].keep_in);
    }
    return fmaxf(rest, 0);
}

void editor_draw(Editor *e, GpuTexture target, int width, int height) {
    Play *p = &e->play;
    const DrawList *lists[3] = {&e->list, &e->desk, &e->lens};
    uint32_t count = 1;
    if (p->visible) {
        session_draw(p->session, p->alpha, p->view, p->width, p->height, p->cursor_x, p->cursor_y, &e->desk, &e->lens);
        count = e->lens.inst_count ? 3 : 2;
    }
    PaperView *sheet = &e->paper;                          // the third screen with a picture, and never together with the others
    if (sheet->visible) ed_sheet_draw(e), count = e->lens.inst_count ? 3 : 2;
    if (p->room) {                                         // under what the game draws, as in session/app.c
        session_draw_room(p->session, p->alpha, &e->room.list, e->room.art, (uint32_t)p->width, (uint32_t)p->height);
        const World *w = session_world(p->session);
        if (p->looked_at && (p->paused || p->broken) && world_index(w, p->looked_at) != NO_THING) ed_frame_thing(e, w, world_index(w, p->looked_at), UI_ACCENT, 72);
        draw3d_upload(&(View3D){.list = &e->room.list, .target = e->view, .w = (uint32_t)p->width, .h = (uint32_t)p->height, .scale = e->room.scale}, 1);
    }
    const SceneView *s = &e->scene;                        // never together with the game: they are two screens
    View3D views[2];                                       // the room, and a small picture for a list
    uint32_t view_count = 0;
    if (s->visible) views[view_count++] = (View3D){.list = &e->room.list, .target = e->view, .w = (uint32_t)s->width, .h = (uint32_t)s->height, .scale = e->room.scale};
    const uint32_t small = !p->room && ed_small_view(e, &views[view_count]) ? view_count++ : 2;
    if (view_count) draw3d_upload(views, view_count);
    draw2d_upload(lists, count);
    if (p->room || s->visible) draw3d_draw(0);
    if (small < 2) draw3d_draw(small), ed_small_keep(e);
    if (p->visible) {
        gpu_pass_begin(&(GpuPass){.color = e->view, .clear = {0, 0, 0, 1}, .keep = p->room});
        for (uint32_t i = 1; i < count; i++) draw2d_draw(i, (uint32_t)p->width, (uint32_t)p->height);
        gpu_pass_end();
    }
    if (sheet->visible) {
        gpu_pass_begin(&(GpuPass){.color = e->view, .clear = {0, 0, 0, 1}});
        for (uint32_t i = 1; i < count; i++) draw2d_draw(i, (uint32_t)sheet->width, (uint32_t)sheet->height);
        gpu_pass_end();
    }
    // The picture first and the interface on top, with a hole where the picture is: so menus and tips can lie over it.
    static const uint32_t back = UI_BACK;
    gpu_pass_begin(&(GpuPass){.color = target, .clear = {(float)(back & 255) / 255, (float)(back >> 8 & 255) / 255, (float)(back >> 16 & 255) / 255, 1}});
    if (p->visible) draw2d_picture(e->view, p->pixels_x, p->pixels_y, (float)p->width, (float)p->height, 0, 0, 1, 1, (uint32_t)width, (uint32_t)height);
    if (s->visible) draw2d_picture(e->view, s->pixels_x, s->pixels_y, (float)s->width, (float)s->height, 0, 0, 1, 1, (uint32_t)width, (uint32_t)height);
    if (sheet->visible) draw2d_picture(e->view, sheet->pixels_x, sheet->pixels_y, (float)sheet->width, (float)sheet->height, 0, 0, 1, 1, (uint32_t)width, (uint32_t)height);
    draw2d_draw(0, (uint32_t)width, (uint32_t)height);
    ed_small_draw(e, width, height);
    gpu_pass_end();
}

// ---- settings ----
static void usual_settings(Editor *e) {
    e->zoom = 1;
    e->code_size = 13;
    e->snap = true;
    e->snap_by = 0.25f, e->snap_turn = 15;
    e->bottom_open = true;
    e->maximised = true;
    // Who keeps the program on another drive than the documents does so because the first one is full.
    const char *documents = plat_documents_folder(), *here = plat_exe_folder();
    char drive[4] = {here[0], ':', '/', 0};
    if (here[0] && here[1] == ':' && documents[0] && documents[1] == ':' && here[0] != documents[0]) ed_join(e->projects_folder, sizeof e->projects_folder, drive, "QGE projects", "");
    else if (*documents) ed_join(e->projects_folder, sizeof e->projects_folder, documents, "QGE projects", "");
}

static void load_settings(Editor *e) {
    char path[ED_PATH];
    usual_settings(e);
    int64_t bytes = ed_join(path, sizeof path, e->settings_folder, "editor.txt", "") ? plat_read_file(path, e->buffer, FILE_BUFFER - 1) : -1;
    if (bytes < 0) return;
    e->buffer[bytes] = 0;
    const char *at = e->buffer, *end = e->buffer + bytes;
    const struct { const char *key; float *value, low, high; } NUMBERS[] = {
        {"zoom", &e->zoom, 0.6f, 3}, {"code", &e->code_size, 9, 32}, {"left", &e->left_w, 0, 800}, {"right", &e->right_w, 0, 800}, {"bottom", &e->bottom_h, 0, 900}, {"things", &e->things_h, 0, 2000},
        {"snap", &e->snap_by, 0.01f, 100}, {"snap_turn", &e->snap_turn, 0.1f, 180},
    };
    for (TextLine l = {0}; text_line(&at, end, &l);) {
        char value[ED_PATH];
        if (!l.key || l.value_bytes >= sizeof value) continue;
        memcpy(value, l.value, l.value_bytes);
        value[l.value_bytes] = 0;
        float number = 0;
        const char *digits = l.value;
        bool is_number = text_number(&digits, l.value + l.value_bytes, &number);
        for (size_t i = 0; i < sizeof NUMBERS / sizeof *NUMBERS; i++)
            if (is_number && text_is(l.key, l.key_bytes, NUMBERS[i].key)) *NUMBERS[i].value = fminf(fmaxf(number, NUMBERS[i].low), NUMBERS[i].high);
        if (text_is(l.key, l.key_bytes, "messages")) e->bottom_open = strcmp(value, "shown") == 0;
        if (text_is(l.key, l.key_bytes, "messages_scene")) e->room_bottom_open = strcmp(value, "shown") == 0;
        if (is_number && text_is(l.key, l.key_bytes, "looked")) e->looked = (uint8_t)fminf(fmaxf(number, 0), 63);
        if (text_is(l.key, l.key_bytes, "snapping")) e->snap = strcmp(value, "no") != 0;
        if (text_is(l.key, l.key_bytes, "maximised")) e->maximised = strcmp(value, "yes") == 0;
        if (text_is(l.key, l.key_bytes, "window")) {
            float w = 0, h = 0;
            digits = l.value;
            if (text_number(&digits, l.value + l.value_bytes, &w) && text_number(&digits, l.value + l.value_bytes, &h) && w >= 400 && h >= 300 && w < 20000 && h < 20000)
                e->window_w = (int)w, e->window_h = (int)h;
        }
        if (text_is(l.key, l.key_bytes, "projects") && value[0]) ed_copy(e->projects_folder, sizeof e->projects_folder, value);
        if (text_is(l.key, l.key_bytes, "recent") && value[0] && e->recent_count < MAX_RECENT) ed_copy(e->recent[e->recent_count++], ED_PATH, value);
    }
}

void ed_save_settings(Editor *e) {
    char text[(MAX_RECENT + 2) * (ED_PATH + 16) + 512], path[ED_PATH];
    size_t n = (size_t)snprintf(text, sizeof text,
                                "# What the QGE editor remembers. It may be deleted.\nzoom = %g\ncode = %g\nleft = %.0f\nright = %.0f\nbottom = %.0f\nthings = %.0f\nsnap = %g\nsnap_turn = %g\nsnapping = %s\n"
                                "messages = %s\nmessages_scene = %s\nlooked = %u\nmaximised = %s\nwindow = %d %d\nprojects = %s\n",
                                (double)e->zoom, (double)e->code_size, (double)e->left_w, (double)e->right_w, (double)e->bottom_h, (double)e->things_h, (double)e->snap_by, (double)e->snap_turn, e->snap ? "yes" : "no", e->bottom_open ? "shown" : "hidden",
                                e->room_bottom_open ? "shown" : "hidden", e->looked,
                                e->maximised ? "yes" : "no", e->window_w, e->window_h, e->projects_folder);
    for (uint32_t i = 0; i < e->recent_count; i++) n += (size_t)snprintf(text + n, sizeof text - n, "recent = %s\n", e->recent[i]);
    if (ed_join(path, sizeof path, e->settings_folder, "editor.txt", "") && !plat_write_file(path, text, n)) ed_say(e, SAY_BAD, "The settings could not be saved: %s", plat_error());
}

// ---- opening and closing ----
static bool load_fonts(Editor *e, Arena *a) {
    static const char *const NAMES[TEXT_MAX_FONTS] = {"noto-sans", "jetbrains-mono", "noto-sans-semibold", "lucide"};
    TextFont fonts[TEXT_MAX_FONTS];
    for (int i = 0; i < TEXT_MAX_FONTS; i++) {
        char path[ED_PATH];
        int64_t bytes = -1;
        void *blob = NULL;
        if (ed_join(path, sizeof path, plat_exe_folder(), "assets/fonts/", NAMES[i]) && ed_join(path, sizeof path, path, ".blob", "")) bytes = plat_file_size(path);
        if (bytes > 0) blob = arena_push(a, (size_t)bytes, 64);
        if (!blob || plat_read_file(path, blob, (size_t)bytes) != bytes) return ed_fail("a font is missing next to the program", path);
        fonts[i] = (TextFont){blob, (size_t)bytes};
    }
    return text_init_fonts(&e->permanent, fonts, TEXT_MAX_FONTS) || ed_fail("a font is damaged", "run ./check fast");
}

static void copy_text(const char *text) { plat_copy_text(text); }

static bool open_all(Editor *e, GpuBackend backend, void *window) {
    Arena *p = &e->permanent;
    char path[ED_PATH];
    if (!ed_join(path, sizeof path, plat_exe_folder(), "shaders/", "") || !gpu_init(backend, window, path)) return ed_fail("the graphics do not start", gpu_error());
    if (!load_fonts(e, p)) return false;
    DrawSources sources = {0};
    text_sources(&sources);
    if (!draw2d_init(MAX_INSTS + 2 * GAME_INSTS, MAX_XFORMS + 2 * GAME_XFORMS, MAX_CLIPS + 2 * GAME_CLIPS, &sources) || !draw2d_picture_init())
        return ed_fail("the graphics do not start", gpu_error());
    e->view = gpu_texture(1280, 720, 1, GPU_RGBA8, true, "game");
    if (!e->view.id || !ed_room_init(e)) return ed_fail("the graphics do not start", *gpu_error() ? gpu_error() : draw3d_error());
    bool ok = draw_list_init(&e->list, p, MAX_INSTS, MAX_XFORMS, MAX_CLIPS) && draw_list_init(&e->desk, p, GAME_INSTS, GAME_XFORMS, GAME_CLIPS) &&
              draw_list_init(&e->lens, p, GAME_INSTS, GAME_XFORMS, GAME_CLIPS);
    e->entries = PUSH_ARRAY(p, Entry, MAX_ENTRIES);
    e->all = PUSH_ARRAY(p, Entry, MAX_ENTRIES);
    e->buffer = arena_push_zero(p, FILE_BUFFER, 64);
    e->out = arena_push_zero(p, OUT_BYTES, 64);
    e->listing = arena_push_zero(p, LISTING, 64);
    e->messages = PUSH_ARRAY(p, Message, MAX_MESSAGES);
    e->problems = PUSH_ARRAY(p, Problem, MAX_PROBLEMS);
    e->state_text = arena_push_zero(p, STATE_TEXT, 64);
    e->rows = PUSH_ARRAY(p, StateRow, STATE_ROWS);
    e->seen = PUSH_ARRAY(p, Seen, STATE_ROWS);
    ok &= e->entries && e->all && e->buffer && e->out && e->listing && e->messages && e->problems && e->state_text && e->rows && e->seen;
    if (!ok) return ed_fail("not enough memory", "");
    ui_start(copy_text, plat_paste_text);
    load_settings(e);
    ed_look_at_recent(e);
    return ed_code_init(e);
}

Editor *editor_open(GpuBackend backend, void *window, const char *settings_folder) {
    const size_t room = FONT_ROOM + TEXT_ARENA_BYTES_FONTS + (size_t)(MAX_INSTS + 2 * GAME_INSTS) * 150 + (size_t)MAX_TABS * (TAB_CAP * 11 + 256 * 1024) + (size_t)SCENE_CAP * 13 + SCRIPT_MEMORY + OUT_BYTES + (16u << 20);
    Editor *e = plat_allocate(sizeof(Editor) + room);
    if (!e) {
        ed_fail("not enough memory", plat_error());
        return NULL;
    }
    e->permanent = arena_make((uint8_t *)e + sizeof(Editor) + 64, room - 64);
    e->tab = e->help_word = e->recent_at = e->scene.later = -1;
    e->screen = SCREEN_CODE;
    e->play.speed = SPEED_NORMAL;
    ed_copy(e->settings_folder, sizeof e->settings_folder, settings_folder);
    if (open_all(e, backend, window)) return e;
    editor_close(e);
    return NULL;
}

bool editor_project(Editor *e, const char *folder) { return ed_open_project(e, folder) || ed_fail(folder, e->ask_error); }

void editor_close(Editor *e) {
    if (!e) return;
    if (e->checker) ed_wait_for_draft(e);                  // the file thread reads from this memory
    if (e->has_project) ed_close_project(e);
    for (int i = 0; i < e->tab_count; i++) ed_leave_draft(&e->tabs[i]), ed_scene_forget(e, &e->tabs[i]), ed_paper_forget(e, &e->tabs[i]);                // they have memory of their own, also when the project went another way
    if (e->checker) ed_save_settings(e);                   // only when everything was opened
    ed_play_close(e);
    ed_scene_close(e);
    ed_paper_close(e);
    if (e->room.block) ed_room_close(e);
    gpu_shutdown();
    text_init(&e->permanent, "", 0);                       // refused, which makes it forget the fonts: they lie in the memory that goes now
    letters_free();
    if (e->checker) script_destroy(e->checker);
    plat_free(e);
}

// ---- the program ----
static int stop(void) {
    plat_stop_message("The QGE editor does not start", error_text);
    return 1;
}

int editor_main(const char *folder) {
    if (!plat_init(PLAT_SDL3, "QGE", 1440, 900, true)) {   // hidden until it knows its size
        ed_fail("no window", plat_error());
        return stop();
    }
    app_splash("QGE", "Quietide Games Engine");
    Editor *e = editor_open(GPU_SDL3, plat_window(), plat_save_folder());
    if (!e) return stop();
    plat_leave_console();
    e->hears = HEARS_SPEAKERS;
    ed_copy(e->program, sizeof e->program, plat_exe_path());
    gpu_seal();
    plat_place_window(e->window_w, e->window_h, e->maximised);
    if (folder && !editor_project(e, folder)) ed_status(e, SAY_BAD, e->ask_error);
    float scale = 0;
    bool card = true;
    while (card) {
        gpu_await();
        EditorInput in = {.in = plat_poll(), .now_ns = plat_now_ns(), .scale = plat_ui_scale()};
        in.event_count = plat_events(&in.events);
        plat_mouse(&in.mouse_x, &in.mouse_y);
        in.mods = plat_mods();
        if (in.scale != scale) plat_smallest_window((int)(SMALLEST_W * in.scale), (int)(SMALLEST_H * in.scale)), scale = in.scale;
        plat_size(&in.width, &in.height);
        if (in.width < 1 || in.height < 1) in.width = in.height = 1;
        if (!editor_frame(e, &in)) break;
        uint32_t w, h;
        if (gpu_begin(&w, &h)) {
            editor_draw(e, (GpuTexture){0}, (int)w, (int)h);
            gpu_end();
            app_splash_end();
        } else plat_sleep_ns(10000000);                    // minimised, or the card does not answer
        card = editor_card(e, gpu_lost(), in.now_ns);
        plat_cursor((PlatCursor)ui_cursor());
        plat_text_input(ui_wants_text());
        float rest = editor_rest(e);
        if (rest > 0) plat_wait((uint32_t)(fminf(rest, 10) * 1000) + 1);
    }
    e->maximised = plat_window_place(&e->window_w, &e->window_h);
    char text[ED_PATH + 700];
    if (!card) editor_farewell(e, text, sizeof text);
    editor_close(e);                                       // first: a second QGE that is started while the message stands there finds the drafts
    if (!card) plat_stop_message("QGE", text);
    plat_shutdown();
    return card ? 0 : 1;
}
