// job_system.c - minimal fork-join job system + frame arenas, C11 + POSIX. No fibers.
// Fixed worker pool; one fixed-size Chase-Lev deque per worker; one atomic counter per batch.
// The submitting thread is worker 0 and helps until its counter reaches zero.
// Differences from the PPoPP 2013 listing, on purpose:
//   * indices are signed 64-bit, so pop() on an empty deque cannot wrap;
//   * no resize (a full deque runs the job inline), so there is no array-publication race;
//   * no standalone fences: ThreadSanitizer does not model atomic_thread_fence.
#define _GNU_SOURCE
#include <assert.h>
#include <pthread.h>
#include <sched.h>
#include <stdatomic.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/mman.h>
#include <time.h>
#if defined(__x86_64__)
#define cpu_relax() __builtin_ia32_pause()
#else
#define cpu_relax() sched_yield()
#endif
#ifdef JS_BREAK_PUBLISH            // mutation switch: the test suite must FAIL under TSan with this on
#define PUBLISH memory_order_relaxed
#else
#define PUBLISH memory_order_release
#endif
enum { MAX_WORKERS = 32, DEQUE_CAP = 4096, SPIN = 2000, CACHELINE = 64 };

// ---------- Arena: reserve address space once, bump, reset. One owner thread per arena. ----------
typedef struct { uint8_t *base; size_t pos, cap, peak; } Arena;
static Arena arena_make(size_t cap) {
    void *p = mmap(NULL, cap, PROT_READ | PROT_WRITE, MAP_PRIVATE | MAP_ANONYMOUS | MAP_NORESERVE, -1, 0);
    if (p == MAP_FAILED) { perror("mmap"); exit(1); }
    return (Arena){ .base = p, .cap = cap };
}
static void *arena_push(Arena *a, size_t size, size_t align) {
    size_t p = (a->pos + align - 1) & ~(align - 1);
    if (p > a->cap || size > a->cap - p) { fprintf(stderr, "arena full\n"); abort(); }
    a->pos = p + size;
    if (a->pos > a->peak) a->peak = a->pos;
    return a->base + p;
}
static void arena_reset(Arena *a) { a->pos = 0; }

// ---------- Jobs ----------
typedef struct { atomic_int left; } Counter;
typedef struct Job { void (*fn)(void *ctx, uint32_t begin, uint32_t end); void *ctx; Counter *counter; uint32_t begin, end; } Job; // 32 bytes, caller-owned until wait returns
typedef struct {
    _Alignas(CACHELINE) atomic_llong top;       // thieves CAS this
    _Alignas(CACHELINE) atomic_llong bottom;    // owner only writes this
    _Alignas(CACHELINE) _Atomic(Job *) buf[DEQUE_CAP];
} Deque;
static struct {
    Deque dq[MAX_WORKERS];
    Arena frame[2][MAX_WORKERS];                // [frame parity][worker]: last frame stays readable
    pthread_t thr[MAX_WORKERS];
    int n;
    uint64_t frame_no;                          // main thread only, between frames
    _Alignas(CACHELINE) atomic_uint epoch;      // bumped on every submit
    _Alignas(CACHELINE) atomic_int sleepers;
    atomic_bool quit;
    pthread_mutex_t mx; pthread_cond_t cv;
} JS;
static _Thread_local int tl_worker;             // safe only because jobs never migrate between threads

