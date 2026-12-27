#include "script/qge_script.h"
#include "script/heap.h"
#include "base/test.h"
#include <time.h>

// --script_full=1 runs the long versions, as ./check script does.
static bool full_run(void) { return test_option("script_full", 0) != 0; }

// ---- a desk that only remembers what it was asked ----
enum { DESK_PAPERS = 32 };
typedef struct {
    int32_t  next_id;
    uint32_t count;
    struct { int32_t id; uint32_t doc; } papers[DESK_PAPERS];
    uint64_t calls;                     // a hash of every call with its arguments
    uint32_t call_count;
} Desk;
typedef struct {
    Desk        desk;
    char        last[256];              // the last call, as text
    const char *refuse;                 // when set, every call is refused with this reason
    uint32_t    layers;                 // how often on_draw was about to begin
} Recorder;

static void record(Recorder *r, const char *call) {
    snprintf(r->last, sizeof r->last, "%s", call);
    r->desk.calls = hash_bytes(r->desk.call_count ? r->desk.calls : HASH_START, call, strlen(call) + 1);
    r->desk.call_count++;
}

static uint32_t find_paper(const Recorder *r, int32_t id) {
    for (uint32_t i = 0; i < r->desk.count; i++)
        if (r->desk.papers[i].id == id) return i;
    return DESK_PAPERS;
}

static int32_t rec_add_paper(void *ctx, const char *doc, int32_t x, int32_t y, int32_t angle) {
    Recorder *r = ctx;
    char call[256];
    if (r->refuse || r->desk.count == DESK_PAPERS) return 0;
    r->desk.papers[r->desk.count].id = ++r->desk.next_id;
    r->desk.papers[r->desk.count++].doc = hash_name(doc);
    snprintf(call, sizeof call, "add_paper %s %d %d %d", doc, x, y, angle);
    record(r, call);
    return r->desk.next_id;
}
static bool rec_slide_paper(void *ctx, int32_t id, int32_t x, int32_t y, int32_t ticks) {
    char call[256];
    snprintf(call, sizeof call, "slide_paper %d %d %d %d", id, x, y, ticks);
    record(ctx, call);
    return !((Recorder *)ctx)->refuse;
}
static bool rec_remove_paper(void *ctx, int32_t id) {
    Recorder *r = ctx;
    char call[256];
    snprintf(call, sizeof call, "remove_paper %d", id);
    record(r, call);
    uint32_t at = find_paper(r, id);
    if (at < DESK_PAPERS) r->desk.papers[at] = r->desk.papers[--r->desk.count];
    return !r->refuse;
}
static bool rec_set_text(void *ctx, int32_t id, const char *field, const char *text) {
    char call[256];
    snprintf(call, sizeof call, "set_text %d %s %s", id, field, text);
    record(ctx, call);
    return !((Recorder *)ctx)->refuse;
}
static bool rec_hold(void *ctx, const char *name) {
    char call[256];
    snprintf(call, sizeof call, "hold %s", name ? name : "nothing");
    record(ctx, call);
    return !((Recorder *)ctx)->refuse;
}
static bool rec_clear_stamps(void *ctx, int32_t id) {
    char call[256];
    snprintf(call, sizeof call, "clear_stamps %d", id);
    record(ctx, call);
    return !((Recorder *)ctx)->refuse;
}
static void rec_close_lens(void *ctx) { record(ctx, "close_lens"); }
static void rec_over_papers(void *ctx) { ((Recorder *)ctx)->layers++; }
static bool rec_paper(void *ctx, int32_t id, ScriptPaper *out) {                 // paper 3 lies alone, every other one in the middle of things
    char call[256];
    snprintf(call, sizeof call, "paper %d", id);
    record(ctx, call);
    *out = (ScriptPaper){.doc = "slip", .id = id, .x = 5, .y = -6, .angle = 90, .page = 2, .held = id == 3, .locked = true};
    if (id != 3) out->area = "counter", out->over = 1, out->above = 2;
    return !((Recorder *)ctx)->refuse;
}
static int32_t rec_nth_paper(void *ctx, const char *doc, uint32_t nth) {
    char call[256];
    snprintf(call, sizeof call, "papers %s %u", doc ? doc : "of all", nth);
    record(ctx, call);
    return ((Recorder *)ctx)->refuse ? -1 : nth < 3 ? 40 - (int32_t)nth : 0;
}
static bool rec_raise_paper(void *ctx, int32_t id) {
    char call[256];
    snprintf(call, sizeof call, "raise %d", id);
    record(ctx, call);
    return !((Recorder *)ctx)->refuse;
}
static bool rec_lock_paper(void *ctx, int32_t id, bool on) {
    char call[256];
    snprintf(call, sizeof call, "lock %d %s", id, on ? "on" : "off");
    record(ctx, call);
    return !((Recorder *)ctx)->refuse;
}
static bool rec_set_picture(void *ctx, int32_t id, const char *name, const char *picture) {
    char call[256];
    snprintf(call, sizeof call, "set_picture %d %s %s", id, name, picture ? picture : "as before");
    record(ctx, call);
    return !((Recorder *)ctx)->refuse;
}
static bool rec_set_page(void *ctx, int32_t id, int32_t page) {
    char call[256];
    snprintf(call, sizeof call, "set_page %d %d", id, page);
    record(ctx, call);
    return !((Recorder *)ctx)->refuse;
}
static void rec_draw_image(void *ctx, const ScriptImage *i) {
    snprintf(((Recorder *)ctx)->last, 256, "draw_image %s %d %d %d %d frame %d of %dx%d %08x turn %g%s", i->name, i->x, i->y, i->w, i->h, i->frame, i->columns, i->rows, i->color, (double)i->turn, i->flip ? " flip" : "");
}
static void rec_play(void *ctx, const char *sound) {
    char call[256];
    snprintf(call, sizeof call, "play %s", sound);
    record(ctx, call);
}
static void rec_log(void *ctx, const char *text) {
    char call[256];
    snprintf(call, sizeof call, "log %.200s", text);
    record(ctx, call);
}
static void rec_draw_text(void *ctx, const char *text, int32_t x, int32_t y, int32_t size, uint32_t rgba) {
    snprintf(((Recorder *)ctx)->last, 256, "draw_text %.200s %d %d %d %08x", text, x, y, size, rgba);   // frames are not ticks: no hash
}
static void rec_draw_text_with(void *ctx, const ScriptText *t) {
    static const char *const END[] = {"", " middle", " right"};
    const int n = snprintf(((Recorder *)ctx)->last, 256, "draw_text %.200s %d %d %d %08x%s", t->text, t->x, t->y, t->size, t->color, END[t->align]);
    if (t->width) snprintf(((Recorder *)ctx)->last + n, 256 - (size_t)n, " in %d", t->width);
}
static void rec_view(void *ctx, int32_t out[4]) { (void)ctx; out[0] = -240, out[1] = 0, out[2] = 2160, out[3] = 1080; }
static void rec_text_size(void *ctx, const ScriptText *t, int32_t out[2]) {
    snprintf(((Recorder *)ctx)->last, 256, "text_size %.200s %d %d", t->text, t->size, t->width);
    out[0] = 120, out[1] = t->size;
}
static void rec_draw_rect(void *ctx, int32_t x, int32_t y, int32_t w, int32_t h, uint32_t rgba) {
    snprintf(((Recorder *)ctx)->last, 256, "draw_rect %d %d %d %d %08x", x, y, w, h, rgba);
}
static const char *rec_why(void *ctx) { return ((Recorder *)ctx)->refuse; }

static ScriptHost recorder_host(Recorder *r) {
    return (ScriptHost){.ctx = r, .add_paper = rec_add_paper, .slide_paper = rec_slide_paper, .remove_paper = rec_remove_paper, .set_text = rec_set_text,
                        .set_picture = rec_set_picture, .set_page = rec_set_page, .draw_image = rec_draw_image,
                        .play = rec_play, .log = rec_log, .draw_text = rec_draw_text, .draw_text_with = rec_draw_text_with, .text_size = rec_text_size, .view = rec_view, .draw_rect = rec_draw_rect, .why = rec_why,
                        .hold_stamp = rec_hold, .clear_stamps = rec_clear_stamps, .close_lens = rec_close_lens, .over_papers = rec_over_papers,
                        .paper = rec_paper, .nth_paper = rec_nth_paper, .raise_paper = rec_raise_paper, .lock_paper = rec_lock_paper};
}

// ---- helpers ----
typedef struct { Script *s; void *memory; Recorder rec; } Host;

static Host *host_new(uint64_t seed) {
    Host *h = calloc(1, sizeof *h);
    h->memory = malloc(SCRIPT_MEMORY);
    memset(h->memory, 0xDD, SCRIPT_MEMORY);   // nothing may depend on what was there before
    ScriptHost host = recorder_host(&h->rec);
    h->s = script_create(h->memory, SCRIPT_MEMORY, seed, &host);
    if (!h->s) { printf("script_create failed\n"); exit(1); }
    return h;
}
static void host_free(Host *h) {
    script_destroy(h->s);
    free(h->memory);
    free(h);
}

static bool load(Script *s, const char *text) { return script_load(s, &(ScriptFile){"main.lua", text, strlen(text)}, 1, NULL); }
static bool says(const Script *s, const char *part) {
    bool ok = strstr(script_error(s), part) != NULL;
    if (!ok) printf("  expected: %s\n  got: %s\n", part, script_error(s));
    return ok;
}
static const ScriptInput NO_INPUT = {0};
static bool tick(Script *s) { return script_tick(s, &NO_INPUT) && script_commit(s); }
static bool tick_fails(Script *s, const char *message) {   // and is undone completely
    uint64_t before[2], after[2];
    script_hash(s, &before[0], &before[1]);
    if (tick(s)) { printf("  the tick should have failed with: %s\n", message); return false; }
    char error[1024];
    snprintf(error, sizeof error, "%s", script_error(s));
    script_rollback(s);
    script_hash(s, &after[0], &after[1]);
    return says(s, message) && strcmp(error, script_error(s)) == 0 && before[0] == after[0] && before[1] == after[1];
}
static uint64_t state_hash(Script *s) {
    uint64_t random, state;
    script_hash(s, &random, &state);
    return random * 31 + state;
}

#define RULES(state, tick, draw)                                                                                                     \
    "local g = { docs = {}, stamps = { ink = {} } } function g.new_state() return { " state " } end function g.on_start(state) end " \
    "function g.on_stamp(state, stamp) end function g.on_draw(state) " draw " end "                                                  \
    "function g.on_tick(state, input) " tick " end return g"
#define GAME(tick) RULES("n = 0", tick, "")

static char *read_file(const char *path, size_t *bytes) {
    FILE *f = fopen(path, "rb");
    if (!f) { printf("cannot open %s: run the tests from the project folder\n", path); exit(1); }
    char *text = malloc(256 * 1024);
    *bytes = fread(text, 1, 256 * 1024 - 1, f);
    text[*bytes] = 0;
    fclose(f);
    return text;
}

typedef struct { ScriptFile files[SCRIPT_MAX_FILES]; char names[SCRIPT_MAX_FILES][SCRIPT_NAME_MAX + 1]; uint32_t count; } GameFiles;

static void game_files_add(GameFiles *g, const char *folder, const char *name) {
    char path[256];
    snprintf(path, sizeof path, "%s/%s", folder, name);
    snprintf(g->names[g->count], sizeof g->names[0], "%s", name);
    ScriptFile *file = &g->files[g->count];
    file->name = g->names[g->count];
    file->text = read_file(path, &file->len);
    g->count++;
}
static void game_files_read(GameFiles *g, const char *folder) {   // main.lua and everything it needs
    g->count = 0;
    game_files_add(g, folder, "main.lua");
    for (uint32_t i = 0; i < g->count; i++) {
        size_t at = 0;
        char name[SCRIPT_NAME_MAX + 1];
        while (script_next_require(&g->files[i], &at, name)) {
            bool known = false;
            for (uint32_t k = 0; k < g->count; k++) known |= strcmp(g->names[k], name) == 0;
            if (!known) game_files_add(g, folder, name);
        }
    }
}
static void game_files_free(GameFiles *g) {
    for (uint32_t i = 0; i < g->count; i++) free((void *)g->files[i].text);
}

