// Kinds, the room and its tick, the functions that ask or change the room, and what a script gets as input.
#include "script/script_private.h"
#include <math.h>
#include <stdio.h>
#include <string.h>

static const char *const CALLBACKS[] = {"on_spawn", "on_tick", "on_touch", "on_leave", "on_remove"};
_Static_assert(sizeof CALLBACKS / sizeof *CALLBACKS == KIND_CALLBACKS, "the same order as ON_SPAWN and the others");
const char *callback_name(int slot) { return CALLBACKS[slot]; }

// ---- kinds ----
int32_t kind_of(const Kinds *kinds, const World *w, uint32_t id) {
    const uint32_t index = world_index(w, id);
    if (index == NO_THING || !w->things[index].kind[0]) return -1;
    for (uint32_t i = 0; i < kinds->count; i++)
        if (kinds->hash[i] == w->bodies[index].kind) return (int32_t)i;
    return -1;
}

void push_kind_slot(lua_State *L, int32_t kind, int slot) {
    lua_rawgeti(L, LUA_REGISTRYINDEX, self(L)->kinds.table);
    lua_rawgeti(L, -1, (lua_Integer)kind * KIND_SLOTS + slot + 1);
    lua_remove(L, -2);
}

static const char *const *kind_words(const Kinds *kinds, const char *words[SCRIPT_MAX_KINDS]) {
    for (uint32_t i = 0; i < kinds->count; i++) words[i] = kinds->names[i];
    return words;
}

// "There is no kind 'ipm'. Did you mean 'imp'?", without the end of the sentence before it.
static void push_no_kind(lua_State *L, const Kinds *kinds, const char *kind) {
    const char *words[SCRIPT_MAX_KINDS];
    const int32_t near = nearest_word(kind, strlen(kind), kind_words(kinds, words), kinds->count);
    if (near >= 0) lua_pushfstring(L, "there is no kind '%s' in main.lua's kinds. Did you mean '%s'?", kind, kinds->names[near]);
    else lua_pushfstring(L, "there is no kind '%s' in main.lua's kinds", kind);
}

void kind_known(lua_State *L, const char *kind) {
    const Kinds *kinds = &self(L)->kinds;
    for (uint32_t i = 0; i < kinds->count; i++)
        if (strcmp(kinds->names[i], kind) == 0) return;
    push_no_kind(L, kinds, kind);
    luaL_error(L, "%s", lua_tostring(L, -1));
}

// The file that returned this table, so that a mistake can be found. main.lua when none did.
static const char *kind_file(lua_State *L, int kind_table) {
    const Load *load = self(L)->load;
    const char *file = "main.lua";
    lua_rawgeti(L, LUA_REGISTRYINDEX, load->results);
    for (uint32_t i = 0; i < load->count; i++) {
        lua_getfield(L, -1, load->files[i].name);
        if (lua_rawequal(L, -1, kind_table)) file = load->files[i].name;
        lua_pop(L, 1);
    }
    lua_pop(L, 1);
    return file;
}

static void read_kind(lua_State *L, Kinds *out, uint32_t n, int table, int slots) {
    luaL_checkstack(L, 12, "kinds");
    const char *who = lua_pushfstring(L, "%s: %s", kind_file(L, table), out->names[n]);
    uint32_t count;
    const Key *keys = sorted_keys(L, table, &count);
    if (!keys) luaL_error(L, "%s: %s", who, lua_tostring(L, -1));
    for (uint32_t i = 0; i < count; i++) {
        push_key(L, &keys[i]);
        const int key = lua_gettop(L), value = key + 1;
        lua_pushvalue(L, key);
        const int type = lua_rawget(L, table);
        if (!keys[i].is_text) luaL_error(L, "%s: its fields have names, got [%I]", who, (LUAI_UACINT)keys[i].number);
        int slot = 0;
        while (slot < KIND_CALLBACKS && strcmp(CALLBACKS[slot], keys[i].text) != 0) slot++;
        if (slot < KIND_CALLBACKS && type != LUA_TFUNCTION) {
            const char *file = kind_file(L, table);
            const char *place = place_of(L, file, keys[i].text);
            luaL_error(L, "%s%s: %s must be a function, got a %s", place, out->names[n], keys[i].text, type_name(L, value));
        }
        // A function that the game calls by itself, as in other:on_hit(), is an own field like any other.
        if (slot < KIND_CALLBACKS || (strncmp(keys[i].text, "on_", 3) == 0 && type == LUA_TFUNCTION && !read_by_anybody(self(L)->load, keys[i].text))) {
            if (slot == KIND_CALLBACKS) {
                const int32_t near = nearest_word(keys[i].text, keys[i].bytes, CALLBACKS, KIND_CALLBACKS);
                luaL_error(L, "%s: nothing ever calls '%s'. Did you mean '%s'?", who, keys[i].text, CALLBACKS[near < 0 ? ON_TICK : near]);
            }
            out->has[n] |= (uint8_t)(1 << slot);
            lua_rawseti(L, slots, (lua_Integer)n * KIND_SLOTS + slot + 1);
        } else {
            const Prop *p = NULL;
            const FieldKind field = field_kind(L, who, key, &p);   // an own one is a constant or a function that all of the kind share
            static const char *const OF_ONE[] = {"id", "kind", "parent", "at"};
            for (int k = 0; field != FIELD_OWN && k < 4; k++)
                if (strcmp(p->name, OF_ONE[k]) == 0) luaL_error(L, "%s: '%s' is different for every thing, so a kind cannot give it", who, keys[i].text);
            if (field != FIELD_OWN) set_property(L, out->gives, n + 1, who, key, value);
        }
        lua_settop(L, key - 1);
    }
    keys_drop(L, keys);
    lua_pushvalue(L, table);
    lua_rawseti(L, slots, (lua_Integer)n * KIND_SLOTS + KIND_TABLE + 1);
    lua_pop(L, 1);
}

