// Lua 5.5 host: fixed memory, no hidden randomness, live reload, saves at any tick.
// Lua is built from onelua.c with -DMAKE_LIB and -Dl_randomizePivot(L)=0; table.sort uses the clock otherwise.
#include "script/heap.h"
#include "script/script_private.h"
#include "lauxlib.h"
#include "lualib.h"
#include <assert.h>
#include <limits.h>
#include <stdio.h>
#include <string.h>

enum {
    MAX_DEPTH = 32,                   // tables inside tables in the state
    MAX_KEYS = 65536,                 // in all tables that are being sorted at one moment
    STEP_LIMIT = 2000000,             // Lua instructions per call from C
    STEP_CHUNK = 10000,
    HEAP_RESERVE = 3 * 1024 * 1024,   // rules may not use the last part, so undoing and reloading always have room
    TRACE_LINES = 6,
};
#define LUA_SEED 0x51474531u          // fixed, so the layout of tables never depends on the clock
#define RANDOM_STREAM 721347520444481703ull   // PCG32's usual one, which the reference kit uses too

// Which part of the game is running. Each qge function is allowed in some of them.
enum { IN_FILES = 1, IN_NEW_STATE = 2, IN_RULES = 4, IN_DRAW = 8, IN_ALL = 15 };

typedef struct {
    const ScriptFile *files;
    uint32_t          count;
    int               game, results, chunks, fields;   // registry references of the new version
    size_t            commit_bytes;                    // of the state with its new fields, in `work`
    bool              merged;
} Load;

struct Script {
    lua_State  *L;
    ScriptHost  host;
    Heap        heap;
    Pcg32       random;
    uint64_t    first_random;        // where script_seed put it, for a rollback before the first commit
    int         game, results, fields, state;   // registry references: what main.lua returned, what every file returned,
                                                // the names in new_state(), the live state
    long        steps;
    unsigned    where;               // IN_*
    const char *callback;            // "on_tick", for error messages
    bool        dirty;               // the live state or the random generator may differ from the commit
    uint8_t    *commit, *work;       // SCRIPT_STATE_CAP each
    size_t      commit_bytes;        // 0 = no commit yet
    Key        *keys;
    uint32_t    key_count;
    Load       *load;                // while files are being loaded
    const char *chain[SCRIPT_MAX_FILES];   // files that are running now, each one required by the one before
    uint32_t    chain_length;
    DocSet      docs;                // of the version that is being loaded
    char        error[1024];
};

static Script *self(lua_State *L) { return *(Script **)lua_getextraspace(L); }
static void *lua_memory(void *user, void *p, size_t old, size_t bytes) { return heap_realloc(&((Script *)user)->heap, p, old, bytes); }

static void drop_ref(lua_State *L, int *ref) {
    luaL_unref(L, LUA_REGISTRYINDEX, *ref);
    *ref = LUA_NOREF;
}

// ---- texts ----
bool utf8_valid(const char *text, size_t bytes) {
    const uint8_t *p = (const uint8_t *)text, *end = p + bytes;
    while (p < end) {
        uint32_t c = *p++;
        if (c < 0x80) continue;
        int more = c >= 0xC2 && c <= 0xDF ? 1 : c >= 0xE0 && c <= 0xEF ? 2 : c >= 0xF0 && c <= 0xF4 ? 3 : 0;
        if (more == 0 || end - p < more) return false;
        uint32_t code = c & (0x3Fu >> more);
        for (int i = 0; i < more; i++, p++) {
            if ((*p & 0xC0) != 0x80) return false;
            code = code << 6 | (*p & 0x3F);
        }
        if ((more == 2 && code < 0x800) || (more == 3 && code < 0x10000) || code > 0x10FFFF || (code >= 0xD800 && code < 0xE000)) return false;
    }
    return true;
}

// The message goes to the screen, so it must be valid UTF-8 even when it was cut or quotes a broken text.
static void set_error(Script *s, const char *message) {
    snprintf(s->error, sizeof s->error, "%s", message);
    size_t bytes = strlen(s->error);
    while (bytes && ((uint8_t)s->error[bytes - 1] & 0xC0) == 0x80 && !utf8_valid(s->error, bytes)) s->error[--bytes] = 0;
    if (!utf8_valid(s->error, bytes))
        for (size_t i = 0; i < bytes; i++)
            if ((uint8_t)s->error[i] >= 0x80) s->error[i] = '?';
}

// ---- keys in a fixed order ----
static bool key_less(const Key *a, const Key *b) {
    if (a->is_text != b->is_text) return b->is_text;
    if (!a->is_text) return a->number < b->number;
    int order = memcmp(a->text, b->text, a->bytes < b->bytes ? a->bytes : b->bytes);
    return order ? order < 0 : a->bytes < b->bytes;
}

static void sift_down(Key *keys, uint32_t at, uint32_t count) {
    Key moving = keys[at];
    for (;;) {
        uint32_t child = 2 * at + 1;
        if (child >= count) break;
        if (child + 1 < count && key_less(&keys[child], &keys[child + 1])) child++;
        if (!key_less(&moving, &keys[child])) break;
        keys[at] = keys[child];
        at = child;
    }
    keys[at] = moving;
}

// Not qsort: glibc's calls malloc for large arrays. No two keys are equal, so every correct sort gives the same order.
static void sort_keys(Key *keys, uint32_t count) {
    if (count <= 24) {
        for (uint32_t i = 1; i < count; i++) {
            Key moving = keys[i];
            uint32_t at = i;
            for (; at > 0 && key_less(&moving, &keys[at - 1]); at--) keys[at] = keys[at - 1];
            keys[at] = moving;
        }
        return;
    }
    for (uint32_t i = count / 2; i-- > 0;) sift_down(keys, i, count);
    for (uint32_t end = count - 1; end > 0; end--) {
        Key last = keys[end];
        keys[end] = keys[0];
        keys[0] = last;
        sift_down(keys, 0, end);
    }
}

const Key *sorted_keys(lua_State *L, int index, uint32_t *count) {
    Script *s = self(L);
    Key *first = s->keys + s->key_count;
    bool in_order = true;
    index = lua_absindex(L, index);
    lua_pushnil(L);
    while (lua_next(L, index)) {
        lua_pop(L, 1);
        Key key = {0};
        if (lua_isinteger(L, -1)) {
            key.number = lua_tointeger(L, -1);
        } else if (lua_type(L, -1) == LUA_TSTRING) {
            key.is_text = true;
            key.text = lua_tolstring(L, -1, &key.bytes);
        } else {
            lua_pushfstring(L, "table keys must be whole numbers or texts, got a %s", luaL_typename(L, -1));
            return NULL;
        }
        if (s->key_count == MAX_KEYS) {
            lua_pushliteral(L, "too many keys in one table");
            return NULL;
        }
        Key *at = s->keys + s->key_count++;
        *at = key;
        if (at != first && !key_less(at - 1, at)) in_order = false;   // lists come out of lua_next in order
    }
    *count = (uint32_t)(s->keys + s->key_count - first);
    if (!in_order) sort_keys(first, *count);
    return first;
}

