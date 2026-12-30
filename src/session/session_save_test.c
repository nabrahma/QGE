// Saved games and what became of the game since: files of older versions of QGE, a table with other properties, rooms and kinds that
// are gone, fields that are new, and starting over.
#include "base/test.h"
#include "session/inner.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

enum { TEXT_CAP = 16 * 1024 };
static uint8_t save[SESSION_SAVE_BYTES], again[SESSION_SAVE_BYTES];
static char said[4096];                                            // everything the log heard

static void hear(const char *text) {
    const size_t used = strlen(said);
    snprintf(said + used, sizeof said - used, "%s\n", text);
}
static size_t read_file(const char *path, void *out, size_t cap) {
    FILE *f = fopen(path, "rb");
    if (!f) { printf("  cannot open %s\n", path); return 0; }
    const size_t bytes = fread(out, 1, cap, f);
    fclose(f);
    return bytes;
}
static Session *new_session(void) {
    Session *s = session_create(malloc(session_bytes()), session_bytes(), 0, hear);
    if (!s) { printf("no session\n"); exit(1); }
    said[0] = 0;
    return s;
}
static void free_session(Session *s) {
    session_destroy(s);
    free(s);
}
static bool good(const Session *s) {
    if (!session_error(s)[0]) return true;
    printf("  %s\n", session_error(s));
    return false;
}
static bool game(Session *s, const char *code) { return session_load_scripts(s, &(ScriptFile){"main.lua", code, strlen(code)}, 1); }
static bool scene(Session *s, const char *name, const char *text) { return session_set_scene(s, name, text, strlen(text)); }

// ---- files that older versions wrote ----
static Session *old_game(const char *name) {
    static char code[TEXT_CAP], hall[TEXT_CAP];
    char path[100];
    snprintf(path, sizeof path, "tests/saves/%s.lua", name);
    code[read_file(path, code, sizeof code - 1)] = 0;
    hall[read_file("tests/saves/hall.scene", hall, sizeof hall - 1)] = 0;
    Session *s = new_session();
    CHECK(scene(s, "hall", hall) && game(s, code) && good(s) && session_start(s, 7) && good(s));
    return s;
}

// `engine_tests --filter=session_save_files_are_written --write=2` made desk-2.qgs and room-2.qgs, and =3 those with marks. The files that are there stay for ever.
TEST(session_save_files_are_written) {
    static const char *const GAMES[] = {"desk", "room"};
    const int number = (int)test_option("write", 0);
    for (int i = 0; number && i < 2; i++) {
        Session *s = old_game(GAMES[i]);
        const SimRules rules = session_rules(s);
        for (uint32_t t = 0; t < 100; t++) CHECK(rules.step(s, &(InputFrame){.tick = t}) && good(s));
        const size_t bytes = rules.save(s, save, sizeof save);
        char path[100];
        snprintf(path, sizeof path, "tests/saves/%s-%d.qgs", GAMES[i], number);
        FILE *f = fopen(path, "wbx");                              // never over one that is there
        CHECK(f && bytes && fwrite(save, 1, bytes, f) == bytes);
        if (f) fclose(f);
        static char text[TEXT_CAP];
        session_describe(s, text, sizeof text);
        printf("  %s: %zu bytes, hash %016llx\n%s", path, bytes, (unsigned long long)sim_hash(&rules), text);
        free_session(s);
    }
}

static bool has_line(Session *s, const char *line) {               // of session_describe, such as "1\tcoins\t7\n"
    static char text[64 * 1024];
    session_describe(s, text, sizeof text);
    if (strstr(text, line)) return true;
    printf("  there is no %s  in\n%s", line, text);
    return false;
}
static size_t save_of(Session *s) {
    const SimRules rules = session_rules(s);
    return rules.save(s, save, sizeof save);
}
static bool load(Session *s, const void *bytes, size_t count) {
    const SimRules rules = session_rules(s);
    return rules.load(s, bytes, count);
}
static bool steps(Session *s, uint32_t count) {
    const SimRules rules = session_rules(s);
    for (uint32_t t = 0; t < count; t++) if (!rules.step(s, &(InputFrame){.tick = t}) || !good(s)) return false;
    return true;
}
static uint64_t hash_of(Session *s) {
    const SimRules rules = session_rules(s);
    return sim_hash(&rules);
}

