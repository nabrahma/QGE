// Private to src/editor. One struct holds everything; every file has its part of the work.
#ifndef QGE_ED_H
#define QGE_ED_H
#include "assets/assets.h"
#include "session/app.h"
#include "session/session.h"
#include "draw2d/draw2d.h"
#include "editor/editor.h"
#include "script/qge_script.h"
#include "text/text.h"
#include "ui/icons.h"
#include "ui/ui.h"

enum {
    ED_PATH = 512, PATH_IN = 256, NAME_BYTES = 64, MAX_TABS = 16, TAB_CAP = 128 * 1024, MAX_ENTRIES = 2048, MAX_FOLDERS = 128,
    MAX_MESSAGES = 300, MESSAGE_BYTES = 300, MAX_PROBLEMS = 64, MAX_WORDS = 512, WORD_TEXT = 96 * 1024, MAX_MARKS = 16,
    SCENE_CAP = 1 << 20,                                   // the text of a scene; TAB_CAP is for everything else
    FILE_BUFFER = 2 << 20, LISTING = 128 * 1024, MAX_RECENT = 12, STATE_TEXT = 256 * 1024, STATE_ROWS = 16 * 1024, SCRIPT_BYTES_MAX = 64 * 1024,
};
enum { OUT_BYTES = FILE_BUFFER + 2 * SCENE_CAP + 16 };                                   // see ed_as_file: an old file, and a new text whose every byte is a line break
enum { GAP = 8, ROUND = 8, HEAD = 32, LINE = 24, EDGE = 12 };                          // between panels, their corners, their titles; a line of a list; where text starts in a panel

typedef enum { SCREEN_SCENE, SCREEN_PAPER, SCREEN_CODE, SCREEN_GAME, SCREEN_COUNT } Screen;
typedef enum { SAY_NOTE, SAY_GOOD, SAY_BAD, SAY_GAME } Say;
typedef enum { FROM_CHECK, FROM_GAME } ProblemFrom;        // the compiler while typing; the running game

typedef struct { char path[PATH_IN]; uint8_t depth; bool folder, open; } Entry;      // path: from the project folder, no '/' at the end
// What stands between a text here and its file. LARGE: too much for this editor, or no text at all. LOCKED: it is there and cannot
// be read or written now. NO_FOLDER: the whole project is somewhere else.
typedef enum { TROUBLE_NONE, TROUBLE_CHANGED, TROUBLE_LARGE, TROUBLE_LOCKED, TROUBLE_GONE, TROUBLE_NO_FOLDER } Trouble;
typedef struct { bool crlf, bom; } LineEnds;
enum { NOT_SEEN = 0, DRAFT_NAME = 24, MAX_DRAFTS = 64, VERSION_BYTES = 48, SHOWN_VERSIONS = 40 };
typedef struct { char name[DRAFT_NAME], path[PATH_IN]; } Draft;                   // nobody has decided about it yet

// ---- a scene ----
// Its text in the tab is the truth, and a World is a view of it. Every finished change is written as text, one step of undo, and
// read again. So saving, drafts, earlier versions, "Open as text" and undoing back to the first byte need nothing of their own.
enum { SCENE_JOURNAL = 37 << 20,                           // when it is full an eighth of it goes, so 32 MB always stay
        MAX_CHANGES = 1024, CHANGE_IDS = 64 * 1024, CHANGE_NAME = 48, MOST_KIND_FIELDS = 2048, KIND_TEXT = 256 << 10 };
typedef struct { uint32_t group, at, before, after; char what[CHANGE_NAME]; } Change;     // a step of undo, and who was chosen before it and after it: so many ids, from `at` on
typedef struct {                                           // rings, both of them
    Change   changes[MAX_CHANGES];
    uint32_t change_count, ids[CHANGE_IDS], id_count;      // how many there ever were
} Steps;
enum { DRAG_THING = 1, DRAG_FILE, DRAG_ITEM, DRAG_PAGE };  // what ui_drag carries
enum { TYPED_IN_FIELD = 1024 };                            // as much as a field of the interface takes
typedef enum { VIEW_FREE, VIEW_GAME, VIEW_ABOVE, VIEW_BELOW, VIEW_FRONT, VIEW_BACK, VIEW_RIGHT, VIEW_LEFT, VIEW_COUNT } ViewFrom;         // from ABOVE on: along an axis of the room, without perspective. FRONT looks from +z, RIGHT from +x
typedef struct {                                           // what an open scene has beside its text
    Camera3D camera, glide_from, glide_to;
    float    glide;                                        // how far it is on the way between the two; 1 = there
    ViewFrom from;
    Camera3D before;                                       // the free one, from before it looked along an axis or as the game does
    bool     flat;                                         // somebody wants no perspective, also when it is turned
    bool     placed;                                       // the camera has been put somewhere
    uint32_t chosen[MAX_THINGS], chosen_count;             // ids; the last one was chosen last
    uint32_t closed[MAX_THINGS], closed_count;             // things whose children the tree does not show
    Steps    steps;
} SceneTab;

// ---- a document ----
// The same again: the text is the truth. A change is tried on a copy of it, and what the screen shows is read from that copy. When the
// hand lets go, the copy becomes the text, as one step of undo.
enum { PAPER_BLOCKS = DOC_ITEM_MAX + DOC_PAGES + 1 };
typedef struct {                                           // what an open document has beside its text
    bool     placed;                                       // somebody has looked at it
    float    scale, x, y;                                  // units of the interface for one of the paper; where its corner is, from that of the picture
    uint32_t page;
    uint32_t chosen[PAPER_BLOCKS], chosen_count;           // numbers of blocks; the last one was chosen last. The heading of a page is chosen alone
    Steps    steps;                                        // of the ids of a step the first one is the page
} PaperTab;

typedef struct {
    char     path[PATH_IN];
    TextDoc  doc;                                          // line breaks are '\n' in here, whatever the file has
    TextDoc  small;                                        // of a scene: the memory that `doc` has for every other file
    SceneTab *scene;                                       // NULL: no scene
    PaperTab *paper;                                       // NULL: no document. In a block of its own
    void    *block;                                        // of a scene and its text
    bool     as_text;                                      // a scene or a document that is shown in Code
    uint64_t disk;                                         // hash of the file as we last saw it
    Trouble  trouble;                                      // why it cannot simply be saved
    uint32_t looks;                                        // in a row that did not find it, or could not read it. The second one is believed
    LineEnds ends;                                         // for new lines, and for a file that has to be made again
    uint32_t noticed;                                      // the version that will be looked for mistakes
    float    check_in;                                     // seconds until then, 0 = nothing to do
    uint32_t jump;                                         // go to this line when it is drawn, 0 = stay
    uint32_t used;                                         // when it was last looked at, for making room
    char     draft[DRAFT_NAME];                            // the one this tab writes, "" = none yet
    void    *draft_lock;                                   // so that another editor knows that somebody still writes it
    uint32_t kept, keeping;                                // the version that is safe in it, and the one that is being written
    float    keep_in;                                      // seconds
} Tab;

typedef struct { char text[MESSAGE_BYTES], tip[ED_PATH]; Say kind; uint32_t times; } Message;
typedef struct { char path[PATH_IN]; uint32_t line; ProblemFrom from; char text[MESSAGE_BYTES]; } Problem;   // line 0 = the whole file

