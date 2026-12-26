// `qge shot`: a picture of one tick, or of up to twelve in one, because looking costs by the size of a picture and not by what is in it.
// A room is always drawn as a window would show it, and then the part that was asked for is cut out of that.
#include "agent/inner.h"
#include "draw3d/draw3d.h"
#include "text/text.h"
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

enum { CELLS_MAX = 12, SHEET_W = 1536, GAP = 4, LABEL_H = 22, SHOT_W = 960, SHOT_H = 540, SHOT_MAX_W = 1920, SHOT_MAX_H = 1080, ROOM_MAX_SCALE = 2 };
static const uint32_t PAPER = 0xFF1C1814, LABEL = 0xFFC2D8E2;                          // red in the low byte

static struct {
    bool       gpu;
    GpuTexture target;
    uint32_t   target_w, target_h;                         // larger than w and h when a part of a room is cut out
    uint32_t   w, h;                                       // of one picture
    uint32_t   columns, rows, count, step;                 // of the sheet; count 0 = no sheet
    uint32_t   drawn, ticks[CELLS_MAX];                    // so many pictures are in it, and when they were taken
    uint32_t   sheet_w, sheet_h;
    PlatView   view;
    uint8_t   *whole, *cell, *sheet, *png;                 // whole: NULL when nothing has to be cut
    const char *failed;
} S;

static void cut_out(void) {
    const int32_t left = (int32_t)lroundf(-S.view.x), top = (int32_t)lroundf(-S.view.y);
    for (int32_t y = 0; y < (int32_t)S.h; y++)
        for (int32_t x = 0; x < (int32_t)S.w; x++) {
            const int32_t from_x = left + x, from_y = top + y;
            const bool there = from_x >= 0 && from_y >= 0 && from_x < (int32_t)S.target_w && from_y < (int32_t)S.target_h;
            memcpy(S.cell + ((size_t)y * S.w + (size_t)x) * 4, there ? S.whole + ((size_t)from_y * S.target_w + (size_t)from_x) * 4 : (const uint8_t[4]){0, 0, 0, 255}, 4);
        }
}

static bool draw_cell(Walk *w) {
    App *a = &w->app;
    const int width = (int)S.target_w, height = (int)S.target_h;
    const int16_t x = w->frame.cursor_x, y = w->frame.cursor_y;
    if (S.gpu) {
        if (!gpu_begin(NULL, NULL)) return false;
        app_draw(a, 1, S.whole ? plat_view(width, height) : S.view, width, height, x, y, S.target);
        gpu_end();
        if (!S.whole) return gpu_readback(S.target, S.cell, (size_t)S.w * S.h * 4);
        if (!gpu_readback(S.target, S.whole, (size_t)S.target_w * S.target_h * 4)) return false;
        cut_out();
        return true;
    }
    // Without a graphics card the slow reference of src/draw2d makes the same picture.
    DrawSources sources = {0};
    text_sources(&sources);
    pictures_sources(a->pictures, &sources);
    session_draw(a->session, 1, S.view, width, height, x, y, &a->desk, &a->lens);
    for (size_t i = 0; i < (size_t)S.w * S.h; i++) memcpy(S.cell + i * 4, (const uint8_t[4]){0, 0, 0, 255}, 4);
    draw2d_raster(&a->desk, &sources, S.cell, S.w, S.h);
    if (a->lens.inst_count) draw2d_raster(&a->lens, &sources, S.cell, S.w, S.h);
    return true;
}

static uint32_t cell_x(uint32_t i) { return i % S.columns * (S.w + GAP); }
static uint32_t cell_y(uint32_t i) { return i / S.columns * (S.h + LABEL_H + GAP); }

static bool add_cell(Walk *w) {
    if (!draw_cell(w)) { S.failed = gpu_error(); return false; }
    const uint32_t i = S.drawn++;
    S.ticks[i] = w->tick;
    for (uint32_t y = 0; y < S.h; y++)
        memcpy(S.sheet + ((size_t)(cell_y(i) + LABEL_H + y) * S.sheet_w + cell_x(i)) * 4, S.cell + (size_t)y * S.w * 4, (size_t)S.w * 4);
    return true;
}
bool shot_visit(Walk *w) { return S.drawn == S.count || w->tick != w->o->from + S.drawn * S.step || add_cell(w); }

// The game was over before the last picture that was asked for: the end is what one wants to see, and the empty rows go.
static bool ends_early(Walk *w) {
    if (S.drawn == S.count) return true;
    if (w->tick > w->o->from && S.ticks[S.drawn - 1] != w->tick && !add_cell(w)) return false;
    S.rows = (S.drawn + S.columns - 1) / S.columns;
    S.sheet_h = S.rows * (S.h + LABEL_H) + (S.rows - 1) * GAP;
    return true;
}

