// The program around a session: loading everything, the frame loop, saving, recording, live reload.
// src/main.c only calls app_main; tests/shots/shots.c uses the parts to draw without a window.
#ifndef QGE_SESSION_APP_H
#define QGE_SESSION_APP_H
#include "assets/assets.h"
#include "session/session.h"
#include "session/pace.h"
#include "draw2d/draw2d.h"
#include "gpu/gpu.h"
#include "platform/platform.h"

enum { SCRIPT_BYTES = 64 * 1024, SCRIPT_NAMES_BYTES = 16 * 1024, SCENE_NAMES_BYTES = 32 * 1024, APP_PATH = 1024 };
enum { REPLAY_BYTES = 16 * 1024 * 1024 };

typedef enum { SCRIPTS_IDLE, SCRIPTS_LISTING, SCRIPTS_READING } ScriptsState;
typedef enum { WANT_NOTHING, WANT_SAVE, WANT_LOAD } Wanted;
typedef struct {
    Memory       memory;
    void        *block;                                    // the one allocation of the whole program, but for room_block and sound_block
    Session     *session;
    SimRules     rules;
    DrawList     desk, lens;

    char         folder[APP_PATH];                         // the game's, ends with '/'
    char         names[SCRIPT_NAMES_BYTES];                // one per line: "main.lua", then "things/hero.lua", and behind those "documents/passport.doc"
    char       (*text)[SCRIPT_BYTES];
    ScriptFile   scripts[SCRIPT_MAX_FILES];
    int32_t      requests[SCRIPT_MAX_FILES];
    uint32_t     script_count;
    ScriptsState scripts_state;
    bool         scripts_changed;
    uint32_t     read_failures;                            // in a row
    uint64_t     read_again_ns;                            // not before
    char         loaded_names[SCRIPT_NAMES_BYTES];         // the list of the last load: a new file is a change too
    char         listed_names[SCRIPT_NAMES_BYTES];
    char         more_names[4 * SCRIPT_NAMES_BYTES];       // what the folder has that is listed now: things/ or documents/
    int32_t      list_request;                             // -1 = none
    uint32_t     listed_folders;                           // 0: list_request is for the folder of the game itself, else for that many of the others
    uint64_t     listed_ns;
    Watcher     *watcher;
    char         watched[SCRIPT_MAX_FILES][96];
    uint32_t     watched_count;

    Watcher     *scene_watcher;                            // file n of it is scene n
    char         scenes[SESSION_SCENES][ASSET_NAME];       // as the files are called: "arena.scene"
    uint32_t     scene_count;
    char         scene_names[SCENE_NAMES_BYTES];           // the newest list
    char        *scene_text;                               // SESSION_SCENE_BYTES, for one that is being read
    int32_t      scene_list_request, scene_request;        // -1 = none. scene_request reads the last one in `scenes`
    uint64_t     scenes_listed_ns;

    char         save_path[APP_PATH];
    uint8_t     *save_buffer;
    int32_t      save_request, load_request;               // -1 = none
    Wanted       wanted;                                   // F5 or F9, until the last one is finished
    uint32_t     saved, not_saved;                         // how often it worked, and how often not
    uint64_t     notice_ns;                                // when the line at the bottom came up

    // The room, only when the game had one at the start.
    void        *room_block;                               // memory of draw3d, of the list and of the art
    List3D      *room;                                     // NULL = there is none
    RoomArt     *art;
    uint32_t     room_w, room_h;                           // the largest picture that draw3d was asked to have room for
    bool         said_no_room, said_full;
    Pace         pace;
    uint64_t     busy_ns;                                  // how long the processor worked on the last frame: the rules and the picture, without waiting for the graphics card

    Pictures    *pictures;                                 // for papers and qge.draw_image; loaded when the game wants one
    Watcher     *clips_watcher;                            // of clips.txt
    char        *clips, *new_clips;                        // CLIPS_BYTES each: as it is, and as it is being written
    size_t       clips_bytes;
    int32_t      clips_request;                            // -1 = none
    bool         writes_clips, clips_dirty;                // set by whoever plays in a window, before app_open_graphics: clips.txt follows the models

    struct {                                               // F3: how long everything takes, as a line at the bottom. Not in a finished game
        int      shows;                                    // 0 nothing, 1 the frame, 2 the graphics card too, which slows everything down
        uint64_t since_ns, frame_ns, worst_ns, rules_ns, picture_ns;        // added up since then
        uint32_t frames;
        char     line[512];
    } meter;
    struct { char code[16], name[64]; } languages[24];     // the files in languages/, by their names: "de" is de.txt
    uint32_t     language_count;
    Words       *words;                                    // NULL = the game speaks one language only
    char         language[16];                             // "" = as the game was written
    Watcher     *words_watcher;
    bool         finished;                                 // a game that somebody plays who does not make it: no file is looked at again, and whoever saves looks at `saved` and `not_saved`. Set it between app_open and app_open_graphics
    DrawList     over;                                     // drawn over everything, when it has something in it. Only in a finished game
    SimClock     clock;                                    // of app_tick
    InputQueue   input;
    uint32_t     ticks;                                    // so far, for InputFrame.tick

    void        *sound_block;                              // memory of the sounds
    SoundBank   *sounds;                                   // NULL while nobody opened them

    const char  *record_path;                              // NULL = not recording
    uint8_t     *replay_buffer;
    ReplayWriter replay;
} App;

