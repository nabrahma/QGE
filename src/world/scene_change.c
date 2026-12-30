// A room that was changed goes back into the text that somebody wrote by hand, and only the lines it is about are touched. Whether
// that worked is never believed: the new text is read, and has to give the room that was wanted. If it does not, the whole file is
// written as QGE writes one.
#include "world/inner.h"
#include <string.h>

typedef enum { ROW_BLANK, ROW_REMARK, ROW_SECTION, ROW_OTHER } RowKind;
typedef struct { const char *start, *from, *to, *next; RowKind kind; } Row;      // from, to: without the blanks around it. next: behind its line break
static bool blank(char c) { return c == ' ' || c == '\t' || c == '\r'; }

static bool next_row(const char **at, const char *end, Row *r) {
    if (*at >= end) return false;
    const char *stop = memchr(*at, '\n', (size_t)(end - *at));
    *r = (Row){.start = *at, .from = *at, .to = stop ? stop : end, .next = stop ? stop + 1 : end};
    while (r->from < r->to && blank(*r->from)) r->from++;
    while (r->to > r->from && blank(r->to[-1])) r->to--;
    r->kind = r->from == r->to ? ROW_BLANK : *r->from == '#' ? ROW_REMARK : *r->from == '[' && r->to[-1] == ']' && r->to - r->from > 2 ? ROW_SECTION : ROW_OTHER;
    *at = r->next;
    return true;
}
static bool section_is(const Row *r, const char *name) { return r->kind == ROW_SECTION && text_is(r->from + 1, (uint32_t)(r->to - r->from - 2), name); }

// "name = value" in its three parts. false: it is no such line.
typedef struct { const char *key, *key_end, *value; } Pair;
static bool pair_of(const Row *r, Pair *p) {
    const char *equals = r->kind == ROW_OTHER ? memchr(r->from, '=', (size_t)(r->to - r->from)) : NULL;
    if (!equals || equals == r->from) return false;
    *p = (Pair){r->from, equals, equals + 1};
    while (p->key_end > p->key && blank(p->key_end[-1])) p->key_end--;
    while (p->value < r->to && blank(*p->value)) p->value++;
    return true;
}

// ---- who is who ----
typedef struct {
    uint32_t count, highest, fresh;       // things in the text; the highest id that it says; things of the room that are not in the text
    uint32_t id[MAX_THINGS];
    bool     said[MAX_THINGS], known[MAX_THINGS];                  // is its id in the text? known: by the index in the room
    bool     has_scene, has_land, nameless;                                  // nameless: somebody has no id in the text
} Family;

static bool meet(Family *f, const char *text, const char *end, const World *now) {
    Row r;
    Pair p;
    bool in_thing = false;
    memset(f, 0, sizeof *f);
    while (next_row(&text, end, &r)) {
        if (r.kind == ROW_SECTION) {
            in_thing = section_is(&r, "thing");
            f->has_scene |= section_is(&r, "scene");
            f->has_land |= section_is(&r, "land");
            if (in_thing && f->count == MAX_THINGS) return false;
            f->count += in_thing;
        } else if (in_thing && pair_of(&r, &p) && text_is(p.key, (uint32_t)(p.key_end - p.key), "id")) {
            PropValue v;
            if (!prop_from_text(&THING_TABLE.props[0], p.value, (uint32_t)(r.to - p.value), &v, NULL)) return false;
            f->id[f->count - 1] = (uint32_t)v.n[0], f->said[f->count - 1] = true;
            if (f->id[f->count - 1] > f->highest) f->highest = f->id[f->count - 1];
        }
    }
    uint32_t next = f->highest;
    for (uint32_t i = 0; i < f->count; i++) {                      // as reading does it
        if (!f->said[i]) f->id[i] = ++next, f->nameless = true;
        const uint32_t index = world_index(now, f->id[i]);
        if (index != NO_THING) f->known[index] = true;
    }
    for (uint32_t i = 0; i < now->count; i++) f->fresh += !f->known[i];
    return true;
}

