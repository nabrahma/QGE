// Draws fixed scenes of the game without a window, for people to look at and for ./check slice.
//   shots <game folder> <output folder> [scene]
// A game with a room is played by a robot instead, and drawn at the ticks that are asked for:
//   shots <game folder> <output folder> [tick ...]
#include "desk/app.h"
#include "desk/robot.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

typedef struct { const char *name; int x, y; } Shot;      // the cursor, in canvas units
static const Shot SCENES[] = {{"start", 1200, 700}, {"lens", 610, 298}, {"stamps", 1300, 640}, {"zoom", 616, 355}, {"report", 960, 900}, {"error", 960, 700}};
static const int SIZES[][2] = {{1280, 720}, {1280, 800}, {1920, 1080}, {2560, 1440}, {3840, 2160}, {3440, 1440}};

static void hold(App *a, int x, int y, uint32_t buttons, int wheel, uint16_t keys, int ticks) {
    for (int i = 0; i < ticks; i++) {
        InputFrame in = {.cursor_x = (int16_t)(x * 16), .cursor_y = (int16_t)(y * 16), .buttons = input_buttons(buttons, i ? 0 : wheel), .keys = keys};
        a->rules.step(a->session, &in);
    }
}
static void stamp(App *a, int x, int y, uint16_t key) {
    hold(a, x, y, 0, 0, key, 1);
    hold(a, x, y, BUTTON_RIGHT, 0, 0, 1);
    hold(a, x, y, 0, 0, 0, 1);
}
static void drag(App *a, int x, int y, int to_x, int to_y, int wheel) {
    hold(a, x, y, 0, 0, 0, 1);
    hold(a, x, y, BUTTON_LEFT, wheel, 0, 1);
    hold(a, to_x, to_y, BUTTON_LEFT, 0, 0, 2);
    hold(a, to_x, to_y, 0, 0, 0, 2);
}

static void prepare(App *a, const Shot *scene) {
    session_start(a->session, 1);
    session_notice(a->session, strcmp(scene->name, "stamps") == 0 ? "Saved" : NULL);   // as after F5
    hold(a, scene->x, scene->y, 0, 0, 0, 40);
    if (strcmp(scene->name, "lens") == 0) {
        hold(a, scene->x, scene->y, 0, 0, KEY_LENS, 2);
    } else if (strcmp(scene->name, "zoom") == 0) {
        hold(a, scene->x, scene->y, 0, 7, KEY_LENS, 2);    // about 19x
    } else if (strcmp(scene->name, "stamps") == 0) {
        stamp(a, 300, 900, KEY_REFUSE);
        stamp(a, 760, 890, KEY_CONNECT);
        drag(a, 900, 60, 940, 90, 1);
        stamp(a, 500, 200, KEY_CONNECT);
        hold(a, 0, 0, 0, 0, 0, 130);
        drag(a, 1440, 230, 1240, 420, -1);
        stamp(a, 1250, 560, KEY_CONNECT);
        hold(a, 1180, 450, 0, 0, 0, 1);
        hold(a, 1180, 450, BUTTON_LEFT, 0, 0, 2);          // still in the hand
        hold(a, scene->x, scene->y, BUTTON_LEFT, 0, 0, 1);
    } else if (strcmp(scene->name, "report") == 0) {
        static const int answers[6] = {1, 5, 2, 12, 0, 2};
        for (int i = 0; i < 6; i++) {
            if (answers[i]) stamp(a, 320, 110 + answers[i] * 70, KEY_CONNECT);
            else stamp(a, 1440, 370, KEY_REFUSE);
            hold(a, scene->x, scene->y, 0, 0, 0, 130);
        }
    } else if (strcmp(scene->name, "error") == 0) {
        static const char broken[] = "local game = {}\n\nfunction game.on_tick(state, input)\n  state.wait = = 90\nend\nreturn game\n";
        ScriptFile f = {"main.lua", broken, sizeof broken - 1};
        session_load_scripts(a->session, &f, 1);
    }
}

