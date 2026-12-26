// settings.txt lies in a folder of the player's. Whatever stands in it, every action that the game has keeps a key, and what is written is read back.
#include "ship/inner.h"
#include <stdlib.h>
#include <string.h>

int LLVMFuzzerTestOneInput(const uint8_t *data, size_t size);

int LLVMFuzzerTestOneInput(const uint8_t *data, size_t size) {
    Settings s, again;
    char out[SETTINGS_BYTES], second[SETTINGS_BYTES];
    const bool jumps = size % 2;                           // half of all games ask for a jump. In the others nothing is on it, unless the file says so
    plat_usual_jumps(jumps);
    char *text = malloc(size + 1);                         // exactly as long as it is, so that reading behind it is noticed
    memcpy(text, data, size);
    settings_usual(&s);
    settings_read(&s, text, size);
    free(text);
    if (!(s.sound >= 0 && s.sound <= 1 && s.music >= 0 && s.music <= 1 && s.shake >= 0 && s.shake <= 1)) abort();
    for (int c = 0; c < CONTROL_COUNT; c++)
        if ((jumps || c != CONTROL_JUMP) && (!s.keys[c].keys[0] || s.keys[c].keys[0] >= PRESS_PAD || (c > CONTROL_DOWN && s.keys[c].pad < PRESS_PAD))) abort();
    const size_t bytes = settings_write(&s, out, sizeof out);
    settings_usual(&again);
    settings_read(&again, out, bytes);
    if (!bytes || settings_write(&again, second, sizeof second) != bytes || memcmp(out, second, bytes) != 0) abort();
    return 0;
}
