// The sounds of a project from their files to the speakers: found, loaded, loaded again, and heard from a session. No sound card.
#include "base/test.h"
#include "support/cooked.h"
#include "session/robot.h"
#include "session/inner.h"
#include <SDL3/SDL_filesystem.h>
#include <stdio.h>

// Several of these programs run at once, so each has a project of its own.
static char project[200], log_text[4096];
static const char *in_project(const char *folder, const char *name, const char *ending) {
    static char path[4][400];
    static int next;
    next = (next + 1) % 4;
    snprintf(path[next], sizeof path[next], "%s%.80s%.80s%.8s", project, folder, name, ending);
    return path[next];
}
static const char *cooked(const char *name) { return in_project(".qge/cooked/sounds/", name, ".blob"); }
static const char *source(const char *name) { return in_project("assets/sounds/", name, ""); }

static void log_line(const char *text) {
    const size_t used = strlen(log_text);
    snprintf(log_text + used, sizeof log_text - used, "%s\n", text);
}
static bool said(const char *part) {
    const bool ok = strstr(log_text, part) != NULL;
    if (!ok) printf("  expected: %s\n  got: %s\n", part, log_text);
    return ok;
}

// A sound of a single loudness, so that one sample says which one is heard.
static void sound(const char *name, uint32_t frames, int16_t value) {
    int16_t *samples = malloc(frames * sizeof *samples);
    for (uint32_t i = 0; i < frames; i++) samples[i] = value;
    cooked_blob(cooked(name), BLOB_SOUND, &(SoundBlob){frames, AUDIO_HZ, 1, 0}, sizeof(SoundBlob), samples, frames * sizeof *samples);
    free(samples);
}
static void fresh_project(void) {
    static char names[64 * 1024];
    snprintf(project, sizeof project, QGE_BUILD "/sounds_test_%lld/", test_option("shard", 0));
    char folders[2][400];
    snprintf(folders[0], sizeof folders[0], "%s", in_project(".qge/cooked/sounds/", "", ""));
    snprintf(folders[1], sizeof folders[1], "%s", source(""));
    for (int i = 0; i < 2; i++) {
        SDL_CreateDirectory(folders[i]);
        if (plat_list_files(folders[i], "", names, sizeof names) < 0) continue;
        for (char *at = names, *end; (end = strchr(at, '\n')) != NULL; at = end + 1) {
            *end = 0;
            SDL_RemovePath(i ? source(at) : in_project(".qge/cooked/sounds/", at, ""));
        }
    }
    log_text[0] = 0;
}
enum { TICK_FRAMES = AUDIO_HZ / 60 };
static bool has_line(const char *names, const char *name) {
    char line[80];
    snprintf(line, sizeof line, "\n%s\n", name);
    return strncmp(names, line + 1, strlen(line) - 1) == 0 || strstr(names, line) != NULL;
}

TEST(sounds_are_found_or_said) {
    static char names[SOUND_NAMES_BYTES];
    CHECK(plat_init(PLAT_NULL, "test", 1920, 1080, true));
    fresh_project();
    const uint32_t engine = sounds_names(QGE_BUILD "/nowhere", names, log_line);
    CHECK(engine >= 3 && has_line(names, "ring") && has_line(names, "stamp") && has_line(names, "paper") && !log_text[0]);
    sound("fight", 100, 1);
    sound("ring", 100, 2);                                         // the engine has one too
    sound("123456789012345678901234567890123456789012345678901234567890123", 10, 1);
    sound("1234567890123456789012345678901234567890123456789012345678901234", 10, 1);
    static const char ANY[] = "RIFF";
    CHECK(plat_write_file(source("fight.wav"), ANY, 4) && plat_write_file(source("calm.ogg"), ANY, 4) && plat_write_file(source("notes.txt"), ANY, 4));
    CHECK_EQ(sounds_names(project, names, log_line), engine + 2);
    CHECK(has_line(names, "fight") && has_line(names, "123456789012345678901234567890123456789012345678901234567890123"));
    CHECK(strcmp(log_text, "qge: there is a sound with a name of more than 63 letters, and it is left out\n"
                           "qge: assets/sounds/calm.ogg is not cooked yet, so nobody can hear it. The editor and `qge check` do that\n") == 0);

    // Too long, too many. The engine's own are never the ones that are left out.
    log_text[0] = 0;
    for (int i = 0; i <= 12; i++) {                                // nobody reads them here: only their size is asked
        char name[16];
        snprintf(name, sizeof name, "long%02d", i);
        FILE *f = fopen(cooked(name), "wb");
        CHECK(f && fseek(f, (i == 0 ? 25 : 22) * 1024 * 1024, SEEK_SET) == 0 && fputc(0, f) == 0);
        if (f) fclose(f);
    }
    CHECK_EQ(sounds_names(project, names, log_line), engine + 2 + 11);                        // eleven long ones and the little ones; the twelfth does not fit any more
    CHECK(said("qge: the sound 'long00' is longer than ten minutes, and it is left out") && said("qge: all sounds together take more than 256 MB, and 'long12' is left out"));
    CHECK(has_line(names, "long01") && has_line(names, "long11") && !has_line(names, "long12") && !has_line(names, "long00") && has_line(names, "ring"));
    fresh_project();
    for (int i = 0; i < 1030; i++) {
        char name[16];
        snprintf(name, sizeof name, "many%04d", i);
        sound(name, 10, 1);
    }
    CHECK_EQ(sounds_names(project, names, log_line), MAX_SOUNDS);
    CHECK(has_line(names, "ring") && has_line(names, "many1020") && !has_line(names, "many1021") && said("qge: there are more than 1,024 sounds, and 'many1029' is left out"));
    fresh_project();
    plat_shutdown();
}

