// The program around the game, without a window: mistakes in scripts, new files, F5 and F9, the way a person meets them.
#include "assets/assets.h"
#include "base/test.h"
#include "desk/app.h"
#include "desk/session.h"
#include <stdio.h>

#define FOLDER QGE_BUILD "/app_test/"
#define GAME(top, start)                                                                                                    \
    top "local g = { docs = {} } function g.new_state() return { n = 0 } end function g.on_start(state) " start " end "      \
    "function g.on_stamp(state, stamp) end function g.on_tick(state, input) state.n = state.n + 1 end "                      \
    "function g.on_draw(state) end return g"

static App a;
static const PlatInput NO_KEYS = {0};

static void write_script(const char *name, const char *text, size_t bytes) {
    char path[300];
    snprintf(path, sizeof path, FOLDER "%s", name);
    CHECK(plat_write_file(path, text, bytes));
}
static void remove_script(const char *name) {
    char path[300];
    snprintf(path, sizeof path, FOLDER "%s", name);
    remove(path);
}
static void frame(PlatInput in) {
    app_update(&a, &in);
    a.rules.step(a.session, &(InputFrame){0});
}
// Frames until the error contains `error`; "" waits for a game that runs. False after five seconds.
static bool wait_for(const char *error) {
    uint64_t start = plat_now_ns();
    while (plat_now_ns() - start < 5000000000u) {
        frame(NO_KEYS);
        const char *now = session_error(a.session);
        if (*error ? strstr(now, error) != NULL : !*now && !session_paused(a.session)) return true;
        plat_sleep_ns(2000000);
    }
    printf("  waited for: %s\n  got: %s\n", *error ? error : "no error", session_error(a.session));
    return false;
}
static bool wait_for_notice(const char *text) {
    for (int i = 0; i < 1000; i++) {
        if (a.session->notice && strcmp(a.session->notice, text) == 0) return true;
        app_update(&a, &NO_KEYS);
        plat_sleep_ns(1000000);
    }
    printf("  waited for: %s\n  got: %s\n", text, a.session->notice ? a.session->notice : "nothing");
    return false;
}

