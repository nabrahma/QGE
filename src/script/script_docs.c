// game.docs and game.stamps: every kind of paper and every stamp as plain tables, checked once per load and copied out of Lua.
#include "script/script_private.h"
#include "lauxlib.h"
#include <stdio.h>
#include <string.h>

enum { TEXT_SIZE_MAX = 512 };   // document units
typedef struct {
    lua_State  *L;
    const char *file;
    DocSet     *docs;
    char        at[160];                             // `document "slip", item 2 (field "request")`
} Reader;

static void fail(const Reader *r, const char *key, const char *what) {
    luaL_error(r->L, "%s: %s: %s%s%s", r->file, r->at, key, *key ? " " : "", what);
}

// `value` is already on the stack; `key` is only for the message.
static lua_Integer whole_number(const Reader *r, const char *key, int value, lua_Integer min, lua_Integer max) {
    char what[96];
    if (!lua_isinteger(r->L, value)) {
        if (lua_isnil(r->L, value)) fail(r, key, "is missing");
        if (lua_type(r->L, value) == LUA_TNUMBER) snprintf(what, sizeof what, "must be a whole number, got %g", lua_tonumber(r->L, value));
        else snprintf(what, sizeof what, "must be a whole number, got a %s", luaL_typename(r->L, value));
        fail(r, key, what);
    }
    lua_Integer n = lua_tointeger(r->L, value);
    if (n < min || n > max) {
        snprintf(what, sizeof what, "must be from %lld to %lld, got %lld", (long long)min, (long long)max, (long long)n);
        fail(r, key, what);
    }
    return n;
}

static int32_t number_field(const Reader *r, int table, const char *key, int32_t min, int32_t max) {
    lua_getfield(r->L, table, key);
    int32_t n = (int32_t)whole_number(r, key, -1, min, max);
    lua_pop(r->L, 1);
    return n;
}

// On top of the stack: 0xRRGGBBAA, or "#rrggbb" as in a file.
static uint32_t color_value(const Reader *r, const char *key) {
    if (lua_type(r->L, -1) != LUA_TSTRING) return (uint32_t)whole_number(r, key, -1, 0, UINT32_MAX);
    const Prop color = {.name = key, .kind = PROP_COLOR};
    PropValue v;
    char why[WORLD_WHY];
    size_t bytes;
    const char *text = lua_tolstring(r->L, -1, &bytes);
    if (!prop_from_text(&color, text, (uint32_t)bytes, &v, why)) fail(r, "", why);
    return (uint32_t)v.n[0];
}
static uint32_t color_field(const Reader *r, int table, const char *key) {
    lua_getfield(r->L, table, key);
    const uint32_t color = color_value(r, key);
    lua_pop(r->L, 1);
    return color;
}

static bool has(lua_State *L, int table, const char *key) {
    bool found = lua_getfield(L, table, key) != LUA_TNIL;
    lua_pop(L, 1);
    return found;
}

static const char *keep_text(const Reader *r, const char *text, size_t bytes) {
    const char *kept = docs_keep(r->docs, text, bytes);
    if (!kept) fail(r, "", DOC_STRINGS_FULL);
    return kept;
}

// Names are looked up by hash and stored in saves, so they are short, never empty and hold no zero byte.
static const char *checked_text(const Reader *r, const char *key, int value, bool is_name, size_t *bytes) {
    char what[96];
    if (lua_type(r->L, value) != LUA_TSTRING) {
        snprintf(what, sizeof what, "must be a text, got a %s", luaL_typename(r->L, value));
        fail(r, key, what);
    }
    const char *text = lua_tolstring(r->L, value, bytes);
    size_t limit = is_name ? SCRIPT_NAME_MAX : SCRIPT_LINE_MAX;
    if (is_name && *bytes == 0) fail(r, key, "must not be empty");
    if (*bytes > limit) {
        snprintf(what, sizeof what, "is %zu bytes long, the limit is %zu", *bytes, limit);
        fail(r, key, what);
    }
    if (memchr(text, 0, *bytes)) fail(r, key, "holds a zero byte");
    if (!utf8_valid(text, *bytes)) fail(r, key, "is not valid UTF-8: save the file as UTF-8");
    return text;
}

