// Nothing that anybody wrote disappears. There is one door into a file of the project, ed_write, and one way out of the editor
// for a text, ed_let_go. Beside them: earlier versions, drafts, and the trash. docs/modules/editor.md says it in words.
#include "editor/ed.h"
#include <stdio.h>
#include <string.h>

static const float KEEP_AFTER = 2;                         // seconds after typing until there is a draft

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

LineEnds ed_line_ends(const char *text, size_t n) {
    size_t with = 0, breaks = 0;
    for (size_t i = 0; i < n; i++)
        if (text[i] == '\n') breaks++, with += i > 0 && text[i - 1] == '\r';
    return (LineEnds){.crlf = with * 2 > breaks, .bom = bom_of(text, n) > 0};
}

// One line of a text, without its line break. False: there is none any more. In the text of a tab a line break is only "\n", so a
// "\r" before it is a letter that somebody sees there, and `cr` is for files.
typedef struct { const char *at; size_t bytes; bool cr; } Line;
static bool take_line(const char **from, const char *to, bool file, Line *l) {
    const char *end = *from < to ? memchr(*from, '\n', (size_t)(to - *from)) : NULL;
    if (!end) return false;
    l->at = *from, l->bytes = (size_t)(end - *from);
    l->cr = file && l->bytes && end[-1] == '\r';
    l->bytes -= l->cr;
    *from = end + 1;
    return true;
}
static bool same_line(const Line *a, const Line *b) { return a->bytes == b->bytes && memcmp(a->at, b->at, a->bytes) == 0; }

// Where the two texts go on together: after so many lines of the old one and so many of the new one, the fewest of both. Two equal
// lines in a row, for `[thing]` or an empty line stands everywhere. False: not within the next lines.
static bool together(const char *old, const char *old_end, const char *text, const char *text_end, int *gone, int *came) {
    enum { NEAR = 48, FAR_AWAY = 400 };
    static Line a[FAR_AWAY + 1], b[FAR_AWAY + 1];
    int olds = 0, news = 0;
    while (olds <= FAR_AWAY && take_line(&old, old_end, true, &a[olds])) olds++;
    while (news <= FAR_AWAY && take_line(&text, text_end, false, &b[news])) news++;
    for (int all = 1; all <= FAR_AWAY; all++)
        for (int k = 0; k <= all; k++) {
            const int i = (all + 1) / 2 + (k & 1 ? -(k + 1) / 2 : k / 2), j = all - i;        // first as many of both: lines that were changed where they are
            if (i < 0 || j < 0 || i >= olds || j >= news || (all > NEAR && i && j) || !same_line(&a[i], &b[j])) continue;
            const bool end = i + 1 == olds && j + 1 == news;
            if (!end && (i + 1 >= olds || j + 1 >= news || !same_line(&a[i + 1], &b[j + 1]))) continue;
            *gone = i, *came = j;
            return true;
        }
    return false;
}

// The text as it goes into the file. A line that is still as it was in `old` keeps its own line break; new lines get that of
// the line before, the first one the kind that most of the file has. So saving changes the lines that were changed, and no other byte.
size_t ed_as_file(const char *old, size_t old_n, const char *text, size_t n, LineEnds ends, char *out) {
    const size_t bom = bom_of(old, old_n);
    size_t used = old_n ? bom : ends.bom ? 3 : 0;
    memcpy(out, "\xEF\xBB\xBF", used);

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
    // Between the first and the last change there are lines that are as they were.
    const char *was = old + from, *was_end = old + to, *now = text + same, *now_end = text + rest;
    bool crlf = from > bom ? from > bom + 1 && old[from - 2] == '\r' : ends.crlf;
    int gone = 0, came = 0;                                // lines until both go on together
    bool lost = false;                                     // they do not, as far as one looked
    for (Line line, before; now < now_end;) {
        const char *next = now, *old_next = was;
        if (!take_line(&next, now_end, false, &line)) {           // the last one, without a line break
            memcpy(out + used, now, (size_t)(now_end - now));
            used += (size_t)(now_end - now);
            break;
        }
        const bool there = take_line(&old_next, was_end, true, &before);
        if (!gone && !came && there && !same_line(&before, &line) && !together(was, was_end, now, now_end, &gone, &came)) lost = true;
        for (; gone > came; gone--) take_line(&was, was_end, true, &before);                       // more went than came: these went
        if (!came) {
            old_next = was;
            if (take_line(&old_next, was_end, true, &before) && (lost || same_line(&before, &line))) crlf = lost ? crlf : before.cr, was = old_next;
            lost = false;
        } else {
            came--;
            if (gone) gone--, take_line(&was, was_end, true, &before);
        }
        memcpy(out + used, line.at, line.bytes);
        used += line.bytes;
        if (crlf || (line.bytes && line.at[line.bytes - 1] == '\r')) out[used++] = '\r';       // or that letter would be read as half of the line break
        out[used++] = '\n';
        now = next;
    }
    memcpy(out + used, old + to, old_n - to);
    return used + old_n - to;
}

