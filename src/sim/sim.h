// The world as a sequence of ticks: fixed 60 per second, driven only by InputFrames, so it can be
// saved, replayed and compared. A rule set (SimRules) supplies the world itself.
#ifndef QGE_SIM_H
#define QGE_SIM_H
#include "base/base.h"

enum { SIM_HZ = 60, SIM_MAX_STEPS_PER_FRAME = 5, SIM_HASH_EVERY = 60, SIM_MAX_SECTIONS = 8 };

enum { BUTTON_LEFT = 1, BUTTON_RIGHT = 2 };                       // InputFrame.buttons, bits 0 to 7: held now
// InputFrame.keys: held now. Each one is a control, and what it means is up to the game: 1, 2 and space on the keyboard are two
// tools and the lens on a desk, and first, second and dash in a room. The mouse buttons are in `buttons` and not here too.
enum { KEY_CONNECT = 1, KEY_REFUSE = 2, KEY_LENS = 4, KEY_USE = 8, KEY_MENU = 16, KEY_ATTACK = 32, KEY_SPECIAL = 64, KEY_PAD = 128 };
                                                                  // attack and special: of the gamepad. KEY_PAD: the player holds one now
enum { KEY_THIRD = 256, KEY_JUMP = 32768 };                       // and between them are the digits 4 to 9. Jump: only a game that asks for it has a key for it
static inline uint16_t key_of_digit(int digit) { return (uint16_t)(digit < 3 ? 1 << (digit - 1) : KEY_THIRD << (digit - 3)); }   // 1 to 9
typedef struct {
    uint32_t tick;
    int16_t  cursor_x, cursor_y;      // in 1/16 canvas units, never window pixels
    uint16_t buttons, keys;           // buttons bits 8 to 15: wheel steps on this tick, signed
    int8_t   move_x, move_y;          // the left stick, or keys: 127 is all the way to the right and down
    int8_t   aim_x, aim_y;            // the right stick
} InputFrame;
_Static_assert(sizeof(InputFrame) == 16, "one minute of input is 57,600 bytes");

static inline int input_wheel(const InputFrame *in) { return (int8_t)(in->buttons >> 8); }
static inline uint16_t input_buttons(uint32_t held, int wheel) {
    wheel = wheel < -127 ? -127 : wheel > 127 ? 127 : wheel;
    return (uint16_t)((held & 0xFF) | (uint32_t)(uint8_t)(int8_t)wheel << 8);
}

// Frames and ticks do not line up: a 144 Hz screen draws frames that run no tick, a slow one runs several in one.
// input_add takes every frame's input, input_take gives one tick's. A click or key seen between two ticks is held
// for one tick, wheel steps add up and count once. What goes up and down again so fast that no tick was between is still seen
// to go up and down. A stick that was pushed and let go is seen pushed once. A tick with a click in it gets the cursor of the
// click, however far the mouse has moved on since. KEY_PAD is no press but says whose hand it was: a tick with a press in it gets
// what was true at the press. Zero the queue to start.
typedef struct {
    InputFrame next;                                           // of its buttons only the wheel
    uint32_t   held, down;                                     // buttons and, above them, keys: now, and in the next tick
    uint32_t   again, let_go;                                  // pressed a second time since the last tick; has to be up in the next one
    int16_t    cursor_x, cursor_y;                             // the newest
    uint16_t   pad;                                            // KEY_PAD or 0, the newest
    bool       clicked;                                        // next.cursor_x and cursor_y stay where a button changed
    bool       acted;                                          // next.keys, which is KEY_PAD or nothing, stays as it was at the press
    int8_t     sticks[4];                                      // the newest: move_x, move_y, aim_x, aim_y
    bool       pushed[2];                                      // next has a stick that no tick has seen yet
} InputQueue;
void       input_add(InputQueue *q, const InputFrame *polled);
InputFrame input_take(InputQueue *q, uint32_t tick);

typedef struct { const char *name; uint64_t hash; } SimSection;   // one named part of the state

typedef struct {
    void    *state;
    void     (*init)(void *state, uint64_t seed);
    bool     (*step)(void *state, const InputFrame *in);           // exactly 1/60 s; false = failed and undone
    size_t   (*save)(void *state, void *dst, size_t cap);          // 0 on error
    bool     (*load)(void *state, const void *src, size_t len);    // false on malformed input, state unchanged
    uint32_t (*sections)(void *state, SimSection out[SIM_MAX_SECTIONS]);   // together they cover the whole state
} SimRules;

uint64_t sim_hash(const SimRules *rules);                          // over all sections, names included

// ---- real time to ticks ----
typedef struct { uint64_t left; uint64_t dropped_ticks; uint64_t time; uint32_t part, steps; } SimClock;
// Returns how many ticks to run now, at most 5; the rest of a long stall is dropped and counted.
// *alpha is how far the renderer is between the last tick and the next, 0 to 1.
uint32_t sim_clock_advance(SimClock *c, uint64_t elapsed_ns, float *alpha);
// The same tick by tick, for time that can run slower (qge.slow). How fast it runs may change with every tick, so it is asked after each:
//   sim_clock_add(&c, elapsed_ns);
//   while (sim_clock_tick(&c, session_pace(s))) one tick;      at most 5 of them
//   alpha = sim_clock_alpha(&c);
// pace: thousandths of the usual speed, 1 to SIM_PACE. A tick is still a tick. Only the time until the next one is longer.
enum { SIM_PACE = 1000 };
void     sim_clock_add(SimClock *c, uint64_t elapsed_ns);          // whoever stopped in the middle of the last picture loses what was left of it
bool     sim_clock_tick(SimClock *c, uint32_t pace);               // false: that was all, and alpha can be asked
float    sim_clock_alpha(const SimClock *c);

// ---- replays: a start state, one InputFrame per tick, section hashes every 60 ticks ----
// A file is one or more segments. Loading a game or reloading a script while recording starts a new one.
// Section names have at most 31 characters. bad_tick counts from the start of the file.
typedef struct { uint8_t *buf; size_t cap, len, segment; uint32_t ticks; bool full; } ReplayWriter;
void   replay_begin(ReplayWriter *w, void *buf, size_t cap);
bool   replay_segment(ReplayWriter *w, const SimRules *rules, uint64_t seed);        // records the current state
bool   replay_tick(ReplayWriter *w, const SimRules *rules, const InputFrame *in);    // call after step
size_t replay_end(ReplayWriter *w, const SimRules *rules);                           // bytes to write, 0 if it did not fit

typedef struct {
    bool     ok;
    uint64_t ticks;
    uint32_t bad_tick;             // the first checkpoint that differs, or the tick that failed
    char     bad_section[32];
    char     message[160];
} ReplayResult;
ReplayResult replay_verify(const void *file, size_t len, const SimRules *rules);     // malformed files are refused, never crash
#endif
