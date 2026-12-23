// A small rule set for the tests and the fuzzer: 16 papers that move and spin by themselves, one of which can be
// held, turned and put on top. Integers only (PRD R2). The game's rules start with the desk in M9.
#ifndef QGE_TOY_RULES_H
#define QGE_TOY_RULES_H
#include "sim/sim.h"
#include <string.h>

enum { TOY_PAPERS = 16, TOY_W = 1920 * 16, TOY_H = 1080 * 16, TOY_REACH = 150 * 16, TOY_GRAB = 1 << 20 };
typedef struct { int32_t x, y; uint16_t angle, id; int16_t spin; uint8_t speed; } ToyPaper;
typedef struct {
    uint32_t tick, typed;
    uint8_t  held;                        // the last paper follows the cursor
    int32_t  grab_x, grab_y;
    Pcg32    random;
    ToyPaper papers[TOY_PAPERS];          // back to front, so their order is part of the state
} Toy;

// ---- one field list for saving, loading and hashing: a field cannot be in one and missing in another ----
typedef struct { uint8_t *to; const uint8_t *from; size_t left, done; uint64_t hash; bool ok; } ToyFields;

static inline void toy_field(ToyFields *f, void *value, size_t bytes) {
    f->hash = hash_bytes(f->hash, value, bytes);
    if (!f->to && !f->from) return;
    if (!f->ok || f->left < bytes) { f->ok = false; return; }
    if (f->to) memcpy(f->to + f->done, value, bytes);
    else memcpy(value, f->from + f->done, bytes);
    f->done += bytes;
    f->left -= bytes;
}
#define TOY_FIELD(f, value) toy_field((f), &(value), sizeof(value))

static inline void toy_random_fields(ToyFields *f, Toy *t) {
    TOY_FIELD(f, t->random.state);
    TOY_FIELD(f, t->random.inc);
}
static inline void toy_paper_fields(ToyFields *f, Toy *t) {
    for (int i = 0; i < TOY_PAPERS; i++) {
        ToyPaper *p = &t->papers[i];
        TOY_FIELD(f, p->x);
        TOY_FIELD(f, p->y);
        TOY_FIELD(f, p->angle);
        TOY_FIELD(f, p->id);
        TOY_FIELD(f, p->spin);
        TOY_FIELD(f, p->speed);
    }
}
static inline void toy_hand_fields(ToyFields *f, Toy *t) {
    TOY_FIELD(f, t->tick);
    TOY_FIELD(f, t->typed);
    TOY_FIELD(f, t->held);
    TOY_FIELD(f, t->grab_x);
    TOY_FIELD(f, t->grab_y);
}
static inline void toy_all_fields(ToyFields *f, Toy *t) {
    toy_random_fields(f, t);
    toy_paper_fields(f, t);
    toy_hand_fields(f, t);
}

static inline size_t toy_save(void *state, void *dst, size_t cap) {
    ToyFields f = {.to = dst, .left = cap, .ok = true};
    toy_all_fields(&f, state);
    return f.ok ? f.done : 0;
}

static inline bool toy_load(void *state, const void *src, size_t len) {
    if (!src) return false;
    Toy t = {0};
    ToyFields f = {.from = src, .left = len, .ok = true};
    toy_all_fields(&f, &t);
    if (!f.ok || f.left != 0 || t.held > 1 || (t.random.inc & 1) == 0) return false;
    if (t.grab_x < -TOY_GRAB || t.grab_x > TOY_GRAB || t.grab_y < -TOY_GRAB || t.grab_y > TOY_GRAB) return false;
    uint32_t ids = 0;
    for (int i = 0; i < TOY_PAPERS; i++) {
        const ToyPaper *p = &t.papers[i];
        if (p->x < 0 || p->x > TOY_W || p->y < 0 || p->y > TOY_H || p->id >= TOY_PAPERS) return false;
        ids |= 1u << p->id;
    }
    if (ids != 0xFFFF) return false;
    *(Toy *)state = t;
    return true;
}

