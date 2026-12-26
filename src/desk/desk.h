// The desk: papers, dragging, stamps, regions and the lens. Whole numbers only, saved field by field.
// A Session joins the desk with the game's Lua code into one world that sim can step, save and replay.
#ifndef QGE_DESK_H
#define QGE_DESK_H
#include "base/base.h"
#include "draw2d/draw2d.h"
#include "draw3d/draw3d.h"
#include "platform/platform.h"
#include "script/qge_script.h"
#include "sim/sim.h"
#include "world/world.h"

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

// ---- the desk, the room and the game's Lua code together ----
enum { SESSION_SCENES = 512, SESSION_SCENE_BYTES = 8 * 1024 * 1024 };         // of all scenes together
enum { SESSION_SAVE_BYTES = SCRIPT_SAVE_CAP + WORLD_SAVE_BYTES + 64 * 1024 };   // a save is never larger. The desk takes 51 KB of it at most
typedef struct Session Session;
size_t       session_bytes(void);
Session     *session_create(void *memory, size_t bytes, uint64_t seed, void (*log)(const char *text));
void         session_destroy(Session *s);
bool         session_load_scripts(Session *s, const ScriptFile *files, uint32_t count);   // first load or reload; false keeps the old code
bool         session_start(Session *s, uint64_t seed);                      // a fresh desk, new_state, the first room, on_start
void         session_set_first(Session *s, const ScriptSet *sets, uint32_t count);          // script_set_first
bool         session_start_in(Session *s, uint64_t seed, const char *scene);                      // the same in this room, for the editor. NULL = the one in main.lua
// Gives the session the text of one scene, which it keeps. A room that is open does not notice: the new text counts when the
// scene is entered the next time. name: "arena" or "arena.scene". False: too many, too large, or the name is too long.
bool         session_set_scene(Session *s, const char *name, const char *text, size_t bytes);
bool         session_has_room(const Session *s);                            // the game has kinds or a scene
const World *session_world(const Session *s);                               // its room; empty without one
uint32_t     session_pace(const Session *s);                                // how fast its time runs until the next tick, for sim_clock_tick. Slow only by qge.slow
SimRules     session_rules(Session *s);
const char  *session_error(const Session *s);                               // "" = none
void         session_set_error(Session *s, const char *text);               // from outside: why there are no new scripts. The next good reload clears it
void         session_notice(Session *s, const char *text);                  // a short line at the bottom until the next call, like "Saved"; NULL = none. Not copied
// Somebody plays who cannot repair a script. A tick that fails is undone as always, but the next one is tried, for with other input it may
// work; and the picture says nothing of it. session_error still does, until a tick works.
void         session_for_player(Session *s);
uint32_t     session_failures(const Session *s);                            // so many ticks failed one after the other, 0 = the last one worked. UINT32_MAX: on_start failed, so there is no game
bool         session_own_pause(const Session *s);                           // main.lua says own_pause = true
void         session_set_shake(Session *s, float part);                     // how much of qge.shake is drawn, 0 to 1. The rules never see it
bool         session_paused(const Session *s);                              // a tick or on_start failed; it runs again after a good reload
const DeskState *session_desk(const Session *s);
uint32_t     session_take_sounds(Session *s, uint32_t *names, uint32_t cap);   // since the last call
uint32_t     session_take_plays(Session *s, AudioPlay *plays, uint32_t cap);   // the same with everything that was said about them, as it was heard when it was played, ready for audio_play_with
// game.achievements, in their order. session_earned gives the next one that was earned and that it has not given yet, or -1: each once
// from session_start to session_start, however often the game says it.
const Achievement *session_achievements(const Session *s, uint32_t *count);
int          session_earned(Session *s);
float        session_echo(const Session *s, float *seconds);                                        // of the room now: audio_echo
const char  *session_music(const Session *s, float *volume, uint32_t *fade_ticks);                 // that should play now, "" = none. See script_music
// The sounds there are, one name per line: sounds_names. The log then says once which one a script asks for in vain. The game goes on
// just the same, and without this call every name is fine.
void         session_set_sounds(Session *s, const char *names);

// ---- drawing ----
// Fills both lists. `alpha` is the way from the last tick to the next one. The cursor is the newest one, in 1/16
// canvas units, so the held paper and the tool never lag behind the mouse.
void         session_draw(Session *s, float alpha, PlatView view, int width, int height, int16_t cursor_x, int16_t cursor_y,
                          DrawList *desk, DrawList *lens);

// ---- images on papers and on the screen ----
// One paper alone, for the Document screen of the editor: by the same code as on the desk, flat, with its upper left corner at 0, 0 of the view.
typedef struct {
    const DocSet    *docs;
    const DeskState *desk;                 // paper 0 is the one, with its page and what its fields hold
    struct Pictures *pictures;
    uint32_t         ground;               // around it, as Inst.color
    float            ring, x, y, nearer, unit;     // the lens: its radius and its middle in pixels, ring 0 = none; so many times nearer; pixels in a unit of the interface
} SheetLook;
void         sheet_draw(const SheetLook *look, PlatView view, int width, int height, DrawList *sheet, DrawList *lens);

