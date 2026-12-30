// Scene files: PRD section 13. Everything is read into the spare world first, so a mistake changes nothing.
#include "world/inner.h"
#include <string.h>

enum { FORMAT = 2, FORMAT_Y_UP = 1 };                               // until version 1 y was up, so its numbers would mean other places

typedef struct {
    World      *w;
    SceneError *error;
    uint32_t    line;
    int32_t     index;                    // of the thing whose block this is; IN_... otherwise
    Given       seen;                     // properties in this block
    bool        scene_seen, land_seen, land_at, has_id[MAX_THINGS];
    uint32_t    parent_line[MAX_THINGS];
} Reading;
enum { IN_NOTHING = -1, IN_SCENE = -2, IN_UNKNOWN = -3, IN_LAND = -4 };

static bool wrong(Reading *r, uint32_t line, const char *what) {
    if (r->error) {
        r->error->line = line;
        refuse(r->error->message, what, NULL);
    }
    return false;
}

// While reading, own fields belong to the index of their thing plus 1, because ids may come later or not at all.
static uint32_t owner_now(const Reading *r) { return r->index >= 0 ? (uint32_t)r->index + 1 : r->index == IN_SCENE || r->index == IN_LAND ? 0 : NO_THING; }

static bool keep(Reading *r, uint8_t what, const char *name, uint32_t name_bytes, const char *value, uint32_t value_bytes, uint32_t line) {
    if (value_bytes >= OWN_VALUE) return wrong(r, line, "this line is too long: at most 255 bytes after the name");
    if (!line_ok(value, value_bytes)) return wrong(r, line, "this line has characters that no text may have");
    const uint32_t owner = owner_now(r);
    if (!own_insert(r->w, owner == NO_THING ? r->w->own_count : own_first(r->w, owner + 1), owner, what, name, name_bytes, value, value_bytes))
        return wrong(r, line, "too many own fields and remarks in one scene");
    return true;
}

static bool read_header(Reading *r, const TextLine *line) {
    r->seen = (Given){0};
    if (text_is(line->key, line->key_bytes, "scene")) {
        if (r->scene_seen) return wrong(r, line->number, "there is a second [scene]");
        r->scene_seen = true;
        r->index = IN_SCENE;
        return true;
    }
    if (text_is(line->key, line->key_bytes, "land")) {
        if (r->land_seen) return wrong(r, line->number, "there is a second [land]");
        r->land_seen = true;
        r->index = IN_LAND;
        return true;
    }
    if (text_is(line->key, line->key_bytes, "thing")) {
        if (r->w->count == MAX_THINGS) return wrong(r, line->number, "too many things: at most 1024 in one scene");
        r->index = (int32_t)r->w->count++;
        r->w->things[r->index] = *thing_default();
        return true;
    }
    r->index = IN_UNKNOWN;                // of a newer QGE
    return name_ok(line->key, line->key_bytes) || wrong(r, line->number, "a block begins with [scene] or [thing]");
}

// Rows come from the top down, as one sees them. Until all of them are there the first one lies lowest.
static bool read_land(Reading *r, const TextLine *line) {
    Land *l = &r->w->land;
    if (text_is(line->key, line->key_bytes, "at")) {
        const char *at = line->value, *end = at + line->value_bytes;
        float x, y;
        if (r->land_at) return wrong(r, line->number, "this land has its `at` already");
        if (!text_number(&at, end, &x) || !text_number(&at, end, &y) || at != end || absf(x) > WORLD_FAR || absf(y) > WORLD_FAR || x != (float)(int32_t)x || y != (float)(int32_t)y)
            return wrong(r, line->number, "the `at` of a land is two whole numbers: its left side and its lower edge, such as at = 0 -4");
        l->x = (int32_t)x, l->y = (int32_t)y;
        return r->land_at = true;
    }
    if (!text_is(line->key, line->key_bytes, "row")) return wrong(r, line->number, "a [land] has only `at` and `row`");
    if (l->h == 0) l->w = line->value_bytes;
    if (line->value_bytes != l->w) return wrong(r, line->number, "every row of a land is as long as the first one");
    if (l->w == 0 || l->w > LAND_SIDE || l->h == LAND_SIDE || (l->h + 1) * l->w > LAND_CELLS) return wrong(r, line->number, "a land has at most 512 cells to a side, and 32768 in all");
    for (uint32_t c = 0; c < l->w; c++) {
        const char *kind = line->value[c] ? strchr(LAND_LETTERS, line->value[c]) : NULL;
        if (!kind) return wrong(r, line->number, "a row of land is made of . # = / \\ a b c d");
        l->cells[l->h * l->w + c] = (uint8_t)(kind - LAND_LETTERS);
    }
    l->h++;
    return true;
}

