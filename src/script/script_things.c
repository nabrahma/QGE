// A thing as a Lua value. It is only a number, the room and the id, so it makes no garbage, needs no list of who is alive, is
// the same value every time, and can be saved. What it means is looked up in the world with every use, so a thing that is gone
// is always noticed. Its own fields are a Lua table in Script.own.
#include "script/script_private.h"
#include <assert.h>
#include <math.h>
#include <stdio.h>
#include <string.h>

_Static_assert(sizeof(void *) == 8, "a light userdata holds the room and the id");

// ---- the value ----
void push_reference(lua_State *L, uint32_t room, uint32_t id) { lua_pushlightuserdata(L, (void *)(uintptr_t)((uint64_t)room << 32 | id)); }
void push_thing(lua_State *L, uint32_t id) {
    if (id) push_reference(L, self(L)->room_number, id);
    else lua_pushnil(L);
}

bool is_thing(lua_State *L, int i, uint32_t *room, uint32_t *id) {
    if (!lua_islightuserdata(L, i)) return false;
    const uint64_t n = (uint64_t)(uintptr_t)lua_touserdata(L, i);
    *room = (uint32_t)(n >> 32);
    *id = (uint32_t)n;
    return true;
}

static bool there(const Script *s, uint32_t room, uint32_t id) { return room == s->room_number && world_index(s->room.world, id) != NO_THING; }

#define GONE_TEXT "this thing is gone. Ask for its .gone first, wherever a thing may have been removed"

uint32_t thing_argument(lua_State *L, int i, const char *argument) {
    uint32_t room = 0, id = 0;
    if (!is_thing(L, i, &room, &id) || !id) return (uint32_t)bad_argument(L, argument, lua_pushfstring(L, "must be a thing, got a %s", type_name(L, i)));
    if (!there(self(L), room, id)) bad_argument(L, argument, "is gone: ask for its .gone first");
    return id;
}

void thing_label(const Script *s, uint32_t id, char *out, size_t cap) {
    const Thing *t = id ? world_thing(s->room.world, id) : NULL;
    if (id) snprintf(out, cap, "%s %u", t && t->kind[0] ? t->kind : "thing", id);
    else snprintf(out, cap, "the room");
}

bool push_own(lua_State *L, uint32_t id, bool make) {
    lua_rawgeti(L, LUA_REGISTRYINDEX, self(L)->own);
    if (lua_rawgeti(L, -1, id) == LUA_TTABLE) { lua_remove(L, -2); return true; }
    lua_pop(L, 1);
    if (!make) { lua_pop(L, 1); return false; }
    lua_newtable(L);
    lua_pushvalue(L, -1);
    lua_rawseti(L, -3, id);
    lua_remove(L, -2);
    return true;
}

// ---- words that were probably meant ----
static uint32_t steps_between(const char *a, uint32_t na, const char *b, uint32_t nb) {   // letters to change, add, leave out or swap
    enum { MOST = 40 };
    uint32_t row[3][MOST + 1];
    if (na > MOST || nb > MOST) return MOST;
    for (uint32_t k = 0; k <= nb; k++) row[0][k] = k;
    for (uint32_t i = 1; i <= na; i++) {
        uint32_t *now = row[i % 3], *up = row[(i + 2) % 3], *up2 = row[(i + 1) % 3];
        now[0] = i;
        for (uint32_t k = 1; k <= nb; k++) {
            uint32_t best = up[k - 1] + (a[i - 1] != b[k - 1]);
            if (up[k] + 1 < best) best = up[k] + 1;
            if (now[k - 1] + 1 < best) best = now[k - 1] + 1;
            if (i > 1 && k > 1 && a[i - 1] == b[k - 2] && a[i - 2] == b[k - 1] && up2[k - 2] + 1 < best) best = up2[k - 2] + 1;
            now[k] = best;
        }
    }
    return row[na % 3][nb];
}

int32_t nearest_word(const char *word, size_t bytes, const char *const *words, uint32_t count) {
    int32_t found = -1;
    uint32_t best = (uint32_t)(bytes < 40 ? bytes / 2 + 1 : 0);    // half of it may be wrong
    for (uint32_t i = 0; i < count; i++) {
        const uint32_t steps = steps_between(word, (uint32_t)bytes, words[i], (uint32_t)strlen(words[i]));
        if (steps < best) best = steps, found = (int32_t)i;
    }
    return found;
}

static char plain(char c) { return c >= 'A' && c <= 'Z' ? (char)(c + 32) : c; }
static bool same_letters(const char *a, const char *b) {           // clipSpeed is clip_speed
    for (;; a++, b++) {
        while (*a == '_') a++;
        while (*b == '_') b++;
        if (plain(*a) != plain(*b)) return false;
        if (!*a) return true;
    }
}

// Is `name` a slip of the pen for `right`? Not as generous as nearest_word: every own field of a game passes through here, and
// `turns`, `bounces` or `same` are good names. One letter off in five or more, two letters swapped, or other capitals.
bool close_to(const char *name, uint32_t bytes, const char *right) {
    const uint32_t n = (uint32_t)strlen(right);
    if (same_letters(name, right)) return true;
    if (bytes == n + 1 && memcmp(name, right, n) == 0) return false;                       // a plural, or a number behind it
    if (n < 4 || steps_between(name, bytes, right, n) != 1) return false;
    if (n > 4) return true;
    if (bytes != n) return false;
    for (uint32_t i = 0; i + 1 < n; i++)
        if (name[i] != right[i]) return name[i] == right[i + 1] && name[i + 1] == right[i];
    return false;
}

// ---- what a name means ----
// Every name is looked up in a table that also remembers the names that turned out to be own fields.
enum { MEANS_OWN = 1, MEANS_PROP, MEANS_PART, MEANS_THREE, MEANS_METHOD, MEANS_GONE, MEANS_MET };
// What a thing met in the last step of a side room. Only to be read.
enum { MET_GROUND, MET_WALL, MET_CEILING, MET_SLOPE, MET_CRUSHED, MET_STANDS_ON, MET_COUNT };
static const char *const MET[MET_COUNT] = {"on_ground", "on_wall", "on_ceiling", "on_slope", "crushed", "stands_on"};
enum { NAMES_MAX = 4096 };                                         // remembered own names. More are looked at again every time
static lua_Integer meaning(int what, uint32_t prop, uint32_t part) { return what | (lua_Integer)part << 4 | (lua_Integer)prop << 8; }
static int what_of(lua_Integer m) { return (int)(m & 15); }
static uint32_t prop_of(lua_Integer m) { return (uint32_t)(m >> 8); }
static uint32_t part_of(lua_Integer m) { return (uint32_t)(m >> 4 & 15); }

