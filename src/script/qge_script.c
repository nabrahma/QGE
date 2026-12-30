// Lua 5.5 host: fixed memory, no hidden randomness, live reload, saves at any tick.
// Lua is built from onelua.c with -DMAKE_LIB and -Dl_randomizePivot(L)=0; table.sort uses the clock otherwise.
#include "script/script_private.h"
#include "lualib.h"
#include <assert.h>
#include <limits.h>
#include <math.h>
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

enum {
    STATE_DEPTH = 32,                 // tables inside tables in the state
    STATE_TABLES = 32768,             // of the state and of the own fields: the list of those that were written is a table, too, and a larger one is larger than HEAP_BLOCK_MAX
    MAX_KEYS = 65536,                 // in all tables that are being sorted at one moment
    STEP_LIMIT = 2000000,             // Lua instructions per call from C
    STEP_CHUNK = 10000,
    HEAP_RESERVE = 3 * 1024 * 1024,   // rules may not use the last part, so undoing and reloading always have room
    TRACE_LINES = 6,
};
#define LUA_SEED 0x51474531u          // fixed, so the layout of tables never depends on the clock
#define RANDOM_STREAM 721347520444481703ull   // PCG32's usual one, which the reference kit uses too

static void on_steps(lua_State *L, lua_Debug *activation);

