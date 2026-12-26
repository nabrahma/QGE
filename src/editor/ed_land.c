// Painting the land of a side room: cells of one metre, with a brush. While the button is held the World is ahead of the text, as in
// ed_handles.c; letting go writes the scene as one step of undo.
#include "editor/ed.h"
#include <math.h>
#include <string.h>

bool ed_side(const Editor *e) { return e->scene.world && e->scene.world->scene.side; }

// Where things stand: on the ground, or on the wall of a side room at z = 0.
bool ed_on_stage(const Editor *e, const float from[3], const float way[3], float level, float out[3]) {
    if (!ed_side(e)) return ed_on_ground(from, way, level, out);
    const float far = fabsf(way[2]) > 1e-5f ? (level - from[2]) / way[2] : -1;
    if (!(far > 0) || far > 4 * WORLD_FAR) return false;
    for (int i = 0; i < 3; i++) out[i] = from[i] + way[i] * far;
    return true;
}

// What the brush can lay down. The gentle slopes need two cells, so they go in pairs.
enum { BRUSHES = 8, SIZES = 9 };
static const struct { const char *name; uint8_t kind, second; } BRUSH[BRUSHES] = {
    {"Rock (1)", LAND_SOLID, 0}, {"Air (2)", LAND_NONE, 0}, {"Platform (3)", LAND_LOW, 0}, {"Slope up (4)", LAND_UP, 0}, {"Slope down (5)", LAND_DOWN, 0},
    {"Gentle slope up (6)", LAND_UP_1, LAND_UP_2}, {"Gentle slope down (7)", LAND_DOWN_1, LAND_DOWN_2}, {"Take what is there (8)", 0, 0}};
enum { PICK = BRUSHES - 1 };

static uint32_t brush_of(const Editor *e) { return ui_mods() & UI_CTRL ? 1 : e->scene.brush; }        // Ctrl: air
static bool cell_under(const Editor *e, int32_t out[2]) {
    float from[3], way[3], at[3];
    ed_view_ray(e, e->ui.x, e->ui.y, from, way);
    if (!ed_on_stage(e, from, way, 0, at) || fabsf(at[0]) > WORLD_FAR || fabsf(at[1]) > WORLD_FAR) return false;
    out[0] = (int32_t)floorf(at[0]), out[1] = (int32_t)floorf(at[1]);
    return true;
}

typedef struct { int32_t x, y; uint32_t wide, high; } Cells;
static Cells cells_of(const Editor *e, uint32_t brush, const int32_t at[2]) {
    const int32_t size = brush < 3 ? (int32_t)e->scene.brush_size : 1;     // rock, air and platforms: a square around the mouse
    Cells c = {at[0] - (size - 1) / 2, at[1] - (size - 1) / 2, (uint32_t)size, brush == 2 ? 1 : (uint32_t)size};
    if (brush == 2) c.y = at[1];
    if (BRUSH[brush].second) {                             // pairs begin where the first one began
        const int32_t by = at[0] - e->scene.land_from[0];
        c.x = e->scene.land_from[0] + (by >= 0 ? by / 2 : (by - 1) / 2) * 2, c.wide = 2;
    }
    return c;
}

// The land gets larger when somebody paints beside it. What lies there goes on as it was at the border.
static bool make_room(Editor *e, const Cells *c) {
    World *w = e->scene.world;
    const Land *l = &w->land;
    if (!l->w) return world_land_frame(w, c->x - 4, c->y - 4, c->wide + 8, c->high + 8);
    const int32_t x0 = c->x < l->x ? c->x : l->x, y0 = c->y < l->y ? c->y : l->y, x1 = (int32_t)c->wide + c->x, y1 = (int32_t)c->high + c->y;
    const int32_t to_x = x1 > l->x + (int32_t)l->w ? x1 : l->x + (int32_t)l->w, to_y = y1 > l->y + (int32_t)l->h ? y1 : l->y + (int32_t)l->h;
    if (x0 == l->x && y0 == l->y && to_x == l->x + (int32_t)l->w && to_y == l->y + (int32_t)l->h) return true;
    const Cells old = {l->x, l->y, l->w, l->h};
    if (!world_land_frame(w, x0, y0, (uint32_t)(to_x - x0), (uint32_t)(to_y - y0))) return false;
    for (int32_t y = y0; y < to_y; y++) {
        const int32_t in_y = y < old.y ? old.y : y >= old.y + (int32_t)old.high ? old.y + (int32_t)old.high - 1 : y;
        for (int32_t x = x0, from = x0; x <= to_x; x++) {  // rock as long as it goes, for every change counts all cells
            const int32_t in_x = x < old.x ? old.x : x >= old.x + (int32_t)old.wide ? old.x + (int32_t)old.wide - 1 : x;
            if (x < to_x && (in_x != x || in_y != y) && world_land(w, (float)in_x + 0.5f, (float)in_y + 0.5f) == LAND_SOLID) continue;
            if (x > from) world_land_put(w, from, y, (uint32_t)(x - from), 1, LAND_SOLID);
            from = x + 1;
        }
    }
    return true;
}

