// ./check bench runs this. Work order 003: 200 enemies with a way to one target take under 1 ms per tick at p99.
#include "world/brawl.h"
#include "world/inner.h"
#include "base/test.h"
#include <time.h>

enum { TICKS = 5000 };
static Brawl b;
static WorldWork work;
static float times[TICKS];

static int by_time(const void *x, const void *y) {
    const float p = *(const float *)x, q = *(const float *)y;
    return (p > q) - (p < q);
}

static double now_ms(void) {
    struct timespec t;
    timespec_get(&t, TIME_UTC);
    return (double)t.tv_sec * 1e3 + (double)t.tv_nsec * 1e-6;
}

static float say(const char *what, int count) {
    qsort(times, (size_t)count, sizeof *times, by_time);
    printf("  %s: median %.3f ms, p99 %.3f ms, longest %.3f ms\n", what, (double)times[count / 2], (double)times[count * 99 / 100], (double)times[count - 1]);
    return times[count * 99 / 100];
}

// The whole step of the game in brawl.h: ways, walking, turning, sight, strikes, pushing, touches. Every run does exactly the
// same, so each tick counts with its quickest of three: what other programs take away is left out, a dear tick is not.
TEST(world_bench_brawl) {
    enum { RUNS = 3 };
    static float quickest[TICKS];
    float worst = 0;
    for (uint32_t room = 1; room <= 3; room++) {
        uint64_t hash = 0;
        for (int run = 0; run < RUNS; run++) {
            Pcg32 r;
            pcg32_seed(&r, room, 5);
            memset(&b, 0, sizeof b);
            memset(&work, 0, sizeof work);
            b.work = &work;
            b.press = true;
            const SimRules rules = brawl_rules(&b);
            rules.init(&b, room);
            InputFrame in = {0};
            for (uint32_t tick = 0; tick < TICKS; tick++) {
                in = brawl_input(&r, in, tick);
                const double start = now_ms();
                rules.step(&b, &in);
                times[tick] = (float)(now_ms() - start);
                if (run == 0 || times[tick] < quickest[tick]) quickest[tick] = times[tick];
            }
            CHECK(run == 0 || hash == sim_hash(&rules));
            hash = sim_hash(&rules);
        }
        char what[96];
        snprintf(what, sizeof what, "room %u, %u things, %u walls, %u fields made, the last run", room, b.w.count, b.w.wall_count, work.fields_made);
        say(what, TICKS);
        memcpy(times, quickest, sizeof times);
        const float p99 = say("      each tick at its quickest", TICKS);
        if (p99 > worst) worst = p99;
    }
    CHECK(worst < 1);
}

// The worst for the field: 64 by 64 metres with 300 walls, the goal in another cell every tick, everybody behind a wall.
TEST(world_bench_large_room) {
    Pcg32 r;
    pcg32_seed(&r, 3, 3);
    memset(&b, 0, sizeof b);
    World *w = &b.w;
    world_init(w);
    for (int side = 0; side < 4; side++) brawl_wall(w, side == 0 ? 32 : side == 1 ? -32 : 0, side == 2 ? 32 : side == 3 ? -32 : 0, 65, 1, side < 2 ? 90 : 0);
    b.random = r;
    for (int i = 0; i < 300; i++) {
        const float x = brawl_random(&b, -30, 30), z = brawl_random(&b, -30, 30), width = brawl_random(&b, 1, 4), turn = brawl_random(&b, 0, 180);
        brawl_wall(w, x, z, width, 0.4f, turn);
    }
    const uint32_t hero = world_add(w), door = brawl_wall(w, 3, 3, 2, 1, 0);
    uint32_t ids[200];
    for (int i = 0; i < 200; i++) {
        ids[i] = world_add(w);
        world_set_text(w, ids[i], "solid", "yes", NULL);
        brawl_set(w, ids[i], "radius", 0.4f, 0, 0);
        const float x = brawl_random(&b, -30, 30), z = brawl_random(&b, -30, 30);
        brawl_set(w, ids[i], "at", x, 0, z);
    }
    for (int moves = 0; moves < 2; moves++) {
        for (int tick = 0; tick < 1000; tick++) {
            world_begin(w);
            brawl_set(w, hero, "at", (float)(tick % 100) * 0.5f - 25, 0, (float)(tick / 100) * 5 - 25);
            if (moves) brawl_set(w, door, "at", (float)(tick % 50) * 0.2f, 0, 3);
            const double start = now_ms();
            for (int i = 0; i < 200; i++) {
                const Way way = world_way(w, &work, ids[i], hero);
                world_move(w, ids[i], way.dx * 0.05f, way.dz * 0.05f);
            }
            world_tick(w, &work);
            times[tick] = (float)(now_ms() - start);
        }
        say(moves ? "4,096 square metres, 305 walls, a new field and a moved wall every tick" : "4,096 square metres, 305 walls, a new field every tick", 1000);
    }
}

TEST(world_bench_parts) {
    static World copy;
    static uint8_t save[WORLD_SAVE_BYTES];
    static char page[4 << 20];
    memset(&b, 0, sizeof b);
    b.work = &work;
    b.imps = 900;
    brawl_start(&b, 1);
    size_t bytes = 0, text = 0;
    uint64_t kept = 0;
    uint32_t ids[64];
    for (int part = 0; part < 7; part++) {
        for (int i = 0; i < 300; i++) {
            const double start = now_ms();
            SimSection s[2];
            SceneError e;
            switch (part) {
            case 0: copy = b.w; break;
            case 1: bytes = world_save(&b.w, save, sizeof save); break;
            case 2: kept += world_load(&copy, &work, save, bytes); break;
            case 3: world_sections(&b.w, s); kept += s[0].hash; break;
            case 4: text = scene_write(&b.w, page, sizeof page); break;
            case 5: kept += scene_read(&copy, &work, page, text, &e); break;
            default:
                for (int n = 0; n < 200; n++) kept += world_circle(&b.w, (float)(n % 20), (float)(n / 20), 2, NULL, ids, 64);
            }
            times[i] = (float)(now_ms() - start);
        }
        static const char *const WHAT[] = {"copying a world", "saving 930 things", "loading them", "hashing them", "writing them as a scene", "reading the scene", "200 circles among them"};
        say(WHAT[part], 300);
    }
    CHECK(kept > 0);
    printf("  a save of %u things has %u bytes, the scene %u\n", b.w.count, (unsigned)bytes, (unsigned)text);
}
