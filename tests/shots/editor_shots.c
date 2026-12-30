// Draws the main states of the editor without a window, for people to look at. A robot brings it there with mouse and keys.
//   editor_shots <empty output folder> [state]
// Run it in the main folder of the repository: the pictures of rooms, from 30 on, are made with tests/projects/room. "3" draws only the running game, "4" only the Scene screen, "5" only the Document screen.
#include <math.h>
#include <stdlib.h>
#define CHECK(ok) ((ok) ? (void)0 : (printf("editor_shots: failed: %s\n", #ok), exit(1)))
#include "../support/cooked.h"
#include "editor/robot.h"

#ifdef _WIN32
#define PROGRAM_END ".exe"
#else
#define PROGRAM_END ""
#endif
typedef struct { int w, h; float scale; const char *name; } Size;
static const Size SIZES[] = {{1280, 720, 1, "1280x720"}, {1920, 1080, 1, "1920x1080"}, {2560, 1440, 1.5f, "2560x1440"}, {1280, 720, 1.5f, "1280x720-at-150"}};       // the last one is about the smallest window
enum { SIZE_COUNT = sizeof SIZES / sizeof *SIZES };
static GpuTexture targets[SIZE_COUNT];
static const char *out_folder, *only;
static uint8_t *pixels;
static int taken;

