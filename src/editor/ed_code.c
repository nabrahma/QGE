// The Code screen: files in tabs, loading and saving without changing a byte that nobody typed, finding, mistakes, and help.
#include "editor/ed.h"
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static const float CHECK_AFTER = 0.35f, KEEP_AFTER = 2;    // seconds after typing

Tab *ed_tab(Editor *e) { return e->tab >= 0 && e->tab < e->tab_count ? &e->tabs[e->tab] : NULL; }
bool ed_tab_changed(const Tab *t) { return doc_changed(&t->doc) || t->missing >= 2; }   // a file that is gone lives only here
bool ed_unsaved(const Editor *e) {
    for (int i = 0; i < e->tab_count; i++)
        if (ed_tab_changed(&e->tabs[i])) return true;
    return false;
}

// ---- line breaks ----
// In the editor a line ends with '\n'. The file may have "\r\n", or both, and a mark at its start that says it is UTF-8.
static size_t bom_of(const char *text, size_t n) { return n >= 3 && memcmp(text, "\xEF\xBB\xBF", 3) == 0 ? 3 : 0; }

size_t ed_plain(char *text, size_t n) {
    size_t used = 0;
    for (size_t i = bom_of(text, n); i < n; i++)
        if (text[i] != '\r' || i + 1 == n || text[i + 1] != '\n') text[used++] = text[i];
    text[used] = 0;
    return used;
}

// The text as it goes into the file. A line that is still as it was in `old` keeps its own line break; new lines get the kind
// that most of the file has. So saving changes the lines that were changed, and no other byte.
size_t ed_as_file(const char *old, size_t old_n, const char *text, size_t n, char *out) {
    const size_t bom = bom_of(old, old_n);
    size_t with = 0, breaks = 0, used = bom;
    memcpy(out, old, bom);
    for (size_t i = bom; i < old_n; i++)
        if (old[i] == '\n') breaks++, with += i > 0 && old[i - 1] == '\r';
    const bool most = with * 2 > breaks;

    size_t from = bom, same = 0;                           // the whole lines at the start that are the same
    for (size_t a = bom, b = 0;;) {
        const char *x = memchr(old + a, '\n', old_n - a), *y = memchr(text + b, '\n', n - b);
        if (!x || !y) break;
        size_t length = (size_t)(x - old) - a, now = (size_t)(y - text) - b;
        bool cr = length > 0 && old[a + length - 1] == '\r';
        if (length - cr != now || memcmp(old + a, text + b, now) != 0) break;
        a += length + 1, b += now + 1;
        from = a, same = b;
    }
    memcpy(out + used, old + bom, from - bom);
    used += from - bom;

    size_t to = old_n, rest = n;                           // and at the end
    for (size_t a = old_n, b = n;;) {                      // a, b: behind the line that is looked at
        size_t x = a, y = b;
        while (x > from && old[x - 1] != '\n') x--;
        while (y > same && text[y - 1] != '\n') y--;
        size_t length = a - x;
        bool cr = a < old_n && length > 0 && old[a - 1] == '\r';
        if (length - cr != b - y || memcmp(old + x, text + y, b - y) != 0) break;
        to = x, rest = y;
        if (x <= from || y <= same) break;
        a = x - 1, b = y - 1;
    }
    for (size_t i = same; i < rest; i++) {
        if (text[i] == '\n' && most) out[used++] = '\r';
        out[used++] = text[i];
    }
    memcpy(out + used, old + to, old_n - to);
    return used + old_n - to;
}

// ---- drafts: what was typed and not saved survives a crash ----
static bool draft_path(const Editor *e, const char *path, char out[ED_PATH]) {
    char name[40];
    uint64_t h = hash_bytes(hash_bytes(HASH_START, e->folder, strlen(e->folder)), path, strlen(path));
    snprintf(name, sizeof name, "draft-%08x%08x.txt", (uint32_t)(h >> 32), (uint32_t)h);
    return ed_join(out, ED_PATH, e->settings_folder, name, "");
}

static bool draft_busy(Editor *e) {
    if (e->draft_request >= 0 && plat_file_poll(e->draft_request).state != FILE_PENDING) e->draft_request = -1;
    return e->draft_request >= 0;
}

static void keep_draft(Editor *e, Tab *t) {
    char path[ED_PATH];
    if (draft_busy(e) || !draft_path(e, t->path, path)) return;           // later
    memcpy(e->draft, t->doc.text, t->doc.length);
    e->draft_request = plat_file_write(path, e->draft, t->doc.length);
    if (e->draft_request < 0) return;
    t->kept = t->doc.version;
    t->keep_in = 0;
}

void ed_drop_draft(Editor *e, const Tab *t) {
    char path[ED_PATH];
    while (draft_busy(e)) plat_sleep_ns(1000000);                         // or it would come back
    if (draft_path(e, t->path, path) && plat_file_size(path) >= 0) plat_delete(path);
}

// ---- opening and closing ----
// Puts another text in place of the one that is there, as one step that can be undone. Only the part that differs moves.
static void replace_text(TextDoc *d, const char *text, uint32_t n) {
    uint32_t head = 0, tail = 0, caret = d->caret;
    while (head < n && head < d->length && text[head] == d->text[head]) head++;
    while (tail < n - head && tail < d->length - head && text[n - 1 - tail] == d->text[d->length - 1 - tail]) tail++;
    uint32_t gone = d->length - head - tail, more = n - head - tail;
    doc_step(d);
    if (!doc_edit(d, head, gone, text + head, more)) doc_set(d, text, n);
    if (caret > head) caret = caret >= head + gone ? caret - gone + more : head;
    d->caret = d->anchor = caret < d->length ? caret : d->length;
    doc_saved(d);
}

static int find_tab(const Editor *e, const char *path) {
    for (int i = 0; i < e->tab_count; i++)
        if (strcmp(e->tabs[i].path, path) == 0) return i;
    return -1;
}

static bool room_for_tab(Editor *e) {
    if (e->tab_count < MAX_TABS) return true;
    int oldest = -1;
    for (int i = 0; i < e->tab_count; i++)
        if (!ed_tab_changed(&e->tabs[i]) && (oldest < 0 || e->tabs[i].used < e->tabs[oldest].used)) oldest = i;
    if (oldest >= 0) ed_close_tab(e, oldest);
    return oldest >= 0;
}

static int refuse_file(Editor *e, const char *path, const char *why) {
    char text[MESSAGE_BYTES];
    snprintf(text, sizeof text, "%s %s", path, why);
    ed_status(e, SAY_BAD, text);
    ed_say(e, SAY_BAD, "%s", text);
    return -1;
}