// ---- the reference kit's game, with the drawing calls of the real API. Its rules are unchanged, and so is its golden hash. ----
static const char KIT_GAME[] =
    "local people = {\n"
    "  { name = 'Ada Finch',  number = 114 },\n"
    "  { name = 'Tom Reyes',  number = 207 },\n"
    "  { name = 'Tom Reyes',  number = 270 },\n"
    "  { name = 'Ilse Marr',  number = 331 },\n"
    "}\n"
    "local calls = {\n"
    "  { want = 2, text = 'Tom, at the mill' },\n"
    "  { want = 3, text = 'Tom, the other one' },\n"
    "  { want = 0, text = 'Nobody you should know' },\n"
    "  { want = 4, text = \"The doctor's wife\" },\n"
    "}\n"
    "local game = { docs = {} }\n"
    "function game.new_state()\n"
    "  return { call = 1, wait = 0, clock = 0, answers = {}, desk = {}, note = '' }\n"
    "end\n"
    "function game.on_start(state)\n"
    "  for i = 1, 16 do\n"
    "    state.desk[i] = { x = qge.random(1920) * 16, y = qge.random(1080) * 16, spin = qge.random(64) - 32, angle = 0 }\n"
    "  end\n"
    "end\n"
    "function game.on_stamp(state, stamp) end\n"
    "function game.on_tick(state, input)\n"
    "  state.clock = state.clock + 1\n"
    "  for _, p in ipairs(state.desk) do\n"
    "    p.angle = (p.angle + p.spin) & 0xFFFF\n"
    "    p.x = (p.x + p.spin) % (1920 * 16)\n"
    "  end\n"
    "  if state.wait > 0 then\n"
    "    state.wait = state.wait - 1\n"
    "  elseif input.pressed and calls[state.call] then\n"
    "    local pick = qge.random(#people + 1) - 1\n"
    "    state.answers[state.call] = pick\n"
    "    state.call = state.call % #calls + 1\n"
    "    state.wait = 90\n"
    "  end\n"
    "end\n"
    "function game.on_draw(state)\n"
    "  for _, p in ipairs(state.desk) do\n"
    "    qge.draw_rect(p.x // 16, p.y // 16, 40, 30, 0xD8D0C0FF)\n"
    "  end\n"
    "  qge.draw_text(state.note .. 'call ' .. state.call .. ': ' .. calls[state.call].text, 40, 40, 28)\n"
    "end\n"
    "return game\n";

static ScriptInput kit_input(uint32_t t) {
    uint32_t h = t * 2654435761u;
    return (ScriptInput){.x = (int32_t)(h % 30720), .y = (int32_t)(h >> 8) % 17280, .pressed = h % 7 == 0};
}

TEST(script_kit_golden_hash) {   // group 1
    // The kit seeds PCG32 with one step fewer. This seed gives the same numbers, and the save has the same bytes.
    uint64_t seed = 42 * 2 + 1 - 1442695040888963407ull;
    static uint8_t save[SCRIPT_STATE_CAP];
    uint64_t hash[2];
    for (int run = 0; run < 2; run++) {
        Host *h = host_new(seed);
        CHECK(load(h->s, KIT_GAME) && script_start(h->s));
        uint32_t ticks = run == 0 || full_run() ? 100000 : 0;
        for (uint32_t t = 0; t < ticks; t++) {
            ScriptInput in = kit_input(t);
            if (!script_tick(h->s, &in) || (run == 1 && !script_commit(h->s))) { CHECK(says(h->s, "no error")); break; }
        }
        size_t bytes = script_save(h->s, save, sizeof save);
        CHECK(bytes > 0);
        hash[run] = ticks ? hash_bytes(HASH_START, save, bytes) : hash[0];
        host_free(h);
    }
    CHECK_EQ(hash[0], 0xea54688ca825d429ull);   // docs/prototypes/script/golden.txt
    CHECK_EQ(hash[1], hash[0]);                 // commits change nothing
    test_digest("script_kit_game", hash[0]);
}

TEST(script_save_and_continue) {   // group 2
    static uint8_t save[SCRIPT_STATE_CAP];
    uint64_t digest = HASH_START;
    uint32_t points = full_run() ? 50 : 6, more = full_run() ? 600 : 150;
    for (uint32_t k = 0; k < points; k++) {
        Host *a = host_new(k), *b = host_new(999);
        CHECK(load(a->s, KIT_GAME) && load(b->s, KIT_GAME) && script_start(a->s));
        uint32_t at = 1 + k * 37;
        for (uint32_t t = 0; t < at; t++) { ScriptInput in = kit_input(t); CHECK(script_tick(a->s, &in)); }
        size_t bytes = script_save(a->s, save, sizeof save);
        CHECK(bytes && script_restore(b->s, save, bytes));
        CHECK_EQ(state_hash(a->s), state_hash(b->s));
        for (uint32_t t = at; t < at + more; t++) {
            ScriptInput in = kit_input(t);
            CHECK(script_tick(a->s, &in) && script_commit(a->s));
            CHECK(script_tick(b->s, &in) && script_commit(b->s));
        }
        CHECK_EQ(state_hash(a->s), state_hash(b->s));
        uint64_t end = state_hash(a->s);
        digest = hash_bytes(digest, &end, sizeof end);
        host_free(a);
        host_free(b);
    }
    if (!full_run()) test_digest("script_save_and_continue", digest);
}

TEST(script_reload_keeps_state) {   // group 3
    Host *h = host_new(1);
    CHECK(load(h->s, GAME("state.n = state.n + 1")) && script_start(h->s));
    for (int i = 0; i < 5; i++) CHECK(tick(h->s));
    CHECK(load(h->s, RULES("n = 0, combo = 7, list = { 1, 2 }", "state.n = state.n + 10 * state.combo", "")));
    CHECK(tick(h->s));
    CHECK(load(h->s, GAME("if state.n ~= 75 then error('n is ' .. state.n) end")));
    CHECK(tick(h->s));

    // A field that the game itself has removed is not new, and must not come back.
    CHECK(load(h->s, RULES("n = 0, target = 5", "state.target = nil", "")) && script_start(h->s) && tick(h->s));
    uint64_t before = state_hash(h->s);
    CHECK(load(h->s, RULES("n = 0, target = 5", "", "")));
    CHECK_EQ(state_hash(h->s), before);

    // A default that cannot be saved is refused before it reaches the state.
    CHECK(!load(h->s, RULES("n = 0, speed = 0 / 0", "", "")));
    CHECK(says(h->s, "new_state().speed is not a number"));
    CHECK(!load(h->s, RULES("n = 0, text = string.rep('x', 262120)", "", "")));   // fits alone, but not on top of the state
    CHECK(says(h->s, "larger than 256 KiB"));
    CHECK_EQ(state_hash(h->s), before);
    CHECK(tick(h->s));
    host_free(h);
}

TEST(script_broken_code_keeps_the_old_version) {   // group 4
    Host *h = host_new(1);
    Script *s = h->s;
    CHECK(load(s, GAME("state.n = state.n + 1")) && script_start(s) && tick(s));
    CHECK(!load(s, "local g = {}\nfunction g.on_tick(state)\n  state.n = = 1\nend\nreturn g"));
    CHECK(says(s, "main.lua:3:"));
    CHECK(!load(s, GAME("state.n = stat.n + 1")));
    CHECK(says(s, "variable 'stat' not declared"));
    CHECK(!load(s, GAME("total = 5")));
    CHECK(says(s, "variable 'total' not declared"));
    CHECK(!load(s, "return { on_tick = function() end }"));
    CHECK(says(s, "main.lua: function new_state is missing"));
    CHECK(!load(s, "return 5"));
    CHECK(says(s, "main.lua must return a table"));
    CHECK(!load(s, "while true do end"));
    CHECK(says(s, "main.lua:1: script ran too long"));
    CHECK(tick(s));
    CHECK(load(s, GAME("if state.n ~= 2 then error('n is ' .. state.n) end")));
    CHECK(strcmp(script_error(s), "") == 0);
    CHECK(tick(s));

    CHECK(load(s, "\xEF\xBB\xBF" GAME("")));                    // Notepad starts files like this
    CHECK(load(s, GAME("local MY_ENVELOPE = 1")));              // not _ENV
    host_free(h);
}

TEST(script_failed_tick_is_undone) {   // group 5
    Host *h = host_new(1);
    Script *s = h->s;
    CHECK(load(s, GAME("state.n = state.n + 1")) && script_start(s) && tick(s));
    CHECK(load(s, GAME("state.n = 12345 state.junk = {} qge.random(9) local x = nil; x.y = 1")));
    CHECK(tick_fails(s, "main.lua:1: attempt to index a nil value"));
    CHECK(load(s, GAME("while true do end")));
    CHECK(tick_fails(s, "main.lua:1: script ran too long: is there an endless loop?"));
    CHECK(load(s, GAME("while true do pcall(function() while true do end end) end")));
    CHECK(tick_fails(s, "endless loop"));
    CHECK(load(s, GAME("local t = {} for i = 1, 1e9 do t[i] = { i, i, i, i } end")));
    CHECK(tick_fails(s, "on_tick ran out of memory"));
    CHECK(load(s, GAME("while true do pcall(string.rep, 'x', 1 << 40) pcall(string.rep, 'x', 1 << 24) end")));
    CHECK(tick_fails(s, "ran out of memory"));                  // pcall must not hide it: how full the memory is differs after a load
    CHECK(load(s, GAME("error({})")));
    CHECK(tick_fails(s, "error() was called without a text"));
    CHECK(load(s, GAME("local function deep(n) if n == 0 then error('deep') end deep(n - 1) return 1 end deep(3)")));
    CHECK(tick_fails(s, "at main.lua:1 in deep"));
    CHECK(load(s, GAME("state.n = state.n + 1")));
    CHECK(tick(s));
    CHECK(strcmp(script_error(s), "") == 0);
    CHECK(load(s, GAME("if state.n ~= 2 then error('n is ' .. state.n) end")));
    CHECK(tick(s));
    host_free(h);
}

TEST(script_state_accepts_what_can_be_saved) {   // group 6
    static const char *const bad[][2] = {
        {GAME("state.n = 0 / 0"), "state.n is not a number"},
        {GAME("state.n = -1 / 0"), "state.n is endless"},
        {GAME("state.f = function() end"), "state.f is a function"},
        {GAME("state.t = {} state.u = state.t"), "state.u is the same table"},
        {GAME("state.me = state"), "state.me is the same table"},
        {GAME("state[1.5] = 1"), "table keys must be"},
        {GAME("state.list = { 1, { deep = { 1, 2, 1 / 0 } } }"), "state.list[2].deep[3] is endless"},
        {GAME("state.s = string.rep('x', 100000) state.s2 = state.s state.s3 = state.s"), "state.s3 does not fit"},
        {GAME("local t = state for i = 1, 40 do t.t = {} t = t.t end"), "nested too deeply"},
    };
    Host *h = host_new(1);
    CHECK(load(h->s, GAME("")) && script_start(h->s));
    for (size_t i = 0; i < sizeof bad / sizeof *bad; i++) {
        CHECK(load(h->s, bad[i][0]));
        CHECK(tick_fails(h->s, bad[i][1]));
    }
    // Every kind of value survives, with the limits of 64-bit numbers and any bytes in a text.
    static uint8_t save[4096];
    CHECK(load(h->s, GAME("state.a = { [-5] = true, [0] = false, x = math.mininteger, y = math.maxinteger, z = '\\0\\255\\n', e = {}, [''] = '', half = 0.5, third = 1 / 3, tiny = -5e-324, most = 1.7976931348623157e308, zero = -0.0 }")));
    CHECK(tick(h->s));
    size_t bytes = script_save(h->s, save, sizeof save);
    CHECK(bytes && script_save(h->s, save, bytes - 1) == 0);
    CHECK(load(h->s, GAME("local a = state.a if not (a[-5] == true and a[0] == false and a.x == math.mininteger and a.y == math.maxinteger and "
                          "a.z == '\\0\\255\\n' and #a.e == 0 and a[''] == '' and a.half == 0.5 and a.third == 1 / 3 and a.tiny == -5e-324 and a.most == 1.7976931348623157e308 and 1 / a.zero < 0) then error('lost something') end")));
    CHECK(script_restore(h->s, save, bytes) && tick(h->s));
    host_free(h);
}

TEST(script_powers_are_the_same_everywhere) {
    Host *h = host_new(1);
    Script *s = h->s;
    CHECK(load(s, GAME("assert(state.n ^ 0 == 1 and 2 ^ 10 == 1024 and 2 ^ -2 == 0.25 and (-3) ^ 3 == -27 and 10 ^ 15 == 1000000000000000) "
                       "local y = 0.5 assert(9 ^ y == 3 and 2 ^ y == 2 ^ 0.5 and 4 ^ -y == 0.5 and (1 / 0) ^ 2 == 1 / 0) "
                       "state.n = 1 + math.floor(3 ^ 33 / 1.1 ^ 40) % 1000003 + math.floor(2 ^ 0.5 * 1000000000)")) && script_start(s));
    CHECK(tick(s));
    if (script_error(s)[0]) printf("  %s\n", script_error(s));
    test_digest("script_powers", state_hash(s));
    // Written as numbers Lua would work it out while loading, with a variable while running. Both name the line.
    CHECK(load(s, GAME("\n\nstate.n = math.floor(2 ^ 0.3)")) && tick_fails(s, "main.lua:3: x ^ y needs a whole number or 0.5"));
    CHECK(load(s, GAME("local y = 1 / 3\nlocal z = 5\nz = z ^ y")) && tick_fails(s, "main.lua:3: x ^ y needs a whole number or 0.5"));
    host_free(h);
}

