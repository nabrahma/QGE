#include "ship/inner.h"
#include <stdio.h>
#include <string.h>

static const char *const NAMES[CONTROL_COUNT] = {"left", "right", "up", "down", "attack", "special", "dash", "use", "first", "second", "menu", "jump"};

static const char *const GAMES[SAVE_PLACES] = {"game", "game_2", "game_3"};

void settings_usual(Settings *s) {
    *s = (Settings){.sound = 1, .music = 1, .shake = 1, .full = true};
    for (int c = 0; c < CONTROL_COUNT; c++) s->keys[c] = plat_usual_binding((PlatControl)c);
}

// "513 0 1026": up to three whole numbers and nothing else.
static bool read_numbers(const TextLine *l, uint32_t out[3], uint32_t count) {
    uint32_t at = 0;
    for (uint32_t i = 0; i < count; i++) {
        uint32_t n = 0, digits = 0;
        while (at < l->value_bytes && l->value[at] == ' ') at++;
        for (; at < l->value_bytes && l->value[at] >= '0' && l->value[at] <= '9' && digits < 5; at++, digits++) n = n * 10 + (uint32_t)(l->value[at] - '0');
        if (!digits) return false;
        out[i] = n;
    }
    return at == l->value_bytes;
}
static bool read_game(const TextLine *l, uint32_t *out) {   // eight digits, 0 to 9 and a to f
    uint32_t n = 0;
    for (uint32_t i = 0; i < l->value_bytes; i++) {
        const char c = l->value[i];
        if (!(c >= '0' && c <= '9') && !(c >= 'a' && c <= 'f')) return false;
        n = n << 4 | (uint32_t)(c <= '9' ? c - '0' : c - 'a' + 10);
    }
    *out = n;
    return l->value_bytes == 8;
}
static void read_language(const TextLine *l, char out[16]) {  // letters and -, for it is the name of a file
    if (l->value_bytes > 15) return;
    for (uint32_t i = 0; i < l->value_bytes; i++) {
        const char c = l->value[i];
        if (!(c >= 'a' && c <= 'z') && !(c >= 'A' && c <= 'Z') && c != '-') return;
    }
    memcpy(out, l->value, l->value_bytes);
    out[l->value_bytes] = 0;
}
static bool is_key(uint32_t code) { return code < PRESS_PAD && plat_can_bind((uint16_t)code); }

static bool taken(const Settings *s, int but, uint16_t code) {              // another action has it
    for (int c = 0; code && c < CONTROL_COUNT; c++)
        if (c != but && (s->keys[c].keys[0] == code || s->keys[c].keys[1] == code || s->keys[c].pad == code)) return true;
    return false;
}
// The file is of a version that knew no jump, and wrote down the usual keys of a game without one: the space bar for the dash. What stands there
// as it was then nobody has chosen, so it moves where it is in a game with a jump. The jump itself gets what the player's own choices leave free.
static void make_room_for_jump(Settings *s) {
    const PlatBinding want = plat_usual_binding(CONTROL_JUMP);
    if (!want.keys[0]) return;                             // this game has none either
    for (int c = 0; c < CONTROL_JUMP; c++) {
        const PlatBinding old = plat_binding_without_jump((PlatControl)c), now = plat_usual_binding((PlatControl)c);
        PlatBinding *b = &s->keys[c];
        if (b->keys[0] == old.keys[0] && b->keys[1] == old.keys[1] && !taken(s, c, now.keys[0]) && !taken(s, c, now.keys[1])) b->keys[0] = now.keys[0], b->keys[1] = now.keys[1];
        if (b->pad == old.pad && !taken(s, c, now.pad)) b->pad = now.pad;
    }
    s->keys[CONTROL_JUMP] = want;                          // when all of it is taken, a key does two things. The page of the keys shows that
    const bool first = taken(s, CONTROL_JUMP, want.keys[0]), second = !want.keys[1] || taken(s, CONTROL_JUMP, want.keys[1]);
    if (first && !second) s->keys[CONTROL_JUMP].keys[0] = want.keys[1];
    if (first != second) s->keys[CONTROL_JUMP].keys[1] = 0;
}