// ---- the running game ----
enum {
    PLAY_TICKS = 60 * 60 * 20, PLAY_POINTS = 4096, PLAY_POINT_EVERY = 30, PLAY_MARKS = 64,
    PLAY_POINT_BYTES = 80 << 20,                           // two minutes of the largest state a desk game can have, and of a room with a thousand things
    PLAY_EPOCHS = 64, PLAY_CODE_BYTES = 8 << 20,
};
typedef struct { uint32_t tick, offset, bytes; } Point;    // the state after so many ticks
typedef struct { uint32_t tick, offset, bytes; } Epoch;    // from this tick on another code made the world. offset: its scripts, in `codes`
typedef struct { uint32_t tick; bool error; } PlayMark;    // new code was loaded, or the game stopped here
typedef struct {
    bool        on, paused;
    bool        has_code, started;                         // scripts were loaded; on_start worked
    bool        broken;                                    // an error stopped it; it goes on after a good reload
    bool        fresh;                                     // just started or went on: the time before this does not count
    bool        over, captured;                            // the mouse is over the picture; a button went down in it and is still held
    bool        quiet;                                     // old ticks run again: nothing is said or heard
    void       *memory;
    Session    *session;
    SimRules    rules;
    SimClock    clock;
    InputQueue  queue;
    uint64_t    seed;
    uint32_t    tick, end, goal;                           // where we are, how much is recorded, where we are going
    InputFrame *inputs;                                    // a ring
    Point      *points;                                    // a ring, by rising tick
    uint32_t    first_point, point_count;
    uint8_t    *bytes, *save;                              // of the points, another ring; for one state
    Epoch       epochs[PLAY_EPOCHS];                       // by rising tick. The last one is the newest code, wherever we are
    uint32_t    epoch_count, code;                         // code: the epoch whose scripts the session has now
    char       *codes;                                     // their scripts, one after the other
    PlayMark    marks[PLAY_MARKS];
    uint32_t    mark_count;
    uint32_t    speed;                                     // index into ED_SPEEDS
    float       alpha;
    int16_t     cursor_x, cursor_y;
    bool        visible;                                   // it is drawn in this frame, at `shown`
    PlatView    view;                                      // from the canvas to the picture
    Rect        shown;                                     // the picture in units
    float       pixels_x, pixels_y;                        // and its corner in pixels
    int         width, height;                             // of the picture in pixels
    uint64_t    loaded;                                    // hash of the scripts it runs
    uint64_t    scenes;                                    // and of its scenes: as they were when it started
    bool        room;                                      // the picture has a room in it
    char        from[ASSET_NAME];                          // the scene it was started in, "" = the first one of the game
    uint64_t    from_hash;                                 // of the text of that scene then
    struct { char name[ASSET_NAME]; uint32_t version, length; uint64_t hash; } here;  // the same number of the scene that is open now, so that it is not made in every frame
    uint32_t    looked_at;                                 // the thing whose values stand first in State, 0 = none
    uint32_t    steps;                                     // asked for with the step button
    char        error[MESSAGE_BYTES];                      // the first line of the last one, "" = none
} Play;
// ---- what draws rooms: for the running game and for the Scene screen, one of them at a time ----
typedef struct {
    void       *block, *art_block;                         // of draw3d and the list; of the project's models and images
    List3D      list;
    RoomArt    *art;                                       // NULL: no project, or no memory for it
    Pictures   *pictures;                                  // the same images for papers and qge.draw_image
    uint32_t    side_w, side_h;                            // how large draw3d's textures are
    float       scale;                                     // of the picture that is drawn in this frame
    float       clips_in;                                  // seconds until clips.txt is looked at, 0 = nothing to do
    bool        full;                                      // a new model or image found no room
} Room;

// ---- the files in assets/, see ed_assets.c ----
enum { LOOK_FOLDERS = 7, ASKED_AT_ONCE = 32, ASSET_LIST = 64 * 1024, COOK_OUTPUT = 16 * 1024 };
typedef struct {
    char        names[ASSET_LIST];                         // of the look that is going on, one per line
    uint32_t    ends[LOOK_FOLDERS], at;                          // where the names of each folder end; the next name to ask about
    int32_t     requests[ASKED_AT_ONCE];
    uint32_t    asked, answered;
    bool        of_text[ASKED_AT_ONCE], wants_letters;     // this request is about a file with text, not one of assets/
    uint64_t    texts, texts_read, letters;                // the same as `sum` for those, and which letters they need
    uint64_t    sum, last, cooked, cooking;                // of this look, the one before, and what the cook tool has seen or is looking at
    float       wait, ran_for;                             // until the next look; since the cook tool was started
    bool        looking, running, said, sounds_full;       // full: a new sound found no room
    char        folder[ED_PATH], output[COOK_OUTPUT];      // the project it is running for, and what it printed
    void       *sound_block;
    SoundBank  *sounds;                                    // NULL: nobody listens
} Assets;

// ---- the finished game as one file, see ed_export.c ----
enum { EXPORT_ICONS = 64, EXPORT_WHY = 3 };
typedef enum { EXPORT_ASKS, EXPORT_WAITS, EXPORT_RUNS, EXPORT_DONE, EXPORT_FAILED } ExportStep;                 // WAITS: for the cook tool, as only one program runs at a time
typedef struct {
    ExportStep  step;
    bool        unseen;                                    // nobody has closed the dialog since it is ready
    GameAbout   was, about;                                // what project.qge says, and what stands in the dialog
    char        folder[ED_PATH], to[ED_PATH], file[ED_PATH];                     // the project it is about; where the game goes, and with its name
    char        icons[EXPORT_ICONS][PATH_IN];              // the .png files of the project; the first one is QGE's own
    uint32_t    icon_count, icon;
    float       ran_for;                                   // seconds
    char        output[COOK_OUTPUT], text[64 * 1024];      // what it printed so far; project.qge while it is changed
    char        why[EXPORT_WHY][MESSAGE_BYTES];            // the first mistakes
    uint32_t    why_count;                                 // of all of them
    int64_t     bytes;
} Export;

// ---- small pictures for lists, see ed_small.c ----
enum { SMALL_PLACES = 256, SMALL_SHOWN = 32 };
typedef enum { SMALL_WAITS, SMALL_DRAWN, SMALL_NOTHING } SmallState;
typedef struct { uint64_t key; SmallState state; } SmallPlace;       // key: hash of what it shows
typedef struct { Rect whole, seen; uint32_t place; } SmallShown;
typedef struct {
    GpuTexture  one, all;                                  // the one that is made in this frame; where all of them wait
    List3D      list;
    SmallPlace  places[SMALL_PLACES];
    uint32_t    count, pixels;                             // how large they are drawn
    int         making;                                    // the place of the one in this frame, -1 = none
    char        prop[8], wanted[ASSET_NAME];               // model, sprite or kind, and its name
    SmallShown  shown[SMALL_SHOWN];                        // in this frame
    uint32_t    shown_count;
} Small;

