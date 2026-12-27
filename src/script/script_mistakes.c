// A finished game goes on after a mistake: a callback that fails again and again is left out, for that thing, then for its kind.
// Nothing of this is part of the state. It exists only after script_for_player, and with the next room, start or load it is forgotten.
#include "script/script_private.h"
#include <stdio.h>
#include <string.h>

// A tick that fails is undone, so the next one begins in the same state and mostly fails in the same way: ROW in a row are enough. Some
// mistakes come with every second tick, because of what the player holds. Such a one is out when it was most of the ticks for some
// seconds: a failure counts UP and a good tick DOWN. Who fails only while an attack is held down for a moment stays, for a hero without
// on_tick is worse than an attack that does nothing.
enum { ROW = 10, UP = 3, DOWN = 2, MOST = 120, THINGS = 3 };       // THINGS: from so many on it is the kind that is wrong
enum { LONG = 5, HASTE = 3, SHORT_ROW = 2 };                       // LONG: an endless loop costs all of its time each time, so it counts as so many. HASTE: after so many without one good tick two are enough
enum { DRAW_REST = 240 };                                          // so many pictures go by before an on_draw that ran too long is tried again

static const Blame NOBODY = {.kind = -1};
static bool same(const Blame *a, const Blame *b) { return a->kind == b->kind && a->slot == b->slot && a->id == b->id; }

void mistakes_forget(Script *s) { s->mistakes = (Mistakes){.on = s->mistakes.on, .room = s->room_number, .blame = NOBODY, .last = NOBODY, .failed = NOBODY}; }
void script_for_player(Script *s) {
    s->mistakes.on = true;
    mistakes_forget(s);
}

// ---- while a tick runs ----
Blame blame_set(Script *s, Blame who) {
    const Blame before = s->mistakes.blame;
    if (!s->entering) s->mistakes.blame = who;
    return before;
}

bool left_out(const Script *s, Blame who) {
    const Mistakes *m = &s->mistakes;
    if (!m->on || s->entering || m->room != s->room_number) return false;
    if (m->kinds[who.kind] & 1 << who.slot) return true;
    const LeftOut *l = &m->things[who.kind][who.slot];
    for (uint32_t i = 0; i < l->count; i++)
        if (l->id[i] == who.id) return true;
    return false;
}

// What cannot be saved is found when the tick is over, and by then nobody knows who has done it. So the next tries look at the state in
// between, after one callback each: the first half was fine or it was not, and so on.
void callback_over(lua_State *L, Blame who) {
    Script *s = self(L);
    Mistakes *m = &s->mistakes;
    if (!m->on) return;
    const int32_t nth = m->calls++;                                // 0: main.lua alone
    if (nth) m->last = who;
    if (m->looks && nth == m->look_at) {
        m->blame = who;
        m->looking = true;
        write_check(L);
        m->looking = false;
    }
    m->blame = NOBODY;
}

void mistakes_begin(Script *s) { s->mistakes.calls = 0, s->mistakes.last = NOBODY; }

// ---- when it is over ----
void mistakes_note(Script *s, bool overran) {
    Mistakes *m = &s->mistakes;
    m->failed = m->blame;
    m->overran = overran;
    m->found = m->looking;
    m->at_commit = m->looking = false;
}
bool script_overran(const Script *s) { return s->mistakes.overran; }

void mistakes_good_tick(Script *s) {
    Mistakes *m = &s->mistakes;
    uint32_t kept = 0;
    for (uint32_t i = 0; i < m->strike_count; i++) {
        Strike k = m->strikes[i];
        k.row = 0;
        k.score -= DOWN;
        if (k.score > 0) m->strikes[kept++] = k;
    }
    m->strike_count = kept;
    m->haste = 0;
    m->looks = false;
}

static bool enough(Mistakes *m, Blame who, int32_t times) {        // times: how much more it takes than for one thing
    enum { CAP = sizeof m->strikes / sizeof *m->strikes };
    uint32_t i = 0, least = 0;
    for (; i < m->strike_count && !same(&m->strikes[i].who, &who); i++)
        if (m->strikes[i].score < m->strikes[least].score) least = i;
    if (i == m->strike_count) {
        if (i == CAP) i = least;
        else m->strike_count++;
        m->strikes[i] = (Strike){.who = who};
    }
    Strike *k = &m->strikes[i];
    const int32_t weight = m->overran ? LONG : 1;
    k->row += weight;
    k->score += weight * UP;
    if (k->row < (m->haste >= HASTE ? SHORT_ROW : ROW) * times && k->score < MOST * times) return false;
    *k = m->strikes[--m->strike_count];
    return true;
}

static void say_left_out(const Script *s, Blame who, bool all) {
    char text[512];
    if (!s->host.log) return;
    snprintf(text, sizeof text, all ? "qge: %.*s: %s of every %s is left out until the next room" : "qge: %.*s: %s of %s %u is left out until the next room",
             (int)(strcspn(s->error, "\n") < 360 ? strcspn(s->error, "\n") : 360), s->error, callback_name(who.slot), s->kinds.names[who.kind], who.id);
    s->host.log(s->host.ctx, text);
}

// Which callback was the first after which the state could not be saved? True: it is known, and s->mistakes.failed is right.
static bool looked(Mistakes *m) {
    const int32_t end = m->calls - 1;                              // the last one that ran
    if (m->found) {
        m->bad = m->look_at;
    } else if (!m->looks || m->end != end) {                       // the first time, or other callbacks ran than before
        m->looks = true;
        m->end = end;
        m->good = -1;
        m->bad = end;
    } else {
        m->good = m->look_at;
    }
    if (m->good >= m->bad) return false;                           // it came after all of them, with the next room
    const bool known = m->good + 1 == m->bad;
    m->look_at = known ? m->bad : (m->good + m->bad) / 2;
    return known && m->found;
}

Mistake script_mistake(Script *s) {
    Mistakes *m = &s->mistakes;
    if (!m->on) return MISTAKE_OF_MAIN;
    if (m->room != s->room_number) {
        const Mistakes was = *m;
        mistakes_forget(s);
        m->failed = was.failed, m->overran = was.overran, m->at_commit = was.at_commit, m->calls = was.calls;
    }
    if ((m->at_commit || m->found) && !looked(m)) return m->calls > 1 && m->bad > 0 ? MISTAKE_OF_THING : MISTAKE_OF_MAIN;
    const Blame who = m->failed;
    if (who.kind < 0) return MISTAKE_OF_MAIN;
    LeftOut *l = &m->things[who.kind][who.slot];
    const bool all = enough(m, (Blame){.kind = who.kind, .slot = who.slot}, THINGS), one = enough(m, who, 1);
    if (!all && !one) return MISTAKE_OF_THING;
    if (one) say_left_out(s, who, false);
    if (all || l->count + 1 == THINGS) {
        say_left_out(s, who, true);
        m->kinds[who.kind] |= (uint8_t)(1 << who.slot);
    } else {
        l->id[l->count++] = who.id;
    }
    m->haste++;
    m->looks = false;
    return MISTAKE_LEFT_OUT;
}

// ---- pictures ----
bool draw_rests(Script *s, int layer) { return s->mistakes.draw_rest[layer] && s->mistakes.draw_rest[layer]--; }
void draw_failed(Script *s, int layer) { if (s->mistakes.overran) s->mistakes.draw_rest[layer] = DRAW_REST; }
