// What one can do with the things of a scene: adding, copying, deleting, renaming, hanging one on another. Every function here
// is one step of undo, and works with the mouse, with the keyboard and from a menu.
#include "editor/ed.h"
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static const float ASIDE = 0.5f;                           // metres: a copy that lies exactly on the other one cannot be seen

static const char *whom(const World *w, const uint32_t *ids, uint32_t count, char *out, size_t cap) {
    if (count == 1) ed_thing_name(w, world_index(w, ids[0]), out, cap);
    else ed_text(out, cap, "%u things", count);
    return out;
}
static uint32_t family_of(const World *w, const uint32_t *tops, uint32_t count, uint32_t out[MAX_THINGS]) {              // they, and whatever hangs on them, by rising id
    static bool in[MAX_THINGS];
    uint32_t found = 0;
    memset(in, 0, sizeof in);
    for (uint32_t i = 0; i < count; i++) in[world_index(w, tops[i])] = true;
    for (uint32_t i = 0; i < w->count; i++) {
        for (uint32_t up = i; !in[i] && w->things[up].parent;) {
            up = world_index(w, w->things[up].parent);
            in[i] = in[up];
        }
        if (in[i]) out[found++] = w->things[i].id;
    }
    return found;
}

// ---- copies ----
static uint32_t copy_of[MAX_THINGS];                       // the new id of who[i]

// Copies these things, everything that was given to them and their own fields, into `to`: another room, or the same one. Whose
// parent stays behind keeps it in the same room, and stands in another one where it stood in the first. All of it, or false: then
// `why` says what did not fit, and `to` is half done.
static bool copy_things(const World *from, const uint32_t *who, uint32_t count, World *to, char why[WORLD_WHY]) {
    static const PropValue NOBODY = {{0}, NULL, 0};
    const uint32_t parent = (uint32_t)prop_find(&THING_TABLE, "parent", 6);
    if (to->count + count > MAX_THINGS) return ed_copy(why, WORLD_WHY, "a scene has at most 1,024 things"), false;
    for (uint32_t i = 0; i < count; i++)
        if (!(copy_of[i] = world_add(to))) return ed_copy(why, WORLD_WHY, "the numbers of its things are used up"), false;
    for (uint32_t i = 0; i < count; i++) {
        for (uint32_t p = 1; p < THING_TABLE.count; p++) { // 0 is the id
            if (p == parent || !world_given(from, who[i], p)) continue;
            const PropValue v = world_get(from, who[i], p);
            if (!world_set(to, copy_of[i], p, &v, why)) return false;
        }
        OwnField field;
        for (uint32_t n = 0; world_own(from, who[i], n, &field); n++) {
            char name[OWN_NAME], value[OWN_VALUE];         // `from` may be `to`, whose texts move
            ed_copy(name, sizeof name, field.name);
            ed_copy(value, sizeof value, field.value);
            if (!world_set_own(to, copy_of[i], name, value, why)) return false;
        }
    }
    for (uint32_t i = 0; i < count; i++) {                 // now that everybody is there
        const uint32_t up = world_thing(from, who[i])->parent;
        if (!up) continue;
        PropValue v = NOBODY;
        for (uint32_t k = 0; k < count; k++)
            if (who[k] == up) v.n[0] = copy_of[k];
        if (v.n[0] == 0 && from == to) v.n[0] = up;
        if (v.n[0] != 0) {
            if (!world_set(to, copy_of[i], parent, &v, why)) return false;
        } else {
            const Body *b = &from->bodies[world_index(from, who[i])];
            ed_set(to, copy_of[i], "at", (double)b->at[0], (double)b->at[1], (double)b->at[2]);
            ed_set(to, copy_of[i], "turn", (double)b->turn, 0, 0);
            ed_set(to, copy_of[i], "scale", (double)b->scale[0], (double)b->scale[1], (double)b->scale[2]);
        }
    }
    return true;
}
static bool copy_remarks(const char *text, size_t bytes, const World *from, const uint32_t *who, uint32_t count, World *to, char why[WORLD_WHY]) {
    for (uint32_t i = 0; i < count; i++)
        if (!scene_copy_remarks(text, bytes, from, who[i], to, copy_of[i])) return ed_copy(why, WORLD_WHY, "the room is full: no more remarks fit"), false;
    return true;
}
static void refuse(Editor *e, const char *what, const char *why) {
    char text[WORLD_WHY + 40];
    ed_text(text, sizeof text, "%s: %s", what, why[0] ? why : "that is not possible");
    ed_status(e, SAY_BAD, text);
}

