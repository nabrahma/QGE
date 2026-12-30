// The parts of `qge add`, each in a game of a few lines: what the player does with keys, wheel and gamepad.
#include "base/test.h"
#include "session/inner.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static void log_line(const char *text) { printf("  %s\n", text); }
typedef struct { Session *s; SimRules rules; InputFrame in; } Game;

static Game open_game(const char *main_lua, const char *const *parts, const char *const (*scenes)[2]) {
    static char texts[4][32 * 1024];
    ScriptFile files[5] = {{"main.lua", main_lua, strlen(main_lua)}};
    uint32_t count = 1;
    for (; parts[count - 1]; count++) {
        char path[100];
        snprintf(path, sizeof path, "kit/parts/%s", parts[count - 1]);
        FILE *f = fopen(path, "rb");
        if (!f) { printf("cannot open %s\n", path); exit(1); }
        files[count] = (ScriptFile){parts[count - 1], texts[count - 1], fread(texts[count - 1], 1, sizeof texts[0], f)};
        fclose(f);
    }
    Game g = {.s = session_create(malloc(session_bytes()), session_bytes(), 0, log_line)};
    if (!g.s) { printf("no session\n"); exit(1); }
    g.rules = session_rules(g.s);
    for (; scenes && (*scenes)[0]; scenes++) CHECK(session_set_scene(g.s, (*scenes)[0], (*scenes)[1], strlen((*scenes)[1])));
    if (!session_load_scripts(g.s, files, count) || !session_start(g.s, 1)) printf("  %s\n", session_error(g.s)), CHECK(false);
    return g;
}
static void close_game(Game *g) {
    session_destroy(g->s);
    free(g->s);
    plat_usual_jumps(false);                                       // the runner's games have one, and the usual keys are those of the whole program
}
static void ticks(Game *g, uint32_t n) {
    for (uint32_t i = 0; i < n; i++)
        if (!g->rules.step(g->s, &g->in)) { printf("  %s\n", session_error(g->s)); CHECK(false); return; }
}
static void hold(Game *g, uint16_t keys, uint32_t n) { g->in.keys = keys, ticks(g, n); }
static void press(Game *g, uint16_t keys) { hold(g, keys, 3), hold(g, 0, 3); }
static void wheel(Game *g, int by) { g->in.buttons = input_buttons(0, by), ticks(g, 1), g->in.buttons = 0, ticks(g, 2); }
static const char *text_in(const Game *g, const char *name) {      // a value in `state`, "" = there is none
    static char text[64 * 1024];
    char line[64];
    session_describe(g->s, text, sizeof text);
    snprintf(line, sizeof line, "\t%s\t", name);
    char *at = strstr(text, line);
    if (!at) return "";
    at += strlen(line);
    at[strcspn(at, "\n")] = 0;
    return at;
}
static float number_in(const Game *g, const char *name) { return strtof(text_in(g, name), NULL); }

#define MENU "local menu = require 'menu' local M = menu { x = 960, y = 300, width = 600, rows = 4, items = function() local l = {} for i = 1, 30 do l[i] = { id = 'day' .. i, text = 'Day ' .. i, off = i == 9 } end return l end } "
static const char DESK_MENU[] = MENU "local g = { docs = {} } function g.new_state() return { menu = M.new(), chosen = '' } end function g.on_start() end "
                                "function g.on_tick(state, input) local id = M.tick(state.menu, input, state) if id then state.chosen = id end end function g.on_draw(state) M.draw(state.menu, state) end return g";
static const char ROOM_MENU[] = MENU "local g = { kinds = {} } function g.new_state() return { menu = M.new(), chosen = '' } end "
                                "function g.on_tick(state, input) local id = M.tick(state.menu, input, state) if id then state.chosen = id end end return g";

