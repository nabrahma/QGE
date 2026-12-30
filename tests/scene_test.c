// Rooms in the editor: playing them, and building them on the Scene screen. A robot uses mouse and keys as a person would.
// S01 to S03 are the lines of docs/features.json. The project is a copy of tests/projects/room, with a model that was cooked for it.
#include "base/test.h"
#include "support/cooked.h"
#include "editor/robot_home.h"
#include <math.h>

static bool make_room(const char *name) {                  // the project, open
    static const char *const FILES[] = {"main.lua", "hero.lua", "imp.lua", "arrow.lua", "torch.lua", "scenes/arena.scene", "scenes/cellar.scene"};
    char from[ED_PATH], to[ED_PATH], folder[ED_PATH];
    ed_text(folder, sizeof folder, "%s/%s", projects, name);
    ed_text(to, sizeof to, "%s/scenes", folder);
    CHECK(plat_make_folder(to));
    for (size_t i = 0; i < sizeof FILES / sizeof *FILES; i++) {
        ed_text(from, sizeof from, QGE_SOURCE "/tests/projects/room/%s", FILES[i]);
        ed_text(to, sizeof to, "%s/%s", folder, FILES[i]);
        CHECK(plat_copy_file(from, to));
    }
    ed_text(to, sizeof to, "%s/.qge/cooked/models", folder);
    CHECK(plat_make_folder(to));
    ed_text(to, sizeof to, "%s/.qge/cooked/models/hero.blob", folder);
    cooked_figure(to, &HERO_OUTFIT);
    CHECK(editor_project(r->e, folder));
    robot_frames(r, 2);
    return r->e->has_project;
}

static const Thing *found(const World *w, const char *name) {       // the first with this name or of this kind
    for (uint32_t i = 0; i < w->count; i++)
        if (strcmp(w->things[i].name, name) == 0 || strcmp(w->things[i].kind, name) == 0) return &w->things[i];
    return NULL;
}
static void replace_in(const char *path, const char *what, const char *with) {                  // on the disk, as another program does it
    static char text[256 * 1024];
    const char *old = file_text(path), *at = strstr(old, what);
    CHECK(at != NULL);
    if (!at) return;
    snprintf(text, sizeof text, "%.*s%s%s", (int)(at - old), old, with, at + strlen(what));
    write_file(path, text);
}

// ---- the files in assets ----
static bool find_program(char out[ED_PATH]) {              // the build with a sanitizer has none of its own
#ifdef _WIN32
#define EXE ".exe"
#else
#define EXE ""
#endif
    ed_copy(out, ED_PATH, QGE_BUILD "/qge" EXE);
    if (plat_file_size(out) < 0) ed_copy(out, ED_PATH, QGE_BUILD "/../qge" EXE);
    return plat_file_size(out) > 0;
}
static bool wait_for_cook(void) {                          // until it has looked, cooked, and looked again twice without finding anything
    Assets *a = &r->e->assets;
    for (int looks = 0, tries = 0; tries < 4000; tries++) {
        a->wait = 0;
        robot_frame(r);
        if (a->running || a->last != a->cooked || !a->cooked) looks = 0;
        else if (!a->looking && ++looks == 3) return true;
        plat_sleep_ns(2000000);
    }
    return false;
}
static bool put_file(const char *from, const char *to) {   // into the project, as somebody does with the Explorer
    char here[ED_PATH], full[ED_PATH];
    ed_text(here, sizeof here, QGE_SOURCE "/tests/%s", from);
    ed_full_path(r->e, to, full);
    return plat_copy_file(here, full);
}
static bool make_folder(const char *path) {
    char full[ED_PATH];
    ed_full_path(r->e, path, full);
    return plat_make_folder(full);
}
static bool has_art(const char *name, bool image) {
    const char *n;
    Handle handle;
    for (uint32_t i = 0; (n = room_art_name(r->e->room.art, image, i, &handle)) != NULL; i++)
        if (strcmp(n, name) == 0) return true;
    return false;
}
static bool was_said(const char *text) {
    for (uint32_t i = 0; i < r->e->message_count; i++)
        if (strstr(r->e->messages[(r->e->message_first + i) % MAX_MESSAGES].text, text)) return true;
    return false;
}

TEST(scene_new_assets_are_cooked) {
    if (!begin("assets") || !make_room("room")) return;
    Editor *e = r->e;
    robot_frames(r, 30);
    CHECK(!e->assets.running && !e->assets.cooked);        // nobody said which program does it
    CHECK(find_program(e->program));
    e->hears = HEARS_INSIDE;
    CHECK(make_folder("assets/images") && make_folder("assets/sounds") && make_folder("assets/models"));
    CHECK(put_file("projects/room/assets/sounds/swing.wav", "assets/sounds/swing.wav"));
    CHECK(editor_project(e, e->recent[0]));
    CHECK(wait_for_cook());
    CHECK(file_text(".qge/program")[0] != 0);              // for the agents that work on this project
    CHECK(was_said("sounds/swing is ready"));
    for (int i = 0; i < 400 && sounds_count(e->assets.sounds) == 0; i++) robot_frame(r), plat_sleep_ns(5000000);
    CHECK(e->assets.sounds && sounds_count(e->assets.sounds) >= 1);

    // A new file, while the editor is open. It comes into the lists by itself, and a mistake is said where one looks.
    CHECK(!has_art("slope", true));
    CHECK(put_file("corpus/cook/slope.jpg", "assets/images/slope.jpg"));
    write_file("assets/models/tree.glb", "this is no model");
    CHECK(wait_for_cook());
    CHECK(was_said("assets/models/tree.glb: "));
    CHECK_EQ(e->status_kind, SAY_BAD);
    for (int i = 0; i < 400 && !has_art("slope", true); i++) robot_frame(r), plat_sleep_ns(5000000);
    CHECK(has_art("slope", true));

    // Nothing changed: nobody calls the tool again. A file that goes is work for it, for its blob goes too.
    const uint64_t cooked = e->assets.cooked;
    for (int i = 0; i < 20; i++) e->assets.wait = 0, robot_frame(r), CHECK(!e->assets.running);
    CHECK_EQ(e->assets.cooked, cooked);
    char tree[ED_PATH];
    ed_full_path(e, "assets/models/tree.glb", tree);
    CHECK(plat_delete(tree));
    CHECK(wait_for_cook());
    CHECK(e->assets.cooked != cooked);

    // The game is heard: a stroke of the hero reaches the mixer.
    static float stereo[2 * 4096];
    float before = 0, after = 0;
    robot_press(r, "Play", 1);
    robot_frames(r, 10);
    CHECK(e->play.started);
    audio_mix(stereo, 4096);
    for (int i = 0; i < 2 * 4096; i++) before = fmaxf(before, fabsf(stereo[i]));
    r->in.in.frame.keys = KEY_PAD | KEY_ATTACK;
    robot_frames(r, 4);
    audio_mix(stereo, 4096);
    for (int i = 0; i < 2 * 4096; i++) after = fmaxf(after, fabsf(stereo[i]));
    CHECK(before == 0 && after > 0.01f);
    e->hears = HEARS_NOTHING;
    end();
}

// ---- playing a room ----
TEST(scene_play_in_a_room) {
    if (!begin("play a room") || !make_room("room")) return;
    Editor *e = r->e;
    Play *p = &e->play;
    robot_press(r, "Play", 1);
    robot_frames(r, 3);
    CHECK(p->started && !p->broken && p->room);
    const World *w = session_world(p->session);
    CHECK(found(w, "Zoe") && w->count > 200);
    CHECK_EQ(e->room.list.refused, 0);
    CHECK(e->room.list.item_count > 100);                  // they are in the picture

    // The keys walk, unless a field has the keyboard. The clock of the robot gives one tick per frame.
    const float x = found(w, "Zoe")->at[0];
    r->in.in.frame.move_x = 127;
    robot_frames(r, 30);
    CHECK(found(w, "Zoe")->at[0] > x + 1);
    robot_press(r, "filter", 1);
    robot_frames(r, 2);
    const float there = found(w, "Zoe")->at[0];
    robot_frames(r, 20);
    CHECK(fabsf(found(w, "Zoe")->at[0] - there) < 0.3f);    // only the crowd may push her
    r->in.in.frame.move_x = 0;
    robot_move(r, p->shown.x + 5, p->shown.y + 5);

    // Back in time and forward again, with hits, arrows and an hour glass of imps: every second is what it was.
    enum { SECONDS = 20 };
    uint64_t hashes[SECONDS + 1] = {0};
    robot_click_at(r, p->shown.x + p->shown.w * 0.5f, p->shown.y + p->shown.h * 0.5f, 1);           // the keyboard goes back to the game
    while (p->tick < SECONDS * 60) {
        const uint32_t t = p->tick;
        r->in.in.frame.move_x = (int8_t)(t % 200 < 100 ? 127 : -127), r->in.in.frame.move_y = (int8_t)(t % 70 < 30 ? 90 : -60);
        r->in.in.frame.keys = (uint16_t)(KEY_PAD | (t % 90 < 4 ? KEY_ATTACK : t % 90 > 80 ? KEY_SPECIAL : t % 130 == 7 ? KEY_LENS : 0));
        r->in.in.frame.aim_x = (int8_t)(t % 120), r->in.in.frame.aim_y = 60;
        robot_frame(r);
        if (p->tick % 60 == 0) hashes[p->tick / 60] = world();
    }
    CHECK(!p->broken);
    robot_key(r, UK_F1 + 5, 0);
    static const int SECOND[] = {19, 7, 8, 1, 15};
    for (size_t i = 0; i < sizeof SECOND / sizeof *SECOND; i++) {
        if (!hashes[SECOND[i]]) continue;
        ed_go_to_tick(e, (uint32_t)SECOND[i] * 60);
        robot_frames(r, 60);                               // it may take a few frames to get there
        CHECK_EQ(p->tick, SECOND[i] * 60);
        CHECK(world() == hashes[SECOND[i]]);
    }
    robot_key(r, UK_F1 + 7, 0);
    CHECK(!p->on && !p->room);

    // A desk game after a room in the same editor, and back.
    CHECK(ed_new_project(e, projects, "a desk", 0));
    robot_key(r, UK_F1 + 4, 0);
    robot_frames(r, 5);
    CHECK(p->started && !p->room);
    end();
}

TEST(scene_play_keeps_its_rooms) {                         // what changes while a game runs counts from the next start on
    if (!begin("rooms stay") || !make_room("room")) return;
    Editor *e = r->e;
    Play *p = &e->play;
    robot_key(r, UK_F1 + 4, 0);
    robot_frames(r, 3);
    CHECK_EQ(lroundf(found(session_world(p->session), "Zoe")->at[2]), 3);
    replace_in("scenes/arena.scene", "at = 0 -3 0", "at = 0 -6 0");
    robot_wait(r, 1.5f);
    ed_go_to_tick(e, 0);
    robot_frames(r, 2);
    CHECK_EQ(lroundf(found(session_world(p->session), "Zoe")->at[2]), 3);
    robot_key(r, UK_F1 + 4, UI_CTRL);
    robot_frames(r, 2);
    CHECK_EQ(lroundf(found(session_world(p->session), "Zoe")->at[2]), 6);

    // A scene with a mistake: the game cannot start, the editor goes to the line, and it starts by itself when that is repaired.
    replace_in("scenes/arena.scene", "camera_distance = 20", "camera_distance = far");
    robot_key(r, UK_F1 + 4, UI_CTRL);
    robot_frames(r, 2);
    CHECK(p->on && !p->started);
    CHECK(strstr(p->error, "scenes/arena.scene:9") != NULL);
    CHECK(ed_tab(e) && strcmp(ed_tab(e)->path, "scenes/arena.scene") == 0);
    CHECK_EQ(doc_line_of(&ed_tab(e)->doc, ed_tab(e)->doc.caret) + 1, 9);
    replace_in("scenes/arena.scene", "camera_distance = far", "camera_distance = 12");
    robot_wait(r, 2.5f);
    CHECK(p->started && !p->broken);
    end();
}

TEST(scene_play_keeps_clips_txt) {                         // how long animations are, from the models of the project
    if (!begin("clips") || !make_room("room")) return;
    Editor *e = r->e;
    char path[ED_PATH];
    CHECK(strstr(file_text("clips.txt"), "[hero]\n") && strstr(file_text("clips.txt"), "walk = "));
    CHECK(strstr(file_text("clips.txt"), "[imp]") == NULL);
    ed_full_path(e, ".qge/cooked/models/imp.blob", path);
    cooked_figure(path, &IMP_OUTFIT);                      // somebody imports a model
    for (int i = 0; i < 200 && !strstr(file_text("clips.txt"), "[imp]"); i++) robot_wait(r, 0.1f), plat_sleep_ns(10000000);
    CHECK(strstr(file_text("clips.txt"), "[imp]\n") && strstr(file_text("clips.txt"), "[hero]\n"));
    write_file("clips.txt", "[old]\nwave = 2\n");          // what stays when a model is taken away
    ed_close_project(e);
    ed_text(path, sizeof path, "%s/room", projects);
    CHECK(editor_project(e, path));
    CHECK(strstr(file_text("clips.txt"), "[old]\nwave = 2\n") && strstr(file_text("clips.txt"), "[imp]\n"));
    for (int i = 0; i < (int)test_rounds(80); i++) {                        // opening and closing leaves nothing behind, although files are being looked at
        ed_close_project(e);
        CHECK(editor_project(e, path));
        robot_frames(r, i % 4);
    }
    CHECK(plat_file_stat(path) >= 0);
    end();
}

// ---- the Scene screen ----
static SceneView *v;                                       // of the editor that is open
static const World *room(void) { return ed_scene_world(r->e); }
static uint64_t room_hash(void) { return hash_bytes(HASH_START, room(), sizeof(World)); }
static uint32_t chosen(void) { return ed_scene(r->e)->chosen_count == 1 ? ed_scene(r->e)->chosen[0] : 0; }       // the only one, or 0
static uint32_t how_many(void) { return ed_scene(r->e)->chosen_count; }
static const char *tab_text(void) { return ed_tab(r->e)->doc.text; }
static uint32_t steps(void) { return ed_tab(r->e)->doc.step_now ? ed_tab(r->e)->scene->steps.change_count : 0; }

static bool open_room(const char *name) {                  // tests/projects/room, with the arena on the Scene screen
    if (!begin(name) || !make_room("room")) return false;
    v = &r->e->scene;
    robot_key(r, UK_F1, 0);
    robot_frames(r, 3);
    CHECK(r->e->screen == SCREEN_SCENE && v->visible && room());
    return room() != NULL;
}
static bool open_scene(const char *path, const char *text) {
    write_file(path, text);
    ed_visit(r->e, path);
    robot_frames(r, 3);
    CHECK(room() != NULL && ed_as_room(ed_tab(r->e)));
    return room() != NULL;
}
static bool pixel(float x, float y, float z, float *px, float *py) {       // where a place of the room is in the window, in units
    const bool there = camera3d_pixel(&v->seen, (const float[3]){x, y, z}, (float)v->width, (float)v->height, px, py);
    *px = (*px + v->pixels_x) / r->e->scale, *py = (*py + v->pixels_y) / r->e->scale;
    return there;
}
static void click_place(float x, float y, float z, uint8_t button) {
    float px = 0, py = 0;
    CHECK(pixel(x, y, z, &px, &py) && ui_inside(v->shown, px, py));
    robot_click_at(r, px, py, button);
}
static void twice(float x, float y) {
    robot_click_at(r, x, y, 1);
    robot_button(r, 1, true, 2);
    robot_button(r, 1, false, 2);
    robot_frame(r);
}

static float metres_wide(float x, float y, float z) {      // one unit of the screen, there; the camera looks along an axis
    float a = 0, b = 0, h = 0;
    CHECK(pixel(x - 0.5f, y, z, &a, &h) && pixel(x + 0.5f, y, z, &b, &h));
    return 1 / hypotf(b - a, 0);
}
static void hold(const float from[3], const float to[3]) { // the button goes down at one place of the room and stays down at the other
    float x0 = 0, y0 = 0, x1 = 0, y1 = 0;
    CHECK(pixel(from[0], from[1], from[2], &x0, &y0) && pixel(to[0], to[1], to[2], &x1, &y1));
    robot_move(r, x0, y0);
    robot_button(r, 1, true, 1);
    for (int i = 1; i <= 6; i++) robot_move(r, x0 + (x1 - x0) * (float)i / 6, y0 + (y1 - y0) * (float)i / 6);
}
static void let_go(void) {
    robot_button(r, 1, false, 1);
    robot_frame(r);
}
static void take_tool(Tool tool) {                         // W: the next handles
    for (int i = 0; i < TOOL_LAND && v->tool != tool; i++) robot_key(r, 'w', 0);
    CHECK_EQ(v->tool, tool);
}
static bool near3(const float a[3], float x, float y, float z) { return fabsf(a[0] - x) < 0.002f && fabsf(a[1] - y) < 0.002f && fabsf(a[2] - z) < 0.002f; }
static bool near(float a, float b) { return fabsf(a - b) < 0.01f; }
#define P3(x, y, z) ((const float[3]){x, y, z})

#define SIDE_ROOM "qge scene 2\n\n[scene]\nside = yes\n\n[land]\nat = 0 0\nrow = ############\nrow = #..........#\nrow = #..........#\nrow = #..........#\nrow = #..........#\nrow = #..........#\nrow = ############\nrow = ############\n"  \
                  "\n[thing]\nid = 1\nmodel = box\nat = 4 0 2\nshape = box\nsolid = yes\n\n[thing]\nid = 2\nname = hill\nmodel = box\nshape = none\nat = 9 12 0\nscale = 3 1 9\n"

TEST(scene_opens_as_a_room) {
    if (!open_room("a room")) return;
    Editor *e = r->e;
    CHECK(strcmp(ed_tab(e)->path, "scenes/arena.scene") == 0);                  // the one the game begins with
    CHECK_EQ(room()->count, 16);
    CHECK(e->room.list.item_count >= 16);
    CHECK_EQ(e->room.list.refused, 0);
    const Thing *torch = found(room(), "torch");
    CHECK(torch && torch->lamp_range > 0 && torch->model[0]);                   // what its kind gives
    for (int i = 0; i < 4; i++) {                          // all of it can be seen
        float x = 0, y = 0;
        CHECK(pixel(i & 1 ? 15 : -15, 0, i & 2 ? 10 : -10, &x, &y) && ui_inside(v->shown, x, y));
    }
    Rect at;
    CHECK(ui_find("Zoe", &at) && ui_find("floor", &at) && ui_find("box 6", &at));

    // In the smallest window both bars over the picture have room, and in a usual one.
    static const float SCALES[2] = {1.5f, 1};
    for (int i = 0; i < 2; i++) {
        Rect steps, grid;
        r->in.width = 1280, r->in.height = 720, r->in.scale = SCALES[i];
        robot_frames(r, 2);
        CHECK(ui_find("How far one step goes", &steps) && ui_find("Grid, shapes, reach of lamps, camera (Shift+Alt+Z)", &grid) && steps.w >= 20 && steps.x + steps.w < grid.x);
        CHECK(ui_find("Add", &at) && ui_inside(v->shown, at.x, at.y));
    }

    // The same file as text, and back. Nothing was changed by looking.
    robot_press(r, "Open as text", 1);
    robot_frames(r, 2);
    CHECK(e->screen == SCREEN_CODE && !v->visible);
    robot_press(r, "Show the room", 1);
    robot_frames(r, 2);
    CHECK(e->screen == SCREEN_SCENE && v->visible && !ed_unsaved(e));

    // Files, the keys for screens, and Ctrl+P.
    robot_press(r, "scenes", 1);
    robot_frames(r, 2);
    robot_press(r, "scenes/cellar.scene", 1);
    robot_frames(r, 2);
    CHECK(e->screen == SCREEN_SCENE && strcmp(ed_tab(e)->path, "scenes/cellar.scene") == 0);
    CHECK(found(room(), "Zoe")->lamp_range > 4);
    robot_press(r, "main.lua", 1);
    robot_frames(r, 2);
    CHECK(e->screen == SCREEN_CODE);
    robot_key(r, UK_F1, 0);
    CHECK(strcmp(ed_tab(e)->path, "scenes/cellar.scene") == 0);                 // the one that was looked at last
    robot_key(r, UK_F1 + 2, 0);
    CHECK(strcmp(ed_tab(e)->path, "main.lua") == 0);
    robot_key(r, 'p', UI_CTRL);
    robot_type(r, "arena");
    robot_frames(r, 2);
    robot_key(r, UK_ENTER, 0);
    robot_frames(r, 2);
    CHECK(e->screen == SCREEN_SCENE && strcmp(ed_tab(e)->path, "scenes/arena.scene") == 0);

    // A new one.
    robot_press(r, "New scene", 1);
    robot_type(r, "attic");
    robot_key(r, UK_ENTER, 0);
    robot_frames(r, 2);
    CHECK(file_there("scenes/attic.scene") && e->screen == SCREEN_SCENE);
    CHECK(strcmp(ed_tab(e)->path, "scenes/attic.scene") == 0 && room()->count == 0);

    // They come back as rooms.
    const int open = e->tab_count;
    char folder[ED_PATH];
    ed_text(folder, sizeof folder, "%s/room", projects);
    ed_close_project(e);
    CHECK(!v->block);
    CHECK(editor_project(e, folder));
    robot_frames(r, 3);
    CHECK_EQ(e->tab_count, open);
    CHECK(ed_tab(e) && ed_as_room(ed_tab(e)) && e->screen == SCREEN_SCENE && strcmp(ed_tab(e)->path, "scenes/attic.scene") == 0);
    end();
}

// ---- F5 on the Scene screen ----
static float far_from(const World *w, float x, float z) { return hypotf(found(w, "Zoe")->at[0] - x, found(w, "Zoe")->at[2] - z); }

TEST(scene_play_the_room_that_is_open) {
    if (!open_room("play this")) return;
    Editor *e = r->e;
    Play *p = &e->play;
    ed_visit(e, "scenes/cellar.scene");
    robot_frames(r, 2);
    const uint32_t in_cellar = room()->count;
    ed_choose(e, found(room(), "Zoe")->id, false);
    robot_key(r, UK_RIGHT, 0);                             // a step to the side, and nobody saves it
    robot_frames(r, 2);
    const float x = found(room(), "Zoe")->at[0], z = found(room(), "Zoe")->at[2];               // the camera of this room is turned, so either may have changed
    Rect at;
    CHECK(ed_unsaved(e) && ui_find("Play", &at));
    robot_key(r, UK_F1 + 4, 0);
    CHECK(p->started && e->screen == SCREEN_GAME && strcmp(p->from, "cellar") == 0);
    const World *w = session_world(p->session);
    CHECK(w->count >= in_cellar && far_from(w, x, z) < 0.05f);
    CHECK(strcmp(e->status, "Started in cellar") == 0);

    // Back to the room: it runs already, so F5 only shows it. After a change it is another room, and F5 begins in that one.
    robot_frames(r, 30);
    robot_key(r, UK_F1, 0);
    robot_frames(r, 2);
    CHECK(ui_find("Playing", &at) && !ui_find("Play", &at));
    uint32_t tick = p->tick;
    robot_key(r, UK_F1 + 4, 0);
    CHECK(e->screen == SCREEN_GAME && p->tick >= tick);
    robot_key(r, UK_F1, 0);
    robot_frames(r, 2);
    robot_key(r, UK_RIGHT, 0);
    robot_frames(r, 2);
    CHECK(far_from(session_world(p->session), x, z) < 0.05f);                    // the running game notices nothing
    CHECK(ui_find("Play", &at) && !ui_find("Playing", &at));
    robot_key(r, 'z', UI_CTRL);                            // and after an undo it is the same one again
    robot_frames(r, 2);
    CHECK(ui_find("Playing", &at));
    robot_key(r, 'y', UI_CTRL);
    robot_frames(r, 2);
    tick = p->tick;
    robot_press(r, "Play", 1);
    CHECK(p->started && p->tick < tick && far_from(session_world(p->session), x, z) > 0.2f);

    // Ctrl+F5 begins again where it began. From another screen Play begins where the game does.
    robot_key(r, UK_F1 + 4, UI_CTRL);
    CHECK(strcmp(p->from, "cellar") == 0 && p->started);
    robot_key(r, UK_F1 + 7, 0);
    CHECK(!p->on);
    robot_key(r, UK_F1 + 4, 0);
    CHECK(p->started && !p->from[0] && session_world(p->session)->count > 200);

    // Another room is open: that one, even when the game is paused.
    robot_key(r, UK_F1 + 5, 0);
    CHECK(p->paused);
    robot_key(r, UK_F1, 0);
    robot_frames(r, 2);
    robot_key(r, UK_F1 + 4, 0);
    CHECK(p->started && !p->paused && strcmp(p->from, "cellar") == 0);

    // A mistake that only the game can find: it is repaired in the room, and F5 begins again.
    robot_key(r, UK_F1, 0);
    robot_frames(r, 2);
    const uint32_t zoe = found(room(), "Zoe")->id;
    ed_scene_begin(e);
    CHECK(world_set_text(v->world, zoe, "kind", "ghost", NULL));
    CHECK(ed_scene_done(e, "broke it"));
    robot_key(r, UK_F1 + 4, 0);
    CHECK(p->on && !p->started && strstr(p->error, "scenes/cellar.scene"));
    robot_key(r, UK_F1, 0);
    robot_frames(r, 2);
    CHECK(e->screen == SCREEN_SCENE);
    robot_key(r, 'z', UI_CTRL);
    robot_key(r, UK_F1 + 4, 0);
    CHECK(p->started && !p->broken && strcmp(p->from, "cellar") == 0);
    end();
}

TEST(scene_values_of_a_clicked_thing) {                    // in the Game picture, while it is paused
    if (!open_room("a click")) return;
    Editor *e = r->e;
    Play *p = &e->play;
    Rect at;
    ed_visit(e, "scenes/cellar.scene");
    robot_frames(r, 2);
    robot_key(r, UK_F1 + 4, 0);
    robot_frames(r, 10);
    const World *w = session_world(p->session);
    const uint32_t zoe = found(w, "Zoe")->id;
    float x = 0, y = 0;
    const Body *b = &w->bodies[world_index(w, zoe)];
    const Camera3D c = room_camera(w, 1, (uint32_t)p->width, (uint32_t)p->height);
    CHECK(camera3d_pixel(&c, (const float[3]){b->at[0], b->at[1] + 0.5f, b->at[2]}, (float)p->width, (float)p->height, &x, &y));
    x = (x + p->pixels_x) / e->scale, y = (y + p->pixels_y) / e->scale;
    robot_click_at(r, x, y, 1);
    CHECK_EQ(p->looked_at, 0);                             // a running game has the mouse for itself
    robot_key(r, UK_F1 + 5, 0);
    robot_frames(r, 2);
    const uint32_t lines = e->room.list.line_count;
    robot_click_at(r, x, y, 1);
    robot_frames(r, 2);
    CHECK_EQ(p->looked_at, zoe);
    CHECK(ui_find("looked at", &at) && at.h > 5 * LINE);
    CHECK(e->room.list.line_count > lines);                // corners around her
    robot_press(r, "Only the state again", 1);
    robot_frames(r, 2);
    CHECK(!p->looked_at && !ui_find("looked at", &at) && e->room.list.line_count == lines);
    end();
}

