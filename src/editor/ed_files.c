// The project folder: the tree of files, creating, renaming and deleting, new projects, and what changed on disk.
#include "agent/agent.h"
#include "session/app.h"
#include "editor/ed.h"
#include <assert.h>
#include <math.h>
#include <stdio.h>
#include <string.h>

// ---- paths ----
bool ed_join(char *dst, size_t cap, const char *a, const char *b, const char *c) {
    const size_t x = strlen(a), y = strlen(b), z = strlen(c);
    assert(b != dst && c != dst && "only the first part may be the target itself");      // snprintf allows not even that, and Linux means it
    if (x + y + z >= cap) {
        dst[0] = 0;
        return false;
    }
    memmove(dst, a, x);
    memcpy(dst + x, b, y);
    memcpy(dst + x + y, c, z + 1);
    return true;
}
void ed_full_path(const Editor *e, const char *path, char out[ED_PATH]) {
    if (!ed_join(out, ED_PATH, e->folder, path, "")) out[0] = 0;
}
const char *ed_file_name(const char *path) {
    const char *slash = strrchr(path, '/');
    return slash ? slash + 1 : path;
}
bool ed_ends_with(const char *text, const char *end) {
    size_t n = strlen(text), m = strlen(end);
    return n >= m && strcmp(text + n - m, end) == 0;
}
static const char BAD_NAME[] = "A name cannot be empty, start with a dot, or have any of < > : \" / \\ | ? * in it";
static bool good_name(const char *name) {                  // on every system, not only on this one
    if (!name[0] || name[0] == '.' || name[0] == ' ') return false;
    for (const char *c = name; *c; c++)
        if ((uint8_t)*c < 32 || strchr("<>:\"/\\|?*", *c)) return false;
    size_t n = strlen(name);
    return name[n - 1] != '.' && name[n - 1] != ' ';
}
static const char TAKEN_NAME[] = "Windows keeps names like con, aux and com1 for itself. Take another one";
static bool taken_name(const char *name) {                 // con.lua may be a device there, and what is written into it is gone
    char other[PATH_IN + 16];
    if (strlen(name) + 8 > sizeof other) return false;
    app_file_name(name, other, sizeof other);
    return other[0] == '_' && name[0] != '_';
}

int64_t ed_read(Editor *e, const char *path) {
    char full[ED_PATH];
    ed_full_path(e, path, full);
    int64_t n = full[0] ? plat_read_file(full, e->buffer, FILE_BUFFER - 1) : -1;
    if (n >= 0) e->buffer[n] = 0;
    return n;
}

// ---- the tree ----
static bool is_open(const Editor *e, const char *path) {
    uint32_t h = hash_name(path);
    for (uint32_t i = 0; i < e->open_folder_count; i++)
        if (e->open_folders[i] == h) return true;
    return false;
}
static void toggle(Editor *e, const char *path) {
    uint32_t h = hash_name(path);
    for (uint32_t i = 0; i < e->open_folder_count; i++) {
        if (e->open_folders[i] != h) continue;
        e->open_folders[i] = e->open_folders[--e->open_folder_count];
        return;
    }
    if (e->open_folder_count < MAX_FOLDERS) e->open_folders[e->open_folder_count++] = h;
}

static uint32_t read_folder(Editor *e, Entry *out, uint32_t count, const char *path, uint8_t depth, size_t used, bool all) {
    char full[ED_PATH];
    if (depth > 12) return count;
    ed_full_path(e, path, full);
    char *names = e->listing + used;
    int64_t bytes = full[0] ? plat_list_folder(full, names, LISTING - used) : -1;
    if (bytes < 0) return count;
    for (char *at = names, *end; (end = strchr(at, '\n')) != NULL; at = end + 1) {
        *end = 0;
        bool folder = end > at && end[-1] == '/';
        if (folder) end[-1] = 0;
        if (at[0] == '.' || ed_ends_with(at, ".tmp") || strcmp(at, "Thumbs.db") == 0 || strcmp(at, "desktop.ini") == 0) continue;
        if (count == MAX_ENTRIES) return count;
        Entry *f = &out[count];
        if (!ed_join(f->path, sizeof f->path, path, path[0] ? "/" : "", at)) continue;
        count++;
        f->depth = depth;
        f->folder = folder;
        f->open = folder && (all || is_open(e, f->path));
        if (f->open) count = read_folder(e, out, count, f->path, (uint8_t)(depth + 1), used + (size_t)bytes + 1, all);
    }
    return count;
}

