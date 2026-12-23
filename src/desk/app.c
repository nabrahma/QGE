#include "desk/app.h"
#include "text/text.h"
#include <assert.h>
#include <string.h>

// This is the one file of the module that is not part of the simulation. It may see the clock and files,
// but only through platform.h, and nothing it learns there reaches a Session except as an InputFrame.

enum { MAX_INSTS = 32768, MAX_XFORMS = 2048, MAX_CLIPS = 256 };
static const char *const SOUNDS[] = {"paper", "stamp", "ring"};

static const char *error_text = "";
const char *app_error(void) { return error_text; }
static bool fail(const char *text) {
    error_text = text && *text ? text : "unknown error";
    return false;
}

// "a" + "b" + "c", or false when it does not fit.
static bool join(char *dst, size_t cap, const char *a, const char *b, const char *c) {
    size_t na = strlen(a), nb = strlen(b), nc = strlen(c);
    if (na + nb + nc >= cap) return false;
    memcpy(dst, a, na);
    memcpy(dst + na, b, nb);
    memcpy(dst + na + nb, c, nc + 1);
    return true;
}

// ---- scripts ----
// Cuts `names` into lines and points every ScriptFile at its name and its buffer.
static bool take_names(App *a) {
    a->script_count = 0;
    for (char *at = a->names; *at;) {
        char *end = strchr(at, '\n');
        if (!end) break;
        *end = 0;
        if (a->script_count == SCRIPT_MAX_FILES) return fail("too many .lua files in the game folder: 32");
        uint32_t i = a->script_count++;
        a->scripts[i] = (ScriptFile){.name = at, .text = a->text[i]};
        at = end + 1;
    }
    return a->script_count > 0 || fail("there are no .lua files in the game folder");
}

static void watch_scripts(App *a) {
    for (uint32_t i = 0; i < a->script_count; i++) {
        const char *name = a->scripts[i].name;
        char path[APP_PATH];
        bool known = strlen(name) >= sizeof a->watched[0] || !join(path, sizeof path, a->folder, name, "");
        for (uint32_t k = 0; k < a->watched_count; k++) known |= strcmp(a->watched[k], name) == 0;
        if (known || a->watched_count == SCRIPT_MAX_FILES || watcher_add(a->watcher, path) < 0) continue;
        memcpy(a->watched[a->watched_count++], name, strlen(name) + 1);
    }
}

static bool load_scripts_now(App *a) {
    if (plat_list_files(a->folder, ".lua", a->names, sizeof a->names) < 0) return fail("cannot read the game folder");
    if (!take_names(a)) return false;
    for (uint32_t i = 0; i < a->script_count; i++) {
        char path[APP_PATH];
        if (!join(path, sizeof path, a->folder, a->scripts[i].name, "")) return fail("the path of a script is too long");
        int64_t n = plat_read_file(path, a->text[i], SCRIPT_BYTES);
        if (n < 0) return fail("cannot read a script, or it is larger than 64 KiB");
        a->scripts[i].len = (size_t)n;
    }
    watch_scripts(a);
    return session_load_scripts(a->session, a->scripts, a->script_count) || fail(session_error(a->session));
}

static void new_segment(App *a, uint64_t seed) {
    if (a->record_path) replay_segment(&a->replay, &a->rules, seed);
}

// A changed file reloads all of them, through the file thread, so a half-updated set never runs.
static void reload_scripts(App *a) {
    int32_t changed[SCRIPT_MAX_FILES];
    if (watcher_poll(a->watcher, plat_now_ns(), changed, SCRIPT_MAX_FILES)) a->scripts_changed = true;

    if (a->scripts_state == SCRIPTS_IDLE && a->scripts_changed) {
        a->requests[0] = plat_file_list(a->folder, ".lua", a->names, sizeof a->names);
        if (a->requests[0] < 0) return;                      // the queue is full, try again next frame
        a->scripts_changed = false;
        a->scripts_state = SCRIPTS_LISTING;
    } else if (a->scripts_state == SCRIPTS_LISTING) {
        FileResult r = plat_file_poll(a->requests[0]);
        if (r.state == FILE_PENDING) return;
        a->scripts_state = SCRIPTS_IDLE;
        if (r.state != FILE_DONE || !take_names(a)) return;
        for (uint32_t i = 0; i < a->script_count; i++) {
            char path[APP_PATH];
            a->requests[i] = join(path, sizeof path, a->folder, a->scripts[i].name, "") ? plat_file_read(path, a->text[i], SCRIPT_BYTES) : -1;
        }
        a->scripts_state = SCRIPTS_READING;
    } else if (a->scripts_state == SCRIPTS_READING) {
        bool good = true;
        for (uint32_t i = 0; i < a->script_count; i++) {
            if (a->requests[i] < 0) continue;
            FileResult r = plat_file_poll(a->requests[i]);
            if (r.state == FILE_PENDING) return;             // the finished ones are remembered below
            a->requests[i] = -1;
            if (r.state == FILE_DONE) a->scripts[i].len = (size_t)r.bytes;
            else a->scripts[i].text = NULL;
        }
        for (uint32_t i = 0; i < a->script_count; i++) good &= a->scripts[i].text != NULL;
        a->scripts_state = SCRIPTS_IDLE;
        if (!good) {                                         // an editor may be in the middle of replacing a file
            a->scripts_changed = true;
            return;
        }
        watch_scripts(a);
        if (session_load_scripts(a->session, a->scripts, a->script_count)) new_segment(a, 0);
    }
}

