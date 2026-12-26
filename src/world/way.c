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
#define NEXT_TO 3.0f                      // metres around a tile in which walls count for it: MOST_SIZE, a cell and its neighbour
#define APART 0.1f                        // between the 5 by 5 points of a cell where somebody could stand
#define SIZE_STEP 0.05f                   // sizes are rounded up to this, so that a door needs at most this and APART to spare
enum { STRAIGHT = 5, DIAGONAL = 7, FAR = UINT16_MAX, LOOK_AHEAD = 8, RINGS = 6, POINTS = 25, ALL_OF_IT = 255 };
#define ALL_POINTS 0x1FFFFFFu
#define KNOWN 0x80000000u
#define LEFT_POINTS 0x108421u             // the first of each row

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
    const float from[2] = {b->mid[0] - x, b->mid[1] - z}, to[2] = {b->mid[0] + x, b->mid[1] + z};
    for (int i = 0; i < 2; i++) {
        low[i] = (int32_t)clampf(from[i] / unit + (float)side * 0.5f, 0, (float)side);
        high[i] = (int32_t)clampf(to[i] / unit + (float)side * 0.5f, -1, (float)side - 1);
    }
}

static void forget_around(WorldWork *k, const Body *wall) {
    int32_t low[2], high[2];
    covered(wall, NEXT_TO, CELL, WAY_SIDE, low, high);
    for (uint32_t g = 0; g < WAY_SIZES; g++)
        for (int32_t z = low[1]; z <= high[1] && low[0] <= high[0]; z++) {
            memset(k->grids[g].points + z * WAY_SIDE + low[0], 0, (size_t)(high[0] - low[0] + 1) * sizeof *k->grids[g].points);
            memset(k->grids[g].links + z * WAY_SIDE + low[0], 0, (size_t)(high[0] - low[0] + 1) * sizeof *k->grids[g].links);
        }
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
        k->wall_x[n] = k->walls[n].mid[0];
        k->wall_z[n] = k->walls[n].mid[1];
        k->wall_reach[n] = k->walls[n].reach;
    }
    list_tiles(k);
    if (k->land_hash != w->land_hash) {                            // the whole of it: it seldom changes
        k->land = w->land;
        k->land_hash = w->land_hash;
        for (uint32_t g = 0; g < WAY_SIZES; g++) k->grids[g].on = false;
    }
    k->walls_hash = w->walls_hash;
    k->walls_ready = true;
}

// ---- where one can stand ----
static void point_of(uint32_t cell, int point, float *x, float *z) {
    *x = cell_middle(cell % WAY_SIDE) + (float)(point % 5 - 2) * APART;
    *z = cell_middle(cell / WAY_SIDE) + (float)(point / 5 - 2) * APART;
}

// The points that hang together with these ones.
static uint32_t spread(uint32_t from, uint32_t points) {
    for (uint32_t before = 0; from != before;) {
        before = from;
        from |= ((from & ~(LEFT_POINTS << 4)) << 1 | (from & ~LEFT_POINTS) >> 1 | from << 5 | from >> 5) & points;
    }
    return from;
}

// Where in this cell somebody of this size can stand, one bit for each point, row by row. A cell that is only open or closed
// would not do: a wall thinner than a cell could hide between two open ones, and a door that does not lie on the grid
// would be closed. If a wall leaves room on both of its sides, the larger side counts.
static uint32_t standing(const WorldWork *k, WayGrid *g, uint32_t cell) {
    if (g->points[cell]) return g->points[cell] & ALL_POINTS;
    const uint32_t cx = cell % WAY_SIDE, cz = cell / WAY_SIDE;
    uint32_t points = cx > 0 && cz > 0 && cx < WAY_SIDE - 1 && cz < WAY_SIDE - 1 ? ALL_POINTS : 0, best = 0;
    const uint32_t tile = cz / TILE_CELLS * TILE_SIDE + cx / TILE_CELLS;
    const uint32_t from = k->tiles_full ? 0 : k->tile_first[tile], to = k->tiles_full ? k->wall_count : k->tile_first[tile + 1];
    const float needs = (float)g->size * SIZE_STEP + SKIN, corner = 2.83f * APART;
    for (uint32_t n = from; n < to && points; n++) {               // each wall takes away the points that are too close to it
        const Body *b = &k->walls[k->tiles_full ? n : k->tile_items[n]];
        float x, z, nx, nz;
        if (g->flies && b->flags & BODY_LOW) continue;
        const float gap = body_gap(b, cell_middle(cx), cell_middle(cz), &nx, &nz);
        if (gap < needs - corner) points = 0;                      // too close for every corner of the cell
        for (int i = 0; i < POINTS && gap < needs + corner; i++) {
            if (!(points >> i & 1)) continue;
            point_of(cell, i, &x, &z);
            if (body_gap(b, x, z, &nx, &nz) < needs) points &= ~(1u << i);
        }
    }
    if (k->land.w && points) {
        const float gap = land_gap(&k->land, cell_middle(cx), cell_middle(cz), needs + corner);
        if (gap < needs - corner) points = 0;
        for (int i = 0; i < POINTS && gap < needs + corner; i++) {
            float x, z;
            if (!(points >> i & 1)) continue;
            point_of(cell, i, &x, &z);
            if (land_gap(&k->land, x, z, needs) < needs) points &= ~(1u << i);
        }
    }
    while (points) {
        const uint32_t part = spread(points & (0u - points), points);
        if (__builtin_popcount(part) > __builtin_popcount(best)) best = part;
        points &= ~part;
    }
    g->points[cell] = best | KNOWN;
    return best;
}