static const char *part_name(const Prop *p, bool room, uint32_t part, char out[32]) {
    static const char *const THING_PARTS[][4] = {{"at", "x", "y", "z"}, {"velocity", "vx", "vy", "vz"}, {"scale", "sx", "sy", "sz"}, {"size", "width", "depth", "height"}};
    for (uint32_t i = 0; !room && i < sizeof THING_PARTS / sizeof *THING_PARTS; i++)
        if (strcmp(p->name, THING_PARTS[i][0]) == 0) return THING_PARTS[i][part + 1];
    const bool light = strcmp(p->group, "light") == 0;             // sun_r, sun_g, sun_b, but camera_at_x
    snprintf(out, 32, "%s_%c", p->name, (light ? "rgb" : "xyz")[part]);
    return out;
}

static const char NAMES_KEY[2], METHODS_KEY;                       // their addresses are the keys in the registry
static const ApiFunction METHODS[];
static uint32_t method_count(void);

// An own field may have any name that is left: `mode` is a good one, though it is close to `model`. So a name like that is said
// once and nothing else. Whoever gives it a first value in a kind has shown that it is meant, unless nobody ever reads it.
static void remark_name(lua_State *L, bool room, const char *who, int key, const char *right) {
    Script *s = self(L);
    const char *name = lua_tostring(L, key);
    if (s->load) {                                                 // the table of a kind: who is "imp.lua: imp"
        if (read_by_anybody(s->load, name)) return;
        const char *kind = strstr(who, ": ");
        const char *file = lua_pushlstring(L, who, (size_t)(kind - who));
        remark(L, place_of(L, file, name), "%s: '%s' is an own field, and nobody reads it. Did you mean '%s'?", kind + 2, name, right);
        lua_pop(L, 2);
        return;
    }
    for (int32_t k = 0; !room && k < (int32_t)s->kinds.count; k++) {
        push_kind_slot(L, k, KIND_TABLE);
        lua_pushvalue(L, key);
        const bool meant = lua_rawget(L, -2) != LUA_TNIL;
        lua_pop(L, 2);
        if (meant) return;
    }
    remark(L, NULL, "%s: '%s' is an own field. Did you mean '%s'?%s", who, name, right, room ? "" : " If not, give it a first value in its kind");
}

// Pushes nothing.
static lua_Integer look_up(lua_State *L, bool room, const char *who, int key) {
    Script *s = self(L);
    lua_rawgetp(L, LUA_REGISTRYINDEX, &NAMES_KEY[room]);
    lua_pushvalue(L, key);
    lua_rawget(L, -2);
    lua_Integer m = lua_tointeger(L, -1);
    lua_pop(L, 1);
    if (m == 0) {
        m = MEANS_OWN;
        if (s->names_kept[room] < NAMES_MAX) {                     // only these are looked at closely, or the log would say it with every use
            s->names_kept[room]++;
            lua_pushvalue(L, key);
            lua_pushinteger(L, m);
            lua_rawset(L, -3);
            size_t bytes;
            const char *name = lua_tolstring(L, key, &bytes), *right = NULL;
            const PropTable *table = room ? &SCENE_TABLE : &THING_TABLE;
            char part[32];
            for (uint32_t i = 0; bytes < 40 && !right && i < table->count; i++) {
                const Prop *p = &table->props[i];
                if (close_to(name, (uint32_t)bytes, p->name)) right = p->name;
                for (uint32_t k = 0; !right && p->kind == PROP_THREE && k < 3; k++)
                    if (close_to(name, (uint32_t)bytes, part_name(p, room, k, part))) right = part_name(p, room, k, part);
            }
            for (uint32_t i = 0; bytes < 40 && !right && !room && i < method_count(); i++)
                if (close_to(name, (uint32_t)bytes, METHODS[i].name)) right = METHODS[i].name;
            if (right) remark_name(L, room, who, key, right);
        }
    }
    lua_pop(L, 1);
    return m;
}

static void fill_names(lua_State *L, bool room) {
    const PropTable *table = room ? &SCENE_TABLE : &THING_TABLE;
    lua_newtable(L);
    for (uint32_t i = 0; i < table->count; i++) {
        const Prop *p = &table->props[i];
        lua_pushinteger(L, meaning(p->kind == PROP_THREE ? MEANS_THREE : MEANS_PROP, i, 0));
        lua_setfield(L, -2, p->name);
        for (uint32_t k = 0; p->kind == PROP_THREE && k < 3; k++) {
            char part[32];
            lua_pushinteger(L, meaning(MEANS_PART, i, k));
            lua_setfield(L, -2, part_name(p, room, k, part));
        }
    }
    for (uint32_t i = 0; !room && i < method_count(); i++) {
        lua_pushinteger(L, meaning(MEANS_METHOD, i, 0));
        lua_setfield(L, -2, METHODS[i].name);
    }
    if (!room) {
        lua_pushinteger(L, MEANS_GONE);
        lua_setfield(L, -2, "gone");
        for (uint32_t i = 0; i < MET_COUNT; i++) lua_pushinteger(L, meaning(MEANS_MET, i, 0)), lua_setfield(L, -2, MET[i]);
    }
    lua_rawsetp(L, LUA_REGISTRYINDEX, &NAMES_KEY[room]);
}

static const char *key_name(lua_State *L, const char *who, int key) {
    if (lua_type(L, key) != LUA_TSTRING) luaL_error(L, "%s: its fields have names, got a %s", who, type_name(L, key));
    return lua_tostring(L, key);
}

static int three_error(lua_State *L, const char *who, const Prop *p, bool room) {
    char part[3][32];
    return luaL_error(L, "%s: '%s' is three numbers: use %s, %s and %s", who, p->name, part_name(p, room, 0, part[0]), part_name(p, room, 1, part[1]), part_name(p, room, 2, part[2]));
}

