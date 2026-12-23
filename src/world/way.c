// The way around walls. For each goal there is one field: the distance to it from every half metre of the room. Everybody who
// wants to go there reads the next step from it, so two hundred enemies cost hardly more than one (Continuum Crowds, 2006).
//
// A field depends on nothing but the walls, the goal's cell, the size of who walks and whether it flies. WorldWork only
// remembers it. That is why a world that was saved and loaded walks on exactly as before.
#include "world/inner.h"
#include <assert.h>
#include <math.h>
#include <string.h>

#define CELL 0.5f
#define MOST_SIZE 2.0f                    // metres of radius; whoever is larger looks for the way of one this large
#define TILE_CELLS (WAY_SIDE / TILE_SIDE)
#define NEXT_TO 3.0f                      // metres around a tile in which walls count for it: MOST_SIZE, a cell and some air
enum { OPEN = 1, CLOSED = 2, STRAIGHT = 5, DIAGONAL = 7, FAR = UINT16_MAX, LOOK_AHEAD = 8, RINGS = 6 };

static float cell_middle(uint32_t n) { return ((float)n - WAY_SIDE / 2 + 0.5f) * CELL; }
static bool cell_of(float x, float z, uint32_t *cell) {
    const float cx = x / CELL + WAY_SIDE / 2, cz = z / CELL + WAY_SIDE / 2;
    if (!(cx >= 1 && cz >= 1 && cx < WAY_SIDE - 1 && cz < WAY_SIDE - 1)) return false;   // the outermost cells are always closed
    *cell = (uint32_t)cx + (uint32_t)cz * WAY_SIDE;
    return true;
}

// ---- walls ----
// The cells or tiles that a wall and some air around it cover, as low and high numbers, both inside.
static void covered(const Body *b, float air, float unit, int32_t side, int32_t low[2], int32_t high[2]) {
    const float x = absf(b->cosine) * b->half_x + absf(b->sine) * b->half_z + b->radius + air;
    const float z = absf(b->sine) * b->half_x + absf(b->cosine) * b->half_z + b->radius + air;
    const float from[2] = {b->at[0] - x, b->at[2] - z}, to[2] = {b->at[0] + x, b->at[2] + z};
    for (int i = 0; i < 2; i++) {
        low[i] = (int32_t)clampf(from[i] / unit + (float)side * 0.5f, 0, (float)side);
        high[i] = (int32_t)clampf(to[i] / unit + (float)side * 0.5f, -1, (float)side - 1);
    }
}

static void forget_around(WorldWork *k, const Body *wall) {
    int32_t low[2], high[2];
    covered(wall, NEXT_TO, CELL, WAY_SIDE, low, high);
    for (uint32_t g = 0; g < WAY_SIZES; g++)
        for (int32_t z = low[1]; z <= high[1] && low[0] <= high[0]; z++)
            memset(k->grids[g].open + z * WAY_SIDE + low[0], 0, (size_t)(high[0] - low[0] + 1));
}

static void list_tiles(WorldWork *k) {
    memset(k->tile_first, 0, sizeof k->tile_first);
    for (int pass = 0; pass < 2; pass++) {                         // count, then fill from the back of each list
        for (uint32_t i = k->wall_count; i-- > 0;) {
            int32_t low[2], high[2];
            covered(&k->walls[i], NEXT_TO, CELL * TILE_CELLS, TILE_SIDE, low, high);
            for (int32_t z = low[1]; z <= high[1]; z++)
                for (int32_t x = low[0]; x <= high[0]; x++) {
                    uint32_t *first = &k->tile_first[z * TILE_SIDE + x];
                    if (pass == 0) first[0]++;
                    else k->tile_items[--first[0]] = (uint16_t)i;
                }
        }
        if (pass) break;
        uint32_t sum = 0;
        for (uint32_t i = 0; i < TILE_SIDE * TILE_SIDE; i++) k->tile_first[i] = sum += k->tile_first[i];
        k->tile_first[TILE_SIDE * TILE_SIDE] = sum;
        k->tiles_full = sum > TILE_WALLS;                          // then every cell looks at every wall: slower, but the same
        if (k->tiles_full) break;
    }
}