// The point to walk to in a cell: the one in the middle of those where one can stand.
static void stand_at(uint32_t cell, uint32_t points, float *x, float *z) {
    int sum_x = 0, sum_z = 0, count = 0, best = 12, least = 1 << 30;
    for (int i = 0; i < POINTS && points != ALL_POINTS; i++)
        if (points >> i & 1) sum_x += i % 5, sum_z += i / 5, count++;
    for (int i = 0; i < POINTS && count; i++) {
        const int dx = i % 5 * count - sum_x, dz = i / 5 * count - sum_z;
        if ((points >> i & 1) && dx * dx + dz * dz < least) least = dx * dx + dz * dz, best = i;
    }
    point_of(cell, best, x, z);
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
    memset(oldest->points, 0, sizeof oldest->points);
    memset(oldest->links, 0, sizeof oldest->links);
    oldest->size = size;
    oldest->flies = flies;
    oldest->on = true;
    oldest->used = ++k->clock;
    return oldest;
}

// ---- the field ----
static const int32_t STEP_X[8] = {1, -1, 0, 0, 1, -1, 1, -1}, STEP_Z[8] = {0, 0, 1, -1, 1, 1, -1, -1};   // straight ones first

// Can one go from cell to cell? Next to each other: where the points on both sides of the border lie opposite each other.
// Across a corner: when both ways around are free.
static bool linked(uint32_t from, uint32_t to, int32_t step_x, int32_t step_z) {
    if (step_x) return step_x > 0 ? from >> 4 & to & LEFT_POINTS : to >> 4 & from & LEFT_POINTS;
    return step_z > 0 ? from >> 20 & to & 31 : to >> 20 & from & 31;
}

static bool find_link(const WorldWork *k, WayGrid *g, uint32_t cell, int n) {
    const int32_t x = STEP_X[n], z = STEP_Z[n];
    const uint32_t from = standing(k, g, cell), to = standing(k, g, (uint32_t)((int32_t)cell + x + z * WAY_SIDE));
    if (!to || n < 4) return to && linked(from, to, x, z);
    const uint32_t beside = standing(k, g, (uint32_t)((int32_t)cell + x)), below = standing(k, g, (uint32_t)((int32_t)cell + z * WAY_SIDE));
    return linked(from, beside, x, 0) && linked(beside, to, 0, z) && linked(from, below, 0, z) && linked(below, to, x, 0);
}

static const int32_t STEP[8] = {1, -1, WAY_SIDE, -WAY_SIDE, 1 + WAY_SIDE, -1 + WAY_SIDE, 1 - WAY_SIDE, -1 - WAY_SIDE};

// One bit for each neighbour that can be reached. Only for cells where one can stand, which are never at the edge of the grid.
static uint32_t links_of(const WorldWork *k, WayGrid *g, uint32_t cell) {
    if (!g->links[cell]) {
        uint32_t links = 0;
        for (int n = 0; n < 8; n++) links |= (uint32_t)find_link(k, g, cell, n) << n;
        g->links[cell] = (uint16_t)(links | 256);
    }
    return g->links[cell] & 255;
}