FieldKind field_kind(lua_State *L, const char *who, int key, const Prop **prop) {
    key = lua_absindex(L, key);
    const char *name = key_name(L, who, key);
    const lua_Integer m = look_up(L, false, who, key);
    if (what_of(m) == MEANS_METHOD || what_of(m) == MEANS_GONE || what_of(m) == MEANS_MET) luaL_error(L, "%s: every thing has '%s' already, so nothing else can have this name", who, name);
    if (what_of(m) == MEANS_OWN) return FIELD_OWN;
    *prop = &THING_TABLE.props[prop_of(m)];
    return what_of(m) == MEANS_PART ? FIELD_PART : FIELD_WHOLE;
}

// ---- properties ----
static void push_value(lua_State *L, const Prop *p, const PropValue *v, uint32_t part) {
    switch (p->kind) {
    case PROP_NUMBER:
    case PROP_PAIR:                                                // no thing has one
    case PROP_THREE: lua_pushnumber(L, v->n[part]); break;
    case PROP_WHOLE:
        if (p->from) push_thing(L, (uint32_t)v->n[0]);             // parent
        else lua_pushinteger(L, (lua_Integer)v->n[0]);
        break;
    case PROP_COLOR: lua_pushinteger(L, (lua_Integer)v->n[0]); break;
    case PROP_YES_NO: lua_pushboolean(L, v->n[0] != 0); break;
    case PROP_CHOICE:
    case PROP_TEXT:
    case PROP_ASSET: lua_pushlstring(L, v->text, v->bytes); break;
    }
}

static double number_in(lua_State *L, const char *who, const char *name, int i) {
    if (lua_type(L, i) != LUA_TNUMBER) luaL_error(L, "%s.%s must be a number, got a %s", who, name, type_name(L, i));
    const double n = lua_tonumber(L, i);
    if (!isfinite(n)) luaL_error(L, "%s.%s would be %f: something was divided by 0", who, name, n);
    return n;
}

static PropValue value_in(lua_State *L, const Prop *p, const char *who, int i) {
    PropValue v = {0};
    char why[WORLD_WHY];
    size_t bytes;
    switch (p->kind) {
    case PROP_NUMBER: v.n[0] = number_in(L, who, p->name, i); break;
    case PROP_PAIR: break;                                         // no thing has one
    case PROP_THREE:
        if (!lua_istable(L, i)) luaL_error(L, "%s.%s must be a list of three numbers, such as { 1, 2, 1 }, got a %s", who, p->name, type_name(L, i));
        for (int k = 0; k < 3; k++) {
            lua_rawgeti(L, i, k + 1);
            v.n[k] = number_in(L, who, p->name, -1);
            lua_pop(L, 1);
        }
        break;
    case PROP_WHOLE:
        if (p->from) {
            uint32_t room = 0, id = 0;
            if (!lua_isnil(L, i) && (!is_thing(L, i, &room, &id) || !id)) luaL_error(L, "%s.%s must be a thing or nil, got a %s", who, p->name, type_name(L, i));
            if (id && !there(self(L), room, id)) luaL_error(L, "%s.%s: " GONE_TEXT, who, p->name);
            v.n[0] = id;
            break;
        }
        v.n[0] = number_in(L, who, p->name, i);
        if (!lua_isinteger(L, i)) luaL_error(L, "%s.%s must be a whole number, got %f: use math.floor", who, p->name, v.n[0]);
        break;
    case PROP_COLOR:
        if (lua_type(L, i) == LUA_TSTRING) {                       // as in a scene file
            const char *text = lua_tolstring(L, i, &bytes);
            if (!prop_from_text(p, text, (uint32_t)bytes, &v, why)) luaL_error(L, "%s: %s", who, why);
            break;
        }
        v.n[0] = number_in(L, who, p->name, i);
        break;
    case PROP_YES_NO:
        if (!lua_isboolean(L, i)) luaL_error(L, "%s.%s must be true or false, got a %s", who, p->name, type_name(L, i));
        v.n[0] = lua_toboolean(L, i);
        break;
    case PROP_CHOICE:
    case PROP_TEXT:
    case PROP_ASSET:
        if (lua_type(L, i) != LUA_TSTRING) luaL_error(L, "%s.%s must be a text, got a %s", who, p->name, type_name(L, i));
        v.text = lua_tolstring(L, i, &bytes);
        v.bytes = (uint32_t)(bytes < UINT16_MAX ? bytes : UINT16_MAX);
        break;
    }
    return v;
}

static bool is_angle(const Prop *p) {
    static const char *const ANGLES[] = {"turn", "pitch", "roll", "sun_turn", "camera_turn"};
    for (int i = 0; i < 5; i++)
        if (strcmp(p->name, ANGLES[i]) == 0) return true;
    return false;
}

static void set_meant(lua_State *L, World *w, uint32_t id, const char *who, lua_Integer m, int value) {
    const Prop *p = &(id ? &THING_TABLE : &SCENE_TABLE)->props[prop_of(m)];
    PropValue v;
    char why[WORLD_WHY], part[32];
    if (what_of(m) == MEANS_PART) {
        v = world_get(w, id, prop_of(m));
        v.n[part_of(m)] = number_in(L, who, part_name(p, id == 0, part_of(m), part), value);
    } else {
        v = value_in(L, p, who, value);
    }
    if ((v.n[0] > 360 || v.n[0] < -360) && is_angle(p)) v.n[0] = fmod(v.n[0], 360);       // `me.turn = me.turn + 3` works forever
    if (!world_set(w, id, prop_of(m), &v, why)) luaL_error(L, "%s: %s", who, why);
}

void set_property(lua_State *L, World *w, uint32_t id, const char *who, int key, int value) {
    set_meant(L, w, id, who, look_up(L, id == 0, who, lua_absindex(L, key)), lua_absindex(L, value));
}

static void set_own(lua_State *L, uint32_t id, const char *who, int key, int value) {
    switch (lua_type(L, value)) {                                  // tables are looked at when the tick is over
    case LUA_TNIL: case LUA_TBOOLEAN: case LUA_TSTRING: case LUA_TTABLE: case LUA_TLIGHTUSERDATA: break;
    case LUA_TNUMBER: number_in(L, who, lua_tostring(L, key), value); break;
    default: luaL_error(L, "%s.%s would be a %s: only numbers, texts, booleans, things and tables can be saved", who, lua_tostring(L, key), type_name(L, value));
    }
    if (!push_own(L, id, !lua_isnil(L, value))) return;
    lua_pushvalue(L, key);
    lua_pushvalue(L, value);
    lua_rawset(L, -3);
    lua_pop(L, 1);
}

