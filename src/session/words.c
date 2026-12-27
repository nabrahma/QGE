// The game in another language. Rules and tests know nothing of it: a script writes "Day 3" as ever, and only where the letters are
// drawn "Tag 3" takes its place. So a game needs no keys and no change for it, a replay is the same in every language, and what has
// no translation yet shows as it was written. The files are made by `qge play --words` and filled in by whoever knows the language.
#include "session/session.h"
#include <assert.h>
#include <string.h>

enum { SLOTS = 2 * WORDS_LINES, HOLES = 9, SAID = 4, SAID_BYTES = 8192, NEW_BYTES = 256 * 1024 };
typedef struct { uint32_t from, to; bool holes; } Entry;             // places in `text`. to: "" = nobody has translated it
struct Words {
    char     name[64];
    uint32_t count, bytes, hole_count, said;
    Entry    entries[WORDS_LINES];
    uint16_t slots[SLOTS];                                        // entry + 1, by the hash of what was written
    uint16_t with_holes[WORDS_LINES];
    char     text[2 * WORDS_BYTES];
    char     out[SAID][SAID_BYTES];
    bool     hears;                                               // unknown texts are kept, for a file that somebody translates
    uint32_t new_bytes;
    char     new_text[NEW_BYTES];                                 // one after the other, each with a zero
};

size_t words_bytes(void) { return sizeof(Words); }
Words *words_init(void *memory) {
    memset(memory, 0, sizeof(Words));
    return memory;
}

static uint32_t slot_of(const Words *w, const char *text, size_t bytes) {       // where it is, or where it would be
    uint32_t at = (uint32_t)(hash_bytes(HASH_START, text, bytes) % SLOTS);
    for (; w->slots[at]; at = (at + 1) % SLOTS) {
        const char *there = w->text + w->entries[w->slots[at] - 1].from;
        if (strncmp(there, text, bytes) == 0 && !there[bytes]) break;
    }
    return at;
}

// `\n` is a new line, `\=` an equals sign with a space on both sides that belongs to the text, `\\` a \. Returns the length.
static uint32_t unfold(const char *from, size_t bytes, char *to) {
    uint32_t n = 0;
    for (size_t i = 0; i < bytes; i++) {
        if (from[i] == '\\' && i + 1 < bytes && (from[i + 1] == 'n' || from[i + 1] == '\\' || from[i + 1] == '=')) to[n++] = from[++i] == 'n' ? '\n' : from[i];
        else to[n++] = from[i];
    }
    to[n] = 0;
    return n;
}

// {} or {3}: how many letters it has, 0 = it is none. *which: 1 to 9, 0 for {}.
static uint32_t hole(const char *at, uint32_t *which) {
    if (at[0] != '{') return 0;
    if (at[1] == '}') { *which = 0; return 2; }
    if (at[1] < '1' || at[1] > '9' || at[2] != '}') return 0;
    *which = (uint32_t)(at[1] - '0');
    return 3;
}
static uint32_t holes_in(const char *text, uint32_t *highest) {
    uint32_t count = 0, which, n;
    *highest = 0;
    for (; *text; text += n ? n : 1)
        if ((n = hole(text, &which)) != 0) {
            count++;
            if ((which ? which : count) > *highest) *highest = which ? which : count;
        }
    return count;
}