// Remembered fields are only good for the walls they were made with. The grids keep what is far from every change.
static void walls_now(const World *w, WorldWork *k) {
    if (k->walls_ready && k->walls_hash == w->walls_hash) return;
    if (!k->walls_ready) for (uint32_t g = 0; g < WAY_SIZES; g++) k->grids[g].on = false;
    for (uint32_t f = 0; f < MAX_WAYS; f++) k->fields[f].on = false;
    uint32_t old = 0, count = k->walls_ready ? k->wall_count : 0;
    for (uint32_t n = 0; n < w->wall_count; n++) {
        const uint32_t i = w->walls[n], id = w->ids[i];
        while (old < count && k->wall_id[old] < id) forget_around(k, &k->walls[old++]);
        const bool known = old < count && k->wall_id[old] == id;
        if (known && k->walls[old].wall == w->bodies[i].wall) { old++; continue; }
        if (known) forget_around(k, &k->walls[old++]);
        forget_around(k, &w->bodies[i]);
    }
    while (old < count) forget_around(k, &k->walls[old++]);
    k->wall_count = w->wall_count;
    for (uint32_t n = 0; n < w->wall_count; n++) {
        k->walls[n] = w->bodies[w->walls[n]];
        k->wall_id[n] = w->ids[w->walls[n]];
    }
    list_tiles(k);
    k->walls_hash = w->walls_hash;
    k->walls_ready = true;
}

// ---- where one can stand ----
static float air_at(const WorldWork *k, uint32_t cell, bool flies, float x, float z) {
    const uint32_t tile = cell / WAY_SIDE / TILE_CELLS * TILE_SIDE + cell % WAY_SIDE / TILE_CELLS;
    uint32_t from = k->tiles_full ? 0 : k->tile_first[tile], to = k->tiles_full ? k->wall_count : k->tile_first[tile + 1];
    float air = NEXT_TO;
    for (; from < to; from++) {
        const Body *b = &k->walls[k->tiles_full ? from : k->tile_items[from]];
        if (flies && b->flags & BODY_LOW) continue;
        float nx, nz, gap = body_gap(b, x, z, &nx, &nz);
        if (gap < air) air = gap;
    }
    return air;
}

// A cell is open if somebody of this size fits anywhere in it. Its middle alone would close doors that are wide enough but
// do not lie on the grid.
static bool cell_open(const WorldWork *k, WayGrid *g, uint32_t cell) {
    if (g->open[cell]) return g->open[cell] == OPEN;
    const uint32_t cx = cell % WAY_SIDE, cz = cell / WAY_SIDE;
    bool open = false;
    if (cx > 0 && cz > 0 && cx < WAY_SIDE - 1 && cz < WAY_SIDE - 1) {
        const float x = cell_middle(cx), z = cell_middle(cz), needs = (float)g->size * 0.1f + SKIN, air = air_at(k, cell, g->flies, x, z);
        open = air >= needs;
        if (!open && air >= needs - CELL * 0.71f)
            for (int i = 0; i < 25 && !open; i++) open = air_at(k, cell, g->flies, x + (float)(i % 5 - 2) * CELL * 0.2f, z + (float)(i / 5 - 2) * CELL * 0.2f) >= needs;
    }
    g->open[cell] = open ? OPEN : CLOSED;
    return open;
}

static WayGrid *grid_for(WorldWork *k, uint16_t size, bool flies) {
    WayGrid *oldest = &k->grids[0];
    for (uint32_t i = 0; i < WAY_SIZES; i++) {
        WayGrid *g = &k->grids[i];
        if (g->on && g->size == size && g->flies == flies) {
            g->used = ++k->clock;
            return g;
        }
        if (!g->on || (oldest->on && g->used < oldest->used)) oldest = g;
    }
    memset(oldest->open, 0, sizeof oldest->open);
    oldest->size = size;
    oldest->flies = flies;
    oldest->on = true;
    oldest->used = ++k->clock;
    return oldest;
}

// ---- the field ----
static const int32_t STEP_X[8] = {1, -1, 0, 0, 1, -1, 1, -1}, STEP_Z[8] = {0, 0, 1, -1, 1, 1, -1, -1};   // straight ones first

// Can one go from this cell to the neighbour? Around a corner only when both cells beside the way are open.
static bool can_step(const WorldWork *k, WayGrid *g, uint32_t cell, int n) {
    const int32_t to = (int32_t)cell + STEP_X[n] + STEP_Z[n] * WAY_SIDE;
    if (!cell_open(k, g, (uint32_t)to)) return false;
    return n < 4 || (cell_open(k, g, (uint32_t)((int32_t)cell + STEP_X[n])) && cell_open(k, g, (uint32_t)((int32_t)cell + STEP_Z[n] * WAY_SIDE)));
}

static bool walls_between(const WorldWork *k, bool flies, float x, float z, float to_x, float to_z, float radius) {
    const float dx = to_x - x, dz = to_z - z, mx = x + dx * 0.5f, mz = z + dz * 0.5f, half = sqrtf(dx * dx + dz * dz) * 0.5f + radius;
    for (uint32_t i = 0; i < k->wall_count; i++) {
        const Body *b = &k->walls[i];
        const float bx = b->at[0] - mx, bz = b->at[2] - mz, reach = b->reach + half;
        float t, nx, nz;
        if (bx * bx + bz * bz > reach * reach || (flies && b->flags & BODY_LOW)) continue;
        if (body_sweep(b, x, z, dx, dz, radius, &t, &nx, &nz)) return true;
    }
    return false;
}

