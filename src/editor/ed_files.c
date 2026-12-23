// The project folder: the tree of files, creating, renaming and deleting, new projects, and what changed on disk.
#include "editor/ed.h"
#include <stdio.h>
#include <string.h>

const char *const ED_TEMPLATES[][3] = {
    {"desk", "Desk game", "Papers, stamps and a lens, like Papers, Please. A whole shift to start from."},
    {"empty", "Empty", "One script with every function a game needs, and nothing in them."},
};

// ---- paths ----
bool ed_join(char *dst, size_t cap, const char *a, const char *b, const char *c) {
    int n = snprintf(dst, cap, "%s%s%s", a, b, c);
    return n >= 0 && (size_t)n < cap;
}
void ed_full_path(const Editor *e, const char *path, char out[ED_PATH]) {
    if (!ed_join(out, ED_PATH, e->folder, path, "")) out[0] = 0;
}
static const char *file_name(const char *path) {
    const char *slash = strrchr(path, '/');
    return slash ? slash + 1 : path;
}
static bool ends_with(const char *text, const char *end) {
    size_t n = strlen(text), m = strlen(end);
    return n >= m && strcmp(text + n - m, end) == 0;
}
static bool good_name(const char *name) {                  // on every system, not only on this one
    if (!name[0] || name[0] == '.' || name[0] == ' ') return false;
    for (const char *c = name; *c; c++)
        if ((uint8_t)*c < 32 || strchr("<>:\"/\\|?*", *c)) return false;
    size_t n = strlen(name);
    return name[n - 1] != '.' && name[n - 1] != ' ';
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

enum { LISTING = 128 * 1024 };                             // for all levels that are being read at one moment
static void read_folder(Editor *e, const char *path, uint8_t depth, size_t used, bool all) {
    char full[ED_PATH];
    if (depth > 12) return;
    ed_full_path(e, path, full);
    char *names = e->listing + used;
    int64_t bytes = full[0] ? plat_list_folder(full, names, LISTING - used) : -1;
    if (bytes < 0) return;
    for (char *at = names, *end; (end = strchr(at, '\n')) != NULL; at = end + 1) {
        *end = 0;
        bool folder = end > at && end[-1] == '/';
        if (folder) end[-1] = 0;
        if (at[0] == '.' || strcmp(at, "Thumbs.db") == 0) continue;
        if (e->entry_count == MAX_ENTRIES) return;
        Entry *f = &e->entries[e->entry_count];
        if (!ed_join(f->path, sizeof f->path, path, path[0] ? "/" : "", at)) continue;
        e->entry_count++;
        f->depth = depth;
        f->folder = folder;
        f->open = folder && (all || is_open(e, f->path));
        if (f->open) {
            char next[256];                                // the entry may not move, but the name in the listing is overwritten
            snprintf(next, sizeof next, "%s", f->path);
            read_folder(e, next, (uint8_t)(depth + 1), used + (size_t)bytes + 1, all);
        }
    }
}

void ed_look_at_folder(Editor *e) {
    e->entry_count = 0;
    e->look_in = 1;
    if (e->has_project) read_folder(e, "", 0, 0, false);
}

static uint64_t look_at_scripts(Editor *e) {               // a change of any .lua file changes this number
    uint64_t h = HASH_START;
    int64_t n = plat_list_files(e->folder, ".lua", e->listing, LISTING);
    if (n <= 0) return h;
    h = hash_bytes(h, e->listing, (size_t)n);
    for (char *at = e->listing, *end; (end = strchr(at, '\n')) != NULL; at = end + 1) {
        *end = 0;
        char full[ED_PATH];
        ed_full_path(e, at, full);
        int64_t bytes = plat_read_file(full, e->buffer, FILE_BUFFER);
        if (bytes > 0) h = hash_bytes(h, e->buffer, (size_t)bytes);
    }
    return h;
}

void ed_files_frame(Editor *e) {
    if (!e->has_project || (e->look_in -= e->seconds) > 0) return;
    ed_look_at_folder(e);
    uint64_t seen = look_at_scripts(e);
    if (seen == e->scripts_seen) return;
    e->scripts_seen = seen;
    ed_files_changed(e);
    ed_play_scripts(e);
}

uint32_t ed_scripts(Editor *e, ScriptFile out[SCRIPT_MAX_FILES], uint64_t *hash) {
    size_t used = 0;
    uint32_t count = 0;
    *hash = HASH_START;
    if (plat_list_files(e->folder, ".lua", e->listing, LISTING) < 0) return 0;
    for (char *at = e->listing, *end; (end = strchr(at, '\n')) != NULL && count < SCRIPT_MAX_FILES; at = end + 1) {
        *end = 0;
        char full[ED_PATH];
        ed_full_path(e, at, full);
        int64_t n = plat_read_file(full, e->buffer + used, FILE_BUFFER - used);
        if (n < 0) continue;
        out[count++] = (ScriptFile){at, e->buffer + used, (size_t)n};
        *hash = hash_bytes(hash_bytes(*hash, at, strlen(at) + 1), e->buffer + used, (size_t)n);
        used += (size_t)n;
    }
    return count;
}

// ---- the dock ----
static void look_of(const Entry *f, const char **icon, uint32_t *color) {
    *color = UI_DIM;
    if (f->folder) *icon = f->open ? ICON_FOLDER_OPEN : ICON_FOLDER, *color = UI_ACCENT;
    else if (ends_with(f->path, ".lua")) *icon = ICON_FILE_CODE, *color = UI_BLUE;
    else if (ends_with(f->path, ".scene")) *icon = ICON_CLAPPERBOARD, *color = UI_GREEN;
    else if (ends_with(f->path, ".png") || ends_with(f->path, ".jpg")) *icon = ICON_IMAGE;
    else if (ends_with(f->path, ".glb")) *icon = ICON_BOX;
    else if (ends_with(f->path, ".wav") || ends_with(f->path, ".ogg")) *icon = ICON_MUSIC;
    else if (ends_with(f->path, ".qge")) *icon = ICON_SETTINGS;
    else *icon = ICON_FILE_TEXT;
}

static bool is_text(const char *path) {
    static const char *const ENDS[] = {".lua", ".txt", ".md", ".qge", ".scene", ".doc", ".json", ".csv"};
    for (size_t i = 0; i < sizeof ENDS / sizeof *ENDS; i++)
        if (ends_with(path, ENDS[i])) return true;
    return false;
}

static void folder_of(const Entry *f, char out[256]) {
    snprintf(out, 256, "%s", f->path);
    if (f->folder) return;
    char *slash = strrchr(out, '/');
    if (slash) *slash = 0;
    else out[0] = 0;
}

void ed_files_dock(Editor *e, Rect r) {
    Rect inside = ed_panel(r, "FILES"), tools = {r.x + r.w - 62, r.y + 4, 56, 24};
    if (ui_icon_button(ui_cut_right(&tools, 26), ICON_FOLDER_PLUS, "New folder", false)) ed_ask_create(e, "", 1);
    if (ui_icon_button(ui_cut_right(&tools, 26), ICON_FILE_PLUS, "New script", false)) ed_ask_create(e, "", 0);
    const float row_h = 24;
    Rect rows = ui_scroll(inside, "files", (float)e->entry_count * row_h + 40), seen = ui_visible();
    Entry menu_for = {0};
    bool changed = false;
    for (uint32_t i = 0; i < e->entry_count && !changed; i++) {
        Entry *f = &e->entries[i];
        Rect line = {rows.x + 4, rows.y + (float)i * row_h, rows.w - 8, row_h};
        if (line.y + row_h < seen.y || line.y > seen.y + seen.h) continue;
        const char *icon;
        uint32_t color;
        look_of(f, &icon, &color);
        UiRow row = ui_row(line, f->path, (float)f->depth * 14, icon, color, file_name(f->path), strcmp(e->chosen_file, f->path) == 0, f->folder ? f->open : -1);
        if (row.clicked || row.right) snprintf(e->chosen_file, sizeof e->chosen_file, "%s", f->path);
        if (row.toggled || (row.clicked && f->folder)) toggle(e, f->path), changed = true;
        else if (row.clicked && is_text(f->path)) ed_open_file(e, f->path, 0), ed_screen(e, SCREEN_CODE);
        if (row.dragged && !f->folder) ui_drag(DRAG_FILE, f->path, icon);
        if (row.right) ui_open("file menu", ui_mouse_x(), ui_mouse_y());
    }
    ui_scroll_end();
    if (changed) ed_look_at_folder(e);
    if (!e->entry_count) ui_paragraph(ui_inset(inside, 12), "This folder is empty. Right click here to make a script.", UI_FAINT);
    if (ui_mouse(ui_id("files empty"), inside).right) {
        e->chosen_file[0] = 0;
        ui_open("file menu", ui_mouse_x(), ui_mouse_y());
    }
    for (uint32_t i = 0; i < e->entry_count; i++)
        if (strcmp(e->entries[i].path, e->chosen_file) == 0) menu_for = e->entries[i];
    Rect menu;
    if (ui_popup("file menu", 210, 6 * UI_ROW + 28, &menu)) {
        char folder[256];
        bool one = menu_for.path[0] != 0;
        folder_of(&menu_for, folder);
        if (ui_item(&menu, ICON_FILE_PLUS, "New script...", "", true)) ed_ask_create(e, "", 0);
        if (ui_item(&menu, ICON_FOLDER_PLUS, "New folder...", "", true)) ed_ask_create(e, folder, 1);
        ui_item_line(&menu);
        if (ui_item(&menu, ICON_PENCIL, "Rename...", "", one)) {
            e->ask = ASK_RENAME;
            e->ask_error[0] = 0;
            snprintf(e->ask_path, sizeof e->ask_path, "%s", menu_for.path);
            snprintf(e->ask_name, sizeof e->ask_name, "%s", file_name(menu_for.path));
            ui_focus("name");
        }
        if (ui_item(&menu, ICON_TRASH_2, "Delete...", "", one)) {
            e->ask = ASK_DELETE;
            e->ask_error[0] = 0;
            snprintf(e->ask_path, sizeof e->ask_path, "%s", menu_for.path);
        }
        ui_item_line(&menu);
        if (ui_item(&menu, ICON_REFRESH_CW, "Look again", "", true)) ed_look_at_folder(e);
        if (ui_item(&menu, ICON_EXTERNAL_LINK, "Show in system", "", true)) {
            char full[ED_PATH];
            ed_full_path(e, folder, full);
            plat_show_in_folder(full);
        }
        ui_popup_end();
    }
}

// ---- creating, renaming, deleting ----
void ed_ask_create(Editor *e, const char *folder, uint32_t kind) {
    e->ask = ASK_CREATE;
    e->ask_kind = kind;
    e->ask_error[0] = e->ask_name[0] = 0;
    snprintf(e->ask_path, sizeof e->ask_path, "%s", folder);
    ui_focus("name");
}

static bool refuse(Editor *e, const char *why) {
    snprintf(e->ask_error, sizeof e->ask_error, "%s", why);
    return false;
}

bool ed_create(Editor *e) {
    char path[256], full[ED_PATH];
    if (!good_name(e->ask_name)) return refuse(e, "A name may not be empty, start with a dot, or hold any of < > : \" / \\ | ? *");
    bool script = e->ask_kind == 0;
    const char *ending = script && !ends_with(e->ask_name, ".lua") ? ".lua" : "";
    char name[NAME_BYTES + 8];
    snprintf(name, sizeof name, "%s%s", e->ask_name, ending);
    if (!ed_join(path, sizeof path, e->ask_path, e->ask_path[0] ? "/" : "", name)) return refuse(e, "The name is too long");
    ed_full_path(e, path, full);
    if (!script) {
        if (plat_is_folder(full)) return refuse(e, "There is already a folder with this name");
        if (!plat_make_folder(full)) return refuse(e, plat_error());
        if (e->ask_path[0] && !is_open(e, e->ask_path)) toggle(e, e->ask_path);
    } else {
        static const char TEXT[] = "local M = {}\n\n\nreturn M\n";
        if (plat_file_size(full) >= 0) return refuse(e, "There is already a file with this name");
        if (!plat_write_file(full, TEXT, sizeof TEXT - 1)) return refuse(e, plat_error());
        ed_open_file(e, path, 2);
        ed_screen(e, SCREEN_CODE);
    }
    snprintf(e->chosen_file, sizeof e->chosen_file, "%s", path);
    ed_look_at_folder(e);
    return true;
}

bool ed_rename(Editor *e) {
    char to[256], from_full[ED_PATH], to_full[ED_PATH];
    if (!good_name(e->ask_name)) return refuse(e, "A name may not be empty, start with a dot, or hold any of < > : \" / \\ | ? *");
    snprintf(to, sizeof to, "%s", e->ask_path);
    char *name = strrchr(to, '/');
    name = name ? name + 1 : to;
    if ((size_t)snprintf(name, sizeof to - (size_t)(name - to), "%s", e->ask_name) >= sizeof to - (size_t)(name - to)) return refuse(e, "The name is too long");
    if (strcmp(to, e->ask_path) == 0) return true;
    ed_full_path(e, e->ask_path, from_full);
    ed_full_path(e, to, to_full);
    if (!plat_rename(from_full, to_full)) return refuse(e, plat_error());
    ed_file_moved(e, e->ask_path, to);
    snprintf(e->chosen_file, sizeof e->chosen_file, "%s", to);
    ed_look_at_folder(e);
    return true;
}

bool ed_delete(Editor *e) {
    char full[ED_PATH];
    if (!e->ask_path[0]) return refuse(e, "Nothing is chosen");       // never the project itself
    ed_full_path(e, e->ask_path, full);
    if (!plat_remove(full)) return refuse(e, plat_error());
    ed_file_moved(e, e->ask_path, NULL);
    ed_say(e, SAY_NOTE, "%s was moved to the recycle bin", e->ask_path);
    e->chosen_file[0] = 0;
    ed_look_at_folder(e);
    return true;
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
        if (!ed_join(names_from, sizeof names_from, from, "/", at) || !ed_join(names_to, sizeof names_to, to, "/", at)) return false;
        if (folder ? !copy_tree(e, names_from, names_to, used + (size_t)bytes + 1, depth + 1) : !plat_copy_file(names_from, names_to)) return false;
    }
    return true;
}

