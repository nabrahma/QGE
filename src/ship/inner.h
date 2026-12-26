// What the files of src/ship share. Not for other modules.
#ifndef QGE_SHIP_INNER_H
#define QGE_SHIP_INNER_H
#include "desk/app.h"
#include "ship/ship.h"
#include "ui/ui.h"

// ---- settings.c: what the player likes. No part of the game's state, of a save or of a replay ----
enum { SETTINGS_BYTES = 4096 };
typedef struct {
    float       sound, music, shake;                       // 0 to 1
    bool        full;                                      // the whole screen
    char        language[16];                              // "de" for languages/de.txt, "-" = as the game was written, "" = that of the computer
    uint32_t    game;                                      // a number for the scripts that wrote the saved game, 0 = nobody knows
    PlatBinding keys[CONTROL_COUNT];                       // that of CONTROL_MENU stays as it is, so there is always a way back
} Settings;
void   settings_usual(Settings *s);
void   settings_read(Settings *s, const char *text, size_t bytes);         // over what is there. Any bytes are safe input: a line that makes no sense is passed over, and no control loses its last key
size_t settings_write(const Settings *s, char *out, size_t cap);           // 0 = it does not fit; SETTINGS_BYTES always do
void   settings_apply(const Settings *s, Session *session);                // the volumes, the shake and the keys. The window is for whoever has one

// ---- pause.c: the pages that lie over the game ----
typedef enum { PAGE_PAUSE, PAGE_KEYS, PAGE_BOTH, PAGE_AGAIN, PAGE_BROKEN, PAGE_LICENCES } Page;     // both: one key for two things? again: a new game?
typedef enum { WISH_NOTHING, WISH_GO_ON, WISH_LAST_SAVE, WISH_NEW_GAME, WISH_FULL, WISH_SHOW_FOLDER, WISH_QUIT } Wish;
typedef struct {
    const PlatEvent *events;
    uint32_t         event_count;
    float            mouse_x, mouse_y;                     // pixels
    int              width, height;
    uint16_t         pressed;                              // plat_pressed
    int              steer_x, steer_y;                     // the small cross or the left stick of a gamepad: -1, 0 or 1, as long as it is held
    bool             gamepad;                              // it was used last
    uint64_t         now_ns;
} PauseInput;
typedef struct {
    const char *own_language;                              // what the language is called in which the game was written
    const char *title, *folder;                            // of the game; where its log lies
    bool        room, has_save;
    const char *trouble;                                   // stands at the bottom of the first page until it is over, NULL = none
    bool        used[CONTROL_COUNT];                       // the game asks for this action
    const char *licences;                                  // the text of that page, NULL = there is no such page
    App        *app;                                       // for its languages, and for what the lines are called in them. NULL = it has none
    Settings   *settings;
    bool        changed;                                   // the settings. Whoever saves them sets it back

    Page        page;
    int         chosen, side;                              // which line; which column of the keys, 0 or 1
    int         lines;                                     // of the page, when it was drawn last
    int         came_from, key_line;                       // the line of the first page, and of the keys, to go back to
    float       read_to;                                   // the first line of the licences that is to be seen
    int         waits;                                     // for a key: 1 + the control, 0 = for none
    bool        waits_pad;                                 // for a button of the gamepad
    uint16_t    both;                                      // the key that two controls would have
    PlatControl one, other;                                // one: wants it, other: has it
    float       mouse_x, mouse_y;                          // of the last frame
    int         steered_x, steered_y;
    uint64_t    steer_ns, last_ns;
    UiEvent     events[PLAT_EVENTS];
} Pause;
Session  *ship_session(Ship *s);                                             // ship.c, for tests
Settings *ship_settings(Ship *s);
const Pause *ship_pause(const Ship *s);
bool      ship_writes(const Ship *s);                                         // the game, the settings or the log is on its way to the disk

void pause_open(Pause *p, Page page);
Wish pause_frame(Pause *p, const PauseInput *in, DrawList *list);          // one frame of it, drawn into the list. After ui_start
#endif
