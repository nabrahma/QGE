// A save that another version of QGE wrote: its properties are not those of today, and it may hold parts that nobody here knows.
#include "base/test.h"
#include "world/inner.h"
#include <stdio.h>
#include <string.h>

static uint8_t save[WORLD_SAVE_BYTES], other[WORLD_SAVE_BYTES];
static _Alignas(16) uint8_t work_memory[8 << 20];
static char why[WORLD_WHY];
static World w, back;

static WorldWork *work(void) {
    static WorldWork *k;
    if (!k) k = world_work_init(work_memory, sizeof work_memory);
    return k;
}
static uint64_t hash_of(const World *a) {
    SimSection s[2];
    world_sections(a, s);
    return s[0].hash * 31 + s[1].hash;
}
static void set(uint32_t id, const char *name, const char *value) {
    if (!world_set_text(&w, id, name, value, why)) printf("  %s: %s\n", name, why), CHECK(false);
}
static const Prop *prop(const PropTable *t, const char *name) { return &t->props[prop_find(t, name, (uint32_t)strlen(name))]; }

// Somebody walks around a wall, touches a sensor, blends two clips and has something on his joint.
static void make_room(void) {
    world_init(&w);
    for (int i = 0; i < 5; i++) world_add(&w);
    set(1, "name", "Hero"), set(1, "kind", "hero"), set(1, "solid", "yes"), set(1, "radius", "0.4"), set(1, "roll", "12"), set(1, "glow", "2.5"), set(1, "clip", "run"), set(1, "velocity", "1 0 0");
    set(2, "at", "3 0 0"), set(2, "solid", "yes"), set(2, "fixed", "yes"), set(2, "shape", "box"), set(2, "size", "0.5 6 2"), set(2, "sprite", "brick");
    set(3, "sensor", "yes"), set(3, "radius", "1"), set(3, "team", "4");
    set(4, "parent", "1"), set(4, "joint", "hand"), set(4, "lamp_range", "5");
    set(5, "at", "8 0 0"), set(5, "kind", "imp"), set(5, "tint", "#ff0000");
    set(0, "camera_follow", "Hero"), set(0, "exposure", "1.5"), set(0, "fog_end", "60");
    world_set_own(&w, 1, "hp", "30", why);
    for (int i = 0; i < 30; i++) {
        if (i == 25) set(1, "clip", "hit");
        if (!world_begin(&w)) continue;
        world_way(&w, work(), 1, 5);
        world_tick(&w, work());
    }
    CHECK(w.figure_count == 1 && w.pair_count > 0 && w.ways[0].to == 5);
}

typedef struct { Prop props[2][128]; PropTable table[2]; } Tables;
static void copy_tables(Tables *t) {
    const PropTable *const ours[2] = {&THING_TABLE, &SCENE_TABLE};
    for (int k = 0; k < 2; k++) {
        memcpy(t->props[k], ours[k]->props, ours[k]->count * sizeof(Prop));
        t->table[k] = (PropTable){t->props[k], ours[k]->count};
    }
}
static void drop(Tables *t, int k, const char *name) {
    const uint32_t at = (uint32_t)prop_find(&t->table[k], name, (uint32_t)strlen(name));
    memmove(&t->props[k][at], &t->props[k][at + 1], (--t->table[k].count - at) * sizeof(Prop));
}
static Prop *changed(Tables *t, int k, const char *name) { return &t->props[k][prop_find(&t->table[k], name, (uint32_t)strlen(name))]; }

static void given_in(Given *g, const PropTable *from, const PropTable *to) {        // the same names, by their numbers in the other table
    Given now = {0};
    for (uint32_t i = 0; i < to->count; i++) {
        const int32_t was = prop_find(from, to->props[i].name, (uint32_t)strlen(to->props[i].name));
        if (was >= 0 && given_has(*g, (uint32_t)was)) given_put(&now, i, true);
    }
    *g = now;
}
static size_t save_of_then(const Tables *t) {
    static World then;
    then = w;
    for (uint32_t i = 0; i < then.count; i++) given_in(&then.things[i].given, &THING_TABLE, &t->table[0]);
    given_in(&then.scene.given, &SCENE_TABLE, &t->table[1]);
    return world_save_with(&then, save, sizeof save, &t->table[0], &t->table[1]);
}

