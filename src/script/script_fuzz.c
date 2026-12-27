// Any bytes may arrive in script_restore. What it accepts must save back to the same bytes, and the game must survive it.
// Input that begins with N holds what stands beside the state in a whole save (the version, the room, the names of the fields) and what
// goes on behind it, and gets the right mark here: "N", two bytes with the length of the first part, both parts.
#include "script/qge_script.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

int LLVMFuzzerTestOneInput(const uint8_t *data, size_t size);

static int32_t add_paper(void *ctx, const char *doc, int32_t x, int32_t y, int32_t angle) { (void)ctx; (void)doc; (void)x; (void)y; (void)angle; return 1; }
static bool slide_paper(void *ctx, int32_t id, int32_t x, int32_t y, int32_t ticks) { (void)ctx; (void)id; (void)x; (void)y; (void)ticks; return true; }
static bool remove_paper(void *ctx, int32_t id) { (void)ctx; (void)id; return true; }
static bool set_text(void *ctx, int32_t id, const char *field, const char *text) { (void)ctx; (void)id; (void)field; (void)text; return true; }
static void one_text(void *ctx, const char *text) { (void)ctx; (void)text; }
static void draw_text(void *ctx, const char *text, int32_t x, int32_t y, int32_t size, uint32_t rgba) { (void)ctx; (void)text; (void)x; (void)y; (void)size; (void)rgba; }
static void draw_rect(void *ctx, int32_t x, int32_t y, int32_t w, int32_t h, uint32_t rgba) { (void)ctx; (void)x; (void)y; (void)w; (void)h; (void)rgba; }

// Walks whatever the state holds, and uses it the way a game would.
static const char GAME[] =
    "local g = { docs = {} }\n"
    "function g.new_state() return { call = 1, name = 'Tom', list = { 1, 2, 3 }, papers = { a = { x = 5, up = true } } } end\n"
    "function g.on_start(state) end\n"
    "local walk\n"
    "function g.on_load(state, version) if version % 5 == 0 then state.call = 'x' error('no') end state.from = version walk(state, 0) end\n"
    "function g.on_stamp(state, stamp) end\n"
    "function walk(t, depth)\n"
    "  for k, v in pairs(t) do\n"
    "    if type(v) == 'table' then walk(v, depth + 1) elseif type(v) == 'string' then t[k] = v .. '!' elseif math.type(v) == 'integer' then t[k] = v + 1 end\n"
    "  end\n"
    "end\n"
    "function g.on_tick(state, input) walk(state, 0) state.call = state.call + 1 qge.set_text(state.call, 'name', state.name) end\n"
    "function g.on_draw(state) qge.draw_text(state.name, state.call, #state.list, 24) end\n"
    "return g\n";

static void expect(bool ok, const char *what) {
    if (ok) return;
    fprintf(stderr, "broken: %s\n", what);
    abort();
}

// A whole save, whatever is in it, is one of today when it was loaded: it is written, read and written again as the same bytes.
static void whole(Script *s) {
    static uint8_t first[SCRIPT_SAVE_CAP], second[SCRIPT_SAVE_CAP];
    uint64_t random[2], state[2];
    ScriptSaved said;
    const size_t bytes = script_save_whole(s, (const uint32_t[2]){3, 4}, first, sizeof first);
    script_hash(s, &random[0], &state[0]);
    expect(bytes && script_saved(first, bytes, &said) && said.version == 1 && said.marked && said.before[1] == 4, "it can be saved, and says what it is");
    expect(script_restore(s, first, bytes) && script_save_whole(s, said.before, second, sizeof second) == bytes && memcmp(first, second, bytes) == 0, "one state, one save");
    script_hash(s, &random[1], &state[1]);
    expect(random[0] == random[1] && state[0] == state[1], "and the same state");
}

static size_t marked(const uint8_t *data, size_t size, uint8_t *out, size_t cap) {
    if (size < 3) return 0;
    const size_t rest = size - 3;
    uint32_t beside = data[1] | (uint32_t)data[2] << 8;
    if (beside > rest) beside = (uint32_t)rest;
    if (17 + rest > cap) return 0;
    const uint64_t h = hash_bytes(HASH_START, data + 3, beside);
    const uint32_t mark = (uint32_t)(h ^ h >> 32);
    memset(out, 7, 8);
    out[8] = 'F';
    memcpy(out + 9, &beside, 4);
    memcpy(out + 13, &mark, 4);
    memcpy(out + 17, data + 3, rest);
    return 17 + rest;
}

int LLVMFuzzerTestOneInput(const uint8_t *data, size_t size) {
    static Script *s;
    static uint8_t again[SCRIPT_STATE_CAP], made[SCRIPT_STATE_CAP];
    if (!s) {
        ScriptHost host = {.add_paper = add_paper, .slide_paper = slide_paper, .remove_paper = remove_paper, .set_text = set_text, .play = one_text, .log = one_text, .draw_text = draw_text, .draw_rect = draw_rect};
        s = script_create(malloc(SCRIPT_MEMORY), SCRIPT_MEMORY, 1, &host);
        ScriptFile file = {"main.lua", GAME, sizeof GAME - 1};
        expect(s && script_load(s, &file, 1, NULL) && script_start(s), "the game starts");
    }
    uint64_t random[2], state[2];
    ScriptSaved said;
    if (size && data[0] == 'N') {
        size = marked(data, size, made, sizeof made);
        data = made;
    }
    const bool beside = size > 8 && data[8] == 'F', known = script_saved(data, size, &said);
    script_hash(s, &random[0], &state[0]);
    if (!script_restore(s, data, size)) {
        script_hash(s, &random[1], &state[1]);
        expect(random[0] == random[1] && state[0] == state[1], "a refused save changes nothing");
        return 0;
    }
    expect(known, "what loads says what it is");
    whole(s);
    if (beside) return 0;
    expect(script_save(s, again, sizeof again) == size && memcmp(again, data, size) == 0, "a save that loads is saved as the same bytes");
    script_draw(s);
    if (!script_tick(s, &(ScriptInput){.x = 1, .y = 2, .pressed = true}) || !script_commit(s)) {
        expect(script_error(s)[0] != 0, "a failure has a message");
        script_rollback(s);
        expect(script_save(s, again, sizeof again) == size && memcmp(again, data, size) == 0, "a rollback gives the save back");
    }
    return 0;
}
