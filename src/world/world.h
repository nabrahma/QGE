// The world: one room full of things. A thing has a place, a look, a shape on the flat ground, perhaps a lamp, and
// properties that are all described in one table. The scene file, the inspector, Lua and the help read that table and
// nothing else, so a new property is one line in the struct and one line in props.c.
//
// In these structs and functions x is right, y is up, z is towards the camera, as in model files and on graphics cards. One unit is a
// metre, a turn is in degrees: 0 looks along +z, 90 along +x. Everything on the ground happens in x and z; y is only a height for the picture.
// Whoever makes a game never sees that. In scene files, the editor, Lua and all commands z is up and y goes away from the camera, as
// in Blender: their x y z is x, -z and y here. The property table changes one into the other (PROP_WAY), so a PropValue always has their numbers.
//
// In a room with `side` one looks at a wall instead of at a floor: everything happens in x and y, things fall, and z is only how far
// away a picture is. The functions below that take x and z take a place on that wall then, x and -y: 90 looks to the right, 180 up.
//
// Who changes what: read `things` and `bodies` directly, but change them only through the functions below. They keep the
// bodies, the list of walls and the children right. World holds no pointer, so `*copy = *world` is a complete undo.
//
// One step of a game, 60 per second, looks like this:
//
//   if (world_begin(w)) {                                              // false: frozen for a moment (hit stop)
//       for (uint32_t id = 0; (id = world_next(w, id)) != 0;) ...      // on_tick of its kind; it may add and remove things
//       world_tick(w, work);
//       for (uint32_t i = 0; i < w->touch_count; i++) ...              // on_touch, for those who are both still there
//   }
#ifndef QGE_WORLD_H
#define QGE_WORLD_H
#include "base/base.h"
#include "sim/sim.h"

enum {
    MAX_THINGS = 1024, MAX_PAIRS = 2048, MAX_TOUCHES = 2 * MAX_PAIRS, MAX_WAYS = 8, MAX_DEPTH = 16,
    MAX_FIGURES = 256, CLIP_PASTS = 3, CLIP_LAYERS = 3, MAX_FLOORS = 64,
    LAND_CELLS = 32768, LAND_SIDE = 512,
    MAX_OWN = 4096, OWN_TEXT = 96 * 1024, OWN_NAME = 32, OWN_VALUE = 256,
    THING_NAME = 32, ASSET_NAME = 64, WORLD_WHY = 160, WORLD_SAVE_BYTES = 1 << 20,
};
#define WORLD_FAR 1000.0f                 // metres from the middle; nothing gets further
#define NO_THING UINT32_MAX               // as an index. As an id, 0 is nobody

// Which properties were set, a bit for each in its table.
typedef struct { uint64_t bits[2]; } Given;
static inline bool given_has(Given g, uint32_t n) { return n < 128 && (g.bits[n >> 6] >> (n & 63) & 1); }
static inline void given_put(Given *g, uint32_t n, bool on) { g->bits[n >> 6] = (g->bits[n >> 6] & ~(1ull << (n & 63))) | (uint64_t)on << (n & 63); }
static inline bool given_same(Given a, Given b) { return a.bits[0] == b.bits[0] && a.bits[1] == b.bits[1]; }

// ---- a thing ----
enum { SPRITE_STANDS, SPRITE_LIES };                  // Thing.sprite_way
enum { SHAPE_NONE, SHAPE_CIRCLE, SHAPE_BOX };         // Thing.shape
enum { FLOOR_NONE, FLOOR_FLAT, FLOOR_RAMP, FLOOR_STAIRS };       // Thing.floor
enum { CONTACT_GROUND = 1, CONTACT_LEFT = 2, CONTACT_RIGHT = 4, CONTACT_ABOVE = 8, CONTACT_SLOPE = 16, CONTACT_CRUSHED = 32, CONTACT_ALL = 63 };  // Thing.contact: what it met in the last step
enum { SIGN_NONE, SIGN_DISC, SIGN_RING, SIGN_ARC, SIGN_LINE, SIGN_SPOT };              // Thing.mark, in the order of MarkKind3D

