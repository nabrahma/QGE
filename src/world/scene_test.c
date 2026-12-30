// Scene files: nothing gets lost, writing is stable, and every mistake is found with its line and changes nothing.
#include "world/inner.h"
#include "base/test.h"

static World w, other;
static WorldWork work;
static char page[4 << 20], again[4 << 20];

static const char SAMPLE[] =
    "qge scene 2\n\n"
    "[scene]\nsun = 0.9 0.8 0.7\ncamera_distance = 18\n\n"
    "[thing]\nid = 1\nname = Zoe\nkind = player\nat = 0 -2 0\nmodel = hero\n\n"
    "[thing]\nid = 4\nat = 0.1 3.25 0\nscale = 4 0.5 2\nmodel = box\ntint = #a0522d\nshape = box\nsolid = yes\nfixed = yes\nhp = 30\n";

static bool same_world(const World *a, const World *b) {
    SimSection x[2], y[2];
    world_sections(a, x);
    world_sections(b, y);
    return x[0].hash == y[0].hash && x[1].hash == y[1].hash && a->walls_hash == b->walls_hash;
}

TEST(world_scene_sample) {
    SceneError e;
    CHECK(scene_read(&w, &work, SAMPLE, strlen(SAMPLE), &e));
    CHECK(w.count == 2 && w.next_id == 5 && w.scene.camera_distance == 18 && w.scene.sun[2] == 0.7f && w.scene.exposure == 1);
    const Thing *zoe = world_thing(&w, 1), *box = world_thing(&w, 4);
    CHECK(zoe && strcmp(zoe->name, "Zoe") == 0 && zoe->at[2] == 2 && box && box->tint == 0xA0522DFF && box->solid && box->shape == SHAPE_BOX);
    CHECK(w.bodies[1].half_x == 2 && w.bodies[1].half_z == 0.25f && w.wall_count == 1 && w.walls[0] == 1);
    OwnField f;
    CHECK(world_own(&w, 4, 0, &f) && strcmp(f.name, "hp") == 0 && strcmp(f.value, "30") == 0);
    CHECK(scene_write(&w, page, sizeof page) == strlen(SAMPLE) && memcmp(page, SAMPLE, strlen(SAMPLE)) == 0);
    CHECK(scene_write(&w, page, strlen(SAMPLE)) == strlen(SAMPLE) && scene_write(&w, page, strlen(SAMPLE) - 1) == 0 && scene_write(&w, page, 0) == 0);
    world_init(&w);
    CHECK(scene_write(&w, page, sizeof page) == 12 && memcmp(page, "qge scene 2\n", 12) == 0);
}

// People and agents write files by hand: any order, remarks, Windows line ends, no ids, things of a newer QGE.
TEST(world_scene_by_hand) {
    static const char BODY[] =
        "\xEF\xBB\xBF# The cellar\r\n\r\n  qge scene 2  \r\n"
        "# the hero\r\n[thing]\r\nkind=player\r\n#\tstarts\tat the door\r\nat =\t1\t-1 0\r\nid\t= 9\r\nmood = brave =\tvery\t\r\n\r\n"
        "[thing]\r\nname = nobody\r\n[weather]\r\nrain = 3\r\n# soon\r\nwind = 1 2\r\n"
        "[scene]\r\nmusic = drums\r\nfog_end = 40.50\r\n[thing]\r\nid = 2\r\nparent = 9\r\n[paths]\r\n# the end\r\n";
    static const char CLEAN[] =
        "qge scene 2\n\n[scene]\nfog_end = 40.5\nmusic = drums\n\n[thing]\nid = 2\nparent = 9\n\n"
        "# The cellar\n# the hero\n[thing]\n#\tstarts\tat the door\nid = 9\nkind = player\nat = 1 -1 0\nmood = brave =\tvery\n\n"
        "[thing]\nid = 10\nname = nobody\n\n[weather]\nrain = 3\n# soon\nwind = 1 2\n\n[paths]\n# the end\n";
    SceneError e;
    CHECK(scene_read(&w, &work, BODY, sizeof BODY - 1, &e));
    if (e.line) printf("  line %u: %s\n", e.line, e.message);
    size_t bytes = scene_write(&w, page, sizeof page);
    CHECK(bytes == sizeof CLEAN - 1 && memcmp(page, CLEAN, bytes) == 0);
    if (bytes != sizeof CLEAN - 1 || memcmp(page, CLEAN, bytes) != 0) printf("%.*s", (int)bytes, page);
    CHECK(scene_read(&other, &work, page, bytes, &e) && same_world(&w, &other));
    CHECK(scene_write(&other, again, sizeof again) == bytes && memcmp(page, again, bytes) == 0);
    CHECK(w.next_id == 11 && w.child_count == 1);
    static uint8_t save[4096];                                     // tabs live in a save too, and come in through Lua
    const size_t saved = world_save(&w, save, sizeof save);
    CHECK(saved && world_load(&other, &work, save, saved) && same_world(&w, &other));
    CHECK(world_set_own(&w, 9, "mood", "\ta\tb \t", NULL));
    page[scene_write(&w, page, sizeof page - 1)] = 0;
    CHECK(strstr(page, "mood = a\tb\n") != NULL);
}