void ed_look_at_folder(Editor *e) {
    e->look_in = 1;
    e->entry_count = e->has_project ? read_folder(e, e->entries, 0, "", 0, 0, false) : 0;
}
void ed_all_files(Editor *e) { e->all_count = e->has_project ? read_folder(e, e->all, 0, "", 0, 0, true) : 0; }

// ---- what changed on disk ----
// One number for the names and the content of all scripts and documents. False: one of them cannot be read right now, because another
// program is just writing it. Then nobody should believe that it is gone.
static bool look_at_scripts(Editor *e, uint64_t *seen) {
    uint64_t h = HASH_START;
    if (!app_list_game(e->folder, e->listing, LISTING)) return false;
    h = hash_bytes(h, e->listing, strlen(e->listing));
    for (char *at = e->listing, *end; (end = strchr(at, '\n')) != NULL; at = end + 1) {
        *end = 0;
        int64_t bytes = ed_read(e, at);
        if (bytes < 0) return false;
        h = hash_bytes(h, e->buffer, (size_t)bytes);
    }
    *seen = h;
    return true;
}

uint32_t ed_scripts(Editor *e, ScriptFile out[SCRIPT_MAX_FILES], uint64_t *hash, const char **why) {
    static char text[ED_PATH + 64];
    size_t used = 0;
    uint32_t count = 0;
    *hash = HASH_START;
    *why = "cannot read the project's folder";
    if (!app_list_game(e->folder, e->listing, LISTING)) return 0;
    *why = "there are no .lua files in the project's folder";
    if (!strstr(e->listing, ".lua\n")) return 0;
    for (char *at = e->listing, *end; (end = strchr(at, '\n')) != NULL; at = end + 1) {
        *end = 0;
        char full[ED_PATH];
        if (count == SCRIPT_MAX_FILES || used + SCRIPT_BYTES_MAX > FILE_BUFFER - LISTING) {               // the names have to fit, too: see cut_future
            *why = count == SCRIPT_MAX_FILES ? "too many files in the project's folder: 128 .lua files and 128 documents are the limit" : "the scripts and documents of this project are too large together";
            return 0;
        }
        ed_full_path(e, at, full);
        int64_t n = full[0] ? plat_read_file(full, e->buffer + used, SCRIPT_BYTES_MAX) : -1;      // the limit of qge run, so that both play the same
        if (n < 0) {
            ed_text(text, sizeof text, "%s: cannot read this file, or it is larger than 64 KiB", at);
            *why = text;
            return 0;
        }
        out[count++] = (ScriptFile){at, e->buffer + used, (size_t)n};
        *hash = hash_bytes(hash_bytes(*hash, at, strlen(at) + 1), e->buffer + used, (size_t)n);
        used += (size_t)n;
    }
    return count;
}

static void check_all(Editor *e) {
    ScriptFile files[SCRIPT_MAX_FILES];
    uint64_t hash;
    const char *why;
    uint32_t count = ed_scripts(e, files, &hash, &why);
    ed_no_problems(e, FROM_CHECK, NULL);
    for (int i = 0; i < e->tab_count; i++)
        if (e->tabs[i].scene) ed_check(e, e->tabs[i].path, e->tabs[i].doc.text, e->tabs[i].doc.length);
    for (int i = 0; i < e->tab_count; i++)                 // a script with changes that are not saved is checked even if its folder is gone
        if (!count && ed_ends_with(e->tabs[i].path, ".lua")) ed_check(e, e->tabs[i].path, e->tabs[i].doc.text, e->tabs[i].doc.length);
    for (uint32_t i = 0; i < count; i++) {
        if (ed_ends_with(files[i].name, ".lua") && strlen(files[i].name) > SCRIPT_NAME_MAX) {
            Problem p = {.from = FROM_CHECK};
            ed_copy(p.path, sizeof p.path, files[i].name);
            ed_copy(p.text, sizeof p.text, "The name of a script has at most 63 letters, so the game cannot load this one. Rename it");
            ed_add_problem(e, &p);
            continue;
        }
        const Tab *open = NULL;                            // what is being written here counts more than the file
        for (int t = 0; t < e->tab_count; t++)
            if (strcmp(e->tabs[t].path, files[i].name) == 0) open = &e->tabs[t];
        if (open) ed_check(e, open->path, open->doc.text, open->doc.length);
        else ed_check(e, files[i].name, files[i].text, files[i].len);
    }
    if (!count) ed_problem(e, FROM_CHECK, why);
}

