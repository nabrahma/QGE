// Runs the game's Lua code. No Lua type appears here. kit/api/qge.lua is the other side of this contract.
#ifndef QGE_SCRIPT_H
#define QGE_SCRIPT_H
#include "base/base.h"
#include "sim/sim.h"
#include "world/world.h"

enum {
    SCRIPT_STATE_CAP = 256 * 1024,                                // the game's `state` as bytes
    SCRIPT_FIELDS_CAP = 512 * 1024,                               // the own fields of all things together
    SCRIPT_SAVE_CAP = SCRIPT_STATE_CAP + SCRIPT_FIELDS_CAP + SCRIPT_STATE_CAP + 256,        // the most that script_save_whole writes: these, the names of the fields, and the room
    SCRIPT_MEMORY = 16 * 1024 * 1024 + 2 * SCRIPT_FIELDS_CAP,     // so Lua itself has as much as in v0.1
    SCRIPT_MAX_LUA = 128, DOC_MAX = 128,                           // files with rules, and kinds of paper
    SCRIPT_MAX_FILES = SCRIPT_MAX_LUA + DOC_MAX, SCRIPT_MAX_KINDS = 256,
};
enum {                                                            // what the host functions below can rely on
    SCRIPT_COORD_MAX = 1000000,                                   // positions, sizes and angles are within +- this
    SCRIPT_TEXT_MAX = 155,                                        // bytes in set_text
    SCRIPT_LINE_MAX = 1023,                                       // bytes in draw_text and in game.docs
    SCRIPT_NAME_MAX = 63,                                         // bytes in names: documents, fields, regions, sounds, files
};
typedef struct Script Script;

// One qge.sparks: a burst for the picture. The game never sees it again. kit/api/qge.lua explains the numbers.
typedef struct {
    float    x, y, z, speed, up, turn, width, size, seconds, gravity, glow, cover;
    int32_t  count;
    uint32_t color;                                               // 0xRRGGBBAA
    char     image[ASSET_NAME];                                   // of the project; "" = round spots
    bool     side;                                                // turn and width are in the picture: 90 right, 180 up
    float    floor;                                               // where they come to lie, in a side room. Else 0
    float    trail;                                               // seconds of its way that stay behind each as a thin band
    struct {                                                      // what each one bursts into when it is over; count 0 = nothing
        float    speed, up, size, seconds, gravity, glow, cover;
        int32_t  count;
        uint32_t color;
        char     image[ASSET_NAME];
        bool     lands;                                           // where it meets the ground, and nowhere else
    } into;
} ScriptSparks;

// One qge.draw_text with everything that was said about it. In the middle or to the right, every line of the text by itself.
enum { ALIGN_LEFT, ALIGN_MIDDLE, ALIGN_RIGHT };
typedef struct {
    const char *text;
    int32_t     x, y, size;                                       // x is the left end of the text, its middle or its right end
    uint32_t    color;                                            // 0xRRGGBBAA
    int32_t     align;
    int32_t     width;                                            // lines that are longer break. 0: only where the text says so
    float       written;                                          // 0 to 1: how much of it is there already, for words that appear one after the other
} ScriptText;

// One qge.draw_image with everything that was said about it.
typedef struct {
    const char *name;                                             // an image of the project
    int32_t     x, y, w, h;                                       // w 0: as wide as h makes it. Both 0: a texel is one canvas unit
    int32_t     frame, columns, rows;                             // columns 0: as the name of its file says
    uint32_t    color;                                            // 0xRRGGBBAA, multiplies
    float       turn;                                             // degrees around its middle
    bool        flip;
} ScriptImage;

// One qge.play with everything that was said about it. For the ears only: the game never hears of it again.
typedef struct {
    const char *name;
    float       volume, pitch, vary;                              // 0 to 1, 0.5 to 2, 0 to 1
    bool        placed;                                           // it comes from x, z in the room
    float       x, z;
    float       echo;                                             // 0 to 1: how much of it the room answers
} ScriptPlay;