TEST(world_scene_mistakes) {
#define H "qge scene 2\n"
    static const struct { const char *text; uint32_t line; const char *says; } BAD[] = {
        {"", 1, "begins with"}, {"\n\n", 2, "begins with"}, {"qge scene 3\n", 1, "this version"}, {"qge scene 1\n", 1, "from when y was up"}, {"qge scene 2 x\n", 1, "begins with"}, {"[thing]\n", 1, "begins with"},
        {"qge scene one\n", 1, "begins with"}, {H "id = 1\n", 2, "above it"}, {H "[thing]\nat 1 2 3\n", 3, "expected a name"}, {H "[thing]\n\nturn = x\n", 4, "needs a number"},
        {H "[thing]\nid = 1\n[thing]\nid = 1\n", 5, "has this id"}, {H "[thing]\nid = 0\n", 3, "from 1"}, {H "[thing]\nid = 2147483500\n", 3, "too high"},
        {H "[thing]\nturn = 1\nturn = 1\n", 4, "already set"}, {H "[thing]\nhp = 1\nhp = 1\n", 4, "already set"}, {H "[scene]\n[scene]\n", 3, "second [scene]"},
        {H "[thing]\nid = 1\nparent = 2\n", 4, "not in this room"}, {H "[thing]\nid = 1\nparent = 1\n", 4, "circle"}, {H "[thing]\nid=1\n[thing]\nparent=1\nid=3\n[thing]\nid=2\nparent=9\n", 9, "not in"},
        {H "[thing]\nid = 1\nparent = 2\n[thing]\nid = 2\nparent = 1\n", 4, "circle"}, {H "[a b]\n", 2, "[scene] or [thing]"}, {H "[thing]\nh-p = 1\n", 3, "letters, digits"},
        {H "[thing]\nmodel = ../../x\n", 3, "inside the project"}, {H "[thing]\nname = \x01\n", 3, "characters"}, {H "[thing]\nhp = \x01\n", 3, "characters"}, {H "# \xFF\n[thing]\n", 2, "characters"},
        {H "[later]\nx y\n", 3, "expected a name"}, {H "[thing]\nsolid = 1\n", 3, "yes or no"}, {H "[thing]\n= 3\n", 3, "expected a name"},
    };
#undef H
    SceneError e;
    CHECK(scene_read(&w, &work, SAMPLE, strlen(SAMPLE), &e));
    other = w;
    for (size_t i = 0; i < sizeof BAD / sizeof *BAD; i++) {
        const bool read = scene_read(&w, &work, BAD[i].text, strlen(BAD[i].text), &e);
        CHECK(!read && e.line == BAD[i].line && strstr(e.message, BAD[i].says));
        if (read || e.line != BAD[i].line || !strstr(e.message, BAD[i].says)) printf("  case %u: line %u: %s\n", (unsigned)i, e.line, e.message);
        CHECK(memcmp(&w, &other, sizeof w) == 0);
    }
    CHECK(!scene_read(&w, &work, "x", 1, NULL));

    size_t at = (size_t)sprintf(page, "qge scene 2\n");
    for (int i = 0; i <= MAX_THINGS; i++) at += (size_t)sprintf(page + at, "[thing]\n");
    CHECK(!scene_read(&w, &work, page, at, &e) && e.line == MAX_THINGS + 2 && strstr(e.message, "at most 1024"));
    CHECK(scene_read(&w, &work, page, at - 8, &e) && w.count == MAX_THINGS && w.next_id == MAX_THINGS + 1);
    at = (size_t)sprintf(page, "qge scene 2\n[thing]\n");
    for (int i = 0; i <= MAX_OWN; i++) at += (size_t)sprintf(page + at, "f%d = 1\n", i);
    CHECK(!scene_read(&w, &work, page, at, &e) && e.line == MAX_OWN + 3 && strstr(e.message, "too many own fields"));
    at = (size_t)sprintf(page, "qge scene 2\n[thing]\nid=1\n");
    for (int i = 2; i < 20; i++) at += (size_t)sprintf(page + at, "[thing]\nid=%d\nparent=%d\n", i, i - 1);
    CHECK(!scene_read(&w, &work, page, at, &e) && strstr(e.message, "at most 16"));
}

