// The Code screen: files in tabs, finding, mistakes, and help. How a text gets into a file and out of a tab is in ed_keep.c.
#include "editor/ed.h"
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static const float CHECK_AFTER = 0.35f;                    // seconds after typing

Tab *ed_tab(Editor *e) { return e->tab >= 0 && e->tab < e->tab_count ? &e->tabs[e->tab] : NULL; }
bool ed_tab_changed(const Tab *t) { return doc_changed(&t->doc) || (t->trouble && t->doc.length); }   // with trouble, the text may live only here
bool ed_unsaved(const Editor *e) {
    for (int i = 0; i < e->tab_count; i++)
        if (ed_tab_changed(&e->tabs[i])) return true;
    return false;
}

// ---- opening and closing ----
// Puts another text in place of the one that is there, as one step that can be undone. Only the part that differs moves.
// False: it has no room, and nothing has changed.
bool ed_replace_text(TextDoc *d, const char *text, uint32_t n) {
    uint32_t head = 0, tail = 0, caret = d->caret;
    while (head < n && head < d->length && text[head] == d->text[head]) head++;
    while (tail < n - head && tail < d->length - head && text[n - 1 - tail] == d->text[d->length - 1 - tail]) tail++;
    uint32_t gone = d->length - head - tail, more = n - head - tail;
    if (n > d->cap) return false;
    doc_step(d);
    if (!doc_edit(d, head, gone, text + head, more)) return false;
    doc_step(d);
    if (caret > head) caret = caret >= head + gone ? caret - gone + more : head;
    d->caret = d->anchor = caret < d->length ? caret : d->length;
    return true;
}

bool ed_put_text(Editor *e, Tab *t, const char *text, uint32_t n) {
    if (!ed_let_go(e, t) || !ed_replace_text(&t->doc, text, n)) return false;
    e->focus_code = true;
    return true;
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
    return oldest >= 0 && ed_close_tab(e, oldest);
}

static const char *short_name(const char *path) {          // the reason behind it must still be seen
    static char out[80];
    const char *name = ed_file_name(path), *tail = name + strlen(name);
    if (tail - name <= 60) return name;
    for (tail -= 24; (*tail & 0xC0) == 0x80;) tail++;
    ed_copy(out, 32, name);
    ed_text(out + strlen(out), 40, "\xE2\x80\xA6%s", tail);
    return out;
}

static int refuse_file(Editor *e, const char *path, const char *why) {
    char text[MESSAGE_BYTES];
    ed_text(text, sizeof text, "%s %s", short_name(path), why);
    ed_status(e, SAY_BAD, text);
    ed_say(e, SAY_BAD, "%s", text);
    return -1;
}

static int new_tab(Editor *e, const char *path, const char *text, size_t n) {     // -1: no room for it
    Tab *t = &e->tabs[e->tab_count];
    *t = (Tab){.doc = t->doc, .jump = 1};                  // its memory is used again
    ed_copy(t->path, sizeof t->path, path);
    if (n > ed_text_cap(path) || (ed_is_scene(path) && !ed_scene_tab(e, t)) || (ed_is_paper(path) && !ed_paper_tab(e, t))) return -1;
    if (!doc_set(&t->doc, text, (uint32_t)n)) {
        ed_scene_forget(e, t), ed_paper_forget(e, t);
        return -1;
    }
    t->doc.scroll_x = 0;
    t->noticed = t->doc.version;
    if (t->scene) ed_check(e, t->path, t->doc.text, t->doc.length);        // the scripts were checked with the project, this one by nobody yet
    return e->tab_count++;
}

int ed_open_file(Editor *e, const char *path, uint32_t line) {
    int i = find_tab(e, path);
    if (i < 0) {
        int64_t bytes;
        if (!room_for_tab(e)) return refuse_file(e, path, "was not opened: 16 files are open, and none of them is saved");
        if (ed_is_scene(path) && !ed_scene_ready(e)) return refuse_file(e, path, "was not opened: there is not enough memory");
        Trouble now = ed_disk(e, path, NOT_SEEN, &bytes);
        if (now == TROUBLE_LARGE) return refuse_file(e, path, "is larger than 2 MB, too much for this editor");
        if (now == TROUBLE_LOCKED) return refuse_file(e, path, "cannot be read now. Does another program use it?");
        if (now != TROUBLE_CHANGED) return refuse_file(e, path, "is not there any more");
        if (memchr(e->buffer, 0, (size_t)bytes)) return refuse_file(e, path, "is not a text");
        uint64_t hash = hash_bytes(HASH_START, e->buffer, (size_t)bytes);
        LineEnds ends = ed_line_ends(e->buffer, (size_t)bytes);
        size_t n = ed_plain(e->buffer, (size_t)bytes);
        if (n > ed_text_cap(path)) return refuse_file(e, path, ed_is_scene(path) ? "is larger than 1 MiB, too much for this editor" : "is larger than 128 KiB, too much for this editor");
        if ((i = new_tab(e, path, e->buffer, n)) < 0) return refuse_file(e, path, "was not opened: there is not enough memory");
        e->tabs[i].disk = hash;
        e->tabs[i].ends = ends;
    }
    if (i != e->tab) ed_settle(e);                         // what is held or typed belongs to the one that was in front
    e->tab = i;
    e->tabs[i].used = ++e->use_count;
    if (line) e->tabs[i].jump = line, e->tabs[i].as_text = true;           // a line is something to read
    ed_copy(e->chosen_file, sizeof e->chosen_file, path);
    e->focus_code = e->tabs_moved = true;
    return i;
}