void kinds_read(lua_State *L, int game, Kinds *out) {
    const int top = lua_gettop(L);
    size_t bytes = 0;
    const int scene = lua_getfield(L, game, "scene"), kinds = lua_getfield(L, game, "kinds");
    out->has_room = scene != LUA_TNIL || kinds != LUA_TNIL;
    if (!out->has_room) { lua_settop(L, top); return; }
    if (!self(L)->room.world) luaL_error(L, "main.lua: this program cannot run a game with kinds or a scene");
    if (scene != LUA_TNIL) {
        const char *name = scene == LUA_TSTRING ? lua_tolstring(L, top + 1, &bytes) : NULL;
        if (!name || bytes >= ASSET_NAME || strlen(name) != bytes) luaL_error(L, "main.lua: scene must be the name of a file in scenes/, such as \"arena\"");
        memcpy(out->scene, name, bytes);
    }
    world_init(out->gives);
    lua_newtable(L);
    const int slots = lua_gettop(L);
    if (kinds != LUA_TNIL) {
        if (kinds != LUA_TTABLE) luaL_error(L, "main.lua: kinds must be a table, such as { player = require \"player\" }");
        uint32_t count;
        const Key *keys = sorted_keys(L, top + 2, &count);
        if (!keys) luaL_error(L, "main.lua: kinds: %s", lua_tostring(L, -1));
        if (count > SCRIPT_MAX_KINDS) luaL_error(L, "main.lua: %d kinds are too many, the limit is %d", (int)count, SCRIPT_MAX_KINDS);
        for (uint32_t i = 0; i < count; i++) {
            const PropValue name = {.text = keys[i].text, .bytes = (uint32_t)keys[i].bytes};
            char why[WORLD_WHY];
            if (!keys[i].is_text) luaL_error(L, "main.lua: every one of the kinds has a name: kinds = { player = require \"player\" }");
            const uint32_t id = world_add(out->gives);
            if (!name.bytes || !world_set(out->gives, id, (uint32_t)prop_find(&THING_TABLE, "kind", 4), &name, why))
                luaL_error(L, "main.lua: the kind '%s': %s", keys[i].text, name.bytes ? why : "it needs a name");
            memcpy(out->names[i], keys[i].text, keys[i].bytes + 1);
            out->hash[i] = hash_name(out->names[i]);
            for (uint32_t k = 0; k < i; k++)
                if (out->hash[k] == out->hash[i]) luaL_error(L, "main.lua: the names of the kinds '%s' and '%s' look alike to QGE. Rename one of them", out->names[k], out->names[i]);
            lua_getfield(L, top + 2, keys[i].text);
            if (!lua_istable(L, -1)) luaL_error(L, "main.lua: the kind '%s' must be a table, got a %s", keys[i].text, type_name(L, -1));
            out->count = i + 1;
            read_kind(L, out, i, lua_gettop(L), slots);
            lua_pop(L, 1);
        }
        keys_drop(L, keys);
    }
    lua_settop(L, slots);
    out->table = luaL_ref(L, LUA_REGISTRYINDEX);
    lua_settop(L, top);
}

static bool same_value(const PropValue *a, const PropValue *b) {
    return memcmp(a->n, b->n, sizeof a->n) == 0 && a->bytes == b->bytes && (!a->bytes || memcmp(a->text, b->text, a->bytes) == 0);
}

// Only what is different is touched: most properties go on changing while the game runs, and loading the same files again may
// not change anything.
void kind_given(Script *s, uint32_t id, const Kinds *old, int32_t was) {
    World *w = s->room.world;
    const int32_t now = kind_of(&s->kinds, w, id);
    bool animation = was < 0;
    for (uint32_t p = 0; p < THING_TABLE.count; p++) {
        if (strcmp(THING_TABLE.props[p].name, "kind") == 0 || world_given(w, id, p)) continue;
        const bool before = was >= 0 && world_given(old->gives, (uint32_t)was + 1, p), after = now >= 0 && world_given(s->kinds.gives, (uint32_t)now + 1, p);
        if (!before && !after) continue;
        if (after) {
            const PropValue value = world_get(s->kinds.gives, (uint32_t)now + 1, p);
            if (before) {
                const PropValue last = world_get(old->gives, (uint32_t)was + 1, p);
                if (same_value(&last, &value)) continue;
            }
            world_set_from_kind(w, id, p, &value, NULL);
        } else {
            world_reset(w, id, p);
        }
        animation = true;
    }
    if (animation) clip_length_now(s, id);
}

// A thing has what a kind of then gave it, and nobody knows that kind any more: the room was saved by another version of the game, or the kind is gone.
// But whatever is not `given` came from a kind or is the usual value, unless the room itself changes it: so all of that is what the kind of
// today says. When it is still the same kind nothing is another.
void kind_of_today(Script *s, uint32_t id) {
    static const char *const OF_THE_ROOM[] = {"id", "kind", "parent", "at", "turn", "velocity", "clip_time", "clip_length", "flash_ticks", "fade_ticks"};
    World *w = s->room.world;
    const int32_t kind = kind_of(&s->kinds, w, id);
    bool any = false;
    for (uint32_t p = 0; kind >= 0 && p < THING_TABLE.count; p++) {
        bool of_room = world_given(w, id, p);
        for (size_t i = 0; !of_room && i < sizeof OF_THE_ROOM / sizeof *OF_THE_ROOM; i++) of_room = strcmp(THING_TABLE.props[p].name, OF_THE_ROOM[i]) == 0;
        if (of_room) continue;
        const PropValue has = world_get(w, id, p), gives = world_get(s->kinds.gives, (uint32_t)kind + 1, p);         // the usual value, where it gives none
        if (same_value(&has, &gives)) continue;
        if (world_given(s->kinds.gives, (uint32_t)kind + 1, p)) world_set_from_kind(w, id, p, &gives, NULL);
        else world_reset(w, id, p);
        any = true;
    }
    if (any) clip_length_now(s, id);
}

void kinds_changed(Script *s, const Kinds *old) {
    World *w = s->room.world;
    if (old->has_room && !s->kinds.has_room && s->room_number)
        remark(s->L, "", "main.lua has no kinds and no scene any more, so the room and everything in it is gone");
    if (!s->kinds.has_room || !old->has_room) return;              // a game that has only now got a room is started again
    for (uint32_t k = 0; k < old->count; k++) {
        uint32_t count = 0;
        for (uint32_t i = 0; i < w->count; i++) count += kind_of(old, w, w->ids[i]) == (int32_t)k && kind_of(&s->kinds, w, w->ids[i]) < 0;
        if (count == 1) remark(s->L, "", "main.lua has no kind '%s' any more. 1 thing is of this kind, and it stands still now", old->names[k]);
        if (count > 1) remark(s->L, "", "main.lua has no kind '%s' any more. %d things are of this kind, and they stand still now", old->names[k], (int)count);
    }
    for (uint32_t id = 0; (id = world_next(w, id)) != 0;) {
        const int32_t was = kind_of(old, w, id);
        kind_given(s, id, old, was);
        if (was < 0) kind_of_today(s, id);
    }
}

void say_gone_kinds(Script *s) {
    enum { CAP = sizeof s->kinds_missing / sizeof *s->kinds_missing };
    const World *w = s->room.world;
    for (uint32_t i = 0; i < w->count; i++) {
        const char *kind = w->things[i].kind;
        if (!kind[0] || kind_of(&s->kinds, w, w->ids[i]) >= 0) continue;
        const uint32_t hash = hash_name(kind);
        uint32_t known = 0, count = 0;
        while (known < s->kinds_missing_count && s->kinds_missing[known] != hash) known++;
        if (known < s->kinds_missing_count || known == CAP) continue;
        s->kinds_missing[s->kinds_missing_count++] = hash;
        for (uint32_t k = i; k < w->count; k++) count += strcmp(w->things[k].kind, kind) == 0;
        if (count == 1) remark(s->L, "", "the saved room has a thing of the kind '%s', and main.lua has no such kind any more. It stands still", kind);
        else remark(s->L, "", "the saved room has %d things of the kind '%s', and main.lua has no such kind any more. They stand still", (int)count, kind);
    }
}