static void only_these_keys(const Reader *r, int table, const char *const *allowed) {
    uint32_t count;
    const Key *keys = sorted_keys(r->L, table, &count);
    if (!keys) fail(r, "", lua_tostring(r->L, -1));
    uint32_t words = 0;
    while (allowed[words]) words++;
    for (uint32_t i = 0; i < count; i++) {
        bool known = false;
        for (uint32_t k = 0; k < words && keys[i].is_text; k++) known |= strcmp(allowed[k], keys[i].text) == 0;
        if (known) continue;
        char what[96];
        const int32_t near = keys[i].is_text ? nearest_word(keys[i].text, keys[i].bytes, allowed, words) : -1;
        if (near >= 0) snprintf(what, sizeof what, "unknown key \"%.40s\". Did you mean %s?", keys[i].text, allowed[near]);
        else if (keys[i].is_text) snprintf(what, sizeof what, "unknown key \"%.40s\"", keys[i].text);
        else snprintf(what, sizeof what, "unknown key [%lld]", (long long)keys[i].number);
        fail(r, "", what);
    }
    keys_drop(r->L, keys);
}

// Two numbers that are one property in a file have a name each in Lua: at = 40 60 is x = 40, y = 60. And one property stands behind the
// word that says what an item is: { field = "request" } is [field] with name = request.
static const char *lua_name(const DocBlock *b, uint32_t prop, uint32_t part) {
    const Prop *p = &b->table.props[prop];
    if (b->lua && prop == b->carries) return b->lua;
    if (p->kind != PROP_PAIR) return p->name;
    return strcmp(p->name, "at") == 0 ? part ? "y" : "x" : strcmp(p->name, "to") == 0 ? part ? "to_y" : "to_x" : part ? "h" : "w";
}

static void read_value(const Reader *r, const DocBlock *b, uint32_t prop, const DocDef *doc, int table, DocPart *part) {
    lua_State *L = r->L;
    const Prop *p = &b->table.props[prop];
    PropValue v = {0};
    size_t bytes;
    char why[WORLD_WHY];
    for (uint32_t k = 0; k < (p->kind == PROP_PAIR ? 2 : 1); k++) {
        const char *key = lua_name(b, prop, k);
        if (lua_getfield(L, table, key) == LUA_TNIL) {
            if (prop < b->needed || k) fail(r, key, "is missing");
            lua_pop(L, 1);
            return;
        }
        switch (p->kind) {
        case PROP_WHOLE:
        case PROP_PAIR: {
            const bool place = doc && (p->at == offsetof(DocPart, at) || p->at == offsetof(DocPart, to));
            const lua_Integer high = p->high >= 2147483648.0f ? INT32_MAX : (lua_Integer)p->high;       // a float cannot say it
            v.n[k] = (double)whole_number(r, key, -1, (lua_Integer)p->low, place ? k ? doc->h : doc->w : high);
            break;
        }
        case PROP_COLOR: v.n[0] = color_value(r, key); break;
        case PROP_YES_NO:
            if (!lua_isboolean(L, -1)) fail(r, key, "must be true or false");
            v.n[0] = lua_toboolean(L, -1);
            break;
        default:
            v.text = checked_text(r, key, -1, p->at == offsetof(DocPart, name) || p->kind == PROP_CHOICE, &bytes);
            v.bytes = (uint32_t)bytes;
            if (p->kind == PROP_ASSET && !prop_check(p, &v, why)) fail(r, "", why);
            if (p->kind == PROP_CHOICE && !prop_check(p, &v, why)) fail(r, "", why);
        }
        if (p->kind != PROP_PAIR || k) prop_store(p, part, &v);    // while the text is on the stack
        lua_pop(L, 1);
    }
}

