// Lua 5.5 host for QGE: fixed memory, no hidden randomness, live reload, saves at any tick.
// Build Lua from onelua.c with -DMAKE_LIB and -Dl_randomizePivot(L)=0 (table.sort uses the clock otherwise).
#include "qge_script.h"
#include "lua.h"
#include "lauxlib.h"
#include "lualib.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

enum { STATE_CAP = 256 * 1024, MAX_DEPTH = 32, MAX_KEYS = 65536, STEP_LIMIT = 2000000, STEP_CHUNK = 10000 };
#define LUA_SEED 0x51474531u          // fixed, so table layout never depends on the clock

typedef struct { bool is_str; lua_Integer i; const char *s; size_t n; } Key;
typedef struct Free { struct Free *next; } Free;
struct Script {
    uint8_t *pos, *end; Free *bins[40];                   // allocator
    lua_State *L; int game, state;                        // registry references
    uint64_t rng; long steps;
    uint8_t *undo; size_t undo_len;
    Key *keys; int key_top;
    uint32_t draw_calls;
    char err[512];
};

// ---------- memory: 16-byte classes up to 512 bytes, then powers of two. Never calls malloc. ----------
static int bin_of(size_t n, size_t *size) {
    if (n <= 512) { int b = (int)((n + 15) / 16); *size = (size_t)b * 16; return b - 1; }
    int b = 32; size_t c = 1024; while (c < n) { if (++b >= 40) { *size = 0; return -1; } c <<= 1; } *size = c; return b;
}
static void *lua_mem(void *ud, void *p, size_t old, size_t n) {
    Script *s = ud; size_t so = 0, sn = 0; int bo = p ? bin_of(old, &so) : -1;
    if (n == 0) { if (p) { ((Free *)p)->next = s->bins[bo]; s->bins[bo] = p; } return NULL; }
    int bn = bin_of(n, &sn); if (bn < 0) return NULL;     // a single block may not pass 128 KiB
    if (p && bn == bo) return p;
    void *q = s->bins[bn];
    if (q) s->bins[bn] = s->bins[bn]->next;
    else { if ((size_t)(s->end - s->pos) < sn) return NULL; q = s->pos; s->pos += sn; }
    if (p) { memcpy(q, p, old < n ? old : n); ((Free *)p)->next = s->bins[bo]; s->bins[bo] = p; }
    return q;
}
static Script *self(lua_State *L) { return *(Script **)lua_getextraspace(L); }

// ---------- what scripts can call ----------
static uint32_t rng_next(uint64_t *st) {                  // PCG32
    uint64_t o = *st; *st = o * 6364136223846793005ull + 1442695040888963407ull;
    uint32_t x = (uint32_t)(((o >> 18) ^ o) >> 27), r = (uint32_t)(o >> 59); return x >> r | x << ((32 - r) & 31);
}
static int api_random(lua_State *L) {                     // qge.random(n) -> 1..n
    lua_Integer n = luaL_checkinteger(L, 1); luaL_argcheck(L, n >= 1 && n <= 0x7FFFFFFF, 1, "1 to 2^31-1 expected");
    uint32_t b = (uint32_t)n, min = (0u - b) % b, r; do r = rng_next(&self(L)->rng); while (r < min);
    lua_pushinteger(L, (lua_Integer)(r % b) + 1); return 1;
}
static int api_paper(lua_State *L) { for (int i = 1; i <= 3; i++) luaL_checknumber(L, i); self(L)->draw_calls++; return 0; }
static int api_text(lua_State *L) { luaL_checkstring(L, 1); self(L)->draw_calls++; return 0; }
static int api_log(lua_State *L) { fprintf(stderr, "[lua] %s\n", luaL_checkstring(L, 1)); return 0; }

