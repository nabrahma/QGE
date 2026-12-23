// Private to src/editor. One struct holds everything; every file has its part of the work.
#ifndef QGE_ED_H
#define QGE_ED_H
#include "assets/assets.h"
#include "desk/desk.h"
#include "draw2d/draw2d.h"
#include "editor/editor.h"
#include "script/qge_script.h"
#include "text/text.h"
#include "ui/icons.h"
#include "ui/ui.h"

enum {
    ED_PATH = 512, NAME_BYTES = 64, MAX_TABS = 16, TAB_CAP = 128 * 1024, MAX_ENTRIES = 2048, MAX_FOLDERS = 128, MAX_MESSAGES = 300, MESSAGE_BYTES = 300,
    MAX_WORDS = 256, WORD_TEXT = 48 * 1024, MAX_MARKS = 8, FILE_BUFFER = 2 << 20, MAX_RECENT = 12, STATE_TEXT = 256 * 1024,
};
enum { DRAG_FILE = 1 };

typedef enum { SCREEN_SCENE, SCREEN_PAPER, SCREEN_CODE, SCREEN_GAME, SCREEN_COUNT } Screen;
typedef enum { SAY_NOTE, SAY_GOOD, SAY_BAD, SAY_GAME } Say;

typedef struct { char path[256]; uint8_t depth; bool folder, open; } Entry;      // path: from the project folder, no '/' at the end
typedef struct {
    char     path[256];                                    // "" = free
    TextDoc  doc;
    uint64_t disk;                                         // hash of the file as we last saw it
    bool     conflict;                                     // it changed on disk while there were changes here
    bool     gone;
    CodeMark marks[MAX_MARKS];
    char     mark_text[MAX_MARKS][MESSAGE_BYTES];
    uint32_t mark_count, checked;                          // checked: the version that was looked at
    float    check_in;                                     // seconds
} Tab;

typedef struct { char text[MESSAGE_BYTES]; Say kind; uint32_t times; } Message;

// ---- the running game ----
enum { PLAY_TICKS = 60 * 60 * 20, PLAY_POINTS = 4096, PLAY_POINT_EVERY = 30, PLAY_POINT_BYTES = 48 << 20, STATE_BYTES = 512 * 1024 };
typedef struct { uint32_t tick, offset, bytes; } Point;    // a saved state after so many ticks
typedef struct {
    bool        on, paused, focus;                         // focus: the game gets keys and buttons
    void       *memory;
    Session    *session;
    SimRules    rules;
    SimClock    clock;
    InputQueue  queue;
    uint64_t    seed;
    uint32_t    tick, end;                                 // where we are, and how much is recorded
    InputFrame *inputs;
    Point      *points;
    uint32_t    first_point, point_count;                  // a ring
    uint8_t    *bytes;
    float       speed, alpha;
    int16_t     cursor_x, cursor_y;
    PlatView    view;
    Rect        shown;                                     // the picture in units
    int         width, height;                             // of the picture in pixels
    uint64_t    loaded;                                    // hash of the scripts it runs
    uint32_t    steps;                                     // asked for with the step button
    bool        said_error;
} Play;

struct Editor {
    void       *block;
    Arena       permanent;
    DrawList    list, desk, lens;
    GpuTexture  view;                                      // the game's picture
    uint32_t    view_w, view_h;
    UiInput     ui;
    UiEvent     events[PLAT_EVENTS];
    float       zoom;                                      // what the person chose, times the system's scale
    uint64_t    last_ns;
    float       seconds, clock;                            // of this frame; since the start

    // settings
    char        settings_folder[ED_PATH], recent[MAX_RECENT][ED_PATH], projects_folder[ED_PATH];
    uint32_t    recent_count;
    float       left_w, right_w, bottom_h;
    bool        bottom_open;

    // project
    bool        has_project;
    char        folder[ED_PATH];                           // ends with '/'
    char        name[NAME_BYTES];
    Entry      *entries;
    uint32_t    entry_count;
    uint32_t    open_folders[MAX_FOLDERS], open_folder_count;   // hashes of paths
    char        chosen_file[256];
    float       look_in;                                   // seconds until the folder is read again
    uint64_t    scripts_seen;                              // hash of names, sizes and times of the .lua files
    char       *buffer;                                    // FILE_BUFFER, for one file at a time
    char       *listing;

