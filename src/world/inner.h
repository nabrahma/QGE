// Private to src/world: what its files share.
#ifndef QGE_WORLD_INNER_H
#define QGE_WORLD_INNER_H
#include "world/world.h"

#define TICK (1.0f / 60)
#define SKIN 0.001f                       // things stop this far from a wall, so that rounding never puts them inside

enum { OWN_REMARK_ABOVE, OWN_REMARK, OWN_FIELD, OWN_SECTION };     // World.own[].what, in the order of the file

static inline float absf(float v) { return v < 0 ? -v : v; }
static inline float clampf(float v, float low, float high) { return v < low ? low : v > high ? high : v; }

// ---- messages. Lists of texts end with NULL ----
bool refuse(char why[WORLD_WHY], ...);                             // always false; cut off when too long

// ---- props.c ----
const Thing *thing_default(void);
const Scene *scene_default(void);
bool      text_ok(const char *text, size_t bytes);                         // UTF-8 without control characters
bool      line_ok(const char *text, size_t bytes);                         // the same with tabs, for remarks and own fields
bool      name_ok(const char *text, size_t bytes);                         // letters, digits, _

// ---- world.c ----
void     refresh(World *w, uint32_t index);                        // the body of a thing that changed, and of its children
void     refresh_all(World *w);                                    // after things came from outside; nothing moved
void     refresh_children(World *w);                               // after things moved
void     body_moved(World *w, uint32_t index);                     // `at` of a thing without parent is new, nothing else
void     body_faded(World *w, uint32_t index);                     // its fade_ticks counted down, nothing else. Its children need refresh_children
const char *parents_wrong(const World *w, uint32_t index);         // NULL = every parent is there, no circles, not too deep
uint32_t own_first(const World *w, uint32_t owner);                // the first own field of this owner or a later one
bool     own_insert(World *w, uint32_t before, uint32_t owner, uint8_t what, const char *name, uint32_t name_bytes, const char *value, uint32_t value_bytes);
void     camera_begin(World *w);
void     camera_remember(World *w);                                // where the picture glides from in this step
void     remember(World *w, uint32_t index);                       // the same for one thing
void     camera_tick(World *w);

// ---- save.c, for tests ----
size_t   world_save_with(const World *w, void *dst, size_t cap, const PropTable *things, const PropTable *scene);    // as a version of QGE with other tables. Of `given` it writes the bits as they are
void     world_save_seal(void *save, size_t len);                  // makes the mark of a changed head right again

// ---- figure.c ----
float    clip_on(float time, float speed, float length, bool loop);        // one step later. length 0: it only counts
float    clip_between(float was, float now, float speed, float length, bool loop, float alpha);
void     figure_leaves(World *w, uint32_t index, bool for_another);        // its clip is about to change
void     figures_begin(World *w);
void     figures_tick(World *w);
void     figures_sweep(World *w);                                  // away with those that nobody needs, and whose thing is gone

// ---- scene.c ----
typedef struct { char *to; size_t at, cap; } Page;                 // counts on when it is full
void     page_put(Page *p, const char *text, size_t bytes);
void     scene_block(Page *p, const World *w, uint32_t id, bool say_id);        // [thing] or, with id 0, [scene], and all that was said about it
void     land_block(Page *p, const World *w);                        // [land] and its rows
void     land_row(const Land *l, uint32_t from_top, char out[LAND_SIDE + 1]);
void     land_at_text(const Land *l, char out[32]);

// ---- land.c: the cells as shapes on the plane, for everybody who asks about walls ----
uint64_t land_hash(const Land *l);                                 // 0 = no land
// How far the point is outside of what is solid there, or `most` when it is further. Negative inside.
float    land_gap(const Land *l, float x, float z, float most);
// A circle goes from (x, z) by (dx, dz), as in body_sweep. low: platforms count too.
bool     land_sweep(const Land *l, float x, float z, float dx, float dz, float radius, bool low, float *t, float *nx, float *nz);
void     land_sides(uint8_t kind, float *left, float *right);      // how high the ground of a cell is at its two sides, 0 to 1

// ---- side.c: a step of a side room ----
void     side_tick(World *w, WorldWork *k);
bool     side_move(World *w, uint32_t i, float dx, float dy);      // false: something was in the way