TEST(scene_chooses_with_the_mouse) {
    if (!open_room("choosing")) return;
    Editor *e = r->e;
    float x = 0, y = 0, to_x = 0, to_y = 0;
    click_place(0, 0.9f, 3, 1);
    CHECK_EQ(chosen(), 1);                                 // Zoe
    click_place(0, 0.9f, 3, 1);
    CHECK_EQ(chosen(), 2);                                 // the floor behind her
    click_place(0, 0.9f, 3, 1);
    CHECK_EQ(chosen(), 1);                                 // and round again
    click_place(8, 3, 4, 1);
    CHECK_EQ(chosen(), 10);
    r->in.mods = UI_SHIFT;
    click_place(-8, 3, 4, 1);
    CHECK_EQ(how_many(), 2);
    click_place(8, 3, 4, 1);
    CHECK_EQ(chosen(), 9);                                 // Shift again takes it out
    r->in.mods = 0;

    // A box that begins on the floor chooses what it covers, and not the floor.
    CHECK(pixel(-10, 0, -6, &x, &y) && pixel(10, 0, -2, &to_x, &to_y));
    robot_drag(r, x, y, to_x, to_y, 1);
    CHECK_EQ(how_many(), 3);
    CHECK(ed_chosen(ed_scene(e), 7) && ed_chosen(ed_scene(e), 8) && ed_chosen(ed_scene(e), 11));
    robot_click_at(r, v->shown.x + 8, v->shown.y + v->shown.h * 0.4f, 1);       // nothing is there
    CHECK_EQ(how_many(), 0);
    CHECK(!ed_unsaved(e));

    // The keyboard and the tree do the same.
    robot_key(r, UK_TAB, 0);
    CHECK_EQ(chosen(), 1);
    robot_key(r, UK_TAB, UI_SHIFT);
    CHECK_EQ(chosen(), 16);
    robot_key(r, 'a', UI_CTRL);
    CHECK_EQ(how_many(), 16);
    robot_key(r, UK_ESCAPE, 0);
    CHECK_EQ(how_many(), 0);
    robot_wait(r, 0.5f);                                   // the tree is still on its way
    robot_press(r, "box 3", 1);
    CHECK_EQ(chosen(), 3);
    r->in.mods = UI_SHIFT;
    robot_press(r, "box 6", 1);
    CHECK_EQ(how_many(), 4);
    r->in.mods = UI_CTRL;
    robot_press(r, "box 4", 1);
    CHECK_EQ(how_many(), 3);
    r->in.mods = 0;
    robot_key(r, 'f', UI_CTRL);
    robot_type(r, "TOR");
    robot_frames(r, 2);
    Rect at;
    CHECK(ui_find("torch 13", &at) && !ui_find("floor", &at));
    robot_key(r, UK_ESCAPE, 0);
    robot_frames(r, 2);
    CHECK(ui_find("floor", &at) && !ui_wants_text());

    // A family: a child by itself, all of it with a double click. A lamp has no picture, but it has an icon.
    if (!open_scene("scenes/family.scene", "qge scene 2\n\n[thing]\nid = 4\nmodel = box\nat = 0 0 0\n\n[thing]\nid = 7\nparent = 4\nmodel = box\nat = 3 0 0\n\n"
                                           "[thing]\nid = 9\nat = 0 -3 0\nlamp_range = 6\nlamp_height = 1\n")) return;
    click_place(3, 0.5f, 0, 1);
    CHECK_EQ(chosen(), 7);
    robot_wait(r, 1);
    CHECK(pixel(3, 0.5f, 0, &x, &y));
    twice(x, y);
    CHECK_EQ(chosen(), 4);
    click_place(0, 1, 3, 1);
    CHECK_EQ(chosen(), 9);
    end();
}

TEST(scene_marks_are_clicked) {                            // a thing that is only a mark on the ground is found where one sees the mark
    if (!open_room("marks")) return;
    if (!open_scene("scenes/signs.scene",
                    "qge scene 2\n\n[thing]\nid = 1\nname = floor\nat = 0 0 -0.1\nscale = 20 20 0.1\nmodel = box\nshape = none\n"
                    "\n[thing]\nid = 2\nat = -5 3 0\nshape = none\nmark = disc\nmark_radius = 2\n"
                    "\n[thing]\nid = 3\nat = 0 3 0\nshape = none\nmark = ring\nmark_radius = 2\nmark_width = 0.2\n"
                    "\n[thing]\nid = 4\nat = 5 3 0\nturn = 90\nscale = 3 3 3\nshape = none\nmark = arc\nmark_radius = 2\nmark_open = 90\n"
                    "\n[thing]\nid = 5\nat = -5 -3 0\nturn = 90\nshape = none\nmark = line\nmark_radius = 4\nmark_width = 0.5\n"
                    "\n[thing]\nid = 6\nat = 5 -3 0\nmodel = box\nmark = disc\nmark_radius = 3\n")) return;
    robot_key(r, 'f', 0);
    robot_wait(r, 0.4f);
    static const struct { float x, z; uint32_t who; } CLICKS[] = {
        {-5, -3, 2}, {-6.2f, -4.2f, 2}, {-6.7f, -4.7f, 1},                  // inside and beside it, where its box would still be
        {0, -3, 1}, {1.9f, -3, 3}, {0, -4.9f, 3},                           // a ring is only its line
        {6.5f, -3, 4}, {5.5f, -4.5f, 1}, {3.5f, -3, 1},                     // to the right, 45 degrees to each side; its scale does not count
        {-3, 3, 5}, {-1.2f, 3.1f, 5}, {-0.5f, 3, 1}, {-3, 4, 1}, {-6, 3, 1},
        {5, 3, 6}, {5, 5, 1},                                               // it has a picture: that is what one takes it by
    };
    for (size_t i = 0; i < sizeof CLICKS / sizeof *CLICKS; i++) {
        ed_choose(r->e, 0, false);
        click_place(CLICKS[i].x, 0, CLICKS[i].z, 1);
        if (chosen() != CLICKS[i].who) printf("a click at %g %g chose %u, not %u\n", (double)CLICKS[i].x, (double)CLICKS[i].z, chosen(), CLICKS[i].who);
        CHECK_EQ(chosen(), CLICKS[i].who);
    }
    click_place(-5, 0, -3, 1);                             // again and again at the same place: the floor behind it, and back
    CHECK_EQ(chosen(), 2);
    click_place(-5, 0, -3, 1);
    CHECK_EQ(chosen(), 1);
    ed_choose(r->e, 0, false);
    hold(P3(-5, 0, -3), P3(-4, 0, -2));                    // and it is dragged like everything else
    let_go();
    CHECK(near3(world_thing(room(), 2)->at, -4, 0, -2) && chosen() == 2);
    end();
}

TEST(scene_camera_moves) {
    if (!open_room("camera")) return;
    Editor *e = r->e;
    SceneTab *t = ed_scene(e);
    const float mid_x = v->shown.x + v->shown.w * 0.5f, mid_y = v->shown.y + v->shown.h * 0.5f;
    float x = 0, y = 0, was_x = 0, was_y = 0, from[3], way[3], after[3];

    // The wheel: straight on, what is in the middle stays there. (Until 2026-12-30 the point under the mouse did. The director wanted Blender's way.)
    float mid[3];
    CHECK(pixel(8, 0, 6, &x, &y));
    ed_view_ray(e, mid_x, mid_y, from, way);
    CHECK(ed_on_ground(from, way, 0, mid));
    const float far = v->seen.distance;
    robot_move(r, x, y);
    robot_event(r, EVENT_WHEEL)->y = 3;
    r->events[0].x = 0;
    robot_frames(r, 2);
    CHECK(v->seen.distance < far * 0.8f);
    CHECK(pixel(mid[0], mid[1], mid[2], &x, &y) && fabsf(x - mid_x) < 1 && fabsf(y - mid_y) < 1);

    // The right button looks around: the eye stays. Keys fly while it is held, and are nothing else then.
    camera3d_ray(&v->seen, 0, 0, (float)v->width, (float)v->height, from, way);
    robot_move(r, mid_x, mid_y);
    robot_button(r, 2, true, 1);
    robot_move(r, mid_x + 90, mid_y - 30);
    camera3d_ray(&v->seen, 0, 0, (float)v->width, (float)v->height, after, way);
    for (int i = 0; i < 3; i++) CHECK(fabsf(from[i] - after[i]) < 0.02f);
    CHECK(fabsf(v->seen.turn - t->glide_to.turn) > 0.1f || t->glide >= 1);
    robot_key(r, 'w', 0);
    robot_frames(r, 20);
    robot_event(r, EVENT_KEY_UP)->key = 'w';
    robot_frame(r);
    camera3d_ray(&v->seen, 0, 0, (float)v->width, (float)v->height, from, way);
    CHECK(hypotf(from[0] - after[0], from[2] - after[2]) > 1 || fabsf(from[1] - after[1]) > 1);
    robot_frames(r, 5);
    camera3d_ray(&v->seen, 0, 0, (float)v->width, (float)v->height, after, way);
    CHECK(memcmp(from, after, sizeof from) == 0);          // the key was let go
    robot_key(r, 'w', 0);
    robot_button(r, 2, false, 1);                          // and so it is when only the button is
    robot_frames(r, 2);
    camera3d_ray(&v->seen, 0, 0, (float)v->width, (float)v->height, from, way);
    robot_frames(r, 5);
    camera3d_ray(&v->seen, 0, 0, (float)v->width, (float)v->height, after, way);
    CHECK(memcmp(from, after, sizeof from) == 0 && !v->fly);

    // Shift and the middle button push the picture: what was under the mouse goes with it.
    r->in.mods = UI_SHIFT;
    robot_drag(r, mid_x, mid_y, mid_x + 100, mid_y + 50, 3);
    r->in.mods = 0;
    CHECK(pixel(v->pivot[0], v->pivot[1], v->pivot[2], &x, &y) && fabsf(x - mid_x - 100) < 1 && fabsf(y - mid_y - 50) < 1);

    // F shows who is chosen, Alt and the left button go around what is under the mouse.
    robot_press(r, "Zoe", 1);
    robot_key(r, 'f', 0);
    robot_wait(r, 0.4f);
    Place3D place;
    float low[3], high[3], middle[3];
    CHECK(room_box(room(), 0, e->room.art, &place, low, high));
    for (int i = 0; i < 3; i++) low[i] = (low[i] + high[i]) * 0.5f;
    place3d_point(&place, low, middle);
    CHECK(pixel(middle[0], middle[1], middle[2], &x, &y) && fabsf(x - mid_x) < 2 && fabsf(y - mid_y) < 2);
    const float turn = v->seen.turn;
    r->in.mods = UI_ALT;
    robot_drag(r, mid_x, mid_y, mid_x + 120, mid_y + 10, 1);
    r->in.mods = 0;
    CHECK(fabsf(v->seen.turn - turn) > 0.5f && chosen() == 1);
    CHECK(pixel(v->pivot[0], v->pivot[1], v->pivot[2], &x, &y) && fabsf(x - mid_x) < 2 && fabsf(y - mid_y) < 2 && fabsf(v->pivot[0] - middle[0]) < 0.6f && fabsf(v->pivot[2] - middle[2]) < 0.6f);

    // From above: north is up and nothing leans. As the game sees it: its own camera, until a hand takes it.
    robot_press(r, "From above", 1);
    robot_wait(r, 0.4f);
    CHECK(v->seen.angle == 0);
    CHECK(pixel(0, 0, 3, &x, &y) && pixel(0, 2, 3, &was_x, &was_y) && fabsf(x - was_x) < 0.5f && fabsf(y - was_y) < 0.5f);
    CHECK(pixel(1, 0, 3, &was_x, &was_y) && was_x > x + 1 && fabsf(y - was_y) < 0.5f);
    robot_press(r, "As the game sees it", 1);
    robot_frames(r, 2);
    const Camera3D game = room_camera(room(), 1, (uint32_t)v->width, (uint32_t)v->height);
    CHECK(memcmp(&game, &v->seen, sizeof game) == 0);
    camera3d_ray(&game, 0, 0, (float)v->width, (float)v->height, from, way);
    r->in.mods = UI_SHIFT;
    robot_drag(r, mid_x, mid_y, mid_x + 10, mid_y, 3);
    r->in.mods = 0;
    camera3d_ray(&v->seen, 0, 0, (float)v->width, (float)v->height, after, way);
    CHECK(t->from == VIEW_FREE && v->seen.turn == game.turn && v->seen.tilt == game.tilt && hypotf(after[0] - from[0], after[2] - from[2]) < 0.5f && near(after[1], from[1]));
    CHECK(!ed_unsaved(e));

    // A still room lets the PC rest, one that plays its clips does not.
    robot_move(r, 2, 2);
    robot_wait(r, 0.5f);
    CHECK(editor_rest(e) > 0.05f);
    robot_press(r, "Play the animations", 1);
    robot_frames(r, 5);
    CHECK(editor_rest(e) == 0);
    robot_press(r, "Hold the animations", 1);
    robot_move(r, 2, 2);
    robot_wait(r, 1.5f);
    CHECK(editor_rest(e) > 0.05f);
    end();
}

// ---- as in Blender 5: decision 42 ----
static bool take_file(const char *name, float x, float y);
#define DEGREES 57.29578f
static bool looks(ViewFrom from, float turn, float tilt, bool flat) {
    const bool is = ed_scene(r->e)->from == from && near(remainderf(v->seen.turn * DEGREES - turn, 360), 0) && near(v->seen.tilt * DEGREES, tilt) && (v->seen.angle == 0) == flat;
    if (!is) printf("  it looks from %d, turn %g, tilt %g, angle %g\n", ed_scene(r->e)->from, (double)(v->seen.turn * DEGREES), (double)(v->seen.tilt * DEGREES), (double)v->seen.angle);
    return is;
}
static void pad(char key, uint8_t mods) { robot_keypad(r, key, mods), robot_wait(r, 0.3f); }
static bool still_at(const float at[3], float x, float y) {
    float px, py;
    return pixel(at[0], at[1], at[2], &px, &py) && fabsf(px - x) < 1 && fabsf(py - y) < 1;
}
static void eye_of(float out[3]) {
    float way[3];
    camera3d_ray(&v->seen, (float)v->width / 2, (float)v->height / 2, (float)v->width, (float)v->height, out, way);
}

TEST(scene_view_turns_as_in_blender) {
    if (!open_room("blender's mouse")) return;
    Editor *e = r->e;
    const SceneTab *t = ed_scene(e);
    const float mid_x = v->shown.x + v->shown.w * 0.5f, mid_y = v->shown.y + v->shown.h * 0.5f;
    float x = 0, y = 0, eye[3], now[3];

    // The middle button turns the room around what is under the mouse, 0.4 degrees for a unit, and nothing jumps when it goes down.
    CHECK(pixel(8, 3, 4, &x, &y));                         // the top of a pillar
    eye_of(eye);
    float turn = v->seen.turn * DEGREES, tilt = v->seen.tilt * DEGREES;
    robot_move(r, x, y), robot_button(r, 3, true, 1);
    eye_of(now);
    CHECK(v->hand == HAND_TURN && near3(v->pivot, 8, 3, 4) && near3(now, eye[0], eye[1], eye[2]) && near(v->seen.turn * DEGREES, turn));
    robot_move(r, x + 50, y + 10), robot_move(r, x + 100, y + 20);
    CHECK(looks(VIEW_FREE, turn - 40, tilt + 8, false) && still_at(v->pivot, x, y));
    robot_move(r, x + 100, y - 2000);                      // under the floor, but never over the head
    CHECK(v->seen.tilt * DEGREES > -90 && still_at(v->pivot, x, y));
    robot_move(r, x, y);
    robot_button(r, 2, true, 1), robot_button(r, 2, false, 1);                                  // the other button: as it was
    CHECK(v->hand == HAND_FREE && looks(VIEW_FREE, turn, tilt, false));
    robot_button(r, 3, false, 1);
    CHECK(!ed_unsaved(e) && how_many() == 0 && !ui_wants_keys());

    // Ctrl: nearer when it goes up. Shift and Ctrl: the eye itself goes on.
    float far = v->seen.distance;
    r->in.mods = UI_CTRL;
    robot_drag(r, mid_x, mid_y, mid_x + 40, mid_y - 60, 3);
    CHECK(v->seen.distance < far * 0.9f && looks(VIEW_FREE, turn, tilt, false));
    robot_drag(r, mid_x, mid_y, mid_x, mid_y + 200, 3);
    CHECK(v->seen.distance > far);
    r->in.mods = UI_CTRL | UI_SHIFT;
    robot_move(r, mid_x, mid_y), robot_button(r, 3, true, 1);
    far = v->seen.distance, eye_of(eye);
    robot_move(r, mid_x, mid_y - 40), robot_button(r, 3, false, 1);
    eye_of(now);
    CHECK(v->seen.distance == far && now[1] < eye[1] - 0.5f);
    r->in.mods = 0;

    // Left is for choosing. On the floor it draws a frame, and never moves the picture.
    const Camera3D was = v->seen;
    click_place(8, 3, 4, 1);
    CHECK(chosen() == 10);
    CHECK(pixel(-12, 0, 7, &x, &y));
    robot_move(r, x, y), robot_button(r, 1, true, 1), robot_move(r, x + 80, y - 60);
    CHECK(v->hand == HAND_BOX);
    robot_button(r, 1, false, 1);
    CHECK(memcmp(&was, &v->seen, sizeof was) == 0);
    ed_choose(e, 0, false);

    // Alt while it turns: along the axes, and without perspective. Without Alt it is where the hand is.
    pad('1', 0), pad('5', 0);
    robot_move(r, mid_x, mid_y), robot_button(r, 3, true, 1);
    robot_move(r, mid_x - 200, mid_y + 20);
    CHECK(looks(VIEW_FREE, 80, 8, false));
    r->in.mods = UI_ALT;
    robot_frame(r);
    CHECK(looks(VIEW_RIGHT, 90, 0, true));
    robot_move(r, mid_x - 20, mid_y + 200);
    CHECK(looks(VIEW_ABOVE, 0, 90, true));
    r->in.mods = 0;
    robot_frame(r);
    CHECK(looks(VIEW_FREE, 8, 80, false));
    robot_button(r, 3, false, 1);

    // Alt, and a short way: the next view on that side. Only a click: this place comes to the middle.
    pad('1', 0);
    r->in.mods = UI_ALT;
    static const struct { float x, y; ViewFrom from; float turn, tilt; } FLICKS[] = {{40, 5, VIEW_RIGHT, 90, 0}, {0, -40, VIEW_ABOVE, 90, 90}, {0, 40, VIEW_RIGHT, 90, 0}, {-40, 0, VIEW_FRONT, 0, 0}, {0, 40, VIEW_BELOW, 0, -90}, {-40, 0, VIEW_LEFT, -90, 0}};
    for (size_t i = 0; i < sizeof FLICKS / sizeof *FLICKS; i++) {
        robot_drag(r, mid_x, mid_y, mid_x + FLICKS[i].x, mid_y + FLICKS[i].y, 3), robot_wait(r, 0.3f);
        CHECK(looks(FLICKS[i].from, FLICKS[i].turn, FLICKS[i].tilt, true));
    }
    r->in.mods = 0;
    pad('7', 0);
    CHECK(pixel(8, 3, 4, &x, &y));
    r->in.mods = UI_ALT;
    robot_click_at(r, x, y, 3), robot_wait(r, 0.3f);
    r->in.mods = 0;
    CHECK(looks(VIEW_ABOVE, 0, 90, true) && still_at(P3(8, 3, 4), mid_x, mid_y));

    // A hand that trembles stays in the view along an axis, one that turns leaves it, with perspective and the same place under the mouse.
    robot_drag(r, x, y, x + 2, y + 1, 3);
    CHECK(looks(VIEW_ABOVE, 0, 90, true));
    robot_move(r, mid_x, mid_y), robot_button(r, 3, true, 1), robot_move(r, mid_x + 100, mid_y - 100);
    CHECK(looks(VIEW_FREE, -40, 50, false) && still_at(v->pivot, mid_x, mid_y));
    robot_button(r, 3, false, 1);
    CHECK(t->from == VIEW_FREE && !ed_unsaved(e) && steps() == 0);
    end();
}

TEST(scene_view_from_the_number_pad) {
    if (!open_room("blender's keys")) return;
    Editor *e = r->e;
    const SceneTab *t = ed_scene(e);
    const float mid_x = v->shown.x + v->shown.w * 0.5f, mid_y = v->shown.y + v->shown.h * 0.5f;
    float x = 0, y = 0;
    Rect at;
    const Camera3D first = v->seen;

    // Along every axis, without perspective, and the pill says from where.
    static const struct { char key; uint8_t mods; ViewFrom from; float turn, tilt; const char *says; } VIEWS[] = {
        {'1', 0, VIEW_FRONT, 0, 0, "From the front"}, {'3', 0, VIEW_RIGHT, 90, 0, "From the right"}, {'7', 0, VIEW_ABOVE, 0, 90, "From above"}, {'9', 0, VIEW_BELOW, 0, -90, "From below"},
        {'1', UI_CTRL, VIEW_BACK, 180, 0, "From behind"}, {'9', 0, VIEW_FRONT, 0, 0, "From the front"}, {'3', UI_CTRL, VIEW_LEFT, -90, 0, "From the left"}, {'7', UI_CTRL, VIEW_BELOW, 0, -90, "From below"}};
    for (size_t i = 0; i < sizeof VIEWS / sizeof *VIEWS; i++) {
        pad(VIEWS[i].key, VIEWS[i].mods);
        CHECK(looks(VIEWS[i].from, VIEWS[i].turn, VIEWS[i].tilt, true) && ui_find("Back to free view", &at));
    }
    robot_press(r, "Back to free view", 1), robot_wait(r, 0.3f);
    CHECK(looks(VIEW_FREE, first.turn * DEGREES, first.tilt * DEGREES, false) && near(v->seen.distance, first.distance));

    // 5: without perspective, and it stays so while one turns. The next view along an axis changes nothing about it.
    const float high = 2 * v->seen.distance * tanf(v->seen.angle / 2);
    pad('5', 0);
    CHECK(looks(VIEW_FREE, first.turn * DEGREES, first.tilt * DEGREES, true) && near(v->seen.height, high) && t->flat);
    robot_drag(r, mid_x, mid_y, mid_x + 50, mid_y, 3);
    CHECK(looks(VIEW_FREE, first.turn * DEGREES - 20, first.tilt * DEGREES, true) && still_at(v->pivot, mid_x, mid_y));
    pad('1', 0), pad('6', 0);
    CHECK(looks(VIEW_FREE, 15, 0, true));
    pad('5', 0);
    CHECK(looks(VIEW_FREE, 15, 0, false) && !t->flat && near(2 * v->seen.distance * tanf(v->seen.angle / 2), high));
    pad('1', 0);
    for (int i = 0; i < 6; i++) robot_keypad(r, '6', 0);   // faster than it glides
    robot_wait(r, 0.3f);
    CHECK(looks(VIEW_FREE, 90, 0, false));
    pad('8', 0), pad('4', 0), pad('2', 0), pad('2', 0);
    CHECK(looks(VIEW_FREE, 75, -15, false));
    pad('9', 0);
    CHECK(looks(VIEW_FREE, 255, -15, false));

    // With Ctrl they push, and + and - go nearer and back.
    pad('7', 0);
    CHECK(pixel(0, 0, 3, &x, &y));
    pad('4', UI_CTRL), pad('8', UI_CTRL);
    CHECK(still_at(P3(0, 0, 3), x + 32, y + 32) && t->from == VIEW_ABOVE);
    pad('6', UI_CTRL), pad('2', UI_CTRL);
    CHECK(still_at(P3(0, 0, 3), x, y));
    float tall = v->seen.height;
    pad('+', 0);
    CHECK(near(v->seen.height, tall / 1.2f));
    pad('-', 0);
    CHECK(near(v->seen.height, tall));

    // 0: what the game sees, and back. A point: who is chosen. Home: all of it, whoever is chosen.
    const Camera3D above = v->seen;
    pad('0', 0);
    CHECK(t->from == VIEW_GAME && v->seen.angle > 0);
    pad('0', 0);
    CHECK(t->from == VIEW_FREE);
    pad('7', 0);
    CHECK(memcmp(above.at, first.at, sizeof above.at) != 0);
    ed_choose(e, 1, false);
    pad('.', 0);
    CHECK(pixel(0, 0.8f, 3, &x, &y) && hypotf(x - mid_x, y - mid_y) < 30 && v->seen.height < tall / 2);
    robot_key(r, UK_HOME, 0), robot_wait(r, 0.3f);
    CHECK(v->seen.height > tall / 2 && chosen() == 1);

    // A field that is typed in keeps them, and so do the digits that are not on the pad.
    const Camera3D still = v->seen;
    robot_key(r, '1', 0), robot_key(r, '5', 0), robot_wait(r, 0.3f);
    CHECK(robot_press(r, "filter", 1));
    pad('1', 0), pad('5', 0);
    CHECK(memcmp(&still, &v->seen, sizeof still) == 0);
    CHECK(!ed_unsaved(e));
    end();
}

TEST(scene_works_upright) {                                // from the front one moves things to the side and up, and never into the depth
    if (!open_room("upright")) return;
    Editor *e = r->e;
    const Move *m = &v->move;
    pad('1', 0);
    ed_choose(e, 10, false), robot_key(r, 'f', 0), robot_wait(r, 0.3f);
    CHECK(looks(VIEW_FRONT, 0, 0, true));
    const float *at = world_thing(room(), 10)->at;
    CHECK(near3(at, 8, 0, 4));
    hold(P3(8.5f, 2, 5), P3(10.5f, 3, 5));
    CHECK(v->hand == HAND_HOLD && m->grab == GRAB_GROUND && strcmp(m->text, "x +2   z +1") == 0);
    let_go();
    CHECK(near3(at = world_thing(room(), 10)->at, 10, 1, 4));
    robot_key(r, UK_UP, 0), robot_key(r, UK_LEFT, 0), robot_key(r, UK_PAGE_UP, 0);
    CHECK(near3(at = world_thing(room(), 10)->at, 9.75f, 1.25f, 4.25f));

    // The square between the arrows does the same, and there is no arrow that points at the eye.
    float unit = metres_wide(9.75f, 1.25f, 4.25f);
    hold(P3(9.75f + 33 * unit, 1.25f + 33 * unit, 4.25f), P3(8.75f + 33 * unit, 2.25f + 33 * unit, 4.25f));
    CHECK(m->grab == GRAB_GROUND && m->by_handle && strcmp(m->text, "x -1   z +1") == 0);
    let_go();
    pad('3', 0);
    hold(P3(8.75f, 3, 4.25f), P3(8.75f, 3, 2.25f));
    CHECK(strcmp(m->text, "y +2") == 0);
    let_go();
    CHECK(near3(at = world_thing(room(), 10)->at, 8.75f, 2.25f, 2.25f));
    robot_key(r, UK_RIGHT, 0);                             // from the right, y goes to the right
    CHECK(near3(at = world_thing(room(), 10)->at, 8.75f, 2.25f, 2));
    pad('7', UI_CTRL);                                     // from below the arrows go as one sees them, too
    robot_key(r, UK_UP, 0);
    CHECK(near3(at = world_thing(room(), 10)->at, 8.75f, 2.25f, 2.25f));

    // Whatever comes into the room stands on the ground, under the mouse.
    pad('1', 0);
    robot_key(r, UK_HOME, 0), robot_wait(r, 0.3f);
    float x = 0, y = 0;
    CHECK(pixel(-6, 4, 0, &x, &y));
    CHECK(take_file("imp.lua", x, y));
    robot_button(r, 1, false, 1);
    const Thing *new_one = world_thing(room(), chosen());
    CHECK(new_one && strcmp(new_one->kind, "imp") == 0 && near(new_one->at[0], -6) && new_one->at[1] == 0 && fabsf(new_one->at[2]) < 12);
    for (int i = 0; i < 9; i++) robot_key(r, 'z', UI_CTRL);
    CHECK(near3(world_thing(room(), 10)->at, 8, 0, 4) && !ed_unsaved(e));

    // A side room: from the front as before, and from the right into the depth.
    if (!open_scene("scenes/cave.scene", SIDE_ROOM)) return;
    CHECK(ui_find("From the front", &(Rect){0}) && !ui_find("From above", &(Rect){0}));
    pad('3', 0);
    hold(P3(4, 2.5f, 0), P3(4, 3.5f, -1));
    CHECK(looks(VIEW_RIGHT, 90, 0, true));
    let_go();
    CHECK(near3(world_thing(room(), 1)->at, 4, 3, -1));
    end();
}