uint32_t words_read(Words *w, const char *text, size_t bytes, const char **why) {
    const char *at = text, *end = text + bytes;
    uint32_t line = 0;
    bool titled = false;
    w->count = w->bytes = w->hole_count = 0;
    w->name[0] = 0;
    memset(w->slots, 0, sizeof w->slots);
    *why = NULL;
    if (bytes >= 3 && memcmp(at, "\xEF\xBB\xBF", 3) == 0) at += 3;
    while (at < end) {
        const char *stop = memchr(at, '\n', (size_t)(end - at)), *from = at;
        if (!stop) stop = end;
        at = stop < end ? stop + 1 : end;
        line++;
        while (stop > from && (stop[-1] == '\r' || stop[-1] == ' ' || stop[-1] == '\t')) stop--;
        while (from < stop && (*from == ' ' || *from == '\t')) from++;
        if (from == stop || *from == '#') continue;
        if (!titled) {
            static const char HEAD[] = "qge language 1 ";
            const size_t head = sizeof HEAD - 1, all = (size_t)(stop - from);
            if (all <= head || memcmp(from, HEAD, head) != 0 || all - head >= sizeof w->name) { *why = "the file must begin with \"qge language 1\" and the name of the language, as in: qge language 1 Deutsch"; return line; }
            memcpy(w->name, from + head, all - head);
            w->name[all - head] = 0;
            titled = true;
            continue;
        }
        const char *middle = from;
        while (middle < stop && !(middle[0] == ' ' && stop - middle >= 2 && middle[1] == '=' && (stop - middle == 2 || middle[2] == ' '))) middle++;
        if (middle == stop || middle == from) { *why = "a line has the text as the game writes it, \" = \" and the translation"; return line; }
        if (w->count == WORDS_LINES || (size_t)(stop - from) + 2 > sizeof w->text - w->bytes) { *why = "there are too many texts: 8192 lines fit, and 512 KB"; return line; }
        const char *to = middle + 2 < stop ? middle + 3 : stop;
        Entry *e = &w->entries[w->count];
        e->from = w->bytes;
        const uint32_t long_from = unfold(from, (size_t)(middle - from), w->text + e->from);
        e->to = e->from + long_from + 1;
        const uint32_t end_of = e->to + unfold(to, (size_t)(stop - to), w->text + e->to) + 1;
        uint32_t highest, wanted;
        const uint32_t holes = holes_in(w->text + e->from, &highest);
        holes_in(w->text + e->to, &wanted);
        if (holes > HOLES || highest > HOLES || wanted > holes) { *why = wanted <= holes ? "a text has at most nine {}" : "the translation has more {} than the text"; return line; }
        const uint32_t slot = slot_of(w, w->text + e->from, long_from);
        if (w->slots[slot]) { *why = "this text stands in the file twice"; return line; }
        e->holes = holes > 0;
        w->bytes = end_of;
        w->slots[slot] = (uint16_t)++w->count;
        if (e->holes) w->with_holes[w->hole_count++] = (uint16_t)(w->count - 1);
    }
    if (!titled) *why = "the file is empty";
    return !*why ? 0 : line ? line : 1;
}

const char *words_name(const Words *w) { return w ? w->name : ""; }
uint32_t words_count(const Words *w, uint32_t *missing) {
    *missing = 0;
    for (uint32_t i = 0; i < w->count; i++) *missing += w->text[w->entries[i].to] == 0;
    return w->count;
}

typedef struct { const char *at; uint32_t bytes; } Piece;
// Does the text fit into this one, and what is in its holes? Each hole takes as little as it can, never nothing, and never more than one line.
static bool fits(const char *shape, const char *text, Piece in[HOLES]) {
    uint32_t n = 0, which;
    for (;;) {
        uint32_t skip = 0;
        while (*shape && (skip = hole(shape, &which)) == 0) if (*shape++ != *text++) return false;
        if (!*shape) return !*text;
        shape += skip;
        uint32_t bytes = 0;                                       // of the letters up to the next hole
        while (shape[bytes] && !hole(shape + bytes, &which)) bytes++;
        const char *next = text;
        if (!*text) return false;
        if (!shape[bytes] && bytes) {                             // the last ones: they have to stand at the end
            const size_t left = strlen(text);
            if (left <= bytes || memcmp(text + left - bytes, shape, bytes) != 0) return false;
            next = text + left - bytes;
        } else if (!bytes) {
            next = shape[0] ? text + 1 : text + strlen(text);
        } else {
            for (next = text + 1; *next && strncmp(next, shape, bytes) != 0; next++) {}
            if (!*next) return false;
        }
        if (memchr(text, '\n', (size_t)(next - text))) return false;     // or the last line of a list would speak for all of them
        in[n++] = (Piece){text, (uint32_t)(next - text)};
        text = next;
    }
}