static float mixed[2 * 6000];
static int32_t heard(uint32_t frames) {                            // the last sample on the left
    audio_mix(mixed, frames);
    return (int32_t)(mixed[2 * (frames - 1)] * 32768);
}
// Frames until this can be heard when the sound is played now. False after five seconds.
static bool wait_for(SoundBank *bank, const char *name, int32_t value) {
    int32_t now = 0;
    for (uint64_t start = plat_now_ns(); plat_now_ns() - start < 5000000000u; plat_sleep_ns(1000000)) {
        sounds_update(bank);
        heard(6000);                                               // whatever still sounds
        audio_play(hash_name(name));
        now = heard(5);
        if (now == value) return true;
    }
    printf("  '%s' is %d, not %d\n  %s\n", name, now, value, log_text);
    return false;
}

TEST(sounds_follow_their_files) {
    CHECK(plat_init(PLAT_NULL, "test", 1920, 1080, true));
    fresh_project();
    sound("hit", 100, 1000);
    sound("loop", 2000, 100);
    CHECK(audio_init(false));
    const size_t bytes = sounds_bytes(project);
    void *memory = malloc(bytes);
    Arena arena = arena_make(memory, bytes);
    SoundBank *bank = sounds_open(&arena, project, log_line);
    CHECK(bank && sounds_count(bank) >= 5 && !log_text[0]);
    if (!bank) return;
    CHECK(wait_for(bank, "hit", 1000));
    sound("hit", 90, 2000);
    CHECK(wait_for(bank, "hit", 2000));
    sound("new", 50, 3000);                                        // a new file, and one that takes the place of the engine's
    sound("ring", 50, 4000);
    CHECK(wait_for(bank, "new", 3000) && wait_for(bank, "ring", 4000));

    // Longer and shorter, while they are heard. The music goes on in the new samples.
    CHECK(audio_music(hash_name("loop"), 1, 0) && heard(1500) == 100);
    for (int i = 0; i < 6; i++) {
        sound("loop", i % 2 ? 10 : 5000, (int16_t)(200 + i));
        int32_t now = 0;
        for (uint64_t start = plat_now_ns(); now != 200 + i && plat_now_ns() - start < 5000000000u; plat_sleep_ns(1000000)) {
            sounds_update(bank);
            now = heard(37);
        }
        CHECK_EQ(now, 200 + i);
    }
    CHECK(audio_music(0, 0, 0) && heard(6000) == 0 && !log_text[0]);

    // What cannot be used changes nothing and is named: an empty file, a damaged one, one that is far too long.
    CHECK(plat_write_file(cooked("hit"), "", 0));
    for (int i = 0; i < 300 && !strstr(log_text, "'hit'"); i++) sounds_update(bank), plat_sleep_ns(2000000);
    CHECK(said("qge: the sound 'hit' cannot be used: it is damaged, or cooked by another version of QGE\n") && wait_for(bank, "hit", 2000));
    sound("hit", 7 * 1024 * 1024, 50);
    for (int i = 0; i < 1000 && !strstr(log_text, "no room"); i++) sounds_update(bank), plat_sleep_ns(2000000);
    CHECK(said("qge: there is no room for the new 'hit' while the game runs") && wait_for(bank, "hit", 2000));
    sound("hit", 80, 5000);
    CHECK(wait_for(bank, "hit", 5000));
    audio_shutdown();
    plat_file_finish();
    free(memory);
    fresh_project();
    plat_shutdown();
}