void ed_scripts_changed(Editor *e) {
    look_at_scripts(e, &e->scripts_seen);
    check_all(e);
    ed_play_scripts(e);
    ed_scene_scripts(e);
}

void ed_files_frame(Editor *e) {
    if (!e->has_project || (e->look_in -= e->seconds) > 0) return;
    uint64_t seen;
    ed_look_at_folder(e);
    ed_files_changed(e);
    if (!look_at_scripts(e, &seen)) e->look_in = 0.1f;     // again in a moment
    else if (seen != e->scripts_seen) ed_scripts_changed(e);
    ed_play_scenes(e);
}

// ---- the dock ----
void ed_look_of(const Entry *f, const char **icon, uint32_t *color) {
    *color = UI_DIM;
    if (f->folder) *icon = f->open ? ICON_FOLDER_OPEN : ICON_FOLDER, *color = UI_ACCENT;
    else if (ed_ends_with(f->path, ".lua")) *icon = ICON_FILE_CODE, *color = UI_BLUE;
    else if (ed_ends_with(f->path, ".scene")) *icon = ICON_CLAPPERBOARD, *color = UI_GREEN;
    else if (ed_is_paper(f->path)) *icon = ICON_STAMP, *color = UI_RGB(0xD98C6B);
    else if (ed_ends_with(f->path, ".png") || ed_ends_with(f->path, ".jpg")) *icon = ICON_IMAGE;
    else if (ed_ends_with(f->path, ".glb")) *icon = ICON_BOX;
    else if (ed_ends_with(f->path, ".wav") || ed_ends_with(f->path, ".ogg")) *icon = ICON_MUSIC;
    else if (ed_ends_with(f->path, ".qge")) *icon = ICON_SETTINGS;
    else *icon = ICON_FILE_TEXT;
}

static bool is_text(const char *path) {
    static const char *const ENDS[] = {".lua", ".txt", ".md", ".qge", ".scene", ".doc", ".json", ".csv"};
    for (size_t i = 0; i < sizeof ENDS / sizeof *ENDS; i++)
        if (ed_ends_with(path, ENDS[i])) return true;
    return false;
}

static void folder_of(const Entry *f, char out[PATH_IN]) {
    ed_copy(out, PATH_IN, f->path);
    if (f->folder) return;
    char *slash = strrchr(out, '/');
    if (slash) *slash = 0;
    else out[0] = 0;
}