void keys_drop(lua_State *L, const Key *first) { self(L)->key_count = (uint32_t)(first - self(L)->keys); }

void push_key(lua_State *L, const Key *key) {
    if (key->is_text) lua_pushlstring(L, key->text, key->bytes);
    else lua_pushinteger(L, key->number);
}

// ---- the qge table ----
typedef struct {
    const char   *name;
    lua_CFunction fn;
    int           min, max;          // number of arguments
    unsigned      where;             // IN_*
} ApiFunction;
static const ApiFunction API[];

static const ApiFunction *running_api(lua_State *L) { return &API[lua_tointeger(L, lua_upvalueindex(1))]; }

static int bad_argument(lua_State *L, const char *argument, const char *what) {
    return luaL_error(L, "qge.%s: %s %s", running_api(L)->name, argument, what);
}

static int32_t whole(lua_State *L, int i, const char *argument, int64_t min, int64_t max) {
    if (!lua_isinteger(L, i)) {   // 10 / 2 is 5.0. Taking it would hide a mistake until the day the result is 5.5.
        if (lua_type(L, i) != LUA_TNUMBER) return bad_argument(L, argument, lua_pushfstring(L, "must be a whole number, got a %s", luaL_typename(L, i)));
        return bad_argument(L, argument, lua_pushfstring(L, "must be a whole number, got %f: use // or math.floor", lua_tonumber(L, i)));
    }
    lua_Integer n = lua_tointeger(L, i);
    if (n < min || n > max) return bad_argument(L, argument, lua_pushfstring(L, "must be from %I to %I, got %I", (LUAI_UACINT)min, (LUAI_UACINT)max, (LUAI_UACINT)n));
    return (int32_t)(uint32_t)(uint64_t)n;   // colours use all 32 bits
}

static int32_t coordinate(lua_State *L, int i, const char *argument) { return whole(L, i, argument, -SCRIPT_COORD_MAX, SCRIPT_COORD_MAX); }
static uint32_t colour(lua_State *L, int i) { return (uint32_t)whole(L, i, "color", 0, UINT32_MAX); }

// Numbers count as text, as everywhere in Lua.
static const char *text_argument(lua_State *L, int i, const char *argument, size_t limit) {
    size_t bytes;
    if (!lua_isstring(L, i)) { bad_argument(L, argument, lua_pushfstring(L, "must be a text, got a %s", luaL_typename(L, i))); return NULL; }
    const char *text = lua_tolstring(L, i, &bytes);
    if (bytes > limit) bad_argument(L, argument, lua_pushfstring(L, "is %I bytes long, the limit is %I", (LUAI_UACINT)bytes, (LUAI_UACINT)limit));
    if (memchr(text, 0, bytes)) bad_argument(L, argument, "holds a zero byte");
    if (!utf8_valid(text, bytes)) bad_argument(L, argument, "is not valid UTF-8: save the file as UTF-8, and cut texts with utf8.offset");
    return text;
}

static int refused(lua_State *L) {
    Script *s = self(L);
    const char *why = s->host.why ? s->host.why(s->host.ctx) : NULL;
    return luaL_error(L, "qge.%s: %s", running_api(L)->name, why && *why ? why : "refused");
}

static int api_add_paper(lua_State *L) {
    const ScriptHost *host = &self(L)->host;
    const char *doc = text_argument(L, 1, "doc", SCRIPT_NAME_MAX);
    int32_t x = coordinate(L, 2, "x"), y = coordinate(L, 3, "y"), angle = lua_isnoneornil(L, 4) ? 0 : coordinate(L, 4, "angle");
    int32_t id = host->add_paper(host->ctx, doc, x, y, angle);
    if (id == 0) return refused(L);
    lua_pushinteger(L, id);
    return 1;
}

static int api_slide_paper(lua_State *L) {
    const ScriptHost *host = &self(L)->host;
    int32_t id = whole(L, 1, "id", 0, INT32_MAX), x = coordinate(L, 2, "x"), y = coordinate(L, 3, "y"), ticks = whole(L, 4, "ticks", 1, UINT16_MAX);
    return host->slide_paper(host->ctx, id, x, y, ticks) ? 0 : refused(L);
}

static int api_remove_paper(lua_State *L) {
    const ScriptHost *host = &self(L)->host;
    return host->remove_paper(host->ctx, whole(L, 1, "id", 0, INT32_MAX)) ? 0 : refused(L);
}

static int api_set_text(lua_State *L) {
    const ScriptHost *host = &self(L)->host;
    int32_t id = whole(L, 1, "id", 0, INT32_MAX);
    const char *field = text_argument(L, 2, "field", SCRIPT_NAME_MAX), *text = text_argument(L, 3, "text", SCRIPT_TEXT_MAX);
    return host->set_text(host->ctx, id, field, text) ? 0 : refused(L);
}

static int api_random(lua_State *L) {
    lua_pushinteger(L, (lua_Integer)pcg32_below(&self(L)->random, (uint32_t)whole(L, 1, "n", 1, INT32_MAX)) + 1);
    return 1;
}

static int api_play(lua_State *L) {
    const ScriptHost *host = &self(L)->host;
    host->play(host->ctx, text_argument(L, 1, "sound", SCRIPT_NAME_MAX));
    return 0;
}

static int api_log(lua_State *L) {
    const ScriptHost *host = &self(L)->host;
    host->log(host->ctx, text_argument(L, 1, "text", SCRIPT_LINE_MAX));
    return 0;
}

static int api_draw_text(lua_State *L) {
    const ScriptHost *host = &self(L)->host;
    const char *text = text_argument(L, 1, "text", SCRIPT_LINE_MAX);
    int32_t x = coordinate(L, 2, "x"), y = coordinate(L, 3, "y"), size = whole(L, 4, "size", 24, 1024);   // 24 is 16 pixels at 1280x720
    host->draw_text(host->ctx, text, x, y, size, lua_isnoneornil(L, 5) ? 0xFFFFFFFFu : colour(L, 5));
    return 0;
}

static int api_draw_rect(lua_State *L) {
    const ScriptHost *host = &self(L)->host;
    int32_t x = coordinate(L, 1, "x"), y = coordinate(L, 2, "y");
    int32_t w = whole(L, 3, "w", 0, SCRIPT_COORD_MAX), h = whole(L, 4, "h", 0, SCRIPT_COORD_MAX);
    host->draw_rect(host->ctx, x, y, w, h, colour(L, 5));
    return 0;
}

