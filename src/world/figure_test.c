// Clips that blend, lie over each other, go in step and turn a joint: what the world counts for them, and that saves keep all of it.
#include "world/inner.h"
#include "base/test.h"
#include <math.h>

static World w, back;
static WorldWork work;
static uint8_t save[WORLD_SAVE_BYTES], again[WORLD_SAVE_BYTES];
static char why[WORLD_WHY];

static void set_to(uint32_t id, const char *name, const char *text) { CHECK(world_set_text(&w, id, name, text, why)); }
static void step(void) { if (world_begin(&w)) world_tick(&w, &work); }
static void steps(int n) { while (n-- > 0) step(); }
static uint32_t figure(void) {
    world_init(&w);
    const uint32_t id = world_add(&w);
    set_to(id, "clip", "run"), set_to(id, "clip_length", "0.5"), set_to(id, "clip_blend", "0.1");
    return id;
}
static const Figure *of(uint32_t id) {
    static const Figure NONE;
    const Figure *f = world_figure(&w, id);
    return f ? f : &NONE;
}
static bool is(const char *a, const char *b) { return strcmp(a, b) == 0; }
static bool lay(uint32_t id, const char *clip, const char *from, ClipPlay p) {      // what is not said is as in most games
    p.clip = clip, p.from = from;
    if (p.speed == 0) p.speed = 1;
    if (p.length == 0) p.length = 0.5f;
    if (p.blend == 0) p.blend = 0.1f;
    if (p.time == 0) p.time = -1;
    return world_play(&w, id, &p, why);
}
#define PLAY(clip, ...) lay(id, clip, "spine", (ClipPlay){__VA_ARGS__})

static bool hold(uint32_t id, float time) { return world_play(&w, id, &(ClipPlay){.clip = "aim", .from = "spine", .length = 0.5f, .blend = 0.1f, .time = time}, why); }

TEST(figure_remembers_every_clip_that_is_seen) {
    const uint32_t id = figure();
    steps(10);
    set_to(id, "clip", "hit"), set_to(id, "clip_loop", "no");
    steps(2);
    set_to(id, "clip", "dash"), set_to(id, "clip_loop", "yes");
    steps(1);
    set_to(id, "clip", "hit");
    const ClipPast *p = of(id)->past;
    CHECK(is(p[0].clip, "dash") && is(p[1].clip, "hit") && is(p[2].clip, "run"));
    CHECK(absf(p[2].time - 13.0f / 60) < 1e-5f && absf(p[1].time - 2.0f / 60) < 1e-5f && absf(p[0].time - 1.0f / 60) < 1e-6f);     // the run plays on, the blow does not
    CHECK(p[0].left == 0.1f && absf(p[1].left - 5.0f / 60) < 1e-5f && absf(p[2].left - 3.0f / 60) < 1e-5f);
    set_to(id, "clip", "die");                                     // one more than there is room for: the oldest goes
    CHECK(is(p[0].clip, "hit") && is(p[1].clip, "dash") && is(p[2].clip, "hit"));
    steps(5);
    CHECK(is(p[0].clip, "hit") && absf(p[0].left - 1.0f / 60) < 1e-5f);
    steps(2);
    CHECK(w.figure_count == 0);                                    // nothing blends any more, so there is no figure

    set_to(id, "clip_blend", "0"), set_to(id, "clip", "run");
    CHECK(w.figure_count == 0);
    set_to(id, "clip_blend", "0.1"), set_to(id, "clip", "hit"), set_to(id, "clip", "");
    CHECK(!of(id)->past[0].clip[0]);
    set_to(id, "clip", "run"), steps(5);
    CHECK(world_play_again(&w, id) && w.things[0].clip_time == 0 && is(of(id)->past[0].clip, "run") && absf(of(id)->past[0].time - 5.0f / 60) < 1e-5f);
    CHECK(world_remove(&w, id) && w.figure_count == 0 && !world_play_again(&w, id));
}