// Every property of the block, and nothing but those and what is in `more`.
static void read_part(const Reader *r, DocBlockKind kind, const DocDef *doc, int table, const char *const *more, DocPart *part) {
    const DocBlock *b = &DOC_BLOCK[kind];
    const char *allowed[24];
    uint32_t count = 0;
    for (uint32_t i = 0; i < b->table.count; i++)
        for (uint32_t k = 0; k < (b->table.props[i].kind == PROP_PAIR ? 2 : 1); k++) allowed[count++] = lua_name(b, i, k);
    while (*more) allowed[count++] = *more++;
    allowed[count] = NULL;
    only_these_keys(r, table, allowed);
    doc_part_start(part, kind);
    for (uint32_t i = 0; i < b->table.count; i++) read_value(r, b, i, doc, table, part);
}

static void read_item(Reader *r, const DocDef *doc, int item) {
    lua_State *L = r->L;
    static const char *const none[] = {NULL};
    char why[WORLD_WHY];
    DocPart part;
    if (!lua_istable(L, item)) fail(r, "", "must be a table");
    int kind = -1, found = 0;
    for (int k = 0; k <= DOC_PICTURE; k++)
        if (has(L, item, DOC_BLOCK[k].lua)) kind = k, found++;
    if (found != 1) fail(r, "", "needs exactly one of text, field, region, box, line and picture");
    const size_t used = strlen(r->at);
    if (kind == DOC_BOX || kind == DOC_LINE || kind == DOC_PICTURE) {
        snprintf(r->at + used, sizeof r->at - used, " (%s)", DOC_BLOCK[kind].lua);
    } else {
        size_t bytes;
        lua_getfield(L, item, DOC_BLOCK[kind].lua);
        snprintf(r->at + used, sizeof r->at - used, " (%s \"%.40s\")", DOC_BLOCK[kind].lua, checked_text(r, DOC_BLOCK[kind].lua, -1, kind != DOC_TEXT, &bytes));
        lua_pop(L, 1);
    }
    read_part(r, (DocBlockKind)kind, doc, item, none, &part);
    if (!doc_item(r->docs, (DocBlockKind)kind, &part, why)) fail(r, "", why);
}

// A list without gaps is on the stack. Pushes nothing.
static uint32_t list_length(const Reader *r, const char *key) {
    lua_State *L = r->L;
    if (!lua_istable(L, -1)) fail(r, key, "must be a list");
    uint32_t count;
    const Key *keys = sorted_keys(L, -1, &count);
    if (!keys) fail(r, key, lua_tostring(L, -1));
    for (uint32_t i = 0; i < count; i++)
        if (keys[i].is_text || keys[i].number != (lua_Integer)i + 1) fail(r, key, "must be a list without gaps: { {...}, {...} }");
    keys_drop(L, keys);
    return count;
}

static void read_items(Reader *r, const DocDef *doc, const char *title, int table) {
    lua_State *L = r->L;
    if (lua_getfield(L, table, "items") != LUA_TNIL) {             // none: a blank sheet
        const uint32_t count = list_length(r, "items");
        for (uint32_t i = 0; i < count; i++) {
            lua_rawgeti(L, -1, (lua_Integer)i + 1);
            snprintf(r->at, sizeof r->at, "%s, item %u", title, (unsigned)i + 1);
            read_item(r, doc, lua_absindex(L, -1));
            lua_pop(L, 1);
        }
    }
    lua_pop(L, 1);
}

