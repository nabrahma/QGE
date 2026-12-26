// What the game remembers, as lines of "path = value": for `qge state`, and for the expectations of `qge play`.
#include "agent/inner.h"
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

bool look_open(Look *l, Arena *a) {
    Look *both = arena_push(a, 2 * sizeof *both, 16);      // the second is for the kinds
    for (int i = 0; both && i < 2; i++) both[i] = (Look){.text = arena_push(a, LOOK_BYTES, 1), .lines = arena_push(a, LOOK_LINES * sizeof(LookLine), 4)};
    if (!both || !both[1].lines) return false;             // what does not fit once does not fit later either
    *l = both[0];
    l->kinds = &both[1];
    return true;
}

// One line: a path, and a value in the form that Lua would accept.
LookLine *look_add(Look *l, const char *path, const char *format, ...) {
    size_t n = strlen(path) + 1, room = LOOK_BYTES - l->used;
    if (l->count == LOOK_LINES || room <= n) { l->cut = true; return NULL; }
    va_list arguments;
    va_start(arguments, format);
    int m = vsnprintf(l->text + l->used + n, room - n, format, arguments);
    va_end(arguments);
    if (m < 0 || (size_t)m >= room - n) { l->cut = true; return NULL; }
    memcpy(l->text + l->used, path, n);
    LookLine *line = &l->lines[l->count++];
    *line = (LookLine){.path = (uint32_t)l->used, .value = (uint32_t)(l->used + n)};
    l->used += n + (size_t)m + 1;
    return line;
}

Short look_short(const char *value) {
    enum { SHOWN = 151 };                                  // with the first quote
    Short s;
    size_t n = strlen(value);
    if (n <= SHOWN + 1) { snprintf(s.text, sizeof s.text, "%s", value); return s; }
    for (n = SHOWN; n > 1 && ((uint8_t)value[n] & 0xC0) == 0x80;) n--;                 // no half letters
    snprintf(s.text, sizeof s.text, "%.*s%s...", (int)n, value, value[0] == '"' ? "\"" : "");
    return s;
}

bool is_name(const char *text) {
    if (!*text || (*text >= '0' && *text <= '9')) return false;
    for (; *text; text++)
        if (*text != '_' && !(*text >= '0' && *text <= '9') && !(*text >= 'a' && *text <= 'z') && !(*text >= 'A' && *text <= 'Z')) return false;
    return true;
}

// Turns lines of script_look, "depth<tab>name<tab>value", into paths, as long as they are deeper than `depth_of_top`. They are
// fields of `top`, which is the line top_line. Returns where it stopped.
char *look_at_fields(Look *l, char *text, size_t depth_of_top, const char *top, uint32_t top_line) {
    enum { DEPTHS = 40 };
    char path[4096];
    size_t length[DEPTHS] = {0};
    uint32_t line_of[DEPTHS] = {0};
    snprintf(path, sizeof path, "%s", top);
    length[0] = strlen(path);
    line_of[0] = top_line;
    char *at = text;
    for (char *end; (end = strchr(at, '\n')) != NULL; at = end + 1) {
        if ((size_t)atoi(at) <= depth_of_top) return at;
        *end = 0;
        char *name = strchr(at, '\t'), *value = name ? strchr(name + 1, '\t') : NULL;
        if (!value) return end + 1;
        *name++ = 0;
        *value++ = 0;
        size_t depth = (size_t)atoi(at) - depth_of_top;
        if (depth >= DEPTHS - 1) { l->cut = true; continue; }
        size_t used = length[depth - 1];
        int n = snprintf(path + used, sizeof path - used, name[0] == '[' ? "%s" : is_name(name) ? ".%s" : "[\"%s\"]", name);
        if (n < 0 || (size_t)n >= sizeof path - used) { l->cut = true; continue; }
        length[depth] = used + (size_t)n;
        line_of[depth] = l->count;
        LookLine *line = look_add(l, path, "%s", *value ? value : "{}");
        if (!line) return end + 1;
        line->table = !*value;
        line->first = depth == 1;
        l->lines[line_of[depth - 1]].children++;
    }
    return at;
}