// ---- entering a room ----
// The words of a scene file as values: a number, yes or no, or a text.
static void push_word(lua_State *L, const char *word) {
    if (strcmp(word, "yes") == 0 || strcmp(word, "true") == 0) lua_pushboolean(L, 1);
    else if (strcmp(word, "no") == 0 || strcmp(word, "false") == 0) lua_pushboolean(L, 0);
    else if (lua_stringtonumber(L, word) == 0 || !isfinite(lua_tonumber(L, -1))) lua_pushstring(L, word);
}

static void own_from_scene(lua_State *L, uint32_t id, const char *scene) {
    char label[64];
    OwnField own;
    thing_label(self(L), id, label, sizeof label);
    const char *who = lua_pushfstring(L, "scenes/%s.scene: %s", scene, label);
    for (uint32_t n = 0; world_own(self(L)->room.world, id, n, &own); n++) {
        lua_pushstring(L, own.name);
        push_word(L, own.value);
        set_field(L, id, who, -2, -1);
        lua_pop(L, 2);
    }
    lua_pop(L, 1);
}

static void call_spawn(lua_State *L, uint32_t id) {
    Script *s = self(L);
    const Blame me = {.kind = kind_of(&s->kinds, s->room.world, id), .slot = ON_SPAWN, .id = id};
    if (me.kind < 0 || !(s->kinds.has[me.kind] & 1 << ON_SPAWN) || left_out(s, me)) return;
    push_kind_slot(L, me.kind, ON_SPAWN);
    push_thing(L, id);
    push_state(L);
    const Blame outer = blame_set(s, me);
    lua_call(L, 2, 0);
    blame_set(s, outer);
}

static bool scene_text(Script *s, const char *name, const char **text, size_t *bytes) {
    return s->host.scene && s->host.scene(s->host.ctx, name, text, bytes);
}

bool scene_there(Script *s, const char *name) {
    const char *text;
    size_t bytes;
    return !name[0] || scene_text(s, name, &text, &bytes);
}

void enter_room(lua_State *L, const char *name) {
    Script *s = self(L);
    World *w = s->room.world;
    char scene[ASSET_NAME];
    s->entering = true;
    snprintf(scene, sizeof scene, "%s", name);                     // it may be the text that is cleared here
    memset(s->next_scene, 0, sizeof s->next_scene);
    s->aside.enters_first = false;
    if (scene[0]) {
        const char *text;
        size_t bytes;
        SceneError error;
        if (!scene_text(s, scene, &text, &bytes)) luaL_error(L, "there is no scenes/%s.scene", scene);
        if (!scene_read(w, s->room.work, text, bytes, &error)) luaL_error(L, "scenes/%s.scene:%d: %s", scene, (int)error.line, error.message);
    } else {
        world_init(w);
    }
    s->room_number++;
    memcpy(s->aside.scene, scene, sizeof scene);
    lua_newtable(L);
    drop_ref(L, &s->own);
    s->own = luaL_ref(L, LUA_REGISTRYINDEX);

    const uint32_t end = w->next_id;                               // what on_spawn adds has had its own
    own_from_scene(L, 0, scene);
    for (uint32_t id = 0; (id = world_next(w, id)) != 0 && id < end;) {
        const char *kind = world_thing(w, id)->kind;
        if (kind[0] && kind_of(&s->kinds, w, id) < 0) {
            push_no_kind(L, &s->kinds, kind);
            luaL_error(L, "scenes/%s.scene: thing %d: %s", scene, (int)id, lua_tostring(L, -1));
        }
        kind_given(s, id, NULL, -1);
        own_from_scene(L, id, scene);
    }
    begin_callback(s, "on_spawn", NULL);
    for (uint32_t id = 0; (id = world_next(w, id)) != 0 && id < end;) call_spawn(L, id);
    s->entering = false;
}

// ---- a tick of the room ----
typedef struct { const ScriptInput *in; uint32_t born; bool frozen; } RoomTick;

static void call_touch(lua_State *L, uint32_t me, uint32_t other, bool began) {
    Script *s = self(L);
    const World *w = s->room.world;
    const int slot = began ? ON_TOUCH : ON_LEAVE;
    const int32_t kind = kind_of(&s->kinds, w, me);
    const Blame who = {.kind = kind, .slot = slot, .id = me};
    if (kind < 0 || !(s->kinds.has[kind] & 1 << slot)) return;
    if (began && world_index(w, other) == NO_THING) return;        // the first arrow took it. Who leaves may be gone: then other.gone is true
    if (left_out(s, who)) return;
    begin_callback(s, CALLBACKS[slot], s->kinds.names[kind]);
    push_kind_slot(L, kind, slot);
    push_thing(L, me);
    push_thing(L, other);
    push_state(L);
    blame_set(s, who);
    lua_call(L, 3, 0);
    callback_over(L, who);
}

static int p_room_tick(lua_State *L) {
    RoomTick *t = lua_touserdata(L, 1);
    Script *s = self(L);
    World *w = s->room.world;
    if (s->game == LUA_NOREF || s->state == LUA_NOREF || !s->kinds.has_room) return luaL_error(L, "no game with a room has been started");
    push_input(L, t->in);
    const int input = lua_gettop(L);
    callback_over(L, (Blame){.kind = -1});                         // on_tick of main.lua, and what the hand did
    if (!t->frozen) {
        for (uint32_t id = 0; (id = world_next(w, id)) != 0 && id < t->born;) {
            const int32_t kind = kind_of(&s->kinds, w, id);
            const Blame me = {.kind = kind, .slot = ON_TICK, .id = id};
            if (kind < 0 || !(s->kinds.has[kind] & 1 << ON_TICK) || left_out(s, me)) continue;
            begin_callback(s, "on_tick", s->kinds.names[kind]);
            push_kind_slot(L, kind, ON_TICK);
            push_thing(L, id);
            push_state(L);
            lua_pushvalue(L, input);
            blame_set(s, me);
            lua_call(L, 3, 0);
            callback_over(L, me);
        }
        world_tick(w, s->room.work);
        for (uint32_t i = 0; i < w->touch_count; i++) {
            const Touch touch = w->touches[i];
            call_touch(L, touch.a, touch.b, touch.began);
            call_touch(L, touch.b, touch.a, touch.began);
        }
        for (uint32_t id = 0; (id = world_faded(w, id)) != 0;) {   // last, so that rules can still make it whole
            const Blame me = {.kind = kind_of(&s->kinds, w, id), .slot = ON_REMOVE, .id = id};
            begin_callback(s, "on_remove", NULL);                  // remove_thing says whose
            remove_thing(L, id);
            callback_over(L, me);
        }
    }
    if (s->next_scene[0]) enter_room(L, s->next_scene);
    return 0;
}

