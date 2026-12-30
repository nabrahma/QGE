// Things, kinds and the room as a script sees them. The world itself is tested in src/world.
#include "script/qge_script.h"
#include "base/test.h"
#include <math.h>

// ---- a stage: what a session does, without a desk ----
typedef struct {
    Script       *s;
    void         *memory;
    World         world, good, kinds[2];
    void         *work_memory;
    WorldWork    *work;
    char          said[512], remark[1024], scene_name[ASSET_NAME];        // remark: every line that begins with "qge: "
    const char   *scene;                 // the text of every scene that is asked for; NULL = there is none
    ScriptSparks  burst;
    ScriptPlay    played;                // its name points into Lua, and is not looked at later
    char          played_name[64];
    uint32_t      bursts, clips_asked, plays;
    uint32_t      seen_id;               // what to_screen was asked for
    float         seen_at[3];
} Stage;

static void st_log(void *ctx, const char *text) {
    Stage *st = ctx;
    snprintf(st->said, sizeof st->said, "%s", text);
    const size_t used = strlen(st->remark);
    if (strncmp(text, "qge: ", 5) == 0) snprintf(st->remark + used, sizeof st->remark - used, "%s\n", text);
}
static void st_play(void *ctx, const ScriptPlay *sound) {
    Stage *st = ctx;
    st->played = *sound;
    snprintf(st->played_name, sizeof st->played_name, "%s", sound->name);
    st->plays++;
}
static bool st_has_sound(void *ctx, const char *name) { (void)ctx; return strcmp(name, "hit") == 0 || strcmp(name, "calm") == 0 || strcmp(name, "fight") == 0; }
static void st_text(void *ctx, const char *text, int32_t x, int32_t y, int32_t size, uint32_t rgba) { (void)x, (void)y, (void)size, (void)rgba, st_log(ctx, text); }
static void st_rect(void *ctx, int32_t x, int32_t y, int32_t w, int32_t h, uint32_t rgba) { (void)ctx, (void)x, (void)y, (void)w, (void)h, (void)rgba; }
static bool st_scene(void *ctx, const char *name, const char **text, size_t *bytes) {
    Stage *st = ctx;
    if (!st->scene || strcmp(name, "missing") == 0) return false;
    snprintf(st->scene_name, sizeof st->scene_name, "%s", name);
    *text = strcmp(name, "empty") == 0 ? "qge scene 2\n" : st->scene;
    *bytes = strlen(*text);
    return true;
}
static void st_sparks(void *ctx, const ScriptSparks *burst) {
    Stage *st = ctx;
    st->burst = *burst;
    st->bursts++;
}
static bool st_to_screen(void *ctx, uint32_t id, const float at[3], int32_t place[2]) {
    Stage *st = ctx;
    st->seen_id = id;
    memcpy(st->seen_at, at, sizeof st->seen_at);
    place[0] = 7, place[1] = -8;
    return at[1] >= 0;
}
static void st_key(void *ctx, uint32_t action, char *out, size_t cap) { (void)ctx; snprintf(out, cap, "<%u>", action); }
static float st_clip(void *ctx, const char *model, const char *clip) {
    ((Stage *)ctx)->clips_asked++;
    return strcmp(model, "imp") == 0 && strcmp(clip, "bite") == 0 ? 0.25f : 0;
}

static const char ARENA[] =
    "qge scene 2\n\n[scene]\nsun = 0.5 0.5 0.5\ncamera_follow = hero\ncamera_soft = 0\nmusic = drums\n\n"
    "[thing]\nid = 1\nname = Zoe\nkind = hero\nat = 0 0 0\nmodel = hero\n\n"
    "[thing]\nid = 2\nkind = imp\nat = 3 0 0\nhp = 12\nangry = yes\nword = hello\nstep = 0.5\nvx = 0\n\n"
    "[thing]\nid = 3\nkind = imp\nat = 0 -4 0\nturn = 90\n\n"
    "[thing]\nid = 4\nname = wall\nat = 6 0 0\nshape = box\nsize = 1 20 2\nsolid = yes\nfixed = yes\n\n"
    "[thing]\nid = 5\nname = lamp\nat = 0 -2 0\nlamp_range = 5\n";

static Stage *stage_new(uint64_t seed) {
    Stage *st = calloc(1, sizeof *st);
    st->memory = malloc(SCRIPT_MEMORY);
    memset(st->memory, 0xDD, SCRIPT_MEMORY);
    st->work_memory = calloc(1, world_work_bytes() + 16);
    st->work = world_work_init((void *)(((uintptr_t)st->work_memory + 15) & ~(uintptr_t)15), world_work_bytes());
    st->scene = ARENA;
    const ScriptHost host = {.ctx = st, .play_with = st_play, .has_sound = st_has_sound, .log = st_log, .draw_text = st_text, .draw_rect = st_rect, .scene = st_scene, .sparks = st_sparks, .clip_seconds = st_clip, .to_screen = st_to_screen, .key_name = st_key};
    st->s = script_create(st->memory, SCRIPT_MEMORY, seed, &host);
    script_use_room(st->s, &(ScriptRoom){&st->world, st->work, {&st->kinds[0], &st->kinds[1]}});
    return st;
}
static void stage_free(Stage *st) {
    script_destroy(st->s);
    free(st->memory);
    free(st->work_memory);
    free(st);
}
static void show(const Stage *st) { printf("  %s\n", script_error(st->s)); }

static bool load_text(Stage *st, const char *text) { return script_load(st->s, &(ScriptFile){"main.lua", text, strlen(text)}, 1, NULL); }
static bool start(Stage *st) {
    if (script_start(st->s)) return true;
    show(st);
    return false;
}
static bool step(Stage *st, const ScriptInput *in) {
    const uint32_t born = st->world.next_id;
    st->good = st->world;
    const bool frozen = !world_begin(&st->world);
    if (script_tick(st->s, in) && script_room_tick(st->s, in, born, frozen) && script_commit(st->s)) return true;
    st->world = st->good;
    script_rollback(st->s);
    return false;
}
static const ScriptInput IDLE = {.aims = true};
static bool tick(Stage *st) {
    if (step(st, &IDLE)) return true;
    show(st);
    return false;
}
static bool says(const Stage *st, const char *part) {
    const bool ok = strstr(script_error(st->s), part) != NULL;
    if (!ok) printf("  expected: %s\n  got: %s\n", part, script_error(st->s));
    return ok;
}
static uint64_t all_hash(Stage *st) {
    uint64_t random, state;
    SimSection world[2];
    script_hash(st->s, &random, &state);
    world_sections(&st->world, world);
    return ((random * 31 + state) * 31 + world[0].hash) * 31 + world[1].hash;
}

// hero and imp get what `kinds` puts into them; `rules` is the body of the game's on_tick.
#define ROOM(kinds, rules)                                                                                                        \
    "local hero, imp = { radius = 0.4, solid = true, team = 1, speed = 4 }, { radius = 0.3, solid = true, team = 2, hp = 7 }\n"  \
    kinds "\nlocal g = { scene = 'arena', kinds = { hero = hero, imp = imp } }\n"                                                \
    "function g.new_state() return { n = 0, log = '' } end\n"                                                                    \
    "function g.on_tick(state, input) local me, one, two = qge.find('Zoe'), qge.things('imp')[1], qge.things('imp')[2] " rules " end\nreturn g"

static bool runs(const char *text, int ticks) {                    // a game that checks itself with error()
    Stage *st = stage_new(1);
    bool ok = load_text(st, text);
    if (!ok) show(st);
    ok = ok && start(st);
    for (int i = 0; ok && i < ticks; i++) ok = tick(st);
    stage_free(st);
    return ok;
}

// ---- what a thing is ----
TEST(script_room_me_reads_and_writes) {
    static const char *const good[] = {
        "assert(me.kind == 'hero' and me.name == 'Zoe' and me.id == 1 and me.x == 0 and me.solid == true and me.parent == nil and me.shape == 'circle')",
        "assert(math.abs(me.radius - 0.4) < 1e-6 and me.team == 1 and math.type(me.team) == 'integer' and me.tint == 0xFFFFFFFF)",
        "me.x, me.y = 1.5, -2 assert(me.x == 1.5 and me.y == -2 and me.z == 0)",
        "me.vx = 2.5 assert(me.vx == 2.5 and me.vy == 0) me.width = 3 me.sx = 2 assert(me.width == 3 and me.height == 1 and me.sx == 2 and me.sy == 1)",
        "me.turn = 350 me.turn = me.turn + 30 assert(me.turn == 20) me.turn = -725 assert(me.turn == -5)",
        "me.tint = '#ff8800' assert(me.tint == 0xFF8800FF) me.tint = 0x01020304 assert(me.tint == 0x01020304)",
        "me.shape = 'box' assert(me.shape == 'box') me.hidden = true assert(me.hidden)",
        "me.parent = one assert(me.parent == one) me.parent = nil assert(me.parent == nil)",
        "me.hp = 5.5 me.friend = one me.words = { 'a', { x = 1 } } assert(me.hp == 5.5 and me.friend == one and me.words[2].x == 1) me.hp = nil assert(me.hp == nil)",
        "assert(one.hp == 12 and one.angry == true and one.word == 'hello' and one.step == 0.5 and math.type(one.hp) == 'integer' and two.hp == 7 and two.angry == nil)",
        "assert(me.speed == 4) me.speed = 9 assert(me.speed == 9) me.speed = nil assert(me.speed == 4)",
        "assert(me == qge.find('Zoe') and me ~= one and one ~= two and me ~= nil and me ~= 1)",
        "assert(type(me) == 'thing' and tostring(me) == 'hero 1' and me .. '!' == 'hero 1!' and ('%s'):format(one) == 'imp 2' and tostring(qge.find('wall')) == 'thing 4')",
        "local t = { [me] = 1, [one] = 2 } assert(t[qge.find('Zoe')] == 1 and t[two] == nil)",
        "me.b, me.a, me.c = 1, 2, 3 local s = '' for k, v in pairs(me) do s = s .. k .. v end assert(s == 'a2b1c3') for k in pairs(two) do error(k) end",
        "assert(me.gone == false) one:remove() assert(one.gone == true and #qge.things('imp') == 1)",
        "local r = qge.room() assert(r.sun_r == 0.5 and r.music == 'drums' and type(r) == 'room' and tostring(r) == 'the room') r.sun_g = 2 r.music = nil r.wave = 3 assert(r.sun_g == 2 and r.wave == 3 and r.music == nil and r.camera_follow == 'hero')",
    };
    for (size_t i = 0; i < sizeof good / sizeof *good; i++) {
        char text[2048];
        snprintf(text, sizeof text, ROOM("", "%s"), good[i]);
        const bool ok = runs(text, 1);
        if (!ok) printf("  failed: %s\n", good[i]);
        CHECK(ok);
    }
}

// Every case: what a script says, and what it is told. The line is named, the tick is undone.
TEST(script_room_mistakes_are_named) {
    static const struct { const char *code, *error; } bad[] = {
        {"me:mvoe(1, 0)", "attempt to call a nil value (method 'mvoe')"},
        {"me.move = 1", "every thing has 'move' already"},
        {"me.gone = true", "every thing has 'gone' already"},
        {"me.radius = 'big'", "hero 1.radius must be a number, got a string"},
        {"me.radius = -1", "hero 1: radius must be from 0 to 100"},
        {"me.x = 1 / 0", "hero 1.x would be inf: something was divided by 0"},
        {"me.x = 5000", "hero 1: at must be from -1000 to 1000"},
        {"me.team = 1.5", "hero 1.team must be a whole number, got 1.5: use math.floor"},
        {"me.solid = 1", "hero 1.solid must be true or false, got a number"},
        {"me.shape = 'round'", "shape must be one of none|circle|box"},
        {"me.tint = 'red'", "hero 1: "},
        {"me.at = { 1, 2, 3 }", "'at' is three numbers: use x, y and z"},
        {"local s = me.size", "'size' is three numbers: use width, depth and height"},
        {"me.id = 7", "hero 1: "},
        {"me.kind = 'ipm'", "there is no kind 'ipm' in main.lua's kinds. Did you mean 'imp'?"},
        {"me.parent = me", "hero 1: "},
        {"me.parent = 3", "hero 1.parent must be a thing or nil, got a number"},
        {"me.f = function() end", "hero 1.f would be a function"},
        {"me.hp = 0 / 0", "hero 1.hp would be"},
        {"me[1] = 5", "hero 1: its fields have names, got a number"},
        {"one:remove() one.x = 1", "this thing is gone. Ask for its .gone first"},
        {"one:remove() local x = one.hp", "this thing is gone"},
        {"one:remove() one:move(1, 0)", "this thing is gone"},
        {"one:remove() me:distance(one)", "me:distance: other is gone: ask for its .gone first"},
        {"one:remove() for k in pairs(one) do end", "this thing is gone"},
        {"me.t = { f = print }", "variable 'print' not declared"},
        {"me.t = { f = error }", "hero 1.t.f is a function"},
        {"me.a = {} me.b = me.a", "hero 1.b is the same table as another one"},
        {"state.r = qge.room()", "state.r is the room"},
        {"state.i = input", "state.i is a table of QGE, such as input: keep what you need of it"},
        {"me.i = { input }", "hero 1.i[1] is a table of QGE"},
        {"state.s = string", "state.s is a table of QGE"},
        {"local t = me .. {}", "cannot turn a table into text: its address differs on every run"},
        {"local t = error .. me", "cannot turn a function into text"},
        {"me.move(1, 0)", "me:move: write it with a colon, as in me:move(...)"},
        {"me.hp()", "attempt to call a nil value (field 'hp')"},
        {"local x = me < one", "attempt to compare two"},
        {"qge.room().sun = 1", "the room: 'sun' is three numbers: use sun_r, sun_g and sun_b"},
        {"local yes = true yes()", "attempt to call a boolean value"},
    };
    Stage *st = stage_new(1);
    for (size_t i = 0; i < sizeof bad / sizeof *bad; i++) {
        char text[2048];
        snprintf(text, sizeof text, ROOM("", "%s"), bad[i].code);
        if (!load_text(st, text)) { CHECK(bad[i].error && says(st, bad[i].error)); continue; }
        CHECK(start(st));
        const uint64_t before = all_hash(st);
        const bool ok = step(st, &IDLE);
        if (ok != (bad[i].error == NULL)) printf("  %s: %s\n", bad[i].code, ok ? "should have failed" : script_error(st->s));
        CHECK_EQ(ok, bad[i].error == NULL);
        if (bad[i].error) CHECK(says(st, bad[i].error) && all_hash(st) == before);
    }
    stage_free(st);
}

