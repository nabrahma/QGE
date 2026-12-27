// The desk and the real game in samples/switchboard/ together, played by a small robot with a mouse.
#include "base/test.h"
#include "session/session.h"
#include "text/text.h"
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

enum { FILES = 4, FILE_CAP = 32 * 1024, SAVE_BUFFER = 512 * 1024 };
static const char *const NAMES[FILES] = {"docs.lua", "documents/slip.doc", "main.lua", "shift_data.lua"};
static char text[FILES][FILE_CAP];
static ScriptFile files[FILES];

// session_create wants 16-byte alignment, which malloc gives on every system we build for.
static void *aligned_block(size_t bytes) { return malloc(bytes); }
static void free_block(void *p) { free(p); }

static void read_game(void) {
    for (int i = 0; i < FILES; i++) {
        char path[100];
        snprintf(path, sizeof path, "samples/switchboard/%s", NAMES[i]);
        FILE *f = fopen(path, "rb");
        CHECK(f != NULL);
        files[i] = (ScriptFile){NAMES[i], text[i], f ? fread(text[i], 1, FILE_CAP, f) : 0};
        if (f) fclose(f);
    }
}
static Session *open_game(uint64_t seed) {
    Session *s = session_create(aligned_block(session_bytes()), session_bytes(), 0, NULL);
    CHECK(s && session_load_scripts(s, files, FILES));
    CHECK(session_start(s, seed));
    if (session_error(s)[0]) printf("  %s\n", session_error(s));
    return s;
}
static void close_game(Session *s) {
    session_destroy(s);
    free_block(s);
}
static bool one_script(Session *s, const char *code) {
    ScriptFile f = {"main.lua", code, strlen(code)};
    return session_load_scripts(s, &f, 1);
}

// ---- the robot ----
typedef struct {
    Pcg32    r;
    uint32_t tick;
    int      x, y, to_x, to_y, ticks;       // whole canvas units
    uint16_t keys;
    uint32_t held, then, wait;              // buttons now, buttons on arrival, pause after that
    int      wheel;
} Robot;

static void robot_go(Robot *b, int x, int y, int ticks, uint32_t then, int wait) {
    b->to_x = x < 0 ? 0 : x > 1919 ? 1919 : x;
    b->to_y = y < 0 ? 0 : y > 1079 ? 1079 : y;
    b->ticks = ticks;
    b->then = then;
    b->wait = (uint32_t)wait;
}

static InputFrame robot_move(Robot *b) {
    if (b->ticks > 0) {
        b->x += (b->to_x - b->x) / b->ticks;
        b->y += (b->to_y - b->y) / b->ticks;
        if (--b->ticks == 0) b->held |= b->then;
    } else if (b->wait > 0) {
        b->wait--;
        b->held &= ~(uint32_t)BUTTON_RIGHT;
    }
    InputFrame in = {.tick = b->tick++, .cursor_x = (int16_t)(b->x * 16 + b->tick % 16), .cursor_y = (int16_t)(b->y * 16),
                     .buttons = input_buttons(b->held, b->wheel), .keys = b->keys};
    b->wheel = 0;
    return in;
}
static bool robot_idle(const Robot *b) { return b->ticks == 0 && b->wait == 0; }

// A point of a document, in canvas units, wherever its paper lies now.
static bool find_point(const Session *s, const char *doc, int x, int y, int w, int h, int *cx, int *cy) {
    const DeskState *d = session_desk(s);
    for (uint32_t i = 0; i < d->paper_count; i++) {
        const Paper *p = &d->papers[i];
        if (p->doc != hash_name(doc) || p->slide_ticks) continue;
        int64_t dx = x - w / 2, dy = y - h / 2, sine = sin_q15(p->angle), cosine = cos_q15(p->angle);
        *cx = p->x / 16 + (int)((dx * cosine - dy * sine) / 32768);
        *cy = p->y / 16 + (int)((dx * sine + dy * cosine) / 32768);
        return true;
    }
    return false;
}

static void robot_answer(Robot *b, const Session *s, int row) {   // 0 = refuse, as in shift_data.lua
    int x, y;
    b->held = 0;
    b->keys = row ? KEY_CONNECT : KEY_REFUSE;
    if (row ? find_point(s, "directory", 200, 60 + row * 70, 880, 980, &x, &y) : find_point(s, "slip", 310, 220, 620, 300, &x, &y))
        robot_go(b, x, y, 20, BUTTON_RIGHT, 3);
}

// Something a player might do between two calls.
static void robot_fidget(Robot *b, const Session *s) {
    const DeskState *d = session_desk(s);
    b->keys = 0;
    b->held &= BUTTON_LEFT;
    int x = 100 + (int)pcg32_below(&b->r, 1720), y = 100 + (int)pcg32_below(&b->r, 880), ticks = 10 + (int)pcg32_below(&b->r, 80);
    switch (pcg32_below(&b->r, 8)) {
    case 0: case 1:                                                // pick a paper up
        if (d->paper_count && !b->held) {
            const Paper *p = &d->papers[pcg32_below(&b->r, d->paper_count)];
            x = p->x / 16 + (int)pcg32_below(&b->r, 200) - 100;    // one after the other: compilers evaluate arguments in any order
            y = p->y / 16 + (int)pcg32_below(&b->r, 100) - 50;
            robot_go(b, x, y, ticks, BUTTON_LEFT, 5);
        }
        break;
    case 2: robot_go(b, x, y, ticks, 0, 5); break;                 // carry it somewhere, or just look around
    case 3: b->held = 0; b->wait = 40; break;                      // let go and think
    case 4: b->wheel = (int)pcg32_below(&b->r, 5) - 2; b->wait = 3; break;
    case 5: b->keys = KEY_LENS; b->wheel = (int)pcg32_below(&b->r, 9) - 4; robot_go(b, x, y, ticks, 0, 60); break;
    case 6: b->keys = pcg32_below(&b->r, 2) ? KEY_CONNECT : KEY_REFUSE; b->wait = 10; break;
    default:                                                       // ink on the bare desk or on nothing that matters
        if (!b->held && find_point(s, "directory", 440, 20, 880, 980, &x, &y)) robot_go(b, x, y, ticks, BUTTON_RIGHT, 10);
    }
}