TEST(session_reads_the_files_of_every_version) {
    static uint8_t file[2][64 * 1024];
    for (int i = 0; i < 2; i++) {
        const char *const name = i ? "room" : "desk";
        Session *s = old_game(name);
        uint64_t first = 0;
        for (int version = 1; version <= 3; version++) {
            char path[100];
            SaveInfo info;
            snprintf(path, sizeof path, "tests/saves/%s-%d.qgs", name, version);
            const size_t bytes = read_file(path, file[0], sizeof file[0]);
            CHECK(bytes && load(s, file[0], bytes) && good(s) && !session_paused(s));
            CHECK(has_line(s, "1\tticks\t100\n") && has_line(s, "1\tdice\t354\n") && has_line(s, "0\tmusic\t\"rain\"\n"));
            CHECK(i ? has_line(s, "1\tcoins\t1\n") && has_line(s, "2\thall\ttrue\n") && has_line(s, "1\tlast\ta thing that is gone\n") : has_line(s, "3\tword\t\"bread\"\n") && has_line(s, "2\tsmith\tfalse\n") && !session_desk(s)->press.flags && session_desk(s)->paper_count == 1);
            CHECK(session_save_info(file[0], bytes, &info) && info.ticks == 100 && !info.kept && strcmp(info.room, version >= 2 && i ? "hall" : "") == 0);
            // Version 1 had no names of the properties. When there are new ones, its room is entered again, and what follows is only true until then.
            CHECK(version == 1 || !session_load_note(s)[0]);
            if (!session_load_note(s)[0]) {
                CHECK(!i || (session_world(s)->count == 3 && session_world(s)->land.w == 20 && session_world(s)->camera.shake_left == 100 && has_line(s, "3\t[2]\t\"lamp\"\n") && has_line(s, "2\tworth\t5\n")));
                if (version == 1) first = hash_of(s);
                else CHECK(!first || hash_of(s) == first);
            }
            CHECK(steps(s, 150) && has_line(s, "1\tticks\t250\n"));
            const size_t now = save_of(s);                         // from here on it is one of today
            const uint64_t hash = hash_of(s);
            CHECK(now && session_start(s, 1) && load(s, save, now) && hash_of(s) == hash);
        }
        free_session(s);
    }
}

// ---- the room is lost, and nothing else ----
#define HOUSE(more, spawn) "local hero = { solid = true, radius = 0.4 } function hero.on_spawn(me, state) state.spawned = state.spawned + 1 me.bag = { 1, 2 } " spawn " end " \
    "local g = { scene = 'hall', kinds = { hero = hero } } function g.new_state() return { spawned = 0, coins = 0, list = { 5, 6 }, deep = { word = 'lamp' } } end " \
    "function g.on_tick(state, input) state.coins = state.coins + 1 if state.coins == 5 then state.hall_hero = qge.things('hero')[1] state.deep.hero = state.hall_hero qge.load_scene('cellar') end " \
    "if state.coins == 10 then state.hero = qge.things('hero')[1] state.hero.gold = 7 qge.music('drip') state.kinds = #qge.things('hero') end end " more " return g"
static const char HALL[] = "qge scene 2\n[thing]\nkind = hero\nname = Hall\n", CELLAR[] = "qge scene 2\n[thing]\nkind = hero\nat = 2 0 0\n[thing]\nkind = hero\nat = 5 0 0\nname = Second\n";

static uint8_t *world_part(size_t *bytes) {                        // of `save`
    uint32_t head[4];
    memcpy(head, save, sizeof head);
    *bytes = head[2];
    return save + 16 + head[1];
}
static Session *in_the_cellar(void) {
    Session *s = new_session();
    CHECK(scene(s, "hall", HALL) && scene(s, "cellar", CELLAR) && game(s, HOUSE("", "")) && session_start(s, 5) && steps(s, 20) && session_world(s)->count == 2);
    return s;
}
static bool state_is_back(Session *s) {
    return has_line(s, "1\tcoins\t20\n") && has_line(s, "2\t[2]\t6\n") && has_line(s, "2\tword\t\"lamp\"\n") && has_line(s, "0\tmusic\t\"drip\"\n") &&
           has_line(s, "1\thero\ta thing that is gone\n") && has_line(s, "1\thall_hero\ta thing that is gone\n") && has_line(s, "2\thero\ta thing that is gone\n");
}

