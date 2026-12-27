// The Chinese and Japanese letters of a game, .qge/cooked/letters.blob. `qge cook` makes them out of what the files of the game say.
#include "session/app.h"
#include "platform/platform.h"
#include "text/text.h"
#include <string.h>

static void *block;                                        // text.c and the graphics card's next upload read it

static bool path_to(char *out, size_t cap, const char *folder, const char *a, const char *b, size_t b_bytes) {
    const size_t n = strlen(folder), m = strlen(a);
    const bool slash = n && (folder[n - 1] == '/' || folder[n - 1] == '\\');
    if (n + 1 + m + b_bytes + 1 > cap) return false;
    memcpy(out, folder, n);
    if (!slash) out[n] = '/';
    memcpy(out + n + !slash, a, m);
    memcpy(out + n + !slash + m, b, b_bytes);
    out[n + !slash + m + b_bytes] = 0;
    return true;
}

// tools/cook/letters.cpp looks into the same files.
bool letters_wanted(const char *folder, uint64_t *sum) {
    static const char *const PLACES[][2] = {{"", ".lua"}, {"things/", ".lua"}, {"scenes/", ".scene"}, {"documents/", ".doc"}, {"languages/", ".txt"}, {NULL, "project.qge"}};
    enum { NAMES = 256 * 1024 };
    char path[APP_PATH];
    uint8_t *set = plat_allocate(LETTER_SET + NAMES);      // not on the stack, and not for long
    if (!set) return false;
    char *names = (char *)set + LETTER_SET;
    bool any = false;
    uint64_t h = HASH_START;
    for (size_t k = 0; k < sizeof PLACES / sizeof *PLACES; k++) {
        const char *place = PLACES[k][0] ? PLACES[k][0] : "";
        int64_t listed = -1;
        if (!PLACES[k][0]) memcpy(names, "project.qge\n", 13), listed = 12;
        else if (path_to(path, sizeof path, folder, place, "", 0)) listed = plat_list_files(path, PLACES[k][1], names, NAMES);
        if (listed <= 0) continue;
        for (char *at = names, *end; (end = strchr(at, '\n')) != NULL; at = end + 1) {
            if (!path_to(path, sizeof path, folder, place, at, (size_t)(end - at))) continue;
            const int64_t bytes = plat_file_size(path);
            char *text = bytes > 0 ? plat_allocate((size_t)bytes) : NULL;
            const int64_t got = text ? plat_read_file(path, text, (size_t)bytes) : 0;
            if (got > 0) any |= letters_take(set, text, (size_t)got);
            plat_free(text);
            if (strcmp(place, "languages/") == 0) h = hash_bytes(h, at, (size_t)(end - at));                    // which languages there are says which forms are needed
        }
    }
    if (sum) *sum = any ? hash_bytes(h, set, LETTER_SET) : 0;
    plat_free(set);
    // What was made before and is not needed any more goes away the same way.
    return any || (path_to(path, sizeof path, folder, ".qge/cooked/letters.blob", "", 0) && plat_file_size(path) >= 0);
}

const char *letters_load(const char *folder) {
    char path[APP_PATH];
    const bool had = block != NULL;
    const char *why = NULL;
    void *now = NULL;
    const int64_t bytes = *folder && path_to(path, sizeof path, folder, ".qge/cooked/letters.blob", "", 0) ? plat_file_size(path) : -1;
    if (bytes > 0) {
        now = plat_allocate((size_t)bytes);
        if (!now || plat_read_file(path, now, (size_t)bytes) != bytes) why = "the Chinese and Japanese letters cannot be read";
        else if (!text_letters(now, (size_t)bytes)) why = "the Chinese and Japanese letters are damaged, or of another QGE. `qge check` makes them again";
    }
    if (why || !now) text_letters(NULL, 0), plat_free(now), now = NULL;
    if (now || had) {
        DrawSources sources = {0};
        text_sources(&sources);
        if (!draw2d_letters(&sources)) {
            why = "there is no memory on the graphics card for the Chinese and Japanese letters";
            text_letters(NULL, 0), plat_free(now), now = NULL;
            text_sources(&sources);
            draw2d_letters(&sources);
        }
    }
    plat_free(block);
    block = now;
    return why;
}

void letters_free(void) {
    if (!block) return;                                    // closing twice: the memory of text.c may be gone already
    text_letters(NULL, 0);
    plat_free(block);
    block = NULL;
}