#define GAME(tick) "local g = { scene = 'one' } function g.new_state() return { n = 0 } end function g.on_tick(state, input) state.n = state.n + 1 " tick " end return g"
static bool one_script(Session *s, const char *code) { return session_load_scripts(s, &(ScriptFile){"main.lua", code, strlen(code)}, 1); }

TEST(sounds_of_a_session) {
    CHECK(plat_init(PLAT_NULL, "test", 1920, 1080, true));
    fresh_project();
    sound("calm", 2000, 1000);
    sound("fight", 2000, 2000);
    sound("hit", 1000, 4000);
    CHECK(audio_init(false));
    const size_t bytes = sounds_bytes(project);
    void *memory = malloc(bytes), *room = malloc(session_bytes());
    Arena arena = arena_make(memory, bytes);
    SoundBank *bank = sounds_open(&arena, project, log_line);
    Session *s = session_create(room, session_bytes(), 0, log_line);
    static const char ONE[] = "qge scene 1\n";
    CHECK(bank && s && session_set_scene(s, "one", ONE, strlen(ONE)));
    if (!bank || !s) return;
    SimRules rules = session_rules(s);
    const InputFrame in = {0};
    CHECK(one_script(s, GAME("if state.n == 2 then qge.music('calm', { fade = 0 }) elseif state.n == 4 then qge.music('fight', { fade = 1, volume = 0.5 }) elseif state.n == 6 then qge.music() end if state.n == 3 then qge.play('hit', { volume = 0.5 }) end")));
    CHECK(session_start(s, 1));
    static uint8_t save[SESSION_SAVE_BYTES];
    size_t saved = 0;
    const int32_t want[] = {0, 1000, 3000, 1000, 1000, 962};       // calm, with the hit in the third tick; fight at half; the first thirtieth of the way to silence
    for (int i = 0; i < 6; i++) {
        CHECK(rules.step(s, &in));
        sounds_hear(bank, s);
        CHECK_EQ(heard(900), want[i]);
        if (i == 3) saved = rules.save(s, save, sizeof save);
    }
    for (int i = 0; i < 5; i++) heard(6000);
    // A game that is loaded has its music at once, a new one is silent, and so is the world when nobody plays.
    CHECK(rules.load(s, save, saved));
    sounds_hear(bank, s);
    CHECK_EQ(heard(1), 0);
    for (int i = 0; i < 5; i++) heard(6000);
    CHECK_EQ(heard(1), 1000);
    CHECK(session_start(s, 1));
    sounds_hear(bank, s);
    for (int i = 0; i < 5; i++) heard(6000);
    CHECK_EQ(heard(1), 0);
    CHECK(rules.load(s, save, saved));
    sounds_hear(bank, s);
    for (int i = 0; i < 5; i++) heard(6000);
    CHECK_EQ(heard(1), 1000);
    sounds_hear(bank, NULL);
    for (int i = 0; i < 5; i++) heard(6000);
    CHECK_EQ(heard(1), 0);

    // A piece that is asked for before it is there begins when it comes. The log said what was missing, once.
    log_text[0] = 0;
    CHECK(one_script(s, GAME("qge.music('late', { fade = 0 })")) && session_start(s, 1));
    int32_t now = 0;
    for (uint64_t start = plat_now_ns(); now != 700 && plat_now_ns() - start < 5000000000u; plat_sleep_ns(1000000)) {
        if (s->desk.tick == 3) sound("late", 1000, 700);
        CHECK(rules.step(s, &in));
        sounds_update(bank);
        sounds_hear(bank, s);
        now = heard(800);
    }
    CHECK_EQ(now, 700);
    CHECK(strcmp(log_text, "qge: main.lua:1: there is no sound 'late' in assets/sounds, or it was not cooked yet\n") == 0);
    session_destroy(s);
    audio_shutdown();
    plat_file_finish();
    free(room);
    free(memory);
    fresh_project();
    plat_shutdown();
}