// ---- the Scene screen: the one scene that is on it ----
typedef enum { HAND_FREE, HAND_LOOK, HAND_TURN, HAND_PUSH, HAND_ZOOM, HAND_DOLLY, HAND_FLICK, HAND_PRESS, HAND_BOX, HAND_HOLD, HAND_CARRY, HAND_PAINT } Hand;
// LOOK: the eye stays. TURN: around what was under the mouse. DOLLY: the eye goes on, also through things. FLICK: a short way to the next axis.
// PRESS: on a thing, and nothing has moved yet. HOLD: see Move. CARRY: a file from the list
typedef enum { TOOL_MOVE, TOOL_TURN, TOOL_SCALE, TOOL_LAND, TOOL_COUNT } Tool;                    // LAND: only in side rooms, see ed_land.c
typedef enum { GRAB_NONE, GRAB_X, GRAB_Z, GRAB_Y, GRAB_GROUND, GRAB_RING, GRAB_ALL } Grab;                    // the parts of the handles, the axes in the order of the World: right, up, and into the picture
typedef enum { LOCK_NONE, LOCK_ROOM, LOCK_OWN } Lock;       // of a move by keys: to an axis of the room, or of the thing itself
typedef struct {                                           // what is being moved, turned or scaled
    Grab     grab;
    Tool     how;                                          // by a handle it is that of the tool, by keys that of G, R or S
    bool     by_handle, still;                             // false: the thing itself is held. still: nothing is another than before
    bool     by_keys, copied;                              // by_keys: no button is held, see ed_grab_by_keys. copied: they were made for it, and stay when it is given up
    uint32_t ids[MAX_THINGS], count, leader;               // without those that come along with a parent. leader: the one that goes onto the grid
    float    at[MAX_THINGS][3], round[MAX_THINGS];         // place and turn in the room when it began
    float    lean[MAX_THINGS][3], scale[MAX_THINGS][3];    // and their own: pitch, turn and roll, each around one axis
    Given    given[MAX_THINGS];                            // what their lines in the file said then
    float    middle[3], axis[3][3], unit, low, height;     // of the handles; metres in one unit of the screen, there; the lowest place; where the plane is that it is dragged on
    int      facing;                                       // 0 to 2: the axis that stands upright on that plane
    float    from[3], turned, shown;                       // where the mouse took hold; degrees so far, and with steps
    char     text[64];                                     // beside the mouse
    uint8_t  axes;                                         // the ones it goes along or around, a bit for each
    Lock     lock;                                         // by keys, from here on: what X, Y and Z said
    float    gone[2], mouse[2], start[2], spot[2];         // units: how far the mouse went, slower with Shift; where it was in the last frame, and when it began; where the middle is
    char     typed[10], name[ASSET_NAME + 16];             // the number, "" = the mouse says how far; who was copied
} Move;
typedef struct {
    void       *block;                                     // NULL until the first scene is opened
    World      *world, *spare;                             // what is seen; for looking for mistakes, and with its clips on the way while they play
    WorldWork  *work;
    char       *text;                                      // for writing one
    char        path[PATH_IN];                             // whose text the world shows, "" = nobody's
    uint32_t    version;                                   // of that text
    bool        broken;                                    // it has a mistake
    SceneError  error;
    uint32_t    was[MAX_THINGS], was_count;                // who was chosen when a change began
    Script     *script;                                    // of the project, for what kinds give to their things
    char        script_error[MESSAGE_BYTES];               // why there are none; "" = there are
    char       *kind_text;                                 // the plain values in the tables of the kinds, and where they are
    struct { const char *name, *value; int32_t kind; } kind_fields[MOST_KIND_FIELDS];
    uint32_t    kind_field_count;

    bool        visible;                                   // it is drawn in this frame, at `shown`
    Rect        shown;                                     // in units
    float       pixels_x, pixels_y;                        // and its corner in pixels
    int         width, height;                             // of the picture in pixels
    Camera3D    seen;                                      // what it is drawn with

    Hand        hand;                                      // what the mouse does in the picture
    Tool        tool;
    Grab        hot;                                       // the part of the handles under the mouse
    Move        move;
    bool        moved, adds, flown;                        // since the button went down; Shift was held then; a key has flown
    float       last_x, last_y;                            // of the mouse in the last frame
    float       press_x, press_y, click_x, click_y;        // where the button went down; and where somebody was chosen last
    uint32_t    pressed;                                   // who was under it, 0 = nobody
    int         button;                                    // that turns, pushes or zooms the picture
    float       pivot[3];                                  // what it turns around: the place that was under the mouse
    Camera3D    was_seen, loose;                           // when that began, for a hand that thinks better of it; while it turns, without Alt
    ViewFrom    was_from, ball;                            // ball: of the axes in the corner, the one the button went down on. FREE = none
    uint32_t    carried;                                   // what stands in the room for the file that is on its way, 0 = it is nothing for a room
    uint32_t    brush, brush_size;                         // what is painted onto the land of a side room: a line of BRUSH in ed_land.c; metres
    int32_t     land_from[2], land_last[2];                // the cells where the button went down, and that were painted last
    bool        land_changed, land_full;                   // since then; somebody painted further out than a land can reach
    uint8_t     fly;                                       // keys that are held, a bit for each of FLY_KEYS
    float       fly_speed;                                 // times the usual one
    bool        clips, aids;                               // clips play; lines for what cannot be seen
    float       clip_time;
    char        filter[64];
    bool        focus_filter;
    uint32_t    show_row;                                  // the tree scrolls to this thing, 0 = it stays
    uint32_t    rename, rename_frames;                     // whose name is a field in the tree, 0 = nobody's; for how many frames
    uint32_t    dragged, row_press;                        // who is on the way to another parent; one of several that was pressed: a drag takes all, a click chooses only this one
    uint32_t    said;                                      // status_count when the change began: what was said since then is more important than its name
    char        rename_text[THING_NAME];
    bool        add_wanted, menu_wanted;                   // a menu opens at the end of this frame
    float       add_x, add_y;
    char        add_text[64];
    uint32_t    add_at;                                    // the line that Enter takes

    // the inspector
    bool        editing;                                   // a value is being dragged: the world is ahead of the text
    char        edited[OWN_NAME];                          // its name
    uint32_t    folds, folded, more;                       // a bit for each group: somebody opened or closed it; it is closed; it shows everything
    bool        typing;                                    // one of its fields has the keyboard, and `typed` is what stands in it
    char        typed_name[OWN_NAME + 8], typed[TYPED_IN_FIELD];
    uint32_t    typed_for;                                 // the thing it is about; 0 = the room
    char        menu_prop[OWN_NAME];                       // whose menu is open
    bool        menu_own, first_field;                     // it is an own field; the first field gets the keyboard in the next frame
    int         later;                                     // a command that waits until the field has said what was typed; -1 = none
} SceneView;