static void draw_labels(Walk *w) {                         // the tick above each picture
    DrawList *l = &w->app.desk;
    DrawSources sources = {0};
    char text[32];
    text_sources(&sources);
    draw_list_clear(l);
    for (uint32_t i = 0; i < S.drawn; i++) {
        snprintf(text, sizeof text, "tick %u", S.ticks[i]);
        text_draw(l, text_layout(text, 16, 0), (float)cell_x(i) + 6, (float)cell_y(i), LABEL, 0, 0, TEXT_AUTO);
    }
    draw_list_finish(l);
    draw2d_raster(l, &sources, S.sheet, S.sheet_w, S.sheet_h);
}

static uint32_t part_width(const Options *o) { return o->crop[2] ? (uint32_t)o->crop[2] : CANVAS_W; }
static uint32_t part_height(const Options *o) { return o->crop[2] ? (uint32_t)o->crop[3] : CANVAS_H; }

// Everything that follows from the size of one picture.
static void lay_out(const Options *o) {
    const float part_w = (float)part_width(o), part_h = (float)part_height(o), sx = (float)S.w / part_w, sy = (float)S.h / part_h;
    S.sheet_w = o->sheet ? S.columns * S.w + (S.columns - 1) * GAP : S.w;
    S.sheet_h = o->sheet ? S.rows * (S.h + LABEL_H) + (S.rows - 1) * GAP : S.h;
    S.view.scale = sx < sy ? sx : sy;
    S.view.x = ((float)S.w - part_w * S.view.scale) * 0.5f - (float)o->crop[0] * S.view.scale;
    S.view.y = ((float)S.h - part_h * S.view.scale) * 0.5f - (float)o->crop[1] * S.view.scale;
    S.target_w = S.w, S.target_h = S.h;
}

// How large the picture becomes. False: the command is not right, and that was said.
static bool plan(const Options *o) {
    const uint32_t part_w = part_width(o), part_h = part_height(o);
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
    lay_out(o);
    return true;
}

static Path picture_path(const Walk *w) {
    char name[128], what[64];
    if (w->o->out) return path_out(w->o->out);
    snprintf(name, sizeof name, "%.*s", 60, w->name[0] ? path_name(w->name) : "nobody");
    char *dot = strrchr(name, '.');
    if (dot && dot != name) *dot = 0;
    if (S.count) snprintf(what, sizeof what, "-%u-%u", w->o->from, w->o->to);
    else snprintf(what, sizeof what, "-%u", w->tick);
    Path folder = path_join(w->o->folder, "/.qge/shots/", "");
    plat_make_folder(folder.text);
    return path_join(folder.text, name, path_join(what, w->o->crop[2] ? "-crop" : "", ".png").text);
}

// A room is drawn whole, so a small part of it that is shown large would need a picture without end.
static void lay_out_room(Walk *w) {
    const Options *o = w->o;
    if (o->crop[2]) {
        if (S.view.scale > ROOM_MAX_SCALE) {
            const float less = ROOM_MAX_SCALE / S.view.scale;
            S.w = (uint32_t)lroundf((float)S.w * less), S.h = (uint32_t)lroundf((float)S.h * less);
            lay_out(o);
            say("a part of a room is shown at most %d times as large as on the canvas, which is %u x %u pixels here", ROOM_MAX_SCALE, S.w, S.h);
        }
        S.target_w = (uint32_t)lroundf(CANVAS_W * S.view.scale), S.target_h = (uint32_t)lroundf(CANVAS_H * S.view.scale);
        S.whole = arena_push(&w->arena, (size_t)S.target_w * S.target_h * 4, 16);
    }
    const uint32_t need_w = S.target_w > w->app.room_w ? S.target_w : w->app.room_w, need_h = S.target_h > w->app.room_h ? S.target_h : w->app.room_h;
    if (need_w > w->app.room_w || need_h > w->app.room_h) draw3d_resize(need_w, need_h);     // without the memory for it the picture is coarser
}

static bool open_pictures(Walk *w) {
    Arena *a = &w->arena;
    const bool room = session_has_room(w->app.session);
    S.gpu = !w->o->cpu && walk_graphics(w, true);
    if (S.gpu) {
        if (room) lay_out_room(w);
        S.target = gpu_texture(S.target_w, S.target_h, 1, GPU_RGBA8, true, "shot");
    } else {
        gpu_shutdown();
        if (!walk_graphics(w, false)) return false;
        const char *why = w->o->cpu ? "--cpu draws only papers and what on_draw writes" : "there is no graphics card that can be used here, so this shows only papers and what on_draw writes";
        if (room) warning("%s. The room is missing in the picture. `qge state --path room` says where everything is", why);
        else if (!w->o->cpu) say("there is no graphics card that can be used here, so this was drawn the slow way. It looks the same");
    }
    gpu_seal();
    S.cell = arena_push(a, (size_t)S.w * S.h * 4, 16);
    S.sheet = S.count ? arena_push(a, (size_t)S.sheet_w * S.sheet_h * 4, 16) : S.cell;
    S.png = arena_push(a, png_room(S.sheet_w, S.sheet_h), 16);
    if (!S.cell || !S.sheet || !S.png || (S.target_w != S.w && !S.whole)) { mistake("not enough memory for the picture"); return false; }
    for (size_t i = 0; S.count && i < (size_t)S.sheet_w * S.sheet_h; i++) memcpy(S.sheet + i * 4, &PAPER, 4);
    return true;
}

