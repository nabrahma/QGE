// An input script: what a player does, one line for each thing, with the tick in front. Any bytes are safe input.
#include "agent/inner.h"
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

// ---- words ----
typedef struct { const char *at, *end; } Rest;
typedef struct { const char *at; uint32_t bytes; } Word;

static bool is_gap(char c) { return c == ' ' || c == '\t' || c == ',' || c == '\r'; }
static Word next_word(Rest *r) {
    while (r->at < r->end && is_gap(*r->at)) r->at++;
    Word w = {r->at, 0};
    while (r->at < r->end && !is_gap(*r->at)) r->at++;
    w.bytes = (uint32_t)(r->at - w.at);
    return w;
}
static bool is(Word w, const char *text) { return w.bytes == strlen(text) && memcmp(w.at, text, w.bytes) == 0; }
static int shown(Word w) { return w.bytes < 40 ? (int)w.bytes : 40; }                  // for %.*s

#define REFUSE(...) return snprintf(why, WHY_BYTES, __VA_ARGS__), false

// A remark goes from # or -- to the end of the line, but not inside of a text.
static const char *without_remark(const char *at, const char *end) {
    bool text = false;
    for (const char *c = at; c < end; c++) {
        if (*c == '"') text = !text;
        if (!text && (*c == '#' || (*c == '-' && c + 1 < end && c[1] == '-'))) return c;
    }
    return end;
}

// ---- one line ----
static bool whole_number(Rest *r, const char *what, int64_t min, int64_t max, int32_t *out, char *why) {
    Word w = next_word(r);
    int64_t n;
    if (!w.bytes) REFUSE("%s is missing", what);
    if (!parse_whole(w.at, w.bytes, min, max, &n)) REFUSE("%s must be a whole number from %lld to %lld, not %.*s", what, (long long)min, (long long)max, shown(w), w.at);
    *out = (int32_t)n;
    return true;
}
static bool is_number(Word w) {                            // -12.5, and 1e-05 as Lua writes small ones
    uint32_t at = w.bytes && w.at[0] == '-', digits = 0, points = 0;
    for (; at < w.bytes && w.at[at] != 'e'; at++) {
        if (w.at[at] >= '0' && w.at[at] <= '9') digits++;
        else if (w.at[at] != '.' || points++) return false;
    }
    if (!digits || at == w.bytes) return digits > 0;
    at++;
    if (at < w.bytes && (w.at[at] == '-' || w.at[at] == '+')) at++;
    for (digits = 0; at < w.bytes && w.at[at] >= '0' && w.at[at] <= '9'; at++) digits++;
    return digits > 0 && at == w.bytes;
}

static bool on_ground(Rest *r, const char *act, float limit, float to[2], char *why) {
    for (int i = 0; i < 2; i++) {
        Word w = next_word(r);
        char text[AGENT_WORD];
        snprintf(text, sizeof text, "%.*s", shown(w), w.at);
        const double n = is_number(w) && w.bytes <= (uint32_t)shown(w) ? strtod(text, NULL) : 2.0 * limit;
        if (!w.bytes) REFUSE("%s is missing: write `%s 1 0`, first x and then z on the ground of the room, or y in a room seen from the side", i ? "z" : "x", act);
        if (!(n >= -limit && n <= limit)) REFUSE("%s must be a number from %g to %g, not %s", i ? "z" : "x", (double)-limit, (double)limit, text);
        to[i] = (float)n;
    }
    return true;
}
static bool place(Rest *r, int32_t *x, int32_t *y, char *why) {
    return whole_number(r, "x", 0, CANVAS_W - 1, x, why) && whole_number(r, "y", 0, CANVAS_H - 1, y, why);
}
static bool button_name(Word w, uint16_t *bit) {
    *bit = is(w, "left") ? BUTTON_LEFT : is(w, "right") ? BUTTON_RIGHT : 0;
    return *bit != 0;
}
static bool down_or_up(Rest *r, bool can_tap, How *how, char *why) {
    Word w = next_word(r);
    if (can_tap && !w.bytes) *how = HOW_TAP;
    else if (is(w, "down")) *how = HOW_DOWN;
    else if (is(w, "up")) *how = HOW_UP;
    else REFUSE("write down or up%s, not \"%.*s\"", can_tap ? ", or nothing for one tick" : "", shown(w), w.at);
    return true;
}