// Two things of one name: qge.find would only ever see the first. For things that are new in the open room, before
// ed_scene_done. The name may come from the kind, such as that of a hero; then nobody has typed it, and it is said.
void ed_own_name(Editor *e, uint32_t id) {
    World *w = e->scene.world;
    const Thing *t = world_thing(w, id);
    if (!t->name[0]) return;
    char base[THING_NAME], name[THING_NAME], text[MESSAGE_BYTES];
    const bool of_kind = !world_given(w, id, (uint32_t)prop_find(&THING_TABLE, "name", 4));
    ed_copy(base, sizeof base, t->name);
    size_t n = strlen(base);
    uint32_t number = 2;
    while (n > 1 && base[n - 1] >= '0' && base[n - 1] <= '9') n--;                               // "door 2" becomes "door 3"
    const bool counted = n > 1 && n < strlen(base) && base[n - 1] == ' ';
    if (counted) number = (uint32_t)strtoul(base + n, NULL, 10) % 100000 + 1, base[n - 1] = 0;
    ed_copy(name, sizeof name, t->name);
    for (;; number++) {
        bool taken = false;
        for (uint32_t i = 0; i < w->count; i++) taken |= w->things[i].id != id && strcmp(w->things[i].name, name) == 0;
        if (!taken) break;
        char end[16];
        ed_text(end, sizeof end, " %u", number);
        ed_copy(name, sizeof name - strlen(end), base);
        ed_join(name, sizeof name, name, end, "");
    }
    if (strcmp(name, t->name) == 0) return;
    ed_text(text, sizeof text, "Called %s, because there is a %s already. Scripts that look for %s find the first one", name, t->name, t->name);
    if (world_set_text(w, id, "name", name, NULL) && of_kind) ed_status(e, SAY_NOTE, text);
}

static void aside(World *w, const uint32_t *tops, uint32_t count, float by) {
    for (uint32_t i = 0; i < count; i++) {
        const uint32_t index = world_index(w, tops[i]);
        const float *now = w->bodies[index].at, room[3] = {now[0] + by, now[1], now[2] + by};
        float at[3];
        ed_place_in(w, w->things[index].parent, room, at);
        ed_set(w, tops[i], "at", (double)at[0], (double)at[1], (double)at[2]);
    }
}
static void choose_only(Editor *e, const uint32_t *ids, uint32_t count) {
    ed_choose(e, 0, false);
    for (uint32_t i = 0; i < count; i++) ed_choose(e, ids[i], true);
}
static void room_full(Editor *e) { ed_status(e, SAY_BAD, "This room is full: a scene has at most 1,024 things"); }

bool ed_copies(Editor *e, char *name, size_t cap) {
    static uint32_t tops[MAX_THINGS], who[MAX_THINGS];
    char why[WORLD_WHY] = "";
    ed_scene_begin(e);
    World *w = e->scene.world;
    const uint32_t count = ed_tops(w, ed_scene(e), tops), all = family_of(w, tops, count, who);
    whom(w, tops, count, name, cap);
    if (!copy_things(w, who, all, w, why)) {
        ed_scene_cancel(e);
        refuse(e, "Not duplicated", why);
        return false;
    }
    for (uint32_t i = 0; i < count; i++)
        for (uint32_t k = 0; k < all; k++)
            if (who[k] == tops[i]) { tops[i] = copy_of[k]; break; }
    ed_give_kinds(e, w);
    for (uint32_t i = 0; i < all; i++) ed_own_name(e, copy_of[i]);
    choose_only(e, tops, count);
    return true;
}
void ed_duplicate(Editor *e) {
    const SceneTab *t = ed_scene(e);
    char name[ASSET_NAME + 16];
    if (!t->chosen_count || !ed_copies(e, name, sizeof name)) return;
    aside(e->scene.world, t->chosen, t->chosen_count, ASIDE);
    ed_scene_done(e, "duplicated %s", name);
}

// Into the clipboard as a scene file of its own: it can be pasted into another scene, into a text, or sent to somebody.
bool ed_copy_things(Editor *e) {
    static uint32_t tops[MAX_THINGS], who[MAX_THINGS];
    SceneView *s = &e->scene;
    const SceneTab *t = ed_scene(e);
    char name[ASSET_NAME + 16], text[ASSET_NAME + 32], why[WORLD_WHY] = "";
    const TextDoc *d = &ed_tab(e)->doc;
    if (!t->chosen_count) return false;
    const uint32_t count = ed_tops(s->world, t, tops), all = family_of(s->world, tops, count, who);
    world_init(s->spare);
    if (!copy_things(s->world, who, all, s->spare, why) || !copy_remarks(d->text, d->length, s->world, who, all, s->spare, why)) return refuse(e, "Not copied", why), false;
    const size_t n = scene_write(s->spare, s->text, SCENE_CAP - 1);
    if (!n) return refuse(e, "Not copied", "it is too much for the clipboard"), false;
    s->text[n] = 0;
    plat_copy_text(s->text);
    ed_text(text, sizeof text, "Copied %s", whom(s->world, tops, count, name, sizeof name));
    ed_status(e, SAY_NOTE, text);
    return true;
}

