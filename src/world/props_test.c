// The property tables: complete, consistent, and every value the same after a trip through text.
#include "world/inner.h"
#include "base/test.h"
#include <math.h>

static World w, before;
static char why[WORLD_WHY];

static void check_table(const PropTable *table, size_t owner_bytes) {
    static uint8_t used[4096];
    memset(used, 0, sizeof used);
    for (uint32_t i = 0; i < table->count; i++) {
        const Prop *p = &table->props[i];
        static const uint16_t BYTES[] = {[PROP_NUMBER] = 4, [PROP_THREE] = 12, [PROP_WHOLE] = 4, [PROP_YES_NO] = 1, [PROP_COLOR] = 4, [PROP_CHOICE] = 1};
        CHECK(name_ok(p->name, strlen(p->name)) && prop_find(table, p->name, (uint32_t)strlen(p->name)) == (int32_t)i);
        CHECK(p->help && p->help[strlen(p->help) - 1] == '.' && p->group && p->group[0]);
        if (p->kind == PROP_TEXT || p->kind == PROP_ASSET) CHECK(p->bytes == THING_NAME || p->bytes == ASSET_NAME);
        else CHECK_EQ(p->bytes, BYTES[p->kind]);
        if (p->kind == PROP_ASSET || p->kind == PROP_CHOICE) CHECK(p->from != NULL);
        CHECK((size_t)p->at + p->bytes <= owner_bytes);
        for (uint32_t k = p->at; k < p->at + p->bytes; k++) CHECK(used[k]++ == 0);      // two properties never share a byte
        PropValue v = {.n = {p->def[0], p->def[1], p->def[2]}};
        CHECK(prop_check(p, &v, why) || strcmp(p->name, "id") == 0);
        CHECK(p->kind == PROP_COLOR || p->kind == PROP_TEXT || p->kind == PROP_ASSET || (p->low < p->high && p->step > 0));
        if (i) CHECK(strcmp(p->group, table->props[i - 1].group) == 0 || i == 0 || strcmp(p->group, table->props[0].group) != 0);   // headings come once
    }
}

TEST(world_props_tables) {
    check_table(&THING_TABLE, sizeof(Thing));
    check_table(&SCENE_TABLE, sizeof(Scene));
    printf("  a thing has %u properties in %u bytes, a room %u in %u, a world %u bytes, its work %u\n", THING_TABLE.count, (unsigned)sizeof(Thing),
           SCENE_TABLE.count, (unsigned)sizeof(Scene), (unsigned)sizeof(World), (unsigned)sizeof(WorldWork));
}

// Random values inside the limits, out of the thing, to text, back, and into the thing again.
TEST(world_props_text_and_back) {
    Pcg32 r;
    pcg32_seed(&r, 1, 1);
    world_init(&w);
    const uint32_t id = world_add(&w);
    for (int round = 0; round < 40; round++)
        for (uint32_t owner = 0; owner <= id; owner += id) {
            const PropTable *table = owner ? &THING_TABLE : &SCENE_TABLE;
            for (uint32_t i = 0; i < table->count; i++) {
                const Prop *p = &table->props[i];
                if (strcmp(p->name, "id") == 0 || strcmp(p->name, "parent") == 0) continue;
                static const char *const TEXTS[] = {"", "a", "props/brazier_big", "Zo\xC3\xAB = 7 # no", "a b"};
                PropValue v = {.text = NULL};
                for (int n = 0; n < 3; n++) {
                    const double part = pcg32_next(&r) / 4294967295.0;
                    v.n[n] = p->kind == PROP_COLOR ? pcg32_next(&r) : round == 0 ? p->low : round == 1 ? p->high : p->low + part * ((double)p->high - p->low);
                    if (p->kind == PROP_NUMBER || p->kind == PROP_THREE) v.n[n] = (float)v.n[n];
                    else v.n[n] = floor(v.n[n]);
                }
                if (p->kind == PROP_TEXT || p->kind == PROP_ASSET) v.text = TEXTS[round % 5], v.bytes = (uint32_t)strlen(v.text);
                CHECK(world_set(&w, owner, i, &v, why));
                const PropValue is = world_get(&w, owner, i);
                char text[ASSET_NAME];
                CHECK(prop_to_text(p, &is, text, sizeof text) == strlen(text));
                world_reset(&w, owner, i);
                CHECK(!world_given(&w, owner, i));
                CHECK(world_set_text(&w, owner, p->name, text, why));
                CHECK(world_given(&w, owner, i));
                const PropValue back = world_get(&w, owner, i);
                for (int n = 0; n < (v.text ? 0 : p->kind == PROP_THREE ? 3 : 1); n++) CHECK(back.n[n] == v.n[n]);
                if (v.text) CHECK(strcmp(back.text, v.text) == 0 && back.bytes == v.bytes);
            }
        }
}

