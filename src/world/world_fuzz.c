// Any bytes must be safe as a scene file and as a saved world. Damaged input is refused with a line number and changes
// nothing. A third mode damages a valid save, because random bytes almost never get past its first numbers, a fourth one does
// so and makes the mark of its head right again, as if another version of QGE had written it, and a fifth one changes a valid
// room through the public functions.
#include "world/brawl.h"
#include "world/inner.h"
#include <assert.h>

int LLVMFuzzerTestOneInput(const uint8_t *data, size_t size);

static World w, other, other_two;
static _Alignas(16) uint8_t work_memory[8 << 20];
static WorldWork *work;
static uint8_t save[WORLD_SAVE_BYTES], again[WORLD_SAVE_BYTES];
static char page[4 << 20], page_again[4 << 20];

static uint64_t hash_of(const World *a) {
    SimSection s[2];
    world_sections(a, s);
    return s[0].hash * 31 + s[1].hash;
}

// Whatever was accepted must survive some ticks, with questions in between.
static void live(World *a) {
    uint32_t ids[16];
    RayHit hit;
    for (int i = 0; i < 6; i++) {
        if (!world_begin(a)) continue;
        const uint32_t first = world_next(a, 0), second = world_next(a, first);
        const Way way = world_way(a, work, first, second);
        assert(way.dx == way.dx && way.dz == way.dz && way.distance == way.distance);
        world_move(a, first, 0.3f, -0.2f);
        world_circle(a, 0, 0, 3, NULL, ids, 16);
        world_arc(a, 1, 1, 4, 30, 100, NULL, ids, 16);
        world_ray(a, -5, 0, 5, 1, 0.2f, NULL, &hit);
        world_tick(a, work);
        for (uint32_t id = 0; (id = world_faded(a, id)) != 0;) world_remove(a, id);
        world_view(a, 0.5f);
        for (uint32_t n = 0; n < a->count; n += 7) thing_frame(&a->things[n], world_place(a, n, 0.5f).turn, 20);
    }
    // What it became can still be saved and loaded: no tick leaves the limits.
    const size_t bytes = world_save(a, save, sizeof save);
    assert(bytes && world_load(&other, work, save, bytes) && hash_of(&other) == hash_of(a));
}

static void as_scene(const uint8_t *data, size_t size) {
    const uint64_t before = hash_of(&w);
    SceneError e;
    if (!scene_read(&w, work, (const char *)data, size, &e)) {
        assert(e.line > 0 && e.message[0] && memchr(e.message, 0, sizeof e.message) && hash_of(&w) == before);
        return;
    }
    const size_t bytes = scene_write(&w, page, sizeof page);
    assert(bytes && scene_read(&other, work, page, bytes, &e) && hash_of(&other) == hash_of(&w));
    assert(scene_write(&other, page_again, sizeof page_again) == bytes && memcmp(page, page_again, bytes) == 0);
    // Whatever somebody wrote by hand stays as it is, to the byte, while nothing changed. Then one thing goes, and one gets another place.
    const uint32_t whole = work->whole_scenes;
    assert(scene_change((const char *)data, size, &w, &other, work, page, sizeof page, &e) == size && memcmp(page, data, size) == 0 && work->whole_scenes == whole);
    World *changed = &other_two;
    *changed = w;
    if (changed->count > 1) world_remove(changed, changed->ids[size % changed->count]);
    if (changed->count) world_set(changed, changed->ids[changed->count / 2], (uint32_t)prop_find(&THING_TABLE, "at", 2), &(PropValue){.n = {(double)(size % 9), -1.5, 0}}, NULL);
    const size_t now = scene_change((const char *)data, size, changed, &other, work, page, sizeof page, &e);
    assert(now ? other.count == changed->count : e.message[0] != 0);
    live(&w);
}

static void as_save(const uint8_t *data, size_t size) {
    const uint64_t before = hash_of(&w);
    if (!world_load(&w, work, data, size)) { assert(hash_of(&w) == before); return; }
    const size_t bytes = world_save(&w, again, sizeof again);
    uint32_t head;                                                 // how long the head is stands behind three other numbers
    assert(bytes > 16 && size > 16);
    memcpy(&head, again + 12, sizeof head);
    // One world, one save. A save of another version, with other names, versions or parts, becomes one of today.
    if (size >= head && memcmp(again, data, head) == 0) assert(bytes == size && memcmp(again, data, size) == 0);
    live(&w);
}

// Pairs of a place and a value. The first bytes say how to damage: change, cut, or change and cut.
static void as_damaged_save(const uint8_t *data, size_t size, bool seal) {
    static Brawl b;
    static uint8_t good[WORLD_SAVE_BYTES], bad[WORLD_SAVE_BYTES];
    static size_t bytes;
    if (!bytes) {
        b.work = work;
        b.imps = 12;
        brawl_start(&b, 3);
        for (uint32_t i = 0; i < 90; i++) brawl_step(&b, &(InputFrame){.cursor_x = 900, .cursor_y = (int16_t)(i * 300)});
        world_set_own(&b.w, b.hero, "hp", "30", NULL);
        world_set_text(&b.w, b.hero, "clip", "hit", NULL);
        world_shake_along(&b.w, 1, 30, 200);
        world_slow(&b.w, 0.3f, 20);
        bytes = world_save(&b.w, good, sizeof good);
        assert(bytes);
    }
    memcpy(bad, good, bytes);
    for (; size >= 4; size -= 4, data += 4) {
        const size_t at = (size_t)(data[0] | data[1] << 8 | (data[2] & 3) << 16) % bytes;
        bad[at] = data[3];
    }
    if (seal) world_save_seal(bad, bytes);
    as_save(bad, size == 1 ? bytes * data[0] / 255 : bytes);
}

// Properties by number, in any order, on a few things: parents, shapes, speeds, removing.
static void as_changes(const uint8_t *data, size_t size) {
    world_init(&w);
    for (int i = 0; i < 8; i++) world_add(&w);
    for (; size >= 8; size -= 8, data += 8) {
        const uint32_t id = data[0] % 12, prop = data[1];
        float n[3];
        for (int i = 0; i < 3; i++) n[i] = (float)(int16_t)(data[2 + 2 * i] | data[3 + 2 * i] << 8) * (data[1] & 128 ? 0.01f : 0.25f);
        if (prop % 128 < THING_TABLE.count) world_set(&w, id, prop % 128, &(PropValue){.n = {n[0], n[1], n[2]}}, NULL);
        else if (prop % 128 == 100) world_remove(&w, id);
        else if (prop % 128 == 101) world_add(&w);
        else if (prop % 128 == 102 && world_begin(&w)) world_tick(&w, work);
        else if (prop % 128 == 103) world_move(&w, id, n[0], n[1]);
        else if (prop % 128 == 104) world_reset(&w, id, data[2]);
        else if (prop % 128 == 105) world_way(&w, work, id, data[2] % 12);
    }
    live(&w);
}

int LLVMFuzzerTestOneInput(const uint8_t *data, size_t size) {
    if (!work) {
        work = world_work_init(work_memory, sizeof work_memory);
        assert(work);
        world_init(&w);
    }
    if (size == 0) return 0;
    switch (data[0]) {
    case 'q': as_scene(data, size); break;                         // "qge scene 2", so that a scene file is a seed as it is
    case 'S': as_save(data + 1, size - 1); break;
    case 'C': as_changes(data + 1, size - 1); break;
    case 'H': as_damaged_save(data + 1, size - 1, true); break;
    default: as_damaged_save(data + 1, size - 1, false); break;
    }
    return 0;
}