TEST(script_nothing_random_is_reachable) {   // group 7
    Host *h = host_new(1);
    Script *s = h->s;
    CHECK(load(s, GAME("")) && script_start(s));
    static const char *const names[] = {"os", "io", "package", "debug", "load", "loadfile", "dofile", "next", "collectgarbage", "coroutine", "print",
                                        "setmetatable", "getmetatable", "rawset", "rawget", "_G"};
    for (size_t i = 0; i < sizeof names / sizeof *names; i++) {
        char text[512];
        snprintf(text, sizeof text, GAME("local x = %s"), names[i]);
        CHECK(!load(s, text));
        CHECK(says(s, "not declared"));
        snprintf(text, sizeof text, "global %s " GAME("local x = %s"), names[i], names[i]);   // Lua 5.5 lets a file declare more names
        CHECK(load(s, text));
        CHECK(tick_fails(s, "does not exist"));
    }
    static const char *const fails[][2] = {
        {GAME("tostring({})"), "address"},
        {GAME("tostring(tostring)"), "address"},
        {GAME("string.format('%s', {})"), "address"},
        {GAME("string.format('%-20p', 'text')"), "address"},
        {GAME("('%d%% %p'):format(1, 'text')"), "address"},
        {GAME("string.format('%a', 1.5)"), "looks different"},
        {GAME("math.sneaky = 1"), "read only"},
        {GAME("table.insert(string, 1)"), "read only"},
        {GAME("qge.add_paper = nil"), "read only"},
        {"global score " GAME("score = 1"), "no global variables"},
        {"global pairs " GAME("pairs = 1"), "no global variables"},
    };
    for (size_t i = 0; i < sizeof fails / sizeof *fails; i++) {
        CHECK(load(s, fails[i][0]));
        CHECK(tick_fails(s, fails[i][1]));
    }
    CHECK(load(s, GAME("if math.random or math.sin or math.exp or string.dump then error('reachable') end "
                       "if string.format('%5.1f|%d|%s|%q|%%', 1.25, 3, 'x', 'y') ~= '  1.2|3|x|\"y\"|%' then error('format') end")));
    CHECK(tick(s));
    CHECK(!load(s, GAME("_ENV.sneaky = 1")));
    CHECK(says(s, "main.lua:1: _ENV is not allowed"));
    CHECK(!load(s, GAME("pairs = 1")));
    CHECK(says(s, "const variable 'pairs'"));
    host_free(h);
}

TEST(script_pairs_is_sorted) {   // group 8
    Host *h = host_new(1);
    CHECK(load(h->s, GAME("local t, o = {}, '' for _, k in ipairs({ 'pear', 'fig', 'apple', 'kiwi' }) do t[k] = 1 end t[3] = 1 t[-2] = 1 "
                          "for k in pairs(t) do o = o .. k .. ' ' t.kiwi = nil end if o ~= '-2 3 apple fig pear ' then error(o) end")));
    CHECK(script_start(h->s) && tick(h->s));
    // Large tables take another path through the sort. Loops inside loops share one array of keys.
    CHECK(load(h->s, GAME("local t, n, last = {}, 0, nil for i = 1, 500 do t[(i * 7919) % 1009 - 500] = i t['k' .. (i * 7919) % 1009] = i end "
                          "for k, v in pairs(t) do for _ in pairs({ a = 1, b = 2 }) do n = n + 1 end "
                          "if last ~= nil and math.type(last) == math.type(k) and not (last < k) then error(last .. ' before ' .. k) end last = k end "
                          "if n ~= 2000 then error('n is ' .. n) end")));
    CHECK(tick(h->s));
    CHECK(load(h->s, GAME("for i = 1, 100 do pcall(pairs, { a = 1, b = 2, [2.5] = 3 }) end for _ in pairs({ [1.5] = 1 }) do end")));
    CHECK(tick_fails(h->s, "pairs: table keys must be whole numbers or texts, got a number"));
    host_free(h);
}

TEST(script_draw_cannot_change_state) {   // group 9
    Host *h = host_new(1);
    CHECK(load(h->s, RULES("n = 0, list = { 1, 2 }", "", "state.list[2] = 99")) && script_start(h->s));
    uint64_t before = state_hash(h->s);
    CHECK(!script_draw(h->s));
    CHECK(says(h->s, "state.list[2] was changed by on_draw: change it in on_tick"));
    CHECK_EQ(state_hash(h->s), before);
    CHECK(load(h->s, RULES("n = 0, list = { 1, 2 }", "", "state.extra = 1")));
    CHECK(!script_draw(h->s));
    CHECK(says(h->s, "changed by on_draw"));
    CHECK(load(h->s, RULES("n = 0, list = { 1, 2 }", "", "state.list[2] = nil")));
    CHECK(!script_draw(h->s));
    CHECK(says(h->s, "changed by on_draw"));
    CHECK(load(h->s, RULES("n = 0, list = { 1, 2 }", "state.n = 5", "state.n = 6 error('stop')")));   // an error on the way must not hide a change
    CHECK(!script_draw(h->s));
    CHECK(says(h->s, "stop"));
    CHECK_EQ(state_hash(h->s), before);
    CHECK(script_tick(h->s, &NO_INPUT));   // not committed yet: drawing goes back to here and not to the commit
    before = state_hash(h->s);
    CHECK(!script_draw(h->s));
    CHECK_EQ(state_hash(h->s), before);
    CHECK(load(h->s, RULES("n = 0", "", "qge.draw_rect(1, 2, 3, 4, 0xFF0000FF)")) && script_draw(h->s));
    CHECK(strcmp(h->rec.last, "draw_rect 1 2 3 4 ff0000ff") == 0);
    host_free(h);
}

TEST(script_damaged_saves) {   // group 10
    static uint8_t save[8192], copy[8192], again[8192];
    Host *h = host_new(1);
    CHECK(load(h->s, KIT_GAME) && script_start(h->s) && tick(h->s));
    size_t bytes = script_save(h->s, save, sizeof save);
    CHECK(bytes > 1000);
    uint64_t before = state_hash(h->s);
    for (size_t i = 0; i < bytes; i++) CHECK(!script_restore(h->s, save, i));
    CHECK(!script_restore(h->s, save, bytes + 1));
    CHECK_EQ(state_hash(h->s), before);
    Pcg32 r;
    pcg32_seed(&r, 1, 1);
    uint32_t accepted = 0, tries = full_run() ? 200000 : 5000;
    for (uint32_t i = 0; i < tries; i++) {
        memcpy(copy, save, bytes);
        const uint32_t at = pcg32_below(&r, (uint32_t)bytes), value = pcg32_next(&r), other = pcg32_below(&r, (uint32_t)bytes), bit = pcg32_below(&r, 8);
        copy[at] = (uint8_t)value;
        copy[other] ^= (uint8_t)(1u << bit);
        if (!script_restore(h->s, copy, bytes)) continue;
        accepted++;
        CHECK(script_save(h->s, again, sizeof again) == bytes && memcmp(copy, again, bytes) == 0);
    }
    CHECK(accepted > 0 && accepted < tries);
    CHECK(script_restore(h->s, save, bytes));
    CHECK_EQ(state_hash(h->s), before);

    static const char *const bad[] = {   // after eight bytes of random generator
        "", "t", "{\1\0\0\0", "{\xff\xff\xff\xff", "{\1\0\0\0ts\0\0\0\0", "s\xff\xff\xff\xff",
        "{\2\0\0\0s\1\0\0\0bts\1\0\0\0at",    // keys out of order
        "{\2\0\0\0s\1\0\0\0ats\1\0\0\0at",    // the same key twice
    };
    static const size_t bad_bytes[] = {0, 1, 5, 5, 11, 5, 19, 19};
    for (size_t i = 0; i < sizeof bad / sizeof *bad; i++) {
        memcpy(copy + 8, bad[i], bad_bytes[i]);
        CHECK(!script_restore(h->s, copy, 8 + bad_bytes[i]));
        CHECK(says(h->s, "save data is damaged"));
    }
    memset(copy + 8, '{', 4000);
    CHECK(!script_restore(h->s, copy, 4008));
    CHECK_EQ(state_hash(h->s), before);
    host_free(h);
}

TEST(script_reloads_leave_nothing_behind) {   // group 11
    Host *h = host_new(5), *straight = host_new(5);
    CHECK(load(h->s, KIT_GAME) && script_start(h->s) && load(straight->s, KIT_GAME) && script_start(straight->s));
    uint32_t reloads = full_run() ? 10000 : 600;
    size_t peak = 0;
    for (uint32_t t = 0; t < reloads; t++) {
        ScriptInput in = kit_input(t);
        if (!load(h->s, KIT_GAME) || !script_tick(h->s, &in) || !script_commit(h->s)) { CHECK(says(h->s, "no error")); break; }
        CHECK(script_tick(straight->s, &in));
        if (t == reloads / 10) peak = script_memory_peak(h->s);
    }
    CHECK_EQ(state_hash(h->s), state_hash(straight->s));
    CHECK(script_memory_peak(h->s) < peak + peak / 4);   // nine times as many reloads, the same memory
    if (full_run()) printf("  %u reloads, at most %zu KiB of Lua memory\n", reloads, script_memory_peak(h->s) / 1024);
    host_free(h);
    host_free(straight);
}

// ---- a small world for the hidden state test: the script, and the desk as far as the recorder knows it ----
typedef struct { Host *host; const GameFiles *files; DocSet docs; char error[1024]; } Toy;

static bool world_reload(void *state) {
    Toy *w = state;
    return script_load(w->host->s, w->files->files, w->files->count, &w->docs);
}
static void toy_init(void *state, uint64_t seed) {
    Toy *w = state;
    memset(&w->host->rec.desk, 0, sizeof w->host->rec.desk);
    script_seed(w->host->s, seed);
    if (!world_reload(w) || !script_start(w->host->s)) printf("  %s\n", script_error(w->host->s));
}
// Stamps a paper that is there, in one of its regions or beside them, so any game can be played without knowing its rules.
static bool world_stamp(Toy *w, const InputFrame *in) {
    const Desk *desk = &w->host->rec.desk;
    if (desk->count == 0) return true;
    uint32_t paper = (uint16_t)in->cursor_x % desk->count;
    ScriptStamp stamp = {.art = in->keys & KEY_REFUSE ? "refuse" : "connect", .paper = desk->papers[paper].id, .x = in->cursor_x, .y = in->cursor_y};
    for (uint32_t d = 0; d < w->docs.doc_count; d++) {
        const DocDef *doc = &w->docs.docs[d];
        if (doc->hash != desk->papers[paper].doc) continue;
        stamp.doc = doc->name;
        const DocItem *item = &w->docs.items[doc->first_item + (uint16_t)in->cursor_y % (doc->item_count + 1)];
        if (item < &w->docs.items[doc->first_item + doc->item_count] && item->kind == DOC_REGION) {
            stamp.region = item->text;
            stamp.value = item->value;
        }
    }
    return !stamp.doc || script_stamp(w->host->s, &stamp);
}
static bool toy_step(void *state, const InputFrame *in) {
    Toy *w = state;
    Script *s = w->host->s;
    Desk before = w->host->rec.desk;
    ScriptInput input = {.x = in->cursor_x / 16, .y = in->cursor_y / 16, .pressed = (in->buttons & BUTTON_LEFT) != 0};
    if ((!(in->buttons & BUTTON_RIGHT) || world_stamp(w, in)) && script_tick(s, &input) && script_commit(s) && script_draw(s)) return true;
    snprintf(w->error, sizeof w->error, "%s", script_error(s));
    script_rollback(s);
    w->host->rec.desk = before;
    return false;
}
static size_t toy_save(void *state, void *dst, size_t cap) {
    Toy *w = state;
    if (cap < sizeof(Desk)) return 0;
    memcpy(dst, &w->host->rec.desk, sizeof(Desk));
    size_t bytes = script_save(w->host->s, (uint8_t *)dst + sizeof(Desk), cap - sizeof(Desk));
    return bytes ? bytes + sizeof(Desk) : 0;
}
static bool toy_load(void *state, const void *src, size_t len) {
    Toy *w = state;
    if (len < sizeof(Desk) || !script_restore(w->host->s, (const uint8_t *)src + sizeof(Desk), len - sizeof(Desk))) return false;
    memcpy(&w->host->rec.desk, src, sizeof(Desk));
    return true;
}
static uint32_t toy_sections(void *state, SimSection out[SIM_MAX_SECTIONS]) {
    Toy *w = state;
    const Desk *desk = &w->host->rec.desk;
    uint64_t hash = hash_bytes(desk->calls, &desk->next_id, sizeof desk->next_id);
    for (uint32_t i = 0; i < desk->count; i++) hash = hash_bytes(hash, &desk->papers[i].id, sizeof desk->papers[i].id);
    out[0] = (SimSection){"desk", hash};
    out[1].name = "random";
    out[2].name = "state";
    script_hash(w->host->s, &out[1].hash, &out[2].hash);
    return 3;
}