TEST(app_lives_through_a_day_of_editing) {
    static const char BROKEN_START[] = GAME("", "state.n = nothing.here"), RUNTIME[] = GAME("", "local x = nil; x.y = 1");
    static const char GOOD[] = GAME("", ""), NEEDS_MORE[] = GAME("local more = require 'more' ", ""), MORE[] = "return { 1 }";
    static char large[SCRIPT_BYTES + 100];
    char name[32];
    remove_script("more.lua");
    for (int i = 0; i < SCRIPT_MAX_FILES; i++) { snprintf(name, sizeof name, "x%d.lua", i); remove_script(name); }
    remove_script("save.qgs");
    write_script("main.lua", RUNTIME, sizeof RUNTIME - 1);

    CHECK(plat_init(PLAT_NULL, "test", 1920, 1080, true));
    CHECK(app_open(&a, FOLDER));
    CHECK(assets_init(&a.memory.level, QGE_BUILD "/assets"));      // this test needs none, but others in this process left theirs
    snprintf(a.save_path, sizeof a.save_path, FOLDER "save.qgs");

    // The very first start fails, and is repaired without restarting the program.
    CHECK(!session_start(a.session, 5));
    CHECK(wait_for("main.lua:1:"));
    frame((PlatInput){.save = true});
    CHECK(wait_for_notice("The game could not be saved"));
    frame((PlatInput){.load = true});
    CHECK(wait_for_notice("There is no saved game"));
    write_script("main.lua", GOOD, sizeof GOOD - 1);
    CHECK(wait_for(""));

    // A mistake in a running game keeps the old code; so does a file that does not exist yet, until it does.
    write_script("main.lua", BROKEN_START, sizeof BROKEN_START - 1);
    CHECK(wait_for("nothing"));
    CHECK(!session_paused(a.session));
    write_script("main.lua", NEEDS_MORE, sizeof NEEDS_MORE - 1);
    CHECK(wait_for("more"));
    write_script("more.lua", MORE, sizeof MORE - 1);               // nothing else changes
    CHECK(wait_for(""));

    memset(large, '-', sizeof large);
    write_script("main.lua", large, sizeof large);
    CHECK(wait_for("main.lua: cannot read this file, or it is larger than 64 KiB"));
    write_script("main.lua", GOOD, sizeof GOOD - 1);
    CHECK(wait_for(""));
    for (int i = 0; i < SCRIPT_MAX_FILES; i++) { snprintf(name, sizeof name, "x%d.lua", i); write_script(name, MORE, sizeof MORE - 1); }
    CHECK(wait_for("too many .lua files"));
    for (int i = 0; i < SCRIPT_MAX_FILES; i++) { snprintf(name, sizeof name, "x%d.lua", i); remove_script(name); }
    CHECK(wait_for(""));

    // F9 one frame after F5: the file is still being written, and both happen all the same.
    a.rules.step(a.session, &(InputFrame){0});
    uint64_t saved = sim_hash(&a.rules);
    app_update(&a, &(PlatInput){.save = true});
    a.rules.step(a.session, &(InputFrame){0});
    CHECK(sim_hash(&a.rules) != saved);
    app_update(&a, &(PlatInput){.load = true});
    CHECK(wait_for_notice("Loaded"));
    CHECK(sim_hash(&a.rules) == saved);
    CHECK(plat_write_file(a.save_path, "damaged", 7));
    app_update(&a, &(PlatInput){.load = true});
    CHECK(wait_for_notice("The saved game is damaged, or from another version"));
    CHECK(sim_hash(&a.rules) == saved);

    // Quitting right after F5: the file is complete once the program is closed.
    app_update(&a, &(PlatInput){.save = true});
    CHECK(app_saving(&a));
    static uint8_t want[4096], got[4096];
    size_t bytes = a.rules.save(a.session, want, sizeof want);
    app_close(&a);
    CHECK(bytes && plat_read_file(FOLDER "save.qgs", got, sizeof got) == (int64_t)bytes && memcmp(want, got, bytes) == 0);
}

static bool wait_for_things(uint32_t count) {
    for (uint64_t start = plat_now_ns(); plat_now_ns() - start < 5000000000u; plat_sleep_ns(2000000)) {
        frame(NO_KEYS);
        if (!session_error(a.session)[0] && session_world(a.session)->count == count) return true;
    }
    printf("  waited for %u things, there are %u. %s\n", count, session_world(a.session)->count, session_error(a.session));
    return false;
}

TEST(app_scenes_arrive_while_it_runs) {
    static const char ROOM[] = "local g = { scene = 'one' } function g.on_tick(state) if #qge.things() == 1 then qge.load_scene('one') end end return g";
    static const char ONE[] = "qge scene 1\n[thing]\nmodel = box\n", TWO[] = "qge scene 1\n[thing]\n[thing]\n", BAD[] = "qge scene 1\n[thing]\nradius = x\n";
    remove_script("room/scenes/one.scene");
    CHECK(plat_make_folder(FOLDER "room/scenes"));                 // its own folder: tests run side by side
    write_script("room/main.lua", ROOM, sizeof ROOM - 1);
    CHECK(plat_init(PLAT_NULL, "test", 1920, 1080, true));
    CHECK(app_open(&a, FOLDER "room"));
    CHECK(assets_init(&a.memory.level, QGE_BUILD "/assets"));
    CHECK(!session_start(a.session, 5) && wait_for("there is no scenes/one.scene"));
    write_script("room/scenes/one.scene", BAD, sizeof BAD - 1);         // a new file is seen without a change of a script
    CHECK(wait_for("scenes/one.scene:3: "));
    write_script("room/scenes/one.scene", ONE, sizeof ONE - 1);
    CHECK(wait_for_things(1));
    write_script("room/scenes/one.scene", TWO, sizeof TWO - 1);         // and a changed one is entered by the next qge.load_scene
    CHECK(wait_for_things(2));
    app_close(&a);
    CHECK(app_open(&a, FOLDER "room") && session_start(a.session, 5) && session_world(a.session)->count == 2);     // loaded at once at the start
    app_close(&a);
}