// Would everybody who says no id still get the one he has? `silent`: the new ones say none either.
static bool ids_stay(const Family *f, const World *now, bool silent) {
    uint32_t highest = 0;
    for (uint32_t i = 0; i < f->count; i++)
        if (f->said[i] && f->id[i] > highest && world_index(now, f->id[i]) != NO_THING) highest = f->id[i];
    for (uint32_t i = 0; i < now->count && !silent; i++)
        if (!f->known[i] && now->ids[i] > highest) highest = now->ids[i];
    for (uint32_t i = 0; i < f->count; i++)
        if (!f->said[i] && world_index(now, f->id[i]) != NO_THING && f->id[i] != ++highest) return false;
    for (uint32_t i = 0; i < now->count && silent; i++)
        if (!f->known[i] && now->ids[i] != ++highest) return false;
    return true;
}

// ---- the new text ----
typedef struct {
    Page        page;
    const World *now;
    bool        crlf, tight;              // the line before ended so; its = had no blanks around it
    const char *indent;                   // of the last line with a value
    uint32_t    indent_bytes;
    // the block that is open
    enum { IN_HEAD, IN_ROOM, IN_THING, IN_GONE, IN_LATER, IN_LAND } in;     // GONE: it is deleted. LATER: a section of a newer QGE
    uint32_t    id;
    Given       seen;                     // its properties that stand in the text
    uint32_t    rows_seen;                // of the land
    uint32_t    own_seen;                 // and its own fields, which stand there in the order of the room
} Writing;

static void put(Writing *w, const char *from, const char *to) { page_put(&w->page, from, (size_t)(to - from)); }
static void put_row(Writing *w, const Row *r) {
    put(w, r->start, r->next);
    if (r->next > r->start && r->next[-1] == '\n') w->crlf = r->next - r->start > 1 && r->next[-2] == '\r';
}
static void end_line(Writing *w) { page_put(&w->page, w->crlf ? "\r\n" : "\n", w->crlf ? 2 : 1); }
static bool fits(const Writing *w) { return w->page.at <= w->page.cap; }
static void fresh_line(Writing *w) { if (fits(w) && w->page.at && w->page.to[w->page.at - 1] != '\n') end_line(w); }
static bool after_blank(const Writing *w) {                        // the last line has nothing in it
    if (!fits(w) || !w->page.at || w->page.to[w->page.at - 1] != '\n') return false;
    size_t at = w->page.at - 1;
    while (at && blank(w->page.to[at - 1])) at--;
    return !at || w->page.to[at - 1] == '\n';
}

static void put_pair(Writing *w, const char *name, const char *value) {
    fresh_line(w);
    page_put(&w->page, w->indent, w->indent_bytes);
    page_put(&w->page, name, strlen(name));
    page_put(&w->page, w->tight ? "=" : " =", w->tight ? 1 : 2);
    if (value[0] && !w->tight) page_put(&w->page, " ", 1);
    page_put(&w->page, value, strlen(value));
    end_line(w);
}

static const PropTable *table_of(const Writing *w) { return w->in == IN_ROOM ? &SCENE_TABLE : &THING_TABLE; }
static const void *owner_of(const Writing *w, Given *given) {
    if (w->in == IN_ROOM) { *given = w->now->scene.given; return &w->now->scene; }
    const Thing *t = world_thing(w->now, w->id);
    *given = t->given;
    return t;
}
static const char *own_name(const World *w, uint32_t i) { return w->own_text + w->own[i].text; }
static const char *own_value(const World *w, uint32_t i) { return own_name(w, i) + strlen(own_name(w, i)) + 1; }
static bool own_here(const Writing *w, uint32_t i) { return i < w->now->own_count && w->now->own[i].owner == w->id; }

// All that was said anew stands behind the last line of the block.
static void close_block(Writing *w) {
    char row[LAND_SIDE + 1];
    for (; w->in == IN_LAND && w->rows_seen < w->now->land.h; w->rows_seen++) land_row(&w->now->land, w->rows_seen, row), put_pair(w, "row", row);
    if (w->in != IN_ROOM && w->in != IN_THING) return;
    const PropTable *table = table_of(w);
    Given given;
    const void *owner = owner_of(w, &given);
    char text[ASSET_NAME];
    for (uint32_t i = w->in == IN_THING; i < table->count; i++) {  // the id has its own rule
        if (!given_has(given, i) || given_has(w->seen, i)) continue;
        const PropValue v = prop_load(&table->props[i], owner);
        prop_to_text(&table->props[i], &v, text, sizeof text);
        put_pair(w, table->props[i].name, text);
    }
    for (uint32_t i = w->own_seen; own_here(w, i); i++)
        if (w->now->own[i].what == OWN_FIELD) put_pair(w, own_name(w->now, i), own_value(w->now, i));
}