static char hidden_state_error[2048];   // when a tick failed
static bool hidden_state_test(const GameFiles *files, uint32_t ticks, uint32_t every, char *why, size_t why_bytes) {
    static uint8_t buffer[SCRIPT_STATE_CAP + sizeof(Desk)];
    static Toy worlds[2];
    SimRules rules[2];
    for (int i = 0; i < 2; i++) {
        worlds[i] = (Toy){.host = host_new(1), .files = files};
        rules[i] = (SimRules){&worlds[i], toy_init, toy_step, toy_save, toy_load, toy_sections};
    }
    InputFrame *inputs = calloc(ticks, sizeof *inputs);
    Pcg32 r;
    pcg32_seed(&r, 7, 7);
    for (uint32_t t = 0; t < ticks; t++) {
        const uint32_t x = pcg32_below(&r, 30720), y = pcg32_below(&r, 17280);
        const bool left = pcg32_below(&r, 7) == 0, right = pcg32_below(&r, 5) == 0;
        inputs[t] = (InputFrame){.tick = t, .cursor_x = (int16_t)x, .cursor_y = (int16_t)y};
        inputs[t].buttons = (uint16_t)((left ? BUTTON_LEFT : 0) | (right ? BUTTON_RIGHT : 0));
        inputs[t].keys = pcg32_below(&r, 2) ? KEY_CONNECT : KEY_REFUSE;
    }
    HiddenStateTest test = {&rules[0], &rules[1], world_reload, buffer, sizeof buffer};
    bool ok = script_hidden_state(&test, 42, inputs, ticks, every, why, why_bytes);
    snprintf(hidden_state_error, sizeof hidden_state_error, "%s%s", worlds[0].error, worlds[1].error);
    CHECK(!ok || worlds[0].host->rec.desk.call_count > 0);   // a game that never calls the engine was not played
    free(inputs);
    host_free(worlds[0].host);
    host_free(worlds[1].host);
    return ok;
}

TEST(script_hidden_state_in_game_folder) {
    static GameFiles files;
    game_files_read(&files, "samples/switchboard");
    char why[256];
    if (!hidden_state_test(&files, full_run() ? 20000 : 1500, 100, why, sizeof why)) printf("  samples/switchboard/: %s\n%s\n", why, hidden_state_error);
    CHECK(why[0] == 0);
    CHECK(hidden_state_test(&files, 1500, 7, why, sizeof why));

    // The same game with a counter in a file-level local, as somebody would write it.
    char *text = calloc(1, files.files[0].len + 256);
    const char *at = strstr(files.files[0].text, "function game.on_tick(state, input)");
    CHECK(at != NULL);
    if (at) {
        size_t before = (size_t)(at - files.files[0].text), head = strlen("function game.on_tick(state, input)");
        sprintf(text, "%.*slocal ticks = 0\n%.*s\n  ticks = ticks + 1 state.late = ticks %% 90 == 0%s", (int)before, files.files[0].text, (int)head, at, at + head);
        free((void *)files.files[0].text);
        files.files[0].text = text;
        files.files[0].len = strlen(text);
        CHECK(!hidden_state_test(&files, 1500, 100, why, sizeof why));
        CHECK(strstr(why, "the script keeps data outside state, for example a counter in a file-level local") != NULL);
        CHECK(strstr(why, "state differs at tick 180") != NULL);
    }
    game_files_free(&files);
}

TEST(script_hidden_state_is_found) {   // group 12
    static const char *const kinds[][2] = {
        {GAME("state.n = state.n + 1 if state.n == 1 then qge.log('x') end"), NULL},
        {"local count = 0 " GAME("count = count + 1 state.n = state.n + count qge.log('x')"), "state differs"},
        {"local paper " GAME("paper = paper or qge.add_paper('x', 1, 1)"), "desk differs"},
        {"local list = { 1 } " GAME("list[#list + 1] = 1 if #list > 150 then qge.random(5) end qge.log('x')"), "random differs"},
        {"local seen " GAME("if not state.set then state.set = true seen = 1 qge.log('x') end if state.n == 0 then local x = seen + 1 end"), "fails after 1 reloads"},
    };
    for (size_t i = 0; i < sizeof kinds / sizeof *kinds; i++) {
        static GameFiles files;
        files.count = 1;
        files.files[0] = (ScriptFile){"main.lua", kinds[i][0], strlen(kinds[i][0])};
        char why[256];
        CHECK(hidden_state_test(&files, 500, 100, why, sizeof why) == (kinds[i][1] == NULL));
        if (kinds[i][1] && !strstr(why, kinds[i][1])) { printf("  %s\n", why); CHECK(!"the right part was named"); }
    }
}

// ---- game.achievements ----
static char earned[64];
static bool earns(void *ctx, const char *id) { (void)ctx; return snprintf(earned, sizeof earned, "%s", id) > 0 && strcmp(id, "ONE") == 0; }
TEST(script_achievements) {
#define ACHIEVEMENTS_ARE(list, tick) "local g = { docs = {}, achievements = " list " } function g.new_state() return { n = 0 } end function g.on_start(state) end " \
    "function g.on_draw(state) end function g.on_tick(state, input) " tick " end return g"
    static const struct { const char *game, *error; } wrong[] = {
        {ACHIEVEMENTS_ARE("5", ""), "main.lua: game: achievements must be a list, such as { { id ="},
        {ACHIEVEMENTS_ARE("{ 'ONE' }", ""), "game.achievements, number 1: must be a table, such as { id ="},
        {ACHIEVEMENTS_ARE("{ { name = 'One' } }", ""), "game.achievements, number 1: id is missing"},
        {ACHIEVEMENTS_ARE("{ { id = 'ONE' } }", ""), "game.achievements, number 1: name is missing"},
        {ACHIEVEMENTS_ARE("{ { id = 'ONE', name = 'One' }, { id = 'AN ID', name = 'Two' } }", ""), "game.achievements, number 2: id has letters from a to z, digits and _ only"},
        {ACHIEVEMENTS_ARE("{ { id = 'ONE', name = 'One' }, { id = 'ONE', name = 'Two' } }", ""), "game.achievements, number 2: id is there twice"},
        {ACHIEVEMENTS_ARE("{ { id = string.rep('A', 48), name = 'One' } }", ""), "id has letters"},
        {ACHIEVEMENTS_ARE("{ { id = 'ONE', name = 5 } }", ""), "name must be a text, got a number"},
        {ACHIEVEMENTS_ARE("{ { id = 'ONE', name = 'One', hiden = true } }", ""), "unknown key \"hiden\". Did you mean hidden?"},
        {ACHIEVEMENTS_ARE("{ { id = 'ONE', name = 'One', hidden = 1 } }", ""), "hidden must be true or false"},
        {ACHIEVEMENTS_ARE("(function() local t = {} for i = 1, 101 do t[i] = { id = 'A' .. i, name = 'x' } end return t end)()", ""), "can be 100 at most"},
    };
    Host *h = host_new(1);
    for (size_t i = 0; i < sizeof wrong / sizeof *wrong; i++) {
        CHECK(!load(h->s, wrong[i].game));
        if (!says(h->s, wrong[i].error)) { printf("  %s\n", script_error(h->s)); CHECK(!"the right mistake"); }
    }
    host_free(h);
    ScriptHost host = {.achieve = earns};
    void *memory = malloc(SCRIPT_MEMORY);
    Script *s = script_create(memory, SCRIPT_MEMORY, 1, &host);
    CHECK(s && load(s, ACHIEVEMENTS_ARE("{ { id = 'ONE', name = 'One', says = 'Do it', hidden = true } }", "state.n = state.n + 1 qge.achieve(state.n == 1 and 'ONE' or 'TWO')")) && script_start(s));
    CHECK(script_tick(s, &(ScriptInput){0}) && strcmp(earned, "ONE") == 0 && script_commit(s));
    CHECK(!script_tick(s, &(ScriptInput){0}) && says(s, "qge.achieve: game.achievements has no 'TWO'. Give main.lua one: game.achievements = { { id = \"TWO\""));
    script_destroy(s);
    free(memory);
}

// ---- kit/api/qge.lua ----
typedef struct { char name[32], word[16]; bool is_text, is_table, is_bool, optional; } ApiArgument;         // word: one of the few that it can be
typedef struct { char name[32]; ApiArgument arguments[8]; int count; int returns; bool draws, returns_table; } ApiEntry;       // returns: how many values
typedef struct { char owner[32], name[32], type[32]; bool optional; } ApiField;
typedef struct { ApiEntry functions[32]; ApiField fields[64]; int function_count, field_count; } ApiFile;

// Here: the functions of a desk, which take texts, whole numbers and options. script_room_api_matches_contract has the others.
static bool of_the_desk(const char *name) {
    static const char *const DESK[] = {"add_paper", "slide_paper", "remove_paper", "set_text", "hold", "close_lens", "clear_stamps", "paper", "papers", "raise", "lock", "random", "play", "music", "log", "draw_text", "text_size", "view", "draw_rect", "draw_image", "set_picture", "set_page"};
    for (size_t i = 0; i < sizeof DESK / sizeof *DESK; i++)
        if (strcmp(name, DESK[i]) == 0) return true;
    return false;
}

static void api_parse(ApiFile *api, char *text) {
    ApiEntry next = {0};
    char owner[32] = "";
    memset(api, 0, sizeof *api);
    for (char *line = strtok(text, "\n"); line; line = strtok(NULL, "\n")) {
        char name[32] = "", type[32] = "";
        if (strncmp(line, "function ", 9) == 0 && (sscanf(line, "function qge.%31[a-z_](", name) != 1 || !of_the_desk(name))) {
            next = (ApiEntry){0};
            continue;
        }
        if (strstr(line, "Only inside on_draw")) next.draws = true;
        if (strncmp(line, "---@return", 10) == 0) next.returns++, next.returns_table = strncmp(line, "---@return integer ", 19) != 0 && strcmp(line, "---@return integer") != 0;
        if (sscanf(line, "---@class %31s", owner) == 1) continue;
        if (sscanf(line, "---@param %31s %31s", name, type) == 2) {
            ApiArgument *a = &next.arguments[next.count++];
            a->optional = strchr(name, '?') != NULL;
            a->is_text = strcmp(type, "string") == 0 || type[0] == '"';
            snprintf(a->word, sizeof a->word, "%.*s", type[0] == '"' ? (int)strcspn(type + 1, "\"") : 0, type + 1);
            a->is_table = strcmp(type, "table") == 0;
            a->is_bool = strcmp(type, "boolean") == 0;
            snprintf(a->name, sizeof a->name, "%.*s", (int)strcspn(name, "?"), name);
        } else if (sscanf(line, "---@field %31s %31s", name, type) == 2) {
            if (strcmp(type, "number") == 0 || strstr(line, "Only in a room") || (strcmp(owner, "Input") != 0 && strcmp(owner, "Stamp") != 0 && strcmp(owner, "Click") != 0 && strcmp(owner, "Drop") != 0 && strcmp(owner, "Paper") != 0)) continue;    // only in a room
            ApiField *f = &api->fields[api->field_count++];
            snprintf(f->owner, sizeof f->owner, "%s", owner);
            snprintf(f->name, sizeof f->name, "%s", name);
            snprintf(f->type, sizeof f->type, "%s", type[0] == '"' ? "string" : type);
            f->optional = strchr(type, '?') != NULL;
            f->type[strcspn(f->type, "?")] = 0;
        } else if (sscanf(line, "function qge.%31[a-z_](", next.name) == 1) {
            char arguments[128] = "";
            for (int i = 0; i < next.count; i++) sprintf(arguments + strlen(arguments), "%s%s", i ? ", " : "", next.arguments[i].name);
            strcat(arguments, ") end");
            CHECK(strcmp(strchr(line, '(') + 1, arguments) == 0);   // the comments describe the arguments that are there
            api->functions[api->function_count++] = next;
            next = (ApiEntry){0};
        }
    }
}

// Calls the function where it is allowed. `wrong` is the argument to replace with `value`, -1 = none; `count` arguments are passed.
static bool api_try(Host *h, const ApiEntry *f, bool in_draw, int count, int wrong, const char *value) {
    char call[256], text[2048];
    int n = sprintf(call, "qge.%s(", f->name);
    for (int i = 0; i < count; i++) {
        if (i != wrong && i < f->count && f->arguments[i].word[0]) n += sprintf(call + n, ", '%s'", f->arguments[i].word);
        else n += sprintf(call + n, "%s%s", i ? ", " : "", i == wrong ? value : i >= f->count ? "1" : f->arguments[i].is_text ? "'ink'" : f->arguments[i].is_table ? "{}" : f->arguments[i].is_bool ? "false" : "30");
    }
    strcpy(call + n, ")");
    static const char body[] = "local r = table.pack(%s) if %s then error('wrong result') end";
    char code[512];
    snprintf(code, sizeof code, body, call, f->returns_table ? "r.n ~= 1 or type(r[1]) ~= 'table'" : f->returns == 2 ? "r.n ~= 2 or math.type(r[1]) ~= 'integer' or math.type(r[2]) ~= 'integer'" : f->returns ? "r.n ~= 1 or math.type(r[1]) ~= 'integer'" : "r.n ~= 0");
    snprintf(text, sizeof text, RULES("n = 0", "%s", "%s"), in_draw ? code : "", in_draw ? "" : code);
    CHECK(load(h->s, text) && script_start(h->s));
    h->rec.desk.count = 0;
    bool ok = in_draw ? script_draw(h->s) : tick(h->s);
    if (!ok) script_rollback(h->s);
    return ok;
}