static bool walls_between(const WorldWork *k, bool flies, float x, float z, float to_x, float to_z, float radius) {
    const float dx = to_x - x, dz = to_z - z, mx = x + dx * 0.5f, mz = z + dz * 0.5f, half = sqrtf(dx * dx + dz * dz) * 0.5f + radius;
    float when, out_x, out_z;
    if (k->land.w && land_sweep(&k->land, x, z, dx, dz, radius, false, &when, &out_x, &out_z)) return true;
    for (uint32_t i = 0; i < k->wall_count; i++) {
        const float bx = k->wall_x[i] - mx, bz = k->wall_z[i] - mz, reach = k->wall_reach[i] + half;
        if (bx * bx + bz * bz > reach * reach) continue;
        const Body *b = &k->walls[i];
        float t, nx, nz;
        if ((flies && b->flags & BODY_LOW) || !body_near(b, mx, mz, half)) continue;
        if (body_sweep(b, x, z, dx, dz, radius, &t, &nx, &nz)) return true;
    }
    return false;
}

// The cells in growing squares around a middle one. False when the ring leaves the grid there.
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
    if (f->point == ALL_OF_IT) {
        f->distance[f->cell] = 0;
        k->straight[straight_to++] = (uint16_t)f->cell;
    } else {
        // This size does not fit where the goal is, or not on its side of a wall. Go to the nearest cells that the goal can see.
        float x, z;
        point_of(f->cell, f->point, &x, &z);
        for (int32_t ring = 1; ring <= RINGS && straight_to == 0; ring++)
            for (int32_t n = 0; n < 8 * ring; n++) {
                uint32_t cell;
                float to_x, to_z;
                if (!ring_cell(f->cell, ring, n, &cell) || !standing(k, g, cell)) continue;
                stand_at(cell, standing(k, g, cell), &to_x, &to_z);
                if (walls_between(k, f->flies, x, z, to_x, to_z, 0)) continue;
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
        for (uint32_t links = links_of(k, g, cell); links; links &= links - 1) {
            const int n = __builtin_ctz(links);
            const uint32_t to = (uint32_t)((int32_t)cell + STEP[n]), there = here + (n < 4 ? STRAIGHT : DIAGONAL);
            if (f->distance[to] <= there) continue;
            f->distance[to] = (uint16_t)there;
            if (n < 4) k->straight[straight_to++] = (uint16_t)to;
            else k->diagonal[diagonal_to++] = (uint16_t)to;
        }
    }
}

static WayField *field_for(WorldWork *k, WayGrid *g, uint32_t cell, uint8_t point) {
    WayField *oldest = &k->fields[0];
    for (uint32_t i = 0; i < MAX_WAYS; i++) {
        WayField *f = &k->fields[i];
        if (f->on && f->cell == cell && f->point == point && f->size == g->size && f->flies == g->flies) {
            f->used = ++k->clock;
            return f;
        }
        if (!f->on || (oldest->on && f->used < oldest->used)) oldest = f;
    }
    oldest->cell = cell;
    oldest->point = point;
    oldest->size = g->size;
    oldest->flies = g->flies;
    oldest->on = true;
    oldest->used = ++k->clock;
    k->fields_made++;
    make_field(k, oldest, g);
    return oldest;
}

// ---- asking ----
// A cell speaks for everybody in it who sees the point where one stands in it. In most cells that is everybody.
static bool on_this_side(const WorldWork *k, WayGrid *g, uint32_t cell, float x, float z) {
    const uint32_t points = standing(k, g, cell);
    if (points == ALL_POINTS) return true;
    float to_x, to_z;
    stand_at(cell, points, &to_x, &to_z);
    return points && !walls_between(k, g->flies, x, z, to_x, to_z, 0);
}

static Way go(float dx, float dz, float distance) {
    const float length = sqrtf(dx * dx + dz * dz);
    if (length < 1e-6f) return (Way){.found = true};
    return (Way){true, dx / length, dz / length, distance};
}

// The remembered goal, or UINT32_MAX when there are too many. They are part of the game and are saved. Each has its own tick
// of eight in which it may go on to the cell where its target is by then. So there is one new field per tick at most, but for
// new goals and changed walls.
static uint32_t goal_for(World *w, WorldWork *k, WayGrid *g, uint32_t to, const Body *goal) {
    uint32_t n = 0, free = UINT32_MAX, cell;
    for (; n < MAX_WAYS && !(w->ways[n].to == to && w->ways[n].size == g->size && w->ways[n].flies == g->flies); n++)
        if (free == UINT32_MAX && (!w->ways[n].to || w->tick - w->ways[n].asked > SIM_HZ / 4)) free = n;
    const bool known = n < MAX_WAYS;
    if (known && w->ways[n].asked + MAX_WAYS >= w->tick && w->tick % MAX_WAYS != n) {
        w->ways[n].asked = w->tick;
        return n;
    }
    const float x = goal->mid[0], z = goal->mid[1];
    if (!known) n = free;
    if (n == UINT32_MAX) w->refused++;
    if (n == UINT32_MAX || !cell_of(x, z, &cell)) return UINT32_MAX;
    uint8_t point = ALL_OF_IT;
    if (!on_this_side(k, g, cell, x, z)) {                         // the point of its cell that is nearest to it
        const float px = (x - cell_middle(cell % WAY_SIDE)) / APART + 2.5f, pz = (z - cell_middle(cell / WAY_SIDE)) / APART + 2.5f;
        point = (uint8_t)((uint32_t)clampf(pz, 0, 4) * 5 + (uint32_t)clampf(px, 0, 4));
    }
    w->ways[n].to = to;
    w->ways[n].asked = w->tick;
    w->ways[n].cell = cell;
    w->ways[n].size = g->size;
    w->ways[n].flies = g->flies;
    w->ways[n].point = point;
    return n;
}

