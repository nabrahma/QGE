// `qge new`: a project from one of the templates that the program carries.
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
    if (plat_list_folder("pack:/templates", names, sizeof names) < 0) return false;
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
    if (!copy_tree(path_join("pack:/templates/", template, "").text, full.text, "", 0)) {
        mistake("%s: %s", o->folder, plat_error());
        return end_fail("the game is not complete");
    }
    int n = snprintf(text, sizeof text, "# A QGE project. Open this folder with QGE.\nname = %.200s\n", path_name(full.text));     // as the editor writes it
    if (!plat_write_file(path_join(full.text, "/project.qge", "").text, text, (size_t)n) || !agent_note_program(full.text)) {
        mistake("%s: %s", o->folder, plat_error());
        return end_fail("the game is not complete");
    }
    say("%s, from the template %s (there is %s):", o->folder, template, list);
    for (uint32_t i = 0; i < T.count; i++) say("  %s%s", T.files[i], strcmp(T.files[i], "AGENTS.md") == 0 ? "    read this first" : "");
    say("  project.qge");
    return end_ok("%u files. It runs already: qge play %s", T.count + 1, o->folder);
}