TEST(session_state_outlives_its_room) {
    Session *s = in_the_cellar();
    size_t part;
    const size_t bytes = save_of(s);
    CHECK(bytes && load(s, save, bytes) && !session_load_note(s)[0] && has_line(s, "1\thero\thero 1\n"));
    memcpy(again, save, bytes);

    // Nobody can read the world: he is in the cellar again, as its scene says, and has all he had.
    world_part(&part)[9] ^= 1;
    for (int start = 0; start < 2; start++) {                      // into a game that runs, and into a program that has just begun
        Session *other = start ? s : new_session();
        CHECK(scene(other, "hall", HALL) && scene(other, "cellar", CELLAR) && game(other, HOUSE("", "")));
        said[0] = 0;
        CHECK(load(other, save, bytes) && good(other) && state_is_back(other) && strcmp(session_load_note(other), SESSION_NOTE_AGAIN) == 0 && strstr(said, "begins anew"));
        CHECK(session_world(other)->count == 2 && session_world(other)->tick == 0 && strcmp(session_world(other)->things[1].name, "Second") == 0 && has_line(other, "1\tspawned\t5\n"));
        CHECK(steps(other, 30) && has_line(other, "1\tcoins\t50\n"));
        const uint64_t hash = hash_of(other);                      // what became of it can be saved
        static uint8_t third[SESSION_SAVE_BYTES];
        const SimRules rules = session_rules(other);
        const size_t now = rules.save(other, third, sizeof third);
        CHECK(now && load(other, third, now) && !session_load_note(other)[0] && hash_of(other) == hash);
        if (!start) free_session(other);
    }

    // The cellar is gone from the game: the first room, whether the world can be read or not.
    for (int lost = 0; lost < 2; lost++) {
        Session *other = new_session();
        CHECK(scene(other, "hall", HALL) && game(other, HOUSE("", "")) && load(other, lost ? save : again, bytes) && good(other));
        CHECK(state_is_back(other) && strcmp(session_load_note(other), SESSION_NOTE_FIRST) == 0 && session_world(other)->count == 1 && strcmp(session_world(other)->things[0].name, "Hall") == 0);
        CHECK(steps(other, 30));
        CHECK(session_start(other, 1) && !session_load_note(other)[0]);
        // The first one is gone, too: then there is nothing to go on with, and nothing has changed.
        free_session(other);
        other = new_session();
        CHECK(scene(other, "attic", HALL) && game(other, HOUSE("g.scene = 'attic'", "")) && session_start(other, 2) && steps(other, 3));
        CHECK(game(other, HOUSE("g.scene = 'gone'", "")));
        const uint64_t before = hash_of(other);
        CHECK(!load(other, lost ? save : again, bytes) && hash_of(other) == before && !session_load_note(other)[0] && steps(other, 1));
        free_session(other);
    }

    // The cellar of today has a mistake: the first room. When that one has it, too, the save cannot be used.
    CHECK(game(s, HOUSE("", "if me.name == 'Second' then qge.play('bang') qge.achieve('x') error('no') end")) && session_start(s, 1) && steps(s, 2));
    said[0] = 0;
    CHECK(load(s, save, bytes) && state_is_back(s) && strcmp(session_load_note(s), SESSION_NOTE_FIRST) == 0 && has_line(s, "1\tspawned\t4\n"));
    CHECK(strstr(said, "the saved game cannot be used: main.lua:1:") != NULL);
    CHECK(session_start(s, 1) && steps(s, 2) && game(s, HOUSE("", "error('no')")));
    const uint64_t before = hash_of(s);
    CHECK(!load(s, save, bytes) && hash_of(s) == before && session_world(s)->count == 1 && steps(s, 2));
    free_session(s);

    // A file of version 1 whose table of properties was another one: it does not know its room by name.
    s = old_game("room");
    const size_t old = read_file("tests/saves/room-1.qgs", save, sizeof save);
    world_part(&part)[8] ^= 1;
    CHECK(load(s, save, old) && strcmp(session_load_note(s), SESSION_NOTE_FIRST) == 0 && has_line(s, "1\tcoins\t1\n") && has_line(s, "1\tticks\t100\n") && session_world(s)->count == 4 && steps(s, 60));
    free_session(s);
}

// qge.load_scene was asked for, and the program ended before the next tick.
TEST(session_saves_the_way_to_the_next_room) {
    static const char CODE[] = "local g = { scene = 'hall', kinds = { hero = {} } } function g.new_state() return { n = 0 } end function g.on_start(state) qge.load_scene('cellar') end function g.on_tick(state) state.n = state.n + 1 end return g";
    Session *s = new_session(), *other = new_session();
    CHECK(scene(s, "hall", HALL) && scene(s, "cellar", CELLAR) && game(s, CODE) && session_start(s, 1));
    size_t part;
    const size_t bytes = save_of(s);
    CHECK(session_world(s)->count == 1 && load(s, save, bytes) && !session_load_note(s)[0] && session_world(s)->count == 1 && steps(s, 1) && session_world(s)->count == 2);
    CHECK(scene(other, "hall", HALL) && game(other, CODE) && load(other, save, bytes) && strcmp(session_load_note(other), SESSION_NOTE_FIRST) == 0 && session_world(other)->count == 1 && steps(other, 3));
    world_part(&part)[9] ^= 1;
    CHECK(load(s, save, bytes) && strcmp(session_load_note(s), SESSION_NOTE_AGAIN) == 0 && session_world(s)->count == 2 && steps(s, 3));
    free_session(s);
    free_session(other);
}

TEST(session_says_which_kinds_are_gone) {
    static const char WITH[] = "local g = { scene = 'cellar', kinds = { hero = {}, imp = {} } } function g.new_state() return {} end function g.on_tick() end return g";
    static const char LESS[] = "local g = { scene = 'cellar', kinds = { imp = {} } } function g.new_state() return {} end function g.on_tick() end return g";
    Session *s = new_session(), *other = new_session();
    CHECK(scene(s, "cellar", CELLAR) && game(s, WITH) && session_start(s, 1) && scene(other, "cellar", CELLAR) && game(other, LESS));
    const size_t bytes = save_of(s);
    said[0] = 0;
    CHECK(load(other, save, bytes) && load(other, save, bytes) && !session_load_note(other)[0]);
    CHECK(strcmp(said, "qge: the saved room has 2 things of the kind 'hero', and main.lua has no such kind any more. They stand still\n") == 0);
    CHECK(steps(other, 5) && session_world(other)->count == 2);
    free_session(s);
    free_session(other);
}