const char *app_error(void);
// Loading time: the names of the files that script_load wants, one per line. First the .lua files, with those of things/, then "documents/passport.doc" and the
// like. False: the folder cannot be read, or the names do not fit; SCRIPT_NAMES_BYTES is what the game itself has.
bool app_list_game(const char *folder, char *names, size_t cap);
// What project.qge says about the game. title: else its `name`, else the folder, else QGE. version: else 1.0. language, in which it was written: else English. The others: "" = nothing.
typedef struct { char title[128], maker[128], version[32], icon[256], language[64], save_folder[128]; int window[2], saved_games; } GameAbout;           // window: how large it is when it is not the whole screen, in pixels; saved_games: 1 to 3, else 3; save_folder: takes the place of the title in the path of the saved games, for a game that got another title
void app_about(const char *folder, GameAbout *out);
bool app_window(const char *text, size_t bytes, int window[2]);                // "1280 720" of project.qge. False: it is not that, and window stays
bool app_saved_games(const char *text, size_t bytes, int *count);              // "1" to "3" of project.qge, the same way
// A small window with the picture that this program carries and two lines, until app_splash_end: the graphics card takes seconds to wake
// up. After plat_init. The big window gets the picture as its icon, too.
void app_splash(const char *title, const char *below);
bool app_draw_splash(const char *title, const char *below, uint8_t *rgba, int w, int h);          // the same into memory, 460 x 170 or larger. False: this program carries no picture
void app_splash_end(void);                                 // once there is something else to see
void app_file_name(const char *title, char *out, size_t cap);                   // the title as the name of a file or folder, on every system. cap: 8 more than its length
void app_save_names(const GameAbout *about, char maker[136], char folder[136]); // for plat_name_save_folder: below the folder that a player has for such things. maker "" = none
bool app_open(App *a, const char *folder);                 // memory, session, scripts, the names of the sounds; nothing is started yet
bool app_open_graphics(App *a, GpuBackend backend, void *window);               // the caller ends loading with gpu_seal
void app_close(App *a);                                    // also the platform, whose file thread may still be writing into this memory
void app_update(App *a, const PlatInput *in);              // once per frame: saving, loading, changed scripts and assets
bool app_saving(const App *a);                             // quitting waits for this
// The ticks that are due after so much time, at most 5, with everything that was pressed since the last ones. How long a tick takes is up
// to the game: qge.slow. Returns alpha for app_draw.
float app_tick(App *a, uint64_t elapsed_ns, const InputFrame *polled);
// Another language from the next picture on: "de", or "" for how the game was written. False: there is no such file, or app_error says which line of
// it is wrong. app_open looks which there are. app_own_language: the one that this computer speaks, "" when the game has none of those.
bool app_language(App *a, const char *code);
const char *app_own_language(const App *a);
const char *app_find_language(const App *a, const char *wish);                   // the file that comes nearest to "zh-SG", "" = none
// letters.c: Chinese and Japanese, of the project in this folder. letters_wanted: `qge cook` has something to do for it, also when there is no assets folder; sum
// changes with what it needs, NULL is fine. letters_load: what the cook tool made, between frames and after draw2d_init; "" takes them away. What it
// returns is NULL or a sentence for whoever makes the game. letters_free: after gpu_shutdown.
bool        letters_wanted(const char *folder, uint64_t *sum);
const char *letters_load(const char *folder);
void        letters_free(void);
void app_open_sounds(App *a);                               // after audio_init. A missing sound or a missing sound card is no reason to stop
uint64_t app_pace(App *a, uint64_t passed_ns);           // once per frame, before app_tick: what the clock says, made as even as the screen. It also looks if the graphics card keeps up
void app_hear(App *a);                                     // once per frame, after app_tick: what the game wants to be heard
void app_draw(App *a, float alpha, PlatView view, int width, int height, int16_t cursor_x, int16_t cursor_y, GpuTexture target);
int  app_main(int argc, char **argv);
#endif