TEST(scene_the_axes_in_the_corner) {
    if (!open_room("axes")) return;
    Editor *e = r->e;
    const SceneTab *t = ed_scene(e);
    const float turn = v->seen.turn * DEGREES, tilt = v->seen.tilt * DEGREES;
    Rect at, again;
    CHECK(ui_find("the axes", &at));
    const float x = at.x + at.w / 2, y = at.y + at.h / 2;

    // A click on one of the ends looks from there, a second one from the other side. A drag turns, wherever it begins.
    CHECK(robot_press(r, "From the right (3)", 1)), robot_wait(r, 0.3f);
    CHECK(looks(VIEW_RIGHT, 90, 0, true));
    robot_click_at(r, x, y, 1), robot_wait(r, 0.3f);       // it is in the middle now
    CHECK(looks(VIEW_LEFT, -90, 0, true));
    CHECK(robot_press(r, "From above (7 on the number pad)", 1)), robot_wait(r, 0.3f);
    CHECK(looks(VIEW_ABOVE, 0, 90, true));
    robot_press(r, "Back to free view", 1), robot_wait(r, 0.3f);
    CHECK(looks(VIEW_FREE, turn, tilt, false));
    CHECK(ui_find("From the right (3)", &again));
    const float middle[3] = {v->seen.at[0], v->seen.at[1], v->seen.at[2]};
    robot_drag(r, again.x + 8, again.y + 8, again.x - 92, again.y + 8, 1);
    CHECK(looks(VIEW_FREE, turn + 40, tilt, false) && near3(v->seen.at, middle[0], middle[1], middle[2]));
    robot_click_at(r, x + 24, y - 34, 1), robot_wait(r, 0.3f);                                 // between the ends: nothing
    CHECK(looks(VIEW_FREE, turn + 40, tilt, false) && how_many() == 0);
    robot_drag(r, x, y, x - 50, y, 3);                     // the middle button and the wheel go through
    CHECK(looks(VIEW_FREE, turn + 60, tilt, false));

    // The buttons under it: nearer, push, perspective.
    float far = v->seen.distance;
    CHECK(ui_find("Drag up: nearer, down: farther (Wheel)", &at));
    robot_drag(r, at.x + 14, at.y + 14, at.x + 14, at.y - 100, 1);
    CHECK(v->seen.distance < far * 0.9f);
    CHECK(ui_find("Drag: push the picture (Shift + middle mouse)", &at));
    const float old[3] = {v->seen.at[0], v->seen.at[1], v->seen.at[2]};
    robot_drag(r, at.x + 14, at.y + 14, at.x - 100, at.y + 14, 1);
    CHECK(hypotf(v->seen.at[0] - old[0], v->seen.at[2] - old[2]) > 0.2f);
    CHECK(robot_press(r, "With perspective, or without (5 on the number pad)", 1));
    CHECK(t->flat && v->seen.angle == 0);
    CHECK(robot_press(r, "With perspective, or without (5 on the number pad)", 1));
    CHECK(!t->flat && v->seen.angle > 0 && how_many() == 0 && !ed_unsaved(e));

    // In every window it lies in the picture, or is not there. It never covers another widget.
    static const char *const OTHERS[] = {"From above", "As the game sees it", "Add", "How far one step goes"};
    for (int w = 640; w <= 1600; w += 120) {
        for (int h = 360; h <= 900; h += 90) {
            r->in.width = w, r->in.height = h;
            robot_frames(r, 3);
            if (!ui_find("the axes", &at) || !ui_find("room", &again)) continue;
            CHECK(at.x >= again.x && at.y >= again.y && at.x + at.w <= again.x + again.w && at.y + at.h <= again.y + again.h);
            for (size_t i = 0; i < sizeof OTHERS / sizeof *OTHERS; i++) {
                Rect o;
                if (ui_find(OTHERS[i], &o)) CHECK(o.x >= at.x + at.w || o.x + o.w <= at.x || o.y >= at.y + at.h || o.y + o.h <= at.y);
            }
        }
    }
    end();
}

// ---- moving, turning, scaling ----

TEST(scene_moves_turns_and_scales) {
    if (!open_room("moving")) return;
    Editor *e = r->e;
    const Move *m = &v->move;
    static char first[64 * 1024];
    ed_copy(first, sizeof first, tab_text());

    // The thing itself, over the ground: one press chooses and moves it.
    hold(P3(8, 3, 4), P3(10.1f, 3, 5.05f));
    CHECK(v->hand == HAND_HOLD && strcmp(m->text, "x +2   y -1") == 0);
    CHECK(near3(world_thing(room(), 10)->at, 10, 0, 5));
    CHECK(strcmp(tab_text(), first) == 0);                 // it is written when it is let go
    let_go();
    CHECK(chosen() == 10 && near3(world_thing(room(), 10)->at, 10, 0, 5) && strstr(tab_text(), "at = 10 -5 0"));
    robot_key(r, 'z', UI_CTRL);
    CHECK(near3(world_thing(room(), 10)->at, 8, 0, 4) && strcmp(tab_text(), first) == 0 && strstr(e->status, "moved box 10"));

    // Esc in the middle, and a hand that comes back: nothing has happened, not even a step to undo.
    hold(P3(8, 3, 4), P3(6, 3, 2));
    CHECK(!near3(world_thing(room(), 10)->at, 8, 0, 4));
    robot_key(r, UK_ESCAPE, 0);
    CHECK(near3(world_thing(room(), 10)->at, 8, 0, 4) && v->hand == HAND_FREE && chosen() == 10);
    robot_move(r, r->in.mouse_x / e->scale + 60, r->in.mouse_y / e->scale);
    let_go();
    hold(P3(8, 3, 4), P3(9, 3, 4));
    robot_move(r, r->in.mouse_x / e->scale - 40, r->in.mouse_y / e->scale);
    hold(P3(8, 3, 4), P3(8.05f, 3, 4.05f));
    let_go();
    CHECK(strcmp(tab_text(), first) == 0 && !ed_unsaved(e));

    // Ctrl: no steps. The mouse is where it is to a few centimetres.
    r->in.mods = UI_CTRL;
    robot_key(r, UK_ESCAPE, 0);
    hold(P3(8, 3, 4), P3(9.1f, 3, 4.57f));
    let_go();
    r->in.mods = 0;
    const float *at = world_thing(room(), 10)->at;
    CHECK(fabsf(at[0] - 9.1f) < 0.05f && fabsf(at[2] - 4.57f) < 0.05f && fmodf(at[0], 0.25f) != 0);
    robot_key(r, 'z', UI_CTRL);

    // The arrows, and the square between them.
    ed_choose(e, 10, false);
    hold(P3(10.5f, 0, 4), P3(12.4f, 0, 4));
    CHECK(m->grab == GRAB_X && strcmp(m->text, "x +2") == 0);
    let_go();
    float unit = metres_wide(10, 0, 4);                    // the one that points up by its head: in the middle of the pillar it is the pillar that is meant
    hold(P3(10, 88 * unit, 4), P3(10, 88 * unit + 1.05f, 4));
    CHECK(m->grab == GRAB_Z);
    let_go();
    CHECK(near3(world_thing(room(), 10)->at, 10, 1, 4));
    hold(P3(10, 1, 1.5f), P3(10, 1, 0));                   // the one that goes away from the eye
    CHECK(m->grab == GRAB_Y);
    let_go();
    CHECK(near3(world_thing(room(), 10)->at, 10, 1, 2.5f));
    unit = metres_wide(10, 1, 2.5f);
    hold(P3(10 + 33 * unit, 1, 2.5f - 33 * unit), P3(9 + 33 * unit, 1, 4.5f - 33 * unit));
    CHECK(m->grab == GRAB_GROUND && m->by_handle);
    let_go();
    CHECK(near3(world_thing(room(), 10)->at, 9, 1, 4.5f));
    for (int i = 0; i < 4; i++) robot_key(r, 'z', UI_CTRL);
    CHECK(strcmp(tab_text(), first) == 0);

    // The ring: in steps, and further than half a turn.
    take_tool(TOOL_TURN);
    unit = metres_wide(8, 0, 4) * 74;
    float x = 0, y = 0, dx, dz;
    hold(P3(8, 0, 4 + unit), P3(8 + unit * 0.766f, 0, 4 + unit * 0.643f));                       // 50 degrees
    CHECK(m->grab == GRAB_RING && world_thing(room(), 10)->turn == 45);
    for (int i = 60; i <= 300; i += 10) {
        world_direction((float)i, &dx, &dz);
        CHECK(pixel(8 + dx * unit, 0, 4 + dz * unit, &x, &y));
        robot_move(r, x, y);
    }
    CHECK(strcmp(m->text, "turn +300\xC2\xB0") == 0);
    let_go();
    CHECK(world_thing(room(), 10)->turn == -60 && near3(world_thing(room(), 10)->at, 8, 0, 4));

    // The cubes, along its own axes; and the one in the middle.
    robot_key(r, 'z', UI_CTRL);
    take_tool(TOOL_SCALE);
    unit = metres_wide(8, 0, 4) * 86;
    hold(P3(8 + unit, 0, 4), P3(8 + unit * 1.52f, 0, 4));
    CHECK(m->grab == GRAB_X && strcmp(m->text, "x 2.25") == 0);
    let_go();
    CHECK(near3(world_thing(room(), 10)->scale, 2.25f, 3, 1.5f));
    CHECK(pixel(8, 0, 4, &x, &y));
    robot_drag(r, x, y, x + 100, y, 1);
    CHECK(near3(world_thing(room(), 10)->scale, 4.5f, 6, 3));
    robot_key(r, 'z', UI_CTRL), robot_key(r, 'z', UI_CTRL);
    CHECK(strcmp(tab_text(), first) == 0);

    // Several, around their middle.
    ed_choose(e, 0, false);
    for (uint32_t id = 7; id <= 10; id++) ed_choose(e, id, true);
    take_tool(TOOL_TURN);
    unit = metres_wide(0, 0, 0) * 74;
    hold(P3(0, 0, unit), P3(unit, 0, 0.02f));
    let_go();
    CHECK(near3(world_thing(room(), 7)->at, -4, 0, 8) && near3(world_thing(room(), 10)->at, 4, 0, -8) && world_thing(room(), 8)->turn == 90);
    take_tool(TOOL_SCALE);
    CHECK(pixel(0, 0, 0, &x, &y));
    robot_drag(r, x, y, x - 50, y, 1);
    CHECK(near3(world_thing(room(), 7)->at, -2, 0, 4) && near3(world_thing(room(), 7)->scale, 0.75f, 1.5f, 0.75f));
    take_tool(TOOL_MOVE);
    robot_key(r, UK_RIGHT, 0), robot_key(r, UK_UP, 0), robot_key(r, UK_PAGE_UP, 0);
    CHECK(near3(world_thing(room(), 7)->at, -1.75f, 0.25f, 3.75f) && how_many() == 4);
    for (int i = 0; i < 5; i++) robot_key(r, 'z', UI_CTRL);
    CHECK(strcmp(tab_text(), first) == 0 && how_many() == 4);

    // Arrow keys follow the eye: with the camera on the right, up is to the left.
    ed_scene(e)->camera.turn = 1.5f;
    robot_frames(r, 2);
    ed_choose(e, 10, false);
    robot_key(r, UK_UP, 0);
    CHECK(near3(world_thing(room(), 10)->at, 7.75f, 0, 4));
    robot_key(r, UK_RIGHT, 0);
    CHECK(near3(world_thing(room(), 10)->at, 7.75f, 0, 3.75f));
    for (int i = 0; i < 2; i++) robot_key(r, 'z', UI_CTRL);

    // One that hangs on another, turned and scaled: it goes where the mouse goes, and the file has the way from its parent.
    if (!open_scene("scenes/family.scene", "qge scene 2\n\n[thing]\nid = 4\nmodel = box\nat = 1 -1 0\nturn = 90\nscale = 2 1 1\n\n[thing]\nid = 7\nparent = 4\nmodel = sphere\nat = 1 0 0\n")) return;
    CHECK(near3(room()->bodies[1].at, 1, 0, -1));
    ed_choose(e, 7, false);
    unit = metres_wide(1, 0, -1);
    hold(P3(1 + 50 * unit, 0, -1), P3(3 + 50 * unit, 0, -1));
    let_go();
    CHECK(near3(room()->bodies[1].at, 3, 0, -1) && near3(room()->things[1].at, 1, 0, 2) && near3(room()->things[0].at, 1, 0, 1));
    ed_choose(e, 4, true);                                 // both are chosen: the child comes along once and not twice
    robot_key(r, UK_RIGHT, 0);
    CHECK(near3(room()->bodies[1].at, 3.25f, 0, -1) && near3(room()->things[1].at, 1, 0, 2));

    // The size of a step can be changed, switched off, and is still so tomorrow.
    robot_press(r, "How far one step goes", 1);
    robot_frames(r, 2);
    robot_press(r, "snap metres", 1);
    robot_frames(r, 2);
    robot_key(r, 'a', UI_CTRL);
    robot_type(r, "0.5\n");
    robot_key(r, UK_ESCAPE, 0);
    ed_choose(e, 4, false);
    robot_key(r, UK_LEFT, 0);
    CHECK(near3(room()->things[0].at, 0.75f, 0, 1));
    robot_key(r, 'n', 0);
    CHECK(!e->snap && e->snap_by == 0.5f);
    robot_key(r, 's', UI_CTRL | UI_SHIFT);
    editor_close(e);
    if (!open_editor()) return;
    CHECK(!r->e->snap && r->e->snap_by == 0.5f && r->e->snap_turn == 15);
    end();
}

// ---- adding, copying, hanging, naming ----
static void add_by_name(const char *letters) {             // Shift+A, a few letters, Enter
    robot_key(r, 'a', UI_SHIFT);
    robot_frames(r, 2);
    robot_type(r, letters);
    robot_key(r, UK_ENTER, 0);
    robot_frames(r, 2);
}
static void drag_row(const char *name, const char *onto) { // in the tree. onto NULL: out of its family
    Rect a = {0}, b = {0};
    CHECK(ui_find(name, &a));
    robot_move(r, a.x + 60, a.y + a.h * 0.5f);
    robot_button(r, 1, true, 1);
    robot_move(r, a.x + 66, a.y + a.h * 0.5f + 5);
    robot_frames(r, 2);
    CHECK(ui_find(onto ? onto : "On its own in the room", &b));
    robot_move(r, b.x + 40, b.y + b.h * 0.5f);
    robot_button(r, 1, false, 1);
    robot_frames(r, 2);
}

// ---- G, R, S and Shift+D, as in Blender ----
static void go(const float from[3], const float to[3]) {   // no button is held, and it does not matter where the mouse is: only how far it goes
    float x0 = 0, y0 = 0, x1 = 0, y1 = 0;
    CHECK(pixel(from[0], from[1], from[2], &x0, &y0) && pixel(to[0], to[1], to[2], &x1, &y1));
    const float x = r->in.mouse_x / r->e->scale, y = r->in.mouse_y / r->e->scale;
    for (int i = 1; i <= 4; i++) robot_move(r, x + (x1 - x0) * (float)i / 4, y + (y1 - y0) * (float)i / 4);
}
static void go_round(float x, float y, float from, float to, float far) {                        // the mouse around a place on the screen: degrees against the clock, 0 is on the right
    for (int i = 0; i <= 8; i++) {
        const float a = (from + (to - from) * (float)i / 8) * 0.017453293f;
        robot_move(r, x + far * cosf(a), y - far * sinf(a));
    }
}
static void press_and_let_go(uint8_t button) { robot_button(r, button, true, 1), robot_button(r, button, false, 1), robot_frame(r); }
static void keys_of(const char *text) { for (; *text; text++) robot_key(r, (uint16_t)*text, 0); }
static const Thing *thing(uint32_t id) { return world_thing(room(), id); }

TEST(scene_moves_by_keys) {
    if (!open_room("G and X")) return;
    Editor *e = r->e;
    const Move *m = &v->move;
    static char first[64 * 1024], text[64 * 1024];
    float x = 0, y = 0;
    ed_copy(first, sizeof first, tab_text());

    // Nobody is chosen: nothing begins, and it is said what is missing.
    robot_move(r, v->shown.x + 200, v->shown.y + 150);
    robot_key(r, 'g', 0);
    CHECK(!ed_by_keys(e) && strstr(e->status, "Choose something first"));

    // It goes with the mouse, without a button and wherever that is. A click ends it, chooses nobody else, and is one step.
    ed_choose(e, 10, false);
    robot_key(r, 'g', 0);
    CHECK(ed_by_keys(e) && strcmp(m->text, "+0") == 0 && v->hand == HAND_HOLD);
    go(P3(8, 0, 4), P3(10.1f, 0, 5.05f));
    CHECK(strcmp(m->text, "x +2   y -1") == 0 && near3(thing(10)->at, 10, 0, 5) && strcmp(tab_text(), first) == 0);
    const uint32_t before = steps();
    press_and_let_go(1);
    CHECK(!ed_by_keys(e) && v->hand == HAND_FREE && chosen() == 10 && steps() == before + 1);
    CHECK(near3(thing(10)->at, 10, 0, 5) && strstr(tab_text(), "at = 10 -5 0") && strcmp(e->status, "Moved box 10") == 0);
    go(P3(8, 0, 4), P3(6, 0, 4));
    CHECK(near3(thing(10)->at, 10, 0, 5));                 // it is let go
    robot_key(r, 'z', UI_CTRL);
    CHECK(strcmp(tab_text(), first) == 0 && chosen() == 10);

    // Thought better of it, with Esc and with the right button: no step, no menu. Neither is a move that ends where it began.
    for (int way = 0; way < 4; way++) {
        const uint32_t had = steps();
        robot_key(r, 'g', 0);
        go(P3(8, 0, 4), P3(5, 0, 2));
        if (way < 2) CHECK(!near3(thing(10)->at, 8, 0, 4));
        if (way == 0) robot_key(r, UK_ESCAPE, 0);
        if (way == 1) press_and_let_go(2);
        if (way >= 2) go(P3(5, 0, 2), P3(8, 0, 4));
        if (way == 2) press_and_let_go(1);
        if (way == 3) robot_key(r, UK_ENTER, 0);
        CHECK(near3(thing(10)->at, 8, 0, 4) && chosen() == 10 && steps() == had && strcmp(tab_text(), first) == 0 && !ed_by_keys(e));
        CHECK(!ui_is_open("thing menu") && !ui_wants_keys());
    }

    // X: along that axis of the room only. Z: up. With Shift: everything but that. The same key again: its own, and then free.
    robot_key(r, 'g', 0), robot_key(r, 'x', 0);
    CHECK(room()->count == 16 && m->lock == LOCK_ROOM && m->axes == 1 && strcmp(m->text, "x +0") == 0);                   // and nobody was deleted
    go(P3(8, 0, 4), P3(10, 0, 5));
    CHECK(near(thing(10)->at[1], 0) && near(thing(10)->at[2], 4) && thing(10)->at[0] > 9.4f);
    robot_key(r, 'z', 0);
    CHECK(m->axes == 2 && near(thing(10)->at[0], 8) && near(thing(10)->at[2], 4) && thing(10)->at[1] < 0);
    robot_key(r, 'y', UI_SHIFT);
    CHECK(m->axes == 3 && near(thing(10)->at[2], 4) && !near(thing(10)->at[0], 8) && !near(thing(10)->at[1], 0));
    robot_key(r, 'y', UI_SHIFT);
    CHECK_EQ(m->lock, LOCK_OWN);
    robot_key(r, 'y', UI_SHIFT);
    CHECK(m->lock == LOCK_NONE && m->axes == 5 && near3(thing(10)->at, 10, 0, 5));
    robot_key(r, 'x', 0), robot_key(r, 'c', 0);
    CHECK(m->lock == LOCK_NONE && near3(thing(10)->at, 10, 0, 5));
    press_and_let_go(3);                                   // the middle button: the axis along which it went
    CHECK(m->lock == LOCK_ROOM && m->axes == 1 && near(thing(10)->at[2], 4) && thing(10)->at[0] > 9.4f);
    press_and_let_go(3);
    CHECK(m->lock == LOCK_NONE && near3(thing(10)->at, 10, 0, 5));
    robot_key(r, UK_ESCAPE, 0);

    // Numbers are exact, and not on the grid. The number pad has them, too, and Backspace and - do what they say.
    robot_key(r, 'g', 0), keys_of("x1.237");
    CHECK(near3(thing(10)->at, 9.237f, 0, 4) && strcmp(m->text, "x 1.237| m") == 0);
    robot_key(r, '-', 0);
    CHECK(near3(thing(10)->at, 6.763f, 0, 4) && strcmp(m->typed, "-1.237") == 0);
    robot_key(r, '-', 0), robot_key(r, UK_BACKSPACE, 0), robot_key(r, UK_BACKSPACE, 0);
    CHECK(near3(thing(10)->at, 9.2f, 0, 4) && strcmp(m->typed, "1.2") == 0);
    go(P3(8, 0, 4), P3(2, 0, 2));
    CHECK(near3(thing(10)->at, 9.2f, 0, 4));               // the mouse has nothing to say now
    robot_key(r, 'y', 0);                                  // away from the eye
    CHECK(near3(thing(10)->at, 8, 0, 2.8f));
    robot_keypad(r, '5', 0), robot_key(r, UK_ENTER, 0);
    CHECK(near3(thing(10)->at, 8, 0, 2.75f) && !ed_by_keys(e) && v->hand == HAND_FREE && !ui_wants_keys());
    robot_key(r, 'z', UI_CTRL);
    robot_key(r, 'g', 0), keys_of("z123456789012");        // more than there is room for, and further than a room goes
    CHECK(thing(10)->at[1] == WORLD_FAR);
    robot_key(r, UK_ESCAPE, 0);
    robot_key(r, 'g', 0), keys_of("-.");
    CHECK(near3(thing(10)->at, 8, 0, 4));                  // not a number yet
    robot_key(r, UK_ENTER, 0);
    CHECK(strcmp(tab_text(), first) == 0);

    // G and X in the same frame, as after a short stop of the program: that is an axis. X and G: gone, and then nobody is there.
    robot_event(r, EVENT_KEY)->key = 'g', robot_event(r, EVENT_KEY)->key = 'x', robot_event(r, EVENT_KEY)->key = '2', robot_event(r, EVENT_KEY)->key = UK_ENTER;
    robot_frame(r);
    CHECK(near3(thing(10)->at, 10, 0, 4) && !ed_by_keys(e));
    robot_key(r, 'z', UI_CTRL);
    robot_event(r, EVENT_KEY)->key = 'x', robot_event(r, EVENT_KEY)->key = 'g';
    robot_frame(r);
    CHECK(!thing(10) && !ed_by_keys(e) && strcmp(e->status, "Choose something first, then G moves it, R turns it and S scales it") == 0);
    robot_key(r, 'z', UI_CTRL);
    CHECK(thing(10) && chosen() == 10 && strcmp(tab_text(), first) == 0);

    // While it goes, the mouse is nobody else's: a click on a button ends the move, and presses nothing. The wheel does nothing.
    Rect play, row;
    CHECK(ui_find("Play", &play) && ui_find("box 9", &row));
    const Camera3D camera = ed_scene(e)->camera;
    robot_key(r, 'g', 0), keys_of("x1");
    robot_move(r, play.x + 10, play.y + 10);
    robot_event(r, EVENT_WHEEL)->y = 1;
    press_and_let_go(1);
    CHECK(!e->play.on && !ed_by_keys(e) && near3(thing(10)->at, 9, 0, 4) && memcmp(&camera, &ed_scene(e)->camera, sizeof camera) == 0);
    robot_key(r, 'g', 0), keys_of("x1");
    robot_move(r, row.x + 40, row.y + 10);
    press_and_let_go(1);
    CHECK(chosen() == 10 && near3(thing(10)->at, 10, 0, 4));
    robot_key(r, 'z', UI_CTRL), robot_key(r, 'z', UI_CTRL);
    CHECK(strcmp(tab_text(), first) == 0);

    // What takes the screen away, or writes the file, takes it as it is.
    robot_key(r, 'g', 0), keys_of("x1");
    robot_key(r, 'z', UI_CTRL);                            // nothing is there to be undone yet
    CHECK(ed_by_keys(e) && near3(thing(10)->at, 9, 0, 4));
    robot_key(r, 's', UI_CTRL);
    CHECK(!ed_by_keys(e) && near3(thing(10)->at, 9, 0, 4) && !ed_unsaved(e) && strstr(file_text("scenes/arena.scene"), "at = 9 -4 0"));
    robot_key(r, 'g', 0), keys_of("y-1");
    robot_key(r, UK_F12, 0), robot_frames(r, 2);
    CHECK(e->ask == ASK_KEYS && !ed_by_keys(e) && near3(thing(10)->at, 9, 0, 5));
    robot_key(r, UK_ESCAPE, 0), robot_frame(r);
    robot_key(r, 'g', 0), keys_of("y-1");
    robot_key(r, UK_F1 + 2, 0), robot_key(r, UK_F1, 0), robot_frames(r, 2);
    CHECK(!ed_by_keys(e) && near3(thing(10)->at, 9, 0, 6));
    robot_key(r, 'g', 0), keys_of("y-1");
    robot_key(r, UK_F1 + 4, 0);
    robot_frames(r, 5);
    CHECK(e->play.on && !ed_by_keys(e) && strstr(file_text("scenes/arena.scene"), "at = 9 -7 0"));
    robot_key(r, UK_F1 + 7, 0), robot_key(r, UK_F1, 0), robot_frames(r, 2);
    for (int i = 0; i < 4; i++) robot_key(r, 'z', UI_CTRL);
    CHECK(strcmp(tab_text(), first) == 0);

    // Shift: a tenth of the way and of the step. Ctrl: the other way round. N and Shift+Tab: the magnet.
    ed_choose(e, 0, false), ed_choose(e, 10, false);
    robot_key(r, 'g', 0);
    r->in.mods = UI_SHIFT;
    go(P3(8, 0, 4), P3(11.2f, 0, 4));
    CHECK(near3(thing(10)->at, 8.325f, 0, 4));
    r->in.mods = UI_CTRL;
    go(P3(8, 0, 4), P3(8.11f, 0, 4));
    CHECK(fabsf(thing(10)->at[0] - 8.43f) < 0.03f && fmodf(thing(10)->at[0], 0.025f) != 0);
    r->in.mods = 0;
    robot_frame(r);
    CHECK(near3(thing(10)->at, 8.5f, 0, 4));
    robot_key(r, UK_TAB, UI_SHIFT);
    CHECK(!e->snap && fabsf(thing(10)->at[0] - 8.43f) < 0.03f);
    r->in.mods = UI_CTRL;
    robot_frame(r);
    CHECK(near3(thing(10)->at, 8.5f, 0, 4));
    r->in.mods = 0;
    robot_key(r, 'n', 0);
    CHECK(e->snap);
    robot_key(r, UK_ESCAPE, 0);

    // Several, and one that hangs on another: that one comes along by itself.
    ed_choose(e, 0, false);
    for (uint32_t id = 7; id <= 10; id++) ed_choose(e, id, true);
    robot_key(r, 'g', 0), keys_of("y2"), robot_key(r, ' ', 0);
    CHECK(near3(thing(7)->at, -8, 0, -6) && near3(thing(10)->at, 8, 0, 2) && strcmp(e->status, "Moved 4 things") == 0 && how_many() == 4);
    robot_key(r, 'z', UI_CTRL);

    // Behind the eye nothing can be pulled.
    ed_scene(e)->camera = (Camera3D){.at = {30, 2, 40}, .distance = 4, .turn = 3.1f, .tilt = 0.2f, .angle = 0.6f};
    robot_frames(r, 2);
    CHECK(!pixel(0, 0, 0, &x, &y));
    robot_key(r, 'g', 0);
    CHECK(!ed_by_keys(e) && strstr(e->status, "behind you") && strcmp(tab_text(), first) == 0);
    robot_key(r, 'd', UI_SHIFT);
    CHECK(!ed_by_keys(e) && room()->count == 20 && how_many() == 4);                             // then the copies stand beside the first ones
    robot_key(r, 'z', UI_CTRL);
    ed_copy(text, sizeof text, tab_text());
    CHECK(strcmp(text, first) == 0);
    end();
}