// What a kind gives belongs to the game and not to the save: a picture that has another name now, a body that another number fits better. As when the
// script is loaded again while the game runs. What the scene, a script or the room itself has said stays.
TEST(session_things_have_the_kinds_of_today) {
#define LOOKS(kind) "local hero = { " kind " } function hero.on_spawn(me) if me.name == 'Second' then me.tint = 0x11223344 me.radius = 0.3 end end local g = { scene = 'cellar', kinds = { hero = hero } } " \
    "function g.new_state() return { n = 0 } end function g.on_tick(state) state.n = state.n + 1 if state.n == 5 then qge.things('hero')[1].vx = 3 qge.things('hero')[1].flash_ticks = 100 end end return g"
    Session *s = new_session(), *other = new_session();
    CHECK(scene(s, "cellar", CELLAR) && scene(other, "cellar", CELLAR));
    CHECK(game(s, LOOKS("model = 'hero', radius = 0.5, solid = true, tint = 0xFF0000FF, turn = 20, clip = 'stand', glow = 2")) && session_start(s, 1) && steps(s, 30));
    const size_t bytes = save_of(s);
    const uint64_t hash = hash_of(s);
    CHECK(load(s, save, bytes) && hash_of(s) == hash);             // of the same game nothing is another
    CHECK(game(other, LOOKS("model = 'hero_new', radius = 0.8, tint = 0x00FF00FF, turn = 70, clip = 'rest', weight = 5")) && load(other, save, bytes) && !session_load_note(other)[0]);
    const World *w = session_world(other);
    const Thing *one = &w->things[0], *two = &w->things[1];
    CHECK(strcmp(one->model, "hero_new") == 0 && strcmp(two->model, "hero_new") == 0 && one->radius == 0.8f && w->bodies[0].radius == 0.8f && !one->solid && one->weight == 5 && one->glow == 0 && strcmp(one->clip, "rest") == 0);
    CHECK(one->tint == 0x00FF00FF && two->tint == 0x11223344 && two->radius == 0.3f);
    CHECK(one->turn == 20 && one->velocity[0] == 3 && one->flash_ticks == session_world(s)->things[0].flash_ticks && one->at[0] == session_world(s)->things[0].at[0]);
    CHECK(steps(other, 60));

    // The kind is gone and the game makes something else of the thing: nothing of the gone kind stays, or the next load would take it away.
    static const char LATER[] = "local g = { scene = 'cellar', kinds = { imp = { radius = 0.7 } } } function g.new_state() return { n = 0 } end function g.on_tick(state) state.n = state.n + 1 if state.n == 35 then for _, t in ipairs(qge.things()) do t.kind = 'imp' end end end return g";
    CHECK(game(other, LATER) && load(other, save, bytes) && strcmp(one->model, "hero") == 0 && steps(other, 10) && one->model[0] == 0 && !one->solid && one->radius == 0.7f && two->tint == 0x11223344);
    const uint64_t now = hash_of(other);
    const size_t second = save_of(other);
    CHECK(second && load(other, save, second) && hash_of(other) == now);
    free_session(s);
    free_session(other);
}

// What flew before is no part of a save. Somebody who loads comes to the same tick a second time, in a room with the same number, and there the old
// band would stand in the air.
TEST(session_load_forgets_what_flew) {
    static const char CODE[] = "local hero = { trail_seconds = 1 } function hero.on_tick(me, state) if state.n > 60 then me.x = me.x + 0.2 end end local g = { scene = 'hall', kinds = { hero = hero } } function g.new_state() return { n = 0 } end "
                               "function g.on_tick(state) state.n = state.n + 1 if state.n > 100 then qge.things('hero')[1].trail_seconds = 0 end end return g";
    for (int how = 0; how < 2; how++) {
        Session *s = new_session();
        CHECK(scene(s, "hall", HALL) && game(s, CODE) && session_start(s, 1) && steps(s, 40));
        const size_t bytes = save_of(s);
        CHECK(steps(s, 50) && s->trails.list[0].id == 1);
        CHECK(how ? session_start(s, 1) : load(s, save, bytes));
        for (int i = 0; i < TRAILS; i++) CHECK(s->trails.list[i].id == 0);
        free_session(s);
    }
}

// ---- fields that are new, at every depth ----
#define FIELDS(head, state, tick, more) "local g = { docs = { slip = { w = 100, h = 100, items = {} } }, achievements = { { id = 'late', name = 'Late' } } " head " } function g.new_state() return { " state " } end function g.on_start(state) end " \
    "function g.on_tick(state) state.n = state.n + 1 " tick " end function g.on_draw(state) end " more " return g"
#define OLD_FIELDS "n = 0, bag = { rope = 1, lamp = { oil = 3 }, key = true }, list = { { hp = 1 }, { hp = 2 } }, empty = {}, luck = 5, name = 'Ada'"
#define NEW_FIELDS "n = 0, bag = { rope = 9, lamp = { oil = 9, wick = 'new' }, key = true, map = { x = 1 } }, list = { { hp = 1, mana = 4 }, { hp = 2, mana = 4 }, { hp = 3 } }, empty = { full = false }, luck = { of = qge.random(6) }, name = 'Ada', gold = qge.random(6), own = { a = 1 }"
#define OLD_TICK "if state.n == 3 then state.bag.key, state.name = nil, nil state.own = { b = 2 } end"