// The cooked images of a project for what session_draw makes: one texture for all of them, so that a desk stays one draw. Each is in it
// in several sizes, for a photo on a small paper would flicker otherwise. What is larger than the texture has room for gets softer.
typedef struct Pictures Pictures;
size_t       pictures_bytes(void);
// After draw2d_init. It looks at nothing yet. keep: hold on to the texels, for pictures_sources. The log hears what cannot be used, or NULL.
Pictures    *pictures_open(Arena *a, const char *cooked_folder, bool keep, void (*log)(const char *text));
// Between frames. Loads all of them when somebody wants one for the first time, and with `watch` again when a file changed: that takes as
// long as it takes, so with watch it is for games that are being made. True: there are others than before.
bool         pictures_update(Pictures *p, bool wanted, bool watch);
void         pictures_close(Pictures *p);                                    // before its memory goes, and after plat_file_finish. NULL is fine
bool         pictures_sources(const Pictures *p, DrawSources *out);          // for draw2d_raster; false: not kept, or there are none
// The nth by name, NULL after the last one. w, h: of one picture of the sheet, in texels.
const char  *pictures_name(const Pictures *p, uint32_t nth, uint32_t *w, uint32_t *h);
void         session_set_pictures(Session *s, Pictures *p);                  // where session_draw finds them. NULL = nowhere: all are bright boxes with their name
bool         session_wants_pictures(const Session *s);                       // this game shows images on papers or with qge.draw_image

// ---- the room as a picture ----
// These need no Session: a World and what the project has cooked are enough. draw3d_init and list3d_init come first.
//
// The models and images of a project, <project>/.qge/cooked, loaded into draw3d and found by name. All of them, for a script may
// ask for any. For another project: gpu_wait, draw3d_forget, the arena back to where it was, and open again.
typedef struct RoomArt RoomArt;
size_t       room_art_bytes(const char *cooked_folder);                      // what room_art_open takes from the arena. It looks at the files, so: loading time
// When the folder is <project>/.qge/cooked, `images = square` in project.qge keeps the texels of all images square, also when it changes.
RoomArt     *room_art_open(Arena *a, const char *cooked_folder, void (*log)(const char *text));      // loading time. A folder that is not there is an empty one; NULL = no memory
bool         room_art_update(RoomArt *art);                                  // once per frame, between frames: new and changed files. True: something came
// What clips.txt has to say, after the models that are loaded: the length of every clip, sorted. Lines for other models stay. 0 = `old` says
// it all already, or it does not fit. CLIPS_BYTES always do.
enum { CLIPS_BYTES = 512 * 1024 };
size_t       room_art_clips(RoomArt *art, const char *old, size_t old_bytes, char *out, size_t cap);

// ---- words.c: the game in another language ----
// A file of the project, languages/de.txt, says "Day {} = Tag {}" in each line, after "qge language 1 Deutsch". The text on the left is what the
// game writes, {} is anything that changes in it, and {2} on the right is the second of them. Only what is drawn is another text then: scripts,
// tests, saves and replays never see it.
enum { WORDS_BYTES = 512 * 1024, WORDS_LINES = 8192 };
typedef struct Words Words;
size_t      words_bytes(void);
Words      *words_init(void *memory);                               // words_bytes of it, for any type
uint32_t    words_read(Words *w, const char *text, size_t bytes, const char **why);        // in place of what was there. 0, or the line that is wrong; those before it count
const char *words_name(const Words *w);                             // of the language, in the language
uint32_t    words_count(const Words *w, uint32_t *missing);         // how many texts, and how many of them have no translation yet
const char *words_of(Words *w, const char *text);                   // or the text itself. Good until the fourth call after it. w NULL: nobody translates
void        words_hear(Words *w, bool on);                          // remember every text that is asked for and is not in the file
uint32_t    words_heard(const Words *w, char *out, size_t cap, size_t *bytes);             // those, as lines for the file: "Day {} ="
extern const char *const WORDS_OF_PAUSE[], *const WORDS_OF_AWARDS[];    // what the pause screen of an exported game says; NULL ends each
void        session_set_words(Session *s, Words *w);                // for what it draws; NULL = as it was written