TEST(scene_turns_and_scales_by_keys) {
    if (!open_room("R and S")) return;
    Editor *e = r->e;
    const Move *m = &v->move;
    static char first[64 * 1024];
    float x = 0, y = 0;
    ed_copy(first, sizeof first, tab_text());
    ed_choose(e, 10, false);
    robot_key(r, UK_F1, 0);

    // On the ground it turns as the mouse goes round, from wherever that begins, and further than half a turn.
    CHECK(pixel(8, 0, 4, &x, &y));
    robot_move(r, x + 80, y);
    robot_key(r, 'r', 0);
    CHECK(m->how == TOOL_TURN && strcmp(m->text, "turn +0\xC2\xB0") == 0);
    go_round(x, y, 0, 92, 80);
    CHECK(thing(10)->turn == 90 && strcmp(m->text, "turn +90\xC2\xB0") == 0);
    go_round(x, y, 92, 301, 60);
    CHECK(strcmp(m->text, "turn +300\xC2\xB0") == 0 && thing(10)->turn == -60 && near3(thing(10)->at, 8, 0, 4));
    press_and_let_go(1);
    CHECK(strcmp(e->status, "Turned box 10") == 0);
    robot_key(r, 'z', UI_CTRL);

    // Around an axis, and by a number.
    robot_key(r, 'r', 0), keys_of("x30");
    CHECK(thing(10)->pitch == 30 && thing(10)->turn == 0 && thing(10)->roll == 0 && strcmp(m->text, "x 30|\xC2\xB0") == 0);
    robot_key(r, 'y', UI_SHIFT);
    CHECK(thing(10)->pitch == 0 && thing(10)->roll == -30);                                      // the other way round than its roll, for y points away
    robot_key(r, 'z', 0), robot_key(r, '-', 0), robot_key(r, UK_ENTER, 0);
    CHECK(thing(10)->turn == -30 && thing(10)->pitch == 0 && thing(10)->roll == 0 && !strstr(tab_text(), "\npitch") && !strstr(tab_text(), "\nroll"));   // no lines for what was only tried
    robot_key(r, 'z', UI_CTRL);

    // Any lean, around any axis of the room or its own: what one sees goes exactly around it, also on one that leans itself.
    if (!open_scene("scenes/lean.scene", "qge scene 2\n\n[thing]\nid = 1\nmodel = box\nat = 0 0 1\nturn = 25\npitch = 20\nscale = 2 1 1\n\n[thing]\nid = 2\nmodel = box\nat = 3 -1 0\nturn = 45\n\n[thing]\nid = 3\nparent = 1\nmodel = box\nat = 0 0 1\nturn = 10\nroll = 35\n")) return;
    Pcg32 random;
    pcg32_seed(&random, 7, 11);
    for (int round = 0; round < 60; round++) {
        const uint32_t id = 2 + pcg32_below(&random, 2);
        const int axis = (int)pcg32_below(&random, 3), by = (int)pcg32_below(&random, 330) - 165;
        const bool own = pcg32_below(&random, 2) == 1;
        ed_choose(e, 0, false), ed_choose(e, id, false);
        const Place3D was = room_place(room(), world_index(room(), id), NULL, 1);
        const float had = thing(id)->turn;
        robot_key(r, 'r', 0), robot_key(r, (uint16_t)('x' + axis), 0);
        if (own) robot_key(r, (uint16_t)('x' + axis), 0);
        char number[8];
        ed_text(number, sizeof number, "%d", by < 0 ? -by : by);
        keys_of(number);
        if (by < 0) robot_key(r, '-', 0);
        robot_key(r, UK_ENTER, 0);
        const Place3D is = room_place(room(), world_index(room(), id), NULL, 1);
        const int in = axis == 0 ? 0 : 3 - axis;             // y is the third here, and points the other way
        const float side = axis == 1 ? -1.0f : 1.0f;
        float way[3] = {0}, far = 0;
        way[in] = side;
        if (own) for (int i = 0; i < 3; i++) way[i] = side * was.m[4 * i + in], far += way[i] * way[i];
        for (int i = 0; own && i < 3; i++) way[i] /= sqrtf(far);
        const float c = cosf((float)by * 0.017453293f), s = sinf((float)by * 0.017453293f);
        for (int k = 0; k < 3; k++) {                      // every side of it, by the formula of Rodrigues
            const float a[3] = {was.m[k], was.m[4 + k], was.m[8 + k]}, along = (a[0] * way[0] + a[1] * way[1] + a[2] * way[2]) * (1 - c);
            for (int i = 0; i < 3; i++) {
                const int p = (i + 1) % 3, q = (i + 2) % 3;
                CHECK(fabsf(is.m[4 * i + k] - (a[i] * c + (way[p] * a[q] - way[q] * a[p]) * s + way[i] * along)) < 0.003f);
            }
        }
        if (axis != 2 && !own && id == 2 && round == 0) CHECK(fabsf(thing(id)->turn - had) <= 180);
    }
    ed_visit(e, "scenes/arena.scene"), robot_frames(r, 3);

    // Several turn around their middle, and each with it.
    ed_choose(e, 0, false);
    for (uint32_t id = 7; id <= 10; id++) ed_choose(e, id, true);
    robot_key(r, 'r', 0), keys_of("90"), robot_key(r, UK_ENTER, 0);
    CHECK(near3(thing(7)->at, -4, 0, 8) && near3(thing(10)->at, 4, 0, -8) && thing(8)->turn == 90 && strcmp(e->status, "Turned 4 things") == 0);
    robot_key(r, 'z', UI_CTRL);
    robot_key(r, 's', 0), keys_of(".5"), robot_key(r, UK_ENTER, 0);
    CHECK(near3(thing(7)->at, -4, 0, -2) && near3(thing(7)->scale, 0.75f, 1.5f, 0.75f) && strcmp(e->status, "Scaled 4 things") == 0);
    robot_key(r, 'z', UI_CTRL);
    robot_key(r, 's', 0), keys_of("x2"), robot_key(r, UK_ENTER, 0);
    CHECK(near3(thing(7)->at, -16, 0, -4) && near3(thing(7)->scale, 3, 3, 1.5f));
    robot_key(r, 'z', UI_CTRL);
    robot_key(r, 's', 0), keys_of("xx2"), robot_key(r, UK_ENTER, 0);
    CHECK(near3(thing(7)->at, -8, 0, -4) && near3(thing(7)->scale, 3, 3, 1.5f));                 // each on its own: they stay where they are
    robot_key(r, 'z', UI_CTRL);
    CHECK(strcmp(tab_text(), first) == 0);

    // One is scaled by the way to its middle; along an axis its size is on the grid.
    ed_choose(e, 10, false);
    CHECK(pixel(8, 0, 4, &x, &y));
    robot_move(r, x, y + 100);
    robot_key(r, 's', 0);
    robot_move(r, x, y + 151);
    CHECK(near3(thing(10)->scale, 2.25f, 4.5f, 2.25f) && strcmp(m->text, "150 %") == 0 && near3(thing(10)->at, 8, 0, 4));
    robot_key(r, 'z', UI_SHIFT), robot_frame(r);           // the steps are fine ones until Shift is let go
    CHECK(near3(thing(10)->scale, 2.25f, 3, 2.25f) && strcmp(m->text, "x, y 150 %") == 0);
    robot_key(r, 'z', 0);
    CHECK(near3(thing(10)->scale, 1.5f, 4.5f, 1.5f) && strcmp(m->text, "z 4.5") == 0);
    robot_key(r, 'z', 0);
    CHECK(m->lock == LOCK_NONE && near3(thing(10)->scale, 2.25f, 4.5f, 2.25f));
    robot_key(r, '0', 0);
    CHECK(thing(10)->scale[0] > 0);                        // not to nothing
    robot_key(r, UK_BACKSPACE, 0), robot_key(r, '-', 0), robot_key(r, '.', 0);
    CHECK(strcmp(m->typed, ".") == 0 && near3(thing(10)->scale, 1.5f, 3, 1.5f));                 // a number that is not one yet: as it was
    robot_key(r, UK_BACKSPACE, 0);

    // Another key on the way: from the beginning, in the other manner.
    robot_key(r, 'g', 0);
    CHECK(m->how == TOOL_MOVE && near3(thing(10)->scale, 1.5f, 3, 1.5f) && ed_by_keys(e));
    keys_of("x1"), robot_key(r, 'r', 0);
    CHECK(m->how == TOOL_TURN && near3(thing(10)->at, 8, 0, 4) && !m->typed[0]);
    keys_of("45"), robot_key(r, UK_ENTER, 0);
    CHECK(thing(10)->turn == 45 && near3(thing(10)->at, 8, 0, 4) && strcmp(e->status, "Turned box 10") == 0);
    // Its own axes, now that they are others than those of the room.
    robot_key(r, 'g', 0), keys_of("yy-2"), robot_key(r, UK_ENTER, 0);
    CHECK(near3(thing(10)->at, 9.414f, 0, 5.414f));
    robot_key(r, 'z', UI_CTRL), robot_key(r, 'z', UI_CTRL);
    CHECK(strcmp(tab_text(), first) == 0);

    // Beside the eye, a million units outside of the picture: the dots from there to the mouse leave room for everything else.
    for (int k = 0; k < 3; k++) {
        ed_scene(e)->camera = (Camera3D){.at = {0, 0.5f, 4 + 0.0005f * (float)(k + 1) - 20}, .distance = 20, .turn = 0, .tilt = 0, .angle = 0.6f};
        robot_frames(r, 2);
        robot_key(r, k == 1 ? 's' : 'r', 0);
        CHECK(ed_by_keys(e) && fabsf(m->spot[0]) > 200000 && e->list.refused == 0);
        robot_key(r, UK_ESCAPE, 0);
    }
    CHECK(strcmp(tab_text(), first) == 0);

    // Upright views: to the side and up. At the height of the eyes the ground is a line, and it goes up there, too.
    ed_view_from(e, VIEW_RIGHT), robot_wait(r, 0.5f);
    robot_key(r, 'g', 0);
    CHECK_EQ(m->axes, 6);
    go(P3(8, 0, 4), P3(8, 2, 1));
    robot_key(r, UK_ENTER, 0);
    CHECK(near3(thing(10)->at, 8, 2, 1));
    robot_key(r, 'r', 0), keys_of("15"), robot_key(r, UK_ENTER, 0);
    CHECK(thing(10)->pitch == 15 && thing(10)->turn == 0);
    robot_key(r, 'z', UI_CTRL), robot_key(r, 'z', UI_CTRL);
    ed_scene(e)->from = VIEW_FREE;
    ed_scene(e)->camera = (Camera3D){.at = {0, 0.5f, 0}, .distance = 20, .turn = 0, .tilt = 0.02f, .angle = 0.6f};
    robot_frames(r, 2);
    robot_key(r, 'g', 0);
    CHECK_EQ(m->axes, 3);
    go(P3(8, 0, 4), P3(7, 1, 4));
    CHECK(near3(thing(10)->at, 7, 1, 4));
    robot_key(r, 'y', 0);                                  // it points at the eye: up is away
    CHECK(near(thing(10)->at[0], 8) && near(thing(10)->at[1], 0) && thing(10)->at[2] < 3.6f);
    robot_key(r, UK_ESCAPE, 0);
    CHECK(strcmp(tab_text(), first) == 0);

    // In a side room everything is on the wall, and it turns there.
    if (!open_scene("scenes/wall.scene", SIDE_ROOM)) return;
    ed_choose(e, 1, false);
    robot_key(r, 'g', 0);
    CHECK_EQ(m->axes, 3);
    go(P3(4, 2, 0), P3(6, 4, 0));
    robot_key(r, UK_ENTER, 0);
    CHECK(near3(thing(1)->at, 6, 4, 0));
    robot_key(r, 'r', 0), keys_of("30"), robot_key(r, UK_ENTER, 0);
    CHECK(thing(1)->roll == 30 && thing(1)->turn == 0);
    end();
}

TEST(scene_duplicates_deletes_and_resets_by_keys) {
    if (!open_room("Shift and D")) return;
    Editor *e = r->e;
    const Move *m = &v->move;
    static char first[64 * 1024];
    ed_copy(first, sizeof first, tab_text());
    robot_move(r, v->shown.x + 200, v->shown.y + 150);

    // The copy goes with the mouse, and all of it is one step.
    ed_choose(e, 10, false);
    robot_key(r, 'd', UI_SHIFT);
    const uint32_t copy = chosen();
    CHECK(ed_by_keys(e) && room()->count == 17 && copy != 10 && near3(thing(copy)->at, 8, 0, 4) && strcmp(tab_text(), first) == 0);
    const uint32_t before = steps();
    go(P3(8, 0, 4), P3(8, 0, 1));
    press_and_let_go(1);
    CHECK(chosen() == copy && near3(thing(copy)->at, 8, 0, 1) && near3(thing(10)->at, 8, 0, 4) && steps() == before + 1 && strcmp(e->status, "Duplicated box 10") == 0);
    robot_key(r, 'z', UI_CTRL);
    CHECK(strcmp(tab_text(), first) == 0 && chosen() == 10);

    // Along an axis and by a number, turned instead of moved, and given up: then the copy stays where the first one is, and it is said.
    robot_key(r, 'd', UI_SHIFT), keys_of("x2"), robot_key(r, UK_ENTER, 0);
    CHECK(room()->count == 17 && near3(thing(chosen())->at, 10, 0, 4));
    robot_key(r, 'z', UI_CTRL);
    robot_key(r, 'd', UI_SHIFT), robot_key(r, 'r', 0), keys_of("90"), robot_key(r, UK_ENTER, 0);
    CHECK(room()->count == 17 && thing(chosen())->turn == 90 && near3(thing(chosen())->at, 8, 0, 4) && strcmp(e->status, "Duplicated box 10") == 0);
    robot_key(r, 'z', UI_CTRL);
    robot_key(r, 'd', UI_SHIFT);
    go(P3(8, 0, 4), P3(8, 0, 1));
    robot_key(r, UK_ESCAPE, 0);
    CHECK(!ed_by_keys(e) && room()->count == 17 && chosen() != 10 && near3(thing(chosen())->at, 8, 0, 4) && strstr(e->status, "exactly where the first one is"));
    robot_key(r, 'z', UI_CTRL);
    robot_key(r, 'd', UI_SHIFT), press_and_let_go(1);      // the same without a move
    CHECK(room()->count == 17 && !m->grab);
    robot_key(r, 'z', UI_CTRL);
    CHECK(strcmp(tab_text(), first) == 0 && room()->count == 16);
    robot_key(r, 'd', UI_CTRL);                            // as before: beside it, and done
    CHECK(room()->count == 17 && !ed_by_keys(e) && near3(thing(chosen())->at, 8.5f, 0, 4.5f));
    robot_key(r, 'z', UI_CTRL);

    // From the menu, where the mouse comes from the line of the menu.
    ed_choose(e, 10, false);
    float x = 0, y = 0;
    CHECK(pixel(8, 3, 4, &x, &y));
    robot_click_at(r, x, y, 2);
    robot_frames(r, 2);
    CHECK(robot_press(r, "Duplicate", 1));
    CHECK(ed_by_keys(e) && room()->count == 17);
    go(P3(8, 0, 4), P3(6, 0, 4));
    CHECK(near3(thing(chosen())->at, 6, 0, 4));
    press_and_let_go(1), robot_key(r, 'z', UI_CTRL);

    // X deletes at once, with what hangs on it, and is undone.
    robot_key(r, 'x', 0);
    CHECK(!thing(10) && how_many() == 0 && strcmp(e->status, "Deleted box 10") == 0);
    robot_key(r, UK_ENTER, 0);                             // whoever is used to Blender's question answers it: that is no field, and nothing happens
    robot_frames(r, 2);
    CHECK(!ui_wants_keys());
    robot_key(r, 'z', UI_CTRL);
    CHECK(strcmp(tab_text(), first) == 0 && chosen() == 10);

    // All, nobody, the others.
    robot_key(r, 'a', 0);
    CHECK_EQ(how_many(), 16);
    robot_key(r, 'a', UI_ALT);
    CHECK_EQ(how_many(), 0);
    ed_choose(e, 10, false), ed_choose(e, 9, true);
    robot_key(r, 'i', UI_CTRL);
    CHECK(how_many() == 14 && !ed_chosen(ed_scene(e), 10) && !ed_chosen(ed_scene(e), 9));

    // Hidden ones come back together, also those that were hidden in the file.
    if (!open_scene("scenes/usual.scene", "qge scene 2\n\n[thing]\nid = 1\nmodel = box\nat = 1 -1 0\nturn = 40\npitch = 5\nscale = 2 1 1\n\n[thing]\nid = 2\nparent = 1\nmodel = box\nat = 1 0 0\nhidden = yes\n\n[thing]\nid = 3\nmodel = box\nat = 3 0 0\nhidden = yes\n")) return;
    robot_key(r, 'h', UI_ALT);
    CHECK(!thing(2)->hidden && !thing(3)->hidden && how_many() == 2 && strcmp(e->status, "Showed 2 things") == 0 && !strstr(tab_text(), "hidden = yes"));
    const uint32_t had = steps();
    robot_key(r, 'h', UI_ALT);
    CHECK(steps() == had && strstr(e->status, "Nothing is hidden"));

    // As if nobody had given a place, a turn, a size. And off its parent, where it is.
    ed_choose(e, 1, false);
    robot_key(r, 'g', UI_ALT);
    CHECK(near3(thing(1)->at, 0, 0, 0) && thing(1)->turn == 40);
    robot_key(r, 'r', UI_ALT);
    CHECK(thing(1)->turn == 0 && thing(1)->pitch == 0 && thing(1)->scale[0] == 2);
    robot_key(r, 's', UI_ALT);
    CHECK(near3(thing(1)->scale, 1, 1, 1) && !strstr(tab_text(), "turn") && !strstr(tab_text(), "pitch") && !strstr(tab_text(), "scale ="));
    ed_choose(e, 2, false);
    robot_key(r, 'p', UI_ALT);
    CHECK(thing(2)->parent == 0 && near3(thing(2)->at, 1, 0, 0));
    const uint32_t last = steps();
    robot_key(r, 'p', UI_ALT);                             // it hangs on nobody
    CHECK_EQ(steps(), last);
    const bool aids = v->aids;
    robot_key(r, 'z', UI_SHIFT | UI_ALT);
    CHECK(v->aids != aids);
    end();
}

TEST(scene_adds_copies_and_hangs) {
    if (!open_room("adding")) return;
    Editor *e = r->e;
    robot_press(r, "New scene", 1);
    robot_type(r, "yard\n");
    robot_frames(r, 2);
    CHECK(room() && room()->count == 0);
    static char first[4096];
    ed_copy(first, sizeof first, tab_text());

    // Everything the menu has, with the mouse and with letters. New things come where the picture looks, and not into each other.
    robot_press(r, "Add", 1);
    robot_frames(r, 2);
    robot_press(r, "Floor", 1);
    robot_frames(r, 2);
    CHECK(room()->count == 1 && chosen() == 1 && strcmp(room()->things[0].name, "floor") == 0 && !ui_wants_keys());
    add_by_name("box");
    add_by_name("BOX");
    CHECK(room()->count == 3 && near3(room()->things[1].at, 0, 0, 0) && near3(room()->things[2].at, 1, 0, 0));
    CHECK(room()->bodies[1].flags & BODY_WALL);
    static const char *const NAMES[] = {"sphere", "cyl", "wall", "lamp", "empty"};
    for (size_t i = 0; i < sizeof NAMES / sizeof *NAMES; i++) add_by_name(NAMES[i]);
    CHECK_EQ(room()->count, 8);
    add_by_name("sprite");                                 // there is no image: nothing happens, and the menu says why
    CHECK_EQ(room()->count, 8);
    robot_key(r, UK_ESCAPE, 0);
    CHECK(strcmp(room()->things[3].model, "sphere") == 0 && strcmp(room()->things[4].model, "cylinder") == 0 && room()->things[6].lamp_range > 0);
    add_by_name("imp");
    CHECK(room()->count == 9 && strcmp(room()->things[8].kind, "imp") == 0 && room()->things[8].model[0]);
    CHECK(strstr(tab_text(), "[thing]\nid = 9\nkind = imp\nat = "));
    CHECK(strstr(tab_text(), "[thing]\nid = 2\nat = 0 0 0\nmodel = box\n"));

    // F2 in the tree. An empty name is none.
    robot_key(r, UK_F1 + 1, 0);
    robot_frames(r, 2);
    robot_type(r, "Gate 7");
    robot_key(r, UK_ENTER, 0);
    CHECK(strcmp(room()->things[8].name, "Gate 7") == 0 && e->screen == SCREEN_SCENE);
    robot_key(r, UK_F1 + 1, 0);
    robot_frames(r, 2);
    robot_type(r, "wrong");
    robot_key(r, UK_ESCAPE, 0);
    CHECK(strcmp(room()->things[8].name, "Gate 7") == 0 && !ui_wants_text());

    // Copies: another name, a little aside, and chosen.
    robot_key(r, 'd', UI_CTRL);
    CHECK(room()->count == 10 && chosen() == 10 && strcmp(room()->things[9].name, "Gate 8") == 0 && strcmp(room()->things[9].kind, "imp") == 0);
    CHECK(fabsf(room()->things[9].at[0] - room()->things[8].at[0] - 0.5f) < 0.001f);

    // Hanging one on another in the tree. It stays where it is, and comes along from then on.
    const World *w = room();
    robot_wait(r, 0.5f);
    ed_choose(e, 2, false);
    ed_scene(e)->camera.turn = 0;
    robot_key(r, UK_RIGHT, 0);
    drag_row("box 3", "box 2");
    CHECK(w->things[2].parent == 2 && near3(w->things[2].at, 0.75f, 0, 0) && near3(w->bodies[2].at, 1, 0, 0) && strstr(tab_text(), "parent = 2"));
    ed_choose(e, 2, false);
    robot_key(r, UK_RIGHT, 0);
    CHECK(near3(w->bodies[2].at, 1.25f, 0, 0));
    drag_row("box 2", "box 3");                            // a circle: refused, and said
    CHECK(w->things[1].parent == 0 && strstr(e->status, "circle"));
    robot_key(r, 'd', UI_CTRL);                            // with its family
    CHECK(w->count == 12 && w->things[11].parent == 11 && near3(w->bodies[11].at, 1.75f, 0, 0.5f) && chosen() == 11);
    robot_wait(r, 0.3f);
    drag_row("box 3", NULL);
    CHECK(w->things[2].parent == 0 && near3(w->bodies[2].at, 1.25f, 0, 0) && !strstr(tab_text(), "id = 3\nparent"));

    // Ctrl+C is a scene file of its own: into another scene, whole families, with new numbers.
    ed_choose(e, 11, false), ed_choose(e, 10, true);
    robot_key(r, 'c', UI_CTRL);
    CHECK(strncmp(plat_paste_text(), "qge scene 2\n\n[thing]\n", 21) == 0);
    ed_visit(e, "scenes/arena.scene");
    robot_frames(r, 3);
    ed_choose(e, 1, false);
    robot_key(r, 'v', UI_CTRL);
    w = room();
    CHECK(w->count == 19 && how_many() == 2 && near3(w->things[17].at, 1, 0, 0.5f) + near3(w->things[18].at, 1, 0, 0.5f) + near3(w->things[16].at, 1, 0, 0.5f) == 1);
    robot_key(r, 'v', UI_CTRL);                            // once more: beside the first ones
    CHECK(w->count == 22 && strstr(e->status, "pasted") == NULL);
    robot_key(r, 'z', UI_CTRL), robot_key(r, 'z', UI_CTRL);
    CHECK(w->count == 16 && chosen() == 1 && !ed_tab_changed(ed_tab(e)));
    robot_key(r, 'x', UI_CTRL);
    CHECK(w->count == 15 && !world_thing(w, 1));
    robot_key(r, 'v', UI_CTRL);
    CHECK(w->count == 16 && strcmp(w->things[15].name, "Zoe") == 0);
    plat_copy_text("some words");                          // no scene: said, and nothing changes
    robot_key(r, 'v', UI_CTRL);
    plat_copy_text("[thing]\nat = 1 2\n");
    robot_key(r, 'v', UI_CTRL);
    CHECK(w->count == 16 && strstr(e->status, "Not pasted"));
    plat_copy_text("[thing]\r\nname = Bob\r\nhp = 12\r\n");                                   // a part of a file, from another editor
    robot_key(r, 'v', UI_CTRL);
    CHECK(w->count == 17 && strstr(tab_text(), "name = Bob\nhp = 12\n"));
    robot_key(r, 'd', UI_CTRL);
    CHECK(strstr(tab_text(), "name = Bob 2\nat = 0.5 -0.5 0\nhp = 12\n"));

    // The menu of the right button, over the picture and in the tree.
    ed_choose(e, 0, false);
    click_place(8, 3, 4, 2);
    robot_frames(r, 2);
    CHECK(chosen() == 10);
    robot_press(r, "Hide", 1);
    CHECK(world_thing(w, 10)->hidden);
    robot_key(r, 'h', 0);
    CHECK(!world_thing(w, 10)->hidden);
    robot_press(r, "box 9", 2);
    robot_frames(r, 2);
    robot_press(r, "Delete", 1);
    CHECK(!world_thing(w, 9) && world_thing(w, 10));

    // All the way back.
    ed_visit(e, "scenes/yard.scene");
    robot_frames(r, 2);
    for (int i = 0; i < 40; i++) robot_key(r, 'z', UI_CTRL);
    CHECK(strcmp(tab_text(), first) == 0 && !ed_tab_changed(ed_tab(e)));
    end();
}

static bool take_file(const char *label, float x, float y) {        // out of the list, and over this point with the button still down
    Rect at;
    if (!ui_find(label, &at)) return false;
    robot_move(r, at.x + 40, at.y + 10);
    robot_button(r, 1, true, 1);
    for (int i = 1; i <= 4; i++) robot_move(r, at.x + 40 + (x - at.x - 40) * (float)i / 4, at.y + 10 + (y - at.y - 10) * (float)i / 4);
    return true;
}

TEST(scene_drags_files_into_the_room) {
    static char first[64 * 1024];
    float x, y;
    if (!open_room("drag files")) return;
    Editor *e = r->e;
    CHECK(make_folder("assets/models") && make_folder("assets/images"));
    write_file("assets/models/hero.glb", "it was cooked long ago");
    write_file("assets/images/coin@8x4.png", "no picture yet");
    e->things_h = 120;                                     // room for all of the list
    robot_wait(r, 2);
    static const char *const FOLDERS[] = {"assets", "assets/images", "assets/models"};
    for (int i = 0; i < 3; i++) robot_press(r, FOLDERS[i], 1), robot_frames(r, 2);
    ed_copy(first, sizeof first, tab_text());
    const uint64_t before = room_hash();
    const uint32_t count = room()->count, next = room()->next_id;

    // A kind. It stands under the mouse before the button goes up, on the grid; the text waits. The room does not go away.
    CHECK(pixel(3.1f, 0, 2.05f, &x, &y) && take_file("imp.lua", x, y));
    CHECK(e->screen == SCREEN_SCENE && v->hand == HAND_CARRY && room()->count == count + 1 && strcmp(tab_text(), first) == 0);
    const Thing *imp = world_thing(room(), next);
    CHECK(imp && strcmp(imp->kind, "imp") == 0 && imp->model[0] && near3(imp->at, 3, 0, 2) && chosen() == next);
    CHECK(pixel(-2.1f, 0, 5.05f, &x, &y));
    robot_move(r, x, y);
    CHECK(near3(world_thing(room(), next)->at, -2, 0, 5) && room()->count == count + 1);
    robot_button(r, 1, false, 1);
    CHECK(v->hand == HAND_FREE && strstr(tab_text(), "kind = imp\nat = -2 -5 0\n") && chosen() == next && steps() == 1 && e->screen == SCREEN_SCENE);
    robot_key(r, 'z', UI_CTRL);
    CHECK(strcmp(tab_text(), first) == 0 && room_hash() == before);

    // Back out of the picture, or Esc: it was never there. Going in again brings it back.
    CHECK(take_file("imp.lua", x, y) && room()->count == count + 1);
    robot_move(r, v->shown.x + 100, v->shown.y + v->shown.h + 40);
    CHECK(room()->count == count && room_hash() == before && chosen() == 0);
    robot_move(r, x, y);
    CHECK(room()->count == count + 1);
    robot_key(r, UK_ESCAPE, 0);
    robot_move(r, x + 20, y);
    CHECK(room()->count == count && room_hash() == before && v->hand == HAND_FREE);
    robot_button(r, 1, false, 1);
    CHECK(strcmp(tab_text(), first) == 0 && e->screen == SCREEN_SCENE && room_hash() == before);

    // A model that is ready, a sheet that is not, and a script that is no kind.
    CHECK(pixel(4, 0, 0, &x, &y) && take_file("assets/models/hero.glb", x, y));
    robot_button(r, 1, false, 1);
    CHECK(strstr(tab_text(), "at = 4 0 0\nmodel = hero\n") && chosen() == next);
    CHECK(take_file("assets/images/coin@8x4.png", x, y));
    robot_button(r, 1, false, 1);
    CHECK(strstr(tab_text(), "sprite = coin\n") && strstr(e->status, "not ready yet"));
    CHECK(take_file("main.lua", x, y) && room()->count == count + 2);
    robot_button(r, 1, false, 1);
    CHECK(room()->count == count + 2 && e->status_kind == SAY_BAD && strstr(e->status, "main.lua is no kind"));
    robot_key(r, 'z', UI_CTRL), robot_key(r, 'z', UI_CTRL);
    CHECK(strcmp(tab_text(), first) == 0 && room_hash() == before);

    // Another program writes the scene while a file is over it: the room is read again, and the file lands in the new one.
    CHECK(take_file("imp.lua", x, y));
    replace_in("scenes/arena.scene", "name = Zoe", "name = Eva");
    robot_wait(r, 2);
    CHECK(found(room(), "Eva") && room()->count == count + 1 && v->hand == HAND_CARRY);
    robot_button(r, 1, false, 1);
    CHECK(strstr(tab_text(), "name = Eva") && strstr(tab_text(), "kind = imp\nat = 4 0 0\n") && steps() >= 1);

    robot_press(r, "imp.lua", 1);                          // only a click opens it
    CHECK(e->screen == SCREEN_CODE && strcmp(ed_tab(e)->path, "imp.lua") == 0);
    end();
}

