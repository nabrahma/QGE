// Things: adding, removing, their properties, their parents, the camera, and what drawing asks for.
#include "world/inner.h"
#include <assert.h>
#include <string.h>

_Static_assert(sizeof(World) < 1500000, "undo and the timeline of the editor copy it often");

void world_init(World *w) {
    memset(w, 0, sizeof *w);
    w->next_id = 1;
    w->scene = *scene_default();
}

// ---- finding ----
uint32_t world_index(const World *w, uint32_t id) {
    uint32_t low = 0, high = w->count;
    while (low < high) {
        uint32_t middle = (low + high) / 2;
        if (w->ids[middle] < id) low = middle + 1;
        else high = middle;
    }
    return low < w->count && w->ids[low] == id ? low : NO_THING;
}

const Thing *world_thing(const World *w, uint32_t id) {
    uint32_t i = world_index(w, id);
    return i == NO_THING ? NULL : &w->things[i];
}

uint32_t world_next(const World *w, uint32_t id) {
    uint32_t low = 0, high = w->count;
    while (low < high) {
        uint32_t middle = (low + high) / 2;
        if (w->ids[middle] <= id) low = middle + 1;
        else high = middle;
    }
    return low < w->count ? w->ids[low] : 0;
}

uint32_t world_faded(const World *w, uint32_t id) {
    for (uint32_t i = 0; i < w->count; i++)
        if (w->bodies[i].flags & BODY_FADES && w->ids[i] > id && w->things[i].fade_from && !w->things[i].fade_ticks) return w->ids[i];
    return 0;
}

// ---- bodies ----
float world_turn_to(float dx, float dz) { return eng_atan2f(dx, dz) * 57.29577951f; }

// Quarter turns are exact, so that a wall at 90 degrees is as straight as one at 0.
void world_direction(float turn, float *dx, float *dz) {
    if (!(turn > -1e6f && turn < 1e6f)) turn = 0;
    int32_t quarters = (int32_t)(turn / 90 + (turn >= 0 ? 0.5f : -0.5f));
    float rest = (turn - (float)quarters * 90) * 0.01745329252f, s = eng_sinf(rest), c = eng_cosf(rest);
    switch (quarters & 3) {
    case 0: *dx = s; *dz = c; break;
    case 1: *dx = c; *dz = -s; break;
    case 2: *dx = -s; *dz = -c; break;
    default: *dx = -c; *dz = s; break;
    }
}

const char *parents_wrong(const World *w, uint32_t index) {
    uint32_t at = index;
    for (int depth = 0; w->things[at].parent; depth++) {
        if (depth == MAX_DEPTH) {
            // A circle never ends. A long chain does.
            for (int more = 0; more < MAX_THINGS && w->things[at].parent; more++)
                if ((at = world_index(w, w->things[at].parent)) == NO_THING) return "its parent is not in this room";
            return w->things[at].parent ? "things hang on each other in a circle" : "too many things hang on each other, at most 16";
        }
        if ((at = world_index(w, w->things[at].parent)) == NO_THING) return "its parent is not in this room";
        if (at == index) return "things hang on each other in a circle";
    }
    return NULL;
}

// How much is left of a thing that fades. The picture goes from what it was to what it is, so the last tick in which the thing is
// there has to end with nothing, or it would go out with a jump.
static float shown(const Thing *t) {
    if (t->fade_from < 2) return 1;                                // it does not fade, or it is gone at once
    return t->fade_ticks > 1 ? (float)(t->fade_ticks - 1) / (float)(t->fade_from - 1) : 0;
}

// Scales multiply and places add up over 16 parents, so both are kept where floats still count in millimetres.
static void place_of(const World *w, uint32_t index, Body *b) {
    const Thing *t = &w->things[index];
    uint32_t up = t->parent ? world_index(w, t->parent) : NO_THING;
    if (up == NO_THING) {
        memcpy(b->at, t->at, sizeof b->at);
        memcpy(b->scale, t->scale, sizeof b->scale);
        b->turn = t->turn;
        b->root = t->id;
        b->shown = shown(t);
        b->flags = (b->flags & BODY_NEW) | (t->fixed ? BODY_ROOTED : 0) | (t->hidden ? BODY_HIDDEN : 0) | (t->fade_from ? BODY_FADES : 0);
        return;
    }
    place_of(w, up, b);                                            // 16 deep at most, see parents_wrong
    float x = t->at[0] * b->scale[0], z = t->at[2] * b->scale[2], s, c;
    world_direction(b->turn, &s, &c);
    b->at[0] = clampf(b->at[0] + x * c + z * s, -4 * WORLD_FAR, 4 * WORLD_FAR);
    b->at[1] = clampf(b->at[1] + t->at[1] * b->scale[1], -4 * WORLD_FAR, 4 * WORLD_FAR);
    b->at[2] = clampf(b->at[2] + z * c - x * s, -4 * WORLD_FAR, 4 * WORLD_FAR);
    b->turn += t->turn;
    for (int i = 0; i < 3; i++) b->scale[i] = clampf(b->scale[i] * t->scale[i], 0.0001f, 1000);
    b->shown *= shown(t);
    b->flags |= BODY_STILL | (t->hidden ? BODY_HIDDEN : 0) | (t->fade_from ? BODY_FADES : 0);
}

