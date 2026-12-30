// Buttons, fields, lists and menus, drawn with draw2d. Immediate mode: a widget is a function call. It draws itself, and its
// result says what the person did to it in this frame. Nothing has to be created, connected or destroyed.
//
//   if (ui_button(ui_cut_top(&r, 28), "Save")) save();
//
// All sizes are in units of 1/96 inch: ui_begin gets how many pixels that is. A widget is recognised in the next frame by its
// text and by the ids pushed around it, so two buttons with one name in one place need ui_push.
#ifndef QGE_UI_H
#define QGE_UI_H
#include "base/base.h"
#include "draw2d/draw2d.h"
#include "text/text.h"

// ---- rectangles: a window is cut into parts, and every part into smaller ones ----
typedef struct { float x, y, w, h; } Rect;
Rect ui_cut_left(Rect *r, float size);                     // returns the part, *r keeps the rest
Rect ui_cut_right(Rect *r, float size);
Rect ui_cut_top(Rect *r, float size);
Rect ui_cut_bottom(Rect *r, float size);
Rect ui_inset(Rect r, float by);
Rect ui_middle(Rect r, float w, float h);                  // of this size, in the middle of r
bool ui_inside(Rect r, float x, float y);

// ---- colours ----
#define UI_RGBA(r, g, b, a) ((uint32_t)(r) | (uint32_t)(g) << 8 | (uint32_t)(b) << 16 | (uint32_t)(a) << 24)
#define UI_RGB(hex) UI_RGBA((hex) >> 16 & 255, (hex) >> 8 & 255, (hex) & 255, 255)
uint32_t ui_fade(uint32_t color, float alpha);
#define UI_BACK    UI_RGB(0x141518)                        // behind everything
#define UI_PANEL   UI_RGB(0x1C1E22)
#define UI_RAISED  UI_RGB(0x282B31)                        // buttons
#define UI_HOVER   UI_RGB(0x343840)
#define UI_FIELD   UI_RGB(0x111215)                        // where one can type
#define UI_LINE    UI_RGB(0x2F333A)
#define UI_TEXT    UI_RGB(0xE2E0DA)
#define UI_DIM     UI_RGB(0xAEB0B2)
#define UI_FAINT   UI_RGB(0x8A8D93)
#define UI_OFF     UI_RGB(0x70747B)                        // line numbers, and what is not ready
#define UI_ACCENT  UI_RGB(0xD9A441)                        // brass, like the ring of the lens
#define UI_ON      UI_RGB(0x1A1408)                        // text on the accent colour
#define UI_RED     UI_RGB(0xE5605A)
#define UI_GREEN   UI_RGB(0x63B56A)
#define UI_BLUE    UI_RGB(0x5C9DF0)
#define UI_CHOSEN  UI_RGBA(0xD9, 0xA4, 0x41, 52)

// ---- a frame ----
typedef enum { UI_KEY, UI_KEY_UP, UI_TYPED, UI_BUTTON, UI_BUTTON_UP, UI_WHEEL, UI_FILE } UiEventKind;   // the same numbers as PlatEventKind
enum { UI_SHIFT = 1, UI_CTRL = 2, UI_ALT = 4 };
enum {
    UK_BACKSPACE = 8, UK_TAB = 9, UK_ENTER = 13, UK_ESCAPE = 27, UK_DELETE = 127,
    UK_LEFT = 256, UK_RIGHT, UK_UP, UK_DOWN, UK_HOME, UK_END, UK_PAGE_UP, UK_PAGE_DOWN, UK_F1, UK_F12 = UK_F1 + 11,
};
typedef struct {
    uint8_t  kind, button, clicks, mods;
    uint16_t key;
    bool     repeat, used;                                 // used: a widget took it
    char     keypad;                                       // which key of the number pad, as in PlatEvent; 0 = none
    float    x, y;                                         // units, like everything here; the wheel in steps
    const char *text;
} UiEvent;
typedef struct {
    UiEvent *events;
    uint32_t count;
    float    x, y, w, h, scale;                            // mouse and window, in units; pixels per unit
    float    seconds;                                      // since the last frame, for things that blink or slide
    uint8_t  mods;                                         // held now, for frames in which nothing happened but the mouse moved
} UiInput;
typedef enum { UI_CURSOR_ARROW, UI_CURSOR_TEXT, UI_CURSOR_HAND, UI_CURSOR_SIZE_X, UI_CURSOR_SIZE_Y, UI_CURSOR_MOVE } UiCursor;