int ed_open_file(Editor *e, const char *path, uint32_t line) {
    int i = find_tab(e, path);
    if (i < 0) {
        char draft[ED_PATH];
        if (!room_for_tab(e)) return refuse_file(e, path, "was not opened: 16 files are open, and none of them is saved");
        int64_t bytes = ed_read(e, path);
        if (bytes < 0) return refuse_file(e, path, "cannot be read, or is larger than 2 MB");
        if (memchr(e->buffer, 0, (size_t)bytes)) return refuse_file(e, path, "is not a text");
        uint64_t hash = hash_bytes(HASH_START, e->buffer, (size_t)bytes);
        size_t n = ed_plain(e->buffer, (size_t)bytes);
        if (n > TAB_CAP) return refuse_file(e, path, "is larger than 128 KiB, too much for this editor");
        i = e->tab_count++;
        Tab *t = &e->tabs[i];
        TextDoc doc = t->doc;                              // its memory is used again
        if (!doc_set(&doc, e->buffer, (uint32_t)n)) {
            e->tab_count--;
            return refuse_file(e, path, "has too many lines for this editor");
        }
        doc.scroll_x = 0;
        *t = (Tab){.doc = doc, .disk = hash, .noticed = doc.version, .jump = 1};
        ed_copy(t->path, sizeof t->path, path);
        if (draft_path(e, path, draft)) {
            int64_t kept = plat_read_file(draft, e->out, 2 * TAB_CAP);
            t->found_draft = kept >= 0 && ((size_t)kept != doc.length || memcmp(e->out, doc.text, doc.length) != 0);
            if (kept >= 0 && !t->found_draft) plat_delete(draft);
        }
    }
    e->tab = i;
    e->tabs[i].used = ++e->use_count;
    if (line) e->tabs[i].jump = line;
    ed_copy(e->chosen_file, sizeof e->chosen_file, path);
    e->focus_code = true;
    return i;
}

void ed_close_tab(Editor *e, int i) {
    Tab closed = e->tabs[i];
    memmove(&e->tabs[i], &e->tabs[i + 1], (size_t)(e->tab_count - i - 1) * sizeof *e->tabs);
    e->tabs[--e->tab_count] = closed;                      // for the memory of its text
    if (e->tab > i || e->tab == e->tab_count) e->tab--;
    e->focus_code = true;
}

void ed_close_tabs(Editor *e) {
    e->tab_count = 0;
    e->tab = -1;
}

void ed_keep_tabs(Editor *e) {
    char text[MAX_TABS * (PATH_IN + 24) + 64], folder[ED_PATH];
    size_t n = (size_t)snprintf(text, sizeof text, "# Which files were open. The editor writes this.\n");
    for (int i = 0; i < e->tab_count; i++)
        n += (size_t)snprintf(text + n, sizeof text - n, "%s = %u %s\n", i == e->tab ? "front" : "open", doc_line_of(&e->tabs[i].doc, e->tabs[i].doc.caret) + 1, e->tabs[i].path);
    ed_full_path(e, ".qge", folder);
    if (!folder[0] || !plat_make_folder(folder)) return;   // a folder that nobody may write to: then not
    ed_full_path(e, ".qge/open.txt", folder);
    plat_write_file(folder, text, n);
}

void ed_remember_tabs(Editor *e) {
    char text[MAX_TABS * (PATH_IN + 24) + 64], front[PATH_IN] = "";
    int64_t bytes = ed_read(e, ".qge/open.txt");
    if (bytes <= 0 || (size_t)bytes >= sizeof text) return;
    memcpy(text, e->buffer, (size_t)bytes);                // opening a file uses the buffer
    const char *at = text, *end = text + bytes;
    for (TextLine l = {0}; text_line(&at, end, &l);) {
        float line = 0;
        char path[PATH_IN], full[ED_PATH];
        const char *value = l.value, *value_end = l.value + l.value_bytes;
        if (!l.key || l.section || !text_number(&value, value_end, &line) || value >= value_end || value_end - value - 1 >= (int)sizeof path) continue;
        memcpy(path, value + 1, (size_t)(value_end - value - 1));
        path[value_end - value - 1] = 0;
        ed_full_path(e, path, full);
        if (strstr(path, "..") || plat_file_size(full) < 0) continue;     // it was deleted since
        if (ed_open_file(e, path, line >= 1 && line < 1e6f ? (uint32_t)line : 1) >= 0 && text_is(l.key, l.key_bytes, "front")) ed_copy(front, sizeof front, path);
    }
    if (front[0] && find_tab(e, front) >= 0) ed_open_file(e, front, 0);
}

void ed_file_moved(Editor *e, const char *from, const char *to) {
    size_t n = strlen(from);
    for (int i = e->tab_count; i-- > 0;) {
        Tab *t = &e->tabs[i];
        if (strncmp(t->path, from, n) != 0 || (t->path[n] != 0 && t->path[n] != '/')) continue;
        if (t->kept) ed_drop_draft(e, t);
        t->kept = 0;
        char path[PATH_IN];
        if (to && ed_join(path, sizeof path, to, t->path + n, "")) ed_copy(t->path, sizeof t->path, path);
        else if (!to) ed_close_tab(e, i);
    }
}

// ---- saving ----
static bool writable(Editor *e, Tab *t, int64_t bytes) {   // bytes: of what is on disk now, in e->buffer
    if (bytes < 0 || hash_bytes(HASH_START, e->buffer, (size_t)bytes) == t->disk || !doc_changed(&t->doc)) return true;
    t->conflict = true;
    ed_open_file(e, t->path, 0);
    ed_screen(e, SCREEN_CODE);
    ed_status(e, SAY_BAD, "Not saved: another program changed this file. Choose above which one to keep");
    return false;
}

static bool write_tab(Editor *e, Tab *t) {
    if (!ed_tab_changed(t)) return true;
    char full[ED_PATH];
    ed_full_path(e, t->path, full);
    int64_t bytes = ed_read(e, t->path);
    if (!writable(e, t, bytes)) return false;
    size_t n = ed_as_file(e->buffer, bytes > 0 ? (size_t)bytes : 0, t->doc.text, t->doc.length, e->out);
    if (!full[0] || !plat_write_file(full, e->out, n)) {
        refuse_file(e, t->path, "could not be saved. Is it read only, or open in another program?");
        return false;
    }
    t->disk = hash_bytes(HASH_START, e->out, n);
    t->conflict = false;
    t->missing = 0;
    doc_saved(&t->doc);
    if (t->kept || t->found_draft) ed_drop_draft(e, t);
    t->kept = 0;
    t->found_draft = false;
    if (n > SCRIPT_BYTES_MAX && ed_ends_with(t->path, ".lua")) ed_say(e, SAY_BAD, "%s is larger than 64 KiB, and a game cannot load it. Cut it into two files", t->path);
    return true;
}