static bool finish_land(Reading *r) {
    Land *l = &r->w->land;
    if (l->h == 0) l->x = l->y = 0;
    if (l->x + (int32_t)l->w > (int32_t)WORLD_FAR || l->y + (int32_t)l->h > (int32_t)WORLD_FAR) return wrong(r, r->line, "the land of this scene is too far away");
    for (uint32_t low = 0; low < l->h / 2; low++)
        for (uint32_t c = 0; c < l->w; c++) {
            uint8_t *a = &l->cells[low * l->w + c], *b = &l->cells[(l->h - 1 - low) * l->w + c], one = *a;
            *a = *b, *b = one;
        }
    return true;
}

static bool read_property(Reading *r, const TextLine *line) {
    if (r->index == IN_NOTHING) return wrong(r, line->number, "a property needs a [scene] or a [thing] above it");
    if (r->index == IN_LAND) return read_land(r, line);
    if (!name_ok(line->key, line->key_bytes)) return wrong(r, line->number, "the name of a property has only letters, digits and _, at most 31");
    if (r->index == IN_UNKNOWN) return keep(r, OWN_FIELD, line->key, line->key_bytes, line->value, line->value_bytes, line->number);

    const PropTable *table = r->index == IN_SCENE ? &SCENE_TABLE : &THING_TABLE;
    const int32_t n = prop_find(table, line->key, line->key_bytes);
    if (n < 0) {
        const uint32_t owner = owner_now(r);
        for (uint32_t i = own_first(r->w, owner); i < r->w->own_count && r->w->own[i].owner == owner; i++)
            if (r->w->own[i].what == OWN_FIELD && text_is(line->key, line->key_bytes, r->w->own_text + r->w->own[i].text))
                return wrong(r, line->number, "this property was already set in this block");
        return keep(r, OWN_FIELD, line->key, line->key_bytes, line->value, line->value_bytes, line->number);
    }
    if (given_has(r->seen, (uint32_t)n)) return wrong(r, line->number, "this property was already set in this block");
    given_put(&r->seen, (uint32_t)n, true);
    const Prop *p = &table->props[n];
    PropValue v;
    char why[WORLD_WHY];
    if (!prop_from_text(p, line->value, line->value_bytes, &v, why)) return wrong(r, line->number, why);
    if (r->index == IN_SCENE) {
        prop_store(p, &r->w->scene, &v);
        given_put(&r->w->scene.given, (uint32_t)n, true);
        return true;
    }
    Thing *t = &r->w->things[r->index];
    if (p->at == offsetof(Thing, id)) {
        const uint32_t id = (uint32_t)v.n[0];
        for (uint32_t i = 0; i < r->w->count; i++)
            if (r->has_id[i] && r->w->things[i].id == id) return wrong(r, line->number, "another thing has this id already");
        r->has_id[r->index] = true;
        t->id = id;
        return true;
    }
    if (p->at == offsetof(Thing, parent)) r->parent_line[r->index] = line->number;
    prop_store(p, t, &v);
    if (p->at == offsetof(Thing, fade_ticks)) t->fade_from = t->fade_ticks;
    given_put(&t->given, (uint32_t)n, true);
    return true;
}

