// The editor: projects, code, the running game and its past. All of it is drawn with src/ui.
#ifndef QGE_EDITOR_H
#define QGE_EDITOR_H
#include "gpu/gpu.h"
#include "platform/platform.h"

typedef struct Editor Editor;
typedef struct {
    PlatInput        in;
    const PlatEvent *events;
    uint32_t         event_count;
    float            mouse_x, mouse_y;                     // pixels
    uint8_t          mods;                                 // Shift, Ctrl and Alt that are held now
    int              width, height;
    float            scale;                                // of the system
    uint64_t         now_ns;
} EditorInput;

int     editor_main(const char *folder);                   // the whole program; NULL = the list of projects

// The parts, for tests and pictures.
Editor *editor_open(GpuBackend backend, void *window, const char *settings_folder);   // NULL: editor_error says why
bool    editor_project(Editor *e, const char *folder);
bool    editor_frame(Editor *e, const EditorInput *in);    // false: the person closed it, and nothing is left to save
void    editor_draw(Editor *e, GpuTexture target, int width, int height);              // between gpu_begin and gpu_end
// Once in a frame, after drawing: gpu_lost. What nobody has saved goes to the drafts at once. False: the card stays away for a second, so the editor has
// to end. Everything is kept then, and editor_farewell says what the person has to know, before editor_close.
bool    editor_card(Editor *e, bool lost, uint64_t now_ns);
void    editor_farewell(const Editor *e, char *out, size_t cap);
float   editor_rest(const Editor *e);                      // for how many seconds nothing will happen by itself; 0 = draw the next frame now
void    editor_close(Editor *e);
const char *editor_error(void);
#endif