// ---- what is on the disk now ----
Trouble ed_disk(Editor *e, const char *path, uint64_t seen, int64_t *bytes) {
    char full[ED_PATH];
    *bytes = 0;
    ed_full_path(e, path, full);
    if (!plat_is_folder(e->folder)) return TROUBLE_NO_FOLDER;
    int64_t size = full[0] ? plat_file_size(full) : -1;
    if (size < 0) return plat_is_folder(full) ? TROUBLE_LOCKED : TROUBLE_GONE;
    if (size >= FILE_BUFFER - 1) {
        *bytes = size;
        return TROUBLE_LARGE;
    }
    int64_t n = ed_read(e, path);
    if (n < 0) return TROUBLE_LOCKED;                      // it is there, and nobody may read it now. That is not "gone"
    *bytes = n;
    return seen != NOT_SEEN && hash_bytes(HASH_START, e->buffer, (size_t)n) == seen ? TROUBLE_NONE : TROUBLE_CHANGED;
}

// ---- earlier versions ----
// .qge/history/<path>/<number> <time> <hash>. Where that path would be too long for Windows, or the project's folder is not
// there, they go to the settings, under the hash of the whole path.
enum { VERSION_NAME = 64, LONGEST = 240 };
static char names[256 * 1024];                             // of one folder; e->listing belongs to whoever calls

static bool side_folder(const Editor *e, const char *path, char out[ED_PATH]) {
    char name[24];
    if (ed_join(out, ED_PATH, e->folder, ".qge/history/", path) && strlen(out) + VERSION_NAME < LONGEST && plat_is_folder(e->folder)) return true;
    uint64_t h = hash_bytes(hash_bytes(HASH_START, e->folder, strlen(e->folder)), path, strlen(path));
    ed_text(name, sizeof name, "%08x%08x", (uint32_t)(h >> 32), (uint32_t)h);
    return ed_join(out, ED_PATH, e->settings_folder, "history/", name);
}

static uint32_t number_of(const char *name) {
    uint32_t n = 0;
    while (*name >= '0' && *name <= '9' && n < 100000000) n = n * 10 + (uint32_t)(*name++ - '0');
    return n;
}

uint32_t ed_versions(Editor *e, const char *path, char out[][VERSION_BYTES], uint32_t cap) {         // the newest first
    char folder[ED_PATH];
    uint32_t count = 0;
    if (!side_folder(e, path, folder) || plat_list_folder(folder, names, sizeof names) <= 0) return 0;
    for (char *at = names, *end; (end = strchr(at, '\n')) != NULL; at = end + 1) {
        *end = 0;
        if (end == at || end[-1] == '/' || !number_of(at) || strlen(at) >= VERSION_BYTES || ed_ends_with(at, ".tmp")) continue;
        uint32_t place = count;
        while (place > 0 && number_of(out[place - 1]) < number_of(at)) place--;
        if (place == cap) continue;
        if (count < cap) count++;
        memmove(out[place + 1], out[place], (count - 1 - place) * VERSION_BYTES);
        memcpy(out[place], at, strlen(at) + 1);
    }
    return count;
}

int64_t ed_read_version(Editor *e, const char *path, const char *version) {       // into e->buffer
    char folder[ED_PATH], full[ED_PATH];
    if (!side_folder(e, path, folder) || !ed_join(full, sizeof full, folder, "/", version)) return -1;
    int64_t n = plat_read_file(full, e->buffer, FILE_BUFFER - 1);
    if (n >= 0) e->buffer[n] = 0;
    return n;
}

