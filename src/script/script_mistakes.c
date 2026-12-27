// A finished game goes on after a mistake: a callback that fails again and again is left out for a while, for that thing, then for its kind.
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
// Nothing is left out for good: a hero whose on_tick fails while a key is held would stand still after that. REST ticks later it is tried
// again. When it works it is as whole as ever, and when it fails that has cost one undone tick, and it rests twice as long, MOST_REST in the end.
// Who comes back only to fail at once is no better than before: then the rest goes on where it was.
enum { REST = 60, MOST_REST = 480, AT_ONCE = 45, HURT = 600 };     // HURT: so many ticks without coming back are ten seconds, and the player hears of it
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

// ---- what is left out, and tried again ----
static uint32_t at_of_tried(const Mistakes *m, Blame who) {
    uint32_t i = 0;
    while (i < m->tried_count && !same(&m->tried[i], &who)) i++;
    return i;
}
static bool try_it(Mistakes *m, Blame who) {                       // false: too much is tried already
    const uint32_t i = at_of_tried(m, who);
    if (i == sizeof m->tried / sizeof *m->tried) return false;
    if (i == m->tried_count) m->tried[m->tried_count++] = who;
    return m->ran[i] = true;
}
static LeftOut *out_of(Mistakes *m, Blame who) {                    // NULL: nothing of the kind is, or was, left out here
    const uint8_t place = m->places[who.kind][who.slot];
    return place ? &m->out[place - 1] : NULL;
}
static LeftOut *new_out(Mistakes *m, Blame who) {                  // NULL: a hundred kinds are broken
    enum { CAP = sizeof m->out / sizeof *m->out };
    LeftOut *l = out_of(m, who);
    for (uint32_t i = 0; i < CAP && !l; i++) {
        LeftOut *one = &m->out[i];
        if (one->place && (one->count || one->whole_kind)) continue;
        if (one->place) *one->place = 0;                           // it came back, and is forgotten
        *one = (LeftOut){.place = &m->places[who.kind][who.slot]};
        *one->place = (uint8_t)(i + 1);
        l = one;
    }
    return l;
}
static uint32_t at_of(const LeftOut *l, uint32_t id) {             // l->count: not alone
    uint32_t i = 0;
    while (i < l->count && l->one[i].id != id) i++;
    return i;
}

// The kind is tried with one thing of it, each time with another, and in the first tick with none that failed by itself: when that one is
// well the others are again what they were, and only those that are broken stay out.
static bool kind_rests(Mistakes *m, LeftOut *l, Blame who) {
    if (l->tries) return l->tries != who.id || !try_it(m, (Blame){.kind = who.kind, .slot = who.slot});
    if (m->tick <= l->all.until || m->stumbled) return true;
    if (m->tick == l->all.until + 1 && (who.id <= l->all.id || at_of(l, who.id) < l->count)) return true;
    if (!try_it(m, (Blame){.kind = who.kind, .slot = who.slot})) return true;
    l->tries = l->all.id = who.id;
    return false;
}

bool left_out(Script *s, Blame who) {
    Mistakes *m = &s->mistakes;
    if (!m->on || s->entering || m->room != s->room_number) return false;
    LeftOut *l = out_of(m, who);
    if (!l) return false;
    const uint32_t i = at_of(l, who.id);
    if (!l->whole_kind && i == l->count) return false;
    const Rest *r = l->whole_kind ? &l->all : &l->one[i];
    if (l->whole_kind ? !kind_rests(m, l, who) : (at_of_tried(m, who) < m->tried_count || (m->tick > r->until && !m->stumbled)) && try_it(m, who)) return false;
    m->hurt |= m->tick - r->since >= HURT;                         // it was tried, for no rest is that long, and the game still asks for it
    return true;
}