// ---- the Document screen: the one document that is on it ----
typedef enum { PEN_CHOOSE, PEN_TEXT, PEN_FIELD, PEN_PICTURE, PEN_BOX, PEN_LINE, PEN_REGION, PEN_COUNT } Pen;
typedef enum { SHEET_FREE, SHEET_PUSH, SHEET_PRESS, SHEET_BOX, SHEET_MOVE, SHEET_SIZE, SHEET_DRAW, SHEET_CARRY } SheetHand;       // PRESS: on something, and nothing has moved yet. DRAW: something new. CARRY: an image from the list
enum { GUIDES = 2, TYPED_CAP = 2 * SCRIPT_LINE_MAX + 2 };
typedef struct {
    void        *block;                                    // NULL until the first document is opened
    DocSet      *docs;                                     // this one alone, as the game reads it
    DeskState   *desk;                                     // it lies there as paper 0, with the examples in its fields
    char        *texts[3];                                 // what is shown; the other two are for writing the next one
    size_t       bytes;                                    // of the first
    char         path[PATH_IN];                            // whose text it is, "" = nobody's
    uint32_t     version;                                  // of that text
    bool         broken, ahead;                            // it has a mistake; something is tried, and the text does not have it yet
    SceneError   error;                                    // of the text, or why a change was not possible
    uint32_t     count;                                    // blocks: [paper] is 0
    DocBlockKind *kinds;
    DocPart     *parts, *edits;                            // the values of each; for the changes that are being put together
    uint64_t    *given;
    uint32_t    *lines;
    uint8_t     *page_of;
    uint32_t    *item_of;                                  // its number in docs->items
    uint32_t     page_count, page_from[DOC_PAGES], page_to[DOC_PAGES], page_head[DOC_PAGES];       // the blocks on a page, without its [page]; that one, 0 = it has none
    DocChange   *changes;
    uint32_t     change_count;
    uint32_t     was[PAPER_BLOCKS + 1], was_count, said;   // who was chosen when the change began, the page first; status_count then

    bool         visible;                                  // it is drawn in this frame, at `shown`
    Rect         shown;                                    // in units
    float        pixels_x, pixels_y;                       // and its corner in pixels
    int          width, height;                            // of the picture in pixels

    SheetHand    hand;
    Pen          pen;
    bool         bare, lens;                               // as in the game, without helpers; the mouse is the lens
    float        nearer;                                   // of the lens
    bool         moved, adds;
    float        press_x, press_y, last_x, last_y;         // in units of the interface
    uint32_t     pressed, hot;                             // the block that was under the mouse then, and the one that is now; 0 = none
    int          handle;                                   // which one is held: 0 to 7 from the upper left corner on, clockwise; a line has 0 and 4
    int          hot_handle;                               // -1 = none
    int32_t      grab_x, grab_y;                           // where the mouse took hold, on the paper
    int32_t      shift_x, shift_y;                         // how far the things have been moved
    struct { bool on, down; int32_t at, from, to; } guide[GUIDES];                    // lines that show what something snapped to, one for each direction
    char         label[64];                                // beside the mouse
    uint32_t     carried;                                  // what is on the paper for the image that is on its way

    uint32_t     typing;                                   // the block whose text is being typed in place, 0 = none
    TextDoc      typed;
    bool         typed_new;                                // it was made for this typing
    bool         typed_focus, typed_wrong;                 // it gets the keyboard in the next frame; the paper does not have what stands in it, because its reader said no
    uint32_t     typed_kept;                               // the version of `typed` that a draft has

    uint32_t     dragged, row_press, show_row;             // in the list
    uint32_t     page_dragged;                             // + 1
    bool         menu_wanted, page_menu;                   // a menu opens at the end of this frame
    bool         editing;                                  // a value of the inspector is held
    char         edited[OWN_NAME];                         // its name
    char         first_field[OWN_NAME];                    // this field of the inspector gets the keyboard in the next frame
} PaperView;

extern const float ED_SPEEDS[];
enum { SPEED_COUNT = 5, SPEED_NORMAL = 2 };

typedef struct { const char *name, *value; uint32_t path, children; uint8_t depth; bool shown; } StateRow;      // path: hash of its name and all above it
typedef struct { uint32_t path, value; float changed; } Seen;                        // when a value changed last

typedef enum {
    DO_FILES, DO_COMMANDS, DO_GO_TO_LINE, DO_SAVE, DO_SAVE_ALL, DO_CLOSE_TAB, DO_NEXT_TAB, DO_LAST_TAB, DO_FIND, DO_REPLACE, DO_COMMENT, DO_LARGER, DO_SMALLER,
    DO_USUAL_SIZE, DO_PLAY, DO_PAUSE, DO_STEP, DO_STOP, DO_RESTART, DO_SLOWER, DO_FASTER, DO_BIG_PICTURE, DO_SCENE, DO_PAPER, DO_CODE, DO_GAME,
    DO_NEW_SCRIPT, DO_NEW_SCENE, DO_NEW_PAPER, DO_NEW_FOLDER, DO_RENAME, DO_DELETE, DO_HISTORY, DO_SHOW_FILE, DO_EXPORT, DO_BOTTOM, DO_NEW_PROJECT, DO_OPEN_PROJECT, DO_PROJECTS, DO_KEYS,
    DO_QUIT, COMMAND_COUNT
} Command;

struct Editor {
    void       *block;
    Arena       permanent;
    DrawList    list, desk, lens;
    GpuTexture  view;                                      // the game's picture
    UiInput     ui;
    UiEvent     events[PLAT_EVENTS];
    float       zoom, scale;                               // what the person chose; times the system's scale
    uint64_t    last_ns;
    float       seconds, clock;                            // of this frame; since the start
    uint32_t    awake;                                     // frames to draw before resting

    // settings
    char        settings_folder[ED_PATH], recent[MAX_RECENT][ED_PATH], projects_folder[ED_PATH];
    uint64_t    seed;                                      // of every game that starts; 0 = another one each time
    bool        recent_there[MAX_RECENT];                  // the folder still exists
    uint32_t    recent_count;
    int         recent_at;                                 // chosen with the arrow keys
    float       left_w, right_w, bottom_h;                 // 0 = nobody has chosen, so the size of the window decides
    uint8_t     looked;                                    // which of the ways to look around in a room were used: 8 turning, 16 nearer, 32 pushing or F. The first three bits were for the mouse of before 2026-12-30
    bool        room_bottom_open;                          // the same as bottom_open for the Scene screen, where a room needs the place
    bool        bottom_open, wide;                         // wide: only the picture, not kept
    int         window_w, window_h;                        // 0 = never closed yet
    bool        maximised;

    // project
    bool        has_project;
    char        folder[ED_PATH];                           // ends with '/'
    char        name[NAME_BYTES];
    Entry      *entries, *all;                             // what the tree shows; every file, for the palette
    uint32_t    entry_count, all_count;
    uint32_t    open_folders[MAX_FOLDERS], open_folder_count;   // hashes of paths
    char        chosen_file[PATH_IN];
    float       look_in;                                   // seconds until the folder is read again
    uint64_t    scripts_seen;                              // hash of names and content of the .lua files
    char       *buffer, *out, *listing;                    // for one file at a time; for writing one; for names