static bool same_text(const char *got, const char *want) {
    const bool same = strcmp(got, want) == 0;
    if (!same) printf("  expected: %s  got: %s\n", want, got);
    return same;
}

// Names close to a property, and names that nobody will ever ask for: one line in the log, and the game goes on.
static bool remarks(const char *text, const char *scene, const char *want, int ticks) {
    Stage *st = stage_new(1);
    if (scene) st->scene = scene;
    bool ok = load_text(st, text) && start(st);
    for (int i = 0; ok && i < ticks; i++) ok = tick(st);
    if (!ok) show(st);
    ok = same_text(st->remark, want) && ok;
    stage_free(st);
    return ok;
}
#define OWN(name, right) "'" name "' is an own field. Did you mean '" right "'? If not, give it a first value in its kind"
TEST(script_room_remarks) {
    static const struct { const char *code, *remark; } CASES[] = {
        {"me.raduis = 1", "qge: main.lua:5: hero 1: " OWN("raduis", "radius") "\n"},
        {"assert(me.radus == nil)", "qge: main.lua:5: hero 1: " OWN("radus", "radius") "\n"},
        {"me.Radius = 1 me.Radius = me.Radius + 1 one.Radius = 2", "qge: main.lua:5: hero 1: " OWN("Radius", "radius") "\n"},       // said once
        {"me.clipSpeed = 1", "qge: main.lua:5: hero 1: " OWN("clipSpeed", "clip_speed") "\n"},
        {"me.widht = 1", "qge: main.lua:5: hero 1: " OWN("widht", "width") "\n"},
        {"me.taem = 1", "qge: main.lua:5: hero 1: " OWN("taem", "team") "\n"},
        {"me.mode = 'walk' assert(me.mode == 'walk')", "qge: main.lua:5: hero 1: " OWN("mode", "model") "\n"},
        {"me.tean = 1 me.turns = 1 me.hp = 2 me.bounces = 3 me.x = 1", ""},                                        // four letters are too few to be sure
        {"qge.room().fog_strat = 1", "qge: main.lua:5: the room: 'fog_strat' is an own field. Did you mean 'fog_start'?\n"},
        {"assert(pcall(qge.spawn, 'imp', 1, 2, { radus = 3 }))", "qge: main.lua:5: qge.spawn: imp 6: " OWN("radus", "radius") "\n"},
        {"qge.spawn('imp', 1, 2, { radus = 3 })", "qge: main.lua:5: qge.spawn: imp 6: " OWN("radus", "radius") "\n"},
    };
    for (size_t i = 0; i < sizeof CASES / sizeof *CASES; i++) {
        char text[2048];
        snprintf(text, sizeof text, ROOM("", "%s"), CASES[i].code);
        CHECK(remarks(text, NULL, CASES[i].remark, 1));
    }
    // A kind that gives the name a value means it, when anybody reads it. If nobody does, it is a mistake in the kind.
    static const char ALL[] = "imp.mode, imp.death, imp.flame, imp.shade, imp.fixer = 'walk', 1, 2, 3, 4";
    char text[2048];
    snprintf(text, sizeof text, ROOM("%s", "one.mode = 'run' assert(one.mode == 'run' and two.mode == 'walk' and one.death + one.flame + one.shade + one.fixer == 10)"), ALL);
    CHECK(remarks(text, NULL, "", 2));
    CHECK(remarks(ROOM("imp.raduis = 1", "me.raduis = 2 -- raduis\n"), NULL, "qge: main.lua:2: imp: 'raduis' is an own field, and nobody reads it. Did you mean 'radius'?\n", 2));
    CHECK(remarks(ROOM("", ""), "qge scene 2\n[scene]\nfog_strat = 1\n[thing]\nraduis = 1\n",
                  "qge: scenes/arena.scene: the room: 'fog_strat' is an own field. Did you mean 'fog_start'?\nqge: scenes/arena.scene: thing 1: " OWN("raduis", "radius") "\n", 0));

    // What main.lua returns.
    static const struct { const char *game, *remark; } GAMES[] = {
        {"local g = { kinds = {} }\nfunction g.on_tik() end\nreturn g", "qge: main.lua:2: nothing ever calls 'on_tik'. Did you mean 'on_tick'?\n"},
        {"local g = { kinds = {} }\ng.on_strat = function() end\nreturn g", "qge: main.lua:2: nothing ever calls 'on_strat'. Did you mean 'on_start'?\n"},
        {"return {\n  kinds = {},\n  on_update = function() end }", "qge: main.lua:3: nothing ever calls 'on_update'. There are on_start, on_tick, on_stamp, on_click, on_drop, on_draw and on_draw_under\n"},
        {"return { kinds = {},\non_touch = function() end }", "qge: main.lua:2: nothing ever calls 'on_touch' of main.lua. It belongs to a kind\n"},
        {"return { kinds = {},\n\n scenes = 'arena' }", "qge: main.lua:3: QGE does not know 'scenes'. Did you mean 'scene'?\n"},
        {"return { kinds = {}, kind = {}, doc = {}, newState = 1 }", "qge: main.lua:1: QGE does not know 'doc'. Did you mean 'docs'?\nqge: main.lua:1: QGE does not know 'kind'. Did you mean 'kinds'?\n"
                                                                    "qge: main.lua:1: QGE does not know 'newState'. Did you mean 'new_state'?\n"},
        {"local g = { kinds = {}, scenes = { 'a', 'b' }, title = 'x', on_wave = function() end, helper = function() end }\nfunction g.on_start() g.on_wave() assert(g.scenes[2] == 'b') end return g", ""},
    };
    for (size_t i = 0; i < sizeof GAMES / sizeof *GAMES; i++) CHECK(remarks(GAMES[i].game, NULL, GAMES[i].remark, 1));

    // A function that somebody calls by hand is a good one for a kind.
    CHECK(remarks(ROOM("function imp.on_hit(me, n) me.hp = me.hp - n end", "one:on_hit(2) assert(one.hp == 10 - 2 * state.n) state.n = state.n + 1"), NULL, "", 2));
}

// What a script holds outside of its state may be older or newer than the room. It never gets into a save that cannot be read.
TEST(script_room_references) {
    static uint8_t early[SCRIPT_SAVE_CAP];
    static const char GAME[] = "local boss\nlocal g = { kinds = { a = {} } }\nfunction g.on_start(state) state.n = 0 end\n"
        "function g.on_tick(state)\n  state.n = state.n + 1\n  if state.n == 5 then boss = qge.spawn('a', 0, 0) end\n"
        "  if boss then state.target = boss end\n  if boss and state.n == 2 then error('any mistake') end\nend\nreturn g";
    Stage *st = stage_new(1), *kept = stage_new(1);
    CHECK(load_text(st, GAME) && start(st));
    kept->world = st->world;
    const size_t bytes = script_save(st->s, early, sizeof early);
    for (int i = 0; i < 5; i++) CHECK(tick(st));
    st->world = kept->world;                                       // F9: the boss has not come yet
    CHECK(script_restore(st->s, early, bytes));
    const uint64_t before = all_hash(st);
    CHECK(!step(st, &IDLE) && says(st, "state.target is a thing that this room does not know: ") && all_hash(st) == before);
    CHECK(!step(st, &IDLE) && !step(st, &IDLE) && all_hash(st) == before);   // also after the mistake in the script
    CHECK(load_text(st, GAME) && tick(st));

    // From a room that is later than the one that was loaded. One that is gone, or from a room before, is fine.
    CHECK(load_text(st, "local old local g = { kinds = { a = {} }, new_state = function() return { n = 0 } end }\n"
                        "function g.on_tick(state) state.n = state.n + 1 if old then state.old = { old } end if state.n == 2 then qge.load_scene('empty') end\n"
                        "if state.n == 3 then old = qge.spawn('a', 1, 1) end if state.n == 4 then old:remove() end if state.n == 6 then qge.load_scene('empty') end end return g") && start(st));
    kept->world = st->world;
    const size_t more = script_save(st->s, early, sizeof early);
    for (int i = 0; i < 9; i++) CHECK(tick(st));
    st->world = kept->world;
    CHECK(script_restore(st->s, early, more) && !step(st, &IDLE) && says(st, "state.old[1] is a thing that this room does not know: "));

    // The room goes away while the state still points into it.
    CHECK(load_text(st, "return { kinds = { a = {} }, on_start = function(state) state.a = qge.spawn('a', 0, 0) end, on_tick = function() end }") && start(st));
    static const char DESK[] = "return { docs = {}, new_state = function() return {} end, on_start = function() end, on_stamp = function() end, on_draw = function() end, on_tick = function(state) if state.a then error('x') end end }";
    CHECK(!load_text(st, DESK) && says(st, "state.a is a thing, and main.lua has no kinds and no scene any more"));
    CHECK(tick(st) && st->world.count == 1);
    stage_free(st);
    stage_free(kept);
}

// Whatever fails inside of a pcall leaves the room as it was, and everything works afterwards.
TEST(script_room_pcall_leaves_nothing) {
    CHECK(runs(ROOM("function imp.on_remove(me, state) if state.n == 0 then error('oops') end state.log = state.log .. me.id end",
                    "if state.n == 0 then assert(not pcall(one.remove, one) and not one.gone) state.n = 1 one:remove() assert(one.gone and state.log == '2') end"), 2));
    CHECK(runs(ROOM("function imp.on_spawn(me, state) me.ready = true if me.bad then qge.spawn('imp', 1, 1, { parent = me }) error('no') end end",
                    "local ok, why = pcall(qge.spawn, 'imp', 1, 1, { radius = 'x' }) assert(not ok and why:find('radius must be a number') and #qge.things('imp') == 2)\n"
                    "assert(not pcall(qge.spawn, 'imp', 1, 1, { x = 1 }) and not pcall(qge.spawn, 'imp', 1, 1, { 5 }) and #qge.things() == 5)\n"
                    "assert(not pcall(qge.spawn, 'imp', 1, 1, { bad = true }) and #qge.things() == 5)\n"                    // nor what its on_spawn began
                    "local new = qge.spawn('imp', 1, 1) assert(new.ready and #qge.things('imp') == 3) new:remove()"), 3));
    CHECK(runs(ROOM("", "assert(not pcall(me.hang_on, me, one, 'a\\nb') and me.parent == nil and not pcall(me.play, me, '../x', { blend = 1.5 }) and me.clip_blend ~= 1.5)"), 1));
    CHECK(runs(ROOM("function imp.on_spawn(me) if me.deep then qge.spawn('imp', 1, 1, { deep = true }) end end",
                    "assert(not pcall(qge.spawn, 'imp', 1, 1, { deep = true }) and #qge.things() == 5)"), 2));
}

