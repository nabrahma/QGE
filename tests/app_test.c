// The program around the game, without a window: mistakes in scripts, new files, F5 and F9, the way a person meets them.
#include "assets/assets.h"
#include "base/test.h"
#include "session/app.h"
#include "session/inner.h"
#include <math.h>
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

TEST(app_things_arrive_while_it_runs) {
    static const char MAIN[] = GAME("local kind = require 'things/box' ", "qge.log(kind.word)");
    static const char WORD[] = "return { word = 'one' }", BAD[] = "return {";
    CHECK(plat_make_folder(FOLDER "kinds/things"));                // its own folder: tests run side by side
    remove_script("kinds/things/box.lua");
    write_script("kinds/main.lua", MAIN, sizeof MAIN - 1);
    CHECK(plat_init(PLAT_NULL, "test", 1920, 1080, true));
    CHECK(!app_open(&a, FOLDER "kinds") && strstr(app_error(), "there is no things/box.lua in the game folder"));
    app_close(&a);
    CHECK(plat_init(PLAT_NULL, "test", 1920, 1080, true));
    write_script("kinds/things/box.lua", WORD, sizeof WORD - 1);
    CHECK(app_open(&a, FOLDER "kinds") && a.script_count == 2 && strcmp(a.scripts[1].name, "things/box.lua") == 0);
    CHECK(assets_init(&a.memory.level, QGE_BUILD "/assets") && session_start(a.session, 5));
    write_script("kinds/things/box.lua", BAD, sizeof BAD - 1);     // a changed one is seen, and a new one too
    CHECK(wait_for("things/box.lua:1: "));
    write_script("kinds/things/box.lua", WORD, sizeof WORD - 1);
    write_script("kinds/things/lid.lua", BAD, sizeof BAD - 1);
    CHECK(wait_for("things/lid.lua:1: "));
    remove_script("kinds/things/lid.lua");
    CHECK(wait_for(""));
    app_close(&a);
}

// 144 pictures a second for ten seconds, with qge.slow(0.1, 40) in tick 60: the program's own clock asks the game how fast it goes.
TEST(app_time_can_run_slower) {
    static const char SLOW[] = "local g = { kinds = {} } function g.new_state() return { n = 0, hits = 0 } end function g.on_start(state) end function g.on_draw(state) end "
                               "function g.on_tick(state, input) state.n = state.n + 1 if state.n == 60 then qge.slow(0.1, 40) end if input:pressed 'attack' then state.hits = state.hits + 1 end end return g";
    char state[4096];
    CHECK(plat_make_folder(FOLDER "slow"));
    write_script("slow/main.lua", SLOW, sizeof SLOW - 1);
    CHECK(plat_init(PLAT_NULL, "test", 1920, 1080, true));
    CHECK(app_open(&a, FOLDER "slow") && session_start(a.session, 5));
    double due = 60;                                               // ticks that the slow ones take the place of
    for (int left = 40; left > 0; left--) due += 1000.0 / (left > 10 ? 100 : 1000 - 900 * left / 11);
    uint32_t at_60 = 0, at_100 = 0, clicks = 0;
    for (uint32_t picture = 1; picture <= 1440; picture++) {
        const bool click = a.ticks > 60 && a.ticks < 90 && picture % 60 == 0;                  // for one picture, much shorter than a tick
        clicks += click;
        const float alpha = app_tick(&a, 6944444 + (picture % 9 < 4), &(InputFrame){.buttons = click ? BUTTON_LEFT : 0});
        CHECK(alpha >= 0 && alpha <= 1);
        if (!at_60 && a.ticks >= 60) at_60 = picture;
        if (!at_100 && a.ticks >= 100) at_100 = picture;
    }
    CHECK(at_60 >= 143 && at_60 <= 145);
    if (fabs(at_100 / 144.0 - due / 60) > 1.5 / 144) printf("  tick 100 came after %.3f s, it was due after %.3f\n", at_100 / 144.0, due / 60);
    CHECK(fabs(at_100 / 144.0 - due / 60) <= 1.5 / 144 && a.ticks == 100 + (uint32_t)(600 - due));
    CHECK(session_describe(a.session, state, sizeof state) > 0);
    char wanted[32];
    snprintf(wanted, sizeof wanted, "hits\t%u", clicks);
    CHECK(clicks > 10);
    if (!strstr(state, wanted)) printf("  %u clicks, but: %s\n", clicks, state);
    CHECK(strstr(state, wanted));                                  // no press is lost between two ticks
    app_close(&a);
}

