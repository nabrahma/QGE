// Any bytes may be a Lua file. Looking at them ends, reads nothing behind them, and says at most one page.
#include "agent/inner.h"
#include <stdlib.h>
#include <string.h>

int LLVMFuzzerTestOneInput(const uint8_t *data, size_t size);

int LLVMFuzzerTestOneInput(const uint8_t *data, size_t size) {
    static uint8_t *block;
    static DocSet docs;
    static char printed[64 * 1024], where[256];
    enum { BLOCK = 32 * 1024 * 1024 };
    if (size > 64 * 1024) return 0;
    if (!block) {
        block = malloc(BLOCK);
        docs.docs[0].name = "card";
        docs.doc_count = 1;
    }
    char *copy = malloc(size ? size : 1);                  // of its own size, so that a read past the end is seen
    if (!block || !copy) { free(copy); return 0; }
    memcpy(copy, data, size);
    Arena a = arena_make(block, BLOCK);
    ScriptFile file = {"main.lua", copy, size};
    print_start(false);
    agent_capture(printed, sizeof printed);
    bool looked = scan_files(&file, 1, &docs, SCAN_ALL, &a);                            // false when api/ is not beside this program: then nothing would be tried
    scan_assigned(&file, 1, "score", where, sizeof where);
    agent_capture(NULL, 0);
    if (!looked || strlen(printed) >= sizeof printed - 1 || a.pos != 0) abort();
    free(copy);
    return 0;
}