static bool named(const Prop *p, const char *name) { return strcmp(p->name, name) == 0; }
static uint32_t thing_prop(const char *name) { return (uint32_t)prop_find(&THING_TABLE, name, (uint32_t)strlen(name)); }

void set_field(lua_State *L, uint32_t id, const char *who, int key, int value) {
    Script *s = self(L);
    key = lua_absindex(L, key);
    value = lua_absindex(L, value);
    const char *name = key_name(L, who, key);
    const lua_Integer m = look_up(L, id == 0, who, key);
    const Prop *p = &(id ? &THING_TABLE : &SCENE_TABLE)->props[prop_of(m)];
    switch (what_of(m)) {
    case MEANS_OWN: set_own(L, id, who, key, value); return;
    case MEANS_THREE: three_error(L, who, p, id == 0); return;
    case MEANS_METHOD:
    case MEANS_MET:
    case MEANS_GONE: luaL_error(L, "%s: every thing has '%s' already, so nothing else can have this name", who, name); return;
    default: break;
    }
    if (id && named(p, "kind")) {
        if (lua_type(L, value) == LUA_TSTRING) kind_known(L, lua_tostring(L, value));
        const int32_t was = kind_of(&s->kinds, s->room.world, id);
        set_meant(L, s->room.world, id, who, m, value);
        if (was < 0 && !world_given(s->room.world, id, thing_prop("shape"))) world_reset(s->room.world, id, thing_prop("shape"));      // qge.spawn("") took it away
        kind_given(s, id, &s->kinds, was);
        if (was < 0) kind_of_today(s, id);                         // it may have had one that is gone since
        return;
    }
    set_meant(L, s->room.world, id, who, m, value);
    if (id && (named(p, "clip") || named(p, "model"))) clip_length_now(s, id);
}

// ---- how long an animation lasts ----
static bool is_sheet(const Thing *t) { return t->frames > 1 && t->frame_rate > 0; }

// The length belongs to the rules: a blow lands when its animation is over. So it comes from a text file of the project and not
// from the model, which may not be there. What nobody knows yet lasts half a second, so that a game can be made before its models.
static float clip_seconds(Script *s, const Thing *t, const char *clip, bool sheet) {
    const float known = s->host.clip_seconds ? s->host.clip_seconds(s->host.ctx, t->model, clip) : 0;
    if (known > 0 && known <= 3600) return known;
    if (sheet) return (float)t->frames / t->frame_rate;
    if (!t->model[0] || !s->host.log) return 0.5f;
    const uint32_t hash = hash_name(t->model) * 31 + hash_name(clip);
    uint32_t i = 0;
    while (i < s->clips_missing_count && s->clips_missing[i] != hash) i++;
    if (i < s->clips_missing_count || i == sizeof s->clips_missing / sizeof *s->clips_missing) return 0.5f;
    char text[256];
    s->clips_missing[s->clips_missing_count++] = hash;
    snprintf(text, sizeof text, "qge: nobody knows how long the clip '%s' of the model '%s' is. It counts as half a second", clip, t->model);
    s->host.log(s->host.ctx, text);
    return 0.5f;
}

void clip_length_now(Script *s, uint32_t id) {
    World *w = s->room.world;
    const uint32_t prop = thing_prop("clip_length");
    const Thing *t = world_thing(w, id);
    if (world_given(w, id, prop)) return;
    const int32_t kind = kind_of(&s->kinds, w, id);
    PropValue v = {.n = {0}};
    if (kind >= 0 && world_given(s->kinds.gives, (uint32_t)kind + 1, prop)) v = world_get(s->kinds.gives, (uint32_t)kind + 1, prop);
    else if (t->clip[0]) v.n[0] = clip_seconds(s, t, t->clip, is_sheet(t));
    world_set_from_kind(w, id, prop, &v, NULL);
}

static void set_number_of(World *w, uint32_t id, const char *name, double n) { world_set(w, id, thing_prop(name), &(PropValue){.n = {n}}, NULL); }

// ---- functions of a thing. me is argument 1, and it is there ----
static uint32_t me_id(lua_State *L) { return (uint32_t)(uintptr_t)lua_touserdata(L, 1); }
static const Body *body_of(lua_State *L, uint32_t id) { const World *w = self(L)->room.world; return &w->bodies[world_index(w, id)]; }

// (other) or (x, y), in a side room (x, z): how far it is from me, as the world has it.
static void away_from_me(lua_State *L, float *dx, float *dz) {
    const Body *me = body_of(L, me_id(L));
    if (lua_gettop(L) == 3) {
        const float second = over((float)number(L, 3, second_name(L), -WORLD_FAR, WORLD_FAR));
        *dx = (float)number(L, 2, "x", -WORLD_FAR, WORLD_FAR) - me->mid[0];
        *dz = second - me->mid[1];
        return;
    }
    if (lua_type(L, 2) == LUA_TNUMBER) bad_argument(L, second_name(L), lua_pushfstring(L, "is missing: give a thing, or x and %s", second_name(L)));
    const Body *other = body_of(L, thing_argument(L, 2, "other"));
    *dx = other->mid[0] - me->mid[0];
    *dz = other->mid[1] - me->mid[1];
}

static int me_move(lua_State *L) {
    const float dx = (float)number(L, 2, "dx", -WORLD_FAR, WORLD_FAR), dz = over((float)number(L, 3, in_side(L) ? "dz" : "dy", -WORLD_FAR, WORLD_FAR));
    lua_pushboolean(L, world_move(self(L)->room.world, me_id(L), dx, dz));
    return 1;
}

static int me_way_to(lua_State *L) {
    Script *s = self(L);
    const Way way = world_way(s->room.world, s->room.work, me_id(L), thing_argument(L, 2, "other"));
    if (!way.found) return 0;
    lua_pushnumber(L, way.dx);
    lua_pushnumber(L, over(way.dz));
    lua_pushnumber(L, way.distance);
    return 3;
}

