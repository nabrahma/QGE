// A fight for the tests, the bench and the fuzzer: a hero in a room with walls, pillars, a pit, a spinning trap and a door
// that opens and closes, against 200 imps that find their way, push, jump at him and shoot. It uses everything the world can do.
// The rules are written in C here; a game writes them in Lua.
#ifndef QGE_WORLD_BRAWL_H
#define QGE_WORLD_BRAWL_H
#include "world/world.h"
#include <math.h>
#include <string.h>

enum { BRAWL_IMPS = 200 };
typedef struct {
    World      w;
    Pcg32      random;
    uint32_t   hero, door, blade, hits, imps;                      // imps: how many there should be
    bool       press;
    WorldWork *work;                                               // not part of the state
} Brawl;

static inline void brawl_set(World *w, uint32_t id, const char *name, float x, float y, float z) {
    const int32_t n = prop_find(&THING_TABLE, name, (uint32_t)strlen(name));
    const PropValue v = world_value(&THING_TABLE.props[n], x, y, z);
    world_set(w, id, (uint32_t)n, &v, NULL);
}
static inline float brawl_random(Brawl *b, float low, float high) { return low + (float)pcg32_below(&b->random, 65536) / 65536 * (high - low); }

static inline uint32_t brawl_wall(World *w, float x, float z, float width, float depth, float turn) {
    const uint32_t id = world_add(w);
    world_set_text(w, id, "shape", "box", NULL);
    world_set_text(w, id, "solid", "yes", NULL);
    world_set_text(w, id, "fixed", "yes", NULL);
    world_set_text(w, id, "model", "box", NULL);
    brawl_set(w, id, "size", width, 2, depth);
    brawl_set(w, id, "turn", turn, 0, 0);
    brawl_set(w, id, "at", x, 0, z);
    return id;
}

static inline void brawl_imp(Brawl *b) {
    World *w = &b->w;
    const uint32_t id = world_add(w);
    if (!id) return;
    const bool right = pcg32_below(&b->random, 2);
    world_set_text(w, id, "kind", "imp", NULL);
    world_set_text(w, id, "solid", "yes", NULL);
    world_set_text(w, id, "clip", "run", NULL);
    brawl_set(w, id, "radius", brawl_random(b, 0.25f, 0.45f), 0, 0);
    brawl_set(w, id, "weight", brawl_random(b, 0.5f, 3), 0, 0);
    brawl_set(w, id, "team", 2, 0, 0);
    brawl_set(w, id, "drag", b->press ? 6 : 1, 0, 0);
    const bool gate = pcg32_below(&b->random, 4) == 0;             // some come out of a gate, all on the very same spot
    const float out = gate ? 18 : brawl_random(b, 14, 19), z = gate ? 0 : brawl_random(b, -13, 13);
    brawl_set(w, id, "at", right ? out : -out, 0, z);
    brawl_set(w, id, "frame", 3, 0, 0);                            // stands in for the health, which would be a Lua field
}

static inline void brawl_start(void *state, uint64_t seed) {
    Brawl *b = state;
    World *w = &b->w;
    world_init(w);
    pcg32_seed(&b->random, seed, 77);
    b->hits = 0;
    brawl_wall(w, 0, -15, 41, 1, 0);
    brawl_wall(w, 0, 15, 41, 1, 0);
    brawl_wall(w, -20, 0, 1, 31, 0);
    brawl_wall(w, 20, 0, 31, 1, 90);
    for (int i = 0; i < 26; i++) {
        const float x = brawl_random(b, -17, 17), z = brawl_random(b, -13, 13);
        if (i % 4 == 0) {
            const uint32_t pillar = brawl_wall(w, x, z, 1, 1, 0);
            world_set_text(w, pillar, "shape", "circle", NULL);
            brawl_set(w, pillar, "radius", brawl_random(b, 0.3f, 1), 0, 0);
        } else {
            const float width = brawl_random(b, 1, 6), depth = brawl_random(b, 0.3f, 0.8f);
            const float turn = pcg32_below(&b->random, 3) ? 90 * (float)pcg32_below(&b->random, 2) : brawl_random(b, 0, 180);
            const uint32_t wall = brawl_wall(w, x, z, width, depth, turn);
            if (i % 5 == 0) world_set_text(w, wall, "low", "yes", NULL);
        }
    }
    b->door = brawl_wall(w, 5, 0, 0.4f, 8, 0);
    b->blade = world_add(w);                                       // a trap: a blade that turns on a post
    world_set_text(w, b->blade, "fixed", "yes", NULL);
    const uint32_t edge = world_add(w);
    world_set_text(w, edge, "shape", "box", NULL);
    world_set_text(w, edge, "sensor", "yes", NULL);
    brawl_set(w, edge, "size", 0.3f, 1, 3);
    brawl_set(w, edge, "parent", (float)b->blade, 0, 0);
    brawl_set(w, edge, "at", 0, 0.5f, 1.5f);
    b->hero = world_add(w);
    world_set_text(w, b->hero, "kind", "hero", NULL);
    world_set_text(w, b->hero, "solid", "yes", NULL);
    brawl_set(w, b->hero, "radius", 0.4f, 0, 0);
    brawl_set(w, b->hero, "weight", 20, 0, 0);
    brawl_set(w, b->hero, "team", 1, 0, 0);
    brawl_set(w, b->hero, "drag", 4, 0, 0);
    const uint32_t lamp = world_add(w);
    brawl_set(w, lamp, "parent", (float)b->hero, 0, 0);
    brawl_set(w, lamp, "lamp_range", 6, 0, 0);
    world_set_text(w, 0, "camera_follow", "hero", NULL);
    if (!b->imps) b->imps = BRAWL_IMPS;
    for (uint32_t i = 0; i < b->imps; i++) brawl_imp(b);
}