// Whoever removes whom, and in what order: once for each thing.
TEST(script_room_on_remove_runs_once) {
    CHECK(runs(ROOM("function imp.on_remove(me, state) state.log = state.log .. me.id if me.parent then me.parent:remove() end assert(not me.gone) end\nhero.on_remove = imp.on_remove",
                    "if state.n == 0 then one.parent, two.parent = me, me one:remove() assert(state.log == '213' and me.gone and one.gone and two.gone, state.log) end state.n = 1"), 2));
    CHECK(runs(ROOM("function imp.on_remove(me, state) state.log = state.log .. me.id if me.id < 6 then qge.spawn('imp', 1, 1, { parent = me }) end end",   // what comes to it now goes with it
                    "if state.n == 0 then one:remove() assert(state.log == '26' and #qge.things('imp') == 1, state.log) end state.n = 1"), 2));
    CHECK(runs(ROOM("function imp.on_remove(me, state) state.log = state.log .. me.id if me == state.first then state.other:remove() assert(state.other.gone and not me.gone) end end",
                    "if state.n == 0 then state.first, state.other = one, two one:remove() assert(state.log == '23' and one.gone, state.log) state.first, state.other = nil, nil end state.n = 1"), 2));
    Stage *st = stage_new(1);                                      // no end to it
    CHECK(load_text(st, ROOM("function imp.on_remove(me) qge.spawn('imp', 1, 1, { parent = me.parent or me }) end", "one:remove()")) && start(st) && !step(st, &IDLE) && says(st, "the room is full"));
    stage_free(st);
}

// ---- kinds ----
TEST(script_room_kinds) {
    static const char GAME[] = ROOM(
        "hero.size = { 1, 2, 3 } hero.clip = 'idle' hero.model = 'm' hero.lamp = '#010203' hero.velocity = { 0, 1, 0 }\n"
        "function hero.hurt(me, n) me.hp = (me.hp or 10) - n return me.hp end\n"
        "function imp.on_spawn(me, state) state.log = state.log .. 's' .. me.id me.born = true end\n"
        "function imp.on_tick(me, state, input) state.log = state.log .. 't' .. me.id assert(me.born and input.x == 0) end\n"
        "function imp.on_remove(me, state) state.log = state.log .. 'r' .. me.id .. me.kind end",
        "assert(me.width == 1 and me.depth == 2 and me.height == 3 and me.clip == 'idle' and me.lamp == 0x010203FF and me.vy == 1 and me:hurt(3) == 7 or state.n > 0)\n"
        "state.n = state.n + 1\n"
        "if state.n == 1 then local new = qge.spawn('imp', -3, 0, { hp = 3, radius = 0.2, vx = 1 }) assert(new.born and new.hp == 3 and new.vx == 1 and new.team == 2 and new.id == 6) one:remove() end\n"
        "if state.n == 2 then state.log = state.log .. '|' end\n"
        "if state.n == 3 then assert(state.log == 's2s3s6r2impt3|t3t6', state.log) end");
    CHECK(runs(GAME, 3));

    static const struct { const char *kinds, *error; } bad[] = {
        {"imp.on_tick = 5", "main.lua:2: imp: on_tick must be a function, got a number"},
        {"imp['on_spawn'] = 'x'", "main.lua: imp: on_spawn must be a function, got a string"},
        {"imp.radius = 'x'", "main.lua: imp.radius must be a number, got a string"},
        {"imp.radius = 500", "main.lua: imp: radius must be from 0 to 100"},
        {"imp.x = 1", "main.lua: imp: 'x' is different for every thing, so a kind cannot give it"},
        {"imp.parent = 1", "main.lua: imp: 'parent' is different"},
        {"imp.size = 1", "main.lua: imp.size must be a list of three numbers"},
        {"imp.size = { 1, 2 }", "main.lua: imp.size must be a number, got a nil"},
        {"function imp.on_tikc() end", "main.lua: imp: nothing ever calls 'on_tikc'. Did you mean 'on_tick'?"},
        {"function imp.move() end", "main.lua: imp: every thing has 'move' already"},
        {"imp[1] = 1", "main.lua: imp: its fields have names, got [1]"},
        {"imp = 5", "main.lua: the kind 'imp' must be a table, got a number"},
        {"imp[true] = 1", "main.lua: imp: table keys must be"},
    };
    Stage *st = stage_new(1);
    for (size_t i = 0; i < sizeof bad / sizeof *bad; i++) {
        char text[2048];
        snprintf(text, sizeof text, ROOM("%s", ""), bad[i].kinds);
        CHECK(!load_text(st, text) && says(st, bad[i].error));
    }
    static const struct { const char *game, *error; } whole[] = {
        {"return { scene = 5 }", "main.lua: scene must be the name of a file in scenes/"},
        {"return { kinds = 5 }", "main.lua: kinds must be a table"},
        {"return { kinds = { {} } }", "main.lua: every one of the kinds has a name"},
        {"return { kinds = { ['a-very-long-name-that-nobody-would-write'] = {} } }", "main.lua: the kind 'a-very-long-name-that-nobody-would-write': "},
        {"return { kinds = { ['costarring'] = {}, ['liquid'] = {} } }", "look alike to QGE. Rename one of them"},
        {"return { kinds = {}, on_tick = 5 }", "main.lua: on_tick must be a function"},
        {"local k = {} for i = 1, 257 do k['k' .. i] = {} end return { kinds = k }", "257 kinds are too many, the limit is 256"},
    };
    for (size_t i = 0; i < sizeof whole / sizeof *whole; i++) CHECK(!load_text(st, whole[i].game) && says(st, whole[i].error));
    CHECK(load_text(st, "return { kinds = {} }") && start(st) && tick(st) && st->world.count == 0);     // enough for a game
    CHECK(load_text(st, "return { scene = 'missing' }") && !script_start(st->s) && says(st, "there is no scenes/missing.scene"));
    CHECK(load_text(st, "return { scene = 'arena' }") && !script_start(st->s) && says(st, "scenes/arena.scene: thing 1: there is no kind 'hero' in main.lua's kinds"));
    st->scene = "qge scene 2\n[thing]\nradius = x\n";
    CHECK(!script_start(st->s) && says(st, "scenes/arena.scene:3: "));
    stage_free(st);

    // The file of a kind is named.
    st = stage_new(1);
    const ScriptFile files[2] = {{"main.lua", "return { kinds = { imp = require 'imp' } }", 42}, {"imp.lua", "return { radius = -1 }", 22}};
    CHECK(!script_load(st->s, files, 2, NULL) && says(st, "imp.lua: imp: radius must be from 0"));
    stage_free(st);
}

// A change of a kind reaches things that are there, but only what nobody else has set. The same files again change nothing.
TEST(script_room_reload) {
    static const char SAME[] = ROOM("imp.drag = 2 imp.clip = 'bite' imp.model = 'imp' hero.velocity = { 1, 0, 0 }", "state.n = state.n + 1 if state.n == 2 then two.radius = 0.5 two.own = { 1 } end");
    Stage *st = stage_new(1), *other = stage_new(1);
    CHECK(load_text(st, SAME) && start(st) && load_text(other, SAME) && start(other));
    for (int i = 0; i < 40; i++) {
        if (i % 3 == 1) CHECK(load_text(other, SAME));
        CHECK(tick(st) && tick(other));
        CHECK_EQ(all_hash(st), all_hash(other));
    }
    const Thing *one = world_thing(&st->world, 2), *two = world_thing(&st->world, 3);
    CHECK(one->radius == 0.3f && two->radius == 0.5f && one->drag == 2 && one->clip_length == 0.25f);
    CHECK(load_text(st, ROOM("imp.radius = 0.2 hero.speed = 9", "assert(me.speed == 9 and two.own[1] == 1)")) && tick(st));
    CHECK(one->radius == 0.2f && two->radius == 0.5f && one->drag == 0 && one->clip[0] == 0 && one->clip_length == 0);
    CHECK(!load_text(st, ROOM("imp.radius = 0.9 imp.x = 5", "")) && one->radius == 0.2f && tick(st));    // a broken version changes nothing

    // The kind goes away and comes back: its things stay, without rules.
    CHECK(load_text(st, "local g = { scene = 'arena', kinds = { hero = {} } } function g.new_state() return {} end function g.on_tick() local imp = qge.things()[2] assert(imp.kind == 'imp' and imp.hp == 12) end return g"));
    CHECK(same_text(st->remark, "qge: main.lua has no kind 'imp' any more. 2 things are of this kind, and they stand still now\n"));
    CHECK(tick(st) && one->radius == 0.5f && two->radius == 0.5f);
    CHECK(load_text(st, SAME) && tick(st) && one->radius == 0.3f);
    stage_free(st);
    stage_free(other);
}