static void read_doc(Reader *r, const Key *name, int table) {
    lua_State *L = r->L;
    static const char *const more[] = {"items", "pages", NULL}, *const of_page[] = {"items", NULL};
    char title[SCRIPT_NAME_MAX + 16], side[SCRIPT_NAME_MAX + 48], why[WORLD_WHY];
    DocPart part;
    size_t bytes;
    snprintf(r->at, sizeof r->at, "game.docs");
    if (!name->is_text) fail(r, "", "the name of a document must be a text");
    push_key(L, name);
    const char *text = checked_text(r, "the name of a document", -1, true, &bytes);       // stays below, so that it stays alive
    snprintf(title, sizeof title, "document \"%s\"", text);
    snprintf(r->at, sizeof r->at, "%s", title);
    if (!lua_istable(L, table)) fail(r, "", "must be a table");
    read_part(r, DOC_PAPER, NULL, table, more, &part);
    if (!doc_begin(r->docs, text, true, &part, why)) fail(r, "", why);
    const DocDef *doc = &r->docs->docs[r->docs->doc_count - 1];
    if (lua_getfield(L, table, "pages") == LUA_TNIL) {
        read_items(r, doc, title, table);
    } else {
        if (has(L, table, "items")) fail(r, "", "has items and pages. Every page has its own items: pages = { { items = { ... } }, { items = { ... } } }");
        const uint32_t count = list_length(r, "pages");
        for (uint32_t i = 0; i < count; i++) {
            lua_rawgeti(L, -1, (lua_Integer)i + 1);
            snprintf(side, sizeof side, "%s, page %u", title, (unsigned)i + 1);
            snprintf(r->at, sizeof r->at, "%s", side);
            if (!lua_istable(L, -1)) fail(r, "", "must be a table, such as { items = { ... } }");
            read_part(r, DOC_PAGE, NULL, lua_absindex(L, -1), of_page, &part);
            if (!doc_page(r->docs, i == 0, &part, why)) fail(r, "", why);
            read_items(r, doc, side, lua_absindex(L, -1));
            lua_pop(L, 1);
        }
    }
    lua_pop(L, 2);
}

void docs_read(lua_State *L, int index, const char *file, DocSet *docs) {
    Reader r = {.L = L, .file = file, .docs = docs, .at = "game.docs"};
    memset(docs, 0, sizeof *docs);
    index = lua_absindex(L, index);
    luaL_checkstack(L, 16, "game.docs");
    if (!lua_istable(L, index)) fail(&r, "", "must be a table with every kind of paper");
    uint32_t count;
    const Key *names = sorted_keys(L, index, &count);
    if (!names) fail(&r, "", lua_tostring(L, -1));
    for (uint32_t i = 0; i < count; i++) {
        push_key(L, &names[i]);
        lua_rawget(L, index);
        read_doc(&r, &names[i], lua_absindex(L, -1));
        lua_pop(L, 1);
    }
    keys_drop(L, names);
}

// The name of an image at `value`, kept.
static const char *image_name(const Reader *r, const char *key, int value) {
    size_t bytes;
    char what[64];
    const char *text = checked_text(r, key, value, true, &bytes);
    if (bytes >= ASSET_NAME) snprintf(what, sizeof what, "is longer than %d bytes", ASSET_NAME - 1), fail(r, key, what);
    r->docs->pictures = true;
    return keep_text(r, text, bytes);
}

// ---- game.stamps ----
// Prints and saves know a stamp by a number that comes from its name. The two that every game had before keep theirs.
static uint16_t stamp_number(const char *name) {
    if (strcmp(name, "connect") == 0) return TOOL_CONNECT;
    if (strcmp(name, "refuse") == 0) return TOOL_REFUSE;
    const uint32_t h = hash_name(name);
    const uint16_t n = (uint16_t)(h ^ h >> 16);
    return n > TOOL_REFUSE ? n : (uint16_t)(n + TOOL_REFUSE + 1);
}