static inline void brawl_hurt(Brawl *b, uint32_t id, float dx, float dz, float speed) {
    World *w = &b->w;
    const Thing *t = world_thing(w, id);
    if (!t) return;
    const int32_t health = t->frame;
    b->hits++;
    if (health <= 1) {
        world_remove(w, id);
        return;
    }
    brawl_set(w, id, "frame", (float)(health - 1), 0, 0);
    brawl_set(w, id, "flash_ticks", 5, 0, 0);
    brawl_set(w, id, "velocity", dx * speed, 0, dz * speed);
}

static inline bool brawl_step(void *state, const InputFrame *in) {
    Brawl *b = state;
    World *w = &b->w;
    if (!world_begin(w)) return true;

    // The hero walks towards the cursor, dashes with the left button and strikes by himself.
    const Thing *hero = world_thing(w, b->hero);
    const float go_x = (float)in->cursor_x / 512, go_z = (float)in->cursor_y / 512, length = sqrtf(go_x * go_x + go_z * go_z);
    const bool dash = in->buttons & BUTTON_LEFT;
    if (dash != hero->ghost) {
        world_set_text(w, b->hero, "ghost", dash ? "yes" : "no", NULL);
        world_set_text(w, b->hero, "flies", dash ? "yes" : "no", NULL);
        if (dash) world_set_text(w, b->hero, "clip", "dash", NULL);
    }
    if (length > 0.01f) {
        const float speed = dash ? 0.33f : 0.09f;
        world_move(w, b->hero, go_x / length * speed, go_z / length * speed);
        brawl_set(w, b->hero, "turn", world_turn_to(go_x, go_z), 0, 0);
    }
    const Body *me = &w->bodies[world_index(w, b->hero)];
    const float x = me->at[0], z = me->at[2];
    if (w->tick % 18 == 0) {
        uint32_t struck[32];
        const Ask foes = {.kind = "imp", .except = b->hero};
        const uint32_t count = world_arc(w, x, z, 2.2f, hero->turn, 140, &foes, struck, 32);
        for (uint32_t i = 0; i < count; i++) {
            const Body *foe = &w->bodies[world_index(w, struck[i])];
            float dx, dz;
            world_direction(world_turn_to(foe->at[0] - x, foe->at[2] - z), &dx, &dz);
            brawl_hurt(b, struck[i], dx, dz, 14);
        }
        if (count) world_freeze(w, 2), world_shake(w, 0.1f, 12);
    }

    // Every imp: towards the hero, a jump now and then, and an arrow when it sees him.
    const uint32_t last = w->next_id;
    for (uint32_t id = 0; (id = world_next(w, id)) != 0 && id < last;) {
        const uint32_t i = world_index(w, id);
        if (strcmp(w->things[i].kind, "imp") != 0) {
            if (strcmp(w->things[i].kind, "arrow") == 0 && w->things[i].flash_ticks == 0) world_remove(w, id);   // it flew for long enough
            continue;
        }
        const bool hurt = w->things[i].flash_ticks > 0;            // it flies back and does not think
        if (hurt || (!b->press && (id + w->tick) % 4 != 0)) continue;
        const Way way = world_way(w, b->work, id, b->hero);
        const float keep = b->press || id % 3 == 0 ? 1 : 4 + (float)(id % 6);
        const bool go = way.found && way.distance > keep;
        if (b->press && go) world_move(w, id, way.dx * 0.05f, way.dz * 0.05f);
        const uint32_t dice = pcg32_below(&b->random, b->press ? 400 : 100);
        const float speed = b->press ? 0 : dice == 0 ? 9 : go ? 3 : 0;
        if (!b->press || dice == 0) brawl_set(w, id, "velocity", way.dx * speed, 0, way.dz * speed);
        if (way.found) brawl_set(w, id, "turn", world_turn_to(way.dx, way.dz), 0, 0);
        const Body *imp = &w->bodies[i];
        if (dice == 1 && world_sees(w, imp->at[0], imp->at[2], x, z)) {
            const float from_x = imp->at[0], from_z = imp->at[2];
            const uint32_t arrow = world_add(w);
            if (!arrow) continue;
            world_set_text(w, arrow, "kind", "arrow", NULL);
            world_set_text(w, arrow, "sensor", "yes", NULL);
            world_set_text(w, arrow, "flies", "yes", NULL);
            brawl_set(w, arrow, "team", 2, 0, 0);
            brawl_set(w, arrow, "radius", 0.06f, 0, 0);
            brawl_set(w, arrow, "at", from_x, 1, from_z);
            brawl_set(w, arrow, "velocity", way.dx * 40, 0, way.dz * 40);
            brawl_set(w, arrow, "flash_ticks", 90, 0, 0);
        }
    }
    brawl_set(w, b->blade, "turn", world_thing(w, b->blade)->turn + 4, 0, 0);
    if (w->tick % 240 == 0) world_set_text(w, b->door, "solid", world_thing(w, b->door)->solid ? "no" : "yes", NULL);

    world_tick(w, b->work);

    for (uint32_t i = 0; i < w->touch_count; i++) {
        const Touch t = w->touches[i];
        const Thing *one = world_thing(w, t.a), *two = world_thing(w, t.b);
        if (!t.began || !one || !two) continue;
        const Thing *arrow = strcmp(two->kind, "arrow") == 0 ? two : strcmp(one->kind, "arrow") == 0 ? one : NULL;
        if (arrow) {
            const uint32_t other = arrow == two ? t.a : t.b, id = arrow->id;
            if (other == b->hero) world_freeze(w, 3), world_flash(w, 0xFF000060, 20);
            world_remove(w, id);
        } else if (one->parent == b->blade && strcmp(two->kind, "imp") == 0) brawl_hurt(b, t.b, -t.nx, -t.nz, 8);
    }
    const Ask imps = {.kind = "imp"};
    uint32_t ids[MAX_THINGS];
    if (w->tick % 30 == 0) for (uint32_t n = world_all(w, &imps, ids, MAX_THINGS); n < b->imps; n++) brawl_imp(b);
    return true;
}

