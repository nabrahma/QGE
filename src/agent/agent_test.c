// The commands are called as main calls them, and what they print is compared. The folder of each test is @ in these texts.
#include "agent/inner.h"
#include "base/test.h"
#include <stdarg.h>

static char home[512], printed[256 * 1024];

// Everything that a test or a command puts there, folder by folder. plat_remove would fill the recycle bin of whoever runs the
// tests, and takes 0.6 s each time.
static bool clean(void) {
    static const char *const FOLDERS[] = {"/game/.qge/replays", "/game/.qge", "/game/tests", "/game", "/full", "/nothing yet", "/new", "/.qge/replays", "/.qge/shots", "/.qge/cooked/images", "/.qge/cooked", "/.qge", "/tests", "/scenes", "/documents", "/things", ""};
    static char names[16 * 1024];
    for (size_t i = 0; i < sizeof FOLDERS / sizeof *FOLDERS; i++) {
        const Path folder = path_join(home, FOLDERS[i], "");
        if (!plat_is_folder(folder.text) || plat_list_folder(folder.text, names, sizeof names) < 0) continue;             // also what begins with a dot
        for (char *at = names, *stop; (stop = strchr(at, '\n')) != NULL; at = stop + 1) {
            *stop = 0;
            if (stop[-1] != '/') plat_delete(path_join(folder.text, "/", at).text);
        }
        plat_delete(folder.text);
    }
    return !plat_is_folder(home);
}
static bool begin(const char *name) {                      // an empty folder of this test
    snprintf(home, sizeof home, "%s/agent_test/%s", QGE_BUILD, name);
    clean();
    CHECK(plat_make_folder(home));
    return true;
}
static void end(void) { CHECK(clean()); }

static void write_file(const char *name, const char *text) {
    Path p = path_join(home, "/", name), folder = p;
    *strrchr(folder.text, '/') = 0;
    CHECK(plat_make_folder(folder.text) && plat_write_file(p.text, text, strlen(text)));
}

// As `qge cook` would write it: so many pictures of 2 by 2 texels in a row. There is no assets/, so nobody cooks it again.
static void write_image(const char *name, uint32_t columns) {
    struct { BlobHeader head; ImageBlob image; uint8_t pad[BLOB_ALIGN - (sizeof(BlobHeader) + sizeof(ImageBlob)) % BLOB_ALIGN]; uint8_t texels[64]; } b = {.image = {2 * columns, 2, columns, 1, 0}};
    char path[ASSET_NAME + 32];
    memset(b.texels, 200, sizeof b.texels);
    b.head = (BlobHeader){.magic = BLOB_MAGIC, .type = BLOB_IMAGE, .version = BLOB_VERSION, .total_size = (uint32_t)(offsetof(__typeof__(b), texels) + 16 * columns), .cpu_size = sizeof(ImageBlob),
                          .gpu_offset = (uint32_t)offsetof(__typeof__(b), texels), .gpu_size = 16 * columns};
    b.head.content_hash = hash_bytes(HASH_START, (const uint8_t *)&b + sizeof b.head, b.head.total_size - sizeof b.head);
    snprintf(path, sizeof path, "/.qge/cooked/images/%s.blob", name);
    CHECK(plat_make_folder(path_join(home, "/.qge/cooked/images", "").text) && plat_write_file(path_join(home, path, "").text, &b, b.head.total_size));
}

// "check @/game --all": runs it and keeps what it printed, with @ for the folder again.
static int qge(const char *words) {
    static char line[4096], raw[256 * 1024];
    char *argv[32] = {"qge"};
    int argc = 1;
    size_t used = 0;
    for (const char *w = words; *w && used + strlen(home) + 2 < sizeof line; w++) {
        if (used == 0 || line[used - 1] == 0) argv[argc++] = line + used;
        if (*w == '@') used += (size_t)snprintf(line + used, sizeof line - used, "%s", home);
        else line[used++] = *w == ' ' ? 0 : *w;
    }
    line[used] = 0;
    agent_capture(raw, sizeof raw);
    int code = agent_main(argc, argv);
    agent_capture(NULL, 0);
    size_t n = 0;
    for (const char *at = raw; *at;) {
        bool here = strncmp(at, home, strlen(home)) == 0;
        printed[n++] = here ? '@' : *at;
        at += here ? strlen(home) : 1;
    }
    printed[n] = 0;
    return code;
}
static bool says(const char *text) {
    if (strstr(printed, text)) return true;
    printf("not printed: %s\nbut:\n%s", text, printed);
    return false;
}
static bool says_only(const char *text) {
    if (strcmp(printed, text) == 0) return true;
    printf("expected:\n%sbut:\n%s", text, printed);
    return false;
}

static unsigned long long printed_hash(void) {
    const char *at = strstr(printed, "hash ");
    return at ? strtoull(at + 5, NULL, 16) : 0;
}

// A game that is as small as possible, with something to remember, to write and to stamp.
static const char GAME[] =
    "local game = { stamps = { connect = {}, refuse = {} }, docs = { card = { w = 400, h = 300, items = { { field = \"name\", x = 20, y = 20, size = 30 }, { text = \"SIGN HERE\", x = 20, y = 200, size = 30 }, { region = \"line\", value = 7, x = 0, y = 150, w = 400, h = 150 } } } } }\n"
    "function game.new_state() return { ticks = 0, clicks = 0, name = \"Ada\", deep = { list = { 3, 1, 2 }, [\"my key\"] = true } } end\n"
    "function game.on_start(state) state.card = qge.add_paper(\"card\", 500, 500) qge.set_text(state.card, \"name\", \"Ada Finch\") end\n"
    "function game.on_tick(state, input)\n"
    "  state.ticks = state.ticks + 1\n"
    "  if input.pressed then state.clicks = state.clicks + 1 state.x = input.x state.deep.list[4] = qge.random(1000) end\n"
    "end\n"
    "function game.on_stamp(state, stamp) state.signed = stamp.value end\n"
    "function game.on_draw(state) qge.draw_text(\"clicks \" .. state.clicks, 1200, 200, 40) end\n"
    "return game\n";

// ---- printing ----
static void ok_after_a_mistake(void) {
    print_start(false);
    mistake("something is wrong");
    end_ok("nothing happened");
}
TEST(agent_never_says_ok_after_a_mistake) {
    static char somewhere[8192];
    agent_capture(somewhere, sizeof somewhere);
    CHECK(test_asserts(ok_after_a_mistake));
    agent_capture(NULL, 0);
}

TEST(agent_measures_how_far_words_are_apart) {
    static const struct { const char *a, *b; uint32_t distance; } PAIRS[] = {
        {"", "", 0}, {"turn", "turn", 0}, {"turn", "", 4}, {"tunr", "turn", 1}, {"trun", "turn", 1}, {"camera_tunr", "camera_turn", 1}, {"radus", "radius", 1},
        {"solidd", "solid", 1}, {"kitten", "sitting", 3}, {"abc", "cba", 2}, {"abcd", "badc", 2}, {"x", "yz", 2},
    };
    for (size_t i = 0; i < sizeof PAIRS / sizeof *PAIRS; i++) {
        CHECK_EQ(word_distance(PAIRS[i].a, strlen(PAIRS[i].a), PAIRS[i].b, strlen(PAIRS[i].b)), PAIRS[i].distance);
        CHECK_EQ(word_distance(PAIRS[i].b, strlen(PAIRS[i].b), PAIRS[i].a, strlen(PAIRS[i].a)), PAIRS[i].distance);
    }
}

TEST(agent_prints_little) {
    if (!begin("little")) return;
    write_file("main.lua",
               "local game = { docs = {} }\nfunction game.new_state() local many = {} for i = 1, 200 do many[i] = i end return { many = many } end\n"
               "function game.on_start(state) end\nfunction game.on_tick(state) for i = 1, 3 do qge.log(\"line\\nline\") end end\nfunction game.on_draw() end\nreturn game\n");
    CHECK_EQ(qge("state @ --at 1"), 0);
    uint32_t lines = 0;
    for (const char *c = printed; *c; c++) lines += *c == '\n';
    CHECK_EQ(lines, 42);                                   // 40, what is missing, and OK
    CHECK(says("state.many[40] = 40\n... 160 more, use --all\nOK tick 1, 200 values\n"));
    CHECK_EQ(qge("state @ --at 1 --all"), 0);
    CHECK(says("state.many[200] = 200\n"));
    CHECK_EQ(qge("play @ --ticks 100"), 0);
    lines = 0;
    for (const char *c = printed; *c; c++) lines += *c == '\n';
    CHECK_EQ(lines, 42);
    end();
}

TEST(agent_knows_a_wrong_command) {
    if (!begin("wrong")) return;
    static const struct { const char *words, *text; } CASES[] = {
        {"chek @", "ERROR there is no command chek. Did you mean check? `qge help` lists them\nFAIL nothing was done, because the command is not right\n"},
        {"check @/nowhere", "ERROR @/nowhere: there is no such folder. `qge new @/nowhere` makes a game there\nFAIL nothing was done, because the command is not right\n"},
        {"check @", "ERROR @: this folder has no main.lua, so it is not a game\nFAIL nothing was done, because the command is not right\n"},
        {"shot @ --ticks 5", "ERROR qge shot has no option --ticks. It has --input, --bot, --seed, --times, --set, --at, --sheet, --crop, --size, --cpu, --out, --language, --all\nFAIL nothing was done, because the command is not right\n"},
        {"shot @ --at", "ERROR --at needs something after it. See qge help shot\nFAIL nothing was done, because the command is not right\n"},
        {"shot @ --at 1.5", "ERROR --at takes a tick from 0 to 1000000, not 1.5\nFAIL nothing was done, because the command is not right\n"},
        {"shot @ --sheet 5:5", "ERROR --sheet takes from:to:step in ticks, such as 0:600:50, not 5:5\nFAIL nothing was done, because the command is not right\n"},
        {"shot @ --crop 1900,0,100,100", "ERROR --crop takes x,y,width,height inside of 1920 x 1080, at least 16 wide and high, not 1900,0,100,100\nFAIL nothing was done, because the command is not right\n"},
        {"shot @ --size 4000x4000", "ERROR --size takes width x height in pixels, such as 960x540, not 4000x4000\nFAIL nothing was done, because the command is not right\n"},
        {"play @ one two", "ERROR qge play does not know what to do with two\nFAIL nothing was done, because the command is not right\n"},
        {"new", "ERROR qge new needs a name for the folder, such as `qge new my-game`\nFAIL nothing was done, because the command is not right\n"},
        {"new @/x --template hades", "ERROR there is no template hades. There is desk, empty, pixel, room, side\nFAIL nothing was done, because the command is not right\n"},
        {"help nothing", "ERROR there is no help about nothing. `qge help` lists the commands\nFAIL nothing was done, because the command is not right\n"},
        {"export @", "ERROR @: this folder has no main.lua, so it is not a game\nFAIL nothing was done, because the command is not right\n"},
    };
    for (size_t i = 0; i < sizeof CASES / sizeof *CASES; i++) {
        CHECK_EQ(qge(CASES[i].words), 2);
        CHECK(says_only(CASES[i].text));
    }
    static const char *const PAGES[] = {"new", "check", "play", "shot", "state", "api", "scene", "document", "export", "run", "edit", "art", "look", "style", "blender"};
    for (size_t i = 0; i < sizeof PAGES / sizeof *PAGES; i++) {
        char words[32];
        snprintf(words, sizeof words, "help %s", PAGES[i]);
        CHECK_EQ(qge(words), 0);
        CHECK(!strstr(printed, "more, use --all"));        // help that is cut off is no help
    }
    CHECK_EQ(qge("help licences --all"), 0);
    CHECK(says("== Lua ==\n") && says("== Noto Sans ==\n") && says("SIL OPEN FONT LICENSE"));
    end();
}

// ---- input scripts ----
static const char *read_line(const char *text, InputLine *out) {                       // NULL: it is right
    static char why[WHY_BYTES];
    InputReader r = {.at = text, .end = text + strlen(text)};
    why[0] = 0;
    CHECK(input_next(&r, out, why));
    return out->act == ACT_NONE ? why : NULL;
}

TEST(agent_reads_what_a_player_does) {
    InputLine l;
    CHECK(!read_line("30 click 960 540", &l) && l.tick == 30 && l.line == 1 && l.act == ACT_CLICK && l.button == BUTTON_LEFT && l.x == 960 && l.y == 540);
    CHECK(!read_line("\n  # nothing\n -- nothing\r\n7\tclick 0,1079 right -- ink\r\n", &l) && l.tick == 7 && l.line == 4 && l.button == BUTTON_RIGHT && l.y == 1079);
    CHECK(!read_line("1 drag 1 2 3 4", &l) && l.act == ACT_DRAG && l.to_x == 3 && l.to_y == 4 && l.amount == 20 && input_last_tick(&l) == 22);
    CHECK(!read_line("1 drag 1 2 3 4 60", &l) && l.amount == 60);
    CHECK(!read_line("1 key 2", &l) && l.act == ACT_KEY && l.how == HOW_TAP && l.key == KEY_REFUSE && input_last_tick(&l) == 2);
    CHECK(!read_line("1 key space down", &l) && l.how == HOW_DOWN && l.key == KEY_LENS);
    CHECK(!read_line("1 button right up", &l) && l.act == ACT_BUTTON && l.how == HOW_UP && l.button == BUTTON_RIGHT);
    CHECK(!read_line("1 wheel -3", &l) && l.act == ACT_WHEEL && l.amount == -3);
    CHECK(!read_line("34 up dash", &l) && l.act == ACT_KEY && l.how == HOW_UP && l.key == KEY_LENS && l.room && input_last_tick(&l) == 34);
    CHECK(!read_line("34 press attack", &l) && l.how == HOW_TAP && l.key == KEY_ATTACK && input_last_tick(&l) == 35);
    CHECK(!read_line("10 move -.5 1", &l) && l.act == ACT_MOVE && l.room && l.ground[0] == -0.5f && l.ground[1] == 1);
    CHECK(!read_line("10 aim 3 -2.5e-01", &l) && l.act == ACT_AIM && l.ground[0] == 3 && l.ground[1] == -0.25f);
    CHECK(!read_line("0 expect drawn \"# is -- no remark\"", &l) && l.expect.kind == EXPECT_DRAWN && l.expect.value_bytes == 19);
    CHECK(!read_line("0 expect state[\"a = b\"].c>=-1.5", &l) && l.expect.op == OP_MORE_EQUAL && l.expect.path_bytes == 16 && l.expect.value_bytes == 4);
    CHECK(!read_line("1000000 end", &l) && l.act == ACT_END);

    static const struct { const char *text, *why; } WRONG[] = {
        {"click 1 2", "a line starts with its tick, from 0 to 1000000, such as `30 click 960 540`, not with \"click\""},
        {"1000001 end", "a line starts with its tick, from 0 to 1000000, such as `30 click 960 540`, not with \"1000001\""},
        {"5", "\"\" is unknown. There is mouse, click, drag, button, wheel, key, move, aim, press, down, up, expect, set and end"},
        {"5 clik 1 2", "\"clik\" is unknown. Did you mean click?"},
        {"5 click 1920 2", "x must be a whole number from 0 to 1919, not 1920"},
        {"5 click 5", "y is missing"},
        {"5 click 5 5 5", "click takes x, y and left or right, not \"5\""},
        {"5 mouse 5 5 5", "\"5\" is too much for mouse"},
        {"5 key w", "there is no key \"w\". There are 1 to 9 (the stamps) and space (the lens)"},
        {"5 key 1 press", "write down or up, or nothing for one tick, not \"press\""},
        {"5 drag 1 1 2 2 0", "the number of ticks must be a whole number from 1 to 3600, not 0"},
        {"0 click 5 5", "tick 0 is the start, before anybody can do something. The first tick is 1"},
        {"5 key dash", "dash is an action: write `press dash`, `down dash` or `up dash`"},
        {"5 press w", "there is no action \"w\". There is attack, special, jump, dash, use, first, second and menu. To walk: `move 1 0`"},
        {"5 down dash 3", "\"3\" is too much for down"},
        {"5 move 1", "y is missing: write `move 1 0`, first x and then y on the ground of the room, or z in a room seen from the side"},
        {"5 move 1.5 0", "x must be a number from -1 to 1, not 1.5"},
        {"5 aim 3 1e9", "y must be a number from -1000 to 1000, not 1e9"},
        {"5 aim 3 nan", "y must be a number from -1000 to 1000, not nan"},
        {"5 aim 3 1e", "y must be a number from -1000 to 1000, not 1e"},
        {"5 expect", "write `expect state.score >= 3`, `expect count state.cards == 5` or `expect drawn \"GAME OVER\"`"},
        {"5 expect score == 3", "a value is state.something, desk.something or room.something, not score. `qge state` lists them"},
        {"5 expect state.score is 3", "after state.score comes ==, ~=, <, <=, >, >= or has. write `expect state.score >= 3`, `expect count state.cards == 5` or `expect drawn \"GAME OVER\"`"},
        {"5 expect state.name == Ada", "compare with a number, a text in quotes, true, false or nil, not with \"Ada\""},
        {"5 expect state.over > true", "true can only be compared with == and ~="},
        {"5 expect count state.list == \"5\"", "count needs a whole number at the end"},
        {"5 expect drawn END", "drawn needs a text in quotes after it, such as \"GAME OVER\""},
    };
    for (size_t i = 0; i < sizeof WRONG / sizeof *WRONG; i++) {
        const char *why = read_line(WRONG[i].text, &l);
        CHECK(why && strcmp(why, WRONG[i].why) == 0);
        if (!why || strcmp(why, WRONG[i].why) != 0) printf("  %s\n  %s\n", WRONG[i].text, why ? why : "is accepted");
    }
    char why[WHY_BYTES];
    InputReader r = {.at = "9 end\n8 end", .end = r.at + 11};
    CHECK(input_next(&r, &l, why) && l.act == ACT_END && input_next(&r, &l, why) && l.act == ACT_NONE && l.line == 2);
    CHECK(strcmp(why, "tick 8 comes after tick 9: the lines must be in the order of time") == 0);
    CHECK(!input_next(&r, &l, why));
}