TEST(session_new_fields_arrive_at_every_depth) {
    Session *s = new_session(), *other = new_session();
    CHECK(game(s, FIELDS("", OLD_FIELDS, OLD_TICK, "")) && session_start(s, 1) && steps(s, 5));
    const size_t bytes = save_of(s);
    SimSection was[SIM_MAX_SECTIONS], now[SIM_MAX_SECTIONS];
    session_rules(s).sections(s, was);
    for (int how = 0; how < 3; how++) {                            // from the save; again from what was saved then; and the same as a new version while the game runs
        if (how == 0) CHECK(game(other, FIELDS("", NEW_FIELDS, "", "")) && load(other, save, bytes));
        if (how == 1) {
            const SimRules rules = session_rules(other);
            const size_t second = rules.save(other, again, sizeof again);
            CHECK(second && load(other, again, second));
        }
        Session *here = how == 2 ? s : other;
        if (how == 2) CHECK(game(s, FIELDS("", NEW_FIELDS, "", "")));
        CHECK(good(here) && has_line(here, "2\trope\t1\n") && has_line(here, "3\toil\t3\n") && has_line(here, "3\twick\t\"new\"\n") && has_line(here, "3\tx\t1\n") && has_line(here, "2\tfull\tfalse\n"));
        CHECK(has_line(here, "1\tluck\t5\n") && has_line(here, "2\tb\t2\n") && has_line(here, "2\ta\t1\n") && has_line(here, "1\tgold\t"));
        static char text[TEXT_CAP];
        session_describe(here, text, sizeof text);
        CHECK(!strstr(text, "key") && !strstr(text, "name") && !strstr(text, "mana") && !strstr(text, "[3]"));      // taken away on purpose, and a list
        session_rules(here).sections(here, now);
        CHECK(now[4].hash == was[4].hash);                         // new_state() has used qge.random, and the game never notices
    }
    // Once they are there, they are the game's: what it takes away now stays away.
    CHECK(game(other, FIELDS("", NEW_FIELDS, "state.bag.map, state.gold = nil, nil", "")) && steps(other, 1));
    const size_t third = save_of(other);
    CHECK(third && load(s, save, third) && steps(s, 1));
    static char text[TEXT_CAP];
    session_describe(s, text, sizeof text);
    CHECK(!strstr(text, "map") && !strstr(text, "gold") && strstr(text, "wick"));
    free_session(s);
    free_session(other);
}

// A save from before the names were in it. Who knows that another version made it says so with session_add_fields, and gets the first level.
TEST(session_old_saves_get_the_first_level) {
    static uint8_t file[4096];
    static const char MORE[] = "local g = { docs = { slip = { w = 300, h = 200, items = { { field = 'name', x = 20, y = 20, size = 30 }, { region = 'seal', x = 100, y = 100, w = 100, h = 60, value = 3 } } } }, stamps = { paid = { text = 'PAID' } }, version = VERSION } "
                               "function g.new_state() return { ticks = 0, met = { baker = true, wife = 1 }, gone = 'soon', gold = 5 } end function g.on_start(state) end function g.on_stamp(state) end function g.on_tick(state) end function g.on_draw(state) end "
                               "function g.on_load(state, version) state.from, state.saw = version, state.gold end return g";
    const size_t bytes = read_file("tests/saves/desk-1.qgs", file, sizeof file);
    for (int version = 1; version <= 2; version++) {
        char code[sizeof MORE + 16];
        const size_t at = (size_t)(strstr(MORE, "VERSION") - MORE);
        snprintf(code, sizeof code, "%.*s%d%s", (int)at, MORE, version, MORE + at + 7);
        Session *s = new_session();
        static char text[TEXT_CAP];
        CHECK(game(s, code) && load(s, file, bytes) && good(s));
        session_describe(s, text, sizeof text);
        CHECK((strstr(text, "gold") != NULL) == (version == 2) && (strstr(text, "1\tfrom\t1\n") != NULL) == (version == 2));       // it was version 1, so version 2 knows by itself
        CHECK(version == 1 || strstr(text, "1\tsaw\t5\n"));        // the new fields were there already
        if (version == 1) {                                        // nobody has said anything, so the names stay unknown, also in the next save
            const size_t now = save_of(s);
            CHECK(now && load(s, save, now));
        }
        CHECK(session_add_fields(s) && has_line(s, "1\tgold\t5\n") && has_line(s, "1\tgone\t\"soon\"\n") && has_line(s, "1\tticks\t100\n") && session_add_fields(s));
        session_describe(s, text, sizeof text);
        CHECK(!strstr(text, "wife"));
        free_session(s);
    }
}