TEST(scene_a_new_model_goes_into_the_room) {               // the whole way of a file that somebody has just exported, with the real tool
    if (!open_room("a new model")) return;
    Editor *e = r->e;
    CHECK(find_program(e->program) && make_folder("assets/models"));
    CHECK(put_file("corpus/cook/robot.glb", "assets/models/robot.glb"));             // tools/cook/check/make_test_model.py makes it
    CHECK(wait_for_cook());
    Handle handle = 0;
    for (int i = 0; i < 400 && !handle; i++) {
        const char *name;
        for (uint32_t n = 0; !handle && (name = room_art_name(e->room.art, false, n, &handle)) != NULL; n++)
            if (strcmp(name, "robot") != 0) handle = 0;
        robot_frame(r), plat_sleep_ns(5000000);
    }
    CHECK(handle != 0);

    e->things_h = 120;                                     // room for all of the list
    robot_wait(r, 2);
    robot_press(r, "assets", 1), robot_frames(r, 2);
    robot_press(r, "assets/models", 1), robot_frames(r, 2);
    float x, y;
    CHECK(pixel(3, 0, 2, &x, &y) && take_file("assets/models/robot.glb", x, y));
    robot_button(r, 1, false, 1);
    CHECK(strstr(tab_text(), "at = 3 -2 0\nmodel = robot\n") && steps() == 1);
    Place3D place;
    float low[3], high[3];
    CHECK(room_box(room(), world_index(room(), chosen()), e->room.art, &place, low, high));     // as large as the figure is, and it stands on the ground
    CHECK(high[1] - low[1] > 1.2f && high[1] - low[1] < 2.6f && fabsf(low[1]) < 0.1f);
    robot_key(r, UK_F1 + 4, 0);
    const Thing *there = e->play.started ? world_thing(session_world(e->play.session), chosen()) : NULL;
    CHECK(there && strcmp(there->model, "robot") == 0);
    end();
}

TEST(scene_is_kept_like_every_file) {
    if (!open_room("kept")) return;
    Editor *e = r->e;
    static char first[64 * 1024], second[64 * 1024];
    ed_copy(first, sizeof first, file_text("scenes/arena.scene"));
    const uint64_t before = room_hash();

    // Hide one with its eye, delete two: each is one step back, with who was chosen. Remarks stay where they were.
    Rect row = {0};
    CHECK(ui_find("pit", &row));
    robot_click_at(r, row.x + row.w + 12, row.y + row.h * 0.5f, 1);
    CHECK(world_thing(room(), 11)->hidden && strstr(tab_text(), "hidden = yes") && strstr(tab_text(), "# By day. The hero is Zoe"));
    CHECK(ed_unsaved(e));
    robot_press(r, "box 7", 1);
    r->in.mods = UI_CTRL;
    robot_press(r, "box 9", 1);
    r->in.mods = 0;
    robot_key(r, UK_DELETE, 0);
    CHECK_EQ(room()->count, 14);
    CHECK(!world_thing(room(), 7) && !world_thing(room(), 9) && how_many() == 0);
    const uint64_t deleted = room_hash();
    robot_key(r, 'z', UI_CTRL);
    CHECK(room()->count == 16 && how_many() == 2 && world_thing(room(), 11)->hidden);
    robot_key(r, 'z', UI_CTRL);
    CHECK(room_hash() == before && strcmp(tab_text(), first) == 0 && !ed_unsaved(e));
    robot_key(r, 'z', UI_CTRL);                            // nothing left
    robot_key(r, 'y', UI_CTRL);
    robot_key(r, 'z', UI_CTRL | UI_SHIFT);
    CHECK(room_hash() == deleted);

    // Saved, and what lies in the file is what a game reads.
    robot_key(r, 's', UI_CTRL);
    CHECK(!ed_unsaved(e) && strcmp(file_text("scenes/arena.scene"), tab_text()) == 0);
    CHECK(strstr(tab_text(), "sun_turn = -40") && !strstr(tab_text(), "id = 7\n"));

    // Edited as text: the room follows, and one history has both.
    robot_press(r, "Open as text", 1);
    robot_key(r, UK_HOME, UI_CTRL);
    robot_type(r, "# mine\n");
    robot_press(r, "Show the room", 1);
    robot_frames(r, 2);
    CHECK(room()->count == 14 && strncmp(tab_text(), "# mine\n", 7) == 0);
    for (int i = 0; i < 12; i++) robot_key(r, 'z', UI_CTRL);
    CHECK(room_hash() == before && strcmp(tab_text(), first) == 0);
    robot_key(r, 's', UI_CTRL);
    CHECK(strcmp(file_text("scenes/arena.scene"), first) == 0);

    // Another program writes the file. Untouched here: the room follows. Changed here: a question, and both stay.
    replace_in("scenes/arena.scene", "at = 0 -3 0", "at = 0 -6 0");
    robot_wait(r, 1.5f);
    CHECK(fabsf(found(room(), "Zoe")->at[2] - 6) < 0.001f && !ed_unsaved(e));
    robot_press(r, "pit", 1);
    robot_key(r, UK_DELETE, 0);
    ed_copy(second, sizeof second, tab_text());
    replace_in("scenes/arena.scene", "at = 0 -6 0", "at = 0 -5 0");
    robot_wait(r, 1.5f);
    Rect at;
    CHECK(ed_tab(e)->trouble == TROUBLE_CHANGED && ui_find("Keep mine", &at) && v->visible);
    CHECK(strcmp(tab_text(), second) == 0 && room()->count == 15);
    robot_press(r, "Keep mine", 1);
    robot_frames(r, 2);
    CHECK(ed_tab(e)->trouble == TROUBLE_NONE && strcmp(tab_text(), second) == 0);
    robot_key(r, 's', UI_CTRL);
    CHECK(strcmp(file_text("scenes/arena.scene"), second) == 0);

    // The PC goes off in the middle of the work: the draft waits.
    robot_press(r, "box 12", 1);
    robot_key(r, UK_DELETE, 0);
    ed_copy(first, sizeof first, tab_text());
    robot_wait(r, 3);
    char folder[ED_PATH];
    ed_text(folder, sizeof folder, "%s/room", projects);
    e->has_project = false;                                // nothing is tidied up
    editor_close(e);
    if (!open_editor()) return;
    e = r->e, v = &e->scene;
    CHECK(editor_project(e, folder));
    robot_frames(r, 3);
    CHECK(ed_as_room(ed_tab(e)) && strcmp(tab_text(), second) == 0);
    CHECK(ed_draft_of(e, "scenes/arena.scene") != NULL);
    robot_press(r, "Bring it back", 1);
    robot_frames(r, 2);
    CHECK(strcmp(tab_text(), first) == 0 && !world_thing(room(), 12) && ed_unsaved(e));
    end();
}

TEST(scene_with_a_mistake) {                               // from another program, an agent, or typed
    if (!open_room("mistake")) return;
    Editor *e = r->e;
    replace_in("scenes/arena.scene", "camera_distance = 20", "camera_distance = far");
    robot_wait(r, 1.5f);
    CHECK(v->broken && !v->visible && v->error.line == 9);
    CHECK(room() == NULL);
    bool listed = false;
    for (uint32_t i = 0; i < e->problem_count; i++) listed |= strcmp(e->problems[i].path, "scenes/arena.scene") == 0 && e->problems[i].line == 9;
    CHECK(listed);
    static const uint16_t KEYS[] = {'f', 'a', UK_DELETE, UK_TAB, UK_ESCAPE};                       // all of it without a room
    for (size_t i = 0; i < sizeof KEYS / sizeof *KEYS; i++) robot_key(r, KEYS[i], 0), robot_key(r, KEYS[i], UI_CTRL);
    robot_key(r, UK_F1, 0);
    robot_key(r, 'z', UI_CTRL);                            // loading it again was a step, too
    CHECK(room() != NULL);
    robot_key(r, 'y', UI_CTRL);
    robot_frames(r, 2);
    CHECK(robot_press(r, "Open as text", 1));
    robot_frames(r, 2);
    CHECK(e->screen == SCREEN_CODE);
    CHECK_EQ(doc_line_of(&ed_tab(e)->doc, ed_tab(e)->doc.caret) + 1, 9);
    robot_key(r, UK_END, 0);
    robot_key(r, UK_HOME, UI_SHIFT);
    robot_type(r, "camera_distance = 14");
    robot_press(r, "Show the room", 1);
    robot_frames(r, 2);
    CHECK(v->visible && room() && fabsf(room()->scene.camera_distance - 14) < 0.001f);
    robot_wait(r, 1);
    CHECK_EQ(e->problem_count, 0);

    // Files that are no scenes at all.
    static const char *const FILES[] = {"", "\n", "qge scene 2", "qge scene 9\n", "[thing]\n[thing]\n", "qge scene 2\n[thing]\nat = 1e30 nan 2\n", "\xff\xfe\x01"};
    for (size_t i = 0; i < sizeof FILES / sizeof *FILES; i++) {
        write_file("scenes/odd.scene", FILES[i]);
        ed_visit(e, "scenes/odd.scene");
        robot_frame(r);                                    // the list of problems knows it at once, nobody has to type first
        CHECK_EQ(e->problem_count, v->broken);
        robot_frames(r, 2);
        robot_key(r, UK_TAB, 0), robot_key(r, UK_DELETE, 0), robot_key(r, 'z', UI_CTRL);
        CHECK(strcmp(file_text("scenes/odd.scene"), FILES[i]) == 0);
        if (ed_tab(e) && strcmp(ed_tab(e)->path, "scenes/odd.scene") == 0) ed_leave(e, THEN_CLOSE_TAB, "scenes/odd.scene");
        robot_frames(r, 2);
        robot_key(r, UK_ESCAPE, 0);
    }
    end();
}

TEST(scene_boxes_and_names) {                              // room_box, room_art_name and script_kinds, which only an editor needs
    if (!open_room("boxes")) return;
    const World *w = room();
    Place3D place;
    float low[3], high[3], at[3];
    Handle handle;
    CHECK(room_box(w, world_index(w, 7), r->e->room.art, &place, low, high));                      // a box: 1.5 x 3 x 1.5 on the ground
    place3d_point(&place, low, at);
    CHECK(fabsf(at[0] + 8.75f) < 0.001f && fabsf(at[1]) < 0.001f && fabsf(at[2] + 4.75f) < 0.001f);
    place3d_point(&place, high, at);
    CHECK(fabsf(at[0] + 7.25f) < 0.001f && fabsf(at[1] - 3) < 0.001f && fabsf(at[2] + 3.25f) < 0.001f);
    CHECK(strcmp(room_art_name(r->e->room.art, false, 0, &handle), "hero") == 0 && handle != 0);
    CHECK(room_art_name(r->e->room.art, false, 1, NULL) == NULL && room_art_name(r->e->room.art, true, 0, NULL) == NULL);
    CHECK(strcmp(script_first_scene(v->script), "arena") == 0);
    const World *gives = script_kinds(v->script);
    const int32_t model = prop_find(&THING_TABLE, "model", 5), name = prop_find(&THING_TABLE, "name", 4);
    uint32_t kinds = 0;
    for (const char *kind; gives && (kind = script_kind_name(v->script, kinds)) != NULL; kinds++)
        if (strcmp(kind, "hero") == 0) CHECK(world_given(gives, kinds + 1, (uint32_t)model) && !world_given(gives, kinds + 1, (uint32_t)name));
    CHECK(kinds >= 4);
    end();
}
// ---- the inspector ----
static void print_difference(const World *text, const World *shown) {                  // where two rooms begin to differ, for whoever has to find out why
    const uint8_t *a = (const uint8_t *)text, *b = (const uint8_t *)shown;
    size_t at = 0;
    while (at < sizeof *text && a[at] == b[at]) at++;
    printf("  byte %zu of %zu differs. %u things in the text, %u in the room\n", at, sizeof *text, text->count, shown->count);
    for (uint32_t i = 0; i < text->count && i < shown->count; i++)
        for (uint32_t p = 0; p < THING_TABLE.count; p++) {
            const uint32_t id = text->things[i].id;
            if (shown->things[i].id != id) { printf("  thing %u is %u\n", id, shown->things[i].id); return; }
            const PropValue x = world_get(text, id, p), y = world_get(shown, id, p);
            const bool words = x.bytes != y.bytes || (x.bytes && memcmp(x.text, y.text, x.bytes) != 0), given = world_given(text, id, p) != world_given(shown, id, p);
            if (words || given || memcmp(x.n, y.n, sizeof x.n) != 0)
                printf("  thing %u, %s: %.*s %g %g %g, and in the room %.*s %g %g %g%s\n", id, THING_TABLE.props[p].name, (int)x.bytes, x.bytes ? x.text : "", x.n[0], x.n[1], x.n[2], (int)y.bytes, y.bytes ? y.text : "", y.n[0], y.n[1], y.n[2], given ? ", given only in one" : "");
        }
}

static bool to_value(const char *name) {                   // scrolls until it can be clicked
    Editor *e = r->e;
    Rect at;
    robot_move(r, e->ui.w - 40, e->ui.h * 0.5f);
    for (int turn = 0; turn < 40; turn++) {
        const bool there = ui_find(name, &at);
        if (there && at.y >= 84 && at.y + at.h <= e->ui.h - 34) return true;
        robot_event(r, EVENT_WHEEL)->y = turn == 0 ? 100 : -4;                           // from the top downwards
        robot_wait(r, 0.35f);
    }
    printf("no value on the screen: %s\n", name);
    return false;
}
static void type_value(const char *name, const char *text) {
    if (!to_value(name)) { CHECK(!"there is a line for it"); return; }
    robot_press(r, name, 1);
    robot_frame(r);
    robot_key(r, 'a', UI_CTRL);
    robot_key(r, UK_BACKSPACE, 0);
    robot_type(r, text);
    robot_key(r, UK_ENTER, 0);
    robot_frame(r);
}
static void pick_value(const char *name, const char *what) {
    if (!to_value(name)) { CHECK(!"there is a line for it"); return; }
    robot_press(r, name, 1);
    robot_frames(r, 2);
    robot_type(r, what);
    robot_key(r, UK_ENTER, 0);
    robot_frames(r, 2);
}

// Every property of both tables is changed as a person would do it, and then the file says so. Undone, it is the first file.
static void every_value(const PropTable *table, bool of_thing) {
    static char first[SCENE_CAP / 4];
    char name[64], line[128], chosen_word[32];
    int count = 0;
    v->more = v->folds = ~0u, v->folded = 0;               // all groups are open, and all of them show everything
    robot_frames(r, 2);
    for (uint32_t p = 0; p < table->count; p++) {
        const Prop *prop = &table->props[p];
        if (strcmp(prop->name, "id") == 0) continue;       // nobody may change that one
        ed_copy(first, sizeof first, tab_text());
        const char *value = "";
        switch (prop->kind) {
        case PROP_NUMBER:
        case PROP_WHOLE:
            value = prop->from ? "2" : prop->low <= 3 && prop->high >= 3 ? "3" : prop->high < 3 ? "1" : "31";
            if (prop->def[0] == strtod(value, NULL)) value = "0";
            if (prop->from) pick_value(prop->name, "floor");
            else type_value(prop->name, value);
            break;
        case PROP_PAIR: continue;                          // a room has none
        case PROP_THREE:
            for (int i = 0; i < 3; i++) {
                snprintf(name, sizeof name, "%s %c", prop->name, (strcmp(prop->group, "light") == 0 ? "rgb" : "xyz")[i]);
                type_value(name, i == 0 ? "1.5" : i == 1 ? "2" : "0.25");
            }
            value = "1.5 2 0.25";
            break;
        case PROP_YES_NO:
            value = world_get(room(), of_thing ? 1 : 0, p).n[0] != 0 ? "no" : "yes";
            if (to_value(prop->name)) robot_press(r, prop->name, 1);
            break;
        case PROP_COLOR: type_value(prop->name, value = "#12345678"); break;
        case PROP_CHOICE: {
            const PropValue now = world_get(room(), 1, p);
            if (to_value(prop->name)) robot_press(r, prop->name, 1);
            robot_frames(r, 2);
            const char *from = now.n[0] == 1 ? prop->from : strchr(prop->from, '|') + 1;     // "none|circle|box"
            snprintf(chosen_word, sizeof chosen_word, "%.*s", (int)strcspn(from, "|"), from);
            value = chosen_word;
            robot_press(r, chosen_word, 1);                // the list opens upwards when there is no room below
            break;
        }
        case PROP_TEXT:
            if (prop->from) pick_value(prop->name, value = "imp");
            else type_value(prop->name, value = "Gr\xC3\xBC\303\237 dich 7");
            break;
        case PROP_ASSET:
            value = strcmp(prop->from, "models") == 0 ? "wedge" : strcmp(prop->from, "images") == 0 ? "ghost" : strcmp(prop->from, "kinds") == 0 ? "imp" : strcmp(prop->from, "clips") == 0 ? "walk" : "hand.R";
            pick_value(prop->name, value);
            break;
        }
        robot_frames(r, 2);
        snprintf(line, sizeof line, "\n%s = %s\n", prop->name, value);
        const char *here = of_thing ? strstr(tab_text(), "\nid = 1\n") : strstr(tab_text(), "[scene]"), *end = here ? strstr(here + 8, "[thing]") : NULL, *at = here ? strstr(here, line) : NULL;
        const bool said = at && (!end || at < end);
        if (!said) printf("%s: the file does not say%s", prop->name, line);
        CHECK(said);
        count++;
        while (strcmp(tab_text(), first) != 0 && ed_tab(r->e)->doc.step_now > 0) ed_undo(r->e, false);
        CHECK(strcmp(tab_text(), first) == 0);
        robot_frames(r, 2);
    }
    CHECK(count == (int)table->count - of_thing);
}

TEST(scene_every_value_in_the_inspector) {
    if (!begin("inspector") || !make_room("room")) return;
    Editor *e = r->e;
    char path[ED_PATH];
    v = &e->scene;
    ed_full_path(e, ".qge/cooked/images", path);
    CHECK(plat_make_folder(path));
    ed_full_path(e, ".qge/cooked/images/ghost.blob", path);
    cooked_image(path, 64, 32, 4, 2);
    if (!open_scene("scenes/one.scene", "qge scene 2\n\n[scene]\nrim = 0.5\n\n[thing]\nid = 1\nkind = hero\nat = 0 0 0\nmodel = hero\nparent = 3\n\n[thing]\nid = 2\nname = floor\nat = 5 0 0\nmodel = plane\n\n[thing]\nid = 3\nat = 1 0 0\nmodel = hero\n")) return;
    for (int i = 0; i < 200 && !room_art_name(e->room.art, true, 0, NULL); i++) robot_wait(r, 0.1f), plat_sleep_ns(10000000);
    every_value(&SCENE_TABLE, false);
    ed_choose(e, 1, false);
    every_value(&THING_TABLE, true);
    end();
}


TEST(scene_inspector_goes_in_steps) {
    if (!open_room("inspector steps")) return;
    Editor *e = r->e;
    static char first[SCENE_CAP / 4], text[SCENE_CAP / 4];
    ed_copy(first, sizeof first, tab_text());

    // A number that is dragged changes the room at once, and is one step when the mouse lets go. Esc in between: nothing happened.
    ed_choose(e, 8, false);
    robot_frames(r, 2);
    Rect at;
    CHECK(to_value("turn") && ui_find("turn", &at));
    robot_move(r, at.x + 20, at.y + 10);
    robot_button(r, 1, true, 1);
    for (int i = 1; i <= 4; i++) robot_move(r, at.x + 20 + (float)i * 6, at.y + 10);
    CHECK(world_thing(room(), 8)->turn == 90 && strcmp(tab_text(), first) == 0);
    robot_frames(r, 5);                                    // held still for a while: it is still the same step
    for (int i = 5; i <= 8; i++) robot_move(r, at.x + 20 + (float)i * 6, at.y + 10);
    CHECK(world_thing(room(), 8)->turn == 180 && steps() == 0);
    robot_button(r, 1, false, 1);
    CHECK(world_thing(room(), 8)->turn == 180 && steps() == 1 && strstr(tab_text(), "turn = 180\n"));
    robot_key(r, 'z', UI_CTRL);
    CHECK(strcmp(tab_text(), first) == 0 && world_thing(room(), 8)->turn == 0 && chosen() == 8);
    robot_move(r, at.x + 20, at.y + 10);
    robot_button(r, 1, true, 1);
    for (int i = 1; i <= 4; i++) robot_move(r, at.x + 20 + (float)i * 6, at.y + 10);
    robot_key(r, UK_ESCAPE, 0);
    robot_frames(r, 2);
    CHECK(world_thing(room(), 8)->turn == 0 && strcmp(tab_text(), first) == 0);
    robot_button(r, 1, false, 1);
    CHECK(strcmp(tab_text(), first) == 0 && chosen() == 8);

    // The mixer: many colours on the way, one step.
    CHECK(to_value("tint") && ui_find("tint", &at));
    robot_click_at(r, at.x - 20, at.y + 10, 1);
    robot_frames(r, 2);
    CHECK(ui_find("shades", &at));
    robot_move(r, at.x + 20, at.y + 20);
    robot_button(r, 1, true, 1);
    for (int i = 1; i < 9; i++) robot_move(r, at.x + 20 + (float)i * 10, at.y + 20 + (float)i * 5);
    CHECK(strcmp(tab_text(), first) == 0);                 // the text waits until the mouse lets go
    robot_button(r, 1, false, 1);
    CHECK(!strstr(tab_text(), first) && ed_tab(e)->doc.step_now > 0);
    robot_key(r, UK_ESCAPE, 0);
    robot_key(r, 'z', UI_CTRL);
    CHECK(strcmp(tab_text(), first) == 0);

    // Several things: what is equal, and "mixed". A change goes to all of them, and one number of three leaves the others alone.
    ed_choose(e, 7, false), ed_choose(e, 9, true), ed_choose(e, 10, true);
    robot_frames(r, 2);
    type_value("at z", "0.5");
    CHECK(near3(world_thing(room(), 7)->at, -8, 0.5f, -4) && near3(world_thing(room(), 9)->at, -8, 0.5f, 4) && near3(world_thing(room(), 10)->at, 8, 0.5f, 4) && how_many() == 3);
    type_value("at x", "8");                               // the same as the last one has: the others get it all the same
    CHECK(near3(world_thing(room(), 7)->at, 8, 0.5f, -4) && near3(world_thing(room(), 9)->at, 8, 0.5f, 4));
    robot_key(r, 'z', UI_CTRL), robot_key(r, 'z', UI_CTRL);
    CHECK(strcmp(tab_text(), first) == 0);

    // A press elsewhere ends the typing, and means the thing that was chosen until then.
    ed_choose(e, 8, false);
    robot_frames(r, 2);
    CHECK(to_value("name"));
    robot_press(r, "name", 1);
    robot_frame(r);
    robot_type(r, "corner");
    CHECK(!world_thing(room(), 8)->name[0]);
    robot_press(r, "Zoe", 1);
    robot_frame(r);
    CHECK(strcmp(world_thing(room(), 8)->name, "corner") == 0 && strcmp(world_thing(room(), 1)->name, "Zoe") == 0 && chosen() == 1);
    CHECK(to_value("turn"));
    robot_press(r, "turn", 1);
    robot_frame(r);
    robot_key(r, 'a', UI_CTRL);
    robot_type(r, "45");
    robot_key(r, 's', UI_CTRL);                            // saved with what is being typed
    robot_frames(r, 2);
    CHECK(strstr(file_text("scenes/arena.scene"), "turn = 45\n") && strstr(file_text("scenes/arena.scene"), "name = corner\n") && !ed_unsaved(e));

    // Bright or dim: 0.35 comes from the kind. Back to that by the menu on its name, or with Alt+Backspace.
    const uint32_t radius = (uint32_t)prop_find(&THING_TABLE, "radius", 6);
    CHECK(!world_given(room(), 1, radius) && world_thing(room(), 1)->radius == 0.35f);
    CHECK(to_value("Body") && !ui_find("radius", &at));    // of a kind: folded, its own values are above it
    robot_press(r, "Body", 1);
    robot_frame(r);
    type_value("radius", "0.6");
    CHECK(world_given(room(), 1, radius) && world_thing(room(), 1)->radius == 0.6f);
    CHECK(to_value("radius?"));
    robot_press(r, "radius?", 1);
    robot_frames(r, 2);
    robot_press(r, "Back to that value", 1);
    CHECK(!world_given(room(), 1, radius) && world_thing(room(), 1)->radius == 0.35f && !strstr(tab_text(), "radius"));
    type_value("radius", "0.7");
    robot_press(r, "radius", 1);
    robot_frame(r);
    robot_type(r, "9");
    robot_key(r, UK_BACKSPACE, UI_ALT);
    robot_frames(r, 2);
    CHECK(world_thing(room(), 1)->radius == 0.35f && !strstr(tab_text(), "radius") && !ui_wants_text());

    // Its own fields: added, changed, taken away, refused.
    CHECK(to_value("new field"));
    type_value("new field", "hp = 30");
    CHECK(strstr(tab_text(), "\nhp = 30\n"));
    type_value("new field", "mood = very bad");
    type_value("own hp", "45");
    CHECK(strstr(tab_text(), "\nhp = 45\n") && strstr(tab_text(), "\nmood = very bad\n"));
    ed_copy(text, sizeof text, tab_text());
    type_value("new field", "hp");
    type_value("new field", "radius = 4");                 // that is a property
    type_value("new field", "b\xC3\xA4r = 4");
    CHECK(strcmp(tab_text(), text) == 0 && e->status_kind == SAY_BAD);
    CHECK(to_value("mood?"));
    robot_press(r, "mood?", 1);
    robot_frames(r, 2);
    robot_press(r, "Take it away", 1);
    CHECK(strstr(tab_text(), "hp = 45") && !strstr(tab_text(), "mood"));
    robot_key(r, 'z', UI_CTRL);
    CHECK(strcmp(tab_text(), text) == 0);

    // A parent by its name, without a jump. Nobody can hang on himself: he is not in the list.
    pick_value("parent", "corner");
    CHECK(world_thing(room(), 1)->parent == 8 && near3(room()->bodies[0].at, 0, 0, 3));
    robot_frames(r, 2);
    CHECK(to_value("parent"));
    robot_press(r, "parent", 1);
    robot_frames(r, 2);
    robot_type(r, "zoe");
    robot_key(r, UK_ENTER, 0);
    CHECK(world_thing(room(), 1)->parent == 8);
    robot_key(r, UK_ESCAPE, 0);

    // With the keyboard alone: Enter in the picture goes to the first value.
    robot_frames(r, 2);
    CHECK(!ui_wants_keys());
    robot_key(r, UK_ENTER, 0);
    robot_frames(r, 3);
    CHECK(ui_wants_text());
    robot_key(r, UK_TAB, 0);
    robot_key(r, UK_TAB, 0);
    robot_key(r, UK_TAB, 0);                               // x, y, z, turn
    robot_key(r, 'a', UI_CTRL);
    robot_type(r, "10\n");
    CHECK(world_thing(room(), 1)->turn == 10);

    ed_choose(e, 0, false);                                // the room itself
    robot_frames(r, 2);
    type_value("camera_pitch", "33");
    CHECK(room()->scene.camera_pitch == 33 && strstr(tab_text(), "camera_pitch = 33\n"));
    for (int i = 0; i < 60; i++) robot_key(r, 'z', UI_CTRL);
    CHECK(strcmp(tab_text(), first) == 0);
    end();
}