// Random rooms through the public functions, written, read and written again.
TEST(world_scene_random_rooms) {
    Pcg32 r;
    pcg32_seed(&r, 7, 7);
    static const char *const TEXTS[] = {"", "imp", "props/chair", "Zo\xC3\xAB", "a = b # c"};
    for (int round = 0; round < 60; round++) {
        world_init(&w);
        const uint32_t things = pcg32_below(&r, round % 10 == 0 ? 400 : 30);
        for (uint32_t i = 0; i < things; i++) world_add(&w);
        for (uint32_t i = 0; i < things * 6; i++) {
            const uint32_t id = pcg32_below(&r, things + 1);
            const PropTable *table = id ? &THING_TABLE : &SCENE_TABLE;
            const uint32_t n = pcg32_below(&r, table->count);
            const Prop *p = &table->props[n];
            PropValue v = {.text = NULL};
            for (int k = 0; k < 3; k++) {
                v.n[k] = p->kind == PROP_COLOR ? pcg32_next(&r) : p->low + (double)pcg32_next(&r) / 4294967295.0 * ((double)p->high - p->low);
                if (p->kind != PROP_NUMBER && p->kind != PROP_THREE) v.n[k] = (double)(int64_t)v.n[k];
            }
            if (p->kind == PROP_TEXT || p->kind == PROP_ASSET) v.text = TEXTS[pcg32_below(&r, 5)], v.bytes = (uint32_t)strlen(v.text);
            if (strcmp(p->name, "parent") == 0) v.n[0] = pcg32_below(&r, things + 1);
            world_set(&w, id, n, &v, NULL);                        // some are refused: circles of parents, asset names
            if (i % 5 == 0) world_set_own(&w, id, i % 2 ? "hp" : "leads_to", TEXTS[pcg32_below(&r, 5)], NULL);
            if (i % 40 == 0) world_remove(&w, 1 + pcg32_below(&r, things + 1));
        }
        memset(w.figures, 0, sizeof w.figures), w.figure_count = 0;                         // a scene file knows nothing of what plays
        const size_t bytes = scene_write(&w, page, sizeof page);
        SceneError e;
        CHECK(bytes > 0 && scene_read(&other, &work, page, bytes, &e));
        if (e.line) printf("  line %u: %s\n", e.line, e.message);
        CHECK(other.count == w.count);
        other.next_id = w.next_id;                                 // the file does not know who was there and has gone
        for (uint32_t i = 0; i < w.count; i++) {                   // what a kind or a clip set by itself is not in the file
            CHECK(given_same(w.things[i].given, other.things[i].given));
            w.things[i].clip_time = other.things[i].clip_time;
        }
        CHECK(same_world(&w, &other));
        CHECK(scene_write(&other, again, sizeof again) == bytes && memcmp(page, again, bytes) == 0);
    }
}

// ---- only the lines it is about ----
static World back;
static const char *changed(const char *text) {                     // `w` was made from it and changed
    SceneError e;
    const uint32_t before = work.whole_scenes;
    const size_t n = scene_change(text, strlen(text), &w, &back, &work, page, sizeof page - 1, &e);
    if (!n) printf("  refused: line %u: %s\n", e.line, e.message);
    CHECK(work.whole_scenes == before);                            // nobody had to write the whole file
    page[n] = 0;
    return page;
}
static void from(const char *text) {
    SceneError e;
    const bool read = scene_read(&w, &work, text, strlen(text), &e);
    if (!read) printf("  line %u: %s\n", e.line, e.message);
    CHECK(read);
}
static void say(uint32_t id, const char *name, const char *value) { CHECK(world_set_text(&w, id, name, value, NULL)); }
static void is(const char *text, const char *wanted) {
    const char *got = changed(text);
    CHECK(strcmp(got, wanted) == 0);
    if (strcmp(got, wanted) != 0) printf("--- wanted\n%s--- got\n%s---\n", wanted, got);
}