static void shot(Robot *r, const Size *s, const char *name) {
    char path[600];
    if (only && strncmp(only, name, strlen(only)) != 0) return;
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

static void press_value(Robot *r, const char *label) {     // in the inspector, which is longer than a small window
    Rect at;
    for (int turn = 0; turn < 40 && !(ui_find(label, &at) && at.y >= 84 && at.y + at.h <= r->e->ui.h - 34); turn++) {
        robot_move(r, r->e->ui.w - 40, r->e->ui.h * 0.5f);
        robot_event(r, EVENT_WHEEL)->y = turn ? -2 : 100;
        robot_wait(r, 0.35f);
    }
    press(r, label);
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

static Editor *open_editor(Robot *r, const Size *s, const char *settings, const char *projects) {
    Editor *e = editor_open(GPU_OFFSCREEN, NULL, settings);
    if (!e) printf("editor_shots: %s\n", editor_error()), exit(1);
    for (int i = 0; i < SIZE_COUNT; i++) targets[i] = gpu_texture((uint32_t)SIZES[i].w, (uint32_t)SIZES[i].h, 1, GPU_RGBA8, true, "shot");
    gpu_seal();
    robot_start(r, e, s->w, s->h, s->scale);
    r->target = targets[s - SIZES];
    ed_copy(e->projects_folder, sizeof e->projects_folder, projects);
    robot_frames(r, 3);
    return e;
}

static void close_editor(Editor *e, const char *settings) {
    char path[600];
    snprintf(path, sizeof path, "%s/editor.txt", settings);
    editor_close(e);
    remove(path);                                          // the next size starts from nothing, too
}

// ---- rooms ----
static void copy_room(const char *folder) {
    static const char *const FILES[] = {"main.lua", "hero.lua", "imp.lua", "arrow.lua", "torch.lua", "scenes/arena.scene", "scenes/cellar.scene"};
    char from[ED_PATH], to[ED_PATH];
    CHECK(ed_join(to, sizeof to, folder, "/scenes", "") && plat_make_folder(to));
    CHECK(ed_join(to, sizeof to, folder, "/.qge/cooked/models", "") && plat_make_folder(to));
    for (size_t i = 0; i < sizeof FILES / sizeof *FILES; i++)
        CHECK(ed_join(from, sizeof from, "tests/projects/room/", FILES[i], "") && ed_join(to, sizeof to, folder, "/", FILES[i]) && plat_copy_file(from, to));
}

static void draw_scenes(const Size *s, const char *settings, const char *projects) {               // the Scene screen
    Robot robot, *r = &robot;
    char folder[600];
    Editor *e = open_editor(r, s, settings, projects);
    SceneView *v = &e->scene;
    Rect box;
    snprintf(folder, sizeof folder, "%s/Ember scene", projects);
    copy_room(folder);
    CHECK(editor_project(e, folder));
    robot_key(r, UK_F1, 0);
    robot_wait(r, 0.3f);
    shot(r, s, "40-scene");
    ed_choose(e, 1, false);
    robot_key(r, 'f', 0);
    robot_wait(r, 0.4f);
    shot(r, s, "41-hero-chosen");
    robot_key(r, 'w', 0);
    robot_frames(r, 2);
    shot(r, s, "46-turning");
    robot_key(r, 'w', 0);
    robot_frames(r, 2);
    shot(r, s, "47-scaling");
    robot_key(r, 'w', 0);
    robot_move(r, v->shown.x + v->shown.w * 0.5f, v->shown.y + v->shown.h * 0.5f);
    robot_key(r, 'g', 0);
    robot_move(r, v->shown.x + v->shown.w * 0.62f, v->shown.y + v->shown.h * 0.42f);
    shot(r, s, "4q-moving-by-keys");
    robot_key(r, 'x', 0), robot_frame(r);
    shot(r, s, "4r-along-an-axis");
    robot_key(r, 'r', 0), robot_key(r, '4', 0), robot_key(r, '5', 0), robot_frame(r);
    shot(r, s, "4s-turning-by-a-number");
    robot_key(r, UK_ESCAPE, 0);
    robot_key(r, 'd', UI_SHIFT);
    robot_move(r, v->shown.x + v->shown.w * 0.74f, v->shown.y + v->shown.h * 0.5f);
    shot(r, s, "4t-a-copy-on-its-way");
    robot_key(r, UK_ESCAPE, 0), robot_key(r, 'z', UI_CTRL);
    robot_move(r, v->shown.x + v->shown.w * 0.62f, v->shown.y + v->shown.h * 0.3f);
    robot_key(r, 'a', UI_SHIFT);
    robot_wait(r, 0.2f);
    shot(r, s, "48-adding");
    robot_key(r, UK_ESCAPE, 0);
    ed_choose(e, 8, false), ed_choose(e, 9, true), ed_choose(e, 13, true);
    robot_key(r, 'f', 0);
    robot_wait(r, 0.4f);
    robot_move(r, v->shown.x + v->shown.w * 0.62f, v->shown.y + v->shown.h * 0.3f);
    shot(r, s, "49-three-chosen");
    robot_move(r, 60, 140);                                // the list went to the third one
    robot_event(r, EVENT_WHEEL)->y = 20;
    robot_wait(r, 0.4f);
    press(r, "Zoe");
    robot_press(r, "Zoe", 2);
    robot_frames(r, 2);
    shot(r, s, "4a-thing-menu");
    robot_key(r, UK_ESCAPE, 0);
    robot_key(r, UK_F1 + 1, 0);
    robot_frames(r, 3);
    shot(r, s, "4b-renaming");
    robot_key(r, UK_ESCAPE, 0);
    press_value(r, "kind");
    robot_wait(r, 0.6f);                                   // the small pictures come one by one
    shot(r, s, "4d-choosing-a-kind");
    robot_key(r, UK_ESCAPE, 0);
    press_value(r, "model");
    robot_wait(r, 0.6f);
    shot(r, s, "4e-choosing-a-model");
    robot_key(r, UK_ESCAPE, 0);
    press_value(r, "scale?");
    robot_frames(r, 3);
    shot(r, s, "4f-value-menu");
    robot_key(r, UK_ESCAPE, 0);
    ed_choose(e, 13, false);
    robot_key(r, 'f', 0);
    robot_wait(r, 0.5f);
    robot_move(r, e->ui.w - 60, 300);
    robot_event(r, EVENT_WHEEL)->y = -20;
    robot_wait(r, 0.4f);
    shot(r, s, "4g-lamp");
    if (ui_find("lamp", &box)) robot_click_at(r, box.x - 20, box.y + 14, 1);
    robot_frames(r, 2);
    shot(r, s, "4h-colour");
    robot_key(r, UK_ESCAPE, 0);
    ed_choose(e, 0, false);
    robot_key(r, 'f', 0);
    robot_wait(r, 0.4f);
    if (ui_find("imp.lua", &box)) {                        // a file on its way into the room
        const float x = v->shown.x + v->shown.w * 0.56f, y = v->shown.y + v->shown.h * 0.62f;
        robot_move(r, box.x + 40, box.y + 10);
        robot_button(r, 1, true, 1);
        for (int i = 1; i <= 4; i++) robot_move(r, box.x + 40 + (x - box.x - 40) * (float)i / 4, box.y + 10 + (y - box.y - 10) * (float)i / 4);
        robot_frame(r);
        shot(r, s, "4i-a-file-on-its-way");
        robot_key(r, UK_ESCAPE, 0);
        robot_button(r, 1, false, 1);
    }
    ed_add_thing(e, "shape=none\nmark=arc\nmark_radius=3\nmark_open=120\nmark_fill=0.6\nmark_color=#ff7040d0\n", "", (const float[3]){-2, 0, 0.5f});
    robot_move(r, e->ui.w - 60, 300);
    robot_event(r, EVENT_WHEEL)->y = -20;
    robot_wait(r, 0.4f);
    shot(r, s, "4j-a-mark");
    robot_key(r, 'z', UI_CTRL);
    ed_add_thing(e, "kind=imp\nscale=1.2 1.2 2.2\n", "", (const float[3]){-2, 0, 0.5f});                       // a big, slow one: no code
    robot_event(r, EVENT_WHEEL)->y = 100;
    robot_wait(r, 0.4f);
    press_value(r, "own pace");
    robot_key(r, 'a', UI_CTRL);
    robot_type(r, "0.5\n");
    press_value(r, "pace?");
    robot_wait(r, 0.2f);
    shot(r, s, "4k-a-big-imp");
    robot_key(r, UK_ESCAPE, 0);
    robot_key(r, 'z', UI_CTRL);
    press(r, "From above");
    robot_wait(r, 0.3f);
    shot(r, s, "42-from-above");
    robot_keypad(r, '1', 0), robot_wait(r, 0.4f);
    shot(r, s, "4n-from-the-front");
    Rect axes;
    if (ui_find("the axes", &axes)) robot_move(r, axes.x + axes.w * 0.5f, axes.y + axes.h * 0.5f);
    robot_keypad(r, '3', UI_CTRL), robot_keypad(r, '6', 0), robot_keypad(r, '8', 0), robot_keypad(r, '8', 0), robot_wait(r, 0.4f);
    shot(r, s, "4o-turned");
    robot_key(r, UK_F12, 0);
    robot_frames(r, 2);
    shot(r, s, "4p-keys");
    robot_key(r, UK_ESCAPE, 0);
    robot_move(r, 2, 2);
    press(r, "As the game sees it");
    robot_wait(r, 0.3f);
    shot(r, s, "43-as-the-game");
    CHECK(v->visible);
    static const char *const SIDE[] = {"cave.scene", "shaft.scene"};           // a room seen from the side, and the brush over its land
    for (int i = 0; i < 2; i++) {
        char from[ED_PATH];
        CHECK(ed_join(from, sizeof from, "kit/templates/side/scenes/", SIDE[i], "") && ed_join(folder, sizeof folder, e->folder, "scenes/", SIDE[i]) && plat_copy_file(from, folder));
    }
    ed_visit(e, "scenes/cave.scene");
    robot_wait(r, 0.6f);
    press(r, "Paint the land (B)");
    robot_key(r, ']', 0), robot_key(r, ']', 0);
    robot_drag(r, v->shown.x + v->shown.w * 0.50f, v->shown.y + v->shown.h * 0.40f, v->shown.x + v->shown.w * 0.56f, v->shown.y + v->shown.h * 0.36f, 1);
    robot_wait(r, 0.3f);
    shot(r, s, "4l-painting-the-land");
    robot_key(r, 'z', UI_CTRL);
    robot_key(r, 'w', 0);
    ed_choose(e, 1, false);
    robot_key(r, 'f', 0);
    robot_wait(r, 0.4f);
    shot(r, s, "4m-the-hero-of-a-side-room");
    static const char MISTAKE[] = "qge scene 2\n\n[scene]\ncamera_distance = far\n";
    ed_join(folder, sizeof folder, e->folder, "scenes/", "cellar.scene");
    plat_write_file(folder, MISTAKE, sizeof MISTAKE - 1);
    ed_visit(e, "scenes/cellar.scene");
    robot_wait(r, 0.6f);
    shot(r, s, "44-mistake");
    ed_ask_create(e, "scenes", 2);
    robot_type(r, "attic");
    robot_key(r, UK_ENTER, 0);
    robot_wait(r, 0.6f);
    shot(r, s, "45-empty-room");
    static const char *const FIRST[] = {"floor", "wall", "box", "cyl", "lamp", "hero", "sphere"};
    for (size_t i = 0; i < sizeof FIRST / sizeof *FIRST; i++) {
        robot_move(r, v->shown.x + v->shown.w * 0.62f, v->shown.y + v->shown.h * 0.3f);
        robot_key(r, 'a', UI_SHIFT);
        robot_frames(r, 2);
        robot_type(r, FIRST[i]);
        robot_key(r, UK_ENTER, 0);
        robot_frames(r, 2);
    }
    robot_wait(r, 0.3f);
    shot(r, s, "4c-first-things");
    close_editor(e, settings);
}

// ---- papers ----
static void copy_border(const char *folder) {
    static const char *const FILES[] = {"main.lua", "docs.lua", "visitors.lua", "documents/passport.doc", "documents/permit.doc", "assets/images/ada.png", "assets/images/arms@2x1.png", "assets/images/booth.png",
                                        "assets/images/bruno.png", "assets/images/ivo.png", "assets/images/otto.png", "assets/images/refused.png"};
    char from[ED_PATH], to[ED_PATH];
    CHECK(ed_join(to, sizeof to, folder, "/documents", "") && plat_make_folder(to));
    CHECK(ed_join(to, sizeof to, folder, "/assets/images", "") && plat_make_folder(to));
    for (size_t i = 0; i < sizeof FILES / sizeof *FILES; i++)
        CHECK(ed_join(from, sizeof from, "tests/projects/border/", FILES[i], "") && ed_join(to, sizeof to, folder, "/", FILES[i]) && plat_copy_file(from, to));
}
static float on_x(const Editor *e, float x) { return e->paper.shown.x + ed_tab((Editor *)(uintptr_t)e)->paper->x + x * ed_tab((Editor *)(uintptr_t)e)->paper->scale; }
static float on_y(const Editor *e, float y) { return e->paper.shown.y + ed_tab((Editor *)(uintptr_t)e)->paper->y + y * ed_tab((Editor *)(uintptr_t)e)->paper->scale; }

static void draw_papers(const Size *s, const char *settings, const char *projects) {               // the Document screen
    Robot robot, *r = &robot;
    char folder[600];
    Editor *e = open_editor(r, s, settings, projects);
    snprintf(folder, sizeof folder, "%s/Border post", projects);
    copy_border(folder);
    if (ed_join(e->program, sizeof e->program, plat_exe_folder(), "qge", PROGRAM_END) && plat_file_size(e->program) < 0) e->program[0] = 0;                // the photos have to be cooked
    CHECK(editor_project(e, folder));
    robot_key(r, UK_F1 + 1, 0);
    for (int i = 0; i < 6000 && e->program[0] && !pictures_name(e->room.pictures, 6, NULL, NULL); i++) robot_frame(r), plat_sleep_ns(1000000);
    CHECK(e->paper.visible);
    robot_wait(r, 5);                                      // the messages in the last line are gone
    shot(r, s, "50-document");
    robot_click_at(r, on_x(e, 100), on_y(e, 200), 1);
    robot_move(r, on_x(e, 300), on_y(e, 128));
    shot(r, s, "51-photo-chosen");
    press(r, "picture");
    robot_wait(r, 0.6f);
    shot(r, s, "52-choosing-an-image");
    robot_key(r, UK_ESCAPE, 0);
    robot_move(r, on_x(e, 130), on_y(e, 200));
    robot_button(r, 1, true, 1);
    for (int i = 1; i < 5; i++) robot_move(r, on_x(e, 130 + 6 * (float)i), on_y(e, 200 + 3 * (float)i));
    shot(r, s, "53-moving");
    robot_key(r, UK_ESCAPE, 0);
    robot_button(r, 1, false, 1);
    robot_click_at(r, on_x(e, 140), on_y(e, 30), 1);
    robot_key(r, UK_ENTER, 0);
    robot_type(r, "PASS OF HOLM");
    robot_key(r, UK_ENTER, 0);
    robot_type(r, "and Rosen");
    shot(r, s, "54-typing");
    robot_key(r, UK_ESCAPE, 0);
    robot_key(r, 'a', UI_CTRL);
    robot_click_at(r, on_x(e, 100), on_y(e, 200), 2);
    robot_frames(r, 2);
    shot(r, s, "55-all-and-the-menu");
    robot_key(r, UK_ESCAPE, 0);
    robot_key(r, ' ', 0);
    robot_move(r, on_x(e, 280), on_y(e, 200));
    robot_frames(r, 2);
    shot(r, s, "56-lens");
    robot_key(r, UK_ESCAPE, 0);
    robot_key(r, 'g', 0);
    shot(r, s, "57-as-in-the-game");
    robot_key(r, 'g', 0);
    press(r, "Page 2");
    robot_wait(r, 0.2f);
    robot_click_at(r, on_x(e, 300), on_y(e, 200), 1);
    robot_wait(r, 0.2f);
    shot(r, s, "58-region-on-page-2");
    robot_key(r, 't', 0);
    robot_move(r, on_x(e, 80), on_y(e, 270));
    robot_button(r, 1, true, 1);
    for (int i = 1; i < 5; i++) robot_move(r, on_x(e, 80 + 60 * (float)i), on_y(e, 270 + 6 * (float)i));
    shot(r, s, "59-drawing-a-text");
    robot_key(r, UK_ESCAPE, 0);
    robot_button(r, 1, false, 1);
    robot_key(r, UK_ESCAPE, 0);
    robot_key(r, UK_F12, 0);
    robot_frames(r, 2);
    shot(r, s, "5e-keys");
    robot_key(r, UK_ESCAPE, 0);
    ed_visit(e, "documents/permit.doc");
    robot_wait(r, 0.3f);
    robot_move(r, on_x(e, 200), on_y(e, 200));
    for (int i = 0; i < 12; i++) robot_event(r, EVENT_WHEEL)->y = 1, robot_frame(r);
    shot(r, s, "5a-nearer");
    static const char MISTAKE[] = "qge document 1\n[paper]\nsize = 600 400\n[text]\nat = 700 20\ntext = far away\n";
    ed_join(folder, sizeof folder, e->folder, "documents/", "letter.doc");
    plat_write_file(folder, MISTAKE, sizeof MISTAKE - 1);
    ed_visit(e, "documents/letter.doc");
    robot_wait(r, 5);
    shot(r, s, "5b-mistake");
    ed_do(e, DO_NEW_PAPER);
    robot_frames(r, 2);
    shot(r, s, "5c-new");
    robot_type(r, "ticket");
    robot_key(r, UK_ENTER, 0);
    robot_wait(r, 5);
    shot(r, s, "5d-empty-paper");
    ed_close_tabs(e);
    ed_screen(e, SCREEN_CODE);
    e->tab = -1;
    close_editor(e, settings);
}

static void draw_rooms(const Size *s, const char *settings, const char *projects) {
    Robot robot, *r = &robot;
    char folder[600];
    Editor *e = open_editor(r, s, settings, projects);
    snprintf(folder, sizeof folder, "%s/Ember hall", projects);
    copy_room(folder);
    CHECK(editor_project(e, folder));
    robot_key(r, UK_F1 + 4, 0);
    robot_move(r, e->play.shown.x + e->play.shown.w * 0.55f, e->play.shown.y + e->play.shown.h * 0.4f);
    r->in.in.frame.move_x = 90;
    robot_wait(r, 1.5f);
    shot(r, s, "30-room-playing");
    r->in.in.frame.move_x = 0;
    robot_key(r, UK_F1 + 2, 0);
    robot_wait(r, 0.5f);
    shot(r, s, "31-code-beside-the-room");
    robot_key(r, UK_F1 + 3, 0);
    robot_key(r, UK_F1 + 5, 0);
    robot_frames(r, 2);
    const World *w = session_world(e->play.session);       // an imp beside the crowd
    const Camera3D c = room_camera(w, 1, (uint32_t)e->play.width, (uint32_t)e->play.height);
    float x = 0, y = 0, best = 1e9f, at_x, at_y;
    for (uint32_t i = 0; i < w->count; i++) {
        if (strcmp(w->things[i].kind, "imp") != 0 || !camera3d_pixel(&c, (const float[3]){w->bodies[i].at[0], 0.5f, w->bodies[i].at[2]}, (float)e->play.width, (float)e->play.height, &at_x, &at_y)) continue;
        const float far = hypotf(at_x - (float)e->play.width * 0.66f, at_y - (float)e->play.height * 0.3f);
        if (far < best) best = far, x = at_x, y = at_y;
    }
    robot_click_at(r, (x + e->play.pixels_x) / e->scale, (y + e->play.pixels_y) / e->scale, 1);
    robot_wait(r, 0.7f);
    shot(r, s, "32-a-thing-in-the-game");
    close_editor(e, settings);
}

static void draw_all(const Size *s, const char *settings, const char *projects) {
    Robot robot, *r = &robot;
    char path[600];
    // ---- the first start ----
    Editor *e = open_editor(r, s, settings, projects);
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
    ed_do(e, DO_EXPORT);
    robot_frames(r, 3);
    shot(r, s, "22-export");
    if (ed_join(e->program, sizeof e->program, plat_exe_folder(), "qge", PROGRAM_END) && plat_file_size(e->program) > 0) {              // really, when QGE is built, too
        press(r, "Export");
        for (int i = 0; i < 3000 && !strstr(e->export.output, "has no mistakes"); i++) robot_frame(r), plat_sleep_ns(2000000);
        shot(r, s, "23-exporting");
        for (int i = 0; i < 30000 && ed_export_runs(e); i++) robot_frame(r), plat_sleep_ns(2000000);
        if (e->export.step != EXPORT_DONE) printf("editor_shots: the game was not exported: %s\n", e->export.why[0]), exit(1);
        robot_frames(r, 2);
        shot(r, s, "24-exported");
    }
    e->program[0] = 0;
    ed_copy(e->export.output, sizeof e->export.output, "ERROR main.lua:12: attempt to index a nil value (field 'count')\nERROR assets/images/title.png: only 8-bit png files are read, and this one has 16 bits. Save it again with 8 bits per channel\n");
    ed_export_heard(e, 1);
    robot_frames(r, 2);
    shot(r, s, "25-not-exported");
    robot_key(r, UK_ESCAPE, 0);
    static const char *const OTHERS[] = {"Night train", "paper-hero", "Lamp test"};
    for (int i = 0; i < 3; i++) {
        if (!ed_new_project(e, projects, OTHERS[i], 1)) printf("editor_shots: %s\n", e->ask_error), exit(1);
    }
    ed_close_project(e);
    robot_wait(r, 0.2f);
    robot_move(r, s->w / s->scale * 0.6f, s->h / s->scale * 0.5f);
    shot(r, s, "19-projects");
    close_editor(e, settings);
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
        if (!only || only[0] < '3') draw_all(&SIZES[i], settings, projects);
        if (!only || only[0] == '3') draw_rooms(&SIZES[i], settings, projects);
        if (!only || only[0] == '4') draw_scenes(&SIZES[i], settings, projects);
        if (!only || only[0] == '5') draw_papers(&SIZES[i], settings, projects);
    }
    free(pixels);
    plat_shutdown();
    printf("%d pictures in %s\n", taken, full);
    return 0;
}