    Screen      screen;
    Tab        *tabs;
    int         tab, tab_count;                            // tab -1 = none
    uint32_t    use_count;
    float       code_size;
    bool        focus_code, focus_find;                    // to be done when they are drawn
    char       *draft, draft_name[DRAFT_NAME];              // being written by the file thread
    int32_t     draft_request;                             // -1 = none
    uint32_t    draft_version;
    bool        said_no_draft;
    bool        blind, ends_blind;                         // the graphics card does not answer; and it has not for a second, so the drafts stay for the next start
    uint64_t    blind_ns;                                  // since when
    int         homeless;                                  // so many texts could not be kept then
    Draft      *drafts;                                    // from earlier runs
    uint32_t    draft_count;
    uint32_t    history_files;                             // how many earlier versions of one file, and bytes of all
    int64_t     history_bytes, history_used;
    char        versions[SHOWN_VERSIONS + 1][VERSION_BYTES];                      // of the file in ask_path
    uint32_t    version_count, version_at;
    TextDoc     preview;
    bool        tabs_moved;                                // the list of open files on the disk is old
    float       tabs_in;
    bool        find_open, replace_open;
    char        find[128], replace[128];
    struct { uint32_t version, tab, text, count, at; } found;
    Script     *checker;                                   // looks for mistakes while typing, away from the running game
    CodeWord   *words;
    uint32_t    word_count;
    char       *word_text;
    char        help_filter[64];
    uint16_t   *help_order;                                // the words, the engine's own first
    int         help_word;                                 // -1 = none
    uint32_t    help_seen;                                 // the word the caret was on

    Message    *messages;
    uint32_t    message_count, message_first;
    bool        show_problems, messages_end;               // end: scroll down to the newest
    Problem    *problems;
    uint32_t    problem_count;
    char        status[MESSAGE_BYTES];
    char        status_tab[PATH_IN];                       // it is about this file, and goes with it. Empty: about no one file
    uint32_t    status_count;                              // how many there were
    Say         status_kind;
    float       status_for;

    Play        play;
    Room        room;
    Assets      assets;
    Export      export;
    char        program[ED_PATH];                          // for `qge cook`; "" = nothing is cooked, as in most tests
    enum { HEARS_NOTHING, HEARS_INSIDE, HEARS_SPEAKERS } hears;                       // inside: mixed, but no device is opened
    Small       small;
    SceneView   scene;
    PaperView   paper;
    float       things_h;                                  // of the tree above the files, 0 = nobody has chosen
    bool        snap;                                      // things go in steps of so many metres and degrees
    float       snap_by, snap_turn;
    char       *state_text;
    StateRow   *rows;
    uint32_t    row_count;
    Seen       *seen;
    float       state_in;
    uint32_t    state_tick;
    char        state_filter[64];
    uint32_t    state_flipped[MAX_FOLDERS], state_flipped_count;   // opened or closed by hand
    bool        state_top;                                 // the list goes back to its beginning
    bool        state_crowd;                               // so many things with values that all of them begin closed

    // dialogs
    enum { ASK_NOTHING, ASK_NEW, ASK_UNSAVED, ASK_RENAME, ASK_CREATE, ASK_DELETE, ASK_HISTORY, ASK_KEYS, ASK_EXPORT } ask;
    char        ask_name[PATH_IN], ask_path[ED_PATH], ask_error[MESSAGE_BYTES];
    uint32_t    ask_kind;                                  // template, or what to create
    bool        ask_focus;                                 // the dialog has just opened: its field gets the keyboard
    enum { FOLDER_NOBODY, FOLDER_OPEN, FOLDER_NEW, FOLDER_MOVED, FOLDER_EXPORT } folder_for;
    enum { THEN_NOTHING, THEN_QUIT, THEN_OPEN, THEN_LIST, THEN_CLOSE_TAB } then;    // after the question about unsaved work
    char        then_path[ED_PATH];
    bool        palette, palette_new;
    char        palette_text[128];
    int         palette_at;
    bool        quit;
};

// ---- editor.c ----
bool  ed_fail(const char *what, const char *why);
void  ed_copy(char *dst, size_t cap, const char *src);     // cut to fit, at a whole character
void  ed_text(char *dst, size_t cap, const char *format, ...) __attribute__((format(printf, 3, 4)));                 // snprintf, where cutting is meant
void  ed_say(Editor *e, Say kind, const char *format, ...) __attribute__((format(printf, 3, 4)));   // in the list below
void  ed_say_tip(Editor *e, const char *tip);              // to the message that was said last
void  ed_status(Editor *e, Say kind, const char *text);    // for a few seconds, in the last line
void  ed_screen(Editor *e, Screen screen);
void  ed_do(Editor *e, Command command);
Rect  ed_panel(Rect r, const char *title);                 // draws a panel and returns the inside below its title
bool  ed_tool(Rect r, const char *icon, const char *tip, bool on, bool enabled);
bool  ed_pressed(const Editor *e, uint16_t key);           // in this frame, also when a field has taken it
float ed_empty(Rect r, const char *icon, const char *title, const char *text, float below);     // what a view shows when there is nothing, with room below it. Returns where it ends
void  ed_save_settings(Editor *e);
void  ed_leave(Editor *e, int then, const char *path);     // asks first when something is not saved

// ---- ed_start.c ----
void  ed_start_screen(Editor *e, Rect r);
void  ed_ask_new_project(Editor *e);
void  ed_new_dialog(Editor *e);

// ---- ed_export.c ----
void  ed_ask_export(Editor *e);
void  ed_export_frame(Editor *e);
bool  ed_export_runs(const Editor *e);
void  ed_export_heard(Editor *e, int code);                // it has ended, and e->export.output is all it said
void  ed_export_dialog(Editor *e);

// ---- ed_files.c ----
bool  ed_join(char *dst, size_t cap, const char *a, const char *b, const char *c);
bool  ed_ends_with(const char *text, const char *end);
const char *ed_file_name(const char *path);
void  ed_full_path(const Editor *e, const char *path, char out[ED_PATH]);
int64_t ed_read(Editor *e, const char *path);              // of the project, into e->buffer with a zero behind it; -1
void  ed_look_at_folder(Editor *e);                        // reads the tree again
void  ed_all_files(Editor *e);                             // fills e->all
void  ed_files_frame(Editor *e);                           // now and then: what changed on disk
void  ed_files_dock(Editor *e, Rect r);
void  ed_look_of(const Entry *f, const char **icon, uint32_t *color);
bool  ed_new_project(Editor *e, const char *parent, const char *name, uint32_t kind);
bool  ed_open_project(Editor *e, const char *folder);
void  ed_close_project(Editor *e);
void  ed_remember_project(Editor *e);                      // at the top of the list, and in the settings
void  ed_look_at_recent(Editor *e);                        // which of them still exist
uint32_t ed_scripts(Editor *e, ScriptFile out[SCRIPT_MAX_FILES], uint64_t *hash, const char **why);      // all .lua files, read into e->buffer. 0: *why
void  ed_scripts_changed(Editor *e);                       // looks for mistakes in all of them and gives them to the running game
void  ed_ask_create(Editor *e, const char *folder, uint32_t kind);
void  ed_ask_rename(Editor *e, const char *path);
void  ed_ask_delete(Editor *e, const char *path);
bool  ed_create(Editor *e);                                // what the dialog asked for
bool  ed_rename(Editor *e);
bool  ed_delete(Editor *e);
void  ed_project_moved(Editor *e, const char *folder);     // it is here now, or shall be
void  ed_ask_history(Editor *e, const char *path);
void  ed_history_dialog(Editor *e);
extern const char *const ED_TEMPLATES[][3];                // folder, title, what it is
enum { TEMPLATE_COUNT = 5 };