TEST(world_props_refuse_and_change_nothing) {
    static const struct { const char *name, *text, *says; } BAD[] = {
        {"turn", "", "needs a number"}, {"turn", "fast", "needs a number"}, {"turn", "1 2", "nothing else"}, {"turn", "36001", "from -36000 to 36000"},
        {"turn", "1x", "needs a number"}, {"at", "1 2", "three numbers"}, {"at", "1 2 3 4", "three numbers and nothing else"}, {"at", "0 -1000.1 0", "from -1000 to 1000"},
        {"solid", "maybe", "yes or no"}, {"shape", "ball", "must be one of none|circle|box"}, {"mark", "cross", "must be empty or one of disc|ring|arc|line|spot"},
        {"fade_ticks", "-1", "whole number"}, {"fade_ticks", "3601", "from 0 to 3600"}, {"tint", "ff0000", "needs a colour"}, {"tint", "#ff00zz", "needs a colour"},
        {"columns", "1.5", "whole number"}, {"columns", "0", "from 1 to 64"}, {"columns", "-1", "whole number"}, {"id", "7", "never changes"},
        {"model", "../secret", "inside the project"}, {"model", "/etc/passwd", "inside the project"}, {"model", "c:evil", "inside the project"},
        {"model", "a\\b", "inside the project"}, {"model", "a//b", "inside the project"}, {"name", "0123456789012345678901234567890123", "too long: at most 31"},
        {"name", "a\tb", "characters"}, {"name", "a\xFF", "characters"}, {"name", "\xC0\xAF", "characters"}, {"name", "\xED\xA0\x80", "characters"},
        {"parent", "77", "not in this room"}, {"parent", "1", "circle"}, {"speed", "1", "no property called speed"},
    };
    world_init(&w);
    const uint32_t id = world_add(&w);
    CHECK_EQ(id, 1);
    before = w;
    for (size_t i = 0; i < sizeof BAD / sizeof *BAD; i++) {
        why[0] = 0;
        bool refused = !world_set_text(&w, id, BAD[i].name, BAD[i].text, why);
        CHECK(refused && strstr(why, BAD[i].says) != NULL);
        if (!refused || !strstr(why, BAD[i].says)) printf("  %s = %s: %s\n", BAD[i].name, BAD[i].text, why);
        CHECK(memcmp(&w, &before, sizeof w) == 0);
    }
    const int32_t turn = prop_find(&THING_TABLE, "turn", 4), columns = prop_find(&THING_TABLE, "columns", 7), shape = prop_find(&THING_TABLE, "shape", 5);
    CHECK(!world_set(&w, id, (uint32_t)turn, &(PropValue){.n = {NAN}}, why));
    CHECK(!world_set(&w, id, (uint32_t)turn, &(PropValue){.n = {INFINITY}}, NULL));
    CHECK(!world_set(&w, id, (uint32_t)columns, &(PropValue){.n = {2.5}}, why) && strstr(why, "whole"));
    CHECK(!world_set(&w, id, (uint32_t)shape, &(PropValue){.n = {3}}, why));
    CHECK(!world_set(&w, id + 1, (uint32_t)turn, &(PropValue){.n = {1}}, why) && strstr(why, "not in the room"));
    CHECK(!world_set(&w, id, 99, &(PropValue){.n = {1}}, why));
    CHECK(memcmp(&w, &before, sizeof w) == 0);
    CHECK(world_set(&w, id, (uint32_t)turn, &(PropValue){.n = {-0.0}}, why) && !signbit(w.things[0].turn));    // one zero, or equal files differ
    CHECK(world_set_text(&w, id, "name", "  Zoe  ", why) && strcmp(w.things[0].name, "Zoe") == 0);
}

// What a scene gave wins over the kind, whatever the order, and the kind can be read again after its script changed.
TEST(world_props_given_and_kind) {
    world_init(&w);
    const uint32_t id = world_add(&w);
    const uint32_t radius = (uint32_t)prop_find(&THING_TABLE, "radius", 6), solid = (uint32_t)prop_find(&THING_TABLE, "solid", 5);
    CHECK(world_set_text(&w, id, "radius", "0.5", why));                                   // the default, but said on purpose
    CHECK(world_set_from_kind(&w, id, radius, &(PropValue){.n = {0.4}}, why));
    CHECK(world_set_from_kind(&w, id, solid, &(PropValue){.n = {1}}, why));
    CHECK(w.things[0].radius == 0.5f && w.things[0].solid && world_given(&w, id, radius) && !world_given(&w, id, solid));
    CHECK(world_reset(&w, id, radius) && !world_given(&w, id, radius));
    CHECK(world_set_from_kind(&w, id, radius, &(PropValue){.n = {0.4}}, why));
    CHECK(w.things[0].radius == 0.4f && w.bodies[0].radius == 0.4f);
}