static int p_enter_first(lua_State *L) {
    enter_room(L, self(L)->next_scene);
    return 0;
}
bool script_enter_first(Script *s) {
    if (!s->aside.enters_first) return true;
    s->dirty = true;
    mistakes_begin(s);
    return script_guarded(s, p_enter_first, NULL);
}

bool script_room_tick(Script *s, const ScriptInput *in, uint32_t born, bool frozen) {
    const ScriptInput copy = *in;
    RoomTick t = {.in = &copy, .born = born, .frozen = frozen};
    s->dirty = true;
    mistakes_tick(s);
    return script_guarded(s, p_room_tick, &t);
}

// ---- functions of qge ----
static const char *kind_argument(lua_State *L, int i) {
    const char *kind = text_argument(L, i, "kind", THING_NAME - 1);
    if (kind[0]) {
        const Kinds *kinds = &self(L)->kinds;
        for (uint32_t k = 0; k < kinds->count; k++)
            if (strcmp(kinds->names[k], kind) == 0) return kind;
        push_no_kind(L, kinds, kind);
        luaL_error(L, "%s: %s", running(L), lua_tostring(L, -1));
    }
    return kind;
}
// Scripts have z upwards. On the ground x and y count, y away from the camera, and in a room that is seen from the side x and z. The
// functions of the world call the second one z everywhere, and it is the other way round there: less further away, and less higher up.
bool in_side(lua_State *L) { const World *w = self(L)->room.world; return w && w->scene.side; }
const char *second_name(lua_State *L) { return in_side(L) ? "z" : "y"; }
float over(float v) { return v != 0 ? -v : 0; }                    // the second one from here to there, or back. No -0

static float metres(lua_State *L, int i, const char *argument) { return (float)number(L, i, argument, -WORLD_FAR, WORLD_FAR); }
static const Body *body_at(lua_State *L, uint32_t id) { const World *w = self(L)->room.world; return &w->bodies[world_index(w, id)]; }

static int push_list(lua_State *L, const uint32_t *ids, uint32_t count) {
    lua_createtable(L, (int)count, 0);
    for (uint32_t i = 0; i < count; i++) {
        push_thing(L, ids[i]);
        lua_rawseti(L, -2, (lua_Integer)i + 1);
    }
    return 1;
}

static int api_spawn(lua_State *L) {
    Script *s = self(L);
    World *w = s->room.world;
    lua_settop(L, 4);
    const PropValue kind = {.text = kind_argument(L, 1), .bytes = (uint32_t)strlen(lua_tostring(L, 1))};
    const bool side = w->scene.side;
    const float x = metres(L, 2, "x"), second = metres(L, 3, second_name(L));
    const PropValue at = {.n = {x, side ? 0 : second, side ? second : 0}};
    if (!lua_isnil(L, 4) && !lua_istable(L, 4)) return bad_argument(L, "fields", lua_pushfstring(L, "must be a table, such as { hp = 30 }, got a %s", type_name(L, 4)));
    if (s->coming_count == SPAWN_DEPTH) return luaL_error(L, "%s: %d things are being made inside of each other", running(L), SPAWN_DEPTH);
    const uint32_t id = world_add(w);
    if (!id) return luaL_error(L, "%s: the room is full, it holds %d things. Take away with me:remove() what is not needed any more", running(L), MAX_THINGS);
    s->coming[s->coming_count++] = id;                             // until its on_spawn is over: safe_pcall takes away what was only begun
    world_set(w, id, (uint32_t)prop_find(&THING_TABLE, "at", 2), &at, NULL);
    world_set(w, id, (uint32_t)prop_find(&THING_TABLE, "kind", 4), &kind, NULL);
    if (!kind.bytes) {                                             // only something to look at, unless its fields give it a shape
        const PropValue none = {.n = {SHAPE_NONE}};
        world_set_from_kind(w, id, (uint32_t)prop_find(&THING_TABLE, "shape", 5), &none, NULL);
    }
    if (lua_isnil(L, 4)) {
        kind_given(s, id, NULL, -1);
    } else {
        // What is said here counts more than what the kind says. One number of three, such as vx, changes what the kind gave.
        char label[64];
        uint32_t count;
        thing_label(s, id, label, sizeof label);
        const char *who = lua_pushfstring(L, "%s: %s", running(L), label);
        const Key *keys = sorted_keys(L, 4, &count);
        if (!keys) return luaL_error(L, "%s: %s", who, lua_tostring(L, -1));
        for (int round = 0; round < 2; round++) {
            for (uint32_t i = 0; i < count; i++) {
                const Prop *p = NULL;
                push_key(L, &keys[i]);
                lua_pushvalue(L, -1);
                lua_rawget(L, 4);
                const FieldKind field = field_kind(L, who, -2, &p);
                const char *const GIVEN[] = {"id", "kind", "at", "x", second_name(L)};
                for (int k = 0; round == 0 && k < 5; k++)
                    if (strcmp(keys[i].text, GIVEN[k]) == 0) return luaL_error(L, "%s: '%s' does not belong into the fields: write qge.spawn(kind, x, %s, fields)", who, GIVEN[k], GIVEN[4]);
                if (field == FIELD_WHOLE && round == 0) set_property(L, w, id, who, -2, -1);
                if (field != FIELD_WHOLE && round == 1) set_field(L, id, who, -2, -1);
                lua_pop(L, 2);
            }
            if (round == 0) kind_given(s, id, NULL, -1);
        }
        keys_drop(L, keys);
    }
    call_spawn(L, id);
    s->coming_count--;
    push_thing(L, id);
    return 1;
}

static int api_load_scene(lua_State *L) {
    Script *s = self(L);
    const char *name = text_argument(L, 1, "name", ASSET_NAME - 1), *text;
    size_t bytes;
    if (!name[0]) return bad_argument(L, "name", "is empty");
    if (!scene_text(s, name, &text, &bytes)) return luaL_error(L, "%s: there is no scenes/%s.scene", running(L), name);
    memset(s->next_scene, 0, sizeof s->next_scene);
    memcpy(s->next_scene, name, strlen(name));
    return 0;
}

static int api_things(lua_State *L) {
    uint32_t ids[MAX_THINGS];
    const Ask ask = {.kind = lua_isnoneornil(L, 1) ? NULL : kind_argument(L, 1)};
    return push_list(L, ids, world_all(self(L)->room.world, &ask, ids, MAX_THINGS));
}