// ---- which one is in front ----
// Scenes, documents and scripts share one row of tabs. Every tab knows the screen it belongs to, so a click on one also chooses the screen.
static Screen screen_of(const Tab *t) { return ed_as_room(t) ? SCREEN_SCENE : ed_as_sheet(t) ? SCREEN_PAPER : SCREEN_CODE; }
void ed_settle(Editor *e) {                                // before another file comes to the front, or this one goes anywhere
    ed_scene_settle(e);
    ed_paper_settle(e);
}
void ed_show_tab(Editor *e) {
    const Tab *t = ed_tab(e);
    ed_screen(e, t ? screen_of(t) : SCREEN_CODE);
}

void ed_visit(Editor *e, const char *path) {
    const int i = ed_open_file(e, path, 0);
    if (i < 0) return;
    e->tabs[i].as_text = false;
    ed_show_tab(e);
}

static bool fits_screen(const Tab *t, Screen screen) { return screen == SCREEN_SCENE ? t->scene != NULL : screen == SCREEN_PAPER ? t->paper != NULL : screen_of(t) == SCREEN_CODE; }
static bool first_paper(const Editor *e, char path[PATH_IN]) {                   // the tree on the left may be closed there, so the folder itself is asked
    char folder[ED_PATH], names[4096];
    ed_full_path(e, "documents", folder);
    if (!folder[0] || plat_list_folder(folder, names, sizeof names) < 0) return false;
    for (char *at = names, *end; (end = strchr(at, '\n')) != NULL; at = end + 1) {
        *end = 0;
        if (ed_join(path, PATH_IN, "documents/", at, "") && ed_is_paper(path)) return true;
    }
    return false;
}

void ed_front(Editor *e, Screen screen) {
    Tab *t = ed_tab(e);
    if (!t || !fits_screen(t, screen)) {
        int best = -1;
        for (int i = 0; i < e->tab_count; i++)
            if (fits_screen(&e->tabs[i], screen) && (best < 0 || e->tabs[i].used > e->tabs[best].used)) best = i;
        if (best >= 0) e->tab = best, e->tabs_moved = true;
    }
    if (screen == SCREEN_CODE) return;                     // when only rooms are open, the Code screen says so
    t = ed_tab(e);
    if (!t || !fits_screen(t, screen)) {                   // F1 in a project whose scenes were never looked at: the one it begins with
        char path[PATH_IN];
        if (screen == SCREEN_SCENE ? ed_scene_first(e, path) : first_paper(e, path)) ed_open_file(e, path, 0);
        t = ed_tab(e);
    }
    if (t && fits_screen(t, screen)) t->as_text = false;
}

bool ed_close_tab(Editor *e, int i) {
    if (i == e->tab) ed_settle(e);
    if (!ed_let_go(e, &e->tabs[i])) {
        ed_status(e, SAY_BAD, "This file stays open: its text could not be kept anywhere else");
        return false;
    }
    const bool front = i == e->tab;
    ed_drop_draft(e, &e->tabs[i]);
    if (e->tabs[i].scene) ed_no_problems(e, FROM_CHECK, e->tabs[i].path);         // nobody looks at it any more
    ed_scene_forget(e, &e->tabs[i]);
    ed_paper_forget(e, &e->tabs[i]);
    Tab closed = e->tabs[i];
    memmove(&e->tabs[i], &e->tabs[i + 1], (size_t)(e->tab_count - i - 1) * sizeof *e->tabs);
    e->tabs[--e->tab_count] = closed;                      // for the memory of its text
    if (e->tab > i || e->tab == e->tab_count) e->tab--;
    e->focus_code = e->tabs_moved = true;
    if (front && e->tab >= 0 && e->screen != SCREEN_GAME) ed_show_tab(e);
    return true;
}

void ed_close_tabs(Editor *e) {                            // a text that can go nowhere keeps its draft, and comes back with the next start
    for (int i = 0; i < e->tab_count; i++) {
        if (ed_let_go(e, &e->tabs[i]) && !e->ends_blind) ed_drop_draft(e, &e->tabs[i]);        // blind: nobody was asked whether it should be saved
        ed_leave_draft(&e->tabs[i]);
        ed_scene_forget(e, &e->tabs[i]);
        ed_paper_forget(e, &e->tabs[i]);
    }
    e->tab_count = 0;
    e->tab = -1;
}

void ed_keep_tabs(Editor *e) {
    char text[MAX_TABS * (PATH_IN + 24) + 64], folder[ED_PATH];
    e->tabs_moved = false;
    size_t n = (size_t)snprintf(text, sizeof text, "# Which files were open. The editor writes this.\n");
    for (int i = 0; i < e->tab_count; i++)
        n += (size_t)snprintf(text + n, sizeof text - n, "%s = %u %s\n", i == e->tab ? "front" : "open", doc_line_of(&e->tabs[i].doc, e->tabs[i].doc.caret) + 1, e->tabs[i].path);
    ed_full_path(e, ".qge", folder);
    if (!folder[0] || !plat_is_folder(e->folder) || !plat_make_folder(folder)) return;     // a folder that nobody may write to: then not
    ed_full_path(e, ".qge/open.txt", folder);
    plat_write_file(folder, text, n);
}