// `at` is where a thing stands. On the ground that is the middle of its shape; in a side room the shape stands on it.
static void put_mid(const World *w, Body *b) {
    b->mid[0] = b->at[0];
    b->mid[1] = w->scene.side ? -(b->at[1] + b->half_z + b->radius) : b->at[2];
}

static uint64_t wall_hash(uint32_t id, const Body *b) {
    const float numbers[] = {b->mid[0], b->mid[1], b->sine, b->cosine, b->half_x, b->half_z, b->radius};
    const uint32_t more[] = {id, b->flags & BODY_LOW};
    return hash_bytes(hash_bytes(HASH_START, numbers, sizeof numbers), more, sizeof more) | 1;   // 0 means: no wall
}

static void put_spot(World *w, uint32_t n) {
    const Body *b = &w->bodies[w->walls[n]];
    w->wall_spots[n].x = b->mid[0];
    w->wall_spots[n].z = b->mid[1];
    w->wall_spots[n].reach = b->reach;
}

static bool is_floor(const Thing *t) { return t->floor != FLOOR_NONE && t->shape == SHAPE_BOX; }
static void list_floors(World *w) {                              // more than fit are none
    w->floor_count = 0;
    for (uint32_t i = 0; i < w->count && w->floor_count < MAX_FLOORS; i++)
        if (is_floor(&w->things[i])) w->floors[w->floor_count++] = (uint16_t)i;
}

static void list_walls(World *w) {
    w->wall_count = 0;
    for (uint32_t i = 0; i < w->count; i++) {
        if (!w->bodies[i].wall) continue;
        w->walls[w->wall_count] = (uint16_t)i;
        put_spot(w, w->wall_count++);
    }
}

// The sum of all hashes does not depend on the order in which walls came.
static void wall_changed(World *w, uint32_t index) {
    Body *b = &w->bodies[index];
    uint64_t before = b->wall;
    b->wall = b->flags & BODY_WALL ? wall_hash(w->ids[index], b) : 0;
    w->walls_hash += b->wall - before;
    if ((before != 0) != (b->wall != 0)) list_walls(w);
    if (before == b->wall || !b->wall) return;
    uint32_t low = 0, high = w->wall_count;
    while (low + 1 < high) {
        const uint32_t middle = (low + high) / 2;
        if (w->walls[middle] <= index) low = middle;
        else high = middle;
    }
    put_spot(w, low);
}

void remember(World *w, uint32_t index) {                        // from here on it glides
    const Thing *t = &w->things[index];
    Body *b = &w->bodies[index];
    memcpy(b->was, b->at, sizeof b->was);
    memcpy(b->mid_was, b->mid, sizeof b->mid_was);
    b->was_turn = b->turn;
    b->was_shown = b->shown;
    b->from = (Glide){t->pitch, t->roll, {b->scale[0], b->scale[1], b->scale[2]}, t->clip_time, t->mark_radius, t->mark_fill};
}

static void refresh_one(World *w, uint32_t index) {
    const Thing *t = &w->things[index];
    Body *b = &w->bodies[index];
    place_of(w, index, b);
    const bool there = t->shape != SHAPE_NONE && !(b->flags & BODY_FADES), solid = t->solid && there;
    if (there) b->flags |= BODY_SHAPE;
    if (solid) b->flags |= BODY_SOLID;
    else if (t->sensor && there) b->flags |= BODY_SENSOR;
    if (t->fixed) b->flags |= BODY_STILL;
    if (solid && b->flags & BODY_ROOTED) b->flags |= BODY_WALL | (t->low ? BODY_LOW : 0);
    if (t->flies) b->flags |= BODY_FLIES;
    if (t->ghost) b->flags |= BODY_GHOST;
    b->kind = hash_name(t->kind);
    b->team = t->team;
    const int deep = w->scene.side ? 1 : 2;                        // which of its sizes goes into the second direction of the plane
    if (w->scene.side) b->sine = 0, b->cosine = 1;                 // there every shape stands upright
    else world_direction(b->turn, &b->sine, &b->cosine);
    b->half_x = t->shape == SHAPE_BOX ? t->size[0] * b->scale[0] * 0.5f : 0;
    b->half_z = t->shape == SHAPE_BOX ? t->size[deep] * b->scale[deep] * 0.5f : 0;
    b->radius = t->shape == SHAPE_CIRCLE ? t->radius * (b->scale[0] > b->scale[deep] ? b->scale[0] : b->scale[deep]) : 0;
    put_mid(w, b);
    b->reach = b->radius + absf(b->half_x) + absf(b->half_z);      // a little more than the corner is away, and no root
    b->clear_of = 0;
    if (b->flags & BODY_NEW) remember(w, index);                   // it came here without a way
    wall_changed(w, index);
    bool listed = false;
    for (uint32_t n = 0; n < w->floor_count; n++) listed |= w->floors[n] == index;
    if (listed != is_floor(t)) list_floors(w);
}

void refresh_children(World *w) {
    if (!w->child_count) return;
    for (uint32_t i = 0; i < w->count; i++)
        if (w->things[i].parent) refresh_one(w, i);
}

void refresh(World *w, uint32_t index) {
    uint32_t root = w->bodies[index].root;
    refresh_one(w, index);
    if (!w->child_count) return;
    for (uint32_t i = 0; i < w->count; i++)
        if (w->things[i].parent && w->bodies[i].root == root && i != index) refresh_one(w, i);
}