TEST(world_scene_change_keeps_what_somebody_wrote) {
    static const char HALL[] = "# The hall\n\nqge scene 2\n\n[scene]\n  camera_distance=18.0\n\n# ---- people ----\n\n# the hero, 1.70 m\n[thing]\n"
        "  at = 1.0 -2 0.50\n  # she looks at the door\n  kind=player\n  hp = 030\n  turn = 90.0\n\n[thing]\nname = crate   \nmodel = box\nat = 3 0 0\n\n\n# the end\n";
    const uint32_t at = (uint32_t)prop_find(&THING_TABLE, "at", 2), turn = (uint32_t)prop_find(&THING_TABLE, "turn", 4);
    from(HALL);
    is(HALL, HALL);                                                // nothing changed, so not one byte did

    say(1, "turn", "45"), world_reset(&w, 2, at), say(1, "scale", "2 2 2"), CHECK(world_set_own(&w, 1, "hp", "31", NULL) && world_set_own(&w, 1, "speed", "3.5", NULL));
    say(0, "fog_end", "40");
    is(HALL, "# The hall\n\nqge scene 2\n\n[scene]\n  camera_distance=18.0\n  fog_end=40\n\n# ---- people ----\n\n# the hero, 1.70 m\n[thing]\n"
        "  at = 1.0 -2 0.50\n  # she looks at the door\n  kind=player\n  hp = 31\n  turn = 45\n  scale = 2 2 2\n  speed = 3.5\n\n[thing]\nname = crate   \nmodel = box\n\n\n# the end\n");

    from(HALL);                                                    // one more, and nobody writes ids here
    say(world_add(&w), "model", "cone");
    is(HALL, "# The hall\n\nqge scene 2\n\n[scene]\n  camera_distance=18.0\n\n# ---- people ----\n\n# the hero, 1.70 m\n[thing]\n"
        "  at = 1.0 -2 0.50\n  # she looks at the door\n  kind=player\n  hp = 030\n  turn = 90.0\n\n[thing]\nname = crate   \nmodel = box\nat = 3 0 0\n\n\n# the end\n\n[thing]\nmodel = cone\n");

    from(HALL);                                                    // the first one is gone: the other one is still number 2, and has to say so
    CHECK(world_remove(&w, 1));
    is(HALL, "# The hall\n\nqge scene 2\n\n[scene]\n  camera_distance=18.0\n\n# ---- people ----\n\n[thing]\nid = 2\nname = crate   \nmodel = box\nat = 3 0 0\n\n\n# the end\n");
    from(HALL);
    CHECK(world_remove(&w, 2));
    is(HALL, "# The hall\n\nqge scene 2\n\n[scene]\n  camera_distance=18.0\n\n# ---- people ----\n\n# the hero, 1.70 m\n[thing]\n"
        "  at = 1.0 -2 0.50\n  # she looks at the door\n  kind=player\n  hp = 030\n  turn = 90.0\n\n# the end\n");

    // Windows, ids in any order, nothing at the end of the last line, and no [scene] so far.
    static const char DOOR[] = "qge scene 2\r\n[thing]\r\nid = 7\r\nname =\r\n[thing]\r\nid = 3\r\nparent = 7\r\nat = 0 -1 0";
    from(DOOR);
    say(7, "name", "door"), say(0, "camera_flat", "yes"), CHECK(world_remove(&w, 3));
    say(world_add(&w), "turn", "9");
    is(DOOR, "qge scene 2\r\n\r\n[scene]\r\ncamera_flat = yes\r\n\r\n[thing]\r\nid = 7\r\nname = door\r\n\r\n[thing]\r\nid = 8\r\nturn = 9\r\n");
    from(DOOR);
    CHECK(world_remove(&w, 3));
    is(DOOR, "qge scene 2\r\n[thing]\r\nid = 7\r\nname =\r\n");
    from(DOOR);
    CHECK(world_reset(&w, 3, at) && world_set_own(&w, 3, "note", "", NULL) && world_reset(&w, 3, turn));
    is(DOOR, "qge scene 2\r\n[thing]\r\nid = 7\r\nname =\r\n[thing]\r\nid = 3\r\nparent = 7\r\nnote =\r\n");

    // Sections of a newer QGE, and a new one behind them.
    static const char LATER[] = "qge scene 2\n\n[weather]\nrain = 3\n\n[thing]\nid=1\nhp=3\n\n[paths]\nto = 1 2\n";
    from(LATER);
    say(world_add(&w), "turn", "1"), CHECK(world_set_own(&w, 1, "hp", NULL, NULL));
    is(LATER, "qge scene 2\n\n[weather]\nrain = 3\n\n[thing]\nid=1\n\n[paths]\nto = 1 2\n\n[thing]\nid = 2\nturn = 1\n");
    world_init(&w);
    CHECK(world_set_own(&w, 0, "music", "drums", NULL));
    is("qge scene 2", "qge scene 2\n\n[scene]\nmusic = drums\n");
}

