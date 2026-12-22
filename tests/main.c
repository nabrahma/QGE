// The engine_tests program. The tests are in src/<module>/<module>_test.c.
#define TEST_MAIN
#include "base/test.h"
#include <setjmp.h>
#include <signal.h>

static jmp_buf after_abort;
static void on_abort(int signal_number) {
    (void)signal_number;
    longjmp(after_abort, 1);
}

bool test_asserts(void (*mistake)(void)) {
    void (*before)(int) = signal(SIGABRT, on_abort);
    bool caught = setjmp(after_abort) != 0;
    if (!caught) mistake();
    signal(SIGABRT, before);
    return caught;
}