// Calls cells in growing squares around a middle one. False when the ring leaves the grid there.
static bool ring_cell(uint32_t middle, int32_t ring, int32_t n, uint32_t *cell) {
    const int32_t side = 2 * ring, part = side ? n / side : 0, along = side ? n % side - ring : 0;
    const int32_t x = (int32_t)(middle % WAY_SIDE) + (part == 0 ? along : part == 1 ? ring : part == 2 ? -along : -ring);
    const int32_t z = (int32_t)(middle / WAY_SIDE) + (part == 0 ? -ring : part == 1 ? along : part == 2 ? ring : -along);
    if (x < 1 || z < 1 || x >= WAY_SIDE - 1 || z >= WAY_SIDE - 1) return false;
    *cell = (uint32_t)(x + z * WAY_SIDE);
    return true;
}

// Dijkstra with two queues instead of a heap: cells leave in order of their distance, so what is added a straight step further
// is in order too, and so is what is added a diagonal step further. No cell enters a queue twice.
static void make_field(WorldWork *k, WayField *f, WayGrid *g) {
    uint32_t straight_from = 0, straight_to = 0, diagonal_from = 0, diagonal_to = 0;
    memset(f->distance, 0xFF, sizeof f->distance);
    if (cell_open(k, g, f->cell)) {
        f->distance[f->cell] = 0;
        k->straight[straight_to++] = (uint16_t)f->cell;
    } else {
        // The goal stands where this size does not fit. Go to the nearest cells that it can see, from the airiest point of its own.
        float x = cell_middle(f->cell % WAY_SIDE), z = cell_middle(f->cell / WAY_SIDE), best = -NEXT_TO * 100, from_x = x, from_z = z;
        for (int i = 0; i < 25; i++) {
            const float px = x + (float)(i % 5 - 2) * CELL * 0.2f, pz = z + (float)(i / 5 - 2) * CELL * 0.2f, air = air_at(k, f->cell, f->flies, px, pz);
            if (air > best) best = air, from_x = px, from_z = pz;
        }
        for (int32_t ring = 1; ring <= RINGS && straight_to == 0; ring++)
            for (int32_t n = 0; n < 8 * ring; n++) {
                uint32_t cell;
                if (!ring_cell(f->cell, ring, n, &cell) || !cell_open(k, g, cell)) continue;
                if (walls_between(k, f->flies, from_x, from_z, cell_middle(cell % WAY_SIDE), cell_middle(cell / WAY_SIDE), 0)) continue;
                f->distance[cell] = 0;
                k->straight[straight_to++] = (uint16_t)cell;
            }
    }
    for (uint32_t settled = 0; settled < WAY_SETTLED; settled++) {
        uint32_t cell;
        if (straight_from == straight_to && diagonal_from == diagonal_to) return;
        if (diagonal_from == diagonal_to ||
            (straight_from < straight_to && f->distance[k->straight[straight_from]] <= f->distance[k->diagonal[diagonal_from]])) cell = k->straight[straight_from++];
        else cell = k->diagonal[diagonal_from++];
        const uint32_t here = f->distance[cell];
        if (here > FAR - DIAGONAL - 1) return;
        for (int n = 0; n < 8; n++) {
            const uint32_t to = (uint32_t)((int32_t)cell + STEP_X[n] + STEP_Z[n] * WAY_SIDE), there = here + (n < 4 ? STRAIGHT : DIAGONAL);
            if (f->distance[to] <= there || !can_step(k, g, cell, n)) continue;
            f->distance[to] = (uint16_t)there;
            if (n < 4) k->straight[straight_to++] = (uint16_t)to;
            else k->diagonal[diagonal_to++] = (uint16_t)to;
        }
    }
}

static WayField *field_for(WorldWork *k, WayGrid *g, uint32_t cell) {
    WayField *oldest = &k->fields[0];
    for (uint32_t i = 0; i < MAX_WAYS; i++) {
        WayField *f = &k->fields[i];
        if (f->on && f->cell == cell && f->size == g->size && f->flies == g->flies) {
            f->used = ++k->clock;
            return f;
        }
        if (!f->on || (oldest->on && f->used < oldest->used)) oldest = f;
    }
    oldest->cell = cell;
    oldest->size = g->size;
    oldest->flies = g->flies;
    oldest->on = true;
    oldest->used = ++k->clock;
    k->fields_made++;
    make_field(k, oldest, g);
    return oldest;
}

