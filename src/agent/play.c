// `qge play`: runs input and looks at what must be true.
#include "agent/inner.h"
#include <stdio.h>
#include <string.h>

bool play_visit(Walk *w) {
    bool looked = false;
    char got[WHY_BYTES];
    for (uint32_t i = w->first_line; i < w->next_line; i++) {
        const InputLine *l = &w->lines[i];
        if (l->act != ACT_EXPECT) continue;
        if (!looked) look_at(&w->look, w->app.session, w->scratch, SCRATCH_BYTES);
        looked = true;
        w->expected++;
        if (look_expect(&w->look, w->app.session, &l->expect, got, sizeof got)) continue;
        w->missed++;
        if (w->hands == HANDS_BOT) mistake("%s: tick %u: expect %.*s: %s", w->name, w->tick, (int)l->expect.all_bytes, l->expect.all, got);
        else mistake("%s:%u: tick %u: expect %.*s: %s", w->name, l->line, w->tick, (int)l->expect.all_bytes, l->expect.all, got);
    }
    return true;                                           // one that is wrong does not stop the others from being looked at
}

// tests/start.play gets start.play.replay, for start.lua may stand next to it. A recording that is played again keeps its name.
static Path replay_path(const Walk *w) {
    char name[128];
    snprintf(name, sizeof name, "%.*s", 120, w->name[0] ? path_name(w->name) : "nobody");
    const size_t n = strlen(name);
    if (n > 7 && strcmp(name + n - 7, ".replay") == 0) name[n - 7] = 0;
    if (w->o->seeds) {                                     // one for each game of --seeds
        const size_t end = strlen(name);
        snprintf(name + end, sizeof name - end, ".%llu", (unsigned long long)w->seed);
    }
    return path_join(path_join(w->o->folder, "/.qge/replays/", name).text, ".replay", "");
}

static bool write_replay(Walk *w, char *shown, size_t cap) {
    if (!w->writer.buf) { shown[0] = 0; return true; }     // it was one already
    Path path = w->o->out ? path_out(w->o->out) : replay_path(w);
    size_t n = replay_end(&w->writer, &w->app.rules);
    if (!n && w->tick == 0) { shown[0] = 0; return true; } // the game did not start
    if (!w->o->out) plat_make_folder(path_join(w->o->folder, "/.qge/replays", "").text);
    if (!n || !path.text[0] || !plat_write_file(path.text, w->writer.buf, n)) {
        mistake("no replay was written: %s", n ? plat_error() : "the game is too long for one");
        shown[0] = 0;
        return false;
    }
    snprintf(shown, cap, ", replay %s", path.text);
    return true;
}

// --show state.ending,state.home: what they are now, in one line. False: this game has none of them.
static char shown[1024];
static bool look_at_shown(Walk *w) {
    char list[512], value[sizeof(Short)];
    size_t used = 0;
    if (!w->o->show || !w->tick) return true;
    snprintf(list, sizeof list, "%s", w->o->show);
    look_at(&w->look, w->app.session, w->scratch, SCRATCH_BYTES);
    const World *world = session_world(w->app.session);
    bool any = false;
    for (char *at = list, *end; *at && used < sizeof shown; at = end) {
        end = at + strcspn(at, ",");
        if (*end) *end++ = 0;
        while (*at == ' ') at++;                           // "state.won, state.home" is meant the same
        at[strcspn(at, " ")] = 0;
        if (!*at) continue;
        any |= look_value(&w->look, world, at, value, sizeof value, NULL);
        used += (size_t)snprintf(shown + used, sizeof shown - used, "%s%s = %s", used ? ", " : "", at, value);
    }
    return any;
}
static void nothing_to_show(const Walk *w) {
    shown[0] = 0;
    mistake("--show %s: the game has nothing of that name in tick %u. `qge state` prints the names", w->o->show, w->tick);
}