typedef struct { int64_t bytes; char oldest[ED_PATH], time[24]; int64_t oldest_bytes; } Usage;
static void add_up(const char *folder, Usage *u, int depth) {                     // the newest version of a file is never the oldest one to go
    char *own = names + (size_t)depth * 32 * 1024, inside[ED_PATH], newest[VERSION_NAME] = "";
    if (depth > 7 || plat_list_folder(folder, own, 32 * 1024) < 0) return;
    for (char *at = own, *end; (end = strchr(at, '\n')) != NULL; at = end + 1)
        if (number_of(at) > number_of(newest) && end - at < VERSION_NAME) memcpy(newest, at, (size_t)(end - at)), newest[end - at] = 0;
    for (char *at = own, *end; (end = strchr(at, '\n')) != NULL; at = end + 1) {
        *end = 0;
        bool is_folder = end > at && end[-1] == '/';
        if (is_folder) end[-1] = 0;
        if (!ed_join(inside, sizeof inside, folder, "/", at)) continue;
        if (is_folder) {
            add_up(inside, u, depth + 1);
            continue;
        }
        int64_t bytes = plat_file_size(inside);
        const char *time = strchr(at, ' ');
        if (bytes < 0 || !time) continue;
        u->bytes += bytes;
        if (strcmp(at, newest) == 0 || (u->oldest[0] && strncmp(time, u->time, 20) >= 0)) continue;
        ed_copy(u->oldest, sizeof u->oldest, inside);
        ed_copy(u->time, 21, time);
        u->oldest_bytes = bytes;
    }
}

// For the whole project and, together with it, everything in the settings: what lies there belongs to projects with long paths,
// and nobody else would ever clean it up.
static void make_room(Editor *e) {
    char folder[ED_PATH], side[ED_PATH];
    if (e->history_used <= e->history_bytes || !ed_join(folder, sizeof folder, e->folder, ".qge/history", "")) return;
    if (!ed_join(side, sizeof side, e->settings_folder, "history", "")) return;
    for (;;) {
        Usage u = {0};
        add_up(folder, &u, 0);
        add_up(side, &u, 0);
        e->history_used = u.bytes;
        if (u.bytes <= e->history_bytes || !u.oldest[0] || !plat_delete(u.oldest)) return;
        e->history_used -= u.oldest_bytes;
    }
}

static bool new_version(Editor *e, const char *path, uint32_t hash, char out[ED_PATH], bool *known) {   // its name, in a folder that is there
    char folder[ED_PATH], newest[2][VERSION_BYTES], name[VERSION_NAME], time[20], tail[12];
    *known = false;
    if (!side_folder(e, path, folder) || !plat_make_folder(folder)) return false;
    uint32_t count = ed_versions(e, path, newest, 1);
    ed_text(tail, sizeof tail, " %08x", hash);
    if (count && hash && ed_ends_with(newest[0], tail)) {
        *known = true;
        return true;
    }
    plat_time_text(time);
    ed_text(name, sizeof name, "%06u %s%s", count ? number_of(newest[0]) + 1 : 1, time, tail);
    return ed_join(out, ED_PATH, folder, "/", name);
}

static void forget_oldest(Editor *e, const char *path, int64_t added) {
    char folder[ED_PATH], full[ED_PATH];
    uint32_t count = 0, newest = 0;
    e->history_used += added;
    if (!side_folder(e, path, folder) || plat_list_folder(folder, names, sizeof names) < 0) return;
    for (char *at = names, *end; (end = strchr(at, '\n')) != NULL; at = end + 1)
        if (end[-1] != '/' && number_of(at)) count++, newest = number_of(at) > newest ? number_of(at) : newest;
    if (count <= e->history_files) return;
    for (char *at = names, *end; (end = strchr(at, '\n')) != NULL; at = end + 1) {
        *end = 0;
        if (end[-1] != '/' && number_of(at) && number_of(at) + e->history_files <= newest && ed_join(full, sizeof full, folder, "/", at)) plat_delete(full);
    }
}

bool ed_keep_version(Editor *e, const char *path, const char *bytes, size_t n) {
    char full[ED_PATH];
    bool known;
    if (!new_version(e, path, (uint32_t)hash_bytes(HASH_START, bytes, n) | 1, full, &known)) return false;
    if (known) return true;                                // the newest one is the same
    if (!plat_write_file(full, bytes, n)) return false;
    forget_oldest(e, path, (int64_t)n);
    make_room(e);
    return true;
}

