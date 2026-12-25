#include "sim/sim.h"
#include "base/test.h"
#include "sim/toy_rules.h"

// Somebody playing: the cursor wanders, buttons and keys go up and down, sometimes the wheel turns.
static InputFrame play(Pcg32 *r, const InputFrame *before, uint32_t tick) {
    InputFrame in = *before;
    uint32_t held = in.buttons & 0xFF;
    in.tick = tick;
    in.cursor_x = (int16_t)toy_clamp(in.cursor_x + (int32_t)pcg32_below(r, 801) - 400, TOY_W);
    in.cursor_y = (int16_t)toy_clamp(in.cursor_y + (int32_t)pcg32_below(r, 801) - 400, TOY_H);
    if (pcg32_below(r, 20) == 0) held ^= BUTTON_LEFT;
    if (pcg32_below(r, 50) == 0) held ^= BUTTON_RIGHT;
    in.buttons = input_buttons(held, pcg32_below(r, 8) == 0 ? (int)pcg32_below(r, 7) - 3 : 0);
    if (pcg32_below(r, 60) == 0) in.keys ^= (uint16_t)(1u << pcg32_below(r, 3));
    const uint32_t sticks = pcg32_below(r, 100) == 0 ? 'a' + pcg32_below(r, 26) : 0;
    memcpy(&in.move_x, &sticks, sizeof sticks);
    return in;
}

static void make_log(InputFrame *log, uint32_t count, uint64_t seed) {
    Pcg32 r;
    pcg32_seed(&r, seed, 7);
    InputFrame in = {0};
    for (uint32_t i = 0; i < count; i++) log[i] = in = play(&r, &in, i);
}

static uint64_t run_ticks(const SimRules *rules, const InputFrame *log, uint32_t count) {
    for (uint32_t i = 0; i < count; i++) CHECK(rules->step(rules->state, &log[i]));
    return sim_hash(rules);
}

// ---- the hash and the save ----
static uint32_t two_sections(void *state, SimSection out[SIM_MAX_SECTIONS]) {
    memcpy(out, state, 2 * sizeof *out);
    return 2;
}

TEST(sim_hash_covers_names_and_values) {
    SimSection s[2] = {{"ab", 1}, {"c", 2}};
    SimRules rules = {.state = s, .sections = two_sections};
    uint64_t hash = sim_hash(&rules);
    test_digest("sim_hash_covers_names_and_values", hash);
    s[1].hash = 3;
    CHECK(sim_hash(&rules) != hash);
    s[1] = (SimSection){"d", 2};
    CHECK(sim_hash(&rules) != hash);
    s[0].name = "a";
    s[1].name = "bc";
    CHECK(sim_hash(&rules) != hash);
}

TEST(sim_every_saved_byte_reaches_the_hash) {
    static InputFrame log[500];
    static Toy t, other;
    SimRules rules = toy_rules(&t), copy = toy_rules(&other);
    make_log(log, 500, 3);
    rules.init(&t, 3);
    uint64_t hash = run_ticks(&rules, log, 500);
    uint8_t save[1024];
    size_t size = rules.save(&t, save, sizeof save);
    CHECK(size > 200);
    CHECK_EQ(rules.save(&t, save, size - 1), 0);
    CHECK_EQ(rules.save(&t, save, size), size);
    uint32_t loaded = 0;
    for (size_t i = 0; i < size; i++) {
        save[i] ^= 2;
        copy.init(&other, 1);
        uint64_t before = sim_hash(&copy);
        if (copy.load(&other, save, size)) { loaded++; CHECK(sim_hash(&copy) != hash); }
        else CHECK(sim_hash(&copy) == before);                // a refused save changes nothing
        save[i] ^= 2;
    }
    CHECK(loaded > size / 3);
    for (size_t i = 0; i < size; i++) CHECK(!copy.load(&other, save, i));
    CHECK(!copy.load(&other, save, size + 1));
}

