// A player who never saw a line of the game: pauses, turns the music down, gives a key away, quits, comes back, and meets mistakes.
#include "base/test.h"
#include "ship/robot.h"
#include "desk/desk.h"
#include <stdio.h>
#include <stdlib.h>

static char home[200];                                     // of one test, with a slash at its end: several of them run side by side
enum { K_E = 8, K_K = 14, K_ESCAPE = 41, K_SPACE = 44, K_UP = 82 };        // where these keys are

static const char DESK[] = "local g = { docs = {} } function g.new_state() return { n = 0, clicks = 0 } end function g.on_start(state) end "
                           "function g.on_tick(state, input) state.n = state.n + 1 if input.pressed then state.clicks = state.clicks + 1 end end function g.on_draw(state) qge.draw_text('ticks', 10, 10) end return g";
static const char ROOM[] = "local g = { kinds = { hero = { on_tick = function(me, state, input) if input:pressed('dash') then state.dashes = state.dashes + 1 end if input:pressed(\"use\") then state.uses = state.uses + 1 end "
                           "if input:pressed('attack') then state.hits = state.hits + 1 end if input:pressed('menu') then state.menus = state.menus + 1 end end } }, scene = 'hall' } "
                           "function g.new_state() return { dashes = 0, uses = 0, hits = 0, menus = 0 } end return g";
static const char SCENE[] = "qge scene 1\n[scene]\n[thing]\nname = Zoe\nkind = hero\nat = 0 0 0\n";

static void put(const char *name, const char *text) {
    char path[300];
    snprintf(path, sizeof path, "%s%s", home, name);
    CHECK(plat_write_file(path, text, strlen(text)));
}
static void forget(void) {                                 // nobody played before
    static const char *const FILES[] = {"save.qgs", "save.qgs.damaged", "settings.txt", "log.txt", "front"};
    for (size_t i = 0; i < sizeof FILES / sizeof *FILES; i++) {
        char path[300];
        snprintf(path, sizeof path, "%ssaves/%s", home, FILES[i]);
        remove(path);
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
static const char *in_home(const char *name) {             // two at a time
    static char path[2][300];
    static int turn;
    turn = !turn;
    snprintf(path[turn], sizeof path[0], "%s%s", home, name);
    return path[turn];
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
    for (int i = 0; i < 2000 && !r->left; i++) { robot_frame(r); plat_sleep_ns(500000); }
    CHECK(r->left);
    ship_close(r->s);
    for (int c = 0; c < CONTROL_COUNT; c++) plat_bind((PlatControl)c, plat_usual_binding((PlatControl)c));          // of the program, and other tests go on in it
    audio_levels(1, 1);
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
    CHECK(ship_paused(r.s) && there("Continue") && there("Sound") && there("Quit") && !there("Controls") && !there("Screen shake"));       // no room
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
    leave(&r);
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
    for (int c = 0; c < CONTROL_COUNT; c++) CHECK(plat_binding((PlatControl)c).keys[0] != 0);
    leave(&r);
    r = begin("room");
    robot_frame(&r);
    CHECK(plat_binding(CONTROL_DASH).keys[0] == K_E && plat_binding(CONTROL_USE).keys[0] == K_K);
    CHECK(robot_click(&r, "Controls", 0.1f) && robot_click(&r, "Reset all", 0.1f));
    CHECK(plat_binding(CONTROL_DASH).keys[0] == K_SPACE);
    leave(&r);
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
    for (int i = 0; i < 2000 && !r.left; i++) { robot_frame(&r); plat_sleep_ns(500000); }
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

    robot_frames(&r, 3700);                                // it is kept once in a minute, also when the power goes off
    for (int i = 0; i < 100; i++) { robot_frame(&r); plat_sleep_ns(500000); }
    CHECK(file("save.qgs"));
    leave(&r);

    char path[300];                                        // half of it is gone
    snprintf(path, sizeof path, "%ssaves/save.qgs", home);
    CHECK(plat_write_file(path, "QGES nonsense", 13));
    r = begin("desk");
    CHECK(!ship_paused(r.s));
    robot_frames(&r, 10);
    CHECK(state_of(&r, "n") < 15);
    CHECK(file("save.qgs.damaged") && strcmp(file("save.qgs.damaged"), "QGES nonsense") == 0);
    leave(&r);
    CHECK(strstr(file("log.txt"), "The Desk 2\n") && strstr(file("log.txt"), "damaged"));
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

TEST(ship_reads_any_settings) {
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