void ed_files_dock(Editor *e, Rect r) {
    Rect inside = ed_panel(r, "FILES"), tools = {r.x + r.w - 112, r.y + 3, 108, 26};
    if (ui_icon_button(ui_cut_right(&tools, 26), ICON_FOLDER_PLUS, "New folder", false)) ed_ask_create(e, "", 1);
    if (ui_icon_button(ui_cut_right(&tools, 26), ICON_STAMP, "New document", false)) ed_do(e, DO_NEW_PAPER);
    if (ui_icon_button(ui_cut_right(&tools, 26), ICON_CLAPPERBOARD, "New scene", false)) ed_do(e, DO_NEW_SCENE);
    if (ui_icon_button(ui_cut_right(&tools, 26), ICON_FILE_PLUS, "New script (Ctrl+N)", false)) ed_ask_create(e, "", 0);
    ui_push("files", 5);
    const float row_h = 24;
    Rect rows = ui_scroll(inside, "files", (float)e->entry_count * row_h + 40), seen = ui_visible();
    Entry menu_for = {0};
    bool changed = false, on_row = false, folders = false;
    for (uint32_t i = 0; i < e->entry_count; i++) folders |= e->entries[i].folder;
    for (uint32_t i = 0; i < e->entry_count && !changed; i++) {
        Entry *f = &e->entries[i];
        Rect line = {rows.x + 4, rows.y + (float)i * row_h, rows.w - 8, row_h};
        if (line.y + row_h < seen.y || line.y > seen.y + seen.h) continue;
        const char *icon;
        uint32_t color;
        ed_look_of(f, &icon, &color);
        bool chosen = strcmp(e->chosen_file, f->path) == 0;
        if (chosen && e->screen == SCREEN_GAME) ui_fill(line, UI_RAISED, 4), chosen = false;                // brass only where the file is what one works on
        UiRow row = ui_row(line, f->path, (float)f->depth * 16, icon, color, ed_file_name(f->path), chosen, f->folder ? f->open : folders ? -1 : -2);
        if (row.clicked || row.right) ed_copy(e->chosen_file, sizeof e->chosen_file, f->path);
        if (row.toggled || (row.clicked && f->folder)) toggle(e, f->path), changed = true;
        const bool for_room = e->screen == SCREEN_SCENE && ed_ends_with(f->path, ".lua");        // it may be on its way into the room, which must not go away then
        if (!f->folder && is_text(f->path) && (for_room ? row.let_go : row.clicked)) ed_visit(e, f->path);
        if (row.dragged && !f->folder) ui_drag(DRAG_FILE, f->path, icon);
        if (row.right) on_row = true, ui_open("file menu", ui_mouse_x(), ui_mouse_y());
    }
    ui_scroll_end();
    if (changed) ed_look_at_folder(e);
    const bool gone = !e->entry_count && e->tab_count && e->tabs[0].trouble == TROUBLE_NO_FOLDER;                 // the look at the open files has found out
    if (!e->entry_count) ui_paragraph(ui_inset(inside, 12), gone ? "This folder is not there any more. The bar over the code can find it again." : "This folder is empty. Right click here to make a script.", UI_FAINT);
    if (ui_mouse(ui_id("files empty"), inside).right && !on_row) {
        e->chosen_file[0] = 0;
        ui_open("file menu", ui_mouse_x(), ui_mouse_y());
    }
    for (uint32_t i = 0; i < e->entry_count; i++)
        if (strcmp(e->entries[i].path, e->chosen_file) == 0) menu_for = e->entries[i];
    Rect menu;
    if (ui_popup("file menu", 220, 9 * UI_ROW + 28, &menu)) {
        char folder[PATH_IN];
        bool one = menu_for.path[0] != 0;
        folder_of(&menu_for, folder);
        if (ui_item(&menu, ICON_FILE_PLUS, "New script...", "Ctrl+N", true)) ed_ask_create(e, "", 0);
        if (ui_item(&menu, ICON_CLAPPERBOARD, "New scene...", "", true)) ed_do(e, DO_NEW_SCENE);
        if (ui_item(&menu, ICON_STAMP, "New document...", "", true)) ed_do(e, DO_NEW_PAPER);
        if (ui_item(&menu, ICON_FOLDER_PLUS, "New folder...", "", true)) ed_ask_create(e, folder, 1);
        ui_item_line(&menu);
        if (ui_item(&menu, ICON_PENCIL, "Rename...", "", one)) ed_ask_rename(e, menu_for.path);
        if (ui_item(&menu, ICON_TRASH_2, "Delete...", "", one)) ed_ask_delete(e, menu_for.path);
        if (ui_item(&menu, ICON_HISTORY, "Earlier versions...", "", one && !menu_for.folder)) ed_ask_history(e, menu_for.path);
        ui_item_line(&menu);
        if (ui_item(&menu, ICON_REFRESH_CW, "Look again", "", true)) ed_look_at_folder(e);
        if (ui_item(&menu, ICON_EXTERNAL_LINK, "Show in system", "", true)) {
            char full[ED_PATH];
            ed_full_path(e, folder, full);
            plat_show_in_folder(full);
        }
        ui_popup_end();
    }
    ui_pop();
}

