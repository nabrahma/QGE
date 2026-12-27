// The command line, and the one way in which every command prints.
#include "agent/inner.h"
#include <assert.h>
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

// ---- printing ----
// Somebody reads all of this and pays for every word. So a command prints at most about 50 lines, and says what it left out.
// Warnings wait until the end, so that no number of them can hide a mistake: at most as many as mistakes, and only where there is room.
enum { LINES_MAX = 40, COMPLAINTS_MAX = 8, LINE_BYTES = 4096, WARNING_BYTES = 256 * 1024 };
static struct {
    uint32_t lines, lines_max, complaints, held_back, mistakes, warnings;
    char     waiting[WARNING_BYTES];                       // the warnings, line by line
    size_t   waiting_bytes;
    bool     all;
    char    *capture;
    size_t   capture_cap, capture_used;
} P;

void print_start(bool all) {
    P.lines = P.complaints = P.held_back = P.mistakes = P.warnings = 0;
    P.waiting_bytes = 0;
    P.lines_max = LINES_MAX;
    P.all = all;
}
void print_help_only(void) { P.lines_max = LINES_MAX + 3 * COMPLAINTS_MAX; }     // the names of all functions, one line each
void print_all(void) { P.all = true; }
void agent_capture(char *dst, size_t cap) {
    P.capture = dst;
    P.capture_cap = cap;
    P.capture_used = 0;
    if (dst) dst[0] = 0;
}

static void put(const char *text, size_t bytes) {
    if (!P.capture) { plat_print(text, bytes); return; }
    if (bytes >= P.capture_cap - P.capture_used) bytes = P.capture_cap - P.capture_used - 1;
    memcpy(P.capture + P.capture_used, text, bytes);
    P.capture[P.capture_used += bytes] = 0;
}

static size_t make_line(char line[LINE_BYTES], const char *start, const char *format, va_list arguments) {
    size_t n = strlen(start);
    memcpy(line, start, n);
    int more = vsnprintf(line + n, LINE_BYTES - n - 1, format, arguments);
    if (more < 0) more = 0;
    n += (size_t)more < LINE_BYTES - n - 1 ? (size_t)more : LINE_BYTES - n - 2;
    while (n && line[n - 1] == '\n') n--;
    line[n++] = '\n';
    return n;
}
static void put_line(const char *start, const char *format, va_list arguments) {
    static char line[LINE_BYTES];
    put(line, make_line(line, start, format, arguments));
}

static bool room_for(uint32_t *count, uint32_t max) {
    if (P.all || *count < max) { ++*count; return true; }
    P.held_back++;
    return false;
}

void say(const char *format, ...) {
    if (!room_for(&P.lines, P.lines_max)) return;
    va_list arguments;
    va_start(arguments, format);
    put_line("", format, arguments);
    va_end(arguments);
}
void print_reserve(void) { P.lines_max--; }
void say_surely(const char *format, ...) {
    va_list arguments;
    va_start(arguments, format);
    put_line("", format, arguments);
    va_end(arguments);
}
void mistake(const char *format, ...) {
    P.mistakes++;
    if (!room_for(&P.complaints, COMPLAINTS_MAX)) return;
    va_list arguments;
    va_start(arguments, format);
    put_line("ERROR ", format, arguments);
    va_end(arguments);
}
void warning(const char *format, ...) {
    if (P.waiting_bytes + LINE_BYTES > WARNING_BYTES) { P.held_back++; return; }         // more than anybody reads, also with --all
    if (!room_for(&P.warnings, COMPLAINTS_MAX)) return;
    va_list arguments;
    va_start(arguments, format);
    P.waiting_bytes += make_line(P.waiting + P.waiting_bytes, "WARNING ", format, arguments);
    va_end(arguments);
}
uint32_t mistakes(void) { return P.mistakes; }