// ---- functions of a thing, and of qge ----
TEST(script_room_functions) {
    static const char *const good[] = {                            // each one is run in a new room with Zoe at 0 0, imps at 3 0 and 0 -4, a wall at 5.5
        "assert(me:move(1, 0.5) == true and me.x == 1 and me.y == 0.5) me.x, me.y = 4, 0 one:remove() assert(me:move(3, 0) == false and me.x > 4.5 and me.x < 5.2)",
        "one.y = -9 local dx, dy, far = me:way_to(one) assert(dx > 0.2 and dy < -0.8 and far > 9 and far < 10)",
        "me:look_at(one) assert(me.turn == 90) me:look_at(0, 3) assert(me.turn == 180 or me.turn == -180) me:look_at(me) me:look_at(0, 0)",
        "assert(me:distance(one) == 3 and me:distance(0, 5) == 5 and me:distance(me) == 0)",
        "assert(me:sees(one)) one.x = 9 assert(not me:sees(one))",
        "two.model = 'imp' two:play('bite') assert(two.clip == 'bite' and two.clip_length == 0.25 and two.clip_loop and not two:clip_done())",
        "two:play('walk', { loop = false, speed = 2, blend = 0.5, length = 0.1 }) two:play('walk', { again = true, loop = false }) assert(two.clip_length == 0.5 and two.clip_blend == 0.5 and two.clip_speed == 1 and not two:clip_done()) two.clip_time = 1 assert(two:clip_done()) two.clip = '' assert(two:clip_done())",
        "two.model = 'imp' two:play('walk', { blend = 0.3 }) two:play('bite', { from = 'arm', length = 0.4 }) assert(two.clip == 'walk' and two:clip_done('arm') == false and two:clip_done('leg') and two:clip_at(0, 'arm') and not two:clip_at(0.3, 'arm')) two:play('bite', { add = true }) two:clip_stop('arm') two:clip_stop()",
        "two:play('walk', { time = 0.25 }) assert(two.clip_time == 0.25 and two:clip_at(0.26) and not two:clip_at(0.24) and not two:clip_at(0.27)) two:clip_mix('limp', 0.5) two:clip_mix('limp', 0) two:clip_mix('', 0)",
        "me:aim_joint('head', one) me:aim_joint('head', 20) me:aim_joint('head', 20, -5) me:aim_joint('head', nil) me:aim_joint('head') me:aim_joint('head', me)",
        "one:hang_on(me) assert(one.parent == me and one.x == 0) me.x = 2 one.y = 1 one:hang_on(nil) assert(one.parent == nil and one.x == 2 and one.y == 1)",
        "one:hang_on(me, 'hand') assert(one.joint == 'hand') me:remove() assert(one.gone and me.gone)",

        "local new = qge.spawn('imp', 1, 2) assert(new.x == 1 and new.y == 2 and new.hp == 7 and new.kind == 'imp' and new == qge.things('imp')[3])",
        "local new = qge.spawn('imp', 1, 2, { z = 3, size = { 4, 5, 6 }, clip = 'bite', model = 'imp', friend = me, parent = nil }) assert(new.z == 3 and new.depth == 5 and new.height == 6 and new.friend == me and new.clip_length == 0.25)",
        "assert(#qge.things() == 5 and #qge.things('imp') == 2 and #qge.things('') == 2 and qge.things('imp')[1] == one)",
        "assert(qge.nearest('imp', me) == one and qge.nearest('imp', one) == two and qge.nearest('imp', 0, -3) == two and qge.nearest('imp', me, 2.9) == nil and qge.nearest('hero', me) == nil and qge.nearest('imp', 0, -3, 0.5) == nil)",
        "local h = qge.hit(me, { distance = 4 }) assert(#h == 2 and h[1] == one and h[2] == two and #qge.hit(me) == 0 and #qge.hit(me, { distance = 4, kind = 'imp' }) == 2)",
        "me.turn = 90 local h = qge.hit(me, { distance = 4, width = 90 }) assert(#h == 1 and h[1] == one and qge.hit(me, { distance = 4, width = 90, turn = 0 })[1] == two)",
        "local h = qge.hit(me, { distance = 9, kind = '' }) assert(#h == 2 and h[1].name == 'wall' and h[2].name == 'lamp' and #qge.hit(one, { distance = 9 }) == 1 and #qge.hit(one, { distance = 9, team = 2 }) == 1 and #qge.hit(me, { x = 3, y = 0, distance = 0.1 }) == 1)",
        "local who, far, x, y, nx, ny = qge.ray(0, 0, 20, 0, { except = me }) assert(who == one and math.abs(far - 2.7) < 1e-5 and x == far and y == 0 and nx == -1 and ny == 0)",
        "assert(select('#', qge.ray(0, 0, 0, 9, { except = me })) == 0 and qge.ray(0, 0, 20, 0, { walls = true }).name == 'wall' and qge.ray(0, 0, 20, 0, { kind = 'imp', radius = 0.1 }) == one)",
        "assert(qge.find('wall').id == 4 and qge.find('nobody') == nil and qge.find('') == nil)",
        "qge.follow(two) qge.follow(nil) qge.shake(0.2, 10) qge.shake(0.3, 10, me.turn + 0.5) qge.shake(0.4, 10, nil) qge.freeze(3) qge.flash(0xFFFFFF80, 5) qge.slow(0.25, 40) qge.slow(1) qge.slow(1, 5) qge.slow(0.1, 0)",
        "qge.sparks { at = me } qge.sparks { x = 1, y = 2, z = 0.5, count = 30, speed = 2, up = 1, turn = 90, width = 40, size = 0.1, seconds = 1, gravity = 0, glow = 0, color = 0xFF0000FF, cover = 1 }",
        "assert(qge.sin(90) == 1 and qge.cos(180) == -1 and qge.sin(0) == 0 and math.abs(qge.sin(30) - 0.5) < 1e-6 and qge.sqrt(9) == 3 and qge.sqrt(2) == math.sqrt(2))",
        "assert(qge.sin(math.maxinteger) == qge.sin(math.maxinteger % 360) and qge.sin(math.mininteger) == qge.sin(math.mininteger % 360) and qge.cos(360 * 10^12 + 90) == 0 and qge.sin(360.0 * 2^900) == qge.sin(math.fmod(360.0 * 2^900, 360)))",
        "assert(qge.sin(3.6e6 + 30.5) == qge.sin(30.5) and qge.cos(-3.6e6 - 30) == qge.cos(-30) and qge.sin(1.5e6 + 90) == qge.sin((1.5e6 + 90) % 360) and qge.direction(720000090) == 1)",
        "me.turn = 1e300 me.pitch = 7200045 me.roll = -7200045 me.turn = me.turn + 3.6e9 assert(me.pitch == 45 and me.roll == -45 and me.turn > -360 and me.turn < 360) qge.room().sun_turn = 1e18 qge.shake(0.1, 5, 1e15) qge.sparks { at = me, turn = -1e200 } qge.hit(me, { turn = 1e10 })",
        "local x, y = qge.direction(90) assert(x == 1 and y == 0 and qge.turn_to(1, 0) == 90 and qge.turn_to(0, -1) == 0 and select(2, qge.direction(180)) == 1)",
        "qge.load_scene('empty') assert(#qge.things() == 5)",
        "local empty = qge.scene('empty') assert(#empty.things == 0 and empty.side == false and empty.wide == 0 and #empty.open == 0 and #qge.things() == 5)",
        "qge.room().side = true assert(qge.land(0, 0) == nil and qge.set_land(0, 0, 'solid') == false and qge.set_land(0, 0, nil, 3, 3) == false) me:drop() me:drop(3)",
        "assert(me.on_ground == false and me.on_wall == 0 and me.on_ceiling == false and me.on_slope == false and me.crushed == false and me.stands_on == nil)",
        "local r = qge.room() assert(r == qge.room())",
        "qge.play('hit') qge.play('hit', nil) qge.play('hit', {}) qge.play('hit', { volume = 0, pitch = 2, vary = 1, x = me.x, y = -1000 })",
        "qge.music() qge.music(nil) qge.music('calm') qge.music('fight', { fade = 0, volume = 0.5 }) qge.music(nil, { fade = 90 }) qge.music(qge.room().wave)",
    };
    static const struct { const char *code, *error; } bad[] = {
        {"me:move(1)", "me:move takes 2 arguments, got 1"}, {"me:move(1, 'x')", "me:move: dy must be a number, got a string"}, {"me:move(1, 1 / 0)", "me:move: dy must be from"},
        {"me:way_to()", "me:way_to takes 1 argument, got 0"}, {"me:way_to(5)", "me:way_to: other must be a thing, got a number"},
        {"me:look_at(nil)", "me:look_at: other must be a thing, got a nil"}, {"me:look_at(5)", "me:look_at: y is missing: give a thing, or x and y"},
        {"me:distance({})", "me:distance: other must be a thing, got a table"}, {"me:distance(0 / 0, 1)", "me:distance: x must be from"},
        {"me:sees(qge.room())", "me:sees: other must be a thing, got a room"},
        {"me:play()", "me:play takes 1 or 2 arguments, got 0"}, {"me:play('a', 5)", "me:play: options must be a table"}, {"me:play('a', { lopo = true })", "me:play: there is no option 'lopo'. Did you mean 'loop'?"},
        {"me:play('a', { loop = 1 })", "me:play: loop must be true or false, got a number"}, {"me:play('a', { speed = -1 })", "me:play: speed must be from 0"}, {"me:play('a', { 5 })", "me:play: options have names"},
        {"me:play('../a')", "clip must be a name inside the project"},
        {"me:clip_done('a', 1)", "me:clip_done takes 0 or 1 arguments, got 2"}, {"me:clip_done({})", "me:clip_done: from must be a text, got a table"},
        {"me:clip_at()", "me:clip_at takes 1 or 2 arguments, got 0"}, {"me:clip_at(-1)", "me:clip_at: seconds must be from 0"}, {"me:clip_stop(true)", "me:clip_stop: from must be a text, got a boolean"},
        {"me:clip_mix('a')", "me:clip_mix takes 2 arguments, got 1"}, {"me:clip_mix('a', 2)", "me:clip_mix: share must be from 0 to 1"}, {"me.clip = '' me:clip_mix('a', 1)", "me:clip_mix: there is no clip to mix it with"},
        {"me:aim_joint()", "me:aim_joint takes 1 to 3 arguments, got 0"}, {"me:aim_joint('')", "me:aim_joint: a joint must have a name"}, {"me:aim_joint('head', 200)", "me:aim_joint: turn must be from -180 to 180"}, {"me:aim_joint('head', 'x')", "me:aim_joint: other must be a thing, got a string"},
        {"me:play('a', { from = 5 > 3 })", "me:play: from must be a text, got a boolean"}, {"me:play('', { from = 'arm' })", "me:play: a layer needs a clip"}, {"me:play('a', { from = '../b' })", "joint must be"}, {"me:remove(1)", "me:remove takes 0 arguments, got 1"},
        {"me:hang_on()", "me:hang_on takes 1 or 2 arguments, got 0"}, {"me:hang_on(me)", "me:hang_on: "}, {"me:hang_on(one, 5 > 3)", "me:hang_on: joint must be a text, got a boolean"},

        {"qge.spawn('ipm', 1, 2)", "qge.spawn: there is no kind 'ipm' in main.lua's kinds. Did you mean 'imp'?"}, {"qge.spawn('imp', 1)", "qge.spawn takes 3 or 4 arguments, got 2"},
        {"qge.spawn('imp', 1, 2, 3)", "qge.spawn: fields must be a table"}, {"qge.spawn('imp', 1, 2, { x = 3 })", "qge.spawn: imp 6: 'x' does not belong into the fields"},
        {"qge.spawn('imp', 1, 2, { radius = 'a' })", "qge.spawn: imp 6.radius must be a number"},
        {"qge.spawn('imp', 1, 2, { move = 1 })", "every thing has 'move' already"}, {"qge.spawn('imp', 1, 2, { 5 })", "qge.spawn: imp 6: its fields have names"}, {"qge.spawn('', 1, 2, { kind = 'imp' })", "qge.spawn: thing 6: 'kind' does not belong into the fields"},
        {"qge.spawn('', 1, 2, { mark = 'circle' })", "qge.spawn: thing 6: mark must be empty or one of disc|ring|arc|line|spot"}, {"one.mark = 5", "imp 2.mark must be a text, got a number"}, {"one.fade_ticks = -1", "imp 2: fade_ticks must be from 0 to 3600"},
        {"for i = 1, 2000 do qge.spawn('imp', 0, 0) end", "qge.spawn: the room is full, it holds 1024 things"},
        {"qge.land(0, 0)", "qge.land: this room is seen from above. Say side = yes in its scene"}, {"qge.land(0)", "qge.land takes 2 arguments, got 1"}, {"qge.set_land(0, 0, 'solid')", "qge.set_land: this room is seen from above"},
        {"qge.room().side = true qge.set_land(0, 0, 'sloid')", "qge.set_land: what is 'sloid'. There are nil, solid, low, up, down, up_1, up_2, down_1 and down_2. Did you mean 'solid'?"}, {"qge.room().side = true qge.set_land(0, 0, 'low', 0)", "qge.set_land: wide must be from 1 to 512"},
        {"qge.scene('missing')", "qge.scene: there is no scenes/missing.scene"}, {"me:drop()", "me:drop: this room is seen from above"}, {"me.on_ground = true", "every thing has 'on_ground' already"}, {"qge.room().side = true me:move(1, 'x')", "me:move: dz must be a number"},
        {"qge.load_scene('missing')", "qge.load_scene: there is no scenes/missing.scene"}, {"qge.load_scene('')", "qge.load_scene: name is empty"}, {"qge.load_scene({})", "qge.load_scene: name must be a text, got a table"},
        {"qge.things('ipm')", "qge.things: there is no kind 'ipm'"}, {"qge.things(1, 2)", "qge.things takes 0 or 1 arguments, got 2"},
        {"qge.nearest('imp')", "qge.nearest takes 2 to 4 arguments, got 1"}, {"qge.nearest('imp', 'x')", "qge.nearest: me must be a thing, got a string"}, {"qge.nearest('imp', 1)", "qge.nearest: y must be a number, got a no value"},
        {"qge.nearest('imp', me, -1)", "qge.nearest: within must be from 0"}, {"qge.nearest('imp', me, 1, 2)", "qge.nearest takes a kind, a thing and how far"}, {"qge.nearest(nil, me)", "qge.nearest: kind must be a text, got a nil"},
        {"qge.hit()", "qge.hit takes 1 or 2 arguments, got 0"}, {"qge.hit(me, { distnace = 2 })", "qge.hit: there is no option 'distnace'. Did you mean 'distance'?"}, {"qge.hit(me, { team = 1.5 })", "qge.hit: team must be a whole number"},
        {"qge.hit(me, { width = 400 })", "qge.hit: width must be from 0 to 360"}, {"qge.hit(me, { kind = 'ipm' })", "qge.hit: there is no kind 'ipm'"}, {"qge.hit(5)", "qge.hit: me must be a thing"},
        {"qge.ray(0, 0, 1)", "qge.ray takes 4 or 5 arguments, got 3"}, {"qge.ray(0, 0, 1, {})", "qge.ray: to_y must be a number"}, {"qge.ray(0, 0, 1, 1, { except = 5 })", "qge.ray: except must be a thing"},
        {"qge.find(true)", "qge.find: name must be a text, got a boolean"}, {"qge.find()", "qge.find takes 1 argument, got 0"}, {"qge.room(1)", "qge.room takes 0 arguments, got 1"},
        {"qge.follow(5)", "qge.follow: thing must be a thing, got a number"}, {"qge.follow(me, 1)", "qge.follow takes 0 or 1 arguments, got 2"},
        {"qge.shake(1)", "qge.shake takes 2 or 3 arguments, got 1"}, {"qge.shake(1, 5, 'left')", "qge.shake: turn must be a number, got a string"}, {"qge.shake(1, 5, 0 / 0)", "qge.shake: turn must be"}, {"qge.shake(-1, 5)", "qge.shake: metres must be from 0"}, {"qge.shake(1, 1.5)", "qge.shake: ticks must be a whole number"},
        {"qge.slow()", "qge.slow takes 1 or 2 arguments, got 0"}, {"qge.slow(0.5)", "qge.slow: ticks must be a whole number"}, {"qge.slow(0.05, 5)", "qge.slow: factor must be from 0.1 to 1"}, {"qge.slow(2, 5)", "qge.slow: factor must be from 0.1 to 1"},
        {"qge.slow('a', 5)", "qge.slow: factor must be a number"}, {"qge.slow(0/0, 5)", "qge.slow: factor must be"}, {"qge.slow(0.5, -1)", "qge.slow: ticks must be from 0"},
        {"qge.freeze('x')", "qge.freeze: ticks must be a whole number, got a string"}, {"qge.freeze(-1)", "qge.freeze: ticks must be from 0"}, {"qge.flash(-1, 5)", "qge.flash: color must be from 0"}, {"qge.flash(1, {})", "qge.flash: ticks must be"},
        {"qge.sparks {}", "qge.sparks: say where: { at = me } or { x = ..., y = ... }"}, {"qge.sparks { at = me, cuont = 5 }", "qge.sparks: there is no option 'cuont'. Did you mean 'count'?"}, {"qge.sparks { at = 5 }", "qge.sparks: at must be a thing"},
        {"qge.sparks { at = me, image = {} }", "qge.sparks: image must be"}, {"qge.sparks { at = me, count = 5000 }", "qge.sparks: count must be from 0 to 1000"}, {"qge.sparks(me)", "qge.sparks: options must be a table"},
        {"qge.play()", "qge.play takes 1 or 2 arguments, got 0"}, {"qge.play('hit', 0.5)", "qge.play: options must be a table, such as { volume = 0.5 }, got a number"}, {"qge.play('hit', { volume = 1.1 })", "qge.play: volume must be from 0 to 1"},
        {"qge.play('hit', { pitch = 0.4 })", "qge.play: pitch must be from 0.5 to 2"}, {"qge.play('hit', { vary = '1' })", "qge.play: vary must be a number, got a string"}, {"qge.play('hit', { x = 1 })", "qge.play: x and y belong together: { x = me.x, y = me.y }"},
        {"qge.play('hit', { x = 1, y = 1e9 })", "qge.play: y must be from -1000 to 1000"}, {"qge.play('hit', { x = 1, y = true })", "qge.play: y must be a number, got a boolean"}, {"qge.play('hit', { pithc = 1 })", "qge.play: there is no option 'pithc'. Did you mean 'pitch'?"},
        {"qge.play(me)", "qge.play: sound must be a text, got a thing"}, {"qge.music('')", "qge.music: sound is empty. qge.music() without anything lets the music end"}, {"qge.music(5 > 3)", "qge.music: sound must be a text, got a boolean"},
        {"qge.music('calm', { fade = 1.5 })", "qge.music: fade must be a whole number"}, {"qge.music('calm', { fade = -1 })", "qge.music: fade must be from 0 to 3600"}, {"qge.music('calm', { volume = 2 })", "qge.music: volume must be from 0 to 1"},
        {"qge.music('calm', { pitch = 2 })", "qge.music: there is no option 'pitch'"}, {"qge.music('calm', 60)", "qge.music: options must be a table, such as { fade = 60 }, got a number"},
        {"qge.key('use')", "qge.key works only in on_draw"}, {"qge.to_screen(me, 2)", "qge.to_screen works only in on_draw"}, {"qge.to_screen(1, 2, 3)", "qge.to_screen works only in on_draw"},
        {"qge.sin('x')", "qge.sin: degrees must be a number"}, {"qge.cos({})", "qge.cos: degrees must be a number"}, {"qge.turn_to(1)", "qge.turn_to takes 2 arguments, got 1"}, {"qge.turn_to(1, 'x')", "qge.turn_to: dy must be a number"},
        {"qge.direction()", "qge.direction takes 1 argument, got 0"}, {"qge.direction(0 / 0)", "qge.direction: turn must be a finite number, got"}, {"qge.sin(1 / 0)", "qge.sin: degrees must be a finite number, got inf: something was divided by 0"}, {"qge.sparks { at = me, turn = -1 / 0 }", "qge.sparks: turn must be a finite number, got -inf"},
        {"qge.hit(me, { turn = 0 / 0 })", "qge.hit: turn must be a finite number"}, {"me.turn = 1 / 0", "something was divided by 0"}, {"qge.sqrt(-1)", "qge.sqrt: n must be from 0"}, {"qge.sqrt('4')", "qge.sqrt: n must be a number, got a string"},
    };
    Stage *st = stage_new(1);
    char text[2048];
    for (size_t i = 0; i < sizeof good / sizeof *good; i++) {
        snprintf(text, sizeof text, ROOM("", "%s"), good[i]);
        const bool ok = load_text(st, text) && start(st) && tick(st);
        if (!ok) printf("  failed: %s\n  %s\n", good[i], script_error(st->s));
        CHECK(ok);
    }
    for (size_t i = 0; i < sizeof bad / sizeof *bad; i++) {
        snprintf(text, sizeof text, ROOM("", "%s"), bad[i].code);
        CHECK(load_text(st, text) && start(st));
        const uint64_t before = all_hash(st);
        if (step(st, &IDLE)) { printf("  should have failed: %s\n", bad[i].code); CHECK(!"it failed"); continue; }
        CHECK(says(st, bad[i].error) && strncmp(script_error(st->s), "main.lua:5: ", 12) == 0 && all_hash(st) == before);
    }
    // Every function is in both lists.
    for (int methods = 0; methods < 2; methods++) {
        const char *name;
        for (uint32_t i = 0; (name = methods ? script_method_name(i) : script_api_name(i)) != NULL; i++) {
            static const char *const desk[] = {"achieve", "add_paper", "slide_paper", "remove_paper", "set_text", "hold", "close_lens", "clear_stamps", "paper", "papers", "raise", "lock", "random", "log", "draw_text", "text_size", "view", "draw_rect", "draw_image", "set_picture", "set_page"};
            static const char *const LATER[] = {"to_screen", "key"};               // only in on_draw: below
            bool tested = false, refused = false;
            for (size_t k = 0; !methods && k < sizeof desk / sizeof *desk; k++) tested |= strcmp(name, desk[k]) == 0;
            if (tested) continue;                                  // script_api_limits has them
            snprintf(text, sizeof text, "%s%s", methods ? ":" : "qge.", name);
            for (size_t k = 0; k < sizeof good / sizeof *good; k++) tested |= strstr(good[k], text) != NULL;
            tested |= !methods && (strcmp(name, LATER[0]) == 0 || strcmp(name, LATER[1]) == 0);
            for (size_t k = 0; k < sizeof bad / sizeof *bad; k++) refused |= strstr(bad[k].code, text) != NULL;
            if (!tested || !refused) printf("  %s is not tested\n", text);
            CHECK(tested && refused);
        }
    }

    // What the picture gets.
    st->bursts = 0;
    CHECK(load_text(st, ROOM("", "qge.sparks { at = one, count = 3 }")) && start(st) && tick(st));
    CHECK(st->bursts == 1 && st->burst.x == 3 && st->burst.y == 1 && st->burst.count == 3 && st->burst.color == 0xFFB050FFu && st->burst.width == 360 && st->burst.glow == 2 && !st->burst.image[0]);
    CHECK(load_text(st, ROOM("", "qge.sparks { at = one, image = 'smoke', cover = 1 }")) && start(st) && tick(st));        // a picture has its own colours
    CHECK(st->bursts == 2 && strcmp(st->burst.image, "smoke") == 0 && st->burst.color == 0xFFFFFFFFu && st->burst.glow == 1);

    // In on_draw one may look, and nothing else.
    static const struct { const char *code, *error; } draw[] = {
        {"assert(qge.find('Zoe').x == 0 and #qge.hit(qge.find('Zoe')) == 0 and qge.find('Zoe'):distance(1, 0) == 1 and qge.room().sun_r == 0.5)", NULL},
        {"qge.find('Zoe').x = 1", "hero 1: nothing may change in on_draw. Do it in on_tick"}, {"qge.room().sun_r = 1", "the room: nothing may change in on_draw"}, {"qge.find('Zoe').hp = 1", "nothing may change in on_draw"},
        {"qge.find('Zoe'):move(1, 0)", "me:move is not allowed in on_draw, which may only draw"}, {"qge.spawn('imp', 1, 1)", "qge.spawn is not allowed in on_draw"}, {"qge.find('Zoe').list[1] = 5", "hero 1.list[1] was changed by on_draw"},
        {"local x, y, seen = qge.to_screen(1, 2, 3) assert(x == 7 and y == -8 and seen == true) x, y, seen = qge.to_screen(1, 3, -2) assert(seen == false and math.type(x) == 'integer')", NULL},
        {"local a, b = select('#', qge.to_screen(qge.find('Zoe'))), select('#', qge.to_screen(qge.find('Zoe'), 2.5)) assert(a == 3 and b == 3)", NULL},
        {"assert(qge.key('walk') == '<0>' and qge.key('attack') == '<1>' and qge.key('use') == '<8>' and qge.key('menu') == '<64>')", NULL},
        {"qge.key('usee')", "qge.key: there is no action 'usee'. Did you mean 'use'?"}, {"qge.key('jump about')", "There are walk, attack, special, jump, dash, use, first, second and menu"}, {"qge.key(8)", "qge.key: action must be a text such as \"use\", got a number"},
        {"qge.key()", "qge.key takes 1 argument, got 0"}, {"qge.to_screen()", "qge.to_screen takes 1 to 3 arguments, got 0"}, {"qge.to_screen(1)", "qge.to_screen: y is missing: give x, y and z, or a thing and how high above it"}, {"qge.to_screen(1, 2)", "qge.to_screen: z is missing: give x, y and z, or a thing"},
        {"qge.to_screen(nil, 2)", "qge.to_screen: thing must be a thing, got a nil"}, {"qge.to_screen(qge.room())", "thing must be a thing, got a room"}, {"qge.to_screen(qge.find('Zoe'), 'high')", "qge.to_screen: height must be a number, got a string"},
        {"qge.to_screen(qge.find('Zoe'), 2, 3)", "qge.to_screen: x must be a number, got a thing"}, {"qge.to_screen(1, 2, 0 / 0)", "qge.to_screen: z must be from -1000 to 1000"}, {"qge.to_screen(1, 1e9, 2)", "qge.to_screen: y must be from"},
    };
    for (size_t i = 0; i < sizeof draw / sizeof *draw; i++) {
        snprintf(text, sizeof text, "local g = { scene = 'arena', kinds = { hero = { on_spawn = function(me) me.list = { 1 } end }, imp = {} } } function g.on_draw(state) %s end return g", draw[i].code);
        CHECK(load_text(st, text) && start(st) && tick(st));
        const uint64_t before = all_hash(st);
        CHECK_EQ(script_draw(st->s), draw[i].error == NULL);
        if (draw[i].error) CHECK(says(st, draw[i].error));
        CHECK_EQ(all_hash(st), before);
    }
    // A desk game has no room, and is told so.
    CHECK(load_text(st, "local g = { docs = {} } function g.new_state() return {} end function g.on_start() end function g.on_stamp() end function g.on_draw() end function g.on_tick() qge.spawn('imp', 1, 1) end return g"));
    CHECK(start(st) && !script_tick(st->s, &IDLE) && says(st, "qge.spawn: this game has no room. Give main.lua a `scene` or `kinds`"));
    stage_free(st);
}