void refresh_all(World *w) {
    memset(w->bodies, 0, w->count * sizeof *w->bodies);
    w->land_hash = land_hash(&w->land);
    w->walls_hash = w->land_hash;
    w->child_count = w->floor_count = 0;
    for (uint32_t i = 0; i < w->count; i++) w->ids[i] = w->things[i].id, w->child_count += w->things[i].parent != 0;
    for (uint32_t i = 0; i < w->count; i++) {
        refresh_one(w, i);
        remember(w, i);
    }
    figures_begin(w);
    list_walls(w);
    list_floors(w);
}

void body_moved(World *w, uint32_t index) {
    memcpy(w->bodies[index].at, w->things[index].at, sizeof w->bodies[index].at);
    put_mid(w, &w->bodies[index]);
    if (w->bodies[index].wall) wall_changed(w, index);
}

void body_faded(World *w, uint32_t index) {
    if (!w->things[index].parent) w->bodies[index].shown = shown(&w->things[index]);
}

// ---- adding and removing ----
uint32_t world_add(World *w) {
    if (w->count == MAX_THINGS || w->next_id > (uint32_t)THING_TABLE.props[0].high) {
        w->refused++;
        return 0;
    }
    uint32_t i = w->count++;
    w->things[i] = *thing_default();
    w->things[i].id = w->ids[i] = w->next_id++;
    memset(&w->bodies[i], 0, sizeof w->bodies[i]);
    w->bodies[i].flags = BODY_NEW;
    refresh_one(w, i);
    return w->ids[i];
}

static bool hangs_on(const World *w, uint32_t at, uint32_t index) {   // or is it
    while (at != index)
        if (!w->things[at].parent || (at = world_index(w, w->things[at].parent)) == NO_THING) return false;
    return true;
}

static void own_remove(World *w, uint32_t at);

bool world_remove(World *w, uint32_t id) {
    uint32_t index = world_index(w, id);
    if (index == NO_THING) return false;
    bool gone[MAX_THINGS];
    for (uint32_t i = 0; i < w->count; i++) gone[i] = hangs_on(w, i, index);
    uint32_t kept = 0;
    w->walls_hash = w->land_hash;
    w->child_count = 0;
    for (uint32_t i = 0; i < w->count; i++) {
        if (gone[i]) {
            for (uint32_t k = own_first(w, w->ids[i]); k < w->own_count && w->own[k].owner == w->ids[i];) own_remove(w, k);
            continue;
        }
        if (kept != i) {
            w->things[kept] = w->things[i];
            w->bodies[kept] = w->bodies[i];
            w->ids[kept] = w->ids[i];
        }
        w->walls_hash += w->bodies[kept].wall;
        w->child_count += w->things[kept].parent != 0;
        kept++;
    }
    w->count = kept;
    figures_sweep(w);
    list_walls(w);
    list_floors(w);
    return true;
}

// ---- properties ----
static Given *owner_of(World *w, uint32_t id, const PropTable **table, void **owner, uint32_t *index) {
    if (id == 0) {
        *table = &SCENE_TABLE;
        *owner = &w->scene;
        return &w->scene.given;
    }
    *index = world_index(w, id);
    if (*index == NO_THING) return NULL;
    *table = &THING_TABLE;
    *owner = &w->things[*index];
    return &w->things[*index].given;
}

PropValue world_get(const World *w, uint32_t id, uint32_t prop) {
    const PropTable *table;
    void *owner;
    uint32_t index;
    if (!owner_of((World *)w, id, &table, &owner, &index) || prop >= table->count) return (PropValue){0};
    return prop_load(&table->props[prop], owner);
}

bool world_given(const World *w, uint32_t id, uint32_t prop) {
    const PropTable *table;
    void *owner;
    uint32_t index;
    const Given *given = owner_of((World *)w, id, &table, &owner, &index);
    return given && prop < table->count && given_has(*given, prop);
}