void ed_remember_tabs(Editor *e) {
    char text[MAX_TABS * (PATH_IN + 24) + 64], front[PATH_IN] = "";
    int64_t bytes = ed_read(e, ".qge/open.txt");
    if (bytes > 0 && (size_t)bytes < sizeof text) {
        memcpy(text, e->buffer, (size_t)bytes);            // opening a file uses the buffer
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
            const int tab = ed_open_file(e, path, line >= 1 && line < 1e6f ? (uint32_t)line : 1);
            if (tab < 0) continue;
            e->tabs[tab].as_text = false;
            if (text_is(l.key, l.key_bytes, "front")) ed_copy(front, sizeof front, path);
        }
    }
    if (front[0] && find_tab(e, front) >= 0) ed_open_file(e, front, 0);

    ed_find_drafts(e);                                     // text from a run that ended without saving: its file comes up, whether it was open or not
    if (!e->draft_count) return;
    for (uint32_t i = e->draft_count; i-- > 0;) {
        const char *path = e->drafts[i].path;
        char full[ED_PATH];
        ed_full_path(e, path, full);
        int tab = find_tab(e, path);
        if (tab < 0 && e->tab_count < MAX_TABS && plat_file_size(full) < 0 && (tab = new_tab(e, path, "", 0)) >= 0) e->tabs[tab].trouble = TROUBLE_GONE;
        if (tab >= 0 || e->tab_count < MAX_TABS) ed_open_file(e, path, 0);
    }
    ed_say(e, SAY_BAD, e->draft_count == 1 ? "%s has text that was not saved when QGE ended" : "%s and others have text that was not saved when QGE ended", e->drafts[0].path);
}

void ed_file_moved(Editor *e, const char *from, const char *to) {
    size_t n = strlen(from);
    ed_wait_for_draft(e);
    for (int i = e->tab_count; i-- > 0;) {
        Tab *t = &e->tabs[i];
        if (strncmp(t->path, from, n) != 0 || (t->path[n] != 0 && t->path[n] != '/')) continue;
        char path[PATH_IN];
        if (!to) ed_close_tab(e, i);
        else if (ed_join(path, sizeof path, to, t->path + n, "")) {
            ed_copy(t->path, sizeof t->path, path);
            if (ed_is_scene(path) && !t->scene) ed_scene_tab(e, t);               // it has another ending now
            if (!ed_is_paper(path)) ed_paper_forget(e, t);
            else if (!t->paper) ed_paper_tab(e, t);
            t->kept = t->keeping = 0;                      // its draft gets the new name now
            t->keep_in = 0.01f;
        }
    }
    if (to) ed_moved_beside(e, from, to);
    e->tabs_moved = true;
}

// ---- saving ----
static bool write_tab(Editor *e, Tab *t) {
    if (!ed_tab_changed(t)) return true;
    const char *why;
    char text[MESSAGE_BYTES];
    Trouble now = ed_write(e, t->path, &t->disk, t->doc.text, t->doc.length, t->ends, &why);
    if (now == TROUBLE_NONE) {
        t->trouble = TROUBLE_NONE;
        t->looks = 0;
        doc_saved(&t->doc);
        ed_drop_draft(e, t);
        ed_check_drafts(e, t->path);
        if (t->doc.length > SCRIPT_BYTES_MAX && ed_ends_with(t->path, ".lua")) ed_say(e, SAY_BAD, "%s is larger than 64 KiB, and a game cannot load it. Cut it into two files", t->path);
        return true;
    }
    if (*why) {
        ed_text(text, sizeof text, "could not be saved: %s", why);
        refuse_file(e, t->path, text);
        return false;
    }
    t->trouble = now;                                      // the bar above the text says what it is, and asks
    ed_open_file(e, t->path, 0);
    ed_show_tab(e);
    ed_status(e, SAY_BAD, "Not saved. The bar below the tabs says why");
    return false;
}

bool ed_save_tab(Editor *e, Tab *t) {
    char text[MESSAGE_BYTES], path[PATH_IN];
    ed_settle(e);
    if (!ed_tab_changed(t)) {
        ed_status(e, SAY_NOTE, "Nothing has changed since it was saved");
        return true;
    }
    ed_copy(path, sizeof path, t->path);
    if (!write_tab(e, t)) return false;
    ed_text(text, sizeof text, "Saved %s", short_name(path));
    ed_status(e, SAY_GOOD, text);
    ed_scripts_changed(e);
    return true;
}

bool ed_save_all(Editor *e) {
    ed_settle(e);
    bool ok = true;
    int saved = 0;
    for (int i = 0; i < e->tab_count; i++) {
        if (!ed_tab_changed(&e->tabs[i])) continue;
        bool one = write_tab(e, &e->tabs[i]);
        ok &= one, saved += one;
    }
    if (!saved) return ok;
    char text[64];
    ed_text(text, sizeof text, saved == 1 ? "Saved 1 file" : "Saved %d files", saved);
    if (ok) ed_status(e, SAY_GOOD, text);
    ed_scripts_changed(e);
    return ok;
}

