// The qge program. `qge run <folder>` plays the game in that folder, `qge edit [folder]` opens the editor.
#include "desk/desk.h"
#include "editor/editor.h"
#include "platform/platform.h"
#include <string.h>

int main(int argc, char **argv) {
    argv = plat_arguments(argc, argv);
    if (argc >= 2 && argc <= 3 && strcmp(argv[1], "edit") == 0) return editor_main(argc == 3 ? argv[2] : NULL);
    return app_main(argc, argv);
}