static int api_nearest(lua_State *L) {
    Ask ask = {.kind = kind_argument(L, 1)};
    float x, z;
    int next = 4;
    if (lua_type(L, 2) == LUA_TNUMBER) {
        x = metres(L, 2, "x");
        z = over(metres(L, 3, second_name(L)));
    } else {
        ask.except = thing_argument(L, 2, "me");
        x = body_at(L, ask.except)->mid[0];
        z = body_at(L, ask.except)->mid[1];
        next = 3;
        if (lua_gettop(L) > 3) return luaL_error(L, "%s takes a kind, a thing and how far, got %d arguments", running(L), lua_gettop(L));
    }
    const float within = lua_isnoneornil(L, next) ? 4 * WORLD_FAR : (float)number(L, next, "within", 0, 4 * WORLD_FAR);
    push_thing(L, world_nearest(self(L)->room.world, x, z, within, &ask));
    return 1;
}

static int api_hit(lua_State *L) {
    const World *w = self(L)->room.world;
    const uint32_t me = thing_argument(L, 1, "me");
    const Body *b = body_at(L, me);
    Options o = options_begin(L, 2, "distance = 1");
    const float distance = option_number(&o, "distance", 1.5, 0, WORLD_FAR), width = option_number(&o, "width", 360, 0, 360);
    const float turn = option_degrees(&o, "turn", w->scene.side ? world_looks(w, world_index(w, me)) : b->turn);
    const float x = option_number(&o, "x", b->mid[0], -WORLD_FAR, WORLD_FAR), z = over(option_number(&o, second_name(L), over(b->mid[1]), -WORLD_FAR, WORLD_FAR));
    Ask ask = {.except = me, .not_team = b->team};
    int32_t team = -1;
    if (option(&o, "team")) {                                      // the option stays on the stack, and so does the text of the next
        team = whole(L, -1, "team", 0, 255);
        ask.not_team = 0;
    }
    if (option(&o, "kind")) ask.kind = kind_argument(L, lua_gettop(L));
    options_end(&o);
    uint32_t ids[MAX_THINGS], count = world_arc(w, x, z, distance, turn, width, &ask, ids, MAX_THINGS), kept = 0;
    for (uint32_t i = 0; i < count; i++) {
        const uint32_t index = world_index(w, ids[i]);
        if (!ask.kind && !w->things[index].kind[0]) continue;      // walls, floors and lamps feel nothing
        if (team >= 0 && w->bodies[index].team != team) continue;
        ids[kept++] = ids[i];
    }
    return push_list(L, ids, kept);
}

static int api_ray(lua_State *L) {
    const float x = metres(L, 1, "x"), z = over(metres(L, 2, second_name(L))), to_x = metres(L, 3, "to_x"), to_z = over(metres(L, 4, in_side(L) ? "to_z" : "to_y"));
    Options o = options_begin(L, 5, "radius = 0.3");
    const float radius = option_number(&o, "radius", 0, 0, 100);
    Ask ask = {.only = option_yes(&o, "walls", false) ? ASK_WALLS : ASK_TALL};
    if (option(&o, "except")) ask.except = thing_argument(L, lua_gettop(L), "except");
    if (option(&o, "kind")) {
        ask.kind = kind_argument(L, lua_gettop(L));
        if (ask.only == ASK_TALL) ask.only = ASK_ALL;
    }
    options_end(&o);
    RayHit hit;
    if (!world_ray(self(L)->room.world, x, z, to_x, to_z, radius, &ask, &hit)) return 0;
    if (hit.id) push_thing(L, hit.id);
    else lua_pushboolean(L, 1);                                    // the land is no thing, but it is there
    lua_pushnumber(L, hit.distance);
    lua_pushnumber(L, hit.x);
    lua_pushnumber(L, over(hit.z));
    lua_pushnumber(L, hit.nx);
    lua_pushnumber(L, over(hit.nz));
    return 6;
}

static int api_find(lua_State *L) {
    const World *w = self(L)->room.world;
    const char *name = text_argument(L, 1, "name", THING_NAME - 1);
    uint32_t found = 0;
    for (uint32_t i = 0; name[0] && !found && i < w->count; i++)
        if (strcmp(w->things[i].name, name) == 0) found = w->ids[i];
    push_thing(L, found);
    return 1;
}

static int api_room(lua_State *L) {
    push_reference(L, 0, 0);
    return 1;
}

static int api_follow(lua_State *L) {
    world_follow(self(L)->room.world, lua_isnoneornil(L, 1) ? 0 : thing_argument(L, 1, "thing"));
    return 0;
}

static int api_shake(lua_State *L) {
    const float far = (float)number(L, 1, "metres", 0, 10);
    const int32_t ticks = whole(L, 2, "ticks", 0, 3600);
    if (lua_isnoneornil(L, 3)) world_shake(self(L)->room.world, far, ticks);
    else world_shake_along(self(L)->room.world, far, ticks, degrees(L, 3, "turn"));
    return 0;
}

static int api_freeze(lua_State *L) {
    world_freeze(self(L)->room.world, whole(L, 1, "ticks", 0, 3600));
    return 0;
}

static int api_slow(lua_State *L) {
    const float factor = (float)number(L, 1, "factor", 0.1, 1);
    world_slow(self(L)->room.world, factor, factor == 1 && lua_isnoneornil(L, 2) ? 0 : whole(L, 2, "ticks", 0, 3600));
    return 0;
}

static int api_flash(lua_State *L) {
    const uint32_t color = (uint32_t)whole(L, 1, "color", 0, UINT32_MAX);
    world_flash(self(L)->room.world, color, whole(L, 2, "ticks", 0, 3600));
    return 0;
}

