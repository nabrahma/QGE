// What a player sees of a finished game that is not the game: its window, the pause screen, the page after a mistake. `qge export`
// makes a program that starts here and nowhere else.
#ifndef QGE_SHIP_H
#define QGE_SHIP_H
#include "base/base.h"

int ship_main(int argc, char **argv);                      // plays pack:/game in a window; with --version it only says what it is
#endif