void ed_paste_things(Editor *e) {
    static uint32_t who[MAX_THINGS], tops[MAX_THINGS];
    static const char HEAD_LINE[] = "qge scene 1\n\n";
    SceneView *s = &e->scene;
    SceneError error;
    char why[MESSAGE_BYTES], name[ASSET_NAME + 16], no[WORLD_WHY] = "";
    const char *text = plat_paste_text();
    size_t n = text ? strlen(text) : 0;
    if (!n) return;
    if (n + sizeof HEAD_LINE > SCENE_CAP) n = 0;
    const char *thing = n ? strstr(text, "[thing]") : NULL;                                      // a part of a scene file may have no first line
    const bool whole = n && strncmp(text, "qge scene", 9) == 0;
    size_t at = 0;
    if (thing && !whole) memcpy(s->text, HEAD_LINE, at = sizeof HEAD_LINE - 1);
    if (thing) memcpy(s->text + at, text, n), n = ed_plain(s->text, at + n);
    const bool read = thing && scene_read(s->spare, s->work, s->text, n, &error);
    if (!read || !s->spare->count) {                       // the only [thing] may stand in a remark
        if (thing && !read) ed_text(why, sizeof why, "Not pasted: %s", error.message);
        ed_status(e, SAY_BAD, thing && !read ? why : "There are no things in the clipboard");
        return;
    }
    ed_scene_begin(e);
    World *w = s->world;
    uint32_t count = 0;
    for (uint32_t i = 0; i < s->spare->count; i++) who[i] = s->spare->things[i].id;
    if (!copy_things(s->spare, who, s->spare->count, w, no) || !copy_remarks(s->text, n, s->spare, who, s->spare->count, w, no)) {
        ed_scene_cancel(e);
        refuse(e, "Not pasted", no);
        return;
    }
    ed_give_kinds(e, w);
    for (uint32_t i = 0; i < s->spare->count; i++) {
        ed_own_name(e, copy_of[i]);
        if (!s->spare->things[i].parent) tops[count++] = copy_of[i];
    }
    for (int tries = 0; tries < 64; tries++) {             // back into the same room: not exactly on the first ones
        const float *now = w->bodies[world_index(w, tops[0])].at;
        bool clear = true;
        for (uint32_t i = 0; i < w->count && clear; i++) {
            if (w->things[i].id >= copy_of[0]) break;      // only those that were there before
            clear = hypotf(w->bodies[i].at[0] - now[0], w->bodies[i].at[2] - now[2]) > 0.01f || strcmp(w->things[i].model, world_thing(w, tops[0])->model) != 0;
        }
        if (clear) break;
        aside(w, tops, count, ASIDE);
    }
    choose_only(e, tops, count);
    ed_scene_done(e, "pasted %s", whom(w, tops, count, name, sizeof name));
}

void ed_delete_things(Editor *e) {
    static uint32_t tops[MAX_THINGS];
    const SceneTab *t = ed_scene(e);
    if (!t->chosen_count) return;
    char name[ASSET_NAME + 16];
    ed_scene_begin(e);
    World *w = e->scene.world;
    const uint32_t count = ed_tops(w, t, tops);
    whom(w, tops, count, name, sizeof name);
    for (uint32_t i = 0; i < count; i++) world_remove(w, tops[i]);
    ed_scene_done(e, "deleted %s", name);
}

void ed_hide_things(Editor *e, uint32_t id) {              // this one, or all that are chosen (0): as the last of them is not
    const SceneTab *t = ed_scene(e);
    const uint32_t first = id ? id : t->chosen_count ? t->chosen[t->chosen_count - 1] : 0;
    if (!first) return;
    char name[ASSET_NAME + 16];
    ed_scene_begin(e);
    World *w = e->scene.world;
    const bool hide = !world_thing(w, first)->hidden;
    if (id) ed_set(w, id, "hidden", hide, 0, 0);
    else for (uint32_t i = 0; i < t->chosen_count; i++) ed_set(w, t->chosen[i], "hidden", hide, 0, 0);
    ed_scene_done(e, hide ? "hid %s" : "showed %s", whom(w, id ? &id : t->chosen, id ? 1 : t->chosen_count, name, sizeof name));
}

void ed_show_hidden(Editor *e) {
    static uint32_t ids[MAX_THINGS];
    char name[ASSET_NAME + 16];
    uint32_t count = 0;
    ed_scene_begin(e);
    World *w = e->scene.world;
    for (uint32_t i = 0; i < w->count; i++) if (w->things[i].hidden) ids[count++] = w->things[i].id;
    if (!count) { ed_status(e, SAY_NOTE, "Nothing is hidden here"); return; }
    for (uint32_t i = 0; i < count; i++) ed_set(w, ids[i], "hidden", 0, 0, 0);
    choose_only(e, ids, count);
    ed_scene_done(e, "showed %s", whom(w, ids, count, name, sizeof name));
}

