// `qge export`: a finished game as one program. tools/cook/export.cpp puts it together, in a process of its own as `check` cooks.
#include "agent/inner.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#ifdef _WIN32
static const char ENDING[] = ".exe", SAVES[] = "%APPDATA%\\", SLASH[] = "\\";                 // as SDL_GetPrefPath makes it
#else
static const char ENDING[] = "", SAVES[] = "~/.local/share/", SLASH[] = "/";
#endif

// Where the game goes, from the root. False: it is said why.
static bool find_target(const Options *o, const GameAbout *about, Path *target) {
    char name[sizeof about->title + 8];
    Path wish;
    if (o->target) {
        const size_t n = strlen(o->target), m = strlen(ENDING);
        const bool ends = n > m && strcmp(o->target + n - m, ENDING) == 0;
        wish = path_join(o->target, ends ? "" : ENDING, "");
        if (!path_name(wish.text)[0] || plat_is_folder(wish.text)) { wrong_use("--to %s: this is a folder. Say the name of the file, too", o->target); return false; }
    } else {
        app_file_name(about->title, name, sizeof name);
        wish = path_join(path_join(o->folder, "/export/", name).text, ENDING, "");
    }
    if (!wish.text[0] || !plat_full_path(wish.text, target->text, sizeof target->text)) { wrong_use("the path of the new file is too long"); return false; }
    Path folder = *target;
    folder.text[path_name(folder.text) - folder.text] = 0;
    const bool there = plat_is_folder(folder.text);
    if (!plat_make_folder(folder.text)) { wrong_use("--to %s: its folder cannot be made: %s", o->target ? o->target : "", plat_error()); return false; }
    if (!o->target && !there) plat_write_file(path_join(folder.text, ".gitignore", "").text, "*\n", 2);                 // nobody wants every version of it in a repository, and without this file it works as well
    return true;
}

int export_command(const Options *o) {
    static char output[64 * 1024];
    char last[2 * WHY_BYTES];
    GameAbout about;
    Path target, full, list;
    int code = 1;
    const char *test = getenv("QGE_EXPORT_WITHOUT_WINDOW");                  // only for ./check export on a computer where nobody could see the window anyway
    if (!plat_opens_windows() && !(test && *test)) {
        mistake("this qge was built on a computer without the headers of X11 and Wayland, so a game made with it could not open a window. Install them and build QGE again with ./check fast:\n"
                "  sudo apt install libx11-dev libxext-dev libxcursor-dev libxi-dev libxrandr-dev libxss-dev libxfixes-dev libxtst-dev libwayland-dev libegl-dev libxkbcommon-dev");
        return end_fail("nothing was exported");
    }
    if (!check_game(o, last, sizeof last)) return end_fail("nothing was exported: %s", last);
    say("the game has no mistakes: %s", last);
    if (!plat_full_path(o->folder, full.text, sizeof full.text)) return wrong_use("%s: %s", o->folder, plat_error());
    app_about(full.text, &about);
    if (!find_target(o, &about, &target)) return 2;
    list = path_join(full.text, "/.qge/export.txt", "");
    plat_make_folder(path_join(full.text, "/.qge", "").text);
    char maker[136], saves[136];
    app_save_names(&about, maker, saves);
    say("exporting %s %s%s%s", about.title, about.version, about.maker[0] ? " by " : "", about.maker);
    say("the saved games of a player will be in %s%s%s%s", SAVES, maker, maker[0] ? SLASH : "", saves);
    const char *const words[] = {plat_exe_path(), "cook", "export", plat_exe_path(), full.text, target.text, about.title, about.maker, about.version, about.icon, list.text, NULL};
    fflush(stdout);                                          // the editor shows how far it is
    if (!plat_run(words)) { mistake("the game cannot be put together: %s", plat_error()); return end_fail("nothing was exported"); }
    while (plat_run_poll(&code, output, sizeof output) == RUN_BUSY) plat_sleep_ns(2000000);
    for (char *at = output, *end; *at; at = end) {
        end = at + strcspn(at, "\r\n");
        while (*end == '\r' || *end == '\n') *end++ = 0;
        if (strncmp(at, "ERROR ", 6) == 0) mistake("%s", at + 6);
        else say("%s", at);
    }
    if (code != 0 && mistakes() == 0) mistake("the game was not put together, and nobody says why");
    if (code != 0) return end_fail("nothing was exported");
    const int64_t bytes = plat_file_size(target.text);
    const bool here = strcmp(o->folder, ".") == 0;
    const Path shown = o->target ? path_join(o->target, "", "") : path_join(path_join(here ? "" : o->folder, here ? "export/" : "/export/", "").text, path_name(target.text), "");
    return end_ok("%s, %.1f MB. What is in it: .qge/export.txt", shown.text, (double)bytes / 1e6);
}
