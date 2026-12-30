// The window, the input devices, the clock, one file thread and the speakers. No SDL type appears here.
#ifndef QGE_PLATFORM_H
#define QGE_PLATFORM_H
#include "base/base.h"
#include "sim/sim.h"

enum { CANVAS_W = 1920, CANVAS_H = 1080 };                 // canvas units; extra screen area shows more desk

typedef enum { PLAT_NULL, PLAT_SDL3 } PlatBackend;         // null: no window, input comes from plat_null_input
typedef struct {
    bool       quit;
    bool       save, load;                                 // F5 and F9 went down
    bool       meter;                                      // F3 did
    bool       resized;
    bool       pad_gone;                                   // the gamepad that was in use was pulled out, or its battery is empty
    InputFrame frame;                                      // tick is 0, the caller numbers it
} PlatInput;

bool        plat_init(PlatBackend backend, const char *title, int width, int height, bool hidden);
void        plat_shutdown(void);
const char *plat_error(void);
bool        plat_opens_windows(void);                      // false: this program was built on a Linux without the headers of X11 and Wayland, so it never can
void       *plat_window(void);                             // for gpu_init; NULL under the null backend
void        plat_size(int *width, int *height);            // in pixels
PlatInput   plat_poll(void);                               // once per frame; wheel steps add up between calls
void        plat_null_input(const InputFrame *in);         // what the next plat_poll returns under the null backend
                                                           // later polls repeat it without the wheel

// ---- which key does what ----
// The simulation knows controls and no keys: whoever presses K for a dash sends the same InputFrame as somebody with the space bar.
typedef enum {
    CONTROL_LEFT, CONTROL_RIGHT, CONTROL_UP, CONTROL_DOWN, CONTROL_ATTACK, CONTROL_SPECIAL, CONTROL_DASH, CONTROL_USE, CONTROL_FIRST, CONTROL_SECOND, CONTROL_MENU, CONTROL_JUMP, CONTROL_COUNT
} PlatControl;
enum { PRESS_MOUSE = 512, PRESS_PAD = 1024, PRESS_END = 1100 };           // anything one can press, as a number: a key by its place, then buttons of the mouse, then of a gamepad. 0 = nothing
enum { PAD_SOUTH = PRESS_PAD, PAD_EAST, PAD_WEST, PAD_NORTH, PAD_START = PRESS_PAD + 6, PAD_UP = PRESS_PAD + 11, PAD_DOWN, PAD_LEFT, PAD_RIGHT, PAD_LEFT_TRIGGER = PRESS_PAD + 40, PAD_RIGHT_TRIGGER };          // SOUTH is A, or the cross; the last four are the small cross
typedef struct { uint16_t keys[2], pad; } PlatBinding;                    // keys: also buttons of the mouse
PlatBinding plat_binding(PlatControl c);                                  // what it is now
void        plat_usual_jumps(bool jumps);                                 // for a game that asks for a jump, which gets the space bar and A: a dash is on Shift and the right trigger then
PlatBinding plat_usual_binding(PlatControl c);                            // and in a new program. In a desk game nobody changes it
PlatBinding plat_binding_without_jump(PlatControl c);                     // the usual one of a game that asks for no jump
void        plat_bind(PlatControl c, PlatBinding b);
bool        plat_is_choice(uint16_t code);                 // a digit from 3 to 9: a game takes them for its choices, and no control has them
bool        plat_can_bind(uint16_t press);                                // false: F1 to F12, Alt and the like, which belong to the window or the system
uint16_t    plat_pressed(void);                                           // the first thing that went down since the poll before the last one, 0 = nothing
bool        plat_pad_down(uint16_t press);                                // this button of any gamepad is held now
const char *plat_press_name(uint16_t press);                              // for people, as it is printed on their keyboard or gamepad; valid until the next call
bool        plat_has_focus(void);                                         // false: another window has the keyboard