// ---- files that change on disk ----
static bool take_theirs(Editor *e, Tab *t) {
    int64_t bytes;
    if (!ed_let_go(e, t)) {
        ed_status(e, SAY_BAD, "Not loaded: your text could not be kept anywhere else");
        return false;
    }
    Trouble now = ed_disk(e, t->path, t->disk, &bytes);
    if (now != TROUBLE_NONE && now != TROUBLE_CHANGED) {
        t->trouble = now;
        return false;
    }
    uint64_t hash = hash_bytes(HASH_START, e->buffer, (size_t)bytes);
    LineEnds ends = ed_line_ends(e->buffer, (size_t)bytes);
    size_t n = ed_plain(e->buffer, (size_t)bytes);
    if (n > t->doc.cap || memchr(e->buffer, 0, n) || !ed_replace_text(&t->doc, e->buffer, (uint32_t)n)) {
        t->trouble = TROUBLE_LARGE;                        // and t->disk stays what it was: this text has never been in the tab
        return false;
    }
    t->disk = hash;
    t->ends = ends;
    t->trouble = TROUBLE_NONE;
    doc_saved(&t->doc);
    ed_drop_draft(e, t);
    return true;
}

static void say_trouble(Editor *e, const Tab *t) {
    static const char *const WHAT[] = {
        [TROUBLE_CHANGED] = "was changed by another program, and you have changed it here too", [TROUBLE_LARGE] = "was made into something this editor cannot open by another program",
        [TROUBLE_LOCKED] = "cannot be read now. Does another program use it?", [TROUBLE_GONE] = "is not on the disk any more. Its text is still open here",
    };
    if (t->trouble != TROUBLE_NO_FOLDER) ed_say(e, SAY_BAD, "%s %s", short_name(t->path), WHAT[t->trouble]);
    else if (t == e->tabs) ed_say(e, SAY_BAD, "The project's folder is not there any more. Its open files are still here");
}

void ed_files_changed(Editor *e) {
    for (int i = 0; i < e->tab_count; i++) {
        Tab *t = &e->tabs[i];
        int64_t bytes;
        Trouble now = ed_disk(e, t->path, t->disk, &bytes), before = t->trouble;
        if (now == TROUBLE_NONE) {
            t->trouble = TROUBLE_NONE;
            t->looks = 0;
            continue;
        }
        // Once is no reason to believe it: a program that is just saving may have taken the file away for a moment.
        if (now != TROUBLE_CHANGED && now != TROUBLE_LARGE && ++t->looks < 2) continue;
        if (now != TROUBLE_CHANGED) {
            t->trouble = now;
            if (now != before) say_trouble(e, t);
            continue;
        }
        t->looks = 0;
        if (t == ed_tab(e)) ed_settle(e);                  // what is being typed counts as a change
        uint64_t hash = hash_bytes(HASH_START, e->buffer, (size_t)bytes);
        LineEnds ends = ed_line_ends(e->buffer, (size_t)bytes);
        size_t n = ed_plain(e->buffer, (size_t)bytes);
        if (n == t->doc.length && memcmp(e->buffer, t->doc.text, n) == 0) {       // both sides wrote the same
            t->disk = hash;
            t->ends = ends;
            t->trouble = TROUBLE_NONE;
            doc_saved(&t->doc);
        } else if (doc_changed(&t->doc)) {
            t->trouble = TROUBLE_CHANGED;
            if (now != before) say_trouble(e, t);
        } else if (take_theirs(e, t)) {
            ed_say(e, SAY_NOTE, "%s was changed by another program and loaded again", t->path);
            ed_status(e, SAY_NOTE, "Loaded again: another program changed this file");
        } else if (t->trouble != before) say_trouble(e, t);
    }
}

void ed_project_moved(Editor *e, const char *folder) {     // the person says where it is. What is missing there is written
    char clean[ED_PATH];
    if (!folder[0] || !plat_full_path(folder, clean, sizeof clean - 1) || !plat_is_folder(clean)) return;
    size_t n = strlen(clean);
    if (clean[n - 1] != '/') clean[n] = '/', clean[n + 1] = 0;
    ed_wait_for_draft(e);
    ed_copy(e->folder, sizeof e->folder, clean);
    for (int i = 0; i < e->tab_count; i++) {
        Tab *t = &e->tabs[i];
        int64_t bytes;
        t->trouble = ed_disk(e, t->path, t->disk, &bytes);
        t->looks = 0;
        t->kept = 0;                                       // the draft has to say where its project is
        if (t->trouble != TROUBLE_GONE) continue;
        t->disk = NOT_SEEN;
        write_tab(e, t);
    }
    ed_remember_project(e);
    ed_scripts_changed(e);
    ed_say(e, SAY_GOOD, "The project is in %s now", e->folder);
}