// ---- opening and closing ----
bool app_open(App *a, const char *folder) {
    memset(a, 0, sizeof *a);
    a->save_request = a->load_request = -1;
    size_t n = strlen(folder);
    bool slash = n && (folder[n - 1] == '/' || folder[n - 1] == '\\');
    if (!join(a->folder, sizeof a->folder, folder, slash ? "" : "/", "")) return fail("the path of the game folder is too long");

    MemorySizes sizes = {.permanent = session_bytes() + 96u * 1024 * 1024, .level = 64u * 1024 * 1024, .frame = 1024 * 1024, .scratch = 1024 * 1024};
    size_t bytes = memory_bytes(&sizes);
    a->block = plat_allocate(bytes);
    if (!memory_init(&a->memory, a->block, bytes, &sizes)) return fail("not enough memory");
    Arena *p = &a->memory.permanent;
    a->text = arena_push_zero(p, SCRIPT_MAX_FILES * sizeof *a->text, 16);
    a->save_buffer = arena_push(p, SAVE_BYTES, 16);
    a->watcher = watcher_create(p, SCRIPT_MAX_FILES);
    void *room = arena_push(p, session_bytes(), 64);
    a->session = room ? session_create(room, session_bytes(), 0, plat_log) : NULL;
    if (!a->text || !a->save_buffer || !a->watcher || !a->session) return fail("not enough memory for the session");
    a->rules = session_rules(a->session);
    return load_scripts_now(a);
}

bool app_open_graphics(App *a, GpuBackend backend, void *window, bool sound) {
    Arena *p = &a->memory.permanent;
    char path[APP_PATH];
    if (!join(path, sizeof path, plat_exe_folder(), "shaders/", "")) return fail("the path of the program is too long");
    if (!gpu_init(backend, window, path)) return fail(gpu_error());
    if (!join(path, sizeof path, plat_exe_folder(), "assets/", "") || !assets_init(&a->memory.level, path))
        return fail("cannot open the assets folder next to the program. Run ./check cook");
    size_t bytes;
    const void *font = asset_get(asset_load("fonts/noto-sans", BLOB_FONT), &bytes);
    if (!font || !text_init(p, font, bytes)) return fail("the font is missing or damaged. Run ./check cook");
    DrawSources sources = {0};
    text_sources(&sources);
    if (!draw2d_init(2 * MAX_INSTS, 2 * MAX_XFORMS, 2 * MAX_CLIPS, &sources)) return fail(gpu_error());
    if (!draw_list_init(&a->desk, p, MAX_INSTS, MAX_XFORMS, MAX_CLIPS) || !draw_list_init(&a->lens, p, MAX_INSTS, MAX_XFORMS, MAX_CLIPS))
        return fail("not enough memory to draw");
    if (sound && audio_init(true)) {                         // a missing sound or a missing sound card is no reason to stop
        for (size_t i = 0; i < sizeof SOUNDS / sizeof *SOUNDS; i++) {
            if (!join(path, sizeof path, "sounds/", SOUNDS[i], "")) continue;
            const BlobHeader *blob = asset_get(asset_load(path, BLOB_SOUND), &bytes);
            if (!blob) continue;
            const SoundBlob *info = (const SoundBlob *)(blob + 1);
            audio_add_sound(hash_name(SOUNDS[i]), (const int16_t *)((const uint8_t *)blob + blob->gpu_offset), info->frames);
        }
    }
    return true;
}

void app_close(App *a) {
    audio_shutdown();
    gpu_shutdown();
    if (a->session) session_destroy(a->session);
    plat_free(a->block);
    a->block = NULL;
}

// ---- a frame ----
void app_draw(App *a, float alpha, PlatView view, int width, int height, int16_t cursor_x, int16_t cursor_y, GpuTexture target) {
    session_draw(a->session, alpha, view, width, height, cursor_x, cursor_y, &a->desk, &a->lens);
    const DrawList *lists[2] = {&a->desk, &a->lens};
    uint32_t count = a->lens.inst_count ? 2 : 1;
    draw2d_upload(lists, count);
    gpu_pass_begin(&(GpuPass){.color = target, .clear = {0, 0, 0, 1}});
    for (uint32_t i = 0; i < count; i++) draw2d_draw(i, (uint32_t)width, (uint32_t)height);
    gpu_pass_end();
}