// Things without an id get the next free ones, then everything is put in order.
static bool finish(Reading *r) {
    World *w = r->w;
    const uint32_t most = (uint32_t)THING_TABLE.props[0].high;
    uint32_t highest = 0;
    for (uint32_t i = 0; i < w->count; i++)
        if (r->has_id[i] && w->things[i].id > highest) highest = w->things[i].id;
    if (highest > most - MAX_THINGS) return wrong(r, r->line, "an id in this scene is too high");
    for (uint32_t i = 0; i < w->count; i++)
        if (!r->has_id[i]) w->things[i].id = ++highest;
    w->next_id = highest + 1;

    for (uint32_t i = 0; i < w->own_count; i++)
        if (w->own[i].owner && w->own[i].owner != NO_THING) w->own[i].owner = w->things[w->own[i].owner - 1].id;
    for (uint32_t i = 1; i < w->count; i++) {                      // files that QGE wrote are in order already
        if (w->things[i].id > w->things[i - 1].id) continue;
        const Thing one = w->things[i];
        const uint32_t line = r->parent_line[i];
        uint32_t to = i;
        for (; to > 0 && w->things[to - 1].id > one.id; to--) w->things[to] = w->things[to - 1], r->parent_line[to] = r->parent_line[to - 1];
        w->things[to] = one;
        r->parent_line[to] = line;
    }
    for (uint32_t i = 0; i < w->count; i++) w->ids[i] = w->things[i].id;
    for (uint32_t i = 0; i < w->count; i++) {
        const char *why = parents_wrong(w, i);
        if (why) return wrong(r, r->parent_line[i] ? r->parent_line[i] : r->line, why);
    }
    return true;
}

// Own fields came in the order of the file, for things in the order of the file. Now they go to the order of the ids, and
// for each thing remarks come first, as they will be written.
static uint64_t own_order(const World *w, uint32_t i) {
    const uint32_t owner = w->own[i].owner;
    return (uint64_t)owner << 8 | (owner == NO_THING ? 0 : w->own[i].what);
}

static void sort_own(World *from) {
    for (uint32_t i = 1; i < from->own_count; i++) {
        const uint64_t order = own_order(from, i);
        const uint32_t owner = from->own[i].owner, text = from->own[i].text;
        const uint8_t what = from->own[i].what;
        uint32_t at = i;
        for (; at > 0 && own_order(from, at - 1) > order; at--) from->own[at] = from->own[at - 1];
        from->own[at].owner = owner;
        from->own[at].text = text;
        from->own[at].what = what;
    }
}

static void hand_over(const World *from, World *to) {
    *to = *from;
    to->own_bytes = 0;
    for (uint32_t i = 0; i < from->own_count; i++) {
        const char *name = from->own_text + from->own[i].text, *value = name + strlen(name) + 1;
        const uint32_t bytes = (uint32_t)(value - name) + (uint32_t)strlen(value) + 1;
        memcpy(to->own_text + to->own_bytes, name, bytes);
        to->own[i].text = to->own_bytes;
        to->own_bytes += bytes;
    }
}

static bool blank(char c) { return c == ' ' || c == '\t' || c == '\r'; }

// The first line. It is neither a [section] nor a name and a value, so text_line only says that it is there.
static bool head_ok(const char *at, const char *end, bool *old) {
    static const char HEAD[] = "qge scene ";
    float version = 0;
    while (at < end && blank(*at)) at++;
    if ((size_t)(end - at) < sizeof HEAD - 1 || memcmp(at, HEAD, sizeof HEAD - 1) != 0) return false;
    at += sizeof HEAD - 1;
    if (!text_number(&at, end, &version)) return false;
    *old = version == FORMAT_Y_UP;
    if (version != FORMAT) return false;
    while (at < end && blank(*at)) at++;
    return at == end || *at == '\n';
}