// ---- ed_keep.c ----
size_t ed_plain(char *text, size_t n);                     // a file as the editor has it: only '\n' ends a line, no mark at the start. In place
LineEnds ed_line_ends(const char *text, size_t n);         // the kind that most lines of a file have
size_t ed_as_file(const char *old, size_t old_n, const char *text, size_t n, LineEnds ends, char *out);              // and back. `out` has room for old_n + 2 * n + 3
Trouble ed_disk(Editor *e, const char *path, uint64_t seen, int64_t *bytes);                                         // NONE or CHANGED: the file is in e->buffer
Trouble ed_write(Editor *e, const char *path, uint64_t *seen, const char *text, size_t n, LineEnds ends, const char **why);      // the door. NONE: written
bool  ed_let_go(Editor *e, Tab *t);                        // the way out
bool  ed_keep_version(Editor *e, const char *path, const char *bytes, size_t n);
bool  ed_set_aside(Editor *e, const char *path);
uint32_t ed_versions(Editor *e, const char *path, char out[][VERSION_BYTES], uint32_t cap);                          // `out` has room for one more than cap
int64_t ed_read_version(Editor *e, const char *path, const char *version);
void  ed_drafts_frame(Editor *e);
void  ed_wait_for_draft(Editor *e);
void  ed_drop_draft(Editor *e, Tab *t);
int   ed_keep_all(Editor *e);                              // every text that is not saved, now, and waits for the disk. So many could not be kept
void  ed_leave_draft(Tab *t);                              // it stays, for the next start
Draft *ed_draft_of(Editor *e, const char *path);           // one that waits for a decision, or NULL
void  ed_find_drafts(Editor *e);
void  ed_check_drafts(Editor *e, const char *path);
bool  ed_take_draft(Editor *e, Tab *t);
bool  ed_forget_draft(Editor *e, const char *path);
void  ed_moved_beside(Editor *e, const char *from, const char *to);
bool  ed_trash(Editor *e, const char *path);

// ---- ed_scene.c ----
bool  ed_is_scene(const char *path);
bool  ed_as_room(const Tab *t);                            // a scene that is not shown as text
void  ed_steps_add(Steps *s, uint32_t group, const char *what, const uint32_t *before, uint32_t before_count, const uint32_t *after, uint32_t after_count);
const Change *ed_steps_of(const Steps *s, uint32_t group); // NULL: too long ago, or a change of the text
const char *ed_next_undo(Editor *e, bool redo);            // what undo, or redo, would do now, in a scene or a document; NULL = nothing
void  ed_undo(Editor *e, bool redo);                       // there
uint32_t ed_text_cap(const char *path);                    // how long the text of such a file may be here
bool  ed_scene_ready(Editor *e);                           // has the memory for a room. Reads the scripts, so it uses e->buffer
bool  ed_scene_tab(Editor *e, Tab *t);                     // gives a tab the memory for a scene. False: there is none
void  ed_scene_forget(Editor *e, Tab *t);                  // and takes it back
void  ed_scene_close(Editor *e);
void  ed_scene_scripts(Editor *e);                         // they changed: what kinds give may be something else now
World *ed_scene_world(Editor *e);                          // of the scene in front, as its text is now. NULL: no scene, or it has a mistake
SceneTab *ed_scene(Editor *e);                             // the same for who is chosen and where the camera is
bool  ed_scene_first(Editor *e, char path[PATH_IN]);       // the scene the game begins with, or any. False: the project has none
const char *ed_kind_field(const Editor *e, const char *kind, uint32_t nth, const char **value);        // the fields of its own that a kind gives to its things, such as hp; NULL after the last one
void  ed_give_kinds(const Editor *e, World *w);            // to every thing what its kind gives and it does not say itself
void  ed_scene_check(Editor *e, const char *path, const char *text, size_t bytes);
bool  ed_chosen(const SceneTab *s, uint32_t id);
void  ed_choose(Editor *e, uint32_t id, bool add);         // 0 = nobody. add: the others stay, and one that was chosen is not any more
void  ed_scene_begin(Editor *e);                           // the world is about to be changed
bool  ed_scene_done(Editor *e, const char *format, ...) __attribute__((format(printf, 2, 3)));   // one step of undo with this name. False: it does not fit, and nothing has changed
void  ed_scene_cancel(Editor *e);                          // as it was at ed_scene_begin
bool  ed_has_letters(const char *text, const char *part);  // without looking at capitals
void  ed_thing_name(const World *w, uint32_t index, char *out, size_t cap);
void  ed_thing_look(const World *w, uint32_t index, const char **icon, uint32_t *color);
void  ed_scene_screen(Editor *e, Rect r);
void  ed_things_dock(Editor *e, Rect r);

// ---- ed_view.c ----
void  ed_view(Editor *e, Rect r);                          // the picture of the room, and what the mouse does in it
bool  ed_add_recipe(Editor *e, const char *name);          // of the menu "Add"
bool *ed_bottom(Editor *e);                                // are messages and problems open on this screen?
void  ed_frame_thing(Editor *e, const World *w, uint32_t index, uint32_t color, uint32_t lines);       // corners around it, in the picture that is being made, with at most so many lines: 72 with a dark edge for light floors, 48, 24, 4
void  ed_view_frame(Editor *e);                            // after the interface: makes the list for the picture
void  ed_view_show(Editor *e);                             // the chosen things fill the picture, or all of them
void  ed_view_all(Editor *e);
void  ed_view_keys(Editor *e);                             // the number pad, as in Blender
void  ed_view_still(Editor *e);                            // a picture on its way to another view is there at once
int   ed_facing(const Editor *e);                          // 0 to 2: the axis that stands upright on what things are dragged over: the ground, the wall of a side room, or what one looks at along an axis
bool  ed_on_facing(const float from[3], const float way[3], int facing, float level, float out[3]);
void  ed_view_from(Editor *e, ViewFrom from);
bool  ed_view_moves(const Editor *e);                      // it changes by itself, so the window must stay awake

bool  ed_view_spot(const Editor *e, const float at[3], float *x, float *y);              // a place of the room in the window, in units. False: it is behind the eye
void  ed_view_ray(const Editor *e, float x, float y, float from[3], float way[3]);       // and back, for a place in units

// ---- ed_land.c ----
bool  ed_side(const Editor *e);                            // the room on the Scene screen is seen from the side
bool  ed_on_stage(const Editor *e, const float from[3], const float way[3], float level, float out[3]);     // where things stand: ed_on_ground, or on the wall z = level of a side room
void  ed_land_press(Editor *e);
void  ed_land_moves(Editor *e);
void  ed_land_done(Editor *e);
void  ed_land_back(Editor *e);
void  ed_land_keys(Editor *e);
void  ed_land_lines(Editor *e, const World *w);
const char *ed_side_scene(const Editor *e);               // the text of a new side room that lies to the right of the open one, as rooms.lua wants it
Rect  ed_land_bar_of(const Editor *e);
void  ed_land_bar(Editor *e);

void  ed_line_box(Editor *e, float x0, float y0, float x1, float y1, uint32_t color);       // ed_view.c: upright, at z = 0
bool  ed_on_ground(const float from[3], const float way[3], float height, float out[3]);         // where a ray meets a level
void  ed_view_middle(const Editor *e, float out[3]);       // the place on the ground that the picture looks at
void  ed_view_stand(const Editor *e, float x, float y, float out[3]);            // and the one under the mouse