typedef struct {
    // what it is
    uint32_t id, parent;                  // ids rise and are never used twice; parent 0 = none
    char     name[THING_NAME], kind[THING_NAME];
    // where it is: measured from the parent, if it has one
    float    at[3], turn, pitch, roll, scale[3];
    // how it looks
    char     model[ASSET_NAME], sprite[ASSET_NAME];
    float    sprite_height, frame_rate, glow, baked;
    int32_t  columns, rows, frame, frames, directions, flash_ticks;
    uint32_t tint, flash;                 // 0xRRGGBBAA
    // how it is animated
    char     clip[THING_NAME], joint[THING_NAME];
    float    clip_time, clip_speed, clip_length, clip_blend;
    // its body on the ground
    float    radius, size[3], weight, velocity[3], drag, bounce, falls, climbs;
    int32_t  team;
    // its lamp
    uint32_t lamp;
    float    lamp_range, lamp_power, lamp_height, lamp_flicker, lamp_shadow, lamp_gap, lamp_angle, lamp_tilt, lamp_soft;
    char     lamp_picture[ASSET_NAME];
    // what it leaves behind in the air
    uint32_t trail;
    float    trail_seconds, trail_width, trail_blade, trail_glow;
    // its mark on the ground, and its end
    uint32_t mark_color;
    float    mark_radius, mark_width, mark_open, mark_fill, mark_glow;
    int32_t  fade_ticks;
    // yes or no
    bool     hidden, flip, shadow, clip_loop, solid, sensor, fixed, low, flies, ghost, shine, lamp_baked, camera_zone;
    uint8_t  sprite_way, shape, mark, floor, gap[3];  // gap: named, see pad

    // Kept by the world, not in the table
    int32_t  fade_from;                   // fade_ticks is what is left of this many steps; 0 = it does not fade. See world_faded
    uint32_t stands_on;                   // in a side room: the id of the thing under its feet; 0 = the land, or nothing
    uint8_t  contact, drops;              // CONTACT_... there; and the steps for which nothing `low` holds it, see world_drop
    uint8_t  pad[2];                      // the gap before `given` has a name, so it is zero in every copy
    Given    given;                       // bit n: property n was set for this thing, and does not come from its kind
} Thing;

// ---- a figure: what its animation has besides the one `clip` of the thing ----
// There is one only for a thing that needs it: while clips blend, while one is laid over a part of the body, is mixed with another,
// or a joint is aimed. Rules make them with the functions below, saves keep them, and a scene file knows nothing of them. With
// MAX_FIGURES at once, one more changes its clips without blending, and world_play, world_mix and world_aim refuse it.
typedef struct {                          // a clip that was left. One that loops plays on until the one that came after it has taken over
    char     clip[THING_NAME], with[THING_NAME];
    float    time, speed, length, share;
    float    left, whole;                 // seconds: what comes after it has gone 1 - left / whole of the way
    float    time_was, left_was;          // at the start of this step, like Body.from
    bool     loop;
    uint8_t  pad[3];
} ClipPast;
enum { LAYER_PLAYS, LAYER_ENDS, LAYER_COVERED };                  // COVERED: stays until a newer one on the same joints is all there
typedef struct {
    char     clip[THING_NAME], from[THING_NAME];                  // from: a joint; it moves that one and all that hang on it. Empty: all
    float    time, speed, length, blend;
    float    shown;                       // 0 = not there yet, 1 = all of it
    float    time_was, shown_was;
    bool     loop, add;                   // add: moves the joints further, by as much as the clip is away from how it ends
    uint8_t  state, pad;
} ClipLayer;
typedef struct {
    uint32_t  id;                         // of the thing
    char      with[THING_NAME];           // a second clip that goes in step with `clip` of the thing, `share` of it
    char      aim[THING_NAME];            // a joint that is turned further, by degrees
    float     share, share_was, aim_turn, aim_pitch, to_turn, to_pitch, turn_was, pitch_was;     // to: where the aim goes, a fifth of the way in each step
    ClipPast  past[CLIP_PASTS];           // the last one first. Those that are used have a clip
    ClipLayer layers[CLIP_LAYERS];        // the oldest first; a later one lies over the earlier ones
} Figure;