static void plain(lua_State *L, int i) {
    int t = lua_type(L, i);
    if (t != LUA_TNIL && t != LUA_TBOOLEAN && t != LUA_TNUMBER && t != LUA_TSTRING)
        luaL_error(L, "cannot turn a %s into text: its address differs on every run", luaL_typename(L, i));
}
static int safe_tostring(lua_State *L) { luaL_checkany(L, 1); plain(L, 1); luaL_tolstring(L, 1, NULL); return 1; }
static int safe_format(lua_State *L) {                    // upvalue 1 = the original string.format
    for (int i = 1, n = lua_gettop(L); i <= n; i++) plain(L, i);
    lua_pushvalue(L, lua_upvalueindex(1)); lua_insert(L, 1); lua_call(L, lua_gettop(L) - 1, LUA_MULTRET); return lua_gettop(L);
}
static int safe_pcall(lua_State *L) {                     // like pcall, but cannot swallow the endless-loop error
    luaL_checkany(L, 1); int rc = lua_pcall(L, lua_gettop(L) - 1, LUA_MULTRET, 0);
    if (rc != LUA_OK && self(L)->steps > STEP_LIMIT) return lua_error(L);
    lua_pushboolean(L, rc == LUA_OK); lua_insert(L, 1); return lua_gettop(L);
}
static int read_only(lua_State *L) { return luaL_error(L, "engine tables are read only: keep your data in state"); }
static int key_cmp(const void *a, const void *b) {
    const Key *x = a, *y = b; if (x->is_str != y->is_str) return x->is_str - y->is_str;
    if (!x->is_str) return (x->i > y->i) - (x->i < y->i);
    int c = memcmp(x->s, y->s, x->n < y->n ? x->n : y->n); return c ? c : (x->n > y->n) - (x->n < y->n);
}
static int sorted_keys(lua_State *L, int t, const char *what) { // pushes keys on s->keys, returns the count
    Script *s = self(L); int first = s->key_top; t = lua_absindex(L, t); lua_pushnil(L);
    while (lua_next(L, t)) {
        lua_pop(L, 1); Key k = { 0 };
        if (lua_isinteger(L, -1)) k.i = lua_tointeger(L, -1);
        else if (lua_type(L, -1) == LUA_TSTRING) { k.is_str = true; k.s = lua_tolstring(L, -1, &k.n); }
        else luaL_error(L, "%s: table keys must be whole numbers or strings, got a %s", what, luaL_typename(L, -1));
        if (s->key_top == MAX_KEYS) luaL_error(L, "%s: too many keys", what);
        s->keys[s->key_top++] = k;
    }
    qsort(s->keys + first, (size_t)(s->key_top - first), sizeof(Key), key_cmp); return s->key_top - first;
}
static void push_key(lua_State *L, const Key *k) { if (k->is_str) lua_pushlstring(L, k->s, k->n); else lua_pushinteger(L, k->i); }
static int pairs_step(lua_State *L) {                     // upvalues: table, key list, position
    lua_Integer i = lua_tointeger(L, lua_upvalueindex(3));
    for (;;) {
        i++; if (lua_rawgeti(L, lua_upvalueindex(2), i) == LUA_TNIL) return 1;
        lua_pushvalue(L, -1);
        if (lua_rawget(L, lua_upvalueindex(1)) != LUA_TNIL) { lua_pushinteger(L, i); lua_replace(L, lua_upvalueindex(3)); return 2; }
        lua_pop(L, 2);                                    // removed during the loop
    }
}
static int safe_pairs(lua_State *L) {                     // same as pairs, always in sorted key order
    Script *s = self(L); luaL_checktype(L, 1, LUA_TTABLE); int first = s->key_top, n = sorted_keys(L, 1, "pairs");
    lua_pushvalue(L, 1); lua_createtable(L, n, 0);
    for (int i = 0; i < n; i++) { push_key(L, &s->keys[first + i]); lua_rawseti(L, -2, i + 1); }
    s->key_top = first; lua_pushinteger(L, 0); lua_pushcclosure(L, pairs_step, 3); return 1;
}

