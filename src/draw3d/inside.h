// Private to src/draw3d: small maths, and what models.c, list.c and draw3d.c know of each other.
#ifndef QGE_DRAW3D_INSIDE_H
#define QGE_DRAW3D_INSIDE_H
#include "draw3d/draw3d.h"
#include "assets/model_blob.h"
#include "base/base.h"
#include <math.h>

static inline float dot3(const float a[3], const float b[3]) { return a[0] * b[0] + a[1] * b[1] + a[2] * b[2]; }
static inline void cross3(const float a[3], const float b[3], float out[3]) {
    const float x = a[1] * b[2] - a[2] * b[1], y = a[2] * b[0] - a[0] * b[2], z = a[0] * b[1] - a[1] * b[0];
    out[0] = x, out[1] = y, out[2] = z;
}
static inline float unit3(float v[3]) {             // returns the length it had; a zero vector becomes "up"
    const float n = sqrtf(dot3(v, v));
    if (!(n > 1e-12f)) { v[0] = 0, v[1] = 1, v[2] = 0; return 0; }
    v[0] /= n, v[1] /= n, v[2] /= n;
    return n;
}
static inline float min3f(float a, float b) { return a < b ? a : b; }
static inline float max3f(float a, float b) { return a > b ? a : b; }
static inline float clamp3f(float v, float low, float high) { return v < low ? low : v > high ? high : v; }

enum { MOST_LIGHT_3D = 64 };                         // as in shaders/held.hlsli
bool sane3d(const float *v, size_t n);              // models.c: numbers, and small enough that their squares are numbers too

// ---- models.c: the pools ----
typedef struct { uint32_t first, count; } Range3D;
typedef struct {
    bool        used;
    uint16_t    version;                            // goes up when the content is replaced
    uint16_t    generation;
    Range3D     vertices, indices, bytes;           // in the pools
    uint32_t    part_count, joint_count, clip_count;
    uint32_t    joints, clips;                      // offsets in the byte pool; poses of the clips are offsets there too
    float       low[3], high[3];
    float       middle[JOINTS_3D][3], reach[JOINTS_3D];    // a ball around the corners that hang on each joint, at rest; reach -1 = none
    float       any_reach;                          // draw3d_model_reach
    uint32_t    foot_count;
    struct { int16_t hip, knee, foot; float end[3]; } feet[FEET_3D];       // joints; foot -1 = the shin ends at `end`, in its own space
    ModelPart   parts[MODEL_MAX_PARTS];             // .image is a slot of the image pool, or -1
} Model;
typedef struct {
    bool     used, owned;                           // owned: belongs to a model
    uint16_t generation;
    uint32_t w, h, flags;
    uint32_t users, key[2];                         // so many models show it: those with the same key and size share one. 0 0 = nobody shares it
} Image;

const Model  *model_find(Handle h);                 // NULL when stale
const Model  *model_at(uint32_t slot);
uint32_t      model_slot(Handle h);
const Image  *image_find(Handle h);
uint32_t      image_slot(Handle h);
GpuTexture    image_texture(int32_t slot);          // -1 = white
bool          image_nearest(int32_t slot);
void          image_texels(uint32_t slot, float size[2]);
GpuBuffer     model_vertices(void), model_indices(void);
const ModelVertex *model_vertex_data(const Model *m);
const uint32_t    *model_index_data(const Model *m);
const ModelJoint  *model_joint_data(const Model *m);
const ModelClip   *model_clip(const Model *m, uint32_t clip);          // NULL after the last one
const ModelPose   *model_clip_poses(const ModelClip *c);               // [frames][joints]
bool          models_init(Arena *a, const Sizes3D *s);
const char   *model_check(const void *blob, size_t bytes);          // what is wrong with it, or NULL

// ---- shapes.c ----
enum { SHAPE_VERTICES = 2048, SHAPE_INDICES = 8192 };
typedef struct { ModelVertex v[SHAPE_VERTICES]; uint32_t i[SHAPE_INDICES]; uint32_t vn, in; } Shape3D;
void shape_make(Shape3D *s, uint32_t kind);         // MODEL_BOX and so on

// ---- pose.c ----
void pose_matrices(const Model *m, const Pose3D *pose, Place3D world[JOINTS_3D]);     // joint to model
void pose_skin(const Model *m, const Pose3D *pose, Place3D *skin);                    // rest place of a vertex to posed place

