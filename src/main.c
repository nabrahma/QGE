// The qge program: the game, the editor, the cook tool and the commands for agents in one. Alone, or as `qge edit [folder]`,
// it opens the editor; `qge run <folder>` plays the game in that folder, `qge cook <from> <to>` imports assets, and
// `qge help` lists the commands that need no window.
#include "agent/agent.h"
#include "session/app.h"
#include "session/session.h"
#include "editor/editor.h"
#include "platform/platform.h"
#include "ship/ship.h"
#include <stdio.h>
#include <string.h>

int cook_main(int argc, char **argv);                      // tools/cook/cook.cpp, the only C++ in this program
int export_main(int argc, char **argv);                    // tools/cook/export.cpp
extern const void *(*cook_letters_file)(size_t *bytes);    // tools/cook/letters.cpp

// 5.6 MB, so nobody unpacks it who has no use for it.
static const void *letters_file(size_t *bytes) {
    static void *file;
    static char path[1024];
    if (!file && snprintf(path, sizeof path, "%sassets/letters/cjk.ttc", plat_exe_folder()) < (int)sizeof path) {
        const int64_t size = plat_file_size(path);
        file = size > 0 ? plat_allocate((size_t)size) : NULL;
        *bytes = file && plat_read_file(path, file, (size_t)size) == size ? (size_t)size : 0;
        if (!*bytes) plat_free(file), file = NULL;
    }
    return file;
}

// A game without a folder of assets may still need Chinese and Japanese letters.
static bool game_beside(const char *assets) {
    char path[1024];
    size_t n = strlen(assets);
    while (n > 0 && assets[n - 1] != '/' && assets[n - 1] != '\\') n--;
    return n && snprintf(path, sizeof path, "%.*smain.lua", (int)n, assets) < (int)sizeof path && plat_file_size(path) >= 0;
}

// Two at once would write the same files, and one of them would call that a mistake. The lock lies beside the folder: what is in it goes
// into finished games, and two cooks of the same files have to be equal.
// `qge cook export <...>`, called by `qge export`, reads what was cooked and waits for the same lock.
static int cook(int argc, char **argv) {
    char path[1024], holder[128] = "", text[256];
    void *lock = NULL;
    const bool exports = argc > 3 && strcmp(argv[1], "export") == 0;
    const bool folders = argc == 3 || (argc == 4 && strcmp(argv[3], "plain") == 0);
    size_t n = folders ? strlen(argv[2]) : 0;
    while (n > 1 && (argv[2][n - 1] == '/' || argv[2][n - 1] == '\\')) n--;
    const int written = exports ? snprintf(path, sizeof path, "%s/.qge/cooked.lock", argv[3]) : snprintf(path, sizeof path, "%.*s.lock", (int)n, n ? argv[2] : "");
    if (written < (int)sizeof path && (exports || (folders && (plat_is_folder(argv[1]) || game_beside(argv[1])) && plat_make_folder(argv[2]))))
        lock = plat_lock(path, "qge cook", 30000, holder, sizeof holder);
    if (!lock && holder[0]) {
        const int m = snprintf(text, sizeof text, "ERROR for 30 seconds somebody else has been making these assets ready: %s. Wait for it or stop it, then try again\n", holder);
        plat_print(text, (size_t)m < sizeof text ? (size_t)m : sizeof text - 1);
        return 1;
    }
    cook_letters_file = letters_file;
    const int code = exports ? export_main(argc - 1, argv + 1) : cook_main(argc, argv);         // without a lock, when there is nothing to lock: it says what is wrong
    plat_unlock(lock);
    return code;
}

// Whoever got the project from somebody else, or a newer QGE, has nothing cooked, or what this program cannot read: everything would be
// a pink box. With --ticks there is no window and somebody compares runs, so nothing may change under their hands.
static void cook_for_run(int argc, char **argv) {
    static char words[3][1024];
    for (int i = 3; i < argc; i++) if (strcmp(argv[i], "--ticks") == 0) return;
    if (argc < 3 || snprintf(words[1], sizeof words[1], "%s/assets", argv[2]) >= (int)sizeof words[1] || snprintf(words[2], sizeof words[2], "%s/.qge/cooked", argv[2]) >= (int)sizeof words[2]) return;
    memcpy(words[0], "cook", 5);
    if (plat_is_folder(words[1]) || letters_wanted(argv[2], NULL)) cook(3, (char *[]){words[0], words[1], words[2], NULL});       // what cannot be used was said, and the game goes on without it
}

// A finished game knows one word that is not for players: `--try play --ticks 600` does what `qge play` does with the project it was
// made of, so the two can be compared. ./check export needs that.
static int game(int argc, char **argv) {
    static const char *const WORDS[] = {"play", "state", "run"};
    if (argc >= 3 && argc <= 16 && strcmp(argv[1], "--try") == 0)
        for (size_t i = 0; i < sizeof WORDS / sizeof *WORDS; i++) {
            if (strcmp(argv[2], WORDS[i]) != 0) continue;
            static char folder[] = "pack:/game";
            argv[1] = argv[2];
            argv[2] = folder;
            return i == 2 ? app_main(argc, argv) : agent_main(argc, argv);
        }
    return ship_main(argc, argv);
}

int main(int argc, char **argv) {
    argv = plat_arguments(argc, argv);
    if (!plat_is_whole()) {
        plat_stop_message("This program is not complete", "The end of the file is missing or damaged. Get a new copy of it.");
        return 1;
    }
    if (plat_has_game()) return game(argc, argv);
    if (argc == 2 && strcmp(argv[1], "--version") == 0) {
        char line[128];
        const int n = snprintf(line, sizeof line, "QGE %s, build %s\n", QGE_VERSION, plat_build_id());
        plat_print(line, (size_t)n);
        return 0;
    }
    if (argc == 1) return editor_main(NULL);               // a double click
    if (argc <= 3 && strcmp(argv[1], "edit") == 0) return editor_main(argc == 3 ? argv[2] : NULL);
    if (strcmp(argv[1], "cook") == 0) return cook(argc - 1, argv + 1);
    if (strcmp(argv[1], "run") == 0) cook_for_run(argc, argv);
    if (strcmp(argv[1], "run") == 0 || strcmp(argv[1], "replay") == 0) return app_main(argc, argv);
    return agent_main(argc, argv);                         // it also knows what to say about a word that is no command
}
