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

static void look_at_names(const Tokens *f, const DocSet *docs, const char *sounds) {
    static const struct { const char *name, *repair; } MATH[] = {
        {"random", "Use qge.random(n), which is saved and replayed with the game"}, {"randomseed", "Use qge.random(n). `--seed` chooses the numbers"},
        {"sin", ""}, {"cos", ""}, {"tan", ""}, {"asin", ""}, {"acos", ""}, {"atan", ""}, {"exp", ""}, {"log", ""},
    };
    char list[512];
    for (uint32_t i = 0; i < f->count; i++) {
        const Token *t = &f->t[i], *name = t + 2;
        if (t->kind != TOKEN_NAME || is(t - 1, ".") || is(t - 1, ":") || (!is(t + 1, ".") && !is(t + 1, ":")) || name->kind != TOKEN_NAME) continue;
        if (is(t, "qge") && !is_function(name)) unknown_function(f, name);
        for (size_t k = 0; k < sizeof MATH / sizeof *MATH && is(t, "math"); k++)
            if (is(name, MATH[k].name)) mistake("%s:%u: math.%s is not there. %s", f->file, t->line, MATH[k].name, *MATH[k].repair ? MATH[k].repair : "It gives other numbers on other PCs. Use whole numbers, or a table of your own");
        bool input = is(t, "input");
        if ((input || is(t, "stamp")) && !is(t + 3, "=") && api_field(input ? "Input" : "Stamp", name->at, name->bytes, list, sizeof list) == FIELD_UNKNOWN)
            warning("%s:%u: %.*s has no field %.*s. It has %s", f->file, t->line, (int)t->bytes, t->at, (int)name->bytes, name->at, list);

        const Token *text = is(t + 3, "(") ? t + 4 : t + 3;                             // qge.play("ring"), qge.play "ring"
        if (!is(t, "qge") || text->kind != TOKEN_TEXT || is(text + 1, "..")) continue;
        if (is(name, "play") && *sounds) {
            char wanted[80];
            snprintf(wanted, sizeof wanted, "\n%.*s\n", text->bytes < 70 ? (int)text->bytes : 70, text->at);
            if (!strstr(sounds, wanted)) {
                list[0] = 0;
                size_t used = 0;
                for (const char *at = sounds + 1, *end; (end = strchr(at, '\n')) != NULL && used < sizeof list - 80; at = end + 1)
                    used += (size_t)snprintf(list + used, sizeof list - used, "%s%.*s", used ? ", " : "", (int)(end - at < 70 ? end - at : 70), at);
                mistake("%s:%u: there is no sound \"%.*s\". There is %s", f->file, t->line, text->bytes < 70 ? (int)text->bytes : 70, text->at, list);
            }
        }
        if (is(name, "add_paper") && docs) {
            bool there = false;
            size_t used = 0;
            list[0] = 0;
            for (uint32_t k = 0; k < docs->doc_count; k++) {
                there |= strlen(docs->docs[k].name) == text->bytes && memcmp(docs->docs[k].name, text->at, text->bytes) == 0;
                int n = snprintf(list + used, sizeof list - used, "%s%s", used ? ", " : "", docs->docs[k].name);
                if (n > 0 && (size_t)n < sizeof list - used) used += (size_t)n;
            }
            if (!there) mistake("%s:%u: game.docs has no \"%.*s\". It has: %s", f->file, t->line, text->bytes < 70 ? (int)text->bytes : 70, text->at, *list ? list : "nothing");
        }
    }
}

// function game.on_click(state) that nothing calls: somebody guessed a name.
static void look_at_callbacks(const Tokens *main, const Tokens *all, uint32_t count) {
    char list[512];
    for (uint32_t i = 0; i < main->count; i++) {
        const Token *name = &main->t[i];
        bool defined = is(name - 1, ".") && (is(name - 3, "function") || (is(name + 1, "=") && is(name + 2, "function")));
        if (name->kind != TOKEN_NAME || name->bytes < 4 || memcmp(name->at, "on_", 3) != 0 || !defined) continue;
        if (api_field("Game", name->at, name->bytes, list, sizeof list) != FIELD_UNKNOWN) continue;
        uint32_t seen = 0;
        for (uint32_t k = 0; k < count; k++)
            for (uint32_t n = 0; n < all[k].count; n++) seen += same(&all[k].t[n], name);
        if (seen == 1) warning("%s:%u: nothing calls %.*s. A game has %s", main->file, name->line, (int)name->bytes, name->at, strstr(list, "on_") ? strstr(list, "on_") : list);
    }
}