void settings_read(Settings *s, const char *text, size_t bytes) {
    const char *at = text, *end = text + bytes;
    bool jump = false, any = false;
    for (TextLine l = {0}; text_line(&at, end, &l);) {
        uint32_t n[3];
        if (!l.key || l.section) continue;
        if (text_is(l.key, l.key_bytes, "sound") && read_numbers(&l, n, 1) && n[0] <= 100) s->sound = (float)n[0] / 100;
        if (text_is(l.key, l.key_bytes, "music") && read_numbers(&l, n, 1) && n[0] <= 100) s->music = (float)n[0] / 100;
        if (text_is(l.key, l.key_bytes, "shake") && read_numbers(&l, n, 1) && n[0] <= 100) s->shake = (float)n[0] / 100;
        if (text_is(l.key, l.key_bytes, "language")) read_language(&l, s->language);
        uint32_t game;
        for (int i = 0; i < SAVE_PLACES; i++) if (text_is(l.key, l.key_bytes, GAMES[i]) && read_game(&l, &game)) s->game[i] = game;
        if (text_is(l.key, l.key_bytes, "saved_game") && read_numbers(&l, n, 1) && n[0] >= 1 && n[0] <= SAVE_PLACES) s->place = (int)n[0] - 1;
        if (text_is(l.key, l.key_bytes, "left_game") && read_numbers(&l, n, 1) && n[0] >= 1 && n[0] <= SAVE_PLACES) s->left = (int)n[0];
        if (text_is(l.key, l.key_bytes, "full_screen")) s->full = !text_is(l.value, l.value_bytes, "no");
        for (int c = 0; c < CONTROL_COUNT; c++) {
            if (c == CONTROL_MENU || !text_is(l.key, l.key_bytes, NAMES[c]) || !read_numbers(&l, n, 3)) continue;
            const bool walks = c <= CONTROL_DOWN;          // with the stick, and that is no button
            if (!is_key(n[0]) || (n[1] && !is_key(n[1])) || (walks ? n[2] != 0 : n[2] < PRESS_PAD || n[2] >= PRESS_END)) continue;
            s->keys[c] = (PlatBinding){{(uint16_t)n[0], (uint16_t)n[1]}, (uint16_t)n[2]};
            jump |= c == CONTROL_JUMP, any = true;
        }
    }
    if (any && !jump) make_room_for_jump(s);
}

static int percent(float v) { return (int)(v * 100 + 0.5f); }
size_t settings_write(const Settings *s, char *out, size_t cap) {
    int n = snprintf(out, cap, "# What you chose in the game. The numbers behind the actions stand for two keys and a button.\nsound = %d\nmusic = %d\nshake = %d\nfull_screen = %s\nlanguage = %s\nsaved_game = %d\n",
                     percent(s->sound), percent(s->music), percent(s->shake), s->full ? "yes" : "no", s->language, s->place + 1);
    for (int i = 0; i < SAVE_PLACES && n >= 0 && (size_t)n < cap; i++) {
        if (i && !s->game[i]) continue;
        const int more = snprintf(out + n, cap - (size_t)n, "%s = %08x\n", GAMES[i], s->game[i]);
        n = more < 0 ? -1 : n + more;
    }
    if (s->left && n >= 0 && (size_t)n < cap) {
        const int more = snprintf(out + n, cap - (size_t)n, "left_game = %d\n", s->left);
        n = more < 0 ? -1 : n + more;
    }
    for (int c = 0; c < CONTROL_COUNT && n >= 0 && (size_t)n < cap; c++) {
        if (c == CONTROL_MENU || !s->keys[c].keys[0]) continue;
        const int more = snprintf(out + n, cap - (size_t)n, "%s = %u %u %u\n", NAMES[c], s->keys[c].keys[0], s->keys[c].keys[1], s->keys[c].pad);
        n = more < 0 ? -1 : n + more;
    }
    return n < 0 || (size_t)n >= cap ? 0 : (size_t)n;
}

void settings_apply(const Settings *s, Session *session) {
    audio_levels(s->sound * s->sound, s->music * s->music);          // squared: half as far is half as loud for an ear
    if (session) session_set_shake(session, s->shake);
    for (int c = 0; c < CONTROL_COUNT; c++) {
        const PlatBinding now = plat_binding((PlatControl)c), *want = &s->keys[c];
        if (now.keys[0] != want->keys[0] || now.keys[1] != want->keys[1] || now.pad != want->pad) plat_bind((PlatControl)c, *want);
    }
}
