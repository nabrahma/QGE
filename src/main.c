// The qge program: the game, the editor, the cook tool and the commands for agents in one. Alone, or as `qge edit [folder]`,
// it opens the editor; `qge run <folder>` plays the game in that folder, `qge cook <from> <to>` imports assets, and
// `qge help` lists the commands that need no window.
#include "agent/agent.h"
#include "desk/desk.h"
#include "editor/editor.h"
#include "platform/platform.h"
#include <stdio.h>
#include <string.h>

int cook_main(int argc, char **argv);                      // tools/cook/cook.cpp, the only C++ in this program

// Two at once would write the same files, and one of them would call that a mistake. The lock lies beside the folder: what is in it goes
// into finished games, and two cooks of the same files have to be equal.
static int cook(int argc, char **argv) {
    char path[1024], holder[128] = "", text[256];
    void *lock = NULL;
    size_t n = argc == 3 ? strlen(argv[2]) : 0;
    while (n > 1 && (argv[2][n - 1] == '/' || argv[2][n - 1] == '\\')) n--;
    if (argc == 3 && plat_is_folder(argv[1]) && plat_make_folder(argv[2]) && (size_t)snprintf(path, sizeof path, "%.*s.lock", (int)n, argv[2]) < sizeof path)
        lock = plat_lock(path, "qge cook", 30000, holder, sizeof holder);
    if (!lock && holder[0]) {
        const int m = snprintf(text, sizeof text, "ERROR for 30 seconds somebody else has been making these assets ready: %s. Wait for it or stop it, then try again\n", holder);
        plat_print(text, (size_t)m < sizeof text ? (size_t)m : sizeof text - 1);
        return 1;
    }
    const int code = cook_main(argc, argv);                // without a lock, when there is nothing to lock: it says what is wrong
    plat_unlock(lock);
    return code;
}

int main(int argc, char **argv) {
    argv = plat_arguments(argc, argv);
    if (argc == 1) return editor_main(NULL);               // a double click
    if (argc <= 3 && strcmp(argv[1], "edit") == 0) return editor_main(argc == 3 ? argv[2] : NULL);
    if (strcmp(argv[1], "cook") == 0) return cook(argc - 1, argv + 1);
    if (strcmp(argv[1], "run") == 0 || strcmp(argv[1], "replay") == 0) return app_main(argc, argv);
    return agent_main(argc, argv);                         // it also knows what to say about a word that is no command
}
