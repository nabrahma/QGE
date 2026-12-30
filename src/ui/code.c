// The code field: many lines in the code font, with colours, completion, hints and marks for mistakes.
// The text itself and undo are in doc.c.
#include "ui/ui_state.h"
#include <math.h>
#include <stdio.h>
#include <string.h>
#define ui ui_state

enum { INDENT = 2, TAB_STOP = 4, MAX_TOKENS = 512, MAX_FOUND = 48, LIST_ROWS = 9 };
static const uint32_t C_PLAIN = 0xFFDAE0E2u, C_KEYWORD = 0xFFE09AC9u, C_VALUE = 0xFFBEC47Fu, C_STRING = 0xFF8FC98Cu, C_NUMBER = 0xFFF0B47Fu,
                      C_COMMENT = 0xFF7B7168u, C_CALL = 0xFFE8C79Cu, C_ENGINE = 0xFF7F9CE8u, C_SIGN = 0xFF9A9692u;

typedef struct { uint32_t from, to, color; } Token;

static bool is_word(char c) { return (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9') || c == '_' || (c & 0x80); }
static bool is_digit(char c) { return c >= '0' && c <= '9'; }
static char small(char c) { return c >= 'A' && c <= 'Z' ? (char)(c + 32) : c; }
static bool same_letters(const char *a, const char *b, uint32_t n) {     // capitals do not matter, as in doc_find
    for (uint32_t i = 0; i < n; i++)
        if (small(a[i]) != small(b[i])) return false;
    return true;
}

static bool among(const char *list, const char *word, uint32_t n) {      // words with one space on each side
    for (const char *at = list; (at = strstr(at, " ")) != NULL && at[1]; at++)
        if (strncmp(at + 1, word, n) == 0 && at[1 + n] == ' ') return true;
    return false;
}
static const char KEYWORDS[] = " and break do else elseif end for function global goto if in local not or repeat return then until while ";
static const char VALUES[] = " true false nil self me state ";

static uint32_t bracket_level(const char *p, char c) {
    uint32_t n = 1;
    if (*p != c) return 0;
    while (p[n] == '=') n++;
    return p[n] == c ? n : 0;
}

// Cuts a line into coloured pieces. `state` says inside what it starts, see doc.c.
static uint32_t tokens_of(const TextDoc *d, uint32_t line, bool lua, Token out[MAX_TOKENS]) {
    const char *t = d->text;
    uint32_t at = d->lines[line], end = doc_line_end(d, line), n = 0;
    uint8_t state = d->states[line];
    if (!lua) {
        out[0] = (Token){at, end, C_PLAIN};
        return 1;
    }
    while (at < end && n < MAX_TOKENS) {
        uint32_t from = at, color = C_PLAIN;
        if (state || (t[at] == '-' && t[at + 1] == '-') || (t[at] == '[' && bracket_level(t + at, '['))) {
            bool comment = state ? (state & 128) != 0 : t[at] == '-';
            uint32_t level = state ? state & 127u : bracket_level(t + at + (comment ? 2 : 0), '[');
            color = comment ? C_COMMENT : C_STRING;
            if (!level) at = end;                                        // a comment to the end of the line
            else {
                if (!state) at += level + 1 + (comment ? 2 : 0);
                while (at < end && !(t[at] == ']' && bracket_level(t + at, ']') == level)) at++;
                if (at < end) at += level + 1;
                state = 0;
            }
        } else if (t[at] == '"' || t[at] == '\'') {
            char quote = t[at++];
            while (at < end && t[at] != quote) at += t[at] == '\\' && at + 1 < end ? 2 : 1;
            if (at < end) at++;
            color = C_STRING;
        } else if (is_digit(t[at]) || (t[at] == '.' && is_digit(t[at + 1]))) {
            while (at < end && (is_word(t[at]) || t[at] == '.')) at++;
            color = C_NUMBER;
        } else if (is_word(t[at])) {
            while (at < end && is_word(t[at])) at++;
            uint32_t next = at;
            while (next < end && t[next] == ' ') next++;
            bool field = from > d->lines[line] && (t[from - 1] == '.' || t[from - 1] == ':');
            if (!field && among(KEYWORDS, t + from, at - from)) color = C_KEYWORD;
            else if (!field && among(VALUES, t + from, at - from)) color = C_VALUE;
            else if (!field && at - from == 3 && memcmp(t + from, "qge", 3) == 0) color = C_ENGINE;
            else if (t[next] == '(' || t[next] == '"' || t[next] == '{') color = C_CALL;
        } else {
            color = t[at] == ' ' ? C_PLAIN : C_SIGN;
            at++;
        }
        if (n && out[n - 1].color == color && out[n - 1].to == from) out[n - 1].to = at;
        else out[n++] = (Token){from, at, color};
    }
    return n;
}

// ---- columns ----
static uint32_t column_of(const TextDoc *d, uint32_t line, uint32_t at) {
    uint32_t column = 0;
    for (uint32_t i = d->lines[line]; i < at; i++) {
        if (d->text[i] == '\t') column = (column / TAB_STOP + 1) * TAB_STOP;
        else column += (d->text[i] & 0xC0) != 0x80;
    }
    return column;
}
static uint32_t at_column(const TextDoc *d, uint32_t line, float column) {
    uint32_t at = d->lines[line], end = doc_line_end(d, line);
    while (at < end) {
        uint32_t next = doc_next(d, at);
        if (((float)column_of(d, line, at) + (float)column_of(d, line, next)) * 0.5f > column) break;
        at = next;
    }
    return at;
}
static uint32_t indent_of(const TextDoc *d, uint32_t line) {             // bytes
    uint32_t at = d->lines[line], end = doc_line_end(d, line), from = at;
    while (at < end && (d->text[at] == ' ' || d->text[at] == '\t')) at++;
    return at - from;
}

// ---- moving and changing ----
static uint32_t chosen_from(const TextDoc *d) { return d->caret < d->anchor ? d->caret : d->anchor; }
static uint32_t chosen_to(const TextDoc *d) { return d->caret > d->anchor ? d->caret : d->anchor; }

static void put(TextDoc *d, const char *text, uint32_t bytes) {          // instead of what is chosen
    uint32_t from = chosen_from(d), to = chosen_to(d);
    if (doc_edit(d, from, to - from, text, bytes)) d->caret = d->anchor = from + bytes;
    d->show_caret = true;
}
static void put_step(TextDoc *d, const char *text, uint32_t bytes) {
    doc_step(d);
    put(d, text, bytes);
    doc_step(d);
}

static uint32_t word_step(const TextDoc *d, uint32_t at, int way) {
    if (way > 0) {
        while (at < d->length && !is_word(d->text[at])) at++;
        while (at < d->length && is_word(d->text[at])) at++;
    } else {
        while (at > 0 && !is_word(d->text[at - 1])) at--;
        while (at > 0 && is_word(d->text[at - 1])) at--;
    }
    return at;
}

static void chosen_lines(const TextDoc *d, uint32_t *first, uint32_t *last) {
    uint32_t from = chosen_from(d), to = chosen_to(d);
    *first = doc_line_of(d, from);
    *last = doc_line_of(d, to);
    if (*last > *first && to == d->lines[*last]) --*last;                // nothing of that line is chosen
}

static void change_indent(TextDoc *d, int way) {
    uint32_t first, last;
    chosen_lines(d, &first, &last);
    doc_step(d);
    for (uint32_t line = first; line <= last; line++) {
        uint32_t at = d->lines[line], n = indent_of(d, line);
        if (way > 0 && doc_line_end(d, line) > at) doc_edit(d, at, 0, "  ", INDENT);
        else if (way < 0 && n) doc_edit(d, at, d->text[at] == '\t' ? 1 : n < INDENT ? n : INDENT, "", 0);
    }
    d->anchor = d->lines[first];
    d->caret = doc_line_end(d, last);
    doc_step(d);
}

void code_comment(TextDoc *d) {
    uint32_t first, last, least = UINT32_MAX;
    bool all = true;
    chosen_lines(d, &first, &last);
    for (uint32_t line = first; line <= last; line++) {
        uint32_t n = indent_of(d, line), at = d->lines[line] + n;
        if (at == doc_line_end(d, line)) continue;
        if (n < least) least = n;
        all &= d->text[at] == '-' && d->text[at + 1] == '-';
    }
    if (least == UINT32_MAX) return;
    uint32_t caret_line = doc_line_of(d, d->caret), column = d->caret - d->lines[caret_line];
    doc_step(d);
    for (uint32_t line = first; line <= last; line++) {
        uint32_t at = d->lines[line] + indent_of(d, line);
        if (at == doc_line_end(d, line)) continue;
        if (all) doc_edit(d, at, d->text[at + 2] == ' ' ? 3 : 2, "", 0);
        else doc_edit(d, d->lines[line] + least, 0, "-- ", 3);
    }
    if (first == last) {
        uint32_t end = doc_line_end(d, caret_line), moved = d->lines[caret_line] + (all ? (column > 3 ? column - 3 : 0) : column + 3);
        d->caret = d->anchor = moved < end ? moved : end;
    } else {
        d->anchor = d->lines[first];
        d->caret = doc_line_end(d, last);
    }
    d->show_caret = true;
    doc_step(d);
}

static void move_lines(TextDoc *d, int way) {
    uint32_t first, last;
    chosen_lines(d, &first, &last);
    if (way < 0 ? first == 0 : last + 1 == d->line_count) return;
    uint32_t upper = way < 0 ? first - 1 : last + 1, from = d->lines[upper], bytes = doc_line_end(d, upper) - from;
    char other[4096];
    if (bytes + 1 >= sizeof other) return;
    uint32_t anchor = d->anchor, caret = d->caret;
    doc_step(d);
    if (way < 0) {                                                       // the line above goes below
        memcpy(other + 1, d->text + from, bytes);
        other[0] = '\n';
        doc_edit(d, doc_line_end(d, last), 0, other, bytes + 1);
        doc_edit(d, from, bytes + 1, "", 0);
        d->anchor = anchor - bytes - 1, d->caret = caret - bytes - 1;
    } else {
        memcpy(other, d->text + from, bytes);
        other[bytes] = '\n';
        doc_edit(d, from - 1, bytes + 1, "", 0);
        doc_edit(d, d->lines[first], 0, other, bytes + 1);
        d->anchor = anchor + bytes + 1, d->caret = caret + bytes + 1;
    }
    d->show_caret = true;
    doc_step(d);
}

// Does the text before the caret open a block that `end` closes? 2: one that a bracket closes.
static int opens_block(const TextDoc *d, uint32_t line, uint32_t at) {
    Token tokens[MAX_TOKENS];
    uint32_t n = tokens_of(d, line, true, tokens);
    bool function = false;
    char last = 0;
    int result = 0;
    for (uint32_t i = 0; i < n && tokens[i].from < at; i++) {
        const Token *k = &tokens[i];
        if (k->color == C_COMMENT || k->color == C_STRING) continue;
        for (uint32_t c = k->from; c < k->to && c < at; c++)
            if (d->text[c] != ' ') last = d->text[c];
        if (k->color != C_KEYWORD) continue;
        const char *word = d->text + k->from;
        uint32_t length = k->to - k->from;
        if (length == 8 && memcmp(word, "function", 8) == 0) function = true;
        else if (length == 3 && memcmp(word, "end", 3) == 0) function = false, result = 0;
        else if ((length == 4 && memcmp(word, "then", 4) == 0) || (length == 2 && memcmp(word, "do", 2) == 0)) result = 1;
        else if ((length == 4 && memcmp(word, "else", 4) == 0) || (length == 6 && memcmp(word, "repeat", 6) == 0)) result = 3;
    }
    if (last == '{' || last == '(') return 2;
    if (function && last == ')') return 1;
    return result && is_word(last) ? result : 0;
}

static void new_line(TextDoc *d, bool lua) {
    uint32_t line = doc_line_of(d, chosen_from(d)), from = chosen_from(d), n = indent_of(d, line);
    if (n > from - d->lines[line]) n = from - d->lines[line];
    char text[512] = "\n", after[512];
    if (n > 200) n = 200;
    memcpy(text + 1, d->text + d->lines[line], n);
    int block = lua ? opens_block(d, line, from) : 0;
    uint32_t bytes = n + 1, more = 0;
    if (block) memset(text + bytes, ' ', INDENT), bytes += INDENT;
    if (block == 1 && chosen_to(d) == doc_line_end(d, doc_line_of(d, chosen_to(d)))) {
        // Is its end there already? Look at the next line that has something in it.
        uint32_t next = line + 1;
        while (next < d->line_count && indent_of(d, next) == doc_line_end(d, next) - d->lines[next]) next++;
        const char *word = next < d->line_count ? d->text + d->lines[next] + indent_of(d, next) : "";
        uint32_t deep = next < d->line_count ? indent_of(d, next) : 0;
        bool closed = deep > n || (deep == n && (strncmp(word, "end", 3) == 0 || strncmp(word, "else", 4) == 0));
        if (!closed) {
            memcpy(after, text, n + 1);
            memcpy(after + n + 1, "end", 3);
            more = n + 4;
        }
    } else if (block == 2 && (d->text[chosen_to(d)] == '}' || d->text[chosen_to(d)] == ')')) {
        memcpy(after, text, n + 1);                                      // the closing bracket goes on a line of its own
        more = n + 1;
    }
    doc_step(d);
    put(d, text, bytes);
    if (more) doc_edit(d, d->caret, 0, after, more);
    doc_step(d);
}

static void typed(TextDoc *d, const char *text) {
    static const char PAIRS[] = "()[]{}\"\"''";
    uint32_t bytes = (uint32_t)strlen(text);
    if (bytes == 1) {
        const char *pair = strchr(PAIRS, text[0]);
        bool opens = pair && ((pair - PAIRS) % 2 == 0), quote = text[0] == '"' || text[0] == '\'';
        char next = d->text[d->caret], before = d->caret ? d->text[d->caret - 1] : 0;
        if (pair && next == text[0] && d->caret == d->anchor && (!opens || quote)) {   // it is there already: go past it
            d->caret = d->anchor = d->caret + 1;
            return;
        }
        if (opens && d->caret != d->anchor) {                            // around what is chosen
            uint32_t from = chosen_from(d), to = chosen_to(d);
            doc_step(d);
            doc_edit(d, to, 0, pair + 1, 1);
            doc_edit(d, from, 0, text, 1);
            d->anchor = from + 1, d->caret = to + 1;
            doc_step(d);
            return;
        }
        if (opens && !is_word(next) && next != '"' && next != '\'' && !(quote && is_word(before))) {
            char both[2] = {text[0], pair[1]};
            if (!d->typing) doc_step(d);
            put(d, both, 2);
            d->caret = d->anchor = d->caret - 1;
            d->typing = true;
            return;
        }
    }
    if (!d->typing || text[0] == ' ') doc_step(d);                       // undo takes a word at a time
    put(d, text, bytes);
    d->typing = true;
}

// ---- completion ----
static struct {
    const TextDoc *doc;                                                  // NULL = closed
    uint32_t from, version, chosen, count, first;                        // first: the line at the top
    Rect rows;                                                           // where they are on the screen
    struct { const char *name, *detail, *help; uint32_t bytes; int score; } found[MAX_FOUND];
} list;

static int fits(const char *name, uint32_t n, const char *typed_text, uint32_t bytes) {   // 0 = not at all, more = better
    if (bytes > n) return 0;
    bool same = strncmp(name, typed_text, bytes) == 0;
    if (same) return n == bytes ? 1 : 100;
    uint32_t at = 0;
    for (uint32_t i = 0; i < n && at < bytes; i++) {
        char a = name[i], b = typed_text[at];
        if (a == b || (a >= 'A' && a <= 'Z' && a + 32 == b)) at++;
    }
    return at == bytes ? 20 : 0;                                         // its letters in this order, with others between
}

static void offer(const char *name, uint32_t bytes, const char *detail, const char *help, int score) {
    for (uint32_t i = 0; i < list.count; i++)
        if (list.found[i].bytes == bytes && memcmp(list.found[i].name, name, bytes) == 0) return;
    uint32_t at = list.count;
    while (at > 0 && list.found[at - 1].score < score) at--;
    if (at == MAX_FOUND) return;
    if (list.count < MAX_FOUND) list.count++;
    memmove(&list.found[at + 1], &list.found[at], (list.count - 1 - at) * sizeof list.found[0]);
    list.found[at].name = name, list.found[at].bytes = bytes, list.found[at].detail = detail, list.found[at].help = help, list.found[at].score = score;
}

static bool in_text_or_comment(const TextDoc *d, uint32_t at) {
    Token tokens[MAX_TOKENS];
    uint32_t n = tokens_of(d, doc_line_of(d, at), true, tokens);
    for (uint32_t i = 0; i < n; i++)
        if (tokens[i].from < at && at <= tokens[i].to) return tokens[i].color == C_COMMENT || (tokens[i].color == C_STRING && at < tokens[i].to);
    return false;
}

static void look_up(const TextDoc *d, const CodeStyle *style, bool asked) {
    uint32_t from = d->caret;
    while (from > 0 && (is_word(d->text[from - 1]) || d->text[from - 1] == '.' || d->text[from - 1] == ':')) from--;
    const char *word = d->text + from;
    uint32_t bytes = d->caret - from;
    list.doc = NULL;
    list.count = 0;
    if (is_digit(*word) || in_text_or_comment(d, d->caret)) return;
    const char *dot = NULL;
    for (uint32_t i = 0; i < bytes; i++)
        if (word[i] == '.' || word[i] == ':') dot = word + i;
    if (!asked && bytes < 2 && !dot) return;
    uint32_t base = dot ? (uint32_t)(dot + 1 - word) : 0;
    for (uint32_t i = 0; i < style->word_count; i++) {
        const CodeWord *w = &style->words[i];
        const char *own = strrchr(w->name, '.'), *colon = strrchr(w->name, ':');
        if (colon) own = colon;
        if (dot) {                                                       // qge.  offers what belongs to qge; anything else with a : is a thing
            bool same = own && (uint32_t)(own + 1 - w->name) == base && memcmp(w->name, word, base) == 0;
            bool method = own && *dot == ':' && colon;
            bool part = own && *dot == '.' && !colon && memcmp(word, "qge.", 4) != 0 && strncmp(w->name, "me.", 3) == 0;
            if (!same && !method && !part) continue;
        } else if (own) continue;
        const char *name = own ? own + 1 : w->name;
        int score = fits(name, (uint32_t)strlen(name), word + base, bytes - base);
        if (score || bytes == base) offer(name, (uint32_t)strlen(name), w->detail, w->help, (score ? score : 50) + 10);
    }
    if (!dot) {
        for (const char *k = KEYWORDS + 1; *k;) {
            uint32_t n = (uint32_t)(strchr(k, ' ') - k);
            int score = fits(k, n, word, bytes);
            if (score > 1) offer(k, n, "", NULL, score);
            k += n + 1;
        }
    }
    if (!dot || memcmp(word, "qge.", base < 4 ? base : 4) != 0) {        // words that stand in this text
        for (uint32_t at = 0; at < d->length;) {
            uint32_t end = at;
            while (end < d->length && is_word(d->text[end])) end++;
            if (end - at > 2 && at != from + base && !is_digit(d->text[at])) {
                int score = fits(d->text + at, end - at, word + base, bytes - base);
                if (score > 1) offer(d->text + at, end - at, "", NULL, score - 5);
            }
            at = end > at ? end : at + 1;
        }
    }
    if (!list.count || (list.count == 1 && list.found[0].score <= 11)) return;   // nothing, or only what is there already
    list.doc = d;
    list.from = from + base;
    list.chosen = 0;
    list.version = d->version;
}

static void take_offer(TextDoc *d) {
    const char *name = list.found[list.chosen].name, *detail = list.found[list.chosen].detail;
    char text[256];
    uint32_t bytes = list.found[list.chosen].bytes;
    if (bytes > sizeof text - 3) return;
    memcpy(text, name, bytes);
    bool call = detail && detail[0] == '(' && d->text[d->caret] != '(', whole = false;
    if (call) {
        uint32_t start = list.from;                                      // after `function` the names of the arguments belong there too
        while (start > 0 && (is_word(d->text[start - 1]) || d->text[start - 1] == '.' || d->text[start - 1] == ':')) start--;
        const char *end = strchr(detail, ')');
        uint32_t room = (uint32_t)sizeof text - bytes, n = end ? (uint32_t)(end + 1 - detail) : 0;
        whole = start >= 9 && memcmp(d->text + start - 9, "function ", 9) == 0 && n && n < room;
        memcpy(text + bytes, whole ? detail : "()", whole ? n : 2);
        bytes += whole ? n : 2;
    }
    doc_step(d);
    d->anchor = list.from;
    put(d, text, bytes);
    if (call && !whole && detail[1] != ')') d->caret = d->anchor = d->caret - 1;
    doc_step(d);
    list.doc = NULL;
}

// The function whose brackets the caret is in, and which argument it is at.
static const CodeWord *call_around(const TextDoc *d, const CodeStyle *style, uint32_t *argument) {
    uint32_t start = d->lines[doc_line_of(d, d->caret)], at = d->caret;
    int depth = 0;
    *argument = 0;
    while (at-- > start) {
        char c = d->text[at];
        if (c == ')' || c == '}' || c == ']') depth++;
        else if (c == '{' || c == '[') depth--;
        else if (c == ',' && depth == 0) ++*argument;
        else if (c == '(' && depth-- == 0) break;
        if (depth < 0 && c != '(') return NULL;
    }
    if (at + 1 == start || at >= d->length) return NULL;
    uint32_t from = at;
    while (from > start && (is_word(d->text[from - 1]) || d->text[from - 1] == '.' || d->text[from - 1] == ':')) from--;
    for (uint32_t i = 0; from < at && i < style->word_count; i++) {
        const CodeWord *w = &style->words[i];
        const char *colon = strrchr(w->name, ':');
        const char *mine = memchr(d->text + from, ':', at - from);
        if (strlen(w->name) == at - from && memcmp(w->name, d->text + from, at - from) == 0) return w;
        if (colon && mine && strlen(colon) == (size_t)(d->text + at - mine) && memcmp(colon, mine, strlen(colon)) == 0) return w;
    }
    return NULL;
}

// ---- keys ----
static void go(TextDoc *d, uint32_t at, bool shift) {
    d->caret = at;
    if (!shift) d->anchor = at;
    d->show_caret = true;
    d->typing = false;
}

static void go_lines(TextDoc *d, int by, bool shift) {
    uint32_t line = doc_line_of(d, d->caret);
    if (d->wanted_column < 0) d->wanted_column = (float)column_of(d, line, d->caret);
    float column = d->wanted_column;
    int64_t to = (int64_t)line + by;
    if (to < 0) go(d, 0, shift);
    else if (to >= d->line_count) go(d, d->length, shift);
    else go(d, at_column(d, (uint32_t)to, column), shift);
    d->wanted_column = column;
}

static bool key(TextDoc *d, const CodeStyle *style, const UiEvent *e, int page) {   // false: not for the text
    bool shift = (e->mods & UI_SHIFT) != 0, alt = (e->mods & UI_ALT) != 0, ctrl = (e->mods & UI_CTRL) != 0 && !alt, chosen = d->caret != d->anchor;
    uint32_t line = doc_line_of(d, d->caret);
    float column = d->wanted_column;
    d->wanted_column = -1;
    if (list.doc == d) {
        switch (e->key) {
        case UK_UP: list.chosen = (list.chosen + list.count - 1) % list.count; return true;
        case UK_DOWN: list.chosen = (list.chosen + 1) % list.count; return true;
        case UK_ENTER:
        case UK_TAB: take_offer(d); return true;
        case UK_ESCAPE: list.doc = NULL; return true;
        default: break;
        }
    }
    switch (e->key) {
    case UK_LEFT: go(d, ctrl ? word_step(d, d->caret, -1) : chosen && !shift ? chosen_from(d) : doc_back(d, d->caret), shift); break;
    case UK_RIGHT: go(d, ctrl ? word_step(d, d->caret, 1) : chosen && !shift ? chosen_to(d) : doc_next(d, d->caret), shift); break;
    case UK_UP:
    case UK_DOWN: {
        int way = e->key == UK_UP ? -1 : 1;
        if (alt) { move_lines(d, way); break; }
        d->wanted_column = column;
        go_lines(d, way, shift);
        break;
    }
    case UK_PAGE_UP:
    case UK_PAGE_DOWN:
        d->wanted_column = column;
        go_lines(d, e->key == UK_PAGE_UP ? -page : page, shift);
        break;
    case UK_HOME: {
        uint32_t text = d->lines[line] + indent_of(d, line);
        go(d, ctrl ? 0 : d->caret == text ? d->lines[line] : text, shift);
        break;
    }
    case UK_END: go(d, ctrl ? d->length : doc_line_end(d, line), shift); break;
    case UK_BACKSPACE:
    case UK_DELETE: {
        if (!chosen) {
            uint32_t before = d->caret - d->lines[line];
            bool back = e->key == UK_BACKSPACE, blank = back && before > 0 && before <= indent_of(d, line);
            char here = d->text[d->caret], last = d->caret ? d->text[d->caret - 1] : 0;
            if (ctrl) d->anchor = word_step(d, d->caret, back ? -1 : 1);
            else if (blank && d->text[d->caret - 1] == ' ') d->anchor = d->caret - (before % INDENT ? before % INDENT : INDENT < before ? INDENT : before);
            else d->anchor = back ? doc_back(d, d->caret) : doc_next(d, d->caret);
            if (back && !ctrl && ((last == '(' && here == ')') || (last == '[' && here == ']') || (last == '{' && here == '}') || (last == '"' && here == '"') || (last == '\'' && here == '\'')))
                d->caret++;                                              // the pair goes together
        }
        if (chosen || !d->typing) doc_step(d);
        put(d, "", 0);
        d->typing = true;
        break;
    }
    case UK_ENTER: new_line(d, style->lua); break;
    case UK_TAB:
        if (shift || doc_line_of(d, d->anchor) != line) change_indent(d, shift ? -1 : 1);
        else put_step(d, "    ", INDENT - column_of(d, line, chosen_from(d)) % INDENT);
        break;
    case UK_ESCAPE:
        if (!chosen) return false;
        d->anchor = d->caret;
        break;
    default:
        if (!ctrl) { d->wanted_column = column; return false; }
        switch (e->key) {
        case 'a': d->anchor = 0, d->caret = d->length; break;
        case 'c':
        case 'x': {
            uint32_t from = chosen_from(d), to = chosen_to(d);
            if (!chosen) from = d->lines[line], to = line + 1 < d->line_count ? d->lines[line + 1] : d->length;   // the whole line
            char keep = d->text[to];
            d->text[to] = 0;
            if (ui.copy) ui.copy(d->text + from);
            d->text[to] = keep;
            if (e->key == 'x') {
                d->anchor = from, d->caret = to;
                put_step(d, "", 0);
            }
            break;
        }
        case 'v': {
            const char *text = ui.paste ? ui.paste() : "";
            uint32_t n = 0;                                              // line breaks of Windows become plain ones
            doc_step(d);
            put(d, "", 0);
            for (const char *at = text; *at; at += n) {
                n = (uint32_t)strcspn(at, "\r");
                put(d, at, n);
                if (at[n] == '\r') n++;
            }
            doc_step(d);
            break;
        }
        case 'z':
            if (shift) doc_redo(d);
            else doc_undo(d);
            break;
        case 'y': doc_redo(d); break;
        case 'd': {
            uint32_t from = d->lines[line], bytes = doc_line_end(d, line) - from, caret = d->caret;
            char copy[4096];
            if (bytes + 1 >= sizeof copy) break;
            memcpy(copy + 1, d->text + from, bytes);
            copy[0] = '\n';
            doc_step(d);
            doc_edit(d, from + bytes, 0, copy, bytes + 1);
            d->caret = d->anchor = caret + bytes + 1;
            d->show_caret = true;
            doc_step(d);
            break;
        }
        case '/': code_comment(d); break;
        case ' ': look_up(d, style, true); break;
        default: d->wanted_column = column; return false;
        }
    }
    return true;
}

UiEdit ui_typing(const char *name, Rect r, TextDoc *d, bool lines) {
    static const CodeStyle PLAIN = {.size = UI_SIZE};
    const UiId id = ui_id(name);
    const uint32_t version = d->version;
    if (ui.focus_next == id) ui.focus_next = 0, ui_set_focus(id);
    if (ui.focus != id) return UI_DONE;
    ui.focus_seen = true, ui.focus_layer = ui.layer, ui.focus_at = r;
    UiEdit said = UI_SAME;
    for (uint32_t i = 0; i < ui.in.count && said == UI_SAME; i++) {
        UiEvent *e = &ui.in.events[i];
        if (e->used) continue;
        if (e->kind == UI_TYPED && (!(e->mods & UI_CTRL) || (e->mods & UI_ALT))) {
            if (!d->typing) doc_step(d);
            put(d, e->text, (uint32_t)strlen(e->text));                  // no second bracket: these are words for people
            d->typing = true;
        } else if (e->kind != UI_KEY || e->key >= UK_F1) continue;
        else if (e->key == UK_ESCAPE) said = UI_GIVEN_UP;
        else if ((e->key == UK_ENTER && (!lines || e->mods & UI_CTRL)) || e->key == UK_TAB) said = UI_DONE;
        else if (!key(d, &PLAIN, e, 10)) continue;
        e->used = true;
        ui_blink();
    }
    if (said != UI_SAME) ui_unfocus();
    return said != UI_SAME ? said : d->version != version ? UI_CHANGED : UI_SAME;
}
bool ui_caret(void) { return ui_caret_on(); }

// ---- brackets that belong together ----
static bool partner(const TextDoc *d, uint32_t at, uint32_t *other) {
    static const char OPEN[] = "([{", CLOSE[] = ")]}";
    char c = d->text[at];
    if (!c) return false;
    const char *o = strchr(OPEN, c), *k = strchr(CLOSE, c);
    if (!o && !k) return false;
    char match = o ? CLOSE[o - OPEN] : OPEN[k - CLOSE];
    int way = o ? 1 : -1, depth = 0;
    for (uint32_t i = at, n = 0; n < 20000; n++) {
        depth += d->text[i] == c ? 1 : d->text[i] == match ? -1 : 0;
        if (depth == 0) {
            *other = i;
            return true;
        }
        if (way < 0 ? i == 0 : i + 1 >= d->length) return false;
        i += (uint32_t)way;
    }
    return false;
}

// ---- drawing ----
static void code_text(float x, float y, float line_h, float size, const char *text, uint32_t bytes, uint32_t color) {
    char part[512];
    if (bytes >= sizeof part) bytes = sizeof part - 1;
    memcpy(part, text, bytes);
    part[bytes] = 0;
    const TextRun *run = text_layout_font(FONT_CODE, part, size, 0);
    if (run) text_draw(ui.l, run, x, y + (line_h - run->height) * 0.5f, color, ui.xform, ui_clip_index(), TEXT_AUTO);
}

static void draw_list(float x, float y, float line_h, const CodeStyle *style) {
    (void)style;
    uint32_t rows = list.count < LIST_ROWS ? list.count : LIST_ROWS, first = list.chosen < rows ? 0 : list.chosen - rows + 1;
    const char *help = list.found[list.chosen].help;
    float w = 360, h = (float)rows * 24 + 8, help_h = 0;
    if (help && *help) {
        const TextRun *run = text_layout(help, UI_SIZE, w - 20);
        help_h = run ? run->height + 12 : 0;
    }
    if (y + line_h + h + help_h > ui.in.h - 4) y -= h + help_h + line_h + 4;
    if (x + w > ui.in.w - 4) x = ui.in.w - 4 - w;
    draw_depth(ui.l, DEPTH_STEP - 1);
    ClipEntry keep = ui.clips[ui.clip_count - 1];
    ui.clips[ui.clip_count - 1] = ui.clips[0];
    Rect r = {x, y + line_h + 2, w, h + help_h};
    ui.next_cover = r;
    ui_shadow(r, 18);
    ui_fill(r, UI_PANEL, 8);
    ui_frame(r, UI_LINE, 8, 1);
    Rect inside = ui_inset(r, 4);
    list.rows = inside;
    list.first = first;
    for (uint32_t i = first; i < first + rows; i++) {
        Rect row = ui_cut_top(&inside, 24);
        if (i == list.chosen) ui_fill(row, UI_CHOSEN, 4);
        char name[128];
        uint32_t n = list.found[i].bytes < sizeof name ? list.found[i].bytes : sizeof name - 1;
        memcpy(name, list.found[i].name, n);
        name[n] = 0;
        row.x += 8, row.w -= 16;
        float width = ui_width(FONT_CODE, UI_SIZE, name);
        ui_text_font(row, FONT_CODE, UI_SIZE, name, i == list.chosen ? UI_TEXT : UI_DIM, UI_LEFT);
        ui_cut_left(&row, width + 6);
        if (list.found[i].detail) ui_text_font(row, FONT_CODE, UI_SIZE - 1, list.found[i].detail, UI_FAINT, UI_LEFT);
    }
    if (help_h > 0) {
        ui_fill((Rect){inside.x + 4, inside.y + 2, inside.w - 8, 1}, UI_LINE, 0);
        ui_paragraph((Rect){inside.x + 8, inside.y + 6, w - 20, help_h}, help, UI_DIM);
    }
    ui.clips[ui.clip_count - 1] = keep;
    draw_depth(ui.l, (uint32_t)(ui.layer * DEPTH_STEP));
}

static void draw_call(float x, float y, float line_h, const CodeWord *w, uint32_t argument, bool below) {       // below: a mistake is written above
    char text[512];
    snprintf(text, sizeof text, "%s%s", w->name, w->detail);
    float size = UI_SIZE, width = ui_width(FONT_CODE, size, text) + 20, advance = ui_width(FONT_CODE, size, "MM") * 0.5f;
    y = below || y - line_h * 0.5f - 22 < ui.clips[ui.clip_count - 1].r.y ? y + line_h + 4 : y - 30;
    Rect r = {fminf(x, fmaxf(ui.in.w - width - 8, 0)), y, width, 26};
    draw_depth(ui.l, DEPTH_STEP - 2);
    ui_shadow(r, 12);
    ui_fill(r, UI_RAISED, 4);
    ui_frame(r, UI_LINE, 4, 1);
    // The argument at the caret is bright.
    const char *open = strchr(text, '('), *from = open ? open + 1 : text;
    for (uint32_t i = 0; i < argument && from; i++) from = strchr(from, ',') ? strchr(from, ',') + 1 : NULL;
    ui_text_font((Rect){r.x + 10, r.y, r.w, r.h}, FONT_CODE, size, text, UI_DIM, UI_LEFT);
    if (from) {
        while (*from == ' ') from++;
        size_t n = strcspn(from, ",)");
        char part[128];
        n = n < sizeof part ? n : sizeof part - 1;
        memcpy(part, from, n);
        part[n] = 0;
        ui_text_font((Rect){r.x + 10 + advance * (float)(from - text), r.y, r.w, r.h}, FONT_CODE, size, part, UI_ACCENT, UI_LEFT);
    }
    draw_depth(ui.l, (uint32_t)(ui.layer * DEPTH_STEP));
}

bool code_view(Rect r, const char *name, TextDoc *d, const CodeStyle *style) {
    UiId id = ui_id(name);
    uint32_t version = d->version;
    const float size = style->size, line_h = roundf(size * 1.55f), advance = ui_width(FONT_CODE, size, "MMMMMMMM") / 8;
    ui_fill(r, UI_FIELD, 0);
    float gutter = 34 + advance * (d->line_count > 999 ? 4 : 3);
    Rect body = r;
    ui_cut_left(&body, gutter);
    Rect bar = ui_cut_right(&body, 12);
    Kept *k = ui_keep(id);
    float content = (float)(d->line_count + 6) * line_h, most = fmaxf(content - r.h, 0);
    bool mine = ui.focus == id;
    if (ui.focus_next == id) {
        ui.focus_next = 0;
        ui_set_focus(id);
        mine = true;
    }

    // ---- the mouse ----
    UiMouse m = ui_mouse(id, (Rect){r.x, r.y, r.w - 12, r.h});
    if (m.over) ui_set_cursor(ui_mouse_x() < body.x - 8 ? UI_CURSOR_ARROW : UI_CURSOR_TEXT);
    if (m.held) {
        float row = floorf((ui_mouse_y() - r.y + k->now) / line_h);
        uint32_t line = row < 0 ? 0 : row >= (float)d->line_count ? d->line_count - 1 : (uint32_t)row;
        uint32_t at = at_column(d, line, (ui_mouse_x() - body.x + d->scroll_x) / advance);
        bool shift = (ui_mods() & UI_SHIFT) != 0;
        if (m.pressed) {
            ui_set_focus(id);
            mine = true;
            list.doc = NULL;
            if (ui.clicks == 2) {
                d->anchor = at, d->caret = at;
                while (d->anchor > 0 && is_word(d->text[d->anchor - 1])) d->anchor--;
                while (d->caret < d->length && is_word(d->text[d->caret])) d->caret++;
            } else if (ui.clicks >= 3 || ui_mouse_x() < body.x - 8) {
                d->anchor = d->lines[line];
                d->caret = line + 1 < d->line_count ? d->lines[line + 1] : d->length;
            } else go(d, at, shift);
            d->show_caret = false;
        } else if (ui.moved && ui.clicks < 2) {
            go(d, at, true);
            k->target += ui_mouse_y() < r.y ? -line_h * 0.5f : ui_mouse_y() > r.y + r.h ? line_h * 0.5f : 0;
            d->show_caret = false;
        }
        d->wanted_column = -1;
        doc_step(d);
        ui_blink();
    }

    if (mine && list.doc == d && ui.mouse_layer == -1) {                   // the mouse is over the list of completions
        uint32_t row = list.first + (uint32_t)fmaxf((ui_mouse_y() - list.rows.y) / 24, 0);
        bool there = row < list.count && ui_mouse_y() < list.rows.y + (float)LIST_ROWS * 24;
        float steps = 0;
        for (uint32_t i = 0; i < ui.in.count; i++)
            if (ui.in.events[i].kind == UI_WHEEL && ui_eat(&ui.in.events[i])) steps += ui.in.events[i].y;
        if (steps > 0 && list.chosen > 0) list.chosen--;
        if (steps < 0 && list.chosen + 1 < list.count) list.chosen++;
        if (there && ui.pressed[1]) {
            list.chosen = row;
            take_offer(d);
            ui.active = 0;
        }
    }

    // ---- the keyboard ----
    if (mine) ui.focus_seen = true, ui.focus_layer = ui.layer;
    if (mine) {
        for (uint32_t i = 0; i < ui.in.count; i++) {
            UiEvent *e = &ui.in.events[i];
            if (e->used) continue;
            if (e->kind == UI_TYPED && (!(e->mods & UI_CTRL) || (e->mods & UI_ALT))) {   // both together are AltGr, which writes { and @ on many keyboards
                typed(d, e->text);
                e->used = true;
                d->wanted_column = -1;
                if (style->lua && (is_word(e->text[0]) || e->text[0] == '.' || e->text[0] == ':')) look_up(d, style, false);
                else list.doc = NULL;
                ui_blink();
            } else if (e->kind == UI_KEY && e->key < UK_F1 && key(d, style, e, (int)(r.h / line_h) - 2)) {
                e->used = true;
                ui_blink();
                if (list.doc == d && list.version != d->version) {
                    if (e->key == UK_BACKSPACE && d->caret > list.from) look_up(d, style, false);
                    else list.doc = NULL;
                } else if (list.doc == d && e->key != UK_UP && e->key != UK_DOWN && e->key != ' ') list.doc = NULL;
            }
        }
    } else if (list.doc == d) list.doc = NULL;

    // ---- scrolling ----
    float wheel = ui_wheel(r);
    if (wheel != 0) k->target -= wheel * line_h * 3;
    const uint32_t caret_line = doc_line_of(d, d->caret);
    if (d->show_caret) {
        float y = (float)caret_line * line_h, x = (float)column_of(d, caret_line, d->caret) * advance, margin = line_h * 3;
        if (y < k->target + margin) k->target = y - margin;
        if (y + line_h > k->target + r.h - margin) k->target = y + line_h - r.h + margin;
        if (x < d->scroll_x) d->scroll_x = fmaxf(x - 40, 0);
        if (x > d->scroll_x + body.w - 40) d->scroll_x = x - body.w + 80;
        if (d->centre && (y < k->now + margin || y + line_h > k->now + r.h - margin)) k->target = y - (r.h - line_h) * 0.4f;
        d->show_caret = d->centre = false;
    }
    k->target = fminf(fmaxf(k->target, 0), most);
    if (fabsf(k->target - k->now) < 0.5f) k->now = k->target;
    else k->now += (k->target - k->now) * (1 - expf(-ui.in.seconds * 32)), ui.busy = true;

    // ---- drawing ----
    char same[64] = "";                                                  // what is marked everywhere
    uint32_t from = chosen_from(d), to = chosen_to(d);
    if (style->find && *style->find && strlen(style->find) < sizeof same) memcpy(same, style->find, strlen(style->find) + 1);
    else if (to - from > 1 && to - from < sizeof same) {
        bool word = true;
        for (uint32_t i = from; i < to; i++) word &= is_word(d->text[i]);
        if (word) memcpy(same, d->text + from, to - from), same[to - from] = 0;
    }
    uint32_t bracket[2] = {UINT32_MAX, UINT32_MAX};
    if (mine && d->caret == d->anchor) {
        uint32_t at = partner(d, d->caret, &bracket[1]) ? d->caret : d->caret > 0 && partner(d, d->caret - 1, &bracket[1]) ? d->caret - 1 : UINT32_MAX;
        bracket[0] = at;
        if (at == UINT32_MAX) bracket[1] = at;
    }
    uint32_t first = (uint32_t)(k->now / line_h), last = first + (uint32_t)(r.h / line_h) + 2;
    if (last > d->line_count) last = d->line_count;
    float caret_x = 0, caret_y = 0;
    ui_clip(r);
    if (mine && from == to) ui_fill((Rect){r.x, r.y + (float)caret_line * line_h - k->now, r.w - 12, line_h}, UI_RGBA(255, 255, 255, 9), 0);
    for (uint32_t line = first; line < last; line++) {                   // numbers
        char number[16];
        snprintf(number, sizeof number, "%u", line + 1);
        float y = r.y + (float)line * line_h - k->now;
        ui_text_font((Rect){r.x, y, gutter - 18, line_h}, FONT_CODE, size - 1, number, line == caret_line ? UI_TEXT : UI_OFF, UI_RIGHT);
    }
    ui_clip(body);
    for (uint32_t line = first; line < last; line++) {
        const float y = r.y + (float)line * line_h - k->now, x0 = body.x - d->scroll_x;
        const uint32_t start = d->lines[line], end = doc_line_end(d, line);
        const CodeMark *mark = NULL;
        for (uint32_t i = 0; i < style->mark_count && !mark; i++)
            if (style->marks[i].line == line + 1) mark = &style->marks[i];
        if (mark) ui_fill((Rect){body.x, y, body.w, line_h}, UI_RGBA(229, 96, 90, mark->warning ? 14 : 30), 0);
        uint32_t steps = column_of(d, line, start + indent_of(d, line)) / INDENT;
        for (uint32_t i = 1; i < steps; i++) ui_fill((Rect){x0 + (float)(i * INDENT) * advance, y, 1, line_h}, UI_RGB(0x23262B), 0);
        if (same[0]) {
            uint32_t n = (uint32_t)strlen(same);
            for (uint32_t at = start; at + n <= end; at++)
                if (style->find && *style->find ? same_letters(d->text + at, same, n) : memcmp(d->text + at, same, n) == 0)
                    ui_fill((Rect){x0 + (float)column_of(d, line, at) * advance, y + 2, (float)n * advance, line_h - 4}, UI_RGBA(0xD9, 0xA4, 0x41, 44), 3);
        }
        if (to > start && from <= end && from != to) {
            uint32_t a = from > start ? from : start, b = to < end ? to : end;
            float xa = (float)column_of(d, line, a) * advance, xb = (float)column_of(d, line, b) * advance + (to > end ? advance * 0.6f : 0);
            ui_fill((Rect){x0 + xa, y, xb - xa, line_h}, UI_RGBA(0xD9, 0xA4, 0x41, mine ? 70 : 36), 2);
        }
        for (int i = 0; i < 2; i++)
            if (bracket[i] >= start && bracket[i] < end) ui_frame((Rect){x0 + (float)column_of(d, line, bracket[i]) * advance, y + 2, advance, line_h - 4}, UI_FAINT, 2, 1);
        Token tokens[MAX_TOKENS];
        uint32_t n = tokens_of(d, line, style->lua, tokens);
        for (uint32_t i = 0; i < n; i++) {
            uint32_t a = tokens[i].from, b = tokens[i].to;
            while (a < b && (d->text[a] == ' ' || d->text[a] == '\t')) a++;
            float x = x0 + (float)column_of(d, line, a) * advance;
            if (a < b && x < body.x + body.w) code_text(x, y, line_h, size, d->text + a, b - a, tokens[i].color);
        }
        if (mark) {
            float x = x0 + (float)column_of(d, line, end) * advance + 24, text_x = x0 + (float)column_of(d, line, start + indent_of(d, line)) * advance;
            ui_fill((Rect){text_x, y + line_h - 2, x - 24 - text_x, 1.5f}, mark->warning ? UI_ACCENT : UI_RED, 0);
            ui_text((Rect){x, y, fmaxf(body.x + body.w - x - 8, 0), line_h}, mark->text, mark->warning ? UI_ACCENT : UI_RED, UI_LEFT);
        }
        if (line == caret_line) {
            caret_x = x0 + (float)column_of(d, line, d->caret) * advance, caret_y = y;
            if (mine && ui_caret_on()) ui_fill((Rect){caret_x - 0.5f, y + 1, 1.6f, line_h - 2}, UI_ACCENT, 0);
        }
    }
    ui_unclip();
    ui_unclip();

    // ---- the scroll bar, with the mistakes on it ----
    if (most > 0) {
        float knob_h = fmaxf(r.h * r.h / content, 28), room = r.h - knob_h;
        Rect knob = {bar.x + 3, bar.y + room * k->now / most, 6, knob_h};
        ui_push(&id, sizeof id);
        UiMouse b = ui_mouse(ui_id("bar"), bar);
        ui_pop();
        if (b.held) k->target = k->now = fminf(fmaxf((ui_mouse_y() - bar.y - knob_h * 0.5f) / room, 0), 1) * most;
        ui_fill(knob, b.held || b.over ? UI_FAINT : UI_HOVER, 3);
    }
    for (uint32_t i = 0; i < style->mark_count; i++)
        ui_fill((Rect){bar.x + 2, bar.y + (r.h - 4) * (float)style->marks[i].line / (float)(d->line_count + 6), 8, 3}, style->marks[i].warning ? UI_ACCENT : UI_RED, 1);

    if (mine && list.doc == d) draw_list((float)list.from - (float)d->caret == 0 ? caret_x : caret_x - (float)(d->caret - list.from) * advance - 12, caret_y, line_h, style);
    else if (mine && style->lua) {
        uint32_t argument;
        const CodeWord *w = call_around(d, style, &argument);
        bool below = false;
        for (uint32_t i = 0; i < style->mark_count; i++) below |= style->marks[i].line == caret_line;                  // lines of marks count from 1: the one above
        if (w && w->detail && w->detail[0] == '(') draw_call(caret_x, caret_y, line_h, w, argument, below);
    }
    return d->version != version;
}

bool code_jump(const char *name, TextDoc *d, uint32_t line) {
    if (line == 0) return false;
    if (line > d->line_count) line = d->line_count;
    d->caret = d->anchor = d->lines[line - 1] + indent_of(d, line - 1);
    d->show_caret = d->centre = true;
    d->wanted_column = -1;
    doc_step(d);
    ui_focus(name);
    return true;
}