// The whole session: fidgeting, and an answer every `pace` ticks. Row 7 is always a wrong answer.
static InputFrame robot_play(Robot *b, const Session *s, uint32_t pace) {
    if (robot_idle(b)) {
        b->held &= ~(uint32_t)BUTTON_RIGHT;
        if (b->tick % pace > pace - 200) robot_answer(b, s, pcg32_below(&b->r, 3) ? (int)pcg32_below(&b->r, 13) : 7);
        else robot_fidget(b, s);
    }
    return robot_move(b);
}

// ---- tests ----
static const int RIGHT_ANSWERS[6] = {1, 4, 2, 12, 0, 3};           // `want` in samples/switchboard/shift_data.lua

static struct { uint32_t paper, stamp, ring; } heard;
static bool step_and_listen(const SimRules *rules, const InputFrame *in) {
    uint32_t names[16];
    bool ok = rules->step(rules->state, in);
    for (uint32_t i = session_take_sounds(rules->state, names, 16); i-- > 0;) {
        heard.paper += names[i] == hash_name("paper");
        heard.stamp += names[i] == hash_name("stamp");
        heard.ring += names[i] == hash_name("ring");
    }
    return ok;
}

static uint64_t play_shift(Session *s, const int *answers, bool save_and_load) {
    static uint8_t bytes[SAVE_BUFFER];
    SimRules rules = session_rules(s);
    Robot b = {.x = 900, .y = 500};
    memset(&heard, 0, sizeof heard);
    for (int call = 0; call < 6; call++) {
        for (int i = 0; i < 40; i++) {                             // the slip slides in
            InputFrame in = robot_move(&b);
            CHECK(step_and_listen(&rules, &in));
        }
        CHECK_EQ(session_desk(s)->paper_count, 2);
        robot_answer(&b, s, answers[call]);
        uint32_t decided = 0;
        while (!robot_idle(&b)) {
            InputFrame in = robot_move(&b);
            CHECK(step_and_listen(&rules, &in));
            if (!decided && session_desk(s)->papers[1].slide_ticks > 0) decided = session_desk(s)->tick;
        }
        CHECK(decided > 0);                                        // the slip leaves at once, as the sign that it counted
        robot_answer(&b, s, 5);                                    // a decision during the slide-away
        for (int i = 0; i < 88; i++) {
            InputFrame in = robot_move(&b);
            CHECK(step_and_listen(&rules, &in));
            // main.lua waits 90 ticks, the one of the stamp included. Then the next slip replaces this one, except after the last call.
            CHECK_EQ(session_desk(s)->paper_count, call == 5 && session_desk(s)->tick - decided >= 89 ? 1 : 2);
        }
        CHECK_EQ(session_desk(s)->papers[session_desk(s)->paper_count - 1].id, call == 5 ? 1 : call + 3);   // it is a new slip
        if (save_and_load) {
            uint64_t before = sim_hash(&rules);
            size_t n = rules.save(s, bytes, sizeof bytes);
            CHECK(n && session_load_scripts(s, files, FILES) && rules.load(s, bytes, n));
            CHECK(sim_hash(&rules) == before);
        }
    }
    return sim_hash(&rules);
}

static DrawList desk_list, lens_list;
static bool drawn(Session *s, const char *want) {                  // did the script's on_draw write this?
    static bool ready;
    static uint8_t memory[16 * 1024 * 1024];
    static Arena arena;
    if (!ready) {
        arena = arena_make(memory, sizeof memory);
        CHECK(draw_list_init(&desk_list, &arena, 16384, 1024, 256) && draw_list_init(&lens_list, &arena, 16384, 1024, 256));
        ready = true;
    }
    session_draw(s, 1, plat_view(1920, 1080), 1920, 1080, 0, 0, &desk_list, &lens_list);
    if (session_error(s)[0]) printf("  %s\n", session_error(s));
    CHECK_EQ(session_error(s)[0], 0);
    return session_drew_text(s, want);
}

TEST(session_plays_a_whole_shift) {
    read_game();
    Session *s = open_game(1);
    CHECK(!drawn(s, "END OF SHIFT"));
    play_shift(s, RIGHT_ANSWERS, false);
    CHECK(drawn(s, "END OF SHIFT") && drawn(s, "Call 6: Tom Reyes 270") && !drawn(s, "should be"));
    CHECK_EQ(heard.ring, 6);
    CHECK_EQ(heard.stamp, 12);                                     // one that counts and one that comes too late, per call
    CHECK_EQ(heard.paper, 0);                                      // this player only stamps
    close_game(s);

    static const int wrong[6] = {1, 5, 2, 12, 7, 3};
    s = open_game(1);
    play_shift(s, wrong, false);
    CHECK(drawn(s, "Call 2: Dr. H. Marr 332   should be Ilse Marr 331"));
    CHECK(drawn(s, "Call 5: June Okafor 428   should be refused"));
    CHECK(!drawn(s, "Call 1: Ada Finch 114   should be"));
    close_game(s);
}