static int api_sparks(lua_State *L) {
    const Script *s = self(L);
    Options o = options_begin(L, 1, "at = me");
    ScriptSparks b = {.color = 0xFFB050FFu};
    const bool at = option(&o, "at");
    const Body *place = at ? body_at(L, thing_argument(L, lua_gettop(L), "at")) : NULL;
    b.side = in_side(L);
    const bool has_x = option(&o, "x"), has_second = option(&o, second_name(L));
    if (!place && !(has_x && has_second)) return luaL_error(L, "%s: say where: { at = me } or { x = ..., %s = ... }", running(L), second_name(L));
    o.count -= 2;                                                  // both are asked again, now with the place of `at` to fall back on
    b.x = option_number(&o, "x", place ? place->at[0] : 0, -WORLD_FAR, WORLD_FAR);
    b.z = over(option_number(&o, "y", place ? over(place->at[2]) : 0, -WORLD_FAR, WORLD_FAR));
    b.y = option_number(&o, "z", place ? place->at[1] + 1 : 1, -WORLD_FAR, WORLD_FAR);         // up there
    b.turn = option_degrees(&o, "turn", 0);
    b.width = option_number(&o, "width", 360, 0, 360);
    b.speed = option_number(&o, "speed", 4, 0, 100);
    b.up = option_number(&o, "up", 3, -100, 100);
    b.gravity = option_number(&o, "gravity", 10, -100, 100);
    b.size = option_number(&o, "size", 0.08, 0.001, 10);
    b.seconds = option_number(&o, "seconds", 0.4, 0.01, 10);
    b.cover = option_number(&o, "cover", 0, 0, 1);
    b.count = option(&o, "count") ? whole(L, -1, "count", 0, 1000) : 12;
    if (option(&o, "image")) {                                     // a picture has colours of its own
        const char *name = text_argument(L, lua_gettop(L), "image", ASSET_NAME - 1);
        memcpy(b.image, name, strlen(name) + 1);
        b.color = 0xFFFFFFFFu;
    }
    b.glow = option_number(&o, "glow", b.image[0] ? 1 : 2, 0, 20);
    if (option(&o, "color")) b.color = (uint32_t)whole(L, -1, "color", 0, UINT32_MAX);
    b.trail = option_number(&o, "trail", 0, 0, 1);
    if (option(&o, "into")) {
        const int at_into = lua_gettop(L);
        if (!lua_istable(L, at_into)) return luaL_error(L, "%s: into is a table: { into = { count = 5, speed = 2 } }", running(L));
        Options i = options_begin(L, at_into, "count = 5");
        b.into.count = option(&i, "count") ? whole(L, -1, "count", 0, 100) : 5;
        b.into.speed = option_number(&i, "speed", 2, 0, 100);
        b.into.up = option_number(&i, "up", 1, -100, 100);
        b.into.gravity = option_number(&i, "gravity", b.gravity, -100, 100);
        b.into.size = option_number(&i, "size", b.size * 0.6, 0.001, 10);
        b.into.seconds = option_number(&i, "seconds", 0.3, 0.01, 10);
        b.into.cover = option_number(&i, "cover", b.cover, 0, 1);
        b.into.color = b.color;
        if (option(&i, "image")) {
            const char *name = text_argument(L, lua_gettop(L), "image", ASSET_NAME - 1);
            memcpy(b.into.image, name, strlen(name) + 1);
            b.into.color = 0xFFFFFFFFu;
        }
        b.into.glow = option_number(&i, "glow", b.into.image[0] ? 1 : b.glow, 0, 20);
        if (option(&i, "color")) b.into.color = (uint32_t)whole(L, -1, "color", 0, UINT32_MAX);
        b.into.lands = option(&i, "lands") && lua_toboolean(L, -1);
        options_end(&i);
    }
    options_end(&o);
    if (place) b.into.color = (b.into.color & ~255u) | (uint32_t)((float)(b.into.color & 255) * place->shown + 0.5f);
    if (place) b.color = (b.color & ~255u) | (uint32_t)((float)(b.color & 255) * place->shown + 0.5f);      // whoever fades does not throw bright sparks
    if (s->host.sparks && b.count) s->host.sparks(s->host.ctx, &b);
    return 0;
}

// Either x, y and z in the room, or a thing and a height over it.
static int api_to_screen(lua_State *L) {
    const ScriptHost *host = &self(L)->host;
    const int count = lua_gettop(L);
    const bool place = count == 3 || lua_type(L, 1) == LUA_TNUMBER;
    const uint32_t id = place ? 0 : thing_argument(L, 1, "thing");
    float at[3] = {0};
    if (place) {
        static const char *const NAMES[3] = {"x", "y", "z"};
        if (count < 3) bad_argument(L, NAMES[count], "is missing: give x, y and z, or a thing and how high above it");
        for (int i = 0; i < 3; i++) at[i] = (float)number(L, i + 1, NAMES[i], -WORLD_FAR, WORLD_FAR);
        const float up = at[2];
        at[2] = over(at[1]), at[1] = up;
    } else if (count == 2) {
        at[1] = (float)number(L, 2, "height", -WORLD_FAR, WORLD_FAR);
    }
    int32_t on_screen[2] = {0};
    const bool seen = host->to_screen && host->to_screen(host->ctx, id, at, on_screen);
    lua_pushinteger(L, on_screen[0]);
    lua_pushinteger(L, on_screen[1]);
    lua_pushboolean(L, seen);
    return 3;
}

// The name of the key that a player presses for an action, for hints.
static int api_key(lua_State *L) {
    static const char *const NAMES[] = {"attack", "special", "dash", "use", "first", "second", "menu", "jump", "walk"};        // bit n is the nth, and walking is none
    const ScriptHost *host = &self(L)->host;
    size_t bytes;
    if (lua_type(L, 1) != LUA_TSTRING) return bad_argument(L, "action", lua_pushfstring(L, "must be a text such as \"use\", got a %s", type_name(L, 1)));
    const char *name = lua_tolstring(L, 1, &bytes);
    uint32_t i = 0;
    while (i <= ACTION_COUNT && strcmp(NAMES[i], name) != 0) i++;
    if (i > ACTION_COUNT) {
        const int32_t near = nearest_word(name, bytes, NAMES, ACTION_COUNT + 1);
        if (near >= 0) return luaL_error(L, "qge.key: there is no action '%s'. Did you mean '%s'?", name, NAMES[near]);
        return luaL_error(L, "qge.key: there is no action '%s'. There are walk, attack, special, jump, dash, use, first, second and menu", name);
    }
    char out[64] = "";
    if (host->key_name) host->key_name(host->ctx, i < ACTION_COUNT ? 1u << i : 0, out, sizeof out);
    lua_pushstring(L, out);
    return 1;
}

static int api_sin(lua_State *L) {
    float x, z;
    world_direction(degrees(L, 1, "degrees"), &x, &z);
    lua_pushnumber(L, x);
    return 1;
}

static int api_cos(lua_State *L) {
    float x, z;
    world_direction(degrees(L, 1, "degrees"), &x, &z);
    lua_pushnumber(L, z);
    return 1;
}

static int api_direction(lua_State *L) {
    float x, z;
    world_direction(degrees(L, 1, "turn"), &x, &z);
    lua_pushnumber(L, x);
    lua_pushnumber(L, over(z));
    return 2;
}

static int api_turn_to(lua_State *L) {
    const float dx = (float)number(L, 1, "dx", -1e6, 1e6), dz = over((float)number(L, 2, in_side(L) ? "dz" : "dy", -1e6, 1e6));
    lua_pushnumber(L, world_turn_to(dx, dz));
    return 1;
}

static int api_sqrt(lua_State *L) {
    lua_pushnumber(L, sqrt(number(L, 1, "n", 0, 1e300)));
    return 1;
}

// ---- rooms that are seen from the side, and other rooms ----
static const char *const LAND_WORDS[LAND_KINDS] = {"", "solid", "low", "up", "down", "up_1", "up_2", "down_1", "down_2"};
static int side_only(lua_State *L) { return luaL_error(L, "%s: this room is seen from above. Say side = yes in its scene", running(L)); }

static int api_land(lua_State *L) {
    const World *w = self(L)->room.world;
    if (!w->scene.side) return side_only(L);
    const uint8_t kind = world_land(w, metres(L, 1, "x"), metres(L, 2, "z"));
    if (kind) lua_pushstring(L, LAND_WORDS[kind]);
    else lua_pushnil(L);
    return 1;
}