// Sixteen at once are heard. Whoever makes the game wants to know that there were more, once for each sound.
TEST(sounds_without_a_voice_are_said) {
    CHECK(plat_init(PLAT_NULL, "test", 1920, 1080, true));
    fresh_project();
    sound("rain", AUDIO_HZ, 100), sound("step", AUDIO_HZ, 100);
    CHECK(audio_init(false));
    const size_t bytes = sounds_bytes(project);
    void *memory = malloc(bytes), *room = malloc(session_bytes());
    Arena arena = arena_make(memory, bytes);
    SoundBank *bank = sounds_open(&arena, project, log_line);
    static const char GAME[] = "local g = { docs = {} } function g.new_state() return { n = 0 } end function g.on_start(state) end function g.on_draw(state) end function g.on_tick(state)\n"
                               "state.n = state.n + 1 qge.play(state.n <= 25 and 'rain' or 'step') end return g";
    Session *s = session_create(room, session_bytes(), 0, log_line);
    CHECK(bank && s && session_load_scripts(s, &(ScriptFile){"main.lua", GAME, sizeof GAME - 1}, 1) && session_start(s, 1));
    SimRules rules = session_rules(s);
    static float mix[TICK_FRAMES * 2];
    for (int t = 0; t < 30; t++) {
        CHECK(rules.step(s, &(InputFrame){0}));
        sounds_hear(bank, s);
        audio_mix(mix, TICK_FRAMES);
        if (t == 14) CHECK(audio_refused() == 0 && !strstr(log_text, "voice"));
    }
    CHECK(audio_refused() == 14 && said("qge: sixteen sounds were playing already, so 'rain' was not heard\n") && said("so 'step' was not heard\n"));
    const char *first = strstr(log_text, "'rain'");
    CHECK(first && !strstr(first + 1, "'rain'"));
    session_destroy(s);
    audio_shutdown();
    free(memory), free(room);
    plat_shutdown();
}

// ---- a minute of the test room, as it is heard ----
enum { MINUTE = 60 * 60, FILE_BYTES = 256 * 1024 };
static char *read_file(const char *path, size_t *bytes) {
    char *text = malloc(FILE_BYTES);
    const int64_t n = plat_read_file(path, text, FILE_BYTES - 1);
    if (n < 0) printf("  %s: %s\n", path, plat_error());
    CHECK(n >= 0);
    *bytes = n > 0 ? (size_t)n : 0;
    text[*bytes] = 0;
    return text;
}
static void cook_wav(const char *name) {                           // 16,000 samples a second, as tests/projects/room/make/sounds.py writes them. The real cook is another program
    char path[300];
    size_t bytes;
    snprintf(path, sizeof path, "tests/projects/room/assets/sounds/%s.wav", name);
    char *wav = read_file(path, &bytes);
    const uint32_t count = (uint32_t)(bytes - 44) / 2;
    int16_t *in = malloc((count + 1) * sizeof *in), *out = malloc((size_t)count * 3 * sizeof *out);
    memcpy(in, wav + 44, count * sizeof *in);
    in[count] = in[count - 1];
    for (uint32_t i = 0; i < count * 3; i++) out[i] = (int16_t)(in[i / 3] + (in[i / 3 + 1] - in[i / 3]) * (int32_t)(i % 3) / 3);
    cooked_blob(cooked(name), BLOB_SOUND, &(SoundBlob){count * 3, AUDIO_HZ, 1, 0}, sizeof(SoundBlob), out, (size_t)count * 3 * sizeof *out);
    free(wav), free(in), free(out);
}
static Session *test_room(void *memory) {
    static const char *const FILES[] = {"arrow.lua", "hero.lua", "imp.lua", "main.lua", "torch.lua"}, *const SCENES[] = {"arena", "cellar"};
    ScriptFile files[5];
    char path[100];
    Session *s = session_create(memory, session_bytes(), 0, log_line);
    for (int i = 0; i < 2; i++) {
        size_t bytes;
        snprintf(path, sizeof path, "tests/projects/room/scenes/%s.scene", SCENES[i]);
        char *text = read_file(path, &bytes);
        CHECK(s && session_set_scene(s, SCENES[i], text, bytes));
        free(text);
    }
    for (int i = 0; i < 5; i++) {
        snprintf(path, sizeof path, "tests/projects/room/%s", FILES[i]);
        files[i] = (ScriptFile){.name = FILES[i]};
        files[i].text = read_file(path, &files[i].len);
    }
    CHECK(s && session_load_scripts(s, files, 5) && session_start(s, 4));
    for (int i = 0; i < 5; i++) free((void *)(uintptr_t)files[i].text);
    return s;
}

