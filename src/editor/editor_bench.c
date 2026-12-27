// ./check bench runs this. Work order 001: a frame of the editor without the game takes under 4 ms of CPU work in 99 of 100
// frames, at 2560 x 1440 with letters of the size of a 27 inch screen. Without a graphics card: only what the CPU does.
#include "base/test.h"
#include "editor/robot.h"

enum { FRAMES = 6000 };
static float times[FRAMES];
static int by_time(const void *a, const void *b) {
    float x = *(const float *)a, y = *(const float *)b;
    return (x > y) - (x < y);
}

TEST(editor_bench_frame) {
    static Robot robot;
    Robot *r = &robot;
    char home[ED_PATH];
    CHECK(plat_init(PLAT_NULL, "editor_bench", 2560, 1440, true));
    ed_join(home, sizeof home, plat_exe_folder(), "editor_bench/", "");
    CHECK(plat_make_folder(home));
    Editor *e = editor_open(GPU_NULL, NULL, home);
    char folder[ED_PATH];
    ed_join(folder, sizeof folder, plat_exe_folder(), "kit/templates/desk", "");
    CHECK(e && editor_project(e, folder));                 // it is only looked at, never saved
    if (!e || !e->has_project) return;
    robot_start(r, e, 2560, 1440, 1.5f);
    e->code_size = 11;                                     // small letters, so many of them
    e->bottom_open = false;
    robot_frames(r, 10);
    for (int i = 0; i < FRAMES; i++) {
        // Somebody at work: the mouse moves, the text scrolls, every few frames a letter is typed.
        r->in.mouse_x = 1200 + 900 * eng_sinf((float)i * 0.01f), r->in.mouse_y = 700 + 500 * eng_cosf((float)i * 0.013f);
        if (i % 40 == 0) robot_event(r, EVENT_WHEEL)->y = i % 1600 < 800 ? -1 : 1;
        if (i % 7 == 0) robot_event(r, EVENT_TEXT)->text = i % 35 ? "a" : " ";
        uint64_t before = plat_now_ns();
        robot_frame(r);
        times[i] = (float)(plat_now_ns() - before) * 1e-6f;
    }
    uint32_t drawn = e->list.inst_count;
    qsort(times, FRAMES, sizeof *times, by_time);
    printf("  a frame of the editor, %u letters and boxes: median %.2f ms, p99 %.2f ms, longest %.2f ms\n", drawn, (double)times[FRAMES / 2], (double)times[FRAMES * 99 / 100], (double)times[FRAMES - 1]);
    CHECK(times[FRAMES * 99 / 100] < 4);
    e->has_project = false;                                // so that nothing is written into the template
    char left[ED_PATH];
    if (ed_tab(e)) ed_drop_draft(e, ed_tab(e));
    editor_close(e);
    ed_join(left, sizeof left, home, "drafts", "");
    plat_delete(left);
    ed_join(left, sizeof left, home, "editor.txt", "");
    plat_delete(left);
    plat_delete(home);
    plat_shutdown();
}
