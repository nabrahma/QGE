// ./check bench runs this. Work order 007: a room with 1,000 things. A frame of the editor takes under 8 ms, one in which
// something is dragged under 4 ms of its own work. Without a graphics card: only what the CPU does.
#include "base/test.h"
#include "editor/robot_home.h"
#include <stdlib.h>

enum { COUNTED = 1000, DRAGS = 40, STEPS = 24 };
static float times[COUNTED > DRAGS * STEPS ? COUNTED : DRAGS * STEPS];
static int by_time(const void *a, const void *b) {
    float x = *(const float *)a, y = *(const float *)b;
    return (x > y) - (x < y);
}

static void write_big_room(const char *path, uint32_t count) {
    static char text[1 << 20];
    size_t n = (size_t)snprintf(text, sizeof text, "qge scene 1\n\n[scene]\ncamera_distance = 40\n");
    for (uint32_t i = 0; i < count; i++) {
        const double x = (double)(i % 40) * 1.5 - 30, z = (double)(i / 40) * 1.5 - 19;
        const char *what = i % 10 == 9 ? "shape = none\nlamp_range = 3\nlamp_height = 1\n" : i % 3 == 0 ? "kind = imp\n" : "model = box\nshape = box\nsolid = yes\nfixed = yes\ntint = #a89d8f\n";
        n += (size_t)snprintf(text + n, sizeof text - n, "\n[thing]\nid = %u\n%sat = %g 0 %g\n", i + 1, what, x, z);
    }
    CHECK(plat_write_file(path, text, n));
}
static float of_all(int count, int percent) { return qsort(times, (size_t)count, sizeof *times, by_time), times[(count - 1) * percent / 100]; }
static void timed(int i) {
    const uint64_t before = plat_now_ns();
    robot_frame(r);
    times[i] = (float)(plat_now_ns() - before) * 1e-6f;
}

TEST(editor_bench_scene) {
    char path[ED_PATH];
    if (!begin("scene bench")) return;
    Editor *e = r->e;
    if (!ed_new_project(e, projects, "big", 2)) { CHECK(!"a project"); return; }
    ed_full_path(e, "scenes/big.scene", path);
    r->in.width = 2560, r->in.height = 1440, r->in.scale = 1.5f;
    write_big_room(path, 1000);
    ed_visit(e, "scenes/big.scene");
    robot_frames(r, 30);
    const SceneView *v = &e->scene;
    const World *w = ed_scene_world(e);
    CHECK(w && w->count == 1000);
    if (!w) return;
    const float mid_x = v->shown.x + v->shown.w * 0.5f, mid_y = v->shown.y + v->shown.h * 0.5f;

    for (int i = 0; i < COUNTED; i++) {                    // the mouse goes over it, the camera turns
        if (i % 100 == 0) robot_button(r, 2, true, 1);
        if (i % 100 == 50) robot_button(r, 2, false, 1);
        r->in.mouse_x = (mid_x + 300 * eng_sinf((float)i * 0.05f)) * e->scale, r->in.mouse_y = (mid_y + 60 * eng_cosf((float)i * 0.03f)) * e->scale;
        timed(i);
    }
    robot_button(r, 2, false, 1);
    printf("  1,000 things, looking around: median %.2f ms, p99 %.2f ms\n", (double)of_all(COUNTED, 50), (double)of_all(COUNTED, 99));
    CHECK(of_all(COUNTED, 99) < 8);

    ed_scene(e)->placed = false;                           // the first look again: all of it is in the picture
    robot_frames(r, 2);
    static const uint32_t MANY[] = {1, 100};
    for (int m = 0; m < 2; m++) {
        static float ends[DRAGS];
        int n = 0;
        for (int k = 0; k < DRAGS; k++) {
            ed_choose(e, 0, false);
            for (uint32_t i = 0; i < MANY[m]; i++) ed_choose(e, 500 + i, true);
            robot_frame(r);
            float x, y;
            if (!ed_view_spot(e, w->bodies[world_index(w, 500 + MANY[m] - 1)].at, &x, &y)) continue;
            robot_move(r, x, y - 8);
            robot_button(r, 1, true, 1);
            for (int i = 0; i < STEPS; i++) {
                r->in.mouse_x += 3 * e->scale;
                e->look_in = 1;                            // the look at the project's folder, once a second, is measured above
                timed(n++);
            }
            CHECK(v->hand == HAND_HOLD);
            const uint64_t before = plat_now_ns();
            robot_button(r, 1, false, 1);
            ends[k] = (float)(plat_now_ns() - before) * 1e-6f;
            CHECK(ed_tab(e)->doc.step_now == 1);
            ed_scene_undo(e, false);
            robot_frame(r);
        }
        const float middle = of_all(n, 50), late = of_all(n, 99);
        qsort(ends, DRAGS, sizeof *ends, by_time);
        printf("  1,000 things, dragging %u: median %.2f ms, p99 %.2f ms; the frame that lets go: median %.2f ms, longest %.2f ms\n", MANY[m], (double)middle, (double)late, (double)ends[DRAGS / 2], (double)ends[DRAGS - 1]);
        CHECK(late < 4 && ends[DRAGS / 2] < 8);
    }
    end();
}