bool ed_save_tab(Editor *e, Tab *t) {
    char text[MESSAGE_BYTES], path[PATH_IN];
    if (!ed_tab_changed(t)) {
        ed_status(e, SAY_NOTE, "Nothing has changed since it was saved");
        return true;
    }
    ed_copy(path, sizeof path, t->path);
    if (!write_tab(e, t)) return false;
    snprintf(text, sizeof text, "Saved %s", path);
    ed_status(e, SAY_GOOD, text);
    ed_scripts_changed(e);
    ed_keep_tabs(e);
    return true;
}

bool ed_save_all(Editor *e) {
    bool ok = true;
    int saved = 0;
    for (int i = 0; i < e->tab_count; i++) {
        if (!ed_tab_changed(&e->tabs[i])) continue;
        bool one = write_tab(e, &e->tabs[i]);
        ok &= one, saved += one;
    }
    if (!saved) return ok;
    char text[64];
    snprintf(text, sizeof text, saved == 1 ? "Saved 1 file" : "Saved %d files", saved);
    if (ok) ed_status(e, SAY_GOOD, text);
    ed_scripts_changed(e);
    ed_keep_tabs(e);
    return ok;
}

// ---- files that change on disk ----
static void take_theirs(Editor *e, Tab *t) {               // it can be undone, so nothing is lost here either
    int64_t bytes = ed_read(e, t->path);
    if (bytes < 0) return;
    t->disk = hash_bytes(HASH_START, e->buffer, (size_t)bytes);
    size_t n = ed_plain(e->buffer, (size_t)bytes);
    if (n > TAB_CAP || memchr(e->buffer, 0, n)) {
        refuse_file(e, t->path, "was changed into something that is not a text of at most 128 KiB");
        return;
    }
    replace_text(&t->doc, e->buffer, (uint32_t)n);
    t->conflict = false;
    if (t->kept) ed_drop_draft(e, t);
    t->kept = 0;
}

void ed_files_changed(Editor *e) {
    for (int i = 0; i < e->tab_count; i++) {
        Tab *t = &e->tabs[i];
        int64_t bytes = ed_read(e, t->path);
        if (bytes < 0) {
            // Once is no reason to believe it: a program that is just saving may have taken it away for a moment.
            if (++t->missing == 2) ed_say(e, SAY_BAD, "%s is not on the disk any more. Its text is still open here", t->path);
            continue;
        }
        t->missing = 0;
        uint64_t hash = hash_bytes(HASH_START, e->buffer, (size_t)bytes);
        if (hash == t->disk) {
            t->conflict = false;
            continue;
        }
        size_t n = ed_plain(e->buffer, (size_t)bytes);
        if (n == t->doc.length && memcmp(e->buffer, t->doc.text, n) == 0) {       // both sides wrote the same
            t->disk = hash;
            t->conflict = false;
            doc_saved(&t->doc);
        } else if (doc_changed(&t->doc)) {
            if (!t->conflict) ed_say(e, SAY_BAD, "%s was changed by another program, and you have changed it here too", t->path);
            t->conflict = true;
        } else {
            take_theirs(e, t);
            ed_say(e, SAY_NOTE, "%s was changed by another program and loaded again", t->path);
            ed_status(e, SAY_NOTE, "Loaded again: another program changed this file");
        }
    }
}

// ---- mistakes ----
bool ed_read_error(const char *error, char path[NAME_BYTES], uint32_t *line, char text[MESSAGE_BYTES]) {
    const char *end = strchr(error, '\n'), *dot = strstr(error, ".lua:");
    char first[MESSAGE_BYTES];
    *line = 0;
    if (!dot || (end && dot > end) || (size_t)(dot - error) + 5 > NAME_BYTES) return false;
    memcpy(path, error, (size_t)(dot - error) + 4);
    path[dot - error + 4] = 0;
    const char *at = dot + 5;
    uint32_t number = 0;
    for (; *at >= '0' && *at <= '9' && number < 1000000; at++) number = number * 10 + (uint32_t)(*at - '0');
    if (at > dot + 5 && *at == ':') *line = number, at++;
    else at = dot + 5;
    while (*at == ' ') at++;
    ed_copy(first, sizeof first, at);
    first[strcspn(first, "\n")] = 0;
    ed_copy(text, MESSAGE_BYTES, first);
    return true;
}

void ed_no_problems(Editor *e, ProblemFrom from, const char *path) {
    uint32_t kept = 0;
    for (uint32_t i = 0; i < e->problem_count; i++)
        if (e->problems[i].from != from || (path && strcmp(e->problems[i].path, path) != 0)) e->problems[kept++] = e->problems[i];
    e->problem_count = kept;
}

void ed_problem(Editor *e, ProblemFrom from, const char *error) {
    Problem p = {.from = from};
    if (!ed_read_error(error, p.path, &p.line, p.text)) {
        ed_copy(p.path, sizeof p.path, "main.lua");
        ed_copy(p.text, sizeof p.text, error);
        p.text[strcspn(p.text, "\n")] = 0;
    }
    for (uint32_t i = 0; i < e->problem_count; i++)        // the compiler and the game may find the same
        if (e->problems[i].line == p.line && strcmp(e->problems[i].path, p.path) == 0 && strcmp(e->problems[i].text, p.text) == 0) return;
    if (e->problem_count < MAX_PROBLEMS) e->problems[e->problem_count++] = p;
}

void ed_check(Editor *e, const char *path, const char *text, size_t bytes) {
    ed_no_problems(e, FROM_CHECK, path);
    if (ed_ends_with(path, ".lua") && !script_check(e->checker, &(ScriptFile){path, text, bytes})) ed_problem(e, FROM_CHECK, script_error(e->checker));
}

bool ed_go_to_error(Editor *e, const char *error) {
    char path[NAME_BYTES], text[MESSAGE_BYTES];
    uint32_t line;
    if (!ed_read_error(error, path, &line, text) || ed_open_file(e, path, line ? line : 1) < 0) return false;
    ed_screen(e, SCREEN_CODE);
    return true;
}

void ed_code_frame(Editor *e) {
    draft_busy(e);
    for (int i = 0; i < e->tab_count; i++) {
        Tab *t = &e->tabs[i];
        if (t->noticed != t->doc.version) t->noticed = t->doc.version, t->check_in = CHECK_AFTER;      // not in the middle of a word
        else if (t->check_in > 0 && (t->check_in -= e->seconds) <= 0) {
            t->check_in = 0;
            ed_check(e, t->path, t->doc.text, t->doc.length);
        }
        if (t->found_draft) continue;                      // it may not be written over before the person has decided
        if (!ed_tab_changed(t)) {
            if (t->kept) ed_drop_draft(e, t);
            t->kept = 0;
            t->keep_in = 0;
        } else if (t->kept != t->doc.version) {
            if (t->keep_in <= 0) t->keep_in = KEEP_AFTER;
            else if ((t->keep_in -= e->seconds) <= 0) keep_draft(e, t);
        }
    }
}