TEST(parts_menu_rolls_with_the_wheel) {
    const char *const games[] = {DESK_MENU, ROOM_MENU};
    for (int i = 0; i < 2; i++) {
        Game g = open_game(games[i], (const char *const[]){"menu.lua", NULL}, NULL);
        g.in.cursor_x = 100 * 16, g.in.cursor_y = 100 * 16;        // beside it
        ticks(&g, 5);
        wheel(&g, -1);
        CHECK(number_in(&g, "first") == 1 && number_in(&g, "at") == 2);                      // the chosen line stays in sight
        wheel(&g, -3);
        CHECK(number_in(&g, "first") == 4 && number_in(&g, "at") == 5);
        wheel(&g, -4);
        CHECK(number_in(&g, "first") == 8 && number_in(&g, "at") == 10);                     // the ninth is off
        wheel(&g, -100);
        CHECK(number_in(&g, "first") == 26 && number_in(&g, "at") == 27);
        wheel(&g, 1);
        CHECK(number_in(&g, "first") == 25 && number_in(&g, "at") == 27);
        wheel(&g, 100);
        CHECK(number_in(&g, "first") == 0 && number_in(&g, "at") == 4);
        g.in.cursor_x = 960 * 16, g.in.cursor_y = (300 + 74 + 20) * 16;                      // on the second line: it takes what comes there
        ticks(&g, 3);
        wheel(&g, -2);
        CHECK(number_in(&g, "first") == 2 && number_in(&g, "at") == 4);
        g.in.buttons = BUTTON_LEFT, ticks(&g, 2);
        CHECK(strcmp(text_in(&g, "chosen"), "\"day4\"") == 0);
        close_game(&g);
    }
}

TEST(parts_menu_and_talk_know_the_jump) {
    Game g = open_game(ROOM_MENU, (const char *const[]){"menu.lua", NULL}, NULL);
    ticks(&g, 3);
    press(&g, KEY_JUMP);
    CHECK(strcmp(text_in(&g, "chosen"), "\"day1\"") == 0);
    CHECK(plat_usual_binding(CONTROL_JUMP).keys[0] == 0);          // but a game without a jump does not get one, because its menu knows the word
    close_game(&g);

    static const char TALKS[] = "local talk = require 'talk' local T = talk { { id = 'a', { 'mara', 'You.' }, { 'mara', 'There.' } } } local g = { kinds = {} } function g.new_state() return { talk = T.new() } end "
                                "function g.on_start(state) T.start(state.talk, 'a', state) end function g.on_tick(state, input) T.tick(state.talk, input, state) end return g";
    g = open_game(TALKS, (const char *const[]){"talk.lua", "menu.lua", NULL}, NULL);
    ticks(&g, 20);
    press(&g, KEY_JUMP | KEY_PAD);
    CHECK(strcmp(text_in(&g, "line"), "2") == 0 && plat_usual_binding(CONTROL_JUMP).keys[0] == 0);
    close_game(&g);
}

// The space bar is the lens on a desk, and it is what the box of a talk asks for.
TEST(parts_talk_keeps_the_lens_closed) {
    static const char CODE[] = "local talk = require 'talk' local T = talk { { id = 'a', { 'mara', 'You.' }, { 'mara', 'There.' } } } local g = { docs = {} } function g.new_state() return { talk = T.new() } end "
                               "function g.on_start(state) T.start(state.talk, 'a', state) end function g.on_tick(state, input) T.tick(state.talk, input, state) end function g.on_draw(state) end return g";
    Game g = open_game(CODE, (const char *const[]){"talk.lua", "menu.lua", NULL}, NULL);
    ticks(&g, 20);
    bool seen = false;
    for (int i = 0; i < 2; i++) {
        CHECK(strcmp(text_in(&g, "id"), "\"a\"") == 0);
        g.in.keys = KEY_LENS;
        for (int k = 0; k < 40; k++) ticks(&g, 1), seen |= session_desk(g.s)->lens_on;       // held, also after the last line is gone
        hold(&g, 0, 20);
    }
    CHECK(!seen && strcmp(text_in(&g, "id"), "\"\"") == 0);
    static uint8_t save[SESSION_SAVE_BYTES];
    hold(&g, KEY_LENS, 1);
    CHECK(session_desk(g.s)->lens_on);                             // pressed anew it is the lens again
    const size_t bytes = g.rules.save(g.s, save, sizeof save);
    CHECK(bytes && g.rules.load(g.s, save, bytes) && session_desk(g.s)->lens_on);
    close_game(&g);

    g = open_game(DESK_MENU, (const char *const[]){"menu.lua", NULL}, NULL);
    ticks(&g, 5);
    hold(&g, KEY_LENS, 5);
    CHECK(strcmp(text_in(&g, "chosen"), "\"day1\"") == 0 && !session_desk(g.s)->lens_on);
    close_game(&g);
}