// The file of another program, however large, goes to the earlier versions in one step. Then its place is free.
bool ed_set_aside(Editor *e, const char *path) {
    char full[ED_PATH], to[ED_PATH];
    bool known;
    ed_full_path(e, path, full);
    int64_t bytes = plat_file_size(full);
    if (bytes < 0 || !new_version(e, path, 0, to, &known) || !plat_rename(full, to)) return false;
    forget_oldest(e, path, bytes);
    make_room(e);
    return true;
}

// ---- the door ----
// The only function that puts a text into a file of the project. It writes when the disk has exactly what the caller saw last:
// *seen is the hash of that, or NOT_SEEN for "there is no file". The old content goes to the earlier versions first.
Trouble ed_write(Editor *e, const char *path, uint64_t *seen, const char *text, size_t n, LineEnds ends, const char **why) {
    int64_t old;
    Trouble now = ed_disk(e, path, *seen, &old);
    *why = "";
    bool is_new = now == TROUBLE_GONE && *seen == NOT_SEEN;
    if (now != TROUBLE_NONE && !is_new) return now;
    size_t bytes = ed_as_file(e->buffer, is_new ? 0 : (size_t)old, text, n, ends, e->out);
    if (!is_new && bytes == (size_t)old && memcmp(e->buffer, e->out, bytes) == 0) return TROUBLE_NONE;
    if (!is_new && !ed_keep_version(e, path, e->buffer, (size_t)old)) {
        *why = "its last version could not be kept. Is the disk full?";
        return TROUBLE_LOCKED;
    }
    char full[ED_PATH];
    ed_full_path(e, path, full);
    if (!full[0] || !plat_write_file(full, e->out, bytes)) {
        *why = strlen(full) > 255 ? "its path is longer than Windows allows" : "it may be read only, or open in another program";
        return TROUBLE_LOCKED;
    }
    *seen = hash_bytes(HASH_START, e->out, bytes);
    return TROUBLE_NONE;
}

// The way out. Before a text leaves the editor, or another one takes its place, it is on the disk just as it is here, or it goes
// to the earlier versions. False: it could go nowhere, so it must stay.
bool ed_let_go(Editor *e, Tab *t) {
    int64_t bytes;
    Trouble now = ed_disk(e, t->path, t->disk, &bytes);
    if (now == TROUBLE_NONE || now == TROUBLE_CHANGED) {
        size_t n = ed_plain(e->buffer, (size_t)bytes);
        if (n == t->doc.length && memcmp(e->buffer, t->doc.text, n) == 0) return true;
    }
    if (!t->doc.length) return true;
    return ed_keep_version(e, t->path, e->out, ed_as_file("", 0, t->doc.text, t->doc.length, t->ends, e->out));
}

// ---- drafts: what was typed and not saved survives a crash ----
// settings/drafts/<random>.txt: the project's folder, the path in it, and the text. One belongs to the tab that writes it. One that
// belongs to no tab is from a run that ended without saving; it stays until the person decides, or until its text is in the file.
static bool draft_file(const Editor *e, const char *name, char out[ED_PATH]) {
    char folder[ED_PATH];
    return ed_join(folder, sizeof folder, e->settings_folder, "drafts/", "") && ed_join(out, ED_PATH, folder, name, ".txt");
}

// Two editors may have the same project open. Whoever writes a draft holds the lock beside it, <random>.lock, and the system takes it back
// from a program that dies. So a draft that can be locked is from a run that ended. *free: nobody has it, also where locks do not work.
static void *hold_draft(const Editor *e, const char *name, bool *free) {
    char folder[ED_PATH], path[ED_PATH], who[64];
    *free = true;
    if (!ed_join(folder, sizeof folder, e->settings_folder, "drafts/", "") || !ed_join(path, sizeof path, folder, name, ".lock")) return NULL;
    void *lock = plat_lock(path, "the editor of QGE", 0, who, sizeof who);
    *free = lock || !who[0];
    return lock;
}
static void forget_lock(const Editor *e, const char *name) {
    char folder[ED_PATH], path[ED_PATH];
    if (ed_join(folder, sizeof folder, e->settings_folder, "drafts/", "") && ed_join(path, sizeof path, folder, name, ".lock") && plat_file_size(path) >= 0) plat_delete(path);
}
static bool is_left_behind(const Editor *e, const char *name) {
    bool free;
    void *lock = hold_draft(e, name, &free);
    plat_unlock(lock);
    if (free) forget_lock(e, name);
    return free;
}
void ed_leave_draft(Tab *t) { plat_unlock(t->draft_lock), t->draft_lock = NULL; }