static Hand hand;
static InputFrame frame;
static bool hand_line(const char *text) {                  // all ticks up to this one, and then this one
    char why[WHY_BYTES];
    InputLine l;
    if (read_line(text, &l)) return false;
    while (frame.tick + 2 < l.tick) frame = hand_frame(&hand, NULL, frame.tick + 2);
    if (!hand_do(&hand, &l, l.tick, why)) return false;
    frame = hand_frame(&hand, NULL, l.tick);
    return true;
}
TEST(agent_hand_does_one_thing_at_a_time) {
    hand_start(&hand);
    frame = hand_frame(&hand, NULL, 1);
    CHECK(frame.tick == 0 && frame.cursor_x == 960 * 16 && frame.cursor_y == 540 * 16 && frame.buttons == 0 && frame.keys == 0);
    CHECK(hand_line("5 click 100 200 right") && frame.tick == 4 && frame.cursor_x == 1600 && frame.cursor_y == 3200 && frame.buttons == BUTTON_RIGHT);
    CHECK(!hand_line("6 click 1 1 right"));                // it comes up in this tick
    frame = hand_frame(&hand, NULL, 6);
    CHECK_EQ(frame.buttons, 0);
    CHECK_EQ(frame.cursor_x, 1600);                        // the mouse stays
    CHECK(hand_line("10 drag 100 100 200 300 10") && frame.buttons == BUTTON_LEFT && frame.cursor_x == 1600);
    CHECK(!hand_line("15 mouse 5 5") && !hand_line("15 click 5 5") && !hand_line("16 button left up"));
    CHECK(hand_line("17 key 1") && frame.keys == KEY_CONNECT && frame.buttons == BUTTON_LEFT);     // the other hand
    CHECK(hand_line("20 wheel 2") && frame.cursor_x == 200 * 16 && frame.cursor_y == 300 * 16 && frame.buttons == input_buttons(BUTTON_LEFT, 2));
    frame = hand_frame(&hand, NULL, 21);
    CHECK(frame.buttons == 0 && frame.keys == 0 && frame.cursor_x == 200 * 16);
    CHECK(hand_line("22 button left down") && hand_line("30 mouse 7 8") && frame.buttons == BUTTON_LEFT && frame.cursor_x == 112);
    CHECK(!hand_line("31 button left down") && !hand_line("31 click 5 5") && hand_line("33 button left up") && frame.buttons == 0);
    CHECK(!hand_line("34 button left up") && hand_line("35 key space down") && !hand_line("36 key space") && hand_line("37 key space up") && frame.keys == 0);
}

TEST(agent_hand_moves_a_stick) {
    static World world;
    world_init(&world);
    hand_start(&hand);
    frame = hand_frame(&hand, &world, 1);
    CHECK(frame.move_x == 0 && frame.move_y == 0 && frame.cursor_x == 960 * 16 && frame.cursor_y == 540 * 16);
    hand.way[0] = 1, hand.way[1] = -1;                     // longer than a stick can say
    world.scene.camera_turn = 45;
    frame = hand_frame(&hand, &world, 1);
    CHECK(frame.move_x == 0 && frame.move_y == 127 && frame.aim_x == 0 && frame.keys == 0);
    hand.aims = true;                                      // the ground right in the middle of the picture
    frame = hand_frame(&hand, &world, 1);
    CHECK(frame.cursor_x == 960 * 16 && frame.cursor_y == 540 * 16);
}

// ---- playing ----
TEST(agent_expects) {
    if (!begin("expects")) return;
    write_file("main.lua", GAME);
    write_file("tests/right.play",
               "0 expect state.ticks == 0\n0 expect state.name == \"Ada\"\n0 expect drawn \"clicks 0\"\n0 expect state.x == nil\n"
               "1 expect state.ticks = 1\n1 expect state.ticks <= 1\n1 expect state.ticks >= 1\n1 expect state.deep[\"my key\"] == true\n1 expect state.deep[\"list\"][1] >= 3\n"
               "2 expect count state.deep.list == 3\n2 expect state.name has \"d\"\n2 expect state.name ~= \"Tom\"\n2 expect state.name < \"B\"\n"
               "3 expect drawn \"SIGN\"\n3 expect drawn \"Ada Finch\"\n3 expect not drawn \"clicks 1\"\n3 expect desk.papers[1].x == 500\n3 expect desk.tool == \"connect\"\n"
               "4 click 500 600 right\n5 expect state.signed == 7\n5 expect desk.papers[1].stamps[1].art == \"connect\"\n6 click 960 10\n7 expect state.x > 959.5\n");
    CHECK_EQ(qge("play @"), 0);
    CHECK(says("passed @/tests/right.play: 7 ticks, 21 expectations, hash "));
    CHECK(says("OK 1 test\n"));

    write_file("tests/wrong.play",
               "1 expect state.ticks == 2\n1 expect state.tick == 1\n1 expect state.name == 3\n1 expect state.name ~= \"Ada\"\n1 expect count state.name == 3\n1 expect state.deep == 3\n"
               "1 expect state.name == nil\n1 expect state.nothing ~= nil\n1 expect state.ticks < 1\n1 expect state.ticks > 1\n1 expect not drawn \"SIGN\"\n1 expect drawn \"SING\"\n");
    CHECK_EQ(qge("play @ --input wrong.play --all"), 1);
    CHECK(says("ERROR @/tests/wrong.play:1: tick 1: expect state.ticks == 2: it is 1\n"
               "ERROR @/tests/wrong.play:2: tick 1: expect state.tick == 1: state.tick does not exist in this tick. Did you mean state.ticks?\n"
               "ERROR @/tests/wrong.play:3: tick 1: expect state.name == 3: it is \"Ada\"\n"
               "ERROR @/tests/wrong.play:4: tick 1: expect state.name ~= \"Ada\": it is \"Ada\"\n"
               "ERROR @/tests/wrong.play:5: tick 1: expect count state.name == 3: it is no table, it is \"Ada\"\n"
               "ERROR @/tests/wrong.play:6: tick 1: expect state.deep == 3: it is a table: use count, or one of its entries\n"
               "ERROR @/tests/wrong.play:7: tick 1: expect state.name == nil: it is \"Ada\"\n"
               "ERROR @/tests/wrong.play:8: tick 1: expect state.nothing ~= nil: it does not exist\n"
               "ERROR @/tests/wrong.play:9: tick 1: expect state.ticks < 1: it is 1\nERROR @/tests/wrong.play:10: tick 1: expect state.ticks > 1: it is 1\n"
               "ERROR @/tests/wrong.play:11: tick 1: expect not drawn \"SIGN\": it is on the screen\nERROR @/tests/wrong.play:12: tick 1: expect drawn \"SING\": it is not on the screen\n"
               "FAIL @/tests/wrong.play: 12 of 12 expectations were wrong, replay @/.qge/replays/wrong.play.replay\n"));
    CHECK_EQ(qge("play @"), 1);
    CHECK(says("passed @/tests/right.play: 7 ticks, 21"));  // the first is not harmed by the second
    CHECK(says("FAIL 1 of 2 tests did not pass\n"));

    write_file("tests/wrong.play", "5 click 1 1\n6 click 2 2\n8 klick 1 1\n");
    CHECK_EQ(qge("play @ --input tests/wrong.play"), 1);
    CHECK(says_only("ERROR @/tests/wrong.play:3: \"klick\" is unknown. Did you mean click?\nFAIL @/tests/wrong.play: nothing was played\n"));
    write_file("tests/wrong.play", "5 click 1 1\n6 click 2 2\n");
    CHECK_EQ(qge("play @ --input tests/wrong.play"), 1);
    CHECK(says_only("ERROR @/tests/wrong.play:2: click 2 2: the left button is still down from the tick before. Leave one tick between\nFAIL @/tests/wrong.play: nothing was played\n"));
    CHECK_EQ(qge("play @ --input nowhere.play"), 1);
    CHECK(says_only("ERROR nowhere.play: there is no such file, neither here nor in @\nFAIL nowhere.play: nothing was played\n"));
    write_file("tests/wrong.play", "# nothing\n");
    CHECK_EQ(qge("play @ --input wrong.play"), 1);
    CHECK(says("ERROR @/tests/wrong.play: there is nothing in this script\n"));
    end();
}

TEST(agent_records_and_plays_again) {
    if (!begin("records")) return;
    write_file("main.lua", GAME);
    write_file("tests/a.play", "10 click 5 5\n20 drag 500 450 900 700 30\n61 key 2\n62 click 900 800 right\n130 end\n");
    CHECK_EQ(qge("play @ --input a.play"), 0);
    unsigned long long hash = printed_hash();
    CHECK(hash != 0);
    CHECK_EQ(qge("play @ --input a.play --seed 1"), 0);
    CHECK(printed_hash() == hash);
    CHECK_EQ(qge("play @ --input a.play --seed 2"), 0);
    CHECK(printed_hash() != hash);
    CHECK_EQ(qge("play @ --input a.play --out @/kept.replay"), 0);
    CHECK_EQ(qge("play @ --input kept.replay"), 0);        // a recording gives the same end
    CHECK(says("OK @/kept.replay: 130 ticks, 0 expectations, hash "));
    CHECK(printed_hash() == hash);
    test_digest("agent_recorded_game", hash);
    CHECK_EQ(qge("state @ --input kept.replay --at 63 --path state.signed"), 0);
    CHECK(says_only("played by @/kept.replay\nstate.signed = 7\nOK tick 63, 1 value\n"));
    CHECK_EQ(qge("state @ --input kept.replay --path state.ticks"), 0);
    CHECK(says_only("played by @/kept.replay\nstate.ticks = 130\nOK tick 130, 1 value\n"));
    CHECK_EQ(qge("state @ --input kept.replay --at 131"), 1);
    CHECK(says("ERROR @/kept.replay is over after tick 130, and tick 131 was asked for\n"));
    CHECK_EQ(qge("state @ --input a.play --at 131"), 2);
    CHECK(says("ERROR @/tests/a.play is over after tick 130, and tick 131 was asked for. The line `131 end` makes it longer\n"));

    char other[sizeof GAME];                               // the rules change, and the recording does not fit any more
    memcpy(other, GAME, sizeof GAME);
    *strstr(other, "+ 1\n") = '-';
    write_file("main.lua", other);
    CHECK_EQ(qge("play @ --input kept.replay"), 1);
    CHECK(says("Was it recorded with other scripts than those of today?\n"));
    end();
}

// A long game: a minute of it is drawn, saved and loaded, with --all every tick. What a test expects is looked at in any case.
TEST(agent_plays_long_games) {
    if (!begin("long")) return;
    char game[sizeof GAME + 256] = "local lost = 0\n";
    strcat(game, GAME);
    char *rest = strstr(game, "  if input.pressed");
    memmove(rest + strlen("  lost = lost + 1 if lost > 3700 then state.seen = lost end\n"), rest, strlen(rest) + 1);
    memcpy(rest, "  lost = lost + 1 if lost > 3700 then state.seen = lost end\n", strlen("  lost = lost + 1 if lost > 3700 then state.seen = lost end\n"));
    write_file("main.lua", GAME);
    write_file("tests/long.play", "3650 click 5 5\n3651 expect drawn \"clicks 1\"\n3700 end\n");
    CHECK_EQ(qge("play @"), 0);
    CHECK(says("3700 ticks, 1 expectation, hash ") && says(", drawing, saving and loading tried with the first 3600, --all tries every one, replay "));
    const unsigned long long hash = printed_hash();
    CHECK_EQ(qge("play @ --all"), 0);
    CHECK(printed_hash() == hash && !strstr(printed, "tried with"));
    write_file("tests/long.play", "3600 end\n");
    CHECK_EQ(qge("play @"), 0);
    CHECK(!strstr(printed, "tried with"));

    write_file("main.lua", game);                          // what is lost only shows after a minute
    write_file("tests/long.play", "3800 end\n");
    CHECK_EQ(qge("play @"), 0);
    CHECK_EQ(qge("play @ --all"), 1);
    CHECK(says("script state differs at tick 3701 "));
    write_file("main.lua", GAME);
    char wrong[sizeof GAME + 64];
    snprintf(wrong, sizeof wrong, "%.*s if state.ticks > 3650 then error(\"late\") end%s", (int)(strstr(GAME, "game.on_draw(state)") + 19 - GAME), GAME, strstr(GAME, "game.on_draw(state)") + 19);
    write_file("main.lua", wrong);                         // and what on_draw does wrong shows within a second
    CHECK_EQ(qge("play @"), 1);
    CHECK(says("late") && says("the game stopped in tick 3660"));
    end();
}

