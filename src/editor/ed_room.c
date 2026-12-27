// What draws rooms: the memory of draw3d, and what the project has cooked from its models and images. The running game and the
// Scene screen use the same, one after the other. And clips.txt, which tells the rules how long animations are, see docs/modules/session.md.
#include "editor/ed.h"
#include <math.h>
#include <string.h>

enum { ROOM_STEP = 256, ROOM_PIXELS = 2560 * 1440, LIST_ROOM = 4 << 20 };                // the first two as in session/app.c
static const float CLIPS_AFTER = 0.5f;                     // seconds: models often come in a crowd

static Editor *listener;                                   // the art has no place for a context
static void on_log(const char *text) {
    if (!listener) return;
    text += strncmp(text, "qge: ", 5) == 0 ? 5 : 0;
    if (strncmp(text, "there is no room for the new", 28) == 0) listener->room.full = true;      // see ed_room_frame
    else ed_say(listener, SAY_NOTE, "%s", text);
}

bool ed_room_init(Editor *e) {
    Room *r = &e->room;
    Sizes3D sizes = sizes3d_default();
    sizes.w = sizes.h = ROOM_STEP;                         // ed_room_size makes room when there is something to see: a desk game never pays for it
    const size_t bytes = sizes3d_arena(&sizes) + LIST_ROOM;
    r->block = plat_allocate(bytes);
    if (!r->block) return false;
    Arena a = arena_make(r->block, bytes);
    r->side_w = sizes.w, r->side_h = sizes.h;
    r->scale = 1;
    return draw3d_init(&a, &sizes) && list3d_init(&r->list, &a) && ed_small_init(e, &a);
}

void ed_room_close(Editor *e) {
    ed_room_close_art(e);
    plat_free(e->room.block);
    e->room.block = NULL;
}

void ed_room_size(Editor *e, int width, int height) {
    Room *r = &e->room;
    const float pixels = (float)width * (float)height;
    r->scale = pixels > ROOM_PIXELS ? sqrtf(ROOM_PIXELS / pixels) : 1;           // on a 4K screen fewer pixels, so that a small graphics card keeps up
    const uint32_t w = ((uint32_t)((float)width * r->scale) / ROOM_STEP + 1) * ROOM_STEP, h = ((uint32_t)((float)height * r->scale) / ROOM_STEP + 1) * ROOM_STEP;
    if (w <= r->side_w && h <= r->side_h) return;
    const uint32_t to_w = w > r->side_w ? w : r->side_w, to_h = h > r->side_h ? h : r->side_h;
    draw3d_resize(to_w, to_h);                             // without memory the picture gets coarser
    r->side_w = to_w, r->side_h = to_h;                    // and nobody asks again in every frame
}

// ---- of a project ----
// The same as `qge run` does: what the models say about their animations goes into clips.txt, when it says something else.
static void keep_clips(Editor *e) {
    static char text[CLIPS_BYTES];
    char full[ED_PATH];
    const char *why;
    ed_full_path(e, "clips.txt", full);
    const int64_t old = ed_read(e, "clips.txt");
    if (old < 0 && plat_file_size(full) >= 0) return;      // it is there and cannot be read now, or is no such file
    uint64_t seen = old < 0 ? NOT_SEEN : hash_bytes(HASH_START, e->buffer, (size_t)old);
    const size_t n = room_art_clips(e->room.art, e->buffer, old < 0 ? 0 : (size_t)old, text, sizeof text);
    if (n && ed_write(e, "clips.txt", &seen, text, n, (LineEnds){0}, &why)) ed_say(e, SAY_BAD, "clips.txt cannot be written, so the rules do not know how long new animations are");
}

void ed_room_open_art(Editor *e) {
    char folder[ED_PATH];
    ed_room_close_art(e);
    listener = e;
    e->room.full = false;
    ed_full_path(e, ".qge/cooked/", folder);
    const size_t bytes = room_art_bytes(folder) + pictures_bytes() + 1024;
    e->room.art_block = folder[0] ? plat_allocate(bytes) : NULL;
    if (e->room.art_block) {
        Arena a = arena_make(e->room.art_block, bytes);
        e->room.pictures = pictures_open(&a, folder, false, on_log);
        e->room.art = room_art_open(&a, folder, on_log);
    }
    if (e->room.art) keep_clips(e);
    else ed_say(e, SAY_BAD, "There is not enough memory for the models and images of this project");
}

void ed_room_close_art(Editor *e) {
    if (e->room.art_block) {
        ed_wait_for_draft(e);
        plat_file_finish();                                // the file thread may be reading into it
        pictures_close(e->room.pictures);
        if (e->play.session) session_set_pictures(e->play.session, NULL);
        gpu_wait();
        draw3d_forget();
        plat_free(e->room.art_block);
    }
    e->room.art_block = NULL;
    e->room.art = NULL;
    e->room.pictures = NULL;
    e->room.clips_in = 0;
    list3d_clear(&e->room.list);
    ed_small_forget(e);
    listener = NULL;
}

void ed_room_frame(Editor *e) {
    Room *r = &e->room;
    if (!r->art) return;
    if (r->full && !e->play.on) ed_room_open_art(e);       // a large new file: all of them anew, while no game runs
    if (!r->art) return;
    if (e->play.session) session_set_pictures(e->play.session, r->pictures);
    if (pictures_update(r->pictures, e->paper.visible || (e->play.on && session_wants_pictures(e->play.session)), true)) e->awake = 3;
    if (room_art_update(r->art)) {
        r->clips_in = CLIPS_AFTER;
        ed_small_forget(e);
        e->awake = 3;
    } else if (r->clips_in > 0 && (r->clips_in -= e->seconds) <= 0) {
        r->clips_in = 0;
        keep_clips(e);
    }
}
