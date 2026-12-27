// The scripts in art/: what they return says how large a picture is and who draws it. They run when somebody makes art and never in a game,
// so they may take their time, but they have no file, no clock and no chance of their own: the same script always makes the same picture.
#include "art/art.h"
#include "assets/model_blob.h"
#include <lauxlib.h>
#include <lua.h>
#include <lualib.h>
#include <math.h>
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

enum { PICTURES = 64, STEPS = 1000000, STEPS_MAX = 2000, POINTS = 512, TURNS = 16, LUA_BYTES = 256 * 1024 * 1024, ART_SEED = 0x51474541 };
struct Art {
    ArtHost        host;
    const ArtFile *files;
    uint32_t       file_count, steps;
    lua_State     *L;
    size_t         used;                                   // by Lua
    int            result, loaded;                         // in the registry: what the file returned, and what require has read
    char           names[PICTURES][64];
    uint32_t       count;
    bool           single;                                 // the file itself is the picture
    const char    *file;
    char           error[1024];
    // while one picture is made
    ArtPalette     palette;
    ArtCanvas      canvas;
    bool           drawing;
    uint8_t       *px, *first, *bands;
    uint32_t      *rgba;
    void          *room;
    size_t         room_bytes;
};

static Art *self(lua_State *L) { return *(Art **)lua_getextraspace(L); }
static void *memory(void *of, void *p, size_t old, size_t bytes) {
    Art *a = of;
    if (!p) old = 0;
    if (bytes > old && a->used + (bytes - old) > LUA_BYTES) return NULL;
    void *new = bytes ? realloc(p, bytes) : (free(p), NULL);
    if (new || !bytes) a->used += bytes, a->used -= old;
    return new;
}
static void on_steps(lua_State *L, lua_Debug *d) {
    (void)d;
    if (++self(L)->steps > STEPS_MAX) luaL_error(L, "this picture takes too long. Is there a loop without an end?");
}

// ---- colours, as scripts write them ----
// "skin2" the second of the ramp skin, "skin" lit by the light, 3 the third of the first ramp, "#b13e53" that one, false nothing.
static ArtInk ink_of(lua_State *L, int arg, bool may_be_lit) {
    Art *a = self(L);
    const ArtPalette *p = a->canvas.palette;
    if (lua_isboolean(L, arg) && !lua_toboolean(L, arg)) return (ArtInk){0, -1};
    if (lua_type(L, arg) == LUA_TNUMBER) {
        const lua_Integer n = luaL_checkinteger(L, arg);
        if (n < 1 || n > p->ramps[0].count) luaL_error(L, "there is no colour %I: the ramp %s has %d", n, p->ramps[0].name, p->ramps[0].count);
        return (ArtInk){(uint8_t)(p->ramps[0].first + n - 1), -1};
    }
    size_t bytes;
    const char *name = luaL_checklstring(L, arg, &bytes);
    if (name[0] == '#') {
        ArtPalette one;
        char why[ART_WHY];
        art_palette_clear(&one);
        if (!art_palette_add(&one, "one", 3, name, bytes, why)) luaL_error(L, "%s", why);
        const uint32_t there = art_palette_exact(p, one.rgba[1]);
        if (!there) {
            uint32_t near_by = 1;
            for (uint32_t i = 2; i < p->count; i++) if (art_distance(p->rgba[i], one.rgba[1]) < art_distance(p->rgba[near_by], one.rgba[1])) near_by = i;
            const ArtRamp *r = &p->ramps[p->ramp[near_by]];
            luaL_error(L, "%s is not in the palette. The nearest there is %s%d", name, r->name, (int)near_by - r->first + 1);
        }
        return (ArtInk){(uint8_t)there, -1};
    }
    size_t letters = bytes;
    while (letters && name[letters - 1] >= '0' && name[letters - 1] <= '9') letters--;
    const int32_t ramp = art_palette_find(p, name, letters);
    if (ramp < 0) {
        char list[512] = "";
        size_t used = 0;
        for (uint32_t i = 0; i < p->ramp_count && used < sizeof list - 40; i++) used += (size_t)snprintf(list + used, sizeof list - used, "%s%s", i ? ", " : "", p->ramps[i].name);
        luaL_error(L, "there is no colour %s. The palette has %s", name, list);
    }
    if (letters == bytes) {
        if (!may_be_lit) luaL_error(L, "say which step of %s: from %s1, the darkest, to %s%d", name, name, name, p->ramps[ramp].count);
        return (ArtInk){0, (int8_t)ramp};
    }
    const long step = bytes - letters < 4 ? strtol(name + letters, NULL, 10) : 0;
    if (step < 1 || step > p->ramps[ramp].count) luaL_error(L, "there is no colour %s: %s goes from %s1, the darkest, to %s%d", name, p->ramps[ramp].name, p->ramps[ramp].name, p->ramps[ramp].name, p->ramps[ramp].count);
    return (ArtInk){(uint8_t)(p->ramps[ramp].first + step - 1), -1};
}

static float number(lua_State *L, int arg) {
    const lua_Number n = luaL_checknumber(L, arg);
    if (!(n > -1e6 && n < 1e6)) luaL_argerror(L, arg, "this number is too large, or none at all");
    return (float)n;
}
static float number_or(lua_State *L, int arg, float usual) { return lua_isnoneornil(L, arg) ? usual : number(L, arg); }

