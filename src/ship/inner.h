// What the files of src/ship share. Not for other modules.
#ifndef QGE_SHIP_INNER_H
#define QGE_SHIP_INNER_H
#include "session/app.h"
#include "ship/ship.h"
#include "ui/ui.h"

// ---- saves.c: the files of the saved games. All of it waits for the disk: at the start, or on a page where nothing moves ----
enum { SAVE_PLACES = 3, SAVE_PATH = 1024 };
enum { SAVE_NONE = -1, SAVE_BUSY = -2, SAVE_DAMAGED = -3 };                 // what save_read says instead of its bytes. Busy: it is there, and nobody can read it now. Then nothing may be written over it
typedef struct { bool there, readable; uint32_t ticks; char day[11]; } SavedGame;           // there, but not readable: damaged, or somebody holds it
bool    save_path(char out[SAVE_PATH], const char *folder, int place);     // 0: save.qgs, 1: save-2.qgs
bool    save_before(char out[SAVE_PATH], const char *path);                // where the one before lies
int64_t save_read(const char *path, void *dst, size_t cap, int tries);
bool    save_put_aside(const char *path);
void    save_look(SavedGame *out, const char *folder, int place, void *buffer, size_t cap);
int     save_newest(const char *folder);                    // the place that was written last, 0 when there is none
extern uint64_t save_pause_ns;                            // between two tries to read a file that somebody holds. A test does not want to wait for so long
bool    save_erase(const char *folder, int place);         // for good, with the one before. False: something of it is still there

// ---- settings.c: what the player likes. No part of the game's state, of a save or of a replay ----
enum { SETTINGS_BYTES = 4096 };
typedef struct {
    float       sound, music, shake;                       // 0 to 1
    bool        full;                                      // the whole screen
    char        language[16];                              // "de" for languages/de.txt, "-" = as the game was written, "" = that of the computer
    int         place;                                     // which saved game is in use, 0 to SAVE_PLACES - 1
    int         left;                                      // the last one that this version could not open, 1 to SAVE_PLACES, 0 = none. As long as it is there, the page of the saved games is, too
    uint32_t    game[SAVE_PLACES];                         // a number for the scripts that wrote each of them, 0 = nobody knows
    PlatBinding keys[CONTROL_COUNT];                       // that of CONTROL_MENU stays as it is, so there is always a way back
} Settings;
void   settings_usual(Settings *s);
void   settings_read(Settings *s, const char *text, size_t bytes);         // over what is there. Any bytes are safe input: a line that makes no sense is passed over, and no control loses its last key
size_t settings_write(const Settings *s, char *out, size_t cap);           // 0 = it does not fit; SETTINGS_BYTES always do
void   settings_apply(const Settings *s, Session *session);                // the volumes, the shake and the keys. The window is for whoever has one

// ---- awards.c: which of game.achievements the player has ----
enum { AWARDS_BYTES = 16 * 1024, AWARDS_WAIT = 16 };
typedef struct {
    const Achievement *list;
    uint32_t count;
    bool     done[ACHIEVEMENTS], changed, unread;          // unread: the file is there, and it could not be read
    char     path[1024], text[AWARDS_BYTES], going[AWARDS_BYTES];
    size_t   bytes;
    int32_t  request;                                      // -1 = none
} Awards;
void     awards_open(Awards *a, const char *path, const Achievement *list, uint32_t count);        // any bytes are safe input
bool     awards_add(Awards *a, uint32_t i);                // true: it is new
uint32_t awards_count(const Awards *a);
void     awards_keep(Awards *a);                           // once in a frame: what is new goes to the disk
void     awards_close(Awards *a);
// ---- steam.c: the same for Steam, and its overlay, if its library lies in `folder`. Without it these do nothing ----
void steam_open(const char *folder);
bool steam_frame(Awards *a, uint64_t now_ns);              // true: its overlay has just opened over the game
void steam_close(void);

// ---- pause.c: the pages that lie over the game ----
typedef enum { PAGE_PAUSE, PAGE_KEYS, PAGE_BOTH, PAGE_AGAIN, PAGE_BROKEN, PAGE_LICENCES, PAGE_AWARDS, PAGE_SAVES, PAGE_ERASE } Page;     // both: one key for two things? again: a new game? erase: a saved one?
typedef enum { WISH_NOTHING, WISH_GO_ON, WISH_LAST_SAVE, WISH_NEW_GAME, WISH_FULL, WISH_SHOW_FOLDER, WISH_QUIT,
               WISH_SEE_SAVES, WISH_GO_TO, WISH_ERASE } Wish;                 // the last two: that of Pause.pick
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
    const char *note;                                      // the same, until the player goes on: what became of the saved game when it was loaded
    int         places, place;                             // how many saved games there can be, 1 = no such page; the one that is played
    uint32_t    ticks;                                     // how long that one was played
    bool        keeps;                                     // a new game takes something of the old one along
    SavedGame   saved[SAVE_PLACES];                        // as they were when the page was opened
    int         pick;                                      // the one that a wish is about
    bool        used[CONTROL_COUNT];                       // the game asks for this action
    const Awards *awards;                                  // NULL = the game has none, and no such page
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
    bool        cut;                                       // a line of the page was too long even in small letters. A test looks at it
    bool        waits_pad;                                 // for a button of the gamepad
    uint16_t    both;                                      // the key that two controls would have
    PlatControl one, other;                                // one: wants it, other: has it
    float       mouse_x, mouse_y;                          // of the last frame
    bool        opened;                                    // the page is new. Where the mouse lay before is no choice
    int         steered_x, steered_y;
    uint64_t    steer_ns, last_ns;
    UiEvent     events[PLAT_EVENTS];
} Pause;
Session  *ship_session(Ship *s);                                             // ship.c, for tests
Settings *ship_settings(Ship *s);
const Pause *ship_pause(const Ship *s);
const char *ship_tells(const Ship *s);                                        // what lies over the game for some seconds, "" = nothing
bool      ship_writes(const Ship *s);                                         // the game, the settings or the log is on its way to the disk

void pause_open(Pause *p, Page page);
void award_frame(Pause *p, const Achievement *a, float seconds, const PauseInput *in, DrawList *list);          // one that was just earned, over the game: so long it is there already
void keys_text(const PlatBinding *b, bool pad, char out[96]);               // what the page of the keys says: "Space / K"
Wish pause_frame(Pause *p, const PauseInput *in, DrawList *list);          // one frame of it, drawn into the list. After ui_start
#endif