const World *scene_look(WorldWork *k, const char *text, size_t bytes, SceneError *error) {
    if (error) *error = (SceneError){0};
    Reading r = {.w = &k->spare, .error = error, .index = IN_NOTHING};
    world_init(r.w);
    const char *at = text, *end = text + bytes;
    if (bytes >= 3 && memcmp(text, "\xEF\xBB\xBF", 3) == 0) at += 3;   // the mark that Notepad puts before UTF-8
    TextLine line = {0};
    bool head = false;
    struct { const char *text; uint32_t bytes, line; } above[256];   // remarks that wait for what stands below them
    uint32_t waiting = 0;
    for (bool more = true; more;) {
        // text_line skips remarks, but they must not get lost. So blank lines and remarks are taken off here.
        while (at < end) {
            const char *from = at, *stop = memchr(at, '\n', (size_t)(end - at)), *to = stop ? stop : end;
            while (from < to && blank(*from)) from++;
            while (to > from && blank(to[-1])) to--;
            if (from < to && *from != '#') break;
            at = stop ? stop + 1 : end;
            line.number++;
            if (from == to) continue;
            if (waiting == sizeof above / sizeof *above) { wrong(&r, line.number, "too many remarks in one place: at most 256 lines"); return NULL; }
            if (to - from >= OWN_VALUE) { wrong(&r, line.number, "this line is too long: at most 255 bytes"); return NULL; }
            above[waiting].text = from;
            above[waiting].bytes = (uint32_t)(to - from);
            above[waiting++].line = line.number;
        }
        const char *raw = at;
        more = text_line(&at, end, &line);
        r.line = line.number ? line.number : 1;
        if (!head) {
            bool old = false;
            if (!more || line.key || !head_ok(raw, end, &old)) {
                wrong(&r, r.line, old ? "this scene is from when y was up. Now z is: write x, -z, y for places, width, depth, height for sizes, and qge scene 2 here"
                                      : "a scene of this version begins with the line: qge scene 2");
                return NULL;
            }
            head = true;
            continue;
        }
        if (more && !line.key) { wrong(&r, line.number, "expected a name, = and a value"); return NULL; }
        const bool header = more && line.section;
        if (header && !read_header(&r, &line)) return NULL;
        if (!more) r.index = IN_UNKNOWN;                           // remarks at the end stay at the end
        for (uint32_t i = 0; i < waiting; i++)
            if (!keep(&r, header ? OWN_REMARK_ABOVE : OWN_REMARK, "", 0, above[i].text, above[i].bytes, above[i].line)) return NULL;
        waiting = 0;
        if (header && r.index == IN_UNKNOWN && !keep(&r, OWN_SECTION, "", 0, line.key, line.key_bytes, line.number)) return NULL;
        if (more && !header && !read_property(&r, &line)) return NULL;
    }
    if (!finish_land(&r) || !finish(&r)) return NULL;
    sort_own(r.w);
    return r.w;
}

bool scene_read(World *w, WorldWork *k, const char *text, size_t bytes, SceneError *error) {
    if (!scene_look(k, text, bytes, error)) return false;
    refresh_all(&k->spare);
    hand_over(&k->spare, w);
    return true;
}

// ---- writing ----
void page_put(Page *p, const char *text, size_t bytes) {
    if (p->at <= p->cap && p->cap - p->at >= bytes) memcpy(p->to + p->at, text, bytes);
    p->at += bytes;
}

static void put(Page *p, const char *text, size_t bytes) { page_put(p, text, bytes); }

static void put_line(Page *p, const char *name, const char *value) {
    put(p, name, strlen(name));
    if (value) {
        put(p, value[0] ? " = " : " =", value[0] ? 3 : 2);
        put(p, value, strlen(value));
    }
    put(p, "\n", 1);
}

