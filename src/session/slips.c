// What a session does about the mistakes of a finished game, beside what the script leaves out by itself (script_mistake): a click, a print
// or a paper put down that fails again and again is dropped, and the log hears of every mistake once.
#include "session/inner.h"
#include <string.h>

// A failed tick gives back the button as it was, so the same click comes again with the next one, and would for ever. LONG: a tick that used
// up all of its time or memory counts as so many, for somebody waits for each of them.
enum { TRIES = 10, LONG = 5, LONG_FAILURE = 12 };
enum { LOST = 60 };                                                // so many ticks of a room are a second in which the game stood still

void slips_forget(Session *s) {
    s->slips = (Slips){0};
    s->failures = 0;
}

void slips_say(Session *s, const char *text) {
    Slips *m = &s->slips;
    enum { CAP = sizeof m->said / sizeof *m->said };
    const uint32_t hash = hash_name(text);
    for (uint32_t i = 0; i < m->said_count; i++)
        if (m->said[i] == hash) return;
    if (m->said_count == CAP || !s->log) return;                   // the first mistakes say more than the hundredth
    m->said[m->said_count++] = hash;
    s->log(text);
}

static void see_room(Session *s) {                                 // each room has a count of its own
    Slips *m = &s->slips;
    if (m->room == script_room(s->script)) return;
    m->room = script_room(s->script);
    m->bad_count = m->lost = 0;
    m->hurt = false;
}

static bool known(const Slips *m, uint32_t what) {
    for (uint32_t i = 0; i < m->bad_count; i++)
        if (m->bad[i] == what) return true;
    return false;
}

static uint32_t part(uint32_t h, const char *name, int32_t x, int32_t y) {                 // a place without a name counts as one with those around it
    const int32_t at[2] = {name ? 0 : x >> 5, name ? 0 : y >> 5};
    return (uint32_t)hash_bytes(hash_bytes(h + 1, name ? name : "", name ? strlen(name) : 0), at, sizeof at);
}

// Before the script hears of it. What was tried often enough did not happen: no ink, no click.
void slips_hand(Session *s, bool *stamped, const ScriptStamp *stamp, Press *ended) {
    Slips *m = &s->slips;
    m->hand = 0;
    if (!s->for_player || (!*stamped && !ended->flags)) return;
    ScriptStamp click;
    ScriptPaper paper;
    see_room(s);
    uint32_t what = *stamped ? part(1, stamp->art, 0, 0) : 0;
    if (*stamped) what = part(part(what, stamp->doc ? stamp->doc : "", 0, 0), stamp->region, stamp->x, stamp->y);
    switch (desk_let_go(&s->desk, &s->docs, ended, &click, &paper)) {
    case HAND_CLICK: what = part(part(what + 2, click.doc ? click.doc : "", 0, 0), click.region, click.x, click.y); break;
    case HAND_DROP: what = part(part(what + 3, paper.doc ? paper.doc : "", 0, 0), paper.area, paper.x, paper.y); break;
    case HAND_NOTHING: if (!*stamped) return;
    }
    m->hand = what | 1;                                            // 0 is nothing
    m->did = *stamped ? "print" : ended->flags & PRESS_MOVED ? "paper put down" : "click";
    if (!m->drops) return;
    if (*stamped) {
        memcpy(s->desk.stamps, s->good.stamps, sizeof s->desk.stamps);
        s->desk.stamp_count = s->good.stamp_count;
        s->desk.stamps_refused = s->good.stamps_refused;
    }
    *stamped = false;
    *ended = (Press){0};
}

// After a tick that failed and is undone.
void slips_failed(Session *s) {
    Slips *m = &s->slips;
    const bool overran = script_overran(s->script);
    if (s->failures < UINT32_MAX - LONG_FAILURE - 1) s->failures += overran ? LONG_FAILURE : 1;
    if (!s->for_player) return;
    see_room(s);
    if (m->lost < LOST) m->lost += overran ? LONG_FAILURE : 1;
    slips_say(s, s->error);
    const Mistake mistake = script_mistake(s->script);
    if (mistake == MISTAKE_LEFT_OUT) s->failures = 0;
    if (mistake != MISTAKE_OF_MAIN || !m->hand || m->drops) return;
    // Nobody can say whether the click is to blame or on_tick, which would have failed without it. Without the click one sees.
    m->tries += overran ? LONG : 1;
    const bool again = known(m, m->hand);                          // the same one was dropped before in this room
    if (m->tries < TRIES && !again) return;
    m->drops = true;
    s->failures = 0;
    if (again) return;
    if (m->bad_count < sizeof m->bad / sizeof *m->bad) m->bad[m->bad_count++] = m->hand;
    const char *const parts[] = {"qge: ", s->error, ": this ", m->did, " is dropped"};
    char text[480];
    size_t n = 0;
    for (int i = 0; i < 5; i++)                                    // of the mistake its first line, and always the end of the sentence
        for (const char *c = parts[i]; *c && *c != '\n' && n < (i == 1 ? 400 : sizeof text - 1); c++) text[n++] = *c;
    text[n] = 0;
    if (s->log) s->log(text);
}

// Only a game that goes on is hurt. The other one ends on the page of its own.
void slips_good(Session *s) {
    if (s->for_player) {
        see_room(s);
        s->slips.hurt |= s->slips.lost >= LOST || script_hurt(s->script);
    }
    s->failures = s->slips.tries = 0;
    s->slips.drops = false;
}
