// Draws what a player sees of a finished game besides the game: the pause screen and the pages behind it, in the sizes that people have.
//   ship_shots <game folder> <empty output folder>
#include "ship/robot.h"
#include <stdio.h>
#include <stdlib.h>

static const struct { int w, h; } SIZES[] = {{1280, 720}, {1920, 1080}, {2560, 1440}, {1280, 800}};
enum { SIZE_COUNT = sizeof SIZES / sizeof *SIZES };
static GpuTexture targets[SIZE_COUNT];
static uint8_t *pixels;
static const char *folder;

static void shot(ShipRobot *r, const char *name) {
    for (int k = 0; k < SIZE_COUNT; k++) {
        const int w = SIZES[k].w, h = SIZES[k].h;
        char path[600];
        r->in.width = w, r->in.height = h;
        robot_frames(r, 2);
        gpu_frame_size((uint32_t)w, (uint32_t)h);
        bool ok = gpu_begin(NULL, NULL);
        if (ok) ship_draw(r->s, w, h, targets[k]), gpu_end();
        ok = ok && gpu_readback(targets[k], pixels, (size_t)w * (size_t)h * 4);
        snprintf(path, sizeof path, "%s/%s-%dx%d.ppm", folder, name, w, h);
        FILE *f = ok ? fopen(path, "wb") : NULL;
        if (!f) printf("ship_shots: cannot make %s: %s\n", path, gpu_error()), exit(1);
        fprintf(f, "P6\n%d %d\n255\n", w, h);
        for (int i = 1; i < w * h; i++) memmove(pixels + i * 3, pixels + i * 4, 3);
        fwrite(pixels, 3, (size_t)w * (size_t)h, f);
        fclose(f);
    }
}
static void settle(ShipRobot *r) {                         // until the disk has everything
    for (int i = 0; i < 5000 && ship_writes(r->s); i++) robot_frame(r), plat_sleep_ns(1000000);
    robot_frames(r, 2);
}
static void click(ShipRobot *r, const char *label, float along) {
    if (!robot_click(r, label, along)) printf("ship_shots: there is no \"%s\"\n", label), exit(1);
}

int main(int argc, char **argv) {
    if (argc != 3) { printf("usage: ship_shots <game folder> <output folder>\n"); return 2; }
    folder = argv[2];
    char saves[600];
    static uint8_t splash[920 * 340 * 4];
    snprintf(saves, sizeof saves, "%s/", folder);
    if (!plat_init(PLAT_NULL, "shots", 2560, 1440, true)) return 1;
    GameAbout about;
    app_about(argv[1], &about);
    for (int large = 1; large <= 2; large++) {
        char path[600];
        const int w = 460 * large, h = 170 * large;
        if (!app_draw_splash(about.title, large == 1 ? about.maker : "Somebody with a long name and friends", splash, w, h)) printf("ship_shots: no picture\n");
        snprintf(path, sizeof path, "%s/splash-%d.ppm", folder, large);
        FILE *f = fopen(path, "wb");
        if (!f) return 1;
        fprintf(f, "P6\n%d %d\n255\n", w, h);
        for (int i = 0; i < w * h; i++) fwrite(splash + i * 4, 3, 1, f);
        fclose(f);
    }
    Ship *s = ship_open(argv[1], saves, GPU_OFFSCREEN, NULL);
    if (!s) { printf("ship_shots: %s\n", ship_error()); return 1; }
    for (int k = 0; k < SIZE_COUNT; k++) targets[k] = gpu_texture((uint32_t)SIZES[k].w, (uint32_t)SIZES[k].h, 1, GPU_RGBA8, true, "shot");
    gpu_seal();
    pixels = malloc(2560 * 1440 * 4);
    ShipRobot r = robot_start(s, 1920, 1080);
    robot_frames(&r, 90);
    shot(&r, "0-game");
    robot_key(&r, PKEY_ESCAPE, 41);
    robot_key(&r, PKEY_DOWN, 81);
    shot(&r, "1-pause");
    if (robot_click(&r, "Controls", 0.2f)) {
        shot(&r, "2-keys");
        click(&r, "Dash", 0.5f);
        shot(&r, "3-asks");
        robot_key(&r, 'e', 8);                             // which is Use already
        shot(&r, "4-both");
        click(&r, "Leave it as it was", 0.2f);
        click(&r, "Back", 0.2f);
    }
    if (robot_click(&r, "Achievements", 0.2f)) {
        shot(&r, "8-achievements");
        click(&r, "Back", 0.2f);
    }
    if (robot_click(&r, "Saved games", 0.2f)) {            // one that is played, one from yesterday, and an empty place
        shot(&r, "9-saves-empty");
        click(&r, "Game 2", 0.2f);
        settle(&r);
        robot_frames(&r, 200);
        robot_key(&r, PKEY_ESCAPE, 41);
        settle(&r);
        click(&r, "Saved games", 0.2f);
        robot_key(&r, PKEY_UP, 82);
        robot_key(&r, PKEY_RIGHT, 79);
        shot(&r, "9-saves");
        robot_key(&r, PKEY_ENTER, 40);
        shot(&r, "9-erase");
        click(&r, "Keep it", 0.2f);
        click(&r, "Back", 0.2f);
    }
    click(&r, "Licences", 0.2f);
    shot(&r, "7-licences");
    click(&r, "Back", 0.2f);
    click(&r, "Start over", 0.2f);
    shot(&r, "5-again");
    ship_break(s, "main.lua:12: attempt to index a nil value");
    shot(&r, "6-broken");
    ship_close(s);
    free(pixels);
    return 0;
}
