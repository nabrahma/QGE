#include "sim/sim.h"
#include <assert.h>
#include <string.h>

_Static_assert(__BYTE_ORDER__ == __ORDER_LITTLE_ENDIAN__, "replay files and saves are little-endian");

// ---- the hash ----
static uint32_t take_sections(const SimRules *rules, SimSection out[SIM_MAX_SECTIONS]) {
    uint32_t count = rules->sections(rules->state, out);
    assert(count > 0 && count <= SIM_MAX_SECTIONS);
    return count;
}

uint64_t sim_hash(const SimRules *rules) {
    SimSection s[SIM_MAX_SECTIONS];
    uint32_t count = take_sections(rules, s);
    uint64_t hash = HASH_START;
    for (uint32_t i = 0; i < count; i++) {
        hash = hash_bytes(hash, s[i].name, strlen(s[i].name) + 1);   // with the zero, so "ab"+"c" is not "a"+"bc"
        hash = hash_bytes(hash, &s[i].hash, sizeof s[i].hash);
    }
    return hash;
}

// ---- input ----
// Buttons and keys in one row of bits, for they are treated alike. Not KEY_PAD: nobody presses that.
static uint32_t controls(const InputFrame *in) { return (uint32_t)(in->keys & ~KEY_PAD) << 8 | (in->buttons & 0xFF); }

void input_add(InputQueue *q, const InputFrame *polled) {
    const uint32_t now = controls(polled);
    q->cursor_x = polled->cursor_x;
    q->cursor_y = polled->cursor_y;
    if (!q->clicked) {
        q->next.cursor_x = polled->cursor_x;
        q->next.cursor_y = polled->cursor_y;
        q->clicked = ((now ^ q->held) & 0xFF) != 0;
    }
    if (!q->acted) q->next.keys = polled->keys & KEY_PAD;
    q->acted |= (now & ~q->held) != 0;
    q->pad = polled->keys & KEY_PAD;
    q->again |= now & ~q->held & q->down;                      // pressed, though the next tick already has it down
    q->down |= now;
    q->held = now;
    q->next.buttons = input_buttons(0, input_wheel(&q->next) + input_wheel(polled));
    const int8_t sticks[4] = {polled->move_x, polled->move_y, polled->aim_x, polled->aim_y};
    int8_t *next[2] = {&q->next.move_x, &q->next.aim_x};
    for (int i = 0; i < 2; i++) {
        const bool away = sticks[2 * i] || sticks[2 * i + 1];
        if (away || !q->pushed[i]) memcpy(next[i], sticks + 2 * i, 2);
        q->pushed[i] |= away;
    }
    memcpy(q->sticks, sticks, sizeof sticks);
}

InputFrame input_take(InputQueue *q, uint32_t tick) {
    InputFrame out = q->next;
    const uint32_t down = q->down & ~q->let_go, late = q->down & q->let_go;
    out.tick = tick;
    out.buttons = input_buttons(down & 0xFF, input_wheel(&out));
    out.keys = (uint16_t)(down >> 8 | q->next.keys);
    q->let_go = down & (~q->held | q->again);                  // the rules see it go up before they see it go down once more
    q->down = q->held | q->again | late;
    q->again = 0;
    q->next.cursor_x = q->cursor_x;
    q->next.cursor_y = q->cursor_y;
    q->next.keys = q->pad;
    q->clicked = q->acted = false;
    q->next.buttons = 0;
    memcpy(&q->next.move_x, q->sticks, 2);
    memcpy(&q->next.aim_x, q->sticks + 2, 2);
    q->pushed[0] = q->pushed[1] = false;
    return out;
}

// ---- real time to ticks ----
// `time` and `part` are what a picture still has to give, in nanoseconds and in 1/60,000 of one. `left` is how much of the next tick is
// done: a tick is 10^15, and that is what 1/60 s at full speed gives. So at full speed nothing is ever rounded, and slow ticks come at
// most 1/60,000 ns late, which does not add up: what a tick took too much is there for the next one.
enum { TIME_PARTS = SIM_HZ * SIM_PACE, SECOND_NS = 1000000000 };
#define TICK_PARTS ((uint64_t)SECOND_NS * SIM_PACE * SIM_PACE)