void     ui_start(void (*copy)(const char *text), const char *(*paste)(void));        // once; the clipboard
void     ui_begin(DrawList *l, const UiInput *in);
void     ui_end(void);
UiCursor ui_cursor(void);                                  // what the mouse should look like now
bool     ui_wants_text(void);                              // a text field has the keyboard
bool     ui_wants_keys(void);                              // the same, or a menu is open: shortcuts without Ctrl must wait
bool     ui_busy(void);                                    // something is being dragged or is moving: draw the next frame soon
float    ui_rest(void);                                    // for how many seconds nothing will change by itself: until the caret blinks, a tip appears
// Takes a key if it was pressed and nobody else took it. mods must match exactly.
bool     ui_key(uint16_t key, uint8_t mods);

// ---- names ----
typedef uint32_t UiId;
void ui_push(const void *what, uint32_t bytes);            // everything until ui_pop belongs to this
void ui_push_number(uint32_t n);
void ui_pop(void);
UiId ui_id(const char *name);

// ---- drawing ----
void  ui_fill(Rect r, uint32_t color, float radius);
void  ui_frame(Rect r, uint32_t color, float radius, float width);
void  ui_shadow(Rect r, float soft);
void  ui_line(float x0, float y0, float x1, float y1, float width, uint32_t color);
typedef enum { UI_LEFT, UI_CENTRE, UI_RIGHT } UiAlign;
enum { UI_SIZE = 13, UI_ROW = 26 };                        // letters; a line of widgets
void  ui_text(Rect r, const char *text, uint32_t color, UiAlign align);                // one line, cut off with "..." when it does not fit
void  ui_text_font(Rect r, uint32_t font, float size, const char *text, uint32_t color, UiAlign align);
void  ui_text_end(Rect r, float size, const char *text, uint32_t color);               // a path: cut off at its start, because its end says more
float ui_paragraph(Rect r, const char *text, uint32_t color);                          // wraps; returns the height
float ui_width(uint32_t font, float size, const char *text);
void  ui_icon(Rect r, const char *icon, float size, uint32_t color);
void  ui_clip(Rect r);                                     // until ui_unclip; at most four inside each other
void  ui_unclip(void);
Rect  ui_visible(void);                                    // the clip in force
DrawList *ui_list(void);                                   // for drawing something of your own
uint16_t  ui_xform(void);
uint16_t  ui_clip_index(void);

// ---- the mouse, for widgets of your own ----
typedef struct { bool over, pressed, held, released, clicked, twice, right; float dx, dy; } UiMouse;
UiMouse ui_mouse(UiId id, Rect r);                         // clicked: pressed and let go inside. dx, dy: moved while held
void    ui_set_cursor(UiCursor cursor);
float   ui_wheel(Rect r);                                  // steps, if the mouse is over r and nobody inside took them
void    ui_take_mouse(void);                               // after ui_begin: no widget gets it in this frame. For something that goes with the mouse while no button is held
float   ui_mouse_x(void);
float   ui_mouse_y(void);
bool    ui_held(int button);
uint8_t ui_mods(void);                                     // Shift, Ctrl and Alt: of the last event in this frame, or as they are held now
void    ui_tip(UiId id, Rect r, const char *text);         // shown when the mouse rests here

