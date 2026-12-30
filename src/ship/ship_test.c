// A player who never saw a line of the game: pauses, turns the music down, gives a key away, quits, comes back, and meets mistakes.
#include "base/test.h"
#include "ship/long_words.h"
#include "ship/robot.h"
#include <math.h>
#include "session/session.h"
#include <stdio.h>
#include <stdlib.h>

static char home[200];                                     // of one test, with a slash at its end: several of them run side by side
enum { K_E = 8, K_K = 14, K_ESCAPE = 41, K_SPACE = 44, K_UP = 82 };        // where these keys are

static const char DESK[] = "local g = { docs = {} } function g.new_state() return { n = 0, clicks = 0 } end function g.on_start(state) end "
                           "function g.on_tick(state, input) state.n = state.n + 1 if input.pressed then state.clicks = state.clicks + 1 end end function g.on_draw(state) qge.draw_text('ticks', 10, 10) end return g";
static const char ROOM[] = "local g = { kinds = { hero = { on_tick = function(me, state, input) if input:pressed('dash') then state.dashes = state.dashes + 1 end if input:pressed(\"use\") then state.uses = state.uses + 1 end "
                           "if input:pressed('attack') then state.hits = state.hits + 1 end if input:pressed('menu') then state.menus = state.menus + 1 end end } }, scene = 'hall' } "
                           "function g.new_state() return { dashes = 0, uses = 0, hits = 0, menus = 0 } end return g";
static const char SCENE[] = "qge scene 2\n[scene]\n[thing]\nname = Zoe\nkind = hero\nat = 0 0 0\n";

static void put(const char *name, const char *text) {
    char path[300];
    snprintf(path, sizeof path, "%s%s", home, name);
    CHECK(plat_write_file(path, text, strlen(text)));
}
static const char *in_home(const char *name) {             // two at a time
    static char path[2][300];
    static int turn;
    turn = !turn;
    snprintf(path[turn], sizeof path[0], "%s%s", home, name);
    return path[turn];
}
static bool take_away(const char *path) {                  // on Windows somebody who looks for viruses may hold a new file for a moment
    for (int i = 0; i < 300 && plat_file_size(path) >= 0; i++) {
        if (i) plat_sleep_ns(10000000);
        remove(path);
    }
    return plat_file_size(path) < 0;
}
static void forget(void) {                                 // nobody played before
    static const char *const FILES[] = {"save.qgs", "save.qgs.damaged", "settings.txt", "log.txt", "front", "save.qgs.damaged2", "achievements.txt", "achievements.txt.damaged", "save.qgs.before", "save.qgs.before.damaged", "save-2.qgs", "save-2.qgs.before",
                                        "save-2.qgs.damaged", "save-3.qgs", "save-3.qgs.before", "save-3.qgs.damaged"};
    static const char *const FOLDERS[] = {"saves/save.qgs.tmp", "saves/save.qgs.before.tmp", "saves/save-2.qgs.tmp"};         // there when a test was stopped in the middle
    for (size_t i = 0; i < sizeof FOLDERS / sizeof *FOLDERS; i++) plat_delete(in_home(FOLDERS[i]));
    for (size_t i = 0; i < sizeof FILES / sizeof *FILES; i++) {
        char path[300];
        snprintf(path, sizeof path, "%ssaves/%s", home, FILES[i]);
        CHECK(take_away(path));
    }
}
static const char *file(const char *name) {
    static char text[64 * 1024];
    char path[300];
    snprintf(path, sizeof path, "%ssaves/%s", home, name);
    const int64_t n = plat_read_file(path, text, sizeof text - 1);
    text[n > 0 ? n : 0] = 0;
    return n < 0 ? NULL : text;
}
static ShipRobot begin(const char *game) {
    char path[300];
    snprintf(path, sizeof path, "%s%s", home, game);
    CHECK(plat_init(PLAT_NULL, "test", 1280, 720, true));
    Ship *s = ship_open(path, in_home("saves/"), GPU_NULL, NULL);
    if (!s) printf("  %s\n", ship_error());
    CHECK(s != NULL);
    return robot_start(s, 1280, 720);
}
static void make_games(const char *test) {
    snprintf(home, sizeof home, QGE_BUILD "/ship_test/%s/", test);
    CHECK(plat_make_folder(in_home("desk")) && plat_make_folder(in_home("room/scenes")) && plat_make_folder(in_home("saves")) && plat_make_folder(in_home("wrong")));
    put("desk/main.lua", DESK);
    put("desk/project.qge", "title = The Desk\nversion = 2\n");
    put("room/main.lua", ROOM);
    put("room/scenes/hall.scene", SCENE);
    forget();
}
static void leave(ShipRobot *r) {
    r->in.in.quit = true;
    for (int i = 0; i < 20000 && !r->left; i++) { robot_frame(r); plat_sleep_ns(500000); }
    CHECK(r->left);
    ship_close(r->s);
    for (int c = 0; c < CONTROL_COUNT; c++) plat_bind((PlatControl)c, plat_usual_binding((PlatControl)c));          // of the program, and other tests go on in it
    audio_levels(1, 1);
}
static void settle_down(ShipRobot *r) {                     // until the file thread has done what it was asked for
    robot_frames(r, 2);
    for (int i = 0; i < 5000 && !r->left && ship_writes(r->s); i++) {       // Windows tries for a while before it gives up
        r->in.now_ns -= 16666667;                          // a slow disk is no time in the game
        robot_frame(r);
        plat_sleep_ns(1000000);
    }
    robot_frames(r, 2);
}
static bool there(const char *label) { Rect at; return ui_find(label, &at); }
static int state_of(ShipRobot *r, const char *name) {      // a number in `state`
    static char text[8192];
    char line[64];
    session_describe(ship_session(r->s), text, sizeof text);
    snprintf(line, sizeof line, "\t%s\t", name);
    const char *at = strstr(text, line);
    return at ? atoi(at + strlen(line)) : -1;
}

TEST(ship_pauses_and_goes_on) {
    make_games("pauses");
    ShipRobot r = begin("desk");
    robot_frames(&r, 30);
    const uint64_t before = ship_hash(r.s);
    robot_frame(&r);
    CHECK(ship_hash(r.s) != before);
    robot_key(&r, PKEY_ESCAPE, K_ESCAPE);
    CHECK(ship_paused(r.s) && there("Continue") && there("Sound") && there("Quit") && !there("Controls") && !there("Shake and rumble"));       // no room
    const uint64_t stands = ship_hash(r.s);
    robot_frames(&r, 100);
    CHECK(ship_hash(r.s) == stands);
    robot_key(&r, PKEY_ESCAPE, K_ESCAPE);
    CHECK(!ship_paused(r.s) && ship_hash(r.s) != stands);

    r.in.in.frame.buttons = BUTTON_LEFT;                   // the click on "Continue" is no click on the desk
    robot_key(&r, PKEY_ESCAPE, K_ESCAPE);
    CHECK(ship_paused(r.s) && robot_click(&r, "Continue", 0.1f) && !ship_paused(r.s));
    robot_frames(&r, 5);
    CHECK(state_of(&r, "clicks") == 0);
    r.in.in.frame.buttons = 0;
    robot_frames(&r, 2);
    r.in.in.frame.buttons = BUTTON_LEFT;
    robot_frames(&r, 2);
    CHECK(state_of(&r, "clicks") == 1);
    r.in.in.frame.buttons = 0;

    r.in.focus = false;                                    // a desk is not dangerous
    robot_frames(&r, 5);
    CHECK(!ship_paused(r.s));
    r.in.focus = true;
    leave(&r);
}

TEST(ship_keeps_what_the_player_likes) {
    make_games("likes");
    ShipRobot r = begin("room");
    robot_frames(&r, 5);
    robot_key(&r, PKEY_ESCAPE, K_ESCAPE);
    robot_key(&r, PKEY_DOWN, K_UP - 1);                    // Sound
    for (int i = 0; i < 5; i++) robot_key(&r, PKEY_LEFT, 80);
    for (int i = 0; i < 40; i++) robot_key(&r, PKEY_RIGHT, 79);                             // it ends at its end
    for (int i = 0; i < 6; i++) robot_key(&r, PKEY_LEFT, 80);
    CHECK(robot_click(&r, "Music", (520 + 100) / 1100.0f)); // a quarter of the way
    robot_pad(&r, PAD_DOWN);                               // Screen shake
    r.in.steer_x = -1;                                     // held for two seconds: all the way
    r.in.in.frame.keys |= KEY_PAD;
    robot_frames(&r, 130);
    r.in.steer_x = 0;
    robot_pad(&r, PAD_DOWN);                               // Display
    robot_pad(&r, PAD_SOUTH);
    robot_pad(&r, PAD_START);
    CHECK(!ship_paused(r.s));
    leave(&r);
    const char *kept = file("settings.txt");
    CHECK(kept && strstr(kept, "\nsound = 70\nmusic = 25\nshake = 0\nfull_screen = no\n"));
    r = begin("room");                                     // and it is there tomorrow
    static int16_t loud[4000];
    static float heard[2 * 3000];
    for (int i = 0; i < 4000; i++) loud[i] = 10000;
    CHECK(session_shake(ship_session(r.s)) == 0 && audio_init(false) && audio_add_sound(7, loud, 4000));
    audio_play(7);
    audio_mix(heard, 3000);
    CHECK(heard[5998] * 32768 > 4890 && heard[5998] * 32768 < 4910);                         // 0.7 squared
    audio_shutdown();
    const bool full = ship_settings(r.s)->full;            // F11, and Alt with Enter
    robot_key(&r, PKEY_F1 + 10, 68);
    CHECK(ship_settings(r.s)->full != full);
    robot_event(&r, EVENT_KEY)->key = PKEY_ENTER;
    r.events[0].mods = MOD_ALT;
    robot_frame(&r);
    CHECK(ship_settings(r.s)->full == full);
    put("room/main.lua", "local g = {");                   // nobody looks at the files of a finished game again
    for (int i = 0; i < 100; i++) { robot_frame(&r); plat_sleep_ns(5000000); }
    leave(&r);
    CHECK(!strstr(file("log.txt"), "main.lua"));
    CHECK(file("settings.txt") && strstr(file("settings.txt"), "sound = 70\n"));
}