static int api_set_land(lua_State *L) {
    World *w = self(L)->room.world;
    if (!w->scene.side) return side_only(L);
    const float x = metres(L, 1, "x"), z = metres(L, 2, "z");
    const char *word = lua_isnil(L, 3) ? "" : text_argument(L, 3, "what", 15);
    uint8_t kind = 0;
    while (kind < LAND_KINDS && strcmp(LAND_WORDS[kind], word) != 0) kind++;
    if (kind == LAND_KINDS) {
        const int32_t near = nearest_word(word, strlen(word), LAND_WORDS + 1, LAND_KINDS - 1);
        const char *meant = near < 0 ? "" : lua_pushfstring(L, ". Did you mean '%s'?", LAND_WORDS[near + 1]);
        return bad_argument(L, "what", lua_pushfstring(L, "is '%s'. There are nil, solid, low, up, down, up_1, up_2, down_1 and down_2%s", word, meant));
    }
    const uint32_t wide = lua_isnoneornil(L, 4) ? 1 : (uint32_t)whole(L, 4, "wide", 1, LAND_SIDE), high = lua_isnoneornil(L, 5) ? 1 : (uint32_t)whole(L, 5, "high", 1, LAND_SIDE);
    lua_pushboolean(L, world_land_put(w, (int32_t)floorf(x), (int32_t)floorf(z), wide, high, kind));
    return 1;
}

static void put_number(lua_State *L, const char *name, double n) { lua_pushnumber(L, n); lua_setfield(L, -2, name); }
static void put_whole(lua_State *L, const char *name, lua_Integer n) { lua_pushinteger(L, n); lua_setfield(L, -2, name); }
static void put_own_fields(lua_State *L, const World *w, uint32_t id) {
    OwnField own;
    for (uint32_t n = 0; world_own(w, id, n, &own); n++) push_word(L, own.value), lua_setfield(L, -2, own.name);
}

// The open part of a land, as few boxes: each goes as far to the right as it can, and then as far up.
static void push_open(lua_State *L, const Land *l) {
    static _Thread_local bool open[LAND_CELLS];
    const uint32_t count = l->w * l->h;
    for (uint32_t i = 0; i < count; i++) open[i] = l->cells[i] != LAND_SOLID;
    lua_newtable(L);
    lua_Integer n = 0;
    for (uint32_t at = 0; at < count; at++) {
        if (!open[at]) continue;
        const uint32_t x = at % l->w, y = at / l->w;
        uint32_t wide = 1, high = 1;
        while (x + wide < l->w && open[at + wide]) wide++;
        for (bool more = true; more && y + high < l->h; high += more)
            for (uint32_t k = 0; k < wide && more; k++) more = open[at + high * l->w + k];
        for (uint32_t row = 0; row < high; row++) memset(open + at + (size_t)row * l->w, 0, wide);
        lua_createtable(L, 0, 4);
        put_whole(L, "x", l->x + (lua_Integer)x), put_whole(L, "z", l->y + (lua_Integer)y), put_whole(L, "wide", wide), put_whole(L, "high", high);
        lua_rawseti(L, -2, ++n);
    }
}

// What a scene file says, without going there: for a map, or for a door that has to know the other side.
static int api_scene(lua_State *L) {
    Script *s = self(L);
    const char *name = text_argument(L, 1, "name", ASSET_NAME - 1), *text;
    size_t bytes;
    SceneError error;
    if (!scene_text(s, name, &text, &bytes)) return luaL_error(L, "%s: there is no scenes/%s.scene", running(L), name);
    const World *w = scene_look(s->room.work, text, bytes, &error);
    if (!w) return luaL_error(L, "scenes/%s.scene:%d: %s", name, (int)error.line, error.message);
    lua_newtable(L);
    put_own_fields(L, w, 0);
    put_whole(L, "x", w->land.x), put_whole(L, "z", w->land.y), put_whole(L, "wide", w->land.w), put_whole(L, "high", w->land.h);
    lua_pushboolean(L, w->scene.side);
    lua_setfield(L, -2, "side");
    push_open(L, &w->land);
    lua_setfield(L, -2, "open");
    lua_newtable(L);
    lua_Integer n = 0;
    for (uint32_t i = 0; i < w->count; i++) {
        const Thing *t = &w->things[i];
        if (!t->kind[0]) continue;                                 // scenery
        lua_newtable(L);
        put_own_fields(L, w, t->id);
        lua_pushstring(L, t->kind), lua_setfield(L, -2, "kind");
        lua_pushstring(L, t->name), lua_setfield(L, -2, "name");
        put_whole(L, "id", t->id);
        put_number(L, "x", t->at[0]), put_number(L, "y", over(t->at[2])), put_number(L, "z", t->at[1]), put_number(L, "turn", t->turn);
        put_number(L, "width", t->size[0]), put_number(L, "depth", t->size[2]), put_number(L, "height", t->size[1]);
        lua_rawseti(L, -2, ++n);
    }
    lua_setfield(L, -2, "things");
    return 1;
}

const ApiFunction ROOM_API[] = {
    {"land", api_land, 2, 2, IN_RULES | IN_DRAW | IN_ROOM},
    {"set_land", api_set_land, 3, 5, IN_RULES | IN_ROOM},
    {"scene", api_scene, 1, 1, IN_RULES | IN_DRAW | IN_ROOM},
    {"spawn", api_spawn, 3, 4, IN_RULES | IN_ROOM},
    {"load_scene", api_load_scene, 1, 1, IN_RULES | IN_ROOM},
    {"things", api_things, 0, 1, IN_RULES | IN_DRAW | IN_ROOM},
    {"nearest", api_nearest, 2, 4, IN_RULES | IN_DRAW | IN_ROOM},
    {"hit", api_hit, 1, 2, IN_RULES | IN_DRAW | IN_ROOM},
    {"ray", api_ray, 4, 5, IN_RULES | IN_DRAW | IN_ROOM},
    {"find", api_find, 1, 1, IN_RULES | IN_DRAW | IN_ROOM},
    {"room", api_room, 0, 0, IN_RULES | IN_DRAW | IN_ROOM},
    {"follow", api_follow, 0, 1, IN_RULES | IN_ROOM},
    {"shake", api_shake, 2, 3, IN_RULES | IN_ROOM},
    {"freeze", api_freeze, 1, 1, IN_RULES | IN_ROOM},
    {"slow", api_slow, 1, 2, IN_RULES | IN_ROOM},
    {"flash", api_flash, 2, 2, IN_RULES | IN_ROOM},
    {"sparks", api_sparks, 1, 1, IN_RULES | IN_ROOM},
    {"to_screen", api_to_screen, 1, 3, IN_DRAW | IN_ROOM},
    {"key", api_key, 1, 1, IN_DRAW},
    {"sin", api_sin, 1, 1, IN_ALL},
    {"cos", api_cos, 1, 1, IN_ALL},
    {"turn_to", api_turn_to, 2, 2, IN_ALL},
    {"direction", api_direction, 1, 1, IN_ALL},
    {"sqrt", api_sqrt, 1, 1, IN_ALL},
};
uint32_t room_api_count(void) { return sizeof ROOM_API / sizeof *ROOM_API; }