// ---- what a script draws with ----
static ArtCanvas *canvas(lua_State *L) {
    luaL_checkudata(L, 1, "art.painter");                  // p:box and not p.box
    Art *a = self(L);
    if (!a->drawing) luaL_error(L, "p can only be used while draw runs");
    return &a->canvas;
}
static int shape(lua_State *L, ArtKind kind, int numbers, int color) {
    ArtCanvas *c = canvas(L);
    ArtShape s = {.kind = kind};
    for (int i = 0; i < numbers; i++) s.a[i] = number(L, i + 2);
    art_shape(c, &s, ink_of(L, color, true));
    return 0;
}
static int p_box(lua_State *L) { return shape(L, ART_BOX, 4, 6); }
static int p_oval(lua_State *L) { return shape(L, ART_OVAL, 4, 6); }
static int p_ring(lua_State *L) { return shape(L, ART_RING, 5, 7); }
static int p_limb(lua_State *L) { return shape(L, ART_LIMB, 6, 8); }
static int p_circle(lua_State *L) {
    ArtCanvas *c = canvas(L);
    const ArtShape s = {.kind = ART_OVAL, .a = {number(L, 2), number(L, 3), number(L, 4), number(L, 4)}};
    art_shape(c, &s, ink_of(L, 5, true));
    return 0;
}
static uint32_t points_of(lua_State *L, int arg, float *to, uint32_t least) {
    luaL_checktype(L, arg, LUA_TTABLE);
    const lua_Unsigned n = lua_rawlen(L, arg);
    if (n % 2 || n < least * 2 || n > POINTS * 2) luaL_error(L, "a list of places is x, y, x, y and so on, with %d to %d places", (int)least, POINTS);
    for (lua_Unsigned i = 0; i < n; i++) {
        lua_rawgeti(L, arg, (lua_Integer)i + 1);
        to[i] = number(L, -1);
        lua_pop(L, 1);
    }
    return (uint32_t)n / 2;
}
static int p_area(lua_State *L) {
    static float points[POINTS * 2];
    ArtCanvas *c = canvas(L);
    const ArtShape s = {.kind = ART_AREA, .points = points, .count = points_of(L, 2, points, 3)};
    art_shape(c, &s, ink_of(L, 3, true));
    return 0;
}
static int p_line(lua_State *L) {                          // x1 y1 x2 y2 colour, or a list of places and a colour
    static float points[POINTS * 2];
    ArtCanvas *c = canvas(L);
    if (lua_istable(L, 2)) {
        const uint32_t n = points_of(L, 2, points, 2);
        const uint8_t color = ink_of(L, 3, false).color;
        for (uint32_t i = 1; i < n; i++) art_line(c, points[i * 2 - 2], points[i * 2 - 1], points[i * 2], points[i * 2 + 1], color);
        return 0;
    }
    const float x1 = number(L, 2), y1 = number(L, 3), x2 = number(L, 4), y2 = number(L, 5);
    art_line(c, x1, y1, x2, y2, ink_of(L, 6, false).color);
    return 0;
}
static int p_dot(lua_State *L) {
    ArtCanvas *c = canvas(L);
    const float x = number(L, 2), y = number(L, 3);
    art_dot(c, x, y, ink_of(L, 4, false).color);
    return 0;
}
static int p_light(lua_State *L) {
    ArtCanvas *c = canvas(L);
    const float x = number(L, 2), y = number(L, 3), r = number(L, 4);
    art_tone(c, x, y, r, number_or(L, 5, 1));
    return 0;
}
static int p_shade(lua_State *L) {
    ArtCanvas *c = canvas(L);
    const float x = number(L, 2), y = number(L, 3), r = number(L, 4);
    art_tone(c, x, y, r, -number_or(L, 5, 1));
    return 0;
}
static int p_outline(lua_State *L) { ArtCanvas *c = canvas(L); art_outline(c, lua_isnoneornil(L, 2) ? 0 : ink_of(L, 2, false).color); return 0; }
static int p_clean(lua_State *L) { lua_pushinteger(L, art_clean(canvas(L), NULL)); return 1; }

// p:stamp(x, y, { "..ss..", ".s##s." }, { s = "skin2", ["#"] = "ink1" }): small things such as faces are best written as they look.
static int p_stamp(lua_State *L) {
    ArtCanvas *c = canvas(L);
    const float x = number(L, 2), y = number(L, 3);
    luaL_checktype(L, 4, LUA_TTABLE), luaL_checktype(L, 5, LUA_TTABLE);
    const lua_Unsigned rows = lua_rawlen(L, 4);
    for (lua_Unsigned r = 0; r < rows && r < ART_SIDE; r++) {
        size_t n;
        lua_rawgeti(L, 4, (lua_Integer)r + 1);
        const char *row = luaL_checklstring(L, -1, &n);
        for (size_t i = 0; i < n && i < ART_SIDE; i++) {
            if (row[i] == '.' || row[i] == ' ') continue;
            lua_pushlstring(L, row + i, 1);
            lua_rawget(L, 5);
            if (lua_isnil(L, -1)) return luaL_error(L, "the picture has a %c, and the list of colours has none", row[i]);
            art_dot(c, x + (float)i + 0.5f, y + (float)r + 0.5f, ink_of(L, lua_gettop(L), false).color);
            lua_pop(L, 1);
        }
        lua_pop(L, 1);
    }
    return 0;
}

