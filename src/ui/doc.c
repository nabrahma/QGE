// A text with undo. It is one plain array: a script has at most 64 KiB, and moving that takes a few microseconds.
// doc_edit is the only place that changes it, so undo cannot miss anything.
#include "ui/ui.h"
#include <string.h>

bool doc_init(TextDoc *d, Arena *a, uint32_t cap) {
    memset(d, 0, sizeof *d);
    d->cap = cap;
    d->line_cap = cap + 1;                                               // every byte may be a line break, so there are never too many lines
    d->step_cap = 8192;
    d->journal_cap = cap * 4;
    d->text = arena_push_zero(a, cap + 1, 16);
    d->lines = PUSH_ARRAY(a, uint32_t, d->line_cap);
    d->states = PUSH_ARRAY(a, uint8_t, d->line_cap);
    d->steps = PUSH_ARRAY(a, DocStep, d->step_cap);
    d->journal = PUSH_ARRAY(a, char, d->journal_cap);
    return d->text && d->lines && d->states && d->steps && d->journal && doc_set(d, "", 0);
}

// ---- where the lines start, and which of them start inside a long string or comment ----
// A state is 0, or the level of the open long bracket + 1, plus 128 for a comment.
static uint32_t long_bracket(const char *p, char bracket) {              // "[[" gives 1, "[==[" gives 3, anything else 0
    if (*p != bracket) return 0;
    uint32_t level = 1;
    while (p[level] == '=') level++;
    return p[level] == bracket && level < 100 ? level : 0;
}

static uint8_t scan_line(const char *p, const char *end, uint8_t state) {
    char quote = 0;
    while (p < end) {
        if (state) {
            uint32_t level = *p == ']' ? long_bracket(p, ']') : 0;
            if (level && level == (state & 127u)) p += level + 1, state = 0;
            else p++;
        } else if (quote) {
            if (*p == '\\' && p + 1 < end) p++;
            else if (*p == quote) quote = 0;
            p++;
        } else if (*p == '-' && p[1] == '-') {
            uint32_t level = long_bracket(p + 2, '[');
            if (!level) return 0;
            state = (uint8_t)(level | 128);
            p += level + 3;
        } else if (*p == '[' && long_bracket(p, '[')) {
            uint32_t level = long_bracket(p, '[');
            state = (uint8_t)level;
            p += level + 1;
        } else {
            if (*p == '"' || *p == '\'') quote = *p;
            p++;
        }
    }
    return state;
}

static bool count_lines(TextDoc *d) {
    uint32_t n = 0;
    uint8_t state = 0;
    for (uint32_t at = 0;;) {
        if (n == d->line_cap) return false;
        d->lines[n] = at;
        d->states[n++] = state;
        const char *end = memchr(d->text + at, '\n', d->length - at);
        if (!end) break;
        state = scan_line(d->text + at, end, state);
        at = (uint32_t)(end - d->text) + 1;
    }
    d->line_count = n;
    return true;
}

uint32_t doc_line_of(const TextDoc *d, uint32_t at) {
    uint32_t low = 0, high = d->line_count;
    while (high - low > 1) {
        uint32_t middle = (low + high) / 2;
        if (d->lines[middle] <= at) low = middle;
        else high = middle;
    }
    return low;
}
uint32_t doc_line_end(const TextDoc *d, uint32_t line) { return line + 1 < d->line_count ? d->lines[line + 1] - 1 : d->length; }
uint32_t doc_column_of(const TextDoc *d, uint32_t at) {
    uint32_t column = 0;
    for (uint32_t i = d->lines[doc_line_of(d, at)]; i < at; i++) column += (d->text[i] & 0xC0) != 0x80;
    return column;
}
uint32_t doc_next(const TextDoc *d, uint32_t at) {
    if (at < d->length) at++;
    while (at < d->length && (d->text[at] & 0xC0) == 0x80) at++;
    return at;
}
uint32_t doc_back(const TextDoc *d, uint32_t at) {
    if (at > 0) at--;
    while (at > 0 && (d->text[at] & 0xC0) == 0x80) at--;
    return at;
}

// ---- changing it ----
static bool change(TextDoc *d, uint32_t at, uint32_t remove, const char *add, uint32_t bytes) {
    if (at > d->length || remove > d->length - at || d->length - remove + bytes > d->cap) return false;
    memmove(d->text + at + bytes, d->text + at + remove, d->length - at - remove);
    memcpy(d->text + at, add, bytes);
    d->length += bytes - remove;
    d->text[d->length] = 0;
    d->version++;
    return count_lines(d);
}

bool doc_set(TextDoc *d, const char *text, uint32_t length) {
    d->step_count = d->step_now = d->journal_used = d->saved_step = 0;
    d->length = d->caret = d->anchor = 0;
    d->never_saved = d->typing = false;
    return change(d, 0, 0, text, length) || (d->length = 0, d->text[0] = 0, count_lines(d), false);
}

