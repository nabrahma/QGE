// Stops the build if the compiler breaks a promise the engine relies on.
// M1 adds arenas, pools, random numbers and hashing to this module.
#include <limits.h>

#ifdef __FAST_MATH__
#error "-ffast-math is not allowed: replays would differ between compilers (PRD R1)"
#endif

_Static_assert(CHAR_BIT == 8 && sizeof(void *) == 8, "QGE needs a 64-bit machine");