TEST(ship_gives_keys_away) {
    make_games("keys");
    ShipRobot r = begin("room");
    robot_frames(&r, 5);
    robot_key(&r, PKEY_ESCAPE, K_ESCAPE);
    CHECK(robot_click(&r, "Controls", 0.1f));
    CHECK(there("Dash") && there("Attack") && there("Use") && !there("Special") && !there("First"));           // the game never asks for these two
    CHECK(robot_click(&r, "Dash", 0.5f));
    robot_key(&r, 'k', K_K);
    CHECK(plat_binding(CONTROL_DASH).keys[0] == K_K && plat_binding(CONTROL_DASH).pad == PAD_SOUTH);
    CHECK(robot_click(&r, "Dash", 0.5f));                  // Escape takes the question back, and F5 is no answer
    robot_key(&r, PKEY_F1 + 4, 62);
    robot_key(&r, PKEY_ESCAPE, K_ESCAPE);
    CHECK(there("Dash") && plat_binding(CONTROL_DASH).keys[0] == K_K);

    CHECK(robot_click(&r, "Dash", 0.5f));                  // E is taken: swap
    robot_key(&r, 'e', K_E);
    CHECK(there("Swap the two") && plat_binding(CONTROL_DASH).keys[0] == K_K);
    robot_key(&r, PKEY_ENTER, 40);
    CHECK(there("Dash") && plat_binding(CONTROL_DASH).keys[0] == K_E && plat_binding(CONTROL_USE).keys[0] == K_K);
    CHECK(robot_click(&r, "Attack", 0.5f));                // both
    robot_key(&r, 'e', K_E);
    CHECK(robot_click(&r, "Use it for both", 0.1f));
    CHECK(plat_binding(CONTROL_DASH).keys[0] == K_E && plat_binding(CONTROL_ATTACK).keys[0] == K_E);
    CHECK(robot_click(&r, "Up", 0.5f));                    // not at all
    robot_key(&r, 'k', K_K);
    robot_key(&r, PKEY_ESCAPE, K_ESCAPE);
    CHECK(there("Up") && plat_binding(CONTROL_UP).keys[0] == plat_usual_binding(CONTROL_UP).keys[0]);
    CHECK(robot_click(&r, "Up", 0.5f));                    // its own second key: they change places
    robot_key(&r, PKEY_UP, K_UP);
    CHECK(plat_binding(CONTROL_UP).keys[0] == K_UP && plat_binding(CONTROL_UP).keys[1] == plat_usual_binding(CONTROL_UP).keys[0]);

    robot_pad(&r, PAD_DOWN);                               // the gamepad: from Up to Dash, its column, its button
    for (int i = 0; i < 2; i++) robot_pad(&r, PAD_DOWN);
    robot_pad(&r, PAD_RIGHT);
    robot_pad(&r, PAD_SOUTH);
    robot_key(&r, 'k', K_K);                               // a key is no button
    CHECK(plat_binding(CONTROL_ATTACK).pad == PAD_WEST || plat_binding(CONTROL_DASH).pad == PAD_SOUTH);
    robot_pad(&r, PRESS_PAD + 9);                          // the left shoulder, and the game does not use what it does
    uint32_t shoulders = 0;
    for (int c = 0; c < CONTROL_FIRST; c++) shoulders += plat_binding((PlatControl)c).pad == PRESS_PAD + 9;
    CHECK_EQ(shoulders, 1);
    for (int c = 0; c < CONTROL_COUNT; c++) CHECK((plat_binding((PlatControl)c).keys[0] != 0) == (c != CONTROL_JUMP));      // this game never asks for a jump
    leave(&r);
    r = begin("room");
    robot_frame(&r);
    CHECK(plat_binding(CONTROL_DASH).keys[0] == K_E && plat_binding(CONTROL_USE).keys[0] == K_K);
    CHECK(robot_click(&r, "Controls", 0.1f) && robot_click(&r, "Reset all", 0.1f));
    CHECK(plat_binding(CONTROL_DASH).keys[0] == K_SPACE);
    leave(&r);
}

TEST(ship_names_keys_in_no_language) {
    char text[96], one[48], two[48];
    PlatBinding b = {.keys = {K_E, K_K}, .pad = PAD_SOUTH};
    snprintf(one, sizeof one, "%s", plat_press_name(K_E)), snprintf(two, sizeof two, "%s", plat_press_name(K_K));
    keys_text(&b, false, text);
    CHECK(strlen(text) == strlen(one) + 3 + strlen(two) && strncmp(text, one, strlen(one)) == 0 && strncmp(text + strlen(one), " / ", 3) == 0);
    keys_text(&b, true, text);
    CHECK(strcmp(text, plat_press_name(PAD_SOUTH)) == 0);
    b.keys[1] = 0;
    keys_text(&b, false, text);
    CHECK(strcmp(text, one) == 0);
}

// A game with a jump: its key is there from the first start, whatever an older version of the game or of QGE wrote down.
static bool has(PlatControl c, uint16_t a, uint16_t b, uint16_t pad) {
    const PlatBinding now = plat_binding(c);
    return now.keys[0] == a && now.keys[1] == b && now.pad == pad;
}
TEST(ship_gives_a_jump_its_key) {
    enum { K_Z = 29, K_C = 6, K_LSHIFT = 225, K_J = 13 };
    make_games("jump");
    put("room/main.lua", "local g = { kinds = { hero = { on_tick = function(me, state, input) if input:pressed('jump') then state.jumps = state.jumps + 1 end if input:pressed('dash') then state.dashes = state.dashes + 1 end end } }, "
        "scene = 'hall' } function g.new_state() return { jumps = 0, dashes = 0 } end return g");
    ShipRobot r = begin("room");
    robot_frames(&r, 5);
    CHECK(has(CONTROL_JUMP, K_SPACE, K_Z, PAD_SOUTH) && has(CONTROL_DASH, K_LSHIFT, K_C, PAD_RIGHT_TRIGGER));
    robot_key(&r, PKEY_ESCAPE, K_ESCAPE);
    CHECK(robot_click(&r, "Controls", 0.1f) && there("Jump") && there("Dash") && !there("Attack"));
    CHECK(robot_click(&r, "Jump", 0.5f));
    robot_key(&r, 'j', K_J);
    CHECK(has(CONTROL_JUMP, K_J, K_Z, PAD_SOUTH));
    for (int i = 0; i < 5; i++) robot_pad(&r, PAD_UP);     // with a gamepad alone: Jump stands behind the four ways to walk
    while (ship_pause(r.s)->chosen != 4) robot_pad(&r, ship_pause(r.s)->chosen < 4 ? PAD_DOWN : PAD_UP);
    robot_pad(&r, PAD_RIGHT);
    robot_pad(&r, PAD_SOUTH);
    robot_pad(&r, PAD_NORTH);
    CHECK(has(CONTROL_JUMP, K_J, K_Z, PAD_NORTH));
    CHECK(robot_click(&r, "Dash", 0.5f));                  // what the jump has is asked for like any other key
    robot_key(&r, 'j', K_J);
    CHECK(there("Swap the two") && robot_click(&r, "Swap the two", 0.1f));
    CHECK(has(CONTROL_DASH, K_J, K_C, PAD_RIGHT_TRIGGER) && has(CONTROL_JUMP, K_LSHIFT, K_Z, PAD_NORTH));
    leave(&r);
    CHECK(strstr(file("settings.txt"), "\njump = 225 29 1027\n"));
    r = begin("room");
    robot_frame(&r);
    CHECK(has(CONTROL_JUMP, K_LSHIFT, K_Z, PAD_NORTH));
    CHECK(robot_click(&r, "Controls", 0.1f) && robot_click(&r, "Reset all", 0.1f));
    CHECK(has(CONTROL_JUMP, K_SPACE, K_Z, PAD_SOUTH));
    leave(&r);

    // What the versions wrote that did not know the jump: the space bar for the dash, and nobody chose that.
    static const char OLD[] = "sound = 50\nleft = 4 80 0\nright = 7 79 0\nup = 26 82 0\ndown = 22 81 0\nattack = 513 0 1026\nspecial = 515 0 1027\n%s\nuse = 8 0 1025\nfirst = 30 0 1033\nsecond = 31 0 1034\n";
    char text[600];
    snprintf(text, sizeof text, OLD, "dash = 44 0 1024");
    put("saves/settings.txt", text);
    r = begin("room");
    CHECK(has(CONTROL_JUMP, K_SPACE, K_Z, PAD_SOUTH) && has(CONTROL_DASH, K_LSHIFT, K_C, PAD_RIGHT_TRIGGER) && ship_settings(r.s)->sound == 0.5f);
    leave(&r);
    snprintf(text, sizeof text, OLD, "dash = 14 44 1024");   // but this one somebody chose: the jump gets what is left
    put("saves/settings.txt", text);
    r = begin("room");
    CHECK(has(CONTROL_DASH, 14, K_SPACE, PAD_RIGHT_TRIGGER) && has(CONTROL_JUMP, K_Z, 0, PAD_SOUTH));
    leave(&r);
    CHECK(strstr(file("settings.txt"), "\njump = 29 0 1024\n"));
}

// Their licences want the names of those whose work is in the game to come with every copy.
TEST(ship_shows_the_licences) {
    make_games("licences");
    ShipRobot r = begin("room");
    robot_frames(&r, 5);
    robot_key(&r, PKEY_ESCAPE, K_ESCAPE);
    CHECK(robot_click(&r, "Licences", 0.1f) && there("Back") && !there("Quit"));
    const char *text = ship_pause(r.s)->licences;
    CHECK(text && strstr(text, "Lua.org") && strstr(text, "The Noto Project Authors") && strstr(text, "The JetBrains Mono Project Authors") && strstr(text, "Sam Lantinga"));
    int lines = 0;
    float widest = 0;
    for (const char *at = text, *end; (end = strchr(at, '\n')) != NULL; at = end + 1, lines++) {
        char line[128];
        CHECK(end - at < (long long)sizeof line);
        snprintf(line, sizeof line, "%.*s", (int)(end - at), at);
        widest = fmaxf(widest, ui_width(FONT_TEXT, 22, line));
    }
    if (widest >= 1036) printf("  the longest line takes %.0f\n", widest);
    CHECK(widest > 500 && widest < 1036);                  // no line is cut off at the edge of the page
    CHECK(ship_pause(r.s)->read_to == 0);
    robot_pad(&r, PAD_DOWN);
    CHECK(ship_pause(r.s)->read_to == 3);
    r.in.steer_y = 1;                                      // held: down to the last line, and no further
    robot_frames(&r, 1200);
    const float end = ship_pause(r.s)->read_to;
    CHECK(end > (float)lines - 30 && end < (float)lines);
    robot_frames(&r, 60);
    CHECK(ship_pause(r.s)->read_to == end);
    r.in.steer_y = 0;
    robot_pad(&r, PAD_UP);
    CHECK(ship_pause(r.s)->read_to == end - 3);
    robot_pad(&r, PAD_SOUTH);
    CHECK(there("Quit") && there("Continue"));
    leave(&r);
}

