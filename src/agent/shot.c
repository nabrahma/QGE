// `qge shot`: a picture of one tick, or of up to twelve in one, because looking costs by the size of a picture and not by what is in it.
#include "agent/inner.h"
#include "text/text.h"
#include <stdio.h>
#include <string.h>

enum { CELLS_MAX = 12, SHEET_W = 1536, GAP = 4, LABEL_H = 22, SHOT_W = 960, SHOT_H = 540, SHOT_MAX_W = 1920, SHOT_MAX_H = 1080 };
static const uint32_t PAPER = 0xFF1C1814, LABEL = 0xFFC2D8E2;                          // red in the low byte

static struct {
    bool       gpu;
    GpuTexture target;
    uint32_t   w, h;                                       // of one picture
    uint32_t   columns, rows, count, step;                 // of the sheet; count 0 = no sheet
    uint32_t   sheet_w, sheet_h;
    PlatView   view;
    uint8_t   *cell, *sheet, *png;
    const char *failed;
} S;

static bool draw_cell(Walk *w) {
    App *a = &w->app;
    const int width = (int)S.w, height = (int)S.h;
    const int16_t x = w->frame.cursor_x, y = w->frame.cursor_y;
    if (S.gpu) {
        if (!gpu_begin(NULL, NULL)) return false;
        app_draw(a, 1, S.view, width, height, x, y, S.target);
        gpu_end();
        return gpu_readback(S.target, S.cell, (size_t)S.w * S.h * 4);
    }
    // Without a graphics card the slow reference of src/draw2d makes the same picture.
    DrawSources sources = {0};
    text_sources(&sources);
    session_draw(a->session, 1, S.view, width, height, x, y, &a->desk, &a->lens);
    for (size_t i = 0; i < (size_t)S.w * S.h; i++) memcpy(S.cell + i * 4, (const uint8_t[4]){0, 0, 0, 255}, 4);
    draw2d_raster(&a->desk, &sources, S.cell, S.w, S.h);
    if (a->lens.inst_count) draw2d_raster(&a->lens, &sources, S.cell, S.w, S.h);
    return true;
}

static uint32_t cell_x(uint32_t i) { return i % S.columns * (S.w + GAP); }
static uint32_t cell_y(uint32_t i) { return i / S.columns * (S.h + LABEL_H + GAP); }

bool shot_visit(Walk *w) {
    if (!S.count || w->tick < w->o->from || (w->tick - w->o->from) % S.step != 0) return true;
    uint32_t i = (w->tick - w->o->from) / S.step;
    if (i >= S.count) return true;
    if (!draw_cell(w)) { S.failed = gpu_error(); return false; }
    for (uint32_t y = 0; y < S.h; y++)
        memcpy(S.sheet + ((size_t)(cell_y(i) + LABEL_H + y) * S.sheet_w + cell_x(i)) * 4, S.cell + (size_t)y * S.w * 4, (size_t)S.w * 4);
    return true;
}

static void draw_labels(Walk *w) {                         // the tick above each picture
    DrawList *l = &w->app.desk;
    DrawSources sources = {0};
    char text[32];
    text_sources(&sources);
    draw_list_clear(l);
    for (uint32_t i = 0; i < S.count; i++) {
        snprintf(text, sizeof text, "tick %u", w->o->from + i * S.step);
        text_draw(l, text_layout(text, 16, 0), (float)cell_x(i) + 6, (float)cell_y(i), LABEL, 0, 0, TEXT_AUTO);
    }
    draw_list_finish(l);
    draw2d_raster(l, &sources, S.sheet, S.sheet_w, S.sheet_h);
}

// How large everything becomes. False: the command is not right, and that was said.
static bool plan(const Options *o) {
    const uint32_t part_w = o->crop[2] ? (uint32_t)o->crop[2] : CANVAS_W, part_h = o->crop[2] ? (uint32_t)o->crop[3] : CANVAS_H;
    memset(&S, 0, sizeof S);
    if (o->sheet) {
        uint32_t ticks = o->to - o->from;
        S.step = o->step == NOT_GIVEN ? (ticks + CELLS_MAX - 1) / CELLS_MAX : o->step;
        S.count = (ticks + S.step - 1) / S.step;
        if (S.count > CELLS_MAX) {
            wrong_use("--sheet %u:%u:%u would be %u pictures, and %d fit. With a step of %u they do", o->from, o->to, S.step, S.count, CELLS_MAX, (ticks + CELLS_MAX - 1) / CELLS_MAX);
            return false;
        }
        if (o->at != NOT_GIVEN || o->width) { wrong_use("--sheet has its own ticks and its own size: leave out --at and --size"); return false; }
        static const uint8_t COLUMNS[CELLS_MAX + 1] = {0, 1, 2, 3, 2, 3, 3, 4, 4, 3, 4, 4, 4};
        S.columns = COLUMNS[S.count];
        S.rows = (S.count + S.columns - 1) / S.columns;
        S.w = (SHEET_W - (S.columns - 1) * GAP) / S.columns;
        if (S.w > SHOT_W) S.w = SHOT_W;
    } else {
        S.w = o->width ? o->width : SHOT_W;
    }
    S.h = o->height && !o->sheet ? o->height : S.w * part_h / part_w;
    if (S.h > SHOT_MAX_H) {                                // a high and narrow part
        S.h = SHOT_MAX_H;
        S.w = S.h * part_w / part_h;
    }
    if (S.w > SHOT_MAX_W || S.w < 16 || S.h < 16) { wrong_use("this picture would be %u x %u pixels. From 64 x 64 to 1920 x 1080 is possible", S.w, S.h); return false; }
    S.sheet_w = o->sheet ? S.columns * S.w + (S.columns - 1) * GAP : S.w;
    S.sheet_h = o->sheet ? S.rows * (S.h + LABEL_H) + (S.rows - 1) * GAP : S.h;
    float sx = (float)S.w / (float)part_w, sy = (float)S.h / (float)part_h;
    S.view.scale = sx < sy ? sx : sy;
    S.view.x = ((float)S.w - (float)part_w * S.view.scale) * 0.5f - (float)o->crop[0] * S.view.scale;
    S.view.y = ((float)S.h - (float)part_h * S.view.scale) * 0.5f - (float)o->crop[1] * S.view.scale;
    return true;
}