TEST(script_api_matches_contract) {
    static ApiFile api;
    size_t bytes;
    char *text = read_file("kit/api/qge.lua", &bytes);
    api_parse(&api, text);
    free(text);
    CHECK_EQ(api.function_count, 22);

    Host *h = host_new(1);
    char message[96];
    for (int i = 0; i < api.function_count; i++) {
        const ApiEntry *f = &api.functions[i];
        if (strcmp(f->name, "view") == 0) { CHECK(f->draws && f->count == 0 && f->returns == 4); continue; }      // four numbers and nothing to give: script_api_limits has it
        const bool looks = strcmp(f->name, "paper") == 0 || strcmp(f->name, "papers") == 0, everywhere = looks || strcmp(f->name, "log") == 0;
        int needed = 0;
        for (int k = 0; k < f->count; k++) needed += !f->arguments[k].optional;
        CHECK(api_try(h, f, f->draws, f->count, -1, NULL));
        if (script_error(h->s)[0]) printf("  %s\n", script_error(h->s));
        CHECK(strncmp(h->rec.last, f->name, strlen(f->name)) == 0 || strcmp(f->name, "random") == 0 || strcmp(f->name, "music") == 0);
        CHECK(api_try(h, f, f->draws, needed, -1, NULL));
        CHECK_EQ(api_try(h, f, !f->draws, f->count, -1, NULL), everywhere);
        if (!everywhere) CHECK(says(h->s, f->draws ? "works only in on_draw" : "is not allowed in on_draw"));
        snprintf(message, sizeof message, "qge.%s takes", f->name);
        CHECK(!api_try(h, f, f->draws, f->count + 1, -1, NULL) && says(h->s, message));
        if (needed) CHECK(!api_try(h, f, f->draws, needed - 1, -1, NULL) && says(h->s, message));
        for (int k = 0; k < f->count; k++) {
            static const char *const no_number[] = {"1.5", "2.0", "'7'", "true", "{}", "1 << 40", "-(1 << 40)"}, *const no_text[] = {"true", "{}", "'\\0'", "'\\xff'", "string.rep('x', 1024)"}, *const no_table[] = {"true", "1", "'x'"}, *const no_bool[] = {"{}", "1", "'x'"};
            const char *const *wrong = f->arguments[k].is_text ? no_text : f->arguments[k].is_table ? no_table : f->arguments[k].is_bool ? no_bool : no_number;
            size_t kinds = f->arguments[k].is_text ? sizeof no_text / sizeof *no_text : f->arguments[k].is_table || f->arguments[k].is_bool ? sizeof no_table / sizeof *no_table : sizeof no_number / sizeof *no_number;
            if (strcmp(f->arguments[k].name, "angle") == 0) {      // it goes round for ever, so no whole number is too large
                for (; kinds > 5; kinds--) CHECK(api_try(h, f, f->draws, f->count, k, wrong[kinds - 1]) && strstr(h->rec.last, "add_paper"));
            }
            snprintf(message, sizeof message, "main.lua:1: qge.%s: %s ", f->name, f->arguments[k].name);
            for (size_t w = 0; w < kinds; w++) CHECK(!api_try(h, f, f->draws, f->count, k, wrong[w]) && says(h->s, message));
            CHECK_EQ(api_try(h, f, f->draws, f->count, k, "nil"), f->arguments[k].optional);
        }
    }

    // Input, Stamp, Click, Drop and what qge.paper returns hold exactly the documented fields.
    enum { OWNERS = 5 };
    char code[OWNERS][2048] = {"local seen = {}", "local seen = {}", "local seen = {}", "local seen = {}", "local seen, paper = {}, qge.paper(state.n == 0 and 1 or 3)"};
    static const char *const owners[OWNERS] = {"Input", "Stamp", "Click", "Drop", "Paper"}, *const variables[OWNERS] = {"input", "stamp", "click", "drop", "paper"};
    for (int o = 0; o < OWNERS; o++) {
        for (int i = 0; i < api.field_count; i++) {
            const ApiField *f = &api.fields[i];
            if (strcmp(f->owner, owners[o]) != 0) continue;
            char *end = code[o] + strlen(code[o]);
            sprintf(end, " seen.%s = 1 if %s.%s == nil then %s elseif %s(%s.%s) ~= '%s' then error('%s') end", f->name, variables[o], f->name,
                    f->optional ? "state.n = state.n + 1" : "error('missing')", strcmp(f->type, "integer") == 0 ? "math.type" : "type", variables[o], f->name, f->type, f->name);
        }
        sprintf(code[o] + strlen(code[o]), " for k in pairs(%s) do if not seen[k] then error(k .. ' is not documented') end end", variables[o]);
    }
    static char game[16384];
    snprintf(game, sizeof game, "local g = { docs = {}, stamps = { ink = {} } } function g.new_state() return { n = 0 } end function g.on_start(state) end function g.on_draw(state) end "
             "function g.on_tick(state, input) %s end function g.on_stamp(state, stamp) %s end function g.on_click(state, click) %s end function g.on_drop(state, drop) %s end "
             "local tick = g.on_tick function g.on_tick(state, input) tick(state, input) %s end return g", code[0], code[1], code[2], code[3], code[4]);
    CHECK(load(h->s, game) && script_start(h->s) && tick(h->s));
    ScriptStamp stamp = {.art = "connect", .doc = "slip", .region = "person", .paper = 3, .value = 7, .x = 1, .y = 2};
    CHECK(script_stamp(h->s, &stamp));
    if (script_error(h->s)[0]) printf("  %s\n", script_error(h->s));
    stamp.region = NULL;   // then region and value are both nil
    CHECK(script_stamp(h->s, &stamp));
    CHECK(load(h->s, GAME("if state.n ~= 2 then error('n is ' .. state.n) end")) && tick(h->s));

    ScriptPaper drop = {.doc = "slip", .area = "counter", .id = 3, .x = 1, .y = 2, .over = 4, .angle = 90, .above = 5, .held = true, .locked = true};
    stamp = (ScriptStamp){.doc = "slip", .region = "person", .paper = 3, .value = 7, .x = 1, .y = 2};
    CHECK(load(h->s, game) && script_click(h->s, &stamp) && script_drop(h->s, &drop));
    CHECK(load(h->s, GAME("if state.n ~= 2 then error('n is ' .. state.n) end")) && tick(h->s));                    // nothing was missing
    stamp = (ScriptStamp){.x = 1, .y = -2};                  // the empty desk: no paper, doc, page, region and value
    drop.area = NULL, drop.over = 0;
    CHECK(load(h->s, game) && script_click(h->s, &stamp) && script_drop(h->s, &drop) && tick(h->s));                 // and paper 3 has three that are nil
    if (script_error(h->s)[0]) printf("  %s\n", script_error(h->s));
    CHECK(load(h->s, GAME("if state.n ~= 2 + 5 + 2 + 3 then error('n is ' .. state.n) end")) && tick(h->s));
    host_free(h);
}

TEST(script_api_limits) {
    static const struct { const char *code, *call, *error; } cases[] = {   // call = what the desk receives
        {"qge.add_paper('slip', -5, 6)", "add_paper slip -5 6 0", NULL},
        {"qge.add_paper('slip', -5, 6, -90)", "add_paper slip -5 6 -90", NULL},
        {"qge.set_text(3, 'request', string.rep('x', 155))", "set_text 3 request xxxx", NULL},
        {"qge.set_text(3, 'request', string.rep('x', 156))", NULL, "text is 156 bytes long, the limit is 155"},
        {"qge.set_text(3, 'request', '\\u{20AC}')", "set_text 3 request \xE2\x82\xAC", NULL},
        {"qge.set_text(3, 'request', 42)", "set_text 3 request 42", NULL},
        {"qge.slide_paper(3, 1000000, -1000000, 1)", "slide_paper 3 1000000 -1000000 1", NULL},
        {"qge.slide_paper(3, 1000001, 0, 1)", NULL, "x must be from -1000000 to 1000000, got 1000001"},
        {"qge.slide_paper(3, 1, 0, 0)", NULL, "ticks must be from 1 to 65535, got 0"},
        {"qge.slide_paper(3, 11 / 2, 0, 5)", NULL, "x must be a whole number, got 5.5: use math.floor"},
        {"qge.set_picture(3, 'photo', 'zoe')", "set_picture 3 photo zoe", NULL},
        {"qge.set_picture(3, 'photo', '')", "set_picture 3 photo ", NULL},
        {"qge.set_picture(3, 'photo')", "set_picture 3 photo as before", NULL},
        {"qge.set_picture(3, 'photo', string.rep('x', 64))", NULL, "picture is 64 bytes long, the limit is 63"},
        {"qge.set_page(3, 2)", "set_page 3 2", NULL},
        {"qge.set_page(3, 0)", NULL, "page must be from 1 to 2147483647, got 0"},
        {"if qge.paper(3).page ~= 2 then error('page') end", "paper 3", NULL},
        {"qge.hold('ink')", "hold ink", NULL},
        {"qge.hold(nil)", "hold nothing", NULL},
        {"qge.hold()", "hold nothing", NULL},
        {"qge.close_lens()", "close_lens", NULL},
        {"qge.close_lens(true)", NULL, "qge.close_lens takes 0 arguments, got 1"},
        {"qge.clear_stamps(3)", "clear_stamps 3", NULL},
        {"local p = qge.paper(3) if p.x ~= 5 or p.y ~= -6 or not p.held or p.area then error('paper') end", "paper 3", NULL},
        {"local p = qge.papers('ink') if #p ~= 3 or p[1] ~= 40 or p[3] ~= 38 then error('papers') end", "papers ink 3", NULL},
        {"if #qge.papers() ~= 3 then error('papers') end", "papers of all 3", NULL},
        {"qge.raise(3)", "raise 3", NULL},
        {"qge.lock(3)", "lock 3 on", NULL},
        {"qge.lock(3, nil)", "lock 3 on", NULL},
        {"qge.lock(3, true)", "lock 3 on", NULL},
        {"qge.lock(3, false)", "lock 3 off", NULL},
        {"qge.random(0)", NULL, "n must be from 1 to 2147483647, got 0"},
        {"qge.random(1, 6)", NULL, "qge.random takes 1 argument, got 2"},
        {"if qge.random(1) ~= 1 then error('random') end", "", NULL},
        {"local a, b = 0, 0 for _ = 1, 600 do local r = qge.random(6) if r == 1 then a = a + 1 elseif r == 6 then b = b + 1 elseif r < 1 or r > 6 then error('r') end end "
         "if a < 50 or b < 50 then error('uneven') end", "", NULL},
    };
    Host *h = host_new(1);
    for (size_t i = 0; i < sizeof cases / sizeof *cases; i++) {
        char text[1024];
        snprintf(text, sizeof text, GAME("%s"), cases[i].code);
        CHECK(load(h->s, text) && script_start(h->s));
        h->rec.last[0] = 0;
        if (cases[i].error) { CHECK(tick_fails(h->s, cases[i].error)); continue; }
        CHECK(tick(h->s));
        if (strncmp(h->rec.last, cases[i].call, strlen(cases[i].call)) != 0) { printf("  %s gave: %s\n", cases[i].code, h->rec.last); CHECK(!"the desk got the call"); }
    }
    static const char *const drawing[][2] = {
        {"qge.draw_text('Hi', 1, 2, 24)", "draw_text Hi 1 2 24 ffffffff"}, {"qge.draw_text('Hi', 1, 2, 48, 0x01020304)", "draw_text Hi 1 2 48 01020304"},
        {"qge.draw_text('Hi', 1, 2, 24, 0x01020304, 'left')", "draw_text Hi 1 2 24 01020304"}, {"qge.draw_text('Hi', 1, 2, 24, nil, 'middle')", "draw_text Hi 1 2 24 ffffffff middle"},
        {"qge.draw_text('Hi', 1, 2, 24, 0x01020304, 'right')", "draw_text Hi 1 2 24 01020304 right"}, {"qge.draw_text('Hi', 1, 2, 24, 0xFF, nil)", "draw_text Hi 1 2 24 000000ff"},
        {"qge.draw_text('Hi', 1, 2, 24, 0xFF, 'center')", NULL}, {"qge.draw_text('Hi', 1, 2, 24, 0xFF, 1)", NULL}, {"qge.draw_text('Hi', 1, 2, 24, 'middle')", NULL}, {"qge.draw_text('Hi', 1, 2, 24, 0xFF, 'left', 1)", "draw_text Hi 1 2 24 000000ff in 1"},
        {"qge.draw_text('Hi', 1, 2, 24, nil, nil, 300)", "draw_text Hi 1 2 24 ffffffff in 300"}, {"qge.draw_text('Hi', 1, 2, 24, 0xFF, 'right', nil)", "draw_text Hi 1 2 24 000000ff right"},
        {"qge.draw_text('Hi', 1, 2, 24, 0xFF, 'left', -1)", NULL}, {"qge.draw_text('Hi', 1, 2, 24, 0xFF, 'left', 'wide')", NULL}, {"qge.draw_text('Hi', 1, 2, 24, 0xFF, 'left', 5, 6, 7)", NULL}, {"qge.draw_text('Hi', 1, 2, 24, 0xFF, 'left', 5, 101)", NULL}, {"qge.draw_text('Hi', 1, 2, 24, 0xFF, 'left', 5, 50)", "draw_text Hi 1 2 24 000000ff in 5"},
        {"local l, t, r, b = qge.view() qge.draw_rect(l, t, r - l, b - t, 0xFF)", "draw_rect -240 0 2400 1080 000000ff"}, {"qge.view(1)", NULL},
        {"qge.text_size('Hi')", NULL}, {"qge.text_size('Hi', 23)", NULL}, {"qge.text_size('Hi', 24, -1)", NULL}, {"local w, h = qge.text_size('Hi', 24) qge.draw_rect(0, 0, w, h, 0xFF)", "draw_rect 0 0 120 24 000000ff"},
        {"qge.draw_text('Hi', 1, 2, 23)", NULL}, {"qge.draw_rect(0, 0, -1, 5, 0)", NULL}, {"qge.draw_rect(0, 0, 1, 5, 0x100000000)", NULL}, {"qge.draw_rect(0, 0, 1, 5, -1)", NULL},
    };
    for (size_t i = 0; i < sizeof drawing / sizeof *drawing; i++) {
        char text[1024];
        snprintf(text, sizeof text, RULES("n = 0", "", "%s"), drawing[i][0]);
        CHECK(load(h->s, text) && script_start(h->s));
        CHECK_EQ(script_draw(h->s), drawing[i][1] != NULL);
        if (drawing[i][1]) CHECK(strcmp(h->rec.last, drawing[i][1]) == 0);
        if (strstr(drawing[i][0], "center")) CHECK(strstr(script_error(h->s), "qge.draw_text: align must be \"left\", \"middle\" or \"right\", got \"center\"") != NULL);
    }

    // The desk's own reason reaches the author, with the line.
    h->rec.refuse = "there is no paper 9";
    CHECK(load(h->s, GAME("\nqge.remove_paper(9)")) && script_start(h->s));
    CHECK(tick_fails(h->s, "main.lua:2: qge.remove_paper: there is no paper 9"));
    CHECK(load(h->s, GAME("qge.add_paper('slip', 1, 1)")));
    CHECK(tick_fails(h->s, "qge.add_paper: there is no paper 9"));
    h->rec.refuse = NULL;

    // Nothing may happen while a file loads. new_state may draw random numbers, and a reload does not notice.
    CHECK(!load(h->s, "qge.add_paper('slip', 1, 1) " GAME("")));
    CHECK(says(h->s, "works only in on_start, on_tick, on_stamp, on_click and on_drop"));
    CHECK(!load(h->s, "local lucky = qge.random(6) " GAME("")));
    CHECK(!load(h->s, RULES("id = qge.add_paper('slip', 1, 1)", "", "")));
    CHECK(says(h->s, "qge.add_paper works only in"));
    CHECK(load(h->s, RULES("n = qge.random(6)", "", "")) && script_start(h->s));
    uint64_t before = state_hash(h->s);
    CHECK(load(h->s, RULES("n = qge.random(6), m = qge.random(6)", "state.m = nil", "")) && tick(h->s));
    CHECK_EQ(state_hash(h->s), before);
    host_free(h);
}