// ---- creating, renaming, deleting ----
static void ask(Editor *e, int what, const char *path, const char *name) {
    ui_unfocus();
    e->ask = what;
    e->ask_focus = true;
    e->ask_error[0] = 0;
    ed_copy(e->ask_path, sizeof e->ask_path, path);
    ed_copy(e->ask_name, sizeof e->ask_name, name);
}
void ed_ask_create(Editor *e, const char *folder, uint32_t kind) {
    ask(e, ASK_CREATE, folder, "");
    e->ask_kind = kind;
}
void ed_ask_rename(Editor *e, const char *path) { ask(e, ASK_RENAME, path, ed_file_name(path)); }
void ed_ask_delete(Editor *e, const char *path) { ask(e, ASK_DELETE, path, ""); }

static bool refuse(Editor *e, const char *why) {
    ed_copy(e->ask_error, sizeof e->ask_error, why);
    return false;
}

static bool good_script_name(const char *name) { return !ed_ends_with(name, ".lua") || strlen(name) <= SCRIPT_NAME_MAX; }
static const char LONG_SCRIPT[] = "The name of a script has at most 63 letters, with .lua";

bool ed_create(Editor *e) {
    char path[PATH_IN], full[ED_PATH];
    if (!good_name(e->ask_name)) return refuse(e, BAD_NAME);
    if (taken_name(e->ask_name)) return refuse(e, TAKEN_NAME);
    const bool script = e->ask_kind == 0, scene = e->ask_kind == 2, paper = e->ask_kind == 3;
    const char *ending = script && !ed_ends_with(e->ask_name, ".lua") ? ".lua" : scene && !ed_is_scene(e->ask_name) ? ".scene" : paper && !ed_ends_with(e->ask_name, ".doc") ? ".doc" : "";
    char name[PATH_IN + 8];
    ed_text(name, sizeof name, "%s%s", e->ask_name, ending);
    if (script && !good_script_name(name)) return refuse(e, LONG_SCRIPT);
    if (!ed_join(path, sizeof path, e->ask_path, e->ask_path[0] ? "/" : "", name)) return refuse(e, "The name is too long");
    if (paper && !ed_is_paper(path)) return refuse(e, "The name of a document has at most 63 letters");
    ed_full_path(e, path, full);
    if (!script && !scene && !paper) {
        if (plat_is_folder(full)) return refuse(e, "There is already a folder with this name");
        if (!plat_make_folder(full)) return refuse(e, "The folder could not be made. Is the name too long, or the disk write protected?");
        if (e->ask_path[0] && !is_open(e, e->ask_path)) toggle(e, e->ask_path);
    } else {
        const char *text = script ? "local M = {}\n\n\nreturn M\n" : scene ? ed_side(e) ? ed_side_scene(e) : "qge scene 2\n\n[scene]\n" : "qge document 1\n\n[paper]\nsize = 620 800\n";
        uint64_t seen = NOT_SEEN;
        const char *why;
        char folder[ED_PATH];
        ed_full_path(e, e->ask_path, folder);
        if (!script && plat_is_folder(e->folder)) plat_make_folder(folder);       // most games have none until now
        Trouble now = ed_write(e, path, &seen, text, strlen(text), (LineEnds){0}, &why);
        if (now == TROUBLE_CHANGED || now == TROUBLE_LARGE || (now == TROUBLE_LOCKED && !*why)) return refuse(e, "There is already a file with this name");
        if (now) return refuse(e, *why ? why : "The project's folder is not there any more");
        if (script) ed_open_file(e, path, 2), ed_screen(e, SCREEN_CODE), ed_scripts_changed(e);
        else ed_visit(e, path), ed_scripts_changed(e);
    }
    ed_copy(e->chosen_file, sizeof e->chosen_file, path);
    ed_look_at_folder(e);
    return true;
}

