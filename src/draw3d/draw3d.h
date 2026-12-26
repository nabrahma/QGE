// The third dimension: models, standing sprites, light, fog and sparks as one picture. The game and the editor use the same calls.
//
//   loading     draw3d_init, then draw3d_model and draw3d_image for every file
//   each frame  list3d_clear(l); l->camera = ...; l->look = ...; add3d_model(l, ...); add3d_lamp(l, ...); ...
//               gpu_begin(...);
//               draw3d_upload(&(View3D){.list = l, .target = t, .w = w, .h = h}, 1);     // with the other uploads, before the first pass
//               draw3d_draw(0);                                                          // opens and closes its own passes
//               gpu_pass_begin(&(GpuPass){.color = t, .keep = true}); ... documents and interface on top ...
//
// Space   x is right, y is up, z comes towards a viewer whose camera has turn 0. One unit is a metre. Angles are radians.
//         A thing with turn 0 looks along +z, with a quarter turn along +x.
// Colour  uint32_t is a colour as a person picks it, as in draw2d.h: sRGB, R in the low byte, A in the high one.
//         float[3] is light: linear, and it may be brighter than 1. light3d() makes one from a colour.
// Zero    A field that is left out is 0 and means "nothing special": no fade, no flash, the colours as they are. Three things have to
//         be said: a place (place3d; one of only zeros is refused), a size, and the numbers of Look3D, where 0 is really none, so
//         that a picture can fade to black. Begin with look3d_default().
// Limits  What does not fit is left out and counted in List3D.refused. So is what holds a number that is none, or beyond a million.
//         Light ends at 64 times white.
#ifndef QGE_DRAW3D_H
#define QGE_DRAW3D_H
#include "base/base.h"
#include "gpu/gpu.h"

enum {
    ITEMS_3D = 1024,                // models and sprites of one list together
    LAMP_SHADOWS_3D = 48,           // sides of lamps with shadows: a lamp that shines all around has six, a spotlight one
    BANDS_3D = 2048,                // pieces of all bands of one list: a band of n points has n - 1
    LAMPS_3D = 32, SPARKS_3D = 4096, MARKS_3D = 256, LINES_3D = 8192,
    JOINTS_3D = 64,                 // of one figure
    LIST_JOINTS_3D = 16384,         // of all figures of one list: 256 with 64 joints
    MODELS_3D = 512, IMAGES_3D = 1024,      // loaded at once; the images of models count too, those with the same content once
    IMAGE_SIDE_3D = 4096,
    VIEWS_3D = 2,                   // pictures in one frame: the scene, and a small preview
};

// ---- places ----
typedef struct { float m[12]; } Place3D;        // three rows of four: x' = m0 x + m1 y + m2 z + m3, y' = m4 x + ...
Place3D place3d(const float at[3], float turn, const float size[3]);     // size NULL = 1 1 1; its parts are positive
Place3D place3d_mul(const Place3D *outer, const Place3D *inner);         // first inner, then outer
void    place3d_point(const Place3D *p, const float in[3], float out[3]);
void    light3d(uint32_t color, float strength, float out[3]);           // a colour as light, times strength

// ---- the camera ----
typedef struct {
    float at[3];                    // what it looks at
    float distance;                 // the eye is this far from there; 0 = it stands there, for flying around
    float turn;                     // 0 looks along -z. A positive one moves the eye around `at` towards +x
    float tilt;                     // downwards: 0 = level, a quarter turn = straight down
    float angle;                    // how much it sees from the bottom of the picture to the top. 0 = flat, without perspective, for 2D games
    float height;                   // flat only: metres from the bottom of the picture to the top
} Camera3D;
// Pixels go from the upper left corner, w x h is the size of the picture. `way` has length 1.
void camera3d_ray(const Camera3D *c, float px, float py, float w, float h, float from[3], float way[3]);
bool camera3d_pixel(const Camera3D *c, const float at[3], float w, float h, float *px, float *py);     // false: behind the eye

