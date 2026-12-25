// A place for a test of the editor: an empty folder with settings and projects, the robot, and files of the open project. For
// editor_test.c and tests/scene_test.c, which include base/test.h first. The folders have spaces and an umlaut, because people's folders do.
#ifndef QGE_ROBOT_HOME_H
#define QGE_ROBOT_HOME_H
#include "editor/robot.h"

static Robot robot, *r = &robot;
static char home[ED_PATH], projects[ED_PATH];              // of this test: the settings, and the projects

// ---- a clean place for every test ----
static inline void remove_tree(const char *path) {
    char names[16 * 1024], inside[ED_PATH];
    if (plat_list_folder(path, names, sizeof names) < 0) return;
    for (char *at = names, *end; (end = strchr(at, '\n')) != NULL; at = end + 1) {
        *end = 0;
        bool folder = end > at && end[-1] == '/';
        if (folder) end[-1] = 0;
        if (!ed_join(inside, sizeof inside, path, "/", at)) continue;
        if (folder) remove_tree(inside);
        else plat_delete(inside);
    }
    plat_delete(path);
}

static inline bool open_editor(void) {
    Editor *e = editor_open(GPU_NULL, NULL, home);
    CHECK(e != NULL);
    if (!e) {
        printf("%s\n", editor_error());
        return false;
    }
    gpu_seal();
    robot_start(r, e, 1600, 900, 1.25f);
    e->seed = (uint64_t)test_option("robot_seed", 1);
    ed_copy(e->projects_folder, sizeof e->projects_folder, projects);
    robot_frames(r, 2);
    return true;
}

static inline bool begin(const char *name) {
    CHECK(plat_init(PLAT_NULL, "editor_test", 1600, 900, true));
    snprintf(home, sizeof home, "%s/editor_test/%s \xC3\xBC/", QGE_BUILD, name);
    remove_tree(home);
    ed_join(projects, sizeof projects, home, "my games", "");
    CHECK(plat_make_folder(projects));
    return open_editor();
}
static inline void end(void) {
    CHECK(r->lost == NULL);
    if (r->lost) printf("not on the screen: %s\n", r->lost);
    CHECK_EQ(r->e->list.refused, 0);
    editor_close(r->e);
    remove_tree(home);
    plat_shutdown();
}

static inline void write_file(const char *path, const char *text) {
    char full[ED_PATH];
    ed_full_path(r->e, path, full);
    CHECK(plat_write_file(full, text, strlen(text)));
}
static inline const char *file_text(const char *path) {           // "" when it is not there
    static char text[256 * 1024];
    char full[ED_PATH];
    ed_full_path(r->e, path, full);
    int64_t n = plat_read_file(full, text, sizeof text - 1);
    text[n > 0 ? n : 0] = 0;
    return text;
}
static inline bool file_there(const char *path) {
    char full[ED_PATH];
    ed_full_path(r->e, path, full);
    return plat_file_size(full) >= 0;
}
static inline uint64_t world(void) { return sim_hash(&r->e->play.rules); }              // of the running game
#endif