static bool line_is(const char *name) { Rect at; return ui_find(name, &at); }
TEST(scene_what_a_kind_says) {                             // hp and speed of a kind, and another value for one thing: a big imp without code
    if (!open_room("kind says")) return;
    Editor *e = r->e;
    replace_in("imp.lua", "reach = 0.9,", "reach = 0.9, angry = false, mood = \"calm\", loot = { \"gold\" }, [\"a b\"] = 3,");
    robot_wait(r, 2.5f);
    static const char ROOM[] = "qge scene 2\n[thing]\nid = 1\nkind = imp\n\n[thing]\nid = 2\nkind = imp\nat = 3 0 0\nhp = 9\n\n[thing]\nid = 3\nkind = hero\nat = -3 0 0\n";
    if (!open_scene("scenes/imps.scene", ROOM)) return;
    const char *value;
    CHECK(strcmp(ed_kind_field(e, "imp", 0, &value), "angry") == 0 && strcmp(value, "false") == 0);
    CHECK(strcmp(ed_kind_field(e, "imp", 1, &value), "mood") == 0 && strcmp(value, "calm") == 0);
    CHECK(strcmp(ed_kind_field(e, "imp", 2, &value), "pace") == 0 && strcmp(value, "1") == 0);
    CHECK(strcmp(ed_kind_field(e, "imp", 3, &value), "reach") == 0 && strcmp(value, "0.9") == 0);
    CHECK(!ed_kind_field(e, "imp", 4, &value) && !ed_kind_field(e, "nobody", 0, &value) && !ed_kind_field(e, "", 0, &value));        // no tables, no properties, no functions

    ed_choose(e, 1, false);
    robot_frames(r, 2);
    type_value("own pace", "2");
    CHECK(steps() == 1 && strstr(tab_text(), "[thing]\nid = 1\nkind = imp\npace = 2\n"));
    type_value("own mood", "very bad");
    CHECK(steps() == 2 && strstr(tab_text(), "\nmood = very bad\n"));
    CHECK(to_value("own angry") && robot_press(r, "own angry", 1));
    robot_frames(r, 2);
    CHECK(steps() == 3 && strstr(tab_text(), "\nangry = yes\n"));
    Rect at;
    CHECK(to_value("own reach") && ui_find("own reach", &at));                          // dragged: the room at once, one step at the end
    robot_move(r, at.x + 20, at.y + 10);
    robot_button(r, 1, true, 1);
    for (int i = 1; i <= 5; i++) robot_move(r, at.x + 20 + (float)i * 4, at.y + 10);
    CHECK(steps() == 3 && !strstr(tab_text(), "reach"));
    robot_button(r, 1, false, 1);
    robot_frames(r, 2);
    CHECK(steps() == 4 && strstr(tab_text(), "\nreach = 1.3\n"));
    type_value("own reach", "1.3");                        // the same again is no step
    CHECK(steps() == 4);

    // Back to what the kind says, with the menu of the name; and a text by leaving nothing.
    CHECK(to_value("pace?") && robot_press(r, "pace?", 1));
    robot_frames(r, 2);
    CHECK(robot_press(r, "Back to that value", 1));
    robot_frames(r, 2);
    CHECK(steps() == 5 && !strstr(tab_text(), "pace") && line_is("own pace"));
    type_value("own mood", "");
    CHECK(steps() == 6 && !strstr(tab_text(), "mood"));

    // Two of one kind: the line stands for both. hp is only in one of them and in no kind.
    ed_choose(e, 1, false), ed_choose(e, 2, true);
    robot_frames(r, 2);
    type_value("own pace", "3");
    CHECK(steps() == 7 && strstr(tab_text(), "id = 1\nkind = imp\n") && strstr(strstr(tab_text(), "pace = 3\n") + 1, "pace = 3\n"));
    CHECK(to_value("own hp"));
    ed_choose(e, 3, false), ed_choose(e, 1, true);         // a hero among them: nothing that only imps have
    robot_frames(r, 2);
    CHECK(to_value("new field") && !line_is("own mood"));

    // The script says something else now: what nobody typed goes along, what somebody typed stays.
    ed_choose(e, 1, false);
    replace_in("imp.lua", "mood = \"calm\"", "mood = \"wild\", speed = 7.25");
    robot_wait(r, 2.5f);
    CHECK(strcmp(ed_kind_field(e, "imp", 4, &value), "speed") == 0 && strcmp(value, "7.25") == 0);
    CHECK(strcmp(ed_kind_field(e, "imp", 1, &value), "mood") == 0 && strcmp(value, "wild") == 0);
    CHECK(to_value("own speed") && strstr(tab_text(), "pace = 3\n"));
    replace_in("imp.lua", "local Imp", "local = Imp");     // a mistake: the last good values stay
    robot_wait(r, 2.5f);
    CHECK(line_is("own speed") && v->script_error[0]);
    for (int i = 0; i < 20; i++) robot_key(r, 'z', UI_CTRL);
    CHECK(strcmp(tab_text(), ROOM) == 0);

    // And the game hears it: this one imp runs, the other walks as before.
    write_file("scenes/imps.scene", "qge scene 2\n[thing]\nid = 1\nkind = imp\nat = 6 4 0\n\n[thing]\nid = 2\nkind = imp\nat = 6 -4 0\n\n[thing]\nid = 3\nkind = hero\nat = -6 0 0\n");
    replace_in("imp.lua", "local = Imp", "local Imp");
    robot_wait(r, 2.5f);
    ed_choose(e, 1, false);
    robot_frames(r, 2);
    type_value("own pace", "4");
    robot_key(r, UK_F1 + 4, 0);
    robot_wait(r, 1);
    const World *w = session_world(e->play.session);
    CHECK(e->play.started && w && world_thing(w, 1) && world_thing(w, 2));
    if (w && world_thing(w, 1) && world_thing(w, 2)) CHECK(world_thing(w, 2)->at[0] < 5 && 6 - world_thing(w, 1)->at[0] > 3 * (6 - world_thing(w, 2)->at[0]));
    end();
}

// ---- a whole room by hand, and all the way back ----
enum { MOST_MARKS = 400 };
static struct { uint64_t text, world; } marks[MOST_MARKS];  // after each step that can be undone
static uint32_t marked;
static uint64_t text_hash(void) { return hash_bytes(HASH_START, ed_tab(r->e)->doc.text, ed_tab(r->e)->doc.length); }
static void mark(void) {                                   // exactly one step more than the last time
    CHECK(marked + 1 < MOST_MARKS);
    if (steps() != marked + 1) printf("step %u: the scene counts %u (%s)\n", marked + 1, steps(), steps() ? ed_scene(r->e)->steps.changes[(steps() - 1) % MAX_CHANGES].what : "none");
    CHECK_EQ(steps(), marked + 1);
    marked++;
    marks[marked].text = text_hash(), marks[marked].world = room_hash();
    CHECK(marks[marked].text != marks[marked - 1].text);
}
static void set_value(const char *name, const char *text) {
    const uint64_t before = text_hash();
    type_value(name, text);
    if (text_hash() != before) mark();
    else CHECK_EQ(steps(), marked);                        // it had this value: no step
}
static uint32_t put(const char *letters) {                 // with the menu; it is the chosen one then
    add_by_name(letters), mark();
    return chosen();
}
static void pull(float dx, float away, float far) {        // one of the two arrows on the ground, of what is chosen
    const float *at = room()->bodies[world_index(room(), chosen())].at;
    const float x = at[0], y = at[1], z = at[2], arm = 50 * metres_wide(x, y, z);
    hold(P3(x + dx * arm, y, z - away * arm), P3(x + dx * (arm + far), y, z - away * (arm + far)));
    CHECK_EQ(v->move.grab, dx != 0 ? GRAB_X : GRAB_Y);
    let_go(), mark();
}

static bool new_yard(const char *name) {                   // an empty room in a project as people get it from "Room game"
    if (!begin(name)) return false;
    Editor *e = r->e;
    v = &e->scene;
    CHECK(ed_new_project(e, projects, "my first game", 2));
    robot_frames(r, 3);
    robot_key(r, UK_F1, 0);
    robot_frames(r, 3);
    robot_press(r, "New scene", 1);
    robot_type(r, "yard\n");
    robot_frames(r, 2);
    CHECK(room() && room()->count == 0);
    return room() != NULL;
}
TEST(scene_the_first_room_of_a_beginner) {                 // the goal of work order 007, without a line of code
    if (!new_yard("a beginner")) return;
    Editor *e = r->e;
    add_by_name("floor");
    static const char *const WALLS[4][3] = {{"0", "6", "12"}, {"0", "-6", "12"}, {"-6", "0", "0.5"}, {"6", "0", "0.5"}};       // at x, at y, scale x
    for (int i = 0; i < 4; i++) {
        add_by_name("wall");
        type_value("at x", WALLS[i][0]), type_value("at y", WALLS[i][1]), type_value("scale x", WALLS[i][2]);
        if (i > 1) type_value("scale y", "12");
    }
    static const char *const WHERE[3][2] = {{"-4", "4"}, {"0", "4"}, {"4", "4"}};
    for (int i = 0; i < 3; i++) add_by_name("imp"), type_value("at x", WHERE[i][0]), type_value("at y", WHERE[i][1]);
    add_by_name("hero");
    type_value("at x", "0"), type_value("at y", "-3");
    CHECK(room()->count == 9 && !world_thing(room(), chosen())->parent && strcmp(world_thing(room(), chosen())->name, "Hero") == 0);
    const uint32_t hero = chosen();
    ed_choose(e, 0, false);                                // nobody: then it is the room, and its light
    robot_frames(r, 2);
    type_value("sun_turn", "-60");
    CHECK(strstr(tab_text(), "sun_turn = -60\n"));

    robot_key(r, UK_F1 + 4, 0);
    robot_frames(r, 10);
    CHECK(e->play.started && !e->play.broken && strcmp(e->play.from, "yard") == 0);
    const World *now = session_world(e->play.session);
    CHECK(now && world_thing(now, hero) && now->count >= 9);
    r->in.in.frame.move_x = 127;                           // to the right, until the wall stops him
    robot_wait(r, 2);
    const float x = world_thing(now, hero)->at[0];
    CHECK(!e->play.broken && x > 3 && x < 6);
    end();
}
TEST(scene_a_second_hero_gets_his_own_name) {              // scripts look for "Hero" and find one, so no other may have this name, whatever way he comes, and it is said
    if (!new_yard("two heroes")) return;
    Editor *e = r->e;
    add_by_name("hero");
    const uint32_t hero = chosen();
    CHECK(strcmp(world_thing(room(), hero)->name, "Hero") == 0 && !strstr(tab_text(), "name = "));
    static const char SAID[] = "Called %s, because there is a Hero already. Scripts that look for Hero find the first one";
    char said[160];
    const uint32_t before = steps();
    add_by_name("hero");
    snprintf(said, sizeof said, SAID, "Hero 2");
    CHECK(strcmp(world_thing(room(), chosen())->name, "Hero 2") == 0 && strstr(tab_text(), "name = Hero 2\nkind = hero\n") && strcmp(e->status, said) == 0);
    ed_choose(e, hero, false);
    robot_key(r, 'd', UI_CTRL);
    robot_frames(r, 2);
    snprintf(said, sizeof said, SAID, "Hero 3");
    CHECK(chosen() != hero && strcmp(world_thing(room(), chosen())->name, "Hero 3") == 0 && strcmp(e->status, said) == 0);
    float px, py;
    robot_press(r, "things", 1), robot_frames(r, 2);
    CHECK(pixel(2, 0, 3, &px, &py) && take_file("things/hero.lua", px, py));
    robot_button(r, 1, false, 1);
    robot_frames(r, 2);
    snprintf(said, sizeof said, SAID, "Hero 4");
    CHECK(strcmp(world_thing(room(), chosen())->name, "Hero 4") == 0 && strcmp(e->status, said) == 0 && steps() == before + 3);
    ed_choose(e, hero, false);
    robot_key(r, 'c', UI_CTRL), robot_key(r, 'v', UI_CTRL);
    robot_frames(r, 2);
    const Thing *pasted = world_thing(room(), chosen());   // beside the first one, not inside him where nobody sees him
    CHECK(chosen() != hero && strcmp(pasted->name, "Hero 5") == 0 && hypotf(pasted->at[0] - world_thing(room(), hero)->at[0], pasted->at[2] - world_thing(room(), hero)->at[2]) > 0.3f);
    robot_key(r, 'z', UI_CTRL);
    add_by_name("imp");
    CHECK(!world_thing(room(), chosen())->name[0]);
    robot_key(r, UK_F1 + 1, 0);
    robot_type(r, "Hero\n");
    robot_frames(r, 2);
    CHECK(strcmp(e->status, "Two things are called Hero now. Scripts that look for Hero find the first one") == 0);
    robot_key(r, 'z', UI_CTRL);
    pick_value("kind", "hero");
    snprintf(said, sizeof said, SAID, "Hero 5");
    CHECK(strcmp(world_thing(room(), chosen())->name, "Hero 5") == 0 && strcmp(e->status, said) == 0);
    robot_key(r, 'z', UI_CTRL);
    ed_choose(e, hero, false);                             // and a hero who becomes an imp does not take the name with him
    pick_value("kind", "imp");
    CHECK(!world_thing(room(), hero)->name[0] && !strstr(tab_text(), "name = Hero\n"));
    robot_key(r, 'z', UI_CTRL);
    robot_key(r, UK_F1 + 4, 0);
    robot_frames(r, 30);
    CHECK(e->play.started && !e->play.broken && strcmp(world_thing(session_world(e->play.session), hero)->name, "Hero") == 0);
    end();
}

TEST(scene_a_whole_room_by_hand) {
    static char first[SCENE_CAP / 4], built[SCENE_CAP / 4];
    char full[ED_PATH];
    float x, y;
    if (!open_room("by hand")) return;
    Editor *e = r->e;
    marked = 0;
    ed_full_path(e, ".qge/cooked/images", full);
    CHECK(plat_make_folder(full));
    ed_full_path(e, ".qge/cooked/images/ghost.blob", full);
    cooked_image(full, 64, 32, 4, 2);
    CHECK(editor_project(e, e->recent[0]));
    for (int i = 0; i < 400 && !has_art("ghost", true); i++) robot_frame(r), plat_sleep_ns(5000000);
    robot_press(r, "New scene", 1);
    robot_type(r, "hall\n");
    robot_frames(r, 2);
    if (!room() || room()->count) { CHECK(!"an empty scene"); return; }
    ed_copy(first, sizeof first, tab_text());
    marks[0].text = text_hash(), marks[0].world = room_hash();

    // The floor with the mouse alone, and four walls: a value, an arrow, the ring, a copy.
    robot_press(r, "Add", 1);
    robot_frames(r, 2);
    robot_press(r, "Floor", 1);
    robot_frames(r, 2);
    mark();
    set_value("scale x", "16"), set_value("scale y", "12");
    CHECK(put("wall") == 2);
    set_value("scale x", "16"), set_value("at x", "0"), set_value("at y", "6");
    robot_key(r, 'd', UI_CTRL), mark();
    set_value("at x", "0"), set_value("at y", "-6");
    ed_choose(e, 0, false);                                // all of it into the picture
    robot_key(r, 'f', 0);
    robot_wait(r, 0.4f);
    CHECK(put("wall") == 4);
    pull(1, 0, 2);
    set_value("scale x", "12"), set_value("at x", "8"), set_value("at y", "0");
    take_tool(TOOL_TURN);
    const float unit = metres_wide(8, 0, 0) * 74;
    hold(P3(8, 0, unit), P3(8 - unit, 0, 0.02f));
    CHECK_EQ(v->move.grab, GRAB_RING);
    let_go(), mark();
    CHECK(fabsf(world_thing(room(), 4)->turn) == 90);
    take_tool(TOOL_MOVE);
    robot_key(r, 'd', UI_CTRL), mark();
    set_value("at x", "-8"), set_value("at y", "0");
    CHECK_EQ(room()->count, 5);

    // Every shape, a lamp that hangs on a pillar, a zone.
    const uint32_t pillar = put("cyl");
    set_value("at x", "4"), set_value("at y", "3"), set_value("scale z", "3");
    const uint32_t lamp = put("lamp");
    pull(1, 0, 1.5f);
    pull(0, 1, 1);
    set_value("lamp", "#ff8040ff");
    robot_wait(r, 0.4f);
    char name[ASSET_NAME + 16], onto[ASSET_NAME + 16];
    ed_thing_name(room(), world_index(room(), lamp), name, sizeof name), ed_thing_name(room(), world_index(room(), pillar), onto, sizeof onto);
    drag_row(name, onto), mark();
    CHECK_EQ(world_thing(room(), lamp)->parent, pillar);
    set_value("at x", "0"), set_value("at y", "0");        // on top of it: it is measured from there now
    const uint32_t ball = put("sphere");
    set_value("at x", "-4"), set_value("at y", "3");
    take_tool(TOOL_SCALE);
    CHECK(pixel(-4, 0, -3, &x, &y));
    robot_drag(r, x, y, x + 50, y, 1), mark();             // the cube in the middle: all of it
    CHECK(world_thing(room(), ball)->scale[0] > 1 && world_thing(room(), ball)->scale[0] == world_thing(room(), ball)->scale[1]);
    take_tool(TOOL_MOVE);
    const uint32_t ghost = put("sprite");
    CHECK(strcmp(world_thing(room(), ghost)->sprite, "ghost") == 0);
    robot_key(r, 'h', 0), mark();
    CHECK(put("empty") == ghost + 1);
    robot_key(r, UK_F1 + 1, 0);
    robot_frames(r, 2);
    robot_type(r, "Start\n"), mark();
    for (int i = 0; i < 3; i++) robot_key(r, UK_LEFT, 0), mark();
    set_value("at y", "5");
    CHECK(strcmp(world_thing(room(), ghost + 1)->name, "Start") == 0);

    // The hero from the menu, imps out of the list of files, one of them stronger than the others.
    const uint32_t hero = put("hero");
    set_value("name", "Ada");
    set_value("at x", "0"), set_value("at y", "-3");
    static const float IMPS[3][2] = {{-2, 0}, {0, -1}, {2, 0}};
    for (int i = 0; i < 3; i++) {
        CHECK(pixel(IMPS[i][0], 0, IMPS[i][1], &x, &y) && take_file("imp.lua", x, y));
        robot_button(r, 1, false, 1), robot_frame(r), mark();
        CHECK(near3(world_thing(room(), hero + 1 + (uint32_t)i)->at, IMPS[i][0], 0, IMPS[i][1]));
    }
    set_value("new field", "hp = 90");
    set_value("tint", "#4060ff");

    // A box around the three, and a crowd out of them.
    CHECK(pixel(3, 0, 1.2f, &x, &y));
    float x0, y0;
    CHECK(pixel(-3, 1.6f, -1.6f, &x0, &y0));
    robot_drag(r, x0, y0, x, y, 1);
    CHECK_EQ(how_many(), 3);
    robot_key(r, 'c', UI_CTRL);
    for (int i = 0; i < 5; i++) robot_key(r, 'v', UI_CTRL), mark();
    robot_key(r, UK_DOWN, 0), mark();
    const uint32_t crowd = room()->count;
    robot_key(r, UK_DELETE, 0), mark();
    CHECK_EQ(room()->count, crowd - 3);

    // Four torches out of another room, and the light of this one.
    ed_visit(e, "scenes/arena.scene");
    robot_frames(r, 3);
    ed_choose(e, 0, false);
    for (uint32_t i = 0; i < room()->count; i++)
        if (strcmp(room()->things[i].kind, "torch") == 0) ed_choose(e, room()->things[i].id, true);
    CHECK_EQ(how_many(), 4);
    robot_key(r, 'c', UI_CTRL);
    ed_visit(e, "scenes/hall.scene");
    robot_frames(r, 3);
    robot_key(r, 'v', UI_CTRL), mark();
    ed_choose(e, 0, false);
    robot_frames(r, 2);
    set_value("sun_turn", "60"), set_value("sky b", "0.9"), set_value("camera_pitch", "62");
    pick_value("camera_follow", "ada"), mark();
    CHECK(strcmp(room()->scene.camera_follow, "Ada") == 0);
    ed_choose(e, ball, false);
    while (room()->count < 40 && marked + 2 < MOST_MARKS) robot_key(r, 'd', UI_CTRL), mark();
    CHECK_EQ(room()->count, 40);

    // Saved, left and seen again; then back to the first file, step by step, and forwards again.
    ed_copy(built, sizeof built, tab_text());
    robot_key(r, 's', UI_CTRL);
    robot_frames(r, 2);
    CHECK(strcmp(file_text("scenes/hall.scene"), built) == 0 && !ed_unsaved(e));
    ed_visit(e, "scenes/cellar.scene");
    robot_frames(r, 3);
    ed_visit(e, "scenes/hall.scene");
    robot_frames(r, 3);
    CHECK(room_hash() == marks[marked].world);
    printf("  a room of %u things in %u steps, a file of %u bytes\n", room()->count, marked, ed_tab(e)->doc.length);
    uint32_t wrong = 0;
    for (uint32_t i = marked; i-- > 0;) {
        robot_key(r, 'z', UI_CTRL);
        wrong += text_hash() != marks[i].text || room_hash() != marks[i].world;
    }
    CHECK_EQ(wrong, 0);
    CHECK(strcmp(tab_text(), first) == 0 && ed_tab(e)->doc.step_now == 0);
    robot_key(r, 's', UI_CTRL);
    robot_frames(r, 2);
    CHECK(strcmp(file_text("scenes/hall.scene"), first) == 0);
    for (uint32_t i = 1; i <= marked; i++) {
        robot_key(r, 'y', UI_CTRL);
        wrong += text_hash() != marks[i].text || room_hash() != marks[i].world;
    }
    CHECK_EQ(wrong, 0);
    robot_key(r, 's', UI_CTRL);
    robot_frames(r, 2);
    robot_key(r, 'w', UI_CTRL);                            // closed, and opened from the disk
    robot_frames(r, 2);
    ed_visit(e, "scenes/hall.scene");
    robot_frames(r, 3);
    CHECK(strcmp(tab_text(), built) == 0 && room_hash() == marks[marked].world && ed_tab(e)->doc.step_now == 0);

    // And one walks around in it.
    robot_key(r, UK_F1 + 4, 0);
    robot_frames(r, 5);
    CHECK(e->play.started && !e->play.broken);
    const float before = found(session_world(e->play.session), "Ada")->at[0];
    r->in.in.frame.move_x = 100;
    robot_frames(r, 30);
    CHECK(found(session_world(e->play.session), "Ada")->at[0] > before + 0.5f);
    r->in.in.frame.move_x = 0;
    end();
}

// ---- a monkey ----
static uint32_t any(Pcg32 *random, uint32_t below) { return pcg32_below(random, below); }
static void anywhere(Pcg32 *random, Rect in, float *x, float *y) {
    const float a = (float)any(random, 1000) / 1000, b = (float)any(random, 1000) / 1000;
    *x = in.x + in.w * a, *y = in.y + in.h * b;
}
static bool is_room(void) { return r->e->has_project && ed_tab(r->e) && ed_as_room(ed_tab(r->e)) && room(); }