// ---- mistakes ----
bool ed_read_error(const char *error, char path[PATH_IN], uint32_t *line, char text[MESSAGE_BYTES]) {
    static const char *const ENDINGS[] = {".lua:", ".scene:", ".doc:"};
    const char *end = strchr(error, '\n'), *dot = NULL;
    size_t ending = 0;
    char first[MESSAGE_BYTES];
    for (size_t i = 0; i < sizeof ENDINGS / sizeof *ENDINGS; i++) {                // the first one in the text
        const char *found = strstr(error, ENDINGS[i]);
        if (found && (!dot || found < dot)) dot = found, ending = strlen(ENDINGS[i]) - 1;
    }
    *line = 0;
    if (!dot || (end && dot > end) || (size_t)(dot - error) + ending + 1 > PATH_IN) return false;
    memcpy(path, error, (size_t)(dot - error) + ending);
    path[(size_t)(dot - error) + ending] = 0;
    const char *at = dot + ending + 1;
    uint32_t number = 0;
    for (; *at >= '0' && *at <= '9' && number < 1000000; at++) number = number * 10 + (uint32_t)(*at - '0');
    if (at > dot + ending + 1 && *at == ':') *line = number, at++;
    else at = dot + ending + 1;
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
    ed_add_problem(e, &p);
}
void ed_add_problem(Editor *e, const Problem *p) {
    for (uint32_t i = 0; i < e->problem_count; i++)        // the compiler and the game may find the same
        if (e->problems[i].line == p->line && strcmp(e->problems[i].path, p->path) == 0 && strcmp(e->problems[i].text, p->text) == 0) return;
    if (e->problem_count < MAX_PROBLEMS) e->problems[e->problem_count++] = *p;
}

void ed_check(Editor *e, const char *path, const char *text, size_t bytes) {
    ed_no_problems(e, FROM_CHECK, path);
    if (ed_is_scene(path)) ed_scene_check(e, path, text, bytes);
    if (ed_ends_with(path, ".lua") && !script_check(e->checker, &(ScriptFile){path, text, bytes})) ed_problem(e, FROM_CHECK, script_error(e->checker));
    static DocSet docs;
    char name[SCRIPT_NAME_MAX + 1], what[PATH_IN + WORLD_WHY + 16];
    SceneError error;
    docs.doc_count = docs.item_count = docs.string_bytes = 0;
    if (doc_name(path, name) && !doc_read(&docs, name, text, bytes, &error)) ed_text(what, sizeof what, "%s:%u: %s", path, error.line, error.message), ed_problem(e, FROM_CHECK, what);
}

bool ed_go_to_error(Editor *e, const char *error) {
    char path[PATH_IN], text[MESSAGE_BYTES];
    uint32_t line;
    if (!ed_read_error(error, path, &line, text) || ed_open_file(e, path, line ? line : 1) < 0) return false;
    ed_screen(e, SCREEN_CODE);
    return true;
}

void ed_code_frame(Editor *e) {
    for (int i = 0; i < e->tab_count; i++) {
        Tab *t = &e->tabs[i];
        if (t->noticed != t->doc.version) t->noticed = t->doc.version, t->check_in = CHECK_AFTER;      // not in the middle of a word
        else if (t->check_in > 0 && (t->check_in -= e->seconds) <= 0) {
            t->check_in = 0;
            ed_check(e, t->path, t->doc.text, t->doc.length);
        }
    }
    ed_drafts_frame(e);
    if (e->has_project && e->tabs_moved && (e->tabs_in += e->seconds) > 0.5f) ed_keep_tabs(e), e->tabs_in = 0;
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
    ed_text(text, sizeof text, count == 1 ? "Replaced 1 place" : "Replaced %u places", count);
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
    else if (!e->found.count) ed_text(text, sizeof text, "not found");
    else if (e->found.at) ed_text(text, sizeof text, "%u of %u", e->found.at, e->found.count);
    else ed_text(text, sizeof text, "%u places", e->found.count);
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
    ui_icon((Rect){bar.x, bar.y, 16, bar.h}, icon, 15, color), ui_cut_left(&bar, 24);
    if (second && ui_button(ui_cut_right(&bar, ui_width(FONT_TEXT, UI_SIZE, second) + 24), second)) pressed = 2;
    ui_cut_right(&bar, 6);
    if (first && ui_button(ui_cut_right(&bar, ui_width(FONT_TEXT, UI_SIZE, first) + 24), first)) pressed = 1;
    if (pressed) e->focus_code = true;
    ui_cut_right(&bar, 10);
    ui_text(bar, text, UI_TEXT, UI_LEFT);
    ui_tip(ui_id(text), bar, text);                        // a small window cuts it off
    return pressed;
}