// The one place where a property changes, and what else that means.
static bool set(World *w, uint32_t id, uint32_t prop, const PropValue *value, bool from_kind, char why[WORLD_WHY]) {
    const PropTable *table;
    void *owner;
    uint32_t index = 0;
    Given *given = owner_of(w, id, &table, &owner, &index);
    if (!given) return refuse(why, "this thing is not in the room", NULL);
    if (prop >= table->count) return refuse(why, "there is no such property", NULL);
    const Prop *p = &table->props[prop];
    if (from_kind && given_has(*given, prop)) return true;
    PropValue v = *value;
    if (!prop_check(p, &v, why)) return false;
    if (id == 0) {
        const bool side = w->scene.side;
        prop_store(p, owner, &v);
        if (!from_kind) given_put(given, prop, true);
        if (side != w->scene.side) refresh_all(w);                 // every shape is another one now
        return true;
    }
    Thing *t = owner;
    if (p->at == offsetof(Thing, id)) return refuse(why, "the id of a thing never changes", NULL);
    if (p->at == offsetof(Thing, parent)) {
        const uint32_t before = t->parent, now = (uint32_t)v.n[0];
        t->parent = now;
        const char *wrong = parents_wrong(w, index);
        for (uint32_t i = 0; i < w->count && !wrong && now; i++)   // what hangs on this thing is now deeper too
            if (w->things[i].parent && w->bodies[i].root == w->bodies[index].root) wrong = parents_wrong(w, i);
        if (wrong) {
            t->parent = before;
            return refuse(why, "parent: ", wrong, NULL);
        }
        w->child_count += (now != 0) - (uint32_t)(before != 0);
    }
    if (p->at == offsetof(Thing, clip) && !text_is(v.text, v.bytes, t->clip)) {
        figure_leaves(w, index, v.bytes > 0);
        t->clip_time = 0;
    }
    if (p->at == offsetof(Thing, fade_ticks)) {
        const int32_t now = (int32_t)v.n[0], left = t->fade_ticks, whole = t->fade_from;
        if (now == 0 || left == whole) {                           // whole again, or nothing was counted yet
            t->fade_from = now;
        } else if (now >= left) {                                  // a rule may say it in every tick, and still the thing goes
            return true;
        } else {                                                   // sooner, from what one sees now: rounded so that it never gets clearer
            const int32_t steps = ((now - 1) * (whole - 1) + left - 2) / (left - 1);
            t->fade_from = 1 + (steps > 1 ? steps : 1);
        }
    }
    prop_store(p, t, &v);
    if (!from_kind) given_put(given, prop, true);

    // Only what the body is made of. A tint or a clip changes often and touches nothing on the ground.
    static const uint16_t BODY_PROPS[] = {offsetof(Thing, kind), offsetof(Thing, parent), offsetof(Thing, at), offsetof(Thing, turn),
        offsetof(Thing, scale), offsetof(Thing, hidden), offsetof(Thing, shape), offsetof(Thing, radius), offsetof(Thing, size), offsetof(Thing, solid),
        offsetof(Thing, sensor), offsetof(Thing, fixed), offsetof(Thing, low), offsetof(Thing, flies), offsetof(Thing, ghost), offsetof(Thing, team), offsetof(Thing, fade_ticks),
        offsetof(Thing, floor)};
    for (uint32_t i = 0; i < sizeof BODY_PROPS / sizeof *BODY_PROPS; i++)
        if (BODY_PROPS[i] == p->at) { refresh(w, index); break; }
    if (p->at != offsetof(Thing, at) && p->at != offsetof(Thing, parent)) return true;
    const Body *b = &w->bodies[index];
    const float dx = b->at[0] - b->was[0], dy = b->at[1] - b->was[1], dz = b->at[2] - b->was[2];
    if (dx * dx + dy * dy + dz * dz <= 1) return true;
    for (uint32_t i = 0; i < w->count; i++)                        // a jump, not a step: nobody was on the way, for the whole family
        if (i == index || (w->things[i].parent && hangs_on(w, i, index))) remember(w, i);
    return true;
}

bool world_set(World *w, uint32_t id, uint32_t prop, const PropValue *value, char why[WORLD_WHY]) { return set(w, id, prop, value, false, why); }
bool world_set_from_kind(World *w, uint32_t id, uint32_t prop, const PropValue *value, char why[WORLD_WHY]) { return set(w, id, prop, value, true, why); }

bool world_reset(World *w, uint32_t id, uint32_t prop) {
    const PropTable *table;
    void *owner;
    uint32_t index;
    Given *given = owner_of(w, id, &table, &owner, &index);
    if (!given || prop >= table->count) return false;
    const PropValue v = prop_load(&table->props[prop], id ? (const void *)thing_default() : scene_default());
    given_put(given, prop, false);
    return set(w, id, prop, &v, true, NULL);
}

bool world_set_text(World *w, uint32_t id, const char *name, const char *text, char why[WORLD_WHY]) {
    const PropTable *table = id ? &THING_TABLE : &SCENE_TABLE;
    int32_t prop = prop_find(table, name, (uint32_t)strlen(name));
    PropValue v;
    if (prop < 0) return refuse(why, "there is no property called ", name, NULL);
    return prop_from_text(&table->props[prop], text, (uint32_t)strlen(text), &v, why) && world_set(w, id, (uint32_t)prop, &v, why);
}

// ---- own fields ----
// The list is sorted by owner, and the texts lie in the order of the list: name, zero, value, zero.
uint32_t own_first(const World *w, uint32_t owner) {
    uint32_t low = 0, high = w->own_count;
    while (low < high) {
        uint32_t middle = (low + high) / 2;
        if (w->own[middle].owner < owner) low = middle + 1;
        else high = middle;
    }
    return low;
}

static uint32_t own_end(const World *w, uint32_t at) { return at + 1 < w->own_count ? w->own[at + 1].text : w->own_bytes; }

static void own_remove(World *w, uint32_t at) {
    uint32_t from = w->own[at].text, end = own_end(w, at), bytes = end - from;
    memmove(w->own_text + from, w->own_text + end, w->own_bytes - end);
    memset(w->own_text + w->own_bytes - bytes, 0, bytes);
    w->own_bytes -= bytes;
    w->own_count--;
    memmove(&w->own[at], &w->own[at + 1], (w->own_count - at) * sizeof *w->own);
    memset(&w->own[w->own_count], 0, sizeof *w->own);
    for (uint32_t i = at; i < w->own_count; i++) w->own[i].text -= bytes;
}

