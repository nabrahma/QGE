// The desk: papers, dragging, stamps, regions and the lens. Whole numbers only, saved field by field.
// A Session joins the desk with the game's Lua code into one world that sim can step, save and replay.
#ifndef QGE_DESK_H
#define QGE_DESK_H
#include "base/base.h"
#include "draw2d/draw2d.h"
#include "platform/platform.h"
#include "script/qge_script.h"
#include "sim/sim.h"
#include "world/world.h"

enum { MAX_PAPERS = 32, MAX_STAMPS = 256, MAX_FIELDS = 64, POS_ONE = 16 };   // 16 = one canvas unit
enum { STAMP_ONE = 64, FIELD_TEXT_BYTES = 156, LENS_WIDTH = 480 };           // stamps: 1/64 document unit
enum { TOOL_CONNECT = 1, TOOL_REFUSE = 2 };                                   // also StampRec.art_id
enum { LENS_ZOOM_MIN = 256, LENS_ZOOM_MAX = 8192, LENS_ZOOM_START = 1024 };  // 256 = 1x

typedef struct {
    int32_t  x, y, to_x, to_y;          // the centre; to_x, to_y: end of a slide
    uint32_t doc;                       // hash_name of the document, so reloads cannot shift it
    uint16_t angle, id, slide_ticks;    // ids count up and are never reused within a shift
    uint8_t  z, flags;                  // z: 0 is the lowest, no two papers share one
} Paper;
typedef struct {
    uint32_t paper_id;
    uint16_t art_id, pressure;
    int32_t  x, y;                      // 1/64 document unit, from the paper's top left corner
    uint16_t angle, scale_8_8;
    uint32_t seed, tick, reserved;
} StampRec;
typedef struct { uint16_t paper_id, field; char text[FIELD_TEXT_BYTES]; } FieldText;   // UTF-8, zero-terminated

typedef struct {
    uint32_t tick, paper_count, stamp_count, field_count, next_id;
    int32_t  held;                      // index into papers, -1 = none
    int32_t  grab_x, grab_y;            // paper centre minus cursor
    int32_t  lens_x, lens_y;            // the cursor, with the lens or without
    uint32_t lens_on, lens_zoom_8_8;
    uint32_t tool, stamps_refused;      // stamps_refused counts marks past MAX_STAMPS
    uint32_t buttons_before;            // of the last tick: a click is a change
    Paper     papers[MAX_PAPERS];       // in the order they were added
    StampRec  stamps[MAX_STAMPS];
    FieldText fields[MAX_FIELDS];
} DeskState;
_Static_assert(sizeof(Paper) == 28, "Paper");
_Static_assert(sizeof(StampRec) == 32, "StampRec");
_Static_assert(sizeof(FieldText) == 160, "FieldText");

// ---- one desk ----
void         desk_reset(DeskState *d);
// Mouse and keys. True when the player stamped a paper; *stamp then says what on_stamp should hear.
bool         desk_input(DeskState *d, const DocSet *docs, const InputFrame *in, ScriptStamp *stamp);
void         desk_slides(DeskState *d);
// What the qge functions do. On failure they change nothing and *why says what was wrong.
int32_t      desk_add_paper(DeskState *d, const DocSet *docs, const char *doc, int32_t x, int32_t y, int32_t degrees, const char **why);
bool         desk_slide_paper(DeskState *d, int32_t id, int32_t x, int32_t y, int32_t ticks, const char **why);
bool         desk_remove_paper(DeskState *d, int32_t id, const char **why);
bool         desk_set_text(DeskState *d, const DocSet *docs, int32_t id, const char *field, const char *text, const char **why);

const DocDef *desk_doc(const DocSet *docs, uint32_t hash);                 // a blank sheet when the document is gone after a reload
int32_t      desk_paper_at(const DeskState *d, const DocSet *docs, int32_t x, int32_t y);    // the topmost, as an index; -1 = none
void         desk_to_paper(const Paper *p, const DocDef *doc, int32_t x, int32_t y, int32_t *px, int32_t *py);   // 1/16 canvas to 1/64 document units
uint16_t     desk_field_key(const char *name);

size_t       desk_save(const DeskState *d, void *dst, size_t cap);          // 0 when it does not fit
bool         desk_load(DeskState *d, const void *src, size_t len);          // any bytes are safe input; false changes nothing
uint32_t     desk_sections(const DeskState *d, SimSection out[4]);

// ---- the desk, the room and the game's Lua code together ----
enum { SESSION_SCENES = 64, SESSION_SCENE_BYTES = 2 * 1024 * 1024 };         // of all scenes together
enum { SESSION_SAVE_BYTES = SCRIPT_SAVE_CAP + WORLD_SAVE_BYTES + 64 * 1024 };   // a save is never larger
typedef struct Session Session;
size_t       session_bytes(void);
Session     *session_create(void *memory, size_t bytes, uint64_t seed, void (*log)(const char *text));
void         session_destroy(Session *s);
bool         session_load_scripts(Session *s, const ScriptFile *files, uint32_t count);   // first load or reload; false keeps the old code
bool         session_start(Session *s, uint64_t seed);                      // a fresh desk, new_state, the first room, on_start
// Gives the session the text of one scene, which it keeps. A room that is open does not notice: the new text counts when the
// scene is entered the next time. name: "arena" or "arena.scene". False: too many, too large, or the name is too long.
bool         session_set_scene(Session *s, const char *name, const char *text, size_t bytes);
bool         session_has_room(const Session *s);                            // the game has kinds or a scene
const World *session_world(const Session *s);                               // its room; empty without one
SimRules     session_rules(Session *s);
const char  *session_error(const Session *s);                               // "" = none
void         session_set_error(Session *s, const char *text);               // from outside: why there are no new scripts. The next good reload clears it
void         session_notice(Session *s, const char *text);                  // a short line at the bottom until the next call, like "Saved"; NULL = none. Not copied
bool         session_paused(const Session *s);                              // a tick or on_start failed; it runs again after a good reload
const DeskState *session_desk(const Session *s);
uint32_t     session_take_sounds(Session *s, uint32_t *names, uint32_t cap);   // since the last call

// ---- drawing ----
// Fills both lists. `alpha` is the way from the last tick to the next one. The cursor is the newest one, in 1/16
// canvas units, so the held paper and the tool never lag behind the mouse.
void         session_draw(Session *s, float alpha, PlatView view, int width, int height, int16_t cursor_x, int16_t cursor_y,
                          DrawList *desk, DrawList *lens);

size_t       session_describe(Session *s, char *dst, size_t cap);           // the script's state as lines, see script_describe
const DocSet *session_docs(const Session *s);                                // of the scripts that run now
size_t       session_script_state(Session *s, void *dst, size_t cap);        // `state` alone, for script_restore in another script: a bot
const char  *session_kind_name(const Session *s, uint32_t nth);             // of the things in its room; NULL after the last one
void         session_copy_scenes(Session *to, const Session *from);         // so that a second session plays the same game
bool         session_drew_text(const Session *s, const char *part);          // tests: did on_draw write this in the last frame?

int app_main(int argc, char **argv);        // the whole program, see app.h
#endif