// ---- the settings of the room: a second table of the same kind ----
typedef struct {
    float    sun[3], sun_turn, sun_height, sun_shadow, sky[3], ground[3];
    uint32_t background, fog;
    float    fog_start, fog_end, light_edge, rim, contact, ink, ink_room, exposure, bloom, vignette, saturation, contrast;
    uint32_t dark_tint, bright_tint;
    float    echo, echo_seconds;
    float    camera_at[3], camera_distance, camera_pitch, camera_turn, camera_angle, camera_soft, camera_low[3], camera_high[3];
    float    camera_ahead, camera_loose;
    float    gravity, fall_most;
    uint32_t land_color, land_deep;
    float    land_round, land_rough, land_edge_size, land_fill_size, land_light;
    char     land_image[ASSET_NAME], land_edge[ASSET_NAME];
    char     camera_follow[THING_NAME];
    bool     camera_flat, camera_inside, side;
    uint8_t  pad[9];                       // all that is left before `given`, so it is zero in every copy
    Given    given;
} Scene;

// ---- the tables ----
typedef enum { PROP_NUMBER, PROP_THREE, PROP_WHOLE, PROP_YES_NO, PROP_TEXT, PROP_COLOR, PROP_CHOICE, PROP_ASSET, PROP_PAIR } PropKind;   // PAIR: two whole numbers. Things have none. Their numbers are in saves: a new kind goes at the end
typedef struct {
    const char *name;
    PropKind    kind;
    uint16_t    at, bytes;                // place in Thing or Scene, or in the DocPart of script/qge_script.h
    float       low, high, step;          // of every number in it, both ends allowed; step: one notch of the mouse
    double      def[3];                   // what it is when nobody said anything. Texts are empty
    const char *from;                     // PROP_CHOICE: "none|circle|box". PROP_ASSET: "models", "images", "kinds", "clips" or
                                          // "joints". "things" where a number or a text means another thing. PROP_THREE: PROP_WAY or
                                          // PROP_SIZES, unless it is a colour. Otherwise NULL
    const char *group, *help;             // one heading and one sentence, for the inspector and the help
} Prop;
typedef struct { const Prop *props; uint32_t count; } PropTable;
extern const PropTable THING_TABLE, SCENE_TABLE;
extern const char PROP_WAY[], PROP_SIZES[];   // compare them as pointers

// One value of any kind. n[0] is the number, the whole number, 0 or 1, the colour as 0xRRGGBBAA or the number of the choice;
// PROP_THREE uses all of n, PROP_PAIR the first two. Texts, assets and choices have `text`, `bytes` long. Reading gives a text that ends with a zero
// and stays good until the thing changes. For setting a choice, text = NULL means that n[0] counts.
typedef struct { double n[3]; const char *text; uint32_t bytes; } PropValue;
// From the numbers of this header to those that a scene file says, for the properties that are a place, a way or a size.
static inline PropValue way_value(float x, float y, float z) { return (PropValue){.n = {x, z != 0 ? -z : 0, y}}; }
static inline PropValue sizes_value(float width, float height, float depth) { return (PropValue){.n = {width, depth, height}}; }
static inline PropValue world_value(const Prop *prop, double x, double y, double z) {                 // the same for any property of numbers
    return prop->from == PROP_WAY ? way_value((float)x, (float)y, (float)z) : prop->from == PROP_SIZES ? sizes_value((float)x, (float)y, (float)z) : (PropValue){.n = {x, y, z}};
}