bool own_insert(World *w, uint32_t before, uint32_t owner, uint8_t what, const char *name, uint32_t name_bytes, const char *value, uint32_t value_bytes) {
    uint32_t bytes = name_bytes + value_bytes + 2;
    if (w->own_count == MAX_OWN || OWN_TEXT - w->own_bytes < bytes) return false;
    uint32_t text = before < w->own_count ? w->own[before].text : w->own_bytes;
    memmove(w->own_text + text + bytes, w->own_text + text, w->own_bytes - text);
    memmove(&w->own[before + 1], &w->own[before], (w->own_count - before) * sizeof *w->own);
    char *to = w->own_text + text;
    memcpy(to, name, name_bytes);
    to[name_bytes] = 0;
    memcpy(to + name_bytes + 1, value, value_bytes);
    to[bytes - 1] = 0;
    w->own_bytes += bytes;
    w->own_count++;
    memset(&w->own[before], 0, sizeof *w->own);
    w->own[before].owner = owner;
    w->own[before].text = text;
    w->own[before].what = what;
    for (uint32_t i = before + 1; i < w->own_count; i++) w->own[i].text += bytes;
    return true;
}

bool world_own(const World *w, uint32_t id, uint32_t nth, OwnField *out) {
    for (uint32_t i = own_first(w, id); i < w->own_count && w->own[i].owner == id; i++) {
        if (w->own[i].what != OWN_FIELD || nth-- > 0) continue;
        out->name = w->own_text + w->own[i].text;
        out->value = out->name + strlen(out->name) + 1;
        return true;
    }
    return false;
}

bool world_set_own(World *w, uint32_t id, const char *name, const char *value, char why[WORLD_WHY]) {
    if (id == NO_THING || (id && world_index(w, id) == NO_THING)) return refuse(why, "this thing is not in the room", NULL);
    const uint32_t name_bytes = (uint32_t)strlen(name);
    if (!name_ok(name, name_bytes)) return refuse(why, "a field needs a name of letters, digits and _, at most 31", NULL);
    if (prop_find(id ? &THING_TABLE : &SCENE_TABLE, name, name_bytes) >= 0) return refuse(why, name, " is a property, not a field of its own", NULL);
    uint32_t value_bytes = value ? (uint32_t)strlen(value) : 0;
    while (value_bytes && (value[0] == ' ' || value[0] == '\t')) value++, value_bytes--;
    while (value_bytes && (value[value_bytes - 1] == ' ' || value[value_bytes - 1] == '\t')) value_bytes--;
    if (value_bytes >= OWN_VALUE) return refuse(why, name, " is too long: at most 255 bytes", NULL);
    if (value && !line_ok(value, value_bytes)) return refuse(why, name, " has characters that no text may have", NULL);

    uint32_t at = own_first(w, id);
    while (at < w->own_count && w->own[at].owner == id && !(w->own[at].what == OWN_FIELD && strcmp(w->own_text + w->own[at].text, name) == 0)) at++;
    const bool there = at < w->own_count && w->own[at].owner == id;
    if (!value) {
        if (there) own_remove(w, at);
        return true;
    }
    const uint32_t old = there ? own_end(w, at) - w->own[at].text : 0;
    if ((!there && w->own_count == MAX_OWN) || OWN_TEXT - w->own_bytes + old < name_bytes + value_bytes + 2) {
        w->refused++;
        return refuse(why, "the room is full: no more fields fit", NULL);
    }
    char kept[OWN_VALUE];                                          // the value may be a text of this very list
    if (value_bytes) memcpy(kept, value, value_bytes);
    char kept_name[OWN_NAME];
    memcpy(kept_name, name, name_bytes);
    if (there) own_remove(w, at);
    return own_insert(w, at, id, OWN_FIELD, kept_name, name_bytes, kept, value_bytes);
}

// ---- the camera ----
static uint32_t followed(const World *w) {
    if (w->camera.follow) return world_index(w, w->camera.follow);
    const char *who = w->scene.camera_follow;
    if (!who[0]) return NO_THING;
    for (uint32_t i = 0; i < w->count; i++)
        if (strcmp(w->things[i].name, who) == 0) return i;
    const uint32_t kind = hash_name(who);
    for (uint32_t i = 0; i < w->count; i++)
        if (w->bodies[i].kind == kind && strcmp(w->things[i].kind, who) == 0) return i;
    return NO_THING;
}

uint32_t world_followed(const World *w) {
    const uint32_t who = followed(w);
    return who == NO_THING ? 0 : w->ids[who];
}

