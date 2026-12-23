// A small fuzzer for gcc: `./check _fuzz` on Windows runs it in WSL. GitHub uses clang's libFuzzer, which finds more in the long run,
// but a round there takes a quarter of an hour. It calls the same LLVMFuzzerTestOneInput, and keeps every input that reaches new code.
// fuzz <seconds> <file for the last input> [folder with seeds]
#define _GNU_SOURCE
#include <dirent.h>
#include <fcntl.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/mman.h>
#include <time.h>
#include <unistd.h>

int LLVMFuzzerTestOneInput(const uint8_t *data, size_t size);
void __sanitizer_cov_trace_pc(void);

enum { INPUT_MAX = 64 * 1024, POOL_MAX = 8192, EDGES = 1 << 20 };
typedef struct { uint8_t *bytes; uint32_t size; } Input;
static Input    pool[POOL_MAX];
static uint32_t pool_count, new_edges;
static uint8_t  seen[EDGES];
static uint64_t dice = 0x9E3779B97F4A7C15;

// gcc calls this at every branch of the engine. This file is compiled without it.
void __sanitizer_cov_trace_pc(void) {
    static uintptr_t before;
    const uintptr_t here = (uintptr_t)__builtin_return_address(0);
    uint8_t *edge = &seen[(here ^ before) % EDGES];
    before = here >> 1;
    if (!*edge) *edge = 1, new_edges++;
}

static uint32_t roll(uint32_t below) {
    dice ^= dice << 13, dice ^= dice >> 7, dice ^= dice << 17;
    return (uint32_t)((dice >> 32) % below);
}

static void keep(const uint8_t *bytes, uint32_t size) {
    const uint32_t at = pool_count < POOL_MAX ? pool_count++ : roll(POOL_MAX);
    free(pool[at].bytes);
    pool[at] = (Input){malloc(size + 1), size};
    memcpy(pool[at].bytes, bytes, size);
}

static uint32_t change(uint8_t *b, uint32_t size) {
    static const uint32_t edges[] = {0, 1, 0x7F, 0x80, 0xFF, 0x7FFF, 0xFFFF, 0x7FFFFFFF, 0x80000000, 0xFFFFFFFF, 0x7FC00000, 0x7F800000};   // the last two: no number, infinite
    const uint32_t at = size ? roll(size) : 0, kind = roll(9);
    if (kind == 0 && size) b[at] ^= (uint8_t)(1u << roll(8));
    if (kind == 1 && size) b[at] = (uint8_t)roll(256);
    if (kind == 2 && size) b[at] = (uint8_t)(b[at] + roll(9) - 4);
    if (kind == 3 && size >= 4) memcpy(b + roll(size - 3), &edges[roll(12)], 4);
    if (kind == 4 && size) return roll(size);
    if (kind == 5 && size) {                               // take a piece out
        const uint32_t n = 1 + roll(size - at);
        memmove(b + at, b + at + n, size - at - n);
        return size - n;
    }
    if (kind >= 6) {                                       // put a piece in: of the same input, of another one, or one letter many times
        const Input *from = &pool[roll(pool_count)];
        const uint32_t start = from->size ? roll(from->size) : 0, most = kind == 8 ? 32 : from->size - start;
        const uint32_t n = most ? 1 + roll(most < 256 ? most : 256) : 0;
        if (size + n > INPUT_MAX) return size;
        memmove(b + at + n, b + at, size - at);
        if (kind == 8) memset(b + at, (int)roll(256), n);
        else if (n) memcpy(b + at, from->bytes + start, n);
        return size + n;
    }
    return size;
}

static double now(void) {
    struct timespec t;
    clock_gettime(CLOCK_MONOTONIC, &t);
    return (double)t.tv_sec + (double)t.tv_nsec / 1e9;
}

int main(int argc, char **argv) {
    if (argc < 3) return 2;
    // Shared with a file, so that the input is there after a crash.
    const int file = open(argv[2], O_RDWR | O_CREAT | O_TRUNC, 0644);
    if (file < 0 || ftruncate(file, INPUT_MAX + 4)) return 2;
    uint8_t *last = mmap(NULL, INPUT_MAX + 4, PROT_READ | PROT_WRITE, MAP_SHARED, file, 0);
    if (last == MAP_FAILED) return 2;
    keep(last, 0);
    DIR *seeds = argc > 3 ? opendir(argv[3]) : NULL;
    static uint8_t b[INPUT_MAX];
    for (struct dirent *e; seeds && (e = readdir(seeds));) {
        char path[4096];
        snprintf(path, sizeof path, "%s/%s", argv[3], e->d_name);
        FILE *f = e->d_name[0] == '.' ? NULL : fopen(path, "rb");
        if (!f) continue;
        keep(b, (uint32_t)fread(b, 1, sizeof b, f));
        fclose(f);
    }
    const uint32_t given = pool_count;
    const double end = now() + atof(argv[1]);
    uint64_t runs = 0;
    for (; runs < given || now() < end; runs++) {
        const Input *from = &pool[runs < given ? (uint32_t)runs : roll(pool_count)];
        uint32_t size = from->size;
        memcpy(b, from->bytes, size);
        for (uint32_t i = runs < given ? 0 : 1 + roll(6); i > 0; i--) size = change(b, size);
        memcpy(last, &size, 4);
        memcpy(last + 4, b, size);
        uint8_t *exact = malloc(size ? size : 1);          // so that one byte too far is seen
        memcpy(exact, b, size);
        const uint32_t before = new_edges;
        LLVMFuzzerTestOneInput(exact, size);
        free(exact);
        if (new_edges != before && runs >= given) keep(b, size);
    }
    printf("clean: %llu inputs, %u branches, %u kept\n", (unsigned long long)runs, new_edges, pool_count);
    return 0;
}
