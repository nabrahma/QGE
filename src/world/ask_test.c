// Every question against a loop over everything that knows no geometry: each shape is a cloud of points 3 cm apart.
#include "world/inner.h"
#include "base/test.h"
#include <math.h>

enum { THINGS = 60, POINTS = 250000 };
#define APART 0.03f
#define NEARLY 0.045f                     // closer to a border than this, the points cannot tell

static World w;
static struct { float x, z; } points[POINTS];
static uint32_t first_point[THINGS + 1];
static char why[WORLD_WHY];

static float between(Pcg32 *r, float low, float high) { return low + (float)(pcg32_next(r) >> 8) / 16777216.0f * (high - low); }
static void set(uint32_t id, const char *name, const char *text) { CHECK(world_set_text(&w, id, name, text, why)); }
static void set3(uint32_t id, const char *name, float x, float y, float z) {
    const int32_t n = prop_find(&THING_TABLE, name, (uint32_t)strlen(name));
    const PropValue v = world_value(&THING_TABLE.props[n], x, y, z);
    CHECK(world_set(&w, id, (uint32_t)n, &v, why));
}

static void random_room(Pcg32 *r) {
    static const char *const KINDS[] = {"imp", "hero", "chair", ""};
    world_init(&w);
    for (uint32_t i = 0; i < THINGS; i++) {
        const uint32_t id = world_add(&w);
        const float x = between(r, -6, 6), z = between(r, -6, 6);
        set3(id, "at", x, 0, z);
        set(id, "kind", KINDS[pcg32_below(r, 4)]);
        set3(id, "team", (float)pcg32_below(r, 3), 0, 0);
        const uint32_t shape = pcg32_below(r, 8);
        set(id, "shape", shape == 0 ? "none" : shape < 5 ? "circle" : "box");
        set3(id, "radius", between(r, 0, 0.8f), 0, 0);
        const float width = between(r, 0.05f, 2), depth = between(r, 0.05f, 2);
        set3(id, "size", width, 1, depth);
        set3(id, "turn", between(r, 0, 360), 0, 0);
        if (pcg32_below(r, 2)) set(id, "solid", "yes");
        if (pcg32_below(r, 2)) set(id, "fixed", "yes");
        if (pcg32_below(r, 4) == 0) set(id, "low", "yes");
        if (i > 3 && pcg32_below(r, 5) == 0) set3(id, "parent", (float)(1 + pcg32_below(r, 3)), 0, 0);
        if (pcg32_below(r, 8) == 0) set3(id, "fade_ticks", (float)(1 + pcg32_below(r, 9)), 0, 0);
    }
    uint32_t n = 0;
    for (uint32_t i = 0; i < THINGS; i++) {
        const Body *b = &w.bodies[i];
        const Thing *t = &w.things[i];
        first_point[i] = n;
        if (t->shape == SHAPE_NONE) continue;
        const float hx = t->shape == SHAPE_BOX ? t->size[0] / 2 : t->radius, hz = t->shape == SHAPE_BOX ? t->size[2] / 2 : t->radius;
        const double turn = b->turn * 0.017453292519943295;
        points[n].x = b->at[0];                                    // the middle, for the very small ones
        points[n++].z = b->at[2];
        for (float lx = -hx;; lx = lx + APART < hx || lx == hx ? lx + APART : hx) {
            if (lx > hx) break;
            for (float lz = -hz;; lz = lz + APART < hz || lz == hz ? lz + APART : hz) {
                if (lz > hz) break;
                if (t->shape == SHAPE_CIRCLE && hypotf(lx, lz) > t->radius) continue;
                if (n == POINTS) break;
                points[n].x = b->at[0] + (float)(lx * cos(turn) + lz * sin(turn));
                points[n++].z = b->at[2] + (float)(lz * cos(turn) - lx * sin(turn));
            }
        }
    }
    first_point[THINGS] = n;
    CHECK(n < POINTS);
}

static uint32_t root_of(uint32_t i) {
    while (w.things[i].parent) i = w.things[i].parent - 1;         // ids are the indices plus 1 here
    return i;
}

static bool fades(uint32_t i) {                                    // nothing finds it any more, and it is no wall
    while (!w.things[i].fade_ticks && w.things[i].parent) i = w.things[i].parent - 1;
    return w.things[i].fade_ticks > 0;
}