static void read_stamp(Reader *r, const Key *name, int table) {
    static const char *const allowed[] = {"text", "color", "size", "w", "h", "frame", "key", "picture", NULL};
    static const char *const frames[] = {[FRAME_DOUBLE] = "double", [FRAME_SINGLE] = "single", [FRAME_NONE] = "none"};
    lua_State *L = r->L;
    DocSet *docs = r->docs;
    size_t bytes;
    snprintf(r->at, sizeof r->at, "game.stamps");
    if (!name->is_text) fail(r, "", "every stamp needs a name, such as { approved = { text = \"APPROVED\" } }");
    push_key(L, name);
    const char *text = checked_text(r, "the name of a stamp", -1, true, &bytes);
    snprintf(r->at, sizeof r->at, "stamp \"%s\"", text);
    if (!lua_istable(L, table)) fail(r, "", "must be a table");
    only_these_keys(r, table, allowed);
    if (docs->stamp_count == STAMP_KINDS) fail(r, "", "game.stamps has more than 32 stamps");
    StampDef *s = &docs->stamps[docs->stamp_count];
    *s = (StampDef){.name = keep_text(r, text, bytes), .number = stamp_number(text), .frame = FRAME_SINGLE, .size = STAMP_SIZE, .color = 0x26335CEB};
    lua_pop(L, 1);
    for (uint32_t i = 0; i < docs->stamp_count; i++)
        if (docs->stamps[i].number == s->number) fail(r, "", "please rename it, the engine cannot tell its name from another one");
    s->text = s->name;
    if (has(L, table, "text")) {
        lua_getfield(L, table, "text");
        text = checked_text(r, "text", -1, true, &bytes);
        s->text = keep_text(r, text, bytes);
        lua_pop(L, 1);
    }
    if (has(L, table, "picture")) {
        lua_getfield(L, table, "picture");
        s->picture = image_name(r, "picture", -1);
        s->frame = FRAME_NONE, s->color = 0xFFFFFFFF;              // as it was painted
        lua_pop(L, 1);
    }
    if (has(L, table, "color")) s->color = color_field(r, table, "color");
    if (has(L, table, "size")) s->size = number_field(r, table, "size", 8, TEXT_SIZE_MAX);
    s->h = has(L, table, "h") ? number_field(r, table, "h", 8, DOC_SIDE_MAX) : s->size * STAMP_HEIGHT / STAMP_SIZE;
    if (has(L, table, "w")) s->w = number_field(r, table, "w", 8, DOC_SIDE_MAX);
    if (has(L, table, "frame")) {
        lua_getfield(L, table, "frame");
        text = checked_text(r, "frame", -1, true, &bytes);
        s->frame = 0;
        for (uint8_t i = FRAME_DOUBLE; i <= FRAME_NONE; i++)
            if (strcmp(text, frames[i]) == 0) s->frame = i;
        if (!s->frame) fail(r, "frame", "must be \"single\", \"double\" or \"none\"");
        lua_pop(L, 1);
    }
    if (has(L, table, "key")) s->key = (uint8_t)number_field(r, table, "key", 1, 9);
    for (uint32_t i = 0; i < docs->stamp_count && s->key; i++)
        if (docs->stamps[i].key == s->key) fail(r, "key", "is taken by another stamp");
    docs->stamp_count++;
}

void stamps_read(lua_State *L, int index, const char *file, DocSet *docs) {
    Reader r = {.L = L, .file = file, .docs = docs, .at = "game.stamps"};
    index = lua_absindex(L, index);
    if (lua_isnil(L, index)) return;
    luaL_checkstack(L, 16, "game.stamps");
    if (!lua_istable(L, index)) fail(&r, "", "must be a table, such as { approved = { text = \"APPROVED\" } }");
    uint32_t count, taken = 0;
    const Key *names = sorted_keys(L, index, &count);
    if (!names) fail(&r, "", lua_tostring(L, -1));
    for (uint32_t i = 0; i < count; i++) {
        push_key(L, &names[i]);
        lua_rawget(L, index);
        read_stamp(&r, &names[i], lua_absindex(L, -1));
        lua_pop(L, 1);
    }
    keys_drop(L, names);
    for (uint32_t i = 0; i < docs->stamp_count; i++) taken |= 1u << docs->stamps[i].key;
    for (uint32_t i = 0, key = 1; i < docs->stamp_count; i++) {     // the others get what is free, by name
        if (docs->stamps[i].key) continue;
        while (key <= 9 && taken >> key & 1) key++;
        if (key > 9) break;
        docs->stamps[i].key = (uint8_t)key++;
    }
}

