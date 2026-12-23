// The program around a session: loading everything, the frame loop, saving, recording, live reload.
// src/main.c only calls app_main; tests/shots.c uses the parts to draw without a window.
#ifndef QGE_DESK_APP_H
#define QGE_DESK_APP_H
#include "assets/assets.h"
#include "desk/desk.h"
#include "draw2d/draw2d.h"
#include "gpu/gpu.h"
#include "platform/platform.h"

enum { SCRIPT_BYTES = 64 * 1024, SCRIPT_NAMES_BYTES = 4096, APP_PATH = 1024 };
enum { SAVE_BYTES = SCRIPT_STATE_CAP + 64 * 1024, REPLAY_BYTES = 16 * 1024 * 1024 };

typedef enum { SCRIPTS_IDLE, SCRIPTS_LISTING, SCRIPTS_READING } ScriptsState;
typedef struct {
    Memory       memory;
    void        *block;                                    // the one allocation of the whole program
    Session     *session;
    SimRules     rules;
    DrawList     desk, lens;

    char         folder[APP_PATH];                         // the game's, ends with '/'
    char         names[SCRIPT_NAMES_BYTES];                // from the file thread: one name per line
    char       (*text)[SCRIPT_BYTES];
    ScriptFile   scripts[SCRIPT_MAX_FILES];
    int32_t      requests[SCRIPT_MAX_FILES];
    uint32_t     script_count;
    ScriptsState scripts_state;
    bool         scripts_changed;
    Watcher     *watcher;
    char         watched[SCRIPT_MAX_FILES][64];
    uint32_t     watched_count;

    char         save_path[APP_PATH];
    uint8_t     *save_buffer;
    int32_t      save_request, load_request;               // -1 = none

    const char  *record_path;                              // NULL = not recording
    uint8_t     *replay_buffer;
    ReplayWriter replay;
} App;

const char *app_error(void);
bool app_open(App *a, const char *folder);                 // memory, session, scripts; nothing is started yet
bool app_open_graphics(App *a, GpuBackend backend, void *window, bool sound);   // the caller ends loading with gpu_seal
void app_close(App *a);
void app_draw(App *a, float alpha, PlatView view, int width, int height, int16_t cursor_x, int16_t cursor_y, GpuTexture target);
int  app_main(int argc, char **argv);
#endif