TEST(session_save_reload_load_changes_nothing) {
    read_game();
    Session *a = open_game(5), *b = open_game(5);
    CHECK(play_shift(a, RIGHT_ANSWERS, false) == play_shift(b, RIGHT_ANSWERS, true));
    close_game(a);
    close_game(b);
}

#define DRAWN_GAME(start, stamp, tick, draw)                                                                                        \
    "local g = { stamps = { connect = {} }, docs = { page = { w = 400, h = 300, items = { { region = 'all', value = 7, x = 0, y = 0, w = 400, h = 300 } } } } } " \
    "function g.new_state() return { n = 0 } end function g.on_start(state) " start " end function g.on_stamp(state, stamp) " stamp   \
    " end function g.on_tick(state, input) " tick " end function g.on_draw(state) " draw " end return g"
#define GAME(start, stamp, tick) DRAWN_GAME(start, stamp, tick, "")

TEST(session_undoes_a_failed_tick) {
    Session *s = session_create(aligned_block(session_bytes()), session_bytes(), 0, NULL);
    CHECK(one_script(s, GAME("qge.add_paper('page', 960, 540)", "",
                             "state.n = state.n + 1 if state.n == 5 then qge.add_paper('page', 1, 1) qge.play('ring') qge.random(9) local x = nil; x.y = 1 end")));
    CHECK(session_start(s, 1));
    SimRules rules = session_rules(s);
    InputFrame in = {.cursor_x = 960 * 16, .cursor_y = 540 * 16};
    for (int i = 0; i < 4; i++) CHECK(rules.step(s, &in));
    uint64_t before = sim_hash(&rules);
    in.buttons = BUTTON_LEFT | BUTTON_RIGHT;
    CHECK(!rules.step(s, &in));
    CHECK(session_paused(s) && strstr(session_error(s), "main.lua:1:") && strstr(session_error(s), "nil"));
    CHECK(sim_hash(&rules) == before);                             // no second paper, no stamp, nothing held, same random numbers
    uint32_t sound;
    CHECK_EQ(session_take_sounds(s, &sound, 1), 0);
    CHECK(!rules.step(s, &in));                                    // it stays paused
    CHECK(!one_script(s, "return 5") && session_paused(s));        // also after a bad fix
    CHECK(one_script(s, GAME("", "state.hit = stamp.value", "state.n = state.n + 1")));
    CHECK(!session_paused(s) && !session_error(s)[0]);
    CHECK(sim_hash(&rules) == before);
    CHECK(rules.step(s, &in));
    CHECK_EQ(session_desk(s)->stamp_count, 1);
    close_game(s);
}

TEST(session_repairs_a_failed_start) {
    static const char *const broken[] = {
        GAME("qge.add_paper('page', 960, 540) qge.play('ring') local x = nil; x.y = 1", "", ""),
        GAME("state.n = 0 / 0", "", ""),                           // runs, but such a state cannot be saved
        GAME("qge.add_paper('letter', 1, 1)", "", ""),
    };
    const char *good = GAME("state.n = qge.random(1000) qge.add_paper('page', 960, 540)", "", "state.n = state.n + 1");
    static uint8_t bytes[SAVE_BUFFER];
    Session *right = session_create(aligned_block(session_bytes()), session_bytes(), 0, NULL);
    CHECK(one_script(right, good) && session_start(right, 9));
    SimRules want = session_rules(right);
    for (size_t i = 0; i < sizeof broken / sizeof *broken; i++) {
        Session *s = session_create(aligned_block(session_bytes()), session_bytes(), 0, NULL);
        SimRules rules = session_rules(s);
        CHECK(one_script(s, broken[i]) && !session_start(s, 9));
        CHECK(session_paused(s) && session_error(s)[0]);
        CHECK_EQ(session_desk(s)->paper_count, 0);
        CHECK_EQ(rules.save(s, bytes, sizeof bytes), 0);           // half a start is not a game that can be saved
        CHECK(!one_script(s, broken[i]) && session_paused(s) && session_error(s)[0]);   // saving the file unchanged does not help
        CHECK(one_script(s, good));
        CHECK(!session_paused(s) && !session_error(s)[0]);
        CHECK(sim_hash(&rules) == sim_hash(&want));                // the same game as if the mistake had never been there
        CHECK(rules.step(s, &(InputFrame){0}));
        close_game(s);
    }
    size_t n = want.save(right, bytes, sizeof bytes);              // loading a game is another way out
    Session *s = session_create(aligned_block(session_bytes()), session_bytes(), 0, NULL);
    SimRules rules = session_rules(s);
    CHECK(one_script(s, broken[0]) && !session_start(s, 9));
    CHECK(n && rules.load(s, bytes, n) && !session_paused(s));
    CHECK(rules.step(s, &(InputFrame){0}));
    close_game(s);
    close_game(right);
}