// ---- things without a kind, and fading ----
TEST(script_room_spawns_without_a_kind) {
    CHECK(runs(ROOM("", "local new = qge.spawn('', 1, 2, { z = 0.5, turn = 30, mark = 'arc', mark_radius = 2.1, mark_open = 200, mark_color = 0xD8E8FF70, fade_ticks = 8, note = 'x' })\n"
                        "assert(new.kind == '' and new.shape == 'none' and new.mark == 'arc' and new.mark_open == 200 and new.mark_color == 0xD8E8FF70 and new.fade_ticks == 8 and new.note == 'x' and new.z == 0.5)\n"
                        "assert(qge.spawn('', 1, 2).shape == 'none' and #qge.things('') == 4 and #qge.hit(me, { distance = 9, kind = '' }) == 2)\n"            // the wall and the lamp
                        "local body = qge.spawn('', 1, 1, { shape = 'circle', solid = true }) assert(body.shape == 'circle' and body.radius == 0.5)\n"
                        "assert(#qge.hit(me, { distance = 9, kind = '' }) == 3 and qge.nearest('', me) == body and qge.ray(0, 0, 2, 2, { except = me }) == body)\n"
                        "local late = qge.spawn('', 1, 2) late.kind = 'imp' assert(late.shape == 'circle' and late.radius == one.radius and late.solid)\n"               // a body comes with a kind
                        "local flat = qge.spawn('', 1, 2, { shape = 'none' }) flat.kind = 'imp' assert(flat.shape == 'none')"), 1));                              // unless somebody said no
    // Nobody steps them, and the same files again change nothing.
    static const char GAME[] = ROOM("", "state.n = state.n + 1 if state.n == 1 then qge.spawn('', 1, 2, { mark = 'line', vx = 1 }) end");
    Stage *st = stage_new(1), *other = stage_new(1);
    CHECK(load_text(st, GAME) && start(st) && load_text(other, GAME) && start(other));
    for (int i = 0; i < 9; i++) {
        CHECK(tick(st) && tick(other) && load_text(other, GAME));
        CHECK_EQ(all_hash(st), all_hash(other));
    }
    const Thing *line = world_thing(&st->world, 6);
    CHECK(line && line->mark == SIGN_LINE && line->shape == SHAPE_NONE && line->at[0] > 1.1f);
    stage_free(st);
    stage_free(other);
}