// ---- save, start a new process, load, go on ----
enum { SAVE_SEEDS = 200, SAVE_BEFORE = 400, SAVE_AFTER = 600, SAVE_SLOT = 512 };
typedef struct { uint8_t saves[SAVE_SEEDS][SAVE_SLOT]; uint32_t sizes[SAVE_SEEDS]; } Saves;

// The file sits next to this program, so test runs from two build folders cannot meet.
static bool program_path(char *path, size_t cap, const char *extension) {
    char program[1024] = {0};
#ifdef _WIN32
    char *found = NULL;
    if (_get_pgmptr(&found) == 0 && found) snprintf(program, sizeof program, "%s", found);
#else
    FILE *f = fopen("/proc/self/cmdline", "rb");   // zero-terminated arguments, the first is the program
    if (f && fread(program, 1, sizeof program - 1, f) == 0) program[0] = 0;
    if (f) fclose(f);
#endif
    int n = snprintf(path, cap, "%s%s", program, extension);
    return program[0] && n > 0 && (size_t)n < cap;
}

static bool whole_file(const char *path, const char *mode, void *data, size_t bytes) {
    FILE *f = fopen(path, mode);
    if (!f) return false;
    bool ok = (mode[0] == 'r' ? fread(data, bytes, 1, f) : fwrite(data, bytes, 1, f)) == 1;
    return fclose(f) == 0 && ok;
}

// Started by the next test with --child=1. On its own it has nothing to do.
TEST(sim_child_process) {
    if (!test_option("child", 0)) return;
    static Saves saves;
    static InputFrame after[SAVE_AFTER];
    static Toy t;
    SimRules rules = toy_rules(&t);
    char path[1100];
    CHECK(program_path(path, sizeof path, ".saves") && whole_file(path, "rb", &saves, sizeof saves));
    uint64_t all = HASH_START;
    for (uint32_t seed = 0; seed < SAVE_SEEDS; seed++) {
        memset(&t, 0xA5, sizeof t);                            // whatever load forgets stays wrong
        CHECK(saves.sizes[seed] <= SAVE_SLOT && rules.load(&t, saves.saves[seed], saves.sizes[seed]));
        make_log(after, SAVE_AFTER, 1000 + seed);
        uint64_t hash = run_ticks(&rules, after, SAVE_AFTER);
        all = hash_bytes(all, &hash, sizeof hash);
    }
    CHECK(whole_file(path, "wb", &all, sizeof all));
}

TEST(sim_saves_load_in_a_new_process) {
    static InputFrame before[SAVE_BEFORE], after[SAVE_AFTER];
    static Saves saves;
    static Toy t;
    SimRules rules = toy_rules(&t);
    Pcg32 r;
    pcg32_seed(&r, 200, 1);
    uint64_t straight = HASH_START;
    for (uint32_t seed = 0; seed < SAVE_SEEDS; seed++) {
        make_log(before, SAVE_BEFORE, seed);
        make_log(after, SAVE_AFTER, 1000 + seed);
        rules.init(&t, seed);
        run_ticks(&rules, before, pcg32_below(&r, SAVE_BEFORE));
        saves.sizes[seed] = (uint32_t)rules.save(&t, saves.saves[seed], SAVE_SLOT);
        CHECK(saves.sizes[seed] > 0);
        uint64_t hash = run_ticks(&rules, after, SAVE_AFTER);  // this one is never interrupted
        straight = hash_bytes(straight, &hash, sizeof hash);
    }
    char path[1100], program[1100], command[1400];
    CHECK(program_path(path, sizeof path, ".saves") && program_path(program, sizeof program, ""));
    CHECK(whole_file(path, "wb", &saves, sizeof saves));
#ifdef _WIN32
    snprintf(command, sizeof command, "\"\"%s\" --filter=sim_child_process --child=1\"", program);   // cmd strips the outer quotes
#else
    snprintf(command, sizeof command, "\"%s\" --filter=sim_child_process --child=1", program);
#endif
    CHECK_EQ(system(command), 0);
    uint64_t continued = 0;
    CHECK(whole_file(path, "rb", &continued, sizeof continued));
    remove(path);
    CHECK(continued == straight);
    test_digest("sim_saves_load_in_a_new_process", straight);
}