TEST(session_sounds_of_the_hand) {
    Session *s = session_create(aligned_block(session_bytes()), session_bytes(), 0, NULL);
    CHECK(one_script(s, GAME("qge.add_paper('page', 960, 540)", "", "")) && session_start(s, 1));
    SimRules rules = session_rules(s);
    memset(&heard, 0, sizeof heard);
    InputFrame in = {.cursor_x = 960 * 16, .cursor_y = 540 * 16, .buttons = BUTTON_LEFT};
    for (int i = 0; i < 10; i++) CHECK(step_and_listen(&rules, &in));   // picked up once, then held
    CHECK(heard.paper == 1 && heard.stamp == 0);
    in.buttons = BUTTON_RIGHT;
    for (int i = 0; i < 10; i++) CHECK(step_and_listen(&rules, &in));
    CHECK(heard.paper == 1 && heard.stamp == 1);
    in = (InputFrame){.cursor_x = 16, .cursor_y = 16, .buttons = BUTTON_LEFT | BUTTON_RIGHT};
    CHECK(step_and_listen(&rules, &in));                           // on the bare desk
    CHECK(heard.paper == 1 && heard.stamp == 1);
    close_game(s);
}

TEST(session_reports_what_the_desk_refused) {
    Session *s = session_create(aligned_block(session_bytes()), session_bytes(), 0, NULL);
    CHECK(one_script(s, GAME("qge.add_paper('letter', 1, 1)", "", "")));
    CHECK(!session_start(s, 1));
    CHECK(strstr(session_error(s), "main.lua:1:") && strstr(session_error(s), "no document with this name"));
    close_game(s);
}

static int log_lines;
static void count_log(const char *line) { (void)line; log_lines++; }

static uint32_t place_in_picture(uint32_t color, float w) {        // of the first instance like this, from the lowest up; as many as there are = it is missing
    uint32_t i = 0;
    while (i < desk_list.sorted_count && !(desk_list.sorted[i].color == color && (w == 0 || desk_list.sorted[i].w == w))) i++;
    return i;
}
TEST(session_draws_under_and_over_the_papers) {
    Session *s = session_create(aligned_block(session_bytes()), session_bytes(), 0, NULL);
#define LAYERS(stamps) "local g = { " stamps " docs = { page = { w = 401, h = 300 } } } function g.new_state() return {} end function g.on_start() qge.add_paper('page', 300, 300) end " \
        "function g.on_tick() end function g.on_stamp() end function g.on_draw_under() qge.draw_rect(9, 9, 9, 9, 0x112233FF) end function g.on_draw() qge.draw_rect(9, 9, 9, 9, 0x445566FF) end return g"
    CHECK(one_script(s, LAYERS("stamps = { no = { color = 0x010203EB } },")) && session_start(s, 1));
    drawn(s, "");
    const uint32_t under = place_in_picture(0xFF332211, 9), paper = place_in_picture(0xFFCDE3EC, 401), over = place_in_picture(0xFF665544, 9), tag = place_in_picture(0xFF030201, 132);
    CHECK(under < paper && paper < over && over < tag && tag < desk_list.sorted_count);
    CHECK(one_script(s, LAYERS("")));                              // without stamps nothing hangs at the cursor
    drawn(s, "");
    CHECK(place_in_picture(0xFF665544, 9) < desk_list.sorted_count && place_in_picture(0xFF030201, 132) == desk_list.sorted_count);
    close_game(s);
}

// Images of the script lie where it draws them, turned and in their order; one that nobody has is a bright box in its place.
TEST(session_draws_images) {
    Session *s = session_create(aligned_block(session_bytes()), session_bytes(), 0, NULL);
    CHECK(one_script(s, "local g = { docs = {} } function g.new_state() return {} end function g.on_start() end function g.on_tick() end "
                        "function g.on_draw() qge.draw_rect(9, 9, 9, 9, 0x445566FF) qge.draw_image('faces/zoe', 100, 200, 301, 150, { turn = 90 }) "
                        "qge.draw_image('faces/zoe', 100, 200, 302, 150, { color = 0xFFFFFF80 }) qge.draw_rect(9, 9, 8, 9, 0x112233FF) end return g") && session_start(s, 1));
    CHECK(session_wants_pictures(s));
    drawn(s, "");
    const uint32_t first = place_in_picture(0xFF665544, 9), turned = place_in_picture(0xFFF020FF, 301), pale = place_in_picture(0x80F020FF, 302), last = place_in_picture(0xFF332211, 8);
    CHECK(first < turned && turned < pale && pale < last && last < desk_list.sorted_count);
    CHECK(turned < desk_list.sorted_count && desk_list.sorted[turned].x == 100 && desk_list.sorted[turned].y == 200 && desk_list.sorted[turned].h == 150 && desk_list.sorted[turned].angle == 16384);
    close_game(s);
}