static inline InputFrame brawl_input(Pcg32 *r, InputFrame last, uint32_t tick) {    // somebody who runs around and dashes
    last.tick = tick;
    if (pcg32_below(r, 40) == 0) last.cursor_x = (int16_t)(pcg32_below(r, 65536) - 32768), last.cursor_y = (int16_t)(pcg32_below(r, 65536) - 32768);
    last.buttons = last.buttons ? pcg32_below(r, 12) != 0 : pcg32_below(r, 90) == 0;
    return last;
}

// ---- for sim: the world and the few numbers beside it ----
static inline size_t brawl_save(void *state, void *dst, size_t cap) {
    Brawl *b = state;
    if (cap < 32) return 0;
    const uint64_t head[4] = {b->random.state, b->random.inc, (uint64_t)b->hero << 32 | b->door, (uint64_t)b->blade << 32 | b->hits};
    memcpy(dst, head, sizeof head);
    const size_t bytes = world_save(&b->w, (uint8_t *)dst + 32, cap - 32);
    return bytes ? bytes + 32 : 0;
}
static inline bool brawl_load(void *state, const void *src, size_t len) {
    Brawl *b = state;
    uint64_t head[4];
    if (!src || len < 32 || !world_load(&b->w, b->work, (const uint8_t *)src + 32, len - 32)) return false;
    memcpy(head, src, sizeof head);
    b->random = (Pcg32){head[0], head[1]};
    b->hero = (uint32_t)(head[2] >> 32), b->door = (uint32_t)head[2], b->blade = (uint32_t)(head[3] >> 32), b->hits = (uint32_t)head[3];
    return true;
}
static inline uint32_t brawl_sections(void *state, SimSection out[SIM_MAX_SECTIONS]) {
    Brawl *b = state;
    const uint32_t n = world_sections(&b->w, out);
    const uint64_t rest[3] = {b->random.state, b->random.inc, b->hits};
    out[n] = (SimSection){"brawl", hash_bytes(HASH_START, rest, sizeof rest)};
    return n + 1;
}
static inline SimRules brawl_rules(Brawl *b) {
    return (SimRules){.state = b, .init = brawl_start, .step = brawl_step, .save = brawl_save, .load = brawl_load, .sections = brawl_sections};
}
#endif