// ---- floors ----
static float mix(float a, float b, float alpha) { return alpha >= 1 ? b : a + (b - a) * alpha; }
float world_floor(const World *w, float x, float z, bool steps, float slope[2]) {
    float best = 0;
    bool any = false;
    if (slope) slope[0] = slope[1] = 0;
    for (uint32_t n = 0; n < w->floor_count; n++) {
        const Body *b = &w->bodies[w->floors[n]];
        const Thing *t = &w->things[w->floors[n]];
        const float dx = x - b->at[0], dz = z - b->at[2];
        if (absf(dx) > b->reach || absf(dz) > b->reach || (b->flags & BODY_HIDDEN)) continue;
        const float across = dx * b->cosine - dz * b->sine, deep = dx * b->sine + dz * b->cosine;       // in the frame of the box
        if (absf(across) > b->half_x || absf(deep) > b->half_z) continue;
        const float high = t->size[1] * b->scale[1], whole = 2 * b->half_z;
        float up = high, rise = 0;                                 // rise: for a metre towards its back
        if (t->floor != FLOOR_FLAT && whole > 0) {
            float part = (b->half_z - deep) / whole;               // 0 at the front, 1 at the back
            rise = high / whole;
            if (steps && t->floor == FLOOR_STAIRS) {
                const int32_t wanted = (int32_t)(high / 0.2f + 0.5f), count = wanted < 1 ? 1 : wanted;       // 20 cm each, as in a house
                const float at = part * (float)count, step = at < (float)count ? (float)(int32_t)at : (float)(count - 1), in = clampf((at - step) * 4, 0, 1);
                part = (step + in * in * (3 - 2 * in)) / (float)count;
                rise = 0;
            }
            up = high * part;
        }
        if (any && b->at[1] + up <= best) continue;
        any = true;
        best = b->at[1] + up;
        if (slope) slope[0] = -rise * b->sine, slope[1] = -rise * b->cosine;
    }
    return best;
}

// How much higher it is than its y says, because of the ground that it, or whatever it hangs on, stands on. What is fixed was put where
// it is and does not follow the ground, and neither does scenery: what has no kind and no clip, and is neither solid nor a sensor.
static float lift_of(const World *w, uint32_t index, float alpha) {
    if (!w->floor_count || w->scene.side || w->bodies[index].flags & BODY_ROOTED) return 0;
    const uint32_t root = w->things[index].parent ? world_index(w, w->bodies[index].root) : index;
    if (root == NO_THING || is_floor(&w->things[root])) return 0;
    const Thing *t = &w->things[root];
    if (!t->kind[0] && !t->clip[0] && !(w->bodies[root].flags & (BODY_SOLID | BODY_SENSOR))) return 0;
    const Body *b = &w->bodies[root];
    return world_floor(w, mix(b->was[0], b->at[0], alpha), mix(b->was[2], b->at[2], alpha), false, NULL);
}

// Half of what the picture shows across and up, where the camera looks. A picture is 16 by 9 there; a wider window shows more.
static void half_seen(const World *w, float *across, float *up) {
    const float half = w->scene.camera_angle * 0.5f * 0.01745329252f;
    *up = w->scene.camera_distance * eng_sinf(half) / eng_cosf(half);
    *across = *up * (16.0f / 9);
}

// So that nothing outside of this shows. What is smaller than the picture is in the middle of it.
static float inside(float at, float low, float high, float half) {
    return high - low <= 2 * half ? (low + high) * 0.5f : clampf(at, low + half, high - half);
}

// In a side room: ahead of whom it follows, at the height where he last stood, and never past the edge of the land or of a zone.
static void side_goal(const World *w, uint32_t who, float goal[3]) {
    const Scene *s = &w->scene;
    const Camera *c = &w->camera;
    if (who != NO_THING) {
        goal[0] += c->ahead;
        if (c->placed) goal[1] += c->level - w->bodies[who].at[1];
    }
    if (!s->camera_inside) return;
    float low[2] = {(float)w->land.x, (float)w->land.y}, high[2] = {low[0] + (float)w->land.w, low[1] + (float)w->land.h}, across, up, least = 1e18f;
    bool any = w->land.w > 0;
    for (uint32_t i = 0; i < w->count && who != NO_THING; i++) {   // the smallest zone that he is in
        const Body *b = &w->bodies[i], *me = &w->bodies[who];
        if (!w->things[i].camera_zone || w->things[i].shape != SHAPE_BOX || absf(me->mid[0] - b->mid[0]) > b->half_x || absf(me->mid[1] - b->mid[1]) > b->half_z) continue;
        if (b->half_x * b->half_z >= least) continue;
        least = b->half_x * b->half_z;
        any = true;
        low[0] = b->mid[0] - b->half_x, high[0] = b->mid[0] + b->half_x, low[1] = -b->mid[1] - b->half_z, high[1] = -b->mid[1] + b->half_z;
    }
    if (!any) return;
    half_seen(w, &across, &up);
    goal[0] = inside(goal[0], low[0], high[0], across);
    goal[1] = inside(goal[1], low[1], high[1], up);
}

// Where the camera would be if it had no weight.
static void camera_goal(const World *w, float goal[3]) {
    const Scene *s = &w->scene;
    const uint32_t who = followed(w);
    for (int i = 0; i < 3; i++) goal[i] = s->camera_at[i] + (who == NO_THING ? 0 : w->bodies[who].at[i] + (i == 1 ? lift_of(w, who, 1) : 0));
    if (s->side) side_goal(w, who, goal);
    for (int i = 0; i < 3; i++) {
        const bool other = i == 2;                                 // y grows away from the camera for who wrote the room, and z towards it here
        const float low = s->camera_low[i], high = s->camera_high[i];
        goal[i] = other ? (goal[i] > low ? low : goal[i]) : goal[i] < low ? low : goal[i];
        goal[i] = other ? (goal[i] < high ? high : goal[i]) : goal[i] > high ? high : goal[i];
    }
}