// `engine_tests --tests=sounds_of_the_test_room --keep=1` leaves the minute next to the program, as test_room.wav.
TEST(sounds_of_the_test_room) {
    const uint32_t ticks = (uint32_t)(test_option("keep", 0) ? MINUTE : test_rounds(MINUTE));
    CHECK(plat_init(PLAT_NULL, "test", 1920, 1080, true));
    fresh_project();
    static const char *const NAMES[] = {"calm", "fight", "hit", "hurt", "shot", "swing"};
    for (int i = 0; i < 6; i++) cook_wav(NAMES[i]);
    CHECK(audio_init(false));
    const size_t bytes = sounds_bytes(project);
    void *memory = malloc(bytes), *room[2] = {malloc(session_bytes()), malloc(session_bytes())};
    Arena arena = arena_make(memory, bytes);
    SoundBank *bank = sounds_open(&arena, project, log_line);
    Session *s = test_room(room[0]), *silent = test_room(room[1]);
    float *mix = malloc((size_t)ticks * TICK_FRAMES * 2 * sizeof *mix);
    CHECK(bank && s && silent && !log_text[0]);
    if (!bank || !s || !silent) return;
    SimRules rules = session_rules(s), other = session_rules(silent);
    Robot r = new_robot(21);
    uint32_t plays = 0, calm = 0, fight = 0;
    for (uint32_t t = 0; t < ticks; t++) {
        const InputFrame in = robot(&r, t);
        CHECK(rules.step(s, &in));
        plays += s->sound_count;
        sounds_hear(bank, s);
        audio_mix(mix + (size_t)t * TICK_FRAMES * 2, TICK_FRAMES);
        float volume;
        uint32_t fade;
        const char *music = session_music(s, &volume, &fade);
        calm += strcmp(music, "calm") == 0, fight += strcmp(music, "fight") == 0;
        if (t < 600) CHECK(other.step(silent, &in) && (t % 60 || sim_hash(&rules) == sim_hash(&other)));     // whether anybody listens changes nothing
    }
    uint32_t cut = 0, apart = 0;
    float loudest = 0;
    for (size_t i = 0; i < (size_t)ticks * TICK_FRAMES * 2; i += 2) {
        for (int k = 0; k < 2; k++) {
            const float v = mix[i + (size_t)k] < 0 ? -mix[i + (size_t)k] : mix[i + (size_t)k];
            cut += v >= 1;
            loudest = v > loudest ? v : loudest;
        }
        apart += mix[i] != mix[i + 1];
    }
    printf("  %u ticks: %u sounds, %u did not fit into 16 voices, %u ticks calm, %u ticks fight, loudest %.2f, %u samples cut\n", ticks, plays, audio_refused(), calm, fight, (double)loudest, cut);
    CHECK(plays > ticks / 20 && calm > 60 && fight > 60 && loudest > 0.5f && cut == 0 && apart > 1000);
    test_digest("sounds_of_the_test_room", hash_bytes(HASH_START, mix, (size_t)ticks * TICK_FRAMES * 2 * sizeof *mix));
    if (test_option("keep", 0)) {
        char path[1100];
        snprintf(path, sizeof path, "%stest_room.wav", plat_exe_folder());
        FILE *f = fopen(path, "wb");
        const uint32_t data = ticks * TICK_FRAMES * 4, head[11] = {0x46464952, data + 36, 0x45564157, 0x20746D66, 16, 1 | 2 << 16, AUDIO_HZ, AUDIO_HZ * 4, 4 | 16 << 16, 0x61746164, data};
        CHECK(f && fwrite(head, sizeof head, 1, f) == 1);
        for (size_t i = 0; f && i < (size_t)ticks * TICK_FRAMES * 2; i++) {
            const int16_t v = (int16_t)(mix[i] * 32768);
            fwrite(&v, 2, 1, f);
        }
        if (f) fclose(f);
        printf("  %s\n", path);
    }
    session_destroy(s), session_destroy(silent);
    audio_shutdown();
    plat_file_finish();
    free(room[0]), free(room[1]), free(memory), free(mix);
    fresh_project();
    plat_shutdown();
}
