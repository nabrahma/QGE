// Shared by the files of src/script. Other modules include qge_script.h.
//   qge_script.c    the host: loading, calling, saving, and the functions for papers
//   script_things.c a thing as a Lua value: its properties, its own fields, its functions
//   script_room.c   kinds, the room and its tick, and the functions that ask or change the room
//   script_mistakes.c what is left out in a finished game after it failed again and again
//   script_docs.c   game.docs
#ifndef QGE_SCRIPT_PRIVATE_H
#define QGE_SCRIPT_PRIVATE_H
#include "script/heap.h"
#include "script/qge_script.h"
#include "lauxlib.h"

enum { SCRIPT_LINE = 1024, PLACE_BYTES = 80 };             // bytes of an error message, and of "things/hero.lua:12: "
enum { SCRIPT_COMMIT_CAP = SCRIPT_STATE_CAP + SCRIPT_FIELDS_CAP };      // what a commit holds, and what is hashed
enum { SPAWN_DEPTH = 256 };            // qge.spawn in on_spawn in qge.spawn... Lua itself ends such a chain at 200

typedef struct { bool is_text; lua_Integer number; const char *text; size_t bytes; } Key;

// Which part of the game is running. Each function is allowed in some of them. IN_ROOM: only in a game that has a room.
enum { IN_FILES = 1, IN_NEW_STATE = 2, IN_RULES = 4, IN_DRAW = 8, IN_ALL = 15, IN_ROOM = 16 };

// What main.lua says about the room, in C, so that a tick does not have to ask Lua for it.
enum { ON_SPAWN, ON_TICK, ON_TOUCH, ON_LEAVE, ON_REMOVE, KIND_CALLBACKS, KIND_TABLE = KIND_CALLBACKS, KIND_SLOTS };
typedef struct {
    bool     has_room;                  // main.lua has kinds or a scene
    char     scene[ASSET_NAME];         // the first one, "" = an empty room
    uint32_t count;                     // of kinds. Kind n is thing n + 1 in `gives`
    World   *gives;                     // what each kind gives to its things: exactly the properties that are `given` there
    char     names[SCRIPT_MAX_KINDS][THING_NAME];
    uint32_t hash[SCRIPT_MAX_KINDS];    // of the name, no two alike
    uint8_t  has[SCRIPT_MAX_KINDS];     // bit n: callback n is there
    int      table;                     // registry reference: [n * KIND_SLOTS + slot + 1] = callback or the kind's own table
} Kinds;

enum { MUSIC_FULL = 1000, MUSIC_FADE = 30 };                   // volume 1; and the ticks of a fade when nobody says how long
typedef struct { char name[SCRIPT_NAME_MAX + 1]; uint16_t volume; } Music;               // zeros behind the name; name "" = none, and then the volume is 0

// Saved and undone with the state, but not part of it and of no hash.
typedef struct {
    char scene[ASSET_NAME];                        // of the room; "" = an empty one, or a save from before there was this name
    bool fields_unknown;                           // an old save: nobody knows which fields the new_state() of then had
    bool enters_first;                             // game.on_load asked for next_scene, so it is entered before anything of this room runs
} Aside;

typedef struct {
    const ScriptFile *files;
    uint32_t          count;
    int               game, results, chunks, fields;   // registry references of the new version
    uint32_t          version;
    bool              keeps;
    Kinds             kinds;
    size_t            commit_bytes;                    // of the state with its new fields, in `work`
    bool              merged;
    bool              own_pause;
} Load;

