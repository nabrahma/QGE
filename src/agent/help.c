// `qge api`, read from kit/api/*.lua so that it cannot go stale, and `qge help`.
#include "agent/inner.h"
#include <stdio.h>
#include <string.h>

// ---- api ----
enum { API_BYTES = 256 * 1024, API_ENTRIES = 256, DOC_LINES = 128, NAME_WIDTH = 40 };
typedef struct { const char *at; uint32_t bytes; } Text;
typedef enum { API_FUNCTION, API_TABLE } ApiKind;
typedef struct {
    ApiKind  kind;
    Text     name, rest;                                   // "qge.add_paper" and "(doc, x, y, angle)"; "Input" and nothing
    Text     value;                                        // of a table: what one of them is called in the examples, "input" or "me"
    Text     docs[DOC_LINES];                              // without the three lines at their start
    uint32_t doc_count;
} ApiEntry;
static struct { char text[API_BYTES]; size_t used; ApiEntry entries[API_ENTRIES]; uint32_t count; Text intro[8]; uint32_t intro_count; const char *examples; } A;

static bool starts(Text t, const char *with) { return t.bytes >= strlen(with) && memcmp(t.at, with, strlen(with)) == 0; }
static bool same(Text t, const char *word) { return t.bytes == strlen(word) && memcmp(t.at, word, t.bytes) == 0; }
static Text skip(Text t, size_t bytes) {
    t.at += bytes;
    t.bytes -= (uint32_t)bytes;
    while (t.bytes && *t.at == ' ') t.at++, t.bytes--;
    return t;
}
static bool in_name(char c) { return c == '_' || c == '.' || c == ':' || (c >= '0' && c <= '9') || (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z'); }
static Text take_name(Text t) {
    uint32_t n = 0;
    while (n < t.bytes && in_name(t.at[n])) n++;
    return (Text){t.at, n};
}
// The type in "integer? the centre", also when it has spaces inside: fun(state: table): integer
static Text take_type(Text t) {
    int depth = 0;
    uint32_t n = 0;
    for (; n < t.bytes; n++) {
        char c = t.at[n];
        if (strchr("(<{", c)) depth++;
        else if (strchr(")>}", c)) depth--;
        else if (c == ' ' && depth <= 0 && (n == 0 || t.at[n - 1] != ':')) break;
    }
    return (Text){t.at, n};
}

static ApiEntry *add_entry(ApiKind kind, Text name, const Text *docs, uint32_t count) {
    for (uint32_t i = 0; i < A.count && kind == API_TABLE; i++)                         // one table can stand in two places
        if (A.entries[i].kind == API_TABLE && A.entries[i].name.bytes == name.bytes && memcmp(A.entries[i].name.at, name.at, name.bytes) == 0) return &A.entries[i];
    if (A.count == API_ENTRIES || !name.bytes) return NULL;
    ApiEntry *e = &A.entries[A.count++];
    *e = (ApiEntry){.kind = kind, .name = name, .doc_count = count};
    memcpy(e->docs, docs, count * sizeof *docs);
    return e;
}

static void read_api(const char *text, bool main_file) {
    Text docs[DOC_LINES];
    uint32_t count = 0;
    ApiEntry *table = NULL;
    for (const char *at = text, *end; *at; at = *end ? end + 1 : end) {
        end = strchr(at, '\n');
        if (!end) end = at + strlen(at);
        Text line = {at, (uint32_t)(end - at)};
        if (starts(line, "---@meta")) continue;
        if (starts(line, "---@class ")) {
            Text name = take_name(skip(line, sizeof "---@class " - 1));
            table = same(name, "qge") ? NULL : add_entry(API_TABLE, name, docs, count);
            count = 0;
        } else if (starts(line, "---@field ") && table) {
            if (table->doc_count < DOC_LINES) table->docs[table->doc_count++] = skip(line, 3);
        } else if (starts(line, "---")) {
            if (count < DOC_LINES) docs[count++] = skip(line, 3);
        } else if (starts(line, "function ")) {
            Text name = take_name(skip(line, 9));
            ApiEntry *e = add_entry(API_FUNCTION, name, docs, count);
            Text rest = {name.at + name.bytes, (uint32_t)(line.at + line.bytes - name.at - name.bytes)};
            const char *close = memchr(rest.at, ')', rest.bytes);
            if (e && close) e->rest = (Text){rest.at, (uint32_t)(close + 1 - rest.at)};
            count = 0;
        } else if (starts(line, "local ") && table) {
            table->value = take_name(skip(line, 6));
            table = NULL;
        } else if (starts(line, "-- ") && main_file && !A.count) {
            if (A.intro_count < 8) A.intro[A.intro_count++] = skip(line, 3);
        } else {
            count = 0;
            table = NULL;
        }
    }
}

static const char *add_file(const char *name) {            // its text, with a zero at the end
    char *to = A.text + A.used;
    int64_t n = plat_read_file(path_join("pack:/kit/api/", name, "").text, to, sizeof A.text - A.used - 1);
    if (n < 0) return NULL;
    size_t kept = 0;
    for (int64_t i = 0; i < n; i++)                        // Git may have made \r\n of the line ends
        if (to[i] != '\r' && to[i]) to[kept++] = to[i];
    to[kept] = 0;
    A.used += kept + 1;
    return to;
}
void api_use(const char *text) {
    A.used = A.count = A.intro_count = 0;
    A.examples = "";
    read_api(text, true);
}

bool api_load(void) {
    char names[1024];
    api_use("");
    if (plat_list_files("pack:/kit/api", ".lua", names, sizeof names) < 0) return false;
    const char *main_text = add_file("qge.lua");
    if (!main_text) return false;
    read_api(main_text, true);
    for (char *at = names, *end; (end = strchr(at, '\n')) != NULL; at = end + 1) {
        *end = 0;
        if (strcmp(at, "qge.lua") == 0) continue;
        const char *text = add_file(at);
        if (!text) return false;
        if (strcmp(at, "examples.lua") == 0) A.examples = text;
        else read_api(text, false);
    }
    return true;
}

static Text last_part(Text name) {                         // "add_paper" of "qge.add_paper"
    for (uint32_t i = name.bytes; i > 0; i--)
        if (name.at[i - 1] == '.' || name.at[i - 1] == ':') return (Text){name.at + i, name.bytes - i};
    return name;
}

FieldAnswer api_field(const char *table, const char *name, size_t bytes, char *fields, size_t cap) {
    FieldAnswer answer = FIELD_NO_TABLE;
    size_t used = 0;
    Text value = {"", 0};
    if (cap) fields[0] = 0;
    for (uint32_t i = 0; i < A.count; i++)
        if (A.entries[i].kind == API_TABLE && same(A.entries[i].name, table)) value = A.entries[i].value;
    for (uint32_t i = 0; i < A.count; i++) {
        const ApiEntry *e = &A.entries[i];
        const uint32_t n = value.bytes;
        bool method = e->kind == API_FUNCTION && n && e->name.bytes > n && memcmp(e->name.at, value.at, n) == 0 && e->name.at[n] == ':';
        if (!method && !(e->kind == API_TABLE && same(e->name, table))) continue;
        if (answer == FIELD_NO_TABLE) answer = FIELD_UNKNOWN;
        for (uint32_t k = 0; k < (method ? 1 : e->doc_count); k++) {
            if (!method && !starts(e->docs[k], "@field ")) continue;
            Text field = method ? last_part(e->name) : take_name(skip(e->docs[k], 7));
            if (field.bytes == bytes && memcmp(field.at, name, bytes) == 0) return FIELD_THERE;
            char wanted[AGENT_WORD + 2];
            snprintf(wanted, sizeof wanted, "%.*s,", field.bytes < AGENT_WORD ? (int)field.bytes : AGENT_WORD, field.at);
            if (method && strstr(fields, wanted)) continue;                             // input.pressed is there twice
            int more = snprintf(fields + used, cap - used, "%s%.*s", used ? ", " : "", (int)field.bytes, field.at);
            if (more > 0 && (size_t)more < cap - used) used += (size_t)more;
        }
    }
    return answer;
}

// The lines between "function examples.<name>(" and "end". That of qge.play is examples.play, that of me:play is examples.me_play.
static const char *find_example(Text name, const char **end) {
    char start[AGENT_WORD * 2];
    if (starts(name, "qge.")) name = last_part(name);
    snprintf(start, sizeof start, "\nfunction examples.%.*s(", (int)name.bytes, name.at);
    for (char *c = start; *c; c++)
        if (*c == ':') *c = '_';
    const char *at = strstr(A.examples, start);
    at = at ? strchr(at + 1, '\n') : NULL;
    *end = at ? strstr(at, "\nend") : NULL;
    return *end ? at + 1 : NULL;
}

// "x: integer, centre" of "x integer centre"
static void say_value(Text name, Text rest) {
    bool optional = name.bytes < rest.bytes && name.at[name.bytes] == '?';
    if (optional) rest = skip(rest, 1);
    Text type = take_type(rest), about = skip(rest, type.bytes);
    say("  %.*s: %.*s%s%s%.*s", (int)name.bytes, name.at, (int)type.bytes, type.at, optional ? ", may be left out" : "", about.bytes ? ", " : "", (int)about.bytes, about.at);
}

static void say_example(const ApiEntry *e) {
    const char *end, *at = find_example(e->name, &end);
    if (!at) return;
    say("Example:");
    for (const char *next; at < end; at = next + 1) {
        next = memchr(at, '\n', (size_t)(end - at));
        if (!next) next = end;
        say("%.*s", (int)(next - at), at);
    }
}
static void say_entry(const ApiEntry *e) {
    say("%.*s%.*s", (int)e->name.bytes, e->name.at, (int)e->rest.bytes, e->rest.at ? e->rest.at : "");
    const bool first = e->doc_count > 30;                  // the example of a long table would be cut off at its end
    if (first) say_example(e);
    for (uint32_t i = 0; i < e->doc_count; i++) {
        Text d = e->docs[i];
        if (starts(d, "@param ") || starts(d, "@field ")) {
            Text name = take_name(skip(d, 7)), rest = {name.at + name.bytes, (uint32_t)(d.at + d.bytes - name.at - name.bytes)};
            say_value(name, rest.bytes && *rest.at == '?' ? rest : skip(rest, 0));
        } else if (starts(d, "@return ")) {
            d = skip(d, 8);
            Text type = take_type(d), about = skip(d, type.bytes);
            say("  gives back: %.*s%s%.*s", (int)type.bytes, type.at, about.bytes ? ", " : "", (int)about.bytes, about.at);
        } else {
            say("  %.*s", (int)d.bytes, d.at);
        }
    }
    if (same(e->name, "qge.play")) {
        char names[4096], list[512] = "";
        size_t used = 0;
        if (plat_list_files("pack:/assets/sounds", ".blob", names, sizeof names) < 0) names[0] = 0;
        for (char *at = names, *end; (end = strstr(at, ".blob\n")) != NULL && used < sizeof list - 80; at = end + 6)
            used += (size_t)snprintf(list + used, sizeof list - used, "%s%.*s", used ? ", " : "", (int)(end - at < 64 ? end - at : 64), at);
        say("  Every game has the sounds %s, and those in its assets/sounds, .wav or .ogg", list);
    }
    if (!first) say_example(e);
}

// The first sentence, and no more of it than fits in a line. It may also end where an explanation begins: "...: { x = 1 }".
static Text first_sentence(Text t) {
    for (uint32_t i = 0; i < t.bytes; i++)
        if ((t.at[i] == '.' && (i + 1 == t.bytes || t.at[i + 1] == ' ')) || (t.at[i] == ':' && i + 1 < t.bytes && t.at[i + 1] == ' ')) return (Text){t.at, i};
    return t;
}
static void say_short(const ApiEntry *e) {                 // one line about a function
    char name[128];
    snprintf(name, sizeof name, "%.*s%.*s", (int)e->name.bytes, e->name.at, (int)e->rest.bytes, e->rest.at ? e->rest.at : "");
    Text about = {"", 0};
    for (uint32_t i = 0; i < e->doc_count && !about.bytes; i++)
        if (!starts(e->docs[i], "@")) about = first_sentence(e->docs[i]);
    if (!about.bytes && e->doc_count && starts(e->docs[0], "@param ")) {                // "sound string a file name in assets/sounds" says enough
        const Text rest = skip(e->docs[0], 7);
        about = skip(rest, take_name(rest).bytes);
        about = skip(about, take_type(about).bytes);
    }
    if (about.bytes) say("%-*s %.*s", NAME_WIDTH, name, (int)about.bytes, about.at);
    else say("%s", name);
}

// Functions that explain themselves share a line, so that all of them together fit on a page.
static bool say_joined(uint32_t *entry) {
    static const struct { const char *first, *last, *about; } JOINED[] = {
        {"qge.shake", "qge.flash", "a blow that is felt: the camera shakes, everything stops for a moment or runs slowly, the picture lights up"},
        {"qge.hold", "qge.clear_stamps", "puts one of game.stamps into the player's hand; closes the lens until the space bar goes down anew; takes the prints off a paper"},
        {"qge.achieve", "qge.log", "an achievement for the player; a line for whoever makes the game"},
        {"qge.text_size", "qge.view", "how large a text is, and how far the picture goes"},
        {"qge.land", "qge.scene", "what the ground of a side room is at this place; change it; what another scene says, without going there"},
        {"qge.room", "qge.follow", "the settings of the room, to read and to write; whom the camera goes with"},
        {"qge.to_screen", "qge.key", "where something of the room is in the picture, and what is printed on the key for an action"},
        {"qge.sin", "qge.sqrt", "the same on every computer"},
        {"input:pressed", "input:wheel", "has it begun in this tick, does it last, has it ended; which way for a menu, and the wheel"},
        {"me:clip_done", "me:aim_joint", "is an animation over, does it pass this moment now; end a layer, mix in a second one in step, turn a head further"},
    };
    for (size_t k = 0; k < sizeof JOINED / sizeof *JOINED; k++) {
        if (!same(A.entries[*entry].name, JOINED[k].first)) continue;
        char line[256];
        size_t used = 0;
        for (uint32_t i = *entry; i < A.count && A.entries[i].kind == API_FUNCTION; i++) {
            const ApiEntry *e = &A.entries[i];
            const int n = snprintf(line + used, sizeof line - used, "%s%.*s%.*s", used ? ", " : "", (int)e->name.bytes, e->name.at, (int)e->rest.bytes, e->rest.at ? e->rest.at : "");
            if (n < 0 || (size_t)n >= sizeof line - used) return false;
            used += (size_t)n;
            if (!same(e->name, JOINED[k].last)) continue;
            say("%s: %s", line, JOINED[k].about);
            *entry = i;
            return true;
        }
    }
    return false;
}

// "radius": a field of a table, for somebody who does not know of which.
static uint32_t say_fields(const char *wanted) {
    uint32_t shown = 0;
    for (uint32_t i = 0; i < A.count; i++) {
        const ApiEntry *e = &A.entries[i];
        for (uint32_t k = 0; k < e->doc_count && e->kind == API_TABLE; k++) {
            if (!starts(e->docs[k], "@field ")) continue;
            const Text field = take_name(skip(e->docs[k], 7));
            if (!same(field, wanted)) continue;
            say("%.*s", (int)e->name.bytes, e->name.at);
            say_value(field, skip((Text){field.at + field.bytes, (uint32_t)(e->docs[k].at + e->docs[k].bytes - field.at - field.bytes)}, 0));
            shown++;
        }
    }
    return shown;
}

// What stands in a scene file. It has the names of the tables in src/world, and a script has three numbers where the file has "0 0 3".
static const struct { const char *head; const PropTable *table; } HEADS[] = {{"[scene]", &SCENE_TABLE}, {"[thing]", &THING_TABLE}};
static void prop_default(const Prop *p, char *out, uint32_t cap) {
    const PropValue v = {.n = {p->def[0], p->def[1], p->def[2]}, .text = ""};
    if (p->kind != PROP_CHOICE) { prop_to_text(p, &v, out, cap); return; }
    const char *choice = p->from;
    for (int n = (int)p->def[0]; n > 0; n--) choice += strcspn(choice, "|") + 1;
    snprintf(out, cap, "%.*s", (int)strcspn(choice, "|"), choice);
}
// "measure_text" is near to no name. So the functions whose name or first line has one of its words, the best three. How many there are.
static bool holds_word(Text t, const char *word, size_t bytes) {                       // at the beginning of a word: "end" is not in "send"
    for (uint32_t i = 0; i + bytes <= t.bytes; i++) {
        size_t k = 0;
        while (k < bytes && (t.at[i + k] | 32) == word[k]) k++;
        if (k == bytes && (i == 0 || !((t.at[i - 1] | 32) >= 'a' && (t.at[i - 1] | 32) <= 'z'))) return true;
    }
    return false;
}
static uint32_t by_words(const char *wanted, char *out, size_t cap) {
    typedef struct { uint32_t score; const ApiEntry *e; } Hit;
    Hit best[3] = {0};
    for (uint32_t i = 0; i < A.count; i++) {
        Hit hit = {0, &A.entries[i]};
        for (const char *at = wanted; *at;) {
            char word[AGENT_WORD];
            size_t n = 0;
            while (*at && !((*at | 32) >= 'a' && (*at | 32) <= 'z')) at++;
            for (; (*at | 32) >= 'a' && (*at | 32) <= 'z'; at++) if (n < sizeof word) word[n++] = (char)(*at | 32);
            if (n < 4) continue;                           // "set", "get", "of" are everywhere
            if (holds_word(hit.e->name, word, n)) hit.score += 3;
            for (uint32_t k = 0; k < hit.e->doc_count; k++)
                if (!starts(hit.e->docs[k], "@") && holds_word(hit.e->docs[k], word, n)) { hit.score++; break; }
        }
        for (int k = 0; k < 3; k++)
            if (hit.score > best[k].score) { const Hit was = best[k]; best[k] = hit; hit = was; }
    }
    uint32_t found = 0;
    size_t used = 0;
    out[0] = 0;
    for (; found < 3 && best[found].score && used < cap; found++) used += (size_t)snprintf(out + used, cap - used, "%s%.*s", found ? ", " : "", (int)best[found].e->name.bytes, best[found].e->name.at);
    return found;
}

static uint32_t say_scene_lines(const char *wanted) {
    uint32_t shown = 0;
    for (size_t t = 0; t < sizeof HEADS / sizeof *HEADS; t++) {
        const int32_t i = prop_find(HEADS[t].table, wanted, (uint32_t)strlen(wanted));
        if (i < 0) continue;
        const Prop *p = &HEADS[t].table->props[i];
        char usual[64];
        prop_default(p, usual, sizeof usual);
        say("In a scene file, below %s: %s = %s   (%s%s%s)", HEADS[t].head, p->name, usual[0] ? usual : "...", usual[0] ? "the usual value" : "usually it is left out", p->kind == PROP_CHOICE ? ", " : "", p->kind == PROP_CHOICE ? p->from : "");
        if (!A.count || p->kind == PROP_THREE) say("  %s", p->help);                    // otherwise the api said it
        shown++;
    }
    return shown;
}
static uint32_t say_document_lines(const char *wanted) {
    uint32_t shown = 0;
    for (int k = 0; k < DOC_BLOCKS; k++) {
        const int32_t i = prop_find(&DOC_BLOCK[k].table, wanted, (uint32_t)strlen(wanted));
        if (i < 0) continue;
        const Prop *p = &DOC_BLOCK[k].table.props[i];
        char usual[64] = "";
        const bool needed = (uint32_t)i < DOC_BLOCK[k].needed, own = p->kind != PROP_COLOR || p->def[0] != 0;        // no colour: that of the paper
        if (!needed && own) prop_default(p, usual, sizeof usual);
        say("In a document, below [%s]: %s = %s   (%s%s%s)", DOC_BLOCK[k].head, p->name, usual[0] ? usual : "...", usual[0] ? "the usual value" : needed ? "it is needed" : "usually it is left out", p->kind == PROP_CHOICE ? ", " : "", p->kind == PROP_CHOICE ? p->from : "");
        if (!shown || p->kind == PROP_PAIR) say("  %s", p->help);
        shown++;
    }
    return shown;
}
static void say_document_names(void) {
    for (int n = 0; n < DOC_BLOCKS; n++) {
        const DocBlock *b = &DOC_BLOCK[(n + DOC_PAPER) % DOC_BLOCKS];              // [paper] and [page] first
        char needed[128] = "", others[256] = "";
        for (uint32_t i = 0; i < b->table.count; i++) {
            char *to = i < b->needed ? needed : others;
            const size_t used = strlen(to), room = i < b->needed ? sizeof needed : sizeof others;
            snprintf(to + used, room - used, "%s%s", used ? " " : "", b->table.props[i].name);
        }
        say("  [%s]%*s%s%s%s%s", b->head, (int)(8 - strlen(b->head)), "", needed[0] ? "needs " : "", needed, needed[0] && others[0] ? ", and can have " : needed[0] ? "" : "can have ", others);
    }
}
static void say_scene_names(void) {
    for (size_t t = 0; t < sizeof HEADS / sizeof *HEADS; t++) {
        const PropTable *table = HEADS[t].table;
        say("Below %s:", HEADS[t].head);
        for (uint32_t i = 0; i < table->count;) {
            char line[512];
            size_t used = 0;
            const char *group = table->props[i].group;
            for (; i < table->count && strcmp(table->props[i].group, group) == 0; i++)
                if (used < sizeof line - 40) used += (size_t)snprintf(line + used, sizeof line - used, " %s", table->props[i].name);
            say("  %-10s%s", group, line);
        }
    }
}

int api_command(const Options *o) {
    if (!api_load()) {
        mistake("the help is missing from the program");
        return end_fail("nothing to show");
    }
    const char *wanted = o->given_count ? o->given[0] : "";
    print_help_only();
    if (!*wanted) {
        for (uint32_t i = 1; i < A.intro_count; i++) say("%.*s", (int)A.intro[i].bytes, A.intro[i].at);
        char tables[512] = "";
        size_t used = 0;
        uint32_t functions = 0;
        for (uint32_t i = 0; i < A.count; i++) {
            const ApiEntry *e = &A.entries[i];
            if (e->kind == API_FUNCTION) {
                const uint32_t from = i;
                if (!say_joined(&i)) say_short(e);
                functions += i - from + 1;
                continue;
            }
            const int n = snprintf(tables + used, sizeof tables - used, "%s%.*s", used ? ", " : "", (int)e->name.bytes, e->name.at);
            if (n > 0 && (size_t)n < sizeof tables - used) used += (size_t)n;
        }
        say("Tables, and what is in them: %s", tables);
        return end_ok("%u functions, %u tables. All about one, with an example: qge api add_paper, qge api Game", functions, A.count - functions);
    }
    print_all();                                           // whoever asks for one table wants all of it
    uint32_t shown = 0;
    Nearest near;
    nearest_start(&near, wanted, strlen(wanted));
    for (uint32_t i = 0; i < A.count; i++) {
        const ApiEntry *e = &A.entries[i];
        Text last = last_part(e->name);
        nearest_try(&near, last.at, last.bytes);
        nearest_try(&near, e->name.at, e->name.bytes);
        if (!same(e->name, wanted) && !same(last, wanted)) continue;
        say_entry(e);
        shown++;
    }
    if (!shown) shown = say_fields(wanted), shown += say_scene_lines(wanted), shown += say_document_lines(wanted);
    if (shown) return end_ok("%s", wanted);
    const char *found = nearest_found(&near);
    char some[256];
    if (!found && by_words(wanted, some, sizeof some)) mistake("there is nothing called %s. Is it one of these? %s", wanted, some);
    else mistake("there is nothing called %s.%s%s%s", wanted, found ? " Did you mean " : "", found ? found : "", found ? "?" : " `qge api` lists everything");
    return end_fail("nothing to show");
}

// ---- help ----
static const struct { const char *command, *text; } PAGES[] = {
    {"", "qge makes and plays games that are folders of text files. No window is needed.\n"
         "  qge new <folder>     make a small game that already runs\n"
         "  qge check [folder]   find the mistakes in all files, without playing far\n"
         "  qge play [folder]    play written input and test what must be true: everything in tests/\n"
         "  qge shot [folder]    a picture of one tick, or up to 12 ticks in one picture\n"
         "  qge state [folder]   what the game remembers at one tick, or what changed since another\n"
         "  qge api [name]       the Lua functions and tables, with examples\n"
         "  qge add <part>       something ready-made for the game: menu, talk, film, runner, rooms, map\n"
         "  qge art [folder]     draw the images that scripts in art/ describe: pixel art, also from models\n"
         "  qge look <name>      one image or model alone: all its pictures, its shape, its size, its colours\n"
         "  qge blender <file>   a .blend or a script for Blender becomes a model\n"
         "  qge export [folder]  the finished game as one file, for people who have no QGE\n"
         "  qge help <command>   everything about one command. `qge help scene`: how a room is written, `qge help document`: a paper,\n                       `qge help light`: lamps and baked light, `qge help languages`: translations,\n                       `qge help style`: colours and sizes that all images keep to\n"
         "Without a folder it is the one you are in. 60 ticks are a second. The screen is 1920 x 1080, 0 0 is its upper left corner.\n"
         "For people, with a window: qge edit [folder], qge run <folder>. `qge help licences`: whose work is in here.\n"
         "Every command ends with one line, OK or FAIL, and the exit code 0, 1 (a mistake in the game) or 2 (in the command).\n"
         "To start: qge new my-game, then read my-game/AGENTS.md"},
    {"run", "qge run <folder>                        plays the game in a window. This one is for people: it ends when they close it\n"
            "  --language de              with the words of languages/de.txt\n"
            "  --record <file>            keeps what they do. `qge play <folder> --input <file>` plays it again without a window\n"
            "Without a window play it with `qge play`, and look at it with `qge shot`."},
    {"edit", "qge edit [folder]                      opens the editor with this project, in a window. This one is for people\n"
             "`qge` alone does the same without a project. Whoever has no window changes the files themselves: the editor reads and writes the same\n"
             "ones, and shows at once what somebody else wrote. Then `qge check`."},
    {"new", "qge new <folder> [--template empty]\n"
            "Makes a folder with a small game that runs, a test for it, and AGENTS.md, which says how to go on.\n"
            "The folder may exist when it is empty. Nothing is ever written over.\n"
            "The templates: empty (one card and a stamp), desk (a whole short game: a telephone exchange with calls, a directory and a report),\n"
            "room (a fight in two rooms: walk, dash and strike, seen from above), side (run, jump, climb and strike in three rooms seen from the\n"
            "side, with a map and a bench), pixel (the same in pixel art: scripts in art/ draw all of its images, and style.txt has the colours)."},
    {"add", "qge add <part> [folder]\n"
            "Copies a ready-made part into the game. From then on it is a file of the game like any other: change it as you like.\n"
            "  menu    lines to choose from with the mouse, the keys and a gamepad: buttons, numbers, choices, yes or no\n"
            "  talk    what people say, with faces and answers, and which talk fits what happened. It brings menu.lua along\n"
            "  film    short scenes in a room: the camera moves, people walk and talk, and the player may skip it\n"
            "  runner  how somebody runs and jumps in a room seen from the side: walls, dashes, double jumps, and what makes it kind\n"
            "  rooms   many such rooms are one world: run out of one and into the next, rest, and what was taken stays taken\n"
            "  map     the map of that world, drawn by itself. It wants the world of `qge add rooms`\n"
            "How each is used stands at the beginning of its file. A file that is there already is never written over."},
    {"check", "qge check [folder]\n"
              "Reads every file and says each mistake as \"ERROR file:line: what. The repair\", as far as it is known. It looks at\n"
              "  the Lua files, beside main.lua and in things/: do they load, is every qge function, sound and document there, does all that counts live in `state`\n"
              "  the rooms in scenes/: every line, also of rooms that the game opens late, and whether main.lua has their kinds\n"
              "  the papers in documents/: every line\n"
              "  the scripts and bots in tests/: is every line right? They are not played, that is `qge play`\n"
              "  the images and models in assets/, which it also makes ready. New animations go into clips.txt\n"
              "  one second of the game without input, and whether it is the same after saving and loading\n"
              "A WARNING does not make it fail. Run it after every change: it is quick."},
    {"play", "qge play [folder]                       every script and every bot in tests/, one after the other\n"
             "qge play [folder] --input <file>        one script, or a recording (.replay)\n"
             "qge play [folder] --bot <file.lua>      a program plays\n"
             "qge play [folder] --ticks <n>           nobody plays\n"
             "  --seed <n>  other random numbers. It is 1 otherwise, so a test always goes the same way\n"
             "  --out <file.replay>  where the recording goes, .qge/replays/ otherwise\n"
             "  --set room=hearth    a value in state before the first tick. Only what new_state() made. In a script: 0 set state.room = \"hearth\"\n"
             "  --times     one more line: how long the rules took, without the picture: 16.67 ms are all there is for both\n"
             "  --seeds 20  twenty games of --input or --bot, each with other random numbers, and a line for each: how often does the bot win?\n"
             "  --show state.won,state.home   what these are at the end of the game, or of each one\n"
             "  --words de  writes every text that was drawn into languages/de.txt, for a translation: qge help languages\n"
             "  --all       tries every tick with drawing, saving and loading. Otherwise only the first 3600 of each game, a minute\n"
             "A script (tests/<name>.play) has one thing in each line, with the tick in front. 60 ticks are a second, the first tick is 1.\n"
             "  30 click 960 540             press and let go. `right` at the end for the right button\n"
             "  40 drag 960 540 300 700 20   take, move for 20 ticks, let go\n"
             "  70 mouse 500 400             only move\n"
             "  72 button left down          and later `button left up`\n"
             "  80 wheel -1                  down. `wheel 1` is up\n"
             "  90 key 1                     takes the first stamp. key 2 to 9: the others. key space: the lens. Also `key 1 down`, `key 1 up`\n"
             "  95 expect state.score >= 3   must be true after tick 95: ==, ~=, <, <=, >, >=, or has \"part of a text\"\n"
             "  95 expect count state.cards == 5\n"
             "  95 expect drawn \"GAME OVER\"  on a paper or written by on_draw. Also `expect not drawn \"...\"`\n"
             "  300 end                      play on until here\n"
             "  # a remark\n"
             "  30 press dash                attack, special, dash, jump, use, first, second or menu. Also `30 down dash`, `34 up dash`\n"
             "  10 move 1 0                  walks this way, x and y on the ground, each from -1 to 1, until another move. `move 0 0` stops.\n"
             "                               0 1 is away from the camera, and up in a menu or in a room seen from the side\n"
             "Only in a game with a room (`qge api Game`):\n"
             "  10 aim 3 -2                  points at this place, x and y on the ground, until another aim or mouse.\n"
             "                               In a room seen from the side it is x and z\n"
             "  95 expect room.Zoe.hp > 0    a thing by its name, or room.imp[17]: its kind and id. `expect count room.imp == 0`\n"
             "What the values are called: `qge state`. Where to click: `qge shot`, times two if the picture is 960 wide.\n"
             "A bot (tests/<name>.lua) is a file that ends with a function. It gets a copy of the state and says the same words, without the tick:\n"
             "  return function(state, tick)\n"
             "    if state.over then return \"end\" end\n"
             "    if tick % 60 == 0 then return \"click 960 540\" end\n"
             "  end\n"
             "Several things in one tick: \"mouse 1 1; key 1\". What it expects is looked at after them, at the end of the tick.\n"
             "It is not asked during a drag, nor in the tick after a click or press.\n"
             "It may keep locals of its own from tick to tick, and error(\"stuck at the door\") makes it fail with your words.\n"
             "It can require the files of the game, and others of tests/: require \"tests/walk\". One that returns a table is not played by itself.\n"
             "It can use what only looks: qge.papers and qge.paper on a desk, qge.find, qge.nearest and the like in a room. It must say end within 36000 ticks."},
    {"shot", "qge shot [folder]                       a picture of tick 60, 960 x 540\n"
             "  --at <tick>                another tick\n"
             "  --input <file>             played with this script, bot or recording until then. Without --at: to its end\n"
             "  --sheet 0:600:50           one picture of many: from tick 0 up to 600, one every 50 ticks, at most 12\n"
             "                             If the game ends before, the last picture shows its last tick\n"
             "  --crop 400,300,480,270     only this part: x, y, width, height on the screen of 1920 x 1080. Drawn new, so small text is sharp\n"
             "  --size 1920x1080           larger or smaller. A larger picture costs more to look at: width x height / 750 tokens\n"
             "  --out <file.png>           where it goes, .qge/shots/ otherwise\n"
             "  --cpu                      draw without the graphics card. It looks the same, but the things of a room are missing\n"
             "  --seed <n>                 other random numbers\n"
             "  --language de              with the words of languages/de.txt: qge help languages\n"
             "  --set room=hearth          a value in state before the first tick, as in qge help play\n"
             "  --times                    what each part of the picture costs the graphics card, and how much of the room is in it. Use --size 1920x1080\n"
             "                             and the computer that counts. In `qge run` F3 shows the same while playing\n"
             "It prints the name of the picture. Look at it with the tool that shows you pictures.\n"
             "A room is drawn as in the window. A bright pink box: this model or image is not there, or `qge cook` was not called yet."},
    {"state", "qge state [folder]                      what the game remembers after tick 60: state, desk with the papers on it, and room\n"
              "  --at <tick>                another tick\n"
              "  --input <file>             played with this script, bot or recording until then. Without --at: to its end\n"
              "  --path state.letters       only this, and what is in it. --path room.imp: all things of a kind, room.Zoe: one of them\n"
              "  --diff <tick>              only what changed since this earlier tick\n"
              "  --changes                  with --path state.phase: every tick in which it became something else, and what\n"
              "  --seed <n>                 other random numbers\n"
              "  --set room=hearth          a value in state before the first tick, as in qge help play\n"
              "  --all                      every line, also when there are more than 40\n"
              "The names it prints are those that `expect` takes in a script. (kind) behind a value: the thing has it from the table of its\n"
              "kind, because it has not changed it yet. `expect` finds it there too."},
    {"api", "qge api [name]\n"
            "Without a name: every function and table in one line each. With a name: all about it, and an example.\n"
            "  qge api add_paper      qge api Input      qge api Doc      qge api radius"},
    {"scene", "A room is a file scenes/<name>.scene, and `scene = \"<name>\"` in the game opens it. It is text:\n"
              "  qge scene 2\n"
              "  [scene]\n"
              "  camera_follow = Zoe\n"
              "  [thing]\n"
              "  name = Zoe\n"
              "  # its rules are kinds = { hero = require \"things/hero\" } in the game, see `qge api Kind`\n"
              "  kind = hero\n"
              "  # metres: right, away from the camera, up. As in Blender\n"
              "  at = 0 -3 0\n"
              "  # a name of your own is a field: me.hp\n"
              "  hp = 100\n"
              "\n"
              "  # each thing has its [thing]. This one is a wall\n"
              "  [thing]\n"
              "  model = box\n"
              "  at = 0 10 0\n"
              "  scale = 20 1 2.5\n"
              "  shape = box\n"
              "  solid = yes\n"
              "  fixed = yes\n"
              "The camera stands on the side of -y. A wall there hides who is behind it: make it low, or leave out its model.\n"
              "Values are 0.5, 0 -3 0, yes, no, #ff8800, or words without quotes. A remark has a line of its own.\n"
              "What is not said is as usual, and `qge api solid` tells what that is. These names have a meaning:"},
    {"document", "A kind of paper is a file documents/<name>.doc, and qge.add_paper(\"<name>\", x, y) puts one of them on the desk. It is text:\n"
                 "  qge document 1\n"
                 "  [paper]\n"
                 "  size = 620 300\n"
                 "  color = #ece3cd\n"
                 "  [text]\n"
                 "  at = 40 40\n"
                 "  size = 28\n"
                 "  text = INCOMING CALL\n"
                 "  # filled with qge.set_text(id, \"request\", \"Mr. Finch, please\")\n"
                 "  [field]\n"
                 "  name = request\n"
                 "  at = 40 110\n"
                 "  size = 32\n"
                 "  # a stamp or a click here tells on_stamp or on_click \"yes\" and 1\n"
                 "  [region]\n"
                 "  name = yes\n"
                 "  at = 40 200\n"
                 "  size = 250 80\n"
                 "  value = 1\n"
                 "  # assets/images/zoe.png, until qge.set_picture(id, \"photo\", \"tom\") shows another one\n"
                 "  [picture]\n"
                 "  at = 470 40\n"
                 "  size = 110 140\n"
                 "  picture = zoe\n"
                 "  name = photo\n"
                 "Places and sizes are whole units, right and down from the upper left corner of the paper. One unit is one unit of the desk.\n"
                 "What comes later lies over what comes earlier. A text is one line, \\n in it begins a new one. A remark has a line of its own.\n"
                 "A second side, as in a passport, begins with [page], and qge.set_page(id, 2) turns to it.\n"
                 "game.docs in Lua can say the same. A name can stand in one of the two only. `qge api DocField` explains the names below [field]:"},
    {"light", "A room has a sun, a sky, up to 32 lamps in one picture, and light that Blender worked out.\n"
              "The sun and the sky stand in [scene]: sun, sun_turn, sun_height, sun_shadow, sky, ground. sun = 0 0 0 is night.\n"
              "A lamp is a thing with a lamp_range:\n"
              "  [thing]\n"
              "  name = Candle\n"
              "  at = 2 3 0\n"
              "  lamp = #ffb060\n"
              "  lamp_range = 6\n"
              "  lamp_power = 4\n"
              "  lamp_flicker = 0.3\n"
              "  # 1 is a black shadow. 8 such lamps can have one at once, or 48 spotlights\n"
              "  lamp_shadow = 1\n"
              "  # metres around the flame in which nothing throws one, such as the bowl that it stands in\n"
              "  lamp_gap = 0.3\n"
              "With lamp_angle = 40 it is a spotlight. It shines straight down, or where the thing looks with lamp_tilt = 45, and lamp_picture = window throws\n"
              "assets/images/window.png: a window, leaves, bars. samples/ember-hall/scenes/chapel.scene has two of them.\n"
              "Light from Blender, for what never moves and shines all around: bounced light, soft shadows, a hundred candles.\n"
              "  1. Give the room one mesh, or a few, and a second UV map: UV > Lightmap Pack.\n"
              "  2. New image, in an Image Texture node with that UV map. Render > Bake with Cycles: Diffuse, without Color.\n"
              "  3. Join that image to Emission of the Principled BSDF, with strength 1, and leave the first UV map to the colour.\n"
              "  4. Export .glb into assets/models. QGE sees the second UV map and takes the picture for baked light; `baked` of the thing says how strong.\n"
              "On such a part sun, sky and ground no longer shine, because they are in the picture already. A lamp comes on top, and one that was baked in too gets\n"
              "lamp_baked = yes. What moves is lit by the lamps and the sun as ever, and its shadow falls on the baked floor.\n"
              "Lamps light what stands in the room. Pictures and papers on the screen have the light that is painted on them.\n"
              "`qge api` ThingFields has every name."},
    {"art", "qge art [folder]                        draws the images that the scripts in art/ describe, into assets/images/\n"
            "  --only <name>              one of them\n"
            "  --check                    draws nothing: is what lies there still what the scripts draw?\n"
            "  --again                    also over an image that somebody changed by hand. Without it that one stays as it is\n"
            "For pixel art, and for test art. It takes a moment, so work like this: draw, `qge look <name>`, see what is wrong, draw again. Three times at least.\n"
            "A file art/hero.lua returns one picture, or a table of them with names. `draw` is called for each picture of the animation:\n"
            "  return { size = { 24, 32 }, anchor = { 12, 31 }, frames = 8, loop = true, draw = function(p, t, frame)\n"
            "    p:limb(0, -20, 0, -12, 4, 3, \"cloth\")                         -- lit from the side that style.txt names\n"
            "    p:with({ x = 2, y = -19, turn = 30 * art.wave(t) }, function() p:limb(0, 0, 0, 8, 2, 1.5, \"skin\") end)\n"
            "  end }\n"
            "  size      of one picture. anchor: where 0 0 is, usually between the feet. x goes to the right, y down\n"
            "  frames    how many. t goes from 0 to 1, in a loop to just before 1, frame counts from 0. It becomes hero@8x1.png by itself\n"
            "  palette   if not that of style.txt: { skin = \"#7a3b3f #c26e56 #f0b48a\" }, a ramp for each material, from dark to bright\n"
            "  outline   \"own\": the darkest colour of what it goes around. \"ink1\": this colour. false: none.   dither, clean = true: `p:clean()` at the end\n"
            "Colours: \"skin2\" is the second of the ramp, \"skin\" alone is lit: the light chooses. false takes away. A pixel is there or it is not, nothing is half.\n"
            "  p:box(x, y, w, h, c)   p:circle(x, y, r, c)   p:oval(x, y, rx, ry, c)   p:ring(x, y, rx, ry, width, c)   p:limb(x1, y1, x2, y2, r1, r2, c)\n"
            "  p:area({ x, y, x, y, x, y }, c)   p:line(x1, y1, x2, y2, c) or p:line({ x, y, ... }, c)   p:dot(x, y, c)\n"
            "  p:light(x, y, r, steps)   p:shade(x, y, r, steps)               what is there gets brighter or darker, along its ramp\n"
            "  p:stamp(x, y, { \".ss.\", \"s##s\" }, { s = \"skin2\", [\"#\"] = \"ink1\" })    a face, a letter, a sign, as it looks\n"
            "  p:fill(x, y, w, h, function(x, y) return \"fire\", 0.7 end)       asks for every pixel: a colour, or a ramp and how bright, 0 to 1. For fire, water, walls\n"
            "  p:with({ x, y, turn, scale, flip }, function() end)   p:outline(c)   p:clean()   p:color(x, y)\n"
            "  art.wave(t)   art.part(t, from, to)   art.keys(t, { { 0, a }, { 0.3, b, \"into\" }, { 1, c } })   art.ease.out(t)   art.mix(a, b, t)   art.clamp(x, low, high)\n"
            "  art.chance(n, seed)   art.noise(x, y, seed)   art.sin(degrees)   art.cos   art.angle(x, y)   art.sparks(t, { count = 12, far = { 6, 14 } }, function(s) p:dot(s.x, s.y, \"fire3\") end)\n"
            "A blow: one or two pictures that lift the arm, one that is all the way there, held twice as long, then slowly back. Rims are one pixel. Fewer colours look better.\n"
            "From a model, for figures that turn or move much: art/models/knight.glb, from `qge blender art/knight.js`, and\n"
            "  { size = { 56, 48 }, anchor = { 24, 46 }, model = \"knight\", clip = \"run\", frames = 8, loop = true, turns = { 90 }, keep = { \"eye\" } }\n"
            "  turns     which sides, 90 looks right, { 0, 45, 90, 135, 180 } gives a row for each.   pitch: from above, degrees.   pixels: for a metre, if not that of style.txt\n"
            "  inks      { steel = \"steel\" }: which ramp a material takes, when the nearest is wrong.   keep: materials so small that they would be lost, such as eyes\n"
            "  draw      with a model it draws over the figure.   lines = false: no lines where one part is before another"},
    {"look", "qge look <name> [folder]                one image or model alone, large, on one picture with everything that is known about it\n"
             "qge look [folder]                       all images and models of the game beside each other, each as large as in the game\n"
             "  --clip <name>              this animation of a model, picture by picture\n"
             "  --out <file.png>           where it goes, .qge/shots/ otherwise\n"
             "An image: every picture of its animation, on light, its shape in black, all of them over each other, its real size, and its colours. Colours that are\n"
             "not in the palette of style.txt have a pink dot.\n"
             "A model: from eight sides, its animations, and its size in metres.\n"
             "Ask of it: can one tell from the shape alone what it is and what it does? Does it jump between two pictures? Do the feet stay on the ground? Can one see it\n"
             "on dark and on light? Then `qge shot`, for in the game there is something behind it.\n"
             "It prints the name of the picture. Look at it with the tool that shows you pictures."},
    {"style", "The file style.txt says what all pictures and models of a game have in common. `qge art` draws with it, and `qge check` says where a file does not\n"
              "keep to it, whoever made it and with whatever. Without the file nothing is checked. Every line is optional.\n"
              "  [style]\n"
              "  pixels = 20                so many pixels of an image are one metre. A sprite with another size gets a WARNING with the sprite_height it needs\n"
              "  light = -1 -1.6            where the light comes from for `qge art`, to the right and down: this one is at the upper left\n"
              "  outline = own              own, a colour such as ink1, or nothing\n"
              "  [palette]\n"
              "  skin = #7a3b3f #c26e56 #f0b48a      a ramp: one material, from dark to bright. Its name is what scripts write\n"
              "  [images]                   for all images. [images hero*] is for those whose name begins with hero, and what it says counts instead\n"
              "  colors = palette           no other colour. Or a number: at most so many\n"
              "  edges = hard               no pixel is half see-through. soft: they may be\n"
              "  size = 32x48               of one picture of it\n"
              "  height = 40..56            pixels from its highest to its lowest one, so that the figures fit together\n"
              "  [models]                   and [models tree*]\n"
              "  colors = palette   triangles = 3000   height = 1.5..2.2      metres\n"
              "With edges = hard an image that was saved enlarged is found, too, with the size that it should have.\n"
              "A good beginning are 5 to 10 ramps with 2 to 5 colours, whose dark ends lean towards blue and whose bright ends lean towards yellow."},
    {"blender", "qge blender <file> [folder]             turns a .blend, or a script that builds something in Blender, into a .glb that games can use. No window\n"
                "  --to <file.glb>            another place, inside of the game\n"
                "  --again                    also over a .glb that `qge blender` did not write\n"
                "A file in art/ becomes art/models/<name>.glb, which `qge art` makes pixel art of. Any other becomes assets/models/<name>.glb, a model of the game.\n"
                "Baku does the work: all of Blender 5.3 without its window, for scripts in JavaScript. `./check baku` in the folder of QGE fetches it once, or QGE_BAKU says\n"
                "where its `ba` is. A mistake comes with its line, console.log is shown, and a script reads and writes nothing outside of its folder. What is hidden from\n"
                "renders (hide_render), such as what a cut-out is made with, stays out of the model. All of bpy is there, `bpy.ops.mesh.primitive_cube_add({ size: 1 })`, and for\n"
                "figures with bones and animations there is qge. x is to the left of the figure, z up, it looks along -y, in metres:\n"
                "  import { Figure } from 'qge';                                  // and import bpy from 'bpy'; when you need it\n"
                "  const f = new Figure('knight', { steel: '#6d7a94', skin: '#c26e56' });\n"
                "  f.bone('hips', [0, 0, 0.85]);                                  // name, the place it turns around, the bone it hangs on\n"
                "  f.bone('chest', [0, 0, 1.0], 'hips');\n"
                "  f.pair('arm', [0.27, 0, 1.36], 'chest');                       // arm.l, and arm.r on the other side\n"
                "  f.limb('chest', [0, 0, 1.0], [0, 0, 1.28], 0.17, 0.23, 'steel'); // bone, from, to, how thick at both ends, colour\n"
                "  f.pair_limb('arm', [0.27, 0, 1.34], [0.31, 0, 0.9], 0.08, 0.07, 'skin');\n"
                "  f.ball(bone, at, radius or [x, y, z], colour)   f.box(bone, middle, size, colour, { turn: [0, 0, 0], taper: 1 })   f.mesh(bone, corners, faces, colour)\n"
                "  f.clip('run', 0.6, { 0: { 'arm.l': 35, 'arm.r': -35 }, 0.5: { 'arm.l': -35, 'arm.r': 35 }, 1: { 'arm.l': 35, 'arm.r': -35 } });\n"
                "                             // seconds, and poses from 0 to 1. Degrees: a number swings forward, [swing, turn, tilt] is all three, and\n"
                "                             // { hips: { swing: 5, move: [0, 0, -0.1] } } moves, too\n"
                "Then `qge look <name> --clip run`. Figures for pixel art want large heads, hands and weapons, thick limbs and few colours: what is thinner than a pixel is lost.\n"
                "A large scene is easier step by step: `ba guide` tells how, then save a .blend. A .blend that a person made by hand in Blender is as good.\n"
                "knight.py works too, with `import qge` and the same names, but only where Blender or the Python package bpy is installed. QGE_BLENDER may say where."},
    {"languages", "The same game for people who read something else. Nothing in main.lua or in a paper changes for it.\n"
                  "1. qge play --words de      plays the tests and writes every text that the game drew into languages/de.txt\n"
                  "2. Put the name into the first line, qge language 1 Deutsch, and the translations on the right:\n"
                  "     The bell rings = Die Glocke läutet\n"
                  "     Day {} = Tag {}\n"
                  "     {} of {} lamps = Von {2} Lampen: {1}\n"
                  "   {} is what changes, a number or a name. {1} and {2} are for a language that wants them in another order. \\n is a new line.\n"
                  "3. qge check                every line, letters that the font lacks, and how many texts have no translation yet\n"
                  "4. qge shot --language de   does it fit where it stands? In a window: qge run <folder> --language de, and what is saved in the file shows at once\n"
                  "Call the first one again when the game has new texts: it adds them and touches nothing else. A text without a translation shows as it was written.\n"
                  "The exported game starts in the language of the computer if there is a file for it, and has a line for it on the pause screen, whose own words are\n"
                  "in the file too. `language = English` in project.qge says what the game itself is written in.\n"
                  "Rules never see a translation: a test expects the text as main.lua writes it, and a recording is the same in every language.\n"
                  "The letters: Latin ones of Europe and the Americas, Cyrillic ones, Chinese and Japanese. zh-CN.txt is simplified Chinese, zh-TW.txt traditional, and\n"
                  "ja.txt Japanese: each writes some characters in its own way. `qge check` looks which Chinese and Japanese letters the game contains and makes\n"
                  "those alone, about 3 KB each, so call it after a change, or they show as boxes. The editor and `qge run` do it by themselves. A text that is only drawn in a moment that no test reaches is not heard:\n"
                  "write it into the file yourself, or a test that gets there."},
    {"export", "qge export [folder]                     the finished game as one file, for people who have no QGE\n"
               "  --to <file>                instead of export/<title>, with .exe at its end on Windows\n"
               "It looks for mistakes first, as `qge check` does, and makes nothing of a game that has some. The file needs nothing next to it. It\n"
               "plays on the system on which it was made: for a Windows game, export on Windows. tests/, AGENTS.md and what assets/ was made of\n"
               "stay out. .qge/export.txt lists what went in, with sizes.\n"
               "project.qge says what the player reads:\n"
               "  title = Ember Hall\n"
               "  maker = Quietide Games\n"
               "  version = 1.0\n"
               "  # a square .png of at least 256 pixels, in the folder of the game\n"
               "  icon = icon.png\n"
               "  # how large the window is when it is not the whole screen. `qge run` opens one like it\n"
               "  window = 1600 900\n"
               "  # how many games a player can keep beside each other, 1 to 3. With 1 the pause screen has no line for them. 3 otherwise\n"
               "  saved_games = 3\n"
               "  # what the game is written in, for a game with languages/. English otherwise\n"
               "  language = English\n"
               "  # only for a game that gets another title after somebody has played it: the old one, so that the saved games are still found\n"
               "  save_folder = Ember\n"
               "Whose work is in every game stands on its pause screen, under Licences: `qge help licences --all`.\n"
               "game.achievements (`qge api Achievement`) are listed there, too. For Steam, give each the same id on its pages, and put the library\n"
               "of its SDK next to the game: steam_api64.dll on Windows, libsteam_api.so on Linux. Without it everything else works the same.\n"
               "Without a title it is `name`. Saved games lie in a folder named after maker and title, and the export says which. So keep the maker, and with a new\n"
               "title write the old one behind `save_folder`."},
};

const char *help_of(const char *command) {
    for (size_t i = 0; i < sizeof PAGES / sizeof *PAGES; i++)
        if (strcmp(PAGES[i].command, command) == 0) return PAGES[i].text;
    return NULL;
}

int help_command(const Options *o) {
    print_help_only();
    static char licences[64 * 1024];
    const char *command = o->given_count ? o->given[0] : "", *text = help_of(command);
    if (strcmp(command, "licences") == 0) {
        const int64_t bytes = plat_read_file("pack:/licences.txt", licences, sizeof licences - 1);
        licences[bytes > 0 ? bytes : 0] = 0;
        text = bytes > 0 ? licences : NULL;
    }
    if (!text) return wrong_use("there is no help about %s. `qge help` lists the commands", command);
    for (const char *at = text, *end; *at; at = *end ? end + 1 : end) {
        end = strchr(at, '\n');
        if (!end) end = at + strlen(at);
        say("%.*s", (int)(end - at), at);
    }
    if (strcmp(command, "scene") == 0) say_scene_names();
    if (strcmp(command, "document") == 0) say_document_names();
    return end_ok("%s", *command ? command : "help");
}