void doc_step(TextDoc *d) {
    d->group++;
    d->typing = false;
}

// Forgets the oldest eighth of the steps.
static void make_room(TextDoc *d) {
    uint32_t drop = d->step_now / 8 + 1;
    if (drop > d->step_now) drop = d->step_now;
    while (drop < d->step_now && d->steps[drop].group == d->steps[drop - 1].group) drop++;
    uint32_t bytes = drop < d->step_now ? d->steps[drop].bytes : d->journal_used;
    memmove(d->journal, d->journal + bytes, d->journal_used - bytes);
    memmove(d->steps, d->steps + drop, (d->step_now - drop) * sizeof *d->steps);
    d->step_now -= drop;
    d->step_count = d->step_now;
    d->journal_used -= bytes;
    for (uint32_t i = 0; i < d->step_now; i++) d->steps[i].bytes -= bytes;
    if (d->saved_step < drop) d->never_saved = true;
    else d->saved_step -= drop;
}

bool doc_edit(TextDoc *d, uint32_t at, uint32_t remove, const char *add, uint32_t bytes) {
    if (at > d->length || remove > d->length - at || d->length - remove + bytes > d->cap) return false;
    if (!remove && !bytes) return true;
    if (d->step_now < d->step_count) {                                   // a new edit forgets what was undone
        if (d->saved_step > d->step_now) d->never_saved = true;
        d->journal_used = d->steps[d->step_now].bytes;
        d->step_count = d->step_now;
    }
    if (remove + bytes > d->journal_cap / 2) {                           // too large to remember: then nothing before it can be undone either
        d->step_count = d->step_now = d->journal_used = 0;
        d->never_saved = true;
        return change(d, at, remove, add, bytes);
    }
    while (d->step_now == d->step_cap || d->journal_used + remove + bytes > d->journal_cap) make_room(d);
    DocStep s = {at, remove, bytes, d->group, d->journal_used};
    memcpy(d->journal + d->journal_used, d->text + at, remove);
    memcpy(d->journal + d->journal_used + remove, add, bytes);
    if (!change(d, at, remove, add, bytes)) {                            // too many lines
        change(d, at, bytes, d->journal + s.bytes, remove);
        return false;
    }
    d->journal_used += remove + bytes;
    d->steps[d->step_now++] = s;
    d->step_count = d->step_now;
    return true;
}

static void show_edit(TextDoc *d, uint32_t from, uint32_t to) {
    d->anchor = from;
    d->caret = to;
    d->show_caret = true;
}

bool doc_undo(TextDoc *d) {
    if (d->step_now == 0) return false;
    uint32_t group = d->steps[d->step_now - 1].group;
    while (d->step_now > 0 && d->steps[d->step_now - 1].group == group) {
        const DocStep s = d->steps[--d->step_now];
        change(d, s.at, s.added, d->journal + s.bytes, s.removed);
        show_edit(d, s.at + s.removed, s.at + s.removed);
    }
    doc_step(d);
    return true;
}

bool doc_redo(TextDoc *d) {
    if (d->step_now == d->step_count) return false;
    uint32_t group = d->steps[d->step_now].group;
    while (d->step_now < d->step_count && d->steps[d->step_now].group == group) {
        const DocStep s = d->steps[d->step_now++];
        change(d, s.at, s.removed, d->journal + s.bytes + s.removed, s.added);
        show_edit(d, s.at + s.added, s.at + s.added);
    }
    doc_step(d);
    return true;
}

void doc_saved(TextDoc *d) {
    d->saved_step = d->step_now;
    d->never_saved = false;
    doc_step(d);
}
bool doc_changed(const TextDoc *d) { return d->never_saved || d->saved_step != d->step_now; }

void doc_choose(TextDoc *d, uint32_t from, uint32_t to) {
    if (from > d->length) from = d->length;
    if (to > d->length) to = d->length;
    show_edit(d, from, to);
    doc_step(d);
}

// ---- finding ----
static char lower(char c) { return c >= 'A' && c <= 'Z' ? (char)(c + 32) : c; }

static bool here(const TextDoc *d, const char *what, uint32_t n, uint32_t at, bool any_case) {
    if (n > d->length - at) return false;
    if (!any_case) return memcmp(d->text + at, what, n) == 0;
    for (uint32_t i = 0; i < n; i++)
        if (lower(d->text[at + i]) != lower(what[i])) return false;
    return true;
}

bool doc_find(const TextDoc *d, const char *what, uint32_t from, bool backwards, bool any_case, uint32_t *found) {
    uint32_t n = (uint32_t)strlen(what), places = d->length + 1;
    if (!n || n > d->length) return false;
    for (uint32_t i = 0; i < places; i++) {
        uint32_t at = backwards ? (from + places - 1 - i % places) % places : (from + i) % places;
        if (here(d, what, n, at, any_case)) {
            *found = at;
            return true;
        }
    }
    return false;
}
