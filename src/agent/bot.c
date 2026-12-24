// A bot: a Lua file that plays. It returns a function that gets a copy of `state` and the number of the tick, and says in the words
// of an input script what to do in it. It runs in a script host of its own, so it can neither change the game nor use up its memory.
#include "agent/inner.h"
#include <stdio.h>
#include <string.h>

// The host calls on_tick(state, input) and nothing else. `state` is what the game has, input.x is the tick, and qge.log carries
// the answer: \1 is in front of it, everything else is the bot's own talk.
static const char MAIN[] =
    "local bot = require \"%s\"\n"
    "local game = { docs = {} }\n"
    "%s"                                                    // ROOM, in a game with a room
    "if type(bot) == \"table\" then error(\"\1\", 0) end\n"                             // it has something for other bots
    "if type(bot) ~= \"function\" then error(\"a bot file ends with: return function(state, tick) ... end\", 0) end\n"
    "function game.new_state() return {} end\n"
    "function game.on_start(state) end\n"
    "function game.on_draw(state) end\n"
    "function game.on_tick(state, input)\n"
    "  local words = bot(state, input.x)\n"
    "  if words == nil then return end\n"
    "  if type(words) ~= \"string\" then error(\"a bot returns a text such as \\\"click 960 540\\\", or nothing. This one returned a \" .. type(words), 0) end\n"
    "  qge.log(\"\\1\" .. words)\n"
    "end\n"
    "return game\n";

// The bot sees the room as the game does, with the same kinds, so qge.nearest, qge.find and me:way_to work. It is a copy too.
#define GAME_MODULE "main of the game"
static const char ROOM[] = "game.kinds = require \"" GAME_MODULE "\".kinds or {}\n";

static struct { char main[sizeof MAIN + sizeof ROOM + SCRIPT_NAME_MAX], module[SCRIPT_NAME_MAX + 1], answer[SCRIPT_LINE_MAX + 1]; bool answered; uint32_t tick; World *world; const Session *session; } B;

static void bot_log(void *ctx, const char *text) {
    (void)ctx;
    if (text[0] != '\1') { say("tick %u, bot: %s", B.tick, text); return; }
    snprintf(B.answer, sizeof B.answer, "%s", text + 1);
    B.answered = true;
}
static const char *bot_why(void *ctx) { (void)ctx; return "a bot only looks at state and returns what to do, such as \"click 960 540\""; }
static int32_t no_paper(void *ctx, const char *doc, int32_t x, int32_t y, int32_t angle) { (void)ctx; (void)doc; (void)x; (void)y; (void)angle; return 0; }
static bool no_slide(void *ctx, int32_t id, int32_t x, int32_t y, int32_t ticks) { (void)ctx; (void)id; (void)x; (void)y; (void)ticks; return false; }
static bool no_remove(void *ctx, int32_t id) { (void)ctx; (void)id; return false; }
static bool no_text(void *ctx, int32_t id, const char *field, const char *text) { (void)ctx; (void)id; (void)field; (void)text; return false; }
static void no_play(void *ctx, const char *sound) { (void)ctx; (void)sound; }
static bool see_paper(void *ctx, int32_t id, ScriptPaper *out) { (void)ctx; return desk_paper(session_desk(B.session), session_docs(B.session), id, out); }
static int32_t see_papers(void *ctx, const char *doc, uint32_t nth) {
    const char *why;
    (void)ctx;
    return desk_nth_paper(session_desk(B.session), session_docs(B.session), doc, nth, &why);
}

static bool bot_stopped(Walk *w) {
    char text[4096];
    snprintf(text, sizeof text, "%s", script_error(w->bot));
    if (text[0] == '\1') { w->helps = true; return false; }
    char *ours = strstr(text, "\n  at main.lua:");         // the lines of MAIN, which would be taken for those of the game
    if (ours) *ours = 0;
    const char *place = strstr(text, ".lua:");
    int first = (int)strcspn(text, "\n");
    if (place && place < text + first) say_game_error(text);
    else mistake("%s: %.*s", w->name, first, text);        // said by MAIN, whose lines nobody knows
    return false;
}

void bot_close(Walk *w) {
    if (w->bot) script_destroy(w->bot);
    w->bot = NULL;
}

// Everything that is required by name, beginning with MAIN and the bot itself: files of the game, and for a bot also those of tests/.
// Then the rest of the game, for a name that is only known when its line runs. What is missing here Lua says, with file and line.
static bool gather(Walk *w, ScriptFile files[SCRIPT_MAX_LUA], uint32_t *count) {
    static char tests[TEST_NAMES + 1];
    const App *a = &w->app;
    tests[0] = '\n';
    if (plat_list_files(path_join(w->o->folder, "/tests", "").text, ".lua", tests + 1, TEST_NAMES) < 0) tests[1] = 0;
    for (uint32_t i = 0; i < *count; i++) {
        const bool test = i == 1 || strncmp(files[i].name, "tests/", 6) == 0;
        char name[SCRIPT_NAME_MAX + 1], line[SCRIPT_NAME_MAX + 3];
        for (size_t at = 0; script_next_require(&files[i], &at, name);) {
            ScriptFile found = {0};
            bool known = false;
            for (uint32_t k = 0; k < *count; k++) known |= strcmp(files[k].name, name) == 0;
            for (uint32_t k = 0; k < a->script_count && !known; k++)
                if (strcmp(strcmp(a->scripts[k].name, "main.lua") == 0 ? GAME_MODULE ".lua" : a->scripts[k].name, name) == 0) found = a->scripts[k];
            snprintf(line, sizeof line, "\n%s\n", name + 6 * (strlen(name) > 6));
            if (!known && !found.name && test && strncmp(name, "tests/", 6) == 0 && strstr(tests, line)) {
                const Path path = path_join(w->o->folder, "/", name);
                const int64_t size = plat_file_size(path.text);
                char *text = size >= 0 && size <= SCRIPT_BYTES ? arena_push(&w->arena, (size_t)size + 1, 16) : NULL;
                if (!text || plat_read_file(path.text, text, (size_t)size) != size) { mistake("%s: this file cannot be read, or it is too large", path.text); return false; }
                found = (ScriptFile){.text = text, .len = (size_t)size};
            }
            if (!found.text) continue;
            if (*count == SCRIPT_MAX_LUA) { mistake("%s: the bot, what it requires and the game have more than %d .lua files", w->name, SCRIPT_MAX_LUA - 1); return false; }
            char *kept = arena_push(&w->arena, sizeof name, 1);
            if (!kept) { mistake("not enough memory for the bot"); return false; }
            memcpy(kept, name, sizeof name);
            found.name = kept;
            files[(*count)++] = found;
        }
    }
    for (uint32_t i = 0; i < a->script_count && *count < SCRIPT_MAX_LUA; i++) {
        bool known = is_document(&a->scripts[i]) || strcmp(a->scripts[i].name, "main.lua") == 0;
        for (uint32_t k = 0; k < *count; k++) known |= strcmp(files[k].name, a->scripts[i].name) == 0;
        if (!known) files[(*count)++] = a->scripts[i];
    }
    return true;
}