int32_t  prop_find(const PropTable *table, const char *name, uint32_t bytes);     // its number in the table, or -1
void     prop_defaults(const PropTable *table, void *owner);                      // everything as when nobody said anything
void     prop_store(const Prop *prop, void *owner, const PropValue *value);       // the value was checked
bool     prop_check(const Prop *prop, PropValue *value, char why[WORLD_WHY]);     // is it allowed? Takes the spaces around a text away
PropValue prop_load(const Prop *prop, const void *owner);
// The same words as in a scene file: "0.5", "0 2 0", "yes", "#ff8800", "circle". prop_to_text returns the length; prop->bytes + 64 always do.
uint32_t prop_to_text(const Prop *prop, const PropValue *value, char *out, uint32_t cap);
bool     prop_from_text(const Prop *prop, const char *text, uint32_t bytes, PropValue *out, char why[WORLD_WHY]);

// ---- where a thing really is ----
// Made from the thing and its parents. For drawing, use world_place. The shape is a box of 2 half_x by 2 half_z with corners
// that are `radius` round, turned by `turn`; for a circle both halves are 0.
enum {
    BODY_SHAPE = 1, BODY_SOLID = 2, BODY_SENSOR = 4,
    BODY_STILL = 8,                       // nothing pushes it: it is fixed, or it hangs on another thing
    BODY_WALL = 16,                       // solid and rooted: things stop and slide there
    BODY_LOW = 32, BODY_FLIES = 64, BODY_GHOST = 128, BODY_HIDDEN = 256,
    BODY_ROOTED = 512,                    // it or its topmost parent is fixed
    BODY_NEW = 1024,                      // added in this step: it did not come from anywhere
    BODY_FADES = 2048,                    // it or something it hangs on is on its way out: it has no shape any more, whatever it says
};
// What only the picture needs to glide between two steps, as it was at the start of this one.
typedef struct { float pitch, roll, scale[3], clip_time, mark_radius, mark_fill; } Glide;
typedef struct {
    float    at[3], turn, scale[3], was[3], was_turn;    // was: at the start of this step
    float    mid[2], mid_was[2];          // the middle of its shape where everything happens: x and z on the ground, x and -y in a side room
    float    sine, cosine, half_x, half_z, radius, reach;   // reach: of a circle around all of the shape
    float    shown, was_shown;            // 1 = whole, 0 = nothing is left of it. Only for the picture, with that of its parents
    uint32_t root, kind, flags;           // root: id of the topmost parent; kind: hash_name
    int32_t  team;
    Glide    from;
    uint8_t  pad[4];                      // named, see Thing
    uint64_t wall;                        // hash of the shape while it is a wall, or 0
    uint64_t clear_of;                    // walls_hash when it was last found to stand in no wall, here and with this shape
} Body;

// Two things that began or stopped touching in this tick. a and b are ids, a < b; (nx, nz) points from b to a where they met.
// when: how far into the tick it was, 0 to 1. Touches come by rising `when`, then a, then b, so rules that remove an arrow at
// its first touch, and skip every touch with a thing that is gone, never hurt somebody behind the wall it hit. Whoever stopped
// touching did so at 0. `when` looks at the straight way of both since the step began.
typedef struct { uint32_t a, b; float when, nx, nz; bool began; uint8_t pad[3]; } Touch;
typedef struct {
    float    at[3], speed[3], was[3];     // the point it looks at
    uint32_t follow;                      // a thing's id; 0 = scene.camera_follow says who
    float    shake;                       // metres
    int32_t  shake_left, shake_ticks, freeze, flash_left, flash_ticks;
    int32_t  slow, slow_left, slow_ticks; // slow: thousandths of the usual speed, see world_pace; 0 = nothing is slow
    uint32_t flash;
    float    ahead, level;                // in a side room: how far before whom it follows it looks now, and the height it keeps while he jumps
    float    view_was[4];                 // the scene's distance, pitch, turn and angle at the start of this step, for the picture
    float    shake_turn;                  // when shake_along: the way of the blow, in degrees
    bool     placed;                      // false: it jumps to its place instead of gliding
    bool     shake_along;
    uint8_t  pad[2];                      // named, see Thing
} Camera;

