// game.docs and game.stamps: every kind of paper and every stamp as plain tables, checked once per load and copied out of Lua.
#include "script/script_private.h"
#include "lauxlib.h"
#include <stdio.h>
#include <string.h>

enum { DOC_SIZE_MAX = 8192, TEXT_SIZE_MAX = 512 };   // document units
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

static uint32_t color_field(const Reader *r, int table, const char *key) {
    lua_getfield(r->L, table, key);
    const uint32_t color = (uint32_t)whole_number(r, key, -1, 0, UINT32_MAX);
    lua_pop(r->L, 1);
    return color;
}

static bool has(lua_State *L, int table, const char *key) {
    bool found = lua_getfield(L, table, key) != LUA_TNIL;
    lua_pop(L, 1);
    return found;
}

static const char *keep_text(const Reader *r, const char *text, size_t bytes) {
    DocSet *docs = r->docs;
    if (DOC_STRINGS - docs->string_bytes < bytes + 1) fail(r, "", "all documents together hold more than 64 KiB of text");
    char *kept = memcpy(docs->strings + docs->string_bytes, text, bytes);
    kept[bytes] = 0;
    docs->string_bytes += (uint32_t)bytes + 1;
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
    for (uint32_t i = 0; i < count; i++) {
        bool known = false;
        for (const char *const *a = allowed; *a && keys[i].is_text; a++) known |= strcmp(*a, keys[i].text) == 0;
        if (known) continue;
        char what[96];
        if (keys[i].is_text) snprintf(what, sizeof what, "unknown key \"%.40s\"", keys[i].text);
        else snprintf(what, sizeof what, "unknown key [%lld]", (long long)keys[i].number);
        fail(r, "", what);
    }
    keys_drop(r->L, keys);
}

static void read_item(Reader *r, DocDef *doc, int item) {
    lua_State *L = r->L;
    static const char *const kinds[] = {[DOC_TEXT] = "text", [DOC_FIELD] = "field", [DOC_REGION] = "region"};
    static const char *const text_keys[] = {"text", "x", "y", "size", "width", NULL};
    static const char *const field_keys[] = {"field", "x", "y", "size", "width", NULL};
    static const char *const region_keys[] = {"region", "x", "y", "w", "h", "value", NULL};
    static const char *const *const allowed[] = {[DOC_TEXT] = text_keys, [DOC_FIELD] = field_keys, [DOC_REGION] = region_keys};

    if (!lua_istable(L, item)) fail(r, "", "must be a table");
    int kind = -1, found = 0;
    for (int k = DOC_TEXT; k <= DOC_REGION; k++)
        if (has(L, item, kinds[k])) { kind = k; found++; }
    if (found != 1) fail(r, "", "needs exactly one of text, field and region");

    size_t bytes;
    lua_getfield(L, item, kinds[kind]);
    const char *text = checked_text(r, kinds[kind], -1, kind != DOC_TEXT, &bytes);
    size_t used = strlen(r->at);
    snprintf(r->at + used, sizeof r->at - used, " (%s \"%.40s\")", kinds[kind], text);
    only_these_keys(r, item, allowed[kind]);

    if (r->docs->item_count == DOC_ITEM_MAX) fail(r, "", "all documents together have more than 1024 items");
    DocItem *out = &r->docs->items[r->docs->item_count];
    *out = (DocItem){.kind = (DocItemKind)kind, .text = keep_text(r, text, bytes)};
    lua_pop(L, 1);
    out->x = number_field(r, item, "x", 0, doc->w);
    out->y = number_field(r, item, "y", 0, doc->h);
    if (kind == DOC_REGION) {
        out->w = number_field(r, item, "w", 1, DOC_SIZE_MAX);
        out->h = number_field(r, item, "h", 1, DOC_SIZE_MAX);
        if (has(L, item, "value")) out->value = number_field(r, item, "value", INT32_MIN, INT32_MAX);
    } else {
        out->size = number_field(r, item, "size", 1, TEXT_SIZE_MAX);
        if (has(L, item, "width")) out->w = number_field(r, item, "width", 1, DOC_SIZE_MAX);
    }
    char what[96];
    if (out->x + out->w > doc->w) {
        snprintf(what, sizeof what, "ends at x = %d, outside its paper, which is %d wide", out->x + out->w, doc->w);
        fail(r, "", what);
    }
    int32_t bottom = out->y + (kind == DOC_REGION ? out->h : out->size);
    if (bottom > doc->h) {
        snprintf(what, sizeof what, "ends at y = %d, outside its paper, which is %d high", bottom, doc->h);
        fail(r, "", what);
    }
    if (kind == DOC_FIELD)   // set_text could not tell them apart
        for (const DocItem *other = &r->docs->items[doc->first_item]; other < out; other++)
            if (other->kind == DOC_FIELD && strcmp(other->text, out->text) == 0) fail(r, "", "this field is already on the document");
    r->docs->item_count++;
    doc->item_count++;
}