// ---- replays ----
static uint8_t *record(const SimRules *rules, uint64_t seed, const InputFrame *log, uint32_t count, size_t *bytes) {
    size_t cap = 4096 + (size_t)count * 17;
    uint8_t *file = malloc(cap);
    ReplayWriter w;
    replay_begin(&w, file, cap);
    rules->init(rules->state, seed);
    CHECK(replay_segment(&w, rules, seed));
    for (uint32_t i = 0; i < count; i++) CHECK(rules->step(rules->state, &log[i]) && replay_tick(&w, rules, &log[i]));
    *bytes = replay_end(&w, rules);
    CHECK(*bytes > 0);
    return file;
}

TEST(sim_replay_100000_ticks) {
    enum { TICKS = 100000 };
    static InputFrame log[TICKS];
    static Toy t;
    SimRules rules = toy_rules(&t);
    make_log(log, TICKS, 1);
    size_t bytes;
    uint8_t *file = record(&rules, 1, log, TICKS, &bytes);
    uint64_t hash = sim_hash(&rules);
    memset(&t, 0xA5, sizeof t);
    ReplayResult result = replay_verify(file, bytes, &rules);
    if (!result.ok) printf("  %s\n", result.message);
    CHECK(result.ok);
    CHECK_EQ(result.ticks, TICKS);
    CHECK(sim_hash(&rules) == hash);
    test_digest("sim_replay_100000_ticks", hash);
    test_digest("sim_replay_100000_ticks_file", hash_bytes(HASH_START, file, bytes));
    free(file);
}

// Rules that go wrong on purpose.
static uint32_t wrong_tick;
static bool step_turns_a_paper(void *state, const InputFrame *in) {
    Toy *t = state;
    bool ok = toy_step(state, in);
    if (t->tick == wrong_tick) t->papers[3].angle ^= 1;
    return ok;
}
static bool step_draws_a_random_number(void *state, const InputFrame *in) {
    Toy *t = state;
    if (t->tick + 1 == wrong_tick) pcg32_next(&t->random);
    return toy_step(state, in);
}
static bool step_fails(void *state, const InputFrame *in) {
    return ((Toy *)state)->tick + 1 != wrong_tick && toy_step(state, in);
}
static bool load_forgets_the_text(void *state, const void *src, size_t len) {
    bool ok = toy_load(state, src, len);
    ((Toy *)state)->typed = 0;
    return ok;
}
static uint32_t renamed_sections(void *state, SimSection out[SIM_MAX_SECTIONS]) {
    uint32_t count = toy_sections(state, out);
    out[1].name = "paper";
    return count;
}