static bool allowed(const Ask *a, uint32_t i) {
    const Thing *t = &w.things[i], *root = &w.things[root_of(i)];
    const bool solid = t->solid && t->shape != SHAPE_NONE && !fades(i), wall = solid && root->fixed;
    if (a->kind && strcmp(a->kind, t->kind) != 0) return false;
    if (a->not_team && t->team == a->not_team) return false;
    if (a->except && root_of(i) == root_of(a->except - 1)) return false;
    return a->only == ASK_ALL || (a->only == ASK_SOLID && solid) || (a->only == ASK_TALL && solid && !(wall && t->low)) || (a->only == ASK_WALLS && wall) || (a->only == ASK_SIGHT && wall && !t->low);
}

static Ask random_ask(Pcg32 *r) {
    static const char *const KINDS[] = {"imp", "hero", "nobody"};
    Ask ask = {0};
    if (pcg32_below(r, 3) == 0) ask.kind = KINDS[pcg32_below(r, 3)];
    if (pcg32_below(r, 3) == 0) ask.except = 1 + pcg32_below(r, THINGS);
    if (pcg32_below(r, 3) == 0) ask.not_team = 1 + (int32_t)pcg32_below(r, 2);
    ask.only = pcg32_below(r, 5);
    return ask;
}

static bool has(const uint32_t *ids, uint32_t count, uint32_t id) {
    for (uint32_t i = 0; i < count; i++) if (ids[i] == id) return true;
    return false;
}

// How far a point is inside the slice (above 0) or outside of it. Outside, near enough for telling near from far.
static float inside_slice(float dx, float dz, float radius, float turn, float width) {
    const float away = hypotf(dx, dz);
    if (width >= 360) return radius - away;
    float off = fabsf(remainderf(atan2f(dx, dz) * 57.29577951f - turn, 360)), side = (width / 2 - off) * 0.01745329252f;
    float to_side = side >= 1.5707f ? away : side <= -1.5707f ? -away : away * sinf(side);
    return fminf(radius - away, to_side);
}

TEST(world_ask_circle_and_arc) {
    Pcg32 r;
    pcg32_seed(&r, 31, 1);
    uint32_t ids[THINGS], found = 0, unsure = 0, asked = 0;
    for (int round = 0; round < 35; round++) {
        random_room(&r);
        for (int n = 0; n < 30; n++) {
            const Ask ask = random_ask(&r);
            const bool arc = n % 3 > 0;
            const float x = between(&r, -6, 6), z = between(&r, -6, 6), radius = between(&r, 0, 4), turn = between(&r, -400, 400), width = arc ? between(&r, 0, 360) : 360;
            const uint32_t count = arc ? world_arc(&w, x, z, radius, turn, width, &ask, ids, THINGS) : world_circle(&w, x, z, radius, &ask, ids, THINGS);
            for (uint32_t i = 1; i < count; i++) CHECK(ids[i] > ids[i - 1]);
            for (uint32_t i = 0; i < THINGS; i++) {
                float most = -1e9f;
                for (uint32_t p = first_point[i]; p < first_point[i + 1]; p++) most = fmaxf(most, inside_slice(points[p].x - x, points[p].z - z, radius, turn, width));
                const bool is = has(ids, count, i + 1);
                asked++;
                if (!allowed(&ask, i) || fades(i) || most < -1e8f) { CHECK(!is); continue; }
                if (fabsf(most) < NEARLY) { unsure++; continue; }
                CHECK(is == (most > 0));
                found += is;
            }
            uint32_t few[2];                                       // a full list keeps the lowest ids
            const uint32_t less = arc ? world_arc(&w, x, z, radius, turn, width, &ask, few, 2) : world_circle(&w, x, z, radius, &ask, few, 2);
            CHECK(less == (count < 2 ? count : 2) && memcmp(few, ids, less * 4) == 0);
        }
    }
    printf("  %u of %u answers were yes, %u too near to tell\n", found, asked, unsure);
    CHECK(found > 1000 && unsure * 20 < asked);
}