// ---- for programs with buttons and text fields: the editor ----
// Everything that happened since the last poll, in order. The simulation never sees these, only PlatInput.frame.
typedef enum { EVENT_KEY, EVENT_KEY_UP, EVENT_TEXT, EVENT_BUTTON, EVENT_BUTTON_UP, EVENT_WHEEL, EVENT_FILE } PlatEventKind;
enum { MOD_SHIFT = 1, MOD_CTRL = 2, MOD_ALT = 4 };         // on a Mac, Ctrl is the command key
enum {                                                     // other keys are their character in lower case: 'a', '1', '/'
    PKEY_BACKSPACE = 8, PKEY_TAB = 9, PKEY_ENTER = 13, PKEY_ESCAPE = 27, PKEY_SPACE = 32, PKEY_DELETE = 127,
    PKEY_LEFT = 256, PKEY_RIGHT, PKEY_UP, PKEY_DOWN, PKEY_HOME, PKEY_END, PKEY_PAGE_UP, PKEY_PAGE_DOWN,
    PKEY_F1, PKEY_F12 = PKEY_F1 + 11,
};
enum { PLAT_EVENTS = 256, PLAT_EVENT_TEXT = 256 };
typedef struct {
    uint8_t  kind, button, clicks, mods;                   // button 1 left, 2 right, 3 middle; clicks 2 = a double click
    uint16_t key;
    bool     repeat;
    char     keypad;                                       // which key of the number pad: '0' to '9', '.', '+' or '-', whatever Num Lock makes of it; 0 = none of them
    float    x, y;                                         // pixels; for the wheel: steps, y up
    const char *text;                                      // EVENT_TEXT: what was typed. EVENT_FILE: a path that was dropped here
} PlatEvent;
uint32_t    plat_events(const PlatEvent **events);         // valid until the next plat_poll
void        plat_mouse(float *x, float *y);                // now, in pixels
uint8_t     plat_mods(void);                               // MOD_ bits that are held now: Shift alone is no event
float       plat_ui_scale(void);                           // how large the person wants things: 1, 1.25, 1.5, 2
void        plat_set_title(const char *title);
void        plat_set_icon(const uint8_t *rgba, int side);                 // of the window, where the system does not take it from the program
void        plat_fullscreen(bool on);                                     // without a border, over everything; false gives the window back as it was
bool        plat_is_fullscreen(void);
void        plat_to_front(void);
void        plat_let_front(void);                          // another program that runs already may come to the front now: only the one that was just started may allow that
// Something to see while the graphics card wakes up, which takes seconds: a small window in the middle, drawn without it. After plat_init,
// for a window that is still hidden. `w` and `h` come out in pixels. False: there is none, and nobody has to care.
bool        plat_splash_open(int width, int height, int *w, int *h);
void        plat_splash_show(const uint8_t *rgba);
void        plat_splash_close(void);
void        plat_fit_window(void);                          // after plat_init: a window that is larger than the screen has room for gets smaller, in the same shape. Else its title would lie above the edge
void        plat_place_window(int width, int height, bool maximised);             // when it opens again as it was closed; shows a hidden one. 0 = as it is
bool        plat_window_place(int *width, int *height);                           // true: it is maximised, and the size is the one it goes back to
void        plat_smallest_window(int width, int height);
void        plat_wait(uint32_t ms);                        // until something happens, but no longer: a program that has nothing to do sleeps here
void        plat_text_input(bool on);                      // while a text field has the keyboard
typedef enum { CURSOR_ARROW, CURSOR_TEXT, CURSOR_HAND, CURSOR_SIZE_X, CURSOR_SIZE_Y, CURSOR_MOVE, CURSOR_COUNT } PlatCursor;
void        plat_cursor(PlatCursor cursor);
bool        plat_copy_text(const char *text);              // the clipboard
const char *plat_paste_text(void);                         // "" when there is none; valid until the next call
// Another library, loaded while the program runs: only by a whole path, so that nobody else's is found instead.
void       *plat_library_open(const char *path);            // NULL: plat_error
void       *plat_library_function(void *library, const char *name);         // NULL: it has none
void        plat_library_close(void *library);
void        plat_show_in_folder(const char *path);         // opens the system's own file window there; a file is chosen in it, and never started

uint64_t    plat_now_ns(void);                             // monotonic
void        plat_sleep_ns(uint64_t ns);
void       *plat_allocate(size_t bytes);                   // zeroed, page-aligned, NULL when there is none; the one big block at the start
void        plat_free(void *block);                        // NULL is fine
int         plat_blocks(void);                             // how many are out now; the tests ask it, for only Linux has a tool that finds what nobody gave back
void        plat_leave_console(void);                      // Windows opens one for a program that was started with a double click. Not when a person or another program uses it
void        plat_stop_message(const char *title, const char *text);                   // plat_log, and a box when nobody would see that
void        plat_log(const char *text);                    // one line to stderr; works before plat_init
void        plat_log_into(void (*reader)(const char *text));                          // who gets those lines instead, for commands that print them in their own way. NULL = stderr again
// When the program crashes, the end of the file at `path` says so, with the way through the program that led there: addresses that src/platform/crash.c
// says how to look up. What stands in text from *gone to *bytes is not in the file yet and goes first. All of it has to live as long as the program.
void        plat_watch_crashes(const char *path, const char *text, const size_t *gone, const size_t *bytes);
#define QGE_VERSION "0.9"                                 // what `qge --version` says, and the log of a finished game
const char *plat_build_id(void);                           // which build of this program it is, whatever is packed behind it: "3f2a..."; the same code gives the same one
void        plat_system_text(char *out, size_t cap);       // for a log: "Ubuntu 24.04, Linux 6.8.0, 8 cores, 16 GB"
void        plat_print(const char *text, size_t bytes);    // to stdout at once, byte for byte: a pipe gets UTF-8 and no \r, a Windows console its letters
void        plat_time_text(char out[20]);                  // the time of day here: "2026-12-23 13.05.22"
void        plat_day_text(uint64_t mtime_ns, char out[11]);                              // the day here at the time that plat_file_time gives: "2026-12-23"
typedef struct { uint64_t all, idle, own; } PlatWork;       // time of all processor cores together, and how much of it nobody used, or this program
PlatWork    plat_work(void);                               // until now. All 0 where the system does not say it
float       plat_work_of_others(PlatWork before);          // since then, as a part of the whole processor, 0 to 1. The longer ago, the truer
uint64_t    plat_random_seed(void);                        // from the system, never 0; only for the seed of a new game