TEST(sim_replay_names_the_first_difference) {
    enum { TICKS = 1000 };
    static InputFrame log[TICKS];
    static Toy t;
    SimRules rules = toy_rules(&t);
    make_log(log, TICKS, 5);
    size_t bytes;
    uint8_t *file = record(&rules, 5, log, TICKS, &bytes);
    for (wrong_tick = 1; wrong_tick <= TICKS; wrong_tick += 37) {
        uint32_t checkpoint = (wrong_tick + 59) / 60 * 60;
        if (checkpoint > TICKS) checkpoint = TICKS;             // the last, shorter block has one too
        rules.step = step_turns_a_paper;
        ReplayResult r = replay_verify(file, bytes, &rules);
        CHECK(!r.ok);
        CHECK_EQ(r.bad_tick, checkpoint);
        CHECK(strcmp(r.bad_section, "papers") == 0);

        rules.step = step_draws_a_random_number;
        r = replay_verify(file, bytes, &rules);
        CHECK_EQ(r.bad_tick, checkpoint);
        CHECK(strcmp(r.bad_section, "random") == 0);            // first in the list, although papers differ as well

        rules.step = step_fails;
        r = replay_verify(file, bytes, &rules);
        CHECK(!r.ok);
        CHECK_EQ(r.bad_tick, wrong_tick);
        CHECK(r.bad_section[0] == 0 && strstr(r.message, "failed"));
    }
    rules = toy_rules(&t);
    rules.sections = renamed_sections;
    CHECK(!replay_verify(file, bytes, &rules).ok);

    rules = toy_rules(&t);
    rules.init(&t, 5);
    run_ticks(&rules, log, TICKS);
    CHECK(t.typed != 0);
    ReplayWriter w;
    replay_begin(&w, file, bytes);
    CHECK(replay_segment(&w, &rules, 5));
    CHECK(replay_end(&w, &rules) > 0);
    CHECK(replay_verify(file, w.len, &rules).ok);              // no tick at all is a valid recording
    rules.load = load_forgets_the_text;
    ReplayResult r = replay_verify(file, w.len, &rules);
    CHECK(!r.ok && r.bad_tick == 0 && strcmp(r.bad_section, "hand") == 0);
    CHECK(strcmp(r.message, "after tick 0 (segment 1) the section \"hand\" differs from the recording") == 0);
    free(file);
}

// Record, save on the way, load that save later: every load starts a new segment.
enum { SEGMENT_TICKS = 70 + 0 + 3 + 61 };
static size_t record_segments(void *file, size_t cap, const SimRules *rules, const InputFrame *log) {
    const uint32_t lengths[] = {70, 0, 3, 61};
    uint8_t save[512];
    size_t size = 0;
    ReplayWriter w;
    replay_begin(&w, file, cap);
    rules->init(rules->state, 9);
    replay_segment(&w, rules, 9);
    for (int part = 0; part < 4; part++) {
        if (part > 0) {
            CHECK(rules->load(rules->state, save, size));
            replay_segment(&w, rules, 9);
        }
        for (uint32_t i = 0; i < lengths[part]; i++) {
            rules->step(rules->state, &log[i]);
            replay_tick(&w, rules, &log[i]);
            if (part == 0 && i == 40) size = rules->save(rules->state, save, sizeof save);
        }
    }
    return replay_end(&w, rules);
}

TEST(sim_replay_segments_and_small_buffers) {
    static InputFrame log[SEGMENT_TICKS];
    static uint8_t file[16384], small[16384];
    static Toy t;
    SimRules rules = toy_rules(&t);
    make_log(log, SEGMENT_TICKS, 9);
    size_t bytes = record_segments(file, sizeof file, &rules, log);
    CHECK(bytes > 0 && bytes % 8 == 0);
    uint64_t hash = sim_hash(&rules);
    ReplayResult r = replay_verify(file, bytes, &rules);
    if (!r.ok) printf("  %s\n", r.message);
    CHECK(r.ok);
    CHECK_EQ(r.ticks, SEGMENT_TICKS);
    CHECK(sim_hash(&rules) == hash);

    CHECK_EQ(record_segments(small, bytes, &rules, log), bytes);   // an exact fit is a fit
    CHECK(memcmp(small, file, bytes) == 0);
    for (size_t cap = 0; cap < bytes; cap += cap < 700 ? 1 : 13) {
        memset(small, 0xEE, sizeof small);
        CHECK_EQ(record_segments(small, cap, &rules, log), 0);
        CHECK_EQ(small[cap], 0xEE);
    }
}