// ---------- state <-> bytes. Sorted keys, so equal states always give equal bytes. ----------
typedef struct { uint8_t *p; size_t n, cap; } Out;
static void put(lua_State *L, Out *o, const void *d, size_t n) {
    if (o->cap - o->n < n) luaL_error(L, "state is larger than %d KiB", STATE_CAP / 1024);
    memcpy(o->p + o->n, d, n); o->n += n;
}
static void write_value(lua_State *L, Out *o, int v, int seen, int depth, const char *at) {
    Script *s = self(L); v = lua_absindex(L, v); luaL_checkstack(L, 8, "state");
    switch (lua_type(L, v)) {
    case LUA_TBOOLEAN: put(L, o, lua_toboolean(L, v) ? "t" : "f", 1); return;
    case LUA_TNUMBER: {
        if (!lua_isinteger(L, v)) luaL_error(L, "state.%s is not a whole number: use // or math.floor", at);
        int64_t i = lua_tointeger(L, v); put(L, o, "i", 1); put(L, o, &i, 8); return; }
    case LUA_TSTRING: { size_t n; const char *p = lua_tolstring(L, v, &n); uint32_t n32 = (uint32_t)n; put(L, o, "s", 1); put(L, o, &n32, 4); put(L, o, p, n); return; }
    case LUA_TTABLE: {
        if (depth >= MAX_DEPTH) luaL_error(L, "state.%s is nested too deeply", at);
        lua_pushvalue(L, v); if (lua_rawget(L, seen) != LUA_TNIL) luaL_error(L, "state.%s: the same table is stored twice", at);
        lua_pop(L, 1); lua_pushvalue(L, v); lua_pushboolean(L, 1); lua_rawset(L, seen);
        int first = s->key_top, n = sorted_keys(L, v, "state"); uint32_t n32 = (uint32_t)n; put(L, o, "{", 1); put(L, o, &n32, 4);
        for (int i = 0; i < n; i++) {
            Key k = s->keys[first + i]; char name[64];
            if (k.is_str) snprintf(name, sizeof name, "%.60s", k.s); else snprintf(name, sizeof name, "[%lld]", (long long)k.i);
            push_key(L, &k); write_value(L, o, -1, seen, depth + 1, name); lua_rawget(L, v); write_value(L, o, -1, seen, depth + 1, name); lua_pop(L, 1);
        }
        s->key_top = first; return; }
    default: luaL_error(L, "state.%s is a %s: only whole numbers, strings, booleans and tables can be saved", at, luaL_typename(L, v));
    }
}
typedef struct { const uint8_t *p, *e; } In;
static bool take(In *in, void *d, size_t n) { if ((size_t)(in->e - in->p) < n) return false; memcpy(d, in->p, n); in->p += n; return true; }
static bool read_value(lua_State *L, In *in, int depth) { // pushes one value, or returns false
    char t; if (depth > MAX_DEPTH || !take(in, &t, 1) || !lua_checkstack(L, 8)) return false;
    if (t == 't' || t == 'f') { lua_pushboolean(L, t == 't'); return true; }
    if (t == 'i') { int64_t i; if (!take(in, &i, 8)) return false; lua_pushinteger(L, i); return true; }
    if (t == 's') { uint32_t n; if (!take(in, &n, 4) || (size_t)(in->e - in->p) < n) return false; lua_pushlstring(L, (const char *)in->p, n); in->p += n; return true; }
    if (t != '{') return false;
    uint32_t n; if (!take(in, &n, 4) || n > (size_t)(in->e - in->p) / 3) return false;
    lua_newtable(L);
    for (uint32_t i = 0; i < n; i++) {
        if (!read_value(L, in, depth + 1)) return false;
        if (lua_type(L, -1) != LUA_TSTRING && !lua_isinteger(L, -1)) return false;
        if (!read_value(L, in, depth + 1)) return false;
        lua_rawset(L, -3);
    }
    return true;
}