// On a desk nobody remembers what was pressed. That is no mistake, for the game goes on, but it is said.
static uint32_t remarks;
static void count_line(const char *text) { remarks += strncmp(text, "qge: main.lua:2: input:pressed is never true on a desk. Ask input:down", 70) == 0; }
TEST(parts_a_desk_says_that_it_knows_no_press) {
    static const char CODE[] = "local g = { docs = {} } function g.new_state() return { n = 0 } end function g.on_start(state) end function g.on_tick(state, input) state.n = state.n + 1 if state.n < 9 then return end\n"
                               "if input:pressed('use') then state.n = 1000 end end function g.on_draw(state) end return g";
    Game g = open_game(CODE, (const char *const[]){NULL}, NULL);
    g.s->log = count_line;
    remarks = 0;
    ticks(&g, 5);
    CHECK(remarks == 0);
    hold(&g, KEY_USE, 20);
    CHECK(remarks == 1 && number_in(&g, "n") == 25);
    close_game(&g);
}

// `z` of qge.sparks counts from the ground of the world. In a side room, where things stand at any height, a small number there is far
// below them; so the things of these templates begin with their own height.
TEST(parts_sparks_come_from_their_thing) {
    static const char *const FILES[] = {"side/things/crawler", "side/things/gift", "side/things/hero", "pixel/things/crawler", "pixel/things/gift", "pixel/things/hero"};
    static char text[32 * 1024];
    for (size_t i = 0; i < sizeof FILES / sizeof *FILES; i++) {
        char path[100];
        snprintf(path, sizeof path, "kit/templates/%s.lua", FILES[i]);
        FILE *f = fopen(path, "rb");
        const size_t bytes = f ? fread(text, 1, sizeof text - 1, f) : 0;
        if (f) fclose(f);
        text[bytes] = 0;
        uint32_t bursts = 0, right = 0;
        for (const char *at = text; (at = strstr(at, "qge.sparks { at = me, z = ")) != NULL; at++) bursts++, right += strncmp(at + 26, "me.z", 4) == 0;
        CHECK(bursts > 0 && right == bursts);
    }
}

// ---- rooms and runner ----
#define FLOOR "row = ....................\nrow = ....................\nrow = ....................\nrow = ....................\nrow = ....................\nrow = ....................\nrow = ....................\nrow = ....................\nrow = ....................\nrow = ####################\n"
static const char *const ROOMS[][2] = {
    {"one", "qge scene 2\n[scene]\nside = yes\ncamera_follow = Hero\n[land]\nat = 0 0\n" FLOOR "[thing]\nname = Hero\nkind = hero\nat = 5 0 1\n"},
    {"two", "qge scene 2\n[scene]\nside = yes\ncamera_follow = Hero\n[land]\nat = 20 0\n" FLOOR "[thing]\nname = Hero\nkind = hero\nat = 30 0 1\n"},
    {"lift", "qge scene 2\n[scene]\nside = yes\ncamera_follow = Hero\n[land]\nat = 0 0\n" FLOOR "[thing]\nid = 1\nname = Hero\nkind = hero\nat = 4 0 3.2\n[thing]\nid = 2\nkind = lift\nat = 4 0 2\n"},
    {NULL, NULL}};