// --times: the same picture a few times more, each part by itself. Not in the same line as the picture, for this is never the same twice.
static int slower(const void *a, const void *b) { const float x = *(const float *)a, y = *(const float *)b; return (x > y) - (x < y); }
static float middle_of(float *ms, uint32_t n) { qsort(ms, n, sizeof *ms, slower); return ms[n / 2]; }
static void say_times(Walk *w) {
    enum { ROUNDS = 15, PARTS = 16 };
    static float part[PARTS][ROUNDS], make[ROUNDS];
    const char *names[PARTS], *now[PARTS];
    float ms[PARTS], sum = 0;
    uint32_t count = 0;
    if (!S.gpu) { say("--times looks at the graphics card, and there is none here"); return; }
    memset(part, 0, sizeof part);
    for (uint32_t r = 0; r < ROUNDS; r++) {
        gpu_measure(false);
        const uint64_t start = plat_now_ns();
        if (!draw_cell(w)) return;
        gpu_wait();
        make[r] = (float)(plat_now_ns() - start) * 1e-6f;          // everything at once, the processor's part too
        gpu_measure(true);
        if (!draw_cell(w)) return;
        const uint32_t n = gpu_timings(now, ms, PARTS);
        for (uint32_t i = 0; i < n; i++) {
            uint32_t k = 0;
            while (k < count && strcmp(names[k], now[i]) != 0) k++;
            if (k == count) names[count++] = now[i];
            part[k][r] = ms[i];
        }
    }
    gpu_measure(false);
    char line[512];
    size_t at = 0;
    for (uint32_t k = 0; k < count && at < sizeof line; k++) {
        const float m = middle_of(part[k], ROUNDS);
        sum += m;
        at += (size_t)snprintf(line + at, sizeof line - at, "%s%s %.2f", k ? ", " : "", names[k], (double)m);
    }
    say("%s, %ux%u, in ms: %s. Together %.2f; the whole picture with reading it back %.2f", gpu_device_name(), S.target_w, S.target_h, line, (double)sum, (double)middle_of(make, ROUNDS));
    if (session_has_room(w->app.session)) {
        const Seen3DCount n = draw3d_seen(0);
        say("The picture of the room knows %u things: %u are seen and %u throw a shadow into it. %u of %u sparks. A pixel asks %.1f lamps on average", n.items, n.seen, n.shadows, n.sparks_seen, n.sparks, (double)n.lamps);
    }
}

int shot_command(const Options *o) {
    if (o->input && o->bot) return wrong_use("either --input or --bot, not both");
    if (!plan(o)) return 2;
    if (o->out && !may_write(o->out, ".png", "a picture")) return 2;
    Walk *w = walk_open(o, FOR_SHOT);
    if (!w) return end_fail("the game does not load");
    int code = 1;
    if (!walk_hands(w, o->input, o->bot) || !open_pictures(w)) {
        end_fail("no picture was made");
    } else if (o->language && !app_language(&w->app, o->language)) {
        mistake("%s", app_error());
        end_fail("no picture was made");
    } else if (!walk_to(w, S.count ? o->from + (S.count - 1) * S.step : o->at)) {
        end_fail("no picture was made");
        code = 2;
    } else if (!walk_run(w)) {
        if (S.failed) mistake("the picture was not drawn: %s", S.failed);
        end_fail("it ended in tick %u, so there is no picture", w->tick);
    } else if (S.count && w->tick < o->from) {
        mistake("%s ended in tick %u, and the first picture was asked for in tick %u", w->name, w->tick, o->from);
        end_fail("no picture was made");
    } else if (S.count ? !ends_early(w) : !draw_cell(w)) {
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
            if (o->times) say_times(w);
            if (text_stats().missing) warning("there are letters in it that show as empty boxes. `qge check` makes the Chinese and Japanese ones ready that the game has got since the last time");
            uint32_t tokens = ((S.sheet_w + 27) / 28) * ((S.sheet_h + 27) / 28);        // what an agent pays for looking
            if (!S.count) code = end_ok("tick %u, %ux%u, about %u tokens", w->tick, S.sheet_w, S.sheet_h, tokens);
            else code = end_ok("%u tick%s from %u to %u%s, %ux%u, about %u tokens", S.drawn, S.drawn == 1 ? "" : "s", o->from, S.ticks[S.drawn - 1],
                               w->tick < o->from + (S.count - 1) * S.step ? ", where it ended" : "", S.sheet_w, S.sheet_h, tokens);
        }
    }
    walk_close(w);
    return code;
}