// Place, turn or size as it would be if nobody had said one: that of its kind, and otherwise the middle of the room, or of its parent.
void ed_make_usual(Editor *e, Tool what) {
    static const char *const PROPS[TOOL_LAND][3] = {[TOOL_MOVE] = {"at"}, [TOOL_TURN] = {"turn", "pitch", "roll"}, [TOOL_SCALE] = {"scale"}};
    static const char *const WORDS[TOOL_LAND] = {[TOOL_MOVE] = "put %s back", [TOOL_TURN] = "turned %s back", [TOOL_SCALE] = "reset the size of %s"};
    const SceneTab *t = ed_scene(e);
    char name[ASSET_NAME + 16];
    if (!t->chosen_count) return;
    ed_scene_begin(e);
    World *w = e->scene.world;
    for (uint32_t i = 0; i < t->chosen_count; i++)
        for (int k = 0; k < 3 && PROPS[what][k]; k++) world_reset(w, t->chosen[i], (uint32_t)prop_find(&THING_TABLE, PROPS[what][k], (uint32_t)strlen(PROPS[what][k])));
    ed_scene_done(e, WORDS[what], whom(w, t->chosen, t->chosen_count, name, sizeof name));
}

static bool comes_along(const World *w, uint32_t id, const uint32_t *ids, uint32_t count, uint32_t parent) {                      // for it hangs on one of these, and that one goes to the parent
    for (uint32_t up = world_thing(w, id)->parent; up && up != parent; up = world_thing(w, up)->parent)
        for (uint32_t i = 0; i < count; i++)
            if (ids[i] == up) return true;
    return false;
}

// Hangs things on another one, or on nobody (0). They stay where they are. A table takes the lamp on it along, also when both were meant.
bool ed_hang(Editor *e, const uint32_t *ids, uint32_t count, uint32_t parent) {
    static uint32_t mine[MAX_THINGS];
    char why[WORLD_WHY] = "", name[ASSET_NAME + 16], to[ASSET_NAME + 16];
    ed_scene_begin(e);
    World *w = e->scene.world;
    const uint32_t p = (uint32_t)prop_find(&THING_TABLE, "parent", 6);
    memcpy(mine, ids, count * sizeof *ids);                // the caller's may be the list of chosen ones
    for (uint32_t i = 0; i < count; i++) {
        const uint32_t index = world_index(w, mine[i]);
        const Body b = w->bodies[index];
        float seen[3];
        if (mine[i] == parent || w->things[index].parent == parent || (parent && comes_along(w, mine[i], mine, count, parent))) continue;
        ed_seen_at(e, w, index, seen);
        if (!world_set(w, mine[i], p, &(PropValue){.n = {parent}}, why)) {
            ed_scene_cancel(e);
            refuse(e, "Not moved", why);
            return false;
        }
        const uint32_t up = parent ? world_index(w, parent) : NO_THING;
        float at[3], size[3], turn = b.turn;
        memcpy(at, w->things[index].at, sizeof at);
        ed_at_for(e, w, mine[i], seen, at);
        memcpy(size, b.scale, sizeof size);
        if (up != NO_THING) {
            turn -= w->bodies[up].turn;
            for (int k = 0; k < 3; k++) size[k] = roundf(size[k] / w->bodies[up].scale[k] * 1000) / 1000;
        }
        ed_set(w, mine[i], "at", (double)at[0], (double)at[1], (double)at[2]);
        if (turn != w->things[index].turn) ed_set(w, mine[i], "turn", (double)turn, 0, 0);       // what is as it was needs no line in the file
        if (memcmp(size, w->things[index].scale, sizeof size) != 0) ed_set(w, mine[i], "scale", (double)size[0], (double)size[1], (double)size[2]);
        if (!parent) world_reset(w, mine[i], p);
    }
    whom(w, mine, count, name, sizeof name);
    if (parent) ed_thing_name(w, world_index(w, parent), to, sizeof to);
    return parent ? ed_scene_done(e, "hung %.20s on %.20s", name, to) : ed_scene_done(e, "took %s off", name);
}

void ed_take_off(Editor *e) {
    const SceneTab *t = ed_scene(e);
    bool hangs = false;
    for (uint32_t i = 0; i < t->chosen_count; i++) hangs |= world_thing(e->scene.world, t->chosen[i])->parent != 0;
    if (hangs) ed_hang(e, t->chosen, t->chosen_count, 0);
}

void ed_rename_thing(Editor *e, uint32_t id, const char *name) {
    char why[WORLD_WHY], text[WORLD_WHY + 40], old[ASSET_NAME + 16];
    ed_scene_begin(e);
    World *w = e->scene.world;
    const uint32_t p = (uint32_t)prop_find(&THING_TABLE, "name", 4), index = world_index(w, id);
    if (index == NO_THING) return;
    ed_thing_name(w, index, old, sizeof old);
    if (!name[0]) world_reset(w, id, p);
    else if (!world_set(w, id, p, &(PropValue){.text = name, .bytes = (uint32_t)strlen(name)}, why)) {
        ed_scene_cancel(e);
        refuse(e, "Not renamed", why);
        return;
    }
    if (!ed_scene_done(e, "renamed %s", old)) return;
    const char *now = world_thing(w, id)->name;            // without a name of its own it has that of its kind
    for (uint32_t i = 0; now[0] && i < w->count; i++)
        if (w->things[i].id != id && strcmp(w->things[i].name, now) == 0) {
            ed_text(text, sizeof text, "Two things are called %s now. Scripts that look for %s find the first one", now, now);
            ed_status(e, SAY_NOTE, text);
            return;
        }
}