// ---- light and mood ----
typedef struct {
    float sun_way[3];               // where the sun's light goes, of any length
    float sun[3];                   // 0 0 0 = no sun, and no shadow is drawn
    float sky[3], ground[3];        // light without direction, from above and from below: the colour of every shadow
    float edge;                     // 0 to 1: how suddenly light ends on something round. 0 is soft, 1 is nearly a drawn line
    float rim;                      // how bright sky and sun shine along the edge of figures (FIGURE_3D); 0 = off, 1 = clearly visible
    float fog[3];                   // also the background, where nothing is
    float fog_from, fog_to;         // metres from the eye: where fog begins, where it hides everything; fog_to 0 = no fog
    float bloom;                    // 0 to 1: how much of the picture is its own glow; 0 = off, 0.05 is normal
    float exposure;                 // all light times this
    float vignette;                 // 0 to 1: how dark the corners get; 0 = off
    float fog_thin;                 // 0 to 1: how much still shows through the thickest fog. 0 = nothing, as said above
    float behind[3];                // what shows through thin fog where nothing is. Without fog_thin nobody sees it
    float contact;                  // 0 to 1: how dark it gets where solid things touch, in corners and on the ground beside them; 0 = off
    float more_color, more_contrast;     // -1 to 1, of the finished picture: -1 takes all of it, 0 = as it is, 1 = twice as much
    float dark_off[3], bright_off[3];    // 0 to 1, as on the screen: how much red, green and blue its dark and its bright parts lose; 0 = nothing
    float ink, ink_room;            // 0 to 1: dark lines around solid figures, and around everything else, as if drawn with a pen; 0 = none
} Look3D;
Look3D look3d_default(void);        // a warm afternoon; change what you need

typedef struct {
    float at[3];
    float reach;                    // metres: there it ends, smoothly
    float light[3];                 // right at the lamp; a metre away it is half of that
    // Shadows. Eight lamps that shine all around have room for theirs, or 48 spotlights, or a mix: one of the first is worth six of the
    // others. Lamps that come after those shine without.
    float shadow;                   // 0 to 1: how dark they are; 0 = it throws none
    float gap;                      // metres around the lamp where nothing throws one, so that a flame may stand in its bowl
    uint32_t own;                   // nor does what has this id: the lantern itself. 0 = everything does
    bool in_baked;                  // light that was baked in Blender has this lamp in it already: there it only throws shadows of what moves
    // A spotlight
    float angle;                    // how wide it opens, 0.02 to 2.6; 0 = no spotlight, it shines all around
    float way[3];                   // where it shines, of any length; zeros = down
    float soft;                     // 0 to 1: how much of it is a soft edge
    Handle picture;                 // what it throws, as a slide does: a window, leaves, a sign. As wide as `angle`, dark outside. 0 = plain light. 8 different ones fit
    float right[3];                 // the right side of the picture; zeros = level
} Lamp3D;

// ---- models and images ----
// Shapes that need no file. One metre in size, standing on the ground at 0 0 0, white. A plane lies on the ground and is seen from
// above; a wedge is high at the back and falls towards +z.
enum { MODEL_BOX = 1, MODEL_SPHERE, MODEL_CYLINDER, MODEL_CONE, MODEL_CAPSULE, MODEL_PLANE, MODEL_WEDGE, MODEL_SHAPES = MODEL_WEDGE };
enum { IMAGE_NEAREST = 1,           // draw3d_image: keep the texels square, for pixel art
       IMAGE_PACKED = 2 };          // what comes is not RGBA8 but packed_bytes of BC7 (base/base.h)

typedef struct {                    // how much memory the pools take; the arena holds the parts that are also needed on the CPU
    uint32_t vertices, indices;     // of all models together: 36 and 4 bytes each, on the GPU and in the arena
    size_t   clip_bytes;            // skeletons and clips, arena only
    size_t   image_bytes;           // all images with their smaller levels, GPU only
    uint32_t w, h;                  // the largest picture, scale included; draw3d_resize changes it later
} Sizes3D;
Sizes3D     sizes3d_default(void);
size_t      sizes3d_arena(const Sizes3D *s);            // what draw3d_init takes from the arena
size_t      sizes3d_gpu(const Sizes3D *s);              // and from the GPU, about
bool        draw3d_init(Arena *a, const Sizes3D *s);    // load time, after gpu_init; false: gpu_error or draw3d_error says why
bool        draw3d_resize(uint32_t w, uint32_t h);      // between frames. False: no memory, the size stays or gets smaller, and pictures coarser
const char *draw3d_error(void);                         // why the last model or image was refused; "" when it was not