static const char *monkey_does(Pcg32 *random) {
    static const uint16_t KEYS[] = {'w', 'g', 'r', 's', 'x', 'y', 'z', 'c', '1', '5', '-', '.', 'a', 'f', 'g', 'n', 'h', UK_DELETE, UK_LEFT, UK_RIGHT, UK_UP, UK_DOWN, UK_PAGE_UP, UK_PAGE_DOWN, UK_TAB, UK_ESCAPE, UK_ENTER, UK_ESCAPE, UK_ENTER};
    static const uint16_t WITH_CTRL[] = {'d', 'c', 'v', 'x', 'a', 'v', 'd', 's', 'z', 'z', 'z', 'y', 'y'};
    static const char *const WORDS[] = {"1", "-2.5", "0", "imp", "hero", "#40ff80", "x", " ", "12", "90", "box", "\xC3\xBC", "hp = 4", ".", "yes"};
    static const char *const LETTERS[] = {"box", "sph", "cyl", "floor", "wall", "lamp", "empty", "imp", "hero", "torch"};
    static const char *const LUA[] = {"arrow.lua", "hero.lua", "imp.lua", "main.lua", "torch.lua"};
    Editor *e = r->e;
    const float w = e->ui.w, h = e->ui.h;
    const Rect right = {w - e->right_w - 8, 84, e->right_w, h - 120}, left = {8, 60, e->left_w, h - 100}, view = v->shown;
    float x, y, to_x, to_y;
    const uint32_t what = any(random, 40);
    if (what < 9) {                                        // the hand in the picture: things, handles, boxes
        anywhere(random, view, &x, &y);
        anywhere(random, view, &to_x, &to_y);
        if (what > 5) {                                    // mostly at what is chosen
            const SceneTab *t = ed_scene(e);
            float at[3] = {0};
            if (is_room() && t->chosen_count) memcpy(at, room()->bodies[world_index(room(), t->chosen[t->chosen_count - 1])].at, sizeof at);
            if (is_room() && pixel(at[0], at[1], at[2], &x, &y)) {
                x += (float)any(random, 120) - 60;
                y += (float)any(random, 120) - 60;
                to_x = x + (float)any(random, 200) - 100;
                to_y = y + (float)any(random, 100) - 50;
            }
        }
        const uint32_t mods = any(random, 6), button = any(random, 8);
        r->in.mods = mods < 3 ? 0 : mods == 3 ? UI_SHIFT : mods == 4 ? UI_CTRL : UI_ALT;
        if (any(random, 3)) {
            robot_move(r, x, y);
            robot_button(r, button < 6 ? 1 : button == 6 ? 2 : 3, true, 1);
            robot_move(r, (x + to_x) / 2, (y + to_y) / 2), robot_move(r, to_x, to_y);
            if (any(random, 8) == 0) robot_key(r, UK_ESCAPE, 0);
            for (uint8_t b = 1; b <= 3; b++) robot_button(r, b, false, 1);
        } else robot_click_at(r, x, y, button < 6 ? 1 : 2);
        r->in.mods = 0;
        return "the hand in the picture";
    }
    if (what < 15) {
        static const struct { uint16_t key; uint8_t mods; } HELD[] = {{'d', UI_SHIFT}, {'x', UI_SHIFT}, {'y', UI_SHIFT}, {'z', UI_SHIFT}, {UK_TAB, UI_SHIFT}, {'h', UI_ALT}, {'g', UI_ALT}, {'r', UI_ALT}, {'s', UI_ALT}, {'p', UI_ALT}, {'a', UI_ALT}, {'z', UI_SHIFT | UI_ALT}, {'i', UI_CTRL}};
        const uint32_t held = any(random, 4), key = any(random, held ? sizeof KEYS / sizeof *KEYS : sizeof HELD / sizeof *HELD);
        if (held) robot_key(r, KEYS[key], 0);
        else robot_key(r, HELD[key].key, HELD[key].mods);
        return ed_by_keys(e) ? "a key, and the mouse holds something" : "a key";
    }
    if (what < 20) { robot_key(r, WITH_CTRL[any(random, sizeof WITH_CTRL / sizeof *WITH_CTRL)], UI_CTRL); return "a key with Ctrl"; }
    if (what < 22) { add_by_name(LETTERS[any(random, sizeof LETTERS / sizeof *LETTERS)]); return "adding"; }
    if (what < 27) {                                       // the inspector: a click, a word, a number that is dragged
        anywhere(random, right, &x, &y);
        const uint32_t wheel = any(random, 8);
        if (wheel < 2) robot_event(r, EVENT_WHEEL)->y = wheel ? -6 : 6;
        robot_click_at(r, x, y, any(random, 6) ? 1 : 2);
        robot_frame(r);
        if (any(random, 3)) robot_type(r, WORDS[any(random, sizeof WORDS / sizeof *WORDS)]);
        if (any(random, 3)) robot_key(r, any(random, 4) ? UK_ENTER : UK_TAB, 0);
        else {
            anywhere(random, right, &to_x, &to_y);
            robot_drag(r, x, y, to_x, to_y, 1);
        }
        return "the inspector";
    }
    if (what < 30) {                                       // the lists on the left
        anywhere(random, left, &x, &y), anywhere(random, left, &to_x, &to_y);
        if (any(random, 2)) robot_drag(r, x, y, to_x, to_y, 1);
        else robot_click_at(r, x, y, any(random, 3) ? 1 : 2);
        return "the lists";
    }
    if (what == 30) {
        anywhere(random, view, &x, &y);
        if (take_file(LUA[any(random, 5)], x, y)) robot_button(r, 1, false, 1);
        return "a file into the room";
    }
    if (what == 31) { robot_key(r, UK_F1 + 1, 0), robot_frame(r), robot_type(r, WORDS[any(random, sizeof WORDS / sizeof *WORDS)]), robot_key(r, UK_ENTER, 0); return "a name"; }
    if (what == 32) { robot_key(r, UK_F1 + 4, any(random, 3) ? 0 : UI_SHIFT), robot_frames(r, 2); return "F5"; }
    if (what == 33) { ed_visit(e, any(random, 3) ? "scenes/arena.scene" : "scenes/cellar.scene"); return "another room"; }
    if (what == 34) {                                      // buttons over the picture, tabs, questions
        anywhere(random, (Rect){view.x, 50, view.w, view.y + 30 - 50}, &x, &y);
        robot_click_at(r, x, y, 1);
        return "the top";
    }
    if (what == 35) {
        robot_move(r, view.x + view.w / 2, view.y + view.h / 2);
        const float turn = (float)any(random, 7) - 3;
        robot_event(r, EVENT_WHEEL)->y = turn;
        robot_frame(r);
        return "the wheel";
    }
    if (what == 38) {                                      // the number pad
        static const char PAD[] = "1379502468.+-";
        if (any(random, 4) == 0) { robot_key(r, UK_HOME, 0); return "all of it"; }
        const char key = PAD[any(random, sizeof PAD - 1)];
        robot_keypad(r, key, any(random, 4) ? 0 : UI_CTRL);
        return "the number pad";
    }
    if (what == 36) { robot_key(r, 'z', UI_CTRL), robot_key(r, 'z', UI_CTRL), robot_key(r, 'z', UI_CTRL); return "undo"; }
    if (what == 37) {
        r->in.width = 1100 + (int)any(random, 1000);
        r->in.height = 700 + (int)any(random, 500);
        robot_frames(r, 2);
        return "another window";
    }
    robot_frames(r, 3);
    return "waiting";
}
static void somebody_writes(Pcg32 *random, uint32_t number) {        // another program
    static char text[SCENE_CAP / 4];
    const char *path = any(random, 2) ? "scenes/arena.scene" : "scenes/cellar.scene";
    const uint32_t what = any(random, 8);
    if (what < 3) {
        snprintf(text, sizeof text, "%s", file_text(path));
        if (strlen(text) + 64 < sizeof text) snprintf(text + strlen(text), 64, "\n[thing]\nid = %u\nmodel = box\nat = 2 -1 0\n", 900000 + number);
        if (!strstr(text, "qge scene")) snprintf(text, sizeof text, "qge scene 2\n\n[thing]\nid = 1\nkind = hero\nname = Zoe\n");
        write_file(path, text);
    } else if (what == 3) write_file(path, "qge scene 2\n\n[thing]\nid = 1\nat = here\n");
    else if (what == 4) {
        char full[ED_PATH];
        ed_full_path(r->e, path, full);
        plat_delete(full);
    } else if (what == 5) write_file("torch.lua", any(random, 2) ? "return {" : "return { model = \"cylinder\", shape = \"none\", scale = { 0.2, 1, 0.2 } }\n");
    robot_wait(r, 1.1f);
}

static bool as_its_text(void) {                            // what one sees is what the text says, to the last byte
    static World fresh;
    SceneError error;
    if (!scene_read(&fresh, v->work, tab_text(), ed_tab(r->e)->doc.length, &error)) return false;
    ed_give_kinds(r->e, &fresh);
    if (memcmp(&fresh, room(), sizeof fresh) == 0) return true;
    print_difference(&fresh, room());
    return false;
}

// ---- what the review of 007 found in the code ----
static void paste(const char *text) { plat_copy_text(text), robot_key(r, 'v', UI_CTRL); }
static bool text_has(const char *part) {
    const bool has = strstr(tab_text(), part) != NULL;
    if (!has) printf("  not in the text: %s\n%s", part, tab_text());
    return has;
}

TEST(scene_a_change_touches_only_its_lines) {              // C2, C5, C6
    static const char HAND[] = "qge scene 2\n\n# ---- the yard ----\n\n# the well,\n# 2 m deep\n[thing]\n  model=cylinder\n  # dry since May\n  at = 1.0 -0.50 0\n\n[thing]\nname = crate\nat = 3 0 0\nmodel = box\n";
    if (!open_room("only its lines")) return;
    Editor *e = r->e;
    if (!open_scene("scenes/hand.scene", HAND)) return;
    ed_choose(e, 1, false);
    ed_nudge(e, 1, 0, 0);
    CHECK(strcmp(tab_text(), "qge scene 2\n\n# ---- the yard ----\n\n# the well,\n# 2 m deep\n[thing]\n  model=cylinder\n  # dry since May\n  at = 1.25 -0.5 0\n\n[thing]\nname = crate\nat = 3 0 0\nmodel = box\n") == 0
        || strstr(tab_text(), "\n  at = 1.5 -0.5 0\n"));
    CHECK(text_has("  model=cylinder\n  # dry since May\n") && text_has("[thing]\nname = crate\nat = 3 0 0\nmodel = box\n"));
    robot_key(r, 'z', UI_CTRL);
    CHECK(strcmp(tab_text(), HAND) == 0);

    robot_key(r, 'x', UI_CTRL);                            // the remarks of the well go with it, and the title of the yard stays
    CHECK(strcmp(tab_text(), "qge scene 2\n\n# ---- the yard ----\n\n[thing]\nid = 2\nname = crate\nat = 3 0 0\nmodel = box\n") == 0);
    robot_key(r, 'v', UI_CTRL);
    CHECK(text_has("# the well,\n# 2 m deep\n[thing]\n# dry since May\nid = 3\nat = 1 -0.5 0\nmodel = cylinder\n") && !strstr(plat_paste_text(), "yard"));
    robot_key(r, 'z', UI_CTRL), robot_key(r, 'z', UI_CTRL);
    CHECK(strcmp(tab_text(), HAND) == 0);

    // A new one whose number the file could not hold: refused with the reason, and the room stays.
    static const char HIGH[] = "qge scene 2\n\n[thing]\nid = 2147482496\nmodel = box\n";
    if (!open_scene("scenes/high.scene", HIGH)) return;
    add_by_name("box");
    CHECK(strcmp(tab_text(), HIGH) == 0 && room() && room()->count == 1 && strstr(e->status, "Not changed: an id in this scene is too high"));
    robot_key(r, UK_ESCAPE, 0);
    end();
}

TEST(scene_copies_all_or_nothing) {                        // C1, C3
    static char text[SCENE_CAP / 4];
    if (!open_room("all or nothing")) return;
    Editor *e = r->e;
    char before[4096];
    ed_copy(before, sizeof before, tab_text());
    const uint32_t count = room()->count;
    paste("# [thing]\n");
    CHECK(room()->count == count && strstr(e->status, "no things in the clipboard"));
    paste("qge scene 2\n# a [thing] is a block\n[scene]\nfog_end = 4\n");
    CHECK(room()->count == count && strstr(e->status, "no things in the clipboard") && strcmp(tab_text(), before) == 0);

    size_t n = (size_t)snprintf(text, sizeof text, "qge scene 2\n\n[thing]\nid = 1\nmodel = box\n");         // half of all own fields: a copy fits, and no second one
    for (int i = 0; i < MAX_OWN / 2; i++) n += (size_t)snprintf(text + n, sizeof text - n, "f%d = 1\n", i);
    if (!open_scene("scenes/full.scene", text)) return;
    ed_choose(e, 1, false);
    robot_key(r, 'd', UI_CTRL);
    CHECK(room()->count == 2 && strstr(tab_text() + n, "f2047 = 1\n"));
    const uint64_t full = text_hash();
    robot_key(r, 'd', UI_CTRL);
    CHECK(room()->count == 2 && text_hash() == full && strstr(e->status, "Not duplicated: the room is full: no more fields fit") && chosen() == 2);
    robot_key(r, 'c', UI_CTRL), robot_key(r, 'v', UI_CTRL);
    CHECK(room()->count == 2 && text_hash() == full && strstr(e->status, "Not pasted: the room is full"));

    n = (size_t)snprintf(text, sizeof text, "qge scene 2\n\n[thing]\nid = 1\n");      // remarks need the same places: here the fields of the copy fit, and only some of its remarks
    for (int i = 0; i < MAX_OWN - 296; i++) n += (size_t)snprintf(text + n, sizeof text - n, "f%d = 1\n", i);
    n += (size_t)snprintf(text + n, sizeof text - n, "\n[thing]\nid = 2\nmodel = box\n");
    for (int i = 0; i < 150; i++) n += (size_t)snprintf(text + n, sizeof text - n, "# %d\n", i);
    n += (size_t)snprintf(text + n, sizeof text - n, "hp = 1\n");
    if (!open_scene("scenes/remarks.scene", text)) return;
    ed_choose(e, 2, false);
    robot_key(r, 'c', UI_CTRL), robot_key(r, 'v', UI_CTRL);
    CHECK(room()->count == 2 && steps() == 0 && strstr(e->status, "Not pasted: the room is full: no more remarks fit") && strcmp(tab_text(), text) == 0);

    end();
}

TEST(scene_families_stay_together) {                       // C4, and what the tests of 007 did not notice
    static const char HALL[] = "qge scene 2\n\n[thing]\nid = 1\nname = hall\nmodel = box\nat = 4 -2 0\nturn = 90\nscale = 2 4 1\n\n[thing]\nid = 2\nname = table\nmodel = box\nat = 1 0 0\nturn = 30\n\n"
        "[thing]\nid = 3\nname = lamp\nmodel = box\nparent = 2\nat = 0 0 1\nturn = 15\n";
    if (!open_room("families")) return;
    Editor *e = r->e;
    if (!open_scene("scenes/hall.scene", HALL)) return;
    const World *w = room();
    const Body table = w->bodies[1], lamp = w->bodies[2];
    ed_choose(e, 2, false), ed_choose(e, 3, true);
    drag_row("table", "hall");
    w = room();
    CHECK(w->things[1].parent == 1 && w->things[2].parent == 2);
    CHECK(near3(w->bodies[1].at, table.at[0], table.at[1], table.at[2]) && near3(w->bodies[2].at, lamp.at[0], lamp.at[1], lamp.at[2]));
    // It hangs under one that is turned and drawn out, and still looks and measures as before.
    CHECK(fabsf(w->bodies[1].turn - table.turn) < 0.01f && fabsf(w->bodies[2].turn - lamp.turn) < 0.01f && near3(w->bodies[1].scale, 1, 1, 1));
    CHECK(near(w->things[1].turn, -60) && near3(w->things[1].scale, 0.5f, 1, 0.25f));

    // A child alone into another room: it stands and looks there as it did here.
    ed_choose(e, 3, false);
    robot_key(r, 'c', UI_CTRL);
    if (!open_scene("scenes/other.scene", "qge scene 2\n")) return;
    robot_key(r, 'v', UI_CTRL);
    w = room();
    CHECK(w->count == 1 && w->things[0].parent == 0 && near3(w->bodies[0].at, lamp.at[0], lamp.at[1], lamp.at[2]) && near(w->bodies[0].turn, lamp.turn));

    ed_visit(e, "scenes/hall.scene");                      // a copy of the child hangs where the child hangs
    robot_frames(r, 2);
    ed_choose(e, 3, false);
    robot_key(r, 'd', UI_CTRL);
    w = room();
    CHECK(w->count == 4 && w->things[3].parent == 2 && near(w->bodies[3].turn, lamp.turn) && chosen() == 4);
    ed_choose(e, 1, false), ed_choose(e, 4, true);         // who was chosen, there and back
    robot_key(r, UK_DELETE, 0);
    CHECK(room()->count == 0 && how_many() == 0);
    robot_key(r, 'z', UI_CTRL);
    CHECK(room()->count == 4 && how_many() == 2 && ed_chosen(ed_scene(e), 1) && ed_chosen(ed_scene(e), 4));
    robot_key(r, 'z', UI_CTRL);
    CHECK(room()->count == 3 && chosen() == 3);
    robot_key(r, 'y', UI_CTRL);
    CHECK(room()->count == 4 && how_many() == 1 && chosen() == 4);
    robot_key(r, 'y', UI_CTRL);
    CHECK(room()->count == 0 && how_many() == 0);
    end();
}

TEST(scene_a_file_that_is_full) {                          // 1 MiB is the most: then nothing happens, and it is said
    static char text[SCENE_CAP + 1], all[2048];
    if (!open_room("full file")) return;
    Editor *e = r->e;
    size_t n = (size_t)snprintf(text, sizeof text, "qge scene 2\n"), one = 0;
    for (uint32_t p = 1; p < THING_TABLE.count && one < 830; p++) {                              // so much was said about each of a thousand things
        const Prop *prop = &THING_TABLE.props[p];
        if (prop->kind != PROP_THREE && prop->kind != PROP_COLOR && prop->kind != PROP_NUMBER && prop->kind != PROP_YES_NO) continue;
        const double some = fmin(fmax(1.1234567, (double)prop->low), (double)prop->high);
        if (prop->kind == PROP_COLOR || prop->kind == PROP_YES_NO) one += (size_t)snprintf(all + one, sizeof all - one, "%s = %s\n", prop->name, prop->kind == PROP_COLOR ? "#12345678" : "no");
        else if (prop->kind == PROP_THREE) one += (size_t)snprintf(all + one, sizeof all - one, "%s = %.7f %.7f %.7f\n", prop->name, some, some, some);
        else one += (size_t)snprintf(all + one, sizeof all - one, "%s = %.7f\n", prop->name, some);
    }
    one += (size_t)snprintf(all + one, sizeof all - one, "sprite = %.60s\nmodel = %.60s\n", "abcdefghijklmnopqrstuvwxyzabcdefghijklmnopqrstuvwxyzabcdefghijklmnopqrstuvwxyz", "bcdefghijklmnopqrstuvwxyzabcdefghijklmnopqrstuvwxyzabcdefghijklmnopqrstuvwxyz");
    one += (size_t)snprintf(all + one, sizeof all - one, "pad = %.*s\n", (int)(1018 - one - 7), "abcdefghijklmnopqrstuvwxyzabcdefghijklmnopqrstuvwxyzabcdefghijklmnopqrstuvwxyzabcdefghijklmnopqrstuvwxyzabcdefghijklmnopqrstuvwxyzabcdefghijklmnopqrstuvwxyz");
    for (uint32_t i = 1; i <= 1000; i++) n += (size_t)snprintf(text + n, sizeof text - n, "\n[thing]\nid = %u\n%s", i + 1000, all);
    printf("  %u bytes, %u of each\n", (uint32_t)n, (uint32_t)one);
    CHECK(n < SCENE_CAP);
    if (!open_scene("scenes/long.scene", text)) printf("  line %u: %s\n", v->error.line, v->error.message);
    if (!room()) { CHECK(!"it can be read"); end(); return; }
    ed_choose(e, 0, false);
    for (uint32_t i = 0; i < 24; i++) ed_choose(e, 1001 + i, true);
    robot_key(r, 'd', UI_CTRL);
    CHECK(room() && room()->count == 1000 && how_many() == 24 && ed_tab(e)->doc.length == n && steps() == 0 && strstr(e->status, "larger than 1 MiB"));
    end();
}

// ---- what the tester of 007 found by using it ----
TEST(scene_a_drag_does_what_the_hand_means) {              // U1, U3, U4
    if (!open_room("drags")) return;
    Editor *e = r->e;
    ed_choose(e, 1, false);
    robot_press(r, "From above", 1), robot_wait(r, 0.5f);
    robot_press(r, "From above", 1), robot_wait(r, 0.5f);  // and back to where one looks down at her
    const float *at = world_thing(room(), 1)->at, x = at[0], y = at[1], z = at[2], high = room()->bodies[0].scale[1];
    for (int part = 1; part <= 3; part++) {                // by the knees, the belly and the breast
        hold(P3(x, y + high * (0.25f + 0.2f * (float)part), z), P3(x + 3, y + high * (0.25f + 0.2f * (float)part), z));
        CHECK(v->hand == HAND_HOLD && v->move.grab != GRAB_Z);
        let_go();
        CHECK(near3(world_thing(room(), 1)->at, x + 3, y, z));
        robot_key(r, 'z', UI_CTRL);
    }

    // Out of the picture and let go there: she stays at the last place inside it.
    float px = 0, py = 0;
    CHECK(pixel(x, y + 0.8f, z, &px, &py));
    robot_move(r, px, py);
    robot_button(r, 1, true, 1);
    robot_move(r, px + 30, py), robot_move(r, px + 60, py);
    const float *now = world_thing(room(), 1)->at;
    const float last[3] = {now[0], now[1], now[2]};
    CHECK(last[0] > x);
    robot_move(r, px, v->shown.y - 20), robot_move(r, -40, 3);
    CHECK(near3(world_thing(room(), 1)->at, last[0], last[1], last[2]) && v->hand == HAND_HOLD);
    let_go();
    CHECK(near3(world_thing(room(), 1)->at, last[0], last[1], last[2]) && strstr(e->status, "Zoe"));
    robot_key(r, 'z', UI_CTRL);

    // F5 with the button still down: the game begins with what one sees, and letting go changes nothing more.
    hold(P3(8, 3, 4), P3(10, 3, 5));
    robot_key(r, UK_F1 + 4, 0);
    robot_frames(r, 3);
    CHECK(e->play.on && near3(session_world(e->play.session)->bodies[world_index(session_world(e->play.session), 10)].at, 10, 0, 5));
    let_go();
    robot_key(r, UK_F1, 0);
    robot_frames(r, 2);
    CHECK(near3(world_thing(room(), 10)->at, 10, 0, 5) && strstr(tab_text(), "at = 10 -5 0") && steps() == ed_scene(e)->steps.change_count && !ed_unsaved(e));
    end();
}

static const char *own_of(uint32_t id, const char *name) {
    static OwnField own;
    for (uint32_t n = 0; world_own(room(), id, n, &own); n++)
        if (strcmp(own.name, name) == 0) return own.value;
    return NULL;
}

TEST(scene_shows_the_way) {                                // what a stranger looks for: the way back, where one is, and how to begin
    if (!open_room("shows the way")) return;
    Editor *e = r->e;
    Rect at;
    ed_choose(e, 8, false);
    robot_frames(r, 2);

    // Undo and redo are buttons that say what they would do. A finished change says what it was; another file forgets it.
    CHECK(!ed_next_undo(e, false) && ui_find("Undo: nothing (Ctrl+Z)", &at) == false);
    const float x = world_thing(room(), 8)->at[0];
    robot_key(r, UK_RIGHT, 0);
    robot_frames(r, 40);
    const char *what = ed_next_undo(e, false);
    char name[96], said[96];
    CHECK(what && world_thing(room(), 8)->at[0] != x);
    if (!what) return;
    ed_text(name, sizeof name, "Undo: %s (Ctrl+Z)", what);
    ed_copy(said, sizeof said, what);
    said[0] = (char)(said[0] - 32);
    CHECK(strcmp(e->status, said) == 0 && e->status_for > 0);
    CHECK(ui_find(name, &at));
    robot_press(r, name, 1);
    robot_frames(r, 2);
    CHECK(world_thing(room(), 8)->at[0] == x && !ed_next_undo(e, false) && ed_next_undo(e, true));
    ed_text(name, sizeof name, "Redo: %s (Ctrl+Y)", ed_next_undo(e, true));
    robot_press(r, name, 1);
    robot_frames(r, 2);
    CHECK(world_thing(room(), 8)->at[0] != x && e->status_for > 0);
    ed_open_file(e, "main.lua", 0);
    robot_frames(r, 2);
    CHECK(e->status_for <= 0);
    ed_open_file(e, "scenes/arena.scene", 0);
    robot_frames(r, 2);

    // Not free: a pill says from where one looks and leads back.
    ed_view_from(e, VIEW_ABOVE);
    robot_frames(r, 30);
    CHECK(ui_find("Back to free view", &at));
    robot_press(r, "Back to free view", 1);
    robot_frames(r, 30);
    CHECK(ed_tab(e)->scene->from == VIEW_FREE && !ui_find("Back to free view", &at));

    // Messages are closed here until somebody opens them, and Code keeps its own.
    CHECK(!*ed_bottom(e));
    robot_key(r, 'j', UI_CTRL);
    robot_frames(r, 2);
    CHECK(*ed_bottom(e) && e->room_bottom_open);
    e->room_bottom_open = false;
    ed_screen(e, SCREEN_CODE);
    CHECK(ed_bottom(e) == &e->bottom_open);
    ed_screen(e, SCREEN_SCENE);

    // An empty room offers a floor, and one press has it.
    write_file("scenes/attic.scene", "qge scene 2\n");
    ed_open_file(e, "scenes/attic.scene", 0);
    robot_frames(r, 3);
    CHECK(ui_find("Add a floor", &at) && room()->count == 0);
    robot_press(r, "Add a floor", 1);
    robot_frames(r, 3);
    CHECK(room()->count == 1 && strcmp(world_thing(room(), 1)->name, "floor") == 0 && !ui_find("Add a floor", &at));
    end();
}

// The cross of the window came without a word when nothing but a value that is just being typed was new.
TEST(scene_a_typed_value_and_the_cross_of_the_window) {
    if (!open_room("cross")) return;
    ed_choose(r->e, 12, false);
    robot_frames(r, 2);
    CHECK(to_value("at x"));
    robot_press(r, "at x", 1);
    robot_frame(r);
    robot_key(r, 'a', UI_CTRL);
    robot_type(r, "4.5");                                  // and no Enter
    CHECK(!ed_unsaved(r->e));
    r->in.in.quit = true;
    robot_frames(r, 3);
    CHECK(r->open && r->e->ask == ASK_UNSAVED && fabsf(world_thing(room(), 12)->at[0] - 4.5f) < 1e-6f && ed_unsaved(r->e));
    robot_key(r, UK_ENTER, 0);
    CHECK(!r->open && strstr(file_text("scenes/arena.scene"), "at = 4.5 "));
    end();
}

TEST(scene_values_say_why) {                               // U2, U5, U7
    if (!open_room("say why")) return;
    Editor *e = r->e;
    ed_choose(e, 1, false);
    robot_frames(r, 2);
    static const struct { const char *typed; float is; const char *says; } NUMBERS[] = {
        {"1,5", 1.5f, ""}, {"-0,25", -0.25f, ""}, {"abc", -0.25f, "abc is no number"}, {"1e99", -0.25f, "is no number"}, {"inf", -0.25f, "inf is no number"}, {"1.5.2", -0.25f, "is no number"},
        {"5000", 1000, "1000 is the most here"}, {"2", 2, ""},
    };
    for (size_t i = 0; i < sizeof NUMBERS / sizeof *NUMBERS; i++) {
        e->status[0] = 0;
        type_value("at x", NUMBERS[i].typed);
        CHECK(near(world_thing(room(), 1)->at[0], NUMBERS[i].is) && (NUMBERS[i].says[0] ? strstr(e->status, NUMBERS[i].says) != NULL : !strstr(e->status, "number") && !strstr(e->status, "here")));
        if (!near(world_thing(room(), 1)->at[0], NUMBERS[i].is) || !strstr(e->status, NUMBERS[i].says)) printf("  %s: %g, %s\n", NUMBERS[i].typed, (double)world_thing(room(), 1)->at[0], e->status);
    }

    // The way back for a value of one's own, with the keyboard.
    const char *says = NULL, *field = ed_kind_field(e, "hero", 0, &says);
    char name[64], line[OWN_VALUE + 40];
    CHECK(field != NULL);
    if (!field) return;
    ed_text(name, sizeof name, "own %s", field);
    type_value(name, "3");
    ed_text(line, sizeof line, "\n%s = 3\n", field);
    CHECK(strstr(tab_text(), line));
    CHECK(robot_press(r, name, 1));
    robot_frame(r);
    robot_key(r, UK_BACKSPACE, UI_ALT);
    robot_frames(r, 2);
    CHECK(!strstr(tab_text(), line) && !own_of(1, field));

    // A name has 31 letters. More are not taken, and that is said.
    robot_key(r, UK_ESCAPE, 0);
    ed_choose(e, 10, false);
    robot_frames(r, 2);
    CHECK(robot_press(r, "name", 1));
    robot_key(r, 'a', UI_CTRL);
    robot_type(r, "a pillar with a name that nobody");
    CHECK(strstr(e->status, "at most 31 letters"));
    robot_key(r, UK_ENTER, 0);
    CHECK(strcmp(world_thing(room(), 10)->name, "a pillar with a name that nobod") == 0);
    end();
}
TEST(scene_walls_go_on) {                                  // U7: a corridor without a single number
    if (!open_room("walls")) return;
    if (!open_scene("scenes/yard.scene", "qge scene 2\n")) return;
    Editor *e = r->e;
    add_by_name("wall"), add_by_name("wall"), add_by_name("wall");
    const World *w = room();
    CHECK(w->count == 3 && strcmp(w->things[0].name, "wall") == 0 && strcmp(w->things[2].name, "wall 3") == 0 && !strstr(e->status, "Called"));
    CHECK(near3(w->things[1].at, w->things[0].at[0] + 4, 0, w->things[0].at[2]) && near3(w->things[2].at, w->things[0].at[0] + 8, 0, w->things[0].at[2]));
    ed_choose(e, 1, false);                                // its end is taken: behind the last one
    add_by_name("wall");
    CHECK(near3(w->things[3].at, w->things[0].at[0] + 12, 0, w->things[0].at[2]));
    ed_scene_begin(e);
    ed_set(v->world, 4, "turn", 90, 0, 0), ed_set(v->world, 4, "scale", 6, 3, 0.5);
    ed_scene_done(e, "turned");
    add_by_name("wall");                                   // turned, and longer
    w = room();
    CHECK(near3(w->things[4].at, w->things[3].at[0], 0, w->things[3].at[2] - 6) && near(w->things[4].turn, 90) && near3(w->things[4].scale, 6, 3, 0.5f));
    ed_choose(e, 0, false);
    add_by_name("wall");                                   // nobody is chosen: where the picture looks
    CHECK(near3(room()->things[5].scale, 4, 2.5f, 0.5f));
    end();
}