static bool wait_for_documents(uint32_t count, int32_t first_width) {
    const DocSet *docs = &a.session->docs;
    for (uint64_t start = plat_now_ns(); plat_now_ns() - start < 5000000000u; plat_sleep_ns(2000000)) {
        frame(NO_KEYS);
        if (!session_error(a.session)[0] && docs->doc_count == count && docs->docs[0].w == first_width) return true;
    }
    printf("  waited for %u documents, there are %u, the first is %d wide. %s\n", count, docs->doc_count, docs->docs[0].w, session_error(a.session));
    return false;
}

TEST(app_documents_arrive_while_it_runs) {
    static const char DESK[] = GAME("", "qge.add_paper('a_visa', 400, 300)");
    static const char BOTH[] = "local g = { docs = { a_visa = { w = 10, h = 10, items = {} } } } function g.new_state() return {} end function g.on_start(state) end "
                               "function g.on_tick(state) end function g.on_draw(state) end return g";
    static const char NARROW[] = "qge document 1\n[paper]\nsize = 300 200\n", WIDE[] = "qge document 1\n[paper]\nsize = 500 200\n", BAD[] = "qge document 1\n[paper]\nsize = 300\n";
    static char large[SCRIPT_BYTES + 100];
    char name[48];
    CHECK(plat_make_folder(FOLDER "papers/documents"));           // its own folder: tests run side by side
    remove_script("papers/documents/a_visa.doc");
    for (int i = 0; i < DOC_MAX; i++) { snprintf(name, sizeof name, "papers/documents/x%d.doc", i); remove_script(name); }
    write_script("papers/main.lua", DESK, sizeof DESK - 1);
    CHECK(plat_init(PLAT_NULL, "test", 1920, 1080, true));
    CHECK(app_open(&a, FOLDER "papers"));
    CHECK(assets_init(&a.memory.level, QGE_BUILD "/assets"));
    CHECK(!session_start(a.session, 5) && wait_for("there is no document with this name"));
    write_script("papers/documents/a_visa.doc", BAD, sizeof BAD - 1);        // a new file is seen without a change of a script
    CHECK(wait_for("documents/a_visa.doc:3: "));
    write_script("papers/documents/a_visa.doc", NARROW, sizeof NARROW - 1);
    CHECK(wait_for_documents(1, 300) && a.session->desk.paper_count == 1);
    write_script("papers/documents/a_visa.doc", WIDE, sizeof WIDE - 1);      // the paper lies there and is wider now
    CHECK(wait_for_documents(1, 500) && a.session->desk.paper_count == 1);
    memset(large, '#', sizeof large);
    write_script("papers/documents/a_visa.doc", large, sizeof large);
    CHECK(wait_for("documents/a_visa.doc: cannot read this file, or it is larger than 64 KiB"));
    write_script("papers/documents/a_visa.doc", WIDE, sizeof WIDE - 1);
    write_script("papers/main.lua", BOTH, sizeof BOTH - 1);
    CHECK(wait_for("game.docs of main.lua, too"));
    write_script("papers/main.lua", DESK, sizeof DESK - 1);
    CHECK(wait_for_documents(1, 500));

    // As many as there may be, more than are read at the same time, and one too many.
    for (int i = 1; i < DOC_MAX; i++) { snprintf(name, sizeof name, "papers/documents/x%d.doc", i); write_script(name, NARROW, sizeof NARROW - 1); }
    CHECK(wait_for_documents(DOC_MAX, 500));
    write_script("papers/documents/x0.doc", NARROW, sizeof NARROW - 1);
    CHECK(wait_for("too many documents in the game folder: 128"));
    for (int i = 0; i < DOC_MAX - 1; i++) { snprintf(name, sizeof name, "papers/documents/x%d.doc", i); remove_script(name); }
    CHECK(wait_for_documents(2, 500));
    app_close(&a);
    CHECK(app_open(&a, FOLDER "papers") && session_start(a.session, 5) && a.session->docs.doc_count == 2 && a.session->desk.paper_count == 1);     // loaded at once at the start
    app_close(&a);
}