static void lay(Editor *e, const int32_t at[2]) {
    SceneView *s = &e->scene;
    const uint32_t brush = brush_of(e);
    const Cells c = cells_of(e, brush, at);
    const uint64_t before = s->world->land_hash;
    if (!make_room(e, &c)) {
        s->land_full = true;
        return;
    }
    if (BRUSH[brush].second) world_land_put(s->world, c.x, c.y, 1, 1, BRUSH[brush].kind), world_land_put(s->world, c.x + 1, c.y, 1, 1, BRUSH[brush].second);
    else world_land_put(s->world, c.x, c.y, c.wide, c.high, BRUSH[brush].kind);
    s->land_changed |= s->world->land_hash != before;
}

void ed_land_press(Editor *e) {
    SceneView *s = &e->scene;
    int32_t at[2];
    if (!cell_under(e, at)) return;
    if (brush_of(e) == PICK) {
        const uint8_t kind = world_land(s->world, (float)at[0] + 0.5f, (float)at[1] + 0.5f);
        for (uint32_t i = 0; i < PICK; i++) if (BRUSH[i].kind == kind || (BRUSH[i].second && BRUSH[i].second == kind)) s->brush = i;
        return;
    }
    ed_scene_begin(e);
    s->hand = HAND_PAINT;
    s->land_changed = s->land_full = false;
    memcpy(s->land_from, at, sizeof at), memcpy(s->land_last, at, sizeof at);
    lay(e, at);
}
void ed_land_moves(Editor *e) {                            // every cell on the way, however fast the hand is
    SceneView *s = &e->scene;
    int32_t to[2];
    if (!cell_under(e, to)) return;
    const int32_t dx = to[0] - s->land_last[0], dy = to[1] - s->land_last[1], ax = dx < 0 ? -dx : dx, ay = dy < 0 ? -dy : dy, n = ax > ay ? ax : ay;
    if (!n || n > 4096) return;
    for (int32_t i = 1; i <= n; i++) {
        const int32_t at[2] = {s->land_last[0] + (int32_t)roundf((float)(dx * i) / (float)n), s->land_last[1] + (int32_t)roundf((float)(dy * i) / (float)n)};
        lay(e, at);
    }
    memcpy(s->land_last, to, sizeof to);
}
void ed_land_done(Editor *e) {
    SceneView *s = &e->scene;
    s->hand = HAND_FREE;
    if (s->land_changed) ed_scene_done(e, "painted the land");
    else ed_scene_cancel(e);
    if (s->land_full) ed_status(e, SAY_BAD, "The land of a room holds 32,768 cells and 512 to a side. Make another room beside this one");
}
void ed_land_back(Editor *e) {
    e->scene.hand = HAND_FREE;
    ed_scene_cancel(e);
}

void ed_land_keys(Editor *e) {
    SceneView *s = &e->scene;
    if (s->tool != TOOL_LAND || s->hand != HAND_FREE) return;
    for (uint32_t i = 0; i < BRUSHES; i++) if (ui_key((uint16_t)('1' + i), 0)) s->brush = i;
    if (ui_key('[', 0) && s->brush_size > 1) s->brush_size--;
    if (ui_key(']', 0) && s->brush_size < SIZES) s->brush_size++;
}

const char *ed_side_scene(const Editor *e) {
    enum { WIDE = 40, HIGH = 22, WALL = 3 };
    static char text[2048];
    const Land *l = &e->scene.world->land;
    ed_text(text, sizeof text, "qge scene 1\n\n[scene]\nside = yes\n\n[land]\nat = %d %d\n", l->x + (int32_t)l->w, l->y);
    size_t n = strlen(text);
    for (int y = HIGH - 1; y >= 0; y--) {
        ed_text(text + n, sizeof text - n, "row = ");
        n += 6;
        for (int x = 0; x < WIDE; x++) text[n++] = y < WALL + 1 || y >= HIGH - WALL || ((x < WALL || x >= WIDE - WALL) && y > 9) ? '#' : '.';       // open to both sides
        text[n++] = '\n', text[n] = 0;
    }
    return text;
}

