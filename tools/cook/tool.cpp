// The cook tool by itself, for building QGE: it cooks the engine's own files and puts the program together.
// Everybody else uses `qge cook`, which is the same code.
#include "cook.h"
#include <cstdio>
#include <cstring>

int main(int argc, char **argv) {
    if (argc > 1 && std::strcmp(argv[1], "pack") == 0) return pack_command(argc - 1, argv + 1);
    if (argc > 1 && std::strcmp(argv[1], "unpack") == 0) return unpack_command(argc - 1, argv + 1);
    if (argc > 1 && std::strcmp(argv[1], "join") == 0) return join_command(argc - 1, argv + 1);
    return cook_main(argc, argv);
}