// Everything the left hand does, through a whole session: said in the right order, undone after an error, saved in the middle of it.
TEST(session_hears_the_hand) {
#define HAND(tick) "local g = { stamps = { ink = {} }, desk = { color = 0x010203FF, mat = false, areas = { { name = 'counter', x = 0, y = 0, w = 1920, h = 400, small = 0.5 } } },\n" \
        "docs = { page = { w = 400, h = 300, items = { { region = 'yes', x = 0, y = 0, w = 200, h = 300, value = 7 } } } } }\n" \
        "function g.new_state() return { said = '', fail = false } end\n" \
        "function g.on_start(state) state.page = qge.add_paper('page', 960, 200) end\n" \
        "function g.on_stamp(state, stamp) state.said = state.said .. ' stamp ' .. stamp.x end\n" \
        "function g.on_click(state, click) state.said = state.said .. ' click ' .. tostring(click.region) .. ' ' .. click.x .. ' ' .. click.y end\n" \
        "function g.on_drop(state, drop) state.said = state.said .. ' drop ' .. tostring(drop.area) .. ' ' .. drop.x .. ' ' .. drop.y qge.set_text(1, state.fail, '') end\n" \
        "function g.on_tick(state) " tick " end function g.on_draw(state) qge.draw_text(state.said, 0, 0, 30) end return g"
    Session *s = session_create(aligned_block(session_bytes()), session_bytes(), 0, NULL), *other = session_create(aligned_block(session_bytes()), session_bytes(), 0, NULL);
    const char *bad = HAND(""), *good = HAND("if state.fail then state.fail = false end");
    char without[2048];                                            // the same rules without the mistake in on_drop
    snprintf(without, sizeof without, "%s", good);
    memcpy(strstr(without, "qge.set_text(1, state.fail, '')"), "                               ", 31);
    CHECK(one_script(s, bad) && one_script(other, without) && session_start(s, 1) && session_start(other, 2));
    SimRules rules = session_rules(s), twin = session_rules(other);
    static uint8_t bytes[SAVE_BUFFER];
#define HAND_AT(cx, cy, held) CHECK(rules.step(s, &(InputFrame){.cursor_x = (cx) * 16, .cursor_y = (cy) * 16, .buttons = (held)}))
    HAND_AT(910, 200, 0);
    HAND_AT(910, 200, BUTTON_LEFT);
    HAND_AT(910, 200, BUTTON_RIGHT);                               // let go, and stamped in the same tick: the stamp comes first
    CHECK(drawn(s, " stamp 100 click yes 100 150") && place_in_picture(0xFF030201, 1920) < desk_list.sorted_count);
    const Inst *sheet = &desk_list.sorted[place_in_picture(0xFFCDE3EC, 400)];
    CHECK(desk_list.xforms[sheet->xform].m[0] == 0.5f);            // half as large on the counter
    HAND_AT(1000, 900, 0);
    HAND_AT(1000, 900, BUTTON_LEFT);
    HAND_AT(1000, 900, 0);
    CHECK(drawn(s, " click nil 1000 900"));

    HAND_AT(910, 200, BUTTON_LEFT);
    HAND_AT(910, 700, BUTTON_LEFT);
    CHECK_EQ(session_error(s)[0], 0);
    session_draw(s, 1, plat_view(1920, 1080), 1920, 1080, 910 * 16, 700 * 16, &desk_list, &lens_list);
    sheet = &desk_list.sorted[place_in_picture(0xFFCDE3EC, 400)];
    CHECK(desk_list.xforms[sheet->xform].m[0] == 1 && session_desk(s)->papers[0].x == 1010 * 16);                    // large in the hand, held at the same place of the sheet
    size_t n = rules.save(s, bytes, sizeof bytes);
    CHECK(n && twin.load(other, bytes, n) && sim_hash(&twin) == sim_hash(&rules));

    const uint64_t before = sim_hash(&rules);
    const InputFrame up = {.cursor_x = 910 * 16, .cursor_y = 700 * 16};
    CHECK(!rules.step(s, &up) && strstr(session_error(s), "main.lua:7: qge.set_text: field must be a text") && sim_hash(&rules) == before);
    CHECK(one_script(s, without) && rules.step(s, &up) && drawn(s, " drop nil 1010 700"));                           // it is told again
    CHECK(twin.step(other, &up) && sim_hash(&twin) == sim_hash(&rules));
    close_game(s);
    close_game(other);
}

// What the hand did is told before on_tick, so that the rules of a tick know it already.
TEST(session_hears_the_hand_before_on_tick) {
    Session *s = session_create(aligned_block(session_bytes()), session_bytes(), 0, NULL);
    CHECK(one_script(s, "local g = { stamps = { ink = {} }, docs = { page = { w = 400, h = 300 } } }\n"
                        "function g.new_state() return { said = '' } end function g.on_start(state) qge.add_paper('page', 960, 200) end\n"
                        "function g.on_stamp(state) state.said = state.said .. 's' end function g.on_click(state) state.said = state.said .. 'c' end\n"
                        "function g.on_drop(state) state.said = state.said .. 'd' end function g.on_tick(state) state.said = state.said .. '.' end\n"
                        "function g.on_draw(state) qge.draw_text(state.said, 0, 0, 30) end return g") && session_start(s, 1));
    SimRules rules = session_rules(s);
    HAND_AT(960, 200, BUTTON_LEFT);
    HAND_AT(960, 200, BUTTON_RIGHT);
    HAND_AT(960, 200, BUTTON_LEFT);
    HAND_AT(960, 500, BUTTON_LEFT);
    HAND_AT(960, 500, 0);
    CHECK(drawn(s, ".sc...d."));
    close_game(s);
}

static void open_font(void) {
    enum { FONT_CAP = 32 * 1024 * 1024 };
    static _Alignas(16) uint8_t memory[TEXT_ARENA_BYTES];
    void *font = malloc(FONT_CAP);
    Arena arena = arena_make(memory, sizeof memory);
    FILE *f = fopen(QGE_TEST_FONT, "rb");
    size_t bytes = f ? fread(font, 1, FONT_CAP, f) : 0;
    if (f) fclose(f);
    CHECK(bytes && text_init(&arena, font, bytes));
    free(font);                                                    // text_init copied what it needs
}