static void read_doc(Reader *r, const Key *name, int table) {
    lua_State *L = r->L;
    static const char *const allowed[] = {"w", "h", "items", NULL};
    size_t bytes;
    snprintf(r->at, sizeof r->at, "game.docs");
    if (!name->is_text) fail(r, "", "the name of a document must be a text");
    push_key(L, name);
    const char *text = checked_text(r, "the name of a document", -1, true, &bytes);
    char title[SCRIPT_NAME_MAX + 16];
    snprintf(title, sizeof title, "document \"%s\"", text);
    snprintf(r->at, sizeof r->at, "%s", title);
    if (!lua_istable(L, table)) fail(r, "", "must be a table");
    only_these_keys(r, table, allowed);

    if (r->docs->doc_count == DOC_MAX) fail(r, "", "game.docs has more than 32 documents");
    DocDef *doc = &r->docs->docs[r->docs->doc_count];
    *doc = (DocDef){.name = keep_text(r, text, bytes), .hash = hash_name(text), .first_item = r->docs->item_count};
    lua_pop(L, 1);
    for (uint32_t i = 0; i < r->docs->doc_count; i++)
        if (r->docs->docs[i].hash == doc->hash) fail(r, "", "please rename it, the engine cannot tell its name from another one");
    doc->w = number_field(r, table, "w", 1, DOC_SIZE_MAX);
    doc->h = number_field(r, table, "h", 1, DOC_SIZE_MAX);
    r->docs->doc_count++;

    lua_getfield(L, table, "items");
    if (lua_isnil(L, -1)) { lua_pop(L, 1); return; }   // a blank sheet
    if (!lua_istable(L, -1)) fail(r, "items", "must be a list");
    uint32_t count;
    const Key *keys = sorted_keys(L, -1, &count);
    if (!keys) fail(r, "items:", lua_tostring(L, -1));
    for (uint32_t i = 0; i < count; i++)
        if (keys[i].is_text || keys[i].number != (lua_Integer)i + 1) fail(r, "items", "must be a list without gaps: { {...}, {...} }");
    for (uint32_t i = 0; i < count; i++) {
        lua_rawgeti(L, -1, (lua_Integer)i + 1);
        snprintf(r->at, sizeof r->at, "%s, item %u", title, (unsigned)i + 1);
        read_item(r, doc, lua_absindex(L, -1));
        lua_pop(L, 1);
    }
    keys_drop(L, keys);
    lua_pop(L, 1);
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
    static const char *const allowed[] = {"text", "color", "size", "w", "h", "frame", "key", NULL};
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
    if (has(L, table, "color")) s->color = color_field(r, table, "color");
    if (has(L, table, "size")) s->size = number_field(r, table, "size", 8, TEXT_SIZE_MAX);
    s->h = has(L, table, "h") ? number_field(r, table, "h", 8, DOC_SIZE_MAX) : s->size * STAMP_HEIGHT / STAMP_SIZE;
    if (has(L, table, "w")) s->w = number_field(r, table, "w", 8, DOC_SIZE_MAX);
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
    a->x = number_field(r, table, "x", 0, DOC_SIZE_MAX);
    a->y = number_field(r, table, "y", 0, DOC_SIZE_MAX);
    a->w = number_field(r, table, "w", 1, DOC_SIZE_MAX);
    a->h = number_field(r, table, "h", 1, DOC_SIZE_MAX);
    if (lua_getfield(L, table, "small") != LUA_TNIL) {
        const double small = lua_type(L, -1) == LUA_TNUMBER ? lua_tonumber(L, -1) : 0;
        if (!(small >= 0.1 && small <= 1)) fail(r, "small", "must be a number from 0.1 to 1: 0.5 is half as large");
        a->share = (int32_t)(small * SHARE_ONE + 0.5);
    }
    lua_pop(L, 1);
    desk->area_count++;
}