static void look_at_desk(Look *l, const Session *s) {
    const DeskState *d = session_desk(s);
    const DocSet *docs = session_docs(s);
    const StampDef *in_hand = desk_in_hand(d, docs);
    char path[160];
    look_add(l, "desk", "{}")->table = true;
    LookLine *papers = look_add(l, "desk.papers", "{}");
    papers->table = true;
    papers->children = d->paper_count;
#define PAPER(...) (snprintf(path, sizeof path, __VA_ARGS__), path)
    for (uint32_t i = 0; i < d->paper_count; i++) {
        const Paper *p = &d->papers[i];
        const DocDef *doc = desk_doc(docs, p->doc);
        LookLine *paper = look_add(l, PAPER("desk.papers[%u]", p->id), "{}");
        if (!paper) return;
        paper->table = true;
        ScriptPaper lies;
        desk_paper(d, docs, p->id, &lies);
        paper->children = 5;
        const uint32_t page = desk_page(p, doc);
        look_add(l, PAPER("desk.papers[%u].doc", p->id), "\"%s\"", doc->name ? doc->name : "");
        look_add(l, PAPER("desk.papers[%u].x", p->id), "%d", p->x / POS_ONE);
        look_add(l, PAPER("desk.papers[%u].y", p->id), "%d", p->y / POS_ONE);
        look_add(l, PAPER("desk.papers[%u].angle", p->id), "%d", (p->angle * 360 + 32768) / 65536 % 360);
        look_add(l, PAPER("desk.papers[%u].z", p->id), "%u", p->z);
        if (doc->page_count > 1) look_add(l, PAPER("desk.papers[%u].page", p->id), "%u", page + 1);
        if (lies.area) look_add(l, PAPER("desk.papers[%u].area", p->id), "\"%s\"", lies.area);
        if (lies.locked) look_add(l, PAPER("desk.papers[%u].locked", p->id), "true");
        if (p->slide_ticks) look_add(l, PAPER("desk.papers[%u].ticks_to_slide", p->id), "%u", p->slide_ticks);
        for (uint32_t k = 0; k < doc->item_count; k++) {
            const DocItem *item = &docs->items[doc->first_item + k];
            if (item->kind == DOC_PICTURE && item->text[0])
                look_add(l, PAPER(is_name(item->text) ? "desk.papers[%u].picture.%s" : "desk.papers[%u].picture[\"%s\"]", p->id, item->text), "\"%s\"", desk_shown_picture(d, p, item));
            if (item->kind != DOC_FIELD) continue;
            for (uint32_t f = 0; f < d->field_count; f++)
                if (d->fields[f].paper_id == p->id && d->fields[f].field == desk_field_key(item->text))
                    look_add(l, PAPER(is_name(item->text) ? "desk.papers[%u].text.%s" : "desk.papers[%u].text[\"%s\"]", p->id, item->text), "\"%s\"", d->fields[f].text);
        }
        for (uint32_t k = 0, number = 1; k < d->stamp_count; k++) {
            const StampRec *stamp = &d->stamps[k];
            if (stamp->paper_id != p->id) continue;
            const StampDef *art = desk_stamp(docs, stamp->art_id);
            look_add(l, PAPER("desk.papers[%u].stamps[%u].art", p->id, number), art ? "\"%s\"" : "nil", art ? art->name : "");
            look_add(l, PAPER("desk.papers[%u].stamps[%u].x", p->id, number), "%d", stamp->x / STAMP_ONE);
            look_add(l, PAPER("desk.papers[%u].stamps[%u].y", p->id, number), "%d", stamp->y / STAMP_ONE);
            number++;
        }
    }
#undef PAPER
    if (d->held >= 0) look_add(l, "desk.held", "%u", d->papers[d->held].id);
    if (docs->stamp_count) look_add(l, "desk.tool", in_hand ? "\"%s\"" : "nil", in_hand ? in_hand->name : "");
}