// Fills the list with every thing that is not hidden: camera, mood, models with their clips and joints, sprites, and the 32 lamps
// that matter most to this camera. alpha 1 is the world as it is, less is on the way there from the last tick. What the world names
// and nobody has is a pink box and one line in the log; art NULL = there are only the built-in shapes. Item.id is the id of the
// thing, for list3d_hit. The camera is that of the game or any other: sprites turn towards it. `aspect` is the width of the picture
// through its height: figures that are not in it are left out. 0 = everybody is wanted, also who is beside the picture.
void         room_picture(List3D *list, const World *w, float alpha, RoomArt *art, const Camera3D *camera, float aspect);
// Where the picture of a thing stands. What hangs on a joint or on a thing that leans (`pitch`, `roll`) goes with it, which the rules
// do not know: for them everything is upright, as world_place says. art NULL: no joints.
Place3D      room_place(const World *w, uint32_t index, RoomArt *art, float alpha);
Place3D      room_space(const World *w, uint32_t index, RoomArt *art);                 // of the one that holds it, as it is seen: from there its `at` counts
// For an editor: where the picture of a thing stands at alpha 1, and the box around it at rest,
// measured in that place. A sprite that stands gets a box as deep as it is wide, because it turns. False: it has no picture.
bool         room_box(const World *w, uint32_t index, RoomArt *art, Place3D *place, float low[3], float high[3]);
const char  *room_art_name(const RoomArt *art, bool image, uint32_t nth, Handle *handle);    // the cooked models or images, in no order; NULL after the last one. handle: 0 = it could not be used
// The game's own camera, for a picture of this size. In every window the 1080 units of the canvas show the same.
Camera3D     room_camera(const World *w, float alpha, uint32_t width, uint32_t height);

// The room of a session with its sparks, under what session_draw makes. A game with a room has no desk: only papers, when there are any.
void         session_shows_with(Session *s, RoomArt *art);                            // before the first tick, and once: what hangs in a hand leaves its trail where the hand is
void         session_draw_room(Session *s, float alpha, List3D *list, RoomArt *art, uint32_t width, uint32_t height);
// How long animations are, for the rules: the text of <project>/clips.txt, "[hero]" and then "run = 0.8" in seconds. It takes the
// place of the one before. Nothing asks a model, for a replay has to work where nobody ever cooked it. An unknown clip lasts half a second.
void         session_set_clips(Session *s, const char *text, size_t bytes);

// ---- sounds ----
// What a project can play: the .wav and .ogg files of <project>/assets/sounds, which `qge cook` turned into <project>/.qge/cooked/sounds,
// and the engine's own in assets/sounds next to the program. A file of the project goes before one of the engine with the same name.
// One sound has ten minutes at most, as in the cook tool, all together SOUND_MEGABYTES, and there are 1,024. A minute of music in
// two channels takes 2.3 MB.
enum { SOUND_MEGABYTES = 256, SOUND_NAMES_BYTES = MAX_SOUNDS * ASSET_NAME + 1 };
// Their names, one per line, sorted. Returns how many. log, or NULL: hears what is left out and why, and what is not cooked yet.
uint32_t     sounds_names(const char *project, char names[SOUND_NAMES_BYTES], void (*log)(const char *text));

// All of them in memory, known to the mixer and loaded again when a file changes. It needs no App: open it after audio_init, call
// sounds_update and sounds_hear once per frame, and end it with audio_shutdown before its memory goes.
typedef struct SoundBank SoundBank;
size_t       sounds_bytes(const char *project);                              // what sounds_open takes from the arena. It looks at the files, so: loading time
SoundBank   *sounds_open(Arena *a, const char *project, void (*log)(const char *text));              // loading time; the log hears what sounds_names has to say. NULL = no memory
void         sounds_update(SoundBank *bank);                                 // new and changed files
void         sounds_hear(SoundBank *bank, Session *s);                       // hands on what the game wants to play since the last call, and its music. NULL = no game runs: the music ends
uint32_t     sounds_count(const SoundBank *bank);

float        session_rumble(const Session *s);                             // 0 to 1: how hard a gamepad should shake now. It follows qge.shake, as far as session_set_shake lets it
float        session_shake(const Session *s);                              // what session_set_shake was told last
bool         session_add_fields(Session *s);                               // see script_add_fields
size_t       session_describe(Session *s, char *dst, size_t cap);           // the script's state as lines, see script_describe
size_t       session_look(Session *s, char *dst, size_t cap, bool *cut);     // the same whole, see script_look
const DocSet *session_docs(const Session *s);                                // of the scripts that run now
size_t       session_script_state(Session *s, void *dst, size_t cap);        // `state` alone, for script_restore in another script: a bot
const char  *session_kind_name(const Session *s, uint32_t nth);             // of the things in its room; NULL after the last one
const World *session_kinds(const Session *s);                                // what they give to their things, see script_kinds
void         session_copy_scenes(Session *to, const Session *from);         // so that a second session plays the same game
bool         session_drew_text(const Session *s, const char *part);          // tests: did on_draw write this in the last frame?

int app_main(int argc, char **argv);        // the whole program, see app.h
#endif
