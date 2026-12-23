// Any bytes must be safe as a save and as a replay file. A third mode turns the bytes into a valid recording and
// then damages it, because random bytes almost never get past the hashes in a file.
#include "sim/toy_rules.h"
#include <assert.h>

int LLVMFuzzerTestOneInput(const uint8_t *data, size_t size);

static void as_save(const uint8_t *data, size_t size) {
    static Toy t;
    SimRules rules = toy_rules(&t);
    rules.init(&t, 1);
    uint64_t before = sim_hash(&rules);
    if (!rules.load(&t, data, size)) { assert(sim_hash(&rules) == before); return; }
    uint8_t again[512];
    size_t saved = rules.save(&t, again, sizeof again);
    assert(saved == size && memcmp(again, data, size) == 0);   // one state, one save
    InputFrame in = {.buttons = BUTTON_LEFT, .cursor_x = INT16_MIN, .cursor_y = INT16_MAX};
    for (int i = 0; i < 40; i++) rules.step(&t, &in);
}

static void as_replay(const uint8_t *data, size_t size) {
    static Toy t;
    SimRules rules = toy_rules(&t);
    ReplayResult r = replay_verify(data, size, &rules);
    assert(memchr(r.message, 0, sizeof r.message) && memchr(r.bad_section, 0, sizeof r.bad_section));
    assert(r.ok || r.message[0]);
}

static void as_damaged_recording(const uint8_t *data, size_t size) {
    if (size < 4) return;
    static uint8_t file[32768];
    static Toy t;
    SimRules rules = toy_rules(&t);
    uint32_t damage;
    memcpy(&damage, data, 4);
    data += 4;
    size -= 4;
    ReplayWriter w;
    replay_begin(&w, file, sizeof file);
    rules.init(&t, damage);
    replay_segment(&w, &rules, damage);
    for (; size >= sizeof(InputFrame); size -= sizeof(InputFrame), data += sizeof(InputFrame)) {
        InputFrame in;
        memcpy(&in, data, sizeof in);
        if (in.move_x == 1 && in.aim_y == 0) replay_segment(&w, &rules, in.tick);
        rules.step(&t, &in);
        replay_tick(&w, &rules, &in);
    }
    size_t bytes = replay_end(&w, &rules);
    if (bytes == 0) return;                                    // more input than fits
    assert(replay_verify(file, bytes, &rules).ok);
    file[(damage >> 8) % bytes] ^= (uint8_t)damage;
    as_replay(file, bytes);
    as_replay(file, (damage >> 8) % bytes);
}

int LLVMFuzzerTestOneInput(const uint8_t *data, size_t size) {
    if (size == 0) return 0;
    switch (data[0]) {
    case 'S': as_save(data + 1, size - 1); break;
    case 'R': as_replay(data + 1, size - 1); break;
    default: as_damaged_recording(data + 1, size - 1); break;
    }
    return 0;
}