TEST(scene_a_room_without_a_hero) {                        // U6: F5 in a new room, with the scripts of the template
    if (!begin("no hero")) return;
    Editor *e = r->e;
    if (!ed_new_project(e, projects, "no hero", 2)) { CHECK(!"a project"); return; }
    v = &e->scene;
    robot_key(r, UK_F1, 0);
    robot_frames(r, 3);
    if (!open_scene("scenes/yard.scene", "qge scene 2\n\n[thing]\nname = floor\nmodel = plane\nscale = 10 10 1\n\n[thing]\nkind = imp\nat = 2 0 0\n\n[thing]\nkind = door\nat = -3 0 0\n")) return;
    robot_key(r, UK_F1 + 4, 0);
    robot_wait(r, 2);
    CHECK(e->play.on && !e->play.broken && session_drew_text(e->play.session, "This room has no hero"));
    if (e->play.broken) printf("  %s\n", e->play.error);
    end();
}

TEST(scene_there_and_back) {                               // a value that is dragged away and home again changes no text, and the room must be as before, too
    if (!open_room("there and back")) return;
    Editor *e = r->e;
    static const uint32_t WHO[] = {1, 2, 8, 13};           // the hero, the floor, a pillar, a torch
    ed_scene_begin(e);
    CHECK(world_set_own(v->world, 1, "hp", "5", NULL) && world_set_own(v->world, 8, "note", "a stone", NULL) && ed_scene_done(e, "own fields"));
    for (size_t k = 0; k < sizeof WHO / sizeof *WHO; k++) {
        for (uint32_t p = 1; p < THING_TABLE.count; p++) {
            const Prop *prop = &THING_TABLE.props[p];
            const uint32_t id = WHO[k];
            const PropValue now = world_get(room(), id, p);
            const bool given = world_given(room(), id, p);
            char words[OWN_VALUE];
            PropValue other = now, back = now;
            snprintf(words, sizeof words, "%.*s", (int)now.bytes, now.bytes ? now.text : "");      // the world's own text moves
            if (prop->kind == PROP_TEXT || prop->kind == PROP_ASSET) other.text = "imp", other.bytes = 3, back.text = words;
            else if (strcmp(prop->name, "parent") == 0) other.n[0] = id == 10 ? 9 : 10;
            else for (int i = 0; i < 3; i++) other.n[i] = now.n[i] == prop->low ? fmin(prop->high, prop->low + 1) : prop->low > -1e6f ? prop->low : now.n[i] - 2;
            ed_scene_begin(e);
            if (!world_set(v->world, id, p, &other, NULL)) { ed_scene_cancel(e); continue; }
            if (given) CHECK(world_set(v->world, id, p, &back, NULL));
            else world_reset(v->world, id, p);
            CHECK(ed_scene_done(e, "there and back"));
            const bool same = as_its_text() && steps() == 1;
            if (!same) printf("  after %s of thing %u\n", prop->name, id);
            CHECK(same);
        }
    }

    // With the keyboard: back to what the kind says, although nobody has said anything else.
    ed_choose(e, 1, false);
    robot_frames(r, 2);
    robot_press(r, "scale x", 1);
    robot_frame(r);
    robot_key(r, UK_BACKSPACE, UI_ALT);
    robot_frames(r, 2);
    CHECK(as_its_text() && steps() == 1 && fabsf(world_thing(room(), 1)->scale[0] - 0.8f) < 0.001f);
    end();
}

// ---- a second look at the repairs of 007 ----
TEST(scene_what_leans_is_held_where_it_is_seen) {          // the rules keep what hangs on a leaning thing upright, and the picture leans it along
    if (!open_room("leaning hands")) return;
    Editor *e = r->e;
    e->snap = false;                                       // millimetres count here
    static const struct { const char *lean; float turn; } LEAN[] = {{"roll = 90", 0}, {"roll = 45", 0}, {"pitch = 60\nturn = 30", 30}, {"pitch = -20\nroll = 200\nscale = 1.5 1 0.5", 0}};
    for (int k = 0; k < 4; k++) {
        char text[512], path[64];
        ed_text(path, sizeof path, "scenes/leaning%d.scene", k);
        ed_text(text, sizeof text, "qge scene 2\n[thing]\nid = 1\nname = mast\nshape = none\n%s\n[thing]\nid = 2\nname = flag\nparent = 1\nat = 0.5 0 4\nmodel = box\nshape = none\n[thing]\nid = 3\nname = lamp\nparent = 1\nat = 0 -0.5 2\nshape = none\nlamp_range = 1\n[thing]\nid = 4\nname = crate\nat = 3 -3 0\nmodel = box\nturn = 20\n", LEAN[k].lean);
        if (!open_scene(path, text)) return;
        ed_choose(e, 2, false), ed_view_from(e, VIEW_ABOVE), robot_frames(r, 60);
        const Place3D p = room_place(room(), 1, e->room.art, 1);
        float x, y;
        pixel(p.m[3], p.m[7], p.m[11], &x, &y);
        robot_move(r, x + 50, y), robot_frame(r);
        CHECK(v->hot == GRAB_X);
        robot_button(r, 1, true, 1), robot_move(r, x + 60, y), robot_move(r, x + 50 + 2 / metres_wide(p.m[3], p.m[7], p.m[11]), y), robot_frames(r, 2);
        const Place3D q = room_place(v->world, 1, e->room.art, 1);
        if (!near(q.m[3] - p.m[3], 2) || !near(q.m[7], p.m[7]) || !near(q.m[11], p.m[11])) printf("  %s: %.2f %.2f %.2f\n", LEAN[k].lean, (double)(q.m[3] - p.m[3]), (double)(q.m[7] - p.m[7]), (double)(q.m[11] - p.m[11])), CHECK(!"it goes where the hand goes");
        let_go();
        robot_key(r, UK_LEFT, 0);                          // and with the keys
        const Place3D b = room_place(room(), 1, e->room.art, 1);
        CHECK(near(hypotf(b.m[3] - q.m[3], b.m[11] - q.m[11]), e->snap_by) && near(b.m[7], q.m[7]));

        const Place3D l = room_place(room(), 2, e->room.art, 1);                       // the sign of a lamp is at the lamp
        ed_choose(e, 0, false), robot_frame(r);
        pixel(l.m[3], l.m[7] + world_thing(room(), 3)->lamp_height, l.m[11], &x, &y);
        robot_click_at(r, x, y, 1), robot_frame(r);
        CHECK_EQ(chosen(), 3);

        const float *c = world_thing(room(), 4)->at;       // whoever is hung on it, or taken off it, stays where one sees it
        const float was[3] = {c[0], c[1], c[2]};
        CHECK(ed_hang(e, (uint32_t[]){4}, 1, 1));
        Place3D hung = room_place(room(), 3, e->room.art, 1);
        CHECK(near(hung.m[3], was[0]) && near(hung.m[7], was[1]) && near(hung.m[11], was[2]));
        CHECK(ed_hang(e, (uint32_t[]){4}, 1, 0) && near(world_thing(room(), 4)->at[0], was[0]) && near(world_thing(room(), 4)->at[1], was[1]) && near(world_thing(room(), 4)->at[2], was[2]));
    }
    end();
}
TEST(scene_second_look) {
    static char text[65536];
    if (!open_room("second look")) return;
    Editor *e = r->e;
    // Whoever is hung on somebody who is chosen, too, does hang there, for that one does not move.
    static const char FAMILY[] = "qge scene 2\n[thing]\nid = 1\nname = hall\nmodel = box\n[thing]\nid = 2\nname = table\nparent = 1\nmodel = box\n[thing]\nid = 3\nname = lamp\nparent = 2\nmodel = box\n[thing]\nid = 4\nname = shelf\nmodel = box\n";
    if (!open_scene("scenes/family.scene", FAMILY)) return;
    ed_choose(e, 1, false), ed_choose(e, 3, true), robot_frames(r, 2);
    drag_row("lamp", "hall");
    CHECK(room()->things[2].parent == 1 && steps() == 1 && strstr(e->status, "Hung"));
    ed_undo(e, false), ed_choose(e, 2, false), ed_choose(e, 3, true), robot_frames(r, 2);                      // but a table takes its lamp along
    drag_row("table", "shelf");
    CHECK(room()->things[1].parent == 4 && room()->things[2].parent == 2);

    // Many lamps, and everything has its lines.
    size_t n = (size_t)snprintf(text, sizeof text, "qge scene 2\n");
    for (int i = 0; i < 400; i++) n += (size_t)snprintf(text + n, sizeof text - n, "[thing]\nshape = none\nlamp_range = 6\nlamp_power = 2\nlamp_height = 2\nat = %d %d 0\n", i % 20, -(i / 20));
    if (!open_scene("scenes/lamps.scene", text)) return;
    static const uint32_t MANY[] = {1, 19, 20, 60, 160, 400};
    for (size_t k = 0; k < sizeof MANY / sizeof *MANY; k++) {
        ed_choose(e, 0, false);
        for (uint32_t i = 1; i <= MANY[k]; i++) ed_choose(e, i, true);
        robot_frames(r, 3);
        if (e->room.list.refused) printf("  %u lamps: %u lines, %u refused\n", MANY[k], e->room.list.line_count, e->room.list.refused), CHECK(!"there is room for all lines");
    }

    // The least value that a property may have is not too little. And a value that is still being pulled counts when the game starts.
    if (!open_scene("scenes/family2.scene", "qge scene 2\n[thing]\nid = 1\nname = hall\nmodel = box\nkind = imp\nhp = 4\n[thing]\nid = 2\nname = box\nmodel = box\n")) return;
    ed_choose(e, 0, false), robot_frames(r, 2), robot_press(r, "Film", 1), robot_frames(r, 2);
    e->status[0] = 0;
    type_value("exposure", "0.05");
    CHECK(!strstr(e->status, "here") && room()->scene.exposure == 0.05f && strstr(tab_text(), "exposure = 0.05\n"));
    type_value("exposure", "0.04");
    CHECK(strstr(e->status, "0.05 is the least here"));

    Rect own, place, at;                                   // with a kind, its own fields come before the picture, and the lamp has gone behind it
    ed_choose(e, 1, false), robot_frames(r, 2);
    CHECK(ui_find("own hp", &own) && ui_find("radius", &at) ? own.y < at.y : ui_find("own hp", &own));
    ed_choose(e, 2, false), robot_frames(r, 2);
    CHECK(to_value("turn") && ui_find("turn", &place));
    robot_move(r, place.x + place.w * 0.5f, place.y + place.h * 0.5f), robot_button(r, 1, true, 1);
    robot_move(r, place.x + place.w * 0.5f + 40, place.y + place.h * 0.5f), robot_frame(r);
    CHECK(v->editing && !strstr(tab_text(), "turn"));
    ed_settle(e);
    CHECK(!v->editing && strstr(tab_text(), "turn = "));
    robot_button(r, 1, false, 1);
    end();
}

static void monkey_in(const char *project, const char *scene, bool side) {
    static World fresh, world, new_world;                  // 2 MB each: comparing is faster than hashing
    if (!open_room(project)) return;                       // tests run side by side, each in a folder of its own
    Editor *e = r->e;
    Pcg32 random;
    pcg32_seed(&random, (uint64_t)test_option("scene_seed", 1), 11);
    const uint32_t rounds = (uint32_t)test_option("scene_monkey", test_rounds(1600));
    uint32_t changes = 0, others = 0, painted = 0;
    if (side && !open_scene(scene, SIDE_ROOM)) return;
    const char *last[4] = {"", "", "", ""};
    for (uint32_t n = 0; n < rounds; n++) {
        if (e->ask) e->ask = ASK_NOTHING;                  // no new projects, and no end
        if (e->screen != SCREEN_SCENE && any(&random, 4) == 0) robot_key(r, UK_ESCAPE, 0), robot_key(r, UK_F1, 0), robot_frame(r);
        if (e->screen == SCREEN_SCENE && !(ed_tab(e) && ed_as_room(ed_tab(e)))) ed_visit(e, scene), robot_frame(r);
        if (side && is_room() && !ed_side(e) && any(&random, 4) == 0) ed_visit(e, scene), robot_frame(r);                // it went to another room, and this one is about the wall
        if (side && is_room() && any(&random, 4) == 0) v->tool = TOOL_LAND, v->brush = any(&random, 8);
        const uint64_t land = is_room() ? room()->land_hash : 0;
        if (e->play.on && any(&random, 6) == 0) robot_key(r, UK_F1 + 4, UI_SHIFT);               // a game beside it takes most of the time
        const bool was_room = is_room() && v->hand == HAND_FREE;
        char path[PATH_IN];
        ed_copy(path, sizeof path, ed_tab(e) ? ed_tab(e)->path : "");
        const uint64_t text = was_room ? text_hash() : 0;
        if (was_room) memcpy(&world, room(), sizeof world);
        const uint32_t count = was_room ? ed_scene(e)->steps.change_count : 0, now = was_room ? ed_tab(e)->doc.step_now : 0;
        memmove(last, last + 1, 3 * sizeof *last);
        const bool outside = any(&random, 100) == 0;
        if (outside) somebody_writes(&random, n), last[3] = "somebody else writes", others++;
        else last[3] = monkey_does(&random);
        robot_frame(r);
        const char *wrong = NULL;
        if (e->list.refused) wrong = "the list of letters and boxes is full";
        if (is_room() && v->hand == HAND_FREE && !v->editing) {                                  // what one sees is what the text says
            SceneError error;
            if (!scene_read(&fresh, v->work, tab_text(), ed_tab(e)->doc.length, &error)) wrong = "the text has a mistake";
            else if (ed_give_kinds(e, &fresh), memcmp(&fresh, room(), sizeof fresh) != 0) wrong = "the room is not what its text says", print_difference(&fresh, room());
        }
        if (!wrong && was_room && is_room() && strcmp(path, ed_tab(e)->path) == 0 && !outside && v->hand == HAND_FREE) {
            const uint64_t new_text = text_hash();
            const SceneTab *t = ed_scene(e);
            if (new_text != text && t->steps.change_count == count && ed_tab(e)->doc.step_now == now) wrong = "the text has changed, and there is no step for it";
            if (t->steps.change_count == count + 1 && ed_tab(e)->doc.step_now == now + 1) {          // one, and not also what somebody else wrote
                changes++;
                memcpy(&new_world, room(), sizeof new_world);
                ed_undo(e, false);
                if (text_hash() != text || memcmp(room(), &world, sizeof world) != 0) wrong = "undone, it is not what it was";
                ed_undo(e, true);
                if (text_hash() != new_text || memcmp(room(), &new_world, sizeof world) != 0) wrong = "done again, it is not what it was";
            }
        }
        painted += is_room() && room()->land_hash != land;
        if (!wrong) continue;
        printf("round %u: %s. The last steps: %s, %s, %s, %s\n", n, wrong, last[0], last[1], last[2], last[3]);
        CHECK(!"the monkey found something");
        break;
    }
    printf("  %u changes undone and done again, %u by others, %u times another land\n", changes, others, painted);
    CHECK(!side || painted > rounds / 400);
    r->lost = NULL;
    end();
}
TEST(scene_monkey) { monkey_in("monkey in a room", "scenes/arena.scene", false); }                 // --scene_monkey=20000 for the whole gate, --scene_seed=2 for another one
TEST(scene_monkey_in_a_side_room) { monkey_in("monkey at the wall", "scenes/cave.scene", true); }

// ---- rooms seen from the side ----
static char cell(int x, int y) { return LAND_LETTERS[world_land(room(), (float)x + 0.5f, (float)y + 0.5f)]; }
static void paint(float x0, float y0, float x1, float y1) {        // from the middle of one cell to that of another
    hold(P3(x0 + 0.5f, y0 + 0.5f, 0), P3(x1 + 0.5f, y1 + 0.5f, 0));
    let_go();
}

TEST(scene_paints_the_land) {
    if (!open_room("painting")) return;
    Editor *e = r->e;
    robot_key(r, 'b', 0);
    CHECK(v->tool == TOOL_MOVE);                           // this room is seen from above, and has none
    if (!open_scene("scenes/cave.scene", SIDE_ROOM)) return;
    CHECK(v->seen.tilt == 0 && v->seen.turn == 0);
    float x = 0, y = 0;
    for (int i = 0; i < 4; i++) CHECK(pixel(i & 1 ? 12 : 0, i & 2 ? 8 : 0, 0, &x, &y) && ui_inside(v->shown, x, y));               // all of the land, and not the hill far behind it
    static char first[4096];
    ed_copy(first, sizeof first, tab_text());
    robot_press(r, "Paint the land (B)", 1);
    CHECK(v->tool == TOOL_LAND);

    paint(3, 5, 8, 5);                                     // rock, and a hand that is faster than the picture
    for (int c = 3; c <= 8; c++) CHECK_EQ(cell(c, 5), '#');
    CHECK(cell(2, 5) == '.' && cell(9, 5) == '.' && cell(5, 4) == '.' && strstr(tab_text(), "row = #..######..#\n") && strstr(e->status, "Painted the land"));
    robot_key(r, 'z', UI_CTRL);
    CHECK(strcmp(tab_text(), first) == 0);
    robot_key(r, 'y', UI_CTRL);
    CHECK_EQ(cell(5, 5), '#');
    r->in.mods = UI_CTRL;                                  // Ctrl takes it away again
    paint(3, 5, 8, 5);
    r->in.mods = 0;
    CHECK(strcmp(tab_text(), first) == 0);

    robot_key(r, ']', 0), robot_key(r, ']', 0);            // three metres
    CHECK_EQ(v->brush_size, 3);
    paint(6, 4, 6, 4);
    for (int c = 4; c <= 8; c++) for (int n = 2; n <= 6; n++) CHECK_EQ(cell(c, n), c > 4 && c < 8 && n > 2 && n < 6 ? '#' : '.');
    robot_key(r, 'z', UI_CTRL);

    robot_key(r, '4', 0);                                  // slopes: one cell in each column, also with the wide brush
    paint(2, 2, 4, 4);
    CHECK(cell(2, 2) == '/' && cell(3, 3) == '/' && cell(4, 4) == '/' && cell(3, 2) == '.');
    robot_press(r, "Gentle slope down (7)", 1);
    paint(6, 2, 9, 2);
    CHECK(cell(6, 2) == 'c' && cell(7, 2) == 'd' && cell(8, 2) == 'c' && cell(9, 2) == 'd');
    robot_key(r, '3', 0);
    paint(5, 5, 9, 5);                                     // three metres wide, and one high
    CHECK(cell(4, 5) == '=' && cell(10, 5) == '=' && cell(7, 4) == '.' && cell(7, 6) == '.');
    robot_key(r, '8', 0);                                  // what is there
    paint(3, 3, 3, 3);
    CHECK(v->brush == 3);

    robot_key(r, '1', 0), robot_key(r, '[', 0), robot_key(r, '[', 0);           // beside the land: it grows, and goes on as it was at its border
    CHECK_EQ(v->brush_size, 1);
    const uint64_t before = room()->land_hash;
    ed_scene(e)->camera.distance *= 1.4f, robot_frames(r, 2);
    r->in.mods = UI_CTRL;
    paint(11, 3, 13, 3);
    r->in.mods = 0;
    CHECK(room()->land.w == 14 && room()->land.x == 0 && cell(13, 3) == '.' && cell(12, 4) == '#' && cell(13, 0) == '#');
    robot_key(r, 'z', UI_CTRL);
    CHECK(room()->land_hash == before);

    const uint32_t count = steps();                        // Esc in the middle, and a stroke that changes nothing
    hold(P3(3.5f, 5.5f, 0), P3(8.5f, 6.5f, 0));
    CHECK(v->hand == HAND_PAINT && room()->land_hash != before);
    robot_key(r, UK_ESCAPE, 0);
    CHECK(room()->land_hash == before && v->hand == HAND_FREE);
    let_go();
    paint(0, 0, 3, 0);
    CHECK(steps() == count && room()->land_hash == before);

    robot_press(r, "New scene", 1);                        // the next room lies beside this one
    robot_type(r, "next");
    robot_key(r, UK_ENTER, 0), robot_frames(r, 3);
    CHECK(room()->scene.side && room()->land.x == 12 && room()->land.y == 0 && room()->land.w == 40 && cell(12, 5) == '.' && cell(12, 3) == '#');
    end();
}

TEST(scene_things_in_a_side_room) {
    if (!open_room("at the wall") || !open_scene("scenes/cave.scene", SIDE_ROOM)) return;
    Editor *e = r->e;
    const Move *m = &v->move;
    hold(P3(4, 2.5f, 0.5f), P3(6.1f, 4.4f, 0.5f));         // over the wall, and never into it
    CHECK(v->hand == HAND_HOLD && strcmp(m->text, "x +2   z +2") == 0);
    let_go();
    CHECK(chosen() == 1 && near3(world_thing(room(), 1)->at, 6, 4, 0));
    robot_key(r, UK_UP, 0), robot_key(r, UK_LEFT, 0), robot_key(r, UK_PAGE_UP, 0);
    CHECK(near3(world_thing(room(), 1)->at, 5.75f, 4.25f, 0.25f));
    robot_key(r, UK_PAGE_DOWN, 0);
    take_tool(TOOL_TURN);                                  // it turns like the hand of a clock
    const float out = 0.86f * fminf(fmaxf(0.22f * fminf(v->shown.w, v->shown.h), 56), 86);
    float x = 0, y = 0;
    CHECK(pixel(5.75f, 4.25f, 0, &x, &y));
    robot_drag(r, x, y - out, x + out, y, 1);
    CHECK(near(fabsf(world_thing(room(), 1)->roll), 90) && world_thing(room(), 1)->turn == 0);
    const Place3D seen = room_place(room(), 0, NULL, 1);   // and its head goes to where the hand went
    CHECK(near(seen.m[1] * seen.m[5], 0) && seen.m[1] > 0.99f);
    take_tool(TOOL_MOVE);
    ed_choose(e, 0, false), robot_frames(r, 2);
    CHECK(ed_add_recipe(e, "Lamp"));                       // new things stand at the wall
    CHECK(near(world_thing(room(), chosen())->at[2], 0));
    click_place(9, 6, -12, 1);                             // the hill far behind is there for the mouse, too
    CHECK_EQ(chosen(), 2);
    robot_press(r, "From the front", 1), robot_frames(r, 20);                // without perspective
    CHECK(v->seen.angle == 0 && v->seen.tilt == 0);
    end();
}

TEST(scene_undo_goes_far) {                                // 500 steps at least, or 32 MB; then the oldest go first and the others stay right
    static char text[SCENE_CAP / 4], first[SCENE_CAP / 4];
    static uint64_t seen[1200];
    if (!open_room("many steps")) return;
    Editor *e = r->e;
    ed_copy(first, sizeof first, tab_text());
    ed_choose(e, 10, false);
    for (int i = 0; i < 600; i++) ed_nudge(e, i % 40 < 20 ? 1 : -1, 0, 0);
    CHECK_EQ(steps(), 600);
    CHECK(near3(world_thing(room(), 10)->at, 8, 0, 4));
    uint32_t back = 0;
    for (; ed_tab(e)->doc.step_now > 0 && back < 1000; back++) ed_undo(e, false);
    CHECK_EQ(back, 600);
    CHECK(strcmp(tab_text(), first) == 0);

    // Each step moves the first and the last thing of a long file, so it holds nearly all of it twice.
    size_t n = (size_t)snprintf(text, sizeof text, "qge scene 2\n");
    for (uint32_t i = 1; i <= 1000; i++) n += (size_t)snprintf(text + n, sizeof text - n, "\n[thing]\nid = %u\nmodel = box\nshape = box\nsolid = yes\ntint = #a89d8f\nat = %u -%u 0\n", i, i % 40, i / 40);
    if (!open_scene("scenes/long.scene", text)) return;
    ed_choose(e, 1, false), ed_choose(e, 1000, true);
    enum { MANY = 330 };
    for (uint32_t i = 0; i < MANY; i++) seen[i] = text_hash(), ed_nudge(e, 1, 0, 0);
    CHECK_EQ(steps(), MANY);
    uint32_t wrong = 0;
    for (back = 0; ed_tab(e)->doc.step_now > 0; back++) {
        ed_undo(e, false);
        wrong += back + 1 > MANY || text_hash() != seen[MANY - back - 1];
    }
    printf("  a file of %u bytes that is changed at both ends: %u steps of %u are kept\n", ed_tab(e)->doc.length, back, (uint32_t)MANY);
    CHECK_EQ(wrong, 0);
    CHECK(back >= 32u * 1024 * 1024 / (2 * ed_tab(e)->doc.length + 64) - 2 || back == MANY);
    end();
}

TEST(scene_never_writes_what_it_cannot_read) {             // it would be gone from the screen, and only a person who reads scene files could bring it back
    if (!open_room("cannot read")) return;
    Editor *e = r->e;
    if (!open_scene("scenes/high.scene", "qge scene 2\n\n[thing]\nid = 2147482496\nname = Hall\n")) return;
    ed_choose(e, 2147482496, false);
    const uint64_t before = room_hash(), text = text_hash();
    CHECK(ed_add_thing(e, "model=box\n", "", NULL) == 0);
    CHECK(strcmp(e->status, "Not changed: an id in this scene is too high") == 0 && e->status_kind == SAY_BAD);
    CHECK(room() && !v->broken && room()->count == 1 && room_hash() == before && text_hash() == text && steps() == 0 && chosen() == 2147482496);
    ed_nudge(e, 1, 0, 0);                                  // everything else goes on
    CHECK(steps() == 1 && world_thing(room(), 2147482496)->at[0] != 0);
    end();
}

TEST(scene_pastes_all_or_nothing) {
    if (!open_room("pasted or nothing")) return;
    Editor *e = r->e;
    // The word [thing] in a remark is no thing. Nor is the head of a file, or its settings.
    static const char *const NOTHING[] = {"# old [thing]\n", "qge scene 2\n\n[scene]\nsun_turn = 3\n", "hello"};
    for (size_t i = 0; i < sizeof NOTHING / sizeof *NOTHING; i++) {
        plat_copy_text(NOTHING[i]);
        robot_key(r, 'v', UI_CTRL);
        CHECK(steps() == 0 && strcmp(e->status, "There are no things in the clipboard") == 0);
        e->status[0] = 0;
    }

    // A scene has 4,096 own fields. Copies with less than the first ones had would be another game, and nobody would know.
    static char text[SCENE_CAP / 4];
    size_t n = (size_t)snprintf(text, sizeof text, "qge scene 2\n");
    for (uint32_t i = 1; i <= 800; i++) n += (size_t)snprintf(text + n, sizeof text - n, "\n[thing]\nid = %u\nat = %u -%u 0\nhp = 1\na = 1\nb = 1\nc = 1\nd = 1\n", i, i % 40, i / 40);
    if (!open_scene("scenes/own.scene", text)) return;
    ed_choose(e, 0, false);
    for (uint32_t i = 1; i <= 50; i++) ed_choose(e, i, true);
    robot_key(r, 'd', UI_CTRL);
    CHECK(strcmp(e->status, "Not duplicated: the room is full: no more fields fit") == 0);
    CHECK(room()->count == 800 && steps() == 0 && how_many() == 50 && strcmp(tab_text(), text) == 0);
    robot_key(r, 'c', UI_CTRL), robot_key(r, 'v', UI_CTRL);
    CHECK(strcmp(e->status, "Not pasted: the room is full: no more fields fit") == 0);
    CHECK(room()->count == 800 && steps() == 0 && strcmp(tab_text(), text) == 0);
    ed_choose(e, 0, false);
    for (uint32_t i = 1; i <= 19; i++) ed_choose(e, i, true);                                    // and as many as there is room for
    robot_key(r, 'd', UI_CTRL);
    OwnField last;
    CHECK(room()->count == 819 && steps() == 1 && world_own(room(), 819, 4, &last) && strcmp(last.name, "d") == 0);

    // More things than there may be.
    robot_key(r, 'z', UI_CTRL);
    ed_choose(e, 0, false);
    n = (size_t)snprintf(text, sizeof text, "qge scene 2\n");
    for (uint32_t i = 1; i <= 1000; i++) n += (size_t)snprintf(text + n, sizeof text - n, "\n[thing]\nid = %u\n", i);
    if (!open_scene("scenes/crowd.scene", text)) return;
    for (uint32_t i = 1; i <= 25; i++) ed_choose(e, i, true);
    robot_key(r, 'd', UI_CTRL);
    CHECK(room()->count == 1000 && steps() == 0 && strstr(e->status, "a scene has at most 1,024 things") != NULL);
    end();
}
