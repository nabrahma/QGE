// The qge program. `qge run <folder>` plays the game in that folder.
#include <stdio.h>
#include <string.h>

int main(int argc, char **argv) {
    if (argc == 3 && strcmp(argv[1], "run") == 0) {
        fprintf(stderr, "qge run: not built yet. The engine plays games from module M9 on.\n");
        return 1;
    }
    fprintf(stderr, "usage: qge run <folder>\n");
    return 2;
}