#define HEROES "local hero = { shape = 'box', size = { 0.6, 1.4, 0.6 }, solid = true } function hero.on_tick(me, state, input) RUN.tick(me, input) end "

TEST(parts_rooms_begin_in_any_room) {
    static const char CODE[] = "local rooms, RUN = require 'rooms', require 'runner' {} local WORLD = rooms { 'one', 'two' } " HEROES
                               "local g = { scene = 'one', kinds = { hero = hero } } function g.new_state() return { world = WORLD.new('two'), waits = 0 } end function g.on_start(state) WORLD.start(state.world) end "
                               "function g.on_tick(state) if WORLD.tick(state.world, qge.find 'Hero') then return end state.waits = state.waits + 1 end return g";
    Game g = open_game(CODE, (const char *const[]){"rooms.lua", "runner.lua", NULL}, ROOMS);
    ticks(&g, 100);
    const World *w = session_world(g.s);
    CHECK(strcmp(text_in(&g, "room"), "\"two\"") == 0 && w->count == 1 && w->things[0].at[0] == 30 && number_in(&g, "dark") == 0 && number_in(&g, "waits") > 80);
    g.in.move_x = -127, ticks(&g, 150);
    CHECK(strcmp(text_in(&g, "room"), "\"one\"") == 0 && w->things[0].at[0] < 20);           // and from there he can walk into the first
    close_game(&g);
}

TEST(parts_runner_keeps_the_speed_of_a_lift) {
    static const char CODE[] = "local RUN = require 'runner' {} " HEROES
                               "local lift = { shape = 'box', size = { 3, 0.4, 0.6 }, solid = true, fixed = true } function lift.on_tick(me, state) me.vx = state.way end "
                               "local g = { scene = 'lift', kinds = { hero = hero, lift = lift } } function g.new_state() return { way = 3 } end return g";
    for (int away = 0; away < 2; away++) {
        Game g = open_game(CODE, (const char *const[]){"runner.lua", NULL}, ROOMS);
        const World *w = session_world(g.s);
        ticks(&g, 60);
        const float beside = w->things[0].at[0] - w->things[1].at[0], x = w->things[0].at[0];
        CHECK(w->things[0].stands_on == 2 && x > 6);
        if (away) g.in.move_x = 127;
        hold(&g, KEY_JUMP, 14);
        CHECK(!w->things[0].stands_on);
        const float vx = w->things[0].velocity[0];
        CHECK(away ? vx > 10.4f && vx < 10.6f : vx > 2.99f && vx < 3.01f);
        hold(&g, 0, 40);
        const float moved = w->things[0].at[0] - w->things[1].at[0] - beside;
        if (!away) CHECK(w->things[0].stands_on == 2 && moved < 0.1f && moved > -0.1f);   // straight up: he comes down where he stood
        g.in.move_x = 0, ticks(&g, 60);
        CHECK(!away || (w->things[0].stands_on == 0 && w->things[0].velocity[0] == 0));       // on the ground nothing of it is left
        close_game(&g);
    }
}

// ---- a new version of the game ----
// Somebody closed the old one in the middle of a room, a talk, a film or a menu. Whoever makes the game has changed all of them since, and then
// what the save names is another one or gone. The part has to go on, or the player never gets out of there.
static void carry(Game *from, Game *to) {
    static uint8_t save[SESSION_SAVE_BYTES];
    const size_t bytes = from->rules.save(from->s, save, sizeof save);
    CHECK(bytes && to->rules.load(to->s, save, bytes));
    to->in.tick = from->in.tick;
    close_game(from);
}
static bool draws_well(Game *g) {
    g->s->picture.view = plat_view(1280, 720), g->s->picture.width = 1280, g->s->picture.height = 720;
    if (script_draw(g->s->script)) return true;
    printf("  %s\n", script_error(g->s->script));
    return false;
}