// A variable of the file that a function changes lives outside `state`, so saving, loading and reloading lose it.
static void look_at_locals(const Tokens *f) {
    enum { BLOCKS = 256, LOCALS = 200 };
    bool function[BLOCKS] = {false};
    uint32_t depth = 0, functions = 0, count = 0;
    struct { const Token *name; bool shadowed, said; } locals[LOCALS];
    for (int round = 0; round < 2; round++) {              // first who is there, then who is changed
        depth = functions = 0;
        for (uint32_t i = 0; i < f->count; i++) {
            const Token *t = &f->t[i];
            if (is(t, "function") || is(t, "if") || is(t, "do") || is(t, "repeat")) {
                if (depth < BLOCKS) function[depth] = is(t, "function");
                functions += is(t, "function");
                depth++;
            } else if ((is(t, "end") || is(t, "until")) && depth) {
                depth--;
                if (depth < BLOCKS && function[depth]) functions--;
            }
            if (t->kind != TOKEN_NAME) continue;
            bool declares = is(t - 1, "local") || (is(t - 1, ",") && is(t - 3, "local"));
            if (round == 0 && depth == 0 && declares && !is(t, "function") && count < LOCALS) {
                locals[count].name = t;
                locals[count].shadowed = locals[count].said = false;
                count++;
            }
            if (!functions) continue;
            for (uint32_t k = 0; k < count; k++) {
                if (locals[k].said || !same(locals[k].name, t) || is(t - 1, ".") || is(t - 1, ":")) continue;
                bool argument = (is(t - 1, "(") || is(t - 1, ",")) && (is(t + 1, ")") || is(t + 1, ","));
                if (round == 0) {                          // the same name inside: `local n` or function(n). A call f(n) looks alike, and then nothing is said
                    locals[k].shadowed |= declares || (argument && (is(t - 2, "function") || is(t - 3, "function") || is(t - 1, ",")));
                    continue;
                }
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
                if (locals[k].shadowed || (!is(after, "=") && !list)) continue;
                locals[k].said = true;
                warning("%s:%u: `%.*s` is a local of the file (line %u) and changes during the game, so it is lost when the game is saved or a script is loaded again. Keep it in state",
                        f->file, t->line, (int)t->bytes, t->at, locals[k].name->line);
            }
        }
    }
}

// "main.lua:13, cards.lua:4": where a field gets a value. A state that cannot be saved says which field it is, but not which line did it.
void scan_assigned(const ScriptFile *files, uint32_t count, const char *field, char *out, size_t cap) {
    size_t used = 0, places = 0;
    out[0] = 0;
    for (uint32_t i = 0; i < count; i++) {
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

bool scan_files(const ScriptFile *files, uint32_t count, const DocSet *docs, ScanFor what, Arena *a) {
    static Tokens all[SCRIPT_MAX_FILES];
    char sounds[4096] = "\n", names[4096];
    size_t used = 1, start = a->pos;
    if (plat_list_files("pack:/assets/sounds", ".blob", names, sizeof names) < 0) names[0] = 0;
    for (char *at = names, *end; (end = strstr(at, ".blob\n")) != NULL; at = end + 6) {                                   // "\npaper\nring\n"
        memcpy(sounds + used, at, (size_t)(end - at));
        used += (size_t)(end - at);
        sounds[used++] = '\n';
        sounds[used] = 0;
    }
    if (used == 1) sounds[0] = 0;
    if (what == SCAN_ALL && !api_load()) return false;
    bool ok = true;
    uint32_t main_file = count;
    for (uint32_t i = 0; i < count && ok; i++) {
        ok = read_tokens(&files[i], a, &all[i]);
        if (strcmp(files[i].name, "main.lua") == 0) main_file = i;
    }
    for (uint32_t i = 0; i < count && ok; i++) {
        if (what == SCAN_ALL) look_at_names(&all[i], docs, sounds);
        if (what == SCAN_ALL && i == main_file) look_at_callbacks(&all[i], all, count);
        look_at_locals(&all[i]);
    }
    arena_pop_to(a, start);
    return ok;
}