// ---- finding ----
void ed_open_find(Editor *e, bool replace) {
    Tab *t = ed_tab(e);
    if (!t) return;
    const TextDoc *d = &t->doc;
    uint32_t from = d->caret < d->anchor ? d->caret : d->anchor, n = (d->caret > d->anchor ? d->caret : d->anchor) - from;
    if (n && n < sizeof e->find && !memchr(d->text + from, '\n', n)) {     // what is chosen is what one looks for
        memcpy(e->find, d->text + from, n);
        e->find[n] = 0;
    }
    ed_screen(e, SCREEN_CODE);
    ui_unfocus();
    e->find_open = e->focus_find = true;
    e->focus_code = false;
    e->replace_open = replace;
}

static void show_found(TextDoc *d, uint32_t at, uint32_t n) {
    doc_choose(d, at, at + n);
    d->centre = true;
}

void ed_find(Editor *e, bool backwards) {
    Tab *t = ed_tab(e);
    uint32_t at;
    if (!t || !e->find[0]) return;
    TextDoc *d = &t->doc;
    uint32_t low = d->caret < d->anchor ? d->caret : d->anchor, high = d->caret < d->anchor ? d->anchor : d->caret;
    if (doc_find(d, e->find, backwards ? low : high, backwards, true, &at)) show_found(d, at, (uint32_t)strlen(e->find));
}

static void count_found(Editor *e) {                       // how many there are, and which one is chosen; once per change
    const TextDoc *d = &ed_tab(e)->doc;
    uint32_t n = (uint32_t)strlen(e->find), low = d->caret < d->anchor ? d->caret : d->anchor, text = hash_name(e->find) ^ low;
    if (e->found.version == d->version && e->found.tab == (uint32_t)e->tab && e->found.text == text) return;
    e->found.version = d->version, e->found.tab = (uint32_t)e->tab, e->found.text = text;
    e->found.count = e->found.at = 0;
    if (!n) return;
    bool chosen = d->caret != d->anchor;
    for (uint32_t from = 0, at; from < d->length && doc_find(d, e->find, from, false, true, &at) && at >= from; from = at + n) {
        e->found.count++;
        if (chosen && at == low) e->found.at = e->found.count;
    }
}

static void replace_one(Editor *e) {
    TextDoc *d = &ed_tab(e)->doc;
    uint32_t low = d->caret < d->anchor ? d->caret : d->anchor, n = (uint32_t)strlen(e->find), more = (uint32_t)strlen(e->replace), at;
    if (!n) return;
    if (d->caret != d->anchor && doc_find(d, e->find, low, false, true, &at) && at == low) {
        doc_step(d);
        if (doc_edit(d, low, n, e->replace, more)) d->caret = d->anchor = low + more;
        doc_step(d);
    }
    ed_find(e, false);
}

static void replace_all(Editor *e) {                       // built beside it and put in at once: one step, however many there are
    TextDoc *d = &ed_tab(e)->doc;
    uint32_t n = (uint32_t)strlen(e->find), more = (uint32_t)strlen(e->replace), count = 0, from = 0, at, caret = d->caret;
    size_t used = 0;
    char text[64];
    if (!n) return;
    while (from < d->length && doc_find(d, e->find, from, false, true, &at) && at >= from) {
        if (used + at - from + more + (d->length - at) >= TAB_CAP) {
            ed_status(e, SAY_BAD, "Nothing was replaced: the file would grow too large");
            return;
        }
        memcpy(e->buffer + used, d->text + from, at - from);
        used += at - from;
        memcpy(e->buffer + used, e->replace, more);
        used += more;
        from = at + n;
        count++;
    }
    if (count) {
        doc_step(d);
        doc_edit(d, 0, from, e->buffer, (uint32_t)used);
        doc_step(d);
        d->caret = d->anchor = caret < d->length ? caret : d->length;
        d->show_caret = true;
    }
    snprintf(text, sizeof text, count == 1 ? "Replaced 1 place" : "Replaced %u places", count);
    ed_status(e, count ? SAY_GOOD : SAY_NOTE, text);
}

static bool typed_now(const Editor *e) {
    for (uint32_t i = 0; i < e->ui.count; i++)
        if (e->events[i].kind == UI_TYPED) return true;
    return false;
}

static void find_bar(Editor *e, Rect *r) {
    TextDoc *d = &ed_tab(e)->doc;
    Rect bar = ui_cut_top(r, e->replace_open ? 70 : 38);
    ui_fill(bar, UI_PANEL, 0);
    ui_push("find bar", 8);
    bool mine = ui_has_focus("find") || ui_has_focus("replace");
    if (mine && ui_key(UK_ESCAPE, 0)) {
        e->find_open = false;
        e->focus_code = true;
    }
    if (mine && ui_key(UK_ENTER, UI_SHIFT)) ed_find(e, true);
    if (ui_has_focus("find") && !typed_now(e) && ui_key(UK_ENTER, 0)) ed_find(e, false);             // before the field sees it, so that it keeps the keyboard
    if (ui_has_focus("replace") && !typed_now(e) && ui_key(UK_ENTER, 0)) replace_one(e);
    if (ui_has_focus("replace") && ui_key(UK_ENTER, UI_CTRL)) replace_all(e);

    bar.x += 8, bar.w -= 14, bar.y += 5;
    Rect line = {bar.x, bar.y, bar.w, 28}, second = {bar.x, bar.y + 32, bar.w, 28};
    if (ed_tool(ui_cut_right(&line, 28), ICON_X, "Close (Esc)", false, true)) e->find_open = false, e->focus_code = true;
    if (ed_tool(ui_cut_right(&line, 28), ICON_ARROW_DOWN, "Next (Enter)", false, true)) ed_find(e, false);
    if (ed_tool(ui_cut_right(&line, 28), ICON_ARROW_UP, "The one before (Shift+Enter)", false, true)) ed_find(e, true);
    if (ed_tool(ui_cut_right(&line, 28), ICON_REPLACE, "Replace (Ctrl+H)", e->replace_open, true)) e->replace_open = !e->replace_open;
    count_found(e);
    char text[48];
    if (!e->find[0]) text[0] = 0;
    else if (!e->found.count) snprintf(text, sizeof text, "not found");
    else if (e->found.at) snprintf(text, sizeof text, "%u of %u", e->found.at, e->found.count);
    else snprintf(text, sizeof text, "%u places", e->found.count);
    ui_text_font(ui_cut_right(&line, 84), FONT_TEXT, 12, text, e->found.count ? UI_DIM : UI_RED, UI_CENTRE);
    if (e->focus_find) ui_focus("find");
    e->focus_find = false;
    ui_icon(ui_cut_left(&line, 24), ICON_SEARCH, 14, UI_FAINT);
    if (ui_field(line, "find", e->find, sizeof e->find, "Find") == UI_CHANGED) {
        uint32_t low = d->caret < d->anchor ? d->caret : d->anchor, at;
        if (e->find[0] && doc_find(d, e->find, low, false, true, &at)) show_found(d, at, (uint32_t)strlen(e->find));
    }
    if (e->replace_open) {
        if (ui_button(ui_cut_right(&second, 58), "All")) replace_all(e);
        ui_tip(ui_id("All"), (Rect){second.x + second.w, second.y, 58, 28}, "Replaces every place in this file (Ctrl+Enter)");
        ui_cut_right(&second, 6);
        if (ui_button(ui_cut_right(&second, 76), "Replace")) replace_one(e);
        ui_cut_right(&second, 8);
        ui_cut_left(&second, 24);
        ui_field(second, "replace", e->replace, sizeof e->replace, "Replace with");
    }
    ui_pop();
}