TEST(script_room_fades) {
    // four ticks: the one that says it is the first. on_remove runs, and whoever hangs on it goes too.
    CHECK(runs(ROOM("function imp.on_remove(me, state) state.log = state.log .. me.id .. '@' .. state.n .. ' ' end function imp.on_tick(me, state) if me.fade_ticks > 0 then state.log = state.log .. me.fade_ticks .. ' ' end end",
                    "state.n = state.n + 1\n"
                    "if state.n == 1 then two:hang_on(one) one.fade_ticks = 4 assert(one.fade_ticks == 4 and #qge.hit(me, { distance = 9, kind = 'imp' }) == 0 and qge.nearest('imp', me) == nil and qge.ray(0, 0, 5, 0, { except = me }) == nil) end\n"
                    "if state.n < 5 then assert(#qge.things('imp') == 2) else assert(one == nil and two == nil and state.log == '4 3 2 1 2@4 3@4 ', state.log) end"), 6));
    // One that somebody stands in stands still in a freeze, another is made whole again. Then two that fade from birth.
    CHECK(runs(ROOM("imp.sensor, imp.solid = true, false\n"
                    "function imp.on_leave(me, other, state) state.log = state.log .. 'leave ' end function imp.on_remove(me, state) state.log = state.log .. 'gone@' .. state.n .. ' ' end",
                    "state.n = state.n + 1\n"
                    "if state.n == 1 then me.x = 3 two.fade_ticks = 5 end\n"
                    "if state.n == 2 then one.fade_ticks = 3 qge.freeze(4) end\n"
                    "if state.n == 4 then assert(one.fade_ticks == 2 and two.fade_ticks == 3) end\n"                                     // the freeze begins after the tick that asks for it
                    "if state.n == 7 then two.fade_ticks = 0 assert(qge.nearest('imp', me) == two) end\n"
                    "if state.n == 30 then assert(state.log == 'leave gone@8 ' and one.id == 3 and one.fade_ticks == 0, state.log) end"), 30));
    CHECK(runs("local g = { scene = 'arena', kinds = { hero = { on_remove = function(me, state) state.log = state.log .. state.n end }, imp = { fade_ticks = 3 } } }\n"
               "function g.new_state() return { n = 0, log = '' } end function g.on_tick(state) state.n = state.n + 1 local left = #qge.things('imp') assert(left == (state.n < 4 and 2 or 0), state.n .. ' ' .. left) end return g", 6));
    // Its sparks are as weak as it is.
    Stage *st = stage_new(1);
    CHECK(load_text(st, ROOM("", "state.n = state.n + 1 if state.n == 1 then one.fade_ticks = 9 end qge.sparks { at = one, color = 0xFF000080 }")) && start(st));
    for (int i = 0; i < 9; i++) {
        CHECK(tick(st));
        CHECK_EQ(st->burst.color, 0xFF000000u | (uint32_t)(128 * (i ? 1 - (float)i / 8 : 1) + 0.5f));
    }
    CHECK(!world_thing(&st->world, 2) && world_thing(&st->world, 3));
    stage_free(st);
}

// Those whose time is over go after everything else in the tick, and each of them is a callback of its own.
TEST(script_room_fades_with_its_own_callback) {
    // Nothing but on_remove, in a tick in which no other callback of a thing runs.
    Stage *st = stage_new(1);
    CHECK(load_text(st, ROOM("function imp.on_remove(me, state) state.last = qge.spawn('', me.x, me.y, { mark = 'disc', fade_ticks = 5 }) qge.play('hit') end",
                             "state.n = state.n + 1 if state.n == 1 then one.fade_ticks = 3 end")) && start(st));
    for (int i = 0; i < 3; i++) CHECK(st->plays == 0 && tick(st));
    CHECK(st->plays == 1 && !world_thing(&st->world, 2) && world_thing(&st->world, 6)->mark == SIGN_DISC && world_thing(&st->world, 6)->fade_ticks == 5);
    for (int i = 0; i < 5; i++) CHECK(world_thing(&st->world, 6) && tick(st));
    CHECK(!world_thing(&st->world, 6) && st->plays == 1);

    // 400 at once, and each may take as long as any other callback.
    static const char MANY[] = ROOM("function imp.on_remove(me, state) local sum = 0 for i = 1, %d do sum = sum + i end state.n = state.n + 1 end",
                                    "if state.log == '' then for i = 1, 400 do qge.spawn('imp', i %% 20, i // 20, { fade_ticks = 2 }) end state.log = 'on' end");
    char text[sizeof MANY + 16];
    snprintf(text, sizeof text, MANY, 20000);
    CHECK(load_text(st, text) && start(st) && tick(st) && st->world.count == 405 && tick(st) && st->world.count == 5);
    snprintf(text, sizeof text, MANY, 2000000);                    // one of them alone is too much
    CHECK(load_text(st, text) && start(st) && tick(st) && !step(st, &IDLE) && says(st, "main.lua:2: script ran too long"));

    // Who fills the memory is named, also when it goes with somebody else, and in every way to go.
#define FILL "local t = {} for i = 1, 1e9 do t[i] = { i, i, i } end"
    static const char *const full[] = {
        ROOM("function imp.on_remove(me, state) " FILL " end", "one.fade_ticks = 1"),
        ROOM("function imp.on_remove(me, state) " FILL " end", "me.fade_ticks = 1 one:hang_on(me)"),
        ROOM("function imp.on_remove(me, state) " FILL " end", "one:remove()"),
        ROOM("function hero.on_tick(me, state) qge.things('imp')[1]:remove() end function imp.on_remove(me, state) " FILL " end", ""),
    };
    for (size_t i = 0; i < sizeof full / sizeof *full; i++) CHECK(load_text(st, full[i]) && start(st) && !step(st, &IDLE) && says(st, "imp: on_remove ran out of memory"));
    // And when it is over, however it ended, the one who asked for it is running again.
    CHECK(load_text(st, ROOM("function imp.on_remove(me, state) if me.id == 3 then error('no') end end\n"
                             "function hero.on_tick(me, state) local it = qge.things('imp') it[1]:remove() assert(not pcall(it[2].remove, it[2])) " FILL " end", "")));
    CHECK(start(st) && !step(st, &IDLE) && says(st, "hero: on_tick ran out of memory"));
#undef FILL
    stage_free(st);
}

TEST(script_room_fades_only_sooner) {
    // The line everybody writes: said again in every tick, it still ends.
    CHECK(runs(ROOM("function imp.on_tick(me, state)\n    if me.hp <= 0 then me.fade_ticks = 20 end\nend function imp.on_remove(me, state) state.log = state.log .. me.id .. '@' .. state.n .. ' ' end",
                    "state.n = state.n + 1\n"
                    "if state.n == 1 then one.hp = 0 end\n"
                    "if state.n == 10 then two.fade_ticks = 9 end if state.n == 12 then assert(two.fade_ticks == 7) two.fade_ticks = 7 two.fade_ticks = 3600 assert(two.fade_ticks == 7) two.fade_ticks = 3 assert(two.fade_ticks == 3) end\n"
                    "if state.n == 40 then assert(state.log == '3@14 2@20 ', state.log) end"), 40));
    // 0 first starts anew, in the same tick. What is said before anything was counted holds, also over what the kind says.
    CHECK(runs(ROOM("imp.fade_ticks = 3", "state.n = state.n + 1\n"
                    "if state.n == 1 then one.fade_ticks = 20 state.new = qge.spawn('imp', 0, 0, { fade_ticks = 6 }) assert(state.new.fade_ticks == 6 and two.fade_ticks == 3) end\n"
                    "if state.n == 5 then assert(two == nil or two == state.new) assert(one.fade_ticks == 16) one.fade_ticks = 0 one.fade_ticks = 20 assert(one.fade_ticks == 20) state.one = one end\n"
                    "if state.n > 5 then assert(state.new.gone == (state.n > 6) and state.one.gone == (state.n > 24), state.n) end"), 40));
}

// ---- sounds ----
static bool music_is(const Stage *st, const char *want, float want_volume, uint32_t want_fade) {
    float volume;
    uint32_t fade;
    const char *name = script_music(st->s, &volume, &fade);
    const bool ok = strcmp(name, want) == 0 && volume == want_volume && fade == want_fade;
    if (!ok) printf("  '%s' %g %u\n", name, volume, fade);
    return ok;
}

TEST(script_room_plays_and_music) {
    Stage *st = stage_new(1);
    CHECK(load_text(st, ROOM("", "qge.play('hit', { volume = 0.5, pitch = 1.5, vary = 0.25, x = one.x, y = two.y })")) && start(st) && tick(st));
    CHECK(st->plays == 1 && strcmp(st->played_name, "hit") == 0 && st->played.volume == 0.5f && st->played.pitch == 1.5f && st->played.vary == 0.25f && st->played.placed && st->played.x == 3 && st->played.z == 4);
    CHECK(load_text(st, ROOM("", "qge.play('hit')")) && start(st) && tick(st));
    CHECK(st->plays == 2 && st->played.volume == 1 && st->played.pitch == 1 && st->played.vary == 0 && !st->played.placed);
    CHECK(load_text(st, ROOM("", "qge.room().side = true qge.play('hit', { x = 2, z = 5 })")) && start(st) && tick(st));
    CHECK(st->plays == 3 && st->played.placed && st->played.x == 2 && st->played.z == -5);     // seen from the side, z is up, and the rules count down

    // Which piece plays is state: undone, saved, hashed, and gone in a new game. How it fades is not.
    static const char GAME[] = ROOM("", "state.n = state.n + 1 if state.n == 2 then qge.music('calm') elseif state.n == 4 then qge.music('fight', { fade = 90, volume = 0.25 }) elseif state.n == 6 then qge.music(nil, { fade = 7 }) error('x') end");
    static uint8_t silent[4096], calm[4096], fight[4096];
    size_t bytes[3];
    CHECK(load_text(st, GAME) && start(st) && tick(st) && music_is(st, "", 0, 30));
    bytes[0] = script_save(st->s, silent, sizeof silent);
    CHECK(tick(st) && music_is(st, "calm", 1, 30));
    bytes[1] = script_save(st->s, calm, sizeof calm);
    CHECK_EQ(bytes[1], bytes[0] + 1 + 2 + 5 + 4);                  // a silent game is saved as it always was
    CHECK(tick(st) && music_is(st, "calm", 1, 30));
    CHECK(tick(st) && music_is(st, "fight", 0.25f, 90));
    CHECK(tick(st));
    bytes[2] = script_save(st->s, fight, sizeof fight);
    const uint64_t before = all_hash(st);
    CHECK(!step(st, &IDLE) && music_is(st, "fight", 0.25f, 30) && all_hash(st) == before);       // the tick that failed never ended it
    CHECK(script_restore(st->s, calm, bytes[1]) && music_is(st, "calm", 1, 30) && all_hash(st) != before);
    CHECK(script_restore(st->s, silent, bytes[0]) && music_is(st, "", 0, 30));
    CHECK(script_restore(st->s, fight, bytes[2]) && music_is(st, "fight", 0.25f, 30) && all_hash(st) == before);
    CHECK(load_text(st, GAME) && music_is(st, "fight", 0.25f, 30) && all_hash(st) == before);    // also over a live reload
    char lines[1024];
    script_describe(st->s, lines, sizeof lines);
    CHECK(strstr(lines, "0\tmusic\t\"fight\"\n") != NULL);
    for (size_t i = 0; i < bytes[2]; i++) {                        // cut anywhere, or another byte anywhere: refused, or something that can be saved again
        uint8_t damaged[4096], again[4096];
        memcpy(damaged, fight, bytes[2]);
        CHECK(!script_restore(st->s, damaged, i));
        damaged[i] ^= 0x40;
        if (script_restore(st->s, damaged, bytes[2])) CHECK(script_save(st->s, again, sizeof again) == bytes[2] && memcmp(again, damaged, bytes[2]) == 0);
    }
    CHECK(start(st) && music_is(st, "", 0, 30));

    // A name that nobody has: said once, with the place, and again after the next reload.
    st->remark[0] = 0;
    CHECK(load_text(st, ROOM("", "qge.play('hti')\nqge.play('hti') qge.music('hti')\nqge.play('hit') qge.music('drums')")) && start(st) && tick(st) && tick(st));
    static const char SAID[] = "qge: main.lua:5: there is no sound 'hti' in assets/sounds, or it was not cooked yet\nqge: main.lua:7: there is no sound 'drums' in assets/sounds, or it was not cooked yet\n";
    CHECK(same_text(st->remark, SAID));
    CHECK(load_text(st, ROOM("", "qge.play('hti') for i = 1, 100 do qge.play('x' .. i) end")) && tick(st) && tick(st));
    CHECK(strstr(st->remark + strlen(SAID), "main.lua:5: there is no sound 'hti'") && strstr(st->remark, "'x5'"));
    stage_free(st);
}