// What cannot be read back is not given out. The two that the review of 007 found, and a text that never was this room.
TEST(world_scene_change_refuses) {
    SceneError e;
    size_t n = (size_t)sprintf(page, "qge scene 2\n[thing]\nid = 2147482496\n");
    CHECK(scene_read(&w, &work, page, n, &e) && world_add(&w) == 2147482497);
    memcpy(again, page, n);
    CHECK(scene_change(again, n, &w, &back, &work, page, sizeof page, &e) == 0 && strstr(e.message, "too high"));
    // 300 remarks in one thing, spread over two places, so that they can be read. Taking away the line between them must not make them one heap.
    n = (size_t)sprintf(again, "qge scene 2\n[thing]\n");
    for (int i = 0; i < 300; i++) n += (size_t)sprintf(again + n, i == 150 ? "turn = 5\n# %d\n" : "# %d\n", i);
    n += (size_t)sprintf(again + n, "at = 0 -1 0\n");
    CHECK(scene_read(&w, &work, again, n, &e) && world_reset(&w, 1, (uint32_t)prop_find(&THING_TABLE, "turn", 4)));
    CHECK(scene_change(again, n, &w, &back, &work, page, sizeof page, &e) == 0 && strstr(e.message, "too many remarks"));
    CHECK(world_set_text(&w, 1, "turn", "6", NULL) && scene_change(again, n, &w, &back, &work, page, sizeof page, &e) == n);
    CHECK(scene_change(again, n, &w, &back, &work, page, n - 1, &e) == 0 && !e.message[0]);
    from(SAMPLE);
    const uint32_t before = work.whole_scenes;
    static const char NONSENSE[] = "qge scene 2\n[thing]\nid = 1\nat 1 2 3\n";
    n = scene_change(NONSENSE, sizeof NONSENSE - 1, &w, &back, &work, page, sizeof page, &e);
    CHECK(n == strlen(SAMPLE) && memcmp(page, SAMPLE, n) == 0 && work.whole_scenes == before + 1);         // then as QGE writes a file
    // An own field that goes and comes back is the last one now. So the lines change places, and all others stay as they are.
    n = (size_t)sprintf(again, "qge scene 2\n[thing]\nid = 1\na = 1\nb = 2\n# why\nat = 0 -1 0\n");
    CHECK(scene_read(&w, &work, again, n, &e) && world_set_own(&w, 1, "a", NULL, NULL) && world_set_own(&w, 1, "a", "1", NULL));
    const uint32_t files = scene_whole_files(&work);
    n = scene_change(again, n, &w, &back, &work, page, sizeof page, &e);
    page[n] = 0;
    CHECK(n && scene_whole_files(&work) == files && strcmp(page, "qge scene 2\n[thing]\nid = 1\nb = 2\na = 1\n# why\nat = 0 -1 0\n") == 0 && scene_read(&back, &work, page, n, &e) && back.own_count == w.own_count);
    n = scene_write(&w, again, sizeof again / 2);                  // and it reads as the room is, order and all
    CHECK(n && scene_write(&back, again + sizeof again / 2, sizeof again / 2) == n && memcmp(again, again + sizeof again / 2, n) == 0);
}

