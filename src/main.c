// The qge program: the game, the editor, the cook tool and the commands for agents in one. Alone, or as `qge edit [folder]`,
// it opens the editor; `qge run <folder>` plays the game in that folder, `qge cook <from> <to>` imports assets, and
// `qge help` lists the commands that need no window.
#include "agent/agent.h"
#include "desk/desk.h"
#include "editor/editor.h"
#include "platform/platform.h"
#include <string.h>

int cook_main(int argc, char **argv);                      // tools/cook/cook.cpp, the only C++ in this program

int main(int argc, char **argv) {
    argv = plat_arguments(argc, argv);
    if (argc == 1) return editor_main(NULL);               // a double click
    if (argc <= 3 && strcmp(argv[1], "edit") == 0) return editor_main(argc == 3 ? argv[2] : NULL);
    if (strcmp(argv[1], "cook") == 0) return cook_main(argc - 1, argv + 1);
    if (strcmp(argv[1], "run") == 0 || strcmp(argv[1], "replay") == 0) return app_main(argc, argv);
    return agent_main(argc, argv);                         // it also knows what to say about a word that is no command
}
