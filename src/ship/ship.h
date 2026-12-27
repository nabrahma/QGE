// What a player sees of a finished game that is not the game: its window, the pause screen, the page after a mistake, and that it is
// there again tomorrow. `qge export` makes a program that starts here and nowhere else.
#ifndef QGE_SHIP_H
#define QGE_SHIP_H
#include "base/base.h"
#include "gpu/gpu.h"
#include "platform/platform.h"

int ship_main(int argc, char **argv);                      // plays pack:/game in a window; with --version it only says what it is

// The parts of it, so that a robot can play without a window and without speakers.
typedef struct Ship Ship;
typedef struct {
    PlatInput        in;
    const PlatEvent *events;
    uint32_t         event_count;
    float            mouse_x, mouse_y;                     // pixels
    int              width, height;
    uint16_t         pressed;                              // plat_pressed
    int              steer_x, steer_y;                     // of a gamepad, see Pause
    bool             focus;                                // the keyboard is ours
    uint64_t         now_ns;
} ShipInput;
// folder: of the game. saves: where its saved game, settings and log are, ends with '/'. After plat_init. NULL: ship_error says why, and
// everything is closed again, also the platform.
Ship       *ship_open(const char *folder, const char *saves, GpuBackend backend, void *window);
bool        ship_frame(Ship *s, const ShipInput *in);      // false: the player has left, and everything is kept
bool        ship_card(Ship *s, bool lost, uint64_t now_ns);                             // once per frame, after drawing: gpu_lost. The game is kept and stands still; false: it stays lost, and ship_frame ends the game once it is on the disk
bool        ship_kept(const Ship *s);                      // everything that was played is on the disk
void        ship_draw(Ship *s, int width, int height, GpuTexture target);                // between gpu_begin and gpu_end
void        ship_close(Ship *s);                           // also the platform
const char *ship_error(void);
bool        ship_paused(const Ship *s);                    // a page lies over the game
void        ship_break(Ship *s, const char *why);          // for pictures: as if every tick had failed for two seconds
uint64_t    ship_hash(Ship *s);                            // of the state of the game
#endif