// Every page of the pause screen is opened, and what it says is what translators get. The game changes its language at once, and next time too.
TEST(ship_speaks_another_language) {
    make_games("languages");
    CHECK(plat_make_folder(in_home("room/languages")));
    static char all[16 * 1024];
    size_t n = (size_t)snprintf(all, sizeof all, "qge language 1 Deutsch\n");
    for (uint32_t i = 0; WORDS_OF_PAUSE[i]; i++) {
        for (const char *c = WORDS_OF_PAUSE[i]; *c; c++) if (*c == '\n') all[n++] = '\\', all[n++] = 'n'; else all[n++] = *c;
        n += (size_t)snprintf(all + n, sizeof all - n, " = %s\n", strcmp(WORDS_OF_PAUSE[i], "Quit") == 0 ? "Beenden" : "");
    }
    put("room/languages/de.txt", all);
    put("room/languages/xx.txt", "this is no language\n");
    ShipRobot r = begin("room");
    App *a = ship_pause(r.s)->app;
    CHECK(a && a->language_count == 2 && !a->language[0]);                                   // no computer speaks "xx", and this one has no windows and no wishes
    robot_key(&r, PKEY_ESCAPE, K_ESCAPE);
    CHECK(there("Language"));
    CHECK(robot_click(&r, "Language", 0.1f));
    CHECK(strcmp(a->language, "de") == 0 && strcmp(ship_settings(r.s)->language, "de") == 0);
    CHECK(strcmp(words_of(a->words, "Quit"), "Beenden") == 0);
    words_hear(a->words, true);
    robot_frames(&r, 2);
    CHECK(robot_click(&r, "Controls", 0.1f)), robot_frames(&r, 2);
    CHECK(robot_click(&r, "Dash", 0.1f)), robot_frames(&r, 2);
    robot_key(&r, PKEY_ESCAPE, K_ESCAPE);
    CHECK(robot_click(&r, "Back", 0.1f)), robot_frames(&r, 2);
    CHECK(robot_click(&r, "Start over", 0.1f)), robot_frames(&r, 2);
    CHECK(robot_click(&r, "Keep playing this one", 0.1f)), robot_frames(&r, 2);
    CHECK(robot_click(&r, "Saved games", 0.1f)), robot_frames(&r, 2);
    CHECK(robot_click(&r, "Game 2", 0.1f)), settle_down(&r);
    robot_key(&r, PKEY_ESCAPE, K_ESCAPE);
    CHECK(robot_click(&r, "Saved games", 0.1f)), robot_frames(&r, 2);
    CHECK(robot_click(&r, "Game 1", 0.8f) && there("Keep it")), robot_frames(&r, 2);
    static char heard[4096];
    size_t bytes;
    words_heard(a->words, heard, sizeof heard, &bytes);
    for (char *at = heard, *end; (end = strchr(at, '\n')) != NULL; at = end + 1) {
        *end = 0;
        printf("  the pause screen says, and translators do not know: %s\n", at);
        CHECK(strncmp(at, "room", 4) == 0);                // the title of the game
    }
    words_hear(a->words, false);
    leave(&r);
    CHECK(strstr(file("settings.txt"), "language = de\n"));

    r = begin("room");                                     // tomorrow, and the damaged one is passed over
    a = ship_pause(r.s)->app;
    CHECK(strcmp(a->language, "de") == 0);
    robot_frames(&r, 2);
    CHECK(robot_click(&r, "Language", 0.1f));
    CHECK(!a->language[0] && strcmp(ship_settings(r.s)->language, "-") == 0);
    leave(&r);
    remove(in_home("room/languages/de.txt")), remove(in_home("room/languages/xx.txt"));
    r = begin("room");
    robot_frames(&r, 2);
    CHECK(there("Continue") && !there("Language"));
    leave(&r);
}

TEST(ship_window_of_a_project) {
    static const struct { const char *text; int w, h; bool good; } CASES[] = {
        {"1280 720", 1280, 720, true}, {"320 240", 320, 240, true}, {"7680 4320 ", 7680, 4320, true}, {"1280", 1, 2, false}, {"1280 720 1", 1, 2, false}, {"1280.5 720", 1, 2, false},
        {"1280x720", 1, 2, false}, {"-1280 720", 1, 2, false}, {"10 10", 1, 2, false}, {"1280 99999", 1, 2, false}, {"", 1, 2, false}, {"nan nan", 1, 2, false}};
    for (size_t i = 0; i < sizeof CASES / sizeof *CASES; i++) {
        int window[2] = {1, 2};
        CHECK_EQ(app_window(CASES[i].text, strlen(CASES[i].text), window), CASES[i].good);
        CHECK(window[0] == CASES[i].w && window[1] == CASES[i].h);
    }
    make_games("window");
    GameAbout about;
    put("room/project.qge", "name = x\n");
    app_about(in_home("room"), &about);
    CHECK(about.window[0] == 1600 && about.window[1] == 900);
    put("room/project.qge", "name = x\nwindow = 1280 720\n");
    app_about(in_home("room"), &about);
    CHECK(about.window[0] == 1280 && about.window[1] == 720);
}

TEST(ship_comes_back_tomorrow) {
    make_games("tomorrow");
    ShipRobot r = begin("desk");
    robot_frames(&r, 200);
    r.in.in.save = r.in.in.load = true;                    // F5 and F9 are for people who make games
    robot_frames(&r, 3);
    r.in.in.save = r.in.in.load = false;
    CHECK(!file("save.qgs"));
    robot_key(&r, PKEY_ESCAPE, K_ESCAPE);
    const uint64_t was = ship_hash(r.s);
    CHECK(robot_click(&r, "Quit", 0.1f) || r.left);
    for (int i = 0; i < 20000 && !r.left; i++) { robot_frame(&r); plat_sleep_ns(500000); }
    CHECK(r.left);
    ship_close(r.s);
    r = begin("desk");
    CHECK(ship_paused(r.s) && ship_hash(r.s) == was);
    robot_frame(&r);
    CHECK(robot_click(&r, "Start over", 0.1f) && there("Keep playing this one"));
    robot_key(&r, PKEY_ENTER, 40);                         // whoever hurries keeps it
    CHECK(ship_hash(r.s) == was && ship_paused(r.s) && there("Quit"));
    CHECK(robot_click(&r, "Start over", 0.1f) && robot_click(&r, "Start over from the beginning", 0.1f));
    CHECK(!ship_paused(r.s) && state_of(&r, "n") < 5);

    char path[300];
    snprintf(path, sizeof path, "%ssaves/save.qgs", home);
    settle_down(&r);                                       // nothing is on its way there any more
    CHECK(take_away(path));                                // the one of the first evening
    robot_frames(&r, 3500);
    settle_down(&r);
    CHECK(!file("save.qgs"));
    robot_frames(&r, 200);                                 // it is kept once in a minute, also when the power goes off
    settle_down(&r);
    CHECK(file("save.qgs"));
    leave(&r);

    CHECK(take_away(in_home("saves/save.qgs.before")));    // the one before is damaged or gone, too: ship_has_a_second_chance has the rest
    CHECK(plat_write_file(path, "QGES nonsense", 13));     // half of it is gone
    r = begin("desk");
    CHECK(!ship_paused(r.s));
    robot_frames(&r, 10);
    CHECK(state_of(&r, "n") < 15);
    CHECK(file("save.qgs.damaged") && strcmp(file("save.qgs.damaged"), "QGES nonsense") == 0);
    leave(&r);
    take_away(in_home("saves/save.qgs.before"));
    CHECK(plat_write_file(path, "QGES again", 10));        // a second one does not take the place of the first
    r = begin("desk");
    leave(&r);
    CHECK(strcmp(file("save.qgs.damaged"), "QGES nonsense") == 0 && strcmp(file("save.qgs.damaged2"), "QGES again") == 0);
    CHECK(strstr(file("log.txt"), "The Desk 2, made with QGE") && strstr(file("log.txt"), "damaged"));
}

// ---- three saved games ----
static void play_for(ShipRobot *r, int ticks) { robot_frames(r, ticks); }
static void wait_until_there(ShipRobot *r) {               // the present game goes to the disk first
    settle_down(r);
    robot_frames(r, 2);
}
static void choose_game(ShipRobot *r, const char *label) {
    robot_frames(r, 2);                                    // after a start nothing is drawn yet
    if (!ship_paused(r->s)) robot_key(r, PKEY_ESCAPE, K_ESCAPE);
    CHECK(robot_click(r, "Saved games", 0.1f) && there("Game 1") && there("Game 2") && there("Game 3") == (ship_pause(r->s)->places == 3));
    CHECK(robot_click(r, label, 0.1f));
    wait_until_there(r);
}
static size_t bytes_of(const char *name, char *out, size_t cap) {
    const int64_t n = plat_read_file(in_home(name), out, cap);
    return n > 0 ? (size_t)n : 0;
}

TEST(ship_keeps_three_games) {
    make_games("three");
    ShipRobot r = begin("desk");
    play_for(&r, 100);
    choose_game(&r, "Game 2");                             // empty: a new game, at once
    CHECK(!ship_paused(r.s) && state_of(&r, "n") < 10 && file("save.qgs") && !file("save-2.qgs"));
    play_for(&r, 300);
    const int second = state_of(&r, "n");
    robot_key(&r, PKEY_ESCAPE, K_ESCAPE);
    CHECK(ship_pause(r.s)->ticks == (uint32_t)second && ship_pause(r.s)->place == 1);
    choose_game(&r, "Game 1");                             // it waits, as after a start
    CHECK(ship_paused(r.s) && there("Continue") && state_of(&r, "n") > 95 && state_of(&r, "n") < 110 && file("save-2.qgs"));
    CHECK(robot_click(&r, "Saved games", 0.1f));
    const SavedGame *there_is = ship_pause(r.s)->saved;
    CHECK(there_is[1].there && there_is[1].readable && there_is[1].ticks == (uint32_t)second && there_is[1].day[0] == '2' && strlen(there_is[1].day) == 10 && !there_is[2].there);
    CHECK(robot_click(&r, "Game 1", 0.1f) && !ship_paused(r.s));                             // the one that is played: go on
    leave(&r);
    CHECK(strstr(file("settings.txt"), "\nsaved_game = 1\n"));

    r = begin("desk");
    choose_game(&r, "Game 2");
    CHECK(state_of(&r, "n") == second);
    leave(&r);
    CHECK(strstr(file("settings.txt"), "\nsaved_game = 2\n"));
    r = begin("desk");                                     // and tomorrow it is still that one
    CHECK(ship_paused(r.s) && state_of(&r, "n") == second && ship_pause(r.s)->place == 1);
    robot_frame(&r);
    CHECK(robot_click(&r, "Start over", 0.1f) && robot_click(&r, "Start over from the beginning", 0.1f));
    play_for(&r, 20);
    leave(&r);
    r = begin("desk");                                     // which touched no other one
    choose_game(&r, "Game 1");
    CHECK(state_of(&r, "n") > 95 && state_of(&r, "n") < 200);
    leave(&r);
}