// ---------- protected entry points ----------
static void on_steps(lua_State *L, lua_Debug *d) { (void)d; if ((self(L)->steps += STEP_CHUNK) > STEP_LIMIT) luaL_error(L, "script ran too long: is there an endless loop?"); }
static int on_error(lua_State *L) { const char *m = lua_tostring(L, 1); luaL_traceback(L, L, m ? m : "error without a message", 1); return 1; }
typedef struct { lua_CFunction fn; void *arg; } Call;
static bool guarded(Script *s, lua_CFunction fn, void *arg) {
    lua_State *L = s->L; int top = lua_gettop(L); s->steps = 0; s->key_top = 0;
    lua_pushcfunction(L, on_error); lua_pushcfunction(L, fn); lua_pushlightuserdata(L, arg);
    int rc = lua_pcall(L, 1, 0, top + 1);
    if (rc != LUA_OK) { const char *m = lua_tostring(L, -1); snprintf(s->err, sizeof s->err, "%s", rc == LUA_ERRMEM ? "script ran out of memory" : m ? m : "?"); }
    else s->err[0] = 0;
    lua_settop(L, top); return rc == LUA_OK;
}
static int p_setup(lua_State *L) {
    static const luaL_Reg libs[] = { { "_G", luaopen_base }, { "string", luaopen_string }, { "table", luaopen_table }, { "math", luaopen_math }, { "utf8", luaopen_utf8 } };
    for (size_t i = 0; i < sizeof libs / sizeof *libs; i++) { luaL_requiref(L, libs[i].name, libs[i].func, 1); lua_pop(L, 1); }
    static const char *const gone[] = { "load", "loadfile", "dofile", "next", "collectgarbage", "print", "warn", "rawequal", "rawlen", "rawget", "rawset", "getmetatable", "setmetatable", "xpcall", "_G" };
    for (size_t i = 0; i < sizeof gone / sizeof *gone; i++) { lua_pushnil(L); lua_setglobal(L, gone[i]); }
    lua_getglobal(L, "math");                             // libm results differ between platforms
    static const char *const nomath[] = { "random", "randomseed", "sin", "cos", "tan", "asin", "acos", "atan", "exp", "log" };
    for (size_t i = 0; i < sizeof nomath / sizeof *nomath; i++) { lua_pushnil(L); lua_setfield(L, -2, nomath[i]); }
    lua_getglobal(L, "string"); lua_pushnil(L); lua_setfield(L, -2, "dump");
    lua_getfield(L, -1, "format"); lua_pushcclosure(L, safe_format, 1); lua_setfield(L, -2, "format");
    lua_register(L, "pairs", safe_pairs); lua_register(L, "tostring", safe_tostring); lua_register(L, "pcall", safe_pcall);
    static const luaL_Reg api[] = { { "random", api_random }, { "draw_paper", api_paper }, { "draw_text", api_text }, { "log", api_log }, { NULL, NULL } };
    luaL_newlib(L, api); lua_setglobal(L, "qge");
    static const char *const lock[] = { "qge", "string", "table", "math", "utf8" };   // empty proxies: reads pass, writes fail
    for (size_t i = 0; i < sizeof lock / sizeof *lock; i++) {
        lua_newtable(L); lua_newtable(L); lua_getglobal(L, lock[i]); lua_setfield(L, -2, "__index");
        lua_pushcfunction(L, read_only); lua_setfield(L, -2, "__newindex"); lua_setmetatable(L, -2); lua_setglobal(L, lock[i]);
    }
    return 0;
}
Script *script_create(void *memory, size_t bytes, uint64_t seed) {
    Script *s = memory; size_t head = (sizeof *s + 63) & ~(size_t)63, keys = MAX_KEYS * sizeof(Key);
    if (bytes < head + STATE_CAP + keys + 512 * 1024) return NULL;
    memset(s, 0, sizeof *s); uint8_t *p = (uint8_t *)memory + head;
    s->keys = (Key *)p; p += keys; s->undo = p; p += STATE_CAP; s->pos = p; s->end = (uint8_t *)memory + bytes;
    s->rng = seed * 2 + 1; rng_next(&s->rng); s->game = s->state = LUA_NOREF;
    s->L = lua_newstate(lua_mem, s, LUA_SEED); if (!s->L) return NULL;
    *(Script **)lua_getextraspace(s->L) = s;
    if (!guarded(s, p_setup, NULL)) { lua_close(s->L); return NULL; }
    lua_gc(s->L, LUA_GCINC); lua_sethook(s->L, on_steps, LUA_MASKCOUNT, STEP_CHUNK); return s;
}
void script_destroy(Script *s) { lua_close(s->L); }
const char *script_error(const Script *s) { return s->err; }