TEST(world_props_new_clip_blends) {
    world_init(&w);
    const uint32_t id = world_add(&w);
    CHECK(world_set_text(&w, id, "clip", "run", why) && w.figure_count == 0);               // from nothing there is nothing to blend
    CHECK(world_set_text(&w, id, "clip_time", "1.5", why));
    CHECK(world_set_text(&w, id, "clip", "run", why) && w.things[0].clip_time == 1.5f);     // the same one runs on
    CHECK(world_set_text(&w, id, "clip", "attack", why));
    const ClipPast *p = &w.figures[0].past[0];
    CHECK(w.figure_count == 1 && strcmp(p->clip, "run") == 0 && p->time == 1.5f && p->left == 0.15f && w.things[0].clip_time == 0);
}

TEST(world_own_fields) {
    world_init(&w);
    const uint32_t a = world_add(&w), b = world_add(&w);
    OwnField f;
    CHECK(world_set_own(&w, b, "hp", "30", why) && world_set_own(&w, a, "leads_to", " cellar ", why) && world_set_own(&w, b, "loot", "", why));
    CHECK(world_set_own(&w, 0, "music", "drums", why));
    CHECK(world_own(&w, a, 0, &f) && strcmp(f.name, "leads_to") == 0 && strcmp(f.value, "cellar") == 0 && !world_own(&w, a, 1, &f));
    CHECK(world_own(&w, b, 1, &f) && strcmp(f.name, "loot") == 0 && f.value[0] == 0);
    CHECK(world_own(&w, b, 0, &f) && world_set_own(&w, b, "loot", f.value, why));           // a value from the list itself
    CHECK(world_own(&w, b, 1, &f) && strcmp(f.value, "30") == 0);
    CHECK(!world_set_own(&w, b, "turn", "1", why) && strstr(why, "is a property"));
    CHECK(!world_set_own(&w, b, "a b", "1", why) && !world_set_own(&w, b, "", "1", why) && !world_set_own(&w, 9, "x", "1", why) && !world_set_own(&w, b, "x", "a\nb", why));
    CHECK(world_set_own(&w, b, "hp", NULL, why) && !world_own(&w, b, 1, &f));
    CHECK(world_remove(&w, b) && w.own_count == 2 && world_own(&w, 0, 0, &f) && strcmp(f.value, "drums") == 0);

    // Against a plain table, until the room is full.
    static char table[20][OWN_VALUE], name[OWN_NAME], value[OWN_VALUE], *const digits = "0123456789";
    static bool there[20];
    Pcg32 r;
    pcg32_seed(&r, 3, 3);
    world_init(&w);
    for (int i = 0; i < 4; i++) world_add(&w);
    for (int step = 0; step < 6000; step++) {
        const uint32_t n = pcg32_below(&r, 20), length = pcg32_below(&r, OWN_VALUE);
        snprintf(name, sizeof name, "field_%u", n / 5);
        for (uint32_t i = 0; i < length; i++) value[i] = digits[pcg32_below(&r, 10)];
        value[length] = 0;
        const bool drop = pcg32_below(&r, 4) == 0;
        CHECK(world_set_own(&w, n % 5, name, drop ? NULL : value, why));
        there[n] = !drop;
        strcpy(table[n], value);
        if (step % 50) continue;
        uint32_t count = 0;
        for (uint32_t owner = 0; owner < 5; owner++)
            for (uint32_t i = 0; world_own(&w, owner, i, &f); i++, count++) {
                const uint32_t at = (uint32_t)(f.name[6] - '0') * 5 + owner;
                CHECK(there[at] && strcmp(table[at], f.value) == 0);
            }
        uint32_t want = 0;
        for (int i = 0; i < 20; i++) want += there[i];
        CHECK_EQ(count, want);
    }
    memset(value, 'x', sizeof value - 1);
    uint32_t fits = 0;
    for (; fits < 2000; fits++) {
        snprintf(name, sizeof name, "f%u", fits);
        if (!world_set_own(&w, 1, name, value, why)) break;
    }
    CHECK(fits > 300 && fits < 500 && strstr(why, "full") && w.refused == 1 && w.own_bytes <= OWN_TEXT);
}