// An update with a mistake in game.on_load cannot use a save that is whole. It must not be called damaged, nor be written over: the next update opens it.
TEST(ship_leaves_what_the_next_version_may_open) {
    #define VERSION_WITH(more) "local g = { docs = {}, version = 2 } function g.new_state() return { n = 0 } end function g.on_start(state) end " more \
        " function g.on_tick(state) state.n = state.n + 1 end function g.on_draw(state) end return g"
    static const char WRONG[] = VERSION_WITH("function g.on_load(state) state.n = state.gold.much end"), RIGHT[] = VERSION_WITH("function g.on_load(state) state.n = state.n + 1000 end");
    static char kept[4096];
    for (int only_one = 0; only_one < 2; only_one++) {
        make_games("later");
        if (only_one) put("desk/project.qge", "title = The Desk\nversion = 2\nsaved_games = 1\n");
        ShipRobot r = begin("desk");
        play_for(&r, 100);
        leave(&r);
        r = begin("desk");                                 // so that there is one before, too
        robot_key(&r, PKEY_ESCAPE, K_ESCAPE);
        play_for(&r, 100);
        leave(&r);
        const int64_t bytes = plat_read_file(in_home("saves/save.qgs"), kept, sizeof kept);
        CHECK(bytes > 0 && file("save.qgs.before"));

        put("desk/main.lua", WRONG);
        for (int start = 0; start < 2; start++) {
            r = begin("desk");
            CHECK(ship_pause(r.s)->place == 1 && ship_pause(r.s)->places == (only_one ? 2 : 3) && ship_settings(r.s)->left == 1);
            CHECK(start ? ship_paused(r.s) : !ship_paused(r.s) && strstr(ship_tells(r.s), "It is still there") != NULL);
            if (ship_paused(r.s)) robot_key(&r, PKEY_ESCAPE, K_ESCAPE);
            play_for(&r, 30);
            const int now = state_of(&r, "n");
            choose_game(&r, "Game 1");                     // no: and the game goes on that was played
            CHECK(ship_paused(r.s) && ship_pause(r.s)->place == 1 && ship_pause(r.s)->trouble && strstr(ship_pause(r.s)->trouble, "It stays as it is") && state_of(&r, "n") >= now);
            leave(&r);
            static char again[4096];
            CHECK(plat_read_file(in_home("saves/save.qgs"), again, sizeof again) == bytes && memcmp(kept, again, (size_t)bytes) == 0);
            CHECK(file("save.qgs.before") && file("save-2.qgs") && !file("save.qgs.damaged"));
        }
        put("desk/main.lua", RIGHT);
        r = begin("desk");
        CHECK(ship_pause(r.s)->place == 1);
        choose_game(&r, "Game 1");
        CHECK(ship_pause(r.s)->place == 0 && state_of(&r, "n") > 1190 && state_of(&r, "n") < 1230 && ship_settings(r.s)->left == 0 && ship_pause(r.s)->places == (only_one ? 1 : 3));
        leave(&r);
    }
}

// Every place is taken: then it is put aside, for the player has to be able to play.
TEST(ship_puts_aside_when_no_place_is_free) {
    make_games("no place");
    ShipRobot r = begin("desk");
    play_for(&r, 50);
    choose_game(&r, "Game 2");
    play_for(&r, 50);
    choose_game(&r, "Game 3");
    play_for(&r, 50);
    leave(&r);
    put("desk/main.lua", VERSION_WITH("function g.on_load(state) error 'no' end"));
    r = begin("desk");
    CHECK(ship_pause(r.s)->place == 2 && !ship_paused(r.s) && state_of(&r, "n") < 5 && file("save.qgs") && file("save-2.qgs") && file("save-3.qgs.damaged"));
    leave(&r);
}

// Nothing is thrown away that nobody meant: the question comes first, "Keep it" is chosen, and the game that is played has no such thing.
TEST(ship_erases_one_game) {
    make_games("erases");
    static char one[4096], again[4096];
    ShipRobot r = begin("desk");
    play_for(&r, 100);
    choose_game(&r, "Game 2");
    play_for(&r, 50);
    choose_game(&r, "Game 3");
    play_for(&r, 50);
    leave(&r);
    r = begin("desk");                                     // so that each of them has one before
    choose_game(&r, "Game 2");
    choose_game(&r, "Game 1");
    robot_key(&r, PKEY_ESCAPE, K_ESCAPE);
    play_for(&r, 5);
    choose_game(&r, "Game 2");
    CHECK(file("save.qgs") && file("save.qgs.before") && file("save-3.qgs"));
    const size_t bytes = bytes_of("saves/save-3.qgs", one, sizeof one);
    CHECK(robot_click(&r, "Saved games", 0.1f));
    CHECK(robot_click(&r, "Game 2", 0.8f) && !there("Erase this game"));                     // it is the one that is played
    robot_key(&r, PKEY_ESCAPE, K_ESCAPE);
    CHECK(robot_click(&r, "Saved games", 0.1f));
    CHECK(robot_click(&r, "Game 1", 0.8f) && there("Erase this game") && there("Keep it") && file("save.qgs"));
    robot_key(&r, PKEY_ENTER, 40);                         // whoever hurries keeps it
    CHECK(there("Game 1") && file("save.qgs") && ship_pause(r.s)->saved[0].there);
    robot_pad(&r, PAD_RIGHT);                              // the same with a gamepad alone: the line is still chosen
    robot_pad(&r, PAD_SOUTH);
    robot_frame(&r);
    CHECK(there("Erase this game"));
    robot_pad(&r, PAD_EAST);
    robot_frame(&r);
    CHECK(there("Game 1") && file("save.qgs"));
    robot_pad(&r, PAD_RIGHT);
    robot_pad(&r, PAD_SOUTH);
    robot_pad(&r, PAD_UP);
    robot_pad(&r, PAD_SOUTH);
    robot_frame(&r);
    CHECK(there("Game 1") && !file("save.qgs") && !file("save.qgs.before") && !ship_pause(r.s)->saved[0].there);
    CHECK(bytes_of("saves/save-3.qgs", again, sizeof again) == bytes && memcmp(one, again, bytes) == 0 && file("save-2.qgs") && file("save-2.qgs.before"));
    CHECK(robot_click(&r, "Game 1", 0.8f) && !there("Erase this game"));                     // nothing there to erase: it goes there
    wait_until_there(&r);
    CHECK(ship_pause(r.s)->place == 0 && state_of(&r, "n") < 10);
    leave(&r);
}

// The one before is what the first save of every start found.
TEST(ship_has_a_second_chance) {
    make_games("second");
    static char first[4096], before[4096];
    ShipRobot r = begin("desk");
    play_for(&r, 100);
    leave(&r);
    CHECK(file("save.qgs") && !file("save.qgs.before"));
    const size_t bytes = bytes_of("saves/save.qgs", first, sizeof first);
    r = begin("desk");
    robot_key(&r, PKEY_ESCAPE, K_ESCAPE);
    CHECK(plat_make_folder(in_home("saves/save.qgs.tmp")) && plat_make_folder(in_home("saves/save.qgs.before.tmp")));
    play_for(&r, 60);
    robot_key(&r, PKEY_ESCAPE, K_ESCAPE);                  // the first save, and the disk is full
    settle_down(&r);
    CHECK(ship_pause(r.s)->trouble && !file("save.qgs.before"));
    plat_delete(in_home("saves/save.qgs.tmp")), plat_delete(in_home("saves/save.qgs.before.tmp"));
    robot_key(&r, PKEY_ESCAPE, K_ESCAPE), robot_frames(&r, 5);
    robot_key(&r, PKEY_ESCAPE, K_ESCAPE);                  // the first one that works
    settle_down(&r);
    CHECK(bytes_of("saves/save.qgs.before", before, sizeof before) == bytes && memcmp(first, before, bytes) == 0);
    robot_key(&r, PKEY_ESCAPE, K_ESCAPE);
    play_for(&r, 60);
    robot_key(&r, PKEY_ESCAPE, K_ESCAPE);                  // the second one leaves it alone
    settle_down(&r);
    CHECK(bytes_of("saves/save.qgs.before", before, sizeof before) == bytes && memcmp(first, before, bytes) == 0);
    leave(&r);
    r = begin("desk");                                     // a start alone changes nothing: whoever quits at once saves nothing new
    CHECK(state_of(&r, "n") > 200);
    robot_frames(&r, 2);
    CHECK(bytes_of("saves/save.qgs.before", before, sizeof before) == bytes && memcmp(first, before, bytes) == 0);
    leave(&r);

    put("saves/save.qgs", "QGES nonsense");
    r = begin("desk");
    CHECK(ship_paused(r.s) && state_of(&r, "n") >= 95 && state_of(&r, "n") < 120 && ship_pause(r.s)->note && strstr(ship_pause(r.s)->note, "the one before"));
    settle_down(&r);                                       // it has its place at once, and the one before stays
    CHECK(file("save.qgs") && strcmp(file("save.qgs"), "QGES nonsense") != 0 && strcmp(file("save.qgs.damaged"), "QGES nonsense") == 0);
    CHECK(bytes_of("saves/save.qgs.before", before, sizeof before) == bytes && memcmp(first, before, bytes) == 0);
    robot_key(&r, PKEY_ESCAPE, K_ESCAPE);
    CHECK(!ship_paused(r.s) && !ship_pause(r.s)->note);
    leave(&r);
    CHECK(strstr(file("log.txt"), "damaged") && strstr(file("log.txt"), "the time before"));

    CHECK(take_away(in_home("saves/save.qgs")));           // the power went off after the damaged one was moved, and before the next save
    r = begin("desk");
    CHECK(ship_paused(r.s) && state_of(&r, "n") >= 100);
    leave(&r);
    put("saves/save.qgs", "QGES nonsense"), put("saves/save.qgs.before", "QGES again");      // now both
    r = begin("desk");
    CHECK(!ship_paused(r.s) && state_of(&r, "n") < 5);
    leave(&r);
    CHECK(file("save.qgs.damaged2") && strcmp(file("save.qgs.before.damaged"), "QGES again") == 0);
}