static bool write_ppm(const char *path, const uint8_t *rgba, int w, int h) {
    FILE *f = fopen(path, "wb");
    if (!f) return false;
    fprintf(f, "P6\n%d %d\n255\n", w, h);
    for (int i = 0; i < w * h; i++) fwrite(rgba + (size_t)i * 4, 1, 3, f);
    return fclose(f) == 0;
}

enum { SIZE_COUNT = sizeof SIZES / sizeof *SIZES };
static bool take_picture(App *a, GpuTexture target, size_t size, int x, int y, const char *folder, const char *name, uint8_t *pixels) {
    const int w = SIZES[size][0], h = SIZES[size][1];
    if (!gpu_begin(NULL, NULL)) return printf("shots: %s\n", gpu_error()), false;
    app_draw(a, 1, plat_view(w, h), w, h, (int16_t)x, (int16_t)y, target);
    gpu_end();
    char path[512];
    snprintf(path, sizeof path, "%s/%s-%dx%d.ppm", folder, name, w, h);
    return (gpu_readback(target, pixels, (size_t)w * (size_t)h * 4) && write_ppm(path, pixels, w, h)) || (printf("shots: cannot write %s\n", path), false);
}

static bool room_shots(App *a, const GpuTexture *targets, const char *folder, char **ticks, int count, uint8_t *pixels) {
    static char *usual[] = {"2", "400"};
    if (!count) ticks = usual, count = 2;
    session_start(a->session, 1);
    Robot r = new_robot(1);
    uint32_t tick = 0;
    for (int k = 0; k < count; k++) {
        const uint32_t until = (uint32_t)strtoul(ticks[k], NULL, 10);
        InputFrame in = {.cursor_x = r.in.cursor_x, .cursor_y = r.in.cursor_y};
        for (; tick < until; tick++) {
            in = robot(&r, tick);
            a->rules.step(a->session, &in);
        }
        char name[32];
        snprintf(name, sizeof name, "room-%05u", tick);
        for (size_t i = 0; i < SIZE_COUNT; i += 4)                   // the smallest, and 4K, which is drawn with fewer pixels
            if (!take_picture(a, targets[i], i, in.cursor_x, in.cursor_y, folder, name, pixels)) return false;
        printf("%s: %u things, %u lamps, %u marks, %u sparks, %u did not fit\n", name, a->room->item_count, a->room->lamp_count, a->room->mark_count, a->room->spark_count,
               a->room->refused);
    }
    return true;
}

int main(int argc, char **argv) {
    static App a;
    if (argc < 3) return printf("usage: shots <game folder> <output folder> [scene, or ticks of a room]\n"), 2;
    if (!plat_init(PLAT_NULL, "shots", 1920, 1080, true) || !app_open(&a, argv[1]) || !app_open_graphics(&a, GPU_OFFSCREEN, NULL, false))
        return printf("shots: %s %s\n", plat_error(), app_error()), 1;
    GpuTexture targets[SIZE_COUNT];
    for (size_t i = 0; i < SIZE_COUNT; i++) targets[i] = gpu_texture((uint32_t)SIZES[i][0], (uint32_t)SIZES[i][1], 1, GPU_RGBA8, true, "shot");
    gpu_seal();
    uint8_t *pixels = malloc((size_t)3840 * 2160 * 4);
    if (session_has_room(a.session)) {
        const bool ok = room_shots(&a, targets, argv[2], argv + 3, argc - 3, pixels);
        free(pixels);
        app_close(&a);
        return ok ? 0 : 1;
    }
    for (size_t k = 0; k < sizeof SCENES / sizeof *SCENES; k++) {
        const Shot *scene = &SCENES[k];
        if (argc > 3 && strcmp(argv[3], scene->name) != 0) continue;
        for (size_t i = 0; i < SIZE_COUNT; i++) {
            prepare(&a, scene);
            if (!take_picture(&a, targets[i], i, scene->x * 16, scene->y * 16, argv[2], scene->name, pixels)) return 1;
        }
        printf("%s: %u instances, %u in the lens, %u did not fit\n", scene->name, a.desk.inst_count, a.lens.inst_count, a.desk.refused + a.lens.refused);
    }
    free(pixels);
    app_close(&a);
    return 0;
}