void print_rest(void) {                        // the warnings, and how much was not said at all
    char line[64];
    uint32_t room = P.all ? UINT32_MAX : P.lines + P.complaints < LINES_MAX + COMPLAINTS_MAX ? LINES_MAX + COMPLAINTS_MAX - P.lines - P.complaints : 0;
    for (const char *at = P.waiting, *end = at + P.waiting_bytes, *next; at < end; at = next) {
        next = (const char *)memchr(at, '\n', (size_t)(end - at)) + 1;
        if (room) put(at, (size_t)(next - at)), room--;
        else P.held_back++;
    }
    P.waiting_bytes = 0;
    if (P.held_back) put(line, (size_t)snprintf(line, sizeof line, "... %u more, use --all\n", P.held_back));
}
int end_ok(const char *format, ...) {
    assert(P.mistakes == 0 && "a command that found a mistake never says OK");
    print_rest();
    va_list arguments;
    va_start(arguments, format);
    put_line("OK ", format, arguments);
    va_end(arguments);
    return 0;
}
int end_fail(const char *format, ...) {
    print_rest();
    va_list arguments;
    va_start(arguments, format);
    put_line("FAIL ", format, arguments);
    va_end(arguments);
    return 1;
}
int wrong_use(const char *format, ...) {
    va_list arguments;
    va_start(arguments, format);
    put_line("ERROR ", format, arguments);
    va_end(arguments);
    print_rest();
    static const char END[] = "FAIL nothing was done, because the command is not right\n";
    put(END, sizeof END - 1);
    return 2;
}

// ---- words ----
uint32_t word_distance(const char *a, size_t a_bytes, const char *b, size_t b_bytes) {
    uint8_t rows[3][AGENT_WORD + 1];                       // Levenshtein's table, of which the last three rows are needed
    if (a_bytes > AGENT_WORD || b_bytes > AGENT_WORD) return AGENT_WORD;
    for (size_t i = 0; i <= b_bytes; i++) rows[0][i] = (uint8_t)i;
    for (size_t k = 1; k <= a_bytes; k++) {
        uint8_t *row = rows[k % 3];
        const uint8_t *above = rows[(k - 1) % 3], *above_that = rows[(k + 1) % 3];
        row[0] = (uint8_t)k;
        for (size_t i = 1; i <= b_bytes; i++) {
            uint32_t best = above[i - 1] + (a[k - 1] != b[i - 1]);
            if (row[i - 1] + 1u < best) best = row[i - 1] + 1u;
            if (above[i] + 1u < best) best = above[i] + 1u;
            if (k > 1 && i > 1 && a[k - 1] == b[i - 2] && a[k - 2] == b[i - 1] && above_that[i - 2] + 1u < best) best = above_that[i - 2] + 1u;      // tunr
            row[i] = (uint8_t)best;
        }
    }
    return rows[a_bytes % 3][b_bytes];
}

void nearest_start(Nearest *n, const char *word, size_t bytes) { *n = (Nearest){.word = word, .bytes = bytes, .distance = AGENT_WORD}; }
void nearest_try(Nearest *n, const char *candidate, size_t bytes) {
    uint32_t distance = word_distance(n->word, n->bytes, candidate, bytes);
    if (distance >= n->distance || bytes >= sizeof n->best) return;
    n->distance = distance;
    memcpy(n->best, candidate, bytes);
    n->best[bytes] = 0;
}
const char *nearest_found(const Nearest *n) {
    uint32_t allowed = n->bytes < 4 ? 1 : n->bytes < 8 ? 2 : (uint32_t)n->bytes / 3;
    return n->distance <= allowed ? n->best : NULL;
}

bool parse_whole(const char *text, size_t bytes, int64_t min, int64_t max, int64_t *out) {
    bool minus = bytes && text[0] == '-';
    if (minus) { text++; bytes--; }
    if (bytes == 0 || bytes > 18) return false;            // 18 digits always fit
    int64_t n = 0;
    for (size_t i = 0; i < bytes; i++) {
        if (text[i] < '0' || text[i] > '9') return false;
        n = n * 10 + (text[i] - '0');
    }
    if (minus) n = -n;
    if (n < min || n > max) return false;
    *out = n;
    return true;
}

// ---- paths ----
Path path_join(const char *a, const char *b, const char *c) {
    Path p;
    int n = snprintf(p.text, sizeof p.text, "%s%s%s", a, b, c);
    if (n < 0 || (size_t)n >= sizeof p.text) p.text[0] = 0;
    return p;
}
bool may_write(const char *file, const char *ending, const char *what) {
    const size_t n = strlen(file), m = strlen(ending);
    if (n <= m || strcmp(file + n - m, ending) != 0 || file[n - m - 1] == '/') { wrong_use("--out %s: %s is a %s file", file, what, ending); return false; }
    const int64_t bytes = plat_file_size(file);
    if (bytes < 0 && !plat_is_folder(file)) return true;
    uint8_t *old = bytes > 0 && bytes < REPLAY_BYTES ? malloc((size_t)bytes) : NULL;
    const bool ours = old && plat_read_file(file, old, (size_t)bytes) == bytes && (strcmp(ending, ".png") == 0 ? png_is_ours(old, (size_t)bytes) : bytes >= 4 && memcmp(old, "QGER", 4) == 0);
    free(old);
    if (!ours) wrong_use("--out %s: this is there already, and it is not %s that qge has made. Choose another name", file, what);
    return ours;
}
Path path_out(const char *file) {
    const Path path = path_join(file, "", "");
    Path folder = path;
    folder.text[path_name(folder.text) - folder.text] = 0;
    if (folder.text[0]) plat_make_folder(folder.text);     // when that does not work, writing the file says why
    return path;
}
const char *path_name(const char *path) {
    const char *slash = strrchr(path, '/'), *back = strrchr(path, '\\');
    if (back && (!slash || back > slash)) slash = back;
    return slash ? slash + 1 : path;
}
bool folder_is_project(const Options *o) {
    if (!plat_is_folder(o->folder)) {
        wrong_use("%s: there is no such folder. `qge new %s` makes a game there", o->folder, o->folder);
        return false;
    }
    if (plat_file_size(path_join(o->folder, "/", "main.lua").text) >= 0) return true;
    wrong_use("%s: this folder has no main.lua, so it is not a game", o->folder);
    return false;
}