bool ed_new_project(Editor *e, const char *parent, const char *name, uint32_t kind) {
    char folder[ED_PATH], from[ED_PATH], path[ED_PATH], text[256];
    if (!good_name(name)) return refuse(e, "A name may not be empty, start with a dot, or hold any of < > : \" / \\ | ? *");
    size_t n = strlen(parent);
    if (!n) return refuse(e, "Choose a folder for it first");
    if (!ed_join(folder, sizeof folder, parent, parent[n - 1] == '/' ? "" : "/", name)) return refuse(e, "The path is too long");
    if (plat_is_folder(folder)) return refuse(e, "There is already a folder with this name");
    if (!ed_join(from, sizeof from, plat_exe_folder(), "templates/", ED_TEMPLATES[kind][0]) || !copy_tree(e, from, folder, 0, 0)) return refuse(e, plat_error());
    n = (size_t)snprintf(text, sizeof text, "# A QGE project. Open this folder with QGE.\nname = %s\n", name);
    if (!ed_join(path, sizeof path, folder, "/project.qge", "") || !plat_write_file(path, text, n)) return refuse(e, plat_error());
    snprintf(e->projects_folder, sizeof e->projects_folder, "%s", parent);
    return ed_open_project(e, folder);
}

static void remember(Editor *e) {                          // the newest first
    uint32_t at = 0;
    while (at < e->recent_count && strcmp(e->recent[at], e->folder) != 0) at++;
    if (at == e->recent_count && e->recent_count < MAX_RECENT) e->recent_count++;
    if (at >= MAX_RECENT) at = MAX_RECENT - 1;
    memmove(e->recent[1], e->recent[0], at * sizeof e->recent[0]);
    snprintf(e->recent[0], ED_PATH, "%s", e->folder);
}

