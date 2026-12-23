// Scene files: nothing gets lost, writing is stable, and every mistake is found with its line and changes nothing.
#include "world/inner.h"
#include "base/test.h"

static World w, other;
static WorldWork work;
static char page[4 << 20], again[4 << 20];

static const char SAMPLE[] =
    "qge scene 1\n\n"
    "[scene]\nsun = 0.9 0.8 0.7\ncamera_distance = 18\n\n"
    "[thing]\nid = 1\nname = Zoe\nkind = player\nat = 0 0 2\nmodel = hero\n\n"
    "[thing]\nid = 4\nat = 0.1 0 -3.25\nscale = 4 2 0.5\nmodel = box\ntint = #a0522d\nshape = box\nsolid = yes\nfixed = yes\nhp = 30\n";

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
    CHECK(scene_write(&w, page, sizeof page) == 12 && memcmp(page, "qge scene 1\n", 12) == 0);
}

// People and agents write files by hand: any order, remarks, Windows line ends, no ids, things of a newer QGE.
TEST(world_scene_by_hand) {
    static const char BODY[] =
        "\xEF\xBB\xBF# The cellar\r\n\r\n  qge scene 1  \r\n"
        "# the hero\r\n[thing]\r\nkind=player\r\n#\tstarts\tat the door\r\nat =\t1\t0 1\r\nid\t= 9\r\nmood = brave =\tvery\t\r\n\r\n"
        "[thing]\r\nname = nobody\r\n[weather]\r\nrain = 3\r\n# soon\r\nwind = 1 2\r\n"
        "[scene]\r\nmusic = drums\r\nfog_end = 40.50\r\n[thing]\r\nid = 2\r\nparent = 9\r\n[paths]\r\n# the end\r\n";
    static const char CLEAN[] =
        "qge scene 1\n\n[scene]\nfog_end = 40.5\nmusic = drums\n\n[thing]\nid = 2\nparent = 9\n\n"
        "# The cellar\n# the hero\n[thing]\n#\tstarts\tat the door\nid = 9\nkind = player\nat = 1 0 1\nmood = brave =\tvery\n\n"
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
#define H "qge scene 1\n"
    static const struct { const char *text; uint32_t line; const char *says; } BAD[] = {
        {"", 1, "begins with"}, {"\n\n", 2, "begins with"}, {"qge scene 2\n", 1, "this version"}, {"qge scene 1 x\n", 1, "begins with"}, {"[thing]\n", 1, "begins with"},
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

    size_t at = (size_t)sprintf(page, "qge scene 1\n");
    for (int i = 0; i <= MAX_THINGS; i++) at += (size_t)sprintf(page + at, "[thing]\n");
    CHECK(!scene_read(&w, &work, page, at, &e) && e.line == MAX_THINGS + 2 && strstr(e.message, "at most 1024"));
    CHECK(scene_read(&w, &work, page, at - 8, &e) && w.count == MAX_THINGS && w.next_id == MAX_THINGS + 1);
    at = (size_t)sprintf(page, "qge scene 1\n[thing]\n");
    for (int i = 0; i <= MAX_OWN; i++) at += (size_t)sprintf(page + at, "f%d = 1\n", i);
    CHECK(!scene_read(&w, &work, page, at, &e) && e.line == MAX_OWN + 3 && strstr(e.message, "too many own fields"));
    at = (size_t)sprintf(page, "qge scene 1\n[thing]\nid=1\n");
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
        for (uint32_t i = 0; i < w.count; i++) memset(w.things[i].clip_was, 0, sizeof w.things[i].clip_was), w.things[i].clip_left = w.things[i].clip_was_time = 0;
        const size_t bytes = scene_write(&w, page, sizeof page);
        SceneError e;
        CHECK(bytes > 0 && scene_read(&other, &work, page, bytes, &e));
        if (e.line) printf("  line %u: %s\n", e.line, e.message);
        CHECK(other.count == w.count);
        other.next_id = w.next_id;                                 // the file does not know who was there and has gone
        for (uint32_t i = 0; i < w.count; i++) {                   // what a kind or a clip set by itself is not in the file
            CHECK(w.things[i].given == other.things[i].given);
            w.things[i].clip_time = other.things[i].clip_time;
        }
        CHECK(same_world(&w, &other));
        CHECK(scene_write(&other, again, sizeof again) == bytes && memcmp(page, again, bytes) == 0);
    }
}