// ---- adding ----
// What a new thing is, in the words of a scene file. Built-in shapes are a metre large and stand on the ground.
typedef struct { const char *name, *icon, *what; uint32_t color; } Recipe;
static const Recipe RECIPES[] = {
    {"Floor", ICON_GRID_3X3, "name=floor\nmodel=plane\nscale=10 1 10\nshape=none\ntint=#8d8577\n", 0},
    {"Wall", ICON_FRAME, "name=wall\nmodel=box\nscale=4 2.5 0.5\nshape=box\nsolid=yes\nfixed=yes\ntint=#6b6470\n", 0},
    {"Box", ICON_BOX, "model=box\nshape=box\nsolid=yes\nfixed=yes\ntint=#a89d8f\n", 0},
    {"Sphere", ICON_CIRCLE, "model=sphere\nsolid=yes\nfixed=yes\ntint=#a89d8f\n", 0},
    {"Cylinder", ICON_CYLINDER, "model=cylinder\nsolid=yes\nfixed=yes\ntint=#a89d8f\n", 0},
    {"Lamp", ICON_LIGHTBULB, "shape=none\nlamp_range=6\nlamp_power=2\nlamp_height=2\nlamp_shadow=1\n", UI_ACCENT},
    {"Spotlight", ICON_LIGHTBULB, "name=spotlight\nshape=none\nlamp_range=9\nlamp_power=8\nlamp_height=4\nlamp_shadow=1\nlamp_angle=50\n", UI_ACCENT},
    {"Sprite", ICON_IMAGE, "shape=none\n", UI_GREEN},
    {"Empty", ICON_SQUARE_DASHED, "shape=none\n", 0},
};
enum { RECIPE_COUNT = sizeof RECIPES / sizeof *RECIPES, SPRITE_RECIPE = 7 };

static void set_all(World *w, uint32_t id, const char *what) {
    for (const char *end; (end = strchr(what, '\n')) != NULL; what = end + 1) {
        char name[OWN_NAME], value[ASSET_NAME];
        const char *is = strchr(what, '=');
        ed_text(name, sizeof name, "%.*s", (int)(is - what), what);
        ed_text(value, sizeof value, "%.*s", (int)(end - is - 1), is + 1);
        world_set_text(w, id, name, value, NULL);
    }
}

static void free_place(const World *w, uint32_t id, float at[3]) {          // beside whoever stands there already
    static const float WAYS[8][2] = {{1, 0}, {-1, 0}, {0, 1}, {0, -1}, {1, 1}, {-1, 1}, {1, -1}, {-1, -1}};
    const float x = at[0], z = at[2];
    for (int n = 0; n < 80; n++) {
        uint32_t there;
        if (!world_circle(w, at[0], at[2], 0.45f, &(Ask){.except = id}, &there, 1)) return;
        const float far = (float)(n / 8 + 1);
        at[0] = x + WAYS[n % 8][0] * far, at[2] = z + WAYS[n % 8][1] * far;
    }
    at[0] = x, at[2] = z;
}

// One wall after another: the next one goes on at the end of the chosen one, as long and as high as it.
static bool after_wall(World *w, uint32_t before, uint32_t id) {
    const Thing *old = before ? world_thing(w, before) : NULL;
    if (!old || strncmp(old->name, "wall", 4) != 0 || strcmp(old->model, "box") != 0 || old->shape != SHAPE_BOX || !old->fixed) return false;
    const Body *b = &w->bodies[world_index(w, before)];
    const float turn = b->turn, size[3] = {b->scale[0], b->scale[1], b->scale[2]}, y = b->at[1];
    float at[2] = {b->at[0], b->at[2]}, back, along;
    world_direction(turn, &back, &along);                  // the way it looks; its length goes across
    for (int n = 0; n < MAX_THINGS; n++) {
        bool taken = false;
        at[0] += along * size[0], at[1] -= back * size[0];
        for (uint32_t i = 0; i < w->count && !taken; i++) taken = w->things[i].id != id && strncmp(w->things[i].name, "wall", 4) == 0 && hypotf(w->bodies[i].at[0] - at[0], w->bodies[i].at[2] - at[1]) < 0.1f;
        if (!taken) break;
    }
    ed_set(w, id, "at", (double)(roundf(at[0] * 1000) / 1000), (double)y, (double)(roundf(at[1] * 1000) / 1000));
    ed_set(w, id, "scale", (double)size[0], (double)size[1], (double)size[2]);
    if (turn != 0) ed_set(w, id, "turn", (double)turn, 0, 0);
    if (old->tint != world_thing(w, id)->tint) world_set(w, id, (uint32_t)prop_find(&THING_TABLE, "tint", 4), &(PropValue){.n = {old->tint}}, NULL);
    return true;
}

