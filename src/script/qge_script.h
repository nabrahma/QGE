// Runs the game's Lua code. No Lua type appears here. api/qge.lua is the other side of this contract.
#ifndef QGE_SCRIPT_H
#define QGE_SCRIPT_H
#include "base/base.h"
#include "sim/sim.h"

enum { SCRIPT_MEMORY = 16 * 1024 * 1024, SCRIPT_STATE_CAP = 256 * 1024, SCRIPT_MAX_FILES = 32 };
enum {                                                            // what the host functions below can rely on
    SCRIPT_COORD_MAX = 1000000,                                   // positions, sizes and angles are within +- this
    SCRIPT_TEXT_MAX = 155,                                        // bytes in set_text
    SCRIPT_LINE_MAX = 1023,                                       // bytes in draw_text and in game.docs
    SCRIPT_NAME_MAX = 63,                                         // bytes in names: documents, fields, regions, sounds, files
};
typedef struct Script Script;

// What the qge functions do. M4's tests record the calls; the desk makes them real.
// Arguments are checked before they get here. `false` or 0 means the desk refused, and becomes a Lua error with `why`.
typedef struct {
    void       *ctx;
    int32_t     (*add_paper)(void *ctx, const char *doc, int32_t x, int32_t y, int32_t angle);   // id, 0 = refused
    bool        (*slide_paper)(void *ctx, int32_t id, int32_t x, int32_t y, int32_t ticks);
    bool        (*remove_paper)(void *ctx, int32_t id);
    bool        (*set_text)(void *ctx, int32_t id, const char *field, const char *text);
    void        (*play)(void *ctx, const char *sound);
    void        (*log)(void *ctx, const char *text);
    void        (*draw_text)(void *ctx, const char *text, int32_t x, int32_t y, int32_t size, uint32_t rgba);   // 0xRRGGBBAA
    void        (*draw_rect)(void *ctx, int32_t x, int32_t y, int32_t w, int32_t h, uint32_t rgba);
    const char *(*why)(void *ctx);
} ScriptHost;

typedef struct { int32_t x, y; bool pressed; } ScriptInput;       // whole canvas units
typedef struct {
    const char *art, *doc, *region;                               // region NULL = none
    int32_t     paper, value, x, y;                               // value counts only with a region
} ScriptStamp;

// game.docs, copied out of Lua. Names and texts point into `strings`.
enum { DOC_MAX = 32, DOC_ITEM_MAX = 1024, DOC_STRINGS = 64 * 1024 };
typedef enum { DOC_TEXT, DOC_FIELD, DOC_REGION } DocItemKind;
typedef struct {
    DocItemKind kind;
    const char *text;                    // the text, or the name of the field or region
    int32_t     x, y, w, h;              // whole document units; w = wrap width for text and fields, 0 = none
    int32_t     size, value;             // text size, or the region's value
} DocItem;
typedef struct { const char *name; uint32_t hash; int32_t w, h; uint32_t first_item, item_count; } DocDef;
typedef struct {
    DocDef   docs[DOC_MAX];              // sorted by name
    DocItem  items[DOC_ITEM_MAX];
    char     strings[DOC_STRINGS];
    uint32_t doc_count, item_count, string_bytes;
} DocSet;

typedef struct { const char *name; const char *text; size_t len; } ScriptFile;   // name without folder: "main.lua"

Script     *script_create(void *memory, size_t bytes, uint64_t seed, const ScriptHost *host);   // all Lua memory comes from this block
void        script_destroy(Script *s);
void        script_seed(Script *s, uint64_t seed);                // restarts the random generator, exactly as script_create does

// A commit is the state and the random generator that a rollback returns to. Successful calls of script_load, script_start and
// script_restore commit by themselves. A tick is many calls, so there the caller decides when it was good.
bool        script_commit(Script *s);                             // false: the state holds something that cannot be saved
void        script_rollback(Script *s);                           // keeps script_error; without a commit, no state is left

// Compiles and swaps in all files at once; one of them is main.lua. State is kept, new fields of new_state()
// get their defaults, and *docs is filled in. On any error the old code stays, *docs is untouched and false is returned.
bool        script_load(Script *s, const ScriptFile *files, uint32_t count, DocSet *docs);
// For collecting the files: start with main.lua and *at = 0, and call this until it returns false. It finds each `require "x"`
// in the text, also in comments, so a file that does not exist is no mistake yet: script_load knows better.
bool        script_next_require(const ScriptFile *file, size_t *at, char name[SCRIPT_NAME_MAX + 1]);
bool        script_start(Script *s);                              // fresh state, then on_start
bool        script_stamp(Script *s, const ScriptStamp *stamp);    // on_stamp
bool        script_tick(Script *s, const ScriptInput *in);        // on_tick
bool        script_draw(Script *s);                               // on_draw may not change state; if it does, the change is undone
size_t      script_save(Script *s, void *dst, size_t cap);        // random generator and state; 0 on error
bool        script_restore(Script *s, const void *src, size_t len);   // false on malformed input, then nothing has changed
void        script_hash(Script *s, uint64_t *random, uint64_t *state);
const char *script_error(const Script *s);                        // file, line and message; "" after a successful call

// For the editor. script_check only looks for mistakes the compiler can see: nothing runs, nothing changes but script_error.
bool        script_check(Script *s, const ScriptFile *file);
// The state as lines of "depth<tab>name<tab>value", tables without a value, in a fixed order. Cut to fit. Returns the bytes.
size_t      script_describe(Script *s, char *dst, size_t cap);

size_t      script_memory_peak(const Script *s);                  // the most bytes Lua ever held
const char *script_api_name(uint32_t i);                          // the functions in the qge table; NULL past the last one

// Plays the same input through two equal worlds. The second one is saved, gets its scripts loaded again and is restored
// every `every` ticks. A difference means the script keeps data outside `state`; `why` says so and names the tick.
typedef struct {
    const SimRules *straight, *reloaded;                          // two separate worlds with the same rules, before init
    bool          (*reload)(void *state);                         // script_load with the same files, in the second world
    void           *buffer;                                       // for one save
    size_t          buffer_bytes;
} HiddenStateTest;
bool        script_hidden_state(const HiddenStateTest *t, uint64_t seed, const InputFrame *inputs, uint32_t ticks, uint32_t every,
                                char *why, size_t why_bytes);
#endif