bool ed_open_project(Editor *e, const char *folder) {
    size_t n = strlen(folder);
    char path[ED_PATH], clean[ED_PATH];
    snprintf(clean, sizeof clean, "%s", folder);
    for (char *c = clean; *c; c++)
        if (*c == '\\') *c = '/';
    if (n == 0 || n + 2 > sizeof clean || !plat_is_folder(clean)) return refuse(e, "This folder does not exist any more");
    if (!ed_join(path, sizeof path, clean, clean[n - 1] == '/' ? "" : "/", "main.lua") || plat_file_size(path) < 0)
        return refuse(e, "This is not a QGE project: there is no main.lua in the folder");
    ed_stop_all(e);
    snprintf(e->folder, sizeof e->folder, "%s%s", clean, clean[n - 1] == '/' ? "" : "/");
    e->has_project = true;
    e->open_folder_count = 0;
    e->chosen_file[0] = 0;

    snprintf(clean, sizeof clean, "%s", e->folder);        // without project.qge the folder's name has to do
    clean[strlen(clean) - 1] = 0;
    snprintf(e->name, sizeof e->name, "%s", file_name(clean));
    int64_t bytes = ed_read(e, "project.qge");
    const char *at = e->buffer;
    for (TextLine l = {0}; bytes > 0 && text_line(&at, e->buffer + bytes, &l);)
        if (l.key && text_is(l.key, l.key_bytes, "name") && l.value_bytes) snprintf(e->name, sizeof e->name, "%.*s", (int)l.value_bytes, l.value);

    ed_look_at_folder(e);
    e->scripts_seen = look_at_scripts(e);
    remember(e);
    ed_save_settings(e);
    char title[NAME_BYTES + 8];
    snprintf(title, sizeof title, "%s - QGE", e->name);
    plat_set_title(title);
    ed_open_file(e, "main.lua", 0);
    ed_screen(e, SCREEN_CODE);
    ed_say(e, SAY_NOTE, "Opened %s", e->folder);
    return true;
}