static void open_block(Writing *w, int in, uint32_t id) {
    w->in = in, w->id = id, w->seen = (Given){0};
    w->own_seen = own_first(w->now, id);
}

static void change_row(Writing *w, const Row *r, const Pair *p, const char *value) {
    if (text_is(p->value, (uint32_t)(r->to - p->value), value)) {
        put_row(w, r);
        return;
    }
    const char *equals = memchr(p->key_end, '=', (size_t)(r->to - p->key_end));
    put(w, r->start, value[0] ? p->value : equals + 1);
    if (value[0] && p->value == equals + 1 && blank(equals[-1])) page_put(&w->page, " ", 1);
    page_put(&w->page, value, strlen(value));
    put(w, r->to, r->next);
    if (r->next[-1] == '\n') w->crlf = r->next - r->start > 1 && r->next[-2] == '\r';
}

static void look_like(Writing *w, const Row *r, const Pair *p) {   // what is added next to this line, is written as it is
    w->indent = r->start, w->indent_bytes = (uint32_t)(r->from - r->start);
    w->tight = *p->key_end == '=';
}

// A drawing: what was the third row from the top is the third row now, and only rows that look different are written.
static void take_land(Writing *w, const Row *r, const Pair *p) {
    char text[LAND_SIDE + 1];
    look_like(w, r, p);
    if (text_is(p->key, (uint32_t)(p->key_end - p->key), "at")) land_at_text(&w->now->land, text);
    else if (w->rows_seen < w->now->land.h) land_row(&w->now->land, w->rows_seen++, text);
    else return;
    change_row(w, r, p, text);
}

static void take_pair(Writing *w, const Row *r, const Pair *p) {
    const uint32_t bytes = (uint32_t)(p->key_end - p->key), value_bytes = (uint32_t)(r->to - p->value);
    look_like(w, r, p);
    const PropTable *table = table_of(w);
    const int32_t n = prop_find(table, p->key, bytes);
    if (n < 0) {
        uint32_t i = w->own_seen;
        while (own_here(w, i) && !(w->now->own[i].what == OWN_FIELD && text_is(p->key, bytes, own_name(w->now, i)))) i++;
        if (!own_here(w, i)) return;                               // it was taken away
        // The order of the room counts. Who stands before this one there and not here was taken away and given again: now it comes here.
        for (uint32_t k = w->own_seen; k < i; k++)
            if (w->now->own[k].what == OWN_FIELD) put_pair(w, own_name(w->now, k), own_value(w->now, k));
        w->own_seen = i + 1;
        change_row(w, r, p, own_value(w->now, i));
        return;
    }
    Given given;
    const void *owner = owner_of(w, &given);
    if (w->in == IN_THING && n == 0) { put_row(w, r); return; }
    if (!given_has(given, (uint32_t)n)) return;
    given_put(&w->seen, (uint32_t)n, true);
    const Prop *prop = &table->props[n];
    char is[ASSET_NAME], was[ASSET_NAME];
    PropValue v = prop_load(prop, owner), old;
    prop_to_text(prop, &v, is, sizeof is);
    if (prop_from_text(prop, p->value, value_bytes, &old, NULL)) {
        prop_to_text(prop, &old, was, sizeof was);
        if (strcmp(is, was) == 0) { put_row(w, r); return; }       // "1.0 0.50" says the same as "1 0.5"
    }
    change_row(w, r, p, is);
}

// A block as QGE writes it, with the line breaks of the file.
#define NEW_LAND (UINT32_MAX - 1)          // no enum: on Windows those are signed
static void put_new(Writing *w, uint32_t id, bool say_id) {
    fresh_line(w);
    if (!after_blank(w)) end_line(w);
    const size_t from = w->page.at;
    if (id == NEW_LAND) land_block(&w->page, w->now);
    else scene_block(&w->page, w->now, id, say_id);
    if (!w->crlf || !fits(w)) return;
    size_t more = 0;
    for (size_t i = from; i < w->page.at; i++) more += w->page.to[i] == '\n';
    const size_t end = w->page.at;
    w->page.at += more;
    if (!fits(w)) return;
    for (size_t i = end, to = w->page.at; i-- > from;) {
        w->page.to[--to] = w->page.to[i];
        if (w->page.to[i] == '\n') w->page.to[--to] = '\r';
    }
}