void desk_read(lua_State *L, int index, const char *file, DocSet *docs) {
    static const char *const allowed[] = {"color", "mat", "areas", NULL};
    Reader r = {.L = L, .file = file, .docs = docs, .at = "game.desk"};
    index = lua_absindex(L, index);
    docs->desk = (DeskDef){.color = 0x26201DFF, .mat = 0x31423CFF, .has_mat = true};
    if (lua_isnil(L, index)) return;
    luaL_checkstack(L, 16, "game.desk");
    if (!lua_istable(L, index)) fail(&r, "", "must be a table, such as { color = 0x26201DFF, mat = false }");
    only_these_keys(&r, index, allowed);
    if (has(L, index, "color")) docs->desk.color = color_field(&r, index, "color");
    if (lua_getfield(L, index, "mat") == LUA_TBOOLEAN) docs->desk.has_mat = lua_toboolean(L, -1);
    else if (lua_type(L, -1) != LUA_TNIL && lua_type(L, -1) != LUA_TNUMBER) fail(&r, "mat", "must be false, or a color such as 0x31423CFF");
    else if (!lua_isnil(L, -1)) docs->desk.mat = color_field(&r, index, "mat");
    lua_pop(L, 1);
    if (lua_getfield(L, index, "areas") != LUA_TNIL) {
        if (!lua_istable(L, -1)) fail(&r, "areas", "must be a list: { { name = \"counter\", ... } }");
        uint32_t count;
        const int list = lua_gettop(L);
        const Key *keys = sorted_keys(L, list, &count);
        if (!keys) fail(&r, "areas:", lua_tostring(L, -1));
        for (uint32_t i = 0; i < count; i++)
            if (keys[i].is_text || keys[i].number != (lua_Integer)i + 1) fail(&r, "areas", "must be a list without gaps: { {...}, {...} }");
        keys_drop(L, keys);
        for (uint32_t i = 0; i < count; i++) {
            lua_rawgeti(L, list, (lua_Integer)i + 1);
            snprintf(r.at, sizeof r.at, "game.desk, area %u", (unsigned)i + 1);
            read_area(&r, lua_absindex(L, -1));
            lua_pop(L, 1);
        }
    }
    lua_pop(L, 1);
}

void docs_copy(DocSet *to, const DocSet *from) {
    memcpy(to, from, sizeof *to);
    for (uint32_t i = 0; i < to->desk.area_count; i++) to->desk.areas[i].name = to->strings + (from->desk.areas[i].name - from->strings);
    for (uint32_t i = 0; i < to->stamp_count; i++) {
        to->stamps[i].name = to->strings + (from->stamps[i].name - from->strings);
        to->stamps[i].text = to->strings + (from->stamps[i].text - from->strings);
    }
    for (uint32_t i = 0; i < to->doc_count; i++) to->docs[i].name = to->strings + (from->docs[i].name - from->strings);
    for (uint32_t i = 0; i < to->item_count; i++) to->items[i].text = to->strings + (from->items[i].text - from->strings);
}