void sim_clock_add(SimClock *c, uint64_t elapsed_ns) {
    c->time = elapsed_ns;
    c->part = c->steps = 0;
}

bool sim_clock_tick(SimClock *c, uint32_t pace) {
    assert(pace > 0 && pace <= SIM_PACE);
    const uint64_t need = (TICK_PARTS - c->left + pace - 1) / pace, need_ns = need / TIME_PARTS;
    const uint32_t need_part = (uint32_t)(need % TIME_PARTS);
    if (c->steps < SIM_MAX_STEPS_PER_FRAME && (c->time > need_ns || (c->time == need_ns && c->part >= need_part))) {
        c->time -= need_ns + (c->part < need_part);
        c->part = c->part + (c->part < need_part ? TIME_PARTS : 0) - need_part;
        c->left = c->left + need * pace - TICK_PARTS;
        c->steps++;
        return true;
    }
    // The picture comes first. Whole ticks are only left over when it ran as many as it may. In two pieces, so no input can overflow.
    const uint64_t seconds = c->time / SECOND_NS * SIM_HZ * pace;
    const uint64_t parts = c->left + seconds % SIM_PACE * (TICK_PARTS / SIM_PACE) + (c->time % SECOND_NS * TIME_PARTS + c->part) * pace;
    c->dropped_ticks += seconds / SIM_PACE + parts / TICK_PARTS;
    c->left = parts % TICK_PARTS;
    c->time = c->part = 0;
    return false;
}

float sim_clock_alpha(const SimClock *c) { return (float)(c->left / (SIM_PACE * SIM_PACE)) / (float)SECOND_NS; }

uint32_t sim_clock_advance(SimClock *c, uint64_t elapsed_ns, float *alpha) {
    uint32_t ticks = 0;
    sim_clock_add(c, elapsed_ns);
    while (sim_clock_tick(c, SIM_PACE)) ticks++;
    if (alpha) *alpha = sim_clock_alpha(c);
    return ticks;
}

// ---- replay files ----
// file       "QGER", version u32, then segments until the end
// segment    seed u64, ticks u32, checkpoints u32, save bytes u32, sections u32, section names 32 bytes each,
//            the save with zeros up to a multiple of 8, checkpoint, then blocks of up to 60 InputFrames, each followed by a checkpoint
// checkpoint one u64 hash per section
// The first checkpoint is the state right after loading the save. Only the last block may be shorter than 60
// ticks, and it has no checkpoint when another segment follows: by then the old state is gone. Every part is a
// multiple of 8 bytes long, so rules may read their save through a cast.
enum {
    REPLAY_MAGIC = 0x52454751,   // "QGER"
    REPLAY_VERSION = 1,
    FILE_HEADER = 8,
    SEGMENT_HEADER = 24,
    NAME_BYTES = 32,
};
typedef struct { uint64_t seed; uint32_t ticks, checkpoints, save_bytes, sections; } Segment;
_Static_assert(sizeof(Segment) == SEGMENT_HEADER, "written and read whole, so it must have no padding");

static size_t padded(size_t bytes) { return (bytes + 7) & ~(size_t)7; }
static uint32_t checkpoints_for(uint32_t ticks, bool last) { return ticks / SIM_HASH_EVERY + (last && ticks % SIM_HASH_EVERY != 0); }

static void name_field(const SimSection *s, char out[NAME_BYTES]) {   // padded with zeros
    size_t length = strlen(s->name);
    assert(length > 0 && length < NAME_BYTES);
    memset(out, 0, NAME_BYTES);
    memcpy(out, s->name, length);
}

static bool put(ReplayWriter *w, const void *src, size_t bytes) {
    if (w->full || w->cap - w->len < bytes) { w->full = true; return false; }
    memcpy(w->buf + w->len, src, bytes);
    w->len += bytes;
    return true;
}