// One script, bot or replay. `line` says how it went.
static bool play_one(Walk *w, const char *test, char *line, size_t cap) {              // test: a file in tests/; NULL: what the options say
    uint32_t before = mistakes();
    char replay[AGENT_PATH + 16] = "", why[WHY_BYTES];
    line[0] = shown[0] = 0;
    const char *wanted = test ? test : w->o->input ? w->o->input : w->o->bot;
    if (!(test ? walk_test(w, test) : walk_hands(w, w->o->input, w->o->bot))) { snprintf(line, cap, "%s: nothing was played", w->name[0] ? w->name : wanted); return false; }
    if (w->o->ticks != NOT_GIVEN) {
        if (w->hands == HANDS_SCRIPT && w->o->ticks < w->last) {
            mistake("--ticks %u ends before the script, which has something to do until tick %u", w->o->ticks, w->last);
            snprintf(line, cap, "%s: nothing was played", w->name);
            return false;
        }
        w->last = w->o->ticks;
    }
    static uint8_t *buffer;
    if (w->hands != HANDS_REPLAY) {
        if (!w->writer.buf) buffer = arena_push(&w->arena, REPLAY_BYTES, 16);
        if (buffer) replay_begin(&w->writer, buffer, REPLAY_BYTES);
    }
    const char *name = w->name[0] ? w->name : "nobody at the desk";
    bool ran = walk_run(w);
    uint64_t hash = sim_hash(&w->app.rules);
    w->has_shown = look_at_shown(w);                       // now, for survives_reload plays it again
    const bool named = w->has_shown || w->o->seeds;        // of many games only one has to have it, such as state.ending
    if (!named) nothing_to_show(w);
    write_replay(w, replay, sizeof replay);
    if (!named) {
        snprintf(line, cap, "%s: nothing to show", name);
    } else if (!ran) {
        snprintf(line, cap, "%s: the game stopped in tick %u%s", name, w->tick, replay);
    } else if (w->missed) {
        snprintf(line, cap, "%s: %u of %u expectation%s wrong%s", name, w->missed, w->expected, w->expected == 1 ? " was" : "s were", replay);
    } else if (w->hands == HANDS_BOT && !w->finished && w->o->ticks == NOT_GIVEN) {
        mistake("%s: the bot did not say \"end\" within %u ticks, which are ten minutes", w->name, w->tick);
        snprintf(line, cap, "%s: the game was not played to its end%s", name, replay);
    } else if ((!w->o->seeds || w->seed == w->o->seed) && !survives_reload(w, why)) {       // of many games the first one is enough
        mistake("the game is not the same after saving and loading: %s", why);
        scan_files(w->app.scripts, w->app.script_count, &(Known){0}, SCAN_LOCALS, &w->arena);
        snprintf(line, cap, "%s: played, but the game does not survive saving and loading", name);
    } else {
        char part[128] = "";
        if (!walk_tries_all(w) && w->kept == WHOLE_TICKS) snprintf(part, sizeof part, ", drawing, saving and loading tried with the first %d, --all tries every one", WHOLE_TICKS);
        else if (w->kept < w->tick) snprintf(part, sizeof part, ", saving and loading tried only up to tick %u", w->kept);
        snprintf(line, cap, "%s: %u ticks, %u expectation%s, hash %016llx%s%s", name, w->tick, w->expected, w->expected == 1 ? "" : "s", (unsigned long long)hash, part, replay);
    }
    return mistakes() == before;
}

// --times: only the rules, for a picture takes another time in a window. The only line of a command that is not the same every time.
const char *play_busy(float others, uint64_t ns) {
    static char text[128];
    text[0] = 0;                                           // the system counts in hundredths of a second, so of a short game it knows nothing
    if (others > 0.15f && ns > 500000000) snprintf(text, sizeof text, ". Other programs used %d%% of the processor meanwhile, so this says little", (int)(others * 100));
    return text;
}
typedef struct { PlatWork work; uint64_t ns; } Since;
static void say_times(const Walk *w, Since start, bool many) {
    if (!w->times || !w->timed) return;
    uint64_t faster = 0;
    uint32_t at = 0;
    while (at < TIMES - 1 && (faster += w->times[at]) * 100 < w->timed * 99) at++;
    const double end = (at + 1) * 0.01, p99 = at == TIMES - 1 || end > (double)w->slowest ? (double)w->slowest : end;
    say_surely("%llu tick%s, p99 %.2f ms, worst %.2f ms in tick %u%s%s%s", (unsigned long long)w->timed, w->timed == 1 ? "" : "s", p99, (double)w->slowest, w->slowest_tick,
               many ? " of " : "", many ? w->slowest_name : "", play_busy(plat_work_of_others(start.work), plat_now_ns() - start.ns));
}

static void begin_anew(Walk *w, size_t mark) {             // no game sees what another one left behind
    bot_close(w);
    arena_pop_to(&w->arena, mark);
    w->writer.buf = NULL;
    session_set_first(w->app.session, NULL, 0);
    session_load_scripts(w->app.session, w->app.scripts, w->app.script_count);
    w->running = false;
}