// ---- the screen ----
static int banner(Editor *e, Rect *r, uint32_t color, const char *icon, const char *text, const char *first, const char *second) {   // 1, 2: a button
    Rect bar = ui_cut_top(r, 36);
    int pressed = 0;
    ui_fill(bar, UI_PANEL, 0);
    ui_fill(bar, ui_fade(color, 0.16f), 0);
    ui_fill((Rect){bar.x, bar.y, 3, bar.h}, color, 0);
    ui_cut_left(&bar, 10), ui_cut_right(&bar, 6);
    bar.y += 5, bar.h -= 10;
    ui_icon(ui_cut_left(&bar, 24), icon, 15, color);
    if (second && ui_button(ui_cut_right(&bar, ui_width(FONT_TEXT, UI_SIZE, second) + 24), second)) pressed = 2;
    ui_cut_right(&bar, 6);
    if (first && ui_button(ui_cut_right(&bar, ui_width(FONT_TEXT, UI_SIZE, first) + 24), first)) pressed = 1;
    if (pressed) e->focus_code = true;
    ui_cut_right(&bar, 10);
    ui_text(bar, text, UI_TEXT, UI_LEFT);
    return pressed;
}

static bool middle_click(const Editor *e) {
    for (uint32_t i = 0; i < e->ui.count; i++)
        if (e->events[i].kind == UI_BUTTON && e->events[i].button == 3) return true;
    return false;
}

static void tabs_row(Editor *e, Rect r) {
    float wanted = 0, squeeze;
    int close = -1;
    for (int i = 0; i < e->tab_count; i++) wanted += ui_width(FONT_TEXT, UI_SIZE, ed_file_name(e->tabs[i].path)) + 64;
    squeeze = wanted > r.w ? r.w / wanted : 1;
    for (int i = 0; i < e->tab_count; i++) {
        const Tab *t = &e->tabs[i];
        const char *icon;
        uint32_t color;
        Rect one = ui_cut_left(&r, (ui_width(FONT_TEXT, UI_SIZE, ed_file_name(t->path)) + 64) * squeeze);
        Rect cross = {one.x + one.w - 26, one.y + 9, 20, 20};
        ui_push(t->path, (uint32_t)strlen(t->path));
        UiMouse c = ui_mouse(ui_id("close"), cross), m = ui_mouse(ui_id("tab"), one);
        ui_tip(ui_id("tab"), one, strchr(t->path, '/') ? t->path : "");
        ui_pop();
        bool front = i == e->tab, over = m.over || c.over, changed = ed_tab_changed(t);
        if (front) ui_fill((Rect){one.x, one.y + 4, one.w - 2, one.h + 4}, UI_FIELD, 7);
        else if (over) ui_fill((Rect){one.x, one.y + 5, one.w - 2, one.h - 8}, ui_fade(UI_HOVER, 0.5f), 6);
        ed_look_of(&(Entry){.path = ""}, &icon, &color);
        if (ed_ends_with(t->path, ".lua")) icon = ICON_FILE_CODE, color = UI_BLUE;
        Rect inside = {one.x + 8, one.y + 3, one.w - 36, one.h - 2};
        ui_icon(ui_cut_left(&inside, 22), icon, 14, front ? color : ui_fade(color, 0.7f));
        ui_text(inside, ed_file_name(t->path), t->conflict || t->missing >= 2 ? UI_RED : front || over ? UI_TEXT : UI_DIM, UI_LEFT);
        if (c.over) ui_fill(cross, UI_HOVER, 5);
        if (changed && !c.over) ui_fill(ui_middle(cross, 8, 8), UI_ACCENT, 4);
        else if (front || over) ui_icon(cross, ICON_X, 13, c.over ? UI_TEXT : UI_FAINT);
        if (m.pressed) ed_open_file(e, t->path, 0);
        if (c.clicked || (m.over && middle_click(e))) close = i;
    }
    if (close >= 0) {
        e->tab = close;
        ed_leave(e, THEN_CLOSE_TAB, "");
    }
}