static const ApiFunction API[] = {   // api/qge.lua is the contract; script_api_matches_contract compares the two
    {"add_paper", api_add_paper, 3, 4, IN_RULES},
    {"slide_paper", api_slide_paper, 4, 4, IN_RULES},
    {"remove_paper", api_remove_paper, 1, 1, IN_RULES},
    {"set_text", api_set_text, 3, 3, IN_RULES},
    {"random", api_random, 1, 1, IN_RULES | IN_NEW_STATE},
    {"play", api_play, 1, 1, IN_RULES},
    {"log", api_log, 1, 1, IN_ALL},
    {"draw_text", api_draw_text, 4, 5, IN_DRAW},
    {"draw_rect", api_draw_rect, 5, 5, IN_DRAW},
};
enum { API_COUNT = sizeof API / sizeof *API };

const char *script_api_name(uint32_t i) { return i < API_COUNT ? API[i].name : NULL; }

static int api_call(lua_State *L) {
    const ApiFunction *f = running_api(L);
    unsigned where = self(L)->where;
    if (!(f->where & where)) {
        if (f->where == IN_DRAW) return luaL_error(L, "qge.%s works only in on_draw", f->name);
        if (where == IN_DRAW) return luaL_error(L, "qge.%s is not allowed in on_draw, which may only draw", f->name);
        return luaL_error(L, "qge.%s works only in on_start, on_stamp and on_tick", f->name);
    }
    int given = lua_gettop(L);
    if (given < f->min || given > f->max) {
        if (f->min == f->max) return luaL_error(L, "qge.%s takes %d argument%s, got %d", f->name, f->min, f->min == 1 ? "" : "s", given);
        return luaL_error(L, "qge.%s takes %d or %d arguments, got %d", f->name, f->min, f->max, given);
    }
    return f->fn(L);
}

// ---- standard functions, made repeatable ----
static void no_addresses(lua_State *L, int i) {
    int type = lua_type(L, i);
    if (type != LUA_TNIL && type != LUA_TBOOLEAN && type != LUA_TNUMBER && type != LUA_TSTRING)
        luaL_error(L, "cannot turn a %s into text: its address differs on every run", luaL_typename(L, i));
}

static int safe_tostring(lua_State *L) {
    luaL_checkany(L, 1);
    no_addresses(L, 1);
    luaL_tolstring(L, 1, NULL);
    return 1;
}

static int safe_format(lua_State *L) {   // upvalue 1 = the original string.format
    for (int i = 1, n = lua_gettop(L); i <= n; i++) no_addresses(L, i);
    for (const char *p = luaL_checkstring(L, 1); (p = strchr(p, '%')) != NULL; p++) {
        p += 1 + strspn(p + 1, "-+ #0123456789.");
        if (*p == 'p') return luaL_error(L, "string.format: %%p prints an address, which differs on every run");
        if (*p == 'a' || *p == 'A') return luaL_error(L, "string.format: %%%c looks different on other systems", *p);
        if (*p == 0) break;
    }
    lua_pushvalue(L, lua_upvalueindex(1));
    lua_insert(L, 1);
    lua_call(L, lua_gettop(L) - 1, LUA_MULTRET);
    return lua_gettop(L);
}

// Like pcall, but it cannot swallow the two errors that depend on more than the script's own data.
static int safe_pcall(lua_State *L) {
    Script *s = self(L);
    uint32_t keys = s->key_count, chain = s->chain_length;
    luaL_checkany(L, 1);
    int status = lua_pcall(L, lua_gettop(L) - 1, LUA_MULTRET, 0);
    if (status != LUA_OK) {
        s->key_count = keys;
        s->chain_length = chain;
        if (status == LUA_ERRMEM || s->steps > STEP_LIMIT) return lua_error(L);
    }
    lua_pushboolean(L, status == LUA_OK);
    lua_insert(L, 1);
    return lua_gettop(L);
}

static int pairs_step(lua_State *L) {   // upvalues: the table, the list of its keys, the position
    lua_Integer i = lua_tointeger(L, lua_upvalueindex(3));
    for (;;) {
        i++;
        if (lua_rawgeti(L, lua_upvalueindex(2), i) == LUA_TNIL) return 1;
        lua_pushvalue(L, -1);
        if (lua_rawget(L, lua_upvalueindex(1)) != LUA_TNIL) {
            lua_pushinteger(L, i);
            lua_replace(L, lua_upvalueindex(3));
            return 2;
        }
        lua_pop(L, 2);   // removed during the loop
    }
}

static int safe_pairs(lua_State *L) {   // the same as pairs, always in sorted order
    luaL_checktype(L, 1, LUA_TTABLE);
    uint32_t count;
    const Key *keys = sorted_keys(L, 1, &count);
    if (!keys) return luaL_error(L, "pairs: %s", lua_tostring(L, -1));
    lua_pushvalue(L, 1);
    lua_createtable(L, (int)count, 0);
    for (uint32_t i = 0; i < count; i++) {
        push_key(L, &keys[i]);
        lua_rawseti(L, -2, (lua_Integer)i + 1);
    }
    keys_drop(L, keys);
    lua_pushinteger(L, 0);
    lua_pushcclosure(L, pairs_step, 3);
    return 1;
}

static int read_only(lua_State *L) { return luaL_error(L, "engine tables are read only: keep your data in state"); }
static int no_new_global(lua_State *L) { return luaL_error(L, "there are no global variables: use a local, or state for anything worth saving"); }
static int unknown_global(lua_State *L) { return luaL_error(L, "global '%s' does not exist", luaL_tolstring(L, 2, NULL)); }

// ---- state to bytes and back. Sorted keys, so equal states always give equal bytes. ----
typedef struct Path { const struct Path *up; const Key *key; } Path;   // on the C stack, turned into text only for an error
typedef struct {
    uint8_t    *bytes;               // written, or compared with when `compare` is set
    size_t      count, cap;
    bool        compare;
    const char *root;                // "state" or "new_state()"
    int         seen;                // stack index of a table with every table written so far
} Out;

static size_t path_text(const char *root, const Path *at, char *buf, size_t cap) {
    if (!at->up) return (size_t)snprintf(buf, cap, "%s", root);
    size_t n = path_text(root, at->up, buf, cap);
    if (n >= cap) return n;
    if (at->key->is_text) return n + (size_t)snprintf(buf + n, cap - n, ".%.40s", at->key->text);
    return n + (size_t)snprintf(buf + n, cap - n, "[%lld]", (long long)at->key->number);
}

static void state_error(lua_State *L, const Out *out, const Path *at, const char *what) {
    char path[160];
    path_text(out->root, at, path, sizeof path);
    luaL_error(L, "%s %s", path, what);
}