bool agent_note_program(const char *project) {
    Path folder = path_join(project, "/.qge", ""), file = path_join(folder.text, "/program", ""), text = path_join(plat_exe_path(), "\n", "");
    Path ignore = path_join(folder.text, "/.gitignore", "");                    // this folder keeps itself out of everybody's repository
    return folder.text[0] && file.text[0] && ignore.text[0] && text.text[0] && plat_make_folder(folder.text)
        && plat_write_file(file.text, text.text, strlen(text.text)) && plat_write_file(ignore.text, "*\n", 2);
}

// ---- the command line ----
typedef enum { HAS_FOLDER = 1, HAS_NAME = 2, NEW_FOLDER = 4 } Needs;
static const struct { const char *name; int (*run)(const Options *); unsigned needs; } COMMANDS[] = {
    {"new", new_command, NEW_FOLDER},
    {"add", add_command, HAS_NAME},
    {"check", check_command, HAS_FOLDER},
    {"play", play_command, HAS_FOLDER},
    {"shot", shot_command, HAS_FOLDER},
    {"art", art_command, HAS_FOLDER},
    {"look", view_command, HAS_NAME},
    {"blender", blender_command, HAS_NAME},
    {"state", state_command, HAS_FOLDER},
    {"export", export_command, HAS_FOLDER},
    {"api", api_command, HAS_NAME},
    {"help", help_command, HAS_NAME},
};
enum { COMMAND_COUNT = sizeof COMMANDS / sizeof *COMMANDS };

static const struct { const char *name, *commands; } OPTIONS[] = {
    {"--template", "new"}, {"--input", "play shot state"}, {"--bot", "play shot state"}, {"--seed", "play shot state"}, {"--ticks", "play"}, {"--times", "play shot"}, {"--set", "play shot state"},
    {"--at", "shot state"}, {"--diff", "state"}, {"--path", "state"}, {"--changes", "state"}, {"--seeds", "play"}, {"--show", "play"}, {"--sheet", "shot"}, {"--crop", "shot"}, {"--size", "shot"},
    {"--cpu", "shot"}, {"--out", "play shot look"}, {"--to", "export blender"}, {"--words", "play"}, {"--language", "shot"}, {"--only", "art"}, {"--again", "art blender"}, {"--check", "art"}, {"--clip", "look"}, {"--all", "new add check play shot state api help export art look blender"},
};
enum { OPTION_COUNT = sizeof OPTIONS / sizeof *OPTIONS };

static bool has_word(const char *words, const char *word) {
    size_t n = strlen(word);
    for (const char *at = words; (at = strstr(at, word)) != NULL; at += n)
        if ((at == words || at[-1] == ' ') && (at[n] == ' ' || !at[n])) return true;
    return false;
}

static int no_such_option(const char *option, size_t bytes, const char *command) {
    char list[256] = "";
    size_t used = 0;
    for (size_t i = 0; i < OPTION_COUNT; i++)
        if (has_word(OPTIONS[i].commands, command)) used += (size_t)snprintf(list + used, sizeof list - used, "%s%s", used ? ", " : "", OPTIONS[i].name);
    return wrong_use("qge %s has no option %.*s. It has %s", command, (int)bytes, option, list);
}

// Reads "12", "0:600:50" or "960x540" into whole numbers. The number of them, 0 when something is wrong.
static uint32_t numbers(const char *text, const char *between, int64_t max, int64_t *out, uint32_t cap) {
    uint32_t count = 0;
    for (;;) {
        size_t n = strcspn(text, between);
        if (count == cap || !parse_whole(text, n, 0, max, &out[count])) return 0;
        count++;
        if (!text[n]) return count;
        text += n + 1;
    }
}