static bool is_color(Word w) {                             // 0x3A7BD5FF, as `qge state` prints one
    uint32_t at = 2;
    while (at < w.bytes && strchr("0123456789abcdefABCDEF", w.at[at]) && w.at[at]) at++;
    return w.bytes > 2 && w.bytes <= 10 && w.at[0] == '0' && w.at[1] == 'x' && at == w.bytes;
}

static bool starts_with(const char *at, uint32_t bytes, const char *word) {
    size_t n = strlen(word);
    return bytes >= n && memcmp(at, word, n) == 0 && (bytes == n || at[n] == '.' || at[n] == '[');
}

static bool read_expect(Rest *r, Expect *e, char *why) {
    static const struct { const char *text; ExpectOp op; } OPS[] = {{"==", OP_EQUAL}, {"~=", OP_NOT_EQUAL}, {"!=", OP_NOT_EQUAL}, {"<=", OP_LESS_EQUAL}, {">=", OP_MORE_EQUAL},
                                                                    {"<", OP_LESS}, {">", OP_MORE}, {"has", OP_HAS}, {"=", OP_EQUAL}};
    static const char HOW[] = "write `expect state.score >= 3`, `expect count state.cards == 5` or `expect drawn \"GAME OVER\"`";
    while (r->at < r->end && is_gap(*r->at)) r->at++;
    while (r->end > r->at && is_gap(r->end[-1])) r->end--;
    *e = (Expect){.all = r->at, .all_bytes = (uint32_t)(r->end - r->at)};
    Rest before = *r;
    Word first = next_word(r);
    if (is(first, "not") || is(first, "drawn")) {
        if (is(first, "not") && !is(next_word(r), "drawn")) REFUSE("%s", HOW);
        e->kind = is(first, "not") ? EXPECT_NOT_DRAWN : EXPECT_DRAWN;
    } else {
        if (is(first, "count")) e->kind = EXPECT_COUNT;
        else *r = before;
        while (r->at < r->end && is_gap(*r->at)) r->at++;
        e->path = r->at;                                   // up to the operator; a path can have a text with anything in it: state["my key"]
        for (bool text = false; r->at < r->end && (text || !strchr("=~!<> \t", *r->at)); r->at++)
            if (*r->at == '"') text = !text;
        e->path_bytes = (uint32_t)(r->at - e->path);
        if (!e->path_bytes) REFUSE("%s", HOW);
        if (!starts_with(e->path, e->path_bytes, "state") && !starts_with(e->path, e->path_bytes, "desk") && !starts_with(e->path, e->path_bytes, "room"))
            REFUSE("a value is state.something, desk.something or room.something, not %.*s. `qge state` lists them", e->path_bytes < 60 ? (int)e->path_bytes : 60, e->path);
        while (r->at < r->end && is_gap(*r->at)) r->at++;
        size_t k = 0, count = sizeof OPS / sizeof *OPS;
        while (k < count && ((size_t)(r->end - r->at) < strlen(OPS[k].text) || memcmp(r->at, OPS[k].text, strlen(OPS[k].text)) != 0)) k++;
        if (k == count) REFUSE("after %.*s comes ==, ~=, <, <=, >, >= or has. %s", e->path_bytes < 60 ? (int)e->path_bytes : 60, e->path, HOW);
        e->op = OPS[k].op;
        r->at += strlen(OPS[k].text);
    }
    while (r->at < r->end && is_gap(*r->at)) r->at++;
    e->value = r->at;
    e->value_bytes = (uint32_t)(r->end - r->at);
    Word value = {e->value, e->value_bytes};
    int64_t n;
    bool quoted = value.bytes >= 2 && value.at[0] == '"' && value.at[value.bytes - 1] == '"' && !memchr(value.at + 1, '"', value.bytes - 2);
    bool number = is_number(value) || is_color(value);
    if (e->kind >= EXPECT_DRAWN || e->op == OP_HAS) {
        if (!quoted) REFUSE("%s needs a text in quotes after it, such as \"GAME OVER\"", e->kind >= EXPECT_DRAWN ? "drawn" : "has");
    } else if (e->kind == EXPECT_COUNT) {
        if (!parse_whole(value.at, value.bytes, 0, INT32_MAX, &n)) REFUSE("count needs a whole number at the end");
    } else if (!number && !quoted && !is(value, "true") && !is(value, "false") && !is(value, "nil")) {
        REFUSE("compare with a number, a text in quotes, true, false or nil, not with \"%.*s\"", shown(value), value.at);
    } else if (!number && !quoted && e->op != OP_EQUAL && e->op != OP_NOT_EQUAL) {
        REFUSE("%.*s can only be compared with == and ~=", shown(value), value.at);
    }
    r->at = r->end;
    return true;
}