// The disk is full while somebody goes to another game: nobody loses this one without having been told.
TEST(ship_stays_when_it_cannot_save) {
    make_games("stays");
    ShipRobot r = begin("desk");
    play_for(&r, 100);
    choose_game(&r, "Game 2");
    play_for(&r, 50);
    robot_key(&r, PKEY_ESCAPE, K_ESCAPE);
    settle_down(&r);
    CHECK(plat_make_folder(in_home("saves/save-2.qgs.tmp")));                                // nothing can be written there now
    robot_key(&r, PKEY_ESCAPE, K_ESCAPE);
    play_for(&r, 50);
    const int n = state_of(&r, "n");
    choose_game(&r, "Game 1");
    CHECK(ship_paused(r.s) && ship_pause(r.s)->place == 1 && state_of(&r, "n") >= n && there("Game 1") && ship_pause(r.s)->trouble && strstr(ship_pause(r.s)->trouble, "once more"));
    robot_key(&r, PKEY_ESCAPE, K_ESCAPE), robot_key(&r, PKEY_ESCAPE, K_ESCAPE);              // then rather not
    CHECK(!ship_paused(r.s));
    robot_frames(&r, 5);
    choose_game(&r, "Game 1");
    CHECK(ship_pause(r.s)->place == 1);                    // that was another day: it is asked again
    CHECK(robot_click(&r, "Game 1", 0.1f));
    wait_until_there(&r);
    CHECK(ship_pause(r.s)->place == 0 && state_of(&r, "n") >= 95 && state_of(&r, "n") < 120 && file("save-2.qgs"));           // the last one that could be kept is still there
    plat_delete(in_home("saves/save-2.qgs.tmp"));
    leave(&r);
}

// The disk is full for longer than the file thread has places for what it is asked: when there is room again, the game is kept again.
TEST(ship_saves_again_after_a_long_time) {
    make_games("long");
    ShipRobot r = begin("desk");
    play_for(&r, 100);
    leave(&r);
    r = begin("desk");
    CHECK(plat_make_folder(in_home("saves/save.qgs.tmp")) && plat_make_folder(in_home("saves/save.qgs.before.tmp")));
    robot_key(&r, PKEY_ESCAPE, K_ESCAPE);
    for (int i = 0; i < FILE_REQUESTS + 6; i++) {
        play_for(&r, 3);
        robot_key(&r, PKEY_ESCAPE, K_ESCAPE);              // the page saves
        settle_down(&r);
        CHECK(ship_pause(r.s)->trouble != NULL);
        robot_key(&r, PKEY_ESCAPE, K_ESCAPE);
    }
    plat_delete(in_home("saves/save.qgs.tmp")), plat_delete(in_home("saves/save.qgs.before.tmp"));
    robot_key(&r, PKEY_ESCAPE, K_ESCAPE);
    settle_down(&r);
    CHECK(!ship_pause(r.s)->trouble && file("save.qgs.before"));
    leave(&r);
}

// A game that wants one saved game only has no such line, and one that had more before goes on where the player was.
TEST(ship_can_have_one_game_only) {
    make_games("one");
    ShipRobot r = begin("desk");
    play_for(&r, 100);
    choose_game(&r, "Game 2");
    play_for(&r, 200);
    leave(&r);
    put("desk/project.qge", "title = The Desk\nversion = 3\nsaved_games = 1\n");
    r = begin("desk");
    robot_frames(&r, 2);
    CHECK(ship_paused(r.s) && state_of(&r, "n") >= 200 && there("Start over") && !there("Saved games"));
    leave(&r);
    CHECK(take_away(in_home("saves/save-2.qgs")) && take_away(in_home("saves/save-2.qgs.before")));
    r = begin("desk");
    CHECK(ship_paused(r.s) && state_of(&r, "n") >= 95 && state_of(&r, "n") < 120 && ship_pause(r.s)->place == 0);
    leave(&r);
    static const struct { const char *text; int count; } CASES[] = {{"1", 1}, {"2", 2}, {"3", 3}, {"0", 7}, {"4", 7}, {"", 7}, {"1 1", 7}, {"two", 7}};
    for (size_t i = 0; i < sizeof CASES / sizeof *CASES; i++) {
        int count = 7;
        CHECK(app_saved_games(CASES[i].text, strlen(CASES[i].text), &count) == (CASES[i].count != 7) && count == CASES[i].count);
    }
}

// What the player knows of a new game that keeps something.
TEST(ship_says_what_stays) {
    make_games("kept");
    put("desk/main.lua", "local g = { docs = {} } function g.new_state() return { n = 0, kept = { runs = 0 } } end function g.on_start(state) end function g.on_tick(state) state.n = state.n + 1 if state.n == 40 then state.kept.runs = state.kept.runs + 1 end end function g.on_draw(state) end return g");
    ShipRobot r = begin("desk");
    play_for(&r, 50);
    robot_key(&r, PKEY_ESCAPE, K_ESCAPE);
    CHECK(ship_pause(r.s)->keeps && robot_click(&r, "Start over", 0.1f) && robot_click(&r, "Start over from the beginning", 0.1f));
    CHECK(state_of(&r, "n") < 5);
    CHECK(state_of(&r, "runs") == 1);                      // and it does
    leave(&r);
    r = begin("room");
    robot_key(&r, PKEY_ESCAPE, K_ESCAPE);
    CHECK(!ship_pause(r.s)->keeps);
    leave(&r);
}

// A new version of the game has more in new_state() than the saved game knows.
TEST(ship_takes_an_older_save) {
    make_games("versions");
    ShipRobot r = begin("desk");
    robot_frames(&r, 50);
    leave(&r);
    CHECK(strstr(file("settings.txt"), "game = ") && !strstr(file("settings.txt"), "game = 00000000"));
    put("desk/main.lua", "local g = { docs = {} } function g.new_state() return { n = 0, clicks = qge.random(5), gold = 5, bag = { rope = 1 } } end function g.on_start(state) end "
                         "function g.on_tick(state) state.n = state.n + 1 state.gold = state.gold + 1 if state.gold > 20 then state.bag = nil end end function g.on_draw(state) end return g");
    int from = 0;
    for (int turn = 0; turn < 2; turn++) {
        r = begin("desk");
        const int n = state_of(&r, "n"), clicks = state_of(&r, "clicks");
        int gold = state_of(&r, "gold");
        if (!turn) from = n - 5;                           // the new field begins at 5 beside a counter that goes on
        CHECK(ship_paused(r.s) && n >= (turn ? 75 : 50) && gold == n - from && clicks == 0);
        CHECK((state_of(&r, "rope") == 1) == !turn);       // what the game has taken away does not come back
        settle_down(&r);
        robot_key(&r, PKEY_ESCAPE, K_ESCAPE);
        robot_frames(&r, 29);
        gold = state_of(&r, "gold");
        CHECK(gold > (turn ? 55 : 30) && gold == state_of(&r, "n") - from);
        leave(&r);
    }
}

// The disk is full, or another program holds the file: nothing is lost without a word.
TEST(ship_says_when_it_cannot_save) {
    make_games("disk");
    CHECK(plat_make_folder(in_home("saves/save.qgs")));    // no file can take its place, for anybody
    CHECK(plat_make_folder(in_home("saves/save.qgs/x")));
    ShipRobot r = begin("desk");
    CHECK(!ship_paused(r.s));
    robot_frames(&r, 30);
    robot_key(&r, PKEY_ESCAPE, K_ESCAPE);
    settle_down(&r);
    CHECK(ship_paused(r.s) && strstr(file("log.txt"), "could not be saved"));
    robot_click(&r, "Quit", 0.1f);
    settle_down(&r);
    CHECK(!r.left && ship_paused(r.s));                    // it was tried again, and now somebody has to decide
    robot_click(&r, "Quit", 0.1f);
    for (int i = 0; i < 2000 && !r.left; i++) { robot_frame(&r); plat_sleep_ns(1000000); }      // it is tried once more, and nobody is asked again
    CHECK(r.left);
    ship_close(r.s);

    r = begin("desk");                                     // the same with the window's own button, out of the middle of the game
    robot_frames(&r, 30);
    r.in.in.quit = true;
    robot_frame(&r);
    settle_down(&r);
    CHECK(!r.left && ship_paused(r.s));
    plat_delete(in_home("saves/save.qgs/x")), plat_delete(in_home("saves/save.qgs"));                    // somebody makes room
    robot_click(&r, "Continue", 0.1f);
    robot_frames(&r, 30);
    leave(&r);
    CHECK(file("save.qgs") != NULL);

    forget();                                              // room was made while the question stood there, and then it is quit at once
    CHECK(plat_make_folder(in_home("saves/save.qgs.tmp")));
    r = begin("desk");
    robot_frames(&r, 30);
    r.in.in.quit = true;
    robot_frame(&r);
    settle_down(&r);
    CHECK(!r.left && ship_paused(r.s));
    plat_delete(in_home("saves/save.qgs.tmp"));
    leave(&r);
    CHECK(file("save.qgs") != NULL);
}