#define WORLD_OF(names, first, tick) "local rooms, RUN = require 'rooms', require 'runner' {} local WORLD = rooms { " names " } " HEROES \
    "local g = { scene = 'one', kinds = { hero = hero } } function g.new_state() return { world = WORLD.new('" first "'), waits = 0 } end function g.on_start(state) WORLD.start(state.world) end " \
    "function g.on_tick(state) if WORLD.tick(state.world, qge.find 'Hero') then return end state.waits = state.waits + 1 " tick " end function g.on_draw(state) WORLD.draw(state.world) end return g"
TEST(parts_rooms_outlive_a_room) {
    const char *const parts[] = {"rooms.lua", "runner.lua", NULL};
    const char *const left[2][2] = {{"one", ROOMS[0][1]}, {NULL, NULL}};
    for (int when = 0; when < 3; when++) {                         // he stands in the room that goes; is on his way into it; and comes back to its bench
        Game old = open_game(when == 0 ? WORLD_OF("'one', 'two'", "two", "") : when == 1 ? WORLD_OF("'one', 'two'", "one", "if state.waits == 60 then WORLD.go(state.world, 'two', 30, 1) end") :
                             WORLD_OF("'one', 'two'", "two", "if state.waits == 9 then WORLD.rest(state.world, 30, 1) WORLD.go(state.world, 'one', 5, 1) end"), parts, ROOMS);
        ticks(&old, when == 1 ? 74 : 100);
        Game now = open_game(WORLD_OF("'one'", "one", "if state.waits == 100 then WORLD.back(state.world) end"), parts, left);
        carry(&old, &now);
        CHECK(draws_well(&now));
        ticks(&now, 200);
        const World *w = session_world(now.s);
        CHECK(strcmp(text_in(&now, "room"), "\"one\"") == 0 && strcmp(text_in(&now, "to"), "\"\"") == 0 && w->count == 1 && w->things[0].at[0] == 5 && number_in(&now, "waits") > 100);
        close_game(&now);
    }
}

#define TALK_OF(lines) TALK_FROM("a", lines)
#define TALK_FROM(first, lines) "local talk = require 'talk' local T = talk { " lines " } local g = { kinds = {} } function g.new_state() return { talk = T.new(), n = 0, ran = 0 } end " \
    "function g.on_start(state) T.start(state.talk, '" first "', state) end function g.on_tick(state, input) if T.tick(state.talk, input, state) then return end state.n = state.n + 1 end return g"
TEST(parts_talk_outlives_its_lines) {
    static const char *const LATER[] = {
        TALK_FROM("b", "{ id = 'b', { 'mara', 'You.' } }"),               // the talk has another name
        TALK_OF("{ id = 'a', { 'mara', 'You.' } }"),               // it is shorter
        TALK_OF("{ id = 'a', { 'mara', 'You.' }, { 'mara', 'Is it?', answers = { { 'Yes.', go = 'end', run = function(state) state.ran = 1 end } } } }"),       // now one has to answer there
        TALK_OF("{ id = 'a', { 'mara', 'You.' }, { 'mara', run = function(state) state.ran = 1 end } }"),                                          // nothing is said there
    };
    const char *const parts[] = {"talk.lua", "menu.lua", NULL};
    for (size_t i = 0; i < sizeof LATER / sizeof *LATER; i++) {
        for (int asked = 0; asked < 2; asked++) {                  // in a line, and in one where the third answer is chosen
            Game old = open_game(asked ? TALK_OF("{ id = 'a', { 'mara', 'You.' }, { 'mara', 'Well?', answers = { { '1' }, { '2' }, { '3' } } } }") : TALK_OF("{ id = 'a', { 'mara', 'You.' }, { 'mara', 'There.' } }"), parts, NULL);
            ticks(&old, 20);
            press(&old, KEY_LENS);
            ticks(&old, 20);
            if (asked) for (int k = 0; k < 2; k++) old.in.move_y = 127, ticks(&old, 2), old.in.move_y = 0, ticks(&old, 2);
            CHECK(strcmp(text_in(&old, "line"), "2") == 0 && number_in(&old, "at") == (asked ? 3 : 1) && number_in(&old, "n") == 0);
            Game now = open_game(LATER[i], parts, NULL);
            carry(&old, &now);
            ticks(&now, 20);
            press(&now, KEY_LENS);
            CHECK(strcmp(text_in(&now, "id"), "\"\"") == 0 && number_in(&now, "n") > 0 && number_in(&now, "ran") == (i >= 2));
            close_game(&now);
        }
    }
}