static int me_look_at(lua_State *L) {
    float dx, dz;
    World *w = self(L)->room.world;
    away_from_me(L, &dx, &dz);
    if (dx == 0 && dz == 0) return 0;
    const Thing *t = world_thing(w, me_id(L));
    if (in_side(L)) {                                              // a picture has two sides, a model can be turned to them
        if (dx != 0 && t->model[0]) set_number_of(w, t->id, "turn", dx > 0 ? 90 : -90);
        else if (dx != 0) set_number_of(w, t->id, "flip", dx < 0);
        return 0;
    }
    const float turn = world_turn_to(dx, dz);
    set_number_of(w, t->id, "turn", t->parent ? t->turn + (turn - body_of(L, t->id)->turn) : turn);
    return 0;
}

static int me_distance(lua_State *L) {
    float dx, dz;
    away_from_me(L, &dx, &dz);
    lua_pushnumber(L, sqrtf(dx * dx + dz * dz));
    return 1;
}

static int me_sees(lua_State *L) {
    const Body *me = body_of(L, me_id(L)), *other = body_of(L, thing_argument(L, 2, "other"));
    lua_pushboolean(L, world_sees(self(L)->room.world, me->mid[0], me->mid[1], other->mid[0], other->mid[1]));
    return 1;
}

static int me_play(lua_State *L) {
    Script *s = self(L);
    World *w = s->room.world;
    const uint32_t id = me_id(L);
    const char *clip = text_argument(L, 2, "clip", THING_NAME - 1);
    char why[WORLD_WHY], from[THING_NAME];
    Options o = options_begin(L, 3, "loop = false");
    option_text(&o, "from", from, sizeof from);
    const bool add = option_yes(&o, "add", false), layer = add || from[0];
    const bool loop = option_yes(&o, "loop", !layer), again = option_yes(&o, "again", false);         // a layer is a blow or a flinch, and those end
    const float speed = option_number(&o, "speed", 1, 0, 10), blend = option_number(&o, "blend", -1, 0, 2), length = option_number(&o, "length", 0, 0, 3600);
    const float time = option_number(&o, "time", -1, 0, 3600);
    options_end(&o);
    if (layer) {
        const Thing *t = world_thing(w, id);
        const ClipPlay play = {.clip = clip, .from = from, .speed = speed, .length = length > 0 ? length : clip[0] ? clip_seconds(s, t, clip, false) : 0.5f,
                               .blend = blend >= 0 ? blend : 0.1f, .time = time, .loop = loop, .add = add, .again = again};
        return world_play(w, id, &play, why) ? 0 : luaL_error(L, "%s: %s", running(L), why);
    }
    PropValue v = {.text = clip, .bytes = (uint32_t)strlen(clip)};
    if (!prop_check(&THING_TABLE.props[thing_prop("clip")], &v, why)) return luaL_error(L, "%s: %s", running(L), why);
    if (blend >= 0) set_number_of(w, id, "clip_blend", blend);     // before the clip, for that is how long this change takes
    if (again && strcmp(world_thing(w, id)->clip, clip) == 0) world_play_again(w, id);
    world_set(w, id, thing_prop("clip"), &v, NULL);
    if (time >= 0) set_number_of(w, id, "clip_time", time);
    set_number_of(w, id, "clip_loop", loop);
    set_number_of(w, id, "clip_speed", speed);
    if (length > 0) {
        set_number_of(w, id, "clip_length", length);
    } else {
        world_reset(w, id, thing_prop("clip_length"));
        clip_length_now(s, id);
    }
    return 0;
}

static const char *from_argument(lua_State *L, int i) { return lua_isnoneornil(L, i) ? "" : text_argument(L, i, "from", THING_NAME - 1); }

static int me_clip_stop(lua_State *L) {
    world_stop(self(L)->room.world, me_id(L), lua_isnoneornil(L, 2) ? NULL : from_argument(L, 2));
    return 0;
}

static int me_clip_mix(lua_State *L) {
    char why[WORLD_WHY];
    const char *clip = text_argument(L, 2, "clip", THING_NAME - 1);
    if (!world_mix(self(L)->room.world, me_id(L), clip, (float)number(L, 3, "share", 0, 1), why)) return luaL_error(L, "%s: %s", running(L), why);
    return 0;
}

// (joint, turn, pitch) from where the figure looks; (joint, other) at somebody, as far as a neck goes; (joint) lets go.
static int me_aim_joint(lua_State *L) {
    enum { NECK = 80, BEHIND = 130 };                              // degrees
    World *w = self(L)->room.world;
    const uint32_t id = me_id(L);
    const char *joint = text_argument(L, 2, "joint", THING_NAME - 1);
    float turn = 0, pitch = 0;
    if (lua_gettop(L) == 3 && lua_type(L, 3) != LUA_TNUMBER && !lua_isnil(L, 3)) {
        const Body *me = body_of(L, id), *other = body_of(L, thing_argument(L, 3, "other"));
        const float dx = other->at[0] - me->at[0], dz = other->at[2] - me->at[2];
        turn = dx == 0 && dz == 0 ? 0 : world_turn_to(dx, dz) - me->turn;
        turn -= 360 * (float)(int32_t)(turn / 360);
        turn = turn > 180 ? turn - 360 : turn < -180 ? turn + 360 : turn;
        if (turn > BEHIND || turn < -BEHIND) turn = 0;
        turn = turn > NECK ? NECK : turn < -NECK ? -NECK : turn;
    } else {
        if (!lua_isnoneornil(L, 3)) turn = (float)number(L, 3, "turn", -180, 180);
        if (!lua_isnoneornil(L, 4)) pitch = (float)number(L, 4, "pitch", -90, 90);
    }
    char why[WORLD_WHY];
    if (!world_aim(w, id, joint, turn, pitch, why)) return luaL_error(L, "%s: %s", running(L), why);
    return 0;
}

static int me_clip_done(lua_State *L) {
    const World *w = self(L)->room.world;
    const Thing *t = world_thing(w, me_id(L));
    const char *from = from_argument(L, 2);
    if (from[0]) {
        const ClipLayer *l = world_layer(w, t->id, from);
        lua_pushboolean(L, !l || (!l->loop && l->time >= l->length) || (l->loop && l->state == LAYER_ENDS));
        return 1;
    }
    const float length = t->clip_length > 0 ? t->clip_length : is_sheet(t) ? (float)t->frames / t->frame_rate : 0;
    lua_pushboolean(L, length == 0 || (!t->clip_loop && t->clip_time >= length));
    return 1;
}