static void put(lua_State *L, Out *out, const Path *at, const void *data, size_t bytes) {
    if (out->cap - out->count < bytes) {
        _Static_assert(SCRIPT_STATE_CAP == 256 * 1024, "the message below names it");
        state_error(L, out, at, out->compare ? "was changed by on_draw: change it in on_tick" :
                                out->cap < SCRIPT_STATE_CAP ? "does not fit into the buffer for the save" :
                                "does not fit any more: the state is larger than 256 KiB");
    }
    if (!out->compare) memcpy(out->bytes + out->count, data, bytes);
    else if (memcmp(out->bytes + out->count, data, bytes) != 0) state_error(L, out, at, "was changed by on_draw: change it in on_tick");
    out->count += bytes;
}

static void write_whole(lua_State *L, Out *out, const Path *at, lua_Integer n) {
    int64_t value = n;
    put(L, out, at, "i", 1);
    put(L, out, at, &value, sizeof value);
}

static void write_text(lua_State *L, Out *out, const Path *at, const char *text, size_t bytes) {
    uint32_t length = (uint32_t)bytes;
    if (bytes > SCRIPT_STATE_CAP) state_error(L, out, at, "is too long to be saved");
    put(L, out, at, "s", 1);
    put(L, out, at, &length, sizeof length);
    put(L, out, at, text, bytes);
}

static void write_value(lua_State *L, Out *out, int value, const Path *at, int depth) {
    value = lua_absindex(L, value);
    luaL_checkstack(L, 8, "state");
    switch (lua_type(L, value)) {
    case LUA_TBOOLEAN:
        put(L, out, at, lua_toboolean(L, value) ? "t" : "f", 1);
        return;
    case LUA_TNUMBER:
        if (!lua_isinteger(L, value)) state_error(L, out, at, "is not a whole number: use // or math.floor");
        write_whole(L, out, at, lua_tointeger(L, value));
        return;
    case LUA_TSTRING: {
        size_t bytes;
        const char *text = lua_tolstring(L, value, &bytes);
        write_text(L, out, at, text, bytes);
        return;
    }
    case LUA_TTABLE: break;
    default: {
        char what[96];
        snprintf(what, sizeof what, "is a %s: only whole numbers, texts, booleans and tables can be saved", luaL_typename(L, value));
        state_error(L, out, at, what);
    }
    }
    if (depth >= MAX_DEPTH) state_error(L, out, at, "is nested too deeply");
    lua_pushvalue(L, value);
    if (lua_rawget(L, out->seen) != LUA_TNIL) state_error(L, out, at, "is the same table as another one: a table can be stored twice only as a copy");
    lua_pop(L, 1);
    lua_pushvalue(L, value);
    lua_pushboolean(L, 1);
    lua_rawset(L, out->seen);

    uint32_t count;
    const Key *keys = sorted_keys(L, value, &count);
    if (!keys) state_error(L, out, at, lua_pushfstring(L, "cannot be saved: %s", lua_tostring(L, -1)));
    put(L, out, at, "{", 1);
    put(L, out, at, &count, sizeof count);
    for (uint32_t i = 0; i < count; i++) {
        Path child = {at, &keys[i]};
        if (keys[i].is_text) write_text(L, out, &child, keys[i].text, keys[i].bytes);
        else write_whole(L, out, &child, keys[i].number);
        push_key(L, &keys[i]);
        lua_rawget(L, value);
        write_value(L, out, -1, &child, depth + 1);
        lua_pop(L, 1);
    }
    keys_drop(L, keys);
}

static void write_table(lua_State *L, Out *out, int value) {   // the value on its own, without the random generator
    value = lua_absindex(L, value);
    lua_newtable(L);
    out->seen = lua_gettop(L);
    write_value(L, out, value, &(Path){NULL, NULL}, 0);
    lua_pop(L, 1);
}

static void write_all(lua_State *L, Out *out, int value) {     // what a save and a commit hold
    put(L, out, &(Path){NULL, NULL}, &self(L)->random.state, sizeof(uint64_t));
    write_table(L, out, value);
}

typedef struct { const uint8_t *at, *end; } In;

static bool take(In *in, void *to, size_t bytes) {
    if ((size_t)(in->end - in->at) < bytes) return false;
    memcpy(to, in->at, bytes);
    in->at += bytes;
    return true;
}

static bool read_value(lua_State *L, In *in, int depth) {   // pushes one value, or returns false
    char tag;
    if (depth > MAX_DEPTH || !take(in, &tag, 1) || !lua_checkstack(L, 8)) return false;
    if (tag == 't' || tag == 'f') { lua_pushboolean(L, tag == 't'); return true; }
    if (tag == 'i') {
        int64_t n;
        if (!take(in, &n, sizeof n)) return false;
        lua_pushinteger(L, n);
        return true;
    }
    uint32_t count;
    if ((tag != 's' && tag != '{') || !take(in, &count, sizeof count)) return false;
    size_t left = (size_t)(in->end - in->at);
    if (tag == 's') {
        if (left < count) return false;
        lua_pushlstring(L, (const char *)in->at, count);
        in->at += count;
        return true;
    }
    if (count > left / 6) return false;   // the shortest entry: an empty text as key and a boolean
    lua_newtable(L);
    for (uint32_t i = 0; i < count; i++) {
        if (!read_value(L, in, depth + 1)) return false;
        if (lua_type(L, -1) != LUA_TSTRING && !lua_isinteger(L, -1)) return false;
        if (!read_value(L, in, depth + 1)) return false;
        lua_rawset(L, -3);
    }
    return true;
}

// ---- protected calls ----
static void on_steps(lua_State *L, lua_Debug *activation) {
    (void)activation;
    if ((self(L)->steps += STEP_CHUNK) <= STEP_LIMIT) return;
    luaL_where(L, 0);
    lua_pushliteral(L, "script ran too long: is there an endless loop?");
    lua_concat(L, 2);
    lua_error(L);
}

// Adds the lines that led here, the innermost first.
static int on_error(lua_State *L) {
    const char *message = lua_tostring(L, 1);
    char text[sizeof((Script *)0)->error];
    size_t n = (size_t)snprintf(text, sizeof text, "%s", message ? message : "error() was called without a text");
    lua_Debug at;
    int lines = 0;
    for (int level = 1; lines < TRACE_LINES && n < sizeof text && lua_getstack(L, level, &at); level++) {
        lua_getinfo(L, "Sln", &at);
        if (at.currentline <= 0) continue;
        n += (size_t)snprintf(text + n, sizeof text - n, "\n  at %s:%d%s%s", at.short_src, at.currentline, at.name ? " in " : "", at.name ? at.name : "");
        lines++;
    }
    lua_pushstring(L, text);
    return 1;
}