TEST(sim_replay_refuses_malformed_files) {
    static InputFrame log[SEGMENT_TICKS];
    static uint8_t file[16384];
    static Toy t;
    SimRules rules = toy_rules(&t);
    make_log(log, SEGMENT_TICKS, 9);
    size_t bytes = record_segments(file, sizeof file, &rules, log);
    CHECK(!replay_verify(NULL, 0, &rules).ok);
    for (size_t cut = 0; cut < bytes; cut += cut < 700 ? 1 : 3) {
        uint8_t *exact = malloc(cut ? cut : 1);                 // so the sanitizer sees a read past the end
        memcpy(exact, file, cut);
        ReplayResult r = replay_verify(exact, cut, &rules);
        CHECK(!r.ok && r.message[0]);
        free(exact);
    }
    CHECK(!replay_verify(file, bytes + 8, &rules).ok);          // something behind the last segment
    // Input the toy ignores and the seed, which the save replaces, may change. Everything that says how to read
    // the file may not: magic and version, counts, names.
    for (size_t i = 0; i < bytes; i += i < 700 ? 1 : 3) {
        file[i] ^= (uint8_t)(1u << i % 8);
        bool ok = replay_verify(file, bytes, &rules).ok;
        CHECK(!ok || (i >= 8 && i < 16) || i >= 8 + 24 + 3 * 32);
        file[i] ^= (uint8_t)(1u << i % 8);
    }
    CHECK(replay_verify(file, bytes, &rules).ok);
}

// ---- time ----
TEST(sim_clock_is_exact) {
    SimClock c = {0};
    float alpha = -1;
    CHECK_EQ(sim_clock_advance(&c, 0, &alpha), 0);
    CHECK(alpha == 0);
    CHECK_EQ(sim_clock_advance(&c, 16666666, &alpha), 0);       // 1/60 s is not a whole number of nanoseconds
    CHECK(alpha > 0.99f && alpha <= 1);
    CHECK_EQ(sim_clock_advance(&c, 1, NULL), 1);
    CHECK_EQ(sim_clock_advance(&c, 16666666, NULL), 0);
    CHECK_EQ(sim_clock_advance(&c, 16666667, NULL), 2);         // 50,000,000 ns so far: exactly 3 ticks
    CHECK_EQ(c.left, 0);
    CHECK_EQ(sim_clock_advance(&c, 8333333, &alpha), 0);
    CHECK(alpha > 0.4999f && alpha < 0.5001f);

    c = (SimClock){0};
    CHECK_EQ(sim_clock_advance(&c, 2000000000, NULL), 5);       // two seconds: 120 ticks
    CHECK_EQ(c.dropped_ticks, 115);
    CHECK_EQ(sim_clock_advance(&c, 0, NULL), 0);                // dropped is dropped, nothing comes back later
    CHECK_EQ(sim_clock_advance(&c, UINT64_MAX, NULL), 5);
    CHECK_EQ(c.dropped_ticks, 115 + (UINT64_MAX / 1000000000) * 60 + (UINT64_MAX % 1000000000) * 60 / 1000000000 - 5);

    // An hour of odd frame times gives exactly the ticks an hour has.
    c = (SimClock){0};
    Pcg32 r;
    pcg32_seed(&r, 4, 4);
    uint64_t time = 0, ticks = 0, hour = 3600ull * 1000000000;
    while (time < hour) {
        uint64_t frame = 1 + pcg32_below(&r, 40000000);
        if (frame > hour - time) frame = hour - time;
        time += frame;
        ticks += sim_clock_advance(&c, frame, NULL);
    }
    CHECK_EQ(ticks, 3600 * 60);
    CHECK_EQ(c.dropped_ticks, 0);
    CHECK_EQ(c.left, 0);
}