// ---- input ----
static const char *const ACTIONS[] = {"attack", "special", "dash", "use", "first", "second", "menu", "jump"};
_Static_assert(sizeof ACTIONS / sizeof *ACTIONS == ACTION_COUNT, "bit n is the nth name");
static const char INPUT_KEY;                                       // its address is the key in the registry

static bool is_input(lua_State *L, int i) {
    if (!lua_istable(L, i) || !lua_getmetatable(L, i)) return false;
    lua_rawgetp(L, LUA_REGISTRYINDEX, &INPUT_KEY);
    const bool same = lua_rawequal(L, -1, -2);
    lua_pop(L, 2);
    return same;
}

static uint8_t action(lua_State *L, int i, const char *function) {
    if (!self(L)->has_input) luaL_error(L, "input:%s works only while on_tick runs", function);
    if (lua_type(L, i) != LUA_TSTRING) luaL_error(L, "input:%s: name must be a text such as \"attack\", got a %s", function, type_name(L, i));
    size_t bytes;
    const char *name = lua_tolstring(L, i, &bytes);
    for (int k = 0; k < ACTION_COUNT; k++)
        if (strcmp(ACTIONS[k], name) == 0) return (uint8_t)(1 << k);
    const int32_t near = nearest_word(name, bytes, ACTIONS, ACTION_COUNT);
    if (near >= 0) luaL_error(L, "input:%s: there is no action '%s'. Did you mean '%s'?", function, name, ACTIONS[near]);
    return (uint8_t)luaL_error(L, "input:%s: there is no action '%s'. There are attack, special, jump, dash, use, first, second and menu", function, name);
}

// A desk keeps nothing of the last tick but the left button, and its saves are as they were in v0.1.
static void remark_desk(lua_State *L, const char *function) {
    Script *s = self(L);
    if (s->input.aims || s->told_of_presses) return;
    s->told_of_presses = true;
    remark(L, NULL, "input:%s is never true on a desk. Ask input:down in every tick and keep in `state` what it said in the last one", function);
}

static int input_down(lua_State *L) {
    if (!is_input(L, 1)) return luaL_error(L, "input.down: write it with a colon, as in input:down(\"attack\")");
    const uint8_t bit = action(L, 2, "down");
    lua_pushboolean(L, self(L)->input.down & bit);
    return 1;
}

static int input_released(lua_State *L) {
    if (!is_input(L, 1)) return luaL_error(L, "input.released: write it with a colon, as in input:released(\"attack\")");
    const uint8_t bit = action(L, 2, "released");
    remark_desk(L, "released");
    lua_pushboolean(L, self(L)->input.went_up & bit);
    return 1;
}

static int input_steer(lua_State *L) {
    if (!is_input(L, 1)) return luaL_error(L, "input.steer: write it with a colon, as in local x, y = input:steer()");
    const ScriptInput *in = &self(L)->input;
    lua_pushnumber(L, in->steer_x);
    lua_pushnumber(L, in->steer_y);
    lua_pushboolean(L, in->gamepad);
    return 3;
}

static int input_wheel_of(lua_State *L) {
    if (!is_input(L, 1)) return luaL_error(L, "input.wheel: write it with a colon, as in local by = input:wheel()");
    if (!self(L)->has_input) return luaL_error(L, "input:wheel works only while on_tick runs");
    lua_pushinteger(L, self(L)->input.wheel);
    return 1;
}

// input.pressed is true or false since v0.1, and input:pressed("dash") asks for an action. So a yes or no can be called, but
// only like this.
static int yes_no_call(lua_State *L) {
    if (is_input(L, 2)) {
        const uint8_t bit = action(L, 3, "pressed");
        remark_desk(L, "pressed");
        lua_pushboolean(L, self(L)->input.went_down & bit);
        return 1;
    }
    for (int k = 0; self(L)->has_input && lua_type(L, 2) == LUA_TSTRING && k < ACTION_COUNT; k++)
        if (strcmp(lua_tostring(L, 2), ACTIONS[k]) == 0) return luaL_error(L, "input.pressed: write it with a colon, as in input:pressed(\"attack\")");
    return luaL_error(L, "attempt to call a boolean value");
}

void input_setup(lua_State *L) {
    lua_newtable(L);
    lua_newtable(L);
    lua_pushcfunction(L, input_down);
    lua_setfield(L, -2, "down");
    lua_pushcfunction(L, input_released);
    lua_setfield(L, -2, "released");
    lua_pushcfunction(L, input_steer);
    lua_setfield(L, -2, "steer");
    lua_pushcfunction(L, input_wheel_of);
    lua_setfield(L, -2, "wheel");
    lua_setfield(L, -2, "__index");
    lua_rawsetp(L, LUA_REGISTRYINDEX, &INPUT_KEY);

    lua_pushboolean(L, 1);                                         // all booleans share one metatable
    lua_newtable(L);
    lua_pushcfunction(L, yes_no_call);
    lua_setfield(L, -2, "__call");
    lua_setmetatable(L, -2);
    lua_pop(L, 1);
}

void push_input(lua_State *L, const ScriptInput *in) {
    Script *s = self(L);
    s->input = *in;
    s->has_input = true;
    lua_createtable(L, 0, in->aims ? 8 : 3);
    lua_pushinteger(L, in->x);
    lua_setfield(L, -2, "x");
    lua_pushinteger(L, in->y);
    lua_setfield(L, -2, "y");
    lua_pushboolean(L, in->pressed);
    lua_setfield(L, -2, "pressed");
    if (in->aims) {                                                // a desk game gets exactly what it got in v0.1: it may keep this table
        const struct { const char *name; float n; } ROOM[] = {{"move_x", in->move_x}, {in->side ? "move_z" : "move_y", over(in->move_z)}, {"aim_x", in->aim_x}, {in->side ? "aim_z" : "aim_y", over(in->aim_z)}};
        for (int i = 0; i < 4; i++) {
            lua_pushnumber(L, ROOM[i].n);
            lua_setfield(L, -2, ROOM[i].name);
        }
        lua_pushboolean(L, in->gamepad);
        lua_setfield(L, -2, "gamepad");
    }
    lua_rawgetp(L, LUA_REGISTRYINDEX, &INPUT_KEY);
    lua_setmetatable(L, -2);
}

// ---- for src/agent ----
const char *script_kind_name(const Script *s, uint32_t nth) { return nth < s->kinds.count ? s->kinds.names[nth] : NULL; }
const World *script_kinds(const Script *s) { return s->kinds.has_room ? s->kinds.gives : NULL; }
const char *script_first_scene(const Script *s) { return s->kinds.has_room ? s->kinds.scene : ""; }