// 0: this is no scene file. More than `cap`: it does not fit.
static size_t rewrite(const char *text, size_t bytes, const World *now, char *out, size_t cap) {
    static _Thread_local Family f;
    const char *at = text, *end = text + bytes;
    if (!meet(&f, text, end, now)) return 0;
    const bool silent = f.nameless && f.fresh && ids_stay(&f, now, true), say_all = !silent && !ids_stay(&f, now, false);
    const bool scene_new = !f.has_scene && (now->scene.given.bits[0] || now->scene.given.bits[1] || (now->own_count && now->own[0].owner == 0));
    Writing w = {.page = {out, 0, cap}, .now = now, .indent = ""};
    uint32_t thing = 0;
    bool head = false, was_gone = false;  // was_gone: the block before was deleted, and the blank lines behind it are too many
    // Blank lines and remarks wait until it is clear what comes below them.
    const char *gap = at, *above = NULL;  // above: remarks directly over the next line, without a blank line between
    Row r;
    #define SKIP_BLANKS(from, to) for (Row skip; was_gone && after_blank(&w) && from < to;) { \
        const char *next = from; \
        if (!next_row(&next, to, &skip) || skip.kind != ROW_BLANK) break; \
        from = next; \
    }
    while (next_row(&at, end, &r)) {
        if (r.kind == ROW_BLANK) { above = NULL; continue; }
        if (r.kind == ROW_REMARK) { above = above ? above : r.start; continue; }
        if (!head) {                                               // qge scene 2
            head = true;
            put(&w, gap, r.start);
            put_row(&w, &r);
            if (scene_new) {
                put_new(&w, 0, false);
                Row next;
                const char *peek = at;
                if (next_row(&peek, end, &next) && next.kind != ROW_BLANK) end_line(&w);
            }
        } else if (r.kind == ROW_SECTION) {
            close_block(&w);
            const bool is_thing = section_is(&r, "thing"), is_land = section_is(&r, "land"), gone = is_land ? !now->land.h : is_thing && world_index(now, f.id[thing]) == NO_THING;
            const char *to = gone && above ? above : r.start;
            SKIP_BLANKS(gap, to)
            put(&w, gap, to);
            if (gap < to) fresh_line(&w);
            was_gone = gone;
            if (!gone) put_row(&w, &r);
            open_block(&w, gone ? IN_GONE : is_land ? IN_LAND : is_thing ? IN_THING : section_is(&r, "scene") ? IN_ROOM : IN_LATER, is_thing ? f.id[thing] : section_is(&r, "scene") ? 0 : NO_THING);
            if (is_thing && !gone && say_all && !f.said[thing]) {
                char id[16];
                Row first;
                Pair p;
                for (const char *peek = at; next_row(&peek, end, &first) && first.kind != ROW_SECTION;)
                    if (pair_of(&first, &p)) { look_like(&w, &first, &p); break; }
                const PropValue v = {.n = {f.id[thing]}};
                prop_to_text(&THING_TABLE.props[0], &v, id, sizeof id);
                put_pair(&w, "id", id);
            }
            thing += is_thing;
        } else if (w.in != IN_GONE) {
            Pair p;
            put(&w, gap, r.start);
            if (w.in == IN_HEAD || !pair_of(&r, &p)) return 0;
            if (w.in == IN_LATER) put_row(&w, &r);
            else if (w.in == IN_LAND) take_land(&w, &r, &p);
            else take_pair(&w, &r, &p);
        }
        gap = at, above = NULL;
    }
    close_block(&w);
    SKIP_BLANKS(gap, end)
    #undef SKIP_BLANKS
    put(&w, gap, end);
    if (was_gone && gap == end)                                    // the last one of the file is gone: no empty lines at the end
        while (after_blank(&w)) {
            size_t to = w.page.at - 1;
            while (to && w.page.to[to - 1] != '\n') to--;
            if (!to) break;
            w.page.at = to;
        }
    if (now->land.h && !f.has_land) put_new(&w, NEW_LAND, false);
    for (uint32_t i = 0; i < now->count; i++)
        if (!f.known[i]) put_new(&w, now->ids[i], !silent);
    return w.page.at;
}