// Every way into Lua goes through here: errors and full memory end the call and nothing else.
static bool guarded(Script *s, lua_CFunction fn, void *argument) {
    lua_State *L = s->L;
    int top = lua_gettop(L);
    s->steps = 0;
    s->key_count = 0;
    s->chain_length = 0;
    s->callback = NULL;
    lua_pushcfunction(L, on_error);
    lua_pushcfunction(L, fn);
    lua_pushlightuserdata(L, argument);
    int status = lua_pcall(L, 1, 0, top + 1);
    s->where = 0;
    s->heap.limit = s->heap.bytes;
    if (status == LUA_ERRMEM) {
        char text[96];
        snprintf(text, sizeof text, "main.lua: %s ran out of memory", s->callback ? s->callback : "the game");
        set_error(s, text);
    } else if (status != LUA_OK) {
        const char *message = lua_tostring(L, -1);
        set_error(s, message ? message : "unknown error");
    } else {
        s->error[0] = 0;
    }
    lua_settop(L, top);
    return status == LUA_OK;
}

// ---- setting up ----
static int require(lua_State *L);

static void lock(lua_State *L, lua_CFunction on_write) {   // replaces the table on top with an empty one: reads pass, writes fail
    lua_newtable(L);
    lua_newtable(L);
    lua_pushvalue(L, -3);
    lua_setfield(L, -2, "__index");
    lua_pushcfunction(L, on_write);
    lua_setfield(L, -2, "__newindex");
    lua_setmetatable(L, -2);
    lua_remove(L, -2);
}

static void remove_names(lua_State *L, const char *const *names) {   // from the table on top
    for (; *names; names++) {
        lua_pushnil(L);
        lua_setfield(L, -2, *names);
    }
}

static int p_setup(lua_State *L) {
    static const luaL_Reg libraries[] = {{"_G", luaopen_base}, {"string", luaopen_string}, {"table", luaopen_table}, {"math", luaopen_math}, {"utf8", luaopen_utf8}};
    for (size_t i = 0; i < sizeof libraries / sizeof *libraries; i++) {
        luaL_requiref(L, libraries[i].name, libraries[i].func, 1);
        lua_pop(L, 1);
    }
    static const char *const no_base[] = {"load", "loadfile", "dofile", "next", "collectgarbage", "print", "warn", "rawequal", "rawlen",
                                          "rawget", "rawset", "getmetatable", "setmetatable", "xpcall", "_G", NULL};
    lua_pushglobaltable(L);
    remove_names(L, no_base);
    lua_pop(L, 1);
    static const char *const no_math[] = {"random", "randomseed", "sin", "cos", "tan", "asin", "acos", "atan", "exp", "log", NULL};
    lua_getglobal(L, "math");   // these come from libm, whose results differ between systems
    remove_names(L, no_math);
    lua_pop(L, 1);
    static const char *const no_string[] = {"dump", NULL};
    lua_getglobal(L, "string");
    remove_names(L, no_string);
    lua_getfield(L, -1, "format");
    lua_pushcclosure(L, safe_format, 1);
    lua_setfield(L, -2, "format");
    lua_pop(L, 1);
    lua_register(L, "pairs", safe_pairs);
    lua_register(L, "tostring", safe_tostring);
    lua_register(L, "pcall", safe_pcall);
    lua_register(L, "require", require);

    lua_createtable(L, 0, API_COUNT);
    for (int i = 0; i < API_COUNT; i++) {
        lua_pushinteger(L, i);
        lua_pushcclosure(L, api_call, 1);
        lua_setfield(L, -2, API[i].name);
    }
    lua_setglobal(L, "qge");
    static const char *const locked[] = {"qge", "string", "table", "math", "utf8"};
    for (size_t i = 0; i < sizeof locked / sizeof *locked; i++) {
        lua_getglobal(L, locked[i]);
        lock(L, read_only);
        lua_setglobal(L, locked[i]);
    }

    // A file can still write `global x`. Such a variable would live outside state and survive a reload, so lock that table too.
    lua_pushglobaltable(L);
    lua_newtable(L);
    lua_pushcfunction(L, unknown_global);
    lua_setfield(L, -2, "__index");
    lua_setmetatable(L, -2);
    lock(L, no_new_global);
    lua_rawseti(L, LUA_REGISTRYINDEX, LUA_RIDX_GLOBALS);
    return 0;
}

void script_seed(Script *s, uint64_t seed) {
    pcg32_seed(&s->random, seed, RANDOM_STREAM);
    s->first_random = s->random.state;
    s->dirty = true;
}

Script *script_create(void *memory, size_t bytes, uint64_t seed, const ScriptHost *host) {
    enum { ALIGN = 64 };
    size_t skip = (size_t)(-(uintptr_t)memory & (ALIGN - 1)), head = (sizeof(Script) + ALIGN - 1) / ALIGN * ALIGN;
    size_t fixed = skip + head + MAX_KEYS * sizeof(Key) + 2 * (size_t)SCRIPT_STATE_CAP;
    if (!memory || bytes < fixed + HEAP_RESERVE + 1024 * 1024) return NULL;
    uint8_t *at = (uint8_t *)memory + skip;
    Script *s = (Script *)at;
    memset(s, 0, sizeof *s);
    s->host = *host;
    s->keys = (Key *)(at += head);
    s->commit = at += MAX_KEYS * sizeof(Key);
    s->work = at += SCRIPT_STATE_CAP;
    heap_init(&s->heap, at + SCRIPT_STATE_CAP, bytes - fixed);
    s->game = s->results = s->fields = s->state = LUA_NOREF;
    script_seed(s, seed);
    s->L = lua_newstate(lua_memory, s, LUA_SEED);
    if (!s->L) return NULL;
    *(Script **)lua_getextraspace(s->L) = s;
    bool ok = guarded(s, p_setup, NULL);
    assert(ok && "the memory was checked above");
    (void)ok;
    lua_sethook(s->L, on_steps, LUA_MASKCOUNT, STEP_CHUNK);
    return s;
}

void script_destroy(Script *s) {
    lua_close(s->L);
    heap_release(&s->heap);
}

const char *script_error(const Script *s) { return s->error; }
size_t script_memory_peak(const Script *s) { return s->heap.peak; }

// ---- commit, rollback, save, hash ----
static int p_write(lua_State *L) {
    Script *s = self(L);
    if (s->state == LUA_NOREF) return luaL_error(L, "no game has been started");
    lua_rawgeti(L, LUA_REGISTRYINDEX, s->state);
    write_all(L, lua_touserdata(L, 1), -1);
    return 0;
}

static bool write_live(Script *s, uint8_t *to, size_t cap, size_t *bytes) {
    Out out = {.bytes = to, .cap = cap, .root = "state"};
    if (!guarded(s, p_write, &out)) return false;
    *bytes = out.count;
    return true;
}

static void work_is_commit(Script *s, size_t bytes) {
    uint8_t *old = s->commit;
    s->commit = s->work;
    s->work = old;
    s->commit_bytes = bytes;
    s->dirty = false;
}

bool script_commit(Script *s) {
    size_t bytes;
    if (!write_live(s, s->work, SCRIPT_STATE_CAP, &bytes)) return false;
    work_is_commit(s, bytes);
    return true;
}

