// `qge new`: a project from one of the templates that the program carries. `qge add`: one of its ready-made parts for a project that is there.
#include "agent/inner.h"
#include <stdio.h>
#include <string.h>

enum { TREE_DEPTH = 8, TREE_FILES = 256, NAMES_BYTES = 64 * 1024 };
static struct { char names[NAMES_BYTES]; size_t used; char files[TREE_FILES][128]; uint32_t count; } T;

// Copies a folder and remembers each file, as it is called inside the project. Names with a dot in front belong to whoever edits the template.
static bool copy_tree(const char *from, const char *to, const char *inside, int depth) {
    char *names = T.names + T.used;
    if (depth == TREE_DEPTH || !plat_make_folder(to)) return false;
    int64_t bytes = plat_list_folder(from, names, sizeof T.names - T.used);
    if (bytes < 0) return false;
    T.used += (size_t)bytes + 1;
    for (char *at = names, *end; (end = strchr(at, '\n')) != NULL; at = end + 1) {
        *end = 0;
        bool folder = end > at && end[-1] == '/';
        if (folder) end[-1] = 0;
        if (at[0] == '.') continue;
        Path source = path_join(from, "/", at), target = path_join(to, "/", at), name = path_join(inside, at, folder ? "/" : "");
        if (!source.text[0] || !target.text[0] || strlen(name.text) >= sizeof T.files[0]) return false;
        if (folder) {
            if (!copy_tree(source.text, target.text, name.text, depth + 1)) return false;
            continue;
        }
        if (T.count == TREE_FILES || !plat_copy_file(source.text, target.text)) return false;
        memcpy(T.files[T.count++], name.text, strlen(name.text) + 1);
    }
    return true;
}

// The names of the templates with ", " between them. False when `wanted` is not one of them.
static bool find_template(const char *wanted, char *list, size_t cap) {
    char names[1024];
    bool found = false;
    size_t used = 0;
    list[0] = 0;
    if (plat_list_folder("pack:/kit/templates", names, sizeof names) < 0) return false;
    for (char *at = names, *end; (end = strchr(at, '\n')) != NULL; at = end + 1) {
        if (end == at || end[-1] != '/') continue;
        end[-1] = 0;
        found |= strcmp(at, wanted) == 0;
        int n = snprintf(list + used, cap - used, "%s%s", used ? ", " : "", at);
        if (n > 0 && (size_t)n < cap - used) used += (size_t)n;
    }
    return found;
}

static bool is_empty(const char *folder) {                 // what starts with a dot is no reason to stop: a repository was made here first
    char names[4096];
    if (plat_list_folder(folder, names, sizeof names) < 0) return false;
    for (const char *at = names, *end; (end = strchr(at, '\n')) != NULL; at = end + 1)
        if (at[0] != '.') return false;
    return true;
}

int new_command(const Options *o) {
    const char *template = o->template ? o->template : "empty";
    char list[256], text[512];
    Path full;
    if (!find_template(template, list, sizeof list)) return wrong_use("there is no template %s. There is %s", template, list);
    if (!plat_full_path(o->folder, full.text, sizeof full.text)) return wrong_use("%s: %s", o->folder, plat_error());
    if (plat_file_size(full.text) >= 0 || (plat_is_folder(full.text) && !is_empty(full.text))) {
        mistake("%s: there is something in it already, and nothing was changed", o->folder);
        return end_fail("no game was made. Choose another name");
    }
    T.used = T.count = 0;
    if (!copy_tree(path_join("pack:/kit/templates/", template, "").text, full.text, "", 0)) {
        mistake("%s: %s", o->folder, plat_error());
        return end_fail("the game is not complete");
    }
    int n = snprintf(text, sizeof text, "# A QGE project. Open this folder with QGE.\nname = %.200s\n", path_name(full.text));     // as the editor writes it
    const Path project = path_join(full.text, "/project.qge", "");
    const int64_t more = plat_read_file(project.text, text + n, sizeof text - (size_t)n);          // what a template wants to be set, such as images = square
    if (more > 0) n += (int)more;
    if (!plat_write_file(project.text, text, (size_t)n) || !agent_note_program(full.text)) {
        mistake("%s: %s", o->folder, plat_error());
        return end_fail("the game is not complete");
    }
    say("%s, from the template %s (there is %s):", o->folder, template, list);
    for (uint32_t i = 0; i < T.count; i++)
        if (strcmp(T.files[i], "project.qge") != 0) say("  %s%s", T.files[i], strcmp(T.files[i], "AGENTS.md") == 0 ? "    read this first" : "");
    say("  project.qge");
    return end_ok("%u files. It runs already: qge play %s", T.count + (more <= 0), o->folder);
}