void ed_code_screen(Editor *e, Rect r) {
    enum { TABS = 38 };
    Tab *t = ed_tab(e);
    ui_fill(r, UI_FIELD, ROUND);
    if (!t) {
        ed_empty(r, ICON_FILE_CODE, "No file is open", "Click one in Files, or press Ctrl+P and type a few letters of its name.");
        return;
    }
    Rect head = ui_cut_top(&r, TABS);
    ui_fill((Rect){head.x, head.y, head.w, head.h}, UI_PANEL, ROUND);
    ui_fill((Rect){head.x, head.y + TABS / 2, head.w, TABS / 2}, UI_PANEL, 0);
    ui_cut_left(&head, 6), ui_cut_right(&head, 6);
    ui_push("code", 4);
    tabs_row(e, head);
    t = ed_tab(e);                                         // a click may have chosen another one
    if (e->find_open) find_bar(e, &r);
    if (t->conflict) {
        int answer = banner(e, &r, UI_RED, ICON_TRIANGLE_ALERT, "Another program changed this file while you changed it here.", "Keep mine", "Load the other");
        int64_t bytes = answer == 1 ? ed_read(e, t->path) : -1;
        if (answer == 1 && bytes >= 0) {
            t->disk = hash_bytes(HASH_START, e->buffer, (size_t)bytes);
            t->conflict = false;
            ed_save_tab(e, t);
        }
        if (answer == 2) take_theirs(e, t), ed_status(e, SAY_NOTE, "Loaded. Ctrl+Z brings yours back");
    } else if (t->missing >= 2) {
        if (banner(e, &r, UI_RED, ICON_TRIANGLE_ALERT, "This file is not on the disk any more. Its text is still here.", "Save it again", NULL)) ed_save_tab(e, t);
    } else if (t->found_draft) {
        int answer = banner(e, &r, UI_ACCENT, ICON_HISTORY, "QGE ended last time before this file was saved.", "Bring back what I wrote", "Forget it");
        char path[ED_PATH];
        if (answer == 1 && draft_path(e, t->path, path)) {
            int64_t bytes = plat_read_file(path, e->out, TAB_CAP);
            if (bytes >= 0) {
                doc_step(&t->doc);
                doc_edit(&t->doc, 0, t->doc.length, e->out, (uint32_t)bytes);
                doc_step(&t->doc);
                t->doc.caret = t->doc.anchor = 0;
            }
        }
        if (answer) {
            ed_drop_draft(e, t);
            t->found_draft = false;
        }
    }
    const Play *p = &e->play;
    if (p->on && p->error[0] && (p->broken || !p->started)) {
        char path[NAME_BYTES], text[MESSAGE_BYTES], shown[MESSAGE_BYTES + 80];
        uint32_t line;
        bool known = ed_read_error(p->error, path, &line, text);
        bool here = known && strcmp(path, t->path) == 0 && (!line || doc_line_of(&t->doc, t->doc.caret) + 1 == line);
        if (here) snprintf(shown, sizeof shown, "The game stopped here. Repair it and save, then it goes on.");
        else snprintf(shown, sizeof shown, "The game stopped: %s", known ? text : p->error);
        if (banner(e, &r, UI_RED, ICON_GAMEPAD_2, shown, here || !known ? NULL : "Go to the line", NULL)) ed_go_to_error(e, p->error);
        t = ed_tab(e);
    }

    CodeMark marks[MAX_MARKS];
    uint32_t mark_count = 0;
    for (uint32_t i = 0; i < e->problem_count && mark_count < MAX_MARKS; i++)
        if (e->problems[i].line && strcmp(e->problems[i].path, t->path) == 0) marks[mark_count++] = (CodeMark){e->problems[i].line, e->problems[i].text, false};
    bool lua = ed_ends_with(t->path, ".lua");
    for (uint32_t i = 0; i < e->ui.count; i++) {           // Ctrl and the wheel
        UiEvent *w = &e->events[i];
        if (w->kind != UI_WHEEL || w->used || !(w->mods & UI_CTRL) || !ui_inside(r, e->ui.x, e->ui.y) || e->ask || e->palette) continue;
        e->code_size = fminf(fmaxf(e->code_size + (w->y > 0 ? 1.0f : -1.0f), 9), 32);
        w->used = true;
    }
    if (t->jump) code_jump(t->path, &t->doc, t->jump), t->jump = 0;
    if (e->focus_code && !e->ask && !e->palette) ui_focus(t->path), e->focus_code = false;
    ui_cut_top(&r, 5);
    ui_cut_bottom(&r, ROUND - 2);                          // the round corners stay free
    code_view(r, t->path, &t->doc, &(CodeStyle){.marks = marks, .mark_count = mark_count, .words = e->words, .word_count = lua ? e->word_count : 0,
                                                .find = e->find_open ? e->find : NULL, .size = e->code_size, .lua = lua});
    ui_pop();
}

// ---- words: what completion and help know ----
static const char *const LUA_WORDS[][3] = {
    {"assert", "(value, text)", "Stops with the text when the value is false or nil."},
    {"error", "(text)", "Stops here with this text. The editor shows the line."},
    {"ipairs", "(list)", "Goes through a list in order: for i, value in ipairs(list) do"},
    {"math.abs", "(x)", "Without the sign."}, {"math.ceil", "(x)", "The next whole number above."}, {"math.floor", "(x)", "The next whole number below."},
    {"math.max", "(a, b)", "The largest."}, {"math.min", "(a, b)", "The smallest."}, {"math.maxinteger", "", "The largest whole number."},
    {"math.sqrt", "(x)", "The square root. State keeps whole numbers only: use // 1 or math.floor."}, {"math.tointeger", "(x)", "3.0 becomes 3. Gives nil when x is not whole."},
    {"math.ult", "(a, b)", "Is a below b, both read without a sign?"},
    {"pairs", "(table)", "Goes through everything in a table, always in the same order here: for key, value in pairs(t) do"},
    {"pcall", "(function, ...)", "Calls a function and goes on when it fails: local ok, result = pcall(f)"},
    {"require", "(name)", "Gives what another file of the project returns: local docs = require \"docs\""},
    {"select", "(n, ...)", "The arguments from number n on, or how many there are: select(\"#\", ...)"},
    {"string.byte", "(text, i)", "The number of the letter at place i."}, {"string.char", "(number)", "The letter with this number."},
    {"string.find", "(text, what, from)", "Where `what` starts and ends, or nil."},
    {"string.format", "(format, ...)", "Puts values into a text: string.format(\"%d of %d\", a, b). %d whole number, %s text, %02d with a zero in front."},
    {"string.gmatch", "(text, pattern)", "Goes through all matches: for word in text:gmatch(\"%a+\") do"}, {"string.gsub", "(text, pattern, new)", "Replaces every match, and gives the new text."},
    {"string.len", "(text)", "How many bytes it has. #text is the same."}, {"string.lower", "(text)", "In small letters."}, {"string.match", "(text, pattern)", "The part that fits the pattern, or nil."},
    {"string.rep", "(text, n)", "The text n times."}, {"string.reverse", "(text)", "Backwards."}, {"string.sub", "(text, from, to)", "The letters from place `from` to `to`. -1 is the last one."},
    {"string.upper", "(text)", "In capitals."},
    {"table.concat", "(list, between)", "Joins a list of texts to one."}, {"table.insert", "(list, value)", "Puts a value at the end. table.insert(list, 1, value) puts it at the start."},
    {"table.move", "(list, from, to, at)", "Copies a part of a list to another place in it."}, {"table.pack", "(...)", "Makes a list of its arguments."},
    {"table.remove", "(list, at)", "Takes a value out and gives it back. Without `at`, the last one."}, {"table.sort", "(list, before)", "Sorts it. before(a, b) says whether a comes first."},
    {"table.unpack", "(list)", "All values of a list, as arguments."},
    {"tonumber", "(text)", "The number in a text, or nil."}, {"tostring", "(value)", "The value as text."}, {"type", "(value)", "\"nil\", \"number\", \"string\", \"boolean\", \"table\" or \"function\"."},
    {"utf8.char", "(number)", "The character with this number."}, {"utf8.len", "(text)", "How many characters it has."},
};

typedef struct { Editor *e; size_t used; } Keeper;
static const char *keep(Keeper *k, const char *text, size_t n) {
    if (k->used + n + 1 > WORD_TEXT) return "";
    char *at = k->e->word_text + k->used;
    memcpy(at, text, n);
    at[n] = 0;
    k->used += n + 1;
    return at;
}
static void add_word(Keeper *k, const char *name, const char *detail, const char *help) {
    if (k->e->word_count == MAX_WORDS) return;
    k->e->words[k->e->word_count++] = (CodeWord){keep(k, name, strlen(name)), keep(k, detail, strlen(detail)), keep(k, help, strlen(help))};
}