// One paper as qge.paper and on_drop show it. The names are only good until the next call.
typedef struct {
    const char *doc, *area;                                       // area NULL = in none
    int32_t     id, x, y, angle;                                  // the middle in whole canvas units; degrees from 0 to 359
    int32_t     over, above;                                      // the next paper below its middle and the next one above it, 0 = none
    int32_t     page;                                             // the side that lies on top, from 1
    bool        held, locked;
} ScriptPaper;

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
    // For games with a room. All of these may be NULL.
    bool        (*scene)(void *ctx, const char *name, const char **text, size_t *bytes);   // the text of scenes/<name>.scene
    void        (*sparks)(void *ctx, const ScriptSparks *burst);
    float       (*clip_seconds)(void *ctx, const char *model, const char *clip);           // 0 = not known. The game depends on it, so it may not depend on what is loaded
    // For every game, and these may be NULL too.
    void        (*play_with)(void *ctx, const ScriptPlay *sound);  // instead of play, which knows only the name
    void        (*draw_text_with)(void *ctx, const ScriptText *text);     // instead of draw_text, which begins every text at x
    void        (*text_size)(void *ctx, const ScriptText *text, int32_t out[2]);           // how wide and how high draw_text_with would draw it, rounded up. Only during script_draw
    bool        (*has_sound)(void *ctx, const char *name);        // false: the log says once that there is no such sound. The game goes on all the same
    // Where something is in the picture that is being drawn, in whole canvas units: `at` in the room, or counted from where the picture
    // of the thing `id` stands. False: not to be seen there. Only during script_draw, and for games with a room.
    bool        (*to_screen)(void *ctx, uint32_t id, const float at[3], int32_t place[2]);
    void        (*view)(void *ctx, int32_t out[4]);               // left, top, right and bottom of the picture that is being drawn, in canvas units. Only during script_draw
    // What a player presses for ACTION_... (one bit), or for walking (0), as it is printed there: "Space", "A". Of what they hold now. Only during script_draw
    void        (*key_name)(void *ctx, uint32_t action, char *out, size_t cap);
    bool        (*hold_stamp)(void *ctx, const char *name);       // NULL = none, and the keys take none either
    bool        (*clear_stamps)(void *ctx, int32_t id);
    bool        (*paper)(void *ctx, int32_t id, ScriptPaper *out);        // false: it is not there
    int32_t     (*nth_paper)(void *ctx, const char *doc, uint32_t nth);   // the id of the nth of this kind from the lowest up, 0 = there are no more, -1 = refused. doc NULL = of all
    bool        (*raise_paper)(void *ctx, int32_t id);
    bool        (*lock_paper)(void *ctx, int32_t id, bool on);
    bool        (*set_picture)(void *ctx, int32_t id, const char *name, const char *picture);             // picture NULL = the one in the document again
    bool        (*set_page)(void *ctx, int32_t id, int32_t page); // from 1
    void        (*draw_image)(void *ctx, const ScriptImage *image);
    bool        (*achieve)(void *ctx, const char *id);            // false: the game has no such achievement
    void        (*close_lens)(void *ctx);                         // until its key goes down anew
    void        (*over_papers)(void *ctx);                        // during script_draw: what was drawn so far lies under the papers, what comes now over them
} ScriptHost;

// What input:down(name) and the like know, as bits.
enum { ACTION_ATTACK = 1, ACTION_SPECIAL = 2, ACTION_DASH = 4, ACTION_USE = 8, ACTION_FIRST = 16, ACTION_SECOND = 32, ACTION_MENU = 64, ACTION_JUMP = 128, ACTION_COUNT = 8 };
typedef struct {
    int32_t  x, y;                                                // the cursor, whole canvas units
    bool     pressed;                                             // the left button went down
    uint8_t  down, went_down, went_up;                            // ACTION_...; the last two since the same functions were asked before
    float    move_x, move_z;                                      // one long at most, as the functions of the world have it; scripts read move_x and move_y, or move_z in a side room
    bool     gamepad;                                             // the last press came from one
    bool     aims;                                                // there is a room, so aim_x and aim_z mean something: a place on the ground, or on the wall of a side room
    float    aim_x, aim_z;
    bool     side;                                                // the room is seen from the side: move_z and aim_z are how far down there
    float    steer_x, steer_y;                                    // the stick or the keys as they are, right and down: for menus. Also on a desk
    int32_t  wheel;                                               // notches, up is more than 0. Also on a desk
} ScriptInput;
// One of game.achievements, for the achievements of Steam and the list in the pause screen.
enum { ACHIEVEMENTS = 100, ACHIEVEMENT_ID = 47 };                  // Steam takes no more of either from a new game
typedef struct { const char *id, *name, *says; bool hidden; } Achievement;       // hidden: until it is done nobody is told what it is
typedef struct {                                                  // for on_stamp and on_click
    const char *art, *doc, *region;                               // art NULL = a click; doc NULL = on the empty desk, only for a click; region NULL = none
    int32_t     paper, value, x, y;                               // value counts only with a region. x, y: on the document, or on the empty desk
    int32_t     page;                                             // of the paper, from 1
} ScriptStamp;