void camera_remember(World *w) {
    const Scene *s = &w->scene;
    const float view[4] = {s->camera_distance, s->side ? 0 : s->camera_pitch, s->side ? 0 : s->camera_turn, s->camera_angle};
    memcpy(w->camera.was, w->camera.at, sizeof w->camera.was);
    memcpy(w->camera.view_was, view, sizeof view);
}

void camera_begin(World *w) {
    Camera *c = &w->camera;
    camera_remember(w);
    if (c->slow_left > 0 && --c->slow_left == 0) c->slow = c->slow_ticks = 0;
    if (c->shake_left > 0 && --c->shake_left == 0) c->shake = c->shake_turn = 0, c->shake_ticks = 0, c->shake_along = false;
    if (c->flash_left > 0 && --c->flash_left == 0) c->flash = 0, c->flash_ticks = 0;
}

// A spring without swing: it starts gently because it has a speed, and never shoots past. The fraction stands for e^-x
// (Game Programming Gems 4, 1.10), so plain arithmetic is enough.
void camera_tick(World *w) {
    Camera *c = &w->camera;
    const Scene *s = &w->scene;
    float to[3];
    const uint32_t who = s->side ? followed(w) : NO_THING;
    if (who != NO_THING) {                                         // before the goal, which asks for both
        const Thing *t = &w->things[who];
        const float vx = t->velocity[0], wish = absf(vx) < 0.5f ? c->ahead > 0 ? s->camera_ahead : c->ahead < 0 ? -s->camera_ahead : 0 : vx > 0 ? s->camera_ahead : -s->camera_ahead;
        const float pace = 0.05f * (s->camera_ahead + 0.1f), y = w->bodies[who].at[1];
        c->ahead = c->placed ? c->ahead + clampf(wish - c->ahead, -pace, pace) : wish;
        if (!c->placed || t->contact & CONTACT_GROUND || t->flies) c->level = clampf(y, -8 * WORLD_FAR, 8 * WORLD_FAR);
        else c->level = clampf(c->level, y - s->camera_loose, y + s->camera_loose);
    }
    camera_goal(w, to);
    const float omega = s->camera_soft > TICK * 0.1f ? 2 / s->camera_soft : 0,   // shorter is glued: 2 / 1e-40 would be endless
                x = omega * TICK, fade = 1 / (1 + x + 0.48f * x * x + 0.235f * x * x * x);
    for (int i = 0; i < 3; i++) {
        const float goal = to[i];
        if (!c->placed || omega == 0) {
            c->at[i] = goal;
            c->speed[i] = 0;
            if (!c->placed) c->was[i] = goal;
            continue;
        }
        float away = c->at[i] - goal, step = (c->speed[i] + omega * away) * TICK;
        c->speed[i] = clampf((c->speed[i] - omega * step) * fade, -1e6f, 1e6f);
        c->at[i] = clampf(goal + (away + step) * fade, -8 * WORLD_FAR, 8 * WORLD_FAR);
    }
    c->placed = true;
}

void world_follow(World *w, uint32_t id) { w->camera.follow = id; }

enum { FEEL_TICKS = 3600 };                                        // nothing of this lasts longer than a minute
static int32_t ticks_ok(int32_t ticks) { return ticks < 0 ? 0 : ticks > FEEL_TICKS ? FEEL_TICKS : ticks; }

static float shake_now(const Camera *c, int32_t left) {
    if (left <= 0) return 0;
    float part = (float)left / (float)c->shake_ticks;
    return c->shake * part * part;
}

static void shake(World *w, float metres, int32_t ticks, bool along, float turn) {
    Camera *c = &w->camera;
    ticks = ticks_ok(ticks);
    if (!(metres > 0) || ticks == 0 || metres <= shake_now(c, c->shake_left)) return;
    c->shake = metres > 100 ? 100 : metres;
    c->shake_left = c->shake_ticks = ticks;
    c->shake_along = along;
    c->shake_turn = along ? turn : 0;
}
void world_shake(World *w, float metres, int32_t ticks) { shake(w, metres, ticks, false, 0); }
void world_shake_along(World *w, float metres, int32_t ticks, float turn) { shake(w, metres, ticks, turn > -1e6f && turn < 1e6f, turn); }

void world_freeze(World *w, int32_t ticks) {
    ticks = ticks_ok(ticks);
    if (ticks > w->camera.freeze) w->camera.freeze = ticks;
}

void world_flash(World *w, uint32_t color, int32_t ticks) {
    Camera *c = &w->camera;
    ticks = ticks_ok(ticks);
    c->flash = ticks ? color : 0;
    c->flash_left = c->flash_ticks = ticks;
}

void world_slow(World *w, float factor, int32_t ticks) {
    Camera *c = &w->camera;
    ticks = ticks_ok(ticks);
    const int32_t slow = !(factor > 0.1f) ? 100 : factor >= 1 ? 1000 : (int32_t)(factor * 1000 + 0.5f);
    const bool any = slow < 1000 && ticks > 0;
    c->slow = any ? slow : 0;
    c->slow_left = c->slow_ticks = any ? ticks : 0;
}
uint32_t world_pace(const World *w) {
    const Camera *c = &w->camera;
    const int32_t rise = c->slow_ticks / 4 + 1, left = c->slow_left < rise ? c->slow_left : rise;      // one more than there are, so that the first of them is faster
    return c->slow_left > 0 ? (uint32_t)(1000 - (1000 - c->slow) * left / rise) : 1000;
}