// p:fill(x, y, w, h, function(x, y) return colour, tone end): every pixel of a box asks the function. With a tone from 0 to 1 the colour is the name of a ramp.
static int p_fill(lua_State *L) {
    ArtCanvas *c = canvas(L);
    const float x0 = number(L, 2), y0 = number(L, 3), w = number(L, 4), h = number(L, 5);
    luaL_checktype(L, 6, LUA_TFUNCTION);
    float left = 1e9f, top = 1e9f, right = -1e9f, low = -1e9f;
    for (int i = 0; i < 4; i++) {
        const float x = x0 + (i & 1 ? w : 0), y = y0 + (i & 2 ? h : 0), cx = c->to[0] * x + c->to[1] * y + c->to[2], cy = c->to[3] * x + c->to[4] * y + c->to[5];
        left = fminf(left, cx), right = fmaxf(right, cx), top = fminf(top, cy), low = fmaxf(low, cy);
    }
    for (int32_t y = (int32_t)fmaxf(top, 0); y < (int32_t)c->h && (float)y < low; y++)
        for (int32_t x = (int32_t)fmaxf(left, 0); x < (int32_t)c->w && (float)x < right; x++) {
            const float px = (float)x + 0.5f, py = (float)y + 0.5f, lx = c->from[0] * px + c->from[1] * py + c->from[2], ly = c->from[3] * px + c->from[4] * py + c->from[5];
            if (lx < x0 || ly < y0 || lx >= x0 + w || ly >= y0 + h) continue;
            lua_pushvalue(L, 6);
            lua_pushnumber(L, (lua_Number)lx), lua_pushnumber(L, (lua_Number)ly);
            lua_call(L, 2, 2);
            const int top_of = lua_gettop(L);
            if (!lua_isnil(L, top_of - 1)) {
                const ArtInk ink = ink_of(L, top_of - 1, !lua_isnil(L, top_of));
                art_put(c, x, y, ink.ramp < 0 ? ink.color : art_step(c, (uint32_t)ink.ramp, number(L, top_of), x, y));
            }
            lua_pop(L, 2);
        }
    return 0;
}

static float field(lua_State *L, int table, const char *name, float usual) {
    lua_getfield(L, table, name);
    if (!lua_isnil(L, -1) && lua_type(L, -1) != LUA_TNUMBER) luaL_error(L, "%s has to be a number", name);
    const float v = lua_isnil(L, -1) ? usual : number(L, -1);
    lua_pop(L, 1);
    return v;
}
static void only(lua_State *L, int table, const char *const *known, const char *what) {      // an unknown name is a slip of the pen
    lua_pushnil(L);
    while (lua_next(L, table)) {
        lua_pop(L, 1);
        const char *name = lua_type(L, -1) == LUA_TSTRING ? lua_tostring(L, -1) : "a number";
        char list[512] = "";
        size_t used = 0;
        const char *const *k = known;
        for (; *k && strcmp(*k, name) != 0; k++) used += (size_t)snprintf(list + used, sizeof list - used, "%s%s", used ? ", " : "", *k);
        if (!*k) luaL_error(L, "%s has no %s. It has %s", what, name, list);
    }
}
// p:with({ x = 3, y = -10, turn = 30, flip = true, scale = 1 }, function() ... end): an arm, with its shoulder at 0 0.
static int p_with(lua_State *L) {
    static const char *const KNOWN[] = {"x", "y", "turn", "scale", "flip", NULL};
    ArtCanvas *c = canvas(L);
    luaL_checktype(L, 2, LUA_TTABLE), luaL_checktype(L, 3, LUA_TFUNCTION);
    only(L, 2, KNOWN, "p:with");
    float to[6], from[6];
    memcpy(to, c->to, sizeof to), memcpy(from, c->from, sizeof from);
    const float scale = field(L, 2, "scale", 1);
    lua_getfield(L, 2, "flip");
    const bool flip = lua_toboolean(L, -1);
    if (!art_canvas_move(c, field(L, 2, "x", 0), field(L, 2, "y", 0), field(L, 2, "turn", 0), flip ? -scale : scale, scale)) return luaL_error(L, "a scale of nothing shows nothing");
    lua_pushvalue(L, 3);
    lua_call(L, 0, 0);
    memcpy(c->to, to, sizeof to), memcpy(c->from, from, sizeof from);
    return 0;
}
static int p_color(lua_State *L) {                         // what is there: "skin2", or nil
    ArtCanvas *c = canvas(L);
    const float x = number(L, 2), y = number(L, 3), cx = floorf(c->to[0] * x + c->to[1] * y + c->to[2]), cy = floorf(c->to[3] * x + c->to[4] * y + c->to[5]);
    const uint8_t at = cx >= 0 && cy >= 0 && cx < (float)c->w && cy < (float)c->h ? c->px[(size_t)cy * c->w + (size_t)cx] : 0;
    if (!at) return 0;
    const ArtRamp *r = &c->palette->ramps[c->palette->ramp[at]];
    lua_pushfstring(L, "%s%d", r->name, at - r->first + 1);
    return 1;
}
static const luaL_Reg PAINTER[] = {{"box", p_box}, {"oval", p_oval}, {"circle", p_circle}, {"ring", p_ring}, {"limb", p_limb}, {"area", p_area}, {"line", p_line}, {"dot", p_dot}, {"light", p_light},
    {"shade", p_shade}, {"outline", p_outline}, {"clean", p_clean}, {"stamp", p_stamp}, {"fill", p_fill}, {"with", p_with}, {"color", p_color}, {NULL, NULL}};