// ---- widgets ----
bool ui_button(Rect r, const char *label);
bool ui_button_main(Rect r, const char *label);            // the one most people want
bool ui_button_icon(Rect r, const char *icon, const char *label, bool main);
typedef struct { uint32_t back, hover, icon, text; const char *keys; bool dot; } UiLook;       // keys: written small at the right end. dot: a round one in place of the icon
bool ui_button_look(Rect r, const char *icon, const char *label, const UiLook *look);
bool ui_icon_button(Rect r, const char *icon, const char *tip, bool on);
bool ui_tab(Rect r, const char *icon, const char *label, bool on);
bool ui_tab_color(Rect r, const char *icon, const char *label, bool on, uint32_t color);        // of icon and label; 0 = as usual
bool ui_check(Rect r, const char *label, bool *value);     // these return true when they changed the value
bool ui_choice(Rect r, const char *name, const char *const *options, uint32_t count, uint32_t *value);
bool ui_colour(Rect r, const char *name, float rgb[3], bool *steady);                  // a light: it may be brighter than white. steady: as for ui_number, may be NULL
bool ui_colour_hex(Rect r, const char *name, uint32_t *rgba, bool *steady);            // 0xRRGGBBAA: a patch that opens the mixer, and its hex to type
bool ui_slider(Rect r, const char *name, float *value, float low, float high);
typedef enum { UI_SAME, UI_CHANGED, UI_DONE, UI_GIVEN_UP } UiEdit;                     // done: Enter, or the keyboard went elsewhere
UiEdit ui_field(Rect r, const char *name, char *text, uint32_t cap, const char *hint);
UiEdit ui_field_path(Rect r, const char *name, char *text, uint32_t cap, const char *hint);     // without the keyboard, the end of the path shows
// A number that can be typed, or dragged sideways. `steady` is true from the first change to letting go: one step for undo.
bool ui_number(Rect r, const char *name, const char *label, uint32_t label_color, float *value, float step, float low, float high, bool *steady);
// A comma counts as a point. What is no number changes nothing, and what is too large becomes the most there can be. Both are said:
// Why something that was typed was not taken, or not as it was typed, in this frame. "" = everything was. For whoever has a line to say it.
const char *ui_refused(void);
// How the widgets from here on show their value, for lists of settings: as one that somebody has set; dim, because it is only the
// usual one; or "mixed", because it stands for several things that differ. A new frame starts with the first.
typedef enum { UI_GIVEN, UI_QUIET, UI_MIXED } UiShown;
void ui_show_as(UiShown how);
// A choice out of many, with small pictures and a search. ui_pick is the button, and true while its list is open: only then the
// items are needed, for ui_pick_list right after it. That returns the item somebody took, or -1. The list leaves room for the
// pictures and says where: `picture` is the whole place, `seen` the part of it that is not scrolled away, w = 0 when none is.
typedef struct { const char *name, *note, *icon; uint32_t color; Rect picture, seen; } UiPick;
bool ui_pick(Rect r, const char *name, const char *icon, uint32_t color, const char *text, const char *hint);
int  ui_pick_list(Rect r, const char *name, UiPick *items, uint32_t count, int now, float picture);   // now: the item that is taken now, -1 = none. picture: the side of a picture, 0 = the icons do

void ui_focus(const char *name);                           // gives a field the keyboard, with its text chosen
bool ui_has_focus(const char *name);
bool ui_focus_inside(Rect r);                              // the widget with the keyboard lies there, as of the last time it was drawn
void ui_caret_to_end(void);                                // of the field that has just got the keyboard: nothing in it is chosen any more
void ui_unfocus(void);
void ui_header(Rect r, const char *label);                 // the title of a panel
bool ui_fold(Rect r, const char *label, const char *note, bool *open);                 // the title of a group that can be closed; the note stands at its right end

typedef struct { bool clicked, twice, right, toggled, dragged, let_go; } UiRow;        // clicked when the button goes down, let_go when it comes up again and was not dragged
UiRow ui_row(Rect r, const char *name, float indent, const char *icon, uint32_t icon_color, const char *label, bool chosen, int open);   // open: -1 has nothing inside, 0 closed, 1 open; -2 no line of this list has, so there is no room for arrows

// A view that is smaller than what is in it. Draw the content into the returned rectangle, which is as high as told.
Rect  ui_scroll(Rect view, const char *name, float content_h);
void  ui_scroll_end(void);
void  ui_scroll_to(const char *name, float y, float h);    // so that this part of the content can be seen
bool  ui_splitter(Rect bar, const char *name, bool upright, float *value, float sign, float low, float high);   // drag to change *value

// For robots that test a program: every widget says where it is, and a robot asks for it by its label, tip or name.
void  ui_note(const char *label, Rect r);                  // for widgets of your own
bool  ui_find(const char *label, Rect *r);                 // in this frame