// Load them while loading or between frames. A handle is never 0 and stays valid when its content is replaced. 0 = refused.
// `blob` is a ModelBlob (src/assets/model_blob.h) at an address that is a multiple of 4. Every number in it is checked, nothing of it is kept.
Handle draw3d_model(const void *blob, size_t bytes);
bool   draw3d_model_replace(Handle model, const void *blob, size_t bytes);       // false: the old one stays
Handle draw3d_image(const uint8_t *rgba, uint32_t w, uint32_t h, uint32_t flags);        // sRGB, not premultiplied, as in ImageBlob; or see IMAGE_PACKED
bool   draw3d_image_replace(Handle image, const uint8_t *rgba, uint32_t w, uint32_t h, uint32_t flags);
void   draw3d_square(bool on);      // as if every image had IMAGE_NEAREST, also those of models. Off after draw3d_init and draw3d_forget
void   draw3d_forget(void);         // all loaded models and images, when another project is opened. The shapes stay

typedef struct {
    float    low[3], high[3];       // the box around it at rest
    uint32_t joints, clips, triangles, parts;
} Model3DInfo;
bool        draw3d_model_info(Handle model, Model3DInfo *out);
float       draw3d_model_reach(Handle model);      // from its origin to the farthest that any of its clips, or a mix of them, takes a corner
bool        draw3d_image_size(Handle image, uint32_t *w, uint32_t *h);
const char *draw3d_clip_name(Handle model, uint32_t clip);          // NULL after the last one: this lists them
const char *draw3d_joint_name(Handle model, uint32_t joint);
int32_t     draw3d_clip(Handle model, const char *name);            // -1 = there is none
int32_t     draw3d_joint(Handle model, const char *name);
float       draw3d_clip_seconds(Handle model, int32_t clip);

typedef struct { uint32_t models, images, vertices, indices, refused; size_t clip_bytes, image_bytes; } Use3D;
Use3D       draw3d_use(void);       // of the pools now; refused counts models and images since draw3d_init

// ---- poses ----
// A figure moves by sampling a clip, blending in another one, and giving the result to add3d_model.
typedef struct { float position[3], rotation[4], scale; } Joint3D;       // relative to the parent; quaternion x y z w
typedef struct { uint32_t count; Joint3D joints[JOINTS_3D]; } Pose3D;
bool pose3d_sample(Handle model, int32_t clip, float seconds, bool loop, Pose3D *out);  // no such clip: at rest, and false
void pose3d_blend(Pose3D *pose, const Pose3D *other, float part);        // part 0 leaves `pose` as it is, 1 makes it `other`
// The same, only for this joint and all that hang on it: the arms strike while the legs run on. A joint below 0 = the whole figure.
// While both go on moving, take this one, for a joint never changes the way it turns; pose3d_blend takes the shorter way each time.
void pose3d_over(Handle model, Pose3D *pose, const Pose3D *other, int32_t from, float part);
// Turns and moves the joints further, by what lies between two moments of a clip: a flinch on top of whatever the figure does.
void pose3d_add(Handle model, Pose3D *pose, const Pose3D *moment, const Pose3D *calm, int32_t from, float part);
void pose3d_shift(Handle model, Pose3D *pose, const float by[3]);           // all of the figure, inside its model
// Turns a joint further around the upright axis of the figure and then lets it look down by `pitch`, whatever its bones point to. Radians.
void pose3d_aim(Handle model, Pose3D *pose, int32_t joint, float turn, float pitch);
// Legs that reach the ground. While a model is loaded its legs are found by the names of their joints: whatever ends in a joint called
// foot, paw or hoof, or in a shin or calf without one; the ones for tools (ik, pole, roll) are left alone. 0: it has none.
enum { FEET_3D = 8 };
uint32_t pose3d_feet(Handle model, const Pose3D *pose, float at[FEET_3D][3]);          // where the ankles are, in the model
// Bends knee and hip so that this ankle comes to `to`, or as near as the leg is long. The knee stays in the plane it is in, and the foot
// keeps the way it points, turned further by `tilt`, a quaternion in the space of the model; NULL = not turned.
void     pose3d_step(Handle model, Pose3D *pose, uint32_t foot, const float to[3], const float tilt[4]);
// The place of a joint inside the model. For a sword in a hand: sword.place = place3d_mul(&figure.place, &hand).
bool pose3d_joint(Handle model, const Pose3D *pose, int32_t joint, Place3D *out);