uint32_t ed_add_thing(Editor *e, const char *what, const char *kind, const float *place) {       // `what` as above, or a kind. place NULL: where the picture looks
    char name[ASSET_NAME + 16];
    float at[3];
    ed_scene_begin(e);
    World *w = e->scene.world;
    const uint32_t before = ed_scene(e)->chosen_count == 1 ? ed_scene(e)->chosen[0] : 0, id = world_add(w);
    if (!id) return ed_scene_cancel(e), room_full(e), 0;
    if (place) memcpy(at, place, sizeof at);
    else ed_view_middle(e, at);
    for (int i = 0; i < 3; i += ed_side(e) ? 1 : 2) at[i] = e->snap ? roundf(at[i] / e->snap_by) * e->snap_by : roundf(at[i] * 100) / 100;
    if (kind[0]) world_set_text(w, id, "kind", kind, NULL);
    set_all(w, id, what);
    const bool goes_on = !place && strncmp(what, "name=wall", 9) == 0 && before && after_wall(w, before, id);
    if (!place && !goes_on && !strstr(what, "model=plane") && !ed_side(e)) free_place(w, id, at);
    if (!goes_on) ed_set(w, id, "at", (double)at[0], (double)at[1], (double)at[2]);
    ed_give_kinds(e, w);
    ed_own_name(e, id);
    ed_choose(e, id, false);
    ed_thing_name(w, world_index(w, id), name, sizeof name);
    if (!ed_scene_done(e, "added %s", name)) return 0;
    e->scene.tool = TOOL_MOVE;
    return id;
}

bool ed_add_recipe(Editor *e, const char *name) {
    for (int i = 0; i < RECIPE_COUNT; i++)
        if (strcmp(RECIPES[i].name, name) == 0) return ed_add_thing(e, RECIPES[i].what, "", NULL) != 0;
    return false;
}

// ---- a file from the list, carried into the room ----
static bool named_by(const char *path, const char *folder, const char *ending, char name[PATH_IN]) {      // as the game calls what is in this file
    const size_t n = strlen(folder);
    if (strncmp(path, folder, n) != 0 || !ed_ends_with(path, ending)) return false;
    ed_text(name, PATH_IN, "%.*s", (int)(strlen(path) - n - strlen(ending)), path + n);
    return name[0] != 0;
}

// What stands in the room for it. false: nothing, and `why` says it.
bool ed_image_name(const char *path, char name[PATH_IN]) {
    if (!named_by(path, "assets/images/", ".png", name) && !named_by(path, "assets/images/", ".jpg", name) && !named_by(path, "assets/images/", ".jpeg", name)) return false;
    char *sheet = strrchr(name, '@');                      // hero@8x4 is a sheet and is called hero
    unsigned columns, lines;
    int used = 0;
    if (sheet && sheet != name && sscanf(sheet, "@%3ux%3u%n", &columns, &lines, &used) == 2 && !sheet[used]) *sheet = 0;
    return true;
}
static bool what_it_is(const Editor *e, const char *path, char what[PATH_IN + 32], char kind[PATH_IN], char why[MESSAGE_BYTES]) {
    char name[PATH_IN];
    what[0] = kind[0] = why[0] = 0;
    if (named_by(path, "assets/models/", ".glb", name)) {
        ed_text(what, PATH_IN + 32, "model=%s\n", name);
        return true;
    }
    if (ed_image_name(path, name)) {
        ed_text(what, PATH_IN + 32, "sprite=%s\nshape=none\n", name);
        return true;
    }
    if (!named_by(path, "", ".lua", name)) {
        ed_copy(why, MESSAGE_BYTES, "Only models, images and kinds can stand in a room");
        return false;
    }
    const char *own = ed_file_name(name), *is;
    for (uint32_t n = 0; e->scene.script && (is = script_kind_name(e->scene.script, n)) != NULL; n++) {
        if (strcmp(is, name) != 0 && strcmp(is, own) != 0) continue;
        ed_copy(kind, PATH_IN, is);
        return true;
    }
    if (e->scene.script_error[0]) ed_copy(why, MESSAGE_BYTES, "The scripts have a mistake, so nobody knows the kinds. Problems says where it is");
    else ed_text(why, MESSAGE_BYTES, "%.80s is no kind: game.kinds in main.lua has none with the name %.80s", path, own);
    return false;
}

static bool is_ready(const Editor *e, const Thing *t) {    // the model or the image of this file has been cooked
    const char *name, *wanted = t->model[0] ? t->model : t->sprite;
    for (uint32_t n = 0; (name = room_art_name(e->room.art, !t->model[0], n, NULL)) != NULL; n++)
        if (strcmp(name, wanted) == 0) return true;
    return false;
}