// ---- game.version and game.on_load ----
TEST(session_a_new_version_moves_what_is_saved) {
    Session *s = new_session(), *other = new_session();
    CHECK(game(s, FIELDS("", "n = 0, coins = 40, bag = { a = 1 }", "", "")) && session_start(s, 1) && steps(s, 5));
    const size_t bytes = save_of(s);
#define MOVES(version, more) FIELDS(", version = " version, "n = 0, gold = 0, bag = { a = 1, b = 2 }, calls = 0", "", \
        "function g.on_load(state, version) state.calls = state.calls + 1 state.from = version state.gold, state.coins = state.coins or state.gold, nil assert(state.bag.b == 2) qge.add_paper('slip', 500, 500) qge.play('stamp') qge.achieve('late') " more " end")
    CHECK(game(other, MOVES("3", "")) && load(other, save, bytes) && good(other));
    CHECK(has_line(other, "1\tcalls\t1\n") && has_line(other, "1\tfrom\t1\n") && has_line(other, "1\tgold\t40\n") && session_desk(other)->paper_count == 1 && session_earned(other) == 0);
    const SimRules rules = session_rules(other);
    const size_t second = rules.save(other, again, sizeof again);
    CHECK(second && load(other, again, second) && has_line(other, "1\tcalls\t1\n") && steps(other, 2));         // it is one of version 3 now
    CHECK(game(other, MOVES("2", "")) && load(other, again, second) && has_line(other, "1\tcalls\t2\n") && has_line(other, "1\tfrom\t3\n"));      // and somebody goes back to 2

    // A mistake there, or one that never ends: the save cannot be used, and everything is as it was.
    static const struct { const char *code, *says; } BAD[] = {
        {MOVES("2", "error('no')"), "main.lua:1: no"}, {MOVES("2", "while true do end"), "script ran too long"}, {MOVES("2", "state.f = function() end"), "state.f is a function"},
        {MOVES("2", "for i = 1, 1e9 do state[i] = string.rep('x', 100000) .. i end"), "on_load ran out of memory"}, {MOVES("2", "qge.load_scene('x')"), "this game has no room"},
        {FIELDS(", version = 2", "n = 0, new = 1", "", "function g.on_load(state) end local real = g.new_state local made = 0 function g.new_state() made = made + 1 if made > 1 then error('later') end return real() end"), "later"},
    };
    for (size_t i = 0; i < sizeof BAD / sizeof *BAD; i++) {
        CHECK(game(other, FIELDS("", "n = 0, coins = 1", "", "")) && session_start(other, 9) && steps(other, 3) && game(other, BAD[i].code) && good(other));
        const uint64_t before = hash_of(other);
        while (session_earned(other) >= 0) {}
        uint32_t names[4];
        session_take_sounds(other, names, 4);
        said[0] = 0;
        CHECK(!load(other, save, bytes) && hash_of(other) == before && session_desk(other)->paper_count == 0 && session_earned(other) < 0 && session_take_sounds(other, names, 4) == 0 && good(other));
        if (!strstr(said, BAD[i].says) || !strstr(said, "qge: the saved game cannot be used: ")) printf("  %s", said), CHECK(false);
        CHECK(steps(other, 3) && has_line(other, "1\tn\t6\n"));
        // The same into a program that has just begun. It can still start a new game.
        Session *fresh = new_session();
        CHECK(game(fresh, BAD[i].code) && !load(fresh, save, bytes) && !load(fresh, save, bytes));
        if (i < 5) CHECK(session_start(fresh, 9) && steps(fresh, 3));
        free_session(fresh);
    }
    // A local of a file still has the state of the game that runs, and on_load writes into it before it fails.
    static const char STALE[] = FIELDS(", version = 2", "n = 0, new = 1", "MINE = state", "function g.on_load(state) MINE.n = 1000 error('no') end");
    char code[sizeof STALE + 20];
    snprintf(code, sizeof code, "local MINE %s", STALE);
    CHECK(game(other, code) && session_start(other, 9) && steps(other, 3));
    const uint64_t before = hash_of(other);
    CHECK(!load(other, save, bytes) && hash_of(other) == before && steps(other, 1) && has_line(other, "1\tn\t4\n"));

    static const char *const NUMBERS[] = {"0", "-1", "1.5", "'2'", "2147483648", "true"};
    for (size_t i = 0; i < sizeof NUMBERS / sizeof *NUMBERS; i++) {
        snprintf(code, sizeof code, "local g = { docs = {}, version = %s } function g.new_state() return {} end function g.on_start() end function g.on_tick() end function g.on_draw() end return g", NUMBERS[i]);
        CHECK(!game(other, code) && strstr(session_error(other), "main.lua: version must be a whole number from 1 on"));
    }
    free_session(s);
    free_session(other);
}

// In a room: on_load comes before the room is entered again, and may say where to go.
TEST(session_on_load_comes_before_the_room) {
    Session *s = in_the_cellar();
    size_t part;
    const size_t bytes = save_of(s);
#define LOADS(more) HOUSE("g.version = 2 function g.on_load(state, version) state.seen = #qge.things('hero') state.spawned = 100 " more " end", "")
    CHECK(game(s, LOADS("")) && load(s, save, bytes) && has_line(s, "1\tseen\t2\n") && has_line(s, "1\tspawned\t100\n") && steps(s, 3));
    CHECK(game(s, LOADS("qge.load_scene('hall')")) && load(s, save, bytes) && !session_load_note(s)[0] && session_world(s)->count == 2 && steps(s, 1) && session_world(s)->count == 1);
    memcpy(again, save, bytes);
    world_part(&part)[9] ^= 1;
    CHECK(game(s, LOADS("")) && load(s, save, bytes) && session_load_note(s)[0] && has_line(s, "1\tseen\t0\n") && has_line(s, "1\tspawned\t102\n") && steps(s, 3));
    CHECK(game(s, LOADS("qge.load_scene('hall')")) && load(s, save, bytes) && session_load_note(s)[0] && session_world(s)->count == 1 && has_line(s, "1\tspawned\t101\n") && steps(s, 3));
    free_session(s);
}