// tests\\b.lua is tests/b.lua. Everything behind the command line knows only the second.
static const char *with_slashes(const char *path) {
    static char kept[5][AGENT_PATH];                       // the folder, --input, --bot, --out, --to
    static uint32_t next;
    const size_t n = strlen(path);
    if (!strchr(path, '\\') || n >= AGENT_PATH) return path;                            // too long is said by whoever wants to use it
    char *to = kept[next++ % 5];
    for (size_t i = 0; i <= n; i++) to[i] = path[i] == '\\' ? '/' : path[i];
    return to;
}

static int read_option(Options *o, const char *name, const char *value) {              // 0 = fine
    int64_t n[4];
    if (strcmp(name, "--input") == 0) o->input = with_slashes(value);
    else if (strcmp(name, "--bot") == 0) o->bot = with_slashes(value);
    else if (strcmp(name, "--out") == 0) o->out = with_slashes(value);
    else if (strcmp(name, "--to") == 0) o->target = with_slashes(value);
    else if (strcmp(name, "--path") == 0) o->path = value;
    else if (strcmp(name, "--show") == 0) o->show = value;
    else if (strcmp(name, "--template") == 0) o->template = value;
    else if (strcmp(name, "--only") == 0) o->only = value;
    else if (strcmp(name, "--clip") == 0) o->clip = value;
    else if (strcmp(name, "--words") == 0 || strcmp(name, "--language") == 0) {
        const size_t letters = strspn(value, "abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ-");
        if (!letters || value[letters] || letters > 15) return wrong_use("%s takes the code of a language, such as de or pt-BR, not %s", name, value);
        *(strcmp(name, "--words") == 0 ? &o->words : &o->language) = value;
    }
    else if (strcmp(name, "--set") == 0) {
        const char *equals = strchr(value, '=');
        if (!equals || equals == value) return wrong_use("--set takes a name in state and its value, such as --set room=hearth, not %s", value);
        if (o->set_count == SCRIPT_SETS) return wrong_use("there are more than %d --set", SCRIPT_SETS);
        o->sets[o->set_count++] = (ScriptSet){.path = value, .path_bytes = (uint32_t)(equals - value), .value = equals + 1, .value_bytes = (uint32_t)strlen(equals + 1)};
    }
    else if (strcmp(name, "--seed") == 0) {
        if (numbers(value, "", INT64_MAX, n, 1) != 1) return wrong_use("--seed takes a whole number, not %s", value);
        o->seed = (uint64_t)n[0];
    } else if (strcmp(name, "--seeds") == 0) {
        if (numbers(value, "", SEEDS_MAX, n, 1) != 1 || !n[0]) return wrong_use("--seeds takes how many games to play, from 1 to %d, not %s", SEEDS_MAX, value);
        o->seeds = (uint32_t)n[0];
    } else if (strcmp(name, "--sheet") == 0) {
        uint32_t count = numbers(value, ":", TICKS_MAX, n, 3);
        if (count < 2 || n[1] <= n[0] || (count == 3 && n[2] == 0)) return wrong_use("--sheet takes from:to:step in ticks, such as 0:600:50, not %s", value);
        o->sheet = true;
        o->from = (uint32_t)n[0];
        o->to = (uint32_t)n[1];
        if (count == 3) o->step = (uint32_t)n[2];
    } else if (strcmp(name, "--crop") == 0) {
        if (numbers(value, ", ", CANVAS_W, n, 4) != 4 || n[2] < 16 || n[3] < 16 || n[0] + n[2] > CANVAS_W || n[1] + n[3] > CANVAS_H)
            return wrong_use("--crop takes x,y,width,height inside of 1920 x 1080, at least 16 wide and high, not %s", value);
        for (int i = 0; i < 4; i++) o->crop[i] = (int32_t)n[i];
    } else if (strcmp(name, "--size") == 0) {
        if (numbers(value, "x", 1920, n, 2) != 2 || n[0] < 64 || n[1] < 64) return wrong_use("--size takes width x height in pixels, such as 960x540, not %s", value);
        o->width = (uint32_t)n[0];
        o->height = (uint32_t)n[1];
    } else {
        uint32_t *to = strcmp(name, "--at") == 0 ? &o->at : strcmp(name, "--diff") == 0 ? &o->diff : &o->ticks;
        if (numbers(value, "", TICKS_MAX, n, 1) != 1) return wrong_use("%s takes a tick from 0 to %d, not %s", name, TICKS_MAX, value);
        *to = (uint32_t)n[0];
    }
    return 0;
}