size_t script_save(Script *s, void *dst, size_t cap) {
    size_t bytes;
    if (s->dirty || s->commit_bytes == 0) return write_live(s, dst, cap, &bytes) ? bytes : 0;
    if (cap < s->commit_bytes) { set_error(s, "the buffer for the save is too small"); return 0; }
    memcpy(dst, s->commit, s->commit_bytes);
    s->error[0] = 0;
    return s->commit_bytes;
}

// Asked every tick, also while an error is on screen, so it leaves script_error alone.
void script_hash(Script *s, uint64_t *random, uint64_t *state) {
    const uint8_t *bytes = s->commit;
    size_t count = s->commit_bytes;
    if (s->dirty) {
        char kept[sizeof s->error];
        memcpy(kept, s->error, sizeof kept);
        bytes = s->work;
        if (!write_live(s, s->work, SCRIPT_STATE_CAP, &count)) count = 0;
        memcpy(s->error, kept, sizeof kept);
    }
    *random = hash_bytes(HASH_START, &s->random.state, sizeof s->random.state);
    *state = count ? hash_bytes(HASH_START, bytes + sizeof(uint64_t), count - sizeof(uint64_t)) : 0;   // 0 = no state, or none that can be saved
}

static int p_replace_state(lua_State *L) {
    Script *s = self(L);
    In *in = lua_touserdata(L, 1);
    drop_ref(L, &s->state);   // first, so there is room for the old one
    bool ok = take(in, &s->random.state, sizeof s->random.state) && read_value(L, in, 0);
    assert(ok && "these bytes were written by this file");
    if (ok) s->state = luaL_ref(L, LUA_REGISTRYINDEX);
    return 0;
}

static void replace_state(Script *s, const uint8_t *bytes, size_t count) {   // keeps script_error
    char kept[sizeof s->error];
    memcpy(kept, s->error, sizeof kept);
    guarded(s, p_replace_state, &(In){bytes, bytes + count});
    memcpy(s->error, kept, sizeof kept);
}

void script_rollback(Script *s) {
    if (s->commit_bytes) {
        replace_state(s, s->commit, s->commit_bytes);
        s->dirty = false;
    } else {
        drop_ref(s->L, &s->state);
        s->random.state = s->first_random;
    }
}

static int p_restore(lua_State *L) {
    Script *s = self(L);
    In *in = lua_touserdata(L, 1);
    const uint8_t *start = in->at;
    size_t count = (size_t)(in->end - in->at);
    uint64_t random;
    Out check = {.bytes = s->work, .cap = SCRIPT_STATE_CAP, .root = "state"};
    if (!take(in, &random, sizeof random) || !read_value(L, in, 0) || !lua_istable(L, -1) || in->at != in->end) return luaL_error(L, "save data is damaged");
    put(L, &check, &(Path){NULL, NULL}, &random, sizeof random);
    write_table(L, &check, -1);   // keys twice or out of order: only what script_save writes is accepted
    if (check.count != count || memcmp(start, s->work, count) != 0) return luaL_error(L, "save data is damaged");
    int state = luaL_ref(L, LUA_REGISTRYINDEX);
    drop_ref(L, &s->state);
    s->state = state;
    s->random.state = random;
    return 0;
}

bool script_restore(Script *s, const void *src, size_t len) {
    In in = {src, (const uint8_t *)src + len};
    if (!guarded(s, p_restore, &in)) return false;
    work_is_commit(s, len);
    return true;
}

// ---- loading files ----
// Declaring every allowed name makes any other name an error while the file loads, so a typo never reaches a running game.
static const char PRELUDE[] = "global<const> qge,require,pairs,ipairs,tostring,tonumber,type,error,assert,pcall,select,string,table,math,utf8;";
typedef struct { const char *text; size_t bytes; int part; } Source;

static const char *read_source(lua_State *L, void *user, size_t *bytes) {
    (void)L;
    Source *source = user;
    switch (source->part++) {
    case 0: *bytes = sizeof PRELUDE - 1; return PRELUDE;   // on the first line of the file, so line numbers stay right
    case 1: *bytes = source->bytes; return source->text;
    default: *bytes = 0; return NULL;
    }
}