// ---- game.desk ----
static void read_area(Reader *r, int table) {
    static const char *const allowed[] = {"name", "x", "y", "w", "h", "small", NULL};
    lua_State *L = r->L;
    DeskDef *desk = &r->docs->desk;
    if (!lua_istable(L, table)) fail(r, "", "must be a table, such as { name = \"counter\", x = 0, y = 0, w = 1920, h = 400, small = 0.4 }");
    only_these_keys(r, table, allowed);
    if (desk->area_count == DESK_AREAS) fail(r, "", "a desk has at most 8 areas");
    size_t bytes;
    if (!has(L, table, "name")) fail(r, "name", "is missing");
    lua_getfield(L, table, "name");
    const char *name = checked_text(r, "name", -1, true, &bytes);
    DeskArea *a = &desk->areas[desk->area_count];
    *a = (DeskArea){.name = keep_text(r, name, bytes), .share = SHARE_ONE};
    lua_pop(L, 1);
    a->x = number_field(r, table, "x", 0, DOC_SIDE_MAX);
    a->y = number_field(r, table, "y", 0, DOC_SIDE_MAX);
    a->w = number_field(r, table, "w", 1, DOC_SIDE_MAX);
    a->h = number_field(r, table, "h", 1, DOC_SIDE_MAX);
    if (lua_getfield(L, table, "small") != LUA_TNIL) {
        const double small = lua_type(L, -1) == LUA_TNUMBER ? lua_tonumber(L, -1) : 0;
        if (!(small >= 0.1 && small <= 1)) fail(r, "small", "must be a number from 0.1 to 1: 0.5 is half as large");
        a->share = (int32_t)(small * SHARE_ONE + 0.5);
    }
    lua_pop(L, 1);
    desk->area_count++;
}

void desk_read(lua_State *L, int index, const char *file, DocSet *docs) {
    static const char *const allowed[] = {"color", "mat", "areas", "picture", NULL};
    Reader r = {.L = L, .file = file, .docs = docs, .at = "game.desk"};
    index = lua_absindex(L, index);
    docs->desk = (DeskDef){.color = 0x26201DFF, .mat = 0x31423CFF, .has_mat = true};
    if (lua_isnil(L, index)) return;
    luaL_checkstack(L, 16, "game.desk");
    if (!lua_istable(L, index)) fail(&r, "", "must be a table, such as { color = 0x26201DFF, mat = false }");
    only_these_keys(&r, index, allowed);
    if (has(L, index, "color")) docs->desk.color = color_field(&r, index, "color");
    if (has(L, index, "picture")) {
        lua_getfield(L, index, "picture");
        docs->desk.picture = image_name(&r, "picture", -1);
        docs->desk.has_mat = false;                                // unless it asks for one
        lua_pop(L, 1);
    }
    if (lua_getfield(L, index, "mat") == LUA_TBOOLEAN) docs->desk.has_mat = lua_toboolean(L, -1);
    else if (lua_type(L, -1) != LUA_TNIL && lua_type(L, -1) != LUA_TNUMBER) fail(&r, "mat", "must be false, or a color such as 0x31423CFF");
    else if (!lua_isnil(L, -1)) docs->desk.mat = color_field(&r, index, "mat"), docs->desk.has_mat = true;
    lua_pop(L, 1);
    if (lua_getfield(L, index, "areas") != LUA_TNIL) {
        const int list = lua_gettop(L);
        const uint32_t count = list_length(&r, "areas");
        for (uint32_t i = 0; i < count; i++) {
            lua_rawgeti(L, list, (lua_Integer)i + 1);
            snprintf(r.at, sizeof r.at, "game.desk, area %u", (unsigned)i + 1);
            read_area(&r, lua_absindex(L, -1));
            lua_pop(L, 1);
        }
    }
    lua_pop(L, 1);
}