// ---- mistakes in a finished game, see script_mistakes.c. No part of the state ----
typedef struct { int32_t kind; int32_t slot; uint32_t id; } Blame;                     // whose callback it is. kind -1: none of a thing. id 0: of all things of this kind
typedef struct { Blame who; int32_t row, score; } Strike;
typedef struct {
    uint32_t id;                                                   // whose. Of the whole kind: the one that was tried last, for the next try takes another
    uint32_t since, until, rest;                                   // ticks of Mistakes.tick: left out since, not tried before, and how long the last rest was
} Rest;
typedef struct {
    Rest     one[3], all;                                          // with the third thing it is the whole kind
    uint32_t count;                                                // of `one`
    bool     whole_kind;                                           // and `all` counts
    uint32_t tries;                                                // the one with which the kind is tried in this tick, 0 = none
    struct { uint32_t id, tick, rest; } back[2];                   // the thing, and the kind, that came back last: when, and after what rest. tick 0 = none
    uint8_t  *place;                                               // the one in Mistakes.places that leads here, NULL = this one is free
} LeftOut;
typedef struct {
    bool     on;                                                   // script_for_player
    uint32_t room;                                                 // all of it is about this one
    uint8_t  places[SCRIPT_MAX_KINDS][KIND_CALLBACKS];             // 1 + where it is in `out`, 0 = nothing of this kind was left out here. All of a Script lies in the memory of the game
    LeftOut  out[128];
    uint32_t tick;                                                 // ticks of this room that were begun, also those that were undone
    Blame    tried[16];                                            // what is run again after its rest, until a tick is good or it fails. id 0: a kind
    bool     ran[16];                                              // in this tick
    uint32_t tried_count;
    bool     stumbled;                                             // the last tick failed, and so nothing new is tried in this one
    bool     often;                                                // what was left out last did not fail in a row, but in most of the ticks
    bool     hurt;                                                 // something did not come back for so long that the player should know
    uint32_t said[128], said_count;                                // hashes of what the log has heard in this room
    Strike   strikes[16];
    uint32_t strike_count, haste;                                  // haste: so many were left out since the last good tick
    Blame    blame, last, failed;                                  // who runs now, who ran last in this tick, and who ran when it failed
    bool     overran, at_commit, found, looking;                   // how it failed: out of time or memory; the state cannot be saved, and that was seen after the tick, or right after the one to blame
    int32_t  calls;                                                // callbacks of this tick that are over, main.lua counted as one
    bool     looks;                                                // after callback look_at the state is written as a check. good, bad: it was fine after that one, and was not after this one
    int32_t  look_at, good, bad, end;
    uint32_t draw_rest[2];                                         // so many pictures without on_draw_under, and without on_draw
} Mistakes;

struct Script {
    lua_State  *L;
    ScriptHost  host;
    Heap        heap;
    Pcg32       random;
    uint64_t    first_random;        // where script_seed put it, for a rollback before the first commit
    bool        own_pause;                        // of the game: Escape and Start are its own
    int         game, results, fields, state;   // registry references: what main.lua returned, what every file returned,
                                                // the names in new_state() as a tree (see push_names), the live state
    uint32_t    version;             // game.version
    bool        keeps;               // new_state() makes a table `kept`
    Aside       aside, aside_commit;
    int         anew;                // ScriptAnew of the last script_restore
    int64_t     steps;               // instructions, and work that is worth as many. `long` has 32 bits on Windows, and one wish for too much memory would overflow it
    bool        hurried;             // the hook comes with every instruction, for the limit is reached
    char        full_at[PLACE_BYTES];         // "main.lua:12: ", where the memory was full in this call; "" = it was not
    unsigned    where;               // IN_*
    const char *callback;            // "on_tick", for error messages
    const char *callback_kind;       // of which kind, or NULL
    const char *draws;               // "on_draw", or both functions when the game has them, for error messages
    const ScriptSet *sets;           // script_set_first
    uint32_t    set_count;
    bool        dirty;               // the live state or the random generator may differ from the commit
    uint8_t    *commit, *work;       // SCRIPT_COMMIT_CAP each
    size_t      commit_bytes;        // 0 = no commit yet
    Key        *keys;
    uint32_t    key_count;
    Load       *load;                // while files are being loaded
    const char *chain[SCRIPT_MAX_FILES];   // files that are running now, each one required by the one before
    uint32_t    chain_length;
    DocSet      docs;                // of the version that is being loaded
    char        error[SCRIPT_LINE];
    Music       music;               // part of the state
    uint32_t    music_fade;          // ticks, and this is not
    bool        told_of_presses;     // that a desk has none, once
    uint32_t    sounds_missing[32], sounds_missing_count;   // hashes: the log names each one once

    // the room
    ScriptRoom  room;                // world is NULL when nobody gave one
    Kinds       kinds;
    uint32_t    names_kept[2];       // own names that script_things.c has looked at, for things and for the room
    uint32_t    clips_missing[32], clips_missing_count;   // hashes: the log names each one once
    uint32_t    kinds_missing[32], kinds_missing_count;   // the same for kinds that a saved room had
    uint32_t    room_number;         // part of the state, and of every reference to a thing: ids begin again in the next room
    int         own;                 // registry reference: [id] = the own fields of that thing, [0] = of the room. Part of the state
    char        next_scene[ASSET_NAME];              // qge.load_scene asked for it. Part of the state
    ScriptInput input;               // what input:down and the like answer from
    bool        has_input;           // on_tick is running, so `input` is the one of this tick
    uint32_t    leaving[MAX_THINGS], leaving_count;  // things in the middle of being removed
    bool        told[MAX_THINGS];                    // the on_remove of leaving[i] has begun
    bool        entering;                            // the next room is being made: nobody is left out there, and nobody is blamed
    Mistakes    mistakes;
    uint32_t    coming[SPAWN_DEPTH], coming_count;   // things in the middle of being made. When a pcall catches an error there, they go again
};

