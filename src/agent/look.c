// What the game remembers, as lines of "path = value": for `qge state`, and for the expectations of `qge play`.
#include "agent/inner.h"
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

enum { TEXT_SHOWN = 150 };                                 // script_describe cuts texts there

bool look_open(Look *l, Arena *a) {
    *l = (Look){.text = arena_push(a, LOOK_BYTES, 1), .lines = arena_push(a, LOOK_LINES * sizeof(LookLine), 4)};
    return l->text && l->lines;
}

// One line: a path, and a value in the form that Lua would accept.
LookLine *look_add(Look *l, const char *path, const char *format, ...) {
    size_t n = strlen(path) + 1, room = LOOK_BYTES - l->used;
    if (l->count == LOOK_LINES || room < n + 1024) { l->cut = true; return NULL; }
    LookLine *line = &l->lines[l->count++];
    *line = (LookLine){.path = (uint32_t)l->used, .value = (uint32_t)(l->used + n)};
    memcpy(l->text + l->used, path, n);
    va_list arguments;
    va_start(arguments, format);
    int m = vsnprintf(l->text + line->value, 1024, format, arguments);
    va_end(arguments);
    l->used = line->value + (size_t)(m < 0 ? 0 : m < 1024 ? m : 1023) + 1;
    return line;
}

bool is_name(const char *text) {
    if (!*text || (*text >= '0' && *text <= '9')) return false;
    for (; *text; text++)
        if (*text != '_' && !(*text >= '0' && *text <= '9') && !(*text >= 'a' && *text <= 'z') && !(*text >= 'A' && *text <= 'Z')) return false;
    return true;
}

// Turns lines of script_describe, "depth<tab>name<tab>value", into paths, as long as they are deeper than `depth_of_top`. They are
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
        l->lines[line_of[depth - 1]].children++;
    }
    return at;
}

static void look_at_desk(Look *l, const Session *s) {
    const DeskState *d = session_desk(s);
    const DocSet *docs = session_docs(s);
    static const char *const TOOLS[] = {"nil", "\"connect\"", "\"refuse\""};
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
        paper->children = 5;
        look_add(l, PAPER("desk.papers[%u].doc", p->id), "\"%s\"", doc->name ? doc->name : "");
        look_add(l, PAPER("desk.papers[%u].x", p->id), "%d", p->x / POS_ONE);
        look_add(l, PAPER("desk.papers[%u].y", p->id), "%d", p->y / POS_ONE);
        look_add(l, PAPER("desk.papers[%u].angle", p->id), "%d", (p->angle * 360 + 32768) / 65536 % 360);
        look_add(l, PAPER("desk.papers[%u].z", p->id), "%u", p->z);
        if (p->slide_ticks) look_add(l, PAPER("desk.papers[%u].ticks_to_slide", p->id), "%u", p->slide_ticks);
        for (uint32_t k = 0; k < doc->item_count; k++) {
            const DocItem *item = &docs->items[doc->first_item + k];
            if (item->kind != DOC_FIELD) continue;
            for (uint32_t f = 0; f < d->field_count; f++)
                if (d->fields[f].paper_id == p->id && d->fields[f].field == desk_field_key(item->text))
                    look_add(l, PAPER(is_name(item->text) ? "desk.papers[%u].text.%s" : "desk.papers[%u].text[\"%s\"]", p->id, item->text), "\"%.*s\"", TEXT_SHOWN, d->fields[f].text);
        }
        for (uint32_t k = 0, number = 1; k < d->stamp_count; k++) {
            const StampRec *stamp = &d->stamps[k];
            if (stamp->paper_id != p->id) continue;
            look_add(l, PAPER("desk.papers[%u].stamps[%u].art", p->id, number), "%s", TOOLS[stamp->art_id <= 2 ? stamp->art_id : 0]);
            look_add(l, PAPER("desk.papers[%u].stamps[%u].x", p->id, number), "%d", stamp->x / STAMP_ONE);
            look_add(l, PAPER("desk.papers[%u].stamps[%u].y", p->id, number), "%d", stamp->y / STAMP_ONE);
            number++;
        }
    }