static void look_after_draft(Editor *e) {                  // is the one that is being written done?
    if (e->draft_request < 0) return;
    FileResult r = plat_file_poll(e->draft_request);
    if (r.state == FILE_PENDING) return;
    e->draft_request = -1;
    for (int i = 0; i < e->tab_count; i++) {
        Tab *t = &e->tabs[i];
        if (strcmp(t->draft, e->draft_name) != 0) continue;
        if (r.state == FILE_DONE) t->kept = e->draft_version;
        t->keeping = 0;
    }
    if (r.state != FILE_DONE && !e->said_no_draft) {
        e->said_no_draft = true;
        ed_say(e, SAY_BAD, "What you type cannot be kept for the case of a crash: nothing can be written into %s", e->settings_folder);
    }
}
void ed_wait_for_draft(Editor *e) {
    for (look_after_draft(e); e->draft_request >= 0; look_after_draft(e)) plat_sleep_ns(1000000);
}

static size_t draft_text(Editor *e, const char *path, const char *text, size_t n) {                  // into e->draft
    int head = snprintf(e->draft, ED_PATH + PATH_IN + 8, "%s\n%s\n", e->folder, path);
    memcpy(e->draft + head, text, n);
    return (size_t)head + n;
}

static bool name_draft(Editor *e, Tab *t, char path[ED_PATH]) {
    if (!t->draft[0]) {
        uint64_t random = plat_random_seed();              // two editors never choose the same name
        ed_text(t->draft, sizeof t->draft, "%08x%08x", (uint32_t)(random >> 32), (uint32_t)random);
        ed_join(path, ED_PATH, e->settings_folder, "drafts", "");
        plat_make_folder(path);
        t->draft_lock = hold_draft(e, t->draft, &(bool){false});
    }
    return draft_file(e, t->draft, path);
}
static void start_draft(Editor *e, Tab *t, const char *text, size_t bytes, uint32_t version) {
    char path[ED_PATH];
    if (!name_draft(e, t, path)) return;
    e->draft_request = plat_file_write(path, e->draft, draft_text(e, t->path, text, bytes));
    if (e->draft_request < 0) return;
    ed_copy(e->draft_name, sizeof e->draft_name, t->draft);
    e->draft_version = t->keeping = version;
}

int ed_keep_all(Editor *e) {
    char path[ED_PATH];
    int homeless = 0;
    ed_settle(e);                                          // what is being typed on a paper or moved in a scene
    ed_wait_for_draft(e);
    for (int i = 0; i < e->tab_count; i++) {
        Tab *t = &e->tabs[i];
        if (!ed_tab_changed(t) || (t->draft[0] && t->kept == t->doc.version)) continue;
        if (name_draft(e, t, path) && plat_write_file(path, e->draft, draft_text(e, t->path, t->doc.text, t->doc.length))) t->kept = t->doc.version;
        else homeless++;
    }
    return homeless;
}

void ed_drop_draft(Editor *e, Tab *t) {                    // its own one; its text is somewhere else now
    char path[ED_PATH];
    if (!t->draft[0]) return;
    ed_wait_for_draft(e);                                  // or it would come back
    if (draft_file(e, t->draft, path) && plat_file_size(path) >= 0) plat_delete(path);
    ed_leave_draft(t);
    forget_lock(e, t->draft);
    t->draft[0] = 0;
    t->kept = t->keeping = 0;
    t->keep_in = 0;
}

