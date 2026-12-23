// Draws the main states of the editor without a window, for people to look at. A robot brings it there with mouse and keys.
//   editor_shots <empty output folder> [state]
#include "editor/robot.h"
#include <stdlib.h>

typedef struct { int w, h; float scale; const char *name; } Size;
static const Size SIZES[] = {{1280, 720, 1, "1280x720"}, {1920, 1080, 1, "1920x1080"}, {2560, 1440, 1.5f, "2560x1440"}, {1280, 720, 1.5f, "1280x720-at-150"}};       // the last one is about the smallest window
enum { SIZE_COUNT = sizeof SIZES / sizeof *SIZES };
static GpuTexture targets[SIZE_COUNT];
static const char *out_folder, *only;
static uint8_t *pixels;
static int taken;

static void shot(Robot *r, const Size *s, const char *name) {
    char path[600];
    if (only && strcmp(only, name) != 0) return;
    snprintf(path, sizeof path, "%s/%s-%s.ppm", out_folder, name, s->name);
    FILE *f = fopen(path, "wb");
    bool ok = f && gpu_readback(r->target, pixels, (size_t)s->w * (size_t)s->h * 4);
    if (ok) {
        fprintf(f, "P6\n%d %d\n255\n", s->w, s->h);
        for (int i = 1; i < s->w * s->h; i++) memmove(pixels + i * 3, pixels + i * 4, 3);
        ok = fwrite(pixels, 3, (size_t)s->w * (size_t)s->h, f) == (size_t)s->w * (size_t)s->h;
    }
    if (f) fclose(f);
    if (!ok) printf("editor_shots: cannot write %s\n", path), exit(1);
    if (r->e->list.refused) printf("editor_shots: %s: %u things did not fit\n", name, r->e->list.refused), exit(1);
    taken++;
}

static void press(Robot *r, const char *label) {
    if (!robot_press(r, label, 1)) printf("editor_shots: \"%s\" is not on the screen\n", label), exit(1);
}

static void put_caret(Robot *r, const char *before) {      // behind these words in the open file
    Tab *t = ed_tab(r->e);
    const char *at = strstr(t->doc.text, before);
    if (!at) printf("editor_shots: \"%s\" is not in the file\n", before), exit(1);
    uint32_t to = (uint32_t)(at - t->doc.text + strlen(before));
    doc_choose(&t->doc, to, to);
    t->doc.centre = true;
    robot_frames(r, 30);
}