bool ed_rename(Editor *e) {
    char to[PATH_IN], from[PATH_IN], from_full[ED_PATH], to_full[ED_PATH];
    if (!good_name(e->ask_name)) return refuse(e, BAD_NAME);
    if (taken_name(e->ask_name)) return refuse(e, TAKEN_NAME);
    if (!good_script_name(e->ask_name)) return refuse(e, LONG_SCRIPT);
    ed_copy(from, sizeof from, e->ask_path);
    ed_copy(to, sizeof to, from);
    char *name = strrchr(to, '/');
    name = name ? name + 1 : to;
    *name = 0;
    if (strlen(to) + strlen(e->ask_name) >= sizeof to) return refuse(e, "The name is too long");
    memcpy(name, e->ask_name, strlen(e->ask_name) + 1);
    if (strcmp(to, from) == 0) return true;
    ed_full_path(e, from, from_full);
    ed_full_path(e, to, to_full);
    if (!plat_same_path(from, to) && (plat_file_size(to_full) >= 0 || plat_is_folder(to_full))) return refuse(e, "There is already something with this name");
    if (!plat_rename(from_full, to_full)) return refuse(e, "It cannot be renamed now. Does another program use it?");
    ed_file_moved(e, from, to);
    ed_scripts_changed(e);
    ed_copy(e->chosen_file, sizeof e->chosen_file, to);
    ed_look_at_folder(e);
    return true;
}

bool ed_delete(Editor *e) {
    char path[PATH_IN];
    if (!e->ask_path[0]) return refuse(e, "Nothing is chosen");       // never the project itself
    ed_copy(path, sizeof path, e->ask_path);
    size_t n = strlen(path);
    for (int i = 0; i < e->tab_count; i++) {               // what goes away is what is on the screen, not an older text
        Tab *t = &e->tabs[i];
        if (strncmp(t->path, path, n) != 0 || (t->path[n] && t->path[n] != '/') || !ed_tab_changed(t) || t->trouble == TROUBLE_GONE) continue;
        if (!ed_save_tab(e, t)) return refuse(e, "Not deleted: this file has changes that could not be saved. Decide about them first");
    }
    if (!ed_trash(e, path)) return refuse(e, "It cannot be deleted now. Does another program use it?");
    ed_file_moved(e, path, NULL);
    ed_scripts_changed(e);
    ed_say(e, SAY_NOTE, plat_has_recycle_bin() ? "%s is in the recycle bin" : "%s is in the folder .qge/trash of the project", path);
    e->chosen_file[0] = 0;
    ed_look_at_folder(e);
    return true;
}

// ---- earlier versions ----
static void show_version(Editor *e) {
    int64_t bytes = e->version_at < e->version_count ? ed_read_version(e, e->ask_path, e->versions[e->version_at]) : -1;
    size_t n = bytes > 0 ? ed_plain(e->buffer, (size_t)bytes) : 0;
    bool text = bytes >= 0 && n <= ed_text_cap(e->ask_path) && !memchr(e->buffer, 0, n);
    static const char NO[] = "This version is too large to be shown here. It is in .qge/history.";
    doc_set(&e->preview, text ? e->buffer : NO, text ? (uint32_t)n : sizeof NO - 1);
    e->ask_kind = text;
}

void ed_ask_history(Editor *e, const char *path) {
    ask(e, ASK_HISTORY, path, "");
    e->version_count = ed_versions(e, path, e->versions, SHOWN_VERSIONS);
    e->version_at = 0;
    if (e->version_count) show_version(e);
}