// ---- things on top: menus, lists of choices, dialogs ----
void ui_open(const char *name, float x, float y);          // now; x, y is its top left corner, moved until it fits
bool ui_popup(const char *name, float w, float h, Rect *inside);                       // true while it is open; then draw it, and ui_popup_end
void ui_popup_end(void);
void ui_close(void);                                       // the one being drawn, or all of them
bool ui_is_open(const char *name);
bool ui_item(Rect *r, const char *icon, const char *label, const char *keys, bool enabled);      // a line of a menu; closes it
void ui_item_line(Rect *r);
bool ui_dialog(const char *title, float w, float h, Rect *inside);                     // dims the rest; end with ui_popup_end. Esc is ui_key's

// ---- dragging something from one place to another ----
void ui_drag(uint32_t kind, const char *what, const char *icon);                       // when a row says dragged
const char *ui_drop(Rect r, uint32_t kind, bool *over);                                // the thing, when it is let go here
const char *ui_dragging(uint32_t kind);                    // what is on its way, NULL = nothing of this kind. Esc ends it

// ---- text with undo ----
typedef struct { uint32_t at, removed, added, group, bytes; } DocStep;                 // bytes: where its text starts in the journal
typedef struct {
    char     *text;                                        // always ends with a zero
    uint32_t  length, cap;
    uint32_t  caret, anchor;                               // the chosen text is between them
    uint32_t *lines, line_count, line_cap;                 // where each line starts
    uint8_t  *states;                                      // for colours: inside which long string or comment a line starts
    DocStep  *steps;
    char     *journal;
    uint32_t  step_count, step_now, step_cap, journal_used, journal_cap, group;
    uint32_t  version, saved_step;
    bool      never_saved, typing;                         // typing: letters that follow each other are one step
    float     scroll_x, scroll_y, wanted_column;
    bool      show_caret, centre;                          // scroll there in the next frame; centre: so that it has room on both sides
} TextDoc;
bool     doc_init(TextDoc *d, Arena *a, uint32_t cap);
bool     doc_set(TextDoc *d, const char *text, uint32_t length);                       // a file was loaded: no undo behind this
bool     doc_edit(TextDoc *d, uint32_t at, uint32_t remove, const char *add, uint32_t bytes);   // everything goes through here. False: no room
void     doc_step(TextDoc *d);                             // what follows is a new step for undo
bool     doc_undo(TextDoc *d);
bool     doc_redo(TextDoc *d);
void     doc_saved(TextDoc *d);
bool     doc_changed(const TextDoc *d);                    // differs from what was loaded or saved
uint32_t doc_line_of(const TextDoc *d, uint32_t at);
uint32_t doc_column_of(const TextDoc *d, uint32_t at);     // characters, not bytes
uint32_t doc_line_end(const TextDoc *d, uint32_t line);    // before the line break
uint32_t doc_next(const TextDoc *d, uint32_t at);          // the next and the last character
uint32_t doc_back(const TextDoc *d, uint32_t at);
void     doc_choose(TextDoc *d, uint32_t from, uint32_t to);
bool     doc_find(const TextDoc *d, const char *what, uint32_t from, bool backwards, bool any_case, uint32_t *found);   // goes round at the end

// ---- the code field ----
typedef struct { uint32_t line; const char *text; bool warning; } CodeMark;            // lines count from 1
typedef struct { const char *name, *detail, *help; } CodeWord;                         // for completion, sorted by name
typedef struct {
    const CodeMark *marks;
    uint32_t        mark_count;
    const CodeWord *words;
    uint32_t        word_count;
    const char     *find;                                  // marked wherever it stands; NULL = none
    float           size;                                  // of the letters
    bool            lua;                                   // colours and completion
} CodeStyle;
bool code_view(Rect r, const char *name, TextDoc *d, const CodeStyle *style);          // true when the text changed
// The keyboard for a text that somebody else draws, such as one on a paper. Give it ui_focus(name) once, then call this in every frame; r:
// where the text is. lines: Enter begins a new one, and Ctrl+Enter ends it. Done as soon as the keyboard goes elsewhere.
UiEdit ui_typing(const char *name, Rect r, TextDoc *d, bool lines);
bool   ui_caret(void);                                     // does the caret show right now?
bool code_jump(const char *name, TextDoc *d, uint32_t line);                           // to a line, in the middle of the view, and gives it the keyboard
void code_comment(TextDoc *d);                             // puts -- before the chosen lines, or takes it away
#endif