// ---- ed_paper.c ----
bool  ed_is_paper(const char *path);
bool  ed_as_sheet(const Tab *t);                           // a document that is not shown as text
bool  ed_paper_tab(Editor *e, Tab *t);                     // as ed_scene_tab
void  ed_paper_forget(Editor *e, Tab *t);
void  ed_paper_close(Editor *e);
PaperView *ed_paper(Editor *e);                            // of the document in front, as its text is now or as it is being tried. NULL: no document, or it has a mistake
PaperTab *ed_paper_open(Editor *e);                        // the same for who is chosen and where one looks. NULL: no document in front
DocChange *ed_paper_change(PaperView *v, DocChangeKind what);      // one more for ed_paper_try, with room for its values in `part`. After ed_paper_new
void  ed_paper_new(PaperView *v);                          // forgets the changes that were put together
void  ed_paper_set(PaperView *v, uint32_t block, const char *prop, const PropValue *value);        // one of them: DOC_SET of one property. value NULL = the usual one again
bool  ed_paper_try(Editor *e);                             // all of them, one after the other, on the text as it was before. False: that is not possible, v->error says why, and the last one that was stays
bool  ed_paper_done(Editor *e, const char *format, ...) __attribute__((format(printf, 2, 3)));      // what is tried becomes a step of undo with this name. The first letter is a small one
void  ed_paper_back(Editor *e);                            // as it was before
void  ed_paper_refuse(Editor *e);                          // says v->error in the last line
void  ed_seen_at(const Editor *e, const World *w, uint32_t index, float out[3]);                       // where a thing is seen, also one that hangs on something that leans
void  ed_at_for(const Editor *e, const World *w, uint32_t id, const float room[3], float out[3]);      // the `at` with which it is seen there
void  ed_paper_settle(Editor *e);                          // before something takes the screen away
void  ed_typing_ends(Editor *e, bool keep);                // of a text on the paper
void  ed_settle(Editor *e);                                // of whatever is in front, a room or a paper: before another file comes there, or this one goes anywhere
bool  ed_paper_chosen(const PaperTab *t, uint32_t block);
void  ed_paper_choose(Editor *e, uint32_t block, bool add);        // 0 = none
void  ed_paper_page(Editor *e, uint32_t page);
void  ed_paper_name(const PaperView *v, uint32_t block, char *out, size_t cap);
void  ed_paper_look(const PaperView *v, uint32_t block, const char **icon, uint32_t *color);
void  ed_paper_box(const PaperView *v, uint32_t block, bool ink, int32_t out[4]);        // left, top, right, bottom on the paper. ink: with the letters it has now; else what the rules count
bool  ed_paper_fits(const PaperView *v, uint32_t block);   // the example of a field in its place
uint32_t ed_paper_add(Editor *e, DocBlockKind kind, const DocPart *part, uint64_t given, const char *base);     // tries a new one on top of this page, and chooses it. base: of a field or picture, a name for it, which becomes "name2" when it is taken. 0: not possible
uint64_t ed_doc_given(DocBlockKind kind, const char *words);       // the bits of these properties
void  ed_paper_delete(Editor *e);
void  ed_paper_copy(Editor *e, bool cut);
void  ed_paper_paste(Editor *e, const char *text);         // NULL: what is in the clipboard
void  ed_paper_double(Editor *e);
void  ed_paper_push(Editor *e, int32_t x, int32_t y);      // the chosen ones, as far as the paper goes
bool  ed_paper_shift(Editor *e, int32_t *x, int32_t *y);   // the same without a step: it is tried, and says how far they went
void  ed_paper_order(Editor *e, uint32_t before);          // the chosen ones go in front of this block in the drawing order
void  ed_paper_layer(Editor *e, int way);                  // -2 to the bottom, -1 one lower, 1 one higher, 2 to the top
typedef enum { LINE_UP_LEFT, LINE_UP_MIDDLE, LINE_UP_RIGHT, LINE_UP_TOP, LINE_UP_CENTRE, LINE_UP_BOTTOM, SPREAD_ACROSS, SPREAD_DOWN, LINE_UP_COUNT } LineUp;
void  ed_paper_line_up(Editor *e, LineUp how);             // one alone goes by the paper, several by the one that was chosen last
void  ed_page_add(Editor *e);
void  ed_page_copy(Editor *e, uint32_t page);
void  ed_page_remove(Editor *e, uint32_t page);
void  ed_page_move(Editor *e, uint32_t page, uint32_t before);
bool  ed_image_name(const char *path, char name[PATH_IN]); // of a file in assets/images: hero@8x4.png is hero

// ---- ed_sheet.c ----
void  ed_paper_screen(Editor *e, Rect r);
void  ed_type_in_place(Editor *e, uint32_t block, bool fresh);
void  ed_sheet_draw(Editor *e);                            // fills e->desk and e->lens for the picture
void  ed_sheet_place(Editor *e, int32_t *x, int32_t *y);   // of the mouse on the paper
void  ed_sheet_show(Editor *e);                            // all of the paper is to be seen

// ---- ed_layers.c ----
void  ed_layers_dock(Editor *e, Rect r);                   // what is on the page, and the pages
void  ed_layers_menu(Editor *e);
void  ed_align_bar(Editor *e, Rect r);                     // eight buttons side by side

// ---- ed_change.c ----
void  ed_duplicate(Editor *e);                             // the chosen things, with all that hangs on them: beside the first ones
bool  ed_copies(Editor *e, char *name, size_t cap);        // the same exactly where the first ones are, and not done yet: ed_scene_done or ed_scene_cancel comes next. False: they do not fit, and it was said
bool  ed_copy_things(Editor *e);                           // into the clipboard. False: nobody is chosen
void  ed_paste_things(Editor *e);
void  ed_delete_things(Editor *e);
void  ed_hide_things(Editor *e, uint32_t id);              // or shows them; 0 = the chosen ones
void  ed_show_hidden(Editor *e);                           // all of them, and they are the chosen ones then
void  ed_make_usual(Editor *e, Tool what);                 // place, turn or size of the chosen things, as if nobody had given one
void  ed_take_off(Editor *e);                              // the chosen things from their parents
bool  ed_hang(Editor *e, const uint32_t *ids, uint32_t count, uint32_t parent);          // parent 0 = on nobody. They stay where they are
void  ed_rename_thing(Editor *e, uint32_t id, const char *name);
void  ed_own_name(Editor *e, uint32_t id);                // before ed_scene_done, after ed_give_kinds: a new "Hero" beside another is "Hero 2"
void  ed_carry(Editor *e, const char *path, bool let_go);        // every frame while a file from the list is over the picture; one step when it is let go
void  ed_carry_back(Editor *e);
uint32_t ed_add_thing(Editor *e, const char *what, const char *kind, const float *place);                      // `what`: lines "name=value". place NULL: where the picture looks. 0: the room is full
void  ed_want_add(Editor *e);                              // the menus open at the end of the frame
void  ed_add_menu(Editor *e);
void  ed_thing_menu(Editor *e);
void  ed_want_rename(Editor *e);                           // the last chosen one, in the tree

// ---- ed_inspect.c ----
void  ed_inspect_dock(Editor *e, Rect r);                  // the values of the chosen things, or of the room. Drawn before the rest of the screen: a field that loses the keyboard still means who was chosen
void  ed_paper_edited(Editor *e);                          // a value of a document that is held becomes a step
bool  ed_inspect_waits(Editor *e, Command command);        // true: what is typed is taken first, and the command comes in the next frame