TEST(script_require) {
    static const char MAIN[] = "local data = require 'data' local docs = require('docs') local g = { docs = docs } data.loads = (data.loads or 0) + 1 "
                               "function g.new_state() return { n = data.n, loads = data.loads } end function g.on_start(state) end function g.on_stamp(state, stamp) end "
                               "function g.on_draw(state) end function g.on_tick(state, input) state.n = require('data').n + docs.slip.w end return g";
#define FILE_OF(name, text) {name, text, sizeof text - 1}
    ScriptFile files[4] = {FILE_OF("docs.lua", "local data = require 'data' return { slip = { w = data.n, h = 20 } }"), {"main.lua", MAIN, sizeof MAIN - 1},
                           FILE_OF("data.lua", "return { n = 10 }"), FILE_OF("extra.lua", "return true")};
    static DocSet docs;
    Host *h = host_new(1);
    Script *s = h->s;
    CHECK(script_load(s, files, 4, &docs) && script_start(s) && tick(s));
    CHECK_EQ(docs.docs[0].w, 10);
    CHECK(load(s, GAME("if state.n ~= 20 or state.loads ~= 1 then error('n is ' .. state.n) end")) && tick(s));   // data.lua ran once

    static const struct { ScriptFile file; const char *error; } bad[] = {
        {FILE_OF("data.lua", "return require 'docs'"), "docs.lua:1: data.lua requires docs.lua requires data.lua: files cannot require each other in a circle"},
        {FILE_OF("data.lua", "return require 'data'"), "data.lua requires data.lua"},
        {FILE_OF("data.lua", "return require 'gone'"), "data.lua:1: there is no gone.lua in the game folder"},
        {FILE_OF("data.lua", "return require 'foes/imp'"), "data.lua:1: there is no foes/imp.lua in the game folder: .lua files lie beside main.lua or in things/"},
        {FILE_OF("data.lua", "return require 'os'"), "there is no os.lua"},
        {FILE_OF("data.lua", "return require 'docs.lua'"), "leave out .lua"},
        {FILE_OF("data.lua", "local n = 10"), "data.lua returns nothing: end it with return"},
        {FILE_OF("data.lua", "return { n = 10 "), "data.lua:1:"},
        {FILE_OF("data.lua", ""), "data.lua returns nothing"},
        {FILE_OF("extra.lua", "\nreturn nope"), "extra.lua:2: variable 'nope' not declared"},   // also when nobody needs the file
        {FILE_OF("extra.lua", "\nerror('stop')"), "extra.lua:2: stop"},
        {FILE_OF("docs.lua", "return { slip = { w = 1 } }"), "document \"slip\": h is missing"},
    };
    CHECK(script_load(s, files, 4, &docs));
    for (size_t i = 0; i < sizeof bad / sizeof *bad; i++) {
        ScriptFile set[4];
        for (int k = 0; k < 4; k++) set[k] = strcmp(files[k].name, bad[i].file.name) == 0 ? bad[i].file : files[k];
        CHECK(!script_load(s, set, 4, &docs));
        CHECK(says(s, bad[i].error));
        CHECK_EQ(docs.docs[0].w, 10);
        CHECK(tick(s));   // the old set still runs as a whole
    }
    CHECK(!script_load(s, files, 1, NULL));
    CHECK(says(s, "there is no main.lua"));
    CHECK(!script_load(s, (ScriptFile[]){files[1], files[1]}, 2, NULL));
    CHECK(says(s, "twice"));
    CHECK(load(s, "pcall(require, 'gone') " GAME("require 'main'")) && tick(s));   // a caught error leaves nothing behind

    char name[SCRIPT_NAME_MAX + 1];
    size_t at = 0;
    ScriptFile scan = FILE_OF("main.lua", "local a = require \"one\"\nrequire('two') my_require 'no' require(x) require 'three");
    CHECK(script_next_require(&scan, &at, name) && strcmp(name, "one.lua") == 0);
    CHECK(script_next_require(&scan, &at, name) && strcmp(name, "two.lua") == 0);
    CHECK(!script_next_require(&scan, &at, name));
    host_free(h);
}

TEST(script_docs) {
#define DOCS(docs) "local g = { docs = { " docs " } } function g.new_state() return { n = 0 } end function g.on_start(state) end " \
                   "function g.on_stamp(state, stamp) end function g.on_draw(state) end function g.on_tick(state, input) end return g"
    static DocSet docs;
    static GameFiles files;
    Host *h = host_new(1);
    Script *s = h->s;
    game_files_read(&files, "samples/switchboard");
    CHECK(script_load(s, files.files, files.count, &docs));
    CHECK(docs.doc_count >= 1);
    for (uint32_t i = 1; i < docs.doc_count; i++) CHECK(strcmp(docs.docs[i - 1].name, docs.docs[i].name) < 0);
    game_files_free(&files);

    CHECK(script_load(s, &(ScriptFile){"main.lua", DOCS("zoo = { w = 10, h = 20 }, slip = { w = 620, h = 300, items = { { text = 'INCOMING', x = 40, y = 41, size = 28 }, "
          "{ field = 'request', x = 40, y = 110, size = 32, width = 540 }, { region = 'person', value = -3, x = 0, y = 0, w = 620, h = 300 }, { region = 'plain', x = 1, y = 2, w = 3, h = 4 } } }"),
          strlen(DOCS("zoo = { w = 10, h = 20 }, slip = { w = 620, h = 300, items = { { text = 'INCOMING', x = 40, y = 41, size = 28 }, "
          "{ field = 'request', x = 40, y = 110, size = 32, width = 540 }, { region = 'person', value = -3, x = 0, y = 0, w = 620, h = 300 }, { region = 'plain', x = 1, y = 2, w = 3, h = 4 } } }"))}, 1, &docs));
    CHECK_EQ(docs.doc_count, 2);
    const DocDef *slip = &docs.docs[0];
    CHECK(strcmp(slip->name, "slip") == 0 && slip->hash == hash_name("slip") && slip->w == 620 && slip->h == 300 && slip->item_count == 4);
    CHECK(strcmp(docs.docs[1].name, "zoo") == 0 && docs.docs[1].item_count == 0);
    const DocItem *item = &docs.items[slip->first_item];
    CHECK(item[0].kind == DOC_TEXT && strcmp(item[0].text, "INCOMING") == 0 && item[0].x == 40 && item[0].y == 41 && item[0].size == 28 && item[0].w == 0);
    CHECK(item[1].kind == DOC_FIELD && strcmp(item[1].text, "request") == 0 && item[1].w == 540);
    CHECK(item[2].kind == DOC_REGION && strcmp(item[2].text, "person") == 0 && item[2].value == -3 && item[2].w == 620 && item[2].h == 300);
    CHECK(item[3].kind == DOC_REGION && item[3].value == 0);
    CHECK((const char *)item[3].text > docs.strings && item[3].text < docs.strings + docs.string_bytes);   // in the caller's copy

    static const char *const bad[][2] = {
        {DOCS("5"), "game.docs: the name of a document must be a text"},
        {DOCS("slip = 5"), "document \"slip\": must be a table"},
        {DOCS("slip = { w = 10 }"), "document \"slip\": h is missing"},
        {DOCS("slip = { w = 10, h = 0 }"), "document \"slip\": h must be from 1 to 8192, got 0"},
        {DOCS("slip = { w = 10, h = 10.5 }"), "document \"slip\": h must be a whole number, got 10.5"},
        {DOCS("slip = { w = 10, h = '10' }"), "document \"slip\": h must be a whole number, got a string"},
        {DOCS("slip = { w = 10, h = 10, colour = 1 }"), "document \"slip\": unknown key \"colour\""},
        {DOCS("slip = { w = 10, h = 10, items = 5 }"), "items must be a list"},
        {DOCS("slip = { w = 10, h = 10, items = { x = 1 } }"), "items must be a list without gaps"},
        {DOCS("slip = { w = 10, h = 10, items = { 1 } }"), "document \"slip\", item 1: must be a table"},
        {DOCS("slip = { w = 100, h = 100, items = { { x = 1, y = 1, size = 9 } } }"), "document \"slip\", item 1: needs exactly one of text, field, region, box, line and picture"},
        {DOCS("slip = { w = 100, h = 100, items = { { text = 'a', field = 'b', x = 1, y = 1, size = 9 } } }"), "needs exactly one of"},
        {DOCS("slip = { w = 100, h = 100, items = { { text = 'a', x = 1, y = 1, size = 9 }, { text = 'Hi', x = 1, y = 1, sise = 9 } } }"), "document \"slip\", item 2 (text \"Hi\"): unknown key \"sise\""},
        {DOCS("slip = { w = 100, h = 100, items = { { text = 'Hi', x = 1, y = 92, size = 9 } } }"), "ends at y = 101, outside its paper, which is 100 high"},
        {DOCS("slip = { w = 100, h = 100, items = { { text = 'Hi', x = -1, y = 9, size = 9 } } }"), "x must be from 0 to 100, got -1"},
        {DOCS("slip = { w = 100, h = 100, items = { { region = 'r', x = 1, y = 1, w = 100, h = 9 } } }"), "item 1 (region \"r\"): ends at x = 101, outside its paper"},
        {DOCS("slip = { w = 100, h = 100, items = { { region = 'r', x = 1, y = 1, w = 10, h = 9, value = 'x' } } }"), "value must be a whole number, got a string"},
        {DOCS("slip = { w = 100, h = 100, items = { { field = '', x = 1, y = 1, size = 9 } } }"), "field must not be empty"},
        {DOCS("slip = { w = 100, h = 100, items = { { field = 'a', x = 1, y = 1, size = 9 }, { field = 'a', x = 1, y = 20, size = 9 } } }"), "item 2 (field \"a\"): this field is already on the document"},
        {DOCS("slip = { w = 100, h = 100, items = { { text = '\\xff', x = 1, y = 1, size = 9 } } }"), "not valid UTF-8"},
        {DOCS("costarring = { w = 1, h = 1 }, liquid = { w = 1, h = 1 }"), "document \"liquid\": please rename it"},   // a known FNV-1a collision
    };
    for (size_t i = 0; i < sizeof bad / sizeof *bad; i++) {
        CHECK(!script_load(s, &(ScriptFile){"main.lua", bad[i][0], strlen(bad[i][0])}, 1, &docs));
        CHECK(says(s, bad[i][1]));
        CHECK(strncmp(script_error(s), "main.lua: ", 10) == 0);
        CHECK_EQ(docs.doc_count, 2);
    }
    static const char LIMITS[] = "local d = { } for i = 1, %d do d['doc' .. i] = { w = 9, h = 9 } end local items = {} for i = 1, %d do items[i] = { text = string.rep('x', %d), x = 1, y = 1, size = 9 } end "
                                 "d.doc1.items = items d.doc1.w = 100 d.doc1.h = 100 local g = { docs = d } function g.new_state() return { } end function g.on_start(state) end "
                                 "function g.on_stamp(state, stamp) end function g.on_draw(state) end function g.on_tick(state, input) end return g";
    static const struct { int docs, items, bytes; const char *error; } limits[] = {
        {128, 4096, 10, NULL}, {129, 1, 10, "more than 128 documents"}, {1, 4097, 10, "more than 4096 items"}, {1, 300, 1023, "more than 256 KiB"}, {1, 1, 1024, "text is 1024 bytes long, the limit is 1023"}, {1, 1, 1023, NULL}};
    for (size_t i = 0; i < sizeof limits / sizeof *limits; i++) {
        char text[1024];
        snprintf(text, sizeof text, LIMITS, limits[i].docs, limits[i].items, limits[i].bytes);
        CHECK_EQ(script_load(s, &(ScriptFile){"main.lua", text, strlen(text)}, 1, &docs), limits[i].error == NULL);
        if (limits[i].error) CHECK(says(s, limits[i].error));
    }
    host_free(h);
}