// ---- numbers that are the same on every computer ----
static int m_sin(lua_State *L) { lua_pushnumber(L, (lua_Number)eng_sinf(number(L, 1) * 0.017453292f)); return 1; }
static int m_cos(lua_State *L) { lua_pushnumber(L, (lua_Number)eng_cosf(number(L, 1) * 0.017453292f)); return 1; }
static int m_angle(lua_State *L) { lua_pushnumber(L, (lua_Number)(eng_atan2f(number(L, 2), number(L, 1)) / 0.017453292f)); return 1; }
static uint32_t scatter(int32_t x, int32_t y, uint32_t seed) {
    uint32_t h = (uint32_t)x * 0x8da6b343u ^ (uint32_t)y * 0xd8163841u ^ seed * 0x9e3779b9u;
    h = (h ^ h >> 16) * 0x7feb352du;
    h = (h ^ h >> 15) * 0x846ca68bu;
    return h ^ h >> 16;
}
static float chance(int32_t x, int32_t y, uint32_t seed) { return (float)(scatter(x, y, seed) >> 8) / 16777216.0f; }
static int m_chance(lua_State *L) {                        // art.chance(n, seed): 0 to 1, always the same for the same n
    lua_pushnumber(L, (lua_Number)chance((int32_t)luaL_checkinteger(L, 1), 77, (uint32_t)luaL_optinteger(L, 2, 1)));
    return 1;
}
static int m_noise(lua_State *L) {                         // 0 to 1, soft: about as wide as 1
    const float x = number(L, 1), y = number(L, 2), fx = floorf(x), fy = floorf(y), u = x - fx, v = y - fy, su = u * u * (3 - 2 * u), sv = v * v * (3 - 2 * v);
    const uint32_t seed = (uint32_t)luaL_optinteger(L, 3, 1);
    const int32_t ix = (int32_t)fx, iy = (int32_t)fy;
    const float a = chance(ix, iy, seed), b = chance(ix + 1, iy, seed), c = chance(ix, iy + 1, seed), d = chance(ix + 1, iy + 1, seed);
    const float top = a + (b - a) * su, low = c + (d - c) * su;
    lua_pushnumber(L, (lua_Number)(top + (low - top) * sv));
    return 1;
}
static const luaL_Reg NUMBERS[] = {{"sin", m_sin}, {"cos", m_cos}, {"angle", m_angle}, {"chance", m_chance}, {"noise", m_noise}, {NULL, NULL}};

// ---- files ----
static int run_file(lua_State *L, const ArtFile *f) {      // leaves what it returned
    char name[128];
    snprintf(name, sizeof name, "@art/%s", f->name);
    if (luaL_loadbufferx(L, f->text, f->bytes, name, "t") != LUA_OK) return lua_error(L);
    lua_call(L, 0, 1);
    return 1;
}
static int l_require(lua_State *L) {
    Art *a = self(L);
    const char *name = luaL_checkstring(L, 1);
    lua_rawgeti(L, LUA_REGISTRYINDEX, a->loaded);
    lua_getfield(L, -1, name);
    if (lua_isboolean(L, -1)) return luaL_error(L, "%s needs itself", name);
    if (!lua_isnil(L, -1)) return 1;
    lua_pop(L, 1);
    for (uint32_t i = 0; i < a->file_count; i++) {
        const size_t n = strlen(name);
        if (strncmp(a->files[i].name, name, n) != 0 || strcmp(a->files[i].name + n, ".lua") != 0) continue;
        lua_pushboolean(L, true);
        lua_setfield(L, -2, name);
        run_file(L, &a->files[i]);
        if (lua_isnil(L, -1)) return luaL_error(L, "art/%s.lua returns nothing", name);
        lua_pushvalue(L, -1);
        lua_setfield(L, -3, name);
        return 1;
    }
    return luaL_error(L, "there is no art/%s.lua", name);
}
static int l_print(lua_State *L) {
    luaL_Buffer b;
    luaL_buffinit(L, &b);
    for (int i = 1, n = lua_gettop(L); i <= n; i++) {
        if (i > 1) luaL_addchar(&b, ' ');
        luaL_tolstring(L, i, NULL);
        luaL_addvalue(&b);
    }
    luaL_pushresult(&b);
    self(L)->host.warn(self(L)->host.context, lua_tostring(L, -1));
    return 0;
}

static int p_setup(lua_State *L) {
    Art *a = self(L);
    static const luaL_Reg libraries[] = {{"_G", luaopen_base}, {"string", luaopen_string}, {"table", luaopen_table}, {"math", luaopen_math}, {"utf8", luaopen_utf8}};
    for (size_t i = 0; i < sizeof libraries / sizeof *libraries; i++) {
        luaL_requiref(L, libraries[i].name, libraries[i].func, 1);
        lua_pop(L, 1);
    }
    static const char *const NO_BASE[] = {"load", "loadfile", "dofile", "collectgarbage"}, *const NO_MATH[] = {"random", "randomseed", "sin", "cos", "tan", "asin", "acos", "atan", "exp", "log"};
    for (size_t i = 0; i < sizeof NO_BASE / sizeof *NO_BASE; i++) lua_pushnil(L), lua_setglobal(L, NO_BASE[i]);
    lua_getglobal(L, "math");                              // no two systems have the same: art.sin, art.chance
    for (size_t i = 0; i < sizeof NO_MATH / sizeof *NO_MATH; i++) lua_pushnil(L), lua_setfield(L, -2, NO_MATH[i]);
    lua_pop(L, 1);
    lua_register(L, "require", l_require);
    lua_register(L, "print", l_print);
    luaL_newlib(L, NUMBERS);
    lua_setglobal(L, "art");
    luaL_newmetatable(L, "art.painter");
    luaL_newlib(L, PAINTER);
    lua_setfield(L, -2, "__index");
    lua_pop(L, 1);
    lua_newtable(L);
    a->loaded = luaL_ref(L, LUA_REGISTRYINDEX);
    if (luaL_loadbufferx(L, a->host.kit, a->host.kit_bytes, "@kit/art.lua", "t") != LUA_OK) return lua_error(L);
    lua_call(L, 0, 0);
    return 0;
}

