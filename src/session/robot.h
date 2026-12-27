// Plays tests/projects/room for the tests and the bench: runs about, strikes, dashes and shoots. Every few seconds it changes between
// mouse and gamepad.
#ifndef QGE_SESSION_ROBOT_H
#define QGE_SESSION_ROBOT_H
#include "base/base.h"
#include "sim/sim.h"

typedef struct { Pcg32 r; InputFrame in; uint32_t steps_left; } Robot;
static inline Robot new_robot(uint64_t seed) {
    Robot b = {.in = {.cursor_x = 15360, .cursor_y = 8640}};
    pcg32_seed(&b.r, seed, 1);
    return b;
}
static inline InputFrame robot(Robot *b, uint32_t tick) {
    static const int8_t WAYS[9][2] = {{0, 0}, {127, 0}, {-127, 0}, {0, 127}, {0, -127}, {90, 90}, {-90, 90}, {90, -90}, {-90, -90}};
    InputFrame *in = &b->in;
    in->tick = tick;
    if (b->steps_left-- == 0) {
        b->steps_left = 5 + pcg32_below(&b->r, 40);
        const uint32_t way = pcg32_below(&b->r, 9), device = pcg32_below(&b->r, 8);
        in->move_x = WAYS[way][0];
        in->move_y = WAYS[way][1];
        if (device == 0) in->keys ^= KEY_PAD;
        const uint32_t x = pcg32_below(&b->r, 200), y = pcg32_below(&b->r, 200), far_x = pcg32_below(&b->r, 12000), far_y = pcg32_below(&b->r, 9000);
        in->aim_x = (int8_t)(in->keys & KEY_PAD ? (int)x - 100 : 0);
        in->aim_y = (int8_t)(in->keys & KEY_PAD ? (int)y - 100 : 0);
        in->cursor_x = (int16_t)(15360 - 6000 + (int)far_x);
        in->cursor_y = (int16_t)(8640 - 4500 + (int)far_y);
    }
    const bool pad = in->keys & KEY_PAD;
    const uint32_t attack = pcg32_below(&b->r, 12), special = pcg32_below(&b->r, 60), dash = pcg32_below(&b->r, 50), other = pcg32_below(&b->r, 90);
    if (attack == 0 && pad) in->keys ^= KEY_ATTACK;
    if (attack == 0 && !pad) in->buttons ^= BUTTON_LEFT;
    if (special == 0) in->buttons ^= BUTTON_RIGHT;
    if (dash == 0) in->keys ^= KEY_LENS;
    if (other == 0) in->keys ^= KEY_USE;
    return *in;
}
#endif
