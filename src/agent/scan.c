// Reads Lua files word by word, without running them, and finds names that do not exist. Lua finds those only when their line
// runs, which may be at the end of a long game. Any bytes are safe input.
#include "agent/inner.h"
#include <stdio.h>
#include <string.h>

typedef enum { TOKEN_END, TOKEN_NAME, TOKEN_TEXT, TOKEN_NUMBER, TOKEN_SIGN } TokenKind;
typedef struct { const char *at; uint32_t bytes, line; TokenKind kind; } Token;        // of a text: what is between the quotes
typedef struct { const char *at, *end; uint32_t line; } Source;

static bool in_name(char c) { return c == '_' || (c >= '0' && c <= '9') || (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z'); }

// "[[", "[==[": how many bytes the start of a long text has, or 0.
static size_t long_start(const Source *s) {
    const char *c = s->at + 1;
    if (s->at == s->end || *s->at != '[') return 0;
    while (c < s->end && *c == '=') c++;
    return c < s->end && *c == '[' ? (size_t)(c + 1 - s->at) : 0;
}
static Token long_text(Source *s, size_t start) {
    Token t = {.at = s->at + start, .line = s->line, .kind = TOKEN_TEXT};
    for (s->at += start; s->at < s->end; s->at++) {
        if (*s->at == '\n') s->line++;
        if (*s->at != ']' || (size_t)(s->end - s->at) < start || s->at[start - 1] != ']') continue;
        size_t k = 1;
        while (k < start - 1 && s->at[k] == '=') k++;
        if (k < start - 1) continue;
        t.bytes = (uint32_t)(s->at - t.at);
        s->at += start;
        return t;
    }
    t.bytes = (uint32_t)(s->at - t.at);
    return t;
}

static Token next_token(Source *s) {
    for (;;) {
        while (s->at < s->end && (*s->at == ' ' || *s->at == '\t' || *s->at == '\r' || *s->at == '\n')) s->line += *s->at++ == '\n';
        if (s->end - s->at < 2 || s->at[0] != '-' || s->at[1] != '-') break;
        s->at += 2;
        size_t start = long_start(s);
        if (start) long_text(s, start);
        else while (s->at < s->end && *s->at != '\n') s->at++;
    }
    Token t = {.at = s->at, .line = s->line, .kind = TOKEN_END};
    if (s->at == s->end) return t;
    size_t start = long_start(s);
    if (start) return long_text(s, start);
    char c = *s->at++;
    if (c == '"' || c == '\'') {
        t.kind = TOKEN_TEXT;
        t.at = s->at;
        while (s->at < s->end && *s->at != c && *s->at != '\n') {
            bool escape = *s->at == '\\' && s->end - s->at > 1, skips = escape && s->at[1] == 'z';
            if (escape && s->at[1] == '\n') s->line++;     // a text can go on in the next line
            s->at += escape ? 2 : 1;
            while (skips && s->at < s->end && (*s->at == ' ' || *s->at == '\t' || *s->at == '\r' || *s->at == '\n')) s->line += *s->at++ == '\n';
        }
        t.bytes = (uint32_t)(s->at - t.at);
        if (s->at < s->end && *s->at == c) s->at++;
        return t;
    }
    if (in_name(c)) {
        t.kind = c >= '0' && c <= '9' ? TOKEN_NUMBER : TOKEN_NAME;
        while (s->at < s->end && (in_name(*s->at) || (t.kind == TOKEN_NUMBER && *s->at == '.' && (s->end - s->at < 2 || s->at[1] != '.')))) s->at++;
    } else {
        t.kind = TOKEN_SIGN;
        if (s->at < s->end && ((*s->at == '=' && strchr("=~<>", c)) || (c == ':' && *s->at == ':') || (c == '.' && *s->at == '.'))) s->at++;
    }
    t.bytes = (uint32_t)(s->at - t.at);
    return t;
}

static bool is(const Token *t, const char *word) { return t->kind != TOKEN_TEXT && t->bytes == strlen(word) && memcmp(t->at, word, t->bytes) == 0; }
static bool same(const Token *a, const Token *b) { return a->kind == b->kind && a->bytes == b->bytes && memcmp(a->at, b->at, a->bytes) == 0; }

// The tokens of one file, with five empty ones in front and behind, so that looking around needs no care.
typedef struct { const char *file; const Token *t; uint32_t count; } Tokens;
enum { AROUND = 5 };
static bool read_tokens(const ScriptFile *file, Arena *a, Tokens *out) {
    size_t most = file->len + 2 * AROUND + 1;              // a token has at least one byte, except for an empty text, and that has two quotes
    Token *t = arena_push_zero(a, most * sizeof *t, 8);
    if (!t) return false;
    Source s = {file->text, file->text + file->len, 1};
    uint32_t n = 0;
    while ((t[AROUND + n] = next_token(&s)).kind != TOKEN_END) n++;
    arena_pop_to(a, (size_t)((uint8_t *)(t + n + 2 * AROUND + 1) - a->base));          // most files have a token for every four bytes
    *out = (Tokens){file->name, t + AROUND, n};
    return true;
}

static void unknown_function(const Tokens *f, const Token *name) {
    Nearest near;
    nearest_start(&near, name->at, name->bytes);
    for (uint32_t i = 0; script_api_name(i); i++) nearest_try(&near, script_api_name(i), strlen(script_api_name(i)));
    const char *found = nearest_found(&near);
    mistake("%s:%u: qge.%.*s does not exist.%s%s%s", f->file, name->line, (int)name->bytes, name->at, found ? " Did you mean qge." : " `qge api` lists what does", found ? found : "", found ? "?" : "");
}

static bool is_function(const Token *name) {
    for (uint32_t i = 0; script_api_name(i); i++)
        if (is(name, script_api_name(i))) return true;
    return false;
}

// A name in quotes that must be in a list, such as the "imp" of qge.spawn("imp", 1, 2).
static void look_at_name(const Tokens *f, const Token *text, const char *list, const char *missing) {
    char wanted[SCRIPT_NAME_MAX + 3], names[512] = "";
    if (!list) return;
    if (text->bytes <= SCRIPT_NAME_MAX) {
        snprintf(wanted, sizeof wanted, "\n%.*s\n", (int)text->bytes, text->at);
        if (strstr(list, wanted)) return;
    }
    Nearest near;
    nearest_start(&near, text->at, text->bytes);
    size_t used = 0;
    for (const char *at = list + 1, *end; list[0] && (end = strchr(at, '\n')) != NULL; at = end + 1) {
        nearest_try(&near, at, (size_t)(end - at));
        const int n = snprintf(names + used, sizeof names - used, "%s%.*s", used ? ", " : "", (int)(end - at), at);
        if (n > 0 && (size_t)n < sizeof names - used) used += (size_t)n;
        else names[used] = 0;                              // the first ones are enough
    }
    const char *found = nearest_found(&near);
    const int shown = text->bytes < 70 ? (int)text->bytes : 70;
    mistake("%s:%u: %s \"%.*s\". %s%s%sThere is %s", f->file, text->line, missing, shown, text->at, found ? "Did you mean \"" : "", found ? found : "", found ? "\"? " : "", used ? names : "none");
}

static bool is_own(const Tokens *f, const char *word) {     // local math = require "fix": then it is not the one that everybody has
    for (uint32_t i = 0; i < f->count; i++) {
        const Token *t = &f->t[i];
        if (!is(t, word)) continue;
        const Token *from = t - 1;
        while (is(from, ",") && from[-1].kind == TOKEN_NAME) from -= 2;
        if (is(from, "local") || (is(from, "function") && is(from - 1, "local"))) return true;
    }
    return false;
}

// The nth argument, from 1, of the call whose "(" this is, when it is nothing but a text in quotes. Else NULL.
static const Token *text_of_argument(const Token *at, int nth) {
    int depth = 0;
    for (; at->kind != TOKEN_END; at++) {
        if (is(at, "(") || is(at, "{") || is(at, "[")) depth++;
        else if (is(at, ")") || is(at, "}") || is(at, "]")) depth--;
        else if (depth == 1 && is(at, ",")) nth--;
        else continue;
        if (depth == 0 || nth < 1) return NULL;
        if (depth == 1 && nth == 1 && at[1].kind == TOKEN_TEXT && (is(at + 2, ")") || is(at + 2, ","))) return at + 1;
    }
    return NULL;
}

// me.sprite = "crow", and in the fields of qge.spawn and the options of qge.sparks: a model or an image. What a kind has is asked by check.c,
// which knows the kinds themselves. t: the name of the field. Only a warning, for a table of the game's own may have such a field, too.
static void look_at_art(const Tokens *f, const Token *t, const Known *known, bool sparks) {
    static const char *const IMAGES[] = {"sprite", "lamp_picture", "land_edge", "land_image", "image"};
    const char *list = is(t, "model") && !sparks ? known->models : NULL;
    for (size_t k = sparks ? 4 : 0; k < (sparks ? 5 : 4); k++) if (is(t, IMAGES[k])) list = known->images;
    const Token *text = t + 2;
    char wanted[SCRIPT_NAME_MAX + 3];
    if (!list || !is(t + 1, "=") || text->kind != TOKEN_TEXT || !text->bytes || is(text + 1, "..")) return;
    if (text->bytes <= SCRIPT_NAME_MAX) {
        snprintf(wanted, sizeof wanted, "\n%.*s\n", (int)text->bytes, text->at);
        if (strstr(list, wanted)) return;
    }
    Nearest near;
    nearest_start(&near, text->at, text->bytes);
    for (const char *at = list + 1, *end; list[0] && (end = strchr(at, '\n')) != NULL; at = end + 1) nearest_try(&near, at, (size_t)(end - at));
    const char *found = nearest_found(&near), *what = list == known->models ? "model" : "image";
    warning("%s:%u: there is no %s \"%.*s\" in assets/%ss%s%s%s", f->file, text->line, what, (int)(text->bytes < 70 ? text->bytes : 70), text->at, what, found ? ". Did you mean \"" : "", found ? found : "", found ? "\"?" : "");
}
static void look_at_all_art(const Tokens *f, const Known *known) {
    int depth = 0, call = 0;                               // call: how deep the call of qge.spawn or qge.sparks began, 0 = in none
    bool sparks = false;
    for (uint32_t i = 0; i < f->count; i++) {
        const Token *t = &f->t[i];
        if (is(t, "(") || is(t, "{") || is(t, "[")) {
            depth++;
            if (!call && is(t - 2, ".") && is(t - 3, "qge") && (is(t - 1, "spawn") || is(t - 1, "sparks"))) call = depth, sparks = is(t - 1, "sparks");
        } else if (is(t, ")") || is(t, "}") || is(t, "]")) {
            if (depth == call) call = 0;
            depth -= depth > 0;
        } else if (t->kind == TOKEN_NAME && (is(t - 1, ".") ? !is(t - 2, "state") : call > 0 && (is(t - 1, "{") || is(t - 1, ",")))) look_at_art(f, t, known, is(t - 1, ".") ? false : sparks);
    }
}

static void look_at_names(const Tokens *f, const Known *known) {
    static const struct { const char *name, *repair; } MATH[] = {
        {"random", "Use qge.random(n), which is saved and replayed with the game"}, {"randomseed", "Use qge.random(n). `--seed` chooses the numbers"},
        {"sin", "Use qge.sin(degrees)"}, {"cos", "Use qge.cos(degrees)"}, {"atan", "Use qge.turn_to(dx, dz)"},
        {"tan", ""}, {"asin", ""}, {"acos", ""}, {"exp", ""}, {"log", ""},
    };
    const struct { const char *function, *list, *missing; } NAMES[] = {                  // "" is a thing without a kind
        {"play", known->sounds, "there is no sound"}, {"music", known->sounds, "there is no sound"}, {"add_paper", known->docs, "game.docs has no"}, {"papers", known->docs, "game.docs has no"}, {"hold", known->stamps, "game.stamps has no"}, {"load_scene", known->scenes, "scenes/ has no"},
        {"draw_image", known->images, "there is no image"},
        {"spawn", known->kinds, "game.kinds has no"}, {"things", known->kinds, "game.kinds has no"}, {"nearest", known->kinds, "game.kinds has no"},
    };
    static const struct { const char *name, *right; } GUESSES[] = {                      // of somebody who knows other engines. As fields of the game's own they do nothing
        {"position", "The place is me.x and me.y, and me:move(dx, dy) stops at walls"}, {"pos", "The place is me.x and me.y, and me:move(dx, dy) stops at walls"},
        {"rotation", "It turns with me.turn, in degrees"}, {"angle", "It turns with me.turn, in degrees"}, {"color", "Its colour is me.tint"}, {"colour", "Its colour is me.tint"},
        {"visible", "It disappears with me.hidden = true"}, {"opacity", "The last two digits of me.tint make it see-through"}, {"alpha", "The last two digits of me.tint make it see-through"},
    };
    char list[512];
    static const struct { const char *name, *table; } GIVEN[] = {{"input", "Input"}, {"stamp", "Stamp"}, {"click", "Click"}, {"drop", "Drop"}};         // what the engine hands to a game
    bool own[sizeof GIVEN / sizeof *GIVEN];
    for (size_t k = 0; k < sizeof GIVEN / sizeof *GIVEN; k++) own[k] = is_own(f, GIVEN[k].name);
    const bool our_math = !is_own(f, "math"), our_qge = !is_own(f, "qge");
    for (uint32_t i = 0; i < f->count; i++) {
        const Token *t = &f->t[i], *name = t + 2;
        if (t->kind != TOKEN_NAME || is(t - 1, ".") || is(t - 1, ":") || (!is(t + 1, ".") && !is(t + 1, ":")) || name->kind != TOKEN_NAME) continue;
        if (!our_qge && is(t, "qge")) continue;
        if (is(t, "qge") && !is_function(name)) unknown_function(f, name);
        for (size_t k = 0; k < sizeof MATH / sizeof *MATH && our_math && is(t, "math"); k++)
            if (is(name, MATH[k].name))
                mistake("%s:%u: math.%s is not there. %s", f->file, t->line, MATH[k].name, *MATH[k].repair ? MATH[k].repair : "It gives other numbers on other PCs. Use whole numbers, or a table of your own");
        for (size_t k = 0; k < sizeof GIVEN / sizeof *GIVEN; k++)
            if (is(t, GIVEN[k].name) && !own[k] && !is(t + 3, "=") && api_field(GIVEN[k].table, name->at, name->bytes, list, sizeof list) == FIELD_UNKNOWN)
                warning("%s:%u: %s has no field %.*s. It has %s", f->file, t->line, GIVEN[k].name, (int)name->bytes, name->at, list);

        for (size_t k = 0; k < sizeof GUESSES / sizeof *GUESSES && is(t, "me") && is(t + 3, "="); k++)
            if (is(name, GUESSES[k].name)) warning("%s:%u: me.%s is only a field of your own. %s", f->file, t->line, GUESSES[k].name, GUESSES[k].right);

        const Token *picture = is(t, "qge") && is(name, "set_picture") && is(t + 3, "(") ? text_of_argument(t + 3, 3) : NULL;
        if (picture && picture->bytes) look_at_name(f, picture, known->images, "there is no image");             // qge.set_picture(id, "photo", "face"): "" is none
        const Token *text = is(t + 3, "(") ? t + 4 : t + 3;                             // qge.play("ring"), qge.play "ring"
        if (!is(t, "qge") || text->kind != TOKEN_TEXT || is(text + 1, "..")) continue;
        for (size_t k = 0; k < sizeof NAMES / sizeof *NAMES; k++)
            if (is(name, NAMES[k].function) && (text->bytes || NAMES[k].list != known->kinds)) look_at_name(f, text, NAMES[k].list, NAMES[k].missing);
    }
}

// function game.on_click(state) that nothing calls: somebody guessed a name. The engine itself looks at those of a kind.
static void look_at_callbacks(const Tokens *main, const Tokens *all, uint32_t count) {
    char list[512];
    for (uint32_t i = 0; i < main->count; i++) {
        const Token *name = &main->t[i];
        bool defined = is(name - 1, ".") && (is(name - 3, "function") || (is(name + 1, "=") && is(name + 2, "function")));
        if (name->kind != TOKEN_NAME || name->bytes < 4 || memcmp(name->at, "on_", 3) != 0 || !defined) continue;
        if (api_field("Kind", name->at, name->bytes, list, sizeof list) != FIELD_UNKNOWN) continue;
        if (api_field("Game", name->at, name->bytes, list, sizeof list) != FIELD_UNKNOWN) continue;
        char callbacks[256] = "";
        size_t used = 0;
        for (const char *at = list; (at = strstr(at, "on_")) != NULL; at += strcspn(at, ","))
            used += (size_t)snprintf(callbacks + used, sizeof callbacks - used, "%s%.*s", used ? ", " : "", (int)(strcspn(at, ",") < 32 ? strcspn(at, ",") : 32), at), used = used < sizeof callbacks ? used : sizeof callbacks - 1;
        uint32_t seen = 0;
        for (uint32_t k = 0; k < count; k++)
            for (uint32_t n = 0; n < all[k].count; n++) seen += same(&all[k].t[n], name);
        if (seen == 1) warning("%s:%u: nothing calls %.*s. A game has %s", main->file, name->line, (int)name->bytes, name->at, callbacks);
    }
}

// Where a name begins to be somebody of its own: `local a, b <const>, name`, `for i, name in`, `function a.b:c(d, name)`, `local function name`.
// The word it begins with, or NULL when the name only is used here.
static const Token *begins(const Token *t) {
    enum { NAMES = 256 };                                  // Lua itself allows 200 in one function
    const Token *from = t - 1;
    if (is(from, "function")) return is(from - 1, "local") || is(from - 1, "global") ? from : NULL;
    if (is(from, ".") && is(from - 1, "..")) from -= 2;    // function(...name)
    for (int n = 0; is(from, ","); n++) {
        from--;
        if (is(from, ">") && is(from - 2, "<")) from -= 3;
        if (from->kind != TOKEN_NAME || n == NAMES) return NULL;
        from--;
    }
    if (is(from, ">") && is(from - 2, "<")) from -= 3;     // local <const> a, b
    if (is(from, "local") || is(from, "global") || is(from, "for")) return from;
    if (!is(from, "(")) return NULL;
    from--;
    while (!is(from, "function") && from->kind == TOKEN_NAME && (is(from - 1, ".") || is(from - 1, ":"))) from -= 2;
    if (!is(from, "function")) from--;
    return is(from, "function") ? from : NULL;
}

// Is it a function of this file alone, `local function name` or `local name = function`, that is only ever called while the file loads?
// t: its word `function`. Such a one builds what the file is made of, and every load does it again.
static bool runs_while_loading(const Tokens *f, const Token *t) {
    const Token *name = is(t - 1, "local") ? t + 1 : is(t - 1, "=") && is(t - 3, "local") ? t - 2 : NULL;
    bool called = false;
    if (!name || name->kind != TOKEN_NAME) return false;
    uint32_t depth = 0, function = 0;                      // function: how deep the outermost one begins, counted from 1
    for (uint32_t i = 0; i < f->count; i++) {
        const Token *at = &f->t[i];
        if (is(at, "function") || is(at, "if") || is(at, "do") || is(at, "repeat") || is(at, "{")) {
            depth++;
            if (is(at, "function") && !function) function = depth;
        } else if ((is(at, "end") || is(at, "until") || is(at, "}")) && depth) {
            if (function == depth) function = 0;
            depth--;
        }
        if (at == name || !same(at, name) || at->kind != TOKEN_NAME || is(at - 1, ".") || is(at - 1, ":")) continue;
        if (function || !(is(at + 1, "(") || is(at + 1, "{") || at[1].kind == TOKEN_TEXT)) return false;
        called = true;
    }
    return called;
}

// A variable of the file that a function changes lives outside `state`, so saving, loading and reloading lose it. Only what is certain is
// said: a name that also means something else anywhere in a function is left alone.
static void look_at_locals(const Tokens *f, bool room) {
    enum { BLOCKS = 256, LOCALS = 200 };
    enum { BLOCK, FUNCTION, TABLE } inside[BLOCKS] = {BLOCK};
    uint32_t depth = 0, functions = 0, count = 0;
    struct { const Token *name; bool shadowed, said; } locals[LOCALS];
    for (int round = 0; round < 2; round++) {              // first who is there, then who is changed
        depth = functions = 0;
        bool loads = false;                                // the function that is not inside of another one only runs while the file loads
        for (uint32_t i = 0; i < f->count; i++) {
            const Token *t = &f->t[i];
            if (is(t, "function") || is(t, "if") || is(t, "do") || is(t, "repeat") || is(t, "{")) {
                if (depth < BLOCKS) inside[depth] = is(t, "function") ? FUNCTION : is(t, "{") ? TABLE : BLOCK;
                if (is(t, "function") && !functions) loads = round == 1 && runs_while_loading(f, t);
                functions += depth < BLOCKS && is(t, "function");
                depth++;
            } else if ((is(t, "end") || is(t, "until") || is(t, "}")) && depth) {
                depth--;
                if (depth < BLOCKS && inside[depth] == FUNCTION) functions--;
            }
            if (t->kind != TOKEN_NAME) continue;
            const Token *start = round == 0 ? begins(t) : NULL;
            if (depth == 0 && start && is(start, "local") && !is(t, "function") && count < LOCALS) {
                locals[count].name = t;
                locals[count].shadowed = locals[count].said = false;
                count++;
            }
            if (!functions) continue;
            const bool field = depth > BLOCKS || inside[depth - 1] == TABLE;            // { waves = 1 } names a field and changes nothing
            for (uint32_t k = 0; k < count; k++) {
                if (locals[k].said || !same(locals[k].name, t)) continue;
                if (round == 0) {
                    locals[k].shadowed |= start != NULL;
                    continue;
                }
                if (is(t - 1, ".") || is(t - 1, ":")) continue;
                const Token *after = t + 1;
                while (after->kind != TOKEN_END && (is(after, ".") || is(after, "["))) {                                  // cards[i].x
                    if (is(after, ".")) { after += 2; continue; }
                    int open = 0;
                    do {
                        open += is(after, "[") - is(after, "]");
                        after++;
                    } while (open > 0 && after->kind != TOKEN_END);
                }
                bool list = is(t - 1, "(") && is(t - 3, ".") && is(t - 4, "table") && (is(t - 2, "insert") || is(t - 2, "remove") || is(t - 2, "sort"));
                if (locals[k].shadowed || (loads && functions == 1) || !(list || (is(after, "=") && !field))) continue;
                locals[k].said = true;
                warning("%s:%u: `%.*s` is a local of the file (line %u) and changes during the game, so it is lost when the game is saved or a script is loaded again. Keep it in state%s",
                        f->file, t->line, (int)t->bytes, t->at, locals[k].name->line, room ? " or in the thing" : "");
            }
        }
    }
}

bool is_document(const ScriptFile *file) {
    const size_t bytes = strlen(file->name);
    return bytes < 4 || strcmp(file->name + bytes - 4, ".lua") != 0;
}

// "main.lua:13, cards.lua:4": where a field gets a value. A state that cannot be saved says which field it is, but not which line did it.
void scan_assigned(const ScriptFile *files, uint32_t count, const char *field, char *out, size_t cap) {
    size_t used = 0, places = 0;
    out[0] = 0;
    for (uint32_t i = 0; i < count; i++) {
        if (is_document(&files[i])) continue;
        Source s = {files[i].text, files[i].text + files[i].len, 1};
        for (Token before = {0}, t = next_token(&s), next; t.kind != TOKEN_END; before = t, t = next) {
            next = next_token(&s);
            if (!is(&before, ".") || !is(&t, field) || !is(&next, "=") || places == 4) continue;
            int n = snprintf(out + used, cap - used, "%s%s:%u", used ? ", " : "", files[i].name, t.line);
            if (n > 0 && (size_t)n < cap - used) used += (size_t)n, places++;
        }
    }
    out[used] = 0;
}

// ---- fields of `state` that nobody sets ----
typedef struct { uint64_t *places; uint32_t count; } NameSet;                          // of hashes: two names that share one are taken for the same, and then nothing is said
enum { NAME_PLACES = 1 << 16 };
static bool set_has(NameSet *s, const Token *t, bool add) {                            // was it there already?
    const uint64_t hash = hash_bytes(HASH_START, t->at, t->bytes) | 1;
    uint32_t at = (uint32_t)(hash >> 20) % NAME_PLACES;
    for (; s->places[at]; at = (at + 1) % NAME_PLACES)
        if (s->places[at] == hash) return true;
    if (add) s->places[at] = hash, s->count++;
    return false;
}

// Does the field `t` get a value here? As in a.t = 1, a.t, a.u = 1, 2, { t = 1 } or a["t"] = 1, and nobody asks what a is.
static bool gets_a_value(const Token *t) {
    if (t->kind == TOKEN_TEXT) return is(t - 1, "[") && is(t + 1, "]") && is(t + 2, "=");
    if (t->kind != TOKEN_NAME) return false;
    if (is(t - 1, "{") || is(t - 1, ",") || is(t - 1, ";")) return is(t + 1, "=");
    if (!is(t - 1, ".")) return false;
    if (is(t - 3, "function")) return true;                // function a.t()
    const Token *after = t + 1;
    for (int more = 0; more < 16 && is(after, ","); more++) {                           // the other places of a list
        after++;
        if (after->kind != TOKEN_NAME) return false;
        after++;
        while (is(after, ".") && after[1].kind == TOKEN_NAME) after += 2;
        for (int k = 0; is(after, "[") && k < 32; k++) {
            while (!is(after, "]") && after->kind != TOKEN_END) after++;
            if (after->kind != TOKEN_END) after++;
        }
    }
    return is(after, "=");
}
static bool of_state(const Token *t) { return t->kind == TOKEN_NAME && is(t - 1, ".") && is(t - 2, "state") && !is(t - 3, ".") && !is(t - 3, ":"); }

// `state` as a whole goes somewhere, or state[name] gets a value: then a field may be set where its name does not stand.
static bool goes_elsewhere(const Token *t) {
    if (!is(t, "state") || is(t - 1, ".") || is(t - 1, ":") || is(t + 1, ".")) return false;
    if (is(t + 1, "[")) return t[2].kind != TOKEN_TEXT;
    const Token *from = t - 1;
    while (is(from, ",") && from[-1].kind == TOKEN_NAME) from -= 2;
    if (!is(from, "(")) return true;
    from--;
    while (from->kind == TOKEN_NAME && !is(from, "function") && (is(from - 1, ".") || is(from - 1, ":"))) from -= 2;
    return !is(from, "function") && !is(from - 1, "function");                          // function game.on_tick(state) only names it
}

static bool look_at_state(const Tokens *all, uint32_t count, Arena *a) {
    enum { MOST = 64 };                                    // the rest is said when these are repaired
    NameSet has = {.places = arena_push_zero(a, NAME_PLACES * sizeof(uint64_t), 8)}, said = {.places = arena_push_zero(a, NAME_PLACES * sizeof(uint64_t), 8)};
    if (!has.places || !said.places) return false;
    bool elsewhere = false;
    for (uint32_t i = 0; i < count; i++)
        for (uint32_t k = 0; k < all[i].count; k++) {
            const Token *t = &all[i].t[k];
            if (has.count == NAME_PLACES / 2) return true; // more names than any game has: nobody knows
            if (gets_a_value(t)) set_has(&has, t, true);
            elsewhere |= goes_elsewhere(t);
        }
    for (uint32_t i = 0; i < count; i++)
        for (uint32_t k = 0; k < all[i].count && said.count < MOST; k++) {
            const Token *t = &all[i].t[k];
            if (!of_state(t) || set_has(&has, t, false) || set_has(&said, t, true)) continue;
            Nearest near;
            nearest_start(&near, t->at, t->bytes);
            for (uint32_t f = 0; f < count; f++)
                for (uint32_t n = 0; n < all[f].count; n++)
                    if (gets_a_value(&all[f].t[n])) nearest_try(&near, all[f].t[n].at, all[f].t[n].bytes);
            const char *found = t->bytes > 2 ? nearest_found(&near) : NULL;             // all short names are near each other
            if (elsewhere && !found) continue;
            const int shown = t->bytes < 70 ? (int)t->bytes : 70;
            warning("%s:%u: state.%.*s is read here, and nothing ever sets it%s%s%s", all[i].file, t->line, shown, t->at, found ? ". Did you mean state." : "", found ? found : "", found ? "?" : "");
        }
    return true;
}

// ---- colours that nobody sees ----
// 0xFFCC00 is not yellow: the last two digits are how solid it is, and they are 00.
static bool is_clear(const Token *t) {
    if (t->kind != TOKEN_NUMBER || t->bytes < 5 || t->at[0] != '0' || (t->at[1] != 'x' && t->at[1] != 'X')) return false;
    if (t->at[t->bytes - 1] != '0' || t->at[t->bytes - 2] != '0') return false;
    for (uint32_t i = 2; i < t->bytes; i++)
        if (t->at[i] != '0') return true;
    return false;                                          // 0x00000000 is meant like this
}
// 0xFFCC0000 + solid: the rest of the line makes the colour, and nobody knows it before the game runs.
static bool is_part_of_a_sum(const Token *t) {
    static const char *const SIGNS[] = {"+", "-", "*", "/", "|", "&", "~", "<<", ">>", "//", "%"};
    for (size_t i = 0; i < sizeof SIGNS / sizeof *SIGNS; i++)
        if (is(t + 1, SIGNS[i])) return true;
    return false;
}
// The fifth argument of qge.draw_text or qge.draw_rect, when `t` is the name of this function. False: there is none.
static bool colour_argument(const Token *t, const Token **first, const Token **last) {
    if (!is(t - 1, ".") || !is(t - 2, "qge") || !is(t + 1, "(") || (!is(t, "draw_text") && !is(t, "draw_rect"))) return false;
    int open = 0, commas = 0;
    *first = NULL;
    for (t++; t->kind != TOKEN_END; t++) {
        open += (is(t, "(") || is(t, "{") || is(t, "[")) - (is(t, ")") || is(t, "}") || is(t, "]"));
        if (open == 0 || (open == 1 && is(t, ","))) {
            if (*first) { *last = t - 1; return *last >= *first; }
            if (open == 0) return false;
            if (++commas == 4) *first = t + 1;
        }
    }
    return false;
}
static bool draws_with(const Tokens *all, uint32_t count, const Token *name) {         // GOLD, or colours.gold
    const Token *first, *last;
    for (uint32_t i = 0; i < count; i++)
        for (uint32_t k = 0; k < all[i].count; k++)
            if (colour_argument(&all[i].t[k], &first, &last) && same(last, name) && (first == last || (is(last - 1, ".") && last == first + 2))) return true;
    return false;
}
static void look_at_colours(const Tokens *f, const Tokens *all, uint32_t count) {
    for (uint32_t i = 0; i < f->count; i++) {
        const Token *t = &f->t[i], *first, *last, *name = NULL;
        if (colour_argument(t, &first, &last) && first == last && is_clear(first)) {
            t = first;
        } else if (is_clear(t) && is(t - 1, "=") && !is_part_of_a_sum(t)) {
            name = is(t - 2, ">") ? t - 5 : t - 2;         // local GOLD <const> = 0xFFCC00
            if (name->kind != TOKEN_NAME || (!is(name, "color") && !is(name, "tint") && !draws_with(all, count, name))) continue;
        } else {
            continue;
        }
        const uint32_t shown = t->bytes < 24 ? t->bytes : 24, keeps = shown > 8 ? shown - 2 : shown;
        warning("%s:%u: %.*s%s%.*s: this colour cannot be seen. Colours are 0xRRGGBBAA, and the last two digits, 00, are how solid it is: write %.*sFF",
                f->file, t->line, name ? (int)name->bytes : 0, name ? name->at : "", name ? " = " : "", (int)shown, t->at, (int)keeps, t->at);
    }
}

bool scan_files(const ScriptFile *every, uint32_t every_count, const Known *known, ScanFor what, Arena *a) {
    static Tokens all[SCRIPT_MAX_FILES];
    static ScriptFile files[SCRIPT_MAX_FILES];
    const size_t start = a->pos;
    uint32_t count = 0;
    bool ok = true;
    for (uint32_t i = 0; i < every_count; i++)
        if (!is_document(&every[i])) files[count++] = every[i];
    for (uint32_t i = 0; i < count && ok; i++) ok = read_tokens(&files[i], a, &all[i]);
    for (uint32_t i = 0; i < count && ok; i++) {
        if (what == SCAN_ALL) look_at_names(&all[i], known), look_at_all_art(&all[i], known);
        if (what == SCAN_ALL) look_at_colours(&all[i], all, count);
        if (what == SCAN_ALL && strcmp(files[i].name, "main.lua") == 0) look_at_callbacks(&all[i], all, count);
        look_at_locals(&all[i], known->kinds);
    }
    if (ok && what == SCAN_ALL) ok = look_at_state(all, count, a);
    arena_pop_to(a, start);
    return ok;
}