static bool fail(Art *a, const char *format, ...) __attribute__((format(printf, 2, 3)));
static bool fail(Art *a, const char *format, ...) {
    va_list arguments;
    va_start(arguments, format);
    vsnprintf(a->error, sizeof a->error, format, arguments);
    va_end(arguments);
    return false;
}
static bool guarded(Art *a, lua_CFunction f, void *with) {
    lua_settop(a->L, 0);
    a->steps = 0;
    lua_pushcfunction(a->L, f);
    lua_pushlightuserdata(a->L, with);
    if (lua_pcall(a->L, 1, 0, 0) == LUA_OK) return true;
    const char *text = lua_tostring(a->L, -1);
    fail(a, "%s", text ? text : "an error without a text");
    return false;
}

Art *art_open(const ArtHost *host, const ArtFile *files, uint32_t count) {
    Art *a = calloc(1, sizeof *a);
    if (!a) return NULL;
    a->host = *host, a->files = files, a->file_count = count, a->result = LUA_NOREF;
    a->L = lua_newstate(memory, a, ART_SEED);
    if (a->L) {
        *(Art **)lua_getextraspace(a->L) = a;
        lua_sethook(a->L, on_steps, LUA_MASKCOUNT, STEPS);
        if (guarded(a, p_setup, NULL)) return a;
        host->warn(host->context, a->error);
    }
    art_close(a);
    return NULL;
}
void art_close(Art *a) {
    if (!a) return;
    if (a->L) lua_close(a->L);
    free(a->px), free(a->first), free(a->bands), free(a->rgba), free(a->room);
    free(a);
}
const char *art_error(const Art *a) { return a->error; }
const char *art_name(const Art *a, uint32_t n) { return a->names[n]; }

static bool good_name(const char *name) {
    size_t n = 0;
    for (; name[n]; n++) if (!((name[n] >= 'a' && name[n] <= 'z') || (name[n] >= '0' && name[n] <= '9') || name[n] == '_' || name[n] == '-')) return false;
    return n > 0 && n < 48;
}
static int by_name(const void *a, const void *b) { return strcmp(a, b); }
static int p_read(lua_State *L) {
    Art *a = self(L);
    const ArtFile *f = lua_touserdata(L, 1);
    run_file(L, f);
    if (!lua_istable(L, -1)) return luaL_error(L, "art/%s: it has to end with `return { size = { 32, 48 }, draw = function(p, t) ... end }`. See qge help art", f->name);
    const int table = lua_gettop(L);
    lua_getfield(L, table, "size");
    a->single = !lua_isnil(L, -1);
    if (a->single) {
        const size_t n = strlen(f->name) - 4;
        memcpy(a->names[0], f->name, n < 63 ? n : 63);
        a->names[0][n < 63 ? n : 63] = 0;
        a->count = 1;
    } else {                                               // several, each with its name. Without any `size` the file only helps others
        lua_pushnil(L);
        while (lua_next(L, table)) {
            if (lua_istable(L, -1) && lua_type(L, -2) == LUA_TSTRING) {
                lua_getfield(L, -1, "size");
                if (!lua_isnil(L, -1)) {
                    if (a->count == PICTURES) return luaL_error(L, "art/%s: more than %d pictures in one file", f->name, PICTURES);
                    snprintf(a->names[a->count++], sizeof a->names[0], "%.63s", lua_tostring(L, -3));
                }
                lua_pop(L, 1);
            }
            lua_pop(L, 1);
        }
        qsort(a->names, a->count, sizeof a->names[0], by_name);
    }
    for (uint32_t i = 0; i < a->count; i++)
        if (!good_name(a->names[i])) return luaL_error(L, "art/%s: %s: the name of a picture has small letters, digits, - and _", f->name, a->names[i]);
    lua_pushvalue(L, table);
    a->result = luaL_ref(L, LUA_REGISTRYINDEX);
    return 0;
}
int32_t art_read(Art *a, uint32_t file) {
    luaL_unref(a->L, LUA_REGISTRYINDEX, a->result);
    a->result = LUA_NOREF, a->count = 0, a->file = a->files[file].name;
    return guarded(a, p_read, (void *)(uintptr_t)&a->files[file]) ? (int32_t)a->count : -1;
}

// ---- one picture ----
typedef struct {
    ArtPicture  out;
    float       anchor[2], light[3], pitch, scale, turns[TURNS], length;
    uint32_t    turn_count;
    const void *model;
    ArtFigure   figure;
    int         outline;                                   // 0 none, 1 own, 2 color
    uint8_t     outline_color;
    bool        has_draw, clean;
} Plan;

static uint32_t whole_field(lua_State *L, int table, const char *name, uint32_t usual, uint32_t least, uint32_t most) {
    const float v = field(L, table, name, (float)usual);
    if (v != floorf(v) || v < (float)least || v > (float)most) luaL_error(L, "%s has to be a whole number from %d to %d", name, (int)least, (int)most);
    return (uint32_t)v;
}
static bool flag_field(lua_State *L, int table, const char *name, bool usual) {
    lua_getfield(L, table, name);
    const bool v = lua_isnil(L, -1) ? usual : lua_toboolean(L, -1);
    lua_pop(L, 1);
    return v;
}
static uint32_t list_field(lua_State *L, int table, const char *name, float *to, uint32_t least, uint32_t most) {       // 0: it is not there
    lua_getfield(L, table, name);
    if (lua_isnil(L, -1)) { lua_pop(L, 1); return 0; }
    const lua_Unsigned n = lua_istable(L, -1) ? lua_rawlen(L, -1) : 0;
    if (n < least || n > most) luaL_error(L, "%s has to be a list of %d%s numbers, such as { 32, 48 }", name, (int)least, least == most ? "" : " or more");
    for (lua_Unsigned i = 0; i < n; i++) {
        lua_rawgeti(L, -1, (lua_Integer)i + 1);
        to[i] = number(L, -1);
        lua_pop(L, 1);
    }
    lua_pop(L, 1);
    return (uint32_t)n;
}