#define FILM_OF(steps) "local film = require 'film' local F = film { " steps " } local g = { kinds = {} } function g.new_state() return { film = F.new(), n = 0, ran = 0 } end " \
    "function g.on_start(state) F.start(state.film, state) end function g.on_tick(state, input) if F.tick(state.film, input, state) then return end state.n = state.n + 1 end return g"
TEST(parts_film_outlives_its_steps) {
    static const char *const LATER[] = {
        FILM_OF("{ wait = 5 }"),                                   // it is shorter
        FILM_OF("{ wait = 5 }, { camera = { 1, 1, 1 }, ticks = 20 }, { run = function(state) state.ran = 1 end }"),         // the step he is in is another one
        FILM_OF("{ wait = 5 }, { fade = 1, ticks = 20 }, { run = function(state) state.ran = 1 end }"),
        FILM_OF("{ wait = 5 }, { wait = 5 }, { wait = 5 }, { run = function(state) state.ran = 1 end }"),
    };
    for (size_t i = 0; i < sizeof LATER / sizeof *LATER; i++) {
        for (int was = 0; was < 3; was++) {
            static const char *const OLD[] = {FILM_OF("{ wait = 5 }, { wait = 900 }, { wait = 1 }"), FILM_OF("{ wait = 5 }, { camera = { 4, 1, 1 }, ticks = 900 }, { wait = 1 }"), FILM_OF("{ wait = 5 }, { fade = 1, ticks = 900 }, { wait = 1 }")};
            Game old = open_game(OLD[was], (const char *const[]){"film.lua", NULL}, NULL);
            ticks(&old, 40);
            Game now = open_game(LATER[i], (const char *const[]){"film.lua", NULL}, NULL);
            carry(&old, &now);
            ticks(&now, 60);
            CHECK(number_in(&now, "n") > 0 && number_in(&now, "ran") == (i > 0));
            close_game(&now);
        }
    }
}

#define SETTINGS(lines) "local menu = require 'menu' local M = menu { x = 960, y = 300, " lines " } local g = { kinds = {} } function g.new_state() return { menu = M.new { foes = 5, loud = 9, lines = true }, chosen = '' } end " \
    "function g.on_tick(state, input) local id = M.tick(state.menu, input, state) if id then state.chosen = id end end function g.on_draw(state) M.draw(state.menu, state) end return g"