TEST(figure_layers_come_and_go) {
    const uint32_t id = figure();
    CHECK(PLAY("throw", 0) && of(id)->layers[0].shown == 0);
    steps(3);
    CHECK(PLAY("throw", 0) && !of(id)->layers[1].clip[0] && absf(of(id)->layers[0].shown - 0.5f) < 1e-5f);                    // the same one goes on
    steps(5);
    CHECK(of(id)->layers[0].shown == 1 && world_layer(&w, id, "spine")->state == LAYER_PLAYS && !world_layer(&w, id, "head"));

    CHECK(PLAY("block", .loop = true));                    // takes its place, and the old one stays below it until it is all there
    CHECK(of(id)->layers[0].state == LAYER_COVERED && is(world_layer(&w, id, "spine")->clip, "block"));
    steps(5);
    CHECK(is(of(id)->layers[0].clip, "throw") && of(id)->layers[0].shown == 1);
    steps(2);
    CHECK(is(of(id)->layers[0].clip, "block") && !of(id)->layers[1].clip[0]);
    steps(200);
    CHECK(of(id)->layers[0].shown == 1);
    world_stop(&w, id, "head"), steps(3);
    CHECK(of(id)->layers[0].shown == 1);
    world_stop(&w, id, "spine"), steps(3);
    CHECK(absf(of(id)->layers[0].shown - 0.5f) < 1e-5f);
    steps(4);
    CHECK(w.figure_count == 0);

    // One that does not loop is gone when it is over, and fades out before that.
    CHECK(PLAY("throw", 0));
    steps(23);
    CHECK(of(id)->layers[0].shown == 1);
    steps(4);
    CHECK(of(id)->layers[0].shown < 1 && of(id)->layers[0].shown > 0);
    steps(5);
    CHECK(w.figure_count == 0);

    // Added ones do not cover each other. With no room left, the one that shows least goes.
    CHECK(PLAY("block", .loop = true));
    steps(6);
    CHECK(world_play(&w, id, &(ClipPlay){.clip = "flinch", .from = "", .add = true, .speed = 1, .length = 1, .blend = 0.1f, .time = -1}, why));
    steps(2);
    CHECK(world_play(&w, id, &(ClipPlay){.clip = "flinch", .from = "", .add = true, .again = true, .speed = 1, .length = 1, .blend = 0.1f, .time = -1}, why));
    steps(1);
    CHECK(lay(id, "nod", "head", (ClipPlay){0}));
    CHECK(is(of(id)->layers[0].clip, "block") && is(of(id)->layers[1].clip, "flinch") && is(of(id)->layers[2].clip, "nod") && absf(of(id)->layers[1].time - 3.0f / 60) < 1e-6f);
    world_stop(&w, id, NULL), steps(8);
    CHECK(w.figure_count == 0);

    CHECK(hold(id, 0.3f) && of(id)->layers[0].time == 0.3f);     // held where the rules want it
    steps(100);
    CHECK(hold(id, 9) && of(id)->layers[0].time == 0.5f && of(id)->layers[0].shown == 1);
    CHECK(!PLAY("", 0) && !lay(id, "a", "", (ClipPlay){0}) && !PLAY("../a", 0) && !PLAY("a", .length = -1) && !PLAY("a", .speed = NAN) && !PLAY("a", .blend = 3) && !PLAY("a", .speed = 11));
}

TEST(figure_moments_are_passed_once) {
    // Whatever the speed and the length, a moment comes exactly once in every round, and in a clip that ends once at all.
    Pcg32 r;
    pcg32_seed(&r, 7, 1);
    for (int round = 0; round < 3000; round++) {
        const float length = 0.02f + (float)pcg32_below(&r, 1000) / 500, speed = (float)(1 + pcg32_below(&r, 300)) / 100, moment = length * (float)pcg32_below(&r, 1000) / 1000;
        const bool loop = round % 2;
        if (speed * TICK >= length) continue;                      // more than a round in one step
        float time = 0;
        int passed = 0, rounds = 0;
        for (int i = 0; i < 400; i++) {
            passed += clip_passes(time, speed, length, loop, moment);
            const float next = clip_on(time, speed, length, loop);
            rounds += next < time;
            time = next;
        }
        CHECK(loop ? passed == rounds || passed == rounds + 1 : passed == (time > moment));
    }
    CHECK(clip_passes(0, 1, 0.5f, false, 0) && !clip_passes(0.5f, 1, 0.5f, false, 0.5f) && !clip_passes(0.2f, 0, 0.5f, true, 0.2f) && clip_passes(1, 1, 0, true, 1.01f));
}

TEST(figure_mixes_and_aims) {
    const uint32_t id = figure();
    CHECK(world_mix(&w, id, "limp", 0.25f, why) && of(id)->share == 0.25f && of(id)->share_was == 0.25f);
    CHECK(world_aim(&w, id, "head", 60, -20, why));
    step();
    CHECK(absf(of(id)->aim_turn - 12) < 1e-5f && absf(of(id)->aim_pitch + 4) < 1e-5f);
    Figure half;
    CHECK(world_figure_at(&w, id, 0.5f, &half) && absf(half.aim_turn - 6) < 1e-5f && !world_figure_at(&w, 99, 0.5f, &half));
    steps(60);
    CHECK(of(id)->aim_turn == 60 && of(id)->aim_pitch == -20);
    set_to(id, "clip", "hit");                                     // what was in step goes with its clip
    CHECK(!of(id)->with[0] && is(of(id)->past[0].with, "limp") && of(id)->past[0].share == 0.25f);
    CHECK(world_aim(&w, id, "head", 0, 0, why));
    steps(60);
    CHECK(w.figure_count == 0);
    CHECK(world_mix(&w, id, "limp", 1, why) && world_mix(&w, id, "limp", 0, why));
    step();
    CHECK(w.figure_count == 0);
    CHECK(!world_mix(&w, id, "limp", 1.5f, why) && !world_mix(&w, 9, "limp", 1, why) && !world_aim(&w, id, "", 1, 0, why) && !world_aim(&w, id, "head", 181, 0, why) && !world_aim(&w, id, "head", NAN, 0, why));
    set_to(id, "clip", "");
    CHECK(!world_mix(&w, id, "limp", 1, why) && is(why, "there is no clip to mix it with"));
}