// The things of a saved room had the on_spawn of then, and what the one of today gives them they have not. So whoever changes a kind lets the room begin
// anew, and then nobody of the old one may run a single time: that tick would fail, be undone and come again for ever.
TEST(session_on_load_begins_a_room_anew) {
#define CAPE(more) "local hero = {} function hero.on_spawn(me, state) state.spawned = state.spawned + 1 me.cape = { at = 1 } end function hero.on_tick(me, state) me.cape.at = me.cape.at + 1 end " \
    "local g = { scene = 'cellar', kinds = { hero = hero }, version = 2 } function g.new_state() return { spawned = 0, n = 0 } end function g.on_tick(state) state.n = state.n + 1 state.cape = qge.things('hero')[1].cape.at end " more " return g"
    static const char OLD[] = "local g = { scene = 'cellar', kinds = { hero = {} } } function g.new_state() return { spawned = 0, n = 0 } end function g.on_tick(state) state.n = state.n + 1 end return g";
    Session *s = new_session(), *other = new_session(), *third = new_session();
    Session *const all[] = {s, other, third};
    for (int i = 0; i < 3; i++) CHECK(scene(all[i], "cellar", CELLAR) && scene(all[i], "hall", HALL));
    CHECK(game(s, OLD) && session_start(s, 1) && steps(s, 10));
    const size_t bytes = save_of(s);
    memcpy(again, save, bytes);
    static const char *const WAYS[] = {CAPE("function g.on_load() qge.load_scene('cellar') end"), CAPE("function g.on_load() qge.load_scene('hall') end")};
    for (int i = 0; i < 2; i++) {
        CHECK(game(other, WAYS[i]) && game(third, WAYS[i]) && load(other, again, bytes) && !session_load_note(other)[0] && session_world(other)->count == 2);
        const size_t now = save_of(other);                         // the program is closed before the first tick
        CHECK(now && load(third, save, now) && hash_of(third) == hash_of(other));
        CHECK(steps(other, 1) && steps(third, 1) && hash_of(third) == hash_of(other) && session_world(other)->count == (i ? 1 : 2));
        CHECK(has_line(other, i ? "1\tspawned\t1\n" : "1\tspawned\t2\n") && has_line(other, "1\tn\t11\n") && has_line(other, "1\tcape\t1\n") && steps(other, 50) && has_line(other, "1\tcape\t51\n"));
    }
    // One that has a mistake there is undone like any other tick.
    CHECK(game(other, CAPE("function g.on_load() qge.load_scene('attic') end")) && scene(other, "attic", "qge scene 2\n[thing]\nkind = nobody\n") && load(other, again, bytes));
    const uint64_t before = hash_of(other);
    const SimRules rules = session_rules(other);
    CHECK(!rules.step(other, &(InputFrame){0}) && strstr(session_error(other), "there is no kind 'nobody'") && hash_of(other) == before && session_world(other)->count == 2);
    for (int i = 0; i < 3; i++) free_session(all[i]);
}

// Such a save is refused, and whoever makes the game has to hear why.
TEST(session_says_that_a_game_got_its_first_room) {
    static const char DESK[] = FIELDS("", "n = 0", "", ""), ROOM[] = "local g = { kinds = { hero = {} } } function g.new_state() return { n = 0 } end return g";
    for (int i = 0; i < 2; i++) {
        Session *s = new_session(), *other = new_session();
        CHECK(game(s, i ? ROOM : DESK) && session_start(s, 1) && steps(s, 3) && game(other, i ? DESK : ROOM) && session_start(other, 1));
        const size_t bytes = save_of(s);
        const uint64_t before = hash_of(other);
        said[0] = 0;
        CHECK(bytes && !load(other, save, bytes) && hash_of(other) == before);
        CHECK(strstr(said, i ? "main.lua had kinds or a scene when this game was saved" : "main.lua had no kinds and no scene when this game was saved") != NULL);
        free_session(s);
        free_session(other);
    }
}

