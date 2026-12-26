// Private to src/ui: what ui.c, widgets.c and code.c share.
#ifndef QGE_UI_STATE_H
#define QGE_UI_STATE_H
#include "ui/icons.h"
#include "ui/ui.h"

enum { MAX_CLIP_STACK = 32, MAX_ID_STACK = 32, MAX_KEPT = 1024, MAX_OPEN = 8, MAX_SCROLLS = 8, FIELD_BYTES = 1024, DRAG_BYTES = 256, MAX_NOTED = 512 };
enum { DEPTH_STEP = 16, DEPTH_DRAG = 4000, DEPTH_TIP = 4001 };

typedef struct { Rect r; uint16_t index; } ClipEntry;
typedef struct { UiId id; float x, y; bool seen, dialog; Rect r; int clips; } Open;       // r: where it was in the last frame
typedef struct { Rect view; UiId id; float content_h; int layer; } Scroll;
typedef struct { UiId id; float target, now; } Kept;                                      // scroll positions

typedef struct {
    DrawList   *l;
    UiInput     in;
    void      (*copy)(const char *text);
    const char *(*paste)(void);
    uint16_t    xform;
    ClipEntry   clips[MAX_CLIP_STACK];
    int         clip_count;
    UiId        ids[MAX_ID_STACK];
    int         id_count;
    Kept        kept[MAX_KEPT];

    UiId        active, focus, focus_next;                    // pressed; has the keyboard; gets it when it is drawn
    Rect        focus_at;                                     // where that widget is
    bool        focus_seen;                                   // a widget that is not drawn any more loses the keyboard
    int         focus_layer;                                  // and so does one of a menu that was closed
    uint8_t     held;                                         // bit per button
    bool        pressed[4], released[4];                      // in this frame, index 1 to 3
    uint8_t     clicks;                                       // of the press
    float       last_x, last_y, press_x, press_y;
    UiCursor    cursor;
    bool        busy, moved;                                  // moved: since the button went down
    float       blink;

    Open        open[MAX_OPEN];
    int         open_count, layer, mouse_layer;               // layer: being drawn. mouse_layer: the one under the mouse
    UiId        closed_by_press;
    Rect        cover, next_cover;                            // where the code field's list lies on top of everything, in the last frame and in this one
    Scroll      scrolls[MAX_SCROLLS];
    int         scroll_count;
    struct { UiId id; float y, h; } scroll_to;

    // the text field with the keyboard
    struct {
        uint32_t caret, anchor;
        float    scroll;
        bool     changed;
        char     before[FIELD_BYTES];                         // for Esc
        char     number[64];                                  // what is typed into a number
    } field;
    UiId        lost;                                         // the field that has just lost the keyboard
    bool        lost_changed;
    int         lost_age;                                     // frames
    UiId        last_field;
    bool        tab_forward, tab_back;

    char        refused[96];                                  // why something typed was not taken in this frame, see ui_refused

    UiId        number_drag;
    float       number_start, number_moved;

    struct { UiId id, wanted; float rest; char text[200]; Rect r; } tip;
    struct { uint32_t label; Rect r; } noted[MAX_NOTED];      // for ui_find
    uint32_t    noted_count;
    struct { uint32_t kind; char what[DRAG_BYTES], label[64]; const char *icon; bool given_up; } drag;                 // given_up: with Esc, until the button goes down again
    float       hsv[3];                                       // of the open colour field
    UiId        hsv_id;
    UiShown     shown;
    struct { char text[64]; uint32_t at; bool fresh; } pick;  // of the open list
} Ui;
extern Ui ui_state;

bool  ui_hit(Rect r);                                         // the mouse is over it, and nothing lies on top
void  ui_set_focus(UiId id);
void  ui_blink(void);                                         // the caret shows right now
bool  ui_caret_on(void);
Kept *ui_keep(UiId id);
bool  ui_eat(UiEvent *e);
#endif