void ed_banners(Editor *e, Rect *r) {
    Tab *t = ed_tab(e);
    int answer;
    if (!t) return;
    if (ed_draft_of(e, t->path)) {
        answer = banner(e, r, UI_ACCENT, ICON_HISTORY, "QGE ended before this file was saved. What you had written is still there.", "Bring it back", "Forget it");
        if (answer == 1 && ed_take_draft(e, t)) ed_status(e, SAY_NOTE, "Back again, and not saved yet. Ctrl+Z shows the file as it was");
        if (answer == 2 && ed_forget_draft(e, t->path)) ed_status(e, SAY_NOTE, "It is among the earlier versions now, should you want it after all");
    }
    switch (t->trouble) {
    case TROUBLE_NONE: break;
    case TROUBLE_CHANGED: {
        answer = banner(e, r, UI_RED, ICON_TRIANGLE_ALERT, "Another program changed this file while you changed it here.", "Keep mine", "Load the other");
        int64_t bytes;
        if (answer == 1) {                                 // the person has seen it: the door may write over what is there now
            Trouble now = ed_disk(e, t->path, NOT_SEEN, &bytes);
            if (now == TROUBLE_CHANGED) t->disk = hash_bytes(HASH_START, e->buffer, (size_t)bytes);
            ed_save_tab(e, t);
        }
        if (answer == 2 && take_theirs(e, t)) ed_status(e, SAY_NOTE, "Loaded. Ctrl+Z brings yours back, and it is among the earlier versions");
        break;
    }
    case TROUBLE_LARGE:
        answer = banner(e, r, UI_RED, ICON_TRIANGLE_ALERT, "Another program made this file too large for this editor, or it is no text now.", "Keep mine", NULL);
        if (answer == 1 && ed_set_aside(e, t->path)) t->disk = NOT_SEEN, ed_save_tab(e, t);
        else if (answer == 1) ed_status(e, SAY_BAD, "Not saved: the other file cannot be moved away. Does another program use it?");
        break;
    case TROUBLE_LOCKED:
        answer = banner(e, r, UI_RED, ICON_LOCK, "This file cannot be read now, so nothing is written over it. Does another program use it?", "Look again", NULL);
        if (answer) e->look_in = 0, t->trouble = TROUBLE_NONE, t->looks = 0;
        break;
    case TROUBLE_GONE:
        answer = banner(e, r, UI_RED, ICON_TRIANGLE_ALERT, "This file is not on the disk any more. Its text is still here.", "Save it again", NULL);
        if (answer == 1) t->disk = NOT_SEEN, ed_save_tab(e, t);
        break;
    case TROUBLE_NO_FOLDER:
        answer = banner(e, r, UI_RED, ICON_FOLDER, "The project's folder is not there any more. Was it moved or renamed?", "Look again", "Say where it is");
        if (answer == 1) e->look_in = 0;
        if (answer == 2) e->folder_for = FOLDER_MOVED, plat_ask_folder();
        break;
    }
}

static bool middle_click(const Editor *e) {
    for (uint32_t i = 0; i < e->ui.count; i++)
        if (e->events[i].kind == UI_BUTTON && e->events[i].button == 3) return true;
    return false;
}

void ed_tabs(Editor *e, Rect *all) {
    enum { TABS = 38 };
    Rect r = ui_cut_top(all, TABS);
    ui_fill(r, UI_PANEL, ROUND);
    ui_fill((Rect){r.x, r.y + TABS / 2, r.w, TABS / 2}, UI_PANEL, 0);
    ui_cut_left(&r, 6), ui_cut_right(&r, 6);
    ui_push("tabs", 4);
    Tab *in_front = ed_tab(e);
    if (in_front && (in_front->scene || in_front->paper)) {                      // the other way to look at it
        const Rect other = ui_inset(ui_cut_right(&r, 32), 1);
        const bool as_text = screen_of(in_front) == SCREEN_CODE;
        if (!as_text ? ed_tool(other, ICON_CODE, "Open as text", false, true) : in_front->scene ? ed_tool(other, ICON_CLAPPERBOARD, "Show the room", false, true) : ed_tool(other, ICON_STAMP, "Show the paper", false, true)) {
            ed_settle(e);
            const bool wrong = !as_text && (in_front->scene ? !ed_scene_world(e) : !ed_paper(e));
            in_front->as_text = !in_front->as_text;
            if (wrong) in_front->jump = in_front->scene ? e->scene.error.line : e->paper.error.line;       // whoever leaves a room with a mistake wants to repair it
            ed_show_tab(e);
        }
        ui_cut_right(&r, 6);
    }
    float wanted = 0, squeeze;
    int close = -1;
    ui_clip(r);                                            // the foot of the one in front would lie on the picture of a room
    // When it is tight, the one in front keeps its whole name, and what everybody knows goes first: .scene, .doc and .lua.
    char names[MAX_TABS][PATH_IN];
    float wide[MAX_TABS];
    for (int tight = 0; tight < 2; tight++) {
        wanted = 0;
        for (int i = 0; i < e->tab_count; i++) {
            ed_copy(names[i], sizeof names[i], ed_file_name(e->tabs[i].path));
            char *ending = strrchr(names[i], '.');
            if (tight && ending && (strcmp(ending, ".scene") == 0 || strcmp(ending, ".doc") == 0 || strcmp(ending, ".lua") == 0)) *ending = 0;
            const bool cross = !tight || i == e->tab || ed_tab_changed(&e->tabs[i]);
            wanted += wide[i] = ui_width(FONT_TEXT, UI_SIZE, names[i]) + (cross ? 66 : 38);
        }
        if (wanted <= r.w) break;
    }
    const float first = e->tab >= 0 && e->tab < e->tab_count ? fminf(wide[e->tab], r.w) : 0;
    squeeze = wanted > r.w ? (r.w - first) / fmaxf(wanted - first, 1) : 1;
    for (int i = 0; i < e->tab_count; i++) {
        const Tab *t = &e->tabs[i];
        const char *icon;
        uint32_t color;
        Rect one = ui_cut_left(&r, i == e->tab ? first : wide[i] * squeeze);
        Rect cross = {one.x + one.w - 26, one.y + 11, 20, 20};
        ui_push(t->path, (uint32_t)strlen(t->path));
        UiMouse c = ui_mouse(ui_id("close"), cross), m = ui_mouse(ui_id("tab"), one);
        ui_tip(ui_id("tab"), one, strchr(t->path, '/') || strcmp(names[i], ed_file_name(t->path)) != 0 ? t->path : "");
        ui_pop();
        bool front = i == e->tab, over = m.over || c.over, changed = ed_tab_changed(t);
        if (front) ui_fill((Rect){one.x, one.y + 4, one.w - 2, one.h + 4}, UI_FIELD, 7);
        else if (over) ui_fill((Rect){one.x, one.y + 5, one.w - 2, one.h - 8}, ui_fade(UI_HOVER, 0.5f), 4);
        Entry file = {.folder = false};
        ed_copy(file.path, sizeof file.path, t->path);
        ed_look_of(&file, &icon, &color);
        Rect inside = {one.x + 8, one.y + 3, one.w - (front || over || changed ? 36 : 14), one.h - 2};
        ui_icon((Rect){inside.x, inside.y, 16, inside.h}, icon, 14, front ? color : ui_fade(color, 0.7f)), ui_cut_left(&inside, 24);
        ui_text(inside, names[i], t->trouble ? UI_RED : front || over ? UI_TEXT : UI_DIM, UI_LEFT);
        if (c.over) ui_fill(cross, UI_HOVER, 4);
        if (changed && !c.over) ui_fill(ui_middle(cross, 8, 8), UI_ACCENT, 4);
        else if (front || over) ui_icon(cross, ICON_X, 13, c.over ? UI_TEXT : UI_FAINT);
        if (m.pressed) ed_open_file(e, t->path, 0), ed_show_tab(e);
        if (c.clicked || (m.over && middle_click(e))) close = i;
    }
    ui_unclip();
    if (close >= 0) {
        e->tab = close;
        ed_leave(e, THEN_CLOSE_TAB, e->tabs[close].path);
    }
    ui_pop();
}

