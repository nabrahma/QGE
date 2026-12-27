// `qge blender`: a .blend, or a Python script that builds one, becomes a .glb. Blender runs without a window, in a process of its own, and is
// not a part of QGE: it is looked for, and without it everything else works the same.
#include "agent/inner.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

enum { SAID = 1024 * 1024 };
static char said[SAID];

static bool run(const char *const *words, int *code) {
    if (!plat_run(words)) return false;
    while (plat_run_poll(code, said, sizeof said) == RUN_BUSY) plat_sleep_ns(5000000);
    return true;
}
static bool answers(const char *program, bool python) {
    const char *const blender[] = {program, "--version", NULL}, *const module[] = {program, "-c", "import bpy", NULL};
    int code = 1;
    return run(python ? module : blender, &code) && code == 0;
}

// The newest Blender of a folder with one folder for each: C:/Program Files/Blender Foundation/Blender 5.3/blender.exe
static bool newest_in(const char *folder, const char *file, Path *out) {
    static char names[8192];
    if (plat_list_folder(folder, names, sizeof names) <= 0) return false;
    bool found = false;
    for (const char *at = names, *end; (end = strchr(at, '\n')) != NULL; at = end + 1) {               // sorted, so the last one is the newest up to 9.9
        char name[256];
        snprintf(name, sizeof name, "%.*s%s", (int)(end - at), at, file);
        const Path path = path_join(folder, "/", name);
        if (strncmp(at, "Blender", 7) == 0 && plat_file_size(path.text) > 0) *out = path, found = true;
    }
    return found;
}
static bool find_blender(Path *program, bool *python) {
    static const char *const PLACES[] = {"/Applications/Blender.app/Contents/MacOS/Blender", "/snap/bin/blender", "/usr/bin/blender", "/usr/local/bin/blender"};
    static const char *const PYTHONS[] = {"python3", "python"};
    const char *said_so = getenv("QGE_BLENDER");
    *python = false;
    if (said_so && *said_so) {
        *program = path_join(said_so, "", "");
        *python = strncmp(path_name(said_so), "python", 6) == 0;
        if (answers(said_so, *python)) return true;
        mistake("QGE_BLENDER is %s, and that is no Blender, and no python with the package bpy", said_so);
        return false;
    }
    *program = path_join("blender", "", "");
    if (answers("blender", false)) return true;
    for (size_t i = 0; i < sizeof PLACES / sizeof *PLACES; i++) if (plat_file_size(PLACES[i]) > 0) { *program = path_join(PLACES[i], "", ""); return true; }
    const char *files = getenv("ProgramFiles");
    if (files && newest_in(path_join(files, "/Blender Foundation", "").text, "blender.exe", program)) return true;
    *python = true;
    for (size_t i = 0; i < sizeof PYTHONS / sizeof *PYTHONS; i++) if (answers(PYTHONS[i], true)) { *program = path_join(PYTHONS[i], "", ""); return true; }
    mistake("there is no Blender here. Install it from blender.org, or `python -m pip install bpy`, which is Blender as a package of Python. If it is there already, let QGE_BLENDER say where");
    return false;
}

static bool ends_with(const char *text, const char *ending) {
    const size_t n = strlen(text), m = strlen(ending);
    return n > m && strcmp(text + n - m, ending) == 0;
}