// ---- ed_assets.c ----
void  ed_assets_open(Editor *e);                           // with a project: its sounds, and its files are looked at in the next frame
void  ed_assets_close(Editor *e);
void  ed_assets_frame(Editor *e);                          // looks for new files and calls the cook tool
float ed_assets_rest(const Editor *e);                     // seconds until it wants to look again
void  ed_sounds_frame(Editor *e, Session *session);        // what this game wants to be heard; NULL = nobody

// ---- ed_small.c ----
bool  ed_small_init(Editor *e, Arena *a);
void  ed_small_forget(Editor *e);
void  ed_small_show(Editor *e, const char *prop, const char *name, Rect whole, Rect seen);
void  ed_small_frame(Editor *e);
bool  ed_small_view(const Editor *e, View3D *view);
void  ed_small_keep(Editor *e);
void  ed_small_draw(Editor *e, int width, int height);

// ---- ed_handles.c ----
Grab  ed_handles_under(const Editor *e, const World *w, const SceneTab *t);              // the mouse
void  ed_handles_draw(Editor *e, const World *w, const SceneTab *t);
void  ed_handles_text(const Editor *e);
bool  ed_snaps(const Editor *e);                           // in steps now: the magnet, or Ctrl where it is off
bool  ed_grab(Editor *e, Grab grab, uint32_t leader, float height);                      // at press_x, press_y. leader 0 = the one that was chosen last
void  ed_grab_moves(Editor *e);                            // to where the mouse is now
void  ed_grab_done(Editor *e);
void  ed_grab_by_keys(Editor *e, Tool how, bool copy, uint32_t next);         // G, R and S: what is chosen goes with the mouse until a click. copy: Shift+D. next: the first event that came after the key
bool  ed_by_keys(const Editor *e);                         // that is going on
void  ed_grab_frame(Editor *e);                            // then keys and mouse are for it alone: before anybody else gets them
void  ed_grab_draw(Editor *e);                             // over the picture
void  ed_grab_lines(Editor *e);                            // in the room: the axes that it goes along or around
void  ed_scene_settle(Editor *e);                          // before something takes the screen away: a drag ends where it is, as a step
void  ed_inspect_settle(Editor *e);                        // the same for a value
bool  ed_over_chosen(const Editor *e, const World *w, const SceneTab *t, float x, float y, float *middle_x, float *middle_y, float *tall);       // is a chosen thing the first one there? And where its middle is, and how high it is in the picture
void  ed_grab_back(Editor *e);                             // as if nothing had happened
void  ed_nudge(Editor *e, float right, float up, float away);
uint32_t ed_tops(const World *w, const SceneTab *t, uint32_t out[MAX_THINGS]);           // the chosen things that do not hang on another chosen one
void  ed_place_in(const World *w, uint32_t parent, const float room[3], float out[3]);   // a place of the room, measured from this thing
void  ed_set(World *w, uint32_t id, const char *prop, double x, double y, double z);     // a number, or three as the structs of the World have them; kept inside of what is allowed

// ---- ed_code.c ----
bool  ed_code_init(Editor *e);
void  ed_code_screen(Editor *e, Rect r);
void  ed_code_frame(Editor *e);                            // checks what was typed, and keeps drafts
void  ed_help_dock(Editor *e, Rect r);
int   ed_open_file(Editor *e, const char *path, uint32_t line);                        // line 0 = where it was; -1 on failure
Tab  *ed_tab(Editor *e);                                   // the one on the screen, or NULL
void  ed_show_tab(Editor *e);                              // on the screen that fits it: Scene, Document or Code
void  ed_front(Editor *e, Screen screen);                  // brings the scene, the document or the text to the front that was looked at last
void  ed_visit(Editor *e, const char *path);               // opens it and shows it, a scene as a room
void  ed_tabs(Editor *e, Rect *r);                         // the row of open files at the top of the middle
void  ed_banners(Editor *e, Rect *r);                      // and below it the questions about the one in front. An answer may close it
bool  ed_replace_text(TextDoc *d, const char *text, uint32_t n);                          // as one step, and only the part that differs. False: no room
bool  ed_put_text(Editor *e, Tab *t, const char *text, uint32_t n);                            // instead of the one that is there, which goes the way out. text is not in e->buffer or e->out
bool  ed_save_tab(Editor *e, Tab *t);
bool  ed_save_all(Editor *e);
bool  ed_unsaved(const Editor *e);
bool  ed_tab_changed(const Tab *t);
bool  ed_close_tab(Editor *e, int i);                      // without asking. False: its text can go nowhere, so it stays
void  ed_close_tabs(Editor *e);
void  ed_keep_tabs(Editor *e);                             // which files are open, in .qge/ of the project
void  ed_remember_tabs(Editor *e);                         // opens them again
void  ed_file_moved(Editor *e, const char *from, const char *to);                      // to NULL = deleted
void  ed_files_changed(Editor *e);                         // on disk: load again what nobody changed here
void  ed_find(Editor *e, bool backwards);
void  ed_open_find(Editor *e, bool replace);
void  ed_check(Editor *e, const char *path, const char *text, size_t bytes);
void  ed_problem(Editor *e, ProblemFrom from, const char *error);                      // "main.lua:12: text"
void  ed_no_problems(Editor *e, ProblemFrom from, const char *path);                   // path NULL = all of them
void  ed_add_problem(Editor *e, const Problem *p);
bool  ed_read_error(const char *error, char path[PATH_IN], uint32_t *line, char text[MESSAGE_BYTES]);
bool  ed_go_to_error(Editor *e, const char *error);

// ---- ed_play.c ----
bool  ed_play_init(Editor *e);                             // the memory, when the first project is opened
void  ed_play_close(Editor *e);
void  ed_play(Editor *e);                                  // on the Scene screen: the room that is open, unless it runs already. Elsewhere: from the start, or on
bool  ed_play_is_here(Editor *e);                          // on the Scene screen: the game runs, and began in this room as it is now
void  ed_restart(Editor *e);
void  ed_pause(Editor *e, bool paused);
void  ed_stop(Editor *e);
void  ed_step(Editor *e);
void  ed_go_to_tick(Editor *e, uint32_t tick);             // at once when it is near, or over the next frames
uint32_t ed_first_tick(const Play *p);                     // the oldest one that can be reached
void  ed_play_frame(Editor *e, const EditorInput *in);
void  ed_play_scripts(Editor *e);                          // they changed: give them to the running game
void  ed_play_scenes(Editor *e);                           // now and then: a game that could not start tries again when one of them changed
void  ed_game_screen(Editor *e, Rect r);
void  ed_game_preview(Editor *e, Rect r);                  // small, beside the code
void  ed_state_dock(Editor *e, Rect r);
void  ed_time_text(uint32_t tick, char *out, size_t cap);  // "1:02.5"

// ---- ed_room.c ----
bool  ed_room_init(Editor *e);                             // with the window: its pipelines cannot be made later
void  ed_room_close(Editor *e);
void  ed_room_open_art(Editor *e);                         // of the project that was just opened
void  ed_room_close_art(Editor *e);
void  ed_room_frame(Editor *e);                            // new models and images, and clips.txt
void  ed_room_size(Editor *e, int width, int height);      // between frames: a picture of this size will be drawn
#endif
