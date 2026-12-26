// Small pictures of models, images and kinds, for the lists one chooses from. Each is drawn once, one in a frame, when a list
// first shows it: a room with this one thing in it, seen from close by. They wait in one texture.
#include "editor/ed.h"
#include <math.h>
#include <string.h>

enum { LARGEST = 96, ACROSS = 16, SIDE = LARGEST * ACROSS };            // pixels; places in a row of the texture
_Static_assert(ACROSS * ACROSS == SMALL_PLACES, "every place has its picture");

bool ed_small_init(Editor *e, Arena *a) {
    Small *s = &e->small;
    s->one = gpu_texture(LARGEST, LARGEST, 1, GPU_RGBA8, true, "a small picture");
    s->all = gpu_texture(SIDE, SIDE, 1, GPU_RGBA8, true, "small pictures");
    s->making = -1;
    return s->one.id && s->all.id && list3d_init(&s->list, a);
}

void ed_small_forget(Editor *e) {                          // models, images or scripts have changed
    memset(e->small.places, 0, sizeof e->small.places);
    e->small.count = 0;
}

// In the frame of the interface. whole: where the picture goes, seen: the part of it that is not scrolled away.
void ed_small_show(Editor *e, const char *prop, const char *name, Rect whole, Rect seen) {
    Small *s = &e->small;
    if (seen.w <= 0 || seen.h <= 0 || !name[0]) return;
    const uint32_t pixels = (uint32_t)fminf(roundf(whole.w * e->scale), LARGEST);
    if (pixels != s->pixels) ed_small_forget(e), s->pixels = pixels;
    const uint64_t key = hash_bytes(hash_bytes(HASH_START, prop, strlen(prop) + 1), name, strlen(name)) | 1;
    uint32_t at = 0;
    while (at < s->count && s->places[at].key != key) at++;
    if (at == s->count) {
        if (s->count == SMALL_PLACES || s->wanted[0] || s->making >= 0) return;            // the icon stays for now; one new one in a frame
        s->places[s->count++] = (SmallPlace){.key = key};
        s->making = (int)at;
        ed_copy(s->prop, sizeof s->prop, prop);
        ed_copy(s->wanted, sizeof s->wanted, name);
        e->awake = 3;
        return;
    }
    if (s->places[at].state == SMALL_DRAWN && s->shown_count < SMALL_SHOWN) s->shown[s->shown_count++] = (SmallShown){whole, seen, at};
}

// After the interface: the room for the picture that is made in this frame.
void ed_small_frame(Editor *e) {
    Small *s = &e->small;
    if (!s->wanted[0]) return;
    World *w = e->scene.spare;
    world_init(w);
    const uint32_t id = world_add(w);
    world_set_text(w, id, s->prop, s->wanted, NULL);
    ed_give_kinds(e, w);
    static const char *const MOOD[][2] = {{"background", "#1e1f24"}, {"vignette", "0"}, {"sun_shadow", "0.4"}, {"sun", "1.6 1.55 1.45"}, {"sky", "0.55 0.58 0.66"}, {"ground", "0.4 0.38 0.36"}};
    for (size_t i = 0; i < sizeof MOOD / sizeof *MOOD; i++) world_set_text(w, 0, MOOD[i][0], MOOD[i][1], NULL);
    Place3D place;
    float low[3], high[3], from[3] = {1e9f, 1e9f, 1e9f}, to[3] = {-1e9f, -1e9f, -1e9f};
    s->wanted[0] = 0;
    if (!room_box(w, 0, e->room.art, &place, low, high)) {               // nothing to see: a kind that is only a rule
        s->places[s->making].state = SMALL_NOTHING;
        s->making = -1;
        return;
    }
    for (int corner = 0; corner < 8; corner++) {
        const float in[3] = {corner & 1 ? low[0] : high[0], corner & 2 ? low[1] : high[1], corner & 4 ? low[2] : high[2]};
        float out[3];
        place3d_point(&place, in, out);
        for (int i = 0; i < 3; i++) from[i] = fminf(from[i], out[i]), to[i] = fmaxf(to[i], out[i]);
    }
    const Thing *t = world_thing(w, id);
    const bool image = !t->model[0], lies = image && t->sprite_way == SPRITE_LIES;
    Camera3D c = {.angle = 0.45f, .turn = image ? 0 : 0.6f, .tilt = lies ? 1.2f : image ? 0 : 0.42f};
    for (int i = 0; i < 3; i++) c.at[i] = (from[i] + to[i]) * 0.5f;
    const float wide = to[0] - from[0], tall = to[1] - from[1], deep = to[2] - from[2];
    const float around = image && !lies ? fmaxf(wide, tall) * 0.5f : sqrtf(wide * wide + tall * tall + deep * deep) * 0.46f;
    c.distance = fmaxf(around, 0.001f) / tanf(c.angle * 0.5f) * 1.12f;
    room_picture(&s->list, w, 1, e->room.art, &c, 0);
}

bool ed_small_view(const Editor *e, View3D *view) {        // false: nothing is made in this frame
    const Small *s = &e->small;
    if (s->making < 0) return false;
    *view = (View3D){.list = &s->list, .target = s->one, .w = s->pixels, .h = s->pixels, .scale = s->pixels * 2 <= 256 ? 2 : 1};
    return true;
}

void ed_small_keep(Editor *e) {                            // outside of a pass, after draw3d_draw: into its place
    Small *s = &e->small;
    if (s->making < 0) return;
    const float x = (float)(s->making % ACROSS * LARGEST), y = (float)(s->making / ACROSS * LARGEST), size = (float)s->pixels, part = size / LARGEST;
    gpu_pass_begin(&(GpuPass){.color = s->all, .keep = true});
    draw2d_picture(s->one, x, y, size, size, 0, 0, part, part, SIDE, SIDE);
    gpu_pass_end();
    s->places[s->making].state = SMALL_DRAWN;
    s->making = -1;
}

void ed_small_draw(Editor *e, int width, int height) {     // inside the last pass, over the interface: lists lie on top of everything else
    Small *s = &e->small;
    for (uint32_t i = 0; i < s->shown_count; i++) {
        const SmallShown *p = &s->shown[i];
        const float px = roundf(p->seen.x * e->scale), py = roundf(p->seen.y * e->scale), w = roundf(p->seen.w * e->scale), h = roundf(p->seen.h * e->scale);
        const float x = (float)(p->place % ACROSS * LARGEST) + (p->seen.x - p->whole.x) / p->whole.w * (float)s->pixels, y = (float)(p->place / ACROSS * LARGEST) + (p->seen.y - p->whole.y) / p->whole.h * (float)s->pixels;
        const float part_w = p->seen.w / p->whole.w * (float)s->pixels, part_h = p->seen.h / p->whole.h * (float)s->pixels;
        draw2d_picture(s->all, px, py, w, h, x / SIDE, y / SIDE, (x + part_w) / SIDE, (y + part_h) / SIDE, (uint32_t)width, (uint32_t)height);
    }
}