// --set and `0 set`: a value in state before the first tick.
TEST(agent_sets_values) {
    if (!begin("set")) return;
    char game[sizeof GAME + 256];
    const char *start = strstr(GAME, "function game.on_start(state)") + strlen("function game.on_start(state)");
    snprintf(game, sizeof game, "%.*s state.early = state.name .. state.ticks%s", (int)(start - GAME), GAME, start);
    write_file("main.lua", game);                          // on_start finds them already
    CHECK_EQ(qge("state @ --at 5 --set ticks=100 --set name=Bo --set deep.list[2]=-7.5 --set state.deep[\"my_key\"]=1"), 1);
    CHECK(says("ERROR set state.deep[\"my_key\"]: new_state() made no 'my_key'. Did you mean 'my key'? There is list, my key\n"));
    CHECK_EQ(qge("state @ --at 5 --set ticks=100 --set name=Bo --set deep.list[2]=-7.5 --path state"), 0);
    CHECK(says("state.ticks = 105\n") && says("state.name = \"Bo\"\n") && says("state.early = \"Bo100\"\n") && says("state.deep.list[2] = -7.5\n") && says("state.deep.list[1] = 3\n"));

    write_file("tests/a.play", "# from a year later\n0 set state.ticks = 1000000\n0 set state.name = \"Eve # 1\"\n0 set state.deep[\"my key\"] = false\n0 set state[\"clicks\"] = 7\n0 expect state.ticks == 1000000\n"
                               "10 click 5 5\n20 expect state.ticks == 1000020\n20 expect state.name == \"Eve # 1\"\n20 expect state.deep[\"my key\"] == false\n20 expect state.clicks == 8\n");
    write_file("tests/b.play", "20 expect state.ticks == 20\n");                     // the next test begins as ever
    CHECK_EQ(qge("play @"), 0);
    CHECK_EQ(qge("play @ --input a.play"), 0);
    const unsigned long long hash = printed_hash();
    CHECK_EQ(qge("play @ --input .qge/replays/a.play.replay"), 0);                   // the recording knows it
    CHECK(printed_hash() == hash && says("OK @/.qge/replays/a.play.replay: 20 ticks, "));
    CHECK_EQ(qge("play @ --input .qge/replays/a.play.replay --set ticks=1"), 1);
    CHECK(says("a recording knows what was set when it was made"));
    CHECK_EQ(qge("play @ --input a.play --set ticks=0"), 1);                         // the command has the last word
    CHECK(says("a.play:6: tick 0: expect state.ticks == 1000000: it is 0\n"));
    CHECK_EQ(qge("play @ --ticks 5 --set clicks=5"), 0);

    static const char *const WRONG[][2] = {
        {"tiks=5", "ERROR set tiks: new_state() made no 'tiks'. Did you mean 'ticks'? There is clicks, deep, name, ticks\n"}, {"deep.list[4]=5", "ERROR set deep.list[4]: new_state() made no '4'\n"},
        {"ticks=soon", "ERROR set ticks: new_state() made it a number\n"}, {"ticks=\"5\"", "ERROR set ticks: new_state() made it a number\n"}, {"ticks=1e999", "ERROR set ticks: new_state() made it a number\n"},
        {"ticks=5x", "made it a number\n"}, {"deep=5", "ERROR set deep: new_state() made it a table: say which value in it, such as deep.score or list[2]\n"},
        {"ticks.x=5", "ERROR set ticks.x: there is nothing in ticks, which is a number\n"}, {"deep..list=5", "this is no name of a value"}, {"deep.list[x]=5", "this is no name of a value"}, {"deep.list[=5", "this is no name of a value"},
    };
    for (size_t i = 0; i < sizeof WRONG / sizeof *WRONG; i++) {
        char command[128];
        snprintf(command, sizeof command, "play @ --ticks 5 --set %s", WRONG[i][0]);
        CHECK_EQ(qge(command), 1);
        CHECK(says(WRONG[i][1]));
    }
    CHECK_EQ(qge("play @ --set ticks"), 2);
    CHECK(says("--set takes a name in state and its value, such as --set room=hearth, not ticks\n"));
    static const char *const LINES[][2] = {
        {"1 set state.ticks = 5\n", "a value can only be set before the first tick, in a script: `0 set state.score = 5`\n"}, {"0 set ticks = 5\n", "write `set state.score = 5`\n"},
        {"0 set state.name = Bo\n", "a value is a number, a text in quotes, true or false, not \"Bo\"\n"}, {"0 set state.ticks 5\n", "write `set state.score = 5`\n"}, {"0 set\n", "write `set state.score = 5`\n"},
    };
    for (size_t i = 0; i < sizeof LINES / sizeof *LINES; i++) {
        write_file("tests/c.play", LINES[i][0]);
        CHECK_EQ(qge("play @ --input c.play"), 1);
        CHECK(says(LINES[i][1]));
    }
    write_file("tests/c.play", "0 set state.tiks = 5\n");
    CHECK_EQ(qge("play @"), 1);                            // and the tests after it are played
    CHECK(says("passed @/tests/a.play") && says("passed @/tests/b.play") && says("FAILED @/tests/c.play") && says("FAIL 1 of 3 tests did not pass\n"));
    write_file("tests/c.lua", "return function(state, tick) return \"set state.ticks = 5\" end\n");
    CHECK_EQ(qge("play @ --bot c.lua"), 1);
    CHECK(says("a value can only be set before the first tick"));
    end();
}

TEST(agent_measures_ticks) {
    if (!begin("times")) return;
    write_file("main.lua", GAME);
    write_file("tests/a.play", "100 end\n");
    write_file("tests/b.play", "50 end\n");
    unsigned ticks = 0, tick = 0;
    double p99 = -1, worst = -1;
    CHECK_EQ(qge("play @ --ticks 200 --times"), 0);
    CHECK(sscanf(printed, "%u ticks, p99 %lf ms, worst %lf ms in tick %u", &ticks, &p99, &worst, &tick) == 4 && ticks == 200 && p99 >= 0 && worst >= p99 && tick >= 1 && tick <= 200);
    CHECK(strstr(printed, "\nOK nobody at the desk: 200 ticks"));
    CHECK_EQ(qge("play @ --times"), 0);
    CHECK(says("\n150 ticks, p99 ") && (strstr(printed, " of @/tests/a.play") || strstr(printed, " of @/tests/b.play")));
    CHECK_EQ(qge("play @ --input .qge/replays/a.play.replay --times"), 0);
    CHECK(says("100 ticks, p99 "));
    CHECK_EQ(qge("play @"), 0);
    CHECK(!strstr(printed, "p99"));
    CHECK_EQ(qge("state @ --times"), 2);
    CHECK(strcmp(play_busy(0.4f, 1000000000), ". Other programs used 40% of the processor meanwhile, so this says little") == 0);
    CHECK(!*play_busy(0.1f, 1000000000) && !*play_busy(0.4f, 100000000));            // little, and too short to know

    char talks[sizeof GAME + 64];                          // a game that says much does not hide what was asked for
    const char *body = strstr(GAME, "  state.ticks = state.ticks + 1");
    snprintf(talks, sizeof talks, "%.*s  qge.log(\"tick\")\n%s", (int)(body - GAME), GAME, body);
    write_file("main.lua", talks);
    CHECK_EQ(qge("play @ --ticks 100 --times"), 0);
    CHECK(says("\n100 ticks, p99 ") && says("more, use --all\n"));
    end();
}

TEST(agent_bot_plays) {
    if (!begin("bot")) return;
    write_file("main.lua", GAME);
    write_file("numbers.lua", "return { 3, 5 }\n");
    write_file("tests/bot.lua",
               "local numbers = require \"numbers\"\n"
               "return function(state, tick)\n"
               "  if state.clicks == numbers[1] then return \"expect state.clicks == 3; end\" end\n"
               "  state.clicks = 99  -- its own copy\n"
               "  if tick % numbers[2] == 0 then return \"click \" .. tick .. \" 10\" end\n"
               "end\n");
    CHECK_EQ(qge("play @ --bot bot.lua"), 0);
    CHECK(says("OK @/tests/bot.lua: 17 ticks, 1 expectation, hash "));
    unsigned long long hash = printed_hash();
    CHECK_EQ(qge("play @ --input .qge/replays/bot.lua.replay"), 0);
    CHECK(printed_hash() == hash);

    static const struct { const char *bot, *words, *text; } CASES[] = {
        {"return function() end\n", "play @ --bot bot.lua --ticks 90", "OK @/tests/bot.lua: 90 ticks, 0 expectations, hash "},
        {"return function() return \"klick 5 5\" end\n", "play @ --bot bot.lua", "ERROR @/tests/bot.lua: in tick 1 it said \"klick 5 5\": \"klick\" is unknown. Did you mean click?\nFAIL @/tests/bot.lua: the game stopped in tick 0"},
        {"return function() return 5 end\n", "play @ --bot bot.lua", "ERROR @/tests/bot.lua: a bot returns a text such as \"click 960 540\", or nothing. This one returned a number\n"},
        {"return function() qge.add_paper(\"card\", 1, 1) return \"end\" end\n", "play @ --bot bot.lua", "a bot only looks at state and returns what to do, such as \"click 960 540\""},
        {"local asked = 0\nreturn function() asked = asked + 1 if asked == 3 then error(\"stuck at the door\") end end\n", "play @ --bot bot.lua", "ERROR tests/bot.lua:2: stuck at the door\n"},
        {"return 5\n", "play @ --bot bot.lua", "ERROR @/tests/bot.lua: a bot file ends with: return function(state, tick) ... end\n"},
        {"return function(state) return state.what.x end\n", "play @ --bot bot.lua", "ERROR tests/bot.lua:1: attempt to index a nil value (field 'what')"},
    };
    for (size_t i = 0; i < sizeof CASES / sizeof *CASES; i++) {
        write_file("tests/bot.lua", CASES[i].bot);
        CHECK_EQ(qge(CASES[i].words), i ? 1 : 0);
        CHECK(says(CASES[i].text));
    }
    end();
}

TEST(agent_bot_requires_others) {
    if (!begin("bot_requires")) return;
    write_file("main.lua", GAME);
    write_file("numbers.lua", "return { 3, 5 }\n");
    write_file("tests/way.lua", "local more = require \"tests/more\"\nreturn { last = require(\"numbers\")[1] + more.n }\n");
    write_file("tests/more.lua", "return { n = 4 }\n");
    write_file("tests/win.lua", "local way = require \"tests/way\"\nreturn function(state, tick) if tick == way.last then return \"end\" end end\n");
    write_file("tests/again.lua", "-- not require \"tests/gone\"\nlocal win = require \"tests/win\"\nreturn function(state, tick) return win(state, tick) end\n");
    CHECK_EQ(qge("play @"), 0);
    CHECK(says("passed @/tests/again.lua: 7 ticks, ") && says("passed @/tests/win.lua: 7 ticks, "));
    CHECK(says("not played @/tests/way.lua: it returns a table, for the bots that require it\n") && says("\nOK 2 tests\n"));
    CHECK_EQ(qge("check @"), 0);
    CHECK(says(", 2 tests written,"));
    CHECK_EQ(qge("play @ --bot way.lua"), 1);
    CHECK(says("ERROR @/tests/way.lua: this file returns a table, so it only has something for the bots that require it. A bot ends with: return function(state, tick) ... end\n"));

    static const struct { const char *bot, *text; } WRONG[] = {
        {"return require \"tests/gone\"\n", "ERROR tests/bot.lua:1: there is no tests/gone.lua in the game folder\n"},
        {"return require \"tests/Way\"\n", "ERROR tests/bot.lua:1: there is no tests/Way.lua in the game folder\n"},      // on every system
        {"return require \"tests/bot\"\n", "files cannot require each other in a circle"},
        {"return function() local a = require(\"tests/\" .. \"way\") end\n", "ERROR tests/bot.lua:1: there is no tests/way.lua in the game folder\n"},         // only known when it runs
    };
    for (size_t i = 0; i < sizeof WRONG / sizeof *WRONG; i++) {
        write_file("tests/bot.lua", WRONG[i].bot);
        CHECK_EQ(qge("play @ --bot bot.lua"), 1);
        CHECK(says(WRONG[i].text));
    }
    write_file("tests/bot.lua", "return function(state, tick) if tick == require(\"num\" .. \"bers\")[1] then return \"end\" end end\n");
    CHECK_EQ(qge("play @ --bot bot.lua"), 0);
    CHECK(says("OK @/tests/bot.lua: 3 ticks"));
    write_file("tests/bot.lua", "return function() return \"end\" end\n");
    char name[32];
    for (int i = 0; i < SCRIPT_MAX_LUA - 2; i++) {                         // as many files as a game may have. The bot takes those that it needs
        snprintf(name, sizeof name, "f%d.lua", i);
        write_file(name, "return 1\n");
    }
    CHECK_EQ(qge("play @"), 0);
    char all[8192] = "return function() return \"end\" end, 0";
    for (int i = 0; i < SCRIPT_MAX_LUA - 2; i++) snprintf(all + strlen(all), sizeof all - strlen(all), ", require \"f%d\"", i);
    write_file("tests/bot.lua", all);
    CHECK_EQ(qge("play @ --bot bot.lua"), 0);
    snprintf(all + strlen(all), sizeof all - strlen(all), ", require \"numbers\"");
    write_file("tests/bot.lua", all);
    CHECK_EQ(qge("play @ --bot bot.lua"), 1);
    CHECK(says("ERROR @/tests/bot.lua: the bot, what it requires and the game have more than 127 .lua files\n"));
    for (int i = 0; i < SCRIPT_MAX_LUA - 2; i++) {
        snprintf(name, sizeof name, "/f%d.lua", i);
        plat_delete(path_join(home, name, "").text);
    }

    write_file("numbers.lua", "return require \"tests/way\"\n");
    CHECK_EQ(qge("play @"), 1);
    CHECK(says("ERROR numbers.lua:1: a game cannot require tests/way.lua: what is in tests/ is for bots alone, and whoever gets the finished game does not get it\n"));
    end();
}

TEST(agent_state_and_what_changed) {
    if (!begin("state")) return;
    write_file("main.lua", GAME);
    write_file("tests/a.play", "10 click 5 5\n40 end\n");
    CHECK_EQ(qge("state @ --at 3 --path state"), 0);
    CHECK(says_only("state.card = 1\nstate.clicks = 0\nstate.deep.list[1] = 3\nstate.deep.list[2] = 1\nstate.deep.list[3] = 2\nstate.deep[\"my key\"] = true\nstate.name = \"Ada\"\nstate.ticks = 3\nOK tick 3, 8 values\n"));
    CHECK_EQ(qge("state @ --at 3"), 0);
    CHECK(says("desk.papers[1].doc = \"card\"\n") && says("desk.papers[1].text.name = \"Ada Finch\"\n"));
    CHECK_EQ(qge("state @ --input a.play --at 12 --diff 9 --path state.deep"), 0);
    CHECK(says("state.deep.list[4] = ") && says(", is new\nOK from tick 9 to tick 12, 1 change\n"));
    CHECK_EQ(qge("state @ --input a.play --diff 9"), 0);
    CHECK(says("state.clicks = 1, was 0\n") && says("state.ticks = 40, was 9\n") && says("state.x = 5, is new\n"));
    char text[sizeof GAME + 100];                          // a table that goes is one line, whatever was in it
    const char *second = strstr(GAME, "  if input.pressed");
    snprintf(text, sizeof text, "%.*s  if state.ticks == 8 then state.deep = nil end\n%s", (int)(second - GAME), GAME, second);
    write_file("main.lua", text);
    CHECK_EQ(qge("state @ --at 9 --diff 7"), 0);
    CHECK(says_only("state.ticks = 9, was 7\nstate.deep is gone\nOK from tick 7 to tick 9, 2 changes\n"));
    CHECK_EQ(qge("state @ --at 5 --path state.clik"), 1);
    CHECK(says_only("ERROR state.clik does not exist in this tick. Did you mean state.clicks?\nFAIL nothing to show in tick 5\n"));
    CHECK_EQ(qge("state @ --at 5 --diff 5"), 2);
    end();
}