static inline uint32_t toy_sections(void *state, SimSection out[SIM_MAX_SECTIONS]) {
    void (*const parts[])(ToyFields *, Toy *) = {toy_random_fields, toy_paper_fields, toy_hand_fields};
    const char *const names[] = {"random", "papers", "hand"};
    for (int i = 0; i < 3; i++) {
        ToyFields f = {.hash = HASH_START};
        parts[i](&f, state);
        out[i] = (SimSection){names[i], f.hash};
    }
    return 3;
}

// ---- the rules ----
static inline void toy_init(void *state, uint64_t seed) {
    Toy *t = state;
    *t = (Toy){0};
    pcg32_seed(&t->random, seed, 16);
    for (int i = 0; i < TOY_PAPERS; i++) {
        ToyPaper *p = &t->papers[i];
        p->id = (uint16_t)i;
        p->x = (int32_t)pcg32_below(&t->random, TOY_W + 1);
        p->y = (int32_t)pcg32_below(&t->random, TOY_H + 1);
        p->angle = (uint16_t)pcg32_below(&t->random, 65536);
    }
}

static inline int32_t toy_clamp(int32_t v, int32_t high) { return v < 0 ? 0 : v > high ? high : v; }

static inline bool toy_step(void *state, const InputFrame *in) {
    Toy *t = state;
    t->tick++;
    uint32_t sticks;
    memcpy(&sticks, &in->move_x, sizeof sticks);
    t->typed = t->typed * 31 + sticks;
    if (!(in->buttons & BUTTON_LEFT)) t->held = 0;
    for (int i = TOY_PAPERS - 1; i >= 0 && !t->held && (in->buttons & BUTTON_LEFT); i--) {   // the topmost one in reach
        ToyPaper p = t->papers[i];
        int32_t dx = p.x - in->cursor_x, dy = p.y - in->cursor_y;
        if (dx < -TOY_REACH || dx > TOY_REACH || dy < -TOY_REACH || dy > TOY_REACH) continue;
        memmove(&t->papers[i], &t->papers[i + 1], (size_t)(TOY_PAPERS - 1 - i) * sizeof p);
        t->papers[TOY_PAPERS - 1] = p;
        t->grab_x = dx;
        t->grab_y = dy;
        t->held = 1;
    }
    ToyPaper *changed = &t->papers[t->tick % TOY_PAPERS];
    changed->spin = (int16_t)((int32_t)pcg32_below(&t->random, 801) - 400);
    changed->speed = (uint8_t)pcg32_below(&t->random, 100);
    for (int i = 0; i < TOY_PAPERS - t->held; i++) {
        ToyPaper *p = &t->papers[i];
        p->angle = (uint16_t)(p->angle + ((in->keys & KEY_LENS) ? -p->spin : p->spin));
        p->x += (cos_q15(p->angle) * p->speed) >> 15;
        p->y += (sin_q15(p->angle) * p->speed) >> 15;
        if (p->x < 0 || p->x > TOY_W) p->angle = (uint16_t)(32768 - p->angle);   // turn back at the edge
        if (p->y < 0 || p->y > TOY_H) p->angle = (uint16_t)-p->angle;
        p->x = toy_clamp(p->x, TOY_W);
        p->y = toy_clamp(p->y, TOY_H);
    }
    if (t->held) {
        ToyPaper *p = &t->papers[TOY_PAPERS - 1];
        p->angle = (uint16_t)(p->angle + input_wheel(in) * 1024);                // 1/64 turn per step
        p->x = toy_clamp(in->cursor_x + t->grab_x, TOY_W);
        p->y = toy_clamp(in->cursor_y + t->grab_y, TOY_H);
    }
    return true;
}

static inline SimRules toy_rules(Toy *t) {
    return (SimRules){.state = t, .init = toy_init, .step = toy_step, .save = toy_save, .load = toy_load, .sections = toy_sections};
}
#endif