// Large tables of a file beside a large state: the game runs, but there is no room for a second state, which a load needs. The save is
// not damaged, and whoever reads "damaged" looks for the wrong thing.
TEST(script_room_load_says_that_memory_is_full) {
    static uint8_t save[SCRIPT_SAVE_CAP];
    Stage *st = stage_new(1);
    CHECK(load_text(st, "local keep\n" ROOM("function imp.on_spawn(me) me.list = {} for i = 1, 35 do me.list[tostring(me.id * 100 + i)] = true end end",
                                             "state.n = state.n + 1 if state.n > 1 then return end for i = 1, 1000 do qge.spawn('imp', i % 30, i // 30) end\n"
                                             "state.more = {} for i = 1, 20000 do state.more['x' .. i] = true end\n"
                                             "keep = {} for i = 1, 7 do keep[i] = ('x'):rep(500000 + i) end")) && start(st) && tick(st) && tick(st));
    const size_t bytes = script_save(st->s, save, sizeof save);
    const uint64_t before = all_hash(st);
    CHECK(bytes > 500000 && !script_restore(st->s, save, bytes) && says(st, "main.lua: reading the saved game ran out of memory"));
    CHECK(all_hash(st) == before && tick(st));

    // So many tables do not fit into the list of those that were written, and that is said with the place.
#define LISTS(n) ROOM("function imp.on_spawn(me) me.list = {} for i = 1, " #n " do me.list[i] = {} end end", "state.n = state.n + 1 if state.n == 1 then for i = 1, 1000 do qge.spawn('imp', i % 30, i // 30) end end")
    CHECK(load_text(st, LISTS(35)) && start(st) && !step(st, &IDLE));
    CHECK(says(st, "imp 8") && says(st, ".list[") && says(st, "] is one table too many: the state and the own fields of all things may hold 32768 of them together"));
    CHECK(load_text(st, LISTS(30)) && start(st) && tick(st));
#undef LISTS
    stage_free(st);
}

// ---- input ----
TEST(script_room_input) {
    Stage *st = stage_new(1);
    CHECK(load_text(st, ROOM("function hero.on_tick(me, state, input) assert(input:pressed('dash') and input:down('attack') and not input:down('dash') and input:released('menu')) state.n = state.n + 1 end",
                             "assert(input:pressed('dash') and not input:pressed('attack') and input.pressed == false and input.move_x == 0.5 and input.move_y == 0.25 and input.aim_x == 3 and input.aim_y == -4 and input.x == 7 and input.gamepad == true)")));
    CHECK(start(st));
    const ScriptInput in = {.x = 7, .y = 8, .down = ACTION_ATTACK, .went_down = ACTION_DASH, .went_up = ACTION_MENU, .move_x = 0.5f, .move_z = -0.25f, .aims = true, .aim_x = 3, .aim_z = 4, .gamepad = true};
    if (!step(st, &in)) { show(st); CHECK(!"the input arrives"); }
    static const char *const bad[][2] = {
        {"input:pressed('dahs')", "input:pressed: there is no action 'dahs'. Did you mean 'dash'?"},
        {"input.wheel()", "input.wheel: write it with a colon, as in local by = input:wheel()"},
        {"input:down('jmup')", "input:down: there is no action 'jmup'. Did you mean 'jump'?"},
        {"input:released(5)", "input:released: name must be a text such as \"attack\", got a number"},
        {"input:pressed()", "input:pressed: name must be a text"},
        {"input.down('dash')", "input.down: write it with a colon"},
        {"input.pressed('dash')", "input.pressed: write it with a colon, as in input:pressed(\"attack\")"},
        {"local kept = input kept.pressed.x = 1", "attempt to index a boolean value (field 'pressed')"},
    };
    for (size_t i = 0; i < sizeof bad / sizeof *bad; i++) {
        char text[2048];
        snprintf(text, sizeof text, ROOM("", "%s"), bad[i][0]);
        CHECK(load_text(st, text) && start(st) && !step(st, &IDLE) && says(st, bad[i][1]));
    }
    CHECK(load_text(st, "local kept local g = { scene = 'arena', kinds = { hero = {}, imp = {} } } function g.on_tick(state, input) kept = input end function g.on_draw(state) kept:down('dash') end return g"));
    CHECK(start(st) && tick(st) && !script_draw(st->s) && says(st, "input:down works only while on_tick runs"));
    stage_free(st);
}

// ---- touching, leaving, rooms ----
TEST(script_room_touches) {
    CHECK(runs(ROOM(
        "imp.sensor, imp.solid = true, false\n"
        "function imp.on_touch(me, other, state) state.log = state.log .. 'T' .. me.id .. other.id end\n"
        "function imp.on_leave(me, other, state) state.log = state.log .. 'L' .. me.id .. (other.gone and 'x' or other.id) end\n"
        "function hero.on_touch(me, other, state) state.log = state.log .. 'h' .. other.id end",
        "state.n = state.n + 1\n"
        "if state.n == 1 then me.x = 3 end\n"
        "if state.n == 2 then assert(state.log == 'h2T21', state.log) me.x, me.y = 0, -4 end\n"
        "if state.n == 3 then assert(state.log == 'h2T21L21h3T31', state.log) me:remove() end\n"
        "if state.n == 4 then assert(state.log == 'h2T21L21h3T31L3x', state.log) end"), 4));

    // The first of two arrows takes the target away; the second one touches nobody.
    CHECK(runs(ROOM("imp.sensor, imp.solid = true, false function imp.on_touch(me, other, state) state.log = state.log .. me.id other:remove() end",
                    "state.n = state.n + 1 if state.n == 1 then one.x, two.y = 0.2, 0.2 end if state.n == 2 then assert(state.log == '2' and me == nil, state.log) end"), 2));
}

TEST(script_room_change) {
    static const char GAME[] = ROOM(
        "function imp.on_spawn(me, state) state.log = state.log .. 's' end function imp.on_remove(me, state) state.log = state.log .. 'r' end",
        "state.n = state.n + 1\n"
        "if state.n == 1 then state.old = me me.own = 1 qge.load_scene('empty') qge.load_scene('arena') end\n"
        "if state.n == 2 then assert(state.old.gone and me.id == 1 and me ~= state.old and me.own == nil and state.log == 'ssss', state.log) assert(tostring(state.old) == 'a thing that is gone') qge.load_scene('empty') end\n"
        "if state.n == 3 then assert(me == nil and #qge.things() == 0) end");
    Stage *st = stage_new(1);
    CHECK(load_text(st, GAME) && start(st));
    CHECK_EQ(script_room(st->s), 1);
    for (int i = 0; i < 3; i++) CHECK(tick(st));
    CHECK_EQ(script_room(st->s), 3);

    // A mistake in the new room: the tick is undone, the old room is there again.
    CHECK(load_text(st, ROOM("function imp.on_spawn(me, state) if state.n == 1 then error('no') end end", "state.n = state.n + 1 if state.n == 1 then qge.load_scene('arena') end")) && start(st));
    const uint64_t before = all_hash(st);
    CHECK(!step(st, &IDLE) && says(st, "main.lua:2: no") && all_hash(st) == before && st->world.count == 5);

    // on_start may ask for a room as well. A room in a room in a room is fine: it is one per tick.
    CHECK(load_text(st, "local g = { kinds = { hero = {}, imp = {} } } function g.on_start(state) assert(#qge.things() == 0) qge.load_scene('arena') end return g") && start(st));
    CHECK(st->world.count == 0 && tick(st) && st->world.count == 5);
    stage_free(st);
}

// ---- an error in one kind undoes everything, also what others did before it ----
TEST(script_room_errors_undo_the_tick) {
    Stage *st = stage_new(1);
    CHECK(load_text(st, ROOM("function hero.on_tick(me, state) me.x = me.x + 1 state.n = state.n + 1 me.hp = 3 qge.spawn('imp', 0, 9) end\n"
                             "function imp.on_tick(me, state) if me.id == 3 then local x = nil + 1 end me:remove() end", "qge.random(9) qge.freeze(0)")) && start(st));
    const uint64_t before = all_hash(st);
    for (int i = 0; i < 3; i++) CHECK(!step(st, &IDLE) && says(st, "main.lua:3: attempt to perform arithmetic on a nil value") && all_hash(st) == before);
    CHECK(load_text(st, ROOM("function imp.on_tick(me, state) while true do end end", "")) && !step(st, &IDLE) && says(st, "endless loop"));
    CHECK(load_text(st, ROOM("function imp.on_tick(me, state) local t = {} for i = 1, 1e9 do t[i] = { i, i, i } end end", "")) && !step(st, &IDLE) && says(st, "imp: on_tick ran out of memory"));
    CHECK(load_text(st, ROOM("", "")) && tick(st));
    stage_free(st);
}

// ---- saving ----
TEST(script_room_save) {
    static uint8_t save[SCRIPT_SAVE_CAP], again[SCRIPT_SAVE_CAP];
    static const char GAME[] = ROOM("function imp.on_tick(me, state) me.seen = (me.seen or 0) + 0.1 me:move(qge.random(3) * 0.01, 0) if qge.random(40) == 1 then me:remove() end end\n"
                                    "function hero.on_tick(me, state) if qge.random(20) == 1 then state.last = qge.spawn('imp', -3, 3, { boss = me, list = { 1.5, { deep = true } } }) end end",
                                    "qge.room().wave = (qge.room().wave or 0) + 1 if state.last and not state.last.gone then state.last.mine = state.last end if state.n == 300 then qge.load_scene('arena') end state.n = state.n + 1");
    Stage *st = stage_new(1), *other = stage_new(99);
    CHECK(load_text(st, GAME) && start(st) && load_text(other, GAME) && start(other));
    for (int i = 0; i < 600; i++) {
        CHECK(tick(st));
        if (i % 7) continue;
        const size_t bytes = script_save(st->s, save, sizeof save);
        CHECK(bytes > 0);
        other->world = st->world;                                  // the world comes first
        CHECK(script_restore(other->s, save, bytes));
        CHECK(script_save(other->s, again, sizeof again) == bytes && memcmp(save, again, bytes) == 0);
        CHECK_EQ(all_hash(other), all_hash(st));
        for (int k = 0; k < 7; k++) CHECK(tick(other));            // goes on alone, and is overtaken by the next save
    }

    // Damaged: cut anywhere, or any byte changed. Refused without a change, or it is a save that gives the same bytes back.
    CHECK(load_text(st, ROOM("", "me.a = one state.b = two state.c = 0.25 qge.room().w = 1")) && start(st) && tick(st));
    const size_t bytes = script_save(st->s, save, sizeof save);
    CHECK(script_restore(st->s, save, bytes));
    const uint64_t before = all_hash(st);
    for (size_t cut = 0; cut < bytes; cut++) CHECK(!script_restore(st->s, save, cut) && all_hash(st) == before);
    for (size_t at = 0; at < bytes; at++) {
        for (int bit = 0; bit < 8; bit++) {
            memcpy(again, save, bytes);
            again[at] ^= (uint8_t)(1 << bit);
            if (script_restore(st->s, again, bytes)) CHECK(script_save(st->s, save, sizeof save) == bytes && memcmp(save, again, bytes) == 0);
            else CHECK_EQ(all_hash(st), before);
            again[at] ^= (uint8_t)(1 << bit);
            memcpy(save, again, bytes);
            CHECK(script_restore(st->s, save, bytes));
        }
    }
    stage_free(st);
    stage_free(other);
}

TEST(script_room_full) {                                           // 1,024 things with 10 own fields each: does it fit, and what does it take?
    Stage *st = stage_new(1);
    static uint8_t save[SCRIPT_SAVE_CAP];
    CHECK(load_text(st, "local imp = {} function imp.on_tick(me) me.hp = me.hp + 1 end local g = { kinds = { imp = imp } } function g.on_start(state) for i = 1, 1024 do "
                        "qge.spawn('imp', i % 32, i // 32, { hp = i, wait = 0.5, mood = 'angry', target = qge.things('imp')[1], home_x = i * 0.25, home_z = 3, seen = false, step = 1, path = { 1, 2 }, last = 0.1 }) end end return g"));
    CHECK(start(st) && st->world.count == 1024);
    for (int i = 0; i < 20; i++) CHECK(tick(st));
    const size_t bytes = script_save(st->s, save, sizeof save);
    CHECK(bytes > 0);
    printf("  1,024 things with 10 own fields: %.1f MB of %.1f MB at most in Lua, %zu KB in the save\n", (double)script_memory_peak(st->s) / 1048576, SCRIPT_MEMORY / 1048576.0, bytes / 1024);
    CHECK(load_text(st, "local g = { kinds = { imp = {} } } function g.on_tick(state) qge.things('imp')[1].big = string.rep('x', 250000) qge.things('imp')[2].big = string.rep('x', 250000) end return g"));
    CHECK(!step(st, &IDLE) && says(st, "larger than 512 KiB"));
    stage_free(st);
}