TEST(session_draws_new_texts_for_hours) {
    open_font();
    Session *s = session_create(aligned_block(session_bytes()), session_bytes(), 0, count_log);
    CHECK(one_script(s, DRAWN_GAME("state.n = 100000", "", "state.n = state.n + 1", "qge.draw_text('Clock ' .. state.n, 100, 100, 30)")));
    CHECK(session_start(s, 1));
    SimRules rules = session_rules(s);
    drawn(s, "Clock");
    uint32_t glyphs = desk_list.inst_count, empty = 0;
    for (int i = 0; i < 3 * TEXT_MAX_RUNS; i++) {                  // every frame has a text that was never there before
        CHECK(rules.step(s, &(InputFrame){0}));
        CHECK(drawn(s, "Clock"));
        if (desk_list.inst_count != glyphs) empty++;
    }
    CHECK_EQ(empty, 0);
    CHECK_EQ(text_stats().refused, 0);

    log_lines = 0;                                                 // more than fits is said once, not every frame
    CHECK(one_script(s, DRAWN_GAME("", "", "", "for i = 1, 1200 do qge.draw_rect(i, i, 10, 10, 0xFF0000FF) end")));
    for (int i = 0; i < 3; i++) drawn(s, "");
    CHECK_EQ(log_lines, 1);
    CHECK(one_script(s, DRAWN_GAME("", "", "", "qge.draw_text(string.rep('a ', 400), 0, 0, 30) for i = 1, 20 do qge.draw_text(string.rep('b ', 400), 0, 0, 30) end")));
    for (int i = 0; i < 3; i++) drawn(s, "a a");
    CHECK_EQ(log_lines, 2);
    close_game(s);
}

static uint32_t letters_of(const DrawList *l, Inst *out, uint32_t cap) {                     // in the colour that the test writes with
    uint32_t n = 0;
    for (uint32_t i = 0; i < l->inst_count; i++)
        if (l->insts[i].kind == K_MSDF && l->insts[i].color == 0xFFBADCFE && n < cap) out[n++] = l->insts[i];
    return n;
}
static bool draws(Session *s, const char *draw) {
    char code[1024];
    snprintf(code, sizeof code, DRAWN_GAME("", "", "", "%s"), draw);
    return one_script(s, code) && session_start(s, 1);
}

// What is in the middle has as much to its left as to its right, every line by itself, and `expect drawn` knows where it lies.
TEST(session_aligns_texts) {
    open_font();
    Session *s = session_create(aligned_block(session_bytes()), session_bytes(), 0, count_log);
    static Inst left[64], now[64];
    static const char *const WORDS[] = {"'left'", "'middle'", "'right'"};
    float height = 0;
    for (int align = 0; align < 3; align++) {
        char draw[200];
        snprintf(draw, sizeof draw, "qge.draw_text('You fell\\nWillow and Moss iii\\n\\nR', 960, 470, 60, 0xFEDCBAFF, %s)", WORDS[align]);
        CHECK(draws(s, draw) && drawn(s, "You fell"));
        const TextRun *all = text_layout("You fell\nWillow and Moss iii\n\nR", 60, 0);
        CHECK(all && all->line_count == 4 && letters_of(&desk_list, now, 64) == all->glyph_count && all->glyph_count < 64);
        height = all->height / 4;
        if (!align) { memcpy(left, now, sizeof left); continue; }
        static const char *const LINES[] = {"You fell", "Willow and Moss iii", "", "R"};
        for (uint32_t n = 0, i = 0; n < 4; n++) {
            const TextRun *line = text_layout(LINES[n], 60, 0);
            const float moved = line->width * (align == 1 ? 0.5f : 1);
            CHECK(n == 2 || moved > 10);
            for (uint32_t k = 0; k < line->glyph_count; k++, i++) {
                const Inst *a = &left[i], *b = &now[i];
                CHECK(fabsf(a->x - moved - b->x) < 0.01f && fabsf(a->y - b->y) < 0.01f && a->w == b->w && memcmp(a->uv, b->uv, sizeof a->uv) == 0);
                CHECK(b->y > 470 + height * ((float)n - 0.5f) && b->y < 470 + height * ((float)n + 1));
            }
        }
    }
    static const struct { const char *call; bool seen; } PLACES[] = {
        {"1919, 470, 60", true}, {"1921, 470, 60", false}, {"-150, 470, 60", true}, {"-300, 470, 60", false},
        {"1921, 470, 60, nil, 'middle'", true}, {"2100, 470, 60, nil, 'middle'", false}, {"-1, 470, 60, nil, 'middle'", true}, {"-200, 470, 60, nil, 'middle'", false},
        {"1921, 470, 60, nil, 'right'", true}, {"2300, 470, 60, nil, 'right'", false}, {"5, 470, 60, nil, 'right'", true}, {"0, 470, 60, nil, 'right'", false},
        {"960, 1081, 60, nil, 'middle'", false}, {"960, -30, 60, nil, 'middle'", true}, {"960, -90, 60, nil, 'middle'", false}, {"960, 470, 60, 0xFFFFFF05, 'middle'", false}};
    for (size_t i = 0; i < sizeof PLACES / sizeof *PLACES; i++) {
        char draw[200];
        snprintf(draw, sizeof draw, "qge.draw_text('You fell', %s)", PLACES[i].call);
        CHECK(draws(s, draw));
        if (drawn(s, "You fell") != PLACES[i].seen) printf("  %s\n", draw), CHECK(!"seen where it is");
    }
    close_game(s);
}