bool bot_open(Walk *w, const char *file, const char *text, size_t bytes) {
    static const ScriptHost HOST = {.add_paper = no_paper, .slide_paper = no_slide, .remove_paper = no_remove, .set_text = no_text, .play = no_play, .log = bot_log, .why = bot_why,
                                    .paper = see_paper, .nth_paper = see_papers};
    size_t n = strlen(file), folder = strlen(w->o->folder) + 1;
    if (n < 5 || strcmp(file + n - 4, ".lua") != 0) { mistake("%s: a bot is a .lua file", file); return false; }
    const bool below = strcmp(w->o->folder, ".") == 0 && file[0] != '/' && file[0] != '.' && !strchr(file, ':');           // tests/bot.lua, seen from inside of the game
    const char *name = below ? file : strncmp(file, w->o->folder, folder - 1) == 0 && file[folder - 1] == '/' ? file + folder : path_name(file);
    if (strlen(name) > SCRIPT_NAME_MAX) name = path_name(file);
    if (strlen(name) > SCRIPT_NAME_MAX || strcmp(name, "main.lua") == 0) { mistake("%s: a bot needs another name", file); return false; }
    snprintf(B.module, sizeof B.module, "%.*s", (int)(strlen(name) - 4), name);
    if (strpbrk(B.module, "\"\\\n%")) { mistake("%s: a bot needs a simpler name", file); return false; }
    const bool room = session_has_room(w->app.session);
    int length = snprintf(B.main, sizeof B.main, MAIN, B.module, room ? ROOM : "");

    ScriptFile files[SCRIPT_MAX_LUA] = {{"main.lua", B.main, (size_t)length}, {name, text, bytes}};
    uint32_t count = 2;
    if (!gather(w, files, &count)) return false;
    void *memory = arena_push(&w->arena, SCRIPT_MEMORY, 64);
    w->bot = memory ? script_create(memory, SCRIPT_MEMORY, w->seed, &HOST) : NULL;
    if (!w->bot) { mistake("not enough memory for the bot"); return false; }
    B.world = NULL;
    B.session = w->app.session;
    if (room) {
        World *worlds = arena_push(&w->arena, 3 * sizeof *worlds, 16);
        void *work = arena_push(&w->arena, world_work_bytes(), 16);
        WorldWork *made = work ? world_work_init(work, world_work_bytes()) : NULL;
        if (!worlds || !made) { mistake("not enough memory for the bot"); return false; }
        for (int i = 0; i < 3; i++) world_init(&worlds[i]);
        B.world = &worlds[0];
        script_use_room(w->bot, &(ScriptRoom){.world = &worlds[0], .work = made, .kinds = {&worlds[1], &worlds[2]}});
    }
    B.tick = 0;
    return script_load(w->bot, files, count, NULL) && script_start(w->bot) ? true : bot_stopped(w);
}

bool bot_ask(Walk *w, uint32_t tick) {
    char why[WHY_BYTES];
    size_t bytes = session_script_state(w->app.session, w->scratch, SCRATCH_BYTES);
    B.answered = false;
    B.tick = tick;
    if (B.world) *B.world = *session_world(w->app.session);
    if (!bytes || !script_restore(w->bot, w->scratch, bytes)) { mistake("%s: the state cannot be shown to the bot: %s", w->name, script_error(w->bot)); return false; }
    script_seed(w->bot, w->seed * 1000003 + tick);         // numbers of its own, others in every tick; those of the game would betray what comes
    if (!script_tick(w->bot, &(ScriptInput){.x = (int32_t)tick})) return bot_stopped(w);
    if (!B.answered) return true;
    for (const char *at = B.answer, *end; *at; at = *end ? end + 1 : end) {             // more than one thing in a tick: one line each
        end = strpbrk(at, "\n;");
        if (!end) end = at + strlen(at);
        if (strspn(at, " \t") == (size_t)(end - at)) continue;
        InputLine line = {.tick = tick};
        if (w->line_count == BOT_LINES) { mistake("%s: in tick %u it said more than %d things", w->name, tick, BOT_LINES); return false; }
        if (!input_words(at, end, &line, why)) { mistake("%s: in tick %u it said \"%.*s\": %s", w->name, tick, (int)(end - at), at, why); return false; }
        if (line.act == ACT_END) w->finished = true;
        w->lines[w->line_count++] = line;
    }
    return true;
}