// Every frame while a file is over the picture. It is there from the first moment, at the place under the mouse, and one step of
// undo when it is let go.
void ed_carry(Editor *e, const char *path, bool let_go) {
    SceneView *s = &e->scene;
    char what[PATH_IN + 32], kind[PATH_IN], why[MESSAGE_BYTES], name[ASSET_NAME + 16], text[ASSET_NAME + 128];
    const bool good = what_it_is(e, path, what, kind, why);
    if (s->hand != HAND_CARRY) {
        s->carried = 0;
        if (good) {
            ed_scene_begin(e);
            s->carried = world_add(s->world);
            if (!s->carried) ed_scene_cancel(e), room_full(e);
        }
        if (s->carried) {
            if (kind[0]) world_set_text(s->world, s->carried, "kind", kind, NULL);
            set_all(s->world, s->carried, what);
            ed_give_kinds(e, s->world);
            ed_choose(e, s->carried, false);
        }
        s->hand = HAND_CARRY;
    }
    World *w = s->world;
    if (s->carried) {
        float at[3];
        ed_view_stand(e, e->ui.x, e->ui.y, at);
        const float step = ed_snaps(e) ? e->snap_by : 0.01f;
        const int second = ed_side(e) ? 1 : 2;                 // over the ground, or over the wall
        at[0] = roundf(at[0] / step) * step, at[second] = roundf(at[second] / step) * step, at[3 - second] = 0;
        ed_set(w, s->carried, "at", (double)at[0], (double)at[1], (double)at[2]);
    }
    if (!let_go) return;
    const uint32_t id = s->carried;
    s->hand = HAND_FREE;
    s->carried = 0;
    if (!id) {
        if (!good) ed_status(e, SAY_BAD, why);
        return;
    }
    ed_own_name(e, id);
    ed_thing_name(w, world_index(w, id), name, sizeof name);
    if (!ed_scene_done(e, "added %s", name)) return;
    s->tool = TOOL_MOVE;
    if (kind[0] || is_ready(e, world_thing(s->world, id))) return;
    ed_text(text, sizeof text, "%s is there, but its picture is not ready yet. If it stays away, Messages says why", name);
    ed_status(e, SAY_NOTE, text);
}
void ed_carry_back(Editor *e) {                            // it left the picture, or Esc
    const bool there = e->scene.carried != 0;
    e->scene.hand = HAND_FREE;
    e->scene.carried = 0;
    if (there) ed_scene_cancel(e);
}

// ---- the menu "Add" ----
typedef struct { const char *name, *icon; uint32_t color; int recipe; } Choice;                  // recipe -1: a kind of the game
enum { MOST_CHOICES = 256, SEEN_CHOICES = 15 };

static uint32_t choices(const Editor *e, Choice out[MOST_CHOICES]) {
    const SceneView *s = &e->scene;
    uint32_t count = 0;
    for (int i = 0; i < RECIPE_COUNT; i++)
        if (ed_has_letters(RECIPES[i].name, s->add_text)) out[count++] = (Choice){RECIPES[i].name, RECIPES[i].icon, RECIPES[i].color ? RECIPES[i].color : UI_DIM, i};
    const uint32_t shapes = count;
    const char *name;
    for (uint32_t n = 0; s->script && count < MOST_CHOICES && (name = script_kind_name(s->script, n)) != NULL; n++)
        if (ed_has_letters(name, s->add_text)) out[count++] = (Choice){name, ICON_USER, UI_BLUE, -1};
    for (uint32_t i = 0; count == shapes && s->script_error[0] && i < s->world->count && count < MOST_CHOICES; i++) {        // the scripts have a mistake: then those that stand here
        bool known = !s->world->things[i].kind[0] || !ed_has_letters(s->world->things[i].kind, s->add_text);
        for (uint32_t k = shapes; k < count; k++) known |= strcmp(out[k].name, s->world->things[i].kind) == 0;
        if (!known) out[count++] = (Choice){s->world->things[i].kind, ICON_USER, UI_BLUE, -1};
    }
    return count;
}