static inline Script *self(lua_State *L) { return *(Script **)lua_getextraspace(L); }
static inline void drop_ref(lua_State *L, int *ref) {
    luaL_unref(L, LUA_REGISTRYINDEX, *ref);
    *ref = LUA_NOREF;
}

// ---- qge_script.c ----
int         qge_lua_works(lua_State *L, unsigned long long steps);     // these two for lua_config.h
void        qge_lua_throws(lua_State *L, int status);
// Collects the keys of the table at `index`, whole numbers first, then texts in byte order. They stay valid until
// keys_drop(first), as long as the table keeps them. NULL, with a message pushed, when a key is something else.
const Key  *sorted_keys(lua_State *L, int index, uint32_t *count);
void        keys_drop(lua_State *L, const Key *first);
void        push_key(lua_State *L, const Key *key);
bool        utf8_valid(const char *text, size_t bytes);
const char *type_name(lua_State *L, int i);                        // as in Lua, and "thing" and "room"

// A function of the qge table, or of a thing.
typedef struct {
    const char   *name;
    lua_CFunction fn;
    int           min, max;            // number of arguments, without the thing itself
    unsigned      where;               // IN_*
} ApiFunction;
void        push_api(lua_State *L, const ApiFunction *f, const char *prefix, lua_CFunction call);   // the function for scripts; it runs `call`
const ApiFunction *running_api(lua_State *L);
const char *running(lua_State *L);                                 // its name with the prefix: "qge.spawn"
void        check_call(lua_State *L, int given);                   // is it allowed here, and with so many arguments?
int         bad_argument(lua_State *L, const char *argument, const char *what);
int32_t     whole(lua_State *L, int i, const char *argument, int64_t min, int64_t max);
double      number(lua_State *L, int i, const char *argument, double min, double max);
float       degrees(lua_State *L, int i, const char *argument);        // any finite number; beyond a million, whole circles go first
const char *text_argument(lua_State *L, int i, const char *argument, size_t limit);
void        begin_callback(Script *s, const char *name, const char *kind);               // whom to blame for what comes now
void        push_state(lua_State *L);
bool        script_guarded(Script *s, lua_CFunction fn, void *argument);                 // the only way into Lua: an error ends the call and nothing else
void        no_addresses(lua_State *L, int i);                     // an error when the text of this value would be another one on every run
// One line in the log that `qge check` shows as a warning: "qge: main.lua:12: ...". The place is where the script is now, or
// what `place` says: "main.lua:12: ", or "".
void        remark(lua_State *L, const char *place, const char *format, ...);
// While files are being loaded: where `name` gets the value on top of the stack, "main.lua:12: ". Without a line when that is not known.
const char *place_of(lua_State *L, const char *file, const char *name);
bool        read_by_anybody(const Load *load, const char *name);   // does a file ask for .name or call :name?

void        write_check(lua_State *L);                             // an error when the state could not be saved as it is now

// ---- script_mistakes.c ----
Blame       blame_set(Script *s, Blame who);                       // who runs from now on. Returns who did, to put back afterwards
bool        left_out(Script *s, Blame who);                        // asked right before it would be called. False can mean that it is tried again now
void        callback_over(lua_State *L, Blame who);                // after every callback of a room's tick, first for main.lua with kind -1
void        mistakes_begin(Script *s);                             // before them
void        mistakes_tick(Script *s);                              // the room begins a tick, once in each
void        mistakes_note(Script *s, bool overran);                // a call has just failed
void        mistakes_good_tick(Script *s);
void        mistakes_forget(Script *s);
bool        draw_rests(Script *s, int layer);                      // 0: on_draw_under, 1: on_draw
void        draw_failed(Script *s, int layer);

// ---- script_things.c ----
void        push_thing(lua_State *L, uint32_t id);                 // of this room; 0 = nil
void        push_reference(lua_State *L, uint32_t room, uint32_t id);
bool        is_thing(lua_State *L, int i, uint32_t *room, uint32_t *id);                 // also the room itself, with id 0
uint32_t    thing_argument(lua_State *L, int i, const char *argument);                   // the id of one that is there, or an error
void        thing_label(const Script *s, uint32_t id, char *out, size_t cap);            // "imp 17", for messages
bool        push_own(lua_State *L, uint32_t id, bool make);        // the table with its own fields. False, and nothing pushed, when it has none
// Sets what `key` names, both at places of the stack: a property or an own field. who: for messages, such as "imp 17".
void        set_field(lua_State *L, uint32_t id, const char *who, int key, int value);
typedef enum { FIELD_OWN, FIELD_WHOLE, FIELD_PART } FieldKind;     // an own one, a property, one number of three as `x`
FieldKind   field_kind(lua_State *L, const char *who, int key, const Prop **prop);       // a remark when it was probably meant to be another name
void        set_property(lua_State *L, World *w, uint32_t id, const char *who, int key, int value);     // three numbers as a list are fine here
void        clip_length_now(Script *s, uint32_t id);               // after its clip or its model changed
void        remove_thing(lua_State *L, uint32_t id);               // with its family; on_remove first
void        drop_thing(lua_State *L, uint32_t id);                 // the same without on_remove, for one that was never quite there
bool        close_to(const char *name, uint32_t bytes, const char *right);                // is it a slip of the pen for `right`?
void        things_setup(lua_State *L);                            // once