// ---- the land of a side room ----
// Cells of one metre, in rows from the bottom up: cells[row * w + column]. x, y: the lower left corner of the first one. Outside of it
// nothing is. A slope goes up to the right or down to the right, by one metre in one cell or, in two halves, in two.
enum { LAND_NONE, LAND_SOLID, LAND_LOW, LAND_UP, LAND_DOWN, LAND_UP_1, LAND_UP_2, LAND_DOWN_1, LAND_DOWN_2, LAND_KINDS };     // LOW: one jumps onto it from below
#define LAND_LETTERS ".#=/\\abcd"        // the same in a scene file, one letter for each
typedef struct {
    int32_t  x, y;
    uint32_t w, h;                        // 0 = the room has no land
    uint8_t  cells[LAND_CELLS];
} Land;

typedef struct {
    uint32_t tick, next_id, count;        // frozen steps do not count as ticks
    uint32_t refused;                     // things, touches and ways that did not fit, for a message
    uint32_t touch_count, pair_count, wall_count, child_count, own_count, own_bytes, figure_count;
    uint32_t floor_count;
    uint64_t walls_hash;                  // changes whenever a wall changes
    uint64_t land_hash;                   // of the land, and part of walls_hash; 0 = there is none
    Scene    scene;
    Camera   camera;
    Land     land;
    Thing    things[MAX_THINGS];          // by rising id
    Body     bodies[MAX_THINGS];          // of the thing with the same index
    uint32_t ids[MAX_THINGS];
    Figure   figures[MAX_FIGURES];        // by rising id
    uint16_t walls[MAX_THINGS];           // indices of walls, rising
    uint16_t floors[MAX_FLOORS];          // and of the things that others stand on
    Touch    touches[MAX_TOUCHES];        // what began and ended in the last tick, in the order it happened
    struct { uint32_t a, b; } pairs[MAX_PAIRS];               // who touches whom
    struct { float x, z, reach; } wall_spots[MAX_THINGS];     // of the walls in `walls`
    struct { uint32_t to, asked, cell; uint16_t size; uint8_t point; bool flies; } ways[MAX_WAYS];   // the goals that somebody walks to, see world_way
    struct { uint32_t owner, text; uint8_t what, pad[3]; } own[MAX_OWN];   // see world_own
    char     own_text[OWN_TEXT];
} World;

// Memory for looking things up faster. Nothing in it is part of the game: a new one gives the same results, only later.
// One can serve several worlds, one after the other. The memory must be aligned to 16 bytes.
typedef struct WorldWork WorldWork;
size_t     world_work_bytes(void);
WorldWork *world_work_init(void *memory, size_t bytes);         // NULL when it is too small

// ---- things ----
void         world_init(World *w);                               // an empty room
uint32_t     world_add(World *w);                                // the id of a new thing with defaults, or 0 when the room is full
bool         world_remove(World *w, uint32_t id);                // with everything that hangs on it
uint32_t     world_next(const World *w, uint32_t id);            // the next higher id in the room, 0 = no more
// Once fade_ticks has begun to count, only 0 (whole again) and a smaller number change it: a rule may say the same in every tick.
// The next higher id of a thing that has faded, 0 = no more. world_tick counts fade_ticks down and removes nobody: whoever steps the
// world does it after every tick, because rules may want to hear of it.
uint32_t     world_faded(const World *w, uint32_t id);
uint32_t     world_index(const World *w, uint32_t id);           // its place in `things` and `bodies`, or NO_THING. Good until add, remove or load
const Thing *world_thing(const World *w, uint32_t id);           // or NULL. Good for as long as the index

// ---- properties. Thing 0 is the room itself: its properties are in SCENE_TABLE ----
// Setting refuses what the table does not allow, changes nothing then, and says why; `why` may be NULL.
// world_set also marks the property as given. Order for a new thing of a kind: world_add, world_set for what the caller
// wants, then world_set_from_kind for everything in the kind's Lua table. It only fills in what was not given, so after a
// change of the script it can be called again for every thing. Scene files hold exactly what was given.
// Setting another `clip` starts it at 0 and blends from the old one. Setting `at` moves without looking at walls; further than
// a metre it is a jump, and neither the thing nor what hangs on it touches anybody on the way. Setting `parent` can be one too.
PropValue world_get(const World *w, uint32_t id, uint32_t prop);
bool      world_set(World *w, uint32_t id, uint32_t prop, const PropValue *value, char why[WORLD_WHY]);
bool      world_set_from_kind(World *w, uint32_t id, uint32_t prop, const PropValue *value, char why[WORLD_WHY]);
bool      world_reset(World *w, uint32_t id, uint32_t prop);     // back to the default, and no longer given
bool      world_given(const World *w, uint32_t id, uint32_t prop);
bool      world_set_text(World *w, uint32_t id, const char *name, const char *text, char why[WORLD_WHY]);   // both as in a scene file

