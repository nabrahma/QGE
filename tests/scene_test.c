// Rooms in the editor: playing them, and building them on the Scene screen. A robot uses mouse and keys as a person would.
// S01 to S03 are the lines of docs/features.json. The project is a copy of tests/room, with a model that was cooked for it.
#include "base/test.h"
#include "cooked.h"
#include "editor/robot_home.h"
#include <math.h>

static bool make_room(const char *name) {                  // the project, open
    static const char *const FILES[] = {"main.lua", "hero.lua", "imp.lua", "arrow.lua", "torch.lua", "scenes/arena.scene", "scenes/cellar.scene"};
    char from[ED_PATH], to[ED_PATH], folder[ED_PATH];
    ed_text(folder, sizeof folder, "%s/%s", projects, name);
    ed_text(to, sizeof to, "%s/scenes", folder);
    CHECK(plat_make_folder(to));
    for (size_t i = 0; i < sizeof FILES / sizeof *FILES; i++) {
        ed_text(from, sizeof from, QGE_SOURCE "/tests/room/%s", FILES[i]);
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
    replace_in("scenes/arena.scene", "at = 0 0 3", "at = 0 0 6");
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
