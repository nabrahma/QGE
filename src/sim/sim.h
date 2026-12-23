// The world as a sequence of ticks: fixed 60 per second, driven only by InputFrames, so it can be
// saved, replayed and compared. A rule set (SimRules) supplies the world itself.
#ifndef QGE_SIM_H
#define QGE_SIM_H
#include "base/base.h"

enum { SIM_HZ = 60, SIM_MAX_STEPS_PER_FRAME = 5, SIM_HASH_EVERY = 60, SIM_MAX_SECTIONS = 8 };

enum { BUTTON_LEFT = 1, BUTTON_RIGHT = 2 };                       // InputFrame.buttons, bits 0 to 7: held now
enum { KEY_CONNECT = 1, KEY_REFUSE = 2, KEY_LENS = 4 };           // InputFrame.keys: held now
typedef struct {
    uint32_t tick;
    int16_t  cursor_x, cursor_y;      // in 1/16 canvas units, never window pixels
    uint16_t buttons, keys;           // buttons bits 8 to 15: wheel steps on this tick, signed
    uint32_t text;                    // one Unicode code point, 0 = none
} InputFrame;
_Static_assert(sizeof(InputFrame) == 16, "one minute of input is 57,600 bytes");

static inline int input_wheel(const InputFrame *in) { return (int8_t)(in->buttons >> 8); }
static inline uint16_t input_buttons(uint32_t held, int wheel) {
    wheel = wheel < -127 ? -127 : wheel > 127 ? 127 : wheel;
    return (uint16_t)((held & 0xFF) | (uint32_t)(uint8_t)(int8_t)wheel << 8);
}

// Frames and ticks do not line up: a 144 Hz screen draws frames that run no tick, a slow one runs several in one.
// input_add takes every frame's input, input_take gives one tick's. A click or key seen between two ticks is held
// for one tick, wheel steps add up and count once. A tick with a click in it gets the cursor of the click, however far
// the mouse has moved on since. Zero the queue to start.
typedef struct {
    InputFrame next;
    uint16_t   held_buttons, held_keys;
    int16_t    cursor_x, cursor_y;                             // the newest
    bool       clicked;                                        // next.cursor_x and cursor_y stay where a button changed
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
typedef struct { uint64_t left; uint64_t dropped_ticks; } SimClock;
// Returns how many ticks to run now, at most 5; the rest of a long stall is dropped and counted.
// *alpha is how far the renderer is between the last tick and the next, 0 to 1.
uint32_t sim_clock_advance(SimClock *c, uint64_t elapsed_ns, float *alpha);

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