void ed_history_dialog(Editor *e) {
    enum { ROW = 24 };
    Rect r;
    if (!ui_dialog("Earlier versions", fminf(e->ui.w - 40, 900), fminf(e->ui.h - 40, 600), &r)) return;
    Rect buttons = ui_cut_bottom(&r, 30);
    ui_cut_bottom(&r, 12);
    if (!e->version_count) ed_empty(r, ICON_HISTORY, "None yet", "Every time this file is written over, its last version is kept here. The newest 20 stay.", 0);
    else {
        uint32_t before = e->version_at;
        if (ui_key(UK_DOWN, 0) && e->version_at + 1 < e->version_count) e->version_at++;
        if (ui_key(UK_UP, 0) && e->version_at) e->version_at--;
        Rect list = ui_cut_left(&r, 172), rows = ui_scroll(list, "versions", (float)(e->version_count * ROW));
        for (uint32_t i = 0; i < e->version_count; i++) {
            char time[24];
            const char *at = strchr(e->versions[i], ' ');
            ed_copy(time, 20, at ? at + 1 : "");
            for (char *c = time; *c; c++) *c = *c == '.' ? ':' : *c;
            ui_push_number(i);
            if (ui_row(ui_cut_top(&rows, ROW), e->versions[i], 0, NULL, 0, time, i == e->version_at, -2).clicked) e->version_at = i;
            ui_pop();
        }
        ui_scroll_end();
        ui_cut_left(&r, 12);
        if (e->version_at != before) show_version(e);
        ui_push("version", 7);
        if (code_view(r, "text", &e->preview, &(CodeStyle){.size = 12, .lua = ed_ends_with(e->ask_path, ".lua")})) show_version(e);        // it is only shown, not written in
        ui_pop();
    }
    bool back = e->version_count && e->ask_kind && ui_button_main(ui_cut_right(&buttons, 120), "Bring it back"), done = false;
    if (back) ui_cut_right(&buttons, 8);
    if (back && plat_is_folder(e->folder)) {
        static char text[SCENE_CAP + 1];                   // opening a file uses the buffers
        uint32_t n = e->preview.length;
        memcpy(text, e->preview.text, n + 1);
        int64_t bytes;
        if (ed_disk(e, e->ask_path, NOT_SEEN, &bytes) == TROUBLE_GONE) done = ed_write(e, e->ask_path, &(uint64_t){NOT_SEEN}, text, n, (LineEnds){0}, &(const char *){NULL}) == TROUBLE_NONE && ed_open_file(e, e->ask_path, 0) >= 0;
        else done = ed_open_file(e, e->ask_path, 0) >= 0 && ed_put_text(e, ed_tab(e), text, n);
        ed_status(e, done ? SAY_GOOD : SAY_BAD, done ? "Back again. Save it if it is the one you want" : "It could not be brought back");
        if (done) ed_show_tab(e);
    }
    if (ui_button(ui_cut_right(&buttons, 92), "Close") || ui_key(UK_ESCAPE, 0) || done) e->ask = ASK_NOTHING, e->focus_code = true;
    ui_popup_end();
}

// ---- projects ----
static bool copy_tree(Editor *e, const char *from, const char *to, size_t used, int depth) {
    char names_from[ED_PATH], names_to[ED_PATH];
    char *names = e->listing + used;
    if (depth > 8 || !plat_make_folder(to)) return false;
    int64_t bytes = plat_list_folder(from, names, LISTING - used);
    if (bytes < 0) return false;
    for (char *at = names, *end; (end = strchr(at, '\n')) != NULL; at = end + 1) {
        *end = 0;
        bool folder = end > at && end[-1] == '/';
        if (folder) end[-1] = 0;
        if (at[0] == '.') continue;                        // what an editor remembers about the template itself
        if (!ed_join(names_from, sizeof names_from, from, "/", at) || !ed_join(names_to, sizeof names_to, to, "/", at)) return false;
        if (folder ? !copy_tree(e, names_from, names_to, used + (size_t)bytes + 1, depth + 1) : !plat_copy_file(names_from, names_to)) return false;
    }
    return true;
}

bool ed_new_project(Editor *e, const char *parent, const char *name, uint32_t kind) {
    char folder[ED_PATH], from[ED_PATH], path[ED_PATH], text[PATH_IN + 128], home[ED_PATH];
    if (!good_name(name)) return refuse(e, BAD_NAME);
    if (taken_name(name)) return refuse(e, TAKEN_NAME);
    if (!parent[0]) return refuse(e, "Choose a folder for it first");
    if (!plat_full_path(parent, home, sizeof home)) return refuse(e, plat_error());
    size_t n = strlen(home);
    if (!ed_join(folder, sizeof folder, home, home[n - 1] == '/' ? "" : "/", name)) return refuse(e, "The path is too long");
    if (plat_is_folder(folder) || plat_file_size(folder) >= 0) return refuse(e, "There is already something with this name in that folder");
    if (!ed_join(from, sizeof from, plat_exe_folder(), "kit/templates/", ED_TEMPLATES[kind][0]) || !copy_tree(e, from, folder, 0, 0)) return refuse(e, plat_error());
    // This folder was made a moment ago and nobody has written in it, so it needs no door.
    n = (size_t)snprintf(text, sizeof text, "# A QGE project. Open this folder with QGE.\nname = %s\n", name);
    if (!ed_join(path, sizeof path, folder, "/project.qge", "")) return refuse(e, "The path is too long");
    const int64_t more = plat_read_file(path, text + n, sizeof text - n);      // what a template wants to be set, such as images = square
    if (more > 0) n += (size_t)more;
    if (!plat_write_file(path, text, n)) return refuse(e, plat_error());
    ed_copy(e->projects_folder, sizeof e->projects_folder, home);
    return ed_open_project(e, folder);
}