void ed_add_menu(Editor *e) {
    static Choice list[MOST_CHOICES];
    SceneView *s = &e->scene;
    const bool fresh = s->add_wanted;
    if (fresh) {
        ui_unfocus();
        ui_open("add", s->add_x, s->add_y);
        s->add_text[0] = 0;
        s->add_at = 0;
        s->add_wanted = false;
    }
    if (!ui_is_open("add")) return;
    uint32_t count = choices(e, list);
    Rect in;
    if (!ui_popup("add", 250, 10 + 36 + (float)(count ? count < SEEN_CHOICES ? count : SEEN_CHOICES : 1) * LINE + 2, &in)) return;
    if (fresh) ui_focus("add what");
    if (ui_key(UK_DOWN, 0) && count) s->add_at = (s->add_at + 1) % count;
    if (ui_key(UK_UP, 0) && count) s->add_at = (s->add_at + count - 1) % count;
    if (ui_field(ui_inset(ui_cut_top(&in, 32), 1), "add what", s->add_text, sizeof s->add_text, "Add: a shape, a lamp, or a kind") == UI_CHANGED) s->add_at = 0, count = choices(e, list);
    ui_cut_top(&in, 4);
    if (s->add_at >= count) s->add_at = 0;
    int wanted = ed_pressed(e, UK_ENTER) && count ? (int)s->add_at : -1;
    if (!count) ui_text((Rect){in.x + 8, in.y, in.w - 8, LINE}, "Nothing has these letters", UI_FAINT, UI_LEFT);
    if (ed_pressed(e, UK_UP) || ed_pressed(e, UK_DOWN)) ui_scroll_to("choices", (float)s->add_at * LINE, LINE);
    Rect rows = ui_scroll(in, "choices", (float)count * LINE);
    const bool images = room_art_name(e->room.art, true, 0, NULL) != NULL;
    for (uint32_t i = 0; i < count; i++) {
        Rect row = {rows.x, rows.y + (float)i * LINE, rows.w, LINE};
        const bool off = list[i].recipe == SPRITE_RECIPE && !images;
        ui_push_number(i);
        const UiMouse m = ui_mouse(ui_id("choice"), row);
        if (off) ui_tip(ui_id("choice"), row, "This project has no image yet. Put one into assets/images");
        ui_pop();
        ui_note(list[i].name, row);
        if (i == s->add_at) ui_fill(row, UI_CHOSEN, 4);
        else if (m.over) ui_fill(row, ui_fade(UI_HOVER, 0.6f), 4);
        if (m.clicked) wanted = (int)i;
        ui_cut_left(&row, 8);
        ui_icon(ui_cut_left(&row, 24), list[i].icon, 15, off ? UI_LINE : list[i].color);
        ui_text(row, list[i].name, off ? UI_OFF : UI_TEXT, UI_LEFT);
        if (list[i].recipe < 0 || off) ui_cut_right(&row, 10), ui_text(row, off ? "no images yet" : "kind", UI_FAINT, UI_RIGHT);
    }
    ui_scroll_end();
    if (wanted >= 0 && !(list[wanted].recipe == SPRITE_RECIPE && !images)) {
        const Choice c = list[wanted];
        char what[ASSET_NAME + 32] = "";
        ui_close();
        ui_unfocus();
        if (c.recipe == SPRITE_RECIPE) ed_text(what, sizeof what, "sprite=%s\nshape=none\n", room_art_name(e->room.art, true, 0, NULL));
        ed_add_thing(e, what[0] ? what : c.recipe >= 0 ? RECIPES[c.recipe].what : "", c.recipe < 0 ? c.name : "", NULL);
    }
    ui_popup_end();
}

// ---- the menu of a thing ----
void ed_thing_menu(Editor *e) {
    SceneView *s = &e->scene;
    const SceneTab *t = ed_scene(e);
    if (s->menu_wanted) ui_open("thing menu", e->ui.x, e->ui.y);
    s->menu_wanted = false;
    if (!ui_is_open("thing menu")) return;
    const Thing *one = t->chosen_count ? world_thing(s->world, t->chosen[t->chosen_count - 1]) : NULL;
    bool hangs = false;
    for (uint32_t i = 0; i < t->chosen_count; i++) hangs |= world_thing(s->world, t->chosen[i])->parent != 0;
    Rect menu;
    if (!ui_popup("thing menu", 236, 9 * UI_ROW + 3 * 9 + 10, &menu)) return;
    if (ui_item(&menu, ICON_PLUS, "Add...", "Shift+A", true)) ed_want_add(e);
    if (ui_item(&menu, ICON_DOWNLOAD, "Paste", "Ctrl+V", true)) ed_paste_things(e);
    ui_item_line(&menu);
    if (ui_item(&menu, ICON_SCAN_SEARCH, "Show in the picture", "F", one != NULL)) ed_view_show(e);
    if (ui_item(&menu, ICON_PENCIL, "Rename", "F2", one != NULL)) ed_want_rename(e);
    if (ui_item(&menu, one && one->hidden ? ICON_EYE : ICON_EYE_OFF, one && one->hidden ? "Show" : "Hide", "H", one != NULL)) ed_hide_things(e, 0);
    ui_item_line(&menu);
    if (ui_item(&menu, ICON_COPY, "Copy", "Ctrl+C", one != NULL)) ed_copy_things(e);
    if (ui_item(&menu, ICON_LAYERS, "Duplicate", "Shift+D", one != NULL)) ed_grab_by_keys(e, TOOL_MOVE, true, e->ui.count);
    if (ui_item(&menu, ICON_LOCK_OPEN, "Take off its parent", "Alt+P", hangs)) ed_take_off(e);
    ui_item_line(&menu);
    if (ui_item(&menu, ICON_TRASH_2, "Delete", "X", one != NULL)) ed_delete_things(e);
    ui_popup_end();
}

void ed_want_add(Editor *e) {                              // at the mouse, when it is over the picture
    SceneView *s = &e->scene;
    const bool over = ui_inside(s->shown, e->ui.x, e->ui.y);
    s->add_x = over ? e->ui.x : s->shown.x + 8, s->add_y = over ? e->ui.y : s->shown.y + 48;
    s->add_wanted = true;
}
void ed_want_rename(Editor *e) {
    SceneView *s = &e->scene;
    const SceneTab *t = ed_scene(e);
    if (!t->chosen_count) { ed_status(e, SAY_NOTE, "Choose a thing first, then F2 gives it a name"); return; }
    s->rename = s->show_row = t->chosen[t->chosen_count - 1];
    s->rename_frames = 0;
    s->filter[0] = 0;
    ed_copy(s->rename_text, sizeof s->rename_text, world_thing(s->world, s->rename)->name);
}