// Every tick at another speed. It comes at the nanosecond at which it is due, however long the pictures take, and none is lost.
TEST(sim_clock_runs_slower) {
    enum { TICKS = 4000 };
    static double due[TICKS + 1];                              // in ns; a double still knows the millionth part of one
    static uint32_t pace[TICKS];
    Pcg32 r;
    pcg32_seed(&r, 18, 1);
    for (int i = 0; i < TICKS; i++) {
        pace[i] = i % 50 < 10 ? SIM_PACE : 100 + pcg32_below(&r, 901);
        due[i + 1] = due[i] + 1e9 / 60 * 1000 / pace[i];
    }
    for (int round = 0; round < 3; round++) {                  // pictures of a slow screen, of a fast one, and right before and after each tick
        SimClock c = {0};
        uint64_t time = 0;
        uint32_t tick = 0;
        bool right = true;
        while (tick < TICKS && right) {
            const uint64_t before = (uint64_t)(due[tick + 1] - 0.01), after = (uint64_t)(due[tick + 1] + 0.01) + 1;
            uint64_t next = round == 0 ? time + 1 + pcg32_below(&r, 40000000) : round == 1 ? time + 6944444 : time < before ? before : after;
            if (round == 0 && tick < 3000 && pcg32_below(&r, 50) == 0 && tick % 50 > 10 && tick % 50 < 40) next = time + 60000000;
            sim_clock_add(&c, next - time);
            time = next;
            while (tick < TICKS && sim_clock_tick(&c, pace[tick])) {
                tick++;
                right &= due[tick] <= (double)time + 0.01;     // not too early
            }
            right &= tick == TICKS || due[tick + 1] >= (double)time - 0.01;       // and not too late
            const double part = tick < TICKS ? ((double)time - due[tick]) / (due[tick + 1] - due[tick]) : 0;
            right &= tick == TICKS || (sim_clock_alpha(&c) > part - 1e-6 && sim_clock_alpha(&c) < part + 1e-6);
        }
        if (!right) printf("  round %d, tick %u at %llu ns, due at %.3f\n", round, tick, (unsigned long long)time, due[tick]);
        CHECK(right && c.dropped_ticks == 0);
    }
    SimClock c = {0};                                          // a long stall: five ticks, and the rest is dropped at the speed there is then
    uint32_t ticks = 0;
    for (sim_clock_add(&c, 2000000000); sim_clock_tick(&c, 250); ticks++) {}
    CHECK(ticks == 5 && c.dropped_ticks == 25 && c.left == 0);
    for (sim_clock_add(&c, UINT64_MAX); sim_clock_tick(&c, 999); ticks++) {}
    CHECK(ticks == 10 && c.left < (uint64_t)1000000000 * 1000000);
    CHECK(c.dropped_ticks - 25 + 5 == (uint64_t)((double)(UINT64_MAX / 1000000000) * 60 * 0.999 + 0.709551615 * 60 * 0.999));
}

TEST(sim_timestep_does_not_change_the_result) {
    enum { TICKS = 3000 };
    static InputFrame log[TICKS];
    static Toy t;
    SimRules rules = toy_rules(&t);
    make_log(log, TICKS, 11);
    rules.init(&t, 11);
    uint64_t want = run_ticks(&rules, log, TICKS);
    const uint32_t rates[] = {30, 60, 90, 144};
    for (int i = 0; i < 4; i++) {
        SimClock c = {0};
        Pcg32 r;
        pcg32_seed(&r, rates[i], 2);
        rules.init(&t, 11);
        uint32_t tick = 0, frames = 0;
        uint64_t time = 0;
        for (; tick < TICKS; frames++) {
            uint64_t frame = 1000000000 / rates[i] - 3000000 + pcg32_below(&r, 6000000);   // jitter of 3 ms either way
            if (frames == 200) frame = 2000000000;                                         // and one stall of two seconds
            time += frame;
            uint32_t steps = sim_clock_advance(&c, frame, NULL);
            CHECK(steps <= SIM_MAX_STEPS_PER_FRAME);
            CHECK_EQ(tick + steps + c.dropped_ticks, time * 60 / 1000000000);              // no tick is lost uncounted
            for (; steps && tick < TICKS; steps--) CHECK(rules.step(&t, &log[tick++]));
        }
        CHECK(sim_hash(&rules) == want);
        CHECK(c.dropped_ticks >= 114 && c.dropped_ticks <= 116);
        CHECK(frames > TICKS / 60 * rates[i] * 9 / 10);
    }
}