// ---- one frame ----
enum {                              // flags of models and sprites
    FIGURE_3D = 1,                  // gets the rim light, so that it stands out from the ground: people, enemies, things to pick up
    UNLIT_3D = 2,                   // shines with its own colours: magic, signs, painted light in a 2D game
    NO_SHADOW_3D = 4,               // throws none
    LYING_3D = 8,                   // sprites: flat on the ground, the top of the image towards -z. Else it stands and faces the camera
    MIRROR_3D = 16,                 // sprites: left and right swapped
    FLAT_3D = 64,                   // sprites: light falls on them as on a sheet of paper. Else as on something round, with a bright and a dark side
    SHINE_3D = 32,                  // sprites: only add light to what is behind them, as fire does; no light and no shadow of others
};
typedef struct {
    Handle        model;
    Place3D       place;
    uint32_t      tint;             // multiplies its colours; 0 = as they are
    uint32_t      flash;            // covers it with this colour; A = how much of it. 0xFFFFFFFF is the white of a hit
    float         fade;             // 0 = solid, 1 = gone
    float         glow;             // light of its own, whatever the lamps do: colour x (light + glow). 0 = none; above 1 it blooms
    float         baked_off;        // 0 to 1: how much of the light that was baked into it in Blender is switched off
    const Pose3D *pose;             // read by add3d_model, not kept; NULL = as it was modelled
    uint32_t      flags;
    uint32_t      id;               // yours, for list3d_hit
} Model3D;
typedef struct {
    Handle   image;
    float    at[3];                 // standing: the middle of the lower edge. Lying: the centre
    float    width, height;         // metres. Standing, it keeps these proportions on the screen, whatever the camera's tilt
    float    part[4];               // u0 v0 u1 v1 inside the image, 0 to 1; all 0 = the whole image. sheet3d() for a frame of a sheet
    float    turn;                  // lying: as a model. Standing: leaning to the right on the screen
    uint32_t tint, flash;
    float    fade;
    float    glow;                  // as in Model3D
    uint32_t flags, id;
} Sprite3D;
void sheet3d(float part[4], uint32_t columns, uint32_t rows, uint32_t frame);    // frames count from the upper left, row by row

typedef struct {
    float    at[3], size;           // its middle, metres across
    float    tail[3];               // drawn out from `at` to at + tail, for sparks that fly; 0 0 0 = round
    uint32_t color;                 // A = how much of it
    float    glow;                  // times this; above 1 it shines. 0 counts as 1
    float    cover;                 // 0 = only adds light, as fire; 1 = hides what is behind, as smoke
    Handle   image;                 // drawn instead of a round spot, for painted fire, smoke and splinters; then `tail` counts for nothing. 0 = none
    float    part[4], turn;         // of the image, as in Sprite3D; radians on the screen
} Spark3D;

// What something fast leaves behind in the air: the swing of a blade, the path of a shot. It thins out towards its end.
typedef struct {
    const float (*at)[3];           // its points, where it is now first; read by add3d_band, not kept
    const float (*to)[3];           // the other edge at the same moments, such as the tip of a blade: brightest there. NULL = a band that faces the camera, brightest in the middle
    uint32_t count;                 // of points, 2 or more
    float    width;                 // metres, without `to`
    uint32_t color;                 // A = how much of it
    float    glow, cover;           // as in Spark3D
} Band3D;

typedef enum { MARK_DISC, MARK_RING, MARK_ARC, MARK_LINE, MARK_SPOT } MarkKind3D;
typedef struct {                    // on the ground, under everything that stands: warnings, areas, what is selected
    MarkKind3D kind;                // a spot is soft and has no edge: a dark one under a figure sets it on the ground, also at night
    float      at[3];               // the centre; of a line the start
    float      radius;              // of a line half its width
    float      width;               // of the bright line along the edge; a ring is only that line
    float      turn, open;          // arc: the way its middle points, and how wide it opens
    float      to[3];               // line: the end
    float      fill;                // 0 to 1: how much is filled, from the centre or start outwards: a warning that runs out
    uint32_t   color;
    float      glow;                // as in Spark3D
    float      slope[2];            // how much higher the ground is a metre further along x and along z. It lies on a ramp then
    bool       upright;             // it stands on the wall of a side room: turn 0 is down, a quarter turn is right
} Mark3D;