static int me_clip_at(lua_State *L) {
    const World *w = self(L)->room.world;
    const Thing *t = world_thing(w, me_id(L));
    const float moment = (float)number(L, 2, "seconds", 0, 3600);
    const char *from = from_argument(L, 3);
    const ClipLayer *l = from[0] ? world_layer(w, t->id, from) : NULL;
    const float length = t->clip_length > 0 ? t->clip_length : is_sheet(t) ? (float)t->frames / t->frame_rate : 0;
    lua_pushboolean(L, from[0] ? l && clip_passes(l->time, l->speed, l->length, l->loop, moment) : (t->clip[0] || length > 0) && clip_passes(t->clip_time, t->clip_speed, length, t->clip_loop, moment));
    return 1;
}

static int me_remove(lua_State *L) {
    remove_thing(L, me_id(L));
    return 0;
}

static int me_hang_on(lua_State *L) {
    World *w = self(L)->room.world;
    const uint32_t id = me_id(L);
    char why[WORLD_WHY];
    if (lua_isnil(L, 2)) {                                         // let go: it stays where it is
        const Body now = *body_of(L, id);
        world_set(w, id, thing_prop("parent"), &(PropValue){.n = {0}}, NULL);
        world_set(w, id, thing_prop("joint"), &(PropValue){.text = ""}, NULL);
        world_set(w, id, thing_prop("at"), &(PropValue){.n = {now.at[0], over(now.at[2]), now.at[1]}}, NULL);
        set_number_of(w, id, "turn", now.turn);
        return 0;
    }
    const uint32_t other = thing_argument(L, 2, "other");
    const char *joint = lua_isnoneornil(L, 3) ? "" : text_argument(L, 3, "joint", THING_NAME - 1);
    char before[THING_NAME];                                       // both or none: a pcall may catch the error
    memcpy(before, world_thing(w, id)->joint, sizeof before);
    if (!world_set(w, id, thing_prop("joint"), &(PropValue){.text = joint, .bytes = (uint32_t)strlen(joint)}, why)) return luaL_error(L, "%s: %s", running(L), why);
    if (!world_set(w, id, thing_prop("parent"), &(PropValue){.n = {other}}, why)) {
        world_set(w, id, thing_prop("joint"), &(PropValue){.text = before, .bytes = (uint32_t)strlen(before)}, NULL);
        return luaL_error(L, "%s: %s", running(L), why);
    }
    world_set(w, id, thing_prop("at"), &(PropValue){.n = {0}}, NULL);
    set_number_of(w, id, "turn", 0);
    return 0;
}

static int me_drop(lua_State *L) {
    if (!in_side(L)) return luaL_error(L, "%s: this room is seen from above. Say side = yes in its scene", running(L));
    world_drop(self(L)->room.world, me_id(L), lua_isnoneornil(L, 2) ? 10 : (int32_t)whole(L, 2, "ticks", 0, 255));
    return 0;
}

static const ApiFunction METHODS[] = {
    {"move", me_move, 2, 2, IN_RULES | IN_ROOM},
    {"way_to", me_way_to, 1, 1, IN_RULES | IN_ROOM},               // not in on_draw: the world remembers whom somebody walks to
    {"look_at", me_look_at, 1, 2, IN_RULES | IN_ROOM},
    {"distance", me_distance, 1, 2, IN_RULES | IN_DRAW | IN_ROOM},
    {"sees", me_sees, 1, 1, IN_RULES | IN_DRAW | IN_ROOM},
    {"play", me_play, 1, 2, IN_RULES | IN_ROOM},
    {"clip_done", me_clip_done, 0, 1, IN_RULES | IN_DRAW | IN_ROOM},
    {"clip_at", me_clip_at, 1, 2, IN_RULES | IN_ROOM},
    {"clip_stop", me_clip_stop, 0, 1, IN_RULES | IN_ROOM},
    {"clip_mix", me_clip_mix, 2, 2, IN_RULES | IN_ROOM},
    {"aim_joint", me_aim_joint, 1, 3, IN_RULES | IN_ROOM},
    {"remove", me_remove, 0, 0, IN_RULES | IN_ROOM},
    {"hang_on", me_hang_on, 1, 2, IN_RULES | IN_ROOM},
    {"drop", me_drop, 0, 1, IN_RULES | IN_ROOM},
};
static uint32_t method_count(void) { return sizeof METHODS / sizeof *METHODS; }
const char *script_method_name(uint32_t i) { return i < method_count() ? METHODS[i].name : NULL; }

static int method_call(lua_State *L) {
    uint32_t room = 0, id = 0;
    if (!is_thing(L, 1, &room, &id) || !id) return luaL_error(L, "%s: write it with a colon, as in me:%s(...)", running(L), running_api(L)->name);
    if (!there(self(L), room, id)) return luaL_error(L, "%s: " GONE_TEXT, running(L));
    check_call(L, lua_gettop(L) - 1);
    return running_api(L)->fn(L);
}