int32_t     nearest_word(const char *word, size_t bytes, const char *const *words, uint32_t count);     // the one that was probably meant, or -1
// A table with named values, as the last argument of many functions. Ask for each one that exists, then options_end refuses the rest.
typedef struct { lua_State *L; int table; const char *known[24]; uint32_t count; } Options;
Options     options_begin(lua_State *L, int i, const char *example);                   // nothing given is fine. example: "distance = 1", for the message
bool        option(Options *o, const char *name);                  // true: its value is on the stack, pop it
float       option_number(Options *o, const char *name, double fallback, double min, double max);
float       option_degrees(Options *o, const char *name, double fallback);
void        option_text(Options *o, const char *name, char *out, size_t cap);     // "" when it is not there
bool        option_yes(Options *o, const char *name, bool fallback);
void        options_end(Options *o);

// ---- script_room.c ----
extern const ApiFunction ROOM_API[];
uint32_t    room_api_count(void);
const char *callback_name(int slot);
int32_t     kind_of(const Kinds *kinds, const World *w, uint32_t id);                    // its place, or -1
void        push_kind_slot(lua_State *L, int32_t kind, int slot);  // a callback, or KIND_TABLE
void        kinds_read(lua_State *L, int game, Kinds *out);        // from the table that main.lua returned
void        kinds_changed(Script *s, const Kinds *old);            // gives every thing what is new since `old`, and takes back what is gone
bool        scene_there(Script *s, const char *name);      // "" is always there: it is the empty room
void        say_gone_kinds(Script *s);                     // of things in this room, each kind once
void        kind_given(Script *s, uint32_t id, const Kinds *old, int32_t was);           // the same for one thing. was: its kind in `old`, -1 = it had none
void        kind_of_today(Script *s, uint32_t id);                 // the same when nobody knows its kind of before: what is not `given` is as this one says
void        kind_known(lua_State *L, const char *kind);            // or an error that names the closest one
void        enter_room(lua_State *L, const char *scene);           // "" = an empty one
void        push_input(lua_State *L, const ScriptInput *in);
void        input_setup(lua_State *L);
bool        in_side(lua_State *L);                         // the room is seen from the side
const char *second_name(lua_State *L);                         // what counts beside x: "z" there, else "y"
float       over(float v);                                 // that number as the functions of the world want it, or back

// ---- doc_file.c: filling a DocSet, from both sides. `why` names no place ----
#define DOC_STRINGS_FULL "all documents together hold more than 256 KiB of text"
const char *docs_keep(DocSet *docs, const char *text, size_t bytes);                     // NULL: no room
bool        doc_begin(DocSet *docs, const char *name, bool in_lua, const DocPart *paper, char why[WORLD_WHY]);
bool        doc_page(DocSet *docs, bool first, const DocPart *page, char why[WORLD_WHY]);        // of the newest document
bool        doc_item(DocSet *docs, DocBlockKind kind, const DocPart *part, char why[WORLD_WHY]);  // on its newest page

// ---- script_things.c ----
enum { PROP_TYPE_BYTES = 64 };
void        prop_lua_type(const Prop *p, char type[PROP_TYPE_BYTES]);                     // as kit/api/*.lua says it

// ---- script_docs.c ----
// Checks the table at `index` and fills *docs. A mistake is a Lua error that names the document and the item.
void       docs_read(lua_State *L, int index, const char *file, DocSet *docs);
void       desk_read(lua_State *L, int index, const char *file, DocSet *docs);           // game.desk, after docs_read; nil = a desk as it always was
void       achievements_read(lua_State *L, int index, const char *file, DocSet *docs);
void       stamps_read(lua_State *L, int index, const char *file, DocSet *docs);         // the same for game.stamps, after docs_read; nil = the game has none
void       docs_copy(DocSet *to, const DocSet *from);              // texts point into the new copy
#endif
