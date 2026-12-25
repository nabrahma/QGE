#include "ship/ship.h"
#include "desk/app.h"
#include <string.h>

int ship_main(int argc, char **argv) {
    static const char FOLDER[] = "pack:/game";
    GameAbout about;
    app_about(FOLDER, &about);
    if (argc > 1 && strcmp(argv[1], "--version") == 0) {
        plat_print(about.title, strlen(about.title));
        plat_print(" ", 1);
        plat_print(about.version, strlen(about.version));
        plat_print("\n", 1);
        return 0;
    }
    char run[] = "run", folder[] = "pack:/game", *words[] = {argv[0], run, folder, NULL};
    return app_main(3, words);
}