// ---- animation beyond the property `clip` ----
// Lays a clip over the figure: from the joint `from` on, or with `add` on top of all that moves already. The same one again goes on
// where it is, with the new speed, loop and length. Another one from the same joint takes its place, and blends. One that does not
// loop fades out towards its end and is gone then. When all layers are taken, the one that shows least makes room.
typedef struct {
    const char *clip, *from;              // from: "" only with add
    float       speed, length, blend;     // length: seconds, more than 0. blend: seconds, to come and to go
    float       time;                     // where it is now; less than 0 = wherever it is, a new one at its start
    bool        loop, add, again;         // again: from the start, even when it is playing
} ClipPlay;
bool world_play(World *w, uint32_t id, const ClipPlay *play, char why[WORLD_WHY]);
void world_stop(World *w, uint32_t id, const char *from);         // the layers from this joint fade out; NULL = every layer
bool world_play_again(World *w, uint32_t id);                    // `clip` of the thing from its start, blended out of where it is
bool world_mix(World *w, uint32_t id, const char *with, float share, char why[WORLD_WHY]);          // until its clip changes; share 0 ends it
bool world_aim(World *w, uint32_t id, const char *joint, float turn, float pitch, char why[WORLD_WHY]);      // one joint at a time; 0, 0 lets go of it
const Figure    *world_figure(const World *w, uint32_t id);      // or NULL: it has nothing but its clip
const ClipLayer *world_layer(const World *w, uint32_t id, const char *from);     // the newest one from this joint that was not covered, or NULL
bool world_figure_at(const World *w, uint32_t id, float alpha, Figure *out);     // for drawing: every time, share and turn between two steps
// Does a clip pass this moment in the step that comes now? True once in every round, whatever the speed, and never while it stands still.
bool clip_passes(float time, float speed, float length, bool loop, float moment);

// ---- a thing's own fields: everything in a scene file that is not in the table, like `hp = 30` ----
// The world keeps them, saves them and writes them back, and does nothing else with them. The start values of a thing's
// Lua fields come from here. nth counts from 0. Names are letters, digits and _.
typedef struct { const char *name, *value; } OwnField;
bool world_own(const World *w, uint32_t id, uint32_t nth, OwnField *out);
bool world_set_own(World *w, uint32_t id, const char *name, const char *value, char why[WORLD_WHY]);        // value NULL takes it away

// ---- scene files, PRD section 13 ----
// Remarks (#) stay with the thing they stand above or in, and sections of a newer QGE are kept at the end.
// A [thing] without an id gets the next free one.
typedef struct { uint32_t line; char message[WORLD_WHY]; } SceneError;
bool   scene_read(World *w, WorldWork *work, const char *text, size_t bytes, SceneError *error);   // a new room; false changes nothing
// The same only to look at: what stands in it, its land, properties and own fields, without bodies, until the work is used again. NULL: error
const World *scene_look(WorldWork *work, const char *text, size_t bytes, SceneError *error);
size_t scene_write(const World *w, char *out, size_t cap);                                         // bytes, no zero at the end; 0 = it does not fit

// The text of a scene file, usually written by hand, with the room that shall come of it: only the lines that say something else now
// are other ones, and everything keeps its order, its indent and its remarks. `now` may have been made from the text and changed in
// any way. The new text was read again, into `back`, before it is given out. 0: nothing that says it can be read (error->message)
// or it does not fit (no message). out may not be `text`.
size_t scene_change(const char *text, size_t bytes, const World *now, World *back, WorldWork *work, char *out, size_t cap, SceneError *error);
uint32_t scene_whole_files(const WorldWork *work);                 // how often it could not change lines and had to write the whole file anew, without the order somebody gave it