static int read_options(Options *o, int argc, char **argv) {
    for (int i = 2; i < argc; i++) {
        const char *word = argv[i], *equals = strchr(word, '='), *value = NULL;
        if (word[0] != '-') {
            if (o->given_count == 2) return wrong_use("qge %s does not know what to do with %s", o->command, word);
            o->given[o->given_count++] = word;
            continue;
        }
        size_t bytes = equals ? (size_t)(equals - word) : strlen(word), k = 0;
        while (k < OPTION_COUNT && (strlen(OPTIONS[k].name) != bytes || memcmp(OPTIONS[k].name, word, bytes) != 0)) k++;
        if (k == OPTION_COUNT || !has_word(OPTIONS[k].commands, o->command)) return no_such_option(word, bytes, o->command);
        if (strcmp(OPTIONS[k].name, "--all") == 0) { o->all = true; continue; }
        if (strcmp(OPTIONS[k].name, "--cpu") == 0) { o->cpu = true; continue; }
        if (strcmp(OPTIONS[k].name, "--again") == 0) { o->again = true; continue; }
        if (strcmp(OPTIONS[k].name, "--check") == 0) { o->compare = true; continue; }
        if (strcmp(OPTIONS[k].name, "--times") == 0) { o->times = true; continue; }
        if (strcmp(OPTIONS[k].name, "--changes") == 0) { o->changes = true; continue; }
        if (equals) value = equals + 1;
        else if (i + 1 < argc) value = argv[++i];
        if (!value || !*value) return wrong_use("%s needs something after it. See qge help %s", OPTIONS[k].name, o->command);
        int code = read_option(o, OPTIONS[k].name, value);
        if (code) return code;
    }
    return 0;
}

int agent_main(int argc, char **argv) {
    static char folder[AGENT_PATH];
    Options o = {.command = argc > 1 ? argv[1] : "help", .folder = "", .at = NOT_GIVEN, .diff = NOT_GIVEN, .ticks = NOT_GIVEN, .step = NOT_GIVEN, .seed = 1};
    print_start(false);
    if (strcmp(o.command, "--help") == 0 || strcmp(o.command, "-h") == 0) o.command = "help";
    size_t k = 0;
    while (k < COMMAND_COUNT && strcmp(COMMANDS[k].name, o.command) != 0) k++;
    if (k == COMMAND_COUNT) {
        static const char *const OTHERS[] = {"run", "edit", "replay", "cook"};
        Nearest near;
        nearest_start(&near, o.command, strlen(o.command));
        for (size_t i = 0; i < COMMAND_COUNT; i++) nearest_try(&near, COMMANDS[i].name, strlen(COMMANDS[i].name));
        for (size_t i = 0; i < sizeof OTHERS / sizeof *OTHERS; i++) nearest_try(&near, OTHERS[i], strlen(OTHERS[i]));
        const char *found = nearest_found(&near);
        return wrong_use("there is no command %s.%s%s%s `qge help` lists them", o.command, found ? " Did you mean " : "", found ? found : "", found ? "?" : "");
    }
    for (int i = 2; i < argc; i++)
        if (strcmp(argv[i], "--help") == 0 || strcmp(argv[i], "-h") == 0) return help_command(&(Options){.command = "help", .given = {o.command}, .given_count = 1});
    int code = read_options(&o, argc, argv);
    if (code) return code;
    print_start(o.all);

    if (o.given_count > 1 && strcmp(o.command, "add") != 0 && strcmp(o.command, "look") != 0 && strcmp(o.command, "blender") != 0)
        return wrong_use("qge %s does not know what to do with %s", o.command, o.given[1]);
    if (!(COMMANDS[k].needs & HAS_NAME)) {
        const char *given = o.given_count ? with_slashes(o.given[0]) : "";
        if (!*given && COMMANDS[k].needs & NEW_FOLDER) return wrong_use("qge new needs a name for the folder, such as `qge new my-game`");
        if (!*given) given = ".";                          // in the folder of the game nobody has to say which game
        size_t n = strlen(given);
        while (n > 1 && given[n - 1] == '/') n--;
        if (n >= sizeof folder - 256) return wrong_use("the path of the folder is too long");
        memcpy(folder, given, n);
        folder[n] = 0;
        o.folder = folder;
        if (COMMANDS[k].needs & HAS_FOLDER && !folder_is_project(&o)) return 2;
    }
    return COMMANDS[k].run(&o);
}