// The stranger who wanted to know when the morning came asked 488 times what state.phase was, and the one who wanted to know how
// often a bot wins let it fail on purpose, because only a mistake was printed (docs/work/017-stranger-test.md).
TEST(agent_says_when_and_how_often) {
    if (!begin("when")) return;
    write_file("main.lua", GAME);
    write_file("tests/a.play", "10 click 5 5\n20 click 5 5\n40 end\n");
    CHECK_EQ(qge("state @ --input a.play --path state.clicks --changes"), 0);
    CHECK(says("tick 0: 0\ntick 10: 1\ntick 20: 2\nOK 3 values of state.clicks up to tick 40\n"));
    CHECK_EQ(qge("state @ --input a.play --at 15 --path state.x --changes"), 0);
    CHECK(says("tick 10: 5\nOK 1 value of state.x up to tick 15\n"));                          // there was none before
    CHECK_EQ(qge("state @ --input a.play --path state.deep.list --changes"), 0);
    CHECK(says("tick 0: a table of ") && says(" of state.deep.list up to tick 40\n"));
    CHECK_EQ(qge("state @ --at 5 --path state.clik --changes"), 1);
    CHECK(says_only("ERROR state.clik does not exist in this tick. Did you mean state.clicks?\nFAIL nothing to show in tick 5\n"));
    CHECK_EQ(qge("state @ --changes"), 2);
    CHECK(says("--changes needs the name of one value"));
    CHECK_EQ(qge("state @ --at 9 --diff 5 --path state.x --changes"), 2);

    char text[sizeof GAME + 400];                          // chance decides
    const char *second = strstr(GAME, "  if input.pressed");
    snprintf(text, sizeof text, "%.*s  if state.ticks == 1 then state.luck = qge.random(1000) end\n%s", (int)(second - GAME), GAME, second);
    write_file("main.lua", text);
    write_file("tests/bot.lua", "return function(state, tick)\n  if tick == 5 then return \"expect state.luck > 0; click 5 5\" end\n  if state.clicks == 1 then return \"end\" end\nend\n");
    CHECK_EQ(qge("play @ --input bot.lua --seeds 3 --show state.clicks,state.luck,state.none"), 0);
    int luck[3];
    const char *at = printed;
    for (int i = 0; i < 3; i++) {
        char start[64];
        snprintf(start, sizeof start, "seed %d: 7 ticks, state.clicks = 1, state.luck = ", i + 1);
        at = strstr(at, start);
        if (!at) { says(start); CHECK(!"a line for every game"); break; }
        luck[i] = atoi(at += strlen(start));
    }
    CHECK(at && (luck[0] != luck[1] || luck[1] != luck[2]) && says(", state.none = nil\n") && says("OK @/tests/bot.lua: 3 games\n"));
    CHECK_EQ(qge("play @ --input bot.lua --seed 3 --show state.luck"), 0);                      // each of them can be played alone
    char want[128];
    snprintf(want, sizeof want, "state.luck = %d\nOK @/tests/bot.lua: 7 ticks", luck[2]);
    CHECK(says(want));
    CHECK(plat_file_size(path_join(home, "/.qge/replays/bot.lua.3.replay", "").text) > 0);
    CHECK_EQ(qge("play @ --input .qge/replays/bot.lua.3.replay --show state.luck"), 0);
    want[strcspn(want, "\n")] = 0;
    CHECK(says(want));
    snprintf(want, sizeof want, "return function(state, tick) return \"expect state.luck == %d; end\" end\n", luck[0]);
    write_file("tests/bot.lua", want);
    CHECK_EQ(qge("play @ --input bot.lua --seeds 2"), 1);
    CHECK(says("seed 1: FAILED") || says("seed 2: FAILED"));
    CHECK(says(" games did not pass\n"));

    // state.ending is only there in games that ended: one of them is enough. And a long text can change where nobody sees it.
    snprintf(text, sizeof text, "%.*s  if state.ticks == 1 then state.luck = qge.random(4) state.long = string.rep('x', 200) end if state.ticks == 3 then state.long = state.long .. 'y' end\n%s", (int)(second - GAME), GAME, second);
    write_file("main.lua", text);
    write_file("tests/bot.lua", "return function(state, tick) if tick == 4 then return \"end\" end end\n");
    write_file("tests/lucky.lua", "return function(state, tick) if state.luck == 4 then return \"click 5 5; end\" end if tick == 4 then return \"end\" end end\n");
    CHECK_EQ(qge("play @ --input lucky.lua --seeds 20 --show state.x"), 0);
    CHECK(says("state.x = nil\n") && says("state.x = 5\n") && says("OK @/tests/lucky.lua: 20 games\n"));
    CHECK_EQ(qge("play @ --input bot.lua --seeds 2 --show state.x"), 1);
    CHECK(says("seed 2: ") && says("ERROR --show state.x: the game has nothing of that name") && says("FAIL @/tests/bot.lua: nothing to show\n"));
    CHECK_EQ(qge("play @ --input .qge/replays/bot.lua.2.replay --seeds 2"), 2);
    CHECK(says("is a recording, and that is the same game every time: leave out --seeds"));
    CHECK_EQ(qge("state @ --at 6 --path state.long --changes"), 0);
    CHECK(says("OK 2 values of state.long up to tick 6\n") && says("tick 3: \"xxx"));
    CHECK_EQ(qge("play @ --input bot.lua --seeds 1 --seed 4294967298"), 0);
    CHECK(plat_file_size(path_join(home, "/.qge/replays/bot.lua.4294967298.replay", "").text) > 0);

    static const struct { const char *words, *text; int code; } WRONG[] = {
        {"play @ --seeds 3", "--seeds needs --input, --bot or --ticks", 2}, {"play @ --show state.x", "--show needs --input, --bot or --ticks", 2}, {"play @ --ticks 5 --seeds 0", "--seeds takes how many games to play, from 1 to 1000, not 0", 2},
        {"play @ --ticks 5 --seeds 2 --times", "leave out --times", 2}, {"play @ --ticks 5 --show state.nix", "ERROR --show state.nix: the game has nothing of that name in tick 5.", 1},
        {"play @ --ticks 5 --seeds 2 --show state.nix", "FAIL nobody at the desk: nothing to show\n", 1}};
    for (size_t i = 0; i < sizeof WRONG / sizeof *WRONG; i++) {
        CHECK_EQ(qge(WRONG[i].words), WRONG[i].code);
        CHECK(says(WRONG[i].text));
    }
    end();
}

// ---- a game with a room ----
static const char HERO[] =
    "local hero = { model = \"capsule\", radius = 0.35, solid = true, speed = 3 }\n"
    "function hero.on_spawn(me) me.power = 100 end\n"
    "function hero.on_tick(me, state, input)\n"
    "  me:move(input.move_x * me.speed / 60, input.move_y * me.speed / 60)\n"
    "  state.aim_x, state.aim_y, state.held = input.aim_x, input.aim_y, input:down(\"special\")\n"
    "  if input:pressed(\"attack\") then for _, imp in ipairs(qge.things(\"imp\")) do imp:remove() end end\n"
    "  if input:pressed(\"dash\") then me.power = me.power - 30 end\n"
    "end\n"
    "return hero\n";
static const char ROOM_MAIN[] =
    "local imp = { radius = 0.3 }\n"
    "local game = { scene = \"arena\", kinds = { hero = require \"hero\", imp = imp } }\n"
    "function game.new_state() return { ticks = 0 } end\n"
    "function game.on_start(state) for i = 1, 3 do qge.spawn(\"imp\", i, 3) end end\n"
    "function game.on_tick(state) state.ticks = state.ticks + 1 end\n"
    "return game\n";
static const char ARENA[] = "qge scene 2\n[scene]\ncamera_turn = 30\ncamera_follow = Zoe\n[thing]\nid = 5\nname = Zoe\nkind = hero\nat = 0 -2 0\n";
static void write_room(void) {
    write_file("main.lua", ROOM_MAIN);
    write_file("hero.lua", HERO);
    write_file("scenes/arena.scene", ARENA);
}

TEST(agent_reads_the_folder_things) {
    if (!begin("things")) return;
    write_room();
    CHECK_EQ(qge("play @ --ticks 5"), 0);
    const unsigned long long hash = printed_hash();
    static char moved[sizeof ROOM_MAIN + 16];
    char *at = strstr(memcpy(moved, ROOM_MAIN, sizeof ROOM_MAIN), "\"hero\"");
    memmove(at + 8, at + 1, strlen(at + 1) + 1), memcpy(at, "\"things/", 8);
    write_file("main.lua", moved);
    CHECK_EQ(qge("check @"), 1);
    CHECK(says("ERROR main.lua:2: there is no things/hero.lua in the game folder\n"));
    write_file("things/hero.lua", HERO);
    remove(path_join(home, "/hero.lua", "").text);
    CHECK_EQ(qge("check @"), 0);
    CHECK_EQ(qge("play @ --ticks 5"), 0);
    CHECK(printed_hash() == hash);                         // where the file lies changes nothing of the game
    write_file("things/hero.lua", "return 5 +\n");
    CHECK_EQ(qge("check @"), 1);
    CHECK(says("ERROR things/hero.lua:2: unexpected symbol near <eof>\n"));
    end();
}

TEST(agent_plays_in_a_room) {
    if (!begin("room")) return;
    write_room();
    write_file("tests/walk.play",
               "0 expect count room.imp == 3\n0 expect room.Zoe.power == 100\n1 move 1 0\n1 aim 3 2\n2 expect state.aim_x > 2.98\n2 expect state.aim_x < 3.02\n2 expect state.aim_y > 1.98\n2 expect state.aim_y < 2.02\n"
               "20 expect room.Zoe.x > 0.99\n20 expect room.Zoe.x < 1.01\n20 expect room.hero[5].y > -2.01\n20 expect state.aim_x < 3.02\n"
               "21 move 0 0\n30 down special\n31 expect state.held == true\n33 press dash\n34 up special\n34 expect state.held == false\n35 expect room.Zoe.power == 70\n35 expect room.Zoe.tint == 0xFFFFFFFF\n"
               "36 up dash\n37 up dash\n40 press attack\n40 expect count room.imp == 0\n40 expect room.imp[1].x == nil\n40 expect count room == 1\n");
    CHECK_EQ(qge("play @ --input walk.play"), 0);
    CHECK(says("OK @/tests/walk.play: 41 ticks, 17 expectations, hash "));
    test_digest("agent_room", printed_hash());
    CHECK_EQ(qge("state @ --at 3 --path room"), 0);
    CHECK(says("room.Zoe = { x = 0, y = -2, power = 100") && says("room.imp[6] = { x = 1, y = 3"));
    CHECK_EQ(qge("state @ --input walk.play --at 40 --diff 20"), 0);
    CHECK(says("room.Zoe.power = 70, was 100\n") && says("count room.imp = 0, was 3\n") && says("room.imp[7] is gone\n"));
    CHECK_EQ(qge("state @ --input walk.play --at 40 --diff 20 --path room.hero"), 0);
    CHECK(says_only("played by @/tests/walk.play\nroom.Zoe.power = 70, was 100\nOK from tick 20 to tick 40, 1 change\n"));
    CHECK_EQ(qge("state @ --at 3 --path room.hero"), 0);
    CHECK(says("count room.hero = 1 (kind: speed = 3)\nroom.Zoe = { x = 0, y = -2, power = 100"));
    write_file("tests/walk.play", "1 expect room.Zoe.powr == 1\n1 expect count room.ipm == 0\n1 expect room.Tom.x == 0\n");
    CHECK_EQ(qge("play @ --input walk.play"), 1);
    CHECK(says("walk.play:1: tick 1: expect room.Zoe.powr == 1: room.Zoe.powr does not exist in this tick. Did you mean room.Zoe.power?\n"));
    CHECK(says("walk.play:2: tick 1: expect count room.ipm == 0: ") && says("walk.play:3: tick 1: expect room.Tom.x == 0: "));

    // A bot that fetches the imps' corner: it sees the room, walks, and what it did can be played again.
    write_file("tests/bot.lua", "return function(state, tick)\n  local zoe, imp = qge.find \"Zoe\", qge.nearest(\"imp\", qge.find \"Zoe\")\n  if not imp then return \"end\" end\n"
                                "  if zoe:distance(imp) < 1 then return \"move 0 0; press attack\" end\n  local x, y = zoe:way_to(imp)\n  return (\"move %f %f\"):format(x, y)\nend\n");
    CHECK_EQ(qge("play @ --bot bot.lua"), 0);
    unsigned long long hash = printed_hash();
    write_file("tests/walk.play", "5 press dash\n");
    CHECK_EQ(qge("play @"), 0);                            // a bot in tests/ is a test
    CHECK(says("passed @/tests/walk.play: 6 ticks") && says("passed @/tests/bot.lua: ") && says("OK 2 tests\n") && printed_hash() != hash);
    write_file("hero.lua", "return 5 +\n");
    CHECK_EQ(qge("check @"), 1);                           // and nothing else is said about a game that does not load
    CHECK(says_only("ERROR hero.lua:2: unexpected symbol near <eof>\nFAIL 1 mistake in 2 .lua files, 1 scene and 2 tests\n"));
    write_file("hero.lua", HERO);
    CHECK_EQ(qge("play @ --input .qge/replays/bot.lua.replay"), 0);
    CHECK(printed_hash() == hash);
    write_file("tests/bot.lua", "return function(state, tick) return \"aim 5\" end\n");
    CHECK_EQ(qge("play @ --bot bot.lua"), 1);
    CHECK(says("in tick 1 it said \"aim 5\": y is missing: write `aim 1 0`, first x and then y on the ground of the room, or z in a room seen from the side\n"));

    write_file("main.lua", GAME);                          // a desk has no ground
    write_file("tests/walk.play", "5 aim 1 1\n");
    CHECK_EQ(qge("play @ --input walk.play"), 1);
    CHECK(says("ERROR @/tests/walk.play:1: aim 1 1: this game has no room, so nothing in it is aimed at. On a desk there is mouse\n"));
    end();
}

TEST(agent_help_shows_a_room_that_works) {
    if (!begin("help_room")) return;
    CHECK_EQ(qge("help scene"), 0);
    char scene[2048];
    size_t n = 0;
    for (const char *at = strstr(printed, "  qge scene 2\n"), *end; at && (*at == '\n' || at[0] == ' ') && (end = strchr(at, '\n')) != NULL; at = end + 1)
        n += (size_t)snprintf(scene + n, sizeof scene - n, "%.*s\n", at == end ? 0 : (int)(end - at - 2), at + 2 * (at != end));
    write_file("scenes/page.scene", scene);
    write_file("main.lua", "return { scene = \"page\", kinds = { hero = { solid = true, on_tick = function(me, state, input) state.hp = me.hp me:move(0, 1) end } } }\n");
    write_file("tests/a.play", "1 expect state.hp == 100\n1 expect room.Zoe.y == -2\n30 expect room.Zoe.y > 8\n30 expect room.Zoe.y < 9\n");     // and the wall is one
    CHECK_EQ(qge("play @"), 0);
    CHECK_EQ(qge("api scale"), 0);
    CHECK(says_only("In a scene file, below [thing]: scale = 1 1 1   (the usual value)\n  How many times wider, deeper and higher it is. Its body grows with it.\nOK scale\n"));
    CHECK_EQ(qge("api shape"), 0);
    CHECK(says("shape = circle   (the usual value, none|circle|box)\n"));
    end();
}