static bool put_checkpoint(ReplayWriter *w, const SimSection *s, uint32_t count) {
    for (uint32_t i = 0; i < count; i++) put(w, &s[i].hash, sizeof s[i].hash);
    return !w->full;
}

// Fills in the counts that were not known when the segment began.
static void close_segment(ReplayWriter *w, bool last) {
    Segment seg;
    memcpy(&seg, w->buf + w->segment, sizeof seg);
    seg.ticks = w->ticks;
    seg.checkpoints = checkpoints_for(w->ticks, last);
    memcpy(w->buf + w->segment, &seg, sizeof seg);
}

void replay_begin(ReplayWriter *w, void *buf, size_t cap) {
    *w = (ReplayWriter){.buf = buf, .cap = cap};
    const uint32_t header[2] = {REPLAY_MAGIC, REPLAY_VERSION};
    put(w, header, sizeof header);
}

bool replay_segment(ReplayWriter *w, const SimRules *rules, uint64_t seed) {
    if (w->full) return false;
    if (w->segment) close_segment(w, false);
    SimSection s[SIM_MAX_SECTIONS];
    Segment seg = {.seed = seed, .sections = take_sections(rules, s)};
    w->segment = w->len;
    w->ticks = 0;
    if (!put(w, &seg, sizeof seg)) return false;
    for (uint32_t i = 0; i < seg.sections; i++) {
        char name[NAME_BYTES];
        name_field(&s[i], name);
        put(w, name, sizeof name);
    }
    size_t saved = w->full ? 0 : rules->save(rules->state, w->buf + w->len, w->cap - w->len);
    if (saved == 0 || saved > UINT32_MAX) { w->full = true; return false; }
    seg.save_bytes = (uint32_t)saved;
    memcpy(w->buf + w->segment, &seg, sizeof seg);
    w->len += saved;
    put(w, (const uint8_t[8]){0}, padded(saved) - saved);
    return put_checkpoint(w, s, seg.sections);
}

bool replay_tick(ReplayWriter *w, const SimRules *rules, const InputFrame *in) {
    assert(w->segment || w->full);   // replay_segment comes first
    if (w->ticks == UINT32_MAX || !put(w, in, sizeof *in)) { w->full = true; return false; }
    if (++w->ticks % SIM_HASH_EVERY != 0) return true;
    SimSection s[SIM_MAX_SECTIONS];
    return put_checkpoint(w, s, take_sections(rules, s));
}

size_t replay_end(ReplayWriter *w, const SimRules *rules) {
    if (w->full || !w->segment) return 0;
    if (w->ticks % SIM_HASH_EVERY != 0) {
        SimSection s[SIM_MAX_SECTIONS];
        if (!put_checkpoint(w, s, take_sections(rules, s))) return 0;
    }
    close_segment(w, true);
    return w->len;
}

// ---- checking a replay ----
typedef struct { const uint8_t *at; size_t left; } Reader;

static const uint8_t *skip(Reader *r, size_t bytes) {   // NULL when the file is too short
    if (r->left < bytes) return NULL;
    const uint8_t *p = r->at;
    r->at += bytes;
    r->left -= bytes;
    return p;
}

// Small text helpers, because <stdio.h> is off limits here. Text that does not fit is cut off.
static void say(ReplayResult *r, const char *text) {
    size_t at = strlen(r->message), room = sizeof r->message - 1 - at, n = strlen(text);
    memcpy(r->message + at, text, n < room ? n : room);
}
static void say_number(ReplayResult *r, uint64_t n) {
    char digits[21] = {0}, *p = digits + 20;
    do *--p = (char)('0' + n % 10); while (n /= 10);
    say(r, p);
}

static ReplayResult refuse(ReplayResult r, uint32_t segment, const char *why) {
    say(&r, "segment ");
    say_number(&r, segment);
    say(&r, ": ");
    say(&r, why);
    return r;
}