void look_at(Look *l, Session *s, char *scratch, size_t scratch_bytes) {
    l->count = l->kinds->count = 0;
    l->used = l->kinds->used = 0;
    l->cut = l->kinds->cut = false;
    bool cut;
    session_look(s, scratch, scratch_bytes, &cut);         // "0<tab>state<tab>" and what is in it, then "0<tab>things<tab>", then "0<tab>kinds<tab>"
    char *kinds = strstr(scratch, "\n0\tkinds\t\n");
    if (kinds) {
        look_at_kinds(l, strchr(kinds + 1, '\n') + 1);
        kinds[1] = 0;                                      // the things end here
    }
    *(kinds ? &l->kinds->cut : &l->cut) |= cut;
    LookLine *state = look_add(l, "state", "{}");
    state->table = true;
    char *rest = strchr(scratch, '\n');
    if (rest) rest = look_at_fields(l, rest + 1, 0, "state", 0);
    if (session_has_room(s)) look_at_room(l, s, rest);
    if (!session_has_room(s) || session_desk(s)->paper_count) look_at_desk(l, s);
}

// ---- finding ----
// state["score"] means state.score.
static void plain_path(const char *path, uint32_t bytes, char *to, size_t cap) {
    size_t used = 0;
    for (uint32_t i = 0; i < bytes && used + 1 < cap; i++) {
        const char *close = path[i] == '[' && i + 1 < bytes && path[i + 1] == '"' ? memchr(path + i + 2, '"', bytes - i - 2) : NULL;
        char name[80];
        if (close && close + 1 < path + bytes && close[1] == ']' && (size_t)(close - path - i - 2) < sizeof name) {
            size_t n = (size_t)(close - path - i - 2);
            memcpy(name, path + i + 2, n);
            name[n] = 0;
            if (is_name(name) && used + n + 2 < cap) {
                to[used++] = '.';
                memcpy(to + used, name, n);
                used += n;
                i += (uint32_t)n + 3;
                continue;
            }
        }
        to[used++] = path[i];
    }
    to[used] = 0;
}

const LookLine *look_find(const Look *l, const char *path) {
    for (uint32_t i = 0; i < l->count; i++)
        if (strcmp(l->text + l->lines[i].path, path) == 0) return &l->lines[i];
    return NULL;
}

static void say_unknown(const Look *l, const World *w, const char *path, char *out, size_t cap) {
    Nearest near;
    const char *field, *first;
    char name[AGENT_WORD + 1];
    nearest_start(&near, path, strlen(path));
    for (uint32_t i = 0; i < l->count; i++) nearest_try(&near, l->text + l->lines[i].path, strlen(l->text + l->lines[i].path));
    const uint32_t id = room_thing(w, path, &field);
    for (const LookLine *line = NULL; id && (line = room_next_of_kind(l, w, id, line, &first)) != NULL;) {
        const int n = snprintf(name, sizeof name, "%.*s%s", (int)(field - path), path, first);
        if (n > 0 && (size_t)n < sizeof name) nearest_try(&near, name, (size_t)n);
    }
    const char *found = nearest_found(&near);
    snprintf(out, cap, "%s does not exist in this tick%s%s%s", path, found ? ". Did you mean " : "", found ? found : "", found ? "?" : "");
}

// ---- expectations ----
static int compare_numbers(const char *a, const char *b) { // -1, 0 or 1
    int64_t x, y;
    if (parse_whole(a, strlen(a), INT64_MIN, INT64_MAX, &x) && parse_whole(b, strlen(b), INT64_MIN, INT64_MAX, &y)) return (x > y) - (x < y);
    double p = strtod(a, NULL), q = strtod(b, NULL);
    return (p > q) - (p < q);
}
static bool holds(ExpectOp op, int order) {
    switch (op) {
    case OP_EQUAL: return order == 0;
    case OP_NOT_EQUAL: return order != 0;
    case OP_LESS: return order < 0;
    case OP_LESS_EQUAL: return order <= 0;
    case OP_MORE: return order > 0;
    case OP_MORE_EQUAL: return order >= 0;
    case OP_HAS: return false;
    }
    return false;
}