// `aim 3 2` and `move 1 0` mean the ground of the room, whichever way the camera looks. The camera jumps in every tick, and the
// game compares what it gets with what the bot said. A point outside of the picture has to lie in the right direction from Zoe.
TEST(agent_aims_at_the_ground) {
    if (!begin("aims")) return;
    write_file("where.lua", "return function(tick)\n  local far = tick % 4 == 0 and 40 or 4\n  local x, y = qge.direction(tick * 37)\n  return 1 + (tick * 7 % 21 - 10) / 10 * far, -2 + (tick * 11 % 17 - 8) / 8 * far, x, y\nend\n");
    write_file("scenes/a.scene", "qge scene 2\n[scene]\ncamera_follow = Zoe\n[thing]\nname = Zoe\nat = 1 -2 0\n");
    write_file("main.lua",
               "local where = require \"where\"\n"
               "local game = { scene = \"a\" }\n"
               "function game.new_state() return { tick = 0, seen = 0, edge = 0, wrong = 0, way = 0 } end\n"
               "function game.on_tick(state, input)\n"
               "  state.tick = state.tick + 1\n"
               "  local x, y, way_x, way_y = where(state.tick)\n"
               "  local room, gx, gy, wx, wy = qge.room(), input.aim_x - 1, input.aim_y + 2, x - 1, y + 2\n"
               "  if input.x < 2 or input.y < 2 or input.x > 1917 or input.y > 1077 then\n"
               "    state.edge = state.edge + 1\n"
               "    if (gx * wx + gy * wy) / qge.sqrt((gx * gx + gy * gy) * (wx * wx + wy * wy)) < 0.999 then state.wrong = state.wrong + 1 end\n"
               "  else\n"
               "    state.seen = state.seen + 1\n"
               "    if qge.sqrt((gx - wx) ^ 2 + (gy - wy) ^ 2) > 0.01 * room.camera_distance then state.wrong = state.wrong + 1 end\n"
               "  end\n"
               "  if qge.sqrt((input.move_x - way_x) ^ 2 + (input.move_y - way_y) ^ 2) > 0.01 then state.way = state.way + 1 end\n"
               "  room.camera_turn, room.camera_pitch, room.camera_distance = qge.random(720) - 360, 30 + qge.random(60), 4 + qge.random(30)\n"
               "  room.camera_angle, room.camera_flat = 20 + qge.random(40), qge.random(3) == 1\n"
               "end\n"
               "return game\n");
    write_file("tests/bot.lua", "local where = require \"where\"\nreturn function(state, tick)\n  local words = (\"aim %f %f; move %f %f\"):format(where(tick))\n  if tick < 2000 then return words end\n"
                                "  return words .. \"; expect state.seen > 1000; expect state.edge > 200; expect state.wrong == 0; expect state.way == 0; end\"\nend\n");
    CHECK_EQ(qge("play @ --bot bot.lua"), 0);
    CHECK(says("bot.lua: 2000 ticks, 4 expectations"));
    end();
}

// The example of the help is a document, and the check reads every one by itself.
TEST(agent_checks_documents) {
    if (!begin("documents")) return;
    static char call[4096];
    CHECK_EQ(qge("help document"), 0);
    const char *from = strstr(printed, "  qge document 1\n"), *to = strstr(printed, "Places and sizes");
    CHECK(from && to && to - from < (long long)sizeof call);
    snprintf(call, sizeof call, "%.*s", (int)(to - from), from);
    CHECK(says("  [box]     needs at size, and can have color corner edge edge_color\n") && says("  [page]    can have color picture\n"));
    write_file("documents/call.doc", call);
    write_image("zoe", 1);
    write_file("main.lua", "local game = {}\nfunction game.new_state() return {} end\nfunction game.on_start(state) qge.add_paper(\"call\", 400, 300) end\nfunction game.on_tick(state) end\nfunction game.on_draw(state) end\nreturn game\n");
    CHECK_EQ(qge("check @"), 0);
    CHECK(says_only("OK 1 .lua file, 1 document, 0 tests written, 60 ticks without input\n"));
    CHECK_EQ(qge("shot @ --cpu"), 0);

    write_file("project.qge", "name = x\nwindow = 1280 720\nimages = square\nsaved_games = 1\n");
    CHECK_EQ(qge("check @"), 0);
    write_file("project.qge", "name = x\nwindow = 1280x720\nimages = pixels\nsaved_games = 4\n");
    CHECK_EQ(qge("check @"), 1);
    CHECK(says("ERROR project.qge:2: window is its width and height in pixels, such as window = 1280 720") && says("ERROR project.qge:3: images is square, for pixel art, or smooth") && says("ERROR project.qge:4: saved_games is how many"));
    write_file("project.qge", "name = x\ntitle = New\nsave_folder = Old Name\n");
    CHECK_EQ(qge("check @"), 0);
    write_file("project.qge", "name = x\nsave_folder =\n");
    CHECK_EQ(qge("check @"), 1);
    CHECK(says("ERROR project.qge:2: save_folder is the title that the game had before"));
    write_file(".x.lua", "this is what an editor left\n");         // no part of the game: `qge export` leaves it at home, too
    write_file("documents/.call.doc", "nor is this\n");
    write_file("project.qge", "name = x\n");
    CHECK_EQ(qge("check @"), 0);
    CHECK(says_only("OK 1 .lua file, 1 document, 0 tests written, 60 ticks without input\n"));
    char long_title[400];
    snprintf(long_title, sizeof long_title, "title = %0127d\nmaker = x\n", 1);
    write_file("project.qge", long_title);
    CHECK_EQ(qge("check @"), 0);
    snprintf(long_title, sizeof long_title, "maker = %0128d\ntitle = %0128d\nversion = %032d\n", 1, 1, 1);          // nobody would know why the game has the name of its folder
    write_file("project.qge", long_title);
    CHECK_EQ(qge("check @"), 1);
    CHECK(says("ERROR project.qge:1: maker is too long") && says("ERROR project.qge:2: title is too long: it has 128 bytes, and 127 is the most") && says("ERROR project.qge:3: version is too long: it has 32 bytes, and 31 is the most"));
    write_file("project.qge", "name = x\n");

    CHECK(plat_make_folder(path_join(home, "/assets/images", "").text));                  // an image that the script names in quotes, wherever it stands
    write_file("assets/images/zoe@2x1.png", "no picture");
    write_file("later.lua", "return function(state) qge.set_picture(state.papers[1], \"photo\", \"zoe\") qge.set_picture(qge.add_paper(\"call\", 1, 2), \"photo\", \"zoo\") qge.set_picture(1, \"photo\", \"\") qge.set_picture(1, \"photo\", \"z\" .. state.n) qge.draw_image(\"zo\", 1, 1) end\n");
    qge("check @");
    CHECK(says("later.lua:1: there is no image \"zoo\". Did you mean \"zoe\"?") && says("there is no image \"zo\"") && !strstr(printed, "no image \"photo\"") && !strstr(printed, "no image \"z\"") && !strstr(printed, "no image \"\""));
    write_file("assets/images/moth@2x.png", "no picture");     // no sheet: in the game it is called moth@2x, as cook has it, and nothing is called moth
    write_file("later.lua", "return function(state) qge.draw_image(\"moth\", 1, 1) qge.draw_image(\"moth@2x\", 1, 1) end\n");
    qge("check @");
    CHECK(says("later.lua:1: there is no image \"moth\".") && !strstr(printed, "no image \"moth@2x\""));
    CHECK(plat_remove(path_join(home, "/assets", "").text) && plat_delete(path_join(home, "/later.lua", "").text));

    write_file("documents/bill.doc", "qge document 1\n[paper]\nsize = 100 50\n[text]\nat = 10 10\nsize = 45\ntext = Bill\n");
    write_file("documents/call.doc", "qge document 1\n[paper]\nsize = 100 50\n[feld]\n");
    CHECK_EQ(qge("check @"), 1);                               // both of them, not only the first
    CHECK(says_only("ERROR documents/bill.doc:4: ends at y = 55, outside its paper, which is 50 high\nERROR documents/call.doc:4: a document has only [paper], [page], [text], [field], [picture], [region], [box] and [line]\n"
                    "FAIL 2 mistakes in 1 .lua file, 2 documents and 0 tests\n"));
    write_file("documents/bill.doc", "\xFF\xFEq\n");
    write_file("documents/call.doc", call);
    CHECK_EQ(qge("check @"), 1);
    CHECK(says("ERROR documents/bill.doc"));
    write_file("documents/bill.doc", "qge document 1\n[paper]\nsize = 100 50\n");
    write_file("main.lua", "local game = { docs = { bill = { w = 9, h = 9 } } }\nfunction game.new_state() return {} end\nfunction game.on_start(state) end\nfunction game.on_tick(state) end\nfunction game.on_draw(state) end\nreturn game\n");
    CHECK_EQ(qge("check @"), 1);
    CHECK(says("there is a document \"bill\" in game.docs of main.lua, too. Keep one of them\n"));
    CHECK_EQ(qge("api underline"), 0);
    CHECK(says("DocField\n  underline: boolean, may be left out, ") && says("In a document, below [region]: underline = yes   (the usual value)\n"));
    end();
}

// The game reads none of them then. What was said about each, that its first line is wrong, was not true.
TEST(agent_counts_files) {
    char name[64];
    if (!begin("too_many")) return;
    write_file("main.lua", GAME);
    for (int i = 0; i <= DOC_MAX; i++) snprintf(name, sizeof name, "documents/paper_%d.doc", i), write_file(name, "qge document 1\n[paper]\nsize = 300 200\n");
    CHECK_EQ(qge("check @"), 1);
    CHECK(says("ERROR too many documents in the game folder: 128\n") && !says("begins with the line"));
    for (int i = 0; i <= DOC_MAX; i++) snprintf(name, sizeof name, "/documents/paper_%d.doc", i), plat_delete(path_join(home, name, "").text);
    for (int i = 0; i < SCRIPT_MAX_LUA; i++) snprintf(name, sizeof name, "more_%d.lua", i), write_file(name, "return {}\n");
    CHECK_EQ(qge("check @"), 1);
    CHECK(says("ERROR too many .lua files in the game folder: 128 is the most\n") && says("FAIL"));
    for (int i = 0; i < SCRIPT_MAX_LUA; i++) snprintf(name, sizeof name, "/more_%d.lua", i), plat_delete(path_join(home, name, "").text);

    // One that cannot be read says so, and the others are still looked at.
    static char large[SCRIPT_BYTES + 100];
    memset(large, '-', sizeof large - 1);
    write_file("documents/a.doc", large);
    write_file("documents/b.doc", "qge document 1\n[paper]\nsize = 300 200\n");
    write_file("documents/c.doc", "qge document 1\n[paper]\nsize = 300\n");
    CHECK_EQ(qge("check @"), 1);
    CHECK(says("ERROR documents/a.doc:1: this file has ") && says("ERROR documents/c.doc:3: ") && says("FAIL 2 mistakes") && !says("b.doc"));
    end();
}

// Large tables of a file are there twice for a moment when the files are loaded again. That it does not fit was found, and not said.
TEST(agent_says_why_a_save_does_not_work) {
    if (!begin("why_not")) return;
    write_file("main.lua", "local keep = {}\nfor i = 1, 18 do\n  keep[i] = (\"x\"):rep(500000 + i)\nend\nlocal g = { kinds = {} }\nfunction g.new_state() return { n = #keep } end\nreturn g\n");
    CHECK_EQ(qge("play @ --ticks 30"), 1);
    CHECK(says("ERROR the game is not the same after saving and loading: its files do not load a second time while it runs: main.lua:3: loading the files ran out of memory\n"));
    end();
}

TEST(agent_checks_a_room) {
    if (!begin("check_room")) return;
    write_room();
    CHECK_EQ(qge("check @"), 0);
    CHECK(says_only("OK 2 .lua files, 1 scene, 0 tests written, 60 ticks without input\n"));

    static const struct { const char *file, *whole, *was, *is, *text; } MISTAKES[] = {
        {"scenes/arena.scene", ARENA, "camera_turn = 30", "camera_turn = left", "ERROR scenes/arena.scene:3: camera_turn needs a number, like 0.5\nFAIL 1 mistake in 2 .lua files, 1 scene and 0 tests\n"},
        {"scenes/arena.scene", ARENA, "kind = hero", "kind = heros", "ERROR scenes/arena.scene:8: game.kinds in main.lua has no \"heros\". Did you mean \"hero\"?\n"},
        {"main.lua", ROOM_MAIN, "\"arena\"", "\"arnea\"", "ERROR there is no scenes/arnea.scene\n"},
        {"main.lua", ROOM_MAIN, "state.ticks + 1", "state.ticks + qge.find(\"imp\").x", "ERROR main.lua:5: "},
        {"main.lua", ROOM_MAIN, "state.ticks + 1", "state.ticks + 1 qge.find(\"Zoe\"):distance(qge.find(\"Tom\"))", "got a nil. Something is not there: qge.find and qge.nearest give nil when there is nobody\n"},
        {"main.lua", ROOM_MAIN, "state.ticks + 1", "state.ticks + 1 qge.find(\"Zoe\"):walk(1, 0)", "(method 'walk'). `qge api` lists what a thing can do\n"},
    };
    for (size_t i = 0; i < sizeof MISTAKES / sizeof *MISTAKES; i++) {
        char text[sizeof HERO + sizeof ROOM_MAIN];
        const char *at = strstr(MISTAKES[i].whole, MISTAKES[i].was);
        snprintf(text, sizeof text, "%.*s%s%s", (int)(at - MISTAKES[i].whole), MISTAKES[i].whole, MISTAKES[i].is, at + strlen(MISTAKES[i].was));
        write_file(MISTAKES[i].file, text);
        CHECK_EQ(qge("check @"), 1);
        CHECK(says(MISTAKES[i].text));
        write_file(MISTAKES[i].file, MISTAKES[i].whole);
    }

    // A name of the game's own is allowed. When it looks like a slip, it is said once, and not at all when a script uses the name.
    char scene[sizeof ARENA + 32], hero[sizeof HERO + 32];
    const char *at = strstr(ARENA, "at = 0 -2 0");
    snprintf(scene, sizeof scene, "%.*sradus = 1\n%s", (int)(at - ARENA), ARENA, at);
    write_file("scenes/arena.scene", scene);
    CHECK_EQ(qge("check @"), 0);
    CHECK(says_only("WARNING scenes/arena.scene:9: a thing has no radus. Did you mean radius?\nOK 2 .lua files, 1 scene, 0 tests written, 60 ticks without input\n"));
    snprintf(hero, sizeof hero, "%s-- radus\n", HERO);
    write_file("hero.lua", hero);
    CHECK_EQ(qge("check @"), 0);
    CHECK(!strstr(printed, "a thing has no radus"));

    // Two with one name are only worth a word when somebody looks for that name.
    snprintf(scene, sizeof scene, "%s[thing]\nname = Zoe\n", ARENA);
    write_file("scenes/arena.scene", scene), write_file("hero.lua", HERO);
    qge("check @");
    CHECK(!strstr(printed, "things are called"));
    snprintf(hero, sizeof hero, "%s-- qge.find( 'Zoe' )\n", HERO);
    write_file("hero.lua", hero);
    qge("check @");
    CHECK(says("2 things are called \"Zoe\", and qge.find(\"Zoe\") gives only the first of them\n") && says("WARNING scenes/arena.scene:"));
    end();
}

// clips.txt is part of the rules, also in the second game that is saved and loaded all the time.
TEST(agent_knows_how_long_animations_are) {
    if (!begin("clips")) return;
    write_room();
    write_file("hero.lua", "return { model = \"box\", on_spawn = function(me) me.done = 0 me:play(\"swing\", { loop = false }) end,\n"
                           "  on_tick = function(me) if me:clip_done() then me.done = me.done + 1 end end }\n");
    CHECK_EQ(qge("check @"), 0);
    CHECK(says("WARNING nobody knows how long the clip 'swing' of the model 'box' is. It counts as half a second\n"));
    CHECK_EQ(qge("play @ --ticks 5"), 0);
    CHECK(says("It counts as half a second. `qge check` looks into the models\n"));
    CHECK_EQ(qge("state @ --at 50 --path room.Zoe.done"), 0);
    CHECK(says("room.Zoe.done = 20\n") || says("room.Zoe.done = 21\n"));
    write_file("clips.txt", "[box]\nswing = 0.25\n");
    CHECK_EQ(qge("check @"), 0);
    CHECK(says_only("OK 2 .lua files, 1 scene, 0 tests written, 60 ticks without input\n"));
    CHECK_EQ(qge("state @ --at 50 --path room.Zoe.done"), 0);
    CHECK(says("room.Zoe.done = 35\n") || says("room.Zoe.done = 36\n"));
    end();
}