// Compares the state with a checkpoint in the file. On a difference it names the first section that is wrong.
static bool checkpoint_ok(ReplayResult *r, const SimRules *rules, const uint8_t *hashes, uint32_t segment) {
    SimSection s[SIM_MAX_SECTIONS];
    uint32_t count = take_sections(rules, s);
    for (uint32_t i = 0; i < count; i++) {
        uint64_t want;
        memcpy(&want, hashes + i * sizeof want, sizeof want);
        if (s[i].hash == want) continue;
        r->bad_tick = (uint32_t)r->ticks;
        memcpy(r->bad_section, s[i].name, strlen(s[i].name));
        say(r, "after tick ");
        say_number(r, r->ticks);
        say(r, " (segment ");
        say_number(r, segment);
        say(r, ") the section \"");
        say(r, s[i].name);
        say(r, "\" differs from the recording");
        return false;
    }
    return true;
}

ReplayResult replay_verify(const void *file, size_t len, const SimRules *rules) {
    ReplayResult r = {0};
    Reader in = {file, len};
    uint32_t header[2] = {0};
    const uint8_t *p = skip(&in, FILE_HEADER);
    if (p) memcpy(header, p, sizeof header);
    if (header[0] != REPLAY_MAGIC) { say(&r, "this is not a replay file"); return r; }
    if (header[1] != REPLAY_VERSION) { say(&r, "this replay has another file version"); return r; }

    uint32_t number = 0;
    do {
        // Everything about a segment is checked before any of it is used.
        number++;
        Segment seg;
        if (!(p = skip(&in, sizeof seg))) return refuse(r, number, "the file ends early");
        memcpy(&seg, p, sizeof seg);
        SimSection s[SIM_MAX_SECTIONS];
        if (seg.sections == 0 || seg.sections > SIM_MAX_SECTIONS) return refuse(r, number, "wrong number of sections");
        const size_t hash_size = seg.sections * sizeof(uint64_t);
        const uint8_t *names = skip(&in, (size_t)seg.sections * NAME_BYTES);
        const uint8_t *save = names ? skip(&in, padded(seg.save_bytes)) : NULL;
        const uint8_t *start = save ? skip(&in, hash_size) : NULL;
        const uint64_t body = (uint64_t)seg.ticks * sizeof(InputFrame) + (uint64_t)seg.checkpoints * hash_size;   // below 2^39
        Reader ticks = {in.at, (size_t)body};
        if (!start || !skip(&in, (size_t)body)) return refuse(r, number, "the file ends early");
        if (seg.checkpoints != checkpoints_for(seg.ticks, in.left == 0)) return refuse(r, number, "wrong number of checkpoints");

        rules->init(rules->state, seg.seed);
        if (!rules->load(rules->state, save, seg.save_bytes)) return refuse(r, number, "its start state does not load");
        if (take_sections(rules, s) != seg.sections) return refuse(r, number, "recorded with other sections");
        for (uint32_t i = 0; i < seg.sections; i++) {
            char name[NAME_BYTES];
            name_field(&s[i], name);
            if (memcmp(names + i * NAME_BYTES, name, sizeof name) != 0) return refuse(r, number, "recorded with other sections");
        }
        if (!checkpoint_ok(&r, rules, start, number)) return r;

        for (uint32_t i = 1; i <= seg.ticks; i++) {
            InputFrame frame;
            memcpy(&frame, skip(&ticks, sizeof frame), sizeof frame);
            r.ticks++;
            if (!rules->step(rules->state, &frame)) {
                r.bad_tick = (uint32_t)r.ticks;
                say(&r, "tick ");
                say_number(&r, r.ticks);
                say(&r, " (segment ");
                say_number(&r, number);
                say(&r, ") failed, but it worked in the recording");
                return r;
            }
            bool check = i % SIM_HASH_EVERY == 0 || (i == seg.ticks && in.left == 0);
            if (check && !checkpoint_ok(&r, rules, skip(&ticks, hash_size), number)) return r;
        }
    } while (in.left);
    r.ok = true;
    say(&r, "replayed ");
    say_number(&r, r.ticks);
    say(&r, " ticks without a difference");
    return r;
}