// ---- against scene_write, with files as people write them ----
static size_t untidy(Pcg32 *r, const World *a, char *out) {        // `a` in another order, with other blanks and numbers, and remarks between
    static uint32_t order[MAX_THINGS];
    size_t n = 0;
    const char *end = pcg32_below(r, 3) ? "\n" : "\r\n";
    #define ADD(...) (n += (size_t)sprintf(out + n, __VA_ARGS__))
    #define SOMETHING() do { if (!pcg32_below(r, 5)) ADD("%s", end); if (!pcg32_below(r, 6)) ADD("%*s# %u%s", (int)pcg32_below(r, 4), "", pcg32_below(r, 100), end); } while (0)
    SOMETHING();
    ADD("qge scene 2%s", end);
    const bool names = pcg32_below(r, 2) != 0;                     // of the ids: all, or none if they are 1, 2, 3
    bool counted = !names;
    for (uint32_t i = 0; i < a->count; i++) order[i] = i, counted &= a->ids[i] == i + 1;
    for (uint32_t i = a->count; counted == false && i > 1; i--) {
        const uint32_t k = pcg32_below(r, i), kept = order[i - 1];
        order[i - 1] = order[k], order[k] = kept;
    }
    const uint32_t scene_at = pcg32_below(r, a->count + 1);
    for (uint32_t i = 0; i <= a->count; i++) {
        for (int block = i == scene_at ? 0 : 1; block < 2; block++) {
            if (block && i == a->count) break;
            const uint32_t id = block ? a->ids[order[i]] : 0, index = block ? order[i] : 0;
            const PropTable *table = id ? &THING_TABLE : &SCENE_TABLE;
            const char *indent = pcg32_below(r, 2) ? "" : "\t", *is = pcg32_below(r, 2) ? " = " : "=";
            if (pcg32_below(r, 4)) ADD("%s", end);
            SOMETHING();
            ADD("[%s]%s", id ? "thing" : "scene", end);
            const uint32_t first = pcg32_below(r, table->count);
            for (uint32_t k = 0; k < table->count; k++) {
                const uint32_t p = (first + k) % table->count;
                char text[ASSET_NAME];
                if (id && p == 0) { if (!counted) ADD("%sid%s%u%s", indent, is, id, end); continue; }
                if (!given_has(id ? a->things[index].given : a->scene.given, p)) continue;
                SOMETHING();
                const PropValue v = world_get(a, id, p);
                prop_to_text(&table->props[p], &v, text, sizeof text);
                ADD("%s%s%s%s%s%s", indent, table->props[p].name, is, text, table->props[p].kind == PROP_NUMBER && !strchr(text, '.') && !strchr(text, 'e') ? ".00" : pcg32_below(r, 5) ? "" : "  ", end);
            }
            OwnField f;
            for (uint32_t k = 0; world_own(a, id, k, &f); k++) ADD("%s%s%s%s%s", indent, f.name, is, f.value, end);
        }
        if (!pcg32_below(r, 12)) ADD("[later%u]%sx = 1%s", i, end, end);
    }
    SOMETHING();
    #undef ADD
    #undef SOMETHING
    return n;
}

static void any_change(Pcg32 *r, World *a) {
    static const char *const TEXTS[] = {"", "imp", "props/chair", "Zo\xC3\xAB", "a = b # c"};
    const uint32_t id = a->count ? a->ids[pcg32_below(r, a->count)] : 0, what = pcg32_below(r, 12);
    if (what == 0) { world_add(a); return; }
    if (what == 1) { world_remove(a, id); return; }
    if (what == 2) {
        const char *name = pcg32_below(r, 2) ? "hp" : "leads_to";
        world_set_own(a, id, name, TEXTS[pcg32_below(r, 5)], NULL);
        return;
    }
    if (what == 3) { world_set_own(a, id, pcg32_below(r, 2) ? "hp" : "leads_to", NULL, NULL); return; }
    const uint32_t whose = pcg32_below(r, 8) ? id : 0;
    const PropTable *table = whose ? &THING_TABLE : &SCENE_TABLE;
    const uint32_t n = pcg32_below(r, table->count);
    if (what == 4) { if (whose == 0 || n) world_reset(a, whose, n); return; }
    const Prop *p = &table->props[n];
    PropValue v = {.text = NULL};
    for (int k = 0; k < 3; k++) {
        v.n[k] = p->kind == PROP_COLOR ? pcg32_next(r) : p->low + (double)pcg32_next(r) / 4294967295.0 * ((double)p->high - p->low);
        if (p->kind != PROP_NUMBER && p->kind != PROP_THREE) v.n[k] = (double)(int64_t)v.n[k];
    }
    if (p->kind == PROP_TEXT || p->kind == PROP_ASSET) v.text = TEXTS[pcg32_below(r, 5)], v.bytes = (uint32_t)strlen(v.text);
    if (strcmp(p->name, "parent") == 0) v.n[0] = a->count ? a->ids[pcg32_below(r, a->count)] : 0;
    world_set(a, whose, n, &v, NULL);
}