// ---- starting over ----
TEST(session_start_over_keeps_what_was_kept) {
    static const char CODE[] = "local hero = {} local g = { scene = 'hall', kinds = { hero = hero } } function g.new_state() return { n = 0, kept = { best = 0, list = {} } } end "
                               "function g.on_start(state) state.began = state.kept.best end "
                               "function g.on_tick(state) state.n = state.n + 1 state.kept.best = state.kept.best + 1 state.kept.friend = state.kept.friend or qge.things('hero')[1] state.kept.gone = state.kept.friend.gone state.kept.list[state.n] = 'x' end return g";
    Session *s = new_session(), *plain = new_session();
    CHECK(scene(s, "hall", HALL) && game(s, CODE) && session_keeps(s) && session_start_over(s, 1) && steps(s, 12) && has_line(s, "2\tgone\tfalse\n"));     // over what was never begun: a new game
    size_t bytes = save_of(s);
    SaveInfo info;
    CHECK(session_save_info(save, bytes, &info) && info.kept && info.ticks == 12 && strcmp(info.room, "hall") == 0);
    CHECK(session_start_over(s, 2) && good(s) && session_desk(s)->tick == 0 && has_line(s, "1\tn\t0\n") && has_line(s, "2\tbest\t12\n") && has_line(s, "1\tbegan\t12\n") && has_line(s, "3\t[12]\t\"x\"\n"));
    CHECK(has_line(s, "2\tfriend\ta thing that is gone\n") && steps(s, 3) && has_line(s, "2\tgone\ttrue\n") && has_line(s, "2\tbest\t15\n"));      // and not the first thing of the new room
    bytes = save_of(s);
    const uint64_t hash = hash_of(s);
    CHECK(steps(s, 5) && load(s, save, bytes) && hash_of(s) == hash);
    // One that fails is undone, `kept` too.
    char code[sizeof CODE + 100];
    const char *const began = strstr(CODE, "state.began");
    snprintf(code, sizeof code, "%.*sstate.kept.best = 0 error('no') %s", (int)(began - CODE), CODE, began);
    CHECK(game(s, code) && !session_start_over(s, 3) && session_paused(s));
    CHECK(load(s, save, bytes) && hash_of(s) == hash && session_start(s, 1) == false && load(s, save, bytes) && hash_of(s) == hash);
    // The new version keeps more than the old one.
    const char *const best = strstr(CODE, "best = 0");
    snprintf(code, sizeof code, "%.*sworst = 77, %s", (int)(best - CODE), CODE, best);
    CHECK(game(s, code) && load(s, save, bytes) && session_start_over(s, 4) && has_line(s, "2\tworst\t77\n") && has_line(s, "2\tbest\t15\n"));
    CHECK(session_start(s, 4) && has_line(s, "2\tbest\t0\n"));

    // Without such a table it is a new game like any other.
    CHECK(scene(plain, "hall", HALL) && scene(plain, "cellar", CELLAR) && game(plain, HOUSE("", "")) && !session_keeps(plain) && session_start(plain, 8) && steps(plain, 3));
    const uint64_t fresh = hash_of(plain);
    CHECK(steps(plain, 20) && session_start_over(plain, 8) && steps(plain, 3) && hash_of(plain) == fresh);
    free_session(s);
    free_session(plain);
}

// ---- damaged files ----
TEST(session_save_info_takes_any_bytes) {
    Session *s = in_the_cellar();
    const size_t bytes = save_of(s);
    SaveInfo info;
    CHECK(session_save_info(save, bytes, &info) && info.ticks == 20 && strcmp(info.room, "cellar") == 0 && !info.kept);
    CHECK(!session_save_info(NULL, 0, &info) && !session_save_info("QGES nonsense", 13, &info) && info.ticks == 0 && info.room[0] == 0);
    uint32_t known = 0, differs = 0;
    for (size_t cut = 0; cut < bytes; cut++) CHECK(!session_save_info(save, cut, &info) && info.ticks == 0);
    Pcg32 r;
    pcg32_seed(&r, 4, 4);
    memcpy(again, save, bytes);
    for (size_t at = 0; at < bytes; at++) {
        again[at] ^= (uint8_t)(1u << pcg32_below(&r, 8));
        if (session_save_info(again, bytes, &info)) known++, differs += strcmp(info.room, "cellar") != 0;
        again[at] = save[at];
    }
    CHECK(differs == 0 && known > 0 && known < bytes);             // a number of it may be another number
    free_session(s);
}

// One bit is another one: a name in `state` would be another name, and a game that looks for the old one never runs again. So all of it is refused,
// but for the room, which begins anew.
TEST(session_one_wrong_bit_is_seen) {
    static char want[64 * 1024], text[64 * 1024];
    Session *room = in_the_cellar(), *desk = new_session(), *of[2];
    CHECK(game(desk, FIELDS("", OLD_FIELDS, "if state.n == 2 then qge.add_paper('slip', 300, 300) end", "")) && session_start(desk, 1) && steps(desk, 5));
    of[0] = room, of[1] = desk;
    for (int i = 0; i < 2; i++) {
        Session *s = of[i];
        const size_t bytes = save_of(s);
        uint32_t anew = 0, wrong = 0;
        Pcg32 r;
        pcg32_seed(&r, 9, 9);
        CHECK(bytes && load(s, save, bytes));
        memcpy(again, save, bytes);
        const uint64_t before = hash_of(s);
        for (size_t at = 0; at < bytes; at += at == 11 && !i ? 5 : 1) {              // the presses that wait, 12 to 15, have no mark: at most he strikes once
            again[at] ^= (uint8_t)(1u << pcg32_below(&r, 8));
            if (!load(s, again, bytes)) {
                wrong += hash_of(s) != before;
            } else {
                session_describe(s, text, sizeof text);
                if (!anew++) memcpy(want, text, sizeof want);
                wrong += !session_load_note(s)[0] || strcmp(text, want) != 0 || !steps(s, 1) || !load(s, save, bytes);
            }
            again[at] = save[at];
        }
        CHECK_EQ(wrong, 0);
        size_t part = 0;
        if (!i) world_part(&part), CHECK(strstr(want, "1\tcoins\t20\n") != NULL);
        CHECK(anew == (i ? 0 : part));
    }
    free_session(room);
    free_session(desk);
}