static bool read_set(Rest *r, ScriptSet *set, char *why) {   // state.room = "hearth"
    while (r->at < r->end && is_gap(*r->at)) r->at++;
    set->path = r->at;
    for (bool text = false; r->at < r->end && (text || !strchr("= \t", *r->at)); r->at++)
        if (*r->at == '"') text = !text;
    set->path_bytes = (uint32_t)(r->at - set->path);
    while (r->at < r->end && is_gap(*r->at)) r->at++;
    if (!starts_with(set->path, set->path_bytes, "state") || set->path_bytes < 7 || r->at == r->end || *r->at != '=') REFUSE("write `set state.score = 5`");
    r->at++;
    while (r->at < r->end && is_gap(*r->at)) r->at++;
    while (r->end > r->at && is_gap(r->end[-1])) r->end--;
    const Word value = {r->at, (uint32_t)(r->end - r->at)};
    const bool quoted = value.bytes >= 2 && value.at[0] == '"' && value.at[value.bytes - 1] == '"' && !memchr(value.at + 1, '"', value.bytes - 2);
    if (!quoted && !is_number(value) && !is_color(value) && !is(value, "true") && !is(value, "false")) REFUSE("a value is a number, a text in quotes, true or false, not \"%.*s\"", shown(value), value.at);
    set->value = value.at;
    set->value_bytes = value.bytes;
    r->at = r->end;
    return true;
}

