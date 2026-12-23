// The desk and the game's Lua code as one world: stepped, undone, saved and hashed together.
#include "desk/session.h"
#include <assert.h>
#include <string.h>

enum { SAVE_MAGIC = 0x31534751 };   // "QGS1"

void session_set_error(Session *s, const char *text) {
    size_t n = strlen(text);
    if (n >= sizeof s->error) n = sizeof s->error - 1;
    memcpy(s->error, text, n);
    s->error[n] = 0;
}

// ---- the qge functions ----
static int32_t host_add_paper(void *ctx, const char *doc, int32_t x, int32_t y, int32_t angle) {
    Session *s = ctx;
    return desk_add_paper(&s->desk, &s->docs, doc, x, y, angle, &s->why);
}
static bool host_slide_paper(void *ctx, int32_t id, int32_t x, int32_t y, int32_t ticks) {
    Session *s = ctx;
    return desk_slide_paper(&s->desk, id, x, y, ticks, &s->why);
}
static bool host_remove_paper(void *ctx, int32_t id) {
    Session *s = ctx;
    return desk_remove_paper(&s->desk, id, &s->why);
}
static bool host_set_text(void *ctx, int32_t id, const char *field, const char *text) {
    Session *s = ctx;
    return desk_set_text(&s->desk, &s->docs, id, field, text, &s->why);
}
static void play(Session *s, const char *sound) {
    if (s->sound_count < SOUND_QUEUE) s->sounds[s->sound_count++] = hash_name(sound);
}
static void host_play(void *ctx, const char *sound) { play(ctx, sound); }
static void host_log(void *ctx, const char *text) {
    Session *s = ctx;
    if (s->log) s->log(text);
}
static DrawCommand *command(Session *s, int32_t x, int32_t y, uint32_t rgba, uint32_t text_bytes) {   // NULL when it does not fit
    if (s->command_count == DRAW_COMMANDS || text_bytes > DRAW_TEXT_BYTES - s->command_bytes) {
        if (!s->said_too_much && s->log) s->log("qge: on_draw drew more than 128 things or 8 KiB of text, and the rest is missing");
        s->said_too_much = true;
        return NULL;
    }
    DrawCommand *c = &s->commands[s->command_count++];
    // Scripts write 0xRRGGBBAA, instances keep red in the low byte.
    uint32_t color = rgba >> 24 | (rgba >> 8 & 0xFF00) | (rgba << 8 & 0xFF0000) | rgba << 24;
    *c = (DrawCommand){.x = x, .y = y, .text = -1, .color = color};
    return c;
}
static void host_draw_text(void *ctx, const char *text, int32_t x, int32_t y, int32_t size, uint32_t rgba) {
    Session *s = ctx;
    uint32_t bytes = (uint32_t)strlen(text) + 1;
    DrawCommand *c = command(s, x, y, rgba, bytes);
    if (!c) return;
    c->size = size;
    c->text = (int32_t)s->command_bytes;
    memcpy(s->command_text + s->command_bytes, text, bytes);
    s->command_bytes += bytes;
}
static void host_draw_rect(void *ctx, int32_t x, int32_t y, int32_t w, int32_t h, uint32_t rgba) {
    DrawCommand *c = command(ctx, x, y, rgba, 0);
    if (!c) return;
    c->w = w;
    c->h = h;
}
static const char *host_why(void *ctx) { return ((Session *)ctx)->why; }

// ---- life ----
static size_t script_offset(void) { return (sizeof(Session) + 63) & ~(size_t)63; }
size_t session_bytes(void) { return script_offset() + SCRIPT_MEMORY; }

Session *session_create(void *memory, size_t bytes, uint64_t seed, void (*log)(const char *text)) {
    if (!memory || (uintptr_t)memory % 16 || bytes < session_bytes()) return NULL;
    Session *s = memory;
    memset(s, 0, sizeof *s);
    desk_reset(&s->desk);
    s->log = log;
    s->why = "";
    const ScriptHost host = {
        .ctx = s, .add_paper = host_add_paper, .slide_paper = host_slide_paper, .remove_paper = host_remove_paper,
        .set_text = host_set_text, .play = host_play, .log = host_log, .draw_text = host_draw_text,
        .draw_rect = host_draw_rect, .why = host_why,
    };
    s->script = script_create((uint8_t *)memory + script_offset(), SCRIPT_MEMORY, seed, &host);
    return s->script ? s : NULL;
}

void session_destroy(Session *s) { script_destroy(s->script); }

// The papers as they are now: nothing moves smoothly out of a world that was just replaced.
static void settle(Session *s) {
    memcpy(s->before, s->desk.papers, sizeof s->before);
    s->before_count = s->desk.paper_count;
}

bool session_load_scripts(Session *s, const ScriptFile *files, uint32_t count) {
    if (!script_load(s->script, files, count, &s->docs)) {
        session_set_error(s, script_error(s->script));
        return false;
    }
    s->has_scripts = true;
    s->said_too_much = false;
    if (s->unstarted) return session_start(s, s->seed);
    s->paused = false;
    s->error[0] = 0;
    return true;
}