TEST(sim_input_survives_frames_without_ticks) {
    InputQueue q = {0};
    InputFrame click = {.cursor_x = 100, .cursor_y = 50, .buttons = input_buttons(BUTTON_LEFT, 2), .keys = KEY_LENS, .move_x = 90, .aim_y = -127};
    InputFrame idle = {.cursor_x = 200, .cursor_y = 60};
    input_add(&q, &click);                                      // three frames at 144 Hz, then a tick
    input_add(&q, &(InputFrame){.buttons = input_buttons(0, -5)});
    input_add(&q, &idle);
    InputFrame in = input_take(&q, 7);
    CHECK_EQ(in.tick, 7);
    CHECK_EQ(in.cursor_x, 100);                                 // where the click was, not where the mouse is by now
    CHECK_EQ(in.cursor_y, 50);
    CHECK_EQ(in.buttons & 0xFF, BUTTON_LEFT);
    CHECK_EQ(input_wheel(&in), -3);
    CHECK_EQ(in.keys, KEY_LENS);
    CHECK(in.move_x == 90 && in.move_y == 0 && in.aim_x == 0 && in.aim_y == -127);
    in = input_take(&q, 8);                                     // released, and nothing counts twice
    CHECK(in.buttons == 0 && in.keys == 0 && in.move_x == 0 && in.aim_y == 0 && in.cursor_x == 200 && in.cursor_y == 60);

    input_add(&q, &click);                                      // one slow frame, three ticks: held in all of them
    for (uint32_t tick = 9; tick < 12; tick++) {
        in = input_take(&q, tick);
        CHECK_EQ(in.buttons & 0xFF, BUTTON_LEFT);
        CHECK_EQ(input_wheel(&in), tick == 9 ? 2 : 0);
        CHECK(in.move_x == 90 && in.aim_y == -127);
    }
    InputFrame dragged = {.cursor_x = 300, .cursor_y = 70, .buttons = BUTTON_LEFT}, dropped = {.cursor_x = 310, .cursor_y = 71};
    input_add(&q, &dragged);                                    // a held button does not hold the cursor back
    CHECK_EQ(input_take(&q, 12).cursor_x, 300);
    input_add(&q, &dropped);                                    // let go here, then the mouse goes on
    input_add(&q, &idle);
    in = input_take(&q, 12);
    CHECK(in.buttons == BUTTON_LEFT && in.cursor_x == 310 && in.cursor_y == 71);
    in = input_take(&q, 12);
    CHECK(in.buttons == 0 && in.cursor_x == 200);

    for (int i = 0; i < 100; i++) input_add(&q, &click);
    in = input_take(&q, 12);
    CHECK_EQ(input_wheel(&in), 127);                            // the most one tick can hold
}