// With a width long lines break, aligned or not, and qge.text_size knows it before anything is drawn.
TEST(session_breaks_long_lines) {
    open_font();
    Session *s = session_create(aligned_block(session_bytes()), session_bytes(), 0, count_log);
    static const char STORY[] = "The door is locked. Somebody whispers behind it, and nobody dares to open.";
    static const char *const WORDS[] = {"'left'", "'middle'", "'right'"};
    static Inst now[128];
    char draw[400];
    const float line = text_layout("x", 32, 0)->height;
    for (int align = 0; align < 3; align++)
        for (int width = 0; width <= 900; width += 300) {
            snprintf(draw, sizeof draw, "qge.draw_text('%s', 960, 100, 32, 0xFEDCBAFF, %s, %d)", STORY, WORDS[align], width);
            CHECK(draws(s, draw) && drawn(s, "whispers"));
            const TextRun *all = text_layout(STORY, 32, (float)width);
            const uint32_t n = letters_of(&desk_list, now, 128);
            CHECK(all && n == all->glyph_count && (all->line_count > 1) == (width && (float)width < text_layout(STORY, 32, 0)->width));
            float left = 1e9f, right = -1e9f, low = 0;
            for (uint32_t i = 0; i < n; i++) {
                left = fminf(left, now[i].x), right = fmaxf(right, now[i].x + now[i].w), low = fmaxf(low, now[i].y + now[i].h);
                if (width) CHECK(now[i].x > 960 - (float)width * 0.5f * (float)align - 4 && now[i].x + now[i].w < 960 + (float)width * (1 - 0.5f * (float)align) + 4);
            }
            CHECK(right - left > all->width - 8 && right - left < all->width + 8 && low > 100 + line * (float)(all->line_count - 1) && low < 100 + line * (float)all->line_count + 4);
        }
    snprintf(draw, sizeof draw, "local w, h = qge.text_size('%s', 32, 300) local all, one = qge.text_size('%s', 32) qge.draw_text(w .. ' ' .. h .. ' ' .. all .. ' ' .. one, 5, 5, 24)", STORY, STORY);
    CHECK(draws(s, draw));
    const TextRun *a = text_layout(STORY, 32, 300);
    char want[80];
    int at = snprintf(want, sizeof want, "%d %d ", (int)ceilf(a->width), (int)ceilf(a->height));
    a = text_layout(STORY, 32, 0);
    snprintf(want + at, sizeof want - (size_t)at, "%d %d", (int)ceilf(a->width), (int)ceilf(a->height));
    if (!drawn(s, want)) printf("  wanted %s\n", want), CHECK(!"the size of a text");
    // Words that come one after the other stand where they will stand when all are there.
    static Inst whole[128];
    snprintf(draw, sizeof draw, "qge.draw_text('%s', 960, 100, 32, nil, 'middle', 300, 100)", STORY);
    CHECK(draws(s, draw));
    const uint32_t letters = letters_of(&desk_list, whole, 128);
    for (int part = 0; part <= 4; part++) {
        snprintf(draw, sizeof draw, "qge.draw_text('%s', 960, 100, 32, nil, 'middle', 300, %d)", STORY, part * 25);
        CHECK(draws(s, draw));
        const uint32_t some = letters_of(&desk_list, now, 128);
        CHECK(some + 6 > letters * (uint32_t)part / 4 && some < letters * (uint32_t)part / 4 + 6 && memcmp(now, whole, some * sizeof *now) == 0);
    }
    // However many others were measured in the same picture, and whatever is drawn after them.
    snprintf(draw, sizeof draw, "for i = 1, 9000 do qge.text_size('number ' .. i, 24) end local w, h = qge.text_size('%s', 32) qge.draw_text(w .. ' by ' .. h, 5, 5, 24)", STORY);
    CHECK(draws(s, draw));
    a = text_layout(STORY, 32, 0);
    snprintf(want, sizeof want, "%d by %d", (int)ceilf(a->width), (int)ceilf(a->height));
    if (!drawn(s, want)) printf("  wanted %s\n", want), CHECK(!"the size of the last of many texts");
    // `expect drawn` knows that the broken text reaches down into the picture, and that it is not as wide as in one line.
    static const struct { const char *call; bool seen; } PLACES[] = {{"100, -60, 32, nil, 'left', 300", true}, {"100, -60, 32", false}, {"2100, 100, 32, nil, 'middle', 300", false}, {"2100, 100, 32, nil, 'middle'", true}};
    for (size_t i = 0; i < sizeof PLACES / sizeof *PLACES; i++) {
        snprintf(draw, sizeof draw, "qge.draw_text('%s', %s)", STORY, PLACES[i].call);
        CHECK(draws(s, draw));
        if (drawn(s, "whispers") != PLACES[i].seen) printf("  %s\n", draw), CHECK(!"seen where it is");
    }
    close_game(s);
}

// What a paused game shows stays where it is, whatever the time between two ticks does.
TEST(session_paused_picture_stands_still) {
    Session *s = session_create(aligned_block(session_bytes()), session_bytes(), 0, NULL);
    CHECK(one_script(s, GAME("state.id = qge.add_paper('page', 200, 200) qge.slide_paper(state.id, 1600, 800, 60)", "",
                             "state.n = state.n + 1 if state.n == 10 then error('stop') end")));
    CHECK(session_start(s, 1));
    SimRules rules = session_rules(s);
    drawn(s, "");
    for (int i = 0; i < 9; i++) CHECK(rules.step(s, &(InputFrame){0}));
    CHECK(!rules.step(s, &(InputFrame){0}) && session_paused(s));
    static Xform first[64];
    for (int i = 0; i <= 8; i++) {
        session_draw(s, (float)i / 8, plat_view(1920, 1080), 1920, 1080, 0, 0, &desk_list, &lens_list);
        CHECK(desk_list.xform_count > 1 && desk_list.xform_count <= 64);
        if (i == 0) memcpy(first, desk_list.xforms, desk_list.xform_count * sizeof *first);
        CHECK(memcmp(first, desk_list.xforms, desk_list.xform_count * sizeof *first) == 0);
    }
    close_game(s);
}