void ed_code_screen(Editor *e, Rect r) {
    ui_fill(r, UI_FIELD, ROUND);
    if (e->tab_count) ed_tabs(e, &r);
    Tab *t = ed_tab(e);                                    // a click may have chosen another one
    if (!t || screen_of(t) != SCREEN_CODE) {
        ed_empty(r, ICON_FILE_CODE, t ? "No script is open" : "No file is open", "Click one in Files, or press Ctrl+P and type a few letters of its name.", 0);
        return;
    }
    ui_push("code", 4);
    if (e->find_open) find_bar(e, &r);
    ed_banners(e, &r);
    t = ed_tab(e);
    if (!t || screen_of(t) != SCREEN_CODE) {
        ui_pop();
        return;
    }
    const Play *p = &e->play;
    if (p->on && p->error[0] && (p->broken || !p->started)) {
        char path[PATH_IN], text[MESSAGE_BYTES], shown[MESSAGE_BYTES + 80];
        uint32_t line;
        bool known = ed_read_error(p->error, path, &line, text);
        bool here = known && strcmp(path, t->path) == 0 && (!line || doc_line_of(&t->doc, t->doc.caret) + 1 == line);
        if (here) ed_text(shown, sizeof shown, "The game stopped here. Repair it and save, then it goes on.");
        else ed_text(shown, sizeof shown, "The game stopped: %s", known ? text : p->error);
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
        ed_text(detail + n, sizeof detail - n, ")");
    } else ed_text(detail, sizeof detail, "%.*s", (int)(help - type < 100 ? help - type : 100), type);
    add_word(k, name, detail, skip(help));
}