    Screen      screen;
    Tab        *tabs;
    int         tab;                                       // -1 = none
    float       code_size;
    bool        find_open, find_focus, replace_open;
    char        find[128], replace[128];
    Script     *checker;                                   // looks for mistakes while typing, away from the running game
    CodeWord   *words;
    uint32_t    word_count;
    char       *word_text;
    char        help_filter[64];
    int         help_word;

    Message    *messages;
    uint32_t    message_count, message_first;
    bool        show_problems;
    char        status[MESSAGE_BYTES];
    float       status_for;

    Play        play;
    char       *state_text;
    float       state_in;
    char        state_filter[64];

    // dialogs
    enum { ASK_NOTHING, ASK_NEW, ASK_QUIT, ASK_RENAME, ASK_CREATE, ASK_DELETE, ASK_ABOUT } ask;
    char        ask_name[NAME_BYTES], ask_path[ED_PATH], ask_error[MESSAGE_BYTES];
    uint32_t    ask_kind;                                  // template, or what to create
    enum { FOLDER_NOBODY, FOLDER_OPEN, FOLDER_NEW } folder_for;
    bool        palette, palette_new;
    char        palette_text[128];
    int         palette_at;
    bool        quitting, quit;
};

// ---- editor.c ----
bool  ed_fail(const char *what, const char *why);
void  ed_say(Editor *e, Say kind, const char *format, ...) __attribute__((format(printf, 3, 4)));
void  ed_status(Editor *e, const char *text);
void  ed_screen(Editor *e, Screen screen);
Rect  ed_panel(Rect r, const char *title);                 // draws a panel and returns the inside below its title
void  ed_save_settings(Editor *e);
void  ed_stop_all(Editor *e);                              // before another project

// ---- ed_files.c ----
bool  ed_join(char *dst, size_t cap, const char *a, const char *b, const char *c);
void  ed_full_path(const Editor *e, const char *path, char out[ED_PATH]);
int64_t ed_read(Editor *e, const char *path);              // of the project, into e->buffer with a zero behind it; -1
void  ed_look_at_folder(Editor *e);                        // reads the tree again
void  ed_files_frame(Editor *e);                           // now and then: what changed on disk
void  ed_files_dock(Editor *e, Rect r);
bool  ed_new_project(Editor *e, const char *parent, const char *name, uint32_t kind);
bool  ed_open_project(Editor *e, const char *folder);
uint32_t ed_scripts(Editor *e, ScriptFile out[SCRIPT_MAX_FILES], uint64_t *hash);      // all .lua files, read into e->buffer
void  ed_ask_create(Editor *e, const char *folder, uint32_t kind);
bool  ed_create(Editor *e);                                // what the dialog asked for
bool  ed_rename(Editor *e);
bool  ed_delete(Editor *e);
extern const char *const ED_TEMPLATES[][3];                // folder, title, what it is
enum { TEMPLATE_COUNT = 2 };

// ---- ed_code.c ----
bool  ed_code_init(Editor *e);
void  ed_code_screen(Editor *e, Rect r);
void  ed_help_dock(Editor *e, Rect r);
int   ed_open_file(Editor *e, const char *path, uint32_t line);                        // line 0 = where it was; -1 on failure
bool  ed_save_tab(Editor *e, Tab *t);
bool  ed_save_all(Editor *e);
bool  ed_unsaved(const Editor *e);
void  ed_close_tab(Editor *e, int i);
void  ed_file_moved(Editor *e, const char *from, const char *to);                      // to NULL = deleted
void  ed_files_changed(Editor *e);                         // on disk: load again what nobody changed here
void  ed_mark_error(Editor *e, const char *error);         // "main.lua:12: text", from the running game. NULL takes the marks away
bool  ed_go_to_error(Editor *e, const char *error);
uint32_t ed_problem_count(const Editor *e);

// ---- ed_play.c ----
bool  ed_play_init(Editor *e);
void  ed_play(Editor *e);                                  // from the start, or on
void  ed_pause(Editor *e, bool paused);
void  ed_stop(Editor *e);
void  ed_step(Editor *e);
bool  ed_go_to_tick(Editor *e, uint32_t tick);
void  ed_play_frame(Editor *e, const EditorInput *in);
void  ed_play_scripts(Editor *e);                          // they changed: give them to the running game
void  ed_game_screen(Editor *e, Rect r);
void  ed_state_dock(Editor *e, Rect r);
#endif