static void put_own(Page *p, const World *w, uint32_t owner, uint8_t what) {
    for (uint32_t i = own_first(w, owner); i < w->own_count && w->own[i].owner == owner; i++) {
        const char *name = w->own_text + w->own[i].text, *value = name + strlen(name) + 1;
        if (w->own[i].what != what) continue;
        if (what == OWN_FIELD) put_line(p, name, value);
        else put_line(p, value, NULL);
    }
}

static void put_block(Page *p, const World *w, uint32_t id, const PropTable *table, const void *owner, Given given, bool say_id) {
    put_own(p, w, id, OWN_REMARK_ABOVE);
    put_line(p, id ? "[thing]" : "[scene]", NULL);
    put_own(p, w, id, OWN_REMARK);
    for (uint32_t i = 0; i < table->count; i++) {
        const bool is_id = id && table->props[i].at == offsetof(Thing, id);
        if (is_id ? !say_id : !given_has(given, i)) continue;
        char text[ASSET_NAME];
        const PropValue v = prop_load(&table->props[i], owner);
        prop_to_text(&table->props[i], &v, text, sizeof text);
        put_line(p, table->props[i].name, text);
    }
    put_own(p, w, id, OWN_FIELD);
}

void scene_block(Page *p, const World *w, uint32_t id, bool say_id) {
    const uint32_t index = id ? world_index(w, id) : 0;
    if (id) put_block(p, w, id, &THING_TABLE, &w->things[index], w->things[index].given, say_id);
    else put_block(p, w, 0, &SCENE_TABLE, &w->scene, w->scene.given, false);
}

void land_row(const Land *l, uint32_t from_top, char out[LAND_SIDE + 1]) {
    const uint8_t *cells = l->cells + (size_t)(l->h - 1 - from_top) * l->w;
    for (uint32_t c = 0; c < l->w; c++) out[c] = LAND_LETTERS[cells[c]];
    out[l->w] = 0;
}

void land_at_text(const Land *l, char out[32]) {
    uint32_t at = 0;
    const int32_t both[2] = {l->x, l->y};
    for (int i = 0; i < 2; i++) {
        char digits[12];
        uint32_t n = 0, v = (uint32_t)(both[i] < 0 ? -both[i] : both[i]);
        if (i) out[at++] = ' ';
        if (both[i] < 0) out[at++] = '-';
        do digits[n++] = (char)('0' + v % 10); while (v /= 10);
        while (n) out[at++] = digits[--n];
    }
    out[at] = 0;
}

void land_block(Page *p, const World *w) {
    char row[LAND_SIDE + 1];
    land_at_text(&w->land, row);
    put_line(p, "[land]", NULL);
    put_line(p, "at", row);
    for (uint32_t n = 0; n < w->land.h; n++) land_row(&w->land, n, row), put_line(p, "row", row);
}

size_t scene_write(const World *w, char *out, size_t cap) {
    Page p = {out, 0, cap};
    put_line(&p, "qge scene 2", NULL);
    if (w->scene.given.bits[0] || w->scene.given.bits[1] || (w->own_count && w->own[0].owner == 0)) put(&p, "\n", 1), scene_block(&p, w, 0, false);
    if (w->land.h) put(&p, "\n", 1), land_block(&p, w);
    for (uint32_t i = 0; i < w->count; i++) put(&p, "\n", 1), scene_block(&p, w, w->ids[i], true);
    for (uint32_t i = own_first(w, NO_THING), blank_line = i; i < w->own_count; i++) {     // sections of a newer QGE, as they came
        const char *name = w->own_text + w->own[i].text, *value = name + strlen(name) + 1;
        if (w->own[i].what == OWN_SECTION || i == blank_line) put(&p, "\n", 1);
        if (w->own[i].what != OWN_SECTION) put_line(&p, w->own[i].what == OWN_FIELD ? name : value, w->own[i].what == OWN_FIELD ? value : NULL);
        else {
            put(&p, "[", 1);
            put(&p, value, strlen(value));
            put_line(&p, "]", NULL);
        }
    }
    return p.at <= cap ? p.at : 0;
}