// Where the canvas is on the screen: pixel = canvas * scale + offset, uniform and centred.
typedef struct { float scale, x, y; } PlatView;
PlatView    plat_view(int width, int height);
void        plat_to_canvas(PlatView v, float px, float py, int16_t *x, int16_t *y);   // 1/16 units, clamped to int16

// ---- files ----
// The program carries its own files: fonts, shaders, sounds, templates, help. Whatever reads finds them at their place next to
// the program, at plat_exe_folder() or, for short, at pack:/. A file that really lies there wins: that is how live reload
// works while developing QGE. Nothing can be written into the pack.
// Only a finished game (`qge export`) never looks next to itself for what it carries: it lies in a folder of the player's.
bool        plat_has_game(void);                           // this program is one: it carries a project at pack:/game
bool        plat_is_whole(void);                           // false: the end of this file is missing, or damaged, and it cannot do anything
// Loading time only: blocks. Returns bytes read, or -1, also when the file is bigger than cap.
int64_t     plat_read_file(const char *path, void *dst, size_t cap);
int64_t     plat_file_size(const char *path);
int64_t     plat_file_time(const char *path, uint64_t *mtime_ns);                     // its size and when it was written; -1 = it is not there
bool        plat_write_file(const char *path, const void *src, size_t bytes);         // temporary file, then rename. A file that is for reading only is refused, a link stays a link, and rights stay
void        plat_flush(bool on);                           // off: writing does not wait until the disk has it. For quick tests only: a power cut would leave empty files
char      **plat_arguments(int argc, char **argv);         // the same in UTF-8: Windows gives main() only the letters of its old code page
float       plat_refreshes(void);                          // of the screen that the window is on, in a second. 0: not known
bool        plat_language(uint32_t nth, char out[16]);     // that whoever sits here prefers, the first one first: "de", "pt-BR". False: no more
void        plat_rumble(float strength);                   // 0 to 1, of the gamepad that is in use. Call it in every frame; it ends by itself when nobody does
const char *plat_exe_folder(void);                         // ends with '/'
const char *plat_exe_path(void);                           // the program itself
const char *plat_documents_folder(void);                   // where people keep their work, ends with '/'; "" when there is none
// The user's own folder for saved games, created if missing, ends with '/'. plat_exe_folder under the null backend
// and on systems that have none. Loading time.
const char *plat_save_folder(void);
void        plat_name_save_folder(const char *maker, const char *title);              // before that: a game has one of its own. Both are names of folders; maker "" = none. They must stay
// The names in a folder that end in suffix, not recursive, without the folder, sorted by byte value: each followed
// by '\n', then a zero. Never one that begins with a dot: that is no part of a game, for `qge check`, for `qge run` and for `qge export` alike. Returns the bytes without the zero, or -1 when the folder cannot be read or they do not fit.
int64_t     plat_list_files(const char *folder, const char *suffix, char *dst, size_t cap);

// For the editor, when the person asks for it. Paths may use '/' everywhere. False: plat_error says why.
bool        plat_make_folder(const char *path);            // with its parents; fine when it is there
bool        plat_remove(const char *path);                 // a file, or a folder with everything in it, but never what a link in it leads to
bool        plat_has_recycle_bin(void);                    // true: plat_remove moves it there. False: it deletes for good, also under the null backend
bool        plat_same_path(const char *a, const char *b);  // Windows does not look at capitals
bool        plat_delete(const char *path);                 // a file of our own, for good
bool        plat_rename(const char *from, const char *to); // never replaces anything
bool        plat_copy_file(const char *from, const char *to);
bool        plat_is_folder(const char *path);
bool        plat_full_path(const char *path, char *dst, size_t cap);                  // from the root, with '/' and without ".."; it need not exist
// One program at a time: the lock of the file at `path`, which is made when it is not there. The system takes it back from a program that
// ends, however it ends. `who` is written into the file for the others. NULL: somebody else held it all of `wait_ms`, and `holder` says
// who, "qge check, process 1234"; or holder is "", and this file cannot be locked at all.
void       *plat_lock(const char *path, const char *who, uint32_t wait_ms, char *holder, size_t cap);
void        plat_unlock(void *lock);                       // NULL is fine. The file stays
int64_t     plat_list_folder(const char *folder, char *dst, size_t cap);              // as plat_list_files, everything in it; folders end with '/'
void        plat_ask_folder(void);                         // the system's dialog. It does not block
bool        plat_folder_answer(char *dst, size_t cap);     // true once, when a folder was chosen
// Another program: it goes on by itself, in the folder where it lies.
bool        plat_open_program(const char *path);
// Another one, without a window, whose end somebody waits for. One at a time.
bool        plat_run(const char *const *args);             // args[0] is the program, NULL ends the list; false while one runs
typedef enum { RUN_NONE, RUN_BUSY, RUN_DONE } RunState;
RunState    plat_run_poll(int *exit_code, char *output, size_t cap);                  // RUN_DONE once; output: all it printed until now, cut to fit

