// `qge blender`: a .blend, or a script that builds one, becomes a .glb. The work is done by Baku, which is Blender without a window, or by Blender
// itself: a Python script always goes there, and a .blend does where no Baku is. Both are programs of their own. They are looked for and started,
// they are no part of QGE and of no game, and without them everything else works the same. `./check baku` fetches the Baku that QGE is tested with.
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

// The newest one of a folder with one folder for each: C:/Program Files/Blender Foundation/Blender 5.3/blender.exe
static bool newest_in(const char *folder, const char *begins, const char *file, Path *out) {
    static char names[8192];
    if (plat_list_folder(folder, names, sizeof names) <= 0) return false;
    bool found = false;
    for (const char *at = names, *end; (end = strchr(at, '\n')) != NULL; at = end + 1) {               // sorted, so the last one is the newest up to 9.9
        char name[256];
        snprintf(name, sizeof name, "%.*s%s", (int)(end - at), at, file);
        const Path path = path_join(folder, "/", name);
        if (strncmp(at, begins, strlen(begins)) == 0 && plat_file_size(path.text) > 0) *out = path, found = true;
    }
    return found;
}
static bool find_baku(Path *program) {
    const char *said_so = getenv("QGE_BAKU"), *local = getenv("LOCALAPPDATA"), *home = getenv("HOME");
    const bool named = said_so && *said_so;
    const Path deps = path_join(plat_exe_folder(), "../.deps", "");                  // where `./check baku` puts it. On Windows it has no bin/
    Path tries[6];
    size_t count = 0;
    if (named) tries[count++] = path_join(said_so, "", "");
    else {
        if (newest_in(deps.text, "baku-", "ba.exe", &tries[count]) || newest_in(deps.text, "baku-", "bin/ba", &tries[count])) count++;
        tries[count++] = path_join("ba", "", "");
        if (local) tries[count++] = path_join(local, "/baku/current/ba.exe", ""), tries[count++] = path_join(local, "/baku/current/bin/ba.exe", "");
        if (home) tries[count++] = path_join(home, "/.local/bin/ba", "");
    }
    for (size_t i = 0; i < count; i++) {
        if (!named && strcmp(tries[i].text, "ba") != 0 && plat_file_size(tries[i].text) <= 0) continue;
        const char *const version[] = {tries[i].text, "--version", NULL};
        int code = 1;
        if (run(version, &code) && code == 0 && strncmp(said, "ba ", 3) == 0) {
            said[3 + strcspn(said + 3, " \r\n")] = 0;      // "ba 0.7.5 (9664773 2026-12-18)"
            *program = tries[i];
            return true;
        }
        if (named) mistake("QGE_BAKU is %s, and that is no Baku", said_so);
    }
    return false;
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
    if (files && newest_in(path_join(files, "/Blender Foundation", "").text, "Blender", "blender.exe", program)) return true;
    *python = true;
    for (size_t i = 0; i < sizeof PYTHONS / sizeof *PYTHONS; i++) if (answers(PYTHONS[i], true)) { *program = path_join(PYTHONS[i], "", ""); return true; }
    return false;
}
static void nothing_here(const char *file, bool python) {
    if (python) mistake("%s: a script in Python needs Blender, and there is none here. Install it from blender.org, or let QGE_BLENDER say where it is. A script in JavaScript needs only Baku: `qge help blender`", file);
    else mistake("there is no Baku here, which is Blender without a window. `./check baku` in the folder of QGE fetches it once (`.\\check.cmd baku` on Windows). If it is there already, let QGE_BAKU say where its `ba` is");
}

// Baku writes what it has to say into kit/said.txt, and that comes back in `said`. Its session is ours alone and ends here, so nothing stays running.
static bool run_baku(const char *program, const char *kit, const char *file, const char *made, bool blend, int *code) {
    char job[5 * AGENT_PATH], name[48];
    size_t n = 0;
    const char *const values[] = {blend ? file : path_name(file), made};
    static const char *const NAMES[] = {"file", "target"};
    for (size_t i = 0; i < 2; i++) {
        n += (size_t)snprintf(job + n, sizeof job - n, "export const %s = \"", NAMES[i]);
        for (const char *at = values[i]; *at; at++) {
            if (*at == '"' || *at == '\\') job[n++] = '\\';
            job[n++] = *at;
        }
        n += (size_t)snprintf(job + n, sizeof job - n, "\";\n");
    }
    n += (size_t)snprintf(job + n, sizeof job - n, "export const blend = %s;\n", blend ? "true" : "false");
    const Path words = path_join(kit, "/said.txt", ""), start = path_join(kit, "/run.js", "");
    Path beside = path_join(file, "", "");
    beside.text[path_name(beside.text) - beside.text - 1] = 0;                       // the script may import what lies beside it, and read it
    plat_delete(words.text);
    if (!plat_write_file(path_join(kit, "/job.js", "").text, job, n)) return false;
    snprintf(name, sizeof name, "qge-%llx", (unsigned long long)plat_now_ns());
    const char *const work[] = {program, "--session", name, "script", start.text, "--root", kit, "--module_paths", beside.text, NULL};
    const char *const over[] = {program, "--session", name, "session.shutdown", NULL};
    if (!run(work, code)) return false;
    static char last[SAID];
    memcpy(last, said, sizeof last);
    int ignored;
    run(over, &ignored);
    memcpy(said, last, sizeof said);
    size_t bytes = 0;
    char *told = read_all(words.text, &bytes);
    if (told) snprintf(said, sizeof said, "%.*s", (int)bytes, told);
    free(told);
    return true;
}

