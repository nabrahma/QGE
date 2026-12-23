// The qge program: the game and the cook tool in one. `qge run <folder>` plays the game in that folder.
#include "desk/desk.h"
#include <string.h>

int cook_main(int argc, char **argv);                      // tools/cook/cook.cpp, the only C++ in this program

int main(int argc, char **argv) {
    if (argc > 1 && strcmp(argv[1], "cook") == 0) return cook_main(argc - 1, argv + 1);
    return app_main(argc, argv);
}