TEST(world_save_outlives_new_properties) {
    static Tables t;
    make_room();
    const uint64_t today = hash_of(&w);
    copy_tables(&t);
    size_t bytes = save_of_then(&t);
    CHECK(bytes == world_save(&w, other, sizeof other) && memcmp(save, other, bytes) == 0);

    // That version did not have these yet: `roll`, `velocity` and `fog_end` are new today. It had two that are gone, one of them a text. In it `glow` was a
    // whole number, a name was shorter, and the order was another one.
    drop(&t, 0, "roll"), drop(&t, 0, "velocity"), drop(&t, 1, "fog_end");
    t.props[0][t.table[0].count++] = *prop(&THING_TABLE, "team"), t.props[0][t.table[0].count - 1].name = "gang";
    t.props[0][t.table[0].count++] = *prop(&THING_TABLE, "sprite"), t.props[0][t.table[0].count - 1].name = "portrait";
    t.props[1][t.table[1].count++] = *prop(&SCENE_TABLE, "exposure"), t.props[1][t.table[1].count - 1].name = "candles";
    changed(&t, 0, "glow")->kind = PROP_COLOR;
    changed(&t, 0, "name")->bytes = 16;
    changed(&t, 1, "bloom")->kind = PROP_COLOR;
    const Prop first = t.props[0][4];
    t.props[0][4] = *prop(&THING_TABLE, "radius");
    *changed(&t, 0, "radius") = t.props[0][4];
    for (uint32_t i = 5; i < t.table[0].count; i++) if (strcmp(t.props[0][i].name, "radius") == 0) t.props[0][i] = first;
    bytes = save_of_then(&t);
    CHECK(bytes && world_load(&back, work(), save, bytes));
    const Thing *hero = world_thing(&back, 1), *was = world_thing(&w, 1);
    CHECK(back.count == 5 && back.next_id == w.next_id && back.tick == w.tick);
    CHECK(strcmp(hero->name, "Hero") == 0 && hero->radius == 0.4f && hero->solid && hero->at[0] == was->at[0] && strcmp(hero->clip, "hit") == 0);
    CHECK(hero->roll == 0 && hero->velocity[0] == 0 && hero->glow == 0);           // new, new, and of another kind: as when nobody said anything
    CHECK(!world_given(&back, 1, (uint32_t)prop_find(&THING_TABLE, "roll", 4)) && !world_given(&back, 1, (uint32_t)prop_find(&THING_TABLE, "glow", 4)) && world_given(&back, 1, (uint32_t)prop_find(&THING_TABLE, "radius", 6)));
    CHECK(strcmp(world_thing(&back, 2)->sprite, "brick") == 0 && world_thing(&back, 3)->team == 4 && world_thing(&back, 4)->parent == 1 && world_thing(&back, 5)->tint == 0xFF0000FF);
    CHECK(back.scene.exposure == 1.5f && back.scene.fog_end == 0 && strcmp(back.scene.camera_follow, "Hero") == 0);
    CHECK(back.figure_count == 1 && back.pair_count == w.pair_count && back.ways[0].to == 5 && back.own_count == w.own_count && back.camera.at[0] == w.camera.at[0]);
    // From here on it is a save of today, and what is taken back by hand makes it the room of then again.
    const size_t now = world_save(&back, other, sizeof other);
    static World third;
    CHECK(now && world_load(&third, work(), other, now) && hash_of(&third) == hash_of(&back));
    world_set_text(&back, 1, "roll", "12", why), world_set_text(&back, 1, "glow", "2.5", why), world_set_text(&back, 0, "fog_end", "60", why);
    Thing *mine = &back.things[0];
    memcpy(mine->velocity, was->velocity, sizeof mine->velocity), given_put(&mine->given, (uint32_t)prop_find(&THING_TABLE, "velocity", 8), true);
    CHECK(hash_of(&back) == today);
    for (int i = 0; i < 60; i++) if (world_begin(&third)) world_tick(&third, work());
}

// Where the head says so: name, version and bytes of the nth part, after magic, version, mark, its own length and the count.
static uint8_t *part_at(uint32_t n) { return save + 20 + 12 * n; }
static uint8_t *text_at(size_t bytes, const char *name) {
    const size_t length = strlen(name);
    for (size_t i = 0; i + length < bytes; i++) if (save[i] == length && memcmp(save + i + 1, name, length) == 0) return save + i + 1;
    return NULL;
}

TEST(world_save_passes_over_parts_it_does_not_know) {
    make_room();
    const size_t bytes = world_save(&w, save, sizeof save);
    static const char *const NAMES[] = {"thin", "figu", "room", "came", "land", "ways", "pair", "own "};
    memcpy(other, save, bytes);
    CHECK(world_load(&back, work(), save, bytes) && hash_of(&back) == hash_of(&w));
    for (uint32_t i = 0; i < 8; i++) {
        const bool needed = i == 0 || i == 2 || i == 4 || i == 7;
        CHECK(memcmp(part_at(i), NAMES[i], 4) == 0);
        for (int how = 0; how < 3; how++) {
            memcpy(save, other, bytes);
            if (how == 0) part_at(i)[4]++;                         // a version of tomorrow
            if (how == 1) part_at(i)[0] = 'X';                     // this one is missing, and one is there that nobody knows
            if (how == 2) part_at(i)[8]++;                         // longer than it is
            static World before;
            before = back;
            CHECK(!world_load(&back, work(), save, bytes) && memcmp(&back, &before, sizeof back) == 0);      // damaged: the mark says so
            world_save_seal(save, bytes);
            const bool loaded = world_load(&back, work(), save, bytes);
            CHECK(loaded == (how < 2 && !needed));
            if (!loaded) { CHECK(memcmp(&back, &before, sizeof back) == 0); continue; }
            CHECK(back.count == 5 && back.figure_count == (i == 1 ? 0u : 1u) && back.pair_count == (i == 6 ? 0 : w.pair_count) && back.ways[0].to == (i == 5 ? 0u : 5u) && back.camera.placed == (i != 3));
            for (int k = 0; k < 30; k++) if (world_begin(&back)) world_tick(&back, work());
            CHECK(world_load(&back, work(), other, bytes));
        }
    }
    memcpy(save, other, bytes);
    memcpy(part_at(5), "pair", 4);                                 // twice
    world_save_seal(save, bytes);
    CHECK(!world_load(&back, work(), save, bytes));
}