static bool in_name(char c) { return c == '_' || (c >= '0' && c <= '9') || (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z'); }

static void refuse_env(lua_State *L, const ScriptFile *file) {   // through _ENV a file could reach undeclared names
    int line = 1;
    for (size_t i = 0; i < file->len; i++) {
        if (file->text[i] == '\n') line++;
        if (file->len - i < 4 || memcmp(file->text + i, "_ENV", 4) != 0) continue;
        if ((i > 0 && in_name(file->text[i - 1])) || (file->len - i > 4 && in_name(file->text[i + 4]))) continue;
        luaL_error(L, "%s:%d: _ENV is not allowed", file->name, line);
    }
}

static void compile(lua_State *L, const ScriptFile *file) {   // pushes the function
    char chunk[SCRIPT_NAME_MAX + 2];
    snprintf(chunk, sizeof chunk, "@%s", file->name);
    refuse_env(L, file);
    Source source = {.text = file->text, .bytes = file->len};
    if (source.bytes >= 3 && memcmp(source.text, "\xEF\xBB\xBF", 3) == 0) { source.text += 3; source.bytes -= 3; }   // Notepad writes these
    if (lua_load(L, read_source, &source, chunk, "t") != LUA_OK) lua_error(L);
}

static void run_file(lua_State *L, const char *file) {   // pushes what the file returned, running it the first time
    Script *s = self(L);
    luaL_checkstack(L, 8, "require");
    lua_rawgeti(L, LUA_REGISTRYINDEX, s->load ? s->load->results : s->results);
    if (lua_getfield(L, -1, file) != LUA_TNIL) { lua_remove(L, -2); return; }
    lua_pop(L, 1);
    for (uint32_t i = 0; i < s->chain_length; i++) {
        if (strcmp(s->chain[i], file) != 0) continue;
        lua_pushstring(L, "");
        for (; i < s->chain_length; i++) lua_pushfstring(L, "%s%s requires ", lua_tostring(L, -1), s->chain[i]);
        luaL_error(L, "%s%s: files cannot require each other in a circle", lua_tostring(L, -1), file);
    }
    if (s->load) {
        lua_rawgeti(L, LUA_REGISTRYINDEX, s->load->chunks);
        lua_getfield(L, -1, file);
        lua_remove(L, -2);
    } else {
        lua_pushnil(L);
    }
    if (lua_isnil(L, -1)) luaL_error(L, "there is no %s in the game folder", file);
    s->chain[s->chain_length++] = lua_pushstring(L, file);   // stays on the stack below the call, so the name stays alive
    lua_insert(L, -2);
    lua_call(L, 0, 1);
    s->chain_length--;
    if (lua_isnil(L, -1)) luaL_error(L, "%s returns nothing: end it with return", file);
    lua_remove(L, -2);
    lua_pushvalue(L, -1);
    lua_setfield(L, -3, file);
    lua_remove(L, -2);
}

bool script_next_require(const ScriptFile *file, size_t *at, char name[SCRIPT_NAME_MAX + 1]) {
    const char *text = file->text;
    while (*at + 7 < file->len) {
        size_t i = (*at)++;
        if (memcmp(text + i, "require", 7) != 0 || (i > 0 && in_name(text[i - 1]))) continue;
        i += 7;
        while (i < file->len && (text[i] == ' ' || text[i] == '(')) i++;
        if (i == file->len || (text[i] != '"' && text[i] != '\'')) continue;
        const char *first = text + i + 1, *end = memchr(first, text[i], file->len - i - 1);
        size_t bytes = end ? (size_t)(end - first) : 0;
        if (bytes == 0 || bytes + 4 > SCRIPT_NAME_MAX || memchr(first, '\n', bytes)) continue;
        snprintf(name, SCRIPT_NAME_MAX + 1, "%.*s.lua", (int)bytes, first);
        return true;
    }
    return false;
}

static int require(lua_State *L) {
    size_t bytes;
    const char *name = luaL_checklstring(L, 1, &bytes);
    if (bytes > 4 && strcmp(name + bytes - 4, ".lua") == 0) return luaL_error(L, "require \"%s\": leave out .lua", name);
    run_file(L, lua_pushfstring(L, "%s.lua", name));
    return 1;
}

static int p_check(lua_State *L) {
    compile(L, lua_touserdata(L, 1));
    return 0;
}
bool script_check(Script *s, const ScriptFile *file) { return guarded(s, p_check, (void *)(uintptr_t)file); }

typedef struct { char *dst; size_t cap, used; } Lines;
static void describe(lua_State *L, Lines *l, int value, const Key *key, int depth) {
    char name[80], text[160] = "";
    value = lua_absindex(L, value);
    if (key->is_text) snprintf(name, sizeof name, "%.70s", key->text);
    else snprintf(name, sizeof name, "[%lld]", (long long)key->number);
    bool table = lua_type(L, value) == LUA_TTABLE;
    if (lua_type(L, value) == LUA_TSTRING) snprintf(text, sizeof text, "\"%.150s\"", lua_tostring(L, value));
    else if (!table) {
        snprintf(text, sizeof text, "%.150s", luaL_tolstring(L, value, NULL));
        lua_pop(L, 1);
    }
    for (char *c = text; *c; c++)
        if (*c == '\n' || *c == '\t') *c = ' ';
    int n = snprintf(l->dst + l->used, l->cap - l->used, "%d\t%s\t%s\n", depth, name, text);
    if (n < 0 || (size_t)n >= l->cap - l->used) { l->dst[l->used] = 0; l->cap = l->used; return; }   // full: nothing after this fits either
    l->used += (size_t)n;
    if (!table || depth >= MAX_DEPTH) return;
    luaL_checkstack(L, 8, "state");
    uint32_t count;
    const Key *keys = sorted_keys(L, value, &count);
    if (!keys) { lua_pop(L, 1); return; }
    for (uint32_t i = 0; i < count && l->cap > l->used; i++) {
        push_key(L, &keys[i]);
        lua_rawget(L, value);
        describe(L, l, -1, &keys[i], depth + 1);
        lua_pop(L, 1);
    }
    keys_drop(L, keys);
}
static int p_describe(lua_State *L) {
    Script *s = self(L);
    if (s->state == LUA_NOREF) return 0;
    lua_rawgeti(L, LUA_REGISTRYINDEX, s->state);
    describe(L, lua_touserdata(L, 1), -1, &(Key){.is_text = true, .text = "state", .bytes = 5}, 0);
    return 0;
}
size_t script_describe(Script *s, char *dst, size_t cap) {
    char kept[sizeof s->error];
    Lines l = {dst, cap, 0};
    if (!cap) return 0;
    dst[0] = 0;
    memcpy(kept, s->error, sizeof kept);
    guarded(s, p_describe, &l);
    memcpy(s->error, kept, sizeof kept);
    return l.used;
}

// Fields that this version of new_state() has and the last one did not. A field that the game has set to nil is not new.
static void add_new_fields(lua_State *L, int defaults, const Key *keys, uint32_t count) {
    Script *s = self(L);
    lua_rawgeti(L, LUA_REGISTRYINDEX, s->state);
    int state = lua_gettop(L);
    lua_rawgeti(L, LUA_REGISTRYINDEX, s->fields);   // nil when nothing was loaded before
    int old_fields = lua_gettop(L);
    for (uint32_t i = 0; i < count; i++) {
        push_key(L, &keys[i]);
        bool missing = lua_rawget(L, state) == LUA_TNIL, known = false;
        if (lua_istable(L, old_fields)) {
            push_key(L, &keys[i]);
            known = lua_rawget(L, old_fields) != LUA_TNIL;
        }
        if (missing && !known) {
            push_key(L, &keys[i]);
            push_key(L, &keys[i]);
            lua_rawget(L, defaults);
            lua_rawset(L, state);
        }
        lua_settop(L, old_fields);
    }
    lua_settop(L, state - 1);
}

static int p_load(lua_State *L) {
    Script *s = self(L);
    Load *load = lua_touserdata(L, 1);
    s->callback = "loading the files";
    s->where = IN_FILES;
    if (load->count > SCRIPT_MAX_FILES) return luaL_error(L, "the game has %d files, the limit is %d", (int)load->count, SCRIPT_MAX_FILES);
    lua_newtable(L);
    load->results = luaL_ref(L, LUA_REGISTRYINDEX);
    lua_newtable(L);
    lua_pushvalue(L, -1);
    load->chunks = luaL_ref(L, LUA_REGISTRYINDEX);
    for (uint32_t i = 0; i < load->count; i++) {
        const char *name = load->files[i].name;
        if (strlen(name) > SCRIPT_NAME_MAX) return luaL_error(L, "the file name %s is too long", name);
        if (lua_getfield(L, -1, name) != LUA_TNIL) return luaL_error(L, "%s is in the list of files twice", name);
        lua_pop(L, 1);
        compile(L, &load->files[i]);
        lua_setfield(L, -2, name);
    }

    run_file(L, "main.lua");
    int game = lua_gettop(L);
    uint32_t count;
    const Key *names = sorted_keys(L, game - 1, &count);   // the order of the list may differ between systems
    for (uint32_t i = 0; names && i < count; i++) {
        run_file(L, names[i].text);
        lua_pop(L, 1);
    }
    if (!lua_istable(L, game)) return luaL_error(L, "main.lua must return a table");
    static const char *const functions[] = {"new_state", "on_start", "on_tick", "on_stamp", "on_draw"};
    for (size_t i = 0; i < sizeof functions / sizeof *functions; i++) {
        if (lua_getfield(L, game, functions[i]) != LUA_TFUNCTION) return luaL_error(L, "main.lua: function %s is missing", functions[i]);
        lua_pop(L, 1);
    }
    lua_getfield(L, game, "docs");
    docs_read(L, -1, "main.lua", &s->docs);
    lua_pop(L, 1);

    s->where = IN_NEW_STATE;
    lua_getfield(L, game, "new_state");
    lua_call(L, 0, 1);
    int defaults = lua_gettop(L);
    if (!lua_istable(L, defaults)) return luaL_error(L, "main.lua: new_state must return a table");
    Out check = {.bytes = s->work, .cap = SCRIPT_STATE_CAP, .root = "new_state()"};
    write_table(L, &check, defaults);
    const Key *keys = sorted_keys(L, defaults, &count);
    assert(keys && "write_table has seen them all");
    if (s->state != LUA_NOREF) {
        load->merged = true;
        add_new_fields(L, defaults, keys, count);
        lua_rawgeti(L, LUA_REGISTRYINDEX, s->state);
        Out out = {.bytes = s->work, .cap = SCRIPT_STATE_CAP, .root = "state"};
        write_all(L, &out, -1);
        load->commit_bytes = out.count;
        lua_pop(L, 1);
    }
    lua_createtable(L, 0, (int)count);
    for (uint32_t i = 0; i < count; i++) {
        push_key(L, &keys[i]);
        lua_pushboolean(L, 1);
        lua_rawset(L, -3);
    }
    load->fields = luaL_ref(L, LUA_REGISTRYINDEX);
    lua_settop(L, game);
    load->game = luaL_ref(L, LUA_REGISTRYINDEX);
    return 0;
}

bool script_load(Script *s, const ScriptFile *files, uint32_t count, DocSet *docs) {
    if (s->state != LUA_NOREF && s->dirty && !script_commit(s)) return false;   // a failed load returns to here
    Load load = {.files = files, .count = count, .game = LUA_NOREF, .results = LUA_NOREF, .chunks = LUA_NOREF, .fields = LUA_NOREF};
    uint64_t random = s->random.state;   // new_state() may use it, and a reload may not change it
    s->load = &load;
    bool ok = guarded(s, p_load, &load);
    s->load = NULL;
    s->random.state = random;
    drop_ref(s->L, &load.chunks);
    if (!ok) {
        drop_ref(s->L, &load.game);
        drop_ref(s->L, &load.results);
        drop_ref(s->L, &load.fields);
        if (load.merged) script_rollback(s);
        return false;
    }
    drop_ref(s->L, &s->game);
    drop_ref(s->L, &s->results);
    drop_ref(s->L, &s->fields);
    s->game = load.game;
    s->results = load.results;
    s->fields = load.fields;
    if (load.merged) work_is_commit(s, load.commit_bytes);
    if (docs) docs_copy(docs, &s->docs);
    return true;
}

// ---- running the game ----
static void push_callback(lua_State *L, const char *name) {   // pushes the function and the state
    Script *s = self(L);
    if (s->game == LUA_NOREF) luaL_error(L, "no script is loaded");
    if (s->state == LUA_NOREF) luaL_error(L, "no game has been started");
    s->callback = name;
    s->heap.limit = s->heap.bytes - HEAP_RESERVE;
    lua_rawgeti(L, LUA_REGISTRYINDEX, s->game);
    lua_getfield(L, -1, name);
    lua_remove(L, -2);
    lua_rawgeti(L, LUA_REGISTRYINDEX, s->state);
}

static int p_start(lua_State *L) {
    Script *s = self(L);
    if (s->game == LUA_NOREF) return luaL_error(L, "no script is loaded");
    s->callback = "new_state";
    s->where = IN_NEW_STATE;
    lua_rawgeti(L, LUA_REGISTRYINDEX, s->game);
    lua_getfield(L, -1, "new_state");
    lua_call(L, 0, 1);
    if (!lua_istable(L, -1)) return luaL_error(L, "main.lua: new_state must return a table");
    int state = luaL_ref(L, LUA_REGISTRYINDEX);
    drop_ref(L, &s->state);
    s->state = state;
    s->where = IN_RULES;
    push_callback(L, "on_start");
    lua_call(L, 1, 0);
    return 0;
}

bool script_start(Script *s) {
    s->dirty = true;
    return guarded(s, p_start, NULL) && script_commit(s);
}

static void set_number(lua_State *L, const char *key, lua_Integer n) {
    lua_pushinteger(L, n);
    lua_setfield(L, -2, key);
}

static int p_tick(lua_State *L) {
    const ScriptInput *in = lua_touserdata(L, 1);
    push_callback(L, "on_tick");
    lua_createtable(L, 0, 3);
    set_number(L, "x", in->x);
    set_number(L, "y", in->y);
    lua_pushboolean(L, in->pressed);
    lua_setfield(L, -2, "pressed");
    self(L)->where = IN_RULES;
    lua_call(L, 2, 0);
    return 0;
}

bool script_tick(Script *s, const ScriptInput *in) {
    ScriptInput copy = *in;
    s->dirty = true;
    return guarded(s, p_tick, &copy);
}

static int p_stamp(lua_State *L) {
    const ScriptStamp *stamp = lua_touserdata(L, 1);
    push_callback(L, "on_stamp");
    lua_createtable(L, 0, 7);
    lua_pushstring(L, stamp->art);
    lua_setfield(L, -2, "art");
    set_number(L, "paper", stamp->paper);
    lua_pushstring(L, stamp->doc);
    lua_setfield(L, -2, "doc");
    if (stamp->region) {
        lua_pushstring(L, stamp->region);
        lua_setfield(L, -2, "region");
        set_number(L, "value", stamp->value);
    }
    set_number(L, "x", stamp->x);
    set_number(L, "y", stamp->y);
    self(L)->where = IN_RULES;
    lua_call(L, 2, 0);
    return 0;
}

bool script_stamp(Script *s, const ScriptStamp *stamp) {
    assert(stamp->art && stamp->doc);
    ScriptStamp copy = *stamp;
    s->dirty = true;
    return guarded(s, p_stamp, &copy);
}

static int p_draw(lua_State *L) {
    push_callback(L, "on_draw");
    self(L)->where = IN_DRAW;
    lua_call(L, 1, 0);
    return 0;
}

bool script_draw(Script *s) {
    const uint8_t *before = s->commit;
    size_t bytes = s->commit_bytes;
    if (s->dirty || bytes == 0) {
        if (!write_live(s, s->work, SCRIPT_STATE_CAP, &bytes)) return false;
        before = s->work;
    }
    Out same = {.bytes = (uint8_t *)before, .cap = bytes, .compare = true, .root = "state"};
    if (guarded(s, p_draw, NULL) && guarded(s, p_write, &same)) {
        if (same.count == bytes) return true;
        set_error(s, "state was changed by on_draw: change it in on_tick");
    }
    replace_state(s, before, bytes);
    return false;
}
