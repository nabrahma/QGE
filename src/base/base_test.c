#include "base/test.h"
#include <stdint.h>

// Positions are whole numbers of 1/16 canvas unit (PRD R2). Every compiler must round them the same way.
TEST(base_integer_rounding) {
    volatile int32_t minus_one_and_a_bit = -17;
    CHECK_EQ(minus_one_and_a_bit >> 4, -2);   // a shift rounds down
    CHECK_EQ(minus_one_and_a_bit / 16, -1);   // a division rounds towards zero

    volatile uint32_t angle = 65535;          // 16-bit turns wrap
    CHECK_EQ((uint16_t)(angle + 1), 0);
    CHECK_EQ((int16_t)(uint16_t)angle, -1);
}