// One of game.stamps: what the player's right button prints.
enum { STAMP_KINDS = 32, STAMP_SIZE = 30, STAMP_HEIGHT = 52, STAMP_WIDTH = 176 };   // the last three are what a stamp gets when it does not say
enum { TOOL_CONNECT = 1, TOOL_REFUSE = 2 };                       // the numbers of the names "connect" and "refuse": older saves have them
typedef enum { FRAME_DOUBLE = 1, FRAME_SINGLE, FRAME_NONE } StampFrame;   // the first two as the shader calls them
typedef struct {
    const char *name, *text;
    uint16_t    number;                                           // made from the name, so that a print stays the same when others come and go. Never 0
    uint8_t     key;                                              // 1 to 9 takes it, 0 = no key does
    uint8_t     frame;
    const char *picture;                                          // it prints this image instead of the text and the frame; NULL = none
    int32_t     w, h, size;                                       // w 0 = as wide as the text or the image makes it
    uint32_t    color;                                            // 0xRRGGBBAA
} StampDef;

// game.desk: how the desk looks, and where papers lie smaller on it.
enum { DESK_AREAS = 8, SHARE_ONE = 256, SHARE_MIN = 26 };         // a share is how large a paper is drawn: 256 = one unit of it is one of the canvas
typedef struct { const char *name; int32_t x, y, w, h, share; } DeskArea;                  // whole canvas units
typedef struct {
    uint32_t color, mat;                                          // 0xRRGGBBAA
    bool     has_mat;
    const char *picture;                                          // an image over all of the desk, under the mat; NULL = none
    uint32_t area_count;
    DeskArea areas[DESK_AREAS];                                   // as they are listed: where two overlap, the first one counts
} DeskDef;

// Kinds of paper, from game.docs and from the files documents/<name>.doc: a head, then blocks such as [paper], [text] and [region] with
// a line for each property. One table for every block says all about its properties. Files, game.docs, the inspector and the help
// read the tables and nothing else.
enum { DOC_ITEM_MAX = 4096, DOC_STRINGS = 256 * 1024, DOC_PAGES = 16, DOC_SIDE_MAX = 8192 };
enum { DOC_PLAIN, DOC_TYPED };           // fonts
typedef enum { DOC_TEXT, DOC_FIELD, DOC_REGION, DOC_BOX, DOC_LINE, DOC_PICTURE, DOC_PAPER, DOC_PAGE, DOC_BLOCKS } DocBlockKind;    // up to DOC_PICTURE: what a document can hold
typedef struct {                         // one block, as the tables fill it
    int32_t  at[2], size[2], to[2];      // whole document units from the top left corner of the paper: right, down
    int32_t  letters, width, value, corner, edge, frame;
    uint32_t color, edge_color;          // 0xRRGGBBAA
    uint8_t  align, font, underline, flip;                // ALIGN_..., DOC_PLAIN or DOC_TYPED, 0 or 1, 0 or 1
    char     name[SCRIPT_NAME_MAX + 1], text[SCRIPT_LINE_MAX + 1], picture[ASSET_NAME];
} DocPart;
typedef struct {
    const char *head, *api, *help;       // [head] in a file; the name of the same thing in kit/api/papers.lua; one sentence
    const char *lua;                     // the key in game.docs that says what an item is, and
    uint32_t    carries, needed;         // the property that stands there. The first so many properties have to be given
    PropTable   table;                   // of DocPart
} DocBlock;
extern const DocBlock DOC_BLOCK[DOC_BLOCKS];
void doc_part_start(DocPart *part, DocBlockKind kind);                    // the usual values of a new one