TEST(script_reads_the_stamps_of_a_game) {
#define STAMPS(stamps, more) "local g = { docs = {}, " stamps " } function g.new_state() return { n = 0 } end function g.on_start(state) end " more " function g.on_draw(state) end function g.on_tick(state, input) end return g"
#define ON_STAMP "function g.on_stamp(state, stamp) end"
    static DocSet docs;
    Host *h = host_new(3);
    const char *good = STAMPS("stamps = { yes = {}, connect = { text = 'CONNECT', color = 0x226E42EB, frame = 'double' }, big = { size = 60, key = 1, w = 300 }, refuse = {}, last = { key = 9, h = 40, frame = 'none' } }", ON_STAMP);
    CHECK(script_load(h->s, &(ScriptFile){"main.lua", good, strlen(good)}, 1, &docs));
    CHECK_EQ(docs.stamp_count, 5);
    static const struct { const char *name, *text; int key, w, h, size, frame; uint32_t color; } WANT[] = {   // by name, and the free keys in the same order
        {"big", "big", 1, 300, 104, 60, FRAME_SINGLE, 0x26335CEB}, {"connect", "CONNECT", 2, 0, 52, 30, FRAME_DOUBLE, 0x226E42EB}, {"last", "last", 9, 0, 40, 30, FRAME_NONE, 0x26335CEB},
        {"refuse", "refuse", 3, 0, 52, 30, FRAME_SINGLE, 0x26335CEB}, {"yes", "yes", 4, 0, 52, 30, FRAME_SINGLE, 0x26335CEB}};
    for (uint32_t i = 0; i < docs.stamp_count && i < 5; i++) {
        const StampDef *s = &docs.stamps[i];
        CHECK(strcmp(s->name, WANT[i].name) == 0 && strcmp(s->text, WANT[i].text) == 0 && s->key == WANT[i].key && s->w == WANT[i].w && s->h == WANT[i].h);
        CHECK(s->size == WANT[i].size && s->frame == WANT[i].frame && s->color == WANT[i].color && s->number > 0);
        CHECK(s->name >= docs.strings && s->name < docs.strings + sizeof docs.strings);      // the copy points into itself
    }
    CHECK(docs.stamps[1].number == TOOL_CONNECT && docs.stamps[3].number == TOOL_REFUSE && docs.stamps[0].number > TOOL_REFUSE);     // as older saves have them

    const char *twelve = STAMPS("stamps = (function() local s = {} for i = 1, 12 do s[string.format('s%02d', i)] = {} end return s end)()", ON_STAMP);
    CHECK(script_load(h->s, &(ScriptFile){"main.lua", twelve, strlen(twelve)}, 1, &docs));
    for (uint32_t i = 0; i < docs.stamp_count; i++) CHECK_EQ(docs.stamps[i].key, i < 9 ? i + 1 : 0);

    static const struct { const char *text, *error; } bad[] = {
        {STAMPS("stamps = 5", ON_STAMP), "main.lua: game.stamps: must be a table, such as { approved ="},
        {STAMPS("stamps = { 'approved' }", ON_STAMP), "game.stamps: every stamp needs a name, such as { approved ="},
        {STAMPS("stamps = { a = 'x' }", ON_STAMP), "stamp \"a\": must be a table"},
        {STAMPS("stamps = { a = { colour = 5 } }", ON_STAMP), "stamp \"a\": unknown key \"colour\""},
        {STAMPS("stamps = { a = { color = -1 } }", ON_STAMP), "stamp \"a\": color must be from 0 to 4294967295, got -1"},
        {STAMPS("stamps = { a = { key = 10 } }", ON_STAMP), "stamp \"a\": key must be from 1 to 9, got 10"},
        {STAMPS("stamps = { a = { key = 2 }, b = { key = 2 } }", ON_STAMP), "stamp \"b\": key is taken by another stamp"},
        {STAMPS("stamps = { a = { frame = 'triple' } }", ON_STAMP), "stamp \"a\": frame must be \"single\", \"double\" or \"none\""},
        {STAMPS("stamps = { a = { text = '' } }", ON_STAMP), "stamp \"a\": text must not be empty"},
        {STAMPS("stamps = { a = { size = 7 } }", ON_STAMP), "stamp \"a\": size must be from 8"},
        {STAMPS("stamps = (function() local s = {} for i = 1, 33 do s['s' .. i] = {} end return s end)()", ON_STAMP), "game.stamps has more than 32 stamps"},
        {STAMPS("stamps = { a = {} }", ""), "main.lua: function on_stamp is missing"},
        {STAMPS("on_draw_under = 5", ""), "main.lua: on_draw_under must be a function"},
    };
    for (size_t i = 0; i < sizeof bad / sizeof *bad; i++) CHECK(!load(h->s, bad[i].text) && says(h->s, bad[i].error));

    // Without stamps nobody needs on_stamp, and whoever has it hears that it does nothing.
    h->rec.last[0] = 0;
    CHECK(load(h->s, STAMPS("x = 1", "")) && !h->rec.last[0]);
    CHECK(load(h->s, STAMPS("x = 1", "\n" ON_STAMP)));
    if (!strstr(h->rec.last, "log qge: main.lua:2: nothing ever calls 'on_stamp': this game has no stamps. Give main.lua some, such as")) { printf("  %s\n", h->rec.last); CHECK(!"the log says so"); }
    host_free(h);
}

TEST(script_reads_the_desk_of_a_game) {
#define DESK(desk) "local g = { docs = {}, " desk " } function g.new_state() return { n = 0 } end function g.on_start(state) end function g.on_draw(state) end function g.on_tick(state, input) end return g"
    static DocSet docs;
    Host *h = host_new(3);
    const char *none = DESK("x = 1"), *good = DESK("desk = { color = 0x112233FF, mat = 0x445566FF, areas = { { name = 'counter', x = 0, y = 1, w = 1920, h = 400, small = 0.4 }, { name = 'tray', x = 9, y = 8, w = 7, h = 6 } } }"),
               *bare = DESK("desk = { mat = false }, on_click = function() end");
    CHECK(script_load(h->s, &(ScriptFile){"main.lua", none, strlen(none)}, 1, &docs));
    CHECK(docs.desk.color == 0x26201DFF && docs.desk.mat == 0x31423CFF && docs.desk.has_mat && docs.desk.area_count == 0 && !docs.hears_hand);
    CHECK(script_load(h->s, &(ScriptFile){"main.lua", bare, strlen(bare)}, 1, &docs) && !docs.desk.has_mat && docs.hears_hand);
    CHECK(script_load(h->s, &(ScriptFile){"main.lua", good, strlen(good)}, 1, &docs));
    CHECK(docs.desk.color == 0x112233FF && docs.desk.mat == 0x445566FF && docs.desk.has_mat && docs.desk.area_count == 2 && !docs.hears_hand);
    const DeskArea *a = docs.desk.areas;
    CHECK(strcmp(a[0].name, "counter") == 0 && a[0].x == 0 && a[0].y == 1 && a[0].w == 1920 && a[0].h == 400 && a[0].share == 102);
    CHECK(strcmp(a[1].name, "tray") == 0 && a[1].x == 9 && a[1].h == 6 && a[1].share == SHARE_ONE && a[1].name > docs.strings && a[1].name < docs.strings + docs.string_bytes);

    static const struct { const char *text, *error; } bad[] = {
        {DESK("desk = 5"), "main.lua: game.desk: must be a table, such as { color ="},
        {DESK("desk = { colour = 5 }"), "game.desk: unknown key \"colour\""},
        {DESK("desk = { color = 'red' }"), "game.desk: color needs a colour, like #ff8800"},
        {DESK("desk = { color = false }"), "game.desk: color must be a whole number, got a boolean"},
        {DESK("desk = { mat = 'none' }"), "game.desk: mat must be false, or a color such as 0x31423CFF"},
        {DESK("desk = { areas = 5 }"), "game.desk: areas must be a list"},
        {DESK("desk = { areas = { counter = {} } }"), "game.desk: areas must be a list without gaps"},
        {DESK("desk = { areas = { 5 } }"), "game.desk, area 1: must be a table, such as { name = \"counter\""},
        {DESK("desk = { areas = { { x = 1, y = 1, w = 1, h = 1 } } }"), "game.desk, area 1: name is missing"},
        {DESK("desk = { areas = { { name = 'a', x = 1, y = 1, w = 0, h = 1 } } }"), "game.desk, area 1: w must be from 1 to 8192, got 0"},
        {DESK("desk = { areas = { { name = 'a', x = 1, y = 1, w = 1, h = 1, small = 0.05 } } }"), "game.desk, area 1: small must be a number from 0.1 to 1"},
        {DESK("desk = { areas = { { name = 'a', x = 1, y = 1, w = 1, h = 1, small = 0 / 0 } } }"), "game.desk, area 1: small must be a number"},
        {DESK("desk = { areas = (function() local t = {} for i = 1, 9 do t[i] = { name = 'a', x = 1, y = 1, w = 1, h = 1 } end return t end)() }"), "game.desk, area 9: a desk has at most 8 areas"},
        {DESK("on_drop = 5"), "main.lua: on_drop must be a function"},
    };
    for (size_t i = 0; i < sizeof bad / sizeof *bad; i++) CHECK(!load(h->s, bad[i].text) && says(h->s, bad[i].error));
    host_free(h);
}

TEST(script_draws_under_the_papers_first) {
    Host *h = host_new(1);
    CHECK(load(h->s, RULES("n = 0", "", "assert(state.n == 0) qge.draw_rect(1, 1, 1, 1, 1)")) && script_start(h->s) && script_draw(h->s));
    CHECK_EQ(h->rec.layers, 1);
    static const char UNDER[] = "local g = { docs = {} } function g.new_state() return { n = 0 } end function g.on_start(state) end function g.on_tick(state) end "
                                "function g.on_draw_under(state) qge.draw_text('under', 1, 2, 30) %s end function g.on_draw(state) %s end return g";
    static const struct { const char *under, *over, *error; } CASES[] = {
        {"", "", NULL}, {"state.n = 1", "", "state.n was changed by on_draw or on_draw_under"}, {"", "state.n = nil", "state was changed by on_draw or on_draw_under"},
        {"qge.random(5)", "", "qge.random is not allowed in on_draw"}, {"error('low')", "", "main.lua:1: low"}, {"", "error('high')", "main.lua:1: high"},
    };
    for (size_t i = 0; i < sizeof CASES / sizeof *CASES; i++) {
        char text[1024];
        snprintf(text, sizeof text, UNDER, CASES[i].under, CASES[i].over);
        CHECK(load(h->s, text) && script_start(h->s));
        const uint64_t before = state_hash(h->s);
        CHECK_EQ(script_draw(h->s), CASES[i].error == NULL);
        CHECK(state_hash(h->s) == before && (!CASES[i].error || says(h->s, CASES[i].error)));
        CHECK(strcmp(h->rec.last, "draw_text under 1 2 30 ffffffff") == 0);
    }
    host_free(h);
}