// ---- parts: a menu, talks, films. Each is one file that belongs to the game from then on ----
enum { PARTS = 16, PART_BYTES = 64 * 1024 };
static struct { char name[PARTS][64]; uint32_t count; char text[PART_BYTES]; } P;

static Path part_path(const char *name) { return path_join("pack:/kit/parts/", name, ".lua"); }

// The part, and what it needs itself: talk.lua answers with menu.lua.
static bool want_part(const char *name) {
    for (uint32_t i = 0; i < P.count; i++) if (strcmp(P.name[i], name) == 0) return true;
    if (P.count == PARTS || strlen(name) >= sizeof P.name[0]) return false;
    memcpy(P.name[P.count++], name, strlen(name) + 1);
    const int64_t bytes = plat_read_file(part_path(name).text, P.text, sizeof P.text);
    if (bytes < 0) return false;
    char more[SCRIPT_NAME_MAX + 1];
    char found[PARTS][64];
    uint32_t count = 0;
    const ScriptFile file = {name, P.text, (size_t)bytes};
    for (size_t at = 0; count < PARTS && script_next_require(&file, &at, more);) {
        more[strlen(more) - 4] = 0;                        // without .lua
        if (strlen(more) < sizeof found[0] && strcmp(more, name) != 0 && plat_file_size(part_path(more).text) >= 0) memcpy(found[count++], more, strlen(more) + 1);
    }
    for (uint32_t i = 0; i < count; i++) if (!want_part(found[i])) return false;
    return true;
}

int add_command(const Options *o) {
    char list[256] = "", names[1024];
    size_t used = 0;
    if (plat_list_files("pack:/kit/parts", ".lua", names, sizeof names) < 0) return wrong_use("this program has no parts");
    for (char *at = names, *end; (end = strchr(at, '\n')) != NULL; at = end + 1) {
        const int n = snprintf(list + used, sizeof list - used, "%s%.*s", used ? ", " : "", (int)(end - at) - 4, at);
        if (n > 0 && (size_t)n < sizeof list - used) used += (size_t)n;
    }
    if (o->given_count == 0) return wrong_use("qge add needs the name of a part. There are %s", list);
    if (o->given_count > 2) return wrong_use("qge add takes a part and a folder, such as `qge add %s my-game`", o->given[0]);
    const char *folder = o->given_count == 2 ? o->given[1] : ".";
    if (strpbrk(o->given[0], "/\\.") || plat_file_size(part_path(o->given[0]).text) < 0) return wrong_use("there is no part %s. There are %s", o->given[0], list);
    if (plat_file_size(path_join(folder, "/", "main.lua").text) < 0) return wrong_use("%s: this folder has no main.lua, so it is not a game", folder);
    P.count = 0;
    if (!want_part(o->given[0])) return wrong_use("%s: %s", o->given[0], plat_error());
    if (plat_file_size(path_join(path_join(folder, "/", P.name[0]).text, ".lua", "").text) >= 0) {
        mistake("%s.lua: it is there already, and nothing was changed", P.name[0]);
        return end_fail("no part was added");
    }
    uint32_t added = 0;
    for (uint32_t i = 0; i < P.count; i++) {
        const Path to = path_join(path_join(folder, "/", P.name[i]).text, ".lua", "");
        if (plat_file_size(to.text) >= 0) { say("  %s.lua    was there already, and stays as it is", P.name[i]); continue; }
        if (!plat_copy_file(part_path(P.name[i]).text, to.text)) {
            mistake("%s: %s", to.text, plat_error());
            return end_fail("the part is not complete");
        }
        say("  %s.lua%s", P.name[i], i == 0 ? "    how to use it stands at its beginning" : "    the part above needs it");
        added++;
    }
    return end_ok("%u file%s. They are the game's own now: change what you like", added, added == 1 ? "" : "s");
}