bool input_words(const char *at, const char *end, InputLine *out, char why[WHY_BYTES]) {
    while (at < end && is_gap(*at)) at++;
    while (end > at && is_gap(end[-1])) end--;
    out->words = at;
    out->words_bytes = (uint32_t)(end - at);
    static const struct { const char *word; uint16_t bit; } KEYS[] = {{"1", KEY_CONNECT}, {"connect", KEY_CONNECT}, {"2", KEY_REFUSE}, {"refuse", KEY_REFUSE}, {"space", KEY_LENS}, {"lens", KEY_LENS},
        {"3", KEY_THIRD}, {"4", KEY_THIRD << 1}, {"5", KEY_THIRD << 2}, {"6", KEY_THIRD << 3}, {"7", KEY_THIRD << 4}, {"8", KEY_THIRD << 5}, {"9", KEY_THIRD << 6}};
    static const struct { const char *word; uint16_t bit; } ACTIONS[] = {               // as input:pressed calls them
        {"attack", KEY_ATTACK}, {"special", KEY_SPECIAL}, {"dash", KEY_LENS}, {"use", KEY_USE}, {"first", KEY_CONNECT}, {"second", KEY_REFUSE}, {"menu", KEY_MENU}, {"jump", KEY_JUMP}};
    static const char *const ACTS[] = {"mouse", "click", "drag", "button", "wheel", "key", "move", "aim", "press", "down", "up", "expect", "set", "end"};
    Rest r = {at, end};
    Word act = next_word(&r);
    bool ok = true;
    if (is(act, "mouse")) {
        out->act = ACT_MOUSE;
        ok = place(&r, &out->x, &out->y, why);
    } else if (is(act, "click")) {
        out->act = ACT_CLICK;
        out->button = BUTTON_LEFT;
        ok = place(&r, &out->x, &out->y, why);
        Word which = ok ? next_word(&r) : (Word){at, 0};
        if (which.bytes && !button_name(which, &out->button)) REFUSE("click takes x, y and left or right, not \"%.*s\"", shown(which), which.at);
    } else if (is(act, "drag")) {
        out->act = ACT_DRAG;
        out->amount = 20;
        ok = place(&r, &out->x, &out->y, why) && place(&r, &out->to_x, &out->to_y, why);
        Rest rest = r;
        if (ok && next_word(&rest).bytes) ok = whole_number(&r, "the number of ticks", 1, 3600, &out->amount, why);
    } else if (is(act, "button")) {
        out->act = ACT_BUTTON;
        if (!button_name(next_word(&r), &out->button)) REFUSE("write `button left down` or `button right up`");
        ok = down_or_up(&r, false, &out->how, why);
    } else if (is(act, "wheel")) {
        out->act = ACT_WHEEL;
        ok = whole_number(&r, "the number of steps", -100, 100, &out->amount, why);
    } else if (is(act, "key")) {
        out->act = ACT_KEY;
        Word key = next_word(&r);
        for (size_t i = 0; i < sizeof KEYS / sizeof *KEYS; i++)
            if (is(key, KEYS[i].word)) out->key = KEYS[i].bit;
        for (size_t i = 0; i < sizeof ACTIONS / sizeof *ACTIONS; i++)
            if (is(key, ACTIONS[i].word)) REFUSE("%s is an action: write `press %s`, `down %s` or `up %s`", ACTIONS[i].word, ACTIONS[i].word, ACTIONS[i].word, ACTIONS[i].word);
        if (!out->key) REFUSE("there is no key \"%.*s\". There are 1 to 9 (the stamps) and space (the lens)", shown(key), key.at);
        ok = down_or_up(&r, true, &out->how, why);
    } else if (is(act, "press") || is(act, "down") || is(act, "up")) {
        out->act = ACT_KEY;
        out->room = true;
        out->how = is(act, "press") ? HOW_TAP : is(act, "down") ? HOW_DOWN : HOW_UP;
        Word action = next_word(&r);
        for (size_t i = 0; i < sizeof ACTIONS / sizeof *ACTIONS; i++)
            if (is(action, ACTIONS[i].word)) out->key = ACTIONS[i].bit;
        if (!out->key) REFUSE("there is no action \"%.*s\". There is attack, special, jump, dash, use, first, second and menu. To walk: `move 1 0`", shown(action), action.at);
    } else if (is(act, "move")) {
        out->act = ACT_MOVE;
        out->room = true;
        ok = on_ground(&r, "move", 1, out->ground, why);
    } else if (is(act, "aim")) {
        out->act = ACT_AIM;
        out->room = true;
        ok = on_ground(&r, "aim", WORLD_FAR, out->ground, why);
    } else if (is(act, "expect")) {
        out->act = ACT_EXPECT;
        ok = read_expect(&r, &out->expect, why);
    } else if (is(act, "set")) {
        out->act = ACT_SET;
        if (out->tick) REFUSE("a value can only be set before the first tick, in a script: `0 set state.score = 5`");
        ok = read_set(&r, &out->set, why);
    } else if (is(act, "end")) {
        out->act = ACT_END;
    } else {
        Nearest near;
        nearest_start(&near, act.at, act.bytes);
        for (size_t i = 0; i < sizeof ACTS / sizeof *ACTS; i++) nearest_try(&near, ACTS[i], strlen(ACTS[i]));
        const char *found = nearest_found(&near);
        if (found) REFUSE("\"%.*s\" is unknown. Did you mean %s?", shown(act), act.at, found);
        REFUSE("\"%.*s\" is unknown. There is mouse, click, drag, button, wheel, key, move, aim, press, down, up, expect, set and end", shown(act), act.at);
    }
    if (!ok) {
        out->act = ACT_NONE;
        return false;
    }
    Word more = next_word(&r);
    if (more.bytes) {
        out->act = ACT_NONE;
        REFUSE("\"%.*s\" is too much for %.*s", shown(more), more.at, shown(act), act.at);
    }
    return true;
}
#undef REFUSE