TEST(app_knows_what_a_game_says_about_itself) {
    GameAbout g;
    CHECK(plat_make_folder(FOLDER "named"));
    remove_script("named/project.qge");
    app_about(FOLDER "named", &g);
    CHECK(strcmp(g.title, "named") == 0 && strcmp(g.version, "1.0") == 0 && !g.maker[0] && !g.icon[0]);
    app_about(FOLDER "named//", &g);
    CHECK(strcmp(g.title, "named") == 0);
    static const char *const NOTHING[] = {".", "..", "", "/", "a/./"};
    for (size_t i = 0; i < sizeof NOTHING / sizeof *NOTHING; i++) {
        app_about(NOTHING[i], &g);
        CHECK(strcmp(g.title, "QGE") == 0);
    }
    char longer[256] = "name = ";
    memset(longer + 7, 'x', 200);
    const struct { const char *text, *title; } FILES[] = {{"# mine\nname = Ember Hall\nimages = square\n", "Ember Hall"}, {"images = square\n", "named"}, {"name =\n", "named"},
                                                          {longer, "named"}, {"name = \xc3\x9c" "ber", "\xc3\x9c" "ber"}, {"title = Ember Hall: The Last Night\nname = ember\n", "Ember Hall: The Last Night"}};
    for (size_t i = 0; i < sizeof FILES / sizeof *FILES; i++) {
        write_script("named/project.qge", FILES[i].text, strlen(FILES[i].text));
        app_about(FOLDER "named/", &g);
        CHECK(strcmp(g.title, FILES[i].title) == 0);
    }
    static const char ALL[] = "name = ember\nmaker = Quietide Games\nversion = 0.3 beta\nicon = art/icon.png\n";
    write_script("named/project.qge", ALL, sizeof ALL - 1);
    app_about(FOLDER "named/", &g);
    CHECK(strcmp(g.maker, "Quietide Games") == 0 && strcmp(g.version, "0.3 beta") == 0 && strcmp(g.icon, "art/icon.png") == 0);
}

// Whoever gives a game another title may not take the players' saved games away.
TEST(app_keeps_the_folder_of_the_saves) {
    static const struct { const char *text, *maker, *folder; } CASES[] = {
        {"title = Ember Hall: The End\nmaker = Quietide / Games\n", "Quietide Games", "Ember Hall The End"},
        {"title = Ember Hall: The End\nmaker = Quietide Games\nsave_folder = Ember Hall\n", "Quietide Games", "Ember Hall"},
        {"save_folder = \"Old: Name\"\ntitle = New\n", "", "Old Name"}, {"title = New\nsave_folder =\n", "", "New"}, {"save_folder = ../../etc\n", "", "....etc"}, {"save_folder = con\n", "", "_con"}};
    CHECK(plat_make_folder(FOLDER "named"));
    for (size_t i = 0; i < sizeof CASES / sizeof *CASES; i++) {
        GameAbout g;
        char maker[136], folder[136];
        write_script("named/project.qge", CASES[i].text, strlen(CASES[i].text));
        app_about(FOLDER "named", &g);
        app_save_names(&g, maker, folder);
        CHECK(strcmp(maker, CASES[i].maker) == 0 && strcmp(folder, CASES[i].folder) == 0);
    }
}

TEST(app_makes_a_file_name_of_a_title) {
    static const struct { const char *title, *name; } CASES[] = {
        {"Ember Hall", "Ember Hall"}, {"Papers: Please?", "Papers Please"}, {"A / B", "A B"}, {"..", "Game"}, {"", "Game"}, {"<>", "Game"}, {"../../etc", "....etc"}, {"The End...", "The End"},
        {"CON", "_CON"}, {"com1", "_com1"}, {"Com1.x", "_Com1.x"}, {"common", "common"}, {"nul", "_nul"}, {" a\tb ", "ab"}, {"Gr\xC3\xBC\xC3\x9F" "e", "Gr\xC3\xBC\xC3\x9F" "e"}};
    for (size_t i = 0; i < sizeof CASES / sizeof *CASES; i++) {
        char name[128];
        app_file_name(CASES[i].title, name, sizeof name);
        CHECK(strcmp(name, CASES[i].name) == 0);
    }
}