static uint32_t lines_of(const char *text, size_t n) {
    uint32_t lines = n > 0 && text[n - 1] != '\n';
    for (size_t i = 0; i < n; i++) lines += text[i] == '\n';
    return lines;
}
// How many lines of `a` are not in `b`, both in their order: the shortest way there is a table of the two, and these texts are short.
static uint32_t missing(const char *a, size_t an, const char *b, size_t bn) {
    static uint16_t best[2][4096];
    const uint32_t bl = lines_of(b, bn);
    static const char *at[4096];
    static uint32_t length[4096];
    uint32_t n = 0, total = 0;
    CHECK(bl < 4095);
    for (const char *p = b, *end = b + bn; p < end; n++) {
        const char *stop = memchr(p, '\n', (size_t)(end - p));
        at[n] = p, length[n] = (uint32_t)((stop ? stop + 1 : end) - p), p += length[n];
    }
    memset(best, 0, sizeof best);
    for (const char *p = a, *end = a + an; p < end; total++) {
        const char *stop = memchr(p, '\n', (size_t)(end - p));
        const uint32_t bytes = (uint32_t)((stop ? stop + 1 : end) - p);
        uint16_t *now = best[total & 1], *last = best[~total & 1];
        for (uint32_t k = 0; k < n; k++) now[k + 1] = bytes == length[k] && memcmp(p, at[k], bytes) == 0 ? (uint16_t)(last[k] + 1) : last[k + 1] > now[k] ? last[k + 1] : now[k];
        p += bytes;
    }
    return total - best[~total & 1][n];
}

TEST(world_scene_change_against_scene_write) {
    static char file[1 << 20];
    Pcg32 r;
    pcg32_seed(&r, 7, 2);
    uint32_t whole = work.whole_scenes, rounds = 0, touched = 0;
    for (int round = 0; round < 3000; round++) {
        world_init(&w);
        for (uint32_t i = pcg32_below(&r, 12); i-- > 0;) world_add(&w);
        for (uint32_t i = pcg32_below(&r, 60); i-- > 0;) any_change(&r, &w);
        const size_t n = untidy(&r, &w, file);
        SceneError e;
        const bool read = scene_read(&w, &work, file, n, &e);
        CHECK(read);
        if (!read) { printf("  round %d, line %u: %s\n", round, e.line, e.message); continue; }
        CHECK(scene_change(file, n, &w, &back, &work, page, sizeof page, &e) == n && memcmp(page, file, n) == 0);        // nothing, so nothing
        const uint32_t changes = pcg32_below(&r, 4) ? 1 : 1 + pcg32_below(&r, 6);
        for (uint32_t i = 0; i < changes; i++) any_change(&r, &w);
        const size_t now = scene_change(file, n, &w, &back, &work, page, sizeof page, &e);
        CHECK(now > 0);
        // The slow way must read as the same room. Only remarks may stand elsewhere.
        const size_t slow = scene_write(&w, again, sizeof again);
        CHECK(slow && scene_read(&other, &work, again, slow, &e) && other.count == back.count);
        for (uint32_t i = 0; i < back.count; i++) CHECK(memcmp(&other.things[i], &back.things[i], sizeof(Thing)) == 0);
        CHECK(memcmp(&other.scene, &back.scene, sizeof(Scene)) == 0);
        if (changes > 1) continue;
        const uint32_t gone = missing(file, n, page, now), came = missing(page, now, file, n);
        touched += gone + came, rounds++;
    }
    whole = work.whole_scenes - whole;
    printf("  one change touches %.1f lines; %u of 3,000 times the whole file was written\n", (double)touched / rounds, whole);
    CHECK(whole == 0);
}