// The remarks in a thing and directly above it go along to its copy in another room. text: what `from` was made of. false: no room for them.
bool   scene_copy_remarks(const char *text, size_t bytes, const World *from, uint32_t id, World *to, uint32_t copy);

// ---- a step ----
bool world_begin(World *w);
// Speeds, sliding along walls, pushing apart, touches, clocks, the camera. A solid thing that is not fixed moves as a
// circle; a box as the largest circle inside it. Fixed things move first. They follow their velocity through everything, and
// solid ones take along whoever is in their way, however fast they are, also when a script moved them with `at`. Who has no
// room left between two walls is let through. A wall that turns only pushes out whom it covers in the end.
// A sensor notices solid things of other teams (team 0: of all), also those it flew past within the tick.
void world_tick(World *w, WorldWork *work);
bool world_move(World *w, uint32_t id, float dx, float dz);      // now, sliding along walls. False when a wall changed the way, or the thing hangs on another

// In a side room. Solid things that are not fixed fall, stand on the land and on walls, walk along slopes, and stop at walls and under
// ceilings; they do not push each other. What is `low` holds only who comes from above. Whoever stands on something that moves goes with it.
float    world_looks(const World *w, uint32_t index);             // where somebody looks there, as a turn: 90 to the right, or -90 when it is flipped, plus its own turn
bool     world_drop(World *w, uint32_t id, int32_t steps);       // nothing low holds it for so long: down through a platform
uint8_t  world_land(const World *w, float x, float y);           // LAND_... of the cell at this place of the room; y is up here
bool     world_land_frame(World *w, int32_t x, int32_t y, uint32_t wide, uint32_t high);           // which cells there are; those that stay keep what they are. False: too many
bool     world_land_put(World *w, int32_t x, int32_t y, uint32_t wide, uint32_t high, uint8_t kind);   // what lies outside of the land is left out; false: all of it did

// ---- questions. Results are ids by rising id; at most `cap` of them ----
enum { ASK_ALL, ASK_SOLID, ASK_TALL, ASK_WALLS, ASK_SIGHT };      // TALL: solid, but no low walls. SIGHT: walls that are not low
typedef struct {
    const char *kind;                     // NULL = any
    uint32_t    except;                   // not this thing and its family; 0 = nobody
    int32_t     not_team;                 // nobody of this team; 0 = any
    uint32_t    only;                     // ASK_...
} Ask;                                    // NULL instead of an Ask = everything
typedef struct { uint32_t id; float x, z, nx, nz, distance; } RayHit;   // (nx, nz) points away from what was hit; id 0 = the land

uint32_t world_all(const World *w, const Ask *ask, uint32_t *out, uint32_t cap);
uint32_t world_nearest(const World *w, float x, float z, float within, const Ask *ask);      // by the middle of things; 0 = nobody
uint32_t world_circle(const World *w, float x, float z, float radius, const Ask *ask, uint32_t *out, uint32_t cap);   // whose shape touches it
// A slice of that circle, `width` degrees wide, around the direction `turn`: the swing of a sword.
uint32_t world_arc(const World *w, float x, float z, float radius, float turn, float width, const Ask *ask, uint32_t *out, uint32_t cap);
bool     world_ray(const World *w, float x, float z, float to_x, float to_z, float radius, const Ask *ask, RayHit *hit);   // the first on the way; radius 0 = a line
bool     world_sees(const World *w, float x, float z, float to_x, float to_z);               // no wall in between, low ones do not count