// ---- shape.c: exact answers for round-cornered boxes, circles among them ----
// How far the point is outside the shape, negative inside. (nx, nz): the shortest way out.
float body_gap(const Body *b, float x, float z, float *nx, float *nz);
// Could a circle of this radius touch it? Sometimes yes when it does not, never no when it does. A long wall is near to few of
// those who are in the circle around it, so this looks at it as a box, from its own side.
bool  body_near(const Body *b, float x, float z, float reach);
// A circle of this radius goes from (x, z) by (dx, dz). True if it runs into the shape: t from 0 to 1, and the way out there.
bool  body_sweep(const Body *b, float x, float z, float dx, float dz, float radius, float *t, float *nx, float *nz);
float pair_gap(const Body *a, const Body *b, float *nx, float *nz);        // n points from b to a. Between two boxes, only the sign is exact

// ---- move.c ----
typedef struct { uint16_t a, b; } Near;                            // indices, a < b
// Fills k->near with the pairs that may touch, by rising a, then b. margin: how far apart they may still be. k->travelled says
// how far each one came in this tick.
uint32_t find_near(const World *w, WorldWork *k, float margin);
bool     pair_matters(const World *w, uint32_t a, uint32_t b);

// ---- way.c ----
enum { WAY_SIDE = 256, WAY_CELLS = WAY_SIDE * WAY_SIDE, WAY_SETTLED = 16384, WAY_SIZES = MAX_WAYS, TILE_SIDE = 32, TILE_WALLS = 16384 };
typedef struct { uint32_t cell, used; uint16_t size; uint8_t point; bool flies, on; uint16_t distance[WAY_CELLS]; } WayField;
typedef struct { uint32_t used; uint16_t size; bool flies, on; uint32_t points[WAY_CELLS]; uint16_t links[WAY_CELLS]; } WayGrid;    // 0 = not looked at yet

typedef struct { uint16_t a, b; float share, reach; } Push;       // share: of the way that a takes; reach: of two circles, or -1
enum { MAX_NEAR = 16384, BINS = 64 };
struct WorldWork {
    World    spare;                                                // files and saves are read into it first
    // For tests: nothing that is only remembered outlives a tick. What is remembered may save work, but never change a result,
    // so every game must go on alike with and without it.
    bool     forget;
    // pairs
    uint32_t near_count, near_refused;
    Near     near[MAX_NEAR], near_sorted[MAX_NEAR];
    uint16_t bin_first[BINS * BINS + 2], bin_items[MAX_THINGS], bin_of[MAX_THINGS], large[MAX_THINGS], small[MAX_THINGS], near_first[MAX_THINGS + 1];
    float    bin_x[MAX_THINGS], bin_z[MAX_THINGS], bin_reach[MAX_THINGS];     // next to each other, by bin
    float    bound_x[MAX_THINGS], bound_z[MAX_THINGS], bound[MAX_THINGS], travelled[MAX_THINGS];
    Push     pushes[MAX_NEAR];
    float    push_x[MAX_THINGS], push_z[MAX_THINGS];                 // where pushing puts them
    uint16_t hit_wall[MAX_THINGS];                                 // the first wall a thing ran into in this tick, by its velocity
    float    hit_when[MAX_THINGS];                                 // and how far along its way that was, 0 to 1
    struct { uint32_t a, b; } pairs[MAX_PAIRS];
    Touch    touches[MAX_TOUCHES];                                 // for sorting
    // ways
    bool     walls_ready, tiles_full;
    uint64_t walls_hash, land_hash;
    Land     land;                                                 // as it was when the grids were made
    uint32_t wall_count, clock;
    uint32_t wall_id[MAX_THINGS];
    float    wall_x[MAX_THINGS], wall_z[MAX_THINGS], wall_reach[MAX_THINGS];
    Body     walls[MAX_THINGS];
    uint32_t tile_first[TILE_SIDE * TILE_SIDE + 1];
    uint16_t tile_items[TILE_WALLS];
    uint16_t straight[WAY_CELLS], diagonal[WAY_CELLS];             // two queues, see way.c
    WayGrid  grids[WAY_SIZES];
    WayField fields[MAX_WAYS];
    uint32_t fields_made;                                          // for the bench
    uint32_t whole_scenes;                                         // how often scene_change had to write the whole file
};
#endif