static void read_palette(lua_State *L, int table) {
    Art *a = self(L);
    char why[ART_WHY];
    lua_getfield(L, table, "palette");
    if (lua_isnil(L, -1)) {
        if (!a->host.palette.ramp_count) luaL_error(L, "there are no colours. Write `palette = { skin = \"#6b3a4a #c98a6b #f2c89b\" }`, dark to bright, or a [palette] into style.txt");
        a->palette = a->host.palette;
    } else {
        art_palette_clear(&a->palette);
        if (lua_type(L, -1) == LUA_TSTRING) {
            size_t n;
            const char *text = lua_tolstring(L, -1, &n);
            if (!art_palette_add(&a->palette, "color", 5, text, n, why)) luaL_error(L, "palette: %s", why);
        } else {
            if (!lua_istable(L, -1)) luaL_error(L, "palette is a text with colours, or a table of ramps, each with a name");
            static char names[ART_RAMPS][ART_NAME];        // sorted, for a table of Lua has no order
            uint32_t count = 0;
            const int from = lua_gettop(L);
            lua_pushnil(L);
            while (lua_next(L, from)) {
                if (lua_type(L, -2) != LUA_TSTRING || lua_type(L, -1) != LUA_TSTRING) luaL_error(L, "each ramp of palette is written name = \"#6b3a4a #c98a6b\"");
                if (count == ART_RAMPS) luaL_error(L, "palette has more than %d ramps", ART_RAMPS);
                if (lua_rawlen(L, -2) >= ART_NAME) luaL_error(L, "the name of a ramp has at most %d letters", ART_NAME - 1);
                snprintf(names[count++], ART_NAME, "%s", lua_tostring(L, -2));
                lua_pop(L, 1);
            }
            qsort(names, count, ART_NAME, by_name);
            for (uint32_t i = 0; i < count; i++) {
                size_t n;
                lua_getfield(L, from, names[i]);
                const char *text = lua_tolstring(L, -1, &n);
                if (!art_palette_add(&a->palette, names[i], strlen(names[i]), text, n, why)) luaL_error(L, "palette: %s: %s", names[i], why);
                lua_pop(L, 1);
            }
            if (!count) luaL_error(L, "palette is empty");
        }
    }
    lua_pop(L, 1);
}

static uint32_t material(lua_State *L, const ModelBlob *m, const char *name, const char *where) {
    const ModelPart *parts = (const ModelPart *)(const void *)((const char *)m + m->parts);
    char list[512] = "";
    size_t used = 0;
    for (uint32_t i = 0; i < m->part_count; i++) {
        if (strcmp(parts[i].name, name) == 0) return i;
        if (used < sizeof list - 40) used += (size_t)snprintf(list + used, sizeof list - used, "%s%s", i ? ", " : "", parts[i].name);
    }
    return (uint32_t)luaL_error(L, "%s: the model has no material %s. It has %s", where, name, list);
}
static void read_figure(lua_State *L, int table, Plan *p) {
    Art *a = self(L);
    static const char *const ONLY[] = {"clip", "turns", "pitch", "inks", "keep", "lines"};
    lua_getfield(L, table, "model");
    if (lua_isnil(L, -1)) {
        for (size_t i = 0; i < sizeof ONLY / sizeof *ONLY; i++) {
            lua_getfield(L, table, ONLY[i]);
            if (!lua_isnil(L, -1)) luaL_error(L, "%s says something about a model, and there is no `model`", ONLY[i]);
            lua_pop(L, 1);
        }
        lua_pop(L, 1);
        return;
    }
    const char *name = luaL_checkstring(L, -1);
    const ModelBlob *m = p->model = a->host.model(a->host.context, name);
    if (!m) luaL_error(L, "model = \"%s\": there is no art/models/%s.glb, or it cannot be used", name, name);
    p->figure = (ArtFigure){.model = m, .clip = -1, .pitch = field(L, table, "pitch", 0), .lines = flag_field(L, table, "lines", true)};
    memset(p->figure.ramp, -1, sizeof p->figure.ramp);
    p->scale = field(L, table, "pixels", a->host.pixels);
    if (!(p->scale > 0)) luaL_error(L, "say how many pixels a metre has: `pixels = 24` here, or in style.txt for all");
    p->turn_count = list_field(L, table, "turns", p->turns, 1, TURNS);
    if (!p->turn_count) p->turns[0] = 90, p->turn_count = 1;
    lua_getfield(L, table, "clip");
    if (!lua_isnil(L, -1)) {
        const char *clip = luaL_checkstring(L, -1);
        const ModelClip *clips = (const ModelClip *)(const void *)((const char *)m + m->clips);
        if ((p->figure.clip = art_figure_clip(m, clip)) < 0) {
            char list[512] = "";
            size_t used = 0;
            for (uint32_t i = 0; i < m->clip_count && used < sizeof list - 40; i++) used += (size_t)snprintf(list + used, sizeof list - used, "%s%s", i ? ", " : "", clips[i].name);
            luaL_error(L, "clip = \"%s\": %s has %s", clip, name, m->clip_count ? list : "no animations");
        }
        p->length = (float)(clips[p->figure.clip].frames - 1) / MODEL_CLIP_HZ;
    }
    lua_getfield(L, table, "inks");
    if (!lua_isnil(L, -1)) {
        luaL_checktype(L, -1, LUA_TTABLE);
        const int from = lua_gettop(L);
        lua_pushnil(L);
        while (lua_next(L, from)) {
            const char *of = lua_type(L, -2) == LUA_TSTRING ? lua_tostring(L, -2) : "", *ramp = luaL_checkstring(L, -1);
            const int32_t r = art_palette_find(&a->palette, ramp, strlen(ramp));
            const uint32_t part = material(L, m, of, "inks");
            if (r < 0) luaL_error(L, "inks: %s = \"%s\": the palette has no such ramp", of, ramp);
            p->figure.ramp[part] = (int8_t)r;
            lua_pop(L, 1);
        }
    }
    lua_getfield(L, table, "keep");
    if (!lua_isnil(L, -1)) {
        luaL_checktype(L, -1, LUA_TTABLE);
        for (lua_Unsigned i = 1; i <= lua_rawlen(L, -1); i++) {
            lua_rawgeti(L, -1, (lua_Integer)i);
            p->figure.keep |= 1u << material(L, m, luaL_checkstring(L, -1), "keep");
            lua_pop(L, 1);
        }
    }
    lua_pop(L, 4);
}