void ed_drafts_frame(Editor *e) {
    look_after_draft(e);
    for (int i = 0; i < e->tab_count; i++) {
        Tab *t = &e->tabs[i];
        PaperView *v = &e->paper;
        if (t == ed_tab(e) && t->paper && v->ahead && v->typing && strcmp(v->path, t->path) == 0) {                   // what is typed on a paper is not yet in the text of its tab
            if (v->typed_kept == v->typed.version) continue;
            if (t->keep_in <= 0) t->keep_in = KEEP_AFTER;
            t->keep_in -= e->seconds;
            if (t->keep_in > 0) continue;
            if (e->draft_request >= 0) t->keep_in = 0.01f;
            else start_draft(e, t, v->texts[0], v->bytes, 0), v->typed_kept = v->typed.version, t->keep_in = 0;       // version 0: when the typing ends there is another one
            continue;
        }
        if (!ed_tab_changed(t)) {
            if (t->draft[0]) ed_drop_draft(e, t);
            t->keep_in = 0;
        } else if (t->kept != t->doc.version && t->keeping != t->doc.version) {
            if (t->keep_in <= 0) t->keep_in = t->trouble && !t->draft[0] ? 0.01f : KEEP_AFTER;       // its file is gone or another one: this may be the only place where the text still is
            t->keep_in -= e->seconds;
            if (t->keep_in > 0) continue;
            if (e->draft_request >= 0) t->keep_in = 0.01f;                        // the one before it is not finished: at once afterwards
            else start_draft(e, t, t->doc.text, t->doc.length, t->doc.version), t->keep_in = 0;
        }
    }
}

// Reads one draft into e->buffer. Its text starts at *text.
static int64_t read_draft(Editor *e, const char *name, char folder[ED_PATH], char path[PATH_IN], char **text) {
    char file[ED_PATH];
    int64_t bytes = draft_file(e, name, file) ? plat_read_file(file, e->buffer, FILE_BUFFER - 1) : -1;
    if (bytes < 0) return -1;
    e->buffer[bytes] = 0;
    char *first = memchr(e->buffer, '\n', (size_t)bytes), *second = first ? memchr(first + 1, '\n', (size_t)(e->buffer + bytes - first - 1)) : NULL;
    if (!second || first - e->buffer >= ED_PATH || second - first > PATH_IN) return -1;
    memcpy(folder, e->buffer, (size_t)(first - e->buffer));
    folder[first - e->buffer] = 0;
    memcpy(path, first + 1, (size_t)(second - first - 1));
    path[second - first - 1] = 0;
    *text = second + 1;
    return e->buffer + bytes - *text;
}

Draft *ed_draft_of(Editor *e, const char *path) {
    for (uint32_t i = 0; i < e->draft_count; i++)
        if (strcmp(e->drafts[i].path, path) == 0) return &e->drafts[i];
    return NULL;
}

static void draft_decided(Editor *e, Draft *d, bool delete_it) {
    char file[ED_PATH];
    if (delete_it && draft_file(e, d->name, file)) plat_delete(file);
    memmove(d, d + 1, (size_t)(&e->drafts[--e->draft_count] - d) * sizeof *d);
}

// A draft whose text is in the file is no news. For one path, or for all of them.
void ed_check_drafts(Editor *e, const char *path) {
    char folder[ED_PATH], own[PATH_IN], *text;
    for (uint32_t i = e->draft_count; i-- > 0;) {
        if (path && strcmp(e->drafts[i].path, path) != 0) continue;
        int64_t n = read_draft(e, e->drafts[i].name, folder, own, &text), bytes;
        if (n < 0 || n > ed_text_cap(own)) continue;
        memcpy(e->out, text, (size_t)n);
        Trouble now = ed_disk(e, own, NOT_SEEN, &bytes);
        if (now == TROUBLE_CHANGED && ed_plain(e->buffer, (size_t)bytes) == (size_t)n && memcmp(e->buffer, e->out, (size_t)n) == 0) draft_decided(e, &e->drafts[i], true);
    }
}

void ed_find_drafts(Editor *e) {                           // all of this project, also of files that are not open
    char where[ED_PATH], folder[ED_PATH], path[PATH_IN], *text;
    e->draft_count = 0;
    if (!ed_join(where, sizeof where, e->settings_folder, "drafts", "") || plat_list_folder(where, names, sizeof names) <= 0) return;
    for (char *at = names, *end; (end = strchr(at, '\n')) != NULL && e->draft_count < MAX_DRAFTS; at = end + 1) {
        *end = 0;
        if (!ed_ends_with(at, ".txt") || end - at - 4 >= DRAFT_NAME) continue;
        end[-4] = 0;
        if (read_draft(e, at, folder, path, &text) < 0 || !plat_same_path(folder, e->folder) || !is_left_behind(e, at)) continue;
        Draft *d = &e->drafts[e->draft_count++];
        ed_copy(d->name, sizeof d->name, at);
        ed_copy(d->path, sizeof d->path, path);
    }
    ed_check_drafts(e, NULL);
}