// game.docs, game.stamps, game.desk and the files, checked. Names and texts point into `strings`.
typedef struct {
    const char  *text;                   // the text, or the name of the field, region or picture
    const char  *picture;                // the image of a picture, "" = none until the game gives it one
    DocBlockKind kind;
    int32_t      x, y, w, h;             // w of a text or field: where its lines break, 0 = nowhere. Of a line: how far its end is from its beginning, also below 0
    int32_t      size, value;            // of the letters, or how wide a line is; the region's value
    uint32_t     color, edge_color;      // 0xRRGGBBAA
    int32_t      corner, edge, frame;
    uint8_t      align, font, underline, page, flip;      // page: from 0
    uint8_t      pad[3];                                  // named, because items are compared byte by byte
} DocItem;
typedef struct {
    const char *name;
    uint32_t    hash;
    int32_t     w, h;
    uint32_t    first_item, item_count, page_count;       // of all pages together; page_count: 1 to DOC_PAGES
    uint32_t    color, page_color[DOC_PAGES];             // 0xRRGGBBAA; of a page 0 = that of the paper
    const char *picture, *page_picture[DOC_PAGES];        // fills the paper; of a page NULL = that of the paper, which may be NULL, too
    int32_t     corner;
    bool        in_lua;                                   // from game.docs, not from a file
} DocDef;
typedef struct {
    DocDef   docs[DOC_MAX];              // sorted by name
    DocItem  items[DOC_ITEM_MAX];
    StampDef stamps[STAMP_KINDS];        // sorted by name
    DeskDef  desk;
    Achievement achievements[ACHIEVEMENTS];                       // in the order of the game
    uint32_t achievement_count;
    char     strings[DOC_STRINGS];
    uint32_t doc_count, item_count, stamp_count, string_bytes;
    bool     hears_hand;                 // the game has on_click or on_drop
    bool     pictures;                   // something here shows an image, or a file says draw_image or set_picture: then the desk needs the images
} DocSet;

// name: "main.lua" without a folder, "things/hero.lua" or "documents/passport.doc". Everything of a game that is loaded at once.
typedef struct { const char *name; const char *text; size_t len; } ScriptFile;
bool        doc_name(const char *file, char name[SCRIPT_NAME_MAX + 1]);   // documents/passport.doc is passport. False: it is no document
// Adds what one file says. The set keeps what it held before, but after an error it is good for nothing. docs_sort when all are there.
bool        doc_read(DocSet *docs, const char *name, const char *text, size_t bytes, SceneError *error);
void        docs_sort(DocSet *docs);
uint16_t    doc_key(DocBlockKind kind, const char *name);  // of a field or a picture: under this number a paper keeps what the game wrote there. No document has two that are equal

// Changing a file. Its text is the truth: what nobody changed keeps every byte, remarks, blank lines and line ends, too. The blocks have
// numbers from 0, which is [paper], in the order of the file, so the items of a document are its blocks without [paper] and the [page]s.
// Blank lines and remarks above a block belong to it. `block` and `to` count as before the change.
typedef enum { DOC_SET, DOC_ADD, DOC_REMOVE, DOC_MOVE } DocChangeKind;
typedef struct {
    DocChangeKind  what;
    uint32_t       block;                // DOC_SET, DOC_REMOVE, DOC_MOVE
    uint32_t       count;                // DOC_REMOVE, DOC_MOVE: so many from there on, such as a whole page. 0 counts as 1
    uint32_t       to;                   // DOC_ADD, DOC_MOVE: in front of this block. As many as there are blocks: behind the last one
    DocBlockKind   kind;                 // DOC_ADD
    const DocPart *part;                 // DOC_SET, DOC_ADD: the values of
    uint64_t       given;                // these properties, a bit for each in its table. DOC_ADD also writes all that are needed
    uint64_t       dropped;              // DOC_SET: these lines go, and the usual value holds again
} DocChange;
// Bytes, without a zero at the end; 0 = not done, and why. The result can still break a rule of the whole document, such as a text
// outside of its paper: doc_read says so.
size_t      doc_write(const char *text, size_t bytes, const DocChange *change, char *out, size_t cap, char why[WORLD_WHY]);
uint32_t    doc_blocks(const char *text, size_t bytes, DocBlockKind *kinds, uint32_t cap);    // how many there are, and the first `cap` of what they are: DOC_BLOCKS = nothing we know
// One of them, for an inspector: its values, and which of them the file gives. When all is well, error->line is that of its head.
bool        doc_block(const char *text, size_t bytes, uint32_t block, DocBlockKind *kind, DocPart *part, uint64_t *given, SceneError *error);
// All of them in one go, of a text that doc_read takes; lines: of their heads. Returns how many, 0 = more than `cap`, or it is no such text.
uint32_t    doc_parts(const char *text, size_t bytes, DocBlockKind *kinds, DocPart *parts, uint64_t *given, uint32_t *lines, uint32_t cap);