TEST(ship_works_with_keys_alone) {
    make_games("alone");
    for (int pad = 0; pad < 2; pad++) {
        #define GO(key, code, button) (pad ? robot_pad(&r, button) : robot_key(&r, key, code))
        forget();
        ShipRobot r = begin("room");
        Settings *s = ship_settings(r.s);
        r.in.mouse_x = r.in.mouse_y = -1;
        robot_frames(&r, 5);
        GO(PKEY_ESCAPE, K_ESCAPE, PAD_START);
        CHECK(ship_paused(r.s));
        GO(PKEY_DOWN, 81, PAD_DOWN);                       // sound
        GO(PKEY_LEFT, 80, PAD_LEFT);
        GO(PKEY_LEFT, 80, PAD_LEFT);
        CHECK(s->sound > 0.89f && s->sound < 0.91f);
        for (int i = 0; i < 3; i++) GO(PKEY_DOWN, 81, PAD_DOWN);
        const bool full = s->full;
        GO(PKEY_ENTER, 40, PAD_SOUTH);
        CHECK(s->full != full);
        GO(PKEY_DOWN, 81, PAD_DOWN);
        GO(PKEY_ENTER, 40, PAD_SOUTH);
        CHECK(there("Dash"));
        while (!there("Reset all")) robot_frame(&r);
        for (int i = 0; i < 5; i++) GO(PKEY_DOWN, 81, PAD_DOWN);               // four ways to walk, attack, and then the dash
        if (pad) robot_pad(&r, PAD_RIGHT);
        GO(PKEY_ENTER, 40, PAD_SOUTH);
        if (pad) robot_pad(&r, PAD_NORTH);
        else robot_key(&r, '5', 34), CHECK(plat_binding(CONTROL_DASH).keys[0] == K_SPACE), robot_key(&r, 'k', K_K);           // a five belongs to the game
        CHECK(pad ? plat_binding(CONTROL_DASH).pad == PAD_NORTH : plat_binding(CONTROL_DASH).keys[0] == K_K);
        GO(PKEY_ESCAPE, K_ESCAPE, PAD_EAST);
        GO(PKEY_UP, K_UP, PAD_UP), GO(PKEY_UP, K_UP, PAD_UP);
        GO(PKEY_ESCAPE, K_ESCAPE, PAD_EAST);
        CHECK(!ship_paused(r.s));
        GO(PKEY_ESCAPE, K_ESCAPE, PAD_START);
        GO(PKEY_UP, K_UP, PAD_UP);                         // from the first line to the last one
        GO(PKEY_ENTER, 40, PAD_SOUTH);
        for (int i = 0; i < 20000 && !r.left; i++) { robot_frame(&r); plat_sleep_ns(500000); }
        CHECK(r.left);
        ship_close(r.s);
        CHECK(strstr(file("settings.txt"), "sound = 90") && strstr(file("settings.txt"), full ? "full_screen = no" : "full_screen = yes"));
        for (int c = 0; c < CONTROL_COUNT; c++) plat_bind((PlatControl)c, plat_usual_binding((PlatControl)c));
        audio_levels(1, 1);
        #undef GO
    }
}

// The mouse lies where it always lay, and that is no choice: whoever plays with the keys finds "Continue" chosen, on the first page and on every later one.
TEST(ship_mouse_that_lies_still_chooses_nothing) {
    make_games("still");
    ShipRobot r = begin("room");
    r.in.mouse_x = 640, r.in.mouse_y = 330;                // in the middle of the lines
    robot_frames(&r, 5);
    for (int turn = 0; turn < 2; turn++) {
        robot_key(&r, PKEY_ESCAPE, K_ESCAPE);
        CHECK(ship_paused(r.s) && ship_pause(r.s)->chosen == 0);
        robot_key(&r, PKEY_ENTER, 40);
        CHECK(!ship_paused(r.s));
        r.in.mouse_x += 40, r.in.mouse_y += 30;            // it was used in the game
        robot_frames(&r, 5);
    }
    robot_key(&r, PKEY_ESCAPE, K_ESCAPE);
    r.in.mouse_x++;
    robot_frame(&r);
    CHECK(ship_pause(r.s)->chosen > 0);                    // now it is one
    leave(&r);
}

TEST(ship_waits_while_nobody_looks) {
    make_games("waits");
    ShipRobot r = begin("room");
    robot_frames(&r, 5);
    r.in.focus = false;
    robot_frames(&r, 2);
    CHECK(ship_paused(r.s));
    r.in.focus = true;
    robot_key(&r, PKEY_ESCAPE, K_ESCAPE);
    CHECK(!ship_paused(r.s));
    r.in.in.frame.keys |= KEY_LENS;
    robot_frames(&r, 2);
    r.in.in.frame.keys = 0;
    robot_frames(&r, 2);
    CHECK(state_of(&r, "dashes") == 1 && state_of(&r, "menus") == 0);
    leave(&r);

    char own[2048];
    snprintf(own, sizeof own, "%.*s g.own_pause = true return g", (int)(sizeof ROOM - 1 - 8), ROOM);
    put("room/main.lua", own);
    forget();
    r = begin("room");
    robot_frames(&r, 5);
    robot_key(&r, PKEY_ESCAPE, K_ESCAPE);
    CHECK(!ship_paused(r.s) && state_of(&r, "menus") == 1);
    for (int i = 0; i < 70 && !ship_paused(r.s); i++) { r.in.in.frame.keys |= KEY_MENU; robot_frame(&r); }
    robot_frame(&r);
    CHECK(ship_paused(r.s) && there("Quit"));              // whoever holds it for a second gets out of any game
    robot_frames(&r, 2);
    CHECK(robot_click(&r, "Continue", 0.1f) && !ship_paused(r.s));
    robot_frames(&r, 2);
    const uint64_t was = ship_hash(r.s);
    r.in.focus = false;                                    // it cannot be asked to pause, so its time stops
    robot_frames(&r, 60);
    CHECK(ship_hash(r.s) == was);
    leave(&r);
}

TEST(ship_lives_through_mistakes) {
    make_games("mistakes");
    // While the button is down every tick fails. Then it goes on as if nothing had been.
    put("wrong/main.lua", "local g = { docs = {} } function g.new_state() return { n = 0 } end function g.on_start(state) end "
                          "function g.on_tick(state, input) state.n = state.n + 1 if input.pressed then state.x.y = 1 end if state.n >= 100 then state.gone.far = 1 end end function g.on_draw(state) end return g");
    ShipRobot r = begin("wrong");
    robot_frames(&r, 30);
    r.in.in.frame.buttons = BUTTON_LEFT;
    robot_frames(&r, 20);
    CHECK(!ship_paused(r.s));
    r.in.in.frame.buttons = 0;
    robot_frames(&r, 20);
    CHECK(!ship_paused(r.s) && state_of(&r, "n") > 40);

    robot_frames(&r, 100);                                 // tick 100 never works
    CHECK(!ship_paused(r.s) && state_of(&r, "n") == 99);
    robot_frames(&r, 100);
    CHECK(ship_paused(r.s) && there("Start over") && there("Show me the folder") && !there("Back to the last save") && !there("Continue"));
    robot_key(&r, PKEY_ESCAPE, K_ESCAPE);                  // there is no way past it
    CHECK(ship_paused(r.s));
    CHECK(robot_click(&r, "Start over", 0.1f) && !ship_paused(r.s));
    robot_frames(&r, 50);
    robot_key(&r, PKEY_ESCAPE, K_ESCAPE);                  // which keeps it
    robot_key(&r, PKEY_ESCAPE, K_ESCAPE);
    robot_frames(&r, 250);
    settle_down(&r);                                       // the save may be on its way longer than these frames took
    CHECK(there("Back to the last save") && robot_click(&r, "Back to the last save", 0.1f));
    CHECK(!ship_paused(r.s) && state_of(&r, "n") < 60);
    robot_frames(&r, 250);
    CHECK(robot_click(&r, "Quit", 0.1f) || r.left);
    leave(&r);
    const char *text = file("log.txt"), *first = strstr(text, "main.lua:1: attempt to index a nil value (field 'gone')");
    CHECK(first && strstr(text, "(field 'x')"));

    put("wrong/main.lua", "local g = { docs = {} } function g.new_state() return { n = 0 } end function g.on_start(state) state.x.y = 1 end function g.on_tick(state, input) end function g.on_draw(state) end return g");
    forget();
    r = begin("wrong");                                    // it does not even start
    robot_frames(&r, 5);
    CHECK(ship_paused(r.s) && there("Quit"));
    leave(&r);
    CHECK(!file("save.qgs"));

    put("wrong/main.lua", "local g = {");                  // `qge export` refuses this one
    CHECK(plat_init(PLAT_NULL, "test", 1280, 720, true));
    CHECK(ship_open(in_home("wrong"), in_home("saves/"), GPU_NULL, NULL) == NULL && strstr(ship_error(), "main.lua:1"));
    plat_log_into(NULL);
    plat_shutdown();
}

static uint32_t times_in(const char *text, const char *part) {
    uint32_t n = 0;
    for (; (text = strstr(text, part)) != NULL; text++) n++;
    return n;
}
// The mistakes of one thing and of a picture: the player goes on playing, and whoever made the game reads in the log what is wrong.
TEST(ship_leaves_out_what_fails) {
    make_games("leaves out");
    put("room/main.lua", "local g = { kinds = { hero = { on_tick = function(me, state) state.n = state.n + 1 end }, imp = {} }, scene = 'hall' }\nfunction g.kinds.imp.on_tick(me)\n  me.word.x = 1 end\n"
                         "function g.new_state() return { n = 0 } end function g.on_draw(state)\n  qge.draw_text('score', 10, 10, 24) if state.n > 20 then state.gone.far = 1 end end return g");
    put("room/scenes/hall.scene", "qge scene 2\n[scene]\n[thing]\nkind = hero\nat = 0 0 0\n[thing]\nkind = imp\nat = 3 0 0\n[thing]\nkind = imp\nat = 6 0 0\n");
    ShipRobot r = begin("room");
    for (int i = 0; i < 200; i++) {
        uint32_t w, h;
        robot_frame(&r);
        CHECK(gpu_begin(&w, &h));
        ship_draw(r.s, (int)w, (int)h, (GpuTexture){0});
        gpu_end();
    }
    CHECK(!ship_paused(r.s) && state_of(&r, "n") > 150);
    leave(&r);
    const char *text = file("log.txt");
    CHECK(text && times_in(text, "main.lua:3: attempt to index a nil value (field 'word'): on_tick of imp ") == 2 && times_in(text, "is left out") == 2);
    CHECK(times_in(text, "main.lua:5: attempt to index a nil value (field 'gone')") == 1);
}

// The game goes on without a part of it: the player hears that once, and on the pause page for as long as one is in this room.
TEST(ship_says_that_something_stopped) {
    static const char SAYS[] = "Something in this room has stopped working. If you cannot go on, open a saved game or start over";
    make_games("hurt");
    put("room/main.lua", "local g = { kinds = { hero = { on_tick = function(me, state, input) state.n = state.n + 1 if input:down('attack') then me.word.x = 1 end end }, imp = {} }, scene = 'hall' }\n"
                         "function g.new_state() return { n = 0 } end function g.on_tick(state, input) if input:pressed('use') then qge.load_scene('hall') end end return g");
    put("room/scenes/hall.scene", "qge scene 2\n[scene]\n[thing]\nkind = hero\nat = 0 0 0\n");
    ShipRobot r = begin("room");
    r.in.in.frame.keys = KEY_ATTACK;
    robot_frames(&r, 580);
    CHECK(!ship_tells(r.s)[0]);
    robot_frames(&r, 60);
    CHECK(!ship_paused(r.s) && strcmp(ship_tells(r.s), SAYS) == 0);
    robot_frames(&r, 400);
    CHECK(!ship_tells(r.s)[0]);                         // six seconds, and not again
    r.in.in.frame.keys = 0;
    robot_frames(&r, 100);
    for (int i = 0; i < 2; i++) {
        robot_key(&r, PKEY_ESCAPE, K_ESCAPE);
        CHECK(ship_paused(r.s) && ship_pause(r.s)->note && strcmp(ship_pause(r.s)->note, SAYS) == 0);
        robot_key(&r, PKEY_ESCAPE, K_ESCAPE);
        CHECK(!ship_paused(r.s));
        robot_frames(&r, 10);
    }
    r.in.in.frame.keys = KEY_USE;
    robot_frames(&r, 5);
    r.in.in.frame.keys = 0;
    robot_frames(&r, 5);
    robot_key(&r, PKEY_ESCAPE, K_ESCAPE);
    CHECK(ship_paused(r.s) && !ship_pause(r.s)->note);     // another room
    leave(&r);
}