static void read_api(Keeper *k, char *text) {              // kit/api/qge.lua: remarks with three dashes belong to the function below them
    char help[1400] = "", class_name[NAME_BYTES] = "";
    size_t used = 0;
    for (char *line = text, *next; line; line = next) {
        next = strchr(line, '\n');
        if (next) *next++ = 0;
        line[strcspn(line, "\r")] = 0;
        size_t room = sizeof help - used;
        if (strncmp(line, "---@class ", 10) == 0) {
            ed_text(class_name, sizeof class_name, "%.*s", (int)strcspn(line + 10, " :"), line + 10);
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
            ed_text(what, sizeof what, "%.*s", back ? 10 : (int)strcspn(name, " ?"), back ? "gives back" : name);
            if (*skip(rest)) ed_text(help + used, room, "%s%s: %s", used ? "\n" : "", what, skip(rest));
            else ed_text(help + used, room, "%s%s: %.*s", used ? "\n" : "", what, (int)(rest - type), type);
            used += strlen(help + used);
        } else if (strncmp(line, "---", 3) == 0 && line[3] != '@') {
            ed_text(help + used, room, "%s%s", used ? " " : "", skip(line + 3));
            used += strlen(help + used);
        } else if (strncmp(line, "function ", 9) == 0) {
            const char *open = strchr(line, '('), *close = open ? strchr(open, ')') : NULL;
            char name[96], detail[160];
            if (close) {
                ed_text(name, sizeof name, "%.*s", (int)(open - line - 9), line + 9);
                ed_text(detail, sizeof detail, "%.*s", (int)(close + 1 - open), open);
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
    e->draft = arena_push_zero(p, SCENE_CAP + ED_PATH + PATH_IN + 16, 16);
    e->draft_request = -1;
    e->drafts = PUSH_ARRAY(p, Draft, MAX_DRAFTS);
    e->history_files = 20;
    e->history_bytes = 20 << 20;
    e->history_used = INT64_MAX / 2;                       // not known yet: the first version that is kept adds them up
    void *memory = arena_push(p, SCRIPT_MEMORY, 64);
    bool ok = e->tabs && e->words && e->help_order && e->word_text && e->draft && e->drafts && memory && doc_init(&e->preview, p, SCENE_CAP);
    for (int i = 0; ok && i < MAX_TABS; i++) ok = doc_init(&e->tabs[i].doc, p, TAB_CAP);
    if (!ok) return ed_fail("not enough memory", "");

    Keeper k = {e, 0};
    char path[ED_PATH];
    int64_t bytes = ed_join(path, sizeof path, plat_exe_folder(), "kit/api/qge.lua", "") ? plat_read_file(path, e->buffer, FILE_BUFFER - 1) : -1;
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
    enum { ROW = LINE, TITLE = 28 };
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
    char signature[256] = "";                              // whole, when the line above has no room for it
    if (open) ed_text(signature, sizeof signature, "%s%s", open->name, open->detail[0] == '(' ? open->detail : "");
    const TextRun *whole = open && ui_width(FONT_CODE, 12, signature) > inside.w - 34 ? text_layout_font(FONT_CODE, signature, 12, inside.w - 34) : NULL;
    if (open) open_h = (help ? help->height + 8 : 0) + (whole ? whole->height + 4 : 0) + 36;
    int group = -1;
    for (uint32_t n = 0; n < e->word_count; n++) {
        int i = e->help_order[n], g = group_of(e->words[i].name);
        if (!help_fits(e, &e->words[i])) continue;
        if (GROUPS[g][1] != (group < 0 ? NULL : GROUPS[group][1])) y += TITLE;
        group = g;
        if (i == e->help_word) at = y;
        y += ROW + (i == e->help_word ? open_h : 0);
    }
    if (y == 0) ui_text((Rect){inside.x + EDGE, inside.y, inside.w - 20, 24}, "Nothing about this", UI_FAINT, UI_LEFT);
    if (e->help_word != before && e->help_word >= 0) ui_scroll_to("words", at, ROW + open_h);

    Rect rows = ui_scroll(inside, "words", y), seen = ui_visible();
    group = -1;
    for (uint32_t n = 0; n < e->word_count; n++) {
        int i = e->help_order[n], g = group_of(e->words[i].name);
        const CodeWord *w = &e->words[i];
        if (!help_fits(e, w)) continue;
        if (GROUPS[g][1] != (group < 0 ? NULL : GROUPS[group][1])) {
            Rect title = ui_cut_top(&rows, TITLE);
            title.x += 2;
            ui_header(title, GROUPS[g][1]);
        }
        group = g;
        Rect all = ui_cut_top(&rows, ROW + (i == e->help_word ? open_h : 0)), line = {all.x + 4, all.y, all.w - 8, ROW};
        if (all.y > seen.y + seen.h || all.y + all.h < seen.y) continue;
        UiMouse m = ui_mouse(ui_id(w->name), line);
        bool is_open = i == e->help_word;
        if (is_open) ui_fill((Rect){all.x + 4, all.y + 4, 2, all.h - 12}, UI_ACCENT, 1);
        else if (m.over) ui_fill(line, ui_fade(UI_HOVER, 0.6f), 4);
        ui_cut_left(&line, 8), ui_cut_right(&line, 6);
        ui_text_font(line, FONT_CODE, 12, w->name, is_open ? UI_ACCENT : UI_RGB(0xC4C3BE), UI_LEFT);
        ui_cut_left(&line, ui_width(FONT_CODE, 12, w->name) + (w->detail[0] == '(' ? 1 : 8));
        if (line.w > 12) ui_text_font(line, FONT_CODE, 12, w->detail, UI_FAINT, UI_LEFT);
        if (is_open) {
            float top = all.y + ROW;
            if (whole) text_draw(ui_list(), whole, all.x + EDGE, top, UI_TEXT, ui_xform(), ui_clip_index(), TEXT_AUTO), top += whole->height + 4;
            if (help) text_draw(ui_list(), help, all.x + EDGE, top, UI_DIM, ui_xform(), ui_clip_index(), TEXT_AUTO);
            Rect button = {all.x + EDGE, all.y + all.h - 36, 72, 24};
            if (ed_tab(e) && ui_button(button, "Insert")) {
                TextDoc *d = &ed_tab(e)->doc;
                char text[256];
                ed_text(text, sizeof text, "%s%s", w->name, w->detail[0] == '(' ? w->detail : "");
                uint32_t low = d->caret < d->anchor ? d->caret : d->anchor, chosen = (d->caret < d->anchor ? d->anchor : d->caret) - low;
                doc_step(d);
                if (doc_edit(d, low, chosen, text, (uint32_t)strlen(text))) d->caret = d->anchor = low + (uint32_t)strlen(text), d->show_caret = true;
                doc_step(d);
                e->focus_code = true;
            }
            ui_tip(ui_id("Insert"), button, "Writes it where the caret is");
        }
        if (m.clicked) e->help_word = is_open ? -1 : i;
    }
    ui_scroll_end();
    ui_pop();
}