// ---- the room: a game whose main.lua gives `kinds` or `scene` has one, see kit/api/qge.lua ----
// The script changes `world` through world.h and keeps the own fields of things in Lua. Both sides belong together: the caller
// copies the world before a tick, and puts it back before it calls script_rollback. The same for saves: first world_load, then
// script_restore. The pointers stay as long as the script.
typedef struct {
    World     *world;
    WorldWork *work;
    World     *kinds[2];                                          // memory for the script: what kinds give to their things, now and while loading
} ScriptRoom;

Script     *script_create(void *memory, size_t bytes, uint64_t seed, const ScriptHost *host);   // all Lua memory comes from this block
void        script_destroy(Script *s);
void        script_use_room(Script *s, const ScriptRoom *room);   // before the first script_load. Without it, kinds and scenes are refused
bool        script_has_room(const Script *s);                     // the version that is loaded has kinds or a scene
bool        script_own_pause(const Script *s);                    // and it says own_pause = true
uint32_t    script_room(const Script *s);                         // the number of the room: another one after every change, 0 = none yet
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
bool        script_start(Script *s);                              // fresh state, the first room, then on_start
bool        script_stamp(Script *s, const ScriptStamp *stamp);    // on_stamp, which a game with stamps has
bool        script_click(Script *s, const ScriptStamp *click);    // on_click, if the game has it
bool        script_drop(Script *s, const ScriptPaper *paper);     // on_drop, if the game has it
bool        script_tick(Script *s, const ScriptInput *in);        // on_tick
// The rest of a tick in a game with a room, after world_begin and script_tick: on_tick of every thing, world_tick, on_touch and
// on_leave, and the next room if qge.load_scene asked for one. Things with an id of `born` or more came in this tick and wait
// for the next one: pass world->next_id from before the tick. frozen: world_begin said no, so only the next room is left to do.
bool        script_enter_first(Script *s);                        // before all else in a tick: the room that game.on_load asked for. Mostly there is none
bool        script_room_tick(Script *s, const ScriptInput *in, uint32_t born, bool frozen);
// Somebody plays who cannot repair a script. After a tick that failed and was rolled back, script_mistake counts it. A callback of a thing
// that fails in 10 ticks in a row is left out, for this thing; when that happened to three things of a kind, for the kind; and the log
// says so. After 60 ticks it is tried again, the kind with one of its things. When it works all is as before, and when it fails that tick is
// lost and it rests twice as long, 480 ticks at most, and at once so long when it ran out of time or memory. The next room, script_start_in, script_restore and script_load forget all of it. on_tick of main.lua, new_state,
// on_start and entering a room are never left out. It is no part of the state: neither saved nor hashed. script_draw goes on, too:
// a mistake in on_draw_under does not take on_draw away, and what ran too long is not tried again for some seconds.
// Without script_for_player nothing is counted, and nothing left out.
typedef enum { MISTAKE_OF_MAIN, MISTAKE_OF_THING, MISTAKE_LEFT_OUT } Mistake;        // LEFT_OUT: something is left out since now, so the next try is another one
void        script_for_player(Script *s);
Mistake     script_mistake(Script *s);
bool        script_hurt(const Script *s);                         // something in this room was left out and did not come back for 600 ticks, although it was tried again and the game still asks for it
bool        script_overran(const Script *s);                      // the call that failed last had used up all of its time or memory, so each try takes long
bool        script_draw(Script *s);                               // on_draw_under, then on_draw. They may not change state; if they do, the change is undone
size_t      script_save(Script *s, void *dst, size_t cap);        // random generator and state; 0 on error. For another script: a bot
// and what a later version of the game wants to know: the names of the fields, game.version, the name of the room. The save has a mark, a hash
// of all of it, and is refused when a bit of it is another one. before: marks of what the caller writes in front of it, which script_saved gives back.
size_t      script_save_whole(Script *s, const uint32_t before[2], void *dst, size_t cap);
void        script_save_seal(void *save, size_t len, const uint32_t before[2]);       // for tests: makes the marks of a changed one right again
// Any bytes are safe input. After a save of another version of the game the fields that only this new_state() has are in the state, and
// then game.on_load was called. False: the save is malformed, or a function of the game failed. Then the script is as before. The room is
// the caller's to put back, and when script_changed says so, script_rollback comes after that.
bool        script_restore(Script *s, const void *src, size_t len);
// The same when the world of the save could not be read. The caller has made the world empty, and the script enters the room of the save again, or the first one.
typedef enum { ROOM_AS_SAVED, ROOM_ENTERED_AGAIN, ROOM_FIRST } ScriptAnew;
bool        script_restore_anew(Script *s, const void *src, size_t len, ScriptAnew how);
ScriptAnew  script_anew(const Script *s);                         // what became of the room in the last one. script_restore enters the first one, too, when a room of the save is gone from the game
bool        script_changed(const Script *s);                      // the state may differ from the last commit
// What a save of script_save_whole says of itself. False: it is none, or it is damaged. version 0: it is from before there was one, and nothing else is known.
typedef struct { uint32_t version; bool kept, marked; uint32_t before[2]; char scene[ASSET_NAME]; } ScriptSaved;     // marked: it has marks, and `before` is what script_save_whole got
bool        script_saved(const void *src, size_t len, ScriptSaved *out);
// After script_restore of a save without the names of the fields, when the caller knows that another version of the game wrote
// it: the first level of what only this new_state() has. Of any other save script_restore has done it. False: script_error, and nothing has changed.
bool        script_add_fields(Script *s);
void        script_hash(Script *s, uint64_t *random, uint64_t *state);
const char *script_error(const Script *s);                        // file, line and message; "" after a successful call