// More figures than there is room for: the rules get a clear no, clips change without blending, and all of it goes on.
TEST(figure_room_is_full) {
    world_init(&w);
    for (int i = 0; i < MAX_FIGURES + 4; i++) set_to(world_add(&w), "clip", "run");
    for (uint32_t id = MAX_FIGURES + 4; id > 0; id--) set_to(id, "clip", "hit");
    CHECK(w.figure_count == MAX_FIGURES && !world_figure(&w, 1) && world_figure(&w, 5) && is(w.things[0].clip, "hit"));
    for (uint32_t i = 1; i < w.figure_count; i++) CHECK(w.figures[i].id > w.figures[i - 1].id);
    const uint32_t id = 1;
    CHECK(!PLAY("throw", 0) && !world_mix(&w, id, "a", 1, why) && !world_aim(&w, id, "head", 9, 0, why) && strstr(why, "256 figures"));
    CHECK(world_mix(&w, id, "a", 0, why) && world_aim(&w, id, "head", 0, 0, why));
    steps(20);
    CHECK(w.figure_count == 0 && PLAY("throw", 0));
}

// Any rules, for a long time. After every step it can be saved, the copy says the same, and both go on alike.
TEST(figure_saves_in_the_middle_of_everything) {
    static const char *const CLIPS[] = {"run", "hit", "dash", "idle"}, *const JOINTS[] = {"spine", "head", "arm"};
    static World other;
    Pcg32 r;
    pcg32_seed(&r, 11, 4);
    world_init(&w);
    for (int i = 0; i < 6; i++) world_add(&w);
    uint32_t most = 0;
    for (int tick = 0; tick < 4000; tick++) {
        world_begin(&w);
        for (int k = 0; k < 2; k++) {
            const uint32_t id = 1 + pcg32_below(&r, 7);
            const char *clip = CLIPS[pcg32_below(&r, 4)], *joint = JOINTS[pcg32_below(&r, 3)];
            const float any = (float)pcg32_below(&r, 101) / 100;
            switch (pcg32_below(&r, 9)) {
            case 0: case 1: world_set_text(&w, id, "clip", clip, why); break;
            case 2: world_play(&w, id, &(ClipPlay){.clip = clip, .from = joint, .speed = any * 3, .length = 0.01f + any, .blend = any * 0.3f, .time = any > 0.5f ? any : -1, .loop = any > 0.7f, .again = any < 0.2f}, why); break;
            case 3: world_play(&w, id, &(ClipPlay){.clip = clip, .from = "", .add = true, .speed = 1, .length = 0.01f + any, .blend = any * 0.3f, .time = -1}, why); break;
            case 4: world_stop(&w, id, any > 0.5f ? joint : NULL); break;
            case 5: world_mix(&w, id, clip, any, why); break;
            case 6: world_aim(&w, id, joint, any * 360 - 180, any * 180 - 90, why); break;
            case 7: world_aim(&w, id, joint, 0, 0, why); break;
            default: world_play_again(&w, id); break;
            }
        }
        world_tick(&w, &work);
        for (uint32_t i = 0; i < w.figure_count; i++) most += w.figures[i].layers[CLIP_LAYERS - 1].clip[0] && w.figures[i].past[CLIP_PASTS - 1].clip[0];
        const size_t bytes = world_save(&w, save, sizeof save);
        const bool right = bytes && world_load(&back, &work, save, bytes) && world_save(&back, again, sizeof again) == bytes && memcmp(save, again, bytes) == 0;
        CHECK(right);
        if (!right) { printf("  tick %d\n", tick); return; }
        if (tick % 50) continue;
        for (int i = 0; i < 40; i++) {                             // a damaged save is refused, or it is a room that goes on and can be saved again
            const uint32_t at = pcg32_below(&r, (uint32_t)bytes), bit = pcg32_below(&r, 8);
            save[at] ^= (uint8_t)(1u << bit);
            if (world_load(&back, &work, save, bytes)) {
                for (int k = 0; k < 12; k++) if (world_begin(&back)) world_tick(&back, &work);
                const size_t length = world_save(&back, again, sizeof again);
                CHECK(length && world_load(&other, &work, again, length));
            }
            save[at] ^= (uint8_t)(1u << bit);
        }
        CHECK(world_load(&back, &work, save, bytes));
        other = w;
        for (int i = 0; i < 30; i++) {
            if (world_begin(&other)) world_tick(&other, &work);
            if (world_begin(&back)) world_tick(&back, &work);
        }
        SimSection a[2], b[2];
        world_sections(&other, a), world_sections(&back, b);
        CHECK(a[0].hash == b[0].hash && a[1].hash == b[1].hash && memcmp(other.figures, back.figures, sizeof back.figures) == 0);
    }
    CHECK(most > 5);                                               // and some had everything at once
}
