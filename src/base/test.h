// The test runner. Only *_test.c files include it; tests/support/main.c defines TEST_MAIN and provides main().
//
//   TEST(base_pool_reuses_slots) {
//       CHECK(pool.count == 0);
//       CHECK_EQ(pool_add(&pool), 1);      // whole numbers; prints both sides on failure
//   }
//
// A test that must give the same result on every compiler calls test_digest; ./check full compares them.
//
// engine_tests [--filter=<part of a name>] [--tests=<name>,<name>] [--list] [--<option>=<number>]
#ifndef QGE_TEST_H
#define QGE_TEST_H
#include <stdbool.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

typedef struct TestCase {
    const char *name;
    void (*fn)(void);
    struct TestCase *next;
} TestCase;

void test_register(TestCase *test);
void test_check(bool ok, const char *file, int line, const char *text);
void test_check_eq(long long a, long long b, const char *file, int line, const char *text);

void test_digest(const char *name, unsigned long long digest);
long long test_option(const char *name, long long fallback);   // --name=5 on the command line
long long test_rounds(long long all);                          // for tests that take a second or more: all of them, or with --quick=1 the first quarter
bool test_file_of(const char *path, long long bytes);          // makes one of this size with nothing in it, and does not write 25 MB for that
bool test_asserts(void (*mistake)(void));                      // true if the function stops at an assert; it must not own anything

// Registers itself before main() runs, so a new test needs no list anywhere.
#define TEST(name)                                                                                      \
    static void name(void);                                                                             \
    static TestCase name##_case = {#name, name, NULL};                                                  \
    __attribute__((constructor)) static void name##_register(void) { test_register(&name##_case); }     \
    static void name(void)

// A failed check is reported and the test goes on.
#define CHECK(condition) test_check((condition), __FILE__, __LINE__, #condition)
#define CHECK_EQ(a, b) test_check_eq((long long)(a), (long long)(b), __FILE__, __LINE__, #a " == " #b)

#ifdef TEST_MAIN
enum { TEST_MAX_REPORTS = 10 };   // per test, so a check inside a long loop cannot flood the output
static TestCase *test_first;
static int test_failures;         // in the running test

void test_register(TestCase *test) {   // sorted by name: the order must not depend on the linker
    TestCase **at = &test_first;
    while (*at && strcmp((*at)->name, test->name) < 0) at = &(*at)->next;
    test->next = *at;
    *at = test;
}

void test_check(bool ok, const char *file, int line, const char *text) {
    if (ok) return;
    if (test_failures++ < TEST_MAX_REPORTS) printf("%s:%d: failed: %s\n", file, line, text);
}

void test_check_eq(long long a, long long b, const char *file, int line, const char *text) {
    if (a != b && test_failures < TEST_MAX_REPORTS) printf("  left %lld (0x%llx), right %lld (0x%llx)\n", a, (unsigned long long)a, b, (unsigned long long)b);
    test_check(a == b, file, line, text);
}

void test_digest(const char *name, unsigned long long digest) { printf("digest %s %016llx\n", name, digest); }

static int test_argc;
static char **test_argv;
long long test_option(const char *name, long long fallback) {
    size_t n = strlen(name);
    for (int i = 1; i < test_argc; i++)
        if (strncmp((test_argv[i] + 2), name, n) == 0 && (test_argv[i] + 2)[n] == '=') return atoll((test_argv[i] + 2) + n + 1);
    return fallback;
}
long long test_rounds(long long all) { return test_option("quick", 0) ? (all + 3) / 4 : all; }

static bool test_named(const char *name, const char *names) {   // in a list with commas; no list means all of them
    size_t n = strlen(name);
    for (const char *at = names; at; at = strchr(at, ','), at = at ? at + 1 : NULL)
        if (strncmp(at, name, n) == 0 && (at[n] == ',' || !at[n])) return true;
    return !names;
}

static double test_ms(void) {
    struct timespec t;
    timespec_get(&t, TIME_UTC);
    return (double)t.tv_sec * 1e3 + (double)t.tv_nsec * 1e-6;
}

int main(int argc, char **argv) {
    test_argc = argc;
    test_argv = argv;
    const char *filter = "", *names = NULL;
    bool list = false;
    for (int i = 1; i < argc; i++) {
        if (strncmp(argv[i], "--filter=", 9) == 0) filter = argv[i] + 9;
        else if (strncmp(argv[i], "--tests=", 8) == 0) names = argv[i] + 8;
        else if (strcmp(argv[i], "--list") == 0) list = true;
        else if (strncmp(argv[i], "--", 2) != 0 || !strchr(argv[i], '=')) { printf("unknown argument %s\n", argv[i]); return 2; }
    }
    setvbuf(stdout, NULL, _IONBF, 0);   // the name of a test that crashes must reach the log
#ifdef TEST_START
    TEST_START;
#endif
    int ran = 0, failed = 0;
    for (TestCase *t = test_first; t; t = t->next) {
        if (!strstr(t->name, filter) || !test_named(t->name, names)) continue;
        ran++;
        if (list) { printf("%s\n", t->name); continue; }
        printf("%s\n", t->name);
        test_failures = 0;
        double start = test_ms();
        const int blocks = TEST_BLOCKS;
        t->fn();
        printf("time %s %.0f\n", t->name, test_ms() - start);   // ./check spreads the tests by it
        if (TEST_BLOCKS > blocks) printf("  %d blocks of memory were not given back\n", TEST_BLOCKS - blocks), test_check(false, __FILE__, __LINE__, t->name);
        if (test_failures) { failed++; printf("%s FAILED, %d failed checks\n", t->name, test_failures); }
    }
    if (ran == 0) { printf("no test matches \"%s\"\n", filter); return 1; }   // a typo in a filter is not a pass
    if (list) return 0;
    if (failed) printf("%d of %d tests FAILED\n", failed, ran);
    else printf("%d tests passed\n", ran);
    return failed ? 1 : 0;
}
#endif
#endif
