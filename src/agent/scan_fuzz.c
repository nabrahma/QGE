// Any bytes may be a Lua file. Looking at them ends, reads nothing behind them, and says at most one page.
#include "agent/inner.h"
#include <stdlib.h>
#include <string.h>

int LLVMFuzzerTestOneInput(const uint8_t *data, size_t size);

// A small api of its own: the real one is a file, and a fuzz program has none.
static const char API[] =
    "---@class Input\n---@field x integer cursor\n---@field pressed boolean\nlocal input = {}\nfunction input:down(name) end\n"
    "---One.\n---@param doc string\nfunction qge.add_paper(doc, x, y) end\nfunction qge.random(n) end\nfunction qge.play(name) end\nfunction qge.spawn(kind, x, z) end\nfunction qge.log(text) end\n";

int LLVMFuzzerTestOneInput(const uint8_t *data, size_t size) {
    static uint8_t *block;
    static char printed[64 * 1024], where[256];
    enum { BLOCK = 32 * 1024 * 1024 };
    if (size > 64 * 1024) return 0;
    if (!block) block = malloc(BLOCK);
    char *copy = malloc(size ? size : 1);                  // of its own size, so that a read past the end is seen
    if (!block || !copy) { free(copy); return 0; }
    memcpy(copy, data, size);
    Arena a = arena_make(block, BLOCK);
    ScriptFile file = {"main.lua", copy, size};
    print_start(false);
    agent_capture(printed, sizeof printed);
    api_use(API);
    const bool looked = scan_files(&file, 1, &(Known){"\ncard\n", "\nhero\nimp\n", "\narena\n", "\nring\n", "\nyes\n", "\nzoe\n", "\nbox\n"}, SCAN_ALL, &a);
    scan_assigned(&file, 1, "score", where, sizeof where);
    agent_capture(NULL, 0);
    if (!looked || strlen(printed) >= sizeof printed - 1 || a.pos != 0) abort();
    free(copy);
    return 0;
}