// ---- for drawing ----
static float mix_turn(float a, float b, float alpha) {             // the short way round
    float by = b - a;
    by -= 360 * (float)(int32_t)(by / 360);
    by = by > 180 ? by - 360 : by < -180 ? by + 360 : by;
    return alpha >= 1 ? b : a + by * alpha;
}

Place world_place(const World *w, uint32_t index, float alpha) {
    const Thing *t = &w->things[index];
    const Body *b = &w->bodies[index];
    const Glide *from = &b->from;
    const float own = b->flags & BODY_NEW ? 1 : alpha;             // who came in this step is what it was made, whatever was set last
    Place p = {.turn = mix_turn(b->was_turn, b->turn, alpha), .pitch = mix_turn(from->pitch, t->pitch, own), .roll = mix_turn(from->roll, t->roll, own),
               .shown = mix(b->was_shown, b->shown, alpha), .clip_time = clip_between(from->clip_time, t->clip_time, t->clip_speed, t->clip_length, t->clip_loop, own),
               .mark_radius = mix(from->mark_radius, t->mark_radius, own), .mark_fill = mix(from->mark_fill, t->mark_fill, own), .hidden = b->flags & BODY_HIDDEN};
    for (int i = 0; i < 3; i++) {
        p.at[i] = mix(b->was[i], b->at[i], alpha);
        p.scale[i] = mix(from->scale[i], b->scale[i], own);
    }
    p.at[1] += lift_of(w, index, alpha);
    return p;
}

// How far a shake with a direction is out there when `left` steps remain. All of it at once, then to the other side and back in eight
// steps, always weaker, and at rest in the last one: the picture never jumps back.
static float shake_way(const Camera *c, int32_t left) {
    const float part = c->shake_ticks > 1 ? (float)(left - 1) / (float)(c->shake_ticks - 1) : 1;
    return c->shake * part * part * ((float)cos_q15((uint16_t)((c->shake_ticks - left) * 8192)) / 32768);
}
// One without: another direction in every step, the same one every time.
static void shake_at(const Camera *c, int32_t left, float *right, float *up) {
    const int32_t mixed[2] = {left, c->shake_ticks};
    const uint16_t angle = (uint16_t)(hash_bytes(HASH_START, mixed, sizeof mixed) >> 24);
    const float strength = shake_now(c, left) / 32768;
    *right = strength * (float)cos_q15(angle);
    *up = strength * (float)sin_q15(angle);
}

float world_shaking(const World *w) { return shake_now(&w->camera, w->camera.shake_left); }

WorldView world_view(const World *w, float alpha) {
    const Camera *c = &w->camera;
    const Scene *s = &w->scene;
    const float *was = c->view_was, glide = c->placed ? alpha : 1;
    WorldView v = {.distance = mix(was[0], s->camera_distance, glide), .pitch = mix(was[1], s->side ? 0 : s->camera_pitch, glide), .turn = mix_turn(was[2], s->side ? 0 : s->camera_turn, glide),
                   .angle = mix(was[3], s->camera_angle, glide), .flat = s->camera_flat};
    if (!c->placed) camera_goal(w, v.at);                          // no step yet: where the first one will put it
    for (int i = 0; i < 3 && c->placed; i++) v.at[i] = mix(c->was[i], c->at[i], alpha);
    const bool begins = c->shake_left == c->shake_ticks;           // in this step: it comes from nowhere
    if (c->shake_along) {
        world_direction(c->shake_turn, &v.push[0], &v.push[1]);
        const float way = mix(begins ? 0 : shake_way(c, c->shake_left + 1), shake_way(c, c->shake_left), alpha);
        v.push[0] *= way, v.push[1] *= way;
        if (s->side) v.right = v.push[0], v.up = -v.push[1], v.push[0] = v.push[1] = 0;      // on that wall: across and up
    } else {
        float right[2], up[2];
        shake_at(c, c->shake_left + 1, &right[0], &up[0]);
        shake_at(c, c->shake_left, &right[1], &up[1]);
        if (begins) right[0] = up[0] = 0;
        v.right = mix(right[0], right[1], alpha);
        v.up = mix(up[0], up[1], alpha);
    }
    const float left = (float)c->flash_left + (alpha < 1 ? 1 - alpha : 0), whole = (float)c->flash_ticks;
    if (c->flash_left > 0) v.flash = (c->flash & 0xFFFFFF00u) | (uint32_t)((float)(c->flash & 255) * (left < whole ? left : whole) / whole);
    return v;
}

int32_t thing_frame(const Thing *t, float turn, float camera_turn) {
    int32_t frame = t->frame;
    if (t->frames > 1) {
        float at = t->clip_time * t->frame_rate;
        int32_t n = at < 1e9f ? (int32_t)at : 0;
        frame += t->clip_loop ? n % t->frames : n < t->frames ? n : t->frames - 1;
    }
    if (t->directions > 1) {
        float away = turn - camera_turn;                           // 0: it looks into the camera
        away -= 360 * (float)(int32_t)(away / 360);
        if (away < 0) away += 360;
        frame += (int32_t)(away * (float)t->directions / 360 + 0.5f) % t->directions * t->frames;
    }
    return frame % (t->columns * t->rows);
}
