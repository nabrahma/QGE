// The desk: papers, dragging, stamps, regions and the lens. Whole numbers only, saved field by field.
// The pictures of it are drawn in src/session, which joins the desk with the game's Lua code.
#ifndef QGE_DESK_H
#define QGE_DESK_H
#include "base/base.h"
#include "platform/platform.h"
#include "script/qge_script.h"
#include "sim/sim.h"

enum { MAX_PAPERS = 64, MAX_STAMPS = 256, MAX_FIELDS = 256, POS_ONE = 16 };  // 16 = one canvas unit
enum { STAMP_ONE = 64, FIELD_TEXT_BYTES = 156, LENS_WIDTH = 480 };           // stamps: 1/64 document unit
enum { LENS_ZOOM_MIN = 256, LENS_ZOOM_MAX = 8192, LENS_ZOOM_START = 1024 };  // 256 = 1x

typedef struct {
    int32_t  x, y, to_x, to_y;          // the centre; to_x, to_y: end of a slide
    uint32_t doc;                       // hash_name of the document, so reloads cannot shift it
    uint16_t angle, id, slide_ticks;    // ids count up and are never reused within a shift
    uint8_t  z, flags;                  // z: 0 is the lowest, no two papers share one. flags: PAPER_...
} Paper;
enum { PAPER_LOCKED = 1, PAPER_PAGE = 0xF0 };      // nobody can pick it up; which side lies on top, from 0, in the upper four bits
_Static_assert(DOC_PAGES == 16, "four bits");
typedef struct {
    uint32_t paper_id;
    uint16_t art_id, pressure;          // art_id: StampDef.number
    int32_t  x, y;                      // 1/64 document unit, from the paper's top left corner
    uint16_t angle, scale_8_8;
    uint32_t seed, tick, page;          // page: from 0, the side it is on
} StampRec;
typedef struct { uint16_t paper_id, field; char text[FIELD_TEXT_BYTES]; } FieldText;   // UTF-8, zero-terminated. field: desk_field_key, or desk_picture_key and then text is an image

// The left button since it went down. Only kept for a game that has on_click, on_drop or areas; in all others it stays zero, and
// then saves and hashes do not know it.
enum { PRESS_ON = 1, PRESS_MOVED = 2, PRESS_CARRIED = 4 };         // MOVED: too far for a click, or the paper was turned. CARRIED: until it ended
typedef struct {
    int32_t  x, y;                      // the cursor when it went down
    int32_t  at_x, at_y;                // the place on the paper in 1/64 document units; on the empty desk x and y again
    uint16_t paper;                     // its id, 0 = the empty desk
    uint8_t  area;                      // where the held paper takes its size from: the number of the area + 1, 0 = none
    uint8_t  flags;
} Press;

typedef struct {
    uint32_t tick, paper_count, stamp_count, field_count, next_id;
    int32_t  held;                      // index into papers, -1 = none
    int32_t  grab_x, grab_y;            // paper centre minus cursor, for a paper in full size
    int32_t  lens_x, lens_y;            // the cursor, with the lens or without
    uint32_t lens_on, lens_zoom_8_8;
    uint32_t lens_shut;                 // desk_close_lens: it stays closed until its key is up
    uint32_t tool, stamps_refused;      // tool: StampDef.number of the stamp in the hand, 0 = none, see desk_hold. stamps_refused counts marks past MAX_STAMPS
    uint32_t buttons_before;            // of the last tick: a click is a change
    Paper     papers[MAX_PAPERS];       // in the order they were added
    StampRec  stamps[MAX_STAMPS];
    FieldText fields[MAX_FIELDS];
    Press     press;
} DeskState;
_Static_assert(sizeof(Paper) == 28, "Paper");
_Static_assert(sizeof(StampRec) == 32, "StampRec");
_Static_assert(sizeof(FieldText) == 160, "FieldText");