// A text that on_draw wrote, or that stands on a paper which is on the screen, also when another one lies on top of it.
static bool on_screen(Session *s, const char *text) {
    if (session_drew_text(s, text)) return true;
    const DeskState *d = session_desk(s);
    const DocSet *docs = session_docs(s);
    for (uint32_t i = 0; i < d->paper_count; i++) {
        const Paper *p = &d->papers[i];
        const DocDef *doc = desk_doc(docs, p->doc);
        if (abs(p->x - CANVAS_W / 2 * POS_ONE) >= (CANVAS_W + doc->w) / 2 * POS_ONE || abs(p->y - CANVAS_H / 2 * POS_ONE) >= (CANVAS_H + doc->h) / 2 * POS_ONE) continue;
        for (uint32_t k = 0; k < doc->item_count; k++) {
            const DocItem *item = &docs->items[doc->first_item + k];
            if (item->page != desk_page(p, doc)) continue;         // the other sides cannot be seen
            if (item->kind == DOC_TEXT && strstr(item->text, text)) return true;
            for (uint32_t f = 0; f < d->field_count && item->kind == DOC_FIELD; f++)
                if (d->fields[f].paper_id == p->id && d->fields[f].field == desk_field_key(item->text) && strstr(d->fields[f].text, text)) return true;
        }
    }
    return false;
}

bool look_expect(Look *l, Session *s, const Expect *e, char *got, size_t cap) {
    char path[512], wanted[SCRIPT_LINE_MAX + 3], as_always[OWN_VALUE + 8];
    snprintf(wanted, sizeof wanted, "%.*s", (int)e->value_bytes, e->value);
    bool quoted = wanted[0] == '"';
    if (quoted) wanted[strlen(wanted) - 1] = 0;            // the last quote, or the end of a text that is too long to be anywhere
    const char *text = wanted + 1;
    if (e->kind == EXPECT_DRAWN || e->kind == EXPECT_NOT_DRAWN) {
        snprintf(got, cap, e->kind == EXPECT_DRAWN ? "it is not on the screen" : "it is on the screen");
        return on_screen(s, text) == (e->kind == EXPECT_DRAWN);
    }

    plain_path(e->path, e->path_bytes, path, sizeof path);
    const World *w = session_world(s);
    room_plain_path(w, path, sizeof path);
    const LookLine *line = look_find(l, path);
    const char *text_of = l->text, *field = NULL;
    if (!line && e->kind == EXPECT_VALUE && room_default(w, path, as_always, sizeof as_always)) line = look_add(l, path, "%s", as_always);
    const uint32_t id = line ? 0 : room_thing(w, path, &field);
    if (id && (line = room_of_kind(l, w, id, field)) != NULL) text_of = l->kinds->text;
    if (!line && (l->cut || (id && l->kinds->cut))) {
        snprintf(got, cap, "the game remembers more than a command can look at, and this is not in the part that was seen");
        return false;
    }
    const char *value = line ? text_of + line->value : "nil";
    const bool absent = strcmp(value, "nil") == 0;         // a property that can be nothing, such as parent, has a line that says nil
    if (strcmp(wanted, "nil") == 0) {
        if (!absent) snprintf(got, cap, "it is %s", look_short(value).text);
        else snprintf(got, cap, line ? "it is nil" : "it does not exist");
        return absent == (e->op == OP_EQUAL);
    }
    if (!line) { say_unknown(l, w, path, got, cap); return false; }                    // also for ~=: a name that is spelt wrong is no success
    if (e->kind == EXPECT_COUNT) {
        if (line->table) snprintf(got, cap, "there are %u", line->children);
        else snprintf(got, cap, "it is no table, it is %s", look_short(value).text);
        if (!line->table) return false;
        snprintf(path, sizeof path, "%u", line->children);
        return holds(e->op, compare_numbers(path, wanted));
    }
    if (line->table) { snprintf(got, cap, "it is a table: use count, or one of its entries"); return false; }
    snprintf(got, cap, "it is %s", look_short(value).text);
    if ((value[0] == '"') != quoted) return e->op == OP_NOT_EQUAL;                      // a number and a text are never equal, and have no order
    if (!quoted) {
        bool number = value[0] == '-' || (value[0] >= '0' && value[0] <= '9'), wanted_number = wanted[0] == '-' || (wanted[0] >= '0' && wanted[0] <= '9') || wanted[0] == '.';
        if (number && wanted_number) return holds(e->op, compare_numbers(value, wanted));
        return e->op == OP_NOT_EQUAL ? strcmp(value, wanted) != 0 : e->op == OP_EQUAL && strcmp(value, wanted) == 0;
    }
    const size_t n = strlen(value) - 2, wanted_bytes = strlen(text);                   // without the quotes
    if (e->op == OP_HAS) {
        const char *found = strstr(value + 1, text);
        return found && found + wanted_bytes <= value + 1 + n;
    }
    const int order = memcmp(value + 1, text, n < wanted_bytes ? n : wanted_bytes);
    return holds(e->op, order ? order : (n > wanted_bytes) - (n < wanted_bytes));
}