// ---- drawing ----
void ed_land_lines(Editor *e, const World *w) {            // where the land ends, and the cells that the brush would change
    static const uint32_t FRAME = UI_RGBA(0x63, 0xB5, 0x6A, 170), CURSOR = UI_RGB(0xF7E3B0);
    const SceneView *s = &e->scene;
    const Land *l = &w->land;
    if (l->w) ed_line_box(e, (float)l->x, (float)l->y, (float)l->x + (float)l->w, (float)l->y + (float)l->h, FRAME);
    int32_t at[2];
    if (s->tool != TOOL_LAND || (s->hand != HAND_FREE && s->hand != HAND_PAINT) || !ui_inside(s->shown, e->ui.x, e->ui.y) || !cell_under(e, at)) return;
    const uint32_t brush = brush_of(e);
    Cells c = cells_of(e, brush, at);
    if (BRUSH[brush].second && s->hand == HAND_FREE) c.x = at[0];
    ed_line_box(e, (float)c.x, (float)c.y, (float)c.x + (float)c.wide, (float)c.y + (float)c.high, CURSOR);
}

Rect ed_land_bar_of(const Editor *e) {                     // under the tools
    const SceneView *s = &e->scene;
    return (Rect){s->shown.x + 8, s->shown.y + 50, BRUSHES * 30 + 8 + 82, 34};
}
void ed_land_bar(Editor *e) {
    SceneView *s = &e->scene;
    Rect r = ed_land_bar_of(e);
    ui_fill(r, UI_RGBA(0x1C, 0x1E, 0x22, 236), ROUND);
    ui_frame(r, UI_RGBA(255, 255, 255, 20), ROUND, 1);
    r = ui_inset(r, 3);
    ui_cut_left(&r, 2);
    const uint32_t now = brush_of(e);
    for (uint32_t i = 0; i < BRUSHES; i++) {
        const Rect one = ui_cut_left(&r, 30);
        const UiId id = ui_id(BRUSH[i].name);
        const UiMouse m = ui_mouse(id, one);
        ui_note(BRUSH[i].name, one);
        ui_tip(id, one, i == 1 ? "Air (2), or hold Ctrl with any other" : BRUSH[i].name);
        if (m.clicked) s->brush = i;
        if (now == i) ui_fill(ui_inset(one, 1), UI_RGB(0x282B31), 4);
        else if (m.over) ui_fill(ui_inset(one, 1), UI_HOVER, 4);
        const uint32_t color = now == i ? UI_ACCENT : m.over ? UI_TEXT : UI_DIM;
        const Rect box = ui_middle(one, 16, 16);
        const float low = box.y + box.h;
        switch (i) {
        case 0: ui_fill(box, color, 2); break;
        case 1: ui_frame(box, color, 2, 1.2f); break;
        case 2: ui_fill((Rect){box.x, box.y + 3, box.w, 4}, color, 1); break;
        case PICK: ui_icon(one, ICON_CROSSHAIR, 16, color); break;
        default: {                                         // a triangle, in upright lines
            const bool gentle = BRUSH[i].second != 0, down = BRUSH[i].kind == LAND_DOWN || BRUSH[i].kind == LAND_DOWN_1;
            for (int k = 0; k < 16; k++) {
                const float high = (float)(down ? 16 - k : k + 1) * (gentle ? 0.5f : 1);
                ui_fill((Rect){box.x + (float)k, low - high, 1, high}, color, 0);
            }
        } break;
        }
    }
    ui_cut_left(&r, 8);
    if (ui_icon_button(ui_cut_left(&r, 26), ICON_MINUS, "Smaller brush ([)", false) && s->brush_size > 1) s->brush_size--;
    char text[16];
    ed_text(text, sizeof text, "%u m", s->brush_size);
    ui_text(ui_cut_left(&r, 28), text, UI_TEXT, UI_CENTRE);
    if (ui_icon_button(ui_cut_left(&r, 26), ICON_PLUS, "Larger brush (])", false) && s->brush_size < SIZES) s->brush_size++;
}