typedef struct { const char *text, *name; size_t len; int part; } Src;
// Declaring every allowed global makes any other name a load error, so typos never reach the running game.
static const char PRELUDE[] = "global<const> qge,pairs,ipairs,tostring,tonumber,type,error,assert,pcall,select,string,table,math,utf8;";
static const char *reader(lua_State *L, void *ud, size_t *n) { (void)L; Src *s = ud; if (s->part == 0) { s->part = 1; *n = sizeof PRELUDE - 1; return PRELUDE; } if (s->part == 1) { s->part = 2; *n = s->len; return s->text; } return NULL; }
static int p_load(lua_State *L) {
    Src *src = lua_touserdata(L, 1); Script *s = self(L);
    for (size_t i = 0; i + 4 <= src->len; i++) if (!memcmp(src->text + i, "_ENV", 4)) return luaL_error(L, "%s: _ENV is not allowed", src->name + 1);
    if (lua_load(L, reader, src, src->name, "t") != LUA_OK) return lua_error(L);
    lua_call(L, 0, 1); if (!lua_istable(L, -1)) return luaL_error(L, "%s must return a table", src->name + 1);
    static const char *const need[] = { "new_state", "on_start", "on_tick", "on_draw" };
    for (int i = 0; i < 4; i++) { if (lua_getfield(L, -1, need[i]) != LUA_TFUNCTION) return luaL_error(L, "%s: function %s is missing", src->name + 1, need[i]); lua_pop(L, 1); }
    if (s->state != LUA_NOREF) {                          // fields that are new in this version get their defaults
        lua_getfield(L, -1, "new_state"); lua_call(L, 0, 1); luaL_checktype(L, -1, LUA_TTABLE); lua_rawgeti(L, LUA_REGISTRYINDEX, s->state);
        int d = lua_absindex(L, -2), st = lua_absindex(L, -1), first = s->key_top, n = sorted_keys(L, d, "new_state");
        for (int i = 0; i < n; i++) { Key k = s->keys[first + i]; push_key(L, &k); if (lua_rawget(L, st) == LUA_TNIL) { push_key(L, &k); push_key(L, &k); lua_rawget(L, d); lua_rawset(L, st); } lua_pop(L, 1); }
        s->key_top = first; lua_pop(L, 2);
    }
    int old = s->game; s->game = luaL_ref(L, LUA_REGISTRYINDEX); luaL_unref(L, LUA_REGISTRYINDEX, old); return 0;
}
bool script_load(Script *s, const char *text, size_t len, const char *name) {
    char at[80]; snprintf(at, sizeof at, "@%s", name); Src src = { text, at, len, 0 }; return guarded(s, p_load, &src);
}
static int p_save(lua_State *L) { Out *o = lua_touserdata(L, 1); Script *s = self(L); put(L, o, &s->rng, 8); lua_rawgeti(L, LUA_REGISTRYINDEX, s->state); lua_newtable(L); write_value(L, o, -2, lua_absindex(L, -1), 0, "*"); return 0; }
size_t script_save(Script *s, void *dst, size_t cap) { Out o = { dst, 0, cap }; return s->state != LUA_NOREF && guarded(s, p_save, &o) ? o.n : 0; }
static int p_restore(lua_State *L) {
    In *in = lua_touserdata(L, 1); Script *s = self(L); uint64_t rng;
    if (!take(in, &rng, 8) || !read_value(L, in, 0) || !lua_istable(L, -1) || in->p != in->e) return luaL_error(L, "save data is damaged");
    int old = s->state; s->state = luaL_ref(L, LUA_REGISTRYINDEX); luaL_unref(L, LUA_REGISTRYINDEX, old); s->rng = rng; return 0;
}
bool script_restore(Script *s, const void *src, size_t len) { In in = { src, (const uint8_t *)src + len }; return guarded(s, p_restore, &in); }
static uint64_t fnv(const uint8_t *p, size_t n) { uint64_t h = 14695981039346656037ull; while (n--) h = (h ^ *p++) * 1099511628211ull; return h; }
static bool snapshot(Script *s) { return (s->undo_len = script_save(s, s->undo, STATE_CAP)) != 0; }
uint64_t script_hash(Script *s) { return snapshot(s) ? fnv(s->undo, s->undo_len) : 0; }