bool look_value(Look *l, const World *w, const char *path, char *out, size_t cap, uint64_t *whole) {
    char plain[512], as_always[OWN_VALUE + 8];
    plain_path(path, (uint32_t)strlen(path), plain, sizeof plain);
    room_plain_path(w, plain, sizeof plain);
    const LookLine *line = look_find(l, plain);
    const char *text_of = l->text, *field = NULL;
    if (!line && room_default(w, plain, as_always, sizeof as_always)) line = look_add(l, plain, "%s", as_always);
    const uint32_t id = line ? 0 : room_thing(w, plain, &field);
    if (id && (line = room_of_kind(l, w, id, field)) != NULL) text_of = l->kinds->text;
    if (!line) snprintf(out, cap, "nil");
    else if (line->table) snprintf(out, cap, "a table of %u", line->children);
    else snprintf(out, cap, "%s", look_short(text_of + line->value).text);
    if (!whole) return line != NULL;
    const char *all = line && !line->table ? text_of + line->value : out;
    *whole = hash_bytes(HASH_START, all, strlen(all));
    return line != NULL;
}

// ---- qge state ----
static struct { uint64_t last; uint32_t count; bool there; } C;              // --changes: what it was in the tick before
bool state_visit(Walk *w) {
    if (w->o->changes) {
        char now[sizeof(Short)];
        uint64_t whole;                                    // of a long text only the start is printed, and its end may be what changed
        look_at(&w->look, w->app.session, w->scratch, SCRATCH_BYTES);
        const bool there = look_value(&w->look, session_world(w->app.session), w->o->path, now, sizeof now, &whole);
        C.there |= there;
        if (w->tick && whole == C.last) return true;
        if (w->tick || there) say("tick %u: %s", w->tick, now), C.count++;
        C.last = whole;
        return true;
    }
    if (w->tick == w->o->diff) look_at(&w->before, w->app.session, w->scratch, SCRATCH_BYTES);
    return true;
}

bool path_below(const char *path, const char *top) {       // state.player and everything in it
    size_t n = strlen(top);
    return !n || (strncmp(path, top, n) == 0 && (!path[n] || path[n] == '.' || path[n] == '['));
}