// ---- reading and writing ----
static int thing_index(lua_State *L) {
    Script *s = self(L);
    uint32_t room = 0, id = 0;
    char who[64];
    is_thing(L, 1, &room, &id);
    if (id && !there(s, room, id)) {
        if (lua_type(L, 2) == LUA_TSTRING && strcmp(lua_tostring(L, 2), "gone") == 0) { lua_pushboolean(L, 1); return 1; }
        return luaL_error(L, GONE_TEXT);
    }
    thing_label(s, id, who, sizeof who);
    key_name(L, who, 2);
    const lua_Integer m = look_up(L, id == 0, who, 2);
    const uint32_t prop = prop_of(m);
    switch (what_of(m)) {
    case MEANS_GONE: lua_pushboolean(L, 0); return 1;
    case MEANS_MET: {
        const Thing *t = world_thing(s->room.world, id);
        const uint8_t met = t->contact;
        switch (prop) {
        case MET_GROUND: lua_pushboolean(L, met & CONTACT_GROUND); break;
        case MET_WALL: lua_pushinteger(L, met & CONTACT_LEFT ? -1 : met & CONTACT_RIGHT ? 1 : 0); break;
        case MET_CEILING: lua_pushboolean(L, met & CONTACT_ABOVE); break;
        case MET_SLOPE: lua_pushboolean(L, met & CONTACT_SLOPE); break;
        case MET_CRUSHED: lua_pushboolean(L, met & CONTACT_CRUSHED); break;
        default: push_thing(L, world_index(s->room.world, t->stands_on) == NO_THING ? 0 : t->stands_on); break;
        }
        return 1;
    }
    case MEANS_THREE: return three_error(L, who, &(id ? &THING_TABLE : &SCENE_TABLE)->props[prop], id == 0);
    case MEANS_METHOD:
        lua_rawgetp(L, LUA_REGISTRYINDEX, &METHODS_KEY);
        lua_rawgeti(L, -1, prop + 1);
        return 1;
    case MEANS_PROP:
    case MEANS_PART: {
        const PropValue v = world_get(s->room.world, id, prop);
        push_value(L, &(id ? &THING_TABLE : &SCENE_TABLE)->props[prop], &v, part_of(m));
        return 1;
    }
    default: break;
    }
    if (push_own(L, id, false)) {
        lua_pushvalue(L, 2);
        if (lua_rawget(L, -2) != LUA_TNIL) return 1;
    }
    const int32_t kind = id ? kind_of(&s->kinds, s->room.world, id) : -1;
    if (kind < 0) { lua_pushnil(L); return 1; }
    push_kind_slot(L, kind, KIND_TABLE);                           // what is the same for all of its kind
    lua_pushvalue(L, 2);
    lua_rawget(L, -2);
    return 1;
}

static int thing_newindex(lua_State *L) {
    Script *s = self(L);
    uint32_t room = 0, id = 0;
    char who[64];
    is_thing(L, 1, &room, &id);
    if (id && !there(s, room, id)) return luaL_error(L, GONE_TEXT);
    thing_label(s, id, who, sizeof who);
    if (s->where != IN_RULES) return luaL_error(L, "%s: nothing may change in on_draw. Do it in on_tick", who);
    set_field(L, id, who, 2, 3);
    return 0;
}

static int thing_tostring(lua_State *L) {
    uint32_t room = 0, id = 0;
    char who[64];
    if (!is_thing(L, 1, &room, &id)) return luaL_error(L, "no thing");
    if (id && !there(self(L), room, id)) snprintf(who, sizeof who, "a thing that is gone");
    else thing_label(self(L), id, who, sizeof who);
    lua_pushstring(L, who);
    return 1;
}

static int thing_concat(lua_State *L) {
    no_addresses(L, 1);
    no_addresses(L, 2);
    luaL_tolstring(L, 1, NULL);
    luaL_tolstring(L, 2, NULL);
    lua_concat(L, 2);
    return 1;
}

void things_setup(lua_State *L) {
    fill_names(L, false);
    fill_names(L, true);
    lua_createtable(L, (int)method_count(), 0);
    for (uint32_t i = 0; i < method_count(); i++) {
        push_api(L, &METHODS[i], "me:", method_call);
        lua_rawseti(L, -2, i + 1);
    }
    lua_rawsetp(L, LUA_REGISTRYINDEX, &METHODS_KEY);

    static const luaL_Reg META[] = {{"__index", thing_index}, {"__newindex", thing_newindex}, {"__tostring", thing_tostring}, {"__concat", thing_concat}, {NULL, NULL}};
    lua_pushlightuserdata(L, NULL);                                // all light userdata share one metatable
    luaL_newlib(L, META);
    lua_setmetatable(L, -2);
    lua_pop(L, 1);
}

// ---- removing ----
static bool hangs_on(const World *w, uint32_t index, uint32_t id) {                    // is it `id`, or something that goes with it?
    const Thing *t = &w->things[index];
    while (t && t->id != id) t = t->parent ? world_thing(w, t->parent) : NULL;
    return t != NULL;
}

static uint32_t place_in_leaving(const Script *s, uint32_t id) {                       // leaving_count: it is not there
    uint32_t i = 0;
    while (i < s->leaving_count && s->leaving[i] != id) i++;
    return i;
}

void drop_thing(lua_State *L, uint32_t id) {
    Script *s = self(L);
    World *w = s->room.world;
    if (world_index(w, id) == NO_THING) return;
    lua_rawgeti(L, LUA_REGISTRYINDEX, s->own);
    for (uint32_t i = 0; i < w->count; i++) {
        if (!hangs_on(w, i, id)) continue;
        lua_pushnil(L);
        lua_rawseti(L, -2, w->ids[i]);
    }
    lua_pop(L, 1);
    world_remove(w, id);
}

// on_remove runs once for each thing, whoever is removed in it: it may take away its parent, or hang something new on itself.
// Everything is still there meanwhile. `leaving` lists who has been told, so the calls inside of each other share the work.
void remove_thing(lua_State *L, uint32_t id) {
    Script *s = self(L);
    World *w = s->room.world;
    if (place_in_leaving(s, id) < s->leaving_count) return;        // its on_remove removes it once more
    const uint32_t first = s->leaving_count;
    bool outer = false;                                            // somebody who hangs on it is leaving already, in a call further out
    for (uint32_t at = first; ; at++) {
        if (at == s->leaving_count) {                              // everybody was told. Has somebody come since?
            outer = false;
            for (uint32_t i = 0; i < w->count; i++) {
                if (!hangs_on(w, i, id)) continue;
                const uint32_t place = place_in_leaving(s, w->ids[i]);
                outer |= place < first;
                if (place < s->leaving_count) continue;
                if (place == MAX_THINGS) luaL_error(L, "%s: more than %d things are being removed at once", running(L), MAX_THINGS);
                s->leaving[place] = w->ids[i];
                s->told[place] = false;
                s->leaving_count++;
            }
            if (at == s->leaving_count) break;
        }
        const int32_t kind = kind_of(&s->kinds, w, s->leaving[at]);
        const Blame me = {.kind = kind, .slot = ON_REMOVE, .id = s->leaving[at]};
        if (s->told[at] || kind < 0 || !(s->kinds.has[kind] & 1 << ON_REMOVE) || left_out(s, me)) continue;
        s->told[at] = true;
        const char *callback = s->callback, *callback_kind = s->callback_kind;         // me:remove() goes on with its own afterwards
        s->callback = "on_remove";
        s->callback_kind = s->kinds.names[kind];
        push_kind_slot(L, kind, ON_REMOVE);
        push_thing(L, s->leaving[at]);
        push_state(L);
        const Blame caller = blame_set(s, me);
        lua_call(L, 2, 0);
        blame_set(s, caller);
        s->callback = callback;
        s->callback_kind = callback_kind;
    }
    if (outer) return;                                             // that one is in its on_remove now, and when it goes these go with it
    const uint32_t end = s->leaving_count;
    s->leaving_count = first;
    for (uint32_t i = first; i < end; i++) drop_thing(L, s->leaving[i]);
}