TEST(agent_names_a_model_that_nobody_has) {
    if (!begin("models")) return;
    write_room();
    write_file("scenes/arena.scene", "qge scene 2\n[scene]\ncamera_follow = Zoe\n[thing]\nname = Zoe\nkind = hero\nat = 0 -2 0\nmodel = tree\n[thing]\nsprite = leaf\n");
    CHECK_EQ(qge("check @"), 0);
    CHECK(says_only("WARNING scenes/arena.scene:8: there is no model \"tree\" in assets/models. A pink box stands there. Without a file there are box, sphere, cylinder, cone, capsule, plane and wedge\n"
                    "WARNING scenes/arena.scene:10: there is no image \"leaf\" in assets/images. A pink box stands there\nOK 2 .lua files, 1 scene, 0 tests written, 60 ticks without input\n"));
    CHECK_EQ(qge("play @ --ticks 5"), 0);
    CHECK(says("A pink box stands there. `qge check` cooks\n"));
    CHECK_EQ(qge("shot @ --cpu"), 0);
    CHECK(says_only("@/.qge/shots/nobody-60.png\n"
                    "WARNING --cpu draws only papers and what on_draw writes. The room is missing in the picture. `qge state --path room` says where everything is\nOK tick 60, 960x540, about 700 tokens\n"));
    end();
}

// Every name that would be a pink box in a finished game, wherever it stands: 60 ticks without input show only a few of them.
TEST(agent_names_all_art_that_nobody_has) {
    if (!begin("art")) return;
    write_file("main.lua", "local game = { scene = \"cave\", kinds = { hero = { model = \"box\" }, crow = { sprite = \"crow\", lamp_picture = \"rays\" }, cat = { model = \"puss\" } } }\n"
                           "function game.new_state() return { model = \"T\" } end\nfunction game.on_draw() end\n"
                           "function game.on_tick(state)\n"
                           "  if state.model == \"U\" then\n"
                           "    local it = qge.spawn(\"hero\", 0, 0, { sprite = \"wing\", model = \"sphere\" })\n"
                           "    it.sprite, it.model = \"a\" .. 1, \"b\"\n"
                           "    it.model = \"blok\"\n"
                           "    it.model = \"box\"\n"
                           "    it.sprite = \"crow\" .. 2\n"
                           "    qge.sparks { at = it, image = \"fire\", into = { image = \"smoke\" } }\n"
                           "    state.model = \"X\" qge.spawn(\"crow\", 1, 1)\n"
                           "  end\nend\nreturn game\n");
    write_file("scenes/cave.scene", "qge scene 2\n[scene]\nside = yes\nland_edge = gras\nland_image = earth\n[land]\nat = 0 0\nrow = ##\n[thing]\nkind = hero\nlamp = #ffffff\nlamp_picture = window\n");
    CHECK_EQ(qge("check @"), 0);
    CHECK(says_only("WARNING main.lua:6: there is no image \"wing\" in assets/images\nWARNING main.lua:8: there is no model \"blok\" in assets/models. Did you mean \"box\"?\n"
                    "WARNING main.lua:11: there is no image \"fire\" in assets/images\nWARNING main.lua:11: there is no image \"smoke\" in assets/images\n"
                    "WARNING scenes/cave.scene:12: there is no image \"window\" in assets/images. The lamp shines without it\n"
                    "WARNING scenes/cave.scene:4: there is no image \"gras\" in assets/images. The land has no edge\nWARNING scenes/cave.scene:5: there is no image \"earth\" in assets/images. The land has no picture\n"
                    "WARNING main.lua: kind \"crow\": sprite: there is no image \"crow\" in assets/images. A pink box stands there\n"
                    "... 1 more, use --all\nOK 1 .lua file, 1 scene, 0 tests written, 60 ticks without input\n"));
    CHECK_EQ(qge("check @ --all"), 0);
    CHECK(says("kind \"crow\": sprite: there is no image \"crow\"") && says("kind \"crow\": lamp_picture: there is no image \"rays\" in assets/images. The lamp shines without it\n") && !strstr(printed, "\"cat\""));       // no cat is ever made
    write_file("cats.lua", "return function(n) return qge.spawn(\"c\" .. n, 1, 1) end\n");
    CHECK_EQ(qge("check @ --all"), 0);
    CHECK(says("WARNING main.lua: kind \"cat\": model: there is no model \"puss\" in assets/models. A pink box stands there\n"));
    end();
}

// ---- reading Lua without running it ----
static bool scan_says(const char *text, const char *wanted) {
    static uint8_t block[4 * 1024 * 1024];
    const Known known = {.docs = "\ncard\n", .kinds = "\nhero\nimp\n", .scenes = "\n", .sounds = "\npaper\nring\nstamp\n", .stamps = "\nno\nyes\n"};
    Arena a = arena_make(block, sizeof block);
    static char raw[16384];
    ScriptFile file = {"main.lua", text, strlen(text)};
    print_start(false);
    agent_capture(raw, sizeof raw);
    CHECK(scan_files(&file, 1, &known, SCAN_ALL, &a));
    print_rest();
    agent_capture(NULL, 0);
    bool right = *wanted ? strcmp(raw, wanted) == 0 : !raw[0];
    if (!right) printf("in: %s\nexpected: %s\nbut: %s\n", text, wanted, raw);
    return right;
}
TEST(agent_finds_names_that_do_not_exist) {
    CHECK(api_load());
    CHECK(scan_says("qge.log(\"x\")\n-- qge.nothing()\n--[[ qge.nothing()\n]] local s = \"qge.nothing()\" .. [==[ qge.nothing() ]] ]==]", ""));
    CHECK(scan_says("\n\nqge.add_papr(\"card\", 1, 2)", "ERROR main.lua:3: qge.add_papr does not exist. Did you mean qge.add_paper?\n"));
    CHECK(scan_says("qge.get_time()", "ERROR main.lua:1: qge.get_time does not exist. `qge api` lists what does\n"));
    CHECK(scan_says("local a = \"x\\\ny\" .. 'it\\'s' .. \"a\\z\n  b\" qge.x()", "ERROR main.lua:3: qge.x does not exist. `qge api` lists what does\n"));
    CHECK(scan_says("local x = math.random(5) + math.floor(1)", "ERROR main.lua:1: math.random is not there. Use qge.random(n), which is saved and replayed with the game\n"));
    CHECK(scan_says("if input.clicked and input.x > 5 and my.input.any then end", "WARNING main.lua:1: input has no field clicked. It has x, y, pressed, move_x, move_y, move_z, aim_x, aim_y, aim_z, gamepad, down, released, steer, wheel\n"));
    CHECK(scan_says("qge.add_paper(\"card\", 1, 2) qge.add_paper(\"card\" .. n, 1, 2) qge.add_paper(kind, 1, 2) qge.add_paper(\"crad\", 1, 2)", "ERROR main.lua:1: game.docs has no \"crad\". Did you mean \"card\"? There is card\n"));
    CHECK(scan_says("if drop.doc == 'a' and drop.region then end if click.region and click.over then end", "WARNING main.lua:1: drop has no field region. It has paper, doc, x, y, over, area\n"
                    "WARNING main.lua:1: click has no field over. It has paper, doc, page, region, value, x, y\n"));
    CHECK(scan_says("local drop, click = {}, {} drop.speed = 1 if drop.speed or click.speed then end", ""));
    CHECK(scan_says("qge.papers() qge.papers(\"card\") qge.papers \"crad\"", "ERROR main.lua:1: game.docs has no \"crad\". Did you mean \"card\"? There is card\n"));
    CHECK(scan_says("qge.hold(nil) qge.hold \"yes\" qge.hold(\"yess\")", "ERROR main.lua:1: game.stamps has no \"yess\". Did you mean \"yes\"? There is no, yes\n"));
    CHECK(scan_says("qge.play \"ring\" qge.play(\"bing\")", "ERROR main.lua:1: there is no sound \"bing\". Did you mean \"ring\"? There is paper, ring, stamp\n"));
    CHECK(scan_says("qge.spawn(\"imp\", 1, 2) qge.things \"hero\" qge.nearest(\"dog\", me)", "ERROR main.lua:1: game.kinds has no \"dog\". There is hero, imp\n"));
    CHECK(scan_says("qge.spawn(\"\", 1, 2, { mark = \"disc\" }) local a, b = qge.things(\"\"), qge.nearest(\"\", me)", ""));                    // things without a kind
    CHECK(scan_says("qge.add_paper(\"\", 1, 2)", "ERROR main.lua:1: game.docs has no \"\". There is card\n"));
    CHECK(scan_says("me.position = { 1, 2 } if me.position then me.x = 1 end", "WARNING main.lua:1: me.position is only a field of your own. The place is me.x and me.y, and me:move(dx, dy) stops at walls\n"));
    CHECK(scan_says("qge.load_scene \"arena\"", "ERROR main.lua:1: scenes/ has no \"arena\". There is none\n"));
    CHECK(scan_says("function game.on_clicked(state) end\nfunction game.on_draw(state) end\nfunction game.on_mine(state) end\ngame.on_mine()",
                    "WARNING main.lua:1: nothing calls on_clicked. A game has on_start, on_tick, on_stamp, on_click, on_drop, on_draw, on_draw_under, on_load\n"));
    static const char LOST[] = "` is a local of the file (line 1) and changes during the game, so it is lost when the game is saved or a script is loaded again. Keep it in state or in the thing\n";
    char wanted[512];
    snprintf(wanted, sizeof wanted, "WARNING main.lua:3: `score%s", LOST);
    CHECK(scan_says("local score, cards = 0, {}\nfunction game.on_tick(state)\n  if x then score = score + 1 end\nend", wanted));
    snprintf(wanted, sizeof wanted, "WARNING main.lua:2: `cards%s", LOST);
    CHECK(scan_says("local cards = {}\nfunction game.on_tick(state) table.insert(cards, 1) end", wanted));
    snprintf(wanted, sizeof wanted, "WARNING main.lua:2: `cards%s", LOST);
    CHECK(scan_says("local cards = {}\nfunction game.on_tick(state) state.n = { 1 } cards[state.n[1]].x = 1 end", wanted));
    CHECK(scan_says("local cards = {}\ncards[1] = 5\nfor i = 1, 3 do cards[i] = i end\nlocal function f(cards) cards = 1 end\nlocal function g() return cards[1] == 5 end", ""));
    CHECK(scan_says("local n = 1\nfunction game.on_tick(state) local n = 2 n = 3 end", ""));
    // A field in a table is no local, and a name that begins anew inside of a function is somebody else.
    static const char *const OTHERS[] = {
        "function game.new_state()\nreturn { n = 0, waves = waves.new() } end", "function f() return { waves = 1, { waves = 2; waves = 3 }, waves == 4 } end",
        "function f() for waves = 1, 3 do end end", "function f() for i, waves in pairs(state) do waves = i end end", "function game.f(waves) waves = 1 end",
        "function a.b:c(d, e, waves, ...) waves = 1 end", "function f() local a, b, waves = 1, 2, 3 waves = 4 end", "function f() local a <const>, waves = 1, 2 waves = 3 end",
        "function f() local function waves() end waves = 1 end", "function f() local x = function(d, waves) waves = d end end"};
    for (size_t i = 0; i < sizeof OTHERS / sizeof *OTHERS; i++) {
        char text[256];
        snprintf(text, sizeof text, "local waves = require \"waves\"\n%s", OTHERS[i]);
        CHECK(scan_says(text, ""));
    }
    static const char *const CHANGES[] = {
        "function f() waves = waves.new() end", "function f() return { n = 0, f = function() waves = 1 end } end", "function f() local t = { waves = 1 } waves = t end",
        "function f() waves.now = 3 end", "function f() return { n = table.remove(waves) } end", "function f() g(1, waves) waves = 2 end"};
    snprintf(wanted, sizeof wanted, "WARNING main.lua:2: `waves%s", LOST);
    for (size_t i = 0; i < sizeof CHANGES / sizeof *CHANGES; i++) {
        char text[256];
        snprintf(text, sizeof text, "local waves = require \"waves\"\n%s", CHANGES[i]);
        CHECK(scan_says(text, wanted));
    }
    CHECK(scan_says("local a, b, waves = 1, 2, 3\nfunction f() waves = 1 end", wanted));
    // A function that is only called while the file loads builds what the file is made of. Any doubt, and it may run later.
    static const char MAKES[] = "local foes = { kinds = {} }\n%s foe(name, fields)\n  foes.kinds[name] = fields\nend\nfoe(\"imp\", { hp = 3 })\nfor i = 1, 3 do foe(\"imp\" .. i, {}) end\n%s";
    static const struct { const char *head, *more; bool later; } BUILT[] = {
        {"local function", "return foes", false}, {"local foe = function", "return foes", false}, {"local function", "function game.on_tick(state) foe(\"imp\", {}) end", true},
        {"local function", "return { foe = foe }", true}, {"function", "return foes", true}, {"local function", "foes.make = foe", true},
    };
    snprintf(wanted, sizeof wanted, "WARNING main.lua:3: `foes%s", LOST);
    for (size_t i = 0; i < sizeof BUILT / sizeof *BUILT; i++) {
        char text[512];
        snprintf(text, sizeof text, MAKES, BUILT[i].head, BUILT[i].more);
        if (strcmp(BUILT[i].head, "local foe = function") == 0) snprintf(text, sizeof text, "local foes = { kinds = {} }\nlocal foe = function(name, fields)\n  foes.kinds[name] = fields\nend\nfoe \"imp\" foe { 1 }\n%s", BUILT[i].more);
        CHECK(scan_says(text, BUILT[i].later ? wanted : ""));
    }
    CHECK(scan_says("local foes = {}\nlocal function foe(name)\n  foes[name] = { on_tick = function(me)\n  foes.count = 1 end }\nend\nfoe(\"imp\")", "WARNING main.lua:4: `foes` is a local of the file (line 1) and changes during the game, so it is lost when the game is saved or a script is loaded again. Keep it in state or in the thing\n"));
    // Whoever sets a field, however it is written, has set it.
    static const char *const SETS[] = {"state.score = 1", "state.a, state.score = 1, 2", "state.score, me.a[1], b = 1, 2", "return { a = 1, score = 2 }", "s[\"score\"] = 1", "function me.score() end"};
    for (size_t i = 0; i < sizeof SETS / sizeof *SETS; i++) {
        char text[256];
        snprintf(text, sizeof text, "function f(state) return state.score end function g(s, me, b) %s end", SETS[i]);
        CHECK(scan_says(text, ""));
    }
    CHECK(scan_says("function f(state) if state.score == 1 or my.state.old then state.scores = me.x end end", "WARNING main.lua:1: state.score is read here, and nothing ever sets it. Did you mean state.scores?\n"));
    CHECK(scan_says("function f(state) return state.score end", "WARNING main.lua:1: state.score is read here, and nothing ever sets it\n"));
    CHECK(scan_says("function f(me, state) return state.score end f(1, state)", ""));
    CHECK(scan_says("function f(state) state[k] = 1 return state.score end", ""));
    CHECK(scan_says("function f(state) local s = state return state.score end", ""));
    CHECK(scan_says("function f(state) f(state.score, state.other) state.other = 1 end", "WARNING main.lua:1: state.score is read here, and nothing ever sets it\n"));

    CHECK(scan_says("qge.draw_text(\"a\", f(1, 2), 3, 40, 0xFF000000)", "WARNING main.lua:1: 0xFF000000: this colour cannot be seen. Colours are 0xRRGGBBAA, and the last two digits, 00, are how solid it is: write 0xFF0000FF\n"));
    CHECK(scan_says("local c = { gold = 0xFFCC00, big = 0xFFCC00 } qge.draw_rect(1, 2, 3, 4, c.gold)", "WARNING main.lua:1: gold = 0xFFCC00: this colour cannot be seen. Colours are 0xRRGGBBAA, and the last two digits, 00, are how solid it is: write 0xFFCC00FF\n"));
    CHECK(scan_says("qge.draw_rect(1, 2, 3, 4) qge.draw_rect(1, 2, 3, 4, 0x00000000) qge.draw_text(\"a\", 1, 2, 0x100, 0xFF) qge.draw_rect(1, 2, 3, 4, a == 0xFF00 and b)", ""));
    CHECK(scan_says("local me = { color = 0xE0201000 + f(1), tint = 0xE0201000 | 9 } local c = { red = 0xE0201000 } qge.draw_rect(1, 2, 3, 4, 9 + c.red)", ""));
    CHECK(scan_says("local me = { color = 0xE0201000, x = 1 }", "WARNING main.lua:1: color = 0xE0201000: this colour cannot be seen. Colours are 0xRRGGBBAA, and the last two digits, 00, are how solid it is: write 0xE02010FF\n"));

    CHECK(scan_says("local math = require \"fix\" local a, input = 1, {} math.random(5) input.clicked = 1 if input.clicked then end", ""));
    CHECK(scan_says("local a = math.random(5) local function f(math) end", "ERROR main.lua:1: math.random is not there. Use qge.random(n), which is saved and replayed with the game\n"));

    CHECK(scan_says("", ""));
    CHECK(scan_says("qge.", ""));
    CHECK(scan_says("'", ""));
    CHECK(scan_says("[==[", ""));
}