static uint32_t say_values(const Look *l, const World *w, const char *top) {
    uint32_t count = 0, in_thing = 0;                      // of one thing every property gets its line
    for (uint32_t i = 0; i < l->count; i++)
        if (l->lines[i].thing && path_below(top, l->text + l->lines[i].path)) in_thing = l->lines[i].thing;
    for (uint32_t i = 0; i < l->count; i++) {
        const LookLine *line = &l->lines[i];
        if (!path_below(l->text + line->path, top) || (line->table && line->children)) continue;
        if (line->table && strncmp(l->text + line->path, "desk", 4) == 0) continue;
        if (!in_thing && strncmp(l->text + line->path, "room", 4) == 0) continue;
        say("%s = %s", l->text + line->path, look_short(l->text + line->value).text);
        count++;
    }
    return count + (in_thing ? say_of_kind(l, w, in_thing, top) : say_things(l, top));
}

// Which line has this path? A table of 2^17 places for at most 2^16 lines.
enum { PLACES = 2 * LOOK_LINES };
static uint32_t places[PLACES];
static void make_places(const Look *l) {
    memset(places, 0, sizeof places);
    for (uint32_t i = 0; i < l->count; i++) {
        uint32_t at = hash_name(l->text + l->lines[i].path) % PLACES;
        while (places[at]) at = (at + 1) % PLACES;
        places[at] = i + 1;
    }
}
static const LookLine *find_fast(const Look *l, const char *path) {
    for (uint32_t at = hash_name(path) % PLACES; places[at]; at = (at + 1) % PLACES)
        if (strcmp(l->text + l->lines[places[at] - 1].path, path) == 0) return &l->lines[places[at] - 1];
    return NULL;
}

// room.imp, the table of a kind: only how many there are is worth a word.
static bool is_kind(const Look *l, const LookLine *line) { return line->table && !line->thing && strncmp(l->text + line->path, "room", 4) == 0; }

// What Lua sees where `l` has no line for this field of a thing. A property has none as long as it is what it always was, and an own
// field none as long as it is that of the kind. So it is neither new nor gone. NULL: there is really nothing.
static const char *behind(const Look *l, const World *w, uint32_t id, const char *path, char *out, size_t cap) {
    char thing[96];
    if (!id) return NULL;
    room_path(w, id, thing, sizeof thing);
    if (!path_below(path, thing)) return NULL;
    const char *field = path + strlen(thing);
    if (field[0] == '.' && !strpbrk(field + 1, ".[") && room_first_value(w, field + 1, out, cap)) return out;
    const LookLine *line = room_of_kind(l, w, id, field);
    return !line ? NULL : line->table ? "a table" : l->kinds->text + line->value;
}

static uint32_t say_changes(const Look *was, const Look *is, const World *w) {
    char kept[OWN_VALUE + 8];
    uint32_t count = 0, thing = 0;                         // the one whose lines these are
    const char *known = NULL;                              // a thing that came, or a table that went: one line says it all
    make_places(was);
    for (uint32_t i = 0; i < is->count; i++) {
        const LookLine *line = &is->lines[i], *old = find_fast(was, is->text + line->path);
        const char *value = is->text + line->value, *before = NULL;
        if (line->thing) thing = line->thing;
        if (known && path_below(is->text + line->path, known)) continue;
        if (is_kind(is, line)) {
            if (!old || old->children == line->children || !asked_for(is->text + line->path)) continue;
            say("count %s = %u, was %u", is->text + line->path, line->children, old->children);
            count++;
            continue;
        }
        if (line->thing && !old && asked_for(is->text + line->path)) {
            known = is->text + line->path;
            say_thing(is, i, ", is new");
            count++;
            continue;
        }
        if (!asked_for(is->text + line->path) || (line->table && (line->children || (old && old->table && !old->children)))) continue;
        before = !old ? behind(was, w, thing, is->text + line->path, kept, sizeof kept) : old->table ? "a table" : was->text + old->value;
        if (before && strcmp(before, value) == 0) continue;
        if (before) say("%s = %s, was %s", is->text + line->path, look_short(value).text, look_short(before).text);
        else say("%s = %s, is new", is->text + line->path, look_short(value).text);
        count++;
    }
    make_places(is);
    known = NULL;
    for (uint32_t i = 0; i < was->count; i++) {
        const LookLine *line = &was->lines[i];
        const char *value = was->text + line->value, *now;
        if (line->thing) thing = line->thing;
        if (known && path_below(was->text + line->path, known)) continue;
        if ((line->thing || line->table) && !find_fast(is, was->text + line->path) && asked_for(was->text + line->path)) {
            known = was->text + line->path;
            say("%s is gone", known);
            count++;
            continue;
        }
        if (!asked_for(was->text + line->path) || line->table || find_fast(is, was->text + line->path)) continue;
        now = behind(is, w, thing, was->text + line->path, kept, sizeof kept);
        if (now && strcmp(now, value) == 0) continue;
        if (now) say("%s = %s, was %s", was->text + line->path, look_short(now).text, look_short(value).text);
        else say("%s is gone, was %s", was->text + line->path, look_short(value).text);
        count++;
    }
    return count;
}