static int p_plan(lua_State *L) {
    static const char *const KNOWN[] = {"size", "draw", "frames", "loop", "anchor", "palette", "outline", "light", "dither", "columns", "clean", "model", "clip", "turns", "pitch", "pixels", "inks", "keep", "lines", NULL};
    Art *a = self(L);
    Plan *p = lua_touserdata(L, 1);
    lua_rawgeti(L, LUA_REGISTRYINDEX, a->result);
    if (!a->single) lua_getfield(L, -1, p->out.name);
    const int table = lua_gettop(L);
    only(L, table, KNOWN, "a picture");
    read_palette(L, table);
    a->canvas.palette = &a->palette;
    float size[2];
    if (list_field(L, table, "size", size, 2, 2) != 2 || size[0] != floorf(size[0]) || size[1] != floorf(size[1]) || size[0] < 1 || size[1] < 1 || size[0] > ART_SIDE || size[1] > ART_SIDE)
        return luaL_error(L, "size is the width and the height of one picture in pixels, whole numbers up to %d", ART_SIDE);
    p->out.w = (uint32_t)size[0], p->out.h = (uint32_t)size[1];
    p->out.frames = whole_field(L, table, "frames", 1, 1, ART_FRAMES);
    p->out.loop = flag_field(L, table, "loop", false);
    read_figure(L, table, p);
    const uint32_t most = ART_SHEET / p->out.w, usual = p->turn_count > 1 || p->out.frames <= 8 ? p->out.frames : 8;
    p->out.columns = whole_field(L, table, "columns", usual < most ? usual : most, 1, most);
    if (p->turn_count > 1 && p->out.columns != p->out.frames) return luaL_error(L, "with more than one turn each has a row, so `columns` is %d", (int)p->out.frames);
    p->out.rows = (p->out.frames + p->out.columns - 1) / p->out.columns * (p->turn_count ? p->turn_count : 1);
    if (p->out.rows * p->out.h > ART_SHEET) return luaL_error(L, "the whole sheet would be higher than %d pixels", ART_SHEET);
    if (!list_field(L, table, "anchor", p->anchor, 2, 2)) p->anchor[0] = floorf(size[0] / 2), p->anchor[1] = size[1];
    if (!list_field(L, table, "light", p->light, 2, 3)) memcpy(p->light, a->host.light, sizeof p->light);
    if (p->light[0] == 0 && p->light[1] == 0 && p->light[2] == 0) p->light[0] = -0.5f, p->light[1] = -0.7f;
    if (p->light[2] == 0) p->light[2] = 0.6f * sqrtf(p->light[0] * p->light[0] + p->light[1] * p->light[1]);
    a->canvas.dither = flag_field(L, table, "dither", false);
    p->clean = flag_field(L, table, "clean", false);
    lua_getfield(L, table, "outline");
    if (lua_isnil(L, -1) && a->host.outline[0]) lua_pop(L, 1), lua_pushstring(L, a->host.outline);
    if (lua_toboolean(L, -1)) {
        p->outline = lua_type(L, -1) == LUA_TSTRING && strcmp(lua_tostring(L, -1), "own") == 0 ? 1 : 2;
        if (p->outline == 2 && lua_type(L, -1) != LUA_TSTRING) return luaL_error(L, "outline is \"own\", for the darkest colour of what it goes around, or a colour such as \"ink1\"");
        if (p->outline == 2) p->outline_color = ink_of(L, lua_gettop(L), false).color;
    }
    lua_getfield(L, table, "draw");
    p->has_draw = lua_isfunction(L, -1);
    if (!lua_isnil(L, -1) && !p->has_draw) return luaL_error(L, "draw is a function: function(p, t, frame) ... end");
    if (!p->has_draw && !p->model) return luaL_error(L, "nobody draws it: give it a `draw` or a `model`");
    return 0;
}

typedef struct { float t, turn; uint32_t frame; } Moment;
static int p_draw(lua_State *L) {
    Art *a = self(L);
    const Moment *m = lua_touserdata(L, 1);
    lua_rawgeti(L, LUA_REGISTRYINDEX, a->result);
    if (!a->single) lua_getfield(L, -1, a->names[m->frame >> 16]);
    lua_getfield(L, -1, "draw");
    lua_newuserdatauv(L, 1, 0);
    luaL_setmetatable(L, "art.painter");
    lua_pushnumber(L, (lua_Number)m->t);
    lua_pushinteger(L, (lua_Integer)(m->frame & 0xFFFF));
    lua_pushnumber(L, (lua_Number)m->turn);
    lua_call(L, 4, 0);
    return 0;
}