// Earned once and for ever: shown one after the other, listed in the pause screen, kept beside the save, and there in a new game.
TEST(ship_keeps_achievements) {
    make_games("achievements");
    put("desk/main.lua", "local g = { docs = {}, achievements = { { id = \"FIRST_FIRE\", name = \"First fire\", says = \"Light the great lamp\" }, { id = \"SECRET\", name = \"The way down\", hidden = true },"
        " { id = \"LATE\", name = \"Late\", says = \"Stay\" } } } function g.new_state() return { n = 0 } end function g.on_start(state) end "
        "function g.on_tick(state) state.n = state.n + 1 if state.n >= 10 then qge.achieve(\"FIRST_FIRE\") end if state.n == 12 then qge.achieve(\"SECRET\") end "
        "if state.n == 20 then qge.achieve(\"LATE\") error(\"a mistake\") end end function g.on_draw(state) end return g");
    put("saves/achievements.txt", "FROM_ANOTHER_VERSION\r\n");
    ShipRobot r = begin("desk");
    robot_frames(&r, 5);
    robot_key(&r, PKEY_ESCAPE, K_ESCAPE);
    CHECK(robot_click(&r, "Achievements", 0.1f) && there("Back") && awards_count(ship_pause(r.s)->awards) == 0);
    robot_key(&r, PKEY_ESCAPE, K_ESCAPE);
    CHECK(there("Continue"));
    robot_key(&r, PKEY_ESCAPE, K_ESCAPE);
    CHECK(!ship_paused(r.s));
    robot_frames(&r, 30);
    settle_down(&r);
    CHECK(file("achievements.txt") && strcmp(file("achievements.txt"), "FROM_ANOTHER_VERSION\r\nFIRST_FIRE\nSECRET\n") == 0);              // the tick with the mistake never was
    CHECK(strstr(file("log.txt"), "earned FIRST_FIRE: First fire") && !strstr(file("log.txt"), "earned LATE"));
    CHECK(awards_count(ship_pause(r.s)->awards) == 2);
    leave(&r);
    char path[300];
    snprintf(path, sizeof path, "%ssaves/save.qgs", home);
    CHECK(take_away(path));                                // a new game
    r = begin("desk");
    CHECK(awards_count(ship_pause(r.s)->awards) == 2 && ship_pause(r.s)->awards->done[1]);
    leave(&r);
    r = begin("room");                                     // and a game without any has no page for them
    robot_frames(&r, 5);
    robot_key(&r, PKEY_ESCAPE, K_ESCAPE);
    CHECK(there("Continue") && !there("Achievements"));
    leave(&r);
}

// They are there, and nobody can read them just now, as while somebody looks for viruses in them. What the player has is not written over.
#ifdef __linux__
extern int symlink(const char *to, const char *from);      // of the system
TEST(ship_writes_over_nothing_that_it_could_not_read) {
    save_pause_ns = 1000000;
    make_games("unread");
    static const Achievement LIST[] = {{"ONE", "One", "", false}, {"TWO", "Two", "", false}};
    static Awards a;
    char byte[1];
    const char *path = in_home("saves/achievements.txt"), *settings = in_home("saves/settings.txt");
    CHECK(symlink("/proc/self/mem", path) == 0);           // a file that is there, and every try to read it fails
    awards_open(&a, path, LIST, 2);
    CHECK(awards_count(&a) == 0 && awards_add(&a, 1));
    awards_close(&a);
    CHECK(save_read(path, byte, 1, 1) == SAVE_BUSY);       // still the same one
    awards_open(&a, path, LIST, 2);
    CHECK(awards_add(&a, 1));
    remove(path);
    put("saves/achievements.txt", "OTHER\nONE");
    awards_close(&a);                                      // and now it can be read
    CHECK(strcmp(file("achievements.txt"), "OTHER\nONE\nTWO\n") == 0 && a.done[0]);

    CHECK(symlink("/proc/self/mem", settings) == 0);
    ShipRobot r = begin("desk");
    robot_key(&r, PKEY_F1 + 10, 68);                       // the window: a setting that changes
    settle_down(&r);
    leave(&r);
    CHECK(save_read(settings, byte, 1, 1) == SAVE_BUSY && strstr(file("log.txt"), "settings.txt cannot be read"));
    remove(settings);
    save_pause_ns = 50000000;
}
#endif

TEST(ship_reads_any_achievements) {
    make_games("any achievements");
    static const Achievement LIST[] = {{"ONE", "One", "", false}, {"TWO", "Two", "", false}};
    static char junk[20000];
    memset(junk, 'x', sizeof junk - 1);
    const char *const FILES[] = {"", "\n\n", "TWO", "TWO\nTWO\n", "ONEE\nTW\n", "\r\nONE\r\n", junk};
    const uint32_t WANTED[] = {0, 0, 1, 1, 0, 1, 0};
    for (int i = 0; i < 7; i++) {
        static Awards a;
        put("saves/achievements.txt", FILES[i]);
        awards_open(&a, in_home("saves/achievements.txt"), LIST, 2);
        CHECK_EQ(awards_count(&a), WANTED[i]);
        const bool had = a.done[1];
        CHECK(awards_add(&a, 1) == !had && !awards_add(&a, 1) && !awards_add(&a, 7));
        awards_close(&a);
        awards_open(&a, in_home("saves/achievements.txt"), LIST, 2);
        CHECK(a.done[1] || i == 6);
    }
}

// With a stand-in for the library of Valve: it needs a while before it knows its own list, and it knows of one from another computer.
TEST(ship_tells_steam) {
    make_games("steam");
    CHECK(plat_init(PLAT_NULL, "test", 1280, 720, true));
    static const Achievement LIST[] = {{"FIRST_FIRE", "First fire", "", false}, {"OLD_FRIEND", "Old friend", "", false}, {"UNKNOWN", "Not in Steam", "", false}};
#ifdef _WIN32
    const char *name = "steam/steam_api64.dll";
#else
    const char *name = "steam/libsteam_api.so";
#endif
    static Awards a;
    awards_open(&a, in_home("saves/achievements.txt"), LIST, 3);
    awards_add(&a, 0);
    awards_add(&a, 2);
    steam_open(in_home("saves/"));                         // no library: the usual case
    steam_frame(&a, 1);
    steam_close();
    CHECK(plat_make_folder(in_home("steam")));
    put(name, "this is no library");
    steam_open(in_home("steam/"));
    steam_frame(&a, 1);
    CHECK(awards_count(&a) == 2);
    CHECK(plat_copy_file(QGE_FAKE_STEAM, in_home(name)));
    steam_open(in_home("steam/"));
    void *library = plat_library_open(in_home(name));      // the same one, to ask it
    void (*told)(int out[4]);
    void *at = library ? plat_library_function(library, "fake_steam_told") : NULL;
    memcpy(&told, &at, sizeof at);
    CHECK(at != NULL);
    int out[4] = {0};
    if (at) {
        for (int frame = 0; frame < 60 * 8; frame++) {
            steam_frame(&a, 1000000000 + (uint64_t)frame * 16666667);
            told(out);
            CHECK(out[0] == 0 || frame > 60 * 3 - 10);     // not before it knows its list
        }
        void (*open_overlay)(bool);
        void *overlay = plat_library_function(library, "fake_steam_overlay");
        memcpy(&open_overlay, &overlay, sizeof overlay);
        CHECK(!steam_frame(&a, 1)), open_overlay(true);
        CHECK(steam_frame(&a, 1) && !steam_frame(&a, 1)), open_overlay(false);               // closing it is no news for a game that waits
        CHECK(!steam_frame(&a, 1));
        told(out), out[1] -= 4;
        CHECK(out[0] == 1 && out[1] == 480 && out[2] == 1 && out[3] == 0 && a.done[1] && awards_count(&a) == 3);
        steam_close();
        told(out);
        CHECK(out[3] == 1);
    }
    if (library) plat_library_close(library);
    awards_close(&a);
    CHECK(strstr(file("achievements.txt"), "OLD_FRIEND\n"));
    plat_shutdown();
}

TEST(ship_stops_when_steam_opens_over_it) {
    make_games("overlay");
    ShipRobot r = begin("desk");
    CHECK(plat_make_folder(in_home("steam")));
#ifdef _WIN32
    const char *name = "steam/steam_api64.dll";
#else
    const char *name = "steam/libsteam_api.so";
#endif
    CHECK(plat_copy_file(QGE_FAKE_STEAM, in_home(name)));
    steam_open(in_home("steam/"));                         // as if it had lain beside the game: which has no achievements
    void *library = plat_library_open(in_home(name)), *at = library ? plat_library_function(library, "fake_steam_overlay") : NULL;
    void (*open_overlay)(bool);
    memcpy(&open_overlay, &at, sizeof at);
    CHECK(at != NULL);
    robot_frames(&r, 10);
    CHECK(!ship_paused(r.s));
    if (at) {
        open_overlay(true);
        robot_frames(&r, 3);
        CHECK(ship_paused(r.s) && there("Continue"));
        open_overlay(false);
        robot_frames(&r, 3);
        CHECK(ship_paused(r.s));                           // the player says when it goes on
    }
    leave(&r);
    if (library) plat_library_close(library);
}

TEST(ship_reads_any_settings) {
    plat_usual_jumps(false);
    Settings s, usual;
    settings_usual(&usual);
    s = usual;
    static const char TEXT[] = "sound = 101\nmusic = -5\nshake = 50\nfull_screen = maybe\ndash = 0 0 1024\nuse = 41000 0 1025\nattack = 14 0 0\nspecial = 14 0 1030\nup = 82 0 0\ndown = 82 0 1024\nmenu = 5 5 5\n[dash]\ndash = 1\n = \nleft = 80 4";
    settings_read(&s, TEXT, sizeof TEXT - 1);
    CHECK(s.sound == 1 && s.music == 1 && s.shake == 0.5f && s.full);
    CHECK(s.keys[CONTROL_DASH].keys[0] == K_SPACE && s.keys[CONTROL_USE].keys[0] == K_E && s.keys[CONTROL_ATTACK].keys[0] == PRESS_MOUSE + 1 && s.keys[CONTROL_LEFT].keys[1] == 80);
    CHECK(s.keys[CONTROL_SPECIAL].keys[0] == 14 && s.keys[CONTROL_SPECIAL].pad == PAD_START && s.keys[CONTROL_UP].keys[0] == K_UP && s.keys[CONTROL_DOWN].keys[0] != K_UP);
    CHECK(memcmp(&s.keys[CONTROL_MENU], &usual.keys[CONTROL_MENU], sizeof(PlatBinding)) == 0);
}