// ---- game.achievements ----
static bool id_ok(const char *id) {
    size_t n = 0;
    for (; id[n]; n++) if (!((id[n] >= 'a' && id[n] <= 'z') || (id[n] >= 'A' && id[n] <= 'Z') || (id[n] >= '0' && id[n] <= '9') || id[n] == '_')) return false;
    return n > 0 && n <= ACHIEVEMENT_ID;
}

void achievements_read(lua_State *L, int index, const char *file, DocSet *docs) {
    static const char *const allowed[] = {"id", "name", "says", "hidden", NULL};
    Reader r = {.L = L, .file = file, .docs = docs, .at = "game"};
    index = lua_absindex(L, index);
    docs->achievement_count = 0;
    if (lua_isnil(L, index)) return;
    luaL_checkstack(L, 16, "game.achievements");
    if (!lua_istable(L, index)) fail(&r, "achievements", "must be a list, such as { { id = \"FIRST_FIRE\", name = \"First fire\", says = \"Light the great lamp\" } }");
    lua_pushvalue(L, index);
    const uint32_t count = list_length(&r, "achievements");
    lua_pop(L, 1);
    if (count > ACHIEVEMENTS) fail(&r, "achievements", "can be 100 at most");
    for (uint32_t i = 0; i < count; i++) {
        lua_rawgeti(L, index, (lua_Integer)i + 1);
        const int one = lua_absindex(L, -1);
        snprintf(r.at, sizeof r.at, "game.achievements, number %u", (unsigned)i + 1);
        if (!lua_istable(L, one)) fail(&r, "", "must be a table, such as { id = \"FIRST_FIRE\", name = \"First fire\", says = \"Light the great lamp\" }");
        only_these_keys(&r, one, allowed);
        Achievement *a = &docs->achievements[i];
        *a = (Achievement){.says = ""};
        const char **const texts[] = {&a->id, &a->name, &a->says};
        for (int k = 0; k < 3; k++) {
            if (!has(L, one, allowed[k])) {
                if (k == 2) continue;
                fail(&r, allowed[k], "is missing");
            }
            size_t bytes;
            lua_getfield(L, one, allowed[k]);
            const char *text = checked_text(&r, allowed[k], -1, k == 0, &bytes);
            *texts[k] = keep_text(&r, text, bytes);
            lua_pop(L, 1);
        }
        if (!id_ok(a->id)) fail(&r, "id", "has letters from a to z, digits and _ only, 47 at most: Steam knows it by this name");
        for (uint32_t k = 0; k < i; k++) if (strcmp(docs->achievements[k].id, a->id) == 0) fail(&r, "id", "is there twice");
        const int type = lua_getfield(L, one, "hidden");
        if (type != LUA_TNIL && type != LUA_TBOOLEAN) fail(&r, "hidden", "must be true or false");
        a->hidden = lua_toboolean(L, -1);
        lua_pop(L, 2);
        docs->achievement_count = i + 1;
    }
}

static void moved(const char **at, DocSet *to, const DocSet *from) {
    if (*at >= from->strings && *at < from->strings + DOC_STRINGS) *at = to->strings + (*at - from->strings);        // else NULL, or a text of the program itself
}
void docs_copy(DocSet *to, const DocSet *from) {
    memcpy(to, from, sizeof *to);
    moved(&to->desk.picture, to, from);
    for (uint32_t i = 0; i < to->achievement_count; i++) moved(&to->achievements[i].id, to, from), moved(&to->achievements[i].name, to, from), moved(&to->achievements[i].says, to, from);
    for (uint32_t i = 0; i < to->desk.area_count; i++) moved(&to->desk.areas[i].name, to, from);
    for (uint32_t i = 0; i < to->stamp_count; i++) moved(&to->stamps[i].name, to, from), moved(&to->stamps[i].text, to, from), moved(&to->stamps[i].picture, to, from);
    for (uint32_t i = 0; i < to->doc_count; i++) {
        moved(&to->docs[i].name, to, from), moved(&to->docs[i].picture, to, from);
        for (uint32_t k = 0; k < to->docs[i].page_count; k++) moved(&to->docs[i].page_picture[k], to, from);
    }
    for (uint32_t i = 0; i < to->item_count; i++) moved(&to->items[i].text, to, from), moved(&to->items[i].picture, to, from);
}