// ---- the proof ----
static bool same_values(const PropTable *table, const void *a, const void *b, Given given) {
    for (uint32_t i = 0; i < table->count; i++)
        if (given_has(given, i) && memcmp((const char *)a + table->props[i].at, (const char *)b + table->props[i].at, table->props[i].bytes) != 0) return false;
    return true;
}
static uint32_t remarks_in(const World *w) {
    uint32_t count = 0;
    for (uint32_t i = 0; i < w->own_count; i++) count += w->own[i].what == OWN_REMARK || w->own[i].what == OWN_REMARK_ABOVE;
    return count;
}
// Everything that a scene file can say, and nothing that a kind gave. Remarks may stand with somebody else now, but none may be missing.
static bool says_the_same(const World *a, const World *b) {
    if (a->count != b->count || !given_same(a->scene.given, b->scene.given) || !same_values(&SCENE_TABLE, &a->scene, &b->scene, a->scene.given) || remarks_in(a) < remarks_in(b)) return false;
    if (memcmp(&a->land, &b->land, sizeof a->land) != 0) return false;
    for (uint32_t i = 0; i < a->count; i++)
        if (a->ids[i] != b->ids[i] || !given_same(a->things[i].given, b->things[i].given) || !same_values(&THING_TABLE, &a->things[i], &b->things[i], a->things[i].given)) return false;
    #define IS_REMARK(w, i) ((w)->own[i].what == OWN_REMARK || (w)->own[i].what == OWN_REMARK_ABOVE)
    for (uint32_t i = 0, k = 0;; i++, k++) {
        while (i < a->own_count && IS_REMARK(a, i)) i++;
        while (k < b->own_count && IS_REMARK(b, k)) k++;
        if (i == a->own_count || k == b->own_count) return i == a->own_count && k == b->own_count;
        if (a->own[i].owner != b->own[k].owner || a->own[i].what != b->own[k].what || strcmp(own_name(a, i), own_name(b, k)) != 0 || strcmp(own_value(a, i), own_value(b, k)) != 0) return false;
    }
    #undef IS_REMARK
}

uint32_t scene_whole_files(const WorldWork *k) { return k->whole_scenes; }
size_t scene_change(const char *text, size_t bytes, const World *now, World *back, WorldWork *k, char *out, size_t cap, SceneError *error) {
    SceneError why = {0};
    size_t n = rewrite(text, bytes, now, out, cap);
    if (error) *error = why;
    if (n > cap) return 0;                                         // and no other file only because it would be shorter
    k->whole_scenes += n == 0;
    if (!n || !scene_read(back, k, out, n, &why) || !says_the_same(back, now)) {
        k->whole_scenes += n != 0;
        n = scene_write(now, out, cap);
        why = (SceneError){0};
        if (n && !scene_read(back, k, out, n, &why)) n = 0;
        else if (n && !says_the_same(back, now)) n = 0, refuse(why.message, "this change cannot be written into a scene file", NULL);
    }
    if (error) *error = why;
    return n;
}

// ---- the remarks of one thing ----
bool scene_copy_remarks(const char *text, size_t bytes, const World *from, uint32_t id, World *to, uint32_t copy) {
    static _Thread_local Family f;
    uint32_t over = 0, above = 0, thing = 0;                       // over: lines directly above its [thing]. The world also has those that stand farther up
    const char *at = text, *end = text + bytes;
    Row r;
    if (meet(&f, text, end, from))
        while (next_row(&at, end, &r)) {
            if (r.kind == ROW_REMARK) { over++; continue; }
            if (section_is(&r, "thing") && f.id[thing++] == id) break;
            over = 0;
        }
    for (uint32_t i = own_first(from, id); i < from->own_count && from->own[i].owner == id; i++) above += from->own[i].what == OWN_REMARK_ABOVE;
    char line[OWN_VALUE];                                          // `from` may be `to`, whose texts move
    for (uint32_t n = 0;; n++) {
        const uint32_t i = own_first(from, id) + n;
        if (i >= from->own_count || from->own[i].owner != id || from->own[i].what > OWN_REMARK) return true;
        const uint8_t what = from->own[i].what;
        if (what == OWN_REMARK_ABOVE && n + over < above) continue;
        const uint32_t length = (uint32_t)strlen(own_value(from, i));
        memcpy(line, own_value(from, i), length);
        uint32_t before = own_first(to, copy);
        while (before < to->own_count && to->own[before].owner == copy && to->own[before].what <= what) before++;
        if (!own_insert(to, before, copy, what, "", 0, line, length)) return false;
    }
}