// While the game runs: one thread, one queue, the main thread only polls.
enum { FILE_REQUESTS = 64 };
typedef enum { FILE_FREE, FILE_PENDING, FILE_DONE, FILE_FAILED } FileState;
typedef struct { FileState state; int64_t bytes; uint64_t mtime_ns; } FileResult;
int32_t     plat_file_read(const char *path, void *dst, size_t cap);                  // request number, -1 = queue full
int32_t     plat_file_write(const char *path, const void *src, size_t bytes);         // src must live until it is done
int32_t     plat_file_stat(const char *path);                                         // size and modified time
int32_t     plat_file_list(const char *folder, const char *suffix, char *dst, size_t cap);   // plat_list_files, .bytes is its result
FileResult  plat_file_poll(int32_t request);               // reports DONE or FAILED once, then the request is free
void        plat_file_finish(void);                        // blocks until all requests are done and forgets their answers: before the memory they read into goes away

// ---- sound: the simulation says what to play as data, the audio thread mixes ----
enum { MAX_SOUNDS = 1024, AUDIO_HZ = 48000 };
typedef struct {
    const void *data;                                      // int16_t, two channels side by side; or packed: a qoa_encode of base/base.h. It must stay alive
    uint32_t    frames, channels;                          // 1 or 2; one goes to both ears
    bool        packed;
} AudioSamples;
bool        audio_init(bool with_device);                  // false for with_device: only audio_mix works
                                                           // no speakers found is not an error: true, and plat_error says why. The queue is then never full. plat_poll sees when there are some again
void        audio_shutdown(void);
bool        audio_add_samples(uint32_t name, const AudioSamples *samples);            // hash_name("ring")
bool        audio_add_sound(uint32_t name, const int16_t *mono, uint32_t frames);     // the same for one channel
// Other samples for a sound that is there, at any time: what is playing goes on in them at the same place. Gives a ticket, 0 = not now, ask again.
uint32_t    audio_change_samples(uint32_t name, const AudioSamples *samples);
uint32_t    audio_change_sound(uint32_t name, const int16_t *mono, uint32_t frames);
bool        audio_done(uint32_t ticket);                   // true: the audio thread has let go of the old samples, their memory is free

typedef struct {
    uint32_t name;                                         // an unknown one is ignored
    float    volume, pitch;                                // 0 to 1, and 1 = as it was recorded; 0.25 to 4
    float    vary;                                         // 0 to 1: how much of both is left to chance. At 1 up to a quarter higher or lower, and down to half as loud
    float    side;                                         // -1 only the left ear, 1 only the right one
    float    echo;                                         // 0 to 1: how loud it goes into the echo of the room, whatever its volume is
} AudioPlay;
void        audio_play_with(const AudioPlay *play);        // values outside are taken as the nearest one
void        audio_play(uint32_t name);                     // as it was recorded
// The one loop that plays, 0 = none. What played before fades out while this one fades in; one of the same length goes on at the same
// moment of the piece. Asking for the piece that plays only changes its volume. false: the queue is full, ask again.
bool        audio_music(uint32_t name, float volume, uint32_t fade_ticks);
// How the room answers: amount 0 is none and 1 is as loud as the sound itself; after so many seconds, 0.3 to 10, nobody hears it any more.
bool        audio_echo(float amount, float seconds);     // false: the queue is full, ask again
void        audio_levels(float sounds, float music);       // 0 to 1 each, of everything that plays, as the player wants it: at any time, also before audio_init. Nothing clicks
void        audio_mix(float *stereo, uint32_t frames);     // what the device callback runs; tests call it directly. Never reaches 1.0: a sum above 0.8 makes all of it softer for a moment
uint32_t    audio_refused(void);                           // plays that found 16 sounds already playing, or a full queue
uint32_t    audio_refused_name(void);                      // of the last one
#endif