static void put(char *out, uint32_t *at, const char *text, size_t bytes) {
    if (bytes > SAID_BYTES - 1 - *at) bytes = SAID_BYTES - 1 - *at;
    memcpy(out + *at, text, bytes);
    out[*at += (uint32_t)bytes] = 0;
}

static const char *exactly(const Words *w, const char *text, size_t bytes, bool *known) {      // NULL: there is no translation of it
    const uint16_t e = w->slots[slot_of(w, text, bytes)];
    *known = e != 0;
    return e && w->text[w->entries[e - 1].to] ? w->text + w->entries[e - 1].to : NULL;
}

static bool filled(Words *w, const char *text, char *out, bool *known) {
    for (uint32_t i = 0; i < w->hole_count; i++) {
        const Entry *e = &w->entries[w->with_holes[i]];
        Piece in[HOLES];
        if (!fits(w->text + e->from, text, in)) continue;
        *known = true;
        if (!w->text[e->to]) return false;
        uint32_t at = 0, count = 0, which, skip;
        for (const char *c = w->text + e->to; *c; c += skip ? skip : 1) {
            if ((skip = hole(c, &which)) == 0) { put(out, &at, c, 1); continue; }
            const Piece *p = &in[which ? which - 1 : count];
            count++;
            bool any;
            const char *own = exactly(w, p->at, p->bytes, &any);       // "Papers of {}" with a word in it that has a translation too
            put(out, &at, own ? own : p->at, own ? strlen(own) : p->bytes);
        }
        return true;
    }
    return false;
}

// Digits are what changes most in a text, so every number in it is a hole. No letters, or too many numbers: nobody has to translate that.
static void keep(Words *w, const char *text, size_t bytes) {
    char shape[1024];
    uint32_t n = 0, holes = 0;
    bool letters = false;
    if (bytes >= sizeof shape / 2) return;
    for (size_t i = 0; i < bytes;) {
        if (text[i] >= '0' && text[i] <= '9') {
            while (i < bytes && text[i] >= '0' && text[i] <= '9') i++;
            shape[n++] = '{', shape[n++] = '}', holes++;
            continue;
        }
        letters |= (text[i] >= 'a' && text[i] <= 'z') || (text[i] >= 'A' && text[i] <= 'Z') || (uint8_t)text[i] >= 0x80;
        shape[n++] = text[i++];
    }
    shape[n] = 0;
    if (!letters || holes > HOLES || n + 1 > NEW_BYTES - w->new_bytes) return;
    for (const char *at = w->new_text; at < w->new_text + w->new_bytes; at += strlen(at) + 1) if (strcmp(at, shape) == 0) return;
    bool known;
    exactly(w, shape, n, &known);
    if (known) return;
    memcpy(w->new_text + w->new_bytes, shape, n + 1);
    w->new_bytes += n + 1;
}

const char *words_of(Words *w, const char *text) {
    if (!w || !text[0]) return text;
    bool known = false;
    char *out = w->out[w->said];
    const char *own = exactly(w, text, strlen(text), &known);
    if (own) return own;
    if (!known && filled(w, text, out, &known)) {
        w->said = (w->said + 1) % SAID;
        return out;
    }
    if (known) return text;
    if (!strchr(text, '\n') && text[0] != ' ' && text[strlen(text) - 1] != ' ') {
        if (w->hears) keep(w, text, strlen(text));
        return text;
    }
    // Several lines that nobody knows as a whole: each one by itself, and without the spaces around it, which nobody translates. They stay.
    uint32_t at = 0;
    bool any = false;
    char line[1024], one[SAID_BYTES];
    for (const char *from = text;;) {
        while (*from == ' ') put(out, &at, from++, 1);
        const size_t all = strcspn(from, "\n");
        size_t n = all;
        while (n && from[n - 1] == ' ') n--;
        if (n < sizeof line && n) {
            memcpy(line, from, n);
            line[n] = 0;
            own = exactly(w, line, n, &known);
            if (!own && !known && filled(w, line, one, &known)) own = one;
            if (!known && w->hears) keep(w, line, n);
        } else own = NULL;
        any |= own != NULL;
        put(out, &at, own ? own : from, own ? strlen(own) : n);
        put(out, &at, from + n, all - n);
        if (!from[all]) break;
        put(out, &at, "\n", 1);
        from += all + 1;
    }
    if (!any) return text;
    w->said = (w->said + 1) % SAID;
    return out;
}