#undef PAPER
    if (d->held >= 0) look_add(l, "desk.held", "%u", d->papers[d->held].id);
    look_add(l, "desk.tool", "%s", TOOLS[d->tool <= 2 ? d->tool : 0]);
}

void look_at(Look *l, Session *s, char *scratch, size_t scratch_bytes) {
    l->count = 0;
    l->used = 0;
    l->cut = false;
    session_describe(s, scratch, scratch_bytes);           // "0<tab>state<tab>" and what is in it, then "0<tab>things<tab>"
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

static const LookLine *find(const Look *l, const char *path) {
    for (uint32_t i = 0; i < l->count; i++)
        if (strcmp(l->text + l->lines[i].path, path) == 0) return &l->lines[i];
    return NULL;
}

static void say_unknown(const Look *l, const char *path, char *out, size_t cap) {
    Nearest near;
    nearest_start(&near, path, strlen(path));
    for (uint32_t i = 0; i < l->count; i++) nearest_try(&near, l->text + l->lines[i].path, strlen(l->text + l->lines[i].path));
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
    room_plain_path(session_world(s), path, sizeof path);
    const LookLine *line = find(l, path);
    if (!line && e->kind == EXPECT_VALUE && room_default(session_world(s), path, as_always, sizeof as_always)) line = look_add(l, path, "%s", as_always);
    bool nil = strcmp(wanted, "nil") == 0;
    if (nil) {
        if (line) snprintf(got, cap, "it is %.200s", l->text + line->value);
        else snprintf(got, cap, "it does not exist");
        return !line == (e->op == OP_EQUAL);
    }
    if (!line) { say_unknown(l, path, got, cap); return false; }                       // also for ~=: a name that is spelt wrong is no success
    const char *value = l->text + line->value;
    if (e->kind == EXPECT_COUNT) {
        if (line->table) snprintf(got, cap, "there are %u", line->children);
        else snprintf(got, cap, "it is no table, it is %.200s", value);
        if (!line->table) return false;
        snprintf(path, sizeof path, "%u", line->children);
        return holds(e->op, compare_numbers(path, wanted));
    }
    if (line->table) { snprintf(got, cap, "it is a table: use count, or one of its entries"); return false; }
    snprintf(got, cap, "it is %.200s", value);
    if ((value[0] == '"') != quoted) return e->op == OP_NOT_EQUAL;                      // a number and a text are never equal, and have no order
    if (!quoted) {
        bool number = value[0] == '-' || (value[0] >= '0' && value[0] <= '9'), wanted_number = wanted[0] == '-' || (wanted[0] >= '0' && wanted[0] <= '9') || wanted[0] == '.';
        if (number && wanted_number) return holds(e->op, compare_numbers(value, wanted));
        return e->op == OP_NOT_EQUAL ? strcmp(value, wanted) != 0 : e->op == OP_EQUAL && strcmp(value, wanted) == 0;
    }
    char have[TEXT_SHOWN + 1];
    size_t n = strlen(value) - 2;
    snprintf(have, sizeof have, "%.*s", (int)n, value + 1);
    if (e->op == OP_HAS) return strstr(have, text) != NULL;
    if (n >= TEXT_SHOWN) { snprintf(got, cap, "it is too long to be compared whole. Use has"); return false; }
    return holds(e->op, strcmp(have, text));
}

// ---- qge state ----
bool state_visit(Walk *w) {
    if (w->tick == w->o->diff) look_at(&w->before, w->app.session, w->scratch, SCRATCH_BYTES);
    return true;
}

bool path_below(const char *path, const char *top) {       // state.player and everything in it
    size_t n = strlen(top);
    return !n || (strncmp(path, top, n) == 0 && (!path[n] || path[n] == '.' || path[n] == '['));
}

static uint32_t say_values(const Look *l, const char *top) {
    uint32_t count = 0;
    bool in_thing = false;                                 // of one thing every property gets its line
    for (uint32_t i = 0; i < l->count; i++) in_thing |= l->lines[i].thing && path_below(top, l->text + l->lines[i].path);
    for (uint32_t i = 0; i < l->count; i++) {
        const LookLine *line = &l->lines[i];
        if (!path_below(l->text + line->path, top) || (line->table && line->children)) continue;
        if (line->table && strncmp(l->text + line->path, "desk", 4) == 0) continue;
        if (!in_thing && strncmp(l->text + line->path, "room", 4) == 0) continue;
        say("%s = %s", l->text + line->path, l->text + line->value);
        count++;
    }
    return count + (in_thing ? 0 : say_things(l, top));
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

// A property of a thing has no line as long as it is what it always was, so it is neither new nor gone.
static const char *first_value(const World *w, const char *path, char *out, size_t cap) {
    const char *dot = strrchr(path, '.');
    return strncmp(path, "room", 4) == 0 && dot && room_first_value(w, dot + 1, out, cap) ? out : NULL;
}

static uint32_t say_changes(const Look *was, const Look *is, const World *w) {
    char first[OWN_VALUE + 8];
    uint32_t count = 0;
    const char *known = NULL;                              // a thing that came, or a table that went: one line says it all
    make_places(was);
    for (uint32_t i = 0; i < is->count; i++) {
        const LookLine *line = &is->lines[i], *old = find_fast(was, is->text + line->path);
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
        if (old && !old->table && strcmp(was->text + old->value, is->text + line->value) == 0) continue;
        if (old) say("%s = %s, was %s", is->text + line->path, is->text + line->value, old->table ? "a table" : was->text + old->value);
        else if (first_value(w, is->text + line->path, first, sizeof first)) say("%s = %s, was %s", is->text + line->path, is->text + line->value, first);
        else say("%s = %s, is new", is->text + line->path, is->text + line->value);
        count++;
    }
    make_places(is);
    known = NULL;
    for (uint32_t i = 0; i < was->count; i++) {
        const LookLine *line = &was->lines[i];
        if (known && path_below(was->text + line->path, known)) continue;
        if ((line->thing || line->table) && !find_fast(is, was->text + line->path) && asked_for(was->text + line->path)) {
            known = was->text + line->path;
            say("%s is gone", known);
            count++;
            continue;
        }
        if (!asked_for(was->text + line->path) || line->table || find_fast(is, was->text + line->path)) continue;
        if (first_value(w, was->text + line->path, first, sizeof first)) say("%s = %s, was %s", was->text + line->path, first, was->text + line->value);
        else say("%s is gone, was %s", was->text + line->path, was->text + line->value);
        count++;
    }
    return count;
}

int state_command(const Options *o) {
    if (o->input && o->bot) return wrong_use("either --input or --bot, not both");
    if (o->diff != NOT_GIVEN && o->at != NOT_GIVEN && o->diff >= o->at) return wrong_use("--diff %u must be an earlier tick than --at %u", o->diff, o->at);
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
        plain_path(o->path ? o->path : "", o->path ? (uint32_t)strlen(o->path) : 0, top, sizeof top);
        room_plain_path(session_world(w->app.session), top, sizeof top);
        ask_for(session_world(w->app.session), top);
        bool there = !*top || find(&w->look, top) || (o->diff != NOT_GIVEN && find(&w->before, top));
        if (w->look.cut) warning("the state is larger than what can be listed: the end is missing");
        if (!there) {
            say_unknown(&w->look, top, why, sizeof why);
            mistake("%s", why);
            end_fail("nothing to show in tick %u", w->tick);
        } else if (o->diff == NOT_GIVEN) {
            uint32_t count = say_values(&w->look, top);
            code = end_ok("tick %u, %u value%s", w->tick, count, count == 1 ? "" : "s");
        } else {
            uint32_t count = say_changes(&w->before, &w->look, session_world(w->app.session));
            code = end_ok("from tick %u to tick %u, %u change%s", o->diff, w->tick, count, count == 1 ? "" : "s");
        }
    }
    walk_close(w);
    return code;
}