TEST(parts_menu_outlives_its_choices) {
    static const char *const LATER[] = {
        SETTINGS("{ id = 'foes', text = 'Foes', choices = { 'few', 'many' } }, { id = 'loud', text = 'Loud', from = 0, to = 5 }"),
        SETTINGS("{ id = 'loud', text = 'Loud', choices = { 'yes', 'no' } }, { id = 'foes', text = 'Foes', yes_no = true }, { id = 'lines', text = 'Lines', from = 1, to = 3 }"),
        SETTINGS("{ id = 'lines', text = 'Lines', choices = { 'yes', 'no' } }"),
    };
    for (size_t i = 0; i < sizeof LATER / sizeof *LATER; i++) {
        Game old = open_game(SETTINGS("{ id = 'foes', text = 'Foes', choices = { '1', '2', '3', '4', '5' } }, { id = 'loud', text = 'Loud', from = 0, to = 10 }, { id = 'lines', text = 'Lines', yes_no = true }"), (const char *const[]){"menu.lua", NULL}, NULL);
        ticks(&old, 5);
        for (int k = 0; k < 2; k++) old.in.move_y = 127, ticks(&old, 2), old.in.move_y = 0, ticks(&old, 2);
        CHECK(number_in(&old, "at") == 3 && draws_well(&old));
        Game now = open_game(LATER[i], (const char *const[]){"menu.lua", NULL}, NULL);
        carry(&old, &now);
        CHECK(draws_well(&now));
        ticks(&now, 1);
        CHECK(draws_well(&now));
        for (int k = 0; k < 8; k++) {
            now.in.move_x = k & 1 ? 127 : -127, ticks(&now, 2), now.in.move_x = 0, ticks(&now, 2);
            now.in.move_y = 127, ticks(&now, 2), now.in.move_y = 0, ticks(&now, 2);
            CHECK(draws_well(&now));
        }
        const float foes = number_in(&now, "foes"), loud = number_in(&now, "loud");
        CHECK(i != 0 || (foes >= 1 && foes <= 2 && loud >= 0 && loud <= 5));
        close_game(&now);
    }
}

// Every answer has its `needs`, and none of them fits: the box stayed open for ever, and the game waited with it.
TEST(parts_talk_without_an_answer_goes_on) {
    static const char CODE[] = "local talk = require 'talk' local T = talk { { id = 'a', { 'mara', 'Well?', answers = { { 'Yes.', needs = function(state) return state.rich end }, { 'No.', needs = function(state) return state.rich end } } }, { 'mara', 'As you like.' } } } "
                               "local g = { kinds = {} } function g.new_state() return { rich = %s, talk = T.new() } end function g.on_start(state) T.start(state.talk, 'a', state) end "
                               "function g.on_tick(state, input) T.tick(state.talk, input, state) end function g.on_draw(state) T.draw(state.talk, state) end return g";
    for (int rich = 0; rich < 2; rich++) {
        char code[2048];
        snprintf(code, sizeof code, CODE, rich ? "true" : "false");
        Game g = open_game(code, (const char *const[]){"talk.lua", "menu.lua", NULL}, NULL);
        ticks(&g, 20);
        CHECK(number_in(&g, "line") == 1);
        press(&g, KEY_USE);
        CHECK(number_in(&g, "line") == 2);
        ticks(&g, 30);
        press(&g, KEY_USE);
        CHECK(strcmp(text_in(&g, "id"), "\"\"") == 0);
        close_game(&g);
    }
}