TEST(agent_checks_a_game) {
    if (!begin("check")) return;
    write_file("main.lua", GAME);
    CHECK_EQ(qge("check @"), 0);
    CHECK(says_only("OK 1 .lua file, 0 tests written, 60 ticks without input\n"));
    write_file("tests/a.play", "10 clack 5 5\n");
    write_file("cards.lua", "return {\n  1 2\n}\n");
    write_file("more.lua", "count = 5\nreturn {}\n");
    CHECK_EQ(qge("check @"), 1);                           // all of it at once
    CHECK(says_only("ERROR cards.lua:2: '}' expected (to close '{' at line 1) near '2'\n"
                    "ERROR more.lua:1: variable 'count' not declared. Write `local` in front of it where it is first used, or keep it in state\n"
                    "ERROR @/tests/a.play:1: \"clack\" is unknown. Did you mean click?\nFAIL 3 mistakes in 3 .lua files and 1 test\n"));
    plat_delete(path_join(home, "/cards.lua", "").text);
    plat_delete(path_join(home, "/more.lua", "").text);
    plat_delete(path_join(home, "/tests/a.play", "").text);

    char text[sizeof GAME + 100];                          // one that shows only while the game runs. ./check agent has many more
    const char *second = strstr(GAME, "  if input.pressed");
    snprintf(text, sizeof text, "%.*s  state.ticks = state.what + 1\n%s", (int)(second - GAME), GAME, second);
    write_file("main.lua", text);
    CHECK_EQ(qge("check @"), 1);
    CHECK(says_only("ERROR main.lua:6: attempt to perform arithmetic on a nil value (field 'what'). Does new_state() give it a first value?\n"
                    "WARNING main.lua:6: state.what is read here, and nothing ever sets it\nFAIL it stopped in tick 1\n"));
    end();
}

// ---- the help, and that it is true ----
TEST(agent_api_examples_are_true) {
    if (!begin("api")) return;
    CHECK(api_load());
    char fields[512];
    CHECK_EQ(api_field("Input", "pressed", 7, fields, sizeof fields), FIELD_THERE);
    CHECK_EQ(api_field("Input", "clicked", 7, fields, sizeof fields), FIELD_UNKNOWN);
    CHECK(strncmp(fields, "x, y, pressed, move_x", 21) == 0 && strstr(fields, "down"));
    CHECK_EQ(api_field("Nothing", "x", 1, fields, sizeof fields), FIELD_NO_TABLE);

    static char examples[64 * 1024];
    int64_t n = plat_read_file("pack:/kit/api/examples.lua", examples, sizeof examples - 1);
    CHECK(n > 0);
    examples[n > 0 ? n : 0] = 0;
    static const char MAIN[] =
        "local examples = require \"examples\"\nlocal game = { docs = examples.Doc(), stamps = examples.StampKind(), achievements = examples.Achievement(), desk = examples.Desk() }\ntable.insert(game.desk.areas, examples.DeskArea())\n"
        "game.docs.passport = { w = 300, h = 400, pages = { examples.DocPage(), { items = { examples.DocPicture() } } } }\n"
        "function game.on_click(state, click) examples.Click(state, click) end\nfunction game.on_drop(state, drop) examples.Drop(state, drop) end\n"
        "function game.new_state() return { score = 0, wait = 0 } end\nfunction game.on_start(state) examples.add_paper(state) state.passport = qge.add_paper(\"passport\", 1400, 800) end\n"
        "function game.on_stamp(state, stamp) examples.Stamp(state, stamp) end\nfunction game.on_draw(state) examples.draw_rect(state) examples.draw_text(state) examples.view() examples.text_size(state) examples.draw_image(state) end\n"
        "function game.on_tick(state, input)\n  examples.Input(state, input)\n  examples.play(state)\n  examples.music(state)\n  state.wait = state.wait + 1\n"
        "  examples.hold(state)\n  examples.close_lens(state)\n  examples.clear_stamps(state)\n  examples.set_page(state)\n  examples.set_picture(state)\n  if state.wait == 1 then examples.paper(state) examples.papers() end\n"
        "  if state.wait < 90 then examples.raise(state) end\n  if state.wait == 31 or state.wait == 32 then examples.lock(state) end\n  if state.wait == 2 then examples.slide_paper(state) examples.set_text(state) end\n"
        "  if state.wait == 3 then examples.random(state) examples.log(state) end examples.achieve(state)\n"
        "  if state.wait == 90 then examples.remove_paper(state) end\nend\nreturn game\n";
    static const char ROOM[] =                             // one example in each tick, then the hero goes, and with 10 points the next room comes
        "local examples = require \"examples\"\n"
        "local hero = { model = \"capsule\", radius = 0.35, solid = true, team = 1, speed = 4 }\n"
        "local calls = { \"Thing\", \"Room\", \"spawn\", \"things\", \"nearest\", \"hit\", \"ray\", \"find\", \"room\", \"follow\", \"shake\", \"freeze\", \"slow\", \"flash\", \"sparks\", \"turn_to\",\n"
        "  \"direction\", \"sqrt\", \"input_pressed\", \"input_down\", \"input_released\", \"input_steer\", \"input_wheel\", \"me_move\", \"me_way_to\", \"me_look_at\", \"me_distance\", \"me_sees\", \"me_play\",\n"
        "  \"me_clip_done\", \"me_clip_at\", \"me_clip_stop\", \"me_clip_mix\", \"me_aim_joint\", \"me_hang_on\", \"sin\", \"cos\", \"scene\", \"land\", \"set_land\", \"me_drop\" }\n"
        "function hero.on_spawn(me) me.hp = 100 end\n"
        "function hero.on_tick(me, state, input)\n  state.wait = state.wait + 1\n"
        "  local name = calls[state.wait]\n  if name == \"land\" then qge.room().side = true end\n  if name then examples[name](me, state, input) qge.log(name) else examples.me_remove(me) end\nend\n"
        "local game = examples.Game(hero, examples.Kind())\n"
        "function game.on_tick(state) if qge.find(\"end\") then return end if #qge.things(\"hero\") == 0 then state.score = 10 examples.load_scene(nil, state) end end\n"
        "local draw = game.on_draw\nfunction game.on_draw(state) draw(state) examples.to_screen() examples.key() end\n"
        "return game\n";
    uint32_t count = 0;
    for (const char *at = examples; (at = strstr(at, "\nfunction examples.")) != NULL; count++) {
        char call[80], quoted[80], words[80];
        at += sizeof "\nfunction examples." - 1;
        int bytes = (int)strcspn(at, "(");
        snprintf(call, sizeof call, "examples.%.*s(", bytes, at);
        snprintf(quoted, sizeof quoted, "\"%.*s\"", bytes, at);
        const char *behind = strncmp(at, "me_", 3) == 0 ? at + 3 : strncmp(at, "input_", 6) == 0 ? at + 6 : at;
        snprintf(words, sizeof words, "api %.*s", bytes - (int)(behind - at), behind);
        CHECK(strstr(MAIN, call) || strstr(ROOM, call) || strstr(ROOM, quoted));        // these two games run all of them
        CHECK_EQ(qge(words), 0);                           // and all are about something that exists, and are shown
        CHECK(says("Example:\n"));
    }
    CHECK_EQ(count, 81);
    write_image("window", 1), write_image("face", 2), write_image("zoe", 1);                // what they show
    write_file("examples.lua", examples);
    write_file("main.lua", MAIN);
    write_file("tests/all.play", "3 expect state.name ~= nil\n40 click 700 450\n41 expect state.score == 1\n41 expect drawn \"Score 1\"\n45 expect drawn \"Ada Finch, Mill Lane\"\n"
                                 "50 click 750 700 right\n51 expect state.score == 2\n54 click 750 700\n55 expect state.name == \"clicked answer 1\"\n56 click 960 200\n57 expect state.name == \"somebody at the window\"\n"
                                 "60 drag 960 540 960 100 10\n72 expect state.given == 1\n72 expect desk.papers[1].area == \"counter\"\n89 expect state.letter == 1\n90 expect state.letter == nil\n");
    CHECK_EQ(qge("play @"), 0);
    write_file("scenes/cellar.scene", "qge scene 2\n[thing]\nname = end\n");
    CHECK(says("tick 1: the letter is not here yet\ntick 1: letter 1 lies there\ntick 3: score 0, wait 3\n") && says("90 ticks, 11 expectations") && says("OK 1 test\n"));
    CHECK_EQ(qge("check @"), 0);
    CHECK(says_only("tick 1: the letter is not here yet\ntick 1: letter 1 lies there\ntick 3: score 0, wait 3\nOK 2 .lua files, 1 scene, 1 test written, 60 ticks without input\n"));

    write_file("main.lua", ROOM);
    write_file("scenes/arena.scene", "qge scene 2\n[thing]\nkind = hero\nat = 0 -2 0\n[thing]\nname = door\nat = 9 -9 0\n[thing]\nname = sword\nat = 1 -1 0\n");
    write_file("tests/all.play", "1 expect count room.hero == 1\n1 expect count room.imp == 1\n3 expect count room.imp == 2\n6 expect state.score == 1\n9 expect room.door.x == nil\n160 expect count room.hero == 0\n160 expect room.end.x == 0\n");
    CHECK_EQ(qge("play @ --all"), 0);
    CHECK(says("tick 1: Thing\n") && says(": cos\n") && says("160 ticks, 7 expectations"));

    for (uint32_t i = 0; script_api_name(i); i++) {        // every function has help and an example
        char words[80];
        snprintf(words, sizeof words, "api %s", script_api_name(i));
        CHECK_EQ(qge(words), 0);
        CHECK(says("Example:\n"));
    }
    CHECK_EQ(qge("api"), 0);
    CHECK(!strstr(printed, "more, use --all"));
    CHECK_EQ(qge("api Thing"), 0);                         // the longest table, and nothing of it is left out
    CHECK(says("tint: ") && says("OK Thing\n") && !strstr(printed, "more, use --all"));
    CHECK_EQ(qge("api add_papr"), 1);
    CHECK(says_only("ERROR there is nothing called add_papr. Did you mean add_paper?\nFAIL nothing to show\n"));
    end();
}

// ---- pictures ----
// The slow way to read what png_write wrote: bit by bit, RFC 1951 with its fixed codes. ./check agent lets another program read them too.
typedef struct { const uint8_t *at; size_t bit; } BitReader;
static uint32_t get_bits(BitReader *b, uint32_t count) {
    uint32_t value = 0;
    for (uint32_t i = 0; i < count; i++, b->bit++) value |= (uint32_t)(b->at[b->bit / 8] >> (b->bit % 8) & 1) << i;
    return value;
}
static uint32_t get_symbol(BitReader *b) {
    uint32_t code = 0;
    for (uint32_t bits = 1; bits <= 9; bits++) {
        code = code << 1 | get_bits(b, 1);
        if (bits == 7 && code < 24) return 256 + code;
        if (bits == 8 && code >= 0x30 && code < 0xC0) return code - 0x30;
        if (bits == 8 && code >= 0xC0 && code < 0xC8) return 280 + code - 0xC0;
        if (bits == 9) return 144 + code - 0x190;
    }
    return 0;
}
static size_t inflate_fixed(const uint8_t *src, uint8_t *out, size_t cap) {
    BitReader b = {.at = src};
    size_t n = 0;
    if (get_bits(&b, 3) != 3) return 0;
    for (;;) {
        uint32_t s = get_symbol(&b), length, distance, code = 0, first = 1;
        if (s == 256) return n;
        if (s < 256) { if (n == cap) return 0; out[n++] = (uint8_t)s; continue; }
        s -= 257;
        if (s < 8) length = 3 + s;
        else if (s == 28) length = 258;
        else length = 3 + ((4 + s % 4) << (s / 4 - 1)) + get_bits(&b, s / 4 - 1);
        for (int i = 0; i < 5; i++) code = code << 1 | get_bits(&b, 1);
        for (uint32_t i = 0; i < code; i++) first += 1u << (i < 2 ? 0 : i / 2 - 1);
        distance = first + get_bits(&b, code < 2 ? 0 : code / 2 - 1);
        if (distance > n || n + length > cap) return 0;
        for (; length; length--, n++) out[n] = out[n - distance];
    }
}
static uint32_t get_u32(const uint8_t *p) { return (uint32_t)p[0] << 24 | (uint32_t)p[1] << 16 | (uint32_t)p[2] << 8 | p[3]; }

static uint8_t file[4 * 1024 * 1024], rows[8 * 1024 * 1024];
// Its pixels as red, green, blue. NULL: this is no picture.
static const uint8_t *read_png(const uint8_t *png, size_t bytes, uint32_t *w, uint32_t *h) {
    if (bytes < 60 || memcmp(png, "\x89PNG\r\n\x1a\n", 8) != 0 || memcmp(png + 12, "IHDR", 4) != 0) return NULL;
    size_t data = 33;                                      // behind the header may stand other things, such as who made it
    while (data + 20 < bytes && memcmp(png + data + 4, "IDAT", 4) != 0) data += 12 + get_u32(png + data);
    if (data + 20 >= bytes) return NULL;
    *w = get_u32(png + 16);
    *h = get_u32(png + 20);
    size_t stride = (size_t)*w * 3 + 1;
    if (stride * *h > sizeof rows || inflate_fixed(png + data + 10, rows, sizeof rows) != stride * *h || memcmp(png + bytes - 8, "IEND", 4) != 0) return NULL;
    uint32_t low = 1, high = 0;
    for (size_t i = 0; i < stride * *h; i++) low = (low + rows[i]) % 65521, high = (high + low) % 65521;
    if (get_u32(png + data + 8 + get_u32(png + data) - 4) != (high << 16 | low)) return NULL;
    for (uint32_t y = 0; y < *h; y++) {
        uint8_t filter = rows[y * stride];
        if (filter != 0 && (filter != 2 || y == 0)) return NULL;
        for (uint32_t x = 0; x < *w * 3; x++) {
            uint8_t above = filter ? rows[(y - 1) * (stride - 1) + x] : 0;
            rows[y * (stride - 1) + x] = (uint8_t)(rows[y * stride + 1 + x] + above);   // moves up by a byte in each row, never over what is still to be read
        }
    }
    return rows;
}