static bool ends_with(const char *text, const char *ending) {
    const size_t n = strlen(text), m = strlen(ending);
    return n > m && strcmp(text + n - m, ending) == 0;
}

int blender_command(const Options *given) {
    Options o = *given;
    if (!o.given_count) return wrong_use("qge blender needs a file, such as `qge blender art/knight.js` or `qge blender knight.blend`");
    o.folder = o.given_count == 2 ? o.given[1] : ".";
    if (!folder_is_project(&o)) return 2;
    const char *file = o.given[0];
    const bool blend = ends_with(file, ".blend"), js = ends_with(file, ".js");
    if (!blend && !js && !ends_with(file, ".py")) return wrong_use("%s: this is no .blend, no .js and no .py", file);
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
    char engine[64] = "";
    static const char *const KIT[] = {"run.py", "qge.py", "run.js", "qge.js"};
    const Path kit = path_join(o.folder, "/.qge/blender", "");
    bool ready = plat_make_folder(kit.text);
    for (size_t i = 0; i < sizeof KIT / sizeof *KIT && ready; i++) {
        const int64_t bytes = plat_read_file(path_join("pack:/kit/blender/", KIT[i], "").text, text, sizeof text);
        ready = bytes > 0 && plat_write_file(path_join(kit.text, "/", KIT[i]).text, text, (size_t)bytes);
    }
    Path program, start, made;
    bool python = false, baku = false;
    if (!ready) { mistake("%s", plat_error()); return end_fail("nothing was exported"); }
    const bool wants_python = !blend && !js;
    if (!wants_python && find_baku(&program)) baku = true, snprintf(engine, sizeof engine, "baku %.40s", said + 3);
    else if (mistakes() == 0 && (js || !find_blender(&program, &python)) && mistakes() == 0) nothing_here(file, wants_python);
    if (mistakes()) return end_fail("nothing was exported");
    plat_full_path(path_join(kit.text, "/run.py", "").text, start.text, sizeof start.text);
    plat_full_path(path_join(kit.text, "/new.glb", "").text, made.text, sizeof made.text);
    plat_delete(made.text);
    const char *const with_python[] = {program.text, start.text, full.text, made.text, NULL};
    const char *const with_blender[] = {program.text, "--background", "--factory-startup", "--disable-autoexec", "--python", start.text, "--", full.text, made.text, NULL};
    int code = 1;
    if (baku) {
        Path folder;
        plat_full_path(kit.text, folder.text, sizeof folder.text);
        if (!run_baku(program.text, folder.text, full.text, made.text, blend, &code)) { mistake("Baku does not start: %s", plat_error()); return end_fail("nothing was exported"); }
    } else if (!run(python ? with_python : with_blender, &code)) { mistake("Blender does not start: %s", plat_error()); return end_fail("nothing was exported"); }
    bool done = false;
    for (char *at = said, *end; *at; at = end) {           // the rest is Blender talking to itself, unless the script printed it
        end = at + strcspn(at, "\r\n");
        while (*end == '\r' || *end == '\n') *end++ = 0;
        if (strncmp(at, "QGE ERROR ", 10) == 0) {
            const long line = strtol(at + 10, NULL, 10);
            const char *what = strchr(at + 10, ':');
            if (line > 0) mistake("%s:%ld%s", file, line, what ? what : "");
            else mistake("%s%s", file, what ? what : "");
        } else if (strncmp(at, "QGE DONE ", 9) == 0) done = true, say("%s%s%s", engine, baku ? ", " : "", at + 9);
        else if (strncmp(at, "QGE SAY ", 8) == 0) say("%s", at + 8);
    }
    void *new = read_all(made.text, &new_bytes);
    if (mistakes() == 0 && (!done || !new)) {
        const size_t n = strlen(said);                     // of its last words, for there is nothing better
        mistake("%s: %s ended with code %d and exported nothing. The last it said: %s", file, baku ? "Baku" : "Blender", code, n > 300 ? said + n - 300 : said);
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