int blender_command(const Options *given) {
    Options o = *given;
    if (!o.given_count) return wrong_use("qge blender needs a file, such as `qge blender art/knight.py` or `qge blender knight.blend`");
    o.folder = o.given_count == 2 ? o.given[1] : ".";
    if (!folder_is_project(&o)) return 2;
    const char *file = o.given[0];
    const bool blend = ends_with(file, ".blend");
    if (!blend && !ends_with(file, ".py")) return wrong_use("%s: this is no .blend and no .py", file);
    Path source = path_join(file, "", "");                 // from here, or from the folder of the game
    if (plat_file_size(source.text) < 0) source = path_join(o.folder, "/", file);
    if (plat_file_size(source.text) < 0) return wrong_use("%s: there is no such file", file);
    // What lies in art/ is looked at by `qge art` and does not go into the game. Everything else is a model of the game.
    char name[128], shown[256];
    snprintf(name, sizeof name, "%.*s", (int)(strlen(path_name(file)) - (blend ? 6 : 3)), path_name(file));
    Path full, target;
    plat_full_path(source.text, full.text, sizeof full.text);
    plat_full_path(path_join(o.folder, "/art/", "").text, target.text, sizeof target.text);
    const size_t art = strlen(target.text);
    const bool in_art = strncmp(full.text, target.text, art) == 0;
    if (o.target) snprintf(shown, sizeof shown, "%s", o.target);
    else snprintf(shown, sizeof shown, "%s/models/%s.glb", in_art ? "art" : "assets", name);
    if (!ends_with(shown, ".glb")) return wrong_use("--to %s: a model is a .glb file", shown);
    const Path wish = path_join(o.folder, "/", shown);
    size_t old_bytes = 0, new_bytes = 0;
    void *old = read_all(wish.text, &old_bytes);
    made_open(o.folder);
    if (old && !made_ours(shown, old, old_bytes) && !o.again) {
        mistake("%s is there already, and `qge blender` did not write it. --again replaces it, --to <file.glb> takes another name", shown);
        free(old);
        return end_fail("nothing was exported");
    }
    free(old);
    // The helpers lie beside each other in the project's own .qge, where Python finds them.
    static char text[64 * 1024];
    static const char *const KIT[] = {"run.py", "qge.py"};
    const Path kit = path_join(o.folder, "/.qge/blender", "");
    bool ready = plat_make_folder(kit.text);
    for (size_t i = 0; i < 2 && ready; i++) {
        const int64_t bytes = plat_read_file(path_join("pack:/kit/blender/", KIT[i], "").text, text, sizeof text);
        ready = bytes > 0 && plat_write_file(path_join(kit.text, "/", KIT[i]).text, text, (size_t)bytes);
    }
    Path program, start, made;
    bool python;
    if (!ready) { mistake("%s", plat_error()); return end_fail("nothing was exported"); }
    if (!find_blender(&program, &python)) return end_fail("nothing was exported");
    plat_full_path(path_join(kit.text, "/run.py", "").text, start.text, sizeof start.text);
    plat_full_path(path_join(kit.text, "/new.glb", "").text, made.text, sizeof made.text);
    plat_delete(made.text);
    const char *const with_python[] = {program.text, start.text, full.text, made.text, NULL};
    const char *const with_blender[] = {program.text, "--background", "--factory-startup", "--disable-autoexec", "--python", start.text, "--", full.text, made.text, NULL};
    int code = 1;
    if (!run(python ? with_python : with_blender, &code)) { mistake("Blender does not start: %s", plat_error()); return end_fail("nothing was exported"); }
    bool done = false;
    for (char *at = said, *end; *at; at = end) {           // the rest is Blender talking to itself, unless the script printed it
        end = at + strcspn(at, "\r\n");
        while (*end == '\r' || *end == '\n') *end++ = 0;
        if (strncmp(at, "QGE ERROR ", 10) == 0) {
            const long line = strtol(at + 10, NULL, 10);
            const char *what = strchr(at + 10, ':');
            if (line > 0) mistake("%s:%ld%s", file, line, what ? what : "");
            else mistake("%s%s", file, what ? what : "");
        } else if (strncmp(at, "QGE DONE ", 9) == 0) done = true, say("%s", at + 9);
        else if (strncmp(at, "QGE SAY ", 8) == 0) say("%s", at + 8);
    }
    void *new = read_all(made.text, &new_bytes);
    if (mistakes() == 0 && (!done || !new)) {
        const size_t n = strlen(said);                     // of its last words, for there is nothing better
        mistake("%s: Blender ended with code %d and exported nothing. The last it said: %s", file, code, n > 300 ? said + n - 300 : said);
    }
    Path folder = wish;
    folder.text[path_name(folder.text) - folder.text] = 0;
    if (mistakes() == 0 && (!plat_make_folder(folder.text) || !plat_write_file(wish.text, new, new_bytes))) mistake("%s: %s", shown, plat_error());
    if (mistakes() == 0) made_note(shown, new, new_bytes), made_save(o.folder);
    free(new);
    plat_delete(made.text);
    if (mistakes()) return end_fail("nothing was exported");
    return end_ok("%s, %.1f KB. Look at it: qge look %s", shown, (double)new_bytes / 1000, name);
}
