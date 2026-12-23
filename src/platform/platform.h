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
    bool       resized;
    InputFrame frame;                                      // tick is 0, the caller numbers it
} PlatInput;

bool        plat_init(PlatBackend backend, const char *title, int width, int height, bool hidden);
void        plat_shutdown(void);
const char *plat_error(void);
void       *plat_window(void);                             // for gpu_init; NULL under the null backend
void        plat_size(int *width, int *height);            // in pixels
PlatInput   plat_poll(void);                               // once per frame; wheel steps add up between calls
void        plat_null_input(const InputFrame *in);         // what the next plat_poll returns under the null backend
                                                           // later polls repeat it without wheel and text
uint64_t    plat_now_ns(void);                             // monotonic
void        plat_sleep_ns(uint64_t ns);
void       *plat_allocate(size_t bytes);                   // zeroed, page-aligned, NULL when there is none; the one big block at the start
void        plat_free(void *block);                        // NULL is fine
void        plat_log(const char *text);                    // one line to stderr; works before plat_init
uint64_t    plat_random_seed(void);                        // from the system, never 0; only for the seed of a new game

// Where the canvas is on the screen: pixel = canvas * scale + offset, uniform and centred.
typedef struct { float scale, x, y; } PlatView;
PlatView    plat_view(int width, int height);
void        plat_to_canvas(PlatView v, float px, float py, int16_t *x, int16_t *y);   // 1/16 units, clamped to int16

// ---- files ----
// Loading time only: blocks. Returns bytes read, or -1, also when the file is bigger than cap.
int64_t     plat_read_file(const char *path, void *dst, size_t cap);
int64_t     plat_file_size(const char *path);
bool        plat_write_file(const char *path, const void *src, size_t bytes);         // temporary file, then rename
const char *plat_exe_folder(void);                         // ends with '/'
// The user's own folder for saved games, created if missing, ends with '/'. plat_exe_folder under the null backend
// and on systems that have none. Loading time.
const char *plat_save_folder(void);
// The names in a folder that end in suffix, not recursive, without the folder, sorted by byte value: each followed
// by '\n', then a zero. Returns the bytes without the zero, or -1 when the folder cannot be read or they do not fit.
int64_t     plat_list_files(const char *folder, const char *suffix, char *dst, size_t cap);

// While the game runs: one thread, one queue, the main thread only polls.
enum { FILE_REQUESTS = 64 };
typedef enum { FILE_FREE, FILE_PENDING, FILE_DONE, FILE_FAILED } FileState;
typedef struct { FileState state; int64_t bytes; uint64_t mtime_ns; } FileResult;
int32_t     plat_file_read(const char *path, void *dst, size_t cap);                  // request number, -1 = queue full
int32_t     plat_file_write(const char *path, const void *src, size_t bytes);         // src must live until it is done
int32_t     plat_file_stat(const char *path);                                         // size and modified time
int32_t     plat_file_list(const char *folder, const char *suffix, char *dst, size_t cap);   // plat_list_files, .bytes is its result
FileResult  plat_file_poll(int32_t request);               // reports DONE or FAILED once, then the request is free

// ---- sound: the simulation says what to play as data, the audio thread mixes ----
enum { MAX_SOUNDS = 32, AUDIO_HZ = 48000 };
bool        audio_init(bool with_device);                  // false for with_device: only audio_mix works
                                                           // no speakers found is not an error: true, and plat_error says why
void        audio_shutdown(void);
bool        audio_add_sound(uint32_t name, const int16_t *mono, uint32_t frames);     // loading time; samples must stay alive
void        audio_change_sound(uint32_t name, const int16_t *mono, uint32_t frames);  // from the next play on; one that is playing goes on with the old samples
void        audio_play(uint32_t name);                     // hash_name("ring"); an unknown name is ignored
void        audio_mix(float *stereo, uint32_t frames);     // what the device callback runs; tests call it directly
uint32_t    audio_refused(void);                           // plays that found 16 sounds already playing, or a full queue
#endif