static void rests(Rest *r, uint32_t now, uint32_t ticks, bool overran) {
    r->rest = overran || ticks > MOST_REST ? MOST_REST : ticks;    // an endless loop takes all of its time in every try
    r->until = now + r->rest;
}
static void fails_again(Mistakes *m, Blame who) {
    LeftOut *l = out_of(m, who);
    if (!l) return;
    const uint32_t i = at_of(l, who.id);
    if (who.id ? i == l->count : !l->whole_kind) return;
    Rest *r = who.id ? &l->one[i] : &l->all;
    rests(r, m->tick, 2 * r->rest, m->overran);
}
static void begins_rest(const Mistakes *m, const LeftOut *l, Rest *r, uint32_t id) {        // id 0: the kind
    const uint32_t ago = m->tick - l->back[!id].tick;
    const bool soon = l->back[!id].tick && l->back[!id].id == id && ago < (m->often ? MOST_REST : AT_ONCE);       // a key that is held down again after a while is a new mistake
    r->since = m->tick;
    rests(r, m->tick, soon ? 2 * l->back[!id].rest : REST, m->overran);
}
static void comes_back(const Script *s, Mistakes *m, Blame who) {
    LeftOut *l = out_of(m, who);
    if (!l) return;
    if (who.id) {
        const uint32_t i = at_of(l, who.id);
        if (i == l->count) return;
        l->back[0].id = who.id, l->back[0].tick = m->tick, l->back[0].rest = l->one[i].rest;
        l->one[i] = l->one[--l->count];
        return;
    }
    l->whole_kind = false;
    l->back[1].tick = m->tick, l->back[1].rest = l->all.rest;
    uint32_t kept = 0;                                             // of those that failed alone, who is still there has its own rest to the end
    for (uint32_t i = 0; i < l->count; i++)
        if (world_index(s->room.world, l->one[i].id) != NO_THING) l->one[kept++] = l->one[i];
    l->count = kept;
}
static void tries_over(Mistakes *m) {
    for (uint32_t i = 0; i < m->tried_count; i++) {
        LeftOut *l = out_of(m, m->tried[i]);
        if (l) l->tries = 0;
    }
    m->tried_count = 0;
    memset(m->ran, 0, sizeof m->ran);
}
// A tick failed in which something was tried again. True: that was why, and now it rests.
static bool try_failed(Mistakes *m) {
    if (!m->tried_count) return false;
    if (!m->at_commit && !m->found) {
        const Blame who = m->failed, kind = {.kind = who.kind, .slot = who.slot};
        const LeftOut *l = who.kind >= 0 ? out_of(m, who) : NULL;
        const bool of_kind = l && l->tries == who.id && at_of_tried(m, kind) < m->tried_count;
        if (who.kind < 0 || (!of_kind && at_of_tried(m, who) == m->tried_count)) {               // somebody else's mistake. Who is tried now goes on, or that one would be counted in every second tick alone
            memset(m->ran, 0, sizeof m->ran);
            return false;
        }
        fails_again(m, of_kind ? kind : who);
    } else {                                                       // the state cannot be saved, and it could before these ran again
        for (uint32_t i = 0; i < m->tried_count; i++) fails_again(m, m->tried[i]);
    }
    tries_over(m);
    return true;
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
void mistakes_tick(Script *s) {
    mistakes_begin(s);
    s->mistakes.tick++;
}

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
    m->looks = m->stumbled = false;
    for (uint32_t i = 0; i < m->tried_count; i++)
        if (m->ran[i]) comes_back(s, m, m->tried[i]);
    tries_over(m);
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
    const LeftOut *l = out_of(m, who);
    const bool known = l && l->back[0].tick && l->back[0].id == who.id && m->tick - l->back[0].tick < MOST_REST;      // it was half of the speed before
    const bool row = k->row >= (m->haste >= HASTE ? SHORT_ROW : ROW) * times;
    if (!row && k->score < (known ? MOST / 4 : MOST) * times) return false;
    m->often = !row;
    *k = m->strikes[--m->strike_count];
    return true;
}

static void say_left_out(Script *s, Blame who, bool all) {              // each once in a room: what comes back and fails again would fill the log
    enum { CAP = sizeof s->mistakes.said / sizeof *s->mistakes.said };
    Mistakes *m = &s->mistakes;
    char text[512];
    if (!s->host.log) return;
    snprintf(text, sizeof text, all ? "qge: %.*s: %s of every %s is left out, and tried again from time to time" : "qge: %.*s: %s of %s %u is left out, and tried again from time to time",
             (int)(strcspn(s->error, "\n") < 360 ? strcspn(s->error, "\n") : 360), s->error, callback_name(who.slot), s->kinds.names[who.kind], who.id);
    const uint32_t hash = hash_name(text);
    for (uint32_t i = 0; i < m->said_count; i++)
        if (m->said[i] == hash) return;
    if (m->said_count == CAP) return;
    m->said[m->said_count++] = hash;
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
    m->stumbled = true;
    if (try_failed(m)) return MISTAKE_LEFT_OUT;
    if ((m->at_commit || m->found) && !looked(m)) return m->calls > 1 && m->bad > 0 ? MISTAKE_OF_THING : MISTAKE_OF_MAIN;
    const Blame who = m->failed;
    if (who.kind < 0) return MISTAKE_OF_MAIN;
    const bool all = enough(m, (Blame){.kind = who.kind, .slot = who.slot}, THINGS), one = enough(m, who, 1);
    if (!all && !one) return MISTAKE_OF_THING;
    LeftOut *l = new_out(m, who);
    if (!l) return MISTAKE_OF_THING;
    if (one) {
        say_left_out(s, who, false);
        if (l->count < THINGS) {
            Rest *r = &l->one[l->count++];
            r->id = who.id;
            begins_rest(m, l, r, who.id);
        }
    }
    if (all || l->count == THINGS) {
        say_left_out(s, who, true);
        l->whole_kind = true;
        l->all.id = who.id;
        begins_rest(m, l, &l->all, 0);
    }
    m->haste++;
    m->looks = false;
    return MISTAKE_LEFT_OUT;
}

bool script_hurt(const Script *s) { return s->mistakes.hurt && s->mistakes.room == s->room_number; }

// ---- pictures ----
bool draw_rests(Script *s, int layer) { return s->mistakes.draw_rest[layer] && s->mistakes.draw_rest[layer]--; }
void draw_failed(Script *s, int layer) { if (s->mistakes.overran) s->mistakes.draw_rest[layer] = DRAW_REST; }