static int p_start(lua_State *L) {
    Script *s = self(L); if (s->game == LUA_NOREF) return luaL_error(L, "no script loaded"); lua_rawgeti(L, LUA_REGISTRYINDEX, s->game);
    lua_getfield(L, -1, "new_state"); lua_call(L, 0, 1); luaL_checktype(L, -1, LUA_TTABLE);
    int old = s->state; lua_pushvalue(L, -1); s->state = luaL_ref(L, LUA_REGISTRYINDEX); luaL_unref(L, LUA_REGISTRYINDEX, old);
    lua_getfield(L, -2, "on_start"); lua_pushvalue(L, -2); lua_call(L, 1, 0); return 0;
}
bool script_start(Script *s) { return guarded(s, p_start, NULL) && snapshot(s); }
static int p_tick(lua_State *L) {
    const ScriptInput *in = lua_touserdata(L, 1); Script *s = self(L);
    lua_rawgeti(L, LUA_REGISTRYINDEX, s->game); lua_getfield(L, -1, "on_tick"); lua_rawgeti(L, LUA_REGISTRYINDEX, s->state);
    lua_createtable(L, 0, 3); lua_pushinteger(L, in->cursor_x); lua_setfield(L, -2, "x"); lua_pushinteger(L, in->cursor_y); lua_setfield(L, -2, "y"); lua_pushboolean(L, in->pressed); lua_setfield(L, -2, "pressed");
    lua_call(L, 2, 0); return 0;
}
bool script_tick(Script *s, const ScriptInput *in) {
    // s->undo already holds the state after the last good tick, so a failed tick costs one restore.
    if (guarded(s, p_tick, (void *)in)) { size_t good = s->undo_len; static uint8_t next[STATE_CAP]; size_t n = script_save(s, next, STATE_CAP); if (n) { memcpy(s->undo, next, n); s->undo_len = n; return true; } s->undo_len = good; }
    char why[sizeof s->err]; memcpy(why, s->err, sizeof why); script_restore(s, s->undo, s->undo_len); memcpy(s->err, why, sizeof why); return false;
}
static int p_draw(lua_State *L) { Script *s = self(L); lua_rawgeti(L, LUA_REGISTRYINDEX, s->game); lua_getfield(L, -1, "on_draw"); lua_rawgeti(L, LUA_REGISTRYINDEX, s->state); lua_call(L, 1, 0); return 0; }
bool script_draw(Script *s) {
    uint64_t rng = s->rng; s->draw_calls = 0; if (!guarded(s, p_draw, NULL)) return false;
#ifndef NDEBUG
    static uint8_t now[STATE_CAP]; size_t n = script_save(s, now, STATE_CAP);
    if (rng != s->rng || n != s->undo_len || memcmp(now, s->undo, n)) { script_restore(s, s->undo, s->undo_len); snprintf(s->err, sizeof s->err, "on_draw changed the state: change it in on_tick"); return false; }
#else
    (void)rng;
#endif
    return true;
}