static const char *type_end(const char *at) {              // fun(a: table, b: Input), table<string, table>, "a"|"b"
    int depth = 0;
    for (; *at && (*at != ' ' || depth > 0); at++) depth += (*at == '(' || *at == '<' || *at == '{') - (*at == ')' || *at == '>' || *at == '}');
    return at;
}
static const char *skip(const char *at) {
    while (*at == ' ') at++;
    return at;
}

static void add_field(Keeper *k, const char *class_name, const char *at) {      // at: "name type help"
    char name[96], detail[160] = "";
    const char *end = at + strcspn(at, " "), *type = skip(end), *help;
    int in = snprintf(name, sizeof name, "%s.%.*s", class_name, (int)(end - at), at);
    help = type_end(type);
    if (help > type && help[-1] == ':') help = type_end(skip(help));                                // fun(): table
    if (in < 0 || (size_t)in >= sizeof name) return;
    if (strncmp(type, "fun(", 4) == 0) {                                                            // only the names of the arguments
        size_t n = 1;
        detail[0] = '(';
        for (const char *c = type + 4; *c && *c != ')' && n < 100;) {
            size_t length = strcspn(c, ":,)");
            n += (size_t)snprintf(detail + n, sizeof detail - n, "%s%.*s", n > 1 ? ", " : "", (int)(length < 30 ? length : 30), c);
            c += strcspn(c, ",)");
            if (*c == ',') c = skip(c + 1);
        }
        snprintf(detail + n, sizeof detail - n, ")");
    } else snprintf(detail, sizeof detail, "%.*s", (int)(help - type < 100 ? help - type : 100), type);
    add_word(k, name, detail, skip(help));
}

static void read_api(Keeper *k, char *text) {              // api/qge.lua: remarks with three dashes belong to the function below them
    char help[1400] = "", class_name[NAME_BYTES] = "";
    size_t used = 0;
    for (char *line = text, *next; line; line = next) {
        next = strchr(line, '\n');
        if (next) *next++ = 0;
        line[strcspn(line, "\r")] = 0;
        size_t room = sizeof help - used;
        if (strncmp(line, "---@class ", 10) == 0) {
            snprintf(class_name, sizeof class_name, "%.*s", (int)strcspn(line + 10, " :"), line + 10);
            for (char *c = class_name; *c; c++)
                if (*c >= 'A' && *c <= 'Z') *c = (char)(*c + 32);
            if (strcmp(class_name, "thing") == 0) ed_copy(class_name, sizeof class_name, "me");     // that is what it is called in a kind
            used = 0;
        } else if (strncmp(line, "---@field ", 10) == 0) {
            add_field(k, class_name, line + 10);
        } else if (strncmp(line, "---@param ", 10) == 0 || strncmp(line, "---@return ", 11) == 0) {
            bool back = line[4] == 'r';
            const char *name = line + (back ? 11 : 10), *type = back ? name : skip(name + strcspn(name, " ")), *rest = type_end(type);
            char what[80];
            snprintf(what, sizeof what, "%.*s", back ? 10 : (int)strcspn(name, " ?"), back ? "gives back" : name);
            if (*skip(rest)) snprintf(help + used, room, "%s%s: %s", used ? "\n" : "", what, skip(rest));
            else snprintf(help + used, room, "%s%s: %.*s", used ? "\n" : "", what, (int)(rest - type), type);
            used += strlen(help + used);
        } else if (strncmp(line, "---", 3) == 0 && line[3] != '@') {
            snprintf(help + used, room, "%s%s", used ? " " : "", skip(line + 3));
            used += strlen(help + used);
        } else if (strncmp(line, "function ", 9) == 0) {
            const char *open = strchr(line, '('), *close = open ? strchr(open, ')') : NULL;
            char name[96], detail[160];
            if (close) {
                snprintf(name, sizeof name, "%.*s", (int)(open - line - 9), line + 9);
                snprintf(detail, sizeof detail, "%.*s", (int)(close + 1 - open), open);
                add_word(k, name, detail, used ? help : "");
            }
            used = 0;
        } else used = 0;
        help[used] = 0;
    }
}

static int by_name(const void *a, const void *b) { return strcmp(((const CodeWord *)a)->name, ((const CodeWord *)b)->name); }

static const char *const GROUPS[][2] = {{"qge.", "THE ENGINE"}, {"game.", "YOUR GAME"}, {"input.", "INPUT"}, {"stamp.", "A STAMP"}, {"me.", "A THING"}, {"me:", "A THING"}, {"", "LUA"}};
enum { GROUP_COUNT = sizeof GROUPS / sizeof *GROUPS };
static int group_of(const char *name) {
    int i = 0;
    while (strncmp(name, GROUPS[i][0], strlen(GROUPS[i][0])) != 0) i++;
    return i;
}

bool ed_code_init(Editor *e) {
    Arena *p = &e->permanent;
    e->tabs = PUSH_ARRAY(p, Tab, MAX_TABS);
    e->words = PUSH_ARRAY(p, CodeWord, MAX_WORDS);
    e->help_order = PUSH_ARRAY(p, uint16_t, MAX_WORDS);
    e->word_text = arena_push_zero(p, WORD_TEXT, 16);
    e->draft = arena_push_zero(p, TAB_CAP, 16);
    e->draft_request = -1;
    void *memory = arena_push(p, SCRIPT_MEMORY, 64);
    bool ok = e->tabs && e->words && e->help_order && e->word_text && e->draft && memory;
    for (int i = 0; ok && i < MAX_TABS; i++) ok = doc_init(&e->tabs[i].doc, p, TAB_CAP);
    if (!ok) return ed_fail("not enough memory", "");

    Keeper k = {e, 0};
    char path[ED_PATH];
    int64_t bytes = ed_join(path, sizeof path, plat_exe_folder(), "api/qge.lua", "") ? plat_read_file(path, e->buffer, FILE_BUFFER - 1) : -1;
    if (bytes < 0) ed_say(e, SAY_BAD, "There is no help: %s is missing", path);
    else {
        e->buffer[bytes] = 0;
        read_api(&k, e->buffer);
    }
    for (size_t i = 0; i < sizeof LUA_WORDS / sizeof *LUA_WORDS; i++) add_word(&k, LUA_WORDS[i][0], LUA_WORDS[i][1], LUA_WORDS[i][2]);
    qsort(e->words, e->word_count, sizeof *e->words, by_name);
    uint32_t n = 0;
    for (int g = 0; g < GROUP_COUNT; g++)
        for (uint32_t i = 0; i < e->word_count; i++)
            if (group_of(e->words[i].name) == g) e->help_order[n++] = (uint16_t)i;

    static const ScriptHost nobody;                        // it only compiles, so no function is ever called
    e->checker = script_create(memory, SCRIPT_MEMORY, 1, &nobody);
    return e->checker || ed_fail("the script checker does not start", "");
}