// For the editor. script_check only looks for mistakes the compiler can see: nothing runs, nothing changes but script_error.
bool        script_check(Script *s, const ScriptFile *file);
// The state as lines of "depth<tab>name<tab>value", tables without a value, in a fixed order. Cut to fit. Returns the bytes.
// In a game with a room, "things" and the own fields of every thing that has some follow in the same way.
size_t      script_describe(Script *s, char *dst, size_t cap);
// The same for tests, which compare: names and texts are whole, and "kinds" follows, with what a thing finds in the table of its kind
// when it has no such field of its own. A table that is there twice comes once. cut: something did not fit.
// Before script_start there are only the kinds.
size_t      script_look(Script *s, char *dst, size_t cap, bool *cut);

const char *script_kind_name(const Script *s, uint32_t nth);      // of the version that is loaded; NULL after the last one
// What its kinds give to their things, for a room that no game runs in: kind n is thing n + 1 there, and world_given says what it
// gives. NULL: the game has no room. Good until the next script_load.
const World *script_kinds(const Script *s);
const char *script_first_scene(const Script *s);                  // game.scene; "" = none
// A value that a test wants in `state`, before the first room and on_start. path: score, state.list[2] or deep["my key"]. value: 5, true,
// "a text", or the same text without quotes. Only what new_state() made can get another value, and only one of the same type.
typedef struct { const char *path, *value; uint32_t path_bytes, value_bytes; } ScriptSet;
enum { SCRIPT_SETS = 32 };
void        script_set_first(Script *s, const ScriptSet *sets, uint32_t count);      // for every script_start from now on. They stay where they are, and the caller keeps them
bool        script_start_in(Script *s, const char *scene);        // script_start with this room as the first one, whatever game.scene says. NULL = as script_start
bool        script_start_over(Script *s);                         // script_start, but the table state.kept stays, if new_state() makes one
bool        script_keeps(const Script *s);                        // it does

// The music that should be heard now, with its volume from 0 to 1; "" = none. It is part of the state: saved, undone and hashed.
// fade_ticks: how the last change should sound, and that is not. A caller plays what is new since it asked the last time.
const char *script_music(const Script *s, float *volume, uint32_t *fade_ticks);

size_t      script_memory_peak(const Script *s);                  // the most bytes Lua ever held
const char *script_api_name(uint32_t i);                          // the functions in the qge table; NULL past the last one
const char *script_method_name(uint32_t i);                       // the functions of a thing, as in me:move
size_t      script_api_documents(char *dst, size_t cap);          // the same for kit/api/papers.lua and DOC_BLOCK
size_t      script_api_properties(char *dst, size_t cap);         // the part of kit/api/qge.lua that is made from the tables in src/world/props.c; 0 = it does not fit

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