// ---- one desk ----
void         desk_reset(DeskState *d);
// Mouse and keys. True when the player stamped a paper; *stamp then says what on_stamp should hear. *ended is the press that ended in
// this tick, flags 0 = none did. What it was is for desk_let_go, after on_stamp: that may have taken the paper away.
bool         desk_input(DeskState *d, const DocSet *docs, const InputFrame *in, ScriptStamp *stamp, Press *ended);
typedef enum { HAND_NOTHING, HAND_CLICK, HAND_DROP } HandDid;
HandDid      desk_let_go(const DeskState *d, const DocSet *docs, const Press *ended, ScriptStamp *click, ScriptPaper *drop);
void         desk_slides(DeskState *d);
// What the qge functions do. On failure they change nothing and *why says what was wrong.
int32_t      desk_add_paper(DeskState *d, const DocSet *docs, const char *doc, int32_t x, int32_t y, int32_t degrees, const char **why);
bool         desk_slide_paper(DeskState *d, int32_t id, int32_t x, int32_t y, int32_t ticks, const char **why);
bool         desk_remove_paper(DeskState *d, int32_t id, const char **why);
bool         desk_set_text(DeskState *d, const DocSet *docs, int32_t id, const char *field, const char *text, const char **why);

// The stamp in the player's hand; NULL = none. From then on the keys take none either, until the game puts one there again.
bool         desk_hold(DeskState *d, const DocSet *docs, const char *stamp, const char **why);
void         desk_close_lens(DeskState *d);              // until its key goes down anew. Every tick: it never opens
bool         desk_clear_stamps(DeskState *d, int32_t id, const char **why);
bool         desk_raise_paper(DeskState *d, int32_t id, const char **why);                 // the one in the hand stays above it
bool         desk_lock_paper(DeskState *d, int32_t id, bool on, const char **why);         // it falls out of the hand
bool         desk_set_picture(DeskState *d, const DocSet *docs, int32_t id, const char *name, const char *picture, const char **why);   // NULL = the one in the document again
bool         desk_set_page(DeskState *d, const DocSet *docs, int32_t id, int32_t page, const char **why);    // from 1
bool         desk_paper(const DeskState *d, const DocSet *docs, int32_t id, ScriptPaper *out);               // false: it is not there
int32_t      desk_nth_paper(const DeskState *d, const DocSet *docs, const char *doc, uint32_t nth, const char **why);   // see ScriptHost.nth_paper

const StampDef *desk_stamp(const DocSet *docs, uint32_t number);           // NULL when a reload took it away
const StampDef *desk_first_stamp(const DocSet *docs);                      // the one with the lowest key; NULL: this game has none
const StampDef *desk_in_hand(const DeskState *d, const DocSet *docs);      // what the right button would print; NULL = nothing
const DocDef *desk_doc(const DocSet *docs, uint32_t hash);                 // a blank sheet when the document is gone after a reload
int32_t      desk_paper_at(const DeskState *d, const DocSet *docs, int32_t x, int32_t y);    // the topmost, as an index; -1 = none
int32_t      desk_area_at(const DocSet *docs, int32_t x, int32_t y);         // 1/16 canvas units; -1 = none
int32_t      desk_share(const DeskState *d, const DocSet *docs, uint32_t index);           // how large this paper is drawn, of SHARE_ONE
int32_t      desk_grab(int32_t grab, int32_t share);                         // grab_x or grab_y for a paper of this size
void         desk_to_paper(const Paper *p, const DocDef *doc, int32_t share, int32_t x, int32_t y, int32_t *px, int32_t *py);   // 1/16 canvas to 1/64 document units
uint16_t     desk_field_key(const char *name);
uint16_t     desk_picture_key(const char *name);
uint32_t     desk_page(const Paper *p, const DocDef *doc);                   // the side that lies on top, from 0. After a reload that took pages away the last one there is
// What a picture of a document shows on this paper: what the game gave it, else its own; "" = nothing.
const char  *desk_shown_picture(const DeskState *d, const Paper *p, const DocItem *item);

size_t       desk_save(const DeskState *d, void *dst, size_t cap);          // 0 when it does not fit
bool         desk_load(DeskState *d, const void *src, size_t len);          // any bytes are safe input; false changes nothing
uint32_t     desk_sections(const DeskState *d, SimSection out[4]);
#endif