TEST(script_commit_and_rollback) {
    static uint8_t save[4096];
    Host *h = host_new(3);
    Script *s = h->s;
    CHECK(!script_tick(s, &NO_INPUT) && says(s, "no script is loaded"));
    CHECK(!script_start(s) && says(s, "no script is loaded"));
    CHECK_EQ(script_save(s, save, sizeof save), 0);
    static const char COUNT[] = GAME("state.n = state.n + qge.random(1000)");
    CHECK(load(s, COUNT));
    CHECK(!script_tick(s, &NO_INPUT) && says(s, "no game has been started"));
    CHECK(!script_draw(s));

    // Many calls make one tick: nothing counts before the commit.
    CHECK(script_start(s));
    uint64_t start = state_hash(s);
    CHECK(script_tick(s, &NO_INPUT) && script_tick(s, &NO_INPUT));
    CHECK(state_hash(s) != start);
    script_rollback(s);
    CHECK_EQ(state_hash(s), start);   // the random generator too
    CHECK(tick(s));
    uint64_t one = state_hash(s);
    script_rollback(s);
    CHECK_EQ(state_hash(s), one);

    // Starting and restoring leave a commit behind.
    size_t bytes = script_save(s, save, sizeof save);
    CHECK(script_tick(s, &NO_INPUT));
    CHECK(script_restore(s, save, bytes));
    script_rollback(s);
    CHECK_EQ(state_hash(s), one);
    script_seed(s, 3);
    CHECK(script_start(s));
    script_rollback(s);
    CHECK_EQ(state_hash(s), start);   // the same seed gives the same game as script_create
    script_seed(s, 4);
    script_rollback(s);
    CHECK_EQ(state_hash(s), start);
    script_seed(s, 4);
    CHECK(script_start(s) && tick(s) && state_hash(s) != one);

    // So does loading, with the new fields: the next failed tick must not lose them.
    CHECK(load(s, RULES("n = 0, extra = { 1, 2 }", "if state.extra[2] ~= 2 then error('lost') end error('later')", "")));
    CHECK(tick_fails(s, "later"));
    CHECK(tick_fails(s, "later"));

    // A start that fails leaves no half-made game.
    Host *other = host_new(3);
    CHECK(load(other->s, "local g = { docs = {} } function g.new_state() return { n = 0 } end function g.on_start(state) state.n = qge.random(5) error('no') end "
                         "function g.on_tick() end function g.on_stamp() end function g.on_draw() end return g"));
    CHECK(!script_start(other->s) && says(other->s, "no"));
    script_rollback(other->s);
    CHECK(says(other->s, "main.lua:1: no"));
    CHECK(load(other->s, COUNT) && !script_tick(other->s, &NO_INPUT) && says(other->s, "no game has been started"));
    CHECK(script_start(other->s));
    CHECK_EQ(state_hash(other->s), start);
    host_free(other);
    host_free(h);
}

// The guard counts instructions of Lua. What one instruction can keep a computer busy with for minutes counts, too.
TEST(script_counts_work_inside_functions) {
    static const char *const ENDLESS[] = {
        "('a'):rep(30):find(('a-'):rep(8) .. 'b')",                // 50 million ways to fail, in one call
        "for _ in ('a'):rep(30):gmatch(('a-'):rep(8) .. 'b') do end",
        "local s = ('x'):rep(500000) for i = 1, 2000 do s:find('y', 1, true) end",
        "local s = ('x'):rep(500000) for i = 1, 1000 do local t = s .. i end",
        "local s = ('x'):rep(500000) for i = 1, 1000 do s:upper() end",
        "local t = {} for i = 1, 100 do t[i] = ('x'):rep(3000) end for i = 1, 1000 do table.concat(t) end",
        "local t = {} for i = 1, 20000 do t[i] = i end for i = 1, 40 do table.sort(t) end",
        "while true do pcall(string.find, ('a'):rep(30), ('a-'):rep(8) .. 'b') end",
    };
    static const char *const FINE[] = {                            // far more than a game needs
        "local s, n = ('word 12 '):rep(5000), 0 for w in s:gmatch('%a+ %d+') do n = n + 1 end assert(n == 5000)",
        "local s = '' for i = 1, 500 do s = s .. i .. ',' end assert(#s:gsub('%d', '') == 500)",
        "local t = {} for i = 1, 5000 do t[i] = -i end table.sort(t) assert(t[1] == -5000)",
        "local s = ('x'):rep(100000) for i = 1, 20 do assert(not s:find('y', 1, true)) end",
    };
    Host *h = host_new(1);
    CHECK(load(h->s, GAME("")) && script_start(h->s));
    for (size_t i = 0; i < sizeof ENDLESS / sizeof *ENDLESS; i++) {
        char code[1024];
        snprintf(code, sizeof code, GAME("%s"), ENDLESS[i]);
        CHECK(load(h->s, code));
        if (!tick_fails(h->s, "main.lua:1: script ran too long: is there an endless loop?")) printf("  %s: %s\n", ENDLESS[i], script_error(h->s)), CHECK(false);
        CHECK(load(h->s, GAME("local n = 0 for i = 1, 100000 do n = n + 1 end")) && tick(h->s));      // and the next one has all of its time again
    }
    for (size_t i = 0; i < sizeof FINE / sizeof *FINE; i++) {
        char code[1024];
        snprintf(code, sizeof code, GAME("%s"), FINE[i]);
        CHECK(load(h->s, code) && tick(h->s));
        CHECK(!*script_error(h->s) || !printf("  %s\n", script_error(h->s)));
    }
    host_free(h);
}

TEST(script_full_memory_has_a_line) {
    static const struct { const char *code, *says; } CASES[] = {
        {GAME("\nlocal t = {}\nfor i = 1, 1e9 do\nt[i] = { i, i, i, i }\nend"), "main.lua:4: on_tick ran out of memory"},
        {GAME("\nlocal t = {} for i = 1, 100 do\nt[i] = ('x'):rep(500000 + i) end"), "main.lua:3: on_tick ran out of memory"},
        {GAME("\nlocal function fill(t)\nwhile true do t = { t } end end\nlocal ok = pcall(fill)"), "main.lua:3: on_tick ran out of memory"},     // where it was full, not where the pcall is
    };
    Host *h = host_new(1);
    for (size_t i = 0; i < sizeof CASES / sizeof *CASES; i++) {
        CHECK(load(h->s, CASES[i].code) && script_start(h->s));
        if (!tick_fails(h->s, CASES[i].says)) printf("  %s\n", script_error(h->s)), CHECK(false);
    }
    host_free(h);
}

// A script that fills the memory must not take the editor's next save with it.
TEST(script_survives_full_memory) {
    Host *h = host_new(1);
    Script *s = h->s;
    CHECK(load(s, RULES("n = 0, list = {}", "state.n = state.n + 1 for i = 1, 200 do state.list[i] = { i } end", "")) && script_start(s) && tick(s));
    // Small blocks everywhere, in all sizes a table can have, then a reload that needs large ones.
    CHECK(load(s, GAME("local t = {} while true do t = { t, state.n } end")));
    CHECK(tick_fails(s, "ran out of memory"));
    CHECK(load(s, GAME("local t = '' for i = 1, 14 do t = t .. t .. 'xxxxxxxxxxxxxxxxxxxxxxxxxxxxxx' end if #t < 400000 then error(#t) end")));
    CHECK(tick(s));
    // Kept alive by a file-level local, so only the reserve is left for undoing and loading.
    CHECK(load(s, "local keep = {} " GAME("for i = 1, 20000 do keep = { keep, i } end")));
    int ticks = 0;
    while (ticks < 1000 && script_tick(s, &NO_INPUT) && script_commit(s)) ticks++;
    CHECK(ticks > 2 && ticks < 1000 && says(s, "on_tick ran out of memory"));
    script_rollback(s);
    for (int i = 0; i < 5; i++) {
        CHECK(!script_tick(s, &NO_INPUT));
        script_rollback(s);
    }
    CHECK(load(s, GAME("if state.n ~= 1 or #state.list ~= 200 then error('lost') end")));
    CHECK(tick(s));
    host_free(h);

    char tiny[4096];
    ScriptHost none = {0};
    CHECK(script_create(tiny, sizeof tiny, 1, &none) == NULL);
}

TEST(script_heap_matches_reference) {
    enum { BLOCKS = 3000, BYTES = 4 * 1024 * 1024 };
    typedef struct { uint8_t *p; size_t bytes; uint8_t fill; } Block;
    static Block blocks[BLOCKS];
    uint8_t *memory = malloc(BYTES + 16);
    Heap h;
    heap_init(&h, memory + (-(uintptr_t)memory & 15), BYTES);
    Pcg32 r;
    pcg32_seed(&r, 1, 2);
    uint32_t refusals = 0;
    memset(blocks, 0, sizeof blocks);
    for (uint32_t op = 0; op < 20000; op++) {
        Block *b = &blocks[pcg32_below(&r, BLOCKS)];
        for (size_t i = 0; i < b->bytes; i += 1 + b->bytes / 7) CHECK(b->p[i] == b->fill);
        size_t bytes = pcg32_below(&r, 3) == 0 ? 0 : 1 + pcg32_below(&r, 1u << (4 + pcg32_below(&r, 15)));
        uint8_t *p = heap_realloc(&h, b->bytes ? b->p : NULL, b->bytes, bytes);
        if (!p && bytes) { refusals++; CHECK(bytes > b->bytes); continue; }
        CHECK((uintptr_t)p % 16 == 0);
        for (size_t i = 0; i < bytes && i < b->bytes; i += 1 + b->bytes / 7) CHECK(p[i] == b->fill);
        *b = (Block){p, bytes, (uint8_t)op};
        if (bytes) memset(p, b->fill, bytes);
    }
    CHECK(refusals > 1000);   // it was full, and stayed intact
    for (uint32_t i = 0; i < BLOCKS; i++)
        if (blocks[i].bytes) heap_realloc(&h, blocks[i].p, blocks[i].bytes, 0);
    CHECK_EQ(h.used, 0);
    CHECK(heap_realloc(&h, NULL, 0, HEAP_BLOCK_MAX) && heap_realloc(&h, NULL, 0, HEAP_BLOCK_MAX));   // the pieces are one again
    CHECK(!heap_realloc(&h, NULL, 0, HEAP_BLOCK_MAX + 1) && !heap_realloc(&h, NULL, 0, SIZE_MAX));
    heap_release(&h);
    free(memory);
}

// ---- timings, only for ./check script ----
static double now_us(void) {
    struct timespec t;
    timespec_get(&t, TIME_UTC);
    return (double)t.tv_sec * 1e6 + (double)t.tv_nsec * 1e-3;
}
static int by_size(const void *a, const void *b) {
    double x = *(const double *)a, y = *(const double *)b;
    return (x > y) - (x < y);
}
static void report(const char *what, double *us, int count) {
    qsort(us, (size_t)count, sizeof *us, by_size);
    printf("  %-34s p50 %7.1f us   p99 %7.1f us   max %7.1f us\n", what, us[count / 2], us[count * 99 / 100], us[count - 1]);
}

TEST(script_timings) {
    if (!full_run()) return;
    enum { N = 20000 };
    static double us[N];
    static GameFiles files;
    static Toy world;
    game_files_read(&files, "samples/switchboard");
    world = (Toy){.host = host_new(1), .files = &files};
    Script *s = world.host->s;
    toy_init(&world, 1);
    uint64_t random, state;
    for (int i = 0; i < N; i++) {
        ScriptInput in = kit_input((uint32_t)i);
        double start = now_us();
        CHECK(script_tick(s, &in) && script_commit(s));
        script_hash(s, &random, &state);
        us[i] = now_us() - start;
    }
    report("samples/switchboard/: tick, commit and hash", us, N);
    for (int i = 0; i < 2000; i++) {
        double start = now_us();
        CHECK(world_reload(&world));
        us[i] = now_us() - start;
    }
    report("samples/switchboard/: load all files", us, 2000);
    for (int i = 0; i < N; i++) {
        double start = now_us();
        CHECK(script_draw(s));
        us[i] = now_us() - start;
    }
    report("samples/switchboard/: draw", us, N);
    game_files_free(&files);

    CHECK(load(s, KIT_GAME) && script_start(s));
    for (int i = 0; i < N; i++) {
        ScriptInput in = kit_input((uint32_t)i);
        double start = now_us();
        CHECK(script_tick(s, &in) && script_commit(s));
        us[i] = now_us() - start;
    }
    report("kit game: tick and commit", us, N);
    CHECK(load(s, "local g = { docs = {} } function g.new_state() local d = {} for i = 1, 300 do d[i] = { x = i, y = i, spin = i, kind = 'slip' } end return { d = d } end "
                  "function g.on_start(state) end function g.on_stamp(state, stamp) end function g.on_draw(state) end "
                  "function g.on_tick(state, input) for _, p in ipairs(state.d) do p.x = (p.x + p.spin) % 30720 p.y = (p.y * 3 + 1) % 17280 end end return g") && script_start(s));
    for (int i = 0; i < N; i++) {
        double start = now_us();
        CHECK(script_tick(s, &NO_INPUT) && script_commit(s));
        us[i] = now_us() - start;
    }
    report("300 moving items: tick and commit", us, N);
    for (int i = 0; i < N; i++) {
        CHECK(script_tick(s, &NO_INPUT));
        double start = now_us();
        CHECK(script_commit(s));
        us[i] = now_us() - start;
    }
    report("300 moving items: commit alone", us, N);
    host_free(world.host);
}