void words_hear(Words *w, bool on) { w->hears = on; }
uint32_t words_heard(const Words *w, char *out, size_t cap, size_t *bytes) {
    uint32_t count = 0;
    size_t n = 0;
    for (const char *at = w->new_text; at < w->new_text + w->new_bytes; at += strlen(at) + 1) {
        char line[2 * 1024 + 8];
        size_t k = 0;
        bool known;
        exactly(w, at, strlen(at), &known);
        if (known) continue;                                      // the file was read again since, and has it now
        for (const char *c = at; *c; c++) {
            if (*c == '\n' || *c == '\\') line[k++] = '\\', line[k++] = *c == '\n' ? 'n' : '\\';
            else if (*c == '=' && c > at && c[-1] == ' ' && (c[1] == ' ' || !c[1])) line[k++] = '\\', line[k++] = '=';
            else line[k++] = *c;
        }
        memcpy(line + k, " =\n", 3), k += 3;
        if (k >= cap - n) break;
        memcpy(out + n, line, k);
        n += k, count++;
    }
    out[n] = 0;
    *bytes = n;
    return count;
}

// The names of keys are not among them: they stand on the keyboard as they are. A test compares this with what the screen draws.
const char *const WORDS_OF_PAUSE[] = {
    "Continue", "Sound", "Music", "Shake and rumble", "Display", "Full screen", "Window", "Language", "Controls", "Saved games", "Start over", "Licences", "Quit", "Back",
    "Escape goes back to the game. It is saved when you quit", "Start or B goes back to the game. It is saved when you quit",
    "Where you are now will be lost.", "Where you are now will be lost. What the game keeps for you stays.", "Start over from the beginning", "Keep playing this one",
    "Game {}", "{} h {} min", "Empty", "You are here", "Cannot be read", "Erase", "Nobody can bring it back.", "Erase this game", "Keep it",
    "The game could not be saved. Is the disk full?", "The game could not be saved. Is the disk full? Quit once more to leave all the same",
    "The game could not be saved. Is the disk full? Choose the other one once more to go there all the same",
    "Something in this room has stopped working. If you cannot go on, open a saved game or start over",
    "The gamepad is gone. Plug it in again, or go on with the keys", "This saved game cannot be read just now. Try again in a moment", "This saved game cannot be erased just now. Try again in a moment",
    "The saved game cannot be read just now. Try again in a moment", "The saved game could not be read. This is a new one", "The last saved game could not be read. This is the one before it",
    "This version of the game cannot open that saved game. It stays as it is, and an update may open it",
    "This version of the game cannot open your last saved game. It is still there, under Saved games, and this is a new one",
    SESSION_NOTE_AGAIN, SESSION_NOTE_FIRST,
    "Keys and mouse", "Gamepad", "Left", "Right", "Up", "Down", "Jump", "Attack", "Special", "Dash", "Use", "First", "Second", "Left stick", "Reset all",
    "Press a key", "Press a button", "Escape leaves it as it was", "Start leaves it as it was", "{} is there for \"{}\" already", "Swap the two", "Use it for both", "Leave it as it was",
    "Something went wrong", "The game cannot go on from here, and that is not your fault.\nWhat happened is written down for the people who made it, in\n{}",
    "Back to the last save", "Show me the folder", NULL};
const char *const WORDS_OF_AWARDS[] = {"Achievements", "Hidden", "You will see", NULL};       // only in a game that has some