TEST(session_load_is_all_or_nothing) {
    static uint8_t a[SAVE_BUFFER], b[SAVE_BUFFER];
    read_game();
    Session *s = open_game(3);
    SimRules rules = session_rules(s);
    Robot bot = {.x = 500, .y = 500};
    pcg32_seed(&bot.r, 1, 1);
    for (int i = 0; i < 2000; i++) {
        InputFrame in = robot_play(&bot, s, 700);
        CHECK(rules.step(s, &in));
    }
    size_t n = rules.save(s, a, sizeof a);
    uint64_t hash = sim_hash(&rules);
    CHECK(n > 8);
    for (size_t i = 0; i < n; i++) CHECK(!rules.load(s, a, i));
    CHECK(sim_hash(&rules) == hash);
    uint32_t accepted = 0;
    for (int i = 0; i < 3000; i++) {
        memcpy(b, a, n);
        const uint32_t at = pcg32_below(&bot.r, (uint32_t)n), bit = pcg32_below(&bot.r, 8);
        b[at] ^= (uint8_t)(1u << bit);
        if (!rules.load(s, b, n)) continue;
        accepted++;
        InputFrame in = robot_play(&bot, s, 700);
        if (!rules.step(s, &in)) CHECK(session_paused(s));         // a changed phase name may confuse the game, never the engine
        CHECK(rules.load(s, a, n));
    }
    CHECK(accepted < 3000);
    CHECK(sim_hash(&rules) == hash);
    close_game(s);
}

// `engine_tests --filter=session_recording --ticks=108000 --write=1` makes the 30-minute session for ./check slice.
TEST(session_recording_replays) {
    uint32_t ticks = (uint32_t)test_option("ticks", 6000), pace = ticks / 7;
    size_t cap = 64 + SAVE_BUFFER + (size_t)ticks * 32;
    uint8_t *file = malloc(cap);
    read_game();
    Session *s = open_game(77), *again = open_game(1);
    SimRules rules = session_rules(s), other = session_rules(again);
    Robot bot = {.x = 500, .y = 500};
    pcg32_seed(&bot.r, 7, 7);
    ReplayWriter w;
    replay_begin(&w, file, cap);
    CHECK(replay_segment(&w, &rules, 77));
    for (uint32_t i = 0; i < ticks; i++) {
        InputFrame in = robot_play(&bot, s, pace);
        CHECK(rules.step(s, &in));
        CHECK(replay_tick(&w, &rules, &in));
    }
    size_t n = replay_end(&w, &rules);
    CHECK(n > 0);
    CHECK(session_desk(s)->stamp_count > 0);
    ReplayResult r = replay_verify(file, n, &other);
    CHECK(r.ok && r.ticks == ticks);
    if (!r.ok) printf("  %s\n", r.message);
    CHECK(drawn(s, "END OF SHIFT"));                               // six calls were answered on the way
    test_digest("session_recording", sim_hash(&rules));
    if (test_option("write", 0)) {
        FILE *f = fopen("build/recorded.replay", "wb");
        CHECK(f && fwrite(file, 1, n, f) == n);
        if (f) fclose(f);
    }
    CHECK(one_script(again, GAME("", "", "state.n = 1")));
    CHECK(!replay_verify(file, n, &other).ok);                     // other rules do not give the same game
    free(file);
    close_game(s);
    close_game(again);
}

static int ink_said;
static void hear_ink(const char *line) { ink_said += strstr(line, "new ones leave no ink") != NULL; }
TEST(session_says_that_there_is_no_ink) {                          // a bored player stamps the rule book
    Session *s = session_create(aligned_block(session_bytes()), session_bytes(), 0, hear_ink);
    CHECK(s && one_script(s, "local g = { docs = { p = { w = 600, h = 600, items = {} } }, stamps = { yes = { text = 'YES' } } }\n"
                             "function g.new_state() return { n = 0 } end\nfunction g.on_tick() end\nfunction g.on_draw() end\nfunction g.on_start() qge.add_paper('p', 960, 540) end\n"
                             "function g.on_stamp(state) state.n = state.n + 1 end\nreturn g") && session_start(s, 1));
    const SimRules rules = session_rules(s);
    ink_said = 0;
    for (uint32_t i = 0; i < 2 * 256; i++) CHECK(rules.step(s, &(InputFrame){.tick = i, .cursor_x = 960 * 16, .cursor_y = 540 * 16, .buttons = i % 2 ? BUTTON_RIGHT : 0}));
    CHECK(session_desk(s)->stamp_count == MAX_STAMPS && ink_said == 0);
    for (uint32_t i = 0; i < 20; i++) CHECK(rules.step(s, &(InputFrame){.tick = i, .cursor_x = 960 * 16, .cursor_y = 540 * 16, .buttons = i % 2 ? BUTTON_RIGHT : 0}));
    CHECK(session_desk(s)->stamps_refused == 10);
    CHECK_EQ(ink_said, 1);
    close_game(s);
}