// The way for `id` to `to` around walls, for its size. dx, dz: the direction to walk now, one long. Straight on when nothing
// is in between. No way: found is false, dx and dz are 0. A door must be 15 cm wider than who walks through it. Ways around
// walls exist up to 64 m from the middle of the room, within the 4,096 square metres nearest to the goal.
// The world remembers MAX_WAYS goals; a goal is a target, a size (in steps of 5 cm of radius) and whether it flies. One more
// is refused until one of them was not asked for in a quarter of a second. Around walls, everybody follows where the target
// was at most MAX_WAYS ticks ago, so that a crowd of many sizes costs one new field per tick and not all at once.
typedef struct { bool found; float dx, dz, distance; } Way;
Way world_way(World *w, WorldWork *work, uint32_t id, uint32_t to);

float world_turn_to(float dx, float dz);                         // the turn that looks in this direction, -180 to 180
void  world_direction(float turn, float *dx, float *dz);         // one long; exact for quarter turns

// ---- feeling ----
void world_follow(World *w, uint32_t id);                        // 0 = whom the scene names
void world_shake(World *w, float metres, int32_t ticks);         // dies out; a weaker one does not end a stronger one
void world_shake_along(World *w, float metres, int32_t ticks, float turn);        // the same, but first this way and then back and forth on this line
float world_shaking(const World *w);                             // metres, of the blow that is felt just now, for the motors of a gamepad
void world_freeze(World *w, int32_t ticks);                      // hit stop: the next steps are frozen. Keep the player's presses for later
void world_flash(World *w, uint32_t color, int32_t ticks);       // over the whole picture, dies out
// Slow time: for so many steps a second has 60 x factor of them, 0.1 to 1, and in the last quarter it gets faster again. A new one takes
// the place of the last, 1 ends it. The steps themselves do not change, and frozen ones count. Whoever calls them by a clock asks world_pace.
void     world_slow(World *w, float factor, int32_t ticks);
uint32_t world_pace(const World *w);                             // how fast time runs until the next step, in thousandths: 1 to 1000

// ---- for drawing ----
// alpha: the way from the last step to the next one, 0 to 1. 1 is exactly where things are, for the editor.
typedef struct {
    float at[3], turn, pitch, roll, scale[3], shown;     // shown: how much of it a fading thing still has, 1 = all
    float clip_time, mark_radius, mark_fill;             // clip_time may be a little below 0 while a clip begins again: count back from its end
    bool  hidden;
} Place;                                                 // flat: what hangs on something that leans is moved by room_place in src/session
typedef struct {
    float    at[3], right, up;            // look at this point, then move the picture by right and up metres (shake)
    float    push[2];                     // and by x and z metres in the room (shake with a direction)
    float    distance, pitch, turn, angle;   // angle: height of the picture in degrees. pitch: 90 looks straight down
    bool     flat;                        // no perspective: the picture is as high as `angle` shows at `distance`
    uint32_t flash;                       // 0xRRGGBBAA over everything
} WorldView;
uint32_t  world_followed(const World *w);  // whom the camera goes with: an id, 0 = nobody
Place     world_place(const World *w, uint32_t index, float alpha);
// How high the ground is here: 0, or the highest floor above this point, also when that is below 0. Rules know nothing of it, for
// the y of everybody who may move counts from the ground he is on; world_place, the camera and the picture add it. Who that is: whatever
// has a kind or a clip, or is solid or a sensor, and is not fixed. Everything else is scenery, and its y counts from 0. A step of a stair is a slope for whoever
// walks over it, and only `steps` shows it, for feet: with the edges a little round, so that no foot jumps. slope: how much higher it is
// a metre further along x and along z; may be NULL.
float     world_floor(const World *w, float x, float z, bool steps, float slope[2]);
WorldView world_view(const World *w, float alpha);
int32_t   thing_frame(const Thing *t, float turn, float camera_turn);   // the picture in its sheet, from 0, left to right, then down; turn: from its Place

// ---- saving: for SimRules, between two steps ----
size_t   world_save(const World *w, void *dst, size_t cap);      // 0 when it does not fit; WORLD_SAVE_BYTES always do
bool     world_load(World *w, WorldWork *work, const void *src, size_t len);   // any bytes are safe input; false changes nothing. Saves of other versions, too: properties go by name
uint32_t world_sections(const World *w, SimSection out[2]);
#endif