// The ground of a room that is seen from the side: cells of one metre, on the plane z = at[2], with rounded corners and a border of any
// kind. One for each list, and it is drawn between what is behind that plane and what is in front of it.
enum { LAND_NONE_3D, LAND_SOLID_3D, LAND_LOW_3D, LAND_UP_3D, LAND_DOWN_3D, LAND_UP_1_3D, LAND_UP_2_3D, LAND_DOWN_1_3D, LAND_DOWN_2_3D, LAND_KINDS_3D };       // as in src/world/world.h
typedef struct {
    const uint8_t *cells;           // rows from the bottom up, w in each. They are read in draw3d_upload, so they have to stay until then
    uint32_t w, h;                  // at most 2048 to a side, and a million together
    uint64_t mark;                  // another number whenever a cell has changed
    float    at[3];                 // its lower left corner
    uint32_t color, deep;           // along its border, and deep inside; A of `deep` = how much of that
    float    round, rough;          // metres: how round corners are, how uneven the border is
    float    light;                 // of the bright line where light from above meets it
    Handle   edge, fill;            // images: one in three rows that runs along floors, walls (painted lying down) and ceilings, and one that fills it. 0 = none
    float    edge_size, fill_size;  // metres: how high one of those rows is, how wide the filling is
} Land3D;

typedef struct Item3D Item3D;       // private to src/draw3d, as everything below that is called private
typedef struct { float plane[5][4], sun_way[3]; uint32_t planes; bool shadows; } Seen3D;      // private: the sides of what is seen; none = nothing is known
typedef struct {
    Camera3D  camera;               // set both after list3d_clear
    Look3D    look;
    uint32_t  item_count, lamp_count, spark_count, band_count, mark_count, line_count, joint_count;
    uint32_t  refused;              // what did not fit, or named a model or image that does not exist (PRD R4)
    Lamp3D    lamps[LAMPS_3D];
    Land3D    land;
    Item3D   *items;                // private, from here on
    Place3D  *joints;
    void     *sparks, *marks, *lines, *bands;
    Seen3D    seen;
} List3D;

bool list3d_init(List3D *l, Arena *a);                  // about 1.5 MB
void list3d_clear(List3D *l);                           // empties it; camera and look stay
// What neither shows nor throws a shadow into the picture is never drawn, whoever adds it. Asking first saves the work of finding out how
// a figure stands. Call list3d_frame when camera and look are set, with the width of the picture through its height, and again
// when they change. Without it, or with 0, everything counts as seen.
void list3d_frame(List3D *l, float aspect);
bool list3d_sees(const List3D *l, const float at[3], float reach);      // a ball, or its shadow
// All of these return false when the thing was refused.
bool add3d_model(List3D *l, const Model3D *m);
bool add3d_sprite(List3D *l, const Sprite3D *s);
bool add3d_spark(List3D *l, const Spark3D *s);
bool add3d_band(List3D *l, const Band3D *b);
bool add3d_mark(List3D *l, const Mark3D *m);
bool add3d_lamp(List3D *l, const Lamp3D *lamp);
bool set3d_land(List3D *l, const Land3D *land);         // NULL = none
// A line of `width` pixels in exactly this colour: neither light nor fog changes it. on_top: nothing hides it, for the editor's handles.
bool add3d_line(List3D *l, const float from[3], const float to[3], uint32_t color, float width, bool on_top);

typedef struct { uint32_t id; float distance, at[3], normal[3]; bool sprite; } Hit3D;
// The first model or sprite along a ray, for clicking on things. Models by their triangles as posed, sprites by their rectangle.
bool list3d_hit(const List3D *l, const float from[3], const float way[3], Hit3D *out);      // the ray of camera3d_ray

typedef struct {
    const List3D *list;
    GpuTexture    target;           // RGBA8; id 0 = the window. Its upper left w x h pixels are filled, the rest becomes black
    uint32_t      w, h;
    float         scale;            // pixels of the world per pixel of the target: 0.5 is fast and soft, 2 is slow and smooth. 0 counts as 1
    bool          stairs;           // leave edges as they are. For pixel art; everything else looks better smoothed
    bool          whole;            // draw also what cannot be seen, and ask every lamp for every pixel: slower, and the same picture. For tests
} View3D;
void draw3d_upload(const View3D *views, uint32_t count);        // after gpu_begin, before the first pass
void draw3d_draw(uint32_t view);                                // outside of a pass
typedef struct {
    uint32_t items, seen, shadows, sparks, sparks_seen;
    float    lamps;                                             // how many a pixel asks, on average
    uint32_t lamp_sides, lamp_sides_drawn;                      // squares of lamp shadows in use, and those that had to be drawn again
    uint32_t left_out;                                          // lamps without the shadow or picture they should have, and things missing in one
} Seen3DCount;
Seen3DCount draw3d_seen(uint32_t view);                         // of the last draw3d_upload: models and sprites, and how many of them are drawn
#endif