static void save_and_load(App *a, const PlatInput *in) {
    if (a->save_request >= 0 && plat_file_poll(a->save_request).state != FILE_PENDING) a->save_request = -1;
    if (a->load_request >= 0) {
        FileResult r = plat_file_poll(a->load_request);
        if (r.state != FILE_PENDING) a->load_request = -1;
        if (r.state == FILE_DONE && a->rules.load(a->session, a->save_buffer, (size_t)r.bytes)) new_segment(a, 0);
    }
    if (a->save_request >= 0 || a->load_request >= 0) return;   // both use one buffer
    if (in->save) {
        size_t n = a->rules.save(a->session, a->save_buffer, SAVE_BYTES);
        if (n) a->save_request = plat_file_write(a->save_path, a->save_buffer, n);
    } else if (in->load) {
        a->load_request = plat_file_read(a->save_path, a->save_buffer, SAVE_BYTES);
    }
}

static void play(App *a) {
    SimClock clock = {0};
    uint64_t last = plat_now_ns();
    InputQueue input = {0};                                  // frames and ticks do not line up
    uint32_t tick = 0;
    for (;;) {
        PlatInput in = plat_poll();
        if (in.quit) return;
        uint64_t now = plat_now_ns();
        float alpha;
        uint32_t steps = sim_clock_advance(&clock, now - last, &alpha);
        last = now;
        save_and_load(a, &in);
        reload_scripts(a);
        assets_update();

        input_add(&input, &in.frame);
        for (uint32_t i = 0; i < steps; i++) {
            InputFrame frame = input_take(&input, tick++);
            if (a->rules.step(a->session, &frame) && a->record_path) replay_tick(&a->replay, &a->rules, &frame);
        }
        uint32_t names[16], sounds = session_take_sounds(a->session, names, 16);
        for (uint32_t i = 0; i < sounds; i++) audio_play(names[i]);

        memory_next_frame(&a->memory);
        uint32_t w, h;
        if (!gpu_begin(&w, &h)) {                            // minimised
            plat_sleep_ns(10000000);
            continue;
        }
        app_draw(a, alpha, plat_view((int)w, (int)h), (int)w, (int)h, in.frame.cursor_x, in.frame.cursor_y, (GpuTexture){0});
        gpu_end();
    }
}

// ---- the command line ----
static int stop(const char *what) {
    plat_log(what);
    plat_log(app_error());
    return 1;
}

static int run_game(const char *folder, const char *record) {
    if (!plat_init(PLAT_SDL3, "QGE", 1600, 900, false)) {
        fail(plat_error());
        return stop("qge: cannot open a window");
    }
    static App a;
    if (!app_open(&a, folder)) return stop("qge: cannot load the game");
    if (!app_open_graphics(&a, GPU_SDL3, plat_window(), true)) return stop("qge: cannot start the graphics");
    gpu_seal();
    if (!join(a.save_path, sizeof a.save_path, plat_save_folder(), "save.qgs", "")) return stop("qge: no place for saved games");

    uint64_t seed = plat_random_seed();
    session_start(a.session, seed);                          // a script error shows on the screen
    if (record) {
        a.replay_buffer = arena_push(&a.memory.level, REPLAY_BYTES, 16);
        if (a.replay_buffer) {
            a.record_path = record;
            replay_begin(&a.replay, a.replay_buffer, REPLAY_BYTES);
            new_segment(&a, seed);
        }
    }
    play(&a);
    int code = 0;
    if (a.record_path) {
        size_t n = replay_end(&a.replay, &a.rules);
        if (!n || !plat_write_file(record, a.replay_buffer, n)) {
            fail("the recording was too long or the file cannot be written");
            code = stop("qge: no replay was written");
        }
    }
    app_close(&a);
    plat_shutdown();
    return code;
}

static int check_replay(const char *folder, const char *file) {
    static App a;
    if (!plat_init(PLAT_NULL, "QGE", 1920, 1080, true)) return stop("qge: cannot start");
    if (!app_open(&a, folder)) return stop("qge: cannot load the game");
    void *bytes = arena_push(&a.memory.level, REPLAY_BYTES, 16);
    int64_t n = bytes ? plat_read_file(file, bytes, REPLAY_BYTES) : -1;
    if (n < 0) {
        fail("cannot read the replay");
        return stop("qge: no replay");
    }
    ReplayResult r = replay_verify(bytes, (size_t)n, &a.rules);
    plat_log(r.ok ? "the replay gives the same game" : "the replay gives a DIFFERENT game");
    if (!r.ok) plat_log(r.message);
    app_close(&a);
    plat_shutdown();
    return r.ok ? 0 : 1;
}

int app_main(int argc, char **argv) {
    char packed[APP_PATH];                                   // what a player starts: the scripts that cook put next to the program
    if (argc == 1) return join(packed, sizeof packed, plat_exe_folder(), "assets/game", "") ? run_game(packed, NULL) : 1;
    if (argc == 3 && strcmp(argv[1], "run") == 0) return run_game(argv[2], NULL);
    if (argc == 5 && strcmp(argv[1], "run") == 0 && strcmp(argv[3], "--record") == 0) return run_game(argv[2], argv[4]);
    if (argc == 4 && strcmp(argv[1], "replay") == 0) return check_replay(argv[2], argv[3]);
    plat_log("usage: qge\n       qge run <folder> [--record <file>]\n       qge replay <folder> <file>");
    return 2;
}