// When y was up, the low end of camera_low and camera_high was the far one for whoever wrote a room: now it is the near one. The camera of
// a save from then looks where it did.
TEST(world_save_from_when_y_was_up) {
    make_room();
    char it[WORLD_WHY];
    CHECK(world_set_text(&w, 0, "camera_low", "-3 -4 -5", it) && world_set_text(&w, 0, "camera_high", "6 7 8", it));
    CHECK(w.scene.camera_low[2] == 4 && w.scene.camera_high[2] == -7);
    const size_t bytes = world_save(&w, save, sizeof save);
    CHECK(world_load(&back, work(), save, bytes) && hash_of(&back) == hash_of(&w));
    for (int only = 0; only < 3; only++) {                         // both of them, only the low one, only the high one
        static World then;
        then = w;
        const float low = only == 2 ? -1000 : -7, high = only == 1 ? 1000 : 4;
        then.scene.camera_low[2] = low, then.scene.camera_high[2] = high;
        const size_t now = world_save(&then, save, sizeof save);
        const float far = -1000, near = 1000;
        uint8_t *at = text_at(now, "camera_low"), *to = text_at(now, "camera_high");
        CHECK(at && to);
        if (!at || !to) return;
        memcpy(at + 10 + 3 + 8, &far, 4), memcpy(to + 11 + 3 + 8, &near, 4);           // the usual values of then, behind kind and bytes
        world_save_seal(save, now);
        CHECK(world_load(&back, work(), save, now));
        CHECK(back.scene.camera_low[2] == high && back.scene.camera_high[2] == low && back.scene.camera_low[0] == -3 && back.scene.camera_high[1] == 8);
        if (only == 0) CHECK(hash_of(&back) == hash_of(&w));
        const size_t again = world_save(&back, save, sizeof save);                      // from here on it is one of today
        CHECK(again && world_load(&then, work(), save, again) && hash_of(&then) == hash_of(&back));
    }
}

// A property whose usual value is another one today: in the saved room it stays what it was. And names that somebody damaged on purpose.
TEST(world_save_knows_the_usual_values_of_then) {
    make_room();
    const size_t bytes = world_save(&w, save, sizeof save);
    memcpy(other, save, bytes);
    uint8_t *radius = text_at(bytes, "radius");
    CHECK(radius != NULL);
    if (!radius) return;
    const float then = 0.75f, bad = 1e9f;
    memcpy(radius + 6 + 3, &then, sizeof then);                    // behind its kind and its bytes
    world_save_seal(save, bytes);
    CHECK(world_load(&back, work(), save, bytes) && world_thing(&back, 1)->radius == 0.4f && world_thing(&back, 5)->radius == 0.75f && world_thing(&w, 5)->radius == 0.5f);
    memcpy(radius + 6 + 3, &bad, sizeof bad);                      // one that no radius can have: then it is passed over
    world_save_seal(save, bytes);
    CHECK(world_load(&back, work(), save, bytes) && world_thing(&back, 1)->radius == 0.5f && world_thing(&back, 3)->sensor);
    memcpy(save, other, bytes);
    memcpy(text_at(bytes, "sensor"), "radius", 6);                 // twice
    world_save_seal(save, bytes);
    CHECK(!world_load(&back, work(), save, bytes));
    // Any byte of the head: refused by the mark. With a right mark it is read or refused, and what is read can be saved.
    Pcg32 r;
    pcg32_seed(&r, 9, 1);
    uint32_t head, taken = 0;
    memcpy(&head, other + 12, sizeof head);
    for (uint32_t at = 8; at < head; at++) {
        memcpy(save, other, bytes);
        save[at] ^= (uint8_t)(1u << pcg32_below(&r, 8));
        CHECK(!world_load(&back, work(), save, bytes));
        world_save_seal(save, bytes);
        if (at < 16 || !world_load(&back, work(), save, bytes)) continue;
        taken++;
        for (int k = 0; k < 3; k++) if (world_begin(&back)) world_tick(&back, work());
        const size_t now = world_save(&back, save, sizeof save);
        CHECK(now && world_load(&back, work(), save, now));
    }
    printf("  a head of %u bytes before %zu bytes of parts, %u damaged ones taken\n", head, bytes - head, taken);
    CHECK(taken > 100);
}