// ---- help ----
static void follow_caret(Editor *e) {                      // help shows the word the caret is on
    const Tab *t = ed_tab(e);
    if (!t || e->help_filter[0]) return;
    const TextDoc *d = &t->doc;
    uint32_t from = d->caret, to = d->caret;
    static const char WORD[] = "abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789_";
    while (from > 0 && (strchr(WORD, d->text[from - 1]) || d->text[from - 1] == '.' || d->text[from - 1] == ':')) from--;
    while (to < d->length && d->text[to] && strchr(WORD, d->text[to])) to++;
    if (to == from) {                                      // between the brackets of a call: the function that is called
        int depth = 0;
        while (to > 0 && d->text[to - 1] != '\n' && !(d->text[to - 1] == '(' && depth == 0)) {
            depth += (d->text[to - 1] == ')') - (d->text[to - 1] == '(');
            to--;
        }
        if (to == 0 || d->text[to - 1] != '(') return;
        from = --to;
        while (from > 0 && (strchr(WORD, d->text[from - 1]) || d->text[from - 1] == '.' || d->text[from - 1] == ':')) from--;
    }
    if (to == from || to - from >= 96) return;
    uint32_t seen = (uint32_t)hash_bytes(HASH_START, d->text + from, to - from);
    if (seen == e->help_seen) return;
    e->help_seen = seen;
    for (uint32_t i = 0; i < e->word_count; i++) {
        if (strlen(e->words[i].name) != to - from || memcmp(e->words[i].name, d->text + from, to - from) != 0) continue;
        e->help_word = (int)i;
        return;
    }
}

static bool help_fits(const Editor *e, const CodeWord *w) {
    if (!e->help_filter[0]) return true;
    char low[2][64];
    const char *in[2] = {w->name, w->help};
    ed_copy(low[1], sizeof low[1], e->help_filter);
    for (char *c = low[1]; *c; c++) *c = *c >= 'A' && *c <= 'Z' ? (char)(*c + 32) : *c;
    size_t n = strlen(low[1]);
    for (int i = 0; i < 2; i++)
        for (const char *at = in[i]; *at; at++) {
            size_t k = 0;
            while (k < n && at[k] && (at[k] >= 'A' && at[k] <= 'Z' ? at[k] + 32 : at[k]) == low[1][k]) k++;
            if (k == n) return true;
        }
    return false;
}

void ed_help_dock(Editor *e, Rect r) {
    enum { ROW = 24, TITLE = 26 };
    Rect inside = ed_panel(r, "HELP");
    ui_push("help", 4);
    int before = e->help_word;
    follow_caret(e);
    Rect filter = ui_cut_top(&inside, 34);
    if (ui_field((Rect){filter.x + 8, filter.y, filter.w - 16, 28}, "filter", e->help_filter, sizeof e->help_filter, "Look something up") == UI_CHANGED) e->help_word = -1;

    // How high everything is: titles, lines, and the one that is open.
    float open_h = 0, y = 0, at = 0;
    const CodeWord *open = e->help_word >= 0 ? &e->words[e->help_word] : NULL;
    const TextRun *help = open && open->help[0] ? text_layout(open->help, UI_SIZE, inside.w - 44) : NULL;
    if (open) open_h = (help ? help->height + 10 : 0) + 34;
    int group = -1;
    for (uint32_t n = 0; n < e->word_count; n++) {
        int i = e->help_order[n], g = group_of(e->words[i].name);
        if (!help_fits(e, &e->words[i])) continue;
        if (GROUPS[g][1] != (group < 0 ? NULL : GROUPS[group][1])) y += TITLE;
        group = g;
        if (i == e->help_word) at = y;
        y += ROW + (i == e->help_word ? open_h : 0);
    }
    if (y == 0) ui_text((Rect){inside.x + 14, inside.y, inside.w - 20, 24}, "Nothing about this", UI_FAINT, UI_LEFT);
    if (e->help_word != before && e->help_word >= 0) ui_scroll_to("words", at, ROW + open_h);

    Rect rows = ui_scroll(inside, "words", y), seen = ui_visible();
    group = -1;
    for (uint32_t n = 0; n < e->word_count; n++) {
        int i = e->help_order[n], g = group_of(e->words[i].name);
        const CodeWord *w = &e->words[i];
        if (!help_fits(e, w)) continue;
        if (GROUPS[g][1] != (group < 0 ? NULL : GROUPS[group][1])) ui_header(ui_cut_top(&rows, TITLE), GROUPS[g][1]);
        group = g;
        Rect all = ui_cut_top(&rows, ROW + (i == e->help_word ? open_h : 0)), line = {all.x + 4, all.y, all.w - 8, ROW};
        if (all.y > seen.y + seen.h || all.y + all.h < seen.y) continue;
        UiMouse m = ui_mouse(ui_id(w->name), line);
        bool is_open = i == e->help_word;
        if (is_open) ui_fill((Rect){all.x + 4, all.y, all.w - 8, all.h - 2}, UI_RAISED, 6);
        else if (m.over) ui_fill(line, ui_fade(UI_HOVER, 0.6f), 4);
        ui_cut_left(&line, 8), ui_cut_right(&line, 6);
        ui_text_font(line, FONT_CODE, 12, w->name, is_open ? UI_ACCENT : UI_RGB(0xC4C3BE), UI_LEFT);
        ui_cut_left(&line, ui_width(FONT_CODE, 12, w->name) + (w->detail[0] == '(' ? 1 : 8));
        if (line.w > 12) ui_text_font(line, FONT_CODE, 12, w->detail, UI_FAINT, UI_LEFT);
        if (is_open) {
            if (help) text_draw(ui_list(), help, all.x + 12, all.y + ROW + 2, UI_DIM, ui_xform(), ui_clip_index(), TEXT_AUTO);
            Rect button = {all.x + 12, all.y + all.h - 32, 112, 24};
            if (ed_tab(e) && ui_button(button, "Put it in")) {
                TextDoc *d = &ed_tab(e)->doc;
                char text[256];
                snprintf(text, sizeof text, "%s%s", w->name, w->detail[0] == '(' ? w->detail : "");
                uint32_t low = d->caret < d->anchor ? d->caret : d->anchor, chosen = (d->caret < d->anchor ? d->anchor : d->caret) - low;
                doc_step(d);
                if (doc_edit(d, low, chosen, text, (uint32_t)strlen(text))) d->caret = d->anchor = low + (uint32_t)strlen(text), d->show_caret = true;
                doc_step(d);
                e->focus_code = true;
            }
            ui_tip(ui_id("Put it in"), button, "Writes it where the caret is");
        }
        if (m.clicked) e->help_word = is_open ? -1 : i;
    }
    ui_scroll_end();
    ui_pop();
}