bool input_next(InputReader *r, InputLine *out, char why[WHY_BYTES]) {
    if (r->line == 0 && r->end - r->at >= 3 && memcmp(r->at, "\xEF\xBB\xBF", 3) == 0) r->at += 3;     // the mark that Notepad and PowerShell put before UTF-8
    while (r->at < r->end) {
        const char *start = r->at, *end = memchr(start, '\n', (size_t)(r->end - start));
        r->at = end ? end + 1 : r->end;
        r->line++;
        if (!end) end = r->end;
        end = without_remark(start, end);
        Rest rest = {start, end};
        Word tick = next_word(&rest);
        if (!tick.bytes) continue;
        *out = (InputLine){.tick = r->tick, .line = r->line};
        int64_t n;
        if (!parse_whole(tick.at, tick.bytes, 0, TICKS_MAX, &n)) {
            snprintf(why, WHY_BYTES, "a line starts with its tick, from 0 to %d, such as `30 click 960 540`, not with \"%.*s\"", TICKS_MAX, shown(tick), tick.at);
            return true;
        }
        if (n < r->tick) {
            snprintf(why, WHY_BYTES, "tick %u comes after tick %u: the lines must be in the order of time", (uint32_t)n, r->tick);
            return true;
        }
        out->tick = r->tick = (uint32_t)n;
        if (!input_words(rest.at, rest.end, out, why)) {
            out->act = ACT_NONE;                           // `why` is written
        } else if (n == 0 && out->act != ACT_EXPECT && out->act != ACT_SET && out->act != ACT_END) {
            out->act = ACT_NONE;
            snprintf(why, WHY_BYTES, "tick 0 is the start, before anybody can do something. The first tick is 1");
        }
        return true;
    }
    return false;
}

uint32_t input_last_tick(const InputLine *l) {
    bool tap = l->act == ACT_CLICK || (l->act == ACT_KEY && l->how == HOW_TAP);
    return l->tick + (tap ? 1 : l->act == ACT_DRAG ? (uint32_t)l->amount + 1 : 0);
}

// ---- the hand ----
void hand_start(Hand *h) { *h = (Hand){.x = CANVAS_W / 2 * 16, .y = CANVAS_H / 2 * 16}; }

static bool dragging(const Hand *h, uint32_t tick) { return h->drag_ticks && tick <= h->drag_start + h->drag_ticks; }