// ---- options ----
Options options_begin(lua_State *L, int i, const char *example) {
    if (!lua_isnoneornil(L, i) && !lua_istable(L, i)) bad_argument(L, "options", lua_pushfstring(L, "must be a table, such as { %s }, got a %s", example, type_name(L, i)));
    return (Options){.L = L, .table = lua_istable(L, i) ? i : 0};
}

bool option(Options *o, const char *name) {
    assert(o->count < sizeof o->known / sizeof *o->known);
    o->known[o->count++] = name;
    if (!o->table) return false;
    lua_pushstring(o->L, name);
    if (lua_rawget(o->L, o->table) != LUA_TNIL) return true;
    lua_pop(o->L, 1);
    return false;
}

float option_number(Options *o, const char *name, double fallback, double min, double max) {
    if (!option(o, name)) return (float)fallback;
    const double n = number(o->L, -1, name, min, max);
    lua_pop(o->L, 1);
    return (float)n;
}

float option_degrees(Options *o, const char *name, double fallback) {
    if (!option(o, name)) return (float)fallback;
    const float n = degrees(o->L, -1, name);
    lua_pop(o->L, 1);
    return n;
}

void option_text(Options *o, const char *name, char *out, size_t cap) {
    memset(out, 0, cap);
    if (!option(o, name)) return;
    const char *text = text_argument(o->L, -1, name, cap - 1);
    memcpy(out, text, strlen(text));
    lua_pop(o->L, 1);
}

bool option_yes(Options *o, const char *name, bool fallback) {
    if (!option(o, name)) return fallback;
    if (!lua_isboolean(o->L, -1)) bad_argument(o->L, name, lua_pushfstring(o->L, "must be true or false, got a %s", type_name(o->L, -1)));
    const bool yes = lua_toboolean(o->L, -1);
    lua_pop(o->L, 1);
    return yes;
}

void options_end(Options *o) {
    lua_State *L = o->L;
    if (!o->table) return;
    uint32_t count;
    const Key *keys = sorted_keys(L, o->table, &count);            // sorted, so that the same mistake is named on every computer
    if (!keys) luaL_error(L, "%s: options: %s", running(L), lua_tostring(L, -1));
    for (uint32_t i = 0; i < count; i++) {
        bool known = false;
        if (!keys[i].is_text) luaL_error(L, "%s: options have names, such as { %s = ... }", running(L), o->known[0]);
        for (uint32_t k = 0; k < o->count; k++) known |= strcmp(o->known[k], keys[i].text) == 0;
        if (known) continue;
        const int32_t near = nearest_word(keys[i].text, keys[i].bytes, o->known, o->count);
        if (near >= 0) luaL_error(L, "%s: there is no option '%s'. Did you mean '%s'?", running(L), keys[i].text, o->known[near]);
        luaL_error(L, "%s: there is no option '%s'", running(L), keys[i].text);
    }
    keys_drop(L, keys);
}

// ---- the part of kit/api/qge.lua about properties ----
typedef struct { char *to; size_t at, cap; } Text;
static void line(Text *t, const char *name, const char *type, const char *help) {
    const int n = snprintf(t->to + (t->at < t->cap ? t->at : t->cap), t->at < t->cap ? t->cap - t->at : 0, "---@field %s %s %s\n", name, type, help);
    t->at += (size_t)(n > 0 ? n : 0);
}

void prop_lua_type(const Prop *p, char type[PROP_TYPE_BYTES]) {
    const char *simple = p->kind == PROP_NUMBER ? "number" : p->kind == PROP_WHOLE ? p->from ? "Thing?" : "integer" : p->kind == PROP_COLOR || p->kind == PROP_PAIR ? "integer" : p->kind == PROP_YES_NO ? "boolean" : "string";
    if (p->kind != PROP_CHOICE) { memcpy(type, simple, strlen(simple) + 1); return; }
    size_t n = 0;                                                  // "a|b" with quotes around each
    type[n++] = '"';
    for (const char *c = p->from; *c && n < PROP_TYPE_BYTES - 5; c++) {
        if (*c == '|') memcpy(type + n, "\"|\"", 3), n += 3;
        else type[n++] = *c;
    }
    type[n++] = '"';
    type[n] = 0;
}

static void describe_table(Text *t, const PropTable *table, bool room) {
    for (uint32_t i = 0; i < table->count; i++) {
        const Prop *p = &table->props[i];
        if (p->kind == PROP_THREE) {
            char part[32], help[256];
            for (uint32_t k = 0; k < 3; k++) {
                static const char *const NUMBERS[] = {"first", "second", "third"};
                snprintf(help, sizeof help, "The %s number of %s. %s", NUMBERS[k], p->name, k ? "" : p->help);
                size_t bytes = strlen(help);
                while (bytes && help[bytes - 1] == ' ') help[--bytes] = 0;
                line(t, part_name(p, room, k, part), "number", help);
            }
            continue;
        }
        char type[PROP_TYPE_BYTES];
        prop_lua_type(p, type);
        line(t, p->name, type, p->help);
    }
}

size_t script_api_properties(char *dst, size_t cap) {
    Text t = {.to = dst, .cap = cap};
    static const char THING[] = "---@class Thing\n", ROOM[] = "\n---@class Room\n";
    if (cap < sizeof THING + sizeof ROOM) return 0;
    memcpy(dst, THING, sizeof THING - 1);
    t.at = sizeof THING - 1;
    describe_table(&t, &THING_TABLE, false);
    if (t.at + sizeof ROOM >= cap) return 0;
    memcpy(dst + t.at, ROOM, sizeof ROOM - 1);
    t.at += sizeof ROOM - 1;
    describe_table(&t, &SCENE_TABLE, true);
    return t.at < cap ? t.at : 0;
}