// ---- the part of kit/api/papers.lua about documents ----
size_t script_api_documents(char *dst, size_t cap) {
    static const char *const IN_LUA[DOC_BLOCKS] = {
        [DOC_TEXT] = "{ text = \"INVOICE\", x = 40, y = 40, size = 36 }", [DOC_FIELD] = "{ field = \"name\", x = 40, y = 110, size = 28 }",
        [DOC_REGION] = "{ region = \"yes\", value = 1, x = 40, y = 300, w = 260, h = 90 }", [DOC_BOX] = "{ box = 0x7A2E2EFF, x = 0, y = 0, w = 620, h = 80 }",
        [DOC_LINE] = "{ line = 0x2B2621FF, x = 40, y = 90, to_x = 580, to_y = 90 }", [DOC_PICTURE] = "{ picture = \"zoe\", name = \"photo\", x = 40, y = 60, w = 120, h = 150 }",
        [DOC_PAPER] = "game.docs.letter = { w = 620, h = 800, items = { ... } }", [DOC_PAGE] = "{ items = { ... } }",
    };
    static const DocBlockKind ORDER[] = {DOC_PAPER, DOC_PAGE, DOC_TEXT, DOC_FIELD, DOC_REGION, DOC_BOX, DOC_LINE, DOC_PICTURE};
    size_t at = 0;
#define SAY(...) do { const int n = snprintf(dst + (at < cap ? at : cap), at < cap ? cap - at : 0, __VA_ARGS__); at += (size_t)(n > 0 ? n : 0); } while (0)
    for (size_t k = 0; k < sizeof ORDER / sizeof *ORDER; k++) {
        const DocBlock *b = &DOC_BLOCK[ORDER[k]];
        SAY("---%.*s: %s%s\n---@class %s\n", (int)strlen(b->help) - 1, b->help, IN_LUA[ORDER[k]], ORDER[k] == DOC_PAPER ? ". Or a file documents/letter.doc, see `qge help document`." : "", b->api);
        for (uint32_t i = 0; i < b->table.count; i++) {
            const Prop *p = &b->table.props[i];
            char type[PROP_TYPE_BYTES];
            prop_lua_type(p, type);
            const char *also = p->kind == PROP_COLOR ? "|string" : "", *open = i < b->needed || (b->lua && i == b->carries) ? "" : "?";
            SAY("---@field %s%s %s%s %s", lua_name(b, i, 0), open, type, also, p->help);
            if (*open && p->kind == PROP_COLOR && p->def[0] != 0) SAY(" Usually 0x%08X.", (uint32_t)p->def[0]);
            else if (*open && p->kind == PROP_CHOICE) SAY(" Usually \"%.*s\".", (int)strcspn(p->from, "|"), p->from);          // the first one is it in every table here
            else if (*open && p->kind == PROP_YES_NO) SAY(" Usually %s.", p->def[0] != 0 ? "true" : "false");
            else if (*open && p->kind == PROP_WHOLE) SAY(" Usually %d.", (int)p->def[0]);
            SAY("\n");
            if (p->kind == PROP_PAIR) SAY("---@field %s%s integer The second of these two numbers.\n", lua_name(b, i, 1), open);
        }
        if (ORDER[k] == DOC_PAPER) SAY("---@field pages? DocPage[] Instead of items: the sides of a booklet, at most 16.\n");
        if (ORDER[k] == DOC_PAPER || ORDER[k] == DOC_PAGE) SAY("---@field items? table[] A list of DocText, DocField, DocRegion, DocBox, DocLine and DocPicture. The later ones lie over the earlier ones, and nothing may stick out of the paper.\n");
        SAY("\n");
    }
#undef SAY
    return at < cap ? at : 0;
}