TEST(world_ask_ray) {
    Pcg32 r;
    pcg32_seed(&r, 32, 1);
    int hits = 0, unsure = 0;
    for (int round = 0; round < 25; round++) {
        random_room(&r);
        for (int n = 0; n < 30; n++) {
            const Ask ask = random_ask(&r);
            const float x = between(&r, -7, 7), z = between(&r, -7, 7), tx = between(&r, -7, 7), tz = between(&r, -7, 7), radius = n % 2 ? between(&r, 0.05f, 0.5f) : APART;
            const float length = hypotf(tx - x, tz - z), dx = (tx - x) / length, dz = (tz - z) / length;
            RayHit hit;
            const bool is = world_ray(&w, x, z, tx, tz, radius, &ask, &hit);
            // For each point the place on the line where the moving circle first reaches it.
            float sure = 1e9f, maybe = 1e9f;
            bool inside = false;
            for (uint32_t i = 0; i < THINGS; i++) {
                if (!allowed(&ask, i) || fades(i)) continue;
                for (uint32_t p = first_point[i]; p < first_point[i + 1]; p++) {
                    const float px = points[p].x - x, pz = points[p].z - z, along = px * dx + pz * dz, side = fabsf(px * dz - pz * dx);
                    if (hypotf(px, pz) < radius + NEARLY) inside = true;
                    for (int wide = 0; wide < 2; wide++) {
                        const float reach = wide ? radius + NEARLY : radius;
                        if (side >= reach) continue;
                        const float first = along - sqrtf(reach * reach - side * side);
                        if (first < 0 || first > length) continue;
                        if (wide) maybe = fminf(maybe, first);
                        else sure = fminf(sure, first);
                    }
                }
            }
            if (inside) continue;                                  // starts in something: tested with the shapes
            if (sure < 1e8f) CHECK(is && hit.distance <= sure + 1e-3f);
            if (is) CHECK(maybe <= hit.distance + 1e-3f);
            else CHECK(sure > 1e8f);
            unsure += maybe < 1e8f && sure > 1e8f;
            if (!is) { CHECK(hit.id == 0); continue; }
            hits++;
            CHECK(allowed(&ask, hit.id - 1) && !fades(hit.id - 1) && fabsf(hypotf(hit.x - x, hit.z - z) - hit.distance) < 1e-4f && hit.nx * dx + hit.nz * dz < 0);
            float nx, nz;
            CHECK(fabsf(body_gap(&w.bodies[hit.id - 1], hit.x, hit.z, &nx, &nz) - radius) < 1e-4f);
        }
        const float x = between(&r, -6, 6), z = between(&r, -6, 6), tx = between(&r, -6, 6), tz = between(&r, -6, 6);
        const Ask sight = {.only = ASK_SIGHT};
        RayHit hit;
        CHECK(world_sees(&w, x, z, tx, tz) == !world_ray(&w, x, z, tx, tz, 0, &sight, &hit));
    }
    printf("  %d hits, %d too near to tell\n", hits, unsure);
    CHECK(hits > 200 && unsure < 60);
}

TEST(world_ask_nearest_and_all) {
    Pcg32 r;
    pcg32_seed(&r, 33, 1);
    uint32_t ids[THINGS];
    int found = 0;
    for (int round = 0; round < 200; round++) {
        random_room(&r);
        for (int n = 0; n < 20; n++) {
            const Ask ask = random_ask(&r);
            const float x = between(&r, -6, 6), z = between(&r, -6, 6), within = between(&r, 0, 6);
            uint32_t best = 0, all = 0;
            float least = within;
            const uint32_t count = world_all(&w, &ask, ids, THINGS);
            for (uint32_t i = 0; i < THINGS; i++) {
                if (!allowed(&ask, i)) continue;
                CHECK(all < count && ids[all] == i + 1);
                all++;
                const float away = hypotf(w.bodies[i].at[0] - x, w.bodies[i].at[2] - z);
                if (away < least && !fades(i)) least = away, best = i + 1;
            }
            CHECK_EQ(all, count);
            CHECK_EQ(world_nearest(&w, x, z, within, &ask), best);
            found += best != 0;
        }
    }
    CHECK(found > 1000);
    world_init(&w);                                                // two at the same distance: the older one
    const uint32_t a = world_add(&w), b = world_add(&w);
    set3(a, "at", 1, 0, 0);
    set3(b, "at", -1, 0, 0);
    CHECK(world_nearest(&w, 0, 0, 1, NULL) == a && world_nearest(&w, 0, 0, 0.99f, NULL) == 0 && world_nearest(&w, 0, 0, -1, NULL) == 0);
    CHECK(world_nearest(&w, 0, 0, 5, &(Ask){.except = a}) == b && world_nearest(&w, 0, 0, 5, &(Ask){.except = 77}) == a);
    CHECK(world_all(&w, NULL, ids, 1) == 1 && world_next(&w, 0) == a && world_next(&w, a) == b && world_next(&w, b) == 0);
}