Way world_way(World *w, WorldWork *k, uint32_t id, uint32_t to) {
    const uint32_t i = world_index(w, id), j = world_index(w, to);
    const Way none = {0};
    if (i == NO_THING || j == NO_THING) return none;
    const Body *me = &w->bodies[i], *goal = &w->bodies[j];
    const float x = me->mid[0], z = me->mid[1], goal_x = goal->mid[0], goal_z = goal->mid[1], dx = goal_x - x, dz = goal_z - z, away = sqrtf(dx * dx + dz * dz);
    const bool flies = me->flags & BODY_FLIES;
    const float radius = me->radius + (me->half_x < me->half_z ? me->half_x : me->half_z);
    walls_now(w, k);
    if (!walls_between(k, flies, x, z, goal_x, goal_z, radius)) return go(dx, dz, away);

    uint32_t cell;
    if (!cell_of(x, z, &cell)) return none;
    WayGrid *g = grid_for(k, (uint16_t)(clampf(radius, 0, MOST_SIZE) / SIZE_STEP + 0.999f), flies);
    const uint32_t n_goal = goal_for(w, k, g, to, goal);
    if (n_goal == UINT32_MAX) return none;
    const WayField *f = field_for(k, g, w->ways[n_goal].cell, w->ways[n_goal].point);

    float to_x, to_z;
    if (f->distance[cell] == FAR || !on_this_side(k, g, cell, x, z)) {   // pushed against a wall: first to the best cell in sight
        uint32_t best = FAR;
        float best_x = 0, best_z = 0;
        for (int32_t ring = 1; ring <= RINGS && best == FAR; ring++)
            for (int32_t n = 0; n < 8 * ring; n++) {
                uint32_t next;
                if (!ring_cell(cell, ring, n, &next) || f->distance[next] >= best) continue;
                stand_at(next, standing(k, g, next), &to_x, &to_z);
                if (walls_between(k, flies, x, z, to_x, to_z, 0)) continue;
                best = f->distance[next];
                best_x = to_x;
                best_z = to_z;
            }
        return best == FAR ? none : go(best_x - x, best_z - z, (float)best * (CELL / STRAIGHT));
    }
    // Follow the field for a few cells and walk straight towards the furthest one that can be reached, so that nobody walks
    // in the eight directions of the grid.
    const float distance = (float)f->distance[cell] * (CELL / STRAIGHT);
    uint32_t path[LOOK_AHEAD], steps = 0;
    for (uint32_t at = cell; steps < LOOK_AHEAD && f->distance[at] > 0;) {
        uint32_t best = UINT32_MAX, next = at;
        for (uint32_t links = links_of(k, g, at); links; links &= links - 1) {
            const int n = __builtin_ctz(links);
            const uint32_t c = (uint32_t)((int32_t)at + STEP[n]), total = f->distance[c] + (uint32_t)(n < 4 ? STRAIGHT : DIAGONAL);
            if (f->distance[c] < f->distance[at] && total < best) best = total, next = c;
        }
        if (next == at) break;
        path[steps++] = at = next;
    }
    if (steps == 0) return go(dx, dz, away);                       // as near as it can get
    for (uint32_t n = steps;; n = n > 4 ? 4 : n > 2 ? 2 : 1) {
        stand_at(path[n - 1], standing(k, g, path[n - 1]), &to_x, &to_z);
        if (n == 1 || !walls_between(k, flies, x, z, to_x, to_z, radius)) return go(to_x - x, to_z - z, distance);
    }
}

// ---- the memory ----
size_t world_work_bytes(void) { return sizeof(WorldWork); }

WorldWork *world_work_init(void *memory, size_t bytes) {
    if (!memory || bytes < sizeof(WorldWork)) return NULL;
    assert(((uintptr_t)memory & 15) == 0);
    memset(memory, 0, sizeof(WorldWork));
    return memory;
}