// Filling and copying large blocks takes time as well: `text .. "x"` is one instruction, however long the text is. No error may
// leave this function, so when the limit is reached the hook comes with the very next instruction.
static void *lua_memory(void *user, void *p, size_t old, size_t bytes) {
    Script *s = user;
    if (bytes >= 1024 && (s->steps += (int64_t)(bytes / 64)) > STEP_LIMIT && s->L && !s->hurried) {
        s->hurried = true;
        lua_sethook(s->L, on_steps, LUA_MASKCOUNT, 1);
    }
    return heap_realloc(&s->heap, p, old, bytes);
}
static void steps_begin(Script *s) {
    s->steps = 0;
    if (s->hurried) lua_sethook(s->L, on_steps, LUA_MASKCOUNT, STEP_CHUNK);
    s->hurried = false;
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

// ---- functions for scripts ----
void push_api(lua_State *L, const ApiFunction *f, const char *prefix, lua_CFunction call) {
    lua_pushlightuserdata(L, (void *)(uintptr_t)f);
    lua_pushfstring(L, "%s%s", prefix, f->name);
    lua_pushcclosure(L, call, 2);
}
const ApiFunction *running_api(lua_State *L) { return lua_touserdata(L, lua_upvalueindex(1)); }
const char *running(lua_State *L) { return lua_tostring(L, lua_upvalueindex(2)); }

void check_call(lua_State *L, int given) {
    const ApiFunction *f = running_api(L);
    const Script *s = self(L);
    const char *name = running(L);
    if (!(f->where & s->where)) {
        if ((f->where & IN_ALL) == IN_DRAW) luaL_error(L, "%s works only in on_draw", name);
        if (s->where == IN_DRAW) luaL_error(L, "%s is not allowed in on_draw, which may only draw", name);
        if (f->where & IN_DRAW) luaL_error(L, "%s works only while the game runs", name);
        luaL_error(L, "%s works only in on_start, on_tick, on_stamp, on_click and on_drop", name);
    }
    if (f->where & IN_ROOM && !s->kinds.has_room) luaL_error(L, "%s: this game has no room. Give main.lua a `scene` or `kinds`", name);
    if (given >= f->min && given <= f->max) return;
    if (f->min == f->max) luaL_error(L, "%s takes %d argument%s, got %d", name, f->min, f->min == 1 ? "" : "s", given);
    luaL_error(L, "%s takes %d %s %d arguments, got %d", name, f->min, f->max == f->min + 1 ? "or" : "to", f->max, given);
}

int bad_argument(lua_State *L, const char *argument, const char *what) {
    return luaL_error(L, "%s: %s %s", running(L), argument, what);
}

const char *type_name(lua_State *L, int i) {
    if (!lua_islightuserdata(L, i)) return luaL_typename(L, i);
    return lua_touserdata(L, i) ? "thing" : "room";
}

int32_t whole(lua_State *L, int i, const char *argument, int64_t min, int64_t max) {
    if (!lua_isinteger(L, i)) {   // 10 / 2 is 5.0. Taking it would hide a mistake until the day the result is 5.5.
        if (lua_type(L, i) != LUA_TNUMBER) return bad_argument(L, argument, lua_pushfstring(L, "must be a whole number, got a %s", type_name(L, i)));
        return bad_argument(L, argument, lua_pushfstring(L, "must be a whole number, got %f: use math.floor", lua_tonumber(L, i)));
    }
    lua_Integer n = lua_tointeger(L, i);
    if (n < min || n > max) return bad_argument(L, argument, lua_pushfstring(L, "must be from %I to %I, got %I", (LUAI_UACINT)min, (LUAI_UACINT)max, (LUAI_UACINT)n));
    return (int32_t)(uint32_t)(uint64_t)n;   // colours use all 32 bits
}

double number(lua_State *L, int i, const char *argument, double min, double max) {
    if (lua_type(L, i) != LUA_TNUMBER) return bad_argument(L, argument, lua_pushfstring(L, "must be a number, got a %s", type_name(L, i)));
    const double n = lua_tonumber(L, i);
    if (!(n >= min && n <= max)) {                                 // also not a number
        char what[96];
        snprintf(what, sizeof what, "must be from %.9g to %.9g, got %.9g", min, max, n);
        return bad_argument(L, argument, what);
    }
    return n;
}

// A counter that turns something may run for years. Below a million degrees an angle stays as it was given, so that every game goes on
// as it was recorded; beyond it the whole circles go first. Both ways to take them away are exact, on every machine.
static const double ROUND_LIMIT = 1e6;
float degrees(lua_State *L, int i, const char *argument) {
    if (lua_type(L, i) != LUA_TNUMBER) return (float)number(L, i, argument, 0, 0);     // says what is wrong
    const double n = lua_tonumber(L, i);
    if (!isfinite(n)) return (float)bad_argument(L, argument, lua_pushfstring(L, "must be a finite number, got %f: something was divided by 0", n));
    if ((float)n > (float)-ROUND_LIMIT && (float)n < (float)ROUND_LIMIT) return (float)n;                  // as world_direction asks: a million itself is too much for it
    return lua_isinteger(L, i) ? (float)(lua_tointeger(L, i) % 360) : (float)fmod(n, 360);
}

static int32_t coordinate(lua_State *L, int i, const char *argument) { return whole(L, i, argument, -SCRIPT_COORD_MAX, SCRIPT_COORD_MAX); }
static int32_t whole_degrees(lua_State *L, int i, const char *argument) {
    return lua_isinteger(L, i) ? (int32_t)(lua_tointeger(L, i) % 360) : whole(L, i, argument, 0, 0);
}
static uint32_t colour(lua_State *L, int i) { return (uint32_t)whole(L, i, "color", 0, UINT32_MAX); }

// Numbers count as text, as everywhere in Lua.
const char *text_argument(lua_State *L, int i, const char *argument, size_t limit) {
    size_t bytes;
    if (!lua_isstring(L, i)) { bad_argument(L, argument, lua_pushfstring(L, "must be a text, got a %s", type_name(L, i))); return NULL; }
    const char *text = lua_tolstring(L, i, &bytes);
    if (bytes > limit) bad_argument(L, argument, lua_pushfstring(L, "is %I bytes long, the limit is %I", (LUAI_UACINT)bytes, (LUAI_UACINT)limit));
    if (memchr(text, 0, bytes)) bad_argument(L, argument, "holds a zero byte");
    if (!utf8_valid(text, bytes)) bad_argument(L, argument, "is not valid UTF-8: save the file as UTF-8, and cut texts with utf8.offset");
    return text;
}

static int refused(lua_State *L) {
    Script *s = self(L);
    const char *why = s->host.why ? s->host.why(s->host.ctx) : NULL;
    return luaL_error(L, "%s: %s", running(L), why && *why ? why : "refused");
}

static int api_add_paper(lua_State *L) {
    const ScriptHost *host = &self(L)->host;
    const char *doc = text_argument(L, 1, "doc", SCRIPT_NAME_MAX);
    int32_t x = coordinate(L, 2, "x"), y = coordinate(L, 3, "y"), angle = lua_isnoneornil(L, 4) ? 0 : whole_degrees(L, 4, "angle");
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

static int api_set_picture(lua_State *L) {
    const ScriptHost *host = &self(L)->host;
    const int32_t id = whole(L, 1, "id", 0, INT32_MAX);
    const char *name = text_argument(L, 2, "name", SCRIPT_NAME_MAX), *picture = lua_isnoneornil(L, 3) ? NULL : text_argument(L, 3, "picture", ASSET_NAME - 1);
    return host->set_picture && host->set_picture(host->ctx, id, name, picture) ? 0 : refused(L);
}

static int api_set_page(lua_State *L) {
    const ScriptHost *host = &self(L)->host;
    const int32_t id = whole(L, 1, "id", 0, INT32_MAX), page = whole(L, 2, "page", 1, INT32_MAX);
    return host->set_page && host->set_page(host->ctx, id, page) ? 0 : refused(L);
}

static int api_hold(lua_State *L) {
    const ScriptHost *host = &self(L)->host;
    const char *name = lua_isnoneornil(L, 1) ? NULL : text_argument(L, 1, "stamp", SCRIPT_NAME_MAX);
    return host->hold_stamp && host->hold_stamp(host->ctx, name) ? 0 : refused(L);
}

static int api_close_lens(lua_State *L) {
    const ScriptHost *host = &self(L)->host;
    if (host->close_lens) host->close_lens(host->ctx);
    return 0;
}

static int api_achieve(lua_State *L) {
    const Script *s = self(L);
    const char *id = text_argument(L, 1, "id", ACHIEVEMENT_ID);
    if (!s->host.achieve || s->host.achieve(s->host.ctx, id)) return 0;
    return luaL_error(L, "qge.achieve: game.achievements has no '%s'. Give main.lua one: game.achievements = { { id = \"%s\", name = \"...\", says = \"...\" } }", id, id);
}

static int api_clear_stamps(lua_State *L) {
    const ScriptHost *host = &self(L)->host;
    const int32_t id = whole(L, 1, "id", 0, INT32_MAX);
    return host->clear_stamps && host->clear_stamps(host->ctx, id) ? 0 : refused(L);
}

static void set_whole(lua_State *L, const char *key, lua_Integer n) {
    lua_pushinteger(L, n);
    lua_setfield(L, -2, key);
}
static void set_id(lua_State *L, const char *key, int32_t id) { if (id) set_whole(L, key, id); }              // 0 is no paper, and that is nil
static void set_words(lua_State *L, const char *key, const char *text) {
    if (!text) return;
    lua_pushstring(L, text);
    lua_setfield(L, -2, key);
}

static int api_paper(lua_State *L) {
    const ScriptHost *host = &self(L)->host;
    ScriptPaper p;
    const int32_t id = whole(L, 1, "id", 0, INT32_MAX);
    if (!host->paper || !host->paper(host->ctx, id, &p)) return 0;
    lua_createtable(L, 0, 10);
    set_words(L, "doc", p.doc);
    set_whole(L, "x", p.x);
    set_whole(L, "y", p.y);
    set_whole(L, "angle", p.angle);
    set_whole(L, "page", p.page);
    lua_pushboolean(L, p.held);
    lua_setfield(L, -2, "held");
    lua_pushboolean(L, p.locked);
    lua_setfield(L, -2, "locked");
    set_words(L, "area", p.area);
    set_id(L, "over", p.over);
    set_id(L, "above", p.above);
    return 1;
}

static int api_papers(lua_State *L) {
    const ScriptHost *host = &self(L)->host;
    const char *doc = lua_isnoneornil(L, 1) ? NULL : text_argument(L, 1, "doc", SCRIPT_NAME_MAX);
    lua_newtable(L);
    int32_t id = 0;
    for (uint32_t n = 0; host->nth_paper && (id = host->nth_paper(host->ctx, doc, n)) > 0; n++) {
        lua_pushinteger(L, id);
        lua_rawseti(L, -2, (lua_Integer)n + 1);
    }
    return id < 0 ? refused(L) : 1;
}

static int api_raise(lua_State *L) {
    const ScriptHost *host = &self(L)->host;
    const int32_t id = whole(L, 1, "id", 0, INT32_MAX);
    return host->raise_paper && host->raise_paper(host->ctx, id) ? 0 : refused(L);
}

static int api_lock(lua_State *L) {
    const ScriptHost *host = &self(L)->host;
    const int32_t id = whole(L, 1, "id", 0, INT32_MAX);
    if (!lua_isnoneornil(L, 2) && !lua_isboolean(L, 2)) return bad_argument(L, "on", lua_pushfstring(L, "must be true or false, got a %s", type_name(L, 2)));
    const bool on = lua_isnoneornil(L, 2) || lua_toboolean(L, 2);
    return host->lock_paper && host->lock_paper(host->ctx, id, on) ? 0 : refused(L);
}

static int api_random(lua_State *L) {
    lua_pushinteger(L, (lua_Integer)pcg32_below(&self(L)->random, (uint32_t)whole(L, 1, "n", 1, INT32_MAX)) + 1);
    return 1;
}

static void look_for_sound(lua_State *L, const char *name) {
    enum { CAP = sizeof ((Script *)0)->sounds_missing / sizeof(uint32_t) };
    Script *s = self(L);
    if (!s->host.has_sound || s->host.has_sound(s->host.ctx, name)) return;
    const uint32_t hash = hash_name(name);
    for (uint32_t i = 0; i < s->sounds_missing_count; i++)
        if (s->sounds_missing[i] == hash) return;
    if (s->sounds_missing_count == CAP) return;
    s->sounds_missing[s->sounds_missing_count++] = hash;
    remark(L, NULL, "there is no sound '%s' in assets/sounds, or it was not cooked yet", name);
}

static int api_play(lua_State *L) {
    const Script *s = self(L);
    const ScriptHost *host = &s->host;
    ScriptPlay p = {.name = text_argument(L, 1, "sound", SCRIPT_NAME_MAX)};
    Options o = options_begin(L, 2, "volume = 0.5");
    p.volume = option_number(&o, "volume", 1, 0, 1);
    p.pitch = option_number(&o, "pitch", 1, 0.5, 2);
    p.vary = option_number(&o, "vary", 0, 0, 1);
    const char *second = second_name(L);                           // z, and y in a side room
    const bool x = option(&o, "x"), z = option(&o, second);
    if (x != z) return luaL_error(L, "%s: x and %s belong together: { x = me.x, %s = me.%s }", running(L), second, second, second);
    if (x && !s->kinds.has_room) return luaL_error(L, "%s: this game has no room, so a sound has no x and z", running(L));
    p.placed = x;
    o.count -= 2;                                                  // asked again, now for the numbers
    p.x = option_number(&o, "x", 0, -WORLD_FAR, WORLD_FAR);
    p.z = option_number(&o, second, 0, -WORLD_FAR, WORLD_FAR);
    if (in_side(L) && p.z != 0) p.z = -p.z;                        // the rules count downwards there
    p.echo = option_number(&o, "echo", x ? 1 : 0, 0, 1);
    options_end(&o);
    look_for_sound(L, p.name);
    if (host->play_with) host->play_with(host->ctx, &p);
    else host->play(host->ctx, p.name);
    return 0;
}

static int api_music(lua_State *L) {
    Script *s = self(L);
    Music next = {.name = ""};
    if (!lua_isnoneornil(L, 1)) {
        const char *name = text_argument(L, 1, "sound", SCRIPT_NAME_MAX);
        if (!name[0]) return bad_argument(L, "sound", "is empty. qge.music() without anything lets the music end");
        memcpy(next.name, name, strlen(name));
    }
    Options o = options_begin(L, 2, "fade = 60");
    const float volume = option_number(&o, "volume", 1, 0, 1);
    const int32_t fade = option(&o, "fade") ? whole(L, -1, "fade", 0, 3600) : MUSIC_FADE;
    options_end(&o);
    if (next.name[0]) {
        next.volume = (uint16_t)(volume * MUSIC_FULL + 0.5f);
        look_for_sound(L, next.name);
    }
    s->music = next;
    s->music_fade = (uint32_t)fade;
    return 0;
}

static int api_log(lua_State *L) {
    const ScriptHost *host = &self(L)->host;
    host->log(host->ctx, text_argument(L, 1, "text", SCRIPT_LINE_MAX));
    return 0;
}

static int32_t alignment(lua_State *L, int i) {
    static const char *const WORDS[] = {"left", "middle", "right"};       // ALIGN_...
    if (lua_isnoneornil(L, i)) return ALIGN_LEFT;
    const char *word = text_argument(L, i, "align", 64);
    for (int32_t k = 0; k < 3; k++)
        if (strcmp(word, WORDS[k]) == 0) return k;
    return bad_argument(L, "align", lua_pushfstring(L, "must be \"left\", \"middle\" or \"right\", got \"%s\"", word));
}

static int api_draw_text(lua_State *L) {
    const ScriptHost *host = &self(L)->host;
    const char *text = text_argument(L, 1, "text", SCRIPT_LINE_MAX);
    int32_t x = coordinate(L, 2, "x"), y = coordinate(L, 3, "y"), size = whole(L, 4, "size", 24, 1024);   // 24 is 16 pixels at 1280x720
    const ScriptText t = {.text = text, .x = x, .y = y, .size = size, .color = lua_isnoneornil(L, 5) ? 0xFFFFFFFFu : colour(L, 5), .align = alignment(L, 6),
                          .width = lua_isnoneornil(L, 7) ? 0 : whole(L, 7, "width", 0, SCRIPT_COORD_MAX), .written = lua_isnoneornil(L, 8) ? 1 : (float)whole(L, 8, "written", 0, 100) / 100};
    if (host->draw_text_with) host->draw_text_with(host->ctx, &t);
    else host->draw_text(host->ctx, text, x, y, size, t.color);
    return 0;
}

static int api_text_size(lua_State *L) {
    const ScriptHost *host = &self(L)->host;
    const ScriptText t = {.text = text_argument(L, 1, "text", SCRIPT_LINE_MAX), .size = whole(L, 2, "size", 24, 1024), .width = lua_isnoneornil(L, 3) ? 0 : whole(L, 3, "width", 0, SCRIPT_COORD_MAX)};
    int32_t out[2] = {0};
    if (host->text_size) host->text_size(host->ctx, &t, out);
    lua_pushinteger(L, out[0]);
    lua_pushinteger(L, out[1]);
    return 2;
}

static int api_view(lua_State *L) {
    const ScriptHost *host = &self(L)->host;
    int32_t out[4] = {0, 0, 1920, 1080};
    if (host->view) host->view(host->ctx, out);
    for (int i = 0; i < 4; i++) lua_pushinteger(L, out[i]);
    return 4;
}

static int api_draw_rect(lua_State *L) {
    const ScriptHost *host = &self(L)->host;
    int32_t x = coordinate(L, 1, "x"), y = coordinate(L, 2, "y");
    int32_t w = whole(L, 3, "w", 0, SCRIPT_COORD_MAX), h = whole(L, 4, "h", 0, SCRIPT_COORD_MAX);
    host->draw_rect(host->ctx, x, y, w, h, colour(L, 5));
    return 0;
}

// How an image is drawn that nobody said more about: w and h may be missing.
static int api_draw_image(lua_State *L) {
    const ScriptHost *host = &self(L)->host;
    ScriptImage image = {.name = text_argument(L, 1, "name", ASSET_NAME - 1), .x = coordinate(L, 2, "x"), .y = coordinate(L, 3, "y")};
    int options = 4;
    if (!lua_istable(L, 4) || lua_gettop(L) > 4) {                 // draw_image("arrow", 100, 100, { turn = 90 })
        if (!lua_isnoneornil(L, 4)) image.w = whole(L, 4, "w", 1, SCRIPT_COORD_MAX);
        if (!lua_isnoneornil(L, 5)) image.h = whole(L, 5, "h", 1, SCRIPT_COORD_MAX);
        options = 6;
    }
    Options o = options_begin(L, options, "frame = 2");
    image.frame = option(&o, "frame") ? whole(L, -1, "frame", 0, 4095) : 0;
    image.columns = option(&o, "columns") ? whole(L, -1, "columns", 1, 64) : 0;
    image.rows = option(&o, "rows") ? whole(L, -1, "rows", 1, 64) : 0;
    if (image.columns || image.rows) image.columns += !image.columns, image.rows += !image.rows;
    image.color = option(&o, "color") ? colour(L, -1) : 0xFFFFFFFFu;
    image.flip = option_yes(&o, "flip", false);
    image.turn = option_degrees(&o, "turn", 0);
    options_end(&o);
    if (host->draw_image) host->draw_image(host->ctx, &image);
    return 0;
}

static const ApiFunction API[] = {   // kit/api/qge.lua is the contract; script_api_matches_contract compares the two
    {"add_paper", api_add_paper, 3, 4, IN_RULES},
    {"slide_paper", api_slide_paper, 4, 4, IN_RULES},
    {"remove_paper", api_remove_paper, 1, 1, IN_RULES},
    {"set_text", api_set_text, 3, 3, IN_RULES},
    {"set_picture", api_set_picture, 2, 3, IN_RULES},
    {"set_page", api_set_page, 2, 2, IN_RULES},
    {"hold", api_hold, 0, 1, IN_RULES},
    {"close_lens", api_close_lens, 0, 0, IN_RULES},
    {"clear_stamps", api_clear_stamps, 1, 1, IN_RULES},
    {"paper", api_paper, 1, 1, IN_RULES | IN_DRAW},
    {"papers", api_papers, 0, 1, IN_RULES | IN_DRAW},
    {"raise", api_raise, 1, 1, IN_RULES},
    {"lock", api_lock, 1, 2, IN_RULES},
    {"random", api_random, 1, 1, IN_RULES | IN_NEW_STATE},
    {"play", api_play, 1, 2, IN_RULES},
    {"music", api_music, 0, 2, IN_RULES},
    {"achieve", api_achieve, 1, 1, IN_RULES},
    {"log", api_log, 1, 1, IN_ALL},
    {"draw_text", api_draw_text, 4, 8, IN_DRAW},
    {"text_size", api_text_size, 2, 3, IN_DRAW},
    {"view", api_view, 0, 0, IN_DRAW},
    {"draw_rect", api_draw_rect, 5, 5, IN_DRAW},
    {"draw_image", api_draw_image, 3, 6, IN_DRAW},
};
enum { API_COUNT = sizeof API / sizeof *API };

const char *script_api_name(uint32_t i) {
    if (i < API_COUNT) return API[i].name;
    return i - API_COUNT < room_api_count() ? ROOM_API[i - API_COUNT].name : NULL;
}

static int api_call(lua_State *L) {
    check_call(L, lua_gettop(L));
    return running_api(L)->fn(L);
}

// ---- standard functions, made repeatable ----
void no_addresses(lua_State *L, int i) {
    int type = lua_type(L, i);        // a thing is a number inside, and says its kind and its id
    if (type != LUA_TNIL && type != LUA_TBOOLEAN && type != LUA_TNUMBER && type != LUA_TSTRING && type != LUA_TLIGHTUSERDATA)
        luaL_error(L, "cannot turn a %s into text: its address differs on every run", luaL_typename(L, i));
}

static int safe_tostring(lua_State *L) {
    luaL_checkany(L, 1);
    no_addresses(L, 1);
    luaL_tolstring(L, 1, NULL);
    return 1;
}

static int safe_type(lua_State *L) {
    luaL_checkany(L, 1);
    lua_pushstring(L, type_name(L, 1));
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
    const uint32_t keys = s->key_count, chain = s->chain_length, leaving = s->leaving_count, coming = s->coming_count;
    const char *callback = s->callback, *callback_kind = s->callback_kind;
    const Blame blame = s->mistakes.blame;
    luaL_checkany(L, 1);
    int status = lua_pcall(L, lua_gettop(L) - 1, LUA_MULTRET, 0);
    if (status != LUA_OK) {
        s->key_count = keys;
        s->chain_length = chain;
        s->leaving_count = leaving;
        while (s->coming_count > coming) drop_thing(L, s->coming[--s->coming_count]);
        if (status == LUA_ERRMEM || s->steps > STEP_LIMIT) return lua_error(L);
        s->callback = callback;
        s->callback_kind = callback_kind;
        s->mistakes.blame = blame;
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
    uint32_t count, room = 0, id = 0;
    if (is_thing(L, 1, &room, &id)) {   // its own fields
        lua_settop(L, 1);
        if (id && (room != self(L)->room_number || world_index(self(L)->room.world, id) == NO_THING)) return luaL_error(L, "pairs: this thing is gone");
        if (!push_own(L, id, false)) lua_newtable(L);
        lua_replace(L, 1);
    }
    luaL_checktype(L, 1, LUA_TTABLE);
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
    size_t      limit;               // where the part that is being written has to end, for the message
    bool        compare;
    const char *root;                // "state", "new_state()" or "imp 17"
    int         seen;                // stack index of a table with every table written so far
    uint32_t    tables;              // so many are in it
    const Kinds *kinds;              // of the version this is written for: has it a room?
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

static const char *changed_by(lua_State *L) { return lua_pushfstring(L, "was changed by %s: change it in on_tick", self(L)->draws); }
static void put(lua_State *L, Out *out, const Path *at, const void *data, size_t bytes) {
    if (out->cap - out->count < bytes) state_error(L, out, at, out->compare ? changed_by(L) : "does not fit into the buffer for the save");
    if (!out->compare && out->count + bytes > out->limit) {
        _Static_assert(SCRIPT_STATE_CAP == 256 * 1024 && SCRIPT_FIELDS_CAP == 512 * 1024, "the messages below name them");
        state_error(L, out, at, out->limit == SCRIPT_STATE_CAP ? "does not fit any more: the state is larger than 256 KiB" :
                                "does not fit any more: the own fields of all things are larger than 512 KiB");
    }
    if (!out->compare) memcpy(out->bytes + out->count, data, bytes);
    else if (memcmp(out->bytes + out->count, data, bytes) != 0) state_error(L, out, at, changed_by(L));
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
        if (lua_isinteger(L, value)) {
            write_whole(L, out, at, lua_tointeger(L, value));
        } else {
            const double n = lua_tonumber(L, value);
            if (n != n) state_error(L, out, at, "is not a number: 0 / 0, or the root of something below 0");
            if (isinf(n)) state_error(L, out, at, "is endless: something was divided by 0");
            put(L, out, at, "n", 1);
            put(L, out, at, &n, sizeof n);
        }
        return;
    case LUA_TSTRING: {
        size_t bytes;
        const char *text = lua_tolstring(L, value, &bytes);
        write_text(L, out, at, text, bytes);
        return;
    }
    case LUA_TLIGHTUSERDATA: {
        uint32_t thing[2];           // room and id
        if (!is_thing(L, value, &thing[0], &thing[1]) || !thing[1]) state_error(L, out, at, "is the room: call qge.room() where you need it");
        if (!out->kinds->has_room) state_error(L, out, at, "is a thing, and main.lua has no kinds and no scene any more: start the game again");
        // A local of a file outlives a load and an undone tick, the room does not. read_value would refuse this one.
        const Script *s = self(L);
        if (thing[0] > s->room_number || (thing[0] == s->room_number && thing[1] >= s->room.world->next_id))
            state_error(L, out, at, "is a thing that this room does not know: it came later than the save, and a local of a file has kept it. Keep it in state");
        put(L, out, at, "o", 1);
        put(L, out, at, thing, sizeof thing);
        return;
    }
    case LUA_TTABLE: break;
    default: {
        char what[96];
        snprintf(what, sizeof what, "is a %s: only numbers, texts, booleans, things and tables can be saved", type_name(L, value));
        state_error(L, out, at, what);
    }
    }
    if (depth >= STATE_DEPTH) state_error(L, out, at, "is nested too deeply");
    if (lua_getmetatable(L, value)) state_error(L, out, at, "is a table of QGE, such as input: keep what you need of it");
    lua_pushvalue(L, value);
    if (lua_rawget(L, out->seen) != LUA_TNIL) state_error(L, out, at, "is the same table as another one: a table can be stored twice only as a copy");
    lua_pop(L, 1);
    if (out->tables++ == STATE_TABLES) {
        _Static_assert(STATE_TABLES == 32768, "the message says so");
        state_error(L, out, at, "is one table too many: the state and the own fields of all things may hold 32768 of them together");
    }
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

// What a commit and script_save hold. value: the state. own: the list of own fields.
//   random generator, in a game with a room: "R", number of the room, name of the next one, while music plays: "M", volume, name,
//   state, in a game with a room: how many things have own fields, then id and table of each, by rising id
static void write_all(lua_State *L, Out *out, int value, int own) {
    const Path top = {NULL, NULL};
    Script *s = self(L);
    value = lua_absindex(L, value);
    own = lua_absindex(L, own);
    out->root = "state";
    out->limit = SCRIPT_STATE_CAP;
    put(L, out, &top, &s->random.state, sizeof(uint64_t));
    if (out->kinds->has_room) {
        put(L, out, &top, "R", 1);
        put(L, out, &top, &s->room_number, sizeof s->room_number);
        write_text(L, out, &top, s->next_scene, strlen(s->next_scene));
    }
    if (s->music.name[0]) {
        put(L, out, &top, "M", 1);
        put(L, out, &top, &s->music.volume, sizeof s->music.volume);
        write_text(L, out, &top, s->music.name, strlen(s->music.name));
    }
    lua_newtable(L);
    out->seen = lua_gettop(L);
    write_value(L, out, value, &top, 0);
    if (out->kinds->has_room) {
        const World *w = s->room.world;
        uint32_t count = 0;
        for (uint32_t round = 0; round < 2; round++) {             // count them, then write them
            out->limit = out->count + SCRIPT_FIELDS_CAP;
            if (round) put(L, out, &top, &count, sizeof count);
            for (uint32_t i = 0; i <= w->count; i++) {
                const uint32_t id = i ? w->ids[i - 1] : 0;         // 0: the room itself
                bool some = lua_rawgeti(L, own, id) == LUA_TTABLE;
                if (some) {
                    lua_pushnil(L);
                    some = lua_next(L, -2);
                    if (some) lua_pop(L, 2);
                }
                count += some && !round;
                if (some && round) {
                    char label[64];
                    thing_label(s, id, label, sizeof label);
                    out->root = label;
                    put(L, out, &top, &id, sizeof id);
                    write_value(L, out, -1, &top, 0);
                    out->root = "things";
                }
                lua_pop(L, 1);
            }
        }
    }
    lua_pop(L, 1);
}

// ---- beside the state: what script_save_whole says that no hash knows ----
// It stands behind the random generator: "F", length, mark, then game.version, what there is, the name of the room, three marks, and the names of
// the fields. A save from before order 019 goes on with "R", "M" or the state there. The mark is a hash of what follows it: a damaged name
// would look like a field that the game did not have. The three are those of everything else in the save, for a name in `state` with one wrong bit
// is another name, and of what the caller has written before it. The first saves of order 019 have none of them.
enum { ASIDE_KEPT = 1, ASIDE_NAMES = 2, ASIDE_MARKS = 4, ASIDE_ENTERS = 8, ASIDE_ALL = 15 };       // ENTERS: Aside.enters_first
typedef struct { ScriptSaved said; bool enters; const uint8_t *names, *end; } SavedAside;             // names NULL: not known; end: where the save goes on

static uint32_t mark_of(const uint8_t *bytes, size_t count) {
    const uint64_t h = hash_bytes(HASH_START, bytes, count);
    return (uint32_t)(h ^ h >> 32);
}

static uint32_t mark_beside(const uint8_t *save, const uint8_t *from, const uint8_t *end) {              // of all but the aside
    const uint64_t h = hash_bytes(hash_bytes(HASH_START, save, sizeof(uint64_t)), from, (size_t)(end - from));
    return (uint32_t)(h ^ h >> 32);
}

// The save begins at `at` with its random generator. False: damaged.
static bool read_aside(const uint8_t *at, const uint8_t *end, SavedAside *a) {
    enum { HEAD = 9 };                                             // F, length, mark
    *a = (SavedAside){0};
    if ((size_t)(end - at) <= sizeof(uint64_t)) return false;
    const uint8_t *const save = at, *const save_end = end;
    at += sizeof(uint64_t);
    a->end = at;
    if (*at != 'F') return true;
    uint32_t head[2];
    if (end - at < HEAD) return false;
    memcpy(head, at + 1, sizeof head);
    at += HEAD;
    if (head[0] < 6 || head[0] > (size_t)(end - at) || mark_of(at, head[0]) != head[1]) return false;
    a->end = end = at + head[0];
    memcpy(&a->said.version, at, 4);
    const uint8_t what = at[4], length = at[5];
    at += 6;
    if (!a->said.version || a->said.version > INT32_MAX || what > ASIDE_ALL || length >= ASSET_NAME || length > end - at) return false;
    memcpy(a->said.scene, at, length);
    if (strlen(a->said.scene) != length || !utf8_valid(a->said.scene, length)) return false;
    a->said.kept = what & ASIDE_KEPT;
    a->enters = what & ASIDE_ENTERS;
    at += length;
    if (what & ASIDE_MARKS) {
        uint32_t marks[3];
        if (end - at < (ptrdiff_t)sizeof marks) return false;
        memcpy(marks, at, sizeof marks);
        at += sizeof marks;
        if (marks[0] != mark_beside(save, end, save_end)) return false;
        a->said.marked = true;
        memcpy(a->said.before, marks + 1, sizeof a->said.before);
    }
    a->names = what & ASIDE_NAMES ? at : NULL;
    return a->names || at == end;
}

// The names in the table at `index`, as a table: true for a value, another such table for a table. Whole numbers are the places of a list and no names.
static void push_names(lua_State *L, int index) {
    uint32_t count;
    luaL_checkstack(L, 8, "new_state");
    index = lua_absindex(L, index);
    const Key *keys = sorted_keys(L, index, &count);
    if (!keys) lua_error(L);
    lua_newtable(L);
    for (uint32_t i = 0; i < count; i++) {
        if (!keys[i].is_text) continue;
        push_key(L, &keys[i]);
        push_key(L, &keys[i]);
        if (lua_rawget(L, index) == LUA_TTABLE) push_names(L, -1), lua_remove(L, -2);
        else lua_pop(L, 1), lua_pushboolean(L, 1);
        lua_rawset(L, -3);
    }
    keys_drop(L, keys);
}

// Its marks are made by seal_aside, when all of the save is there.
static void write_aside(lua_State *L, Out *out) {
    Script *s = self(L);
    const Path top = {NULL, NULL};
    const size_t from = out->count;
    uint32_t head[2] = {0};
    lua_rawgeti(L, LUA_REGISTRYINDEX, s->state);
    const bool kept = lua_istable(L, -1) && lua_getfield(L, -1, "kept") == LUA_TTABLE, names = !s->aside.fields_unknown && s->fields != LUA_NOREF;
    const uint8_t what = (uint8_t)((kept ? ASIDE_KEPT : 0) | (names ? ASIDE_NAMES : 0) | (s->aside.enters_first ? ASIDE_ENTERS : 0) | ASIDE_MARKS), length = (uint8_t)strlen(s->aside.scene);
    out->root = "the names in new_state()";
    out->limit = out->cap;
    put(L, out, &top, "F", 1);
    put(L, out, &top, head, sizeof head);
    put(L, out, &top, &s->version, sizeof s->version);
    put(L, out, &top, &what, 1);
    put(L, out, &top, &length, 1);
    put(L, out, &top, s->aside.scene, length);
    put(L, out, &top, (const uint32_t[3]){0}, 3 * sizeof(uint32_t));
    if (names) lua_rawgeti(L, LUA_REGISTRYINDEX, s->fields), write_table(L, out, -1);
    head[0] = (uint32_t)(out->count - from - 1 - sizeof head);
    memcpy(out->bytes + from + 1, head, sizeof head);
}

void script_save_seal(void *save, size_t len, const uint32_t before[2]) {
    enum { HEAD = 9, FIRST = 6 };                                  // F, length, mark; version, what there is, how long the name is
    uint8_t *const all = save, *const at = all + sizeof(uint64_t);
    uint32_t bytes, marks[3];
    if (len < sizeof(uint64_t) + HEAD + FIRST || *at != 'F') return;
    memcpy(&bytes, at + 1, sizeof bytes);
    if (bytes > len - sizeof(uint64_t) - HEAD || bytes < FIRST) return;
    uint8_t *const body = at + HEAD;
    if (body[4] & ASIDE_MARKS && bytes >= FIRST + body[5] + sizeof marks) {
        marks[0] = mark_beside(all, body + bytes, all + len), marks[1] = before[0], marks[2] = before[1];
        memcpy(body + FIRST + body[5], marks, sizeof marks);
    }
    const uint32_t mark = mark_of(body, bytes);
    memcpy(at + 1 + sizeof bytes, &mark, sizeof mark);
}

// room, next_id: no reference may lead further. room_lost: nobody knows the room any more, so none of its things is there, and what they had goes with them.
// rest: where it goes on behind the random generator, NULL = there.
typedef struct { const uint8_t *at, *end, *rest; uint32_t room, next_id; bool room_lost; const uint8_t *state, *state_end; } In;

static bool take(In *in, void *to, size_t bytes) {
    if ((size_t)(in->end - in->at) < bytes) return false;
    memcpy(to, in->at, bytes);
    in->at += bytes;
    return true;
}

static bool read_value(lua_State *L, In *in, int depth) {   // pushes one value, or returns false
    char tag;
    if (depth > STATE_DEPTH || !take(in, &tag, 1) || !lua_checkstack(L, 8)) return false;
    if (tag == 't' || tag == 'f') { lua_pushboolean(L, tag == 't'); return true; }
    if (tag == 'i') {
        int64_t n;
        if (!take(in, &n, sizeof n)) return false;
        lua_pushinteger(L, n);
        return true;
    }
    if (tag == 'n') {
        double n;
        if (!take(in, &n, sizeof n) || !isfinite(n)) return false;
        lua_pushnumber(L, n);
        return true;
    }
    if (tag == 'o') {
        uint32_t thing[2];
        if (!take(in, thing, sizeof thing) || !thing[0] || !thing[1] || thing[0] > in->room || (thing[0] == in->room && thing[1] >= in->next_id)) return false;
        push_reference(L, thing[0], thing[1]);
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

// A text of write_text, with zeros behind it.
static bool read_name(In *in, char *name, uint32_t cap) {
    char tag;
    uint32_t count;
    memset(name, 0, cap);
    return take(in, &tag, 1) && tag == 's' && take(in, &count, sizeof count) && count < cap && take(in, name, count) && strlen(name) == count;
}

// What is saved beside the two tables.
typedef struct { uint64_t random; uint32_t room; char next_scene[ASSET_NAME]; Music music; } Beside;
static Beside beside_now(const Script *s) {
    Beside b = {.random = s->random.state, .room = s->room_number, .music = s->music};
    memcpy(b.next_scene, s->next_scene, sizeof b.next_scene);
    return b;
}
static void beside_set(Script *s, const Beside *b) {
    s->random.state = b->random;
    s->room_number = b->room;
    memcpy(s->next_scene, b->next_scene, sizeof s->next_scene);
    s->music = b->music;
    s->music_fade = MUSIC_FADE;
}

// Pushes the state and the list of own fields, or returns false. The world is there already.
static bool read_all(lua_State *L, In *in, Beside *b) {
    const Script *s = self(L);
    const World *w = s->room.world;
    char tag;
    uint32_t count, last = 0;
    *b = (Beside){0};
    if (!take(in, &b->random, sizeof b->random)) return false;
    if (in->rest) in->at = in->rest;
    if (s->kinds.has_room) {
        if (!take(in, &tag, 1) || tag != 'R' || !take(in, &b->room, sizeof b->room) || !read_name(in, b->next_scene, sizeof b->next_scene)) return false;
        in->room = b->room;
        in->next_id = in->room_lost ? UINT32_MAX : w->next_id;
    }
    if (in->at < in->end && *in->at == 'M') {                      // the state is a table, so it cannot begin like this
        if (!take(in, &tag, 1) || !take(in, &b->music.volume, sizeof b->music.volume) || b->music.volume > MUSIC_FULL) return false;
        if (!read_name(in, b->music.name, sizeof b->music.name) || !b->music.name[0] || !utf8_valid(b->music.name, strlen(b->music.name))) return false;
    }
    in->state = in->at;
    if (!read_value(L, in, 0)) return false;
    in->state_end = in->at;
    lua_newtable(L);
    if (!s->kinds.has_room) return true;
    if (!take(in, &count, sizeof count) || count > MAX_THINGS + 1) return false;
    for (uint32_t i = 0; i < count; i++) {
        uint32_t id;
        if (!take(in, &id, sizeof id) || (i && id <= last) || (id && !in->room_lost && world_index(w, id) == NO_THING)) return false;
        if (!read_value(L, in, 0) || !lua_istable(L, -1)) return false;
        if (in->room_lost) lua_pop(L, 1);
        else lua_rawseti(L, -2, id);
        last = id;
    }
    return true;
}

// The same without Lua, only to see whether all of it is there.
static bool pass_value(In *in, int depth) {
    char tag;
    uint32_t count;
    if (depth > STATE_DEPTH || !take(in, &tag, 1)) return false;
    const size_t fixed = tag == 't' || tag == 'f' ? 0 : 8;         // numbers and things
    if (tag != 's' && tag != '{') {
        if (!tag || !strchr("tfino", tag) || (size_t)(in->end - in->at) < fixed) return false;
        in->at += fixed;
        return true;
    }
    if (!take(in, &count, sizeof count) || (size_t)(in->end - in->at) < count) return false;
    if (tag == 's') in->at += count;
    for (uint32_t i = 0; tag == '{' && i < count; i++)
        if (!pass_value(in, depth + 1) || !pass_value(in, depth + 1)) return false;
    return true;
}
bool script_saved(const void *src, size_t len, ScriptSaved *out) {
    SavedAside a;
    char tag, name[ASSET_NAME];
    uint32_t number, count = 0;
    *out = (ScriptSaved){0};
    if (!src || !read_aside(src, (const uint8_t *)src + len, &a)) return false;
    In in = {.at = a.end, .end = (const uint8_t *)src + len};
    if (!take(&in, &tag, 1)) return false;
    const bool room = tag == 'R';
    if (room && (!take(&in, &number, sizeof number) || !read_name(&in, name, sizeof name) || !take(&in, &tag, 1))) return false;
    if (tag == 'M' && (!take(&in, &number, sizeof(uint16_t)) || !read_name(&in, name, sizeof name) || !take(&in, &tag, 1))) return false;
    in.at--;
    if (tag != '{' || !pass_value(&in, 0) || (room && !take(&in, &count, sizeof count))) return false;
    for (uint32_t i = 0; i < count; i++)
        if (!take(&in, &number, sizeof number) || !pass_value(&in, 0)) return false;
    if (in.at != in.end) return false;
    *out = a.said;
    return true;
}

// ---- protected calls ----
// "main.lua:12: ", the line that runs now, also when it called pcall and that string.find. "": no line of a script does.
static void where_now(lua_State *L, char *out, size_t cap) {
    lua_Debug at;
    for (int level = 0; lua_getstack(L, level, &at); level++) {
        lua_getinfo(L, "Sl", &at);
        if (at.currentline <= 0) continue;
        snprintf(out, cap, "%s:%d: ", at.short_src, at.currentline);
        return;
    }
}
static void ran_too_long(lua_State *L) {
    char where[PLACE_BYTES] = "";
    where_now(L, where, sizeof where);
    lua_pushfstring(L, "%sscript ran too long: is there an endless loop?", where);
    lua_error(L);
}
static void on_steps(lua_State *L, lua_Debug *activation) {
    (void)activation;
    if ((self(L)->steps += STEP_CHUNK) > STEP_LIMIT) ran_too_long(L);
}

// These two are called by Lua's own source, see lua_config.h.
int qge_lua_works(lua_State *L, unsigned long long steps) {
    if ((self(L)->steps += (int64_t)steps) > STEP_LIMIT) ran_too_long(L);
    return 0;
}
void qge_lua_throws(lua_State *L, int status) {
    void *user;
    lua_getallocf(L, &user);
    Script *s = user;
    if (status == LUA_ERRMEM && s->L && !s->full_at[0]) where_now(L, s->full_at, sizeof s->full_at);         // a pcall throws it on: the first place is the right one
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
bool script_guarded(Script *s, lua_CFunction fn, void *argument) {
    lua_State *L = s->L;
    int top = lua_gettop(L);
    steps_begin(s);
    s->full_at[0] = 0;
    s->key_count = 0;
    s->chain_length = 0;
    s->leaving_count = s->coming_count = 0;
    s->has_input = s->entering = false;
    s->mistakes.blame.kind = -1;
    s->callback = s->callback_kind = NULL;
    lua_pushcfunction(L, on_error);
    lua_pushcfunction(L, fn);
    lua_pushlightuserdata(L, argument);
    int status = lua_pcall(L, 1, 0, top + 1);
    s->where = 0;
    s->heap.limit = s->heap.bytes;
    if (status != LUA_OK) mistakes_note(s, status == LUA_ERRMEM || s->steps > STEP_LIMIT);
    if (status == LUA_ERRMEM) {
        char text[sizeof s->full_at + 96];
        const char *who = s->callback_kind ? s->callback_kind : s->full_at[0] ? "" : "main.lua";
        snprintf(text, sizeof text, "%s%s%s%s ran out of memory", s->full_at, who, *who ? ": " : "", s->callback ? s->callback : "the game");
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
    lua_register(L, "type", safe_type);
    lua_register(L, "tostring", safe_tostring);
    lua_register(L, "pcall", safe_pcall);
    lua_register(L, "require", require);

    lua_createtable(L, 0, API_COUNT + (int)room_api_count());
    for (uint32_t i = 0; script_api_name(i); i++) {
        push_api(L, i < API_COUNT ? &API[i] : &ROOM_API[i - API_COUNT], "qge.", api_call);
        lua_setfield(L, -2, script_api_name(i));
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

    things_setup(L);
    input_setup(L);
    lua_newtable(L);
    self(L)->own = luaL_ref(L, LUA_REGISTRYINDEX);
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
    size_t fixed = skip + head + MAX_KEYS * sizeof(Key) + 2 * (size_t)SCRIPT_COMMIT_CAP;
    if (!memory || bytes < fixed + HEAP_RESERVE + 1024 * 1024) return NULL;
    uint8_t *at = (uint8_t *)memory + skip;
    Script *s = (Script *)at;
    memset(s, 0, sizeof *s);
    s->host = *host;
    s->version = 1;
    s->keys = (Key *)(at += head);
    s->commit = at += MAX_KEYS * sizeof(Key);
    s->work = at += SCRIPT_COMMIT_CAP;
    heap_init(&s->heap, at + SCRIPT_COMMIT_CAP, bytes - fixed);
    s->game = s->results = s->fields = s->state = s->own = s->kinds.table = LUA_NOREF;
    script_seed(s, seed);
    s->L = lua_newstate(lua_memory, s, LUA_SEED);
    if (!s->L) return NULL;
    *(Script **)lua_getextraspace(s->L) = s;
    bool ok = script_guarded(s, p_setup, NULL);
    assert(ok && "the memory was checked above");
    (void)ok;
    lua_sethook(s->L, on_steps, LUA_MASKCOUNT, STEP_CHUNK);
    return s;
}

void script_destroy(Script *s) {
    lua_close(s->L);
    heap_release(&s->heap);
}

void script_use_room(Script *s, const ScriptRoom *room) {
    assert(s->game == LUA_NOREF && room->world && room->work && room->kinds[0] && room->kinds[1]);
    s->room = *room;
    s->kinds.gives = room->kinds[0];
}
bool script_has_room(const Script *s) { return s->kinds.has_room; }
bool script_own_pause(const Script *s) { return s->own_pause; }
uint32_t script_room(const Script *s) { return s->room_number; }

const char *script_error(const Script *s) { return s->error; }
size_t script_memory_peak(const Script *s) { return s->heap.peak; }
const char *script_music(const Script *s, float *volume, uint32_t *fade_ticks) {
    *volume = (float)s->music.volume / MUSIC_FULL;
    *fade_ticks = s->music_fade;
    return s->music.name;
}

// ---- commit, rollback, save, hash ----
static int p_write(lua_State *L) {
    Script *s = self(L);
    if (s->state == LUA_NOREF) return luaL_error(L, "no game has been started");
    s->callback = "keeping the state";
    lua_rawgeti(L, LUA_REGISTRYINDEX, s->state);
    lua_rawgeti(L, LUA_REGISTRYINDEX, s->own);
    write_all(L, lua_touserdata(L, 1), -2, -1);
    return 0;
}

void write_check(lua_State *L) {
    Script *s = self(L);
    Out out = {.bytes = s->work, .cap = SCRIPT_SAVE_CAP, .kinds = &s->kinds};
    s->heap.limit = s->heap.bytes;                                 // the next callback has its limit again
    lua_rawgeti(L, LUA_REGISTRYINDEX, s->state);
    lua_rawgeti(L, LUA_REGISTRYINDEX, s->own);
    write_all(L, &out, -2, -1);
    lua_pop(L, 2);
}

static bool write_live(Script *s, uint8_t *to, size_t cap, size_t *bytes) {
    Out out = {.bytes = to, .cap = cap, .kinds = &s->kinds};
    if (!script_guarded(s, p_write, &out)) return false;
    *bytes = out.count;
    return true;
}

static void work_is_commit(Script *s, size_t bytes) {
    uint8_t *old = s->commit;
    s->commit = s->work;
    s->work = old;
    s->commit_bytes = bytes;
    s->aside_commit = s->aside;
    s->dirty = false;
}

bool script_commit(Script *s) {
    size_t bytes;
    if (!write_live(s, s->work, SCRIPT_COMMIT_CAP, &bytes)) return s->mistakes.at_commit = true, false;
    work_is_commit(s, bytes);
    mistakes_good_tick(s);
    return true;
}
bool script_changed(const Script *s) { return s->dirty; }

size_t script_save(Script *s, void *dst, size_t cap) {
    size_t bytes;
    if (s->dirty || s->commit_bytes == 0) return write_live(s, dst, cap, &bytes) ? bytes : 0;
    if (cap < s->commit_bytes) { set_error(s, "the buffer for the save is too small"); return 0; }
    memcpy(dst, s->commit, s->commit_bytes);
    s->error[0] = 0;
    return s->commit_bytes;
}

static int p_write_aside(lua_State *L) {
    write_aside(L, lua_touserdata(L, 1));
    return 0;
}

// The aside goes between the random generator and the rest.
size_t script_save_whole(Script *s, const uint32_t before[2], void *dst, size_t cap) {
    const uint8_t *bytes = s->commit;
    size_t count = s->commit_bytes;
    if (s->dirty || count == 0) {
        if (!write_live(s, s->work, SCRIPT_COMMIT_CAP, &count)) return 0;
        bytes = s->work;
    }
    if (cap < count) { set_error(s, "the buffer for the save is too small"); return 0; }
    Out out = {.bytes = dst, .cap = cap - (count - sizeof(uint64_t)), .count = sizeof(uint64_t)};
    memcpy(dst, bytes, sizeof(uint64_t));
    if (!script_guarded(s, p_write_aside, &out)) return 0;
    memcpy((uint8_t *)dst + out.count, bytes + sizeof(uint64_t), count - sizeof(uint64_t));
    out.count += count - sizeof(uint64_t);
    script_save_seal(dst, out.count, before);
    return out.count;
}

// Asked every tick, also while an error is on screen, so it leaves script_error alone.
void script_hash(Script *s, uint64_t *random, uint64_t *state) {
    const uint8_t *bytes = s->commit;
    size_t count = s->commit_bytes;
    if (s->dirty) {
        char kept[sizeof s->error];
        memcpy(kept, s->error, sizeof kept);
        bytes = s->work;
        if (!write_live(s, s->work, SCRIPT_COMMIT_CAP, &count)) count = 0;
        memcpy(s->error, kept, sizeof kept);
    }
    *random = hash_bytes(HASH_START, &s->random.state, sizeof s->random.state);
    *state = count ? hash_bytes(HASH_START, bytes + sizeof(uint64_t), count - sizeof(uint64_t)) : 0;   // 0 = no state, or none that can be saved
}

static int p_replace_state(lua_State *L) {
    Script *s = self(L);
    drop_ref(L, &s->state);   // first, so there is room for the old one
    drop_ref(L, &s->own);
    Beside before;
    bool ok = read_all(L, lua_touserdata(L, 1), &before);
    assert(ok && "these bytes were written by this file");
    if (!ok) return 0;
    beside_set(s, &before);
    s->own = luaL_ref(L, LUA_REGISTRYINDEX);
    s->state = luaL_ref(L, LUA_REGISTRYINDEX);
    return 0;
}

static void replace_state(Script *s, const uint8_t *bytes, size_t count) {   // keeps script_error
    char kept[sizeof s->error];
    memcpy(kept, s->error, sizeof kept);
    script_guarded(s, p_replace_state, &(In){.at = bytes, .end = bytes + count});
    memcpy(s->error, kept, sizeof kept);
}

void script_rollback(Script *s) {
    if (s->commit_bytes) {
        replace_state(s, s->commit, s->commit_bytes);
        s->aside = s->aside_commit;
        s->dirty = false;
    } else {
        drop_ref(s->L, &s->state);
        s->random.state = s->first_random;
        s->room_number = 0;          // what is left of the own fields goes with the next start
        s->next_scene[0] = 0;
        s->music = (Music){.name = ""};
        s->aside = (Aside){0};
    }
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
    if (lua_isnil(L, -1)) {
        lua_Debug by;                                              // whose line this is: only a bot, a file of tests/ itself, gets those of tests/
        const bool bot = lua_getstack(L, 1, &by) && lua_getinfo(L, "S", &by) && strncmp(by.source, "@tests/", 7) == 0;
        if (strncmp(file, "tests/", 6) == 0 && !bot) luaL_error(L, "a game cannot require %s: what is in tests/ is for bots alone, and whoever gets the finished game does not get it", file);
        const char *folder = strchr(file, '/');
        if (folder && strncmp(file, "things/", 7) != 0 && strncmp(file, "tests/", 6) != 0) luaL_error(L, "there is no %s in the game folder: .lua files lie beside main.lua or in things/, and QGE looks nowhere else", file);
        luaL_error(L, "there is no %s in the game folder", file);
    }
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

// ---- mistakes that do not stop the game ----
void remark(lua_State *L, const char *place, const char *format, ...) {
    Script *s = self(L);
    if (!s->host.log) return;
    va_list arguments;
    lua_Debug at = {.currentline = -1};
    for (int level = 1; !place && at.currentline <= 0 && lua_getstack(L, level, &at); level++) lua_getinfo(L, "Sl", &at);
    if (place || at.currentline <= 0) lua_pushstring(L, place ? place : "");
    else lua_pushfstring(L, "%s:%d: ", at.short_src, at.currentline);
    va_start(arguments, format);
    lua_pushvfstring(L, format, arguments);
    va_end(arguments);
    s->host.log(s->host.ctx, lua_pushfstring(L, "qge: %s%s", lua_tostring(L, -2), lua_tostring(L, -1)));
    lua_pop(L, 3);
}

typedef enum { WORD_GIVEN, WORD_READ } WordUse;
// The line of the first place in a file where `name` is given a value (name = 5), or read (it.name, it:name), or 0.
static int line_of(const ScriptFile *file, const char *name, WordUse use) {
    const char *text = file->text, *end = text + file->len;
    const size_t bytes = strlen(name);
    int line = 1;
    for (const char *at = text; bytes && (size_t)(end - at) >= bytes; at++) {
        line += *at == '\n';
        if (*at != *name || memcmp(at, name, bytes) != 0 || (at > text && in_name(at[-1])) || (at + bytes < end && in_name(at[bytes]))) continue;
        const char *next = at + bytes;
        while (next < end && (*next == ' ' || *next == '\t')) next++;
        const bool given = next < end && *next == '=' && !(next + 1 < end && next[1] == '=');
        if (use == WORD_GIVEN && given) return line;
        if (use == WORD_GIVEN || given || at == text || (at[-1] != '.' && at[-1] != ':')) continue;
        const char *first = at;                                    // "function game.on_tik" reads nothing
        while (first > text && (in_name(first[-1]) || first[-1] == '.' || first[-1] == ':')) first--;
        while (first > text && first[-1] == ' ') first--;
        if (first - text < 8 || memcmp(first - 8, "function", 8) != 0) return line;
    }
    return 0;
}

const char *place_of(lua_State *L, const char *file, const char *name) {
    const Load *load = self(L)->load;
    if (lua_isfunction(L, -1) && !lua_iscfunction(L, -1)) {        // it knows where it is
        lua_Debug at;
        lua_pushvalue(L, -1);
        lua_getinfo(L, ">S", &at);
        return lua_pushfstring(L, "%s:%d: ", at.short_src, at.linedefined);
    }
    for (uint32_t i = 0; i < load->count; i++) {                   // never a document: its name is not that of a file with rules
        const int line = strcmp(load->files[i].name, file) == 0 ? line_of(&load->files[i], name, WORD_GIVEN) : 0;
        if (line) return lua_pushfstring(L, "%s:%d: ", file, line);
    }
    return lua_pushfstring(L, "%s: ", file);
}

bool read_by_anybody(const Load *load, const char *name) {
    char doc[SCRIPT_NAME_MAX + 1];
    for (uint32_t i = 0; i < load->count; i++)
        if (!doc_name(load->files[i].name, doc) && line_of(&load->files[i], name, WORD_READ)) return true;
    return false;
}

// Names in the table of main.lua that look as if QGE were meant to know them. Others are the game's own.
static void remark_unknown(lua_State *L, int game) {
    static const char *const KNOWN[] = {"new_state", "on_start", "on_tick", "on_stamp", "on_click", "on_drop", "on_draw", "on_draw_under", "on_load", "scene", "kinds", "docs", "stamps", "desk", "own_pause", "achievements", "version"};
    enum { CALLBACKS = 9 };                                        // so many of them are functions
    static const char *const OF_KINDS[] = {"on_spawn", "on_touch", "on_leave", "on_remove"};
    enum { KNOWN_COUNT = sizeof KNOWN / sizeof *KNOWN };
    uint32_t count;
    const Key *keys = sorted_keys(L, game, &count);
    if (!keys) { lua_pop(L, 1); return; }                          // other keys than names and numbers are the game's own as well
    for (uint32_t i = 0; i < count; i++) {
        const char *name = keys[i].text, *right = NULL;
        if (!keys[i].is_text || keys[i].bytes > SCRIPT_NAME_MAX) continue;
        bool known = false, of_kinds = false;
        for (uint32_t k = 0; k < KNOWN_COUNT; k++) {
            known |= strcmp(name, KNOWN[k]) == 0;
            const size_t bytes = strlen(KNOWN[k]), shorter = bytes < keys[i].bytes ? bytes : keys[i].bytes;
            const bool one_end = memcmp(name, KNOWN[k], shorter) == 0 && bytes + keys[i].bytes == 2 * shorter + 1;       // scenes, doc
            if (!right && (one_end || close_to(name, (uint32_t)keys[i].bytes, KNOWN[k]))) right = KNOWN[k];
        }
        for (uint32_t k = 0; k < sizeof OF_KINDS / sizeof *OF_KINDS; k++) of_kinds |= strcmp(name, OF_KINDS[k]) == 0;
        if (known) continue;
        push_key(L, &keys[i]);
        const bool callback = lua_rawget(L, game) == LUA_TFUNCTION && strncmp(name, "on_", 3) == 0;
        if ((right || callback) && !read_by_anybody(self(L)->load, name)) {
            const char *place = place_of(L, "main.lua", name);
            const int32_t near = callback && !right ? nearest_word(name, keys[i].bytes, KNOWN, CALLBACKS) : -1;
            if (near >= 0) right = KNOWN[near];
            if (of_kinds) remark(L, place, "nothing ever calls '%s' of main.lua. It belongs to a kind", name);
            else if (callback) remark(L, place, right ? "nothing ever calls '%s'. Did you mean '%s'?" : "nothing ever calls '%s'. There are on_start, on_tick, on_stamp, on_click, on_drop, on_draw and on_draw_under", name, right);
            else remark(L, place, "QGE does not know '%s'. Did you mean '%s'?", name, right);
            lua_pop(L, 1);
        }
        lua_pop(L, 1);
    }
    keys_drop(L, keys);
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
bool script_check(Script *s, const ScriptFile *file) { return script_guarded(s, p_check, (void *)(uintptr_t)file); }

typedef struct {
    char  *dst;
    size_t cap, used;                                              // cap 0: it is full, and nothing after that fits either
    bool   whole;                                                  // names and texts of any length
    int    seen;                                                   // in the table of a kind: where on the stack the tables are that were described. 0: elsewhere
} Lines;
static void line_bytes(Lines *l, const char *text, size_t bytes) {
    if (!l->cap || bytes >= l->cap - l->used) { l->cap = 0; return; }
    memcpy(l->dst + l->used, text, bytes);
    l->used += bytes;
}
static void line_put(Lines *l, const char *text) { line_bytes(l, text, strlen(text)); }
// A line break or a tab in a text would look like the end of it.
static void line_text(Lines *l, const char *text, size_t bytes, size_t most) {
    const size_t start = l->used;
    line_bytes(l, text, l->whole || bytes < most ? bytes : most);
    for (size_t i = start; i < l->used; i++)
        if (l->dst[i] == '\n' || l->dst[i] == '\t' || !l->dst[i]) l->dst[i] = ' ';
}

// The table of a kind is the game's own: it may hold functions, itself, and the names that every thing has. Those are not what a
// thing would find there.
static bool passed_over(lua_State *L, const Lines *l, int value, const Key *key, int depth) {
    const int type = lua_type(L, value);
    const Prop *p = NULL;
    if (type == LUA_TFUNCTION || type == LUA_TUSERDATA || type == LUA_TTHREAD) return true;
    if (type == LUA_TTABLE) {
        lua_pushvalue(L, value);
        const bool again = lua_rawget(L, l->seen) != LUA_TNIL;
        lua_pop(L, 1);
        if (again) return true;
        lua_pushvalue(L, value);
        lua_pushboolean(L, 1);
        lua_rawset(L, l->seen);
    }
    if (depth != 2 || !key->is_text) return false;
    push_key(L, key);
    const bool property = field_kind(L, "a kind", -1, &p) != FIELD_OWN;
    lua_pop(L, 1);
    return property;
}

static void describe(lua_State *L, Lines *l, int value, const Key *key, int depth) {
    char number[32];
    size_t bytes = 0;
    luaL_checkstack(L, 12, "state");
    value = lua_absindex(L, value);
    if (l->seen && passed_over(L, l, value, key, depth)) return;
    const size_t start = l->used;
    const int type = lua_type(L, value), top = lua_gettop(L);
    snprintf(number, sizeof number, "%d\t", depth);
    line_put(l, number);
    snprintf(number, sizeof number, "[%lld]", (long long)key->number);
    if (key->is_text) line_text(l, key->text, key->bytes, 70);
    else line_put(l, number);
    line_put(l, type == LUA_TSTRING ? "\t\"" : "\t");
    if (type != LUA_TTABLE) {
        const char *text = luaL_tolstring(L, value, &bytes);
        line_text(l, text, bytes, 150);
        lua_pop(L, 1);
    }
    line_put(l, type == LUA_TSTRING ? "\"\n" : "\n");
    if (!l->cap) l->used = start;                                  // no half lines
    l->dst[l->used] = 0;
    if (!l->cap || type != LUA_TTABLE || depth >= STATE_DEPTH) return;
    uint32_t count;
    const Key *keys = sorted_keys(L, value, &count);
    if (!keys) { lua_settop(L, top); return; }
    for (uint32_t i = 0; i < count && l->cap; i++) {
        push_key(L, &keys[i]);
        lua_rawget(L, value);
        describe(L, l, -1, &keys[i], depth + 1);
        lua_pop(L, 1);
    }
    keys_drop(L, keys);
}
static int p_describe(lua_State *L) {
    Script *s = self(L);
    const bool started = s->state != LUA_NOREF;                    // an editor asks for the kinds of a game that nobody plays
    if (started) {
        lua_rawgeti(L, LUA_REGISTRYINDEX, s->state);
        describe(L, lua_touserdata(L, 1), -1, &(Key){.is_text = true, .text = "state", .bytes = 5}, 0);
    }
    if (started && s->music.name[0]) {
        lua_pushstring(L, s->music.name);
        describe(L, lua_touserdata(L, 1), -1, &(Key){.is_text = true, .text = "music", .bytes = 5}, 0);
        lua_pop(L, 1);
    }
    if (!s->kinds.has_room) return 0;
    lua_newtable(L);                                               // only for its line
    if (started) describe(L, lua_touserdata(L, 1), -1, &(Key){.is_text = true, .text = "things", .bytes = 6}, 0);
    for (uint32_t id = 0, more = started; more; id = more = world_next(s->room.world, id)) {
        char label[64];
        if (!push_own(L, id, false)) continue;
        thing_label(s, id, label, sizeof label);
        describe(L, lua_touserdata(L, 1), -1, &(Key){.is_text = true, .text = label, .bytes = strlen(label)}, 1);
        lua_pop(L, 1);
    }
    Lines *l = lua_touserdata(L, 1);
    if (!l->whole) return 0;
    describe(L, l, -1, &(Key){.is_text = true, .text = "kinds", .bytes = 5}, 0);
    for (uint32_t k = 0; k < s->kinds.count; k++) {
        lua_newtable(L);
        l->seen = lua_gettop(L);
        push_kind_slot(L, (int32_t)k, KIND_TABLE);
        describe(L, l, -1, &(Key){.is_text = true, .text = s->kinds.names[k], .bytes = strlen(s->kinds.names[k])}, 1);
        lua_pop(L, 2);
    }
    return 0;
}
static size_t describe_all(Script *s, char *dst, size_t cap, bool whole, bool *cut) {
    char kept[sizeof s->error];
    Lines l = {.dst = dst, .cap = cap, .whole = whole};
    *cut = true;
    if (!cap) return 0;
    dst[0] = 0;
    memcpy(kept, s->error, sizeof kept);
    *cut = !script_guarded(s, p_describe, &l) || !l.cap;
    memcpy(s->error, kept, sizeof kept);
    return l.used;
}
size_t script_describe(Script *s, char *dst, size_t cap) {
    bool cut;
    return describe_all(s, dst, cap, false, &cut);
}
size_t script_look(Script *s, char *dst, size_t cap, bool *cut) { return describe_all(s, dst, cap, true, cut); }

// Whether `ours`, a tree of push_names, has a name that `theirs` has not. 0: nobody knows theirs.
static bool more_names(lua_State *L, int ours, int theirs) {
    bool more = false;
    luaL_checkstack(L, 8, "new_state");
    for (lua_pushnil(L); !more && lua_next(L, ours); lua_settop(L, lua_gettop(L) - 1)) {              // in any order: the answer is the same
        const int value = lua_gettop(L);
        lua_pushvalue(L, value - 1);
        const int type = theirs ? lua_rawget(L, theirs) : (lua_pushnil(L), LUA_TNIL);
        more = type == LUA_TNIL || (lua_istable(L, value) && more_names(L, value, type == LUA_TTABLE ? value + 1 : 0));
        lua_settop(L, value);
    }
    if (more) lua_settop(L, lua_gettop(L) - 1);
    return more;
}

// What new_state() made in `defaults` and the state has not: a field whose name `theirs` knows was taken away by the game, any other one is new. `theirs`: the tree
// of push_names of then, 0 = nobody knows it. Lists are left alone, and so is what lies in them. deep: tables that both have, too.
static void add_new_fields(lua_State *L, int defaults, int state, int theirs, bool deep) {
    uint32_t count;
    luaL_checkstack(L, 10, "new_state");
    const Key *keys = sorted_keys(L, defaults, &count);
    if (!keys) lua_error(L);
    const int top = lua_gettop(L), value = top + 1, now = top + 2, then = top + 3;
    for (uint32_t i = 0; i < count; i++) {
        if (!keys[i].is_text) continue;
        push_key(L, &keys[i]);
        lua_rawget(L, defaults);
        push_key(L, &keys[i]);
        lua_rawget(L, state);
        push_key(L, &keys[i]);
        if (theirs) lua_rawget(L, theirs);
        else lua_pop(L, 1), lua_pushnil(L);
        if (lua_isnil(L, now) && lua_isnil(L, then)) {
            push_key(L, &keys[i]);
            lua_pushvalue(L, value);
            lua_rawset(L, state);
        } else if (deep && lua_istable(L, value) && lua_istable(L, now)) {
            add_new_fields(L, value, now, lua_istable(L, then) ? then : 0, true);
        }
        lua_settop(L, top);
    }
    keys_drop(L, keys);
}

static void push_new_state(lua_State *L, int game) {
    if (lua_getfield(L, game, "new_state") == LUA_TNIL) {          // only a game with a room may leave it out
        lua_newtable(L);
        lua_replace(L, -2);
        return;
    }
    lua_call(L, 0, 1);
    if (!lua_istable(L, -1)) luaL_error(L, "main.lua: new_state must return a table");
}

// The files in documents/, by name: the order of the list may differ between systems. They come after game.docs.
static void read_documents(lua_State *L, const Load *load, DocSet *docs) {
    char name[SCRIPT_NAME_MAX + 1], best[SCRIPT_NAME_MAX + 1], last[SCRIPT_NAME_MAX + 1] = "";
    for (;;) {
        const ScriptFile *next = NULL;
        for (uint32_t i = 0; i < load->count; i++) {
            if (!doc_name(load->files[i].name, name) || strcmp(name, last) <= 0 || (next && strcmp(name, best) >= 0)) continue;
            next = &load->files[i];
            memcpy(best, name, sizeof best);
        }
        if (!next) break;
        SceneError error;
        if (!utf8_valid(best, strlen(best))) luaL_error(L, "%s: this name is not valid UTF-8", next->name);
        if (!doc_read(docs, best, next->text, next->len, &error)) luaL_error(L, "%s:%d: %s", next->name, (int)error.line, error.message);
        memcpy(last, best, sizeof last);
    }
    docs_sort(docs);
}

static bool asks_for_images(const ScriptFile *f) {                 // it may be a remark, and then a game has a little less memory than it could
    static const char *const WORDS[] = {"draw_image", "set_picture"};
    for (size_t w = 0; w < 2; w++) {
        const size_t bytes = strlen(WORDS[w]);
        for (size_t at = 0; at + bytes <= f->len; at++)
            if (f->text[at] == WORDS[w][0] && memcmp(f->text + at, WORDS[w], bytes) == 0) return true;
    }
    return false;
}

static int p_load(lua_State *L) {
    Script *s = self(L);
    Load *load = lua_touserdata(L, 1);
    char doc[SCRIPT_NAME_MAX + 1];
    uint32_t scripts = 0;
    s->callback = "loading the files";
    s->where = IN_FILES;
    for (uint32_t i = 0; i < load->count; i++) scripts += !doc_name(load->files[i].name, doc);
    if (scripts > SCRIPT_MAX_LUA) return luaL_error(L, "the game has %d files, the limit is %d", (int)scripts, SCRIPT_MAX_LUA);
    if (load->count - scripts > DOC_MAX) return luaL_error(L, "the game has %d documents, the limit is %d", (int)(load->count - scripts), DOC_MAX);
    lua_newtable(L);
    load->results = luaL_ref(L, LUA_REGISTRYINDEX);
    lua_newtable(L);
    lua_pushvalue(L, -1);
    load->chunks = luaL_ref(L, LUA_REGISTRYINDEX);
    for (uint32_t i = 0; i < load->count; i++) {
        const char *name = load->files[i].name;
        if (doc_name(name, doc)) continue;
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
    kinds_read(L, game, &load->kinds);
    const bool has_room = load->kinds.has_room;                    // then a game says only what it needs
    const bool has_stamps = lua_getfield(L, game, "stamps") != LUA_TNIL;
    bool hears_hand = false;
    lua_pop(L, 1);
    static const struct { const char *name; bool stamps, may_miss; } functions[] = {
        {"new_state", false, false}, {"on_start", false, false}, {"on_tick", false, false}, {"on_stamp", true, false}, {"on_draw", false, false}, {"on_draw_under", false, true},
        {"on_click", false, true}, {"on_drop", false, true}, {"on_load", false, true}};
    for (size_t i = 0; i < sizeof functions / sizeof *functions; i++) {
        const int type = lua_getfield(L, game, functions[i].name);
        const bool may_miss = functions[i].may_miss || (functions[i].stamps ? !has_stamps : has_room);
        if (type != LUA_TFUNCTION && !(may_miss && type == LUA_TNIL))
            return luaL_error(L, type == LUA_TNIL ? "main.lua: function %s is missing" : "main.lua: %s must be a function", functions[i].name);
        hears_hand |= type == LUA_TFUNCTION && (strcmp(functions[i].name, "on_click") == 0 || strcmp(functions[i].name, "on_drop") == 0);
        if (type == LUA_TFUNCTION && functions[i].stamps && !has_stamps)
            remark(L, place_of(L, "main.lua", "on_stamp"), "nothing ever calls 'on_stamp': this game has no stamps. Give main.lua some, such as game.stamps = { yes = { text = \"YES\" } }"), lua_pop(L, 1);
        lua_pop(L, 1);
    }
    if (lua_getfield(L, game, "own_pause") != LUA_TNIL && !lua_isboolean(L, -1)) return luaL_error(L, "main.lua: own_pause must be true or false");
    load->own_pause = lua_toboolean(L, -1);
    lua_pop(L, 1);
    int number = 0;
    const int version = lua_getfield(L, game, "version");
    const lua_Integer n = version == LUA_TNIL ? 1 : lua_tointegerx(L, -1, &number);
    if (version != LUA_TNIL && (version != LUA_TNUMBER || !number || n < 1 || n > INT32_MAX)) return luaL_error(L, "main.lua: version must be a whole number from 1 on, such as game.version = 2");
    load->version = (uint32_t)n;
    lua_pop(L, 1);
    remark_unknown(L, game);
    if (lua_getfield(L, game, "docs") == LUA_TNIL && (has_room || load->count > scripts)) lua_newtable(L), lua_replace(L, -2);
    docs_read(L, -1, "main.lua", &s->docs);
    read_documents(L, load, &s->docs);
    lua_getfield(L, game, "stamps");
    stamps_read(L, -1, "main.lua", &s->docs);
    lua_getfield(L, game, "desk");
    desk_read(L, -1, "main.lua", &s->docs);
    lua_getfield(L, game, "achievements");
    achievements_read(L, -1, "main.lua", &s->docs);
    lua_pop(L, 1);
    s->docs.hears_hand = hears_hand;
    for (uint32_t i = 0; i < load->count && !s->docs.pictures; i++) s->docs.pictures = asks_for_images(&load->files[i]);
    lua_pop(L, 3);

    s->where = IN_NEW_STATE;
    push_new_state(L, game);
    int defaults = lua_gettop(L);
    Out check = {.bytes = s->work, .cap = SCRIPT_COMMIT_CAP, .limit = SCRIPT_STATE_CAP, .root = "new_state()", .kinds = &load->kinds};
    write_table(L, &check, defaults);
    if (s->state != LUA_NOREF) {
        load->merged = true;
        lua_rawgeti(L, LUA_REGISTRYINDEX, s->state);
        lua_rawgeti(L, LUA_REGISTRYINDEX, s->fields);              // nil when nothing was loaded before
        add_new_fields(L, defaults, defaults + 1, lua_istable(L, -1) ? defaults + 2 : 0, true);
        lua_pop(L, 1);
        lua_rawgeti(L, LUA_REGISTRYINDEX, s->own);
        Out out = {.bytes = s->work, .cap = SCRIPT_COMMIT_CAP, .kinds = &load->kinds};
        write_all(L, &out, -2, -1);
        load->commit_bytes = out.count;
        lua_settop(L, defaults);
    }
    load->keeps = lua_getfield(L, defaults, "kept") == LUA_TTABLE;
    lua_pop(L, 1);
    push_names(L, defaults);
    load->fields = luaL_ref(L, LUA_REGISTRYINDEX);
    lua_settop(L, game);
    load->game = luaL_ref(L, LUA_REGISTRYINDEX);
    return 0;
}

bool script_load(Script *s, const ScriptFile *files, uint32_t count, DocSet *docs) {
    if (s->state != LUA_NOREF && s->dirty && !script_commit(s)) return false;   // a failed load returns to here
    Load load = {.files = files, .count = count, .game = LUA_NOREF, .results = LUA_NOREF, .chunks = LUA_NOREF, .fields = LUA_NOREF};
    load.kinds = (Kinds){.gives = s->room.kinds[s->kinds.gives == s->room.kinds[0]], .table = LUA_NOREF};
    uint64_t random = s->random.state;   // new_state() may use it, and a reload may not change it
    s->load = &load;
    bool ok = script_guarded(s, p_load, &load);
    s->load = NULL;
    s->random.state = random;
    drop_ref(s->L, &load.chunks);
    if (!ok) {
        drop_ref(s->L, &load.game);
        drop_ref(s->L, &load.results);
        drop_ref(s->L, &load.fields);
        drop_ref(s->L, &load.kinds.table);
        if (load.merged) script_rollback(s);
        return false;
    }
    drop_ref(s->L, &s->game);
    drop_ref(s->L, &s->results);
    drop_ref(s->L, &s->fields);
    s->game = load.game;
    s->results = load.results;
    s->fields = load.fields;
    s->own_pause = load.own_pause;
    s->version = load.version;
    s->keeps = load.keeps;
    Kinds old = s->kinds;
    s->kinds = load.kinds;
    kinds_changed(s, &old);
    drop_ref(s->L, &old.table);
    if (load.merged) work_is_commit(s, load.commit_bytes);
    mistakes_forget(s);
    s->told_of_presses = false;
    s->sounds_missing_count = s->kinds_missing_count = 0;          // whoever is correcting them wants to hear about the next one
    if (docs) docs_copy(docs, &s->docs);
    return true;
}

// ---- running the game ----
void begin_callback(Script *s, const char *name, const char *kind) {
    s->callback = name;
    s->callback_kind = kind;
    steps_begin(s);                                                // each one has its own limit
    s->where = IN_RULES;
    s->heap.limit = s->heap.bytes - HEAP_RESERVE;
}

void push_state(lua_State *L) { lua_rawgeti(L, LUA_REGISTRYINDEX, self(L)->state); }

static bool push_callback(lua_State *L, const char *name) {   // pushes the function and the state, or returns false when the game has none
    Script *s = self(L);
    if (s->game == LUA_NOREF) luaL_error(L, "no script is loaded");
    if (s->state == LUA_NOREF) luaL_error(L, "no game has been started");
    begin_callback(s, name, NULL);
    lua_rawgeti(L, LUA_REGISTRYINDEX, s->game);
    const bool there = lua_getfield(L, -1, name) == LUA_TFUNCTION;
    lua_remove(L, -2);
    if (!there) return false;
    push_state(L);
    return true;
}

// ---- values that a test wants before the first tick ----
void script_set_first(Script *s, const ScriptSet *sets, uint32_t count) {
    s->sets = sets;
    s->set_count = count;
}

static int by_text(const void *a, const void *b) { return strcmp(*(const char *const *)a, *(const char *const *)b); }

// The next key of the path goes on the stack. False: this is no path.
static bool push_path_key(lua_State *L, const char **at, const char *end, bool first) {
    const char *c = *at;
    if (c < end && *c == '[') {
        const char *close = c + 1 < end && c[1] == '"' ? memchr(c + 2, '"', (size_t)(end - c - 2)) : memchr(c, ']', (size_t)(end - c));
        if (!close) return false;
        if (c[1] == '"') {
            if (close + 1 >= end || close[1] != ']') return false;
            lua_pushlstring(L, c + 2, (size_t)(close - c - 2));
            *at = close + 2;
            return true;
        }
        lua_Integer n = 0;
        if (close == c + 1 || close - c > 10) return false;
        for (const char *digit = c + 1; digit < close; digit++) {
            if (*digit < '0' || *digit > '9') return false;
            n = n * 10 + (*digit - '0');
        }
        lua_pushinteger(L, n);
        *at = close + 1;
        return true;
    }
    if (!first && (c == end || *c++ != '.')) return false;
    const char *name = c;
    while (c < end && in_name(*c)) c++;
    if (c == name) return false;
    lua_pushlstring(L, name, (size_t)(c - name));
    *at = c;
    return true;
}

// "new_state() made no 'rom'. Did you mean 'room'? There is boons, hp, room". The table is on the top, `key` is the index of what it lacks.
static int no_such_value(lua_State *L, const char *who, int key) {
    enum { MOST = 256, SHOWN = 24 };
    const char *names[MOST];
    uint32_t count = 0;
    const int table = lua_gettop(L);
    for (lua_pushnil(L); lua_next(L, table); lua_pop(L, 1))
        if (count < MOST && lua_type(L, -2) == LUA_TSTRING) names[count++] = lua_tostring(L, -2);
    qsort(names, count, sizeof *names, by_text);
    luaL_Buffer b;
    lua_pushvalue(L, key);
    const char *word = lua_tostring(L, -1);                        // of a copy: a number becomes a text
    const int32_t near = lua_type(L, key) == LUA_TSTRING ? nearest_word(word, strlen(word), names, count) : -1;
    luaL_buffinit(L, &b);
    for (uint32_t i = 0; i < count && i < SHOWN; i++) {
        luaL_addstring(&b, i ? ", " : ". There is ");
        luaL_addstring(&b, names[i]);
    }
    if (count > SHOWN) luaL_addstring(&b, " and more");
    luaL_pushresult(&b);
    if (near >= 0) return luaL_error(L, "%s: new_state() made no '%s'. Did you mean '%s'?%s", who, word, names[near], lua_tostring(L, -1) + 1);
    return luaL_error(L, "%s: new_state() made no '%s'%s", who, word, lua_tostring(L, -1));
}

static void push_value(lua_State *L, const char *who, const ScriptSet *set, int type) {
    const bool quoted = set->value_bytes >= 2 && set->value[0] == '"' && set->value[set->value_bytes - 1] == '"';
    lua_pushlstring(L, set->value + quoted, set->value_bytes - 2 * quoted);
    const char *text = lua_tostring(L, -1);
    if (type == LUA_TSTRING) {
        if (!utf8_valid(text, lua_rawlen(L, -1))) luaL_error(L, "%s: this text is not valid UTF-8", who);
        return;
    }
    if (type == LUA_TBOOLEAN && !quoted && (strcmp(text, "true") == 0 || strcmp(text, "false") == 0)) {
        lua_pushboolean(L, text[0] == 't');
        return;
    }
    if (type == LUA_TNUMBER && !quoted && lua_stringtonumber(L, text) == set->value_bytes + 1u && isfinite(lua_tonumber(L, -1))) return;
    luaL_error(L, "%s: new_state() made it a %s", who, type == LUA_TBOOLEAN ? "true or false" : type == LUA_TNUMBER ? "number" : "table: say which value in it, such as deep.score or list[2]");
}

static void set_value(lua_State *L, const ScriptSet *set, int state) {
    const int top = lua_gettop(L);
    const char *at = set->path, *end = at + set->path_bytes;
    lua_pushliteral(L, "set ");
    lua_pushlstring(L, set->path, set->path_bytes < 80 ? set->path_bytes : 80);
    lua_concat(L, 2);
    const char *who = lua_tostring(L, -1);
    if (set->path_bytes > 6 && memcmp(at, "state", 5) == 0 && (at[5] == '.' || at[5] == '[')) at += 5 + (at[5] == '.');
    lua_pushvalue(L, state);
    for (bool first = true;; first = false) {                      // the table is on the top
        const int table = lua_gettop(L);
        if (!push_path_key(L, &at, end, first)) luaL_error(L, "%s: this is no name of a value. Write score, deep.score or list[2]", who);
        lua_pushvalue(L, table + 1);
        const int type = lua_rawget(L, table);
        if (type == LUA_TNIL) {
            lua_pushvalue(L, table);
            no_such_value(L, who, table + 1);
        }
        if (at < end) {
            if (type != LUA_TTABLE) luaL_error(L, "%s: there is nothing in %s, which is a %s", who, lua_tostring(L, table + 1), lua_typename(L, type));
            continue;
        }
        push_value(L, who, set, type);
        lua_pushvalue(L, table + 1);
        lua_insert(L, -2);
        lua_rawset(L, table);
        break;
    }
    lua_settop(L, top);
}

// The new_state() of this version on the top, for what an older state lacks. It may use qge.random, and the caller puts the numbers back.
static void push_defaults(lua_State *L) {
    Script *s = self(L);
    s->callback = "new_state";
    s->where = IN_NEW_STATE;
    steps_begin(s);
    lua_rawgeti(L, LUA_REGISTRYINDEX, s->game);
    push_new_state(L, lua_gettop(L));
    lua_remove(L, -2);
}

static int p_add_fields(lua_State *L) {
    const Script *s = self(L);
    if (s->game == LUA_NOREF || s->state == LUA_NOREF) return luaL_error(L, "no game has been started");
    push_defaults(L);
    push_state(L);
    add_new_fields(L, lua_gettop(L) - 1, lua_gettop(L), 0, false);
    return 0;
}

bool script_add_fields(Script *s) {
    if (s->state != LUA_NOREF && !s->aside.fields_unknown) return true;                // script_restore has done it
    const uint64_t random = s->random.state;
    const bool ok = script_guarded(s, p_add_fields, NULL);
    s->random.state = random;
    s->aside.fields_unknown = false;
    if (ok && script_commit(s)) return true;
    script_rollback(s);
    return false;
}

// ---- starting ----
typedef struct { const char *scene; bool over; } Start;            // scene: the first room, NULL = the one in main.lua. over: state.kept stays

static int p_start(lua_State *L) {
    const Start *start = lua_touserdata(L, 1);
    const char *scene = start->scene;
    Script *s = self(L);
    if (s->game == LUA_NOREF) return luaL_error(L, "no script is loaded");
    push_defaults(L);
    const int fresh = lua_gettop(L);
    bool kept = false;
    if (start->over && s->keeps && s->state != LUA_NOREF && lua_getfield(L, fresh, "kept") == LUA_TTABLE) {
        push_state(L);
        kept = lua_getfield(L, -1, "kept") == LUA_TTABLE;          // the game may have taken it away
        if (kept) lua_setfield(L, fresh, "kept");
        lua_settop(L, fresh);
    }
    luaL_checkstack(L, 200, NULL);
    for (uint32_t i = 0; i < s->set_count; i++) set_value(L, &s->sets[i], fresh);
    lua_settop(L, fresh);
    int state = luaL_ref(L, LUA_REGISTRYINDEX);
    drop_ref(L, &s->state);
    s->state = state;
    if (!kept) s->room_number = 0;                                 // things that are in `kept` are gone: no room of the new game may have their number
    s->next_scene[0] = 0;
    s->music = (Music){.name = ""};
    s->music_fade = MUSIC_FADE;
    s->aside = (Aside){0};
    if (scene && !s->kinds.has_room) return luaL_error(L, "main.lua: this game has no room yet. Give it its first one: game.scene = \"%s\"", scene);
    if (s->kinds.has_room) enter_room(L, scene ? scene : s->kinds.scene);                        // so that on_start finds its things
    if (push_callback(L, "on_start")) lua_call(L, 1, 0);
    return 0;
}

static bool start(Script *s, const char *scene, bool over) {
    Start how = {.scene = scene, .over = over};
    s->dirty = true;
    mistakes_forget(s);
    return script_guarded(s, p_start, &how) && script_commit(s);
}
bool script_start_in(Script *s, const char *scene) { return start(s, scene, false); }
bool script_start(Script *s) { return start(s, NULL, false); }
bool script_start_over(Script *s) { return start(s, NULL, true); }
bool script_keeps(const Script *s) { return s->keeps; }

// ---- loading a save ----
typedef struct {
    In         in;
    ScriptAnew how;
    SavedAside aside;
    size_t     count;                                              // bytes of the commit that `work` holds, while nothing has been changed
    bool       taken, changed;                                     // the script has the new state already; and it is not that of the save any more
} Restore;

static int p_write_these(lua_State *L) {
    write_all(L, lua_touserdata(L, 3), 1, 2);
    return 0;
}
static int p_write_state(lua_State *L) {
    write_table(L, lua_touserdata(L, 2), 1);
    return 0;
}

static bool written(lua_State *L, int arguments) {
    const int status = lua_pcall(L, arguments, 0, 0);
    if (status == LUA_ERRMEM) lua_error(L);                        // the save is good
    return status == LUA_OK;
}

// Keys twice or out of order, a number that no list has: only what script_save writes is accepted. The state and the own fields are on the top.
static bool as_written(lua_State *L, Restore *r, const uint8_t *begin) {
    Script *s = self(L);
    const In *in = &r->in;
    const int state = lua_gettop(L) - 1;
    const uint8_t *from = r->aside.end;
    const size_t rest = (size_t)(in->end - from), first = sizeof(uint64_t);
    Out out = {.bytes = s->work, .cap = SCRIPT_COMMIT_CAP, .kinds = &s->kinds};
    if (in->room_lost) {                                           // what is left of it is the state
        out.root = "state";
        out.limit = SCRIPT_STATE_CAP;
        lua_pushcfunction(L, p_write_state);
        lua_pushvalue(L, state);
        lua_pushlightuserdata(L, &out);
        return written(L, 2) && out.count == (size_t)(in->state_end - in->state) && memcmp(s->work, in->state, out.count) == 0;
    }
    lua_pushcfunction(L, p_write_these);
    lua_pushvalue(L, state);
    lua_pushvalue(L, state + 1);
    lua_pushlightuserdata(L, &out);
    r->count = first + rest;
    return written(L, 3) && out.count == first + rest && memcmp(begin, s->work, first) == 0 && memcmp(from, s->work + first, rest) == 0;
}

// What this version of the game has beyond the one that saved.
static void bring_up_to_date(lua_State *L, Restore *r) {
    Script *s = self(L);
    if (s->game == LUA_NOREF) return;
    const int top = lua_gettop(L);
    const uint32_t then = r->aside.said.version ? r->aside.said.version : 1;
    push_state(L);
    lua_rawgeti(L, LUA_REGISTRYINDEX, s->fields);
    const int state = top + 1, ours = top + 2, theirs = top + 3;
    if (r->aside.names) {
        In names = {.at = r->aside.names, .end = r->aside.end};
        if (!read_value(L, &names, 0) || !lua_istable(L, -1) || names.at != names.end) luaL_error(L, "save data is damaged");
    } else lua_pushnil(L);
    const bool known = r->aside.names, other = then != s->version;
    if (known ? more_names(L, ours, theirs) : other) {
        const uint64_t random = s->random.state;
        r->changed = true;
        push_defaults(L);
        s->random.state = random;
        add_new_fields(L, theirs + 1, state, known ? theirs : 0, known);
        s->aside.fields_unknown = false;
    }
    lua_settop(L, top);
    if (!other) return;
    r->changed = true;                                             // from here on it is a save of this version
    steps_begin(s);
    if (!push_callback(L, "on_load")) return;
    char before[ASSET_NAME];                                       // on_start may have asked for a room, and then the program was closed
    memcpy(before, s->next_scene, sizeof before);
    memset(s->next_scene, 0, sizeof s->next_scene);
    lua_pushinteger(L, (lua_Integer)then);
    lua_call(L, 2, 0);
    if (s->next_scene[0]) s->aside.enters_first = true;
    else memcpy(s->next_scene, before, sizeof before);
}

// The room that is entered in place of the saved one. False: that one is there, and so is the next one.
static bool room_instead(Script *s, ScriptAnew *how, char room[ASSET_NAME]) {
    if (*how == ROOM_AS_SAVED && !s->host.scene) return false;     // a bot of `qge play` sees the state and has no scenes: it cannot know that one is gone
    const bool next = s->next_scene[0] && scene_there(s, s->next_scene);
    const char *name = next ? s->next_scene : s->aside.scene;
    const bool gone = !scene_there(s, name) || (!next && s->next_scene[0]);
    if (*how == ROOM_AS_SAVED && !gone) return false;
    if (gone || !name[0]) *how = ROOM_FIRST;                       // no name: a save from before there was one, or the room that is empty at first
    memcpy(room, *how == ROOM_FIRST ? s->kinds.scene : name, ASSET_NAME);
    return true;
}

static int p_restore(lua_State *L) {
    Script *s = self(L);
    Restore *r = lua_touserdata(L, 1);
    const uint8_t *begin = r->in.at;
    Beside beside;
    s->callback = "reading the saved game";                        // there has to be room for two states, for the old one stays when this fails
    if (!read_aside(begin, r->in.end, &r->aside)) return luaL_error(L, "save data is damaged");
    r->in.rest = r->aside.end;
    if (!read_all(L, &r->in, &beside) || !lua_istable(L, -2) || r->in.at != r->in.end || beside.room == UINT32_MAX) return luaL_error(L, "save data is damaged");
    if (r->in.room_lost) beside.room++;                            // an empty room that nobody has seen, so that every thing in the state is gone
    beside_set(s, &beside);
    if (!as_written(L, r, begin)) return luaL_error(L, "save data is damaged");
    s->own = luaL_ref(L, LUA_REGISTRYINDEX);                       // script_restore_anew has the old ones
    s->state = luaL_ref(L, LUA_REGISTRYINDEX);
    memcpy(s->aside.scene, r->aside.said.scene, sizeof s->aside.scene);
    s->aside.fields_unknown = !r->aside.names;
    s->aside.enters_first = r->aside.enters && s->next_scene[0];
    r->taken = true;
    for (uint32_t id = 0; s->kinds.has_room && !r->in.room_lost && (id = world_next(s->room.world, id)) != 0;) kind_of_today(s, id);
    bring_up_to_date(L, r);
    char room[ASSET_NAME];
    if (s->kinds.has_room && room_instead(s, &r->how, room)) {
        r->changed = true;
        steps_begin(s);
        enter_room(L, room);
    }
    return 0;
}

static int p_say_gone(lua_State *L) {
    say_gone_kinds(self(L));
    return 0;
}

bool script_restore_anew(Script *s, const void *src, size_t len, ScriptAnew how) {
    Restore r = {.in = {.at = src, .end = (const uint8_t *)src + len, .room_lost = how != ROOM_AS_SAVED}, .how = how};
    const int state = s->state, own = s->own;                      // they stay until all is well
    const Beside beside = beside_now(s);
    const Aside aside = s->aside;
    const uint32_t fade = s->music_fade;
    if (script_guarded(s, p_restore, &r) && (!r.changed || write_live(s, s->work, SCRIPT_COMMIT_CAP, &r.count))) {
        luaL_unref(s->L, LUA_REGISTRYINDEX, state);
        luaL_unref(s->L, LUA_REGISTRYINDEX, own);
        work_is_commit(s, r.count);
        mistakes_forget(s);
        s->anew = r.how;
        if (s->kinds.has_room && r.how == ROOM_AS_SAVED) script_guarded(s, p_say_gone, NULL);
        return true;
    }
    if (s->state != state) drop_ref(s->L, &s->state);
    if (s->own != own) drop_ref(s->L, &s->own);
    s->state = state;
    s->own = own;
    beside_set(s, &beside);
    s->aside = aside;
    s->music_fade = fade;
    if (!r.taken) return false;
    s->dirty = true;                                               // a local of a file may still have led into the old state
    char text[SCRIPT_LINE + 64];
    snprintf(text, sizeof text, "qge: the saved game cannot be used: %s", s->error);
    if (s->host.log) s->host.log(s->host.ctx, text);
    return false;
}
bool script_restore(Script *s, const void *src, size_t len) { return script_restore_anew(s, src, len, ROOM_AS_SAVED); }
ScriptAnew script_anew(const Script *s) { return (ScriptAnew)s->anew; }

// ---- a tick, and the pictures ----
static int p_tick(lua_State *L) {
    if (!push_callback(L, "on_tick")) return 0;
    push_input(L, lua_touserdata(L, 1));
    lua_call(L, 2, 0);
    return 0;
}

bool script_tick(Script *s, const ScriptInput *in) {
    ScriptInput copy = *in;
    s->dirty = true;
    return script_guarded(s, p_tick, &copy);
}

static int p_stamp(lua_State *L) {
    const ScriptStamp *stamp = lua_touserdata(L, 1);
    if (!push_callback(L, stamp->art ? "on_stamp" : "on_click")) return 0;
    lua_createtable(L, 0, 8);
    set_words(L, "art", stamp->art);
    set_id(L, "paper", stamp->paper);
    set_words(L, "doc", stamp->doc);
    set_words(L, "region", stamp->region);
    if (stamp->region) set_whole(L, "value", stamp->value);
    if (stamp->paper) set_whole(L, "page", stamp->page);
    set_whole(L, "x", stamp->x);
    set_whole(L, "y", stamp->y);
    lua_call(L, 2, 0);
    return 0;
}

static int p_drop(lua_State *L) {
    const ScriptPaper *p = lua_touserdata(L, 1);
    if (!push_callback(L, "on_drop")) return 0;
    lua_createtable(L, 0, 6);
    set_id(L, "paper", p->id);
    set_words(L, "doc", p->doc);
    set_whole(L, "x", p->x);
    set_whole(L, "y", p->y);
    set_id(L, "over", p->over);
    set_words(L, "area", p->area);
    lua_call(L, 2, 0);
    return 0;
}

bool script_stamp(Script *s, const ScriptStamp *stamp) {
    assert(stamp->art && stamp->doc);
    ScriptStamp copy = *stamp;
    s->dirty = true;
    return script_guarded(s, p_stamp, &copy);
}

bool script_click(Script *s, const ScriptStamp *click) {
    assert(!click->art);
    ScriptStamp copy = *click;
    s->dirty = true;
    return script_guarded(s, p_stamp, &copy);
}

bool script_drop(Script *s, const ScriptPaper *paper) {
    ScriptPaper copy = *paper;
    s->dirty = true;
    return script_guarded(s, p_drop, &copy);
}

typedef struct { int first, end; } Layers;
static int p_draw(lua_State *L) {
    static const char *const LAYERS[] = {"on_draw_under", "on_draw"};
    const Layers *l = lua_touserdata(L, 1);
    for (int i = l->first; i < l->end; i++) {
        const ScriptHost *host = &self(L)->host;
        if (i && host->over_papers) host->over_papers(host->ctx);
        if (!push_callback(L, LAYERS[i])) continue;
        if (!i) self(L)->draws = "on_draw or on_draw_under";       // whom to blame for a changed state
        self(L)->where = IN_DRAW;
        lua_call(L, 1, 0);
    }
    return 0;
}

// For a player each function is a call of its own, so that one of them shows what it can. script_error is the first mistake.
static bool draw_layers(Script *s) {
    if (!s->mistakes.on) return script_guarded(s, p_draw, &(Layers){0, 2});
    char wrong[sizeof s->error] = "";
    for (int i = 0; i < 2; i++) {
        if (draw_rests(s, i)) {
            if (i && s->host.over_papers) s->host.over_papers(s->host.ctx);
        } else if (!script_guarded(s, p_draw, &(Layers){i, i + 1})) {
            draw_failed(s, i);
            if (!wrong[0]) memcpy(wrong, s->error, sizeof wrong);
        }
    }
    memcpy(s->error, wrong, sizeof wrong);
    return !wrong[0];
}

bool script_draw(Script *s) {
    const uint8_t *before = s->commit;
    size_t bytes = s->commit_bytes;
    if (s->dirty || bytes == 0) {
        if (!write_live(s, s->work, SCRIPT_COMMIT_CAP, &bytes)) return false;
        before = s->work;
    }
    Out same = {.bytes = (uint8_t *)before, .cap = bytes, .compare = true, .kinds = &s->kinds};
    s->draws = "on_draw";
    if (draw_layers(s) && script_guarded(s, p_write, &same)) {
        if (same.count == bytes) return true;
        char message[96];
        snprintf(message, sizeof message, "state was changed by %s: change it in on_tick", s->draws);
        set_error(s, message);
    }
    replace_state(s, before, bytes);
    return false;
}