static bool dq_push(Deque *q, Job *j) {
    long long b = atomic_load_explicit(&q->bottom, memory_order_relaxed);
    long long t = atomic_load_explicit(&q->top, memory_order_acquire);
    if (b - t >= DEQUE_CAP) return false;
    atomic_store_explicit(&q->buf[b & (DEQUE_CAP - 1)], j, memory_order_relaxed);
    atomic_store_explicit(&q->bottom, b + 1, PUBLISH);
    return true;
}
static Job *dq_pop(Deque *q) {                  // owner, LIFO
    long long b = atomic_load_explicit(&q->bottom, memory_order_relaxed) - 1;
    atomic_store_explicit(&q->bottom, b, memory_order_seq_cst);
    long long t = atomic_load_explicit(&q->top, memory_order_seq_cst);
    if (t > b) { atomic_store_explicit(&q->bottom, b + 1, memory_order_release); return NULL; }
    Job *j = atomic_load_explicit(&q->buf[b & (DEQUE_CAP - 1)], memory_order_relaxed);
    if (t == b) {                               // last item: race the thieves for it
        if (!atomic_compare_exchange_strong_explicit(&q->top, &t, t + 1, memory_order_seq_cst, memory_order_relaxed)) j = NULL;
        atomic_store_explicit(&q->bottom, b + 1, memory_order_release);
    }
    return j;
}
static Job *dq_steal(Deque *q) {                // any thread, FIFO; NULL means empty or lost a race
    long long t = atomic_load_explicit(&q->top, memory_order_seq_cst);
    long long b = atomic_load_explicit(&q->bottom, memory_order_seq_cst);
    if (t >= b) return NULL;
    Job *j = atomic_load_explicit(&q->buf[t & (DEQUE_CAP - 1)], memory_order_relaxed);
    if (!atomic_compare_exchange_strong_explicit(&q->top, &t, t + 1, memory_order_seq_cst, memory_order_relaxed)) return NULL;
    return j;
}
static void run_job(Job *j) {
    Counter *c = j->counter;                    // read before fn: j may be reused once left hits 0
    j->fn(j->ctx, j->begin, j->end);
    atomic_fetch_sub_explicit(&c->left, 1, memory_order_acq_rel); // last touch of the batch
}
static bool try_run_one(void) {
    Job *j = dq_pop(&JS.dq[tl_worker]);
    for (int i = 1; !j && i < JS.n; i++) j = dq_steal(&JS.dq[(tl_worker + i) % JS.n]);
    if (!j) return false;
    run_job(j);
    return true;
}
static void js_run(Job *jobs, int n, Counter *c) {
    atomic_store_explicit(&c->left, n, memory_order_relaxed); // published by dq_push
    for (int i = 0; i < n; i++) { jobs[i].counter = c; if (!dq_push(&JS.dq[tl_worker], &jobs[i])) run_job(&jobs[i]); }
    atomic_fetch_add_explicit(&JS.epoch, 1, memory_order_seq_cst);
    if (atomic_load_explicit(&JS.sleepers, memory_order_seq_cst) > 0) {
        pthread_mutex_lock(&JS.mx); pthread_cond_broadcast(&JS.cv); pthread_mutex_unlock(&JS.mx);
    }
}
static void js_wait(Counter *c) {               // helps; may run an unrelated job, so never call it holding a lock
    for (int idle = 0; atomic_load_explicit(&c->left, memory_order_acquire) != 0;) {
        if (try_run_one()) idle = 0;
        else if (++idle < SPIN) cpu_relax();
        else sched_yield();
    }
}
static void *worker_main(void *arg) {
    tl_worker = (int)(intptr_t)arg;
    for (int idle = 0; !atomic_load_explicit(&JS.quit, memory_order_acquire);) {
        if (try_run_one()) { idle = 0; continue; }
        if (++idle < SPIN) { cpu_relax(); continue; }
        unsigned e = atomic_load_explicit(&JS.epoch, memory_order_seq_cst);
        atomic_fetch_add_explicit(&JS.sleepers, 1, memory_order_seq_cst);
        if (!try_run_one()) {                   // rescan after announcing: closes the lost-wakeup window
            pthread_mutex_lock(&JS.mx);
            while (atomic_load(&JS.epoch) == e && !atomic_load(&JS.quit)) pthread_cond_wait(&JS.cv, &JS.mx);
            pthread_mutex_unlock(&JS.mx);
        }
        atomic_fetch_sub_explicit(&JS.sleepers, 1, memory_order_seq_cst);
        idle = 0;
    }
    return NULL;
}
static void js_init(int n) {
    assert(n >= 1 && n <= MAX_WORKERS);
    memset(&JS, 0, sizeof JS);
    JS.n = n; tl_worker = 0;
    pthread_mutex_init(&JS.mx, NULL); pthread_cond_init(&JS.cv, NULL);
    for (int f = 0; f < 2; f++) for (int i = 0; i < n; i++) JS.frame[f][i] = arena_make((size_t)64 << 20);
    for (int i = 1; i < n; i++) if (pthread_create(&JS.thr[i], NULL, worker_main, (void *)(intptr_t)i)) abort();
}
static void js_shutdown(void) {
    pthread_mutex_lock(&JS.mx); atomic_store(&JS.quit, true); pthread_cond_broadcast(&JS.cv); pthread_mutex_unlock(&JS.mx);
    for (int i = 1; i < JS.n; i++) pthread_join(JS.thr[i], NULL);
    for (int f = 0; f < 2; f++) for (int i = 0; i < JS.n; i++) munmap(JS.frame[f][i].base, JS.frame[f][i].cap);
}
static Arena *frame_arena(void) { return &JS.frame[JS.frame_no & 1][tl_worker]; }
static void js_begin_frame(void) { JS.frame_no++; for (int i = 0; i < JS.n; i++) arena_reset(&JS.frame[JS.frame_no & 1][i]); }
// Chunk boundaries depend only on count and grain, never on the worker count: that is what makes output reproducible.
static void parallel_for(uint32_t count, uint32_t grain, void (*fn)(void *, uint32_t, uint32_t), void *ctx) {
    uint32_t n = (count + grain - 1) / grain;
    if (n <= 1) { if (count) fn(ctx, 0, count); return; }
    Job *jobs = arena_push(frame_arena(), n * sizeof(Job), CACHELINE);
    for (uint32_t i = 0; i < n; i++) {
        uint32_t b = i * grain, e = b + grain < count ? b + grain : count;
        jobs[i] = (Job){ .fn = fn, .ctx = ctx, .begin = b, .end = e };
    }
    Counter c; js_run(jobs, (int)n, &c); js_wait(&c);
}