bool ed_take_draft(Editor *e, Tab *t) {                    // yes: its text comes into the tab, as one step
    Draft *d = ed_draft_of(e, t->path);
    char folder[ED_PATH], path[PATH_IN], *text;
    int64_t n = d ? read_draft(e, d->name, folder, path, &text) : -1;
    if (n < 0 || n > ed_text_cap(path)) return false;
    bool free;
    void *lock = hold_draft(e, d->name, &free);
    if (!free) {                                           // another editor was quicker
        draft_decided(e, d, false);
        return false;
    }
    memcpy(e->draft, text, (size_t)n);                     // ed_put_text uses the buffer
    ed_wait_for_draft(e);
    if (!ed_put_text(e, t, e->draft, (uint32_t)n)) {
        plat_unlock(lock);
        return false;
    }
    ed_drop_draft(e, t);                                   // what was here is with the earlier versions
    ed_copy(t->draft, sizeof t->draft, d->name);           // and now that draft belongs to this tab
    t->draft_lock = lock;
    t->kept = t->doc.version;
    draft_decided(e, d, false);
    return true;
}

bool ed_forget_draft(Editor *e, const char *path) {        // no: then it is an earlier version, in case the no was a mistake
    Draft *d = ed_draft_of(e, path);
    char folder[ED_PATH], own[PATH_IN], *text;
    int64_t n = d ? read_draft(e, d->name, folder, own, &text) : -1;
    if (n < 0 || !ed_keep_version(e, path, text, (size_t)n)) return false;
    draft_decided(e, d, is_left_behind(e, d->name));       // or another editor has taken it since
    return true;
}

// ---- moving and deleting ----
void ed_moved_beside(Editor *e, const char *from, const char *to) {               // versions and drafts go with their file
    char a[ED_PATH], b[ED_PATH], parent[ED_PATH], folder[ED_PATH], path[PATH_IN], *text;
    size_t n = strlen(from);
    if (side_folder(e, from, a) && side_folder(e, to, b) && plat_is_folder(a) && (!plat_is_folder(b) || plat_same_path(a, b))) {
        ed_copy(parent, sizeof parent, b);
        *strrchr(parent, '/') = 0;
        plat_make_folder(parent);
        plat_rename(a, b);
    }
    for (uint32_t i = 0; i < e->draft_count; i++) {
        Draft *d = &e->drafts[i];
        if (strncmp(d->path, from, n) != 0 || (d->path[n] && d->path[n] != '/')) continue;
        char moved[PATH_IN], file[ED_PATH];
        int64_t bytes = ed_join(moved, sizeof moved, to, d->path + n, "") ? read_draft(e, d->name, folder, path, &text) : -1;
        if (bytes < 0 || bytes > ed_text_cap(path) || !draft_file(e, d->name, file)) continue;
        ed_wait_for_draft(e);
        if (plat_write_file(file, e->draft, draft_text(e, moved, text, (size_t)bytes))) ed_copy(d->path, sizeof d->path, moved);
    }
}

bool ed_trash(Editor *e, const char *path) {               // a file, or a folder with everything in it. A link goes as a link
    char full[ED_PATH], folder[ED_PATH], name[PATH_IN + 48], time[20], to[ED_PATH];
    ed_full_path(e, path, full);
    if (plat_has_recycle_bin()) return plat_remove(full);
    if (!ed_join(folder, sizeof folder, e->folder, ".qge/trash", "") || !plat_make_folder(folder)) return false;
    plat_time_text(time);
    for (int i = 1; i < 1000; i++) {
        ed_text(name, sizeof name, "%s %d %s", time, i, ed_file_name(path));
        if (!ed_join(to, sizeof to, folder, "/", name)) return false;
        if (plat_file_size(to) < 0 && !plat_is_folder(to)) return plat_rename(full, to);
    }
    return false;
}