// ---- list.c and draw3d.c ----
typedef struct { float at[3], half[3][3]; } Box3D;   // in the world: its middle, and the ways from there to three of its sides
typedef struct {                                    // struct Item in shaders/world.hlsli
    float    row[3][4];                             // models: the place. Sprites: the right and up edge with its size, and the foot or centre
    float    tint[4];                               // linear, A = how solid
    float    flash[4];
    float    part[4];                               // sprites
    uint32_t joints, flags;                         // joints: index of the first skin matrix + 1, 0 = none
    float    glow, baked;                           // baked: how much of the light baked into it shines
} GpuItem;
_Static_assert(sizeof(GpuItem) == 112, "GpuItem");
struct Item3D {
    GpuItem  gpu;
    Handle   handle;                                // of the model or the image
    uint32_t id;
    uint16_t version;
    bool     sprite, see_through;                   // see_through: drawn after everything solid, from far to near
    Box3D    box;                                   // everything of it is in there, its shadow's own shape too
};
typedef struct { float at[3], size, tail[3], glow; uint32_t color; float cover, turn; Handle image; float part[4]; } GpuSpark;      // the shader does not read `image`
bool seen_spark(const Seen3D *s, const GpuSpark *k);         // seen.c
typedef struct { float at[3], back, to[3], back_to, at2[3], glow, to2[3], cover; uint32_t color, blade, pad[2]; } GpuBand;       // one piece of a band. back: how far towards its end, 0 to 1, here and at the older side
_Static_assert(sizeof(GpuBand) == 80, "as in band.hlsl");
bool seen_band(const Seen3D *s, const GpuBand *k);           // seen.c
typedef struct { float at[3], radius, to[3], width; float turn, open, fill, glow; uint32_t color, kind; float slope[2]; } GpuMark;
typedef struct { float from[3], width, to[3]; uint32_t color; } GpuLine;             // width below 0: on top of everything
_Static_assert(sizeof(GpuSpark) == 64 && sizeof(GpuMark) == 64 && sizeof(GpuLine) == 32, "as in the shaders");

typedef struct { float eye[3], right[3], up[3], forward[3]; float tan_half; } Axes3D;     // tan_half 0 = flat
Axes3D camera_axes(const Camera3D *c);
void   sun_numbers(const Camera3D *c, float aspect, const Look3D *look, float rows[3][4], float *texel);      // draw3d.c: world to the shadow map's u, v and depth
enum { SEEN_ITSELF = 1, SEEN_SHADOW = 2 };           // seen.c
void     seen_make(Seen3D *s, const Camera3D *c, float aspect, const Look3D *look);
uint32_t seen_box(const Seen3D *s, const Box3D *b);
enum { TILES_ACROSS = 32, TILES_DOWN = 18, TILES_3D = TILES_ACROSS * TILES_DOWN };      // as in shaders/world.hlsli
typedef struct { uint32_t key, index; } SortKey;
SortKey *sort3d(SortKey **keys, SortKey **tmp, uint32_t n);          // draw3d.c: equal keys keep their order. The two change places
uint32_t content3d(void);                            // models.c: another number whenever a model or image has come, gone or changed

// ---- land.c ----
enum { LAND_FIELD = 2048 };                          // texels to a side of the picture of distances, as in shaders/land.hlsl
#define PLATFORM_3D 0.28f                            // metres that a platform is thick
size_t land3d_arena(void);
size_t land3d_gpu(void);
bool   land3d_init(Arena *a);
const uint8_t *land3d_field(const Land3D *l, uint32_t *fine);       // fine: texels for a metre
void   land3d_upload(const List3D *l, uint32_t view);
void   land3d_draw(const Land3D *land, uint32_t view, GpuBuffer views, const GpuTexture maps[3]);        // maps: the shadows of the sun and of the lamps, the pictures of lamps

// ---- lamps.c ----
enum { LAMP_SIDE_3D = 512, LAMP_ACROSS_3D = 8, LAMP_DOWN_3D = 6, LAMP_PLACES_3D = LAMP_ACROSS_3D * LAMP_DOWN_3D, LAMP_PICTURES_3D = 8 };      // as in shaders/world.hlsli
typedef struct {                                    // struct Lamp in shaders/world.hlsli
    float    at[3], reach, light[3], dark, way[3], open, right[3], soft, up[3], tan;
    uint8_t  place[8];
    uint32_t picture;
    float    near;
} GpuLamp;
_Static_assert((int)LAMP_PLACES_3D == (int)LAMP_SHADOWS_3D, "a place for each");
_Static_assert(sizeof(GpuLamp) == 96, "GpuLamp");
typedef struct { uint32_t place, first_run, run_count; bool draw; float clip[4][4], lamp[4]; } LampSide;      // a square of the map that has to be drawn
typedef struct { uint32_t slot, first, count; bool sprite; } LampRun;
typedef struct { uint32_t place, slot; } LampPicture;
size_t lamps_arena(void);
size_t lamps_gpu(void);
bool   lamps_init(Arena *a);
void   lamps_frame(void);
void   lamps_want(const List3D *l, uint8_t wanted[ITEMS_3D]);
void   lamps_make(const List3D *l, uint32_t view, const Seen3D *frame, bool whole, const uint32_t where[ITEMS_3D], GpuLamp out[LAMPS_3D], Seen3DCount *count);
void   lamps_drawn(uint32_t view);
void   lamp_ball(const Lamp3D *l, float at[3], float *radius);
GpuBuffer          lamps_which(void);
const LampSide    *lamps_sides(uint32_t view, uint32_t *count);
const LampPicture *lamps_pictures(uint32_t view, uint32_t *count);
const LampRun     *lamps_runs(uint32_t view);
void     lamp_tiles(const List3D *l, float aspect, bool whole, uint32_t tiles[TILES_3D]);   // whole: every lamp everywhere
float    stretch3(const Place3D *p);                 // list.c: the most that it makes anything longer, rounded up
bool   model_hit(const List3D *l, const Item3D *item, const float from[3], const float way[3], bool use_box, float *distance, float normal[3]);   // use_box false: the slow reference
void   sprite_edges(const Axes3D *a, const Sprite3D *s, float right[3], float up[3]);     // standing: see list.c
#endif