// Whose hand is it? The one that pressed, and without a press the last one that moved.
TEST(sim_input_knows_whose_hand_it_is) {
    static const InputFrame PAD = {.keys = KEY_PAD, .aim_x = 90}, PAD_ATTACK = {.keys = KEY_PAD | KEY_ATTACK}, MOUSE = {.cursor_x = 7}, CLICK = {.cursor_x = 7, .buttons = BUTTON_LEFT};
    InputQueue q = {0};
    input_add(&q, &PAD);
    CHECK_EQ(input_take(&q, 0).keys, KEY_PAD);
    CHECK_EQ(input_take(&q, 0).keys, KEY_PAD);                  // a tick without a new frame
    input_add(&q, &CLICK);                                      // the very first click aims at the cursor
    InputFrame in = input_take(&q, 0);
    CHECK(in.buttons == BUTTON_LEFT && in.keys == 0 && in.cursor_x == 7);
    input_add(&q, &MOUSE);
    CHECK_EQ(input_take(&q, 0).keys, 0);
    CHECK_EQ(input_take(&q, 0).buttons, 0);

    input_add(&q, &CLICK);                                      // a click, and the stick is pushed before the tick comes
    input_add(&q, &PAD);
    in = input_take(&q, 0);
    CHECK(in.buttons == BUTTON_LEFT && in.keys == 0);
    in = input_take(&q, 0);
    CHECK(in.buttons == 0 && in.keys == KEY_PAD);
    input_add(&q, &PAD_ATTACK);                                 // and the other way round
    input_add(&q, &MOUSE);
    CHECK_EQ(input_take(&q, 0).keys, KEY_PAD | KEY_ATTACK);
    CHECK_EQ(input_take(&q, 0).keys, 0);
    input_add(&q, &PAD);                                        // nobody presses anything
    input_add(&q, &MOUSE);
    CHECK_EQ(input_take(&q, 0).keys, 0);
}

// Frames and ticks in any order: every press is seen as one press, a stick is never pushed for nothing, and all is up at the end.
TEST(sim_input_loses_no_press) {
    enum { ROUNDS = 3000, CONTROLS = 11 };
    static const uint16_t KEYS[CONTROLS - 2] = {KEY_CONNECT, KEY_REFUSE, KEY_LENS, KEY_USE, KEY_MENU, KEY_ATTACK, KEY_SPECIAL, KEY_THIRD, KEY_THIRD << 6};
    CHECK(key_of_digit(1) == KEY_CONNECT && key_of_digit(2) == KEY_REFUSE && key_of_digit(3) == KEY_THIRD && key_of_digit(9) == KEY_THIRD << 6);
    Pcg32 r;
    pcg32_seed(&r, 5, 9);
    InputQueue q = {0};
    InputFrame now = {0}, last = {0};
    int pressed[CONTROLS] = {0}, seen[CONTROLS] = {0}, pushes = 0, pushes_seen = 0;
    for (int round = 0; round < ROUNDS; round++) {
        const int c = (int)pcg32_below(&r, CONTROLS), taps = 1 + (int)pcg32_below(&r, 2);
        const bool lean = pcg32_below(&r, 2) != 0;
        for (int step = 0; step < 2 * taps; step++) {              // down, up and perhaps down, up again, with a tick somewhere or nowhere
            if (c < 2) now.buttons ^= (uint16_t)(BUTTON_LEFT << c);
            else now.keys ^= KEYS[c - 2];
            pressed[c] += step % 2 == 0;
            if (lean) now.move_x = step == 0 ? -5 : 0;
            for (uint32_t polls = 1 + pcg32_below(&r, 3); polls > 0; polls--) input_add(&q, &now);
            const bool end = step == 2 * taps - 1;
            if (!end && pcg32_below(&r, 3)) continue;
            for (int ticks = end ? 6 : 1; ticks > 0; ticks--) {
                const InputFrame in = input_take(&q, 0);
                const uint32_t went_down = ((uint32_t)(in.buttons & ~last.buttons) & 3) | (uint32_t)(in.keys & ~last.keys) << 2;
                for (int i = 0; i < CONTROLS; i++) {
                    const uint32_t bit = i < 2 ? 1u << i : (uint32_t)KEYS[i - 2] << 2;
                    seen[i] += (went_down & bit) != 0;
                }
                pushes_seen += in.move_x == -5 && last.move_x == 0;
                last = in;
            }
        }
        pushes += lean;
        CHECK(last.buttons == 0 && last.keys == 0 && last.move_x == 0);
    }
    for (int i = 0; i < CONTROLS; i++) CHECK_EQ(seen[i], pressed[i]);
    CHECK_EQ(pushes_seen, pushes);
}