bool hand_do(Hand *h, const InputLine *l, uint32_t tick, char why[WHY_BYTES]) {
    bool moves = l->act == ACT_MOUSE || l->act == ACT_CLICK || l->act == ACT_DRAG || l->act == ACT_AIM;
    if (dragging(h, tick) && (moves || (l->act == ACT_BUTTON && l->button == BUTTON_LEFT))) {
        snprintf(why, WHY_BYTES, "the mouse is busy: the drag of tick %u is over in tick %u", h->drag_start, h->drag_start + h->drag_ticks + 1);
        return false;
    }
    // Down is only seen as a change. Two clicks without a tick between them would be one.
    uint16_t button = l->act == ACT_DRAG ? BUTTON_LEFT : l->button;
    const char *name = button == BUTTON_LEFT ? "left" : "right";
    if (l->act == ACT_CLICK || l->act == ACT_DRAG || (l->act == ACT_BUTTON && l->how == HOW_DOWN)) {
        if ((h->buttons | h->tapped_buttons | h->buttons_before) & button) {
            snprintf(why, WHY_BYTES, "the %s button is still down%s", name, h->buttons & button ? ": it needs `button left up` or `button right up` first" : " from the tick before. Leave one tick between");
            return false;
        }
    } else if (l->act == ACT_BUTTON && !(h->buttons & button)) {
        snprintf(why, WHY_BYTES, "the %s button is not down", name);
        return false;
    } else if (l->act == ACT_KEY && l->room && l->how != HOW_TAP) {
        // `down use` and `up use` say how it is from now on, like `move` does, so a bot may say them again and again
    } else if (l->act == ACT_KEY && l->how != HOW_UP && (h->keys | h->tapped_keys | h->keys_before) & l->key) {
        snprintf(why, WHY_BYTES, h->keys & l->key ? "it is down already" : "it is still down from the tick before. Leave one tick between");
        return false;
    } else if (l->act == ACT_KEY && l->how == HOW_UP && !(h->keys & l->key)) {
        snprintf(why, WHY_BYTES, "it is not down");
        return false;
    }

    if (moves) h->aims = l->act == ACT_AIM;
    if (moves && !h->aims) {
        h->x = l->x * 16;
        h->y = l->y * 16;
    }
    switch (l->act) {
    case ACT_CLICK: h->tapped_buttons |= button; break;
    case ACT_BUTTON: h->buttons = (uint16_t)(l->how == HOW_DOWN ? h->buttons | button : h->buttons & ~button); break;
    case ACT_WHEEL: h->wheel += l->amount; break;
    case ACT_KEY:
        if (l->how == HOW_TAP) h->tapped_keys |= l->key;
        else h->keys = (uint16_t)(l->how == HOW_DOWN ? h->keys | l->key : h->keys & ~l->key);
        break;
    case ACT_MOVE: memcpy(h->way, l->ground, sizeof h->way); break;
    case ACT_AIM: memcpy(h->aim, l->ground, sizeof h->aim); break;
    case ACT_DRAG:
        h->drag_x = h->x;
        h->drag_y = h->y;
        h->drag_to_x = l->to_x * 16;
        h->drag_to_y = l->to_y * 16;
        h->drag_start = tick;
        h->drag_ticks = (uint32_t)l->amount;
        break;
    default: break;                                        // ACT_MOUSE is done, the others are no input
    }
    return true;
}

InputFrame hand_frame(Hand *h, const World *w, uint32_t tick) {
    uint16_t buttons = h->buttons | h->tapped_buttons, keys = h->keys | h->tapped_keys;
    if (h->drag_ticks) {
        int32_t done = (int32_t)(tick - h->drag_start), all = (int32_t)h->drag_ticks;
        if (done > all) {
            h->drag_ticks = 0;                             // lets go where it arrived
        } else {
            h->x = h->drag_x + (h->drag_to_x - h->drag_x) * done / all;
            h->y = h->drag_y + (h->drag_to_y - h->drag_y) * done / all;
            buttons |= BUTTON_LEFT;
        }
    }
    InputFrame f = {.tick = tick - 1, .cursor_x = (int16_t)h->x, .cursor_y = (int16_t)h->y, .buttons = input_buttons(buttons, h->wheel), .keys = keys};
    if (w) room_hand(w, h, &f);
    else f.move_x = (int8_t)lroundf(h->way[0] * 127), f.move_y = (int8_t)lroundf(h->way[1] * 127);          // a desk has no camera that turns: 0 1 is down
    h->buttons_before = buttons;
    h->keys_before = keys;
    h->tapped_before = h->tapped_buttons || h->tapped_keys;
    h->tapped_buttons = h->tapped_keys = 0;
    h->wheel = 0;
    return f;
}