int state_command(const Options *o) {
    if (o->input && o->bot) return wrong_use("either --input or --bot, not both");
    if (o->diff != NOT_GIVEN && o->at != NOT_GIVEN && o->diff >= o->at) return wrong_use("--diff %u must be an earlier tick than --at %u", o->diff, o->at);
    if (o->changes && !o->path) return wrong_use("--changes needs the name of one value: --path state.score");
    if (o->changes && o->diff != NOT_GIVEN) return wrong_use("either --changes or --diff, not both");
    memset(&C, 0, sizeof C);
    Walk *w = walk_open(o, FOR_STATE);
    if (!w) return end_fail("the game does not load");
    char top[256];
    if (o->diff != NOT_GIVEN && !look_open(&w->before, &w->arena)) { walk_close(w); return wrong_use("not enough memory"); }
    int code = 1;
    if (!walk_graphics(w, false) || !walk_hands(w, o->input, o->bot)) {
        end_fail("nothing was played");
    } else if (!walk_to(w, o->at)) {
        end_fail("nothing was played");
        code = 2;
    } else if (!walk_run(w)) {
        end_fail("it ended in tick %u", w->tick);
    } else if (o->diff != NOT_GIVEN && o->diff >= w->tick) {
        mistake("--diff %u must be an earlier tick than the last one, which is %u", o->diff, w->tick);
        end_fail("nothing to compare");
        code = 2;
    } else {
        char why[WHY_BYTES];
        look_at(&w->look, w->app.session, w->scratch, SCRATCH_BYTES);
        if (o->changes && C.there) {                       // a line in every tick in which it was not what it had been
            code = end_ok("%u value%s of %s up to tick %u", C.count, C.count == 1 ? "" : "s", o->path, w->tick);
            walk_close(w);
            return code;
        }
        plain_path(o->path ? o->path : "", o->path ? (uint32_t)strlen(o->path) : 0, top, sizeof top);
        room_plain_path(session_world(w->app.session), top, sizeof top);
        ask_for(session_world(w->app.session), top);
        const char *field = NULL;
        const uint32_t id = room_thing(session_world(w->app.session), top, &field);
        bool there = !*top || look_find(&w->look, top) || (o->diff != NOT_GIVEN && look_find(&w->before, top)) || (id && room_of_kind(&w->look, session_world(w->app.session), id, field));
        if (w->look.cut || w->look.kinds->cut) warning("the state is larger than what can be listed: the end is missing");
        if (!there) {
            say_unknown(&w->look, session_world(w->app.session), top, why, sizeof why);
            mistake("%s", why);
            end_fail("nothing to show in tick %u", w->tick);
        } else if (o->diff == NOT_GIVEN) {
            uint32_t count = say_values(&w->look, session_world(w->app.session), top);
            code = end_ok("tick %u, %u value%s", w->tick, count, count == 1 ? "" : "s");
        } else {
            uint32_t count = say_changes(&w->before, &w->look, session_world(w->app.session));
            code = end_ok("from tick %u to tick %u, %u change%s", o->diff, w->tick, count, count == 1 ? "" : "s");
        }
    }
    walk_close(w);
    return code;
}