static Path picture_path(const Walk *w) {
    char name[128], what[64];
    if (w->o->out) return path_join(w->o->out, "", "");
    snprintf(name, sizeof name, "%.*s", 60, w->name[0] ? path_name(w->name) : "nobody");
    char *dot = strrchr(name, '.');
    if (dot && dot != name) *dot = 0;
    if (S.count) snprintf(what, sizeof what, "-%u-%u", w->o->from, w->o->to);
    else snprintf(what, sizeof what, "-%u", w->tick);
    Path folder = path_join(w->o->folder, "/.qge/shots/", "");
    plat_make_folder(folder.text);
    return path_join(folder.text, name, path_join(what, w->o->crop[2] ? "-crop" : "", ".png").text);
}

static bool open_pictures(Walk *w) {
    Arena *a = &w->arena;
    S.gpu = !w->o->cpu && walk_graphics(w, true);
    if (S.gpu) {
        S.target = gpu_texture(S.w, S.h, 1, GPU_RGBA8, true, "shot");
    } else {
        gpu_shutdown();
        if (!walk_graphics(w, false)) return false;
        if (!w->o->cpu) say("there is no graphics card that can be used here, so this was drawn the slow way. It looks the same");
    }
    if (session_has_room(w->app.session)) warning("the things of a room are not drawn yet, only papers and what on_draw writes. `qge state --path room` says where they are");
    gpu_seal();
    S.cell = arena_push(a, (size_t)S.w * S.h * 4, 16);
    S.sheet = S.count ? arena_push(a, (size_t)S.sheet_w * S.sheet_h * 4, 16) : S.cell;
    S.png = arena_push(a, png_room(S.sheet_w, S.sheet_h), 16);
    if (!S.cell || !S.sheet || !S.png) { mistake("not enough memory for the picture"); return false; }
    for (size_t i = 0; S.count && i < (size_t)S.sheet_w * S.sheet_h; i++) memcpy(S.sheet + i * 4, &PAPER, 4);
    return true;
}

int shot_command(const Options *o) {
    if (!plan(o)) return 2;
    if (o->out && (strlen(o->out) < 5 || strcmp(o->out + strlen(o->out) - 4, ".png") != 0)) return wrong_use("--out %s: a picture is a .png file", o->out);
    Walk *w = walk_open(o, FOR_SHOT);
    if (!w) return end_fail("the game does not load");
    int code = 1;
    if (!walk_hands(w, o->input, NULL) || !open_pictures(w)) {
        end_fail("no picture was made");
    } else if (!walk_to(w, S.count ? o->from + (S.count - 1) * S.step : o->at)) {
        end_fail("no picture was made");
        code = 2;
    } else if (!walk_run(w)) {
        if (S.failed) mistake("the picture was not drawn: %s", S.failed);
        end_fail("the game stopped in tick %u, so there is no picture", w->tick);
    } else if (!S.count && !draw_cell(w)) {
        mistake("the picture was not drawn: %s", gpu_error());
        end_fail("no picture was made");
    } else {
        if (S.count) draw_labels(w);
        Path path = picture_path(w);
        size_t bytes = png_write(S.sheet, S.sheet_w, S.sheet_h, S.png);
        if (!path.text[0] || !plat_write_file(path.text, S.png, bytes)) {
            mistake("%s: %s", path.text, plat_error());
            end_fail("no picture was made");
        } else {
            say("%s", path.text);
            uint32_t tokens = ((S.sheet_w + 27) / 28) * ((S.sheet_h + 27) / 28);        // what an agent pays for looking
            if (!S.count) code = end_ok("tick %u, %ux%u, about %u tokens", w->tick, S.sheet_w, S.sheet_h, tokens);
            else code = end_ok("%u ticks from %u to %u, %ux%u, about %u tokens", S.count, o->from, o->from + (S.count - 1) * S.step, S.sheet_w, S.sheet_h, tokens);
        }
    }
    walk_close(w);
    return code;
}