// ---- asking ----
static bool one_more_goal(World *w, uint32_t cell, uint16_t size, bool flies) {
    for (uint32_t i = 0; i < w->way_count; i++)
        if (w->ways[i].cell == cell && w->ways[i].size == size && w->ways[i].flies == flies) return true;
    if (w->way_count == MAX_WAYS) {
        w->refused++;
        return false;
    }
    w->ways[w->way_count].cell = cell;
    w->ways[w->way_count].size = size;
    w->ways[w->way_count++].flies = flies;
    return true;
}

static Way go(float dx, float dz, float distance) {
    const float length = sqrtf(dx * dx + dz * dz);
    if (length < 1e-6f) return (Way){.found = true};
    return (Way){true, dx / length, dz / length, distance};
}

Way world_way(World *w, WorldWork *k, uint32_t id, uint32_t to) {
    const uint32_t i = world_index(w, id), j = world_index(w, to);
    const Way none = {0};
    if (i == NO_THING || j == NO_THING) return none;
    const Body *me = &w->bodies[i], *goal = &w->bodies[j];
    const float x = me->at[0], z = me->at[2], dx = goal->at[0] - x, dz = goal->at[2] - z, away = sqrtf(dx * dx + dz * dz);
    const bool flies = me->flags & BODY_FLIES;
    const float radius = me->radius + (me->half_x < me->half_z ? me->half_x : me->half_z);
    walls_now(w, k);
    if (!walls_between(k, flies, x, z, goal->at[0], goal->at[2], radius)) return go(dx, dz, away);

    uint32_t cell, goal_cell;
    if (!cell_of(x, z, &cell) || !cell_of(goal->at[0], goal->at[2], &goal_cell)) return none;
    const uint16_t size = (uint16_t)(clampf(radius, 0, MOST_SIZE) * 10 + 0.999f);          // rounded up to 10 cm
    if (!one_more_goal(w, goal_cell, size, flies)) return none;
    WayGrid *g = grid_for(k, size, flies);
    const WayField *f = field_for(k, g, goal_cell);

    uint32_t at = cell;
    if (f->distance[cell] == FAR) {                                // pushed against a wall: first to the best cell around
        uint32_t best = UINT32_MAX;
        for (int32_t ring = 1; ring <= RINGS && best == UINT32_MAX; ring++)
            for (int32_t n = 0; n < 8 * ring; n++) {
                uint32_t next;
                if (!ring_cell(cell, ring, n, &next) || f->distance[next] >= best) continue;
                if (f->distance[next] == FAR || walls_between(k, flies, x, z, cell_middle(next % WAY_SIDE), cell_middle(next / WAY_SIDE), 0)) continue;
                best = f->distance[next];
                at = next;
            }
        if (best == UINT32_MAX) return none;
        return go(cell_middle(at % WAY_SIDE) - x, cell_middle(at / WAY_SIDE) - z, (float)f->distance[at] * (CELL / STRAIGHT));
    }
    // Follow the field for a few cells and walk straight towards the furthest one that can be reached, so that nobody walks
    // in the eight directions of the grid.
    const float distance = (float)f->distance[cell] * (CELL / STRAIGHT);
    uint32_t path[LOOK_AHEAD], steps = 0;
    while (steps < LOOK_AHEAD && f->distance[at] > 0) {
        uint32_t best = UINT32_MAX, next = at;
        for (int n = 0; n < 8; n++) {
            const uint32_t c = (uint32_t)((int32_t)at + STEP_X[n] + STEP_Z[n] * WAY_SIDE);
            const uint32_t total = f->distance[c] + (uint32_t)(n < 4 ? STRAIGHT : DIAGONAL);
            if (f->distance[c] < f->distance[at] && total < best && can_step(k, g, at, n)) best = total, next = c;
        }
        if (next == at) break;
        path[steps++] = at = next;
    }
    if (steps == 0) return go(dx, dz, away);                       // as near as it can get
    for (uint32_t n = steps; n > 0; n = n > 4 ? 4 : n > 2 ? 2 : n - 1) {
        const float px = cell_middle(path[n - 1] % WAY_SIDE), pz = cell_middle(path[n - 1] / WAY_SIDE);
        if (n == 1 || !walls_between(k, flies, x, z, px, pz, radius)) return go(px - x, pz - z, distance);
    }
    return none;                                                   // never: n == 1 always answers
}

// ---- the memory ----
size_t world_work_bytes(void) { return sizeof(WorldWork); }

WorldWork *world_work_init(void *memory, size_t bytes) {
    if (!memory || bytes < sizeof(WorldWork)) return NULL;
    assert(((uintptr_t)memory & 15) == 0);
    memset(memory, 0, sizeof(WorldWork));
    return memory;
}
