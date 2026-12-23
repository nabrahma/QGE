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
static LookLine *add(Look *l, const char *path, const char *format, ...) PRINTS(3, 4);
static LookLine *add(Look *l, const char *path, const char *format, ...) {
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

static bool is_name(const char *text) {
    if (!*text || (*text >= '0' && *text <= '9')) return false;
    for (; *text; text++)
        if (*text != '_' && !(*text >= '0' && *text <= '9') && !(*text >= 'a' && *text <= 'z') && !(*text >= 'A' && *text <= 'Z')) return false;
    return true;
}

// Turns the lines of script_describe, "depth<tab>name<tab>value", into paths.
static void look_at_state(Look *l, char *text) {
    enum { DEPTHS = 40 };
    char path[4096];
    size_t length[DEPTHS] = {0};
    uint32_t line_of[DEPTHS] = {0};
    for (char *at = text, *end; (end = strchr(at, '\n')) != NULL; at = end + 1) {
        *end = 0;
        char *name = strchr(at, '\t'), *value = name ? strchr(name + 1, '\t') : NULL;
        if (!value) return;
        *name++ = 0;
        *value++ = 0;
        size_t depth = (size_t)atoi(at);
        if (depth >= DEPTHS - 1) { l->cut = true; continue; }
        size_t used = depth ? length[depth - 1] : 0;
        int n = snprintf(path + used, sizeof path - used, !depth || name[0] == '[' ? "%s" : is_name(name) ? ".%s" : "[\"%s\"]", name);
        if (n < 0 || (size_t)n >= sizeof path - used) { l->cut = true; continue; }
        length[depth] = used + (size_t)n;
        line_of[depth] = l->count;
        LookLine *line = add(l, path, "%s", *value ? value : "{}");
        if (!line) return;
        line->table = !*value;
        if (depth) l->lines[line_of[depth - 1]].children++;
    }
}

static void look_at_desk(Look *l, const Session *s) {
    const DeskState *d = session_desk(s);
    const DocSet *docs = session_docs(s);
    static const char *const TOOLS[] = {"nil", "\"connect\"", "\"refuse\""};
    char path[160];
    add(l, "desk", "{}")->table = true;
    LookLine *papers = add(l, "desk.papers", "{}");
    papers->table = true;
    papers->children = d->paper_count;
#define PAPER(...) (snprintf(path, sizeof path, __VA_ARGS__), path)
    for (uint32_t i = 0; i < d->paper_count; i++) {
        const Paper *p = &d->papers[i];
        const DocDef *doc = desk_doc(docs, p->doc);
        LookLine *paper = add(l, PAPER("desk.papers[%u]", p->id), "{}");
        if (!paper) return;
        paper->table = true;
        paper->children = 5;
        add(l, PAPER("desk.papers[%u].doc", p->id), "\"%s\"", doc->name ? doc->name : "");
        add(l, PAPER("desk.papers[%u].x", p->id), "%d", p->x / POS_ONE);
        add(l, PAPER("desk.papers[%u].y", p->id), "%d", p->y / POS_ONE);
        add(l, PAPER("desk.papers[%u].angle", p->id), "%d", (p->angle * 360 + 32768) / 65536 % 360);
        add(l, PAPER("desk.papers[%u].z", p->id), "%u", p->z);
        if (p->slide_ticks) add(l, PAPER("desk.papers[%u].ticks_to_slide", p->id), "%u", p->slide_ticks);
        for (uint32_t k = 0; k < doc->item_count; k++) {
            const DocItem *item = &docs->items[doc->first_item + k];
            if (item->kind != DOC_FIELD) continue;
            for (uint32_t f = 0; f < d->field_count; f++)
                if (d->fields[f].paper_id == p->id && d->fields[f].field == desk_field_key(item->text))
                    add(l, PAPER(is_name(item->text) ? "desk.papers[%u].text.%s" : "desk.papers[%u].text[\"%s\"]", p->id, item->text), "\"%.*s\"", TEXT_SHOWN, d->fields[f].text);
        }
        for (uint32_t k = 0, number = 1; k < d->stamp_count; k++) {
            const StampRec *stamp = &d->stamps[k];
            if (stamp->paper_id != p->id) continue;
            add(l, PAPER("desk.papers[%u].stamps[%u].art", p->id, number), "%s", TOOLS[stamp->art_id <= 2 ? stamp->art_id : 0]);
            add(l, PAPER("desk.papers[%u].stamps[%u].x", p->id, number), "%d", stamp->x / STAMP_ONE);
            add(l, PAPER("desk.papers[%u].stamps[%u].y", p->id, number), "%d", stamp->y / STAMP_ONE);
            number++;
        }
    }
#undef PAPER
    if (d->held >= 0) add(l, "desk.held", "%u", d->papers[d->held].id);
    add(l, "desk.tool", "%s", TOOLS[d->tool <= 2 ? d->tool : 0]);
}

void look_at(Look *l, Session *s, char *scratch, size_t scratch_bytes) {
    l->count = 0;
    l->used = 0;
    l->cut = false;
    session_describe(s, scratch, scratch_bytes);
    look_at_state(l, scratch);
    look_at_desk(l, s);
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
    char path[512], wanted[SCRIPT_LINE_MAX + 3];
    snprintf(wanted, sizeof wanted, "%.*s", (int)e->value_bytes, e->value);
    bool quoted = wanted[0] == '"';
    if (quoted) wanted[strlen(wanted) - 1] = 0;            // the last quote, or the end of a text that is too long to be anywhere
    const char *text = wanted + 1;
    if (e->kind == EXPECT_DRAWN || e->kind == EXPECT_NOT_DRAWN) {
        snprintf(got, cap, e->kind == EXPECT_DRAWN ? "it is not on the screen" : "it is on the screen");
        return on_screen(s, text) == (e->kind == EXPECT_DRAWN);
    }

    plain_path(e->path, e->path_bytes, path, sizeof path);
    const LookLine *line = find(l, path);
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

static bool below(const char *path, const char *top) {     // state.player and everything in it
    size_t n = strlen(top);
    return !n || (strncmp(path, top, n) == 0 && (!path[n] || path[n] == '.' || path[n] == '['));
}

static uint32_t say_values(const Look *l, const char *top) {
    uint32_t count = 0;
    for (uint32_t i = 0; i < l->count; i++) {
        const LookLine *line = &l->lines[i];
        if (!below(l->text + line->path, top) || (line->table && line->children)) continue;
        if (line->table && strncmp(l->text + line->path, "desk", 4) == 0) continue;
        say("%s = %s", l->text + line->path, l->text + line->value);
        count++;
    }
    return count;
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

static uint32_t say_changes(const Look *was, const Look *is, const char *top) {
    uint32_t count = 0;
    make_places(was);
    for (uint32_t i = 0; i < is->count; i++) {
        const LookLine *line = &is->lines[i], *old = find_fast(was, is->text + line->path);
        if (!below(is->text + line->path, top) || (line->table && (line->children || (old && old->table && !old->children)))) continue;
        if (old && !old->table && strcmp(was->text + old->value, is->text + line->value) == 0) continue;
        if (old) say("%s = %s, was %s", is->text + line->path, is->text + line->value, old->table ? "a table" : was->text + old->value);
        else say("%s = %s, is new", is->text + line->path, is->text + line->value);
        count++;
    }
    make_places(is);
    for (uint32_t i = 0; i < was->count; i++) {
        const LookLine *line = &was->lines[i];
        if (!below(was->text + line->path, top) || line->table || find_fast(is, was->text + line->path)) continue;
        say("%s is gone, was %s", was->text + line->path, was->text + line->value);
        count++;
    }
    return count;
}

int state_command(const Options *o) {
    if (o->diff != NOT_GIVEN && o->at != NOT_GIVEN && o->diff >= o->at) return wrong_use("--diff %u must be an earlier tick than --at %u", o->diff, o->at);
    Walk *w = walk_open(o, FOR_STATE);
    if (!w) return end_fail("the game does not load");
    char top[256];
    plain_path(o->path ? o->path : "", o->path ? (uint32_t)strlen(o->path) : 0, top, sizeof top);
    if (o->diff != NOT_GIVEN && !look_open(&w->before, &w->arena)) { walk_close(w); return wrong_use("not enough memory"); }
    int code = 1;
    if (!walk_graphics(w, false) || !walk_hands(w, o->input, NULL)) {
        end_fail("nothing was played");
    } else if (!walk_to(w, o->at)) {
        end_fail("nothing was played");
        code = 2;
    } else if (!walk_run(w)) {
        end_fail("the game stopped in tick %u", w->tick);
    } else if (o->diff != NOT_GIVEN && o->diff >= w->tick) {
        mistake("--diff %u must be an earlier tick than the last one, which is %u", o->diff, w->tick);
        end_fail("nothing to compare");
        code = 2;
    } else {
        char why[WHY_BYTES];
        look_at(&w->look, w->app.session, w->scratch, SCRATCH_BYTES);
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
            uint32_t count = say_changes(&w->before, &w->look, top);
            code = end_ok("from tick %u to tick %u, %u change%s", o->diff, w->tick, count, count == 1 ? "" : "s");
        }
    }
    walk_close(w);
    return code;
}