// --seeds 20: the same hands and other random numbers, twenty times. A line for each game, so that one sees how often a bot wins.
static int play_seeds(Walk *w) {
    const Options *o = w->o;
    const size_t mark = w->arena.pos;
    uint32_t failed = 0, i;
    bool any = !o->show;
    for (i = 0; i < o->seeds; i++) {
        char line[2 * AGENT_PATH];
        if (i) begin_anew(w, mark);
        w->seed = o->seed + i;
        const bool ok = play_one(w, NULL, line, sizeof line);
        if (w->hands == HANDS_REPLAY) { walk_close(w); return wrong_use("%s is a recording, and that is the same game every time: leave out --seeds", w->name); }
        if (!w->tick) { walk_close(w); return end_fail("%s", line); }                    // it would be the same with every number
        any |= w->has_shown;
        if (ok) say("seed %llu: %u ticks%s%s", (unsigned long long)w->seed, w->tick, shown[0] ? ", " : "", shown);
        else say("seed %llu: FAILED %s%s%s", (unsigned long long)w->seed, line, shown[0] ? ", " : "", shown);
        failed += !ok;
    }
    char name[AGENT_PATH];
    snprintf(name, sizeof name, "%s", w->name[0] ? w->name : "nobody at the desk");
    if (!any) nothing_to_show(w);
    walk_close(w);
    if (!any) return end_fail("%s: nothing to show", name);
    if (failed) return end_fail("%s: %u of %u games did not pass", name, failed, i);
    return end_ok("%s: %u game%s", name, i, i == 1 ? "" : "s");
}

int play_command(const Options *o) {
    static char names[TEST_NAMES];
    char line[2 * AGENT_PATH];
    bool all = !o->input && !o->bot && o->ticks == NOT_GIVEN;
    if (o->input && o->bot) return wrong_use("either --input or --bot, not both");
    if ((o->seeds || o->show) && all) return wrong_use("%s needs --input, --bot or --ticks", o->seeds ? "--seeds" : "--show");
    if (o->seeds && (o->out || o->times)) return wrong_use("--seeds plays many games: leave out %s", o->out ? "--out" : "--times");
    if (o->words && (o->seeds || o->times)) return wrong_use("--words listens to what the game says: leave out %s", o->seeds ? "--seeds" : "--times");
    if (o->out && !all && !may_write(o->out, ".replay", "a recording")) return 2;
    const int64_t found = all ? walk_tests(o, names) : 1;
    if (found < 0) return end_fail("nothing was played");
    if (found == 0)
        return wrong_use("%s/tests has no .play and no .lua files. Say what to play: --input <file>, --bot <file.lua>, or --ticks <n> without touching anything", o->folder);
    if (all && o->out) return wrong_use("--out needs --input, --bot or --ticks");
    Walk *w = walk_open(o, FOR_PLAY);
    if (!w) return end_fail("the game does not load");
    if (!walk_graphics(w, false)) { walk_close(w); return end_fail("the game does not start"); }
    gpu_seal();
    if (o->words && !words_open(w)) { walk_close(w); return end_fail("nothing was played"); }
    if (o->times && !(w->times = arena_push(&w->arena, TIMES * sizeof *w->times, 16))) mistake("not enough memory for --times");
    if (w->times) memset(w->times, 0, TIMES * sizeof *w->times), print_reserve();
    const Since start = {plat_work(), plat_now_ns()};
    if (o->seeds) return play_seeds(w);
    if (!all) {
        bool ok = play_one(w, NULL, line, sizeof line);
        if (shown[0]) say("%s", shown);
        say_times(w, start, false);
        ok &= !o->words || words_close(w);
        walk_close(w);
        return ok ? end_ok("%s", line) : end_fail("%s", line);
    }
    uint32_t count = 0, failed = 0;
    size_t mark = w->arena.pos;
    for (char *at = names, *end; (end = strchr(at, '\n')) != NULL; at = end + 1, count++) {
        *end = 0;
        if (at != names) begin_anew(w, mark);
        const bool ok = play_one(w, at, line, sizeof line);
        if (w->helps) {
            say("not played %s: it returns a table, for the bots that require it", w->name);
            count--;
            continue;
        }
        say("%s %s", ok ? "passed" : "FAILED", line);
        failed += !ok;
    }
    say_times(w, start, true);
    const bool written = !o->words || words_close(w);
    walk_close(w);
    if (!written) return end_fail("the languages could not be written");
    if (!count) return end_fail("nothing was played: every file in tests/ only has something for others");
    if (failed) return end_fail("%u of %u test%s did not pass", failed, count, count == 1 ? "" : "s");
    return end_ok("%u test%s", count, count == 1 ? "" : "s");
}