static bool grow(void **p, size_t bytes) {
    void *new = realloc(*p, bytes ? bytes : 1);
    if (new) *p = new;
    return new != NULL;
}
static uint32_t differ(const uint8_t *a, const uint8_t *b, size_t n) {
    uint32_t count = 0;
    for (size_t i = 0; i < n; i++) count += a[i] != b[i];
    return count;
}
static void warn(Art *a, const char *format, ...) __attribute__((format(printf, 2, 3)));
static void warn(Art *a, const char *format, ...) {
    char text[512];
    va_list arguments;
    va_start(arguments, format);
    vsnprintf(text, sizeof text, format, arguments);
    va_end(arguments);
    a->host.warn(a->host.context, text);
}

bool art_picture(Art *a, uint32_t n, ArtPicture *out) {
    Plan p = {0};
    snprintf(p.out.name, sizeof p.out.name, "%s", a->names[n]);
    if (!guarded(a, p_plan, &p)) {
        char why[sizeof a->error];
        memcpy(why, a->error, sizeof why);
        return fail(a, "art/%s: %s%s%.900s", a->file, a->single ? "" : p.out.name, a->single ? "" : ": ", why);
    }
    const uint32_t w = p.out.w, h = p.out.h, sheet_w = w * p.out.columns, sheet_h = h * p.out.rows, turns = p.turn_count ? p.turn_count : 1, all = p.out.frames * turns;
    const size_t pixels = (size_t)w * h, triangles = p.model ? ((const ModelBlob *)p.model)->index_count / 3 : 0;
    a->room_bytes = p.model ? art_figure_bytes(p.model, w, h) : 0;
    if (!grow((void **)&a->px, pixels * all) || !grow((void **)&a->rgba, (size_t)sheet_w * sheet_h * 4) || !grow((void **)&a->bands, triangles) || !grow(&a->room, a->room_bytes)) return fail(a, "art/%s: not enough memory", a->file);
    memset(a->rgba, 0, (size_t)sheet_w * sheet_h * 4);
    const bool dither = a->canvas.dither;
    uint32_t spilled[4] = {0}, spill_frame[4] = {0}, empty = 0;
    for (uint32_t i = 0; i < all; i++) {
        const uint32_t frame = i % p.out.frames, row = i / p.out.columns;
        const float t = p.out.frames == 1 ? 0 : (float)frame / (float)(p.out.loop ? p.out.frames : p.out.frames - 1);
        uint8_t *px = a->px + pixels * i;
        art_canvas_start(&a->canvas, &a->palette, w, h, px, p.anchor[0], p.anchor[1], p.light);
        a->canvas.dither = dither;
        if (p.model) {
            if (frame == 0) memset(a->bands, 255, triangles);
            p.figure.seconds = t * p.length, p.figure.turn = p.turns[i / p.out.frames], p.figure.scale = p.scale, p.figure.bands = a->bands;
            if (!art_figure(&a->canvas, &p.figure, a->room, a->room_bytes)) return fail(a, "art/%s: %s: the model cannot be drawn", a->file, p.out.name);
        }
        if (p.has_draw) {
            Moment m = {t, p.turns[i / p.out.frames], (n << 16) | frame};
            a->drawing = true;
            const bool fine = guarded(a, p_draw, &m);
            a->drawing = false;
            if (!fine) return false;
        }
        if (p.clean) art_clean(&a->canvas, NULL);
        if (p.outline) art_outline(&a->canvas, p.outline == 2 ? p.outline_color : 0);
        uint32_t filled = 0;
        for (size_t k = 0; k < pixels; k++) filled += px[k] != 0;
        empty += filled == 0;
        for (int k = 0; k < 4; k++) if (a->canvas.spilled[k] > spilled[k]) spilled[k] = a->canvas.spilled[k], spill_frame[k] = i;
        art_smooth(px, w, h, &a->palette, a->rgba + (size_t)row * h * sheet_w + (size_t)(i % p.out.columns) * w, sheet_w);
    }
    // What nobody sees in a sheet of small pictures.
    static const char *const SIDES[] = {"left", "right", "upper", "lower"};
    for (int k = 0; k < 4; k++) if (spilled[k]) warn(a, "%s: picture %u reaches %u pixel%s beyond the %s edge, where it is cut off. Make `size` larger, or move `anchor`", p.out.name, spill_frame[k], spilled[k], spilled[k] == 1 ? "" : "s", SIDES[k]);
    if (empty) warn(a, "%s: %u of %u pictures %s empty", p.out.name, empty, all, empty == 1 ? "is" : "are");
    if (p.out.loop && p.out.frames > 2) {
        uint32_t most = 0;
        for (uint32_t i = 1; i < p.out.frames; i++) { const uint32_t d = differ(a->px + pixels * i, a->px + pixels * (i - 1), pixels); most = d > most ? d : most; }
        const uint32_t jump = differ(a->px, a->px + pixels * (p.out.frames - 1), pixels);
        if (jump > most * 3 / 2 + 4) warn(a, "%s: the loop jumps: from the last picture to the first %u pixels change, and never more than %u between others. What moves has to come back at t = 1, as art.wave(t) does", p.out.name, jump, most);
    }
    uint32_t same = 0;
    for (uint32_t i = 1; i < p.out.frames; i++) same += differ(a->px + pixels * i, a->px + pixels * (i - 1), pixels) == 0;
    if (p.out.frames > 1 && same == p.out.frames - 1) warn(a, "%s: all %u pictures are the same", p.out.name, p.out.frames);
    p.out.rgba = a->rgba;
    *out = p.out;
    return true;
}