TEST(agent_png_keeps_every_pixel) {
    static uint8_t rgba[300 * 200 * 4];
    Pcg32 random;
    pcg32_seed(&random, 9, 1);
    for (uint32_t round = 0; round < 12; round++) {
        uint32_t w = 1 + pcg32_below(&random, 300);
        uint32_t h = 1 + pcg32_below(&random, 200);
        for (size_t i = 0; i < (size_t)w * h * 4; i++) {
            uint32_t any = pcg32_below(&random, 256), x = (uint32_t)(i / 4 % w), y = (uint32_t)(i / 4 / w);
            rgba[i] = (uint8_t)(round % 4 == 0 ? any : round % 4 == 1 ? 200 : round % 4 == 2 ? x + y * i % 4 : (x / 7 + y / 9) % 2 * 255);
        }
        CHECK(png_room(w, h) <= sizeof file);
        size_t bytes = png_write(rgba, w, h, file);
        CHECK(bytes <= png_room(w, h));
        uint32_t got_w = 0, got_h = 0, different = 0;
        const uint8_t *rgb = read_png(file, bytes, &got_w, &got_h);
        CHECK(rgb && got_w == w && got_h == h);
        for (size_t i = 0; rgb && i < (size_t)w * h * 3; i++) different += rgb[i] != rgba[i / 3 * 4 + i % 3];
        CHECK_EQ(different, 0);
        CHECK(png_is_ours(file, bytes) && !png_is_ours(file, 50) && !png_is_ours(rgba, sizeof rgba));
        if (round == 11) test_digest("agent_png", hash_bytes(HASH_START, file, bytes));
    }
}

static const uint8_t *picture(const char *name, uint32_t *w, uint32_t *h) {
    int64_t n = plat_read_file(path_join(home, "/", name).text, file, sizeof file);
    *w = *h = 0;
    return n > 0 ? read_png(file, (size_t)n, w, h) : NULL;
}
TEST(agent_takes_pictures) {
    if (!begin("pictures")) return;
    write_file("main.lua", GAME);
    write_file("tests/a.play", "10 click 5 5\n40 end\n");
    uint32_t w, h;
    CHECK_EQ(qge("shot @ --cpu"), 0);
    CHECK(says_only("@/.qge/shots/nobody-60.png\nOK tick 60, 960x540, about 700 tokens\n"));
    const uint8_t *rgb = picture(".qge/shots/nobody-60.png", &w, &h);
    CHECK(rgb && w == 960 && h == 540);
    if (rgb) CHECK(rgb[(230 * 960 + 250) * 3] > 200 && rgb[(400 * 960 + 800) * 3] < 100);                                   // paper, and the desk beside it
    CHECK_EQ(qge("shot @ --cpu --input a.play --crop 300,350,400,300 --out @/crop.png"), 0);
    CHECK(says_only("played by @/tests/a.play\n@/crop.png\nOK tick 40, 960x720, about 910 tokens\n"));
    rgb = picture("crop.png", &w, &h);
    CHECK(rgb && w == 960 && h == 720);
    for (uint32_t i = 0; rgb && i < 4; i++) CHECK(rgb[((i / 2 * 700 + 10) * 960 + i % 2 * 900 + 30) * 3] > 200);         // nothing but the card
    CHECK_EQ(qge("shot @ --cpu --input a.play --sheet 0:41:10"), 0);
    CHECK(says_only("played by @/tests/a.play\n@/.qge/shots/a-0-41.png\nOK 5 ticks from 0 to 40, 1535x620, about 1265 tokens\n"));
    CHECK(picture(".qge/shots/a-0-41.png", &w, &h) && w == 1535 && h == 620);
    CHECK_EQ(qge("shot @ --cpu --sheet 0:600:10"), 2);
    CHECK(says("ERROR --sheet 0:600:10 would be 60 pictures, and 12 fit. With a step of 50 they do\n"));
    CHECK_EQ(qge("shot @ --cpu --input a.play --at 99"), 2);
    CHECK(says("ERROR @/tests/a.play is over after tick 40, and tick 99 was asked for. The line `99 end` makes it longer\n"));
    CHECK_EQ(qge("shot @ --cpu --input a.play --sheet 0:100"), 0);                                                            // a sheet shows what there is, and the last tick
    CHECK(says_only("played by @/tests/a.play\n@/.qge/shots/a-0-100.png\nOK 6 ticks from 0 to 40, where it ended, 1536x476, about 935 tokens\n"));
    CHECK(picture(".qge/shots/a-0-100.png", &w, &h) && w == 1536 && h == 476);
    CHECK_EQ(qge("shot @ --cpu --input a.play --sheet 50:100:10"), 1);
    CHECK(says("ERROR @/tests/a.play ended in tick 40, and the first picture was asked for in tick 50\nFAIL no picture was made\n"));
    CHECK_EQ(qge("shot @ --cpu --out @/crop.jpg"), 2);
    write_file("tests/b.lua", "return function(state, tick) return tick >= 30 and \"end\" or \"click 5 5\" end\n");
    CHECK_EQ(qge("shot @ --cpu --bot b.lua --out @/new/bot.png"), 0);                                                         // a folder that is not there
    CHECK(says_only("played by @/tests/b.lua\n@/new/bot.png\nOK tick 31, 960x540, about 700 tokens\n"));
    CHECK_EQ(qge("shot @ --cpu --input tests/b.lua --at 32"), 1);
    CHECK(says_only("played by @/tests/b.lua\nERROR @/tests/b.lua said \"end\" in tick 31, and tick 32 was asked for\nFAIL it ended in tick 31, so there is no picture\n"));
    CHECK_EQ(qge("shot @ --cpu --bot b.lua --sheet 0:300:20 --out @/until.png"), 2);
    CHECK_EQ(qge("shot @ --cpu --bot b.lua --sheet 0:200:20 --out @/until.png"), 0);                                          // 0, 20 and 31
    CHECK(says("OK 3 ticks from 0 to 31, where it ended, "));
    CHECK_EQ(qge("play @ --bot b.lua --out @/until.replay"), 0);
    CHECK_EQ(qge("shot @ --cpu --input @/until.replay --sheet 0:200:20 --out @/until.png"), 0);
    CHECK(says("OK 3 ticks from 0 to 31, where it ended, "));
    CHECK_EQ(qge("state @ --bot b.lua --path state.clicks"), 0);
    CHECK(says_only("played by @/tests/b.lua\nstate.clicks = 15\nOK tick 31, 1 value\n"));
    CHECK_EQ(qge("state @ --bot b.lua --input a.play"), 2);
    end();
}

// ---- a new game ----
// The tests of a game may take minutes. Whoever translates goes on writing meanwhile, and none of it may be lost.
TEST(agent_hears_beside_a_translator) {
    if (!begin("beside")) return;
    char path[600];
    static char text[64 * 1024], raw[4096];
    snprintf(path, sizeof path, "%s/languages/de.txt", home);
    remove(path);
    write_file("main.lua", GAME);
    write_file("tests/a.play", "10 click 5 5\n40 end\n");
    for (int round = 0; round < 3; round++) {              // the file was there before, is new, or was spoiled meanwhile
        if (round == 0) write_file("languages/de.txt", "qge language 1 Deutsch\nQuit = Ende\n");
        else remove(path);
        const Options o = {.folder = home, .words = "de", .ticks = NOT_GIVEN, .diff = NOT_GIVEN, .at = NOT_GIVEN};
        agent_capture(raw, sizeof raw);
        print_start(false);
        Walk *w = walk_open(&o, FOR_PLAY);
        const bool open = w && walk_graphics(w, false) && words_open(w);
        CHECK(open);
        write_file("languages/de.txt", round < 2 ? "qge language 1 Deutsch\nQuit = Ende\nSIGN HERE = HIER\n" : "half a file");
        CHECK(open && words_close(w) == (round < 2));
        if (w) walk_close(w);
        agent_capture(NULL, 0);
        const int64_t n = plat_read_file(path, text, sizeof text - 1);
        text[n > 0 ? n : 0] = 0;
        if (round == 2) { CHECK(strcmp(text, "half a file") == 0 && strstr(raw, "languages/de.txt:1: ")); break; }
        CHECK(strstr(text, "\nSIGN HERE = HIER\n") && strstr(text, "\nQuit = Ende\n") && strstr(text, "\nconnect =\n"));
        CHECK(!strstr(text, "\nSIGN HERE =\n") && !strstr(text, "\nQuit =\n"));
        CHECK_EQ(qge("play @ --words de"), 0);             // and it can still be read
    }
    remove(path);
    snprintf(path, sizeof path, "%s/languages", home);
    plat_delete(path);
    end();
}

// What a translator gets, and what `check` says about what they gave back.
TEST(agent_hears_every_text) {
    if (!begin("languages")) return;
    char path[600];
    snprintf(path, sizeof path, "%s/languages/de.txt", home);
    remove(path);
    write_file("main.lua", GAME);
    write_file("tests/a.play", "10 click 5 5\n40 expect drawn \"clicks 1\"\n40 end\n");
    CHECK_EQ(qge("play @ --words de"), 0);
    CHECK(says("languages/de.txt: ") && says(" 0 not translated yet") == false);
    static char text[64 * 1024];
    int64_t n = plat_read_file(path, text, sizeof text - 1);
    CHECK(n > 0);
    text[n > 0 ? n : 0] = 0;
    CHECK(strncmp(text, "qge language 1 de\n", 18) == 0 && strstr(text, "\nclicks {} =\n") && strstr(text, "\nSIGN HERE =\n") && strstr(text, "\nAda Finch =\n") && strstr(text, "\nconnect =\n") && strstr(text, "\nStart over =\n"));
    CHECK_EQ(qge("play @ --words de"), 0);                 // nothing is new
    CHECK(says(" 0 new, "));
    CHECK_EQ(qge("check @"), 0);
    CHECK(says("texts have no translation yet"));
    write_file("languages/de.txt", "qge language 1 Deutsch\nclicks {} = {} Klicks\nSIGN HERE = HIER ZEICHNEN\n");
    CHECK_EQ(qge("play @"), 0);                            // the test asks for what main.lua writes
    CHECK_EQ(qge("play @ --words de"), 0);
    CHECK_EQ(qge("shot @ --cpu --out @/en.png"), 0);
    uint32_t w, h;
    static uint8_t first[960 * 540 * 3];
    const uint8_t *rgb = picture("en.png", &w, &h);
    CHECK(rgb && w == 960 && h == 540);
    if (rgb) memcpy(first, rgb, sizeof first);
    CHECK_EQ(qge("shot @ --cpu --language de --out @/de.png"), 0);
    rgb = picture("de.png", &w, &h);
    CHECK(rgb && memcmp(first, rgb, sizeof first) != 0);
    CHECK_EQ(qge("shot @ --cpu --language fr"), 1);
    CHECK(says("there is no such language"));
    CHECK_EQ(qge("shot @ --cpu --language ../a"), 2);
    write_file("languages/ja.txt", "qge language 1 Thai\nSIGN HERE = \xE0\xB8\x81\n");      // Japanese needs the cook tool: tools/gates/agent_gate.py
    CHECK_EQ(qge("check @"), 1);
    CHECK(says("languages/ja.txt:2: there is a letter in it that the font does not have"));
    write_file("languages/ja.txt", "qge language 1 Nihongo\nSIGN HERE\n");
    CHECK_EQ(qge("check @"), 1);
    CHECK(says("languages/ja.txt:2: a line has the text as the game writes it"));
    snprintf(path, sizeof path, "%s/languages/ja.txt", home);
    remove(path);
}

// on_start opens another room than the first, so that one still waits when the bot is asked for the first time. It saw an empty one.
TEST(agent_bot_sees_the_room_before_the_next) {
    if (!begin("next room")) return;
    write_file("main.lua", "local hero = {} local g = { scene = 'one', kinds = { hero = hero } } function g.new_state() return { room = 'one' } end\n"
                           "function g.on_start(state) if state.room ~= 'one' then qge.load_scene(state.room) end end return g\n");
    write_file("scenes/one.scene", "qge scene 2\n[thing]\nname = Zoe\nkind = hero\nat = 1 0 0\n");
    write_file("scenes/two.scene", "qge scene 2\n[thing]\nname = Zoe\nkind = hero\nat = 2 0 0\n");
    write_file("tests/bot.lua", "return function(state, tick) local x = qge.find('Zoe').x if tick == 3 then return 'expect room.Zoe.x == ' .. (state.room == 'two' and 2 or 1) .. '; end' end end\n");
    CHECK_EQ(qge("play @ --bot bot.lua"), 0);
    CHECK_EQ(qge("play @ --bot bot.lua --set room=two"), 0);
    CHECK(says("1 expectation, "));
    end();
}

TEST(agent_makes_a_new_game) {
    if (!begin("new")) return;
    CHECK_EQ(qge("new @/game"), 0);                        // ./check agent makes one from every template
    CHECK(says("AGENTS.md    read this first\n") && says("tests/start.play\n"));
    CHECK_EQ(qge("play @/game"), 0);
    CHECK(says("OK 1 test\n"));
    test_digest("agent_empty_template", printed_hash());
    char program[AGENT_PATH] = "";
    CHECK(plat_read_file(path_join(home, "/game/.qge/program", "").text, program, sizeof program - 1) > 0);
    program[strcspn(program, "\n")] = 0;
    CHECK(plat_file_size(program) > 0);                    // and there is a program
    write_file("full/note.txt", "mine");
    CHECK_EQ(qge("new @/full"), 1);
    CHECK(says("ERROR ") && says("FAIL no game was made. Choose another name\n"));
    CHECK(plat_file_size(path_join(home, "/full/main.lua", "").text) < 0);
    CHECK(plat_make_folder(path_join(home, "/nothing yet", "").text));
    end();
}

// A menu on a desk, where there is no room: `qge add` brings it, and the keys, the stick and the mouse all choose in it.
TEST(agent_adds_parts) {
    if (!begin("parts")) return;
    CHECK_EQ(qge("add"), 2);
    CHECK(says("There are film, map, menu, rooms, runner, talk\n"));
    CHECK_EQ(qge("add menu @"), 2);
    CHECK(says("this folder has no main.lua, so it is not a game"));
    CHECK_EQ(qge("new @/game"), 0);
    CHECK_EQ(qge("add ../menu @/game"), 2);
    CHECK_EQ(qge("add nothing @/game"), 2);
    CHECK(says("there is no part nothing. There are film, map, menu, rooms, runner, talk"));
    CHECK_EQ(qge("add talk @/game"), 0);
    CHECK(says("  talk.lua    how to use it stands at its beginning\n  menu.lua    the part above needs it\nOK 2 files."));
    write_file("game/menu.lua", "return 1\n");
    CHECK_EQ(qge("add menu @/game"), 1);
    CHECK(says("it is there already, and nothing was changed"));
    remove(path_join(home, "/game/talk.lua", "").text);
    CHECK_EQ(qge("add talk @/game"), 0);
    CHECK(says("  menu.lua    was there already, and stays as it is\nOK 1 file."));
    remove(path_join(home, "/game/talk.lua", "").text), remove(path_join(home, "/game/menu.lua", "").text), remove(path_join(home, "/game/tests/start.play", "").text);
    CHECK_EQ(qge("add menu @/game"), 0);
    write_file("game/main.lua", "local menu = require \"menu\"\nlocal M = menu { x = 960, y = 400, { id = \"a\", text = \"One\" }, { id = \"b\", text = \"Two\" } }\nlocal game = { docs = {} }\n"
        "function game.new_state() return { menu = M.new(), last = \"\" } end\nfunction game.on_start(state) end\n"
        "function game.on_tick(state, input) state.last = M.tick(state.menu, input, state) or state.last end\nfunction game.on_draw(state) M.draw(state.menu, state) end\nreturn game\n");
    write_file("game/tests/keys.play", "5 move 0 1\n6 move 0 0\n9 press dash\n9 expect state.last == \"b\"\n12 press menu\n12 expect state.last == \"back\"\n20 click 960 430\n21 expect state.last == \"a\"\n21 expect drawn \"Two\"\n");
    CHECK_EQ(qge("play @/game"), 0);
    CHECK(says("4 expectations"));
    end();
}