// A game was saved in the middle of a talk, of a film, or in a room, and its next version has none of that any more. It goes on.
static size_t kept_in(Game *g, uint8_t *save) {
    const size_t bytes = g->rules.save(g->s, save, SESSION_SAVE_BYTES);
    CHECK(bytes > 0);
    close_game(g);
    return bytes;
}
TEST(parts_outlive_an_update) {
    static uint8_t save[SESSION_SAVE_BYTES];
    static const char *const LINES[] = {
        "{ id = 'a', { 'mara', 'One.' }, { 'mara', 'Well?', answers = { { 'Yes.', go = 'end' }, { 'No.', go = 'end' } } } }",
        "{ id = 'b', { 'mara', 'Hello.' } }", "{ id = 'a', { 'mara', 'One.' } }", "{ id = 'a', { 'mara', 'One.' }, { 'mara', 'Well?', answers = { { 'Yes.', go = 'end' } } } }", "{ id = 'a', { 'mara', 'One.' }, { 'mara', 'No question.' } }"};
    char code[2048];
    #define TALK "local T = require 'talk' { %s } local g = { kinds = {} } function g.new_state() return { n = 0, talk = T.new() } end function g.on_start(state) T.start(state.talk, '%s', state) end " \
                 "function g.on_tick(state, input) if T.tick(state.talk, input, state) then return end state.n = state.n + 1 end function g.on_draw(state) T.draw(state.talk, state) end return g"
    for (int next = 1; next < 5; next++) {
        snprintf(code, sizeof code, TALK, LINES[0], "a");
        Game g = open_game(code, (const char *const[]){"talk.lua", "menu.lua", NULL}, NULL);
        ticks(&g, 20), press(&g, KEY_USE), ticks(&g, 20);
        g.in.move_y = 127, ticks(&g, 2), g.in.move_y = 0, ticks(&g, 2);                    // "No."
        CHECK(number_in(&g, "line") == 2);
        const size_t bytes = kept_in(&g, save);
        snprintf(code, sizeof code, TALK, LINES[next], next == 1 ? "b" : "a");
        g = open_game(code, (const char *const[]){"talk.lua", "menu.lua", NULL}, NULL);
        CHECK(g.rules.load(g.s, save, bytes));
        for (int i = 0; i < 4; i++) press(&g, KEY_USE), ticks(&g, 20);
        CHECK(number_in(&g, "n") > 0);
        close_game(&g);
    }

    #define FILM "local F = require 'film' { %s } local g = { kinds = {} } function g.new_state() return { n = 0, film = F.new() } end function g.on_start(state) F.start(state.film, state) end " \
                 "function g.on_tick(state, input) if F.tick(state.film, input, state) then return end state.n = state.n + 1 end function g.on_draw(state) F.draw(state.film, state) end return g"
    snprintf(code, sizeof code, FILM, "{ wait = 1 }, { wait = 1 }, { wait = 60, with = true }, { wait = 60 }");
    Game g = open_game(code, (const char *const[]){"film.lua", NULL}, NULL);
    ticks(&g, 20);
    CHECK(number_in(&g, "n") == 0);
    size_t bytes = kept_in(&g, save);
    snprintf(code, sizeof code, FILM, "{ wait = 1 }, { fade = 0 }");
    g = open_game(code, (const char *const[]){"film.lua", NULL}, NULL);
    CHECK(g.rules.load(g.s, save, bytes));
    ticks(&g, 100);
    CHECK(number_in(&g, "n") > 0);
    close_game(&g);

    #define WORLD "local rooms, RUN = require 'rooms', require 'runner' {} local WORLD = rooms { %s } " HEROES \
                  "local g = { scene = 'one', kinds = { hero = hero } } function g.new_state() return { n = 0, world = WORLD.new() } end function g.on_start(state) WORLD.start(state.world) end " \
                  "function g.on_tick(state, input) if WORLD.tick(state.world, qge.find 'Hero') then return end state.n = state.n + 1 if input:down 'use' then WORLD.back(state.world) end %s end return g"
    snprintf(code, sizeof code, WORLD, "'one', 'two'", "if state.n == 5 then WORLD.go(state.world, 'two', 30, 3) elseif state.n == 40 then WORLD.rest(state.world, 30, 3) end");
    g = open_game(code, (const char *const[]){"rooms.lua", "runner.lua", NULL}, ROOMS);
    ticks(&g, 100);
    CHECK(strcmp(text_in(&g, "room"), "\"two\"") == 0);
    bytes = kept_in(&g, save);
    snprintf(code, sizeof code, WORLD, "'one'", "");
    const char *one[2][2] = {{ROOMS[0][0], ROOMS[0][1]}, {NULL, NULL}};
    g = open_game(code, (const char *const[]){"rooms.lua", "runner.lua", NULL}, (const char *const (*)[2])one);
    CHECK(g.rules.load(g.s, save, bytes) && session_load_note(g.s)[0]);
    const float n = number_in(&g, "n");
    ticks(&g, 100);
    CHECK(strcmp(text_in(&g, "room"), "\"one\"") == 0 && number_in(&g, "n") > n + 50);
    hold(&g, KEY_USE, 5);                                          // he falls, and the place where he rested was in the room that is gone
    hold(&g, 0, 60);
    CHECK(strcmp(text_in(&g, "room"), "\"one\"") == 0 && number_in(&g, "dark") == 0);
    close_game(&g);
}