bool session_start(Session *s, uint64_t seed) {
    assert(s->has_scripts);
    desk_reset(&s->desk);
    s->sound_count = 0;
    s->seed = seed;
    script_seed(s->script, seed);
    bool ok = script_start(s->script);
    if (ok) {
        s->error[0] = 0;
    } else {                              // half a start is no game: nothing of it stays, so the fixed script can be loaded
        session_set_error(s, script_error(s->script));
        script_rollback(s->script);
        desk_reset(&s->desk);
        s->sound_count = 0;
    }
    s->paused = s->unstarted = !ok;
    settle(s);
    return ok;
}

// ---- one tick: input, on_stamp, slides, on_tick (PRD section 7) ----
static bool step(void *state, const InputFrame *in) {
    Session *s = state;
    if (s->paused) return false;
    s->good = s->desk;
    uint32_t sounds = s->sound_count;

    s->desk.tick++;
    ScriptStamp stamp;
    bool stamped = desk_input(&s->desk, &s->docs, in, &stamp);
    if (s->desk.held >= 0 && s->good.held < 0) play(s, "paper");
    if (stamped) play(s, "stamp");
    bool ok = !stamped || script_stamp(s->script, &stamp);
    if (ok) {
        desk_slides(&s->desk);
        ScriptInput mouse = {in->cursor_x >> 4, in->cursor_y >> 4, (in->buttons & ~s->good.buttons_before & BUTTON_LEFT) != 0};
        ok = script_tick(s->script, &mouse) && script_commit(s->script);
    }
    if (!ok) {   // as if the tick had never begun
        session_set_error(s, script_error(s->script));
        script_rollback(s->script);
        s->desk = s->good;
        s->sound_count = sounds;
        s->paused = true;
        return false;
    }
    memcpy(s->before, s->good.papers, sizeof s->before);
    s->before_count = s->good.paper_count;
    return true;
}

static void init(void *state, uint64_t seed) { session_start(state, seed); }

// ---- saving: magic, length of the desk part, desk, script ----
static size_t save(void *state, void *dst, size_t cap) {
    Session *s = state;
    uint8_t *out = dst;
    if (cap < 8 || s->unstarted) return 0;
    size_t desk = desk_save(&s->desk, out + 8, cap - 8);
    if (!desk) return 0;
    uint32_t head[2] = {SAVE_MAGIC, (uint32_t)desk};
    memcpy(out, head, 8);
    size_t script = script_save(s->script, out + 8 + desk, cap - 8 - desk);
    return script ? 8 + desk + script : 0;
}

static bool load(void *state, const void *src, size_t len) {
    Session *s = state;
    const uint8_t *in = src;
    uint32_t head[2];
    if (len < 8) return false;
    memcpy(head, in, 8);
    if (head[0] != SAVE_MAGIC || head[1] > len - 8) return false;
    // The desk goes to the side first, so a damaged script part leaves the running game alone.
    if (!desk_load(&s->loading, in + 8, head[1])) return false;
    if (!script_restore(s->script, in + 8 + head[1], len - 8 - head[1])) return false;
    s->desk = s->loading;
    s->sound_count = 0;
    s->paused = s->unstarted = false;
    s->error[0] = 0;
    settle(s);
    return true;
}

static uint32_t sections(void *state, SimSection out[SIM_MAX_SECTIONS]) {
    Session *s = state;
    uint32_t n = desk_sections(&s->desk, out);
    out[n].name = "random numbers";
    out[n + 1].name = "script state";
    script_hash(s->script, &out[n].hash, &out[n + 1].hash);
    return n + 2;
}

SimRules session_rules(Session *s) {
    return (SimRules){.state = s, .init = init, .step = step, .save = save, .load = load, .sections = sections};
}

const char *session_error(const Session *s) { return s->error; }
void session_notice(Session *s, const char *text) { s->notice = text; }
bool session_paused(const Session *s) { return s->paused; }
const DeskState *session_desk(const Session *s) { return &s->desk; }

uint32_t session_take_sounds(Session *s, uint32_t *names, uint32_t cap) {
    uint32_t n = s->sound_count < cap ? s->sound_count : cap;
    memcpy(names, s->sounds, n * sizeof *names);
    s->sound_count = 0;
    return n;
}

size_t session_describe(Session *s, char *dst, size_t cap) { return script_describe(s->script, dst, cap); }

bool session_drew_text(const Session *s, const char *part) {
    for (uint32_t i = 0; i < s->command_count; i++)
        if (s->commands[i].text >= 0 && strstr(s->command_text + s->commands[i].text, part)) return true;
    return false;
}

// ---- for src/agent: what a command can look at ----
const DocSet *session_docs(const Session *s) { return &s->docs; }
size_t session_script_state(Session *s, void *dst, size_t cap) { return script_save(s->script, dst, cap); }