void ed_look_at_recent(Editor *e) {
    for (uint32_t i = 0; i < e->recent_count; i++) e->recent_there[i] = plat_is_folder(e->recent[i]);
}

static void remember(Editor *e) {                          // the newest first
    uint32_t at = 0;
    while (at < e->recent_count && strcmp(e->recent[at], e->folder) != 0) at++;
    if (at == e->recent_count && e->recent_count < MAX_RECENT) e->recent_count++;
    if (at >= MAX_RECENT) at = MAX_RECENT - 1;
    memmove(e->recent[1], e->recent[0], at * sizeof e->recent[0]);
    ed_copy(e->recent[0], ED_PATH, e->folder);
    ed_look_at_recent(e);
}
void ed_remember_project(Editor *e) {
    remember(e);
    ed_save_settings(e);
}

bool ed_open_project(Editor *e, const char *folder) {
    char path[ED_PATH], clean[ED_PATH];
    if (!folder[0] || !plat_full_path(folder, clean, sizeof clean - 1) || !plat_is_folder(clean)) return refuse(e, "This folder is not there any more");
    size_t n = strlen(clean);
    if (clean[n - 1] != '/') clean[n] = '/', clean[n + 1] = 0;
    if (!ed_join(path, sizeof path, clean, "main.lua", "") || plat_file_size(path) < 0)
        return refuse(e, "This is not a QGE project: there is no main.lua in the folder");
    if (!ed_play_init(e)) return refuse(e, "There is not enough memory to play a game");
    if (e->has_project) ed_close_project(e);
    ed_copy(e->folder, sizeof e->folder, clean);
    e->has_project = true;

    clean[strlen(clean) - 1] = 0;                          // without project.qge the folder's name has to do
    ed_copy(e->name, sizeof e->name, ed_file_name(clean));
    int64_t bytes = ed_read(e, "project.qge");
    const char *at = e->buffer;
    for (TextLine l = {0}; bytes > 0 && text_line(&at, e->buffer + bytes, &l);)
        if (l.key && text_is(l.key, l.key_bytes, "name") && l.value_bytes && l.value_bytes < sizeof e->name) {
            memcpy(e->name, l.value, l.value_bytes);
            e->name[l.value_bytes] = 0;
        }

    e->history_used = INT64_MAX / 2;
    ed_look_at_folder(e);
    ed_room_open_art(e);
    ed_assets_open(e);
    if (e->program[0]) agent_note_program(e->folder);      // QGE may have been moved since; and when it cannot be written, only agents miss it
    ed_remember_project(e);
    char title[NAME_BYTES + 8];
    ed_text(title, sizeof title, "%s - QGE", e->name);
    plat_set_title(title);
    ed_remember_tabs(e);
    if (!e->tab_count) ed_open_file(e, "main.lua", 0);
    ed_scripts_changed(e);
    ed_show_tab(e);
    ed_say(e, SAY_NOTE, "%s is open", e->name);
    ed_say_tip(e, e->folder);
    return true;
}

void ed_close_project(Editor *e) {                         // whoever calls this has asked about unsaved work
    if (!e->has_project) return;
    ed_keep_tabs(e);
    ed_stop(e);
    ed_close_tabs(e);
    ed_scene_close(e);
    ed_assets_close(e);
    ed_room_close_art(e);
    ed_no_problems(e, FROM_CHECK, NULL);
    e->has_project = false;
    e->entry_count = e->all_count = e->open_folder_count = 0;
    e->chosen_file[0] = 0;
    e->find_open = false;
    e->message_count = 0;
    e->draft_count = 0;
    e->status_for = 0;
    e->recent_at = -1;
    plat_set_title("QGE");
    ed_save_settings(e);
    ed_look_at_recent(e);
}