// On every page, in four shapes of window: nothing is cut off, and the last line stands above what is written at the bottom.
static void has_room(ShipRobot *r, const char *last) {
    static const int SIZES[][2] = {{1280, 720}, {1920, 1080}, {1280, 800}, {1024, 768}};
    for (int i = 0; i < 4; i++) {
        r->in.width = SIZES[i][0], r->in.height = SIZES[i][1];
        robot_frames(r, 2);
        const float w = (float)r->in.width / CANVAS_W, h = (float)r->in.height / CANVAS_H, bottom = (float)r->in.height / fminf(w, h);
        Rect at = {0};
        const bool found = ui_find(last, &at), good = found && !ship_pause(r->s)->cut && at.y + at.h <= bottom - 70;
        if (!good) printf("  page %d at %d x %d: \"%s\" %s, %s\n", ship_pause(r->s)->page, r->in.width, r->in.height, last, found ? at.y + at.h <= bottom - 70 ? "is where it should be" : "lies on the line at the bottom" : "is not there",
                          ship_pause(r->s)->cut ? "and a text is cut off" : "nothing is cut off");
        CHECK(good);
    }
    r->in.width = 1280, r->in.height = 720;
    robot_frames(r, 2);
}
TEST(ship_has_room_for_long_languages) {
    make_games("room for words");
    CHECK(plat_make_folder(in_home("room/languages")));
    put("room/main.lua", "local g = { achievements = { { id = \"A\", name = \"First fire\", says = \"Light the great lamp\" }, { id = \"B\", name = \"The way down\", hidden = true } }, kinds = { hero = { on_tick = function(me, state, input) "
        "for _, a in ipairs { 'attack', 'special', 'dash', 'use', 'first', 'second', 'jump' } do input:pressed(a) end end } }, scene = 'hall' } function g.new_state() return { n = 0, kept = { runs = 0 } } end return g");
    for (int language = 1; language <= 2; language++) {
        static char all[32 * 1024];
        size_t n = (size_t)snprintf(all, sizeof all, "qge language 1 %s\n", language == 1 ? "Deutsch" : "Русский");
        for (size_t i = 0; i < sizeof LONG_WORDS / sizeof *LONG_WORDS; i++)
            for (int k = 0; k <= language; k += language) {
                for (const char *c = LONG_WORDS[i][k]; *c; c++) if (*c == '\n') all[n++] = '\\', all[n++] = 'n'; else all[n++] = *c;
                n += (size_t)snprintf(all + n, sizeof all - n, k ? "\n" : " = ");
            }
        put(language == 1 ? "room/languages/de.txt" : "room/languages/ru.txt", all);
    }
    for (int k = 0; k < 2; k++)
        for (const char *const *all = k ? WORDS_OF_AWARDS : WORDS_OF_PAUSE; *all; all++) {
            bool known = false;
            for (size_t i = 0; i < sizeof LONG_WORDS / sizeof *LONG_WORDS; i++) known |= strcmp(LONG_WORDS[i][0], *all) == 0;
            if (!known) printf("  not in long_words.h: %s\n", *all);
            CHECK(known);
        }
    for (int language = 0; language <= 2; language++) {
        static const char *const CODES[] = {"-", "de", "ru"};
        char text[64];
        forget();
        snprintf(text, sizeof text, "language = %s\n", CODES[language]);
        put("saves/settings.txt", text);
        ShipRobot r = begin("room");
        Pause *p = (Pause *)(uintptr_t)ship_pause(r.s);
        CHECK(strcmp(p->app->language, language ? CODES[language] : "") == 0);
        robot_frames(&r, 5);
        robot_key(&r, PKEY_ESCAPE, K_ESCAPE);
        settle_down(&r);
        has_room(&r, "Quit");
        for (const char *const *all = WORDS_OF_PAUSE; *all; all++)                           // whatever may stand at the bottom
            if (strstr(*all, "stopped working") || strstr(*all, "could not be") || strstr(*all, "just now")) p->trouble = *all, has_room(&r, "Quit");
        p->trouble = NULL;
        CHECK(robot_click(&r, "Controls", 0.1f)), has_room(&r, "Back");
        CHECK(robot_click(&r, "Jump", 0.5f)), has_room(&r, "Back");
        robot_key(&r, 'e', K_E), has_room(&r, "Leave it as it was");
        CHECK(robot_click(&r, "Leave it as it was", 0.1f));
        CHECK(robot_click(&r, "Jump", 0.8f)), has_room(&r, "Back");
        robot_key(&r, PKEY_ESCAPE, K_ESCAPE);
        CHECK(robot_click(&r, "Back", 0.1f) && robot_click(&r, "Achievements", 0.1f)), has_room(&r, "Back");
        CHECK(robot_click(&r, "Back", 0.1f) && robot_click(&r, "Start over", 0.1f)), has_room(&r, "Keep playing this one");
        CHECK(p->keeps && robot_click(&r, "Keep playing this one", 0.1f));
        choose_game(&r, "Game 2");
        robot_frames(&r, 5);
        robot_key(&r, PKEY_ESCAPE, K_ESCAPE);
        CHECK(robot_click(&r, "Saved games", 0.1f)), has_room(&r, "Back");
        p->saved[0].ticks = 1234 * 3600 * SIM_HZ;          // somebody never leaves it
        p->saved[2] = (SavedGame){.there = true};          // damaged
        p->trouble = "This saved game cannot be erased just now. Try again in a moment", has_room(&r, "Back");
        CHECK(robot_click(&r, "Game 1", 0.8f)), has_room(&r, "Keep it");
        CHECK(robot_click(&r, "Keep it", 0.1f) && robot_click(&r, "Back", 0.1f));
        const char *was = p->folder;
        p->folder = "C:/Users/Somebody with a long name/AppData/Roaming/A maker with a long name, too/The Extraordinarily Long Title of a Game/";
        ship_break(r.s, "main.lua:1: a mistake"), has_room(&r, "Quit");
        p->folder = was;
        leave(&r);
    }
}

// ---- what a log is for ----
TEST(ship_writes_down_where_it_runs) {
    make_games("where");
    ShipRobot r = begin("desk");
    leave(&r);
    const char *log = file("log.txt");
    char wanted[200];
    snprintf(wanted, sizeof wanted, "The Desk 2, made with QGE " QGE_VERSION " (build %s), on ", plat_build_id());
    CHECK(log && strstr(log, wanted) && strstr(log, " GB\n") && strstr(log, "graphics card: none, driver: "));
    CHECK(strlen(plat_build_id()) >= 8 && strcmp(plat_build_id(), "unknown") != 0);
}

// The card is gone for a moment: nothing happens. It stays away: the game stands still, is kept, and ends.
TEST(ship_ends_well_without_a_card) {
    make_games("card");
    ShipRobot r = begin("desk");
    robot_frames(&r, 100);
    uint32_t w, h;
    CHECK(gpu_begin(&w, &h)), gpu_end();
    CHECK(!gpu_lost() && ship_card(r.s, gpu_lost(), r.in.now_ns));
    gpu_lose(true);
    CHECK(!gpu_begin(&w, &h) && gpu_lost() && ship_card(r.s, gpu_lost(), r.in.now_ns));
    const int n = state_of(&r, "n");
    robot_frames(&r, 30);
    CHECK(state_of(&r, "n") == n && ship_card(r.s, true, r.in.now_ns) && !r.left);           // half a second
    gpu_lose(false);
    CHECK(gpu_begin(&w, &h)), gpu_end();
    CHECK(ship_card(r.s, gpu_lost(), r.in.now_ns));
    robot_frames(&r, 30);
    CHECK(state_of(&r, "n") > n);
    settle_down(&r);
    CHECK(take_away(in_home("saves/save.qgs")));
    const int last = state_of(&r, "n");
    CHECK(ship_card(r.s, true, r.in.now_ns));
    robot_frames(&r, 70);
    CHECK(!ship_card(r.s, true, r.in.now_ns));
    for (int i = 0; i < 20000 && !r.left; i++) { robot_frame(&r); plat_sleep_ns(500000); }
    CHECK(r.left && ship_kept(r.s));
    ship_close(r.s);
    CHECK(strstr(file("log.txt"), "the graphics card is lost") && strstr(file("log.txt"), "answers again"));
    r = begin("desk");
    CHECK(state_of(&r, "n") >= last && state_of(&r, "n") < last + 5);
    CHECK(plat_make_folder(in_home("saves/save.qgs.tmp")));                                  // the disk is full as well: it ends all the same, for nobody could answer a question
    robot_key(&r, PKEY_ESCAPE, K_ESCAPE);
    robot_frames(&r, 30);
    ship_card(r.s, true, r.in.now_ns);
    robot_frames(&r, 70);
    CHECK(!ship_card(r.s, true, r.in.now_ns));
    for (int i = 0; i < 2000 && !r.left; i++) { robot_frame(&r); plat_sleep_ns(500000); }
    CHECK(r.left && !ship_kept(r.s) && ship_paused(r.s) == false);
    ship_close(r.s);
    plat_delete(in_home("saves/save.qgs.tmp"));
}

TEST(ship_stops_when_the_gamepad_goes) {
    make_games("pad");
    for (int own = 0; own < 2; own++) {
        char text[2048];
        forget();
        snprintf(text, sizeof text, "%.*s %s return g", (int)(sizeof ROOM - 1 - 8), ROOM, own ? "g.own_pause = true" : "");
        put("room/main.lua", text);
        ShipRobot r = begin("room");
        robot_frames(&r, 5);
        r.in.in.pad_gone = true;
        robot_frame(&r);
        r.in.in.pad_gone = false;
        robot_frames(&r, 2);
        CHECK(ship_paused(r.s) && there("Continue") && ship_pause(r.s)->note && strstr(ship_pause(r.s)->note, "gamepad"));
        robot_key(&r, PKEY_ENTER, 40);
        CHECK(!ship_paused(r.s) && !ship_pause(r.s)->note);
        leave(&r);
    }
}