static void draw_all(const Size *s, GpuTexture target, const char *settings, const char *projects) {
    Editor *e = NULL;
    Robot robot, *r = &robot;
    char path[600];
    // ---- the first start ----
    e = editor_open(GPU_OFFSCREEN, NULL, settings);
    if (!e) printf("editor_shots: %s\n", editor_error()), exit(1);
    for (int i = 0; i < SIZE_COUNT; i++) targets[i] = gpu_texture((uint32_t)SIZES[i].w, (uint32_t)SIZES[i].h, 1, GPU_RGBA8, true, "shot");
    target = targets[s - SIZES];
    gpu_seal();
    robot_start(r, e, s->w, s->h, s->scale);
    r->target = target;
    ed_copy(e->projects_folder, sizeof e->projects_folder, projects);
    robot_frames(r, 3);
    shot(r, s, "01-first-start");
    press(r, "New project");
    robot_key(r, 'a', UI_CTRL);
    robot_type(r, "Border desk");
    shot(r, s, "02-new-project");
    robot_key(r, UK_ENTER, 0);
    if (!e->has_project) printf("editor_shots: no project: %s\n", e->ask_error), exit(1);
    robot_wait(r, 0.5f);
    shot(r, s, "03-project");

    // ---- code ----
    put_caret(r, "function game.on_tick(state, input)");
    robot_type(r, "\nif state.wait = 0 then\nqge.");
    robot_wait(r, 0.6f);
    robot_type(r, "s");
    robot_wait(r, 0.2f);
    shot(r, s, "04-completion-and-mistake");
    robot_key(r, UK_TAB, 0);
    robot_wait(r, 0.6f);
    shot(r, s, "05-call");
    for (int i = 0; i < 30; i++) robot_key(r, 'z', UI_CTRL);
    robot_key(r, 'h', UI_CTRL);
    robot_type(r, "state");
    robot_key(r, UK_ENTER, 0);
    robot_wait(r, 0.4f);
    shot(r, s, "06-find");
    robot_key(r, UK_ESCAPE, 0);
    robot_key(r, 'p', UI_CTRL);
    robot_type(r, "da");
    robot_wait(r, 0.2f);
    shot(r, s, "07-palette");
    robot_key(r, UK_ESCAPE, 0);

    // ---- the game ----
    robot_key(r, UK_F1 + 3, 0);
    shot(r, s, "08-game-not-running");
    robot_key(r, UK_F1 + 4, 0);
    robot_move(r, e->play.shown.x + e->play.shown.w * 0.55f, e->play.shown.y + e->play.shown.h * 0.6f);
    robot_wait(r, 25);
    shot(r, s, "09-game-running");
    robot_move(r, 2, 2);
    ed_go_to_tick(e, 60 * 11 + 25);
    robot_wait(r, 0.7f);
    shot(r, s, "10-timeline-back");
    press(r, "filter");
    robot_type(r, "wait");
    robot_wait(r, 0.7f);
    shot(r, s, "11-state-filter");
    robot_key(r, 'a', UI_CTRL);
    robot_key(r, UK_BACKSPACE, 0);
    robot_key(r, UK_F1 + 10, 0);
    robot_wait(r, 0.2f);
    shot(r, s, "12-only-the-picture");
    robot_key(r, UK_F1 + 10, 0);

    // ---- a mistake in the running game ----
    robot_key(r, UK_F1 + 4, 0);
    robot_key(r, UK_F1 + 2, 0);
    put_caret(r, "function game.on_tick(state, input)");
    robot_type(r, "\nstate.count = state.nothing + 1");
    robot_key(r, 's', UI_CTRL);
    robot_wait(r, 0.8f);
    shot(r, s, "13-game-stopped");
    robot_key(r, UK_F1 + 3, 0);
    robot_wait(r, 0.3f);
    shot(r, s, "14-game-stopped-picture");
    robot_key(r, UK_F1 + 2, 0);
    for (int i = 0; i < 12; i++) robot_key(r, 'z', UI_CTRL);
    robot_type(r, " ");
    robot_key(r, 's', UI_CTRL);
    robot_wait(r, 0.5f);
    shot(r, s, "15-code-beside-the-game");

    // ---- the rest ----
    snprintf(path, sizeof path, "%smain.lua", e->folder);                  // somebody else writes into the same file
    plat_write_file(path, "return {}\n", 10);
    robot_type(r, "-- mine");
    robot_wait(r, 1.2f);
    shot(r, s, "20-changed-outside");
    press(r, "Keep mine");
    ed_ask_history(e, "main.lua");
    robot_key(r, UK_DOWN, 0);
    robot_wait(r, 0.2f);
    shot(r, s, "21-earlier-versions");
    robot_key(r, UK_ESCAPE, 0);
    robot_type(r, "-- not saved");
    r->in.in.quit = true;
    robot_frames(r, 3);
    shot(r, s, "16-unsaved");
    robot_key(r, UK_ESCAPE, 0);
    robot_key(r, 's', UI_CTRL);
    robot_key(r, UK_F1 + 1, 0);
    robot_wait(r, 0.2f);
    shot(r, s, "17-document");
    robot_key(r, UK_F12, 0);
    robot_frames(r, 2);
    shot(r, s, "18-keys");
    robot_key(r, UK_ESCAPE, 0);
    static const char *const OTHERS[] = {"Night train", "paper-hero", "Lamp test"};
    for (int i = 0; i < 3; i++) {
        if (!ed_new_project(e, projects, OTHERS[i], 1)) printf("editor_shots: %s\n", e->ask_error), exit(1);
    }
    ed_close_project(e);
    robot_wait(r, 0.2f);
    robot_move(r, s->w / s->scale * 0.6f, s->h / s->scale * 0.5f);
    shot(r, s, "19-projects");
    snprintf(path, sizeof path, "%s/editor.txt", settings);
    editor_close(e);
    remove(path);                                          // the next size starts from nothing, too
}

int main(int argc, char **argv) {
    char settings[ED_PATH], projects[ED_PATH], full[ED_PATH];
    if (argc < 2) return printf("usage: editor_shots <empty folder> [state]\n"), 2;
    only = argc > 2 ? argv[2] : NULL;
    if (!plat_init(PLAT_NULL, "editor_shots", 1920, 1080, true) || !plat_make_folder(argv[1]) || !plat_full_path(argv[1], full, sizeof full)) return printf("editor_shots: %s\n", plat_error()), 1;
    out_folder = full;
    pixels = malloc((size_t)2560 * 1440 * 4);
    if (!pixels) return 1;
    for (int i = 0; i < SIZE_COUNT; i++) {
        snprintf(settings, sizeof settings, "%.400s/settings/", full);
        snprintf(projects, sizeof projects, "%.400s/projects-%s", full, SIZES[i].name);
        if (!plat_make_folder(settings)) return printf("editor_shots: %s\n", plat_error()), 1;
        draw_all(&SIZES[i], targets[i], settings, projects);
    }
    free(pixels);
    plat_shutdown();
    printf("%d pictures in %s\n", taken, full);
    return 0;
}