// ---------- Tests ----------
#define CHECK(x) do { if (!(x)) { fprintf(stderr, "FAIL %s:%d %s\n", __FILE__, __LINE__, #x); exit(1); } } while (0)
static double now_ns(void) { struct timespec t; clock_gettime(CLOCK_MONOTONIC, &t); return t.tv_sec * 1e9 + t.tv_nsec; }
#ifdef JS_SMALL
enum { ITEMS = 60000, FRAMES = 300 };
#else
enum { ITEMS = 2000000, FRAMES = 5000 };
#endif
static Deque tq; static Job *titems; static atomic_uchar *seen; static atomic_int tdone;
static void take(Job *j) { atomic_fetch_add_explicit(&seen[j->begin], 1, memory_order_relaxed); }
static void *thief(void *u) { (void)u; while (!atomic_load(&tdone)) { Job *j = dq_steal(&tq); if (j) take(j); } return NULL; }
static void test_deque(void) {
    CHECK(dq_pop(&tq) == NULL && dq_steal(&tq) == NULL);  // published C11 version underflows here
    titems = calloc(ITEMS, sizeof *titems); seen = calloc(ITEMS, 1);
    pthread_t th[3]; for (int i = 0; i < 3; i++) pthread_create(&th[i], NULL, thief, NULL);
    for (uint32_t i = 0; i < ITEMS;) {
        for (int k = 0; k < 7 && i < ITEMS; k++, i++) { titems[i].begin = i; if (!dq_push(&tq, &titems[i])) take(&titems[i]); }
        for (int k = 0; k < 4; k++) { Job *j = dq_pop(&tq); if (j) take(j); }
    }
    for (Job *j; (j = dq_pop(&tq));) take(j);
    atomic_store(&tdone, 1); for (int i = 0; i < 3; i++) pthread_join(th[i], NULL);
    for (uint32_t i = 0; i < ITEMS; i++) CHECK(seen[i] == 1);
    free(titems); free(seen); puts("ok deque: every item taken exactly once");
}
typedef struct { uint32_t n; uint64_t r; } Fib;
static void fib_job(void *p, uint32_t b, uint32_t e) {
    (void)b; (void)e; Fib *f = p; if (f->n < 2) { f->r = f->n; return; }
    Fib k[2] = { { f->n - 1, 0 }, { f->n - 2, 0 } }; Counter c;
    Job j[2] = { { .fn = fib_job, .ctx = &k[0] }, { .fn = fib_job, .ctx = &k[1] } };
    js_run(j, 2, &c); js_wait(&c); f->r = k[0].r + k[1].r;
}
typedef struct { float *x, *v; uint32_t *hash; } Sim;
static void sim_step(void *p, uint32_t b, uint32_t e) {   // SoA update plus a per-chunk hash slot
    Sim *s = p; uint32_t h = 2166136261u;
    for (uint32_t i = b; i < e; i++) { s->x[i] += s->v[i] * (1.f / 60); s->v[i] *= .999f; uint32_t u; memcpy(&u, &s->x[i], 4); h = (h ^ u) * 16777619u; }
    s->hash[b / 256] = h;
}
static uint32_t simulate(int workers, int frames) {
    enum { N = 20000 }; js_init(workers); uint32_t h = 0;
    Sim s = { calloc(N, 4), calloc(N, 4), calloc(N / 256 + 1, 4) };
    for (int i = 0; i < N; i++) s.v[i] = (float)(i % 97) - 48;
    for (int f = 0; f < frames; f++) { js_begin_frame(); parallel_for(N, 256, sim_step, &s); for (int i = 0; i <= N / 256; i++) h = h * 31 + s.hash[i]; }
    free(s.x); free(s.v); free(s.hash); js_shutdown(); return h;
}
static void empty(void *p, uint32_t b, uint32_t e) { (void)p; (void)b; (void)e; }
static int cmpd(const void *a, const void *b) { double x = *(const double *)a, y = *(const double *)b; return (x > y) - (x < y); }
static void bench(int workers) {
    static double d[FRAMES]; js_init(workers);
    for (int f = 0; f < FRAMES; f++) { js_begin_frame(); double t = now_ns(); parallel_for(1000, 1, empty, NULL); d[f] = now_ns() - t; }
    qsort(d, FRAMES, sizeof *d, cmpd);
    printf("bench workers=%d 1000 empty jobs/frame: p50 %.1f us  p99 %.1f us  max %.1f us  (%.0f ns/job p50)\n", workers, d[FRAMES / 2] / 1e3, d[FRAMES * 99 / 100] / 1e3, d[FRAMES - 1] / 1e3, d[FRAMES / 2] / 1000);
    js_shutdown();
}
int main(void) {
    test_deque();
    for (int w = 1; w <= 4; w++) { js_init(w); Fib f = { 18, 0 }; fib_job(&f, 0, 1); CHECK(f.r == 2584); js_shutdown(); }
    puts("ok nested fork-join on 1..4 workers");
    uint32_t h = simulate(1, 200); for (int w = 2; w <= 4; w++) CHECK(simulate(w, 200) == h);
    printf("ok determinism: state hash %08x identical on 1..4 workers\n", h);
    Arena a = arena_make(1 << 20); void *p = arena_push(&a, 3, 1), *q = arena_push(&a, 64, 64);
    CHECK(((uintptr_t)q & 63) == 0 && (uint8_t *)q >= (uint8_t *)p + 3); arena_reset(&a); CHECK(arena_push(&a, 3, 1) == p); puts("ok arena");
    bench(1); bench(2);
    return 0;
}
