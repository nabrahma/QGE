// Any bytes may be an input script. What is accepted stays inside the desk and in the order of time, and the hand can follow it.
#include "agent/inner.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

int LLVMFuzzerTestOneInput(const uint8_t *data, size_t size);

static void expect(bool ok, const char *what) {
    if (ok) return;
    fprintf(stderr, "broken: %s\n", what);
    abort();
}

int LLVMFuzzerTestOneInput(const uint8_t *data, size_t size) {
    char *copy = malloc(size ? size : 1), why[WHY_BYTES];  // of its own size, so that a read past the end is seen
    if (!copy) return 0;
    memcpy(copy, data, size);
    InputReader r = {.at = copy, .end = copy + size};
    InputLine l;
    Hand h;
    hand_start(&h);
    uint32_t before = 0, line = 0;
    InputFrame f = hand_frame(&h, NULL, 1);
    for (why[0] = 0; input_next(&r, &l, why); why[0] = 0) {
        expect(l.line > line, "every line is said once");
        line = l.line;
        if (l.act == ACT_NONE) {
            expect(why[0] && strlen(why) < WHY_BYTES, "a line that is wrong has a reason");
            continue;
        }
        expect(l.tick >= before && l.tick <= TICKS_MAX, "the order of time");
        expect(input_last_tick(&l) >= l.tick, "nothing is over before it starts");
        expect(l.x >= 0 && l.x < CANVAS_W && l.y >= 0 && l.y < CANVAS_H && l.to_x >= 0 && l.to_x < CANVAS_W && l.to_y >= 0 && l.to_y < CANVAS_H, "inside of the desk");
        if (l.act == ACT_EXPECT) {
            const Expect *e = &l.expect;
            expect(e->all >= copy && e->all + e->all_bytes <= copy + size && e->value >= e->all && e->value + e->value_bytes <= e->all + e->all_bytes, "an expectation is a part of the text");
        }
        if (l.act == ACT_SET) {
            const ScriptSet *v = &l.set;
            expect(l.tick == 0 && v->path >= l.words && v->path + v->path_bytes < v->value && v->value + v->value_bytes <= l.words + l.words_bytes && v->value_bytes, "a value to set is a part of its line");
        }
        for (uint32_t tick = before + 1; tick < l.tick && tick < before + 100; tick++) f = hand_frame(&h, NULL, tick);
        before = l.tick;
        if (!l.tick || !hand_do(&h, &l, l.tick, why)) continue;
        f = hand_frame(&h, NULL, l.tick);
        expect(f.cursor_x >= 0 && f.cursor_x < CANVAS_W * 16 && f.cursor_y >= 0 && f.cursor_y < CANVAS_H * 16, "the mouse stays on the desk");
    }
    free(copy);
    return 0;
}