TEST(script_look_shows_what_kinds_give) {
    Stage *st = stage_new(1);
    static char text[64 * 1024], less[64 * 1024];
    bool cut = true;
    CHECK(load_text(st, "local shared = { deep = { 1, 2 } } local odd = { [1.5] = 'no name' }\n"
                        "local imp = { hp = 3, speed = 2.5, tint = '#ff0000', radius = 1, one = shared, two = shared, odd = odd, word = 'a\\tb\\nc' }\n"
                        "imp.__index = imp imp.hurt = function() end imp.deep = { hurt = imp.hurt, back = imp, on = true }\n"
                        "local g = { kinds = { imp = imp, door = {} } } function g.new_state() return { long = string.rep('x', 300) .. 'end' } end\n"
                        "function g.on_start() qge.spawn('imp', 0, 0, { mood = string.rep('y', 200) }) end return g"));
    CHECK(script_look(st->s, less, sizeof less, &cut) > 0 && !cut && strncmp(less, "0\tkinds\t\n1\tdoor\t\n", 17) == 0);       // nobody plays it yet
    CHECK(script_describe(st->s, text, sizeof text) == 0);
    CHECK(start(st));
    const size_t bytes = script_look(st->s, text, sizeof text, &cut);
    CHECK(bytes == strlen(text) && !cut);
    CHECK(strstr(text, "xxend\"\n0\tthings\t\n1\timp 1\t\n2\tmood\t\"yyy") != NULL);
    const char *kinds = strstr(text, "0\tkinds\t\n");
    CHECK(kinds && strcmp(kinds, less) == 0);
    CHECK(kinds && strcmp(kinds, "0\tkinds\t\n1\tdoor\t\n1\timp\t\n2\tdeep\t\n3\ton\ttrue\n2\thp\t3\n2\todd\t\n2\tone\t\n3\tdeep\t\n4\t[1]\t1\n4\t[2]\t2\n2\tspeed\t2.5\n2\tword\t\"a b c\"\n") == 0);
    if (kinds && strstr(kinds, "two")) printf("%s", kinds);

    for (size_t cap = 0; cap <= bytes + 1; cap++) {                // whole lines, as many as fit
        memset(less, '#', sizeof less);
        const size_t n = script_look(st->s, less, cap, &cut);
        const bool right = n <= cap && cut == (cap <= bytes) && (cap ? n < cap && !less[n] && memcmp(less, text, n) == 0 && (!n || less[n - 1] == '\n') : n == 0) && less[cap] == '#';
        if (!right) { printf("  cap %zu of %zu\n", cap, bytes); CHECK(right); break; }
    }
    script_describe(st->s, less, sizeof less);                     // for people: texts are shortened, and kinds are not there
    CHECK(strstr(less, "xxx\"\n0\tthings") && !strstr(less, "end") && !strstr(less, "kinds"));
    stage_free(st);
}

// ---- kit/api/qge.lua ----
static char *read_whole_file(const char *path) {
    FILE *f = fopen(path, "rb");
    if (!f) { printf("cannot open %s\n", path); exit(1); }
    fseek(f, 0, SEEK_END);
    const long bytes = ftell(f);
    char *text = calloc(1, (size_t)bytes + 1);
    fseek(f, 0, SEEK_SET);
    if (fread(text, 1, (size_t)bytes, f) != (size_t)bytes) exit(1);
    fclose(f);
    return text;
}

// The part about properties is made from the tables of src/world. After a change there:
//   ./build/engine_tests --filter=script_room_api_properties --write=1
TEST(script_room_api_properties) {
    static char made[32 * 1024];
    char *text = read_whole_file("kit/api/qge.lua"), *from = strstr(text, "-- made by the program"), *to = strstr(text, "-- end of the made part");
    CHECK(from && to && from < to);
    if (!from || !to) return;
    from = strchr(from, '\n') + 1;
    const size_t bytes = script_api_properties(made, sizeof made);
    CHECK(bytes > 0 && script_api_properties(made, bytes) == 0 && script_api_properties(made, 0) == 0 && script_api_properties(made, sizeof made) == bytes);
    const bool same = bytes == (size_t)(to - from) && memcmp(from, made, bytes) == 0;
    if (!same && test_option("write", 0)) {
        FILE *f = fopen("kit/api/qge.lua", "wb");
        CHECK(f && fwrite(text, 1, (size_t)(from - text), f) == (size_t)(from - text) && fwrite(made, 1, bytes, f) == bytes && fwrite(to, 1, strlen(to), f) == strlen(to));
        if (f) fclose(f);
        printf("  kit/api/qge.lua is written\n");
    } else {
        if (!same) printf("  kit/api/qge.lua is not what src/world/props.c says. Run ./build/engine_tests --filter=script_room_api_properties --write=1\n");
        CHECK(same);
    }
    free(text);
}

// Every function is there on both sides and takes as many arguments as it says.
TEST(script_room_api_matches_contract) {
    char *text = read_whole_file("kit/api/qge.lua"), documented[64][56];
    int count = 0, most = 0, needed = 0, most_too = -1, needed_too = 0, callbacks = 0;
    Stage *st = stage_new(1);
    bool in_kind = false, draws = false;
    for (char *line = strtok(text, "\n"); line; line = strtok(NULL, "\n")) {
        char name[48], type[32];
        if (strncmp(line, "---@class ", 10) == 0) in_kind = strcmp(line + 10, "Kind") == 0;
        if (in_kind && strncmp(line, "---@field on_", 13) == 0) callbacks++;
        if (sscanf(line, "---@param %47s %31s", name, type) == 2) {
            most++;
            needed += strchr(name, '?') == NULL;
            CHECK(strcmp(type, "string") == 0 || strcmp(type, "integer") == 0 || strcmp(type, "number") == 0 || strcmp(type, "Thing") == 0 || strcmp(type, "Thing?") == 0 || strcmp(type, "table") == 0 || strcmp(type, "boolean") == 0 || type[0] == '"');
            if (type[0] == '"') CHECK(strstr(line, "\"attack\"|\"special\"|\"dash\"|\"use\"|\"first\"|\"second\"|\"menu\"") || strstr(line, "align? \"left\"|\"middle\"|\"right\""));
        }
        draws |= strncmp(line, "---", 3) == 0 && strstr(line, "Only inside on_draw");
        if (strncmp(line, "---@overload fun(", 17) == 0) {         // the other way to call it
            most_too = needed_too = 0;
            const char *at = strstr(line, "self: Thing, ") ? strstr(line, "self: Thing, ") + 13 : line + 17;
            for (; *at && at[-1] != ')'; at += strcspn(at, ",)") + 1) {
                most_too++;
                needed_too += at[strcspn(at, ":?")] == ':';
            }
        }
        const bool method = sscanf(line, "function me:%47[a-z_](", name) == 1;
        if (!method && sscanf(line, "function qge.%47[a-z_](", name) != 1) {
            if (strncmp(line, "function ", 9) == 0) most = needed = 0;         // of input: script_room_input has them
            continue;
        }
        int written = strstr(line, "()") ? 0 : 1;
        for (const char *c = line; *c; c++) written += *c == ',';
        CHECK_EQ(written, most);
        snprintf(documented[count], sizeof documented[count], "%s%s", method ? "me:" : "qge.", name);
        if (most_too > most) most = most_too;
        if (most_too >= 0 && needed_too < needed) needed = needed_too;
        for (int k = 0; k < 2; k++) {                              // one too many, one too few
            char code[2048], call[128] = "";
            const int arguments = k ? needed - 1 : most + 1;
            if (arguments < 0) continue;
            for (int i = 0; i < arguments; i++) strcat(call, i ? ", 1" : "1");
            snprintf(code, sizeof code, "local g = { scene = 'arena', kinds = { hero = {}, imp = {} } } function g.%s(state) local me = qge.find('Zoe') %s(%s) end return g", draws ? "on_draw" : "on_tick", documented[count], call);
            CHECK(load_text(st, code) && start(st));
            CHECK(!(draws ? script_draw(st->s) : step(st, &IDLE)));
            snprintf(call, sizeof call, "%s takes ", documented[count]);
            CHECK(says(st, call));
            char range[32];
            snprintf(range, sizeof range, needed == most ? "takes %d argument" : needed + 1 == most ? "takes %d or %d arguments" : "takes %d to %d arguments", needed, most);
            CHECK(says(st, range));
        }
        count++;
        most = needed = needed_too = 0;
        most_too = -1;
        draws = false;
    }
    CHECK_EQ(callbacks, 5);
    int in_c = 0;
    for (int methods = 0; methods < 2; methods++) {
        const char *name;
        for (uint32_t i = 0; (name = methods ? script_method_name(i) : script_api_name(i)) != NULL; i++, in_c++) {
            char full[48];
            bool found = false;
            snprintf(full, sizeof full, "%s%s", methods ? "me:" : "qge.", name);
            for (int k = 0; k < count; k++) found |= strcmp(documented[k], full) == 0;
            if (!found) printf("  %s is not in kit/api/qge.lua\n", full);
            CHECK(found);
        }
    }
    CHECK_EQ(in_c, count);

    // The fields of an input in a room.
    CHECK(load_text(st, ROOM("", "local s = '' for k in pairs(input) do s = s .. k .. ' ' end assert(s == 'aim_x aim_y gamepad move_x move_y pressed x y ' and input.gamepad == false, s)")) && start(st) && tick(st));
    free(text);
    stage_free(st);
}

TEST(script_room_angles_go_round) {
    Stage *st = stage_new(1);
    static const char LUA[] =
        "local x, y = one.x, one.y for _, n in ipairs { 1000001, 1000080, -1000080, 9007199254740991, -123456789012345, 1000000.25, 1e15 + 0.125, -1e300, 1.7e308 } do "
        "local r = math.fmod(n, 360) local dx, dy = qge.direction(n) local rx, ry = qge.direction(r) "
        "assert(dx == rx and dy == ry and qge.sin(n) == qge.sin(r) and qge.cos(n) == qge.cos(r) and qge.sin(n) == dx and qge.cos(n) == -dy, n) "
        "me.pitch = r local as_float = me.pitch me.turn, me.pitch, me.roll, qge.room().sun_turn, qge.room().camera_turn = n, n, n, n, n "
        "assert(me.turn == as_float and me.pitch == as_float and me.roll == as_float and qge.room().sun_turn == as_float and qge.room().camera_turn == as_float, n) "
        "one.x, one.y = me.x + rx * 2, me.y + ry * 2 assert(#qge.hit(me, { distance = 3, width = 40, turn = n }) == 1 and #qge.hit(me, { distance = 3, width = 40, turn = r + 180 }) == 0, n) "
        "qge.shake(1, 1, n) qge.sparks { at = me, turn = n } end one.x, one.y = x, y me.turn = 0 "
        "for n = 999000, 1001000 do assert(qge.sin(n) == qge.sin(n % 360) and qge.cos(-n) == qge.cos(-(n % 360)), n) end";
    char text[4096];
    snprintf(text, sizeof text, ROOM("", "%s"), LUA);
    const bool ok = load_text(st, text) && start(st) && tick(st);
    if (!ok) printf("  %s\n", script_error(st->s));
    CHECK(ok && st->bursts == 9 && st->burst.turn == (float)fmod(1.7e308, 360));

    // Below a million nothing is taken away, not even by whole turns: the last digits of what games recorded would be others.
    Pcg32 r;
    pcg32_seed(&r, 25, 60);
    for (int round = 0; round < 60; round++) {
        const uint32_t big = pcg32_below(&r, 2000001), small = pcg32_below(&r, 1000);
        const double n = round < 2 ? (round ? 999999 : -999999.75) : round % 2 ? ((double)big - 1e6) * 0.999 : ((double)big - 1e6) * 0.999 + (double)small / 1000;
        float x, z;
        world_direction((float)n, &x, &z);
        snprintf(text, sizeof text, ROOM("", "local n, x, z = %.17g, %.17g, %.17g assert(qge.sin(n) == x and qge.cos(n) == z and qge.sin(math.tointeger(n) or n) == x, n)"), n, (double)x, (double)z);
        const bool same = load_text(st, text) && start(st) && tick(st);
        if (!same) printf("  %s\n", script_error(st->s));
        CHECK(same);
    }
    stage_free(st);
}
