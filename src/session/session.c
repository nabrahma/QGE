// The desk, the room and the game's Lua code as one world: stepped, undone, saved and hashed together.
#include "session/inner.h"
#include "text/text.h"
#include <assert.h>
#include <math.h>
#include <string.h>

enum { SAVE_DESK = 0x31534751, SAVE_ROOM = 0x32534751 };   // "QGS1", and "QGS2" for a game with a room

void session_set_error(Session *s, const char *text) {
    size_t n = strlen(text);
    if (n >= sizeof s->error) n = sizeof s->error - 1;
    memcpy(s->error, text, n);
    s->error[n] = 0;
}

// ---- the qge functions ----
static int32_t host_add_paper(void *ctx, const char *doc, int32_t x, int32_t y, int32_t angle) {
    Session *s = ctx;
    return desk_add_paper(&s->desk, &s->docs, doc, x, y, angle, &s->why);
}
static bool host_slide_paper(void *ctx, int32_t id, int32_t x, int32_t y, int32_t ticks) {
    Session *s = ctx;
    return desk_slide_paper(&s->desk, id, x, y, ticks, &s->why);
}
static bool host_remove_paper(void *ctx, int32_t id) {
    Session *s = ctx;
    return desk_remove_paper(&s->desk, id, &s->why);
}
static bool host_set_text(void *ctx, int32_t id, const char *field, const char *text) {
    Session *s = ctx;
    return desk_set_text(&s->desk, &s->docs, id, field, text, &s->why);
}
static bool host_set_picture(void *ctx, int32_t id, const char *name, const char *picture) {
    Session *s = ctx;
    s->asked_pictures = true;
    return desk_set_picture(&s->desk, &s->docs, id, name, picture, &s->why);
}
static bool host_set_page(void *ctx, int32_t id, int32_t page) {
    Session *s = ctx;
    return desk_set_page(&s->desk, &s->docs, id, page, &s->why);
}
static bool host_achieve(void *ctx, const char *id) {
    Session *s = ctx;
    for (uint32_t i = 0; i < s->docs.achievement_count; i++)
        if (strcmp(s->docs.achievements[i].id, id) == 0) return s->earned[i / 32] |= 1u << i % 32, true;
    return false;
}
static bool host_hold_stamp(void *ctx, const char *name) {
    Session *s = ctx;
    return desk_hold(&s->desk, &s->docs, name, &s->why);
}
static void host_close_lens(void *ctx) {
    Session *s = ctx;
    if (!s->has_room) desk_close_lens(&s->desk);                   // a room has none
}
static bool host_clear_stamps(void *ctx, int32_t id) {
    Session *s = ctx;
    return desk_clear_stamps(&s->desk, id, &s->why);
}
static bool host_paper(void *ctx, int32_t id, ScriptPaper *out) {
    const Session *s = ctx;
    return desk_paper(&s->desk, &s->docs, id, out);
}
static int32_t host_nth_paper(void *ctx, const char *doc, uint32_t nth) {
    Session *s = ctx;
    return desk_nth_paper(&s->desk, &s->docs, doc, nth, &s->why);
}
static bool host_raise_paper(void *ctx, int32_t id) {
    Session *s = ctx;
    return desk_raise_paper(&s->desk, id, &s->why);
}
static bool host_lock_paper(void *ctx, int32_t id, bool on) {
    Session *s = ctx;
    return desk_lock_paper(&s->desk, id, on, &s->why);
}
// Two of the same in one tick would only be one that is twice as loud: the louder one stays. What finds no room is not heard.
static void hear(Session *s, Heard h) {
    for (uint32_t i = s->sounds_before; i < s->sound_count; i++) {
        if (s->sounds[i].name != h.name) continue;
        if (h.volume > s->sounds[i].volume) s->sounds[i] = h;
        return;
    }
    if (s->sound_count < SOUND_QUEUE) s->sounds[s->sound_count++] = h;
}
// Somebody stands where the camera looks and turns with it. The camera is that of the moment in which the sound is made: a tick
// later there may be another room, and two sounds of one name are compared as they are heard. None of it reaches the state.
static void from_its_place(const World *w, float x, float z, Heard *h) {              // z is -y in a side room
    const Camera3D c = room_camera(w, 1, CANVAS_W, CANVAS_H);
    const float dx = x - c.at[0], dz = w->scene.side ? -z - c.at[1] : z - c.at[2], right = w->scene.side ? dx : dx * eng_cosf(c.turn) - dz * eng_sinf(c.turn), far = (dx * dx + dz * dz) / (12.0f * 12.0f);
    const float half = (c.angle > 0 ? c.distance * eng_sinf(c.angle / 2) / eng_cosf(c.angle / 2) : c.height / 2) * CANVAS_W / CANVAS_H;       // of the picture, in metres
    const float side = half > 0 ? right / half : 0;
    h->side = 0.8f * (side < -1 ? -1 : side > 1 ? 1 : side);     // at the edge the other ear still hears a fifth
    h->volume /= 1 + far;                                        // half as loud 12 metres away
    h->echo /= sqrtf(1 + far);                                   // what the walls give back comes from all sides, so far away there is more of it than of the sound
    if (h->volume < 0.01f) h->volume = 0;                        // and nothing beyond 120
}
static void play(Session *s, const char *sound) { hear(s, (Heard){.name = hash_name(sound), .volume = 1, .pitch = 1}); }
static void host_play(void *ctx, const ScriptPlay *p) {
    Session *s = ctx;
    Heard h = {.name = hash_name(p->name), .volume = p->volume, .pitch = p->pitch, .vary = p->vary, .echo = p->volume * p->echo};
    if (p->placed) from_its_place(&s->world, p->x, p->z, &h);
    if (h.volume > 0) hear(s, h);                                // one that nobody hears takes no place
}
static bool host_has_sound(void *ctx, const char *name) {
    const Session *s = ctx;
    const uint32_t hash = hash_name(name);
    bool known = !s->knows_sounds;
    for (uint32_t i = 0; i < s->known_count; i++) known |= s->known_sounds[i] == hash;
    return known;
}
void session_set_sounds(Session *s, const char *names) {
    s->knows_sounds = true;
    s->known_count = 0;
    for (const char *at = names, *end; (end = strchr(at, '\n')) != NULL && s->known_count < MAX_SOUNDS; at = end + 1) {
        char name[ASSET_NAME] = {0};
        if ((size_t)(end - at) >= sizeof name) continue;
        memcpy(name, at, (size_t)(end - at));
        s->known_sounds[s->known_count++] = hash_name(name);
    }
}
static void host_log(void *ctx, const char *text) {
    Session *s = ctx;
    if (s->log) s->log(text);
}
_Static_assert(DRAW_COMMANDS == 1024 && DRAW_TEXT_BYTES == 8192, "the text below says so");
static DrawCommand *command(Session *s, Draws what, int32_t x, int32_t y, uint32_t rgba, uint32_t text_bytes) {   // NULL when it does not fit
    if (s->command_count == DRAW_COMMANDS || text_bytes > DRAW_TEXT_BYTES - s->command_bytes) {
        if (!s->said_too_much && s->log) s->log("qge: on_draw drew more than 1024 things or 8 KiB of text, and the rest is missing");
        s->said_too_much = true;
        return NULL;
    }
    DrawCommand *c = &s->commands[s->command_count++];
    *c = (DrawCommand){.what = what, .x = x, .y = y, .text = -1, .color = script_color(rgba)};
    return c;
}
static DrawCommand *worded(Session *s, Draws what, const char *text, int32_t x, int32_t y, uint32_t rgba) {
    const uint32_t bytes = (uint32_t)strlen(text) + 1;
    DrawCommand *c = command(s, what, x, y, rgba, bytes);
    if (!c) return NULL;
    c->text = (int32_t)s->command_bytes;
    memcpy(s->command_text + s->command_bytes, text, bytes);
    s->command_bytes += bytes;
    return c;
}
static void host_draw_text(void *ctx, const ScriptText *t) {
    Session *s = ctx;
    DrawCommand *c = worded(s, DRAWS_TEXT, t->text, t->x, t->y, t->color);
    if (!c) return;
    c->size = t->size;
    c->align = t->align;
    c->wrap = t->width;
    c->written = t->written;
}
// Where the layout of a text goes: with a width its lines are inside of that, without one its x = 0 is the middle or the end of every line.
const TextRun *drawn_text(const DrawCommand *c, const char *text, float *x) {
    *x = (float)c->x - (float)c->wrap * 0.5f * (float)c->align;
    return text_layout_aligned(FONT_TEXT, text, (float)c->size, (float)c->wrap, (uint32_t)c->align);
}
static void host_text_size(void *ctx, const ScriptText *t, int32_t out[2]) {
    const char *text = words_of(((Session *)ctx)->words, t->text);
    const TextRun *run = text_layout(text, (float)t->size, (float)t->width);
    if (!run) {                                                    // a game that measures thousands of texts in one picture. Nobody holds a layout while on_draw runs
        text_forget();
        run = text_layout(text, (float)t->size, (float)t->width);
    }
    if (run) out[0] = (int32_t)ceilf(run->width), out[1] = (int32_t)ceilf(run->height);
}
static void host_draw_image(void *ctx, const ScriptImage *i) {
    Session *s = ctx;
    s->asked_pictures = true;
    DrawCommand *c = worded(s, DRAWS_IMAGE, i->name, i->x, i->y, i->color);
    if (!c) return;
    c->w = i->w, c->h = i->h;
    c->frame = i->frame, c->columns = i->columns, c->rows = i->rows;
    c->angle = (uint16_t)(int32_t)floorf(i->turn * (65536 / 360.0f) + 0.5f);
    c->flip = i->flip;
}
static void host_draw_rect(void *ctx, int32_t x, int32_t y, int32_t w, int32_t h, uint32_t rgba) {
    DrawCommand *c = command(ctx, DRAWS_RECT, x, y, rgba, 0);
    if (!c) return;
    c->w = w;
    c->h = h;
}
static void host_over_papers(void *ctx) { ((Session *)ctx)->under_count = ((Session *)ctx)->command_count; }
// With the camera of the very picture that on_draw belongs to, and with things where that picture shows them: between two ticks.
enum { FAR_OUT = 100000 };                                         // canvas units; a script may still add to it and draw there
static bool host_to_screen(void *ctx, uint32_t id, const float at[3], int32_t place[2]) {
    const Session *s = ctx;
    const float w = (float)s->picture.width, h = (float)s->picture.height;
    float where[3] = {at[0], at[1], at[2]}, px, py;
    if (id) {
        const Place3D p = room_place(&s->world, world_index(&s->world, id), NULL, s->picture.alpha);
        for (int i = 0; i < 3; i++) where[i] += p.m[i * 4 + 3];
    } else where[1] += world_floor(&s->world, at[0], at[2], false, NULL);       // y counts from the ground, as it does for everybody
    const Camera3D camera = drawn_camera(s, s->picture.alpha, (uint32_t)s->picture.width, (uint32_t)s->picture.height);
    place[0] = place[1] = -FAR_OUT;
    if (!camera3d_pixel(&camera, where, w, h, &px, &py)) return false;                // behind the eye it has no place
    const float canvas[2] = {(px - s->picture.view.x) / s->picture.view.scale, (py - s->picture.view.y) / s->picture.view.scale};
    for (int i = 0; i < 2; i++) place[i] = canvas[i] < -FAR_OUT ? -FAR_OUT : canvas[i] > FAR_OUT ? FAR_OUT : (int32_t)floorf(canvas[i] + 0.5f);
    return px >= 0 && py >= 0 && px < w && py < h;
}
static void host_view(void *ctx, int32_t out[4]) {
    const Session *s = ctx;
    const PlatView v = s->picture.view;
    const float edge[4] = {floorf(-v.x / v.scale), floorf(-v.y / v.scale), ceilf(((float)s->picture.width - v.x) / v.scale), ceilf(((float)s->picture.height - v.y) / v.scale)};      // outwards, so that nothing of the edge stays free
    for (int i = 0; i < 4; i++) out[i] = edge[i] < -FAR_OUT ? -FAR_OUT : edge[i] > FAR_OUT ? FAR_OUT : (int32_t)edge[i];               // a window can be a line
}
static void add_words(char *out, size_t cap, const char *more) {      // as much of it as there is room for
    const size_t used = strlen(out), n = strlen(more), room = cap - 1 - used;
    memcpy(out + used, more, n < room ? n : room);
    out[used + (n < room ? n : room)] = 0;
}
static void host_key_name(void *ctx, uint32_t action, char *out, size_t cap) {
    static const PlatControl CONTROLS[ACTION_COUNT] = {CONTROL_ATTACK, CONTROL_SPECIAL, CONTROL_DASH, CONTROL_USE, CONTROL_FIRST, CONTROL_SECOND, CONTROL_MENU, CONTROL_JUMP};     // bit n of ACTION_...
    static const PlatControl WAYS[4] = {CONTROL_UP, CONTROL_LEFT, CONTROL_DOWN, CONTROL_RIGHT};                      // W A S D
    const bool pad = ((const Session *)ctx)->pad;
    out[0] = 0;
    for (int i = 0; i < ACTION_COUNT; i++) {
        if (action != 1u << i) continue;
        const PlatBinding b = plat_binding(CONTROLS[i]);
        add_words(out, cap, plat_press_name(pad ? b.pad : b.keys[0]));
    }
    if (action) return;
    if (pad) { add_words(out, cap, "Left stick"); return; }
    for (int i = 0; i < 4; i++) add_words(out, cap, i ? " " : ""), add_words(out, cap, plat_press_name(plat_binding(WAYS[i]).keys[0]));
}
static const char *host_why(void *ctx) { return ((Session *)ctx)->why; }
static void host_sparks(void *ctx, const ScriptSparks *burst) {
    Session *s = ctx;
    ScriptSparks b = *burst;
    if (b.side) {                                                  // they come to lie on what is under them
        const Ask walls = {.only = ASK_WALLS};
        RayHit hit;
        b.floor = world_ray(&s->world, b.x, -b.y - 0.02f, b.x, -b.y + 20, 0, &walls, &hit) ? -hit.z : -1e6f;
    }
    sparks_start(&s->sparks, &b, s->desk.tick, script_room(s->script));
}
static float host_clip_seconds(void *ctx, const char *model, const char *clip) { return clips_find(&((Session *)ctx)->clips, model, clip); }
void session_set_clips(Session *s, const char *text, size_t bytes) {
    memset(&s->clips, 0, sizeof s->clips);
    clips_read(&s->clips, text, bytes);
}

// ---- scenes ----
static uint32_t find_scene(const Session *s, const char *name, size_t bytes) {
    uint32_t i = 0;
    while (i < s->scene_count && !(strlen(s->scenes[i].name) == bytes && memcmp(s->scenes[i].name, name, bytes) == 0)) i++;
    return i;
}
static bool host_scene(void *ctx, const char *name, const char **text, size_t *bytes) {
    const Session *s = ctx;
    const uint32_t i = find_scene(s, name, strlen(name));
    if (i == s->scene_count) return false;
    *text = s->scene_text + s->scenes[i].at;
    *bytes = s->scenes[i].bytes;
    return true;
}

bool session_set_scene(Session *s, const char *name, const char *text, size_t bytes) {
    static const char ENDING[] = ".scene";
    size_t length = strlen(name);
    if (length >= sizeof ENDING - 1 && strcmp(name + length - (sizeof ENDING - 1), ENDING) == 0) length -= sizeof ENDING - 1;
    const uint32_t i = find_scene(s, name, length);
    const uint32_t was = i < s->scene_count ? s->scenes[i].bytes : 0;
    if (length == 0 || length >= ASSET_NAME || i == SESSION_SCENES || bytes > SESSION_SCENE_BYTES - (s->scene_bytes - was)) return false;
    if (i < s->scene_count) {                                      // the old text goes, and the ones behind it move up
        const uint32_t at = s->scenes[i].at;
        memmove(s->scene_text + at, s->scene_text + at + was, s->scene_bytes - at - was);
        for (uint32_t k = 0; k < s->scene_count; k++)
            if (s->scenes[k].at > at) s->scenes[k].at -= was;
        s->scene_bytes -= was;
    } else {
        memset(s->scenes[i].name, 0, sizeof s->scenes[i].name);
        memcpy(s->scenes[i].name, name, length);
        s->scene_count++;
    }
    s->scenes[i].at = s->scene_bytes;
    s->scenes[i].bytes = (uint32_t)bytes;
    memcpy(s->scene_text + s->scene_bytes, text, bytes);
    s->scene_bytes += (uint32_t)bytes;
    return true;
}

// ---- life: one block with the session, the script's memory and the world's ----
static size_t script_offset(void) { return (sizeof(Session) + 63) & ~(size_t)63; }
static size_t work_offset(void) { return script_offset() + SCRIPT_MEMORY; }
size_t session_bytes(void) { return work_offset() + world_work_bytes(); }

Session *session_create(void *memory, size_t bytes, uint64_t seed, void (*log)(const char *text)) {
    if (!memory || (uintptr_t)memory % 16 || bytes < session_bytes()) return NULL;
    Session *s = memory;
    memset(s, 0, sizeof *s);
    desk_reset(&s->desk);
    s->log = log;
    s->why = "";
    const ScriptHost host = {
        .ctx = s, .add_paper = host_add_paper, .slide_paper = host_slide_paper, .remove_paper = host_remove_paper,
        .set_text = host_set_text, .play_with = host_play, .has_sound = host_has_sound, .log = host_log, .draw_text_with = host_draw_text, .text_size = host_text_size,
        .draw_rect = host_draw_rect, .why = host_why, .scene = host_scene, .sparks = host_sparks, .clip_seconds = host_clip_seconds, .to_screen = host_to_screen, .view = host_view, .key_name = host_key_name,
        .hold_stamp = host_hold_stamp, .clear_stamps = host_clear_stamps, .over_papers = host_over_papers, .close_lens = host_close_lens,
        .paper = host_paper, .nth_paper = host_nth_paper, .raise_paper = host_raise_paper, .lock_paper = host_lock_paper,
        .set_picture = host_set_picture, .set_page = host_set_page, .draw_image = host_draw_image, .achieve = host_achieve,
    };
    s->script = script_create((uint8_t *)memory + script_offset(), SCRIPT_MEMORY, seed, &host);
    s->work = world_work_init((uint8_t *)memory + work_offset(), world_work_bytes());
    if (!s->script || !s->work) return NULL;
    world_init(&s->world);
    script_use_room(s->script, &(ScriptRoom){.world = &s->world, .work = s->work, .kinds = {&s->kinds[0], &s->kinds[1]}});
    return s;
}

void session_destroy(Session *s) { script_destroy(s->script); }

// The papers as they are now: nothing moves smoothly out of a world that was just replaced.
static void settle(Session *s) {
    memcpy(s->before, s->desk.papers, sizeof s->before);
    s->before_count = s->desk.paper_count;
}

// input:pressed("jump"): the name stands in quotes somewhere.
static bool can_jump(const ScriptFile *files, uint32_t count) {
    for (uint32_t i = 0; i < count; i++)
        for (size_t at = 0; at + 6 <= files[i].len; at++) {
            const char *c = files[i].text + at;
            if ((*c == '"' || *c == '\'') && c[5] == *c && memcmp(c + 1, "jump", 4) == 0) return true;
        }
    return false;
}

bool session_load_scripts(Session *s, const ScriptFile *files, uint32_t count) {
    if (!script_load(s->script, files, count, &s->docs)) {
        session_set_error(s, script_error(s->script));
        return false;
    }
    const bool new_room = s->has_scripts && !s->has_room && script_has_room(s->script);
    s->has_scripts = true;
    s->has_room = script_has_room(s->script);
    s->said_too_much = s->said_no_ink = false;
    plat_usual_jumps(can_jump(files, count));
    if (s->unstarted || new_room) return session_start_in(s, s->seed, s->first[0] ? s->first : NULL);       // a game that gets its first room has to enter it
    s->paused = false;
    s->error[0] = 0;
    return true;
}

void session_set_first(Session *s, const ScriptSet *sets, uint32_t count) { script_set_first(s->script, sets, count); }

static void nothing_flies(Session *s) {                            // sparks and trails know their tick, and that one comes again
    s->sparks.next = 0;
    memset(&s->trails, 0, sizeof s->trails);
}

// over: state.kept stays.
static bool start(Session *s, uint64_t seed, const char *scene, bool over) {
    assert(s->has_scripts);
    s->load_note = "";
    desk_reset(&s->desk);
    const StampDef *stamp = desk_first_stamp(&s->docs);
    if (stamp) s->desk.tool = stamp->number;
    s->sound_count = s->sounds_before = 0;
    s->seed = seed;
    char first[ASSET_NAME] = {0};                                  // scene may be s->first
    for (size_t i = 0; scene && scene[i] && i < sizeof first - 1; i++) first[i] = scene[i];
    memcpy(s->first, first, sizeof first);
    script_seed(s->script, seed);
    s->actions = (Actions){0};
    nothing_flies(s);
    memset(s->earned, 0, sizeof s->earned), memset(s->told, 0, sizeof s->told);
    if (s->has_room) s->good_world = s->world;
    slips_forget(s);
    bool ok = over ? script_start_over(s->script) : script_start_in(s->script, scene ? s->first : NULL);
    if (ok) {
        s->error[0] = 0;
    } else {                              // half a start is no game: nothing of it stays, so the fixed script can be loaded
        session_set_error(s, script_error(s->script));
        if (s->for_player) slips_say(s, s->error);
        if (s->has_room) s->world = s->good_world;     // it belongs to what the rollback gives back
        script_rollback(s->script);
        desk_reset(&s->desk);
        s->sound_count = s->sounds_before = 0;
    }
    s->paused = s->unstarted = !ok;
    settle(s);
    return ok;
}
bool session_start_in(Session *s, uint64_t seed, const char *scene) { return start(s, seed, scene, false); }
bool session_start(Session *s, uint64_t seed) { return start(s, seed, NULL, false); }
bool session_start_over(Session *s, uint64_t seed) { return start(s, seed, NULL, true); }
bool session_keeps(const Session *s) { return s->has_scripts && script_keeps(s->script); }

// on_click or on_drop, when the left button was let go in this tick.
static bool let_go(Session *s, const Press *ended) {
    ScriptStamp click;
    ScriptPaper paper;
    switch (desk_let_go(&s->desk, &s->docs, ended, &click, &paper)) {
    case HAND_CLICK: return script_click(s->script, &click);
    case HAND_DROP: return script_drop(s->script, &paper);
    case HAND_NOTHING: break;
    }
    return true;
}

static void say_earned(Session *s) {
    for (uint32_t i = 0; s->log && i < s->docs.achievement_count; i++) {
        if (!((s->earned[i / 32] & ~s->good_earned[i / 32]) >> i % 32 & 1)) continue;
        const char *const parts[] = {"earned ", s->docs.achievements[i].id, ": ", s->docs.achievements[i].name};
        char text[160] = "";
        size_t n = 0;
        for (int k = 0; k < 4; k++) for (const char *c = parts[k]; *c && n < sizeof text - 1; c++) text[n++] = *c;
        text[n] = 0;
        s->log(text);
    }
}

// ---- one tick: input, on_stamp, on_click or on_drop, slides, on_tick (PRD section 7), then the room ----
// The world begins its step before on_tick of main.lua, so that a thing which is moved there glides and touches like any other.
static bool step(void *state, const InputFrame *in) {
    Session *s = state;
    if (s->paused) return false;
    s->pad = in->keys & KEY_PAD;
    s->good = s->desk;
    memcpy(s->good_earned, s->earned, sizeof s->earned);
    if (s->has_room) s->good_world = s->world, s->good_actions = s->actions;
    const uint32_t sounds = s->sounds_before = s->sound_count, sparks = s->sparks.next;
    const bool entered = !s->has_room || script_enter_first(s->script);
    const uint32_t born = s->world.next_id;
    const bool frozen = s->has_room && !world_begin(&s->world);

    s->desk.tick++;
    ScriptStamp stamp;
    Press ended;
    bool stamped = desk_input(&s->desk, &s->docs, in, &stamp, &ended);
    slips_hand(s, &stamped, &stamp, &ended);
    if (s->desk.held >= 0 && s->good.held < 0) play(s, "paper");
    if (stamped) play(s, "stamp");
    bool ok = entered && (!stamped || script_stamp(s->script, &stamp)) && let_go(s, &ended);
    if (ok) {
        desk_slides(&s->desk);
        ScriptInput input = {.x = in->cursor_x >> 4, .y = in->cursor_y >> 4, .pressed = (in->buttons & ~s->good.buttons_before & BUTTON_LEFT) != 0};
        steer_input(in, &input);
        if (s->has_room) room_input(&s->good_world, in, &s->actions, &input);
        ok = script_tick(s->script, &input);
        if (ok && s->has_room) {
            room_input_for_kinds(&s->actions, frozen, &input);
            ok = script_room_tick(s->script, &input, born, frozen);
        }
        ok = ok && script_commit(s->script);
    }
    if (!ok) {   // as if the tick had never begun
        session_set_error(s, script_error(s->script));
        if (s->has_room) s->world = s->good_world, s->actions = s->good_actions;     // first: the script looks at the world
        script_rollback(s->script);
        s->desk = s->good;
        memcpy(s->earned, s->good_earned, sizeof s->earned);
        s->sound_count = sounds;
        s->sparks.next = sparks;
        s->paused = !s->for_player;
        slips_failed(s);
        return false;
    }
    slips_good(s);
    if (s->for_player) s->error[0] = 0;
    if (s->desk.stamps_refused > s->good.stamps_refused && !s->said_no_ink) {
        s->said_no_ink = true;
        if (s->log) s->log("qge: there are 256 prints of stamps on the papers, and that is the most: new ones leave no ink. Take some away with qge.clear_stamps or qge.remove_paper");
    }
    if (memcmp(s->earned, s->good_earned, sizeof s->earned) != 0) say_earned(s);
    if (s->has_room) trails_note(&s->trails, &s->world, s->art, s->desk.tick, script_room(s->script));
    memcpy(s->before, s->good.papers, sizeof s->before);
    s->before_count = s->good.paper_count;
    return true;
}

static void init(void *state, uint64_t seed) { session_start(state, seed); }

// ---- saving: magic, length of the desk part, in a game with a room the length of the world and the actions, then desk, world and script ----
// The script's part has the marks of all three, a hash of each: one bit that a disk has lost would be another number, or another name in `state`,
// and no reader could see it. A save with a damaged desk or script is refused, so that whoever has an older one takes that. With a damaged world
// it is only the room that begins anew. The first saves of order 019 and older ones have no marks.
static uint32_t mark_of(const uint8_t *bytes, size_t count) {
    const uint64_t h = hash_bytes(HASH_START, bytes, count);
    return (uint32_t)(h ^ h >> 32);
}
static size_t save(void *state, void *dst, size_t cap) {
    Session *s = state;
    uint8_t *out = dst;
    const size_t head_bytes = s->has_room ? 16 : 8;
    if (cap < head_bytes || s->unstarted) return 0;
    size_t desk = desk_save(&s->desk, out + head_bytes, cap - head_bytes), at = head_bytes + desk;
    if (!desk) return 0;
    const size_t world = s->has_room ? world_save(&s->world, out + at, cap - at) : 0;
    if (s->has_room && !world) return 0;
    uint32_t head[4] = {s->has_room ? SAVE_ROOM : SAVE_DESK, (uint32_t)desk, (uint32_t)world};
    memcpy(&head[3], &s->actions, sizeof s->actions);
    memcpy(out, head, head_bytes);
    at += world;
    const uint32_t marks[2] = {mark_of(out + head_bytes, desk), mark_of(out + head_bytes + desk, world)};
    size_t script = script_save_whole(s->script, marks, out + at, cap - at);
    return script ? at + script : 0;
}

typedef struct { bool room, world_whole; uint32_t desk, world, script; Actions actions; const uint8_t *at; } Saved;
static bool parts_of(const void *src, size_t len, Saved *out) {
    uint32_t head[4] = {0};
    if (!src || len < 8) return false;
    memcpy(head, src, 8);
    out->room = head[0] == SAVE_ROOM;
    const size_t head_bytes = out->room ? 16 : 8;
    if ((!out->room && head[0] != SAVE_DESK) || len < head_bytes) return false;
    memcpy(head, src, head_bytes);
    len -= head_bytes;
    if (head[1] > len || head[2] > len - head[1] || len - head[1] - head[2] > UINT32_MAX) return false;
    out->desk = head[1], out->world = head[2], out->script = (uint32_t)(len - head[1] - head[2]);
    out->at = (const uint8_t *)src + head_bytes;
    memcpy(&out->actions, &head[3], sizeof out->actions);
    return actions_ok(&out->actions);
}
// The three parts of a save. False: these bytes are none, or something other than the world is damaged.
static bool saved_parts(const void *src, size_t len, Saved *out, ScriptSaved *said) {
    if (!parts_of(src, len, out) || !script_saved(out->at + out->desk + out->world, out->script, said)) return false;
    out->world_whole = !said->marked || said->before[1] == mark_of(out->at + out->desk, out->world);
    return !said->marked || said->before[0] == mark_of(out->at, out->desk);
}
void session_save_seal(void *save, size_t len) {
    Saved p;
    if (!parts_of(save, len, &p)) return;
    script_save_seal((uint8_t *)save + len - p.script, p.script, (const uint32_t[2]){mark_of(p.at, p.desk), mark_of(p.at + p.desk, p.world)});
}

// What a script can reach while it reads its part, as in a tick: game.on_load and on_spawn may use every function there is.
typedef struct { uint32_t sound_count, sounds_before, sparks; } Before;
static Before keep_all(Session *s) {
    s->good = s->desk;
    memcpy(s->good_earned, s->earned, sizeof s->earned);
    if (s->has_room) s->good_world = s->world, s->good_actions = s->actions;
    return (Before){s->sound_count, s->sounds_before, s->sparks.next};
}
static void put_back(Session *s, const Before *heard) {
    s->desk = s->good;
    memcpy(s->earned, s->good_earned, sizeof s->earned);
    if (s->has_room) s->world = s->good_world, s->actions = s->good_actions;
    s->sound_count = heard->sound_count, s->sounds_before = heard->sounds_before;
    s->sparks.next = heard->sparks;
    if (script_changed(s->script)) script_rollback(s->script);     // last: it looks at the world
}

static bool load(void *state, const void *src, size_t len) {
    Session *s = state;
    Saved save;
    ScriptSaved said;
    if (!saved_parts(src, len, &save, &said)) return false;
    if (save.room != s->has_room) {
        if (s->log) s->log(save.room ? "qge: the saved game cannot be used: main.lua had kinds or a scene when this game was saved, and has none now" :
                                       "qge: the saved game cannot be used: main.lua had no kinds and no scene when this game was saved, and has them now");
        return false;
    }
    // The desk goes to the side first, so a damaged script part leaves the running game alone.
    if (!desk_load(&s->loading, save.at, save.desk)) return false;
    const Before heard = keep_all(s);
    const uint8_t *script = save.at + save.desk + save.world;
    // The script looks at the world while it reads its part. When nobody can read that world, `state` comes back all the same: into the room of then
    // as it is in its scene, or, when that does not work either, into the first one.
    ScriptAnew how = s->has_room && !(save.world_whole && world_load(&s->world, s->work, save.at + save.desk, save.world)) ? ROOM_ENTERED_AGAIN : ROOM_AS_SAVED;
    for (;;) {
        s->desk = s->loading;
        s->actions = save.actions;
        s->sounds_before = s->sound_count;                         // what is there already stays as loud as it is
        if (how != ROOM_AS_SAVED) world_init(&s->world);
        if (script_restore_anew(s->script, script, save.script, how)) break;
        put_back(s, &heard);
        if (how != ROOM_ENTERED_AGAIN) return false;
        how = ROOM_FIRST;
    }
    s->load_note = "";
    how = s->has_room ? script_anew(s->script) : ROOM_AS_SAVED;
    if (how != ROOM_AS_SAVED) {
        s->actions = (Actions){0};
        s->load_note = how == ROOM_FIRST ? SESSION_NOTE_FIRST : SESSION_NOTE_AGAIN;
        if (s->log) s->log(how == ROOM_FIRST ? "qge: the room of the saved game could not be opened, so it goes on in the first one, with all of `state`" :
                                               "qge: the room of the saved game could not be read, so it begins anew, with all of `state`");
    }
    if (memcmp(s->earned, s->good_earned, sizeof s->earned) != 0) say_earned(s);
    slips_forget(s);
    nothing_flies(s);
    s->sound_count = s->sounds_before = 0;
    s->paused = s->unstarted = false;
    s->error[0] = 0;
    settle(s);
    return true;
}
const char *session_load_note(const Session *s) { return s->load_note ? s->load_note : ""; }

bool session_save_info(const void *src, size_t len, SaveInfo *out) {
    DeskState desk;
    ScriptSaved said;
    Saved save;
    memset(out, 0, sizeof *out);
    if (!saved_parts(src, len, &save, &said) || !desk_load(&desk, save.at, save.desk)) return false;
    out->ticks = desk.tick;
    out->kept = said.kept;
    memcpy(out->room, said.scene, sizeof out->room);
    return true;
}

static uint32_t sections(void *state, SimSection out[SIM_MAX_SECTIONS]) {
    Session *s = state;
    uint32_t n = desk_sections(&s->desk, out);
    out[n].name = "random numbers";
    out[n + 1].name = "script state";
    script_hash(s->script, &out[n].hash, &out[n + 1].hash);
    n += 2;
    if (s->has_room) {
        out[n - 1].hash = hash_bytes(out[n - 1].hash, &s->actions, sizeof s->actions);     // what the script would be told next
        n += world_sections(&s->world, out + n);
    }
    return n;
}

SimRules session_rules(Session *s) {
    return (SimRules){.state = s, .init = init, .step = step, .save = save, .load = load, .sections = sections};
}

const char *session_error(const Session *s) { return s->error; }
const char *session_refused(const Session *s) { return script_error(s->script); }
void session_notice(Session *s, const char *text) { s->notice = text; }
bool session_paused(const Session *s) { return s->paused; }
bool session_add_fields(Session *s) { return !s->has_scripts || script_add_fields(s->script); }
void session_for_player(Session *s) { s->for_player = true, script_for_player(s->script); }
uint32_t session_failures(const Session *s) { return s->paused ? UINT32_MAX : s->failures; }
bool session_hurt(const Session *s) { return s->slips.hurt; }
bool session_own_pause(const Session *s) { return s->has_scripts && script_own_pause(s->script); }
float session_rumble(const Session *s) {
    if (!s->has_room || s->paused || s->still >= 1) return 0;
    const float part = world_shaking(&s->world) * 4 * (1 - s->still);          // a quarter of a metre is all that a motor can do, 0.1 is a blow
    return part < 1 ? part : 1;
}
float session_shake(const Session *s) { return 1 - s->still; }
void session_set_words(Session *s, Words *w) { s->words = w; }
void session_set_shake(Session *s, float part) { s->still = part > 0 ? part < 1 ? 1 - part : 0 : 1; }
const DeskState *session_desk(const Session *s) { return &s->desk; }
bool session_has_room(const Session *s) { return s->has_room; }
const World *session_world(const Session *s) { return &s->world; }
uint32_t session_pace(const Session *s) { return s->has_room ? world_pace(&s->world) : SIM_PACE; }

uint32_t session_take_sounds(Session *s, uint32_t *names, uint32_t cap) {
    uint32_t n = s->sound_count < cap ? s->sound_count : cap;
    for (uint32_t i = 0; i < n; i++) names[i] = s->sounds[i].name;
    s->sound_count = s->sounds_before = 0;
    return n;
}

const Achievement *session_achievements(const Session *s, uint32_t *count) { return *count = s->docs.achievement_count, s->docs.achievements; }
int session_earned(Session *s) {
    for (uint32_t i = 0; i < s->docs.achievement_count; i++) {
        const uint32_t bit = 1u << i % 32;
        if (!(s->earned[i / 32] & ~s->told[i / 32] & bit)) continue;
        s->told[i / 32] |= bit;
        return (int)i;
    }
    return -1;
}
float session_echo(const Session *s, float *seconds) {
    *seconds = s->has_room ? s->world.scene.echo_seconds : 1;
    return s->has_room ? s->world.scene.echo : 0;
}
const char *session_music(const Session *s, float *volume, uint32_t *fade_ticks) { return script_music(s->script, volume, fade_ticks); }

size_t session_describe(Session *s, char *dst, size_t cap) { return script_describe(s->script, dst, cap); }

// Nobody sees what is nearly clear, or stands beside the canvas. Something that covers it is not found here: a picture shows that.
static bool can_be_seen(const DrawCommand *c, const char *text) {
    enum { CLEAR = 16 };                                           // of 255
    if (c->color >> 24 < CLEAR || c->y >= CANVAS_H || (c->align == ALIGN_LEFT && c->x >= CANVAS_W)) return false;
    if (c->align == ALIGN_LEFT && c->x >= 0 && c->y >= 0) return true;
    const TextRun *run = text_layout(text, (float)c->size, (float)c->wrap);
    if (!run) return true;
    const float left = (float)c->x - run->width * 0.5f * (float)c->align;
    return left < CANVAS_W && left + run->width > 0 && (float)c->y + run->height > 0;
}
bool session_drew_text(const Session *s, const char *part) {
    text_make_room();
    for (uint32_t i = 0; i < s->command_count; i++)
        if (s->commands[i].what == DRAWS_TEXT && strstr(s->command_text + s->commands[i].text, part) && can_be_seen(&s->commands[i], s->command_text + s->commands[i].text)) return true;
    return false;
}

// ---- for src/agent: what a command can look at ----
const DocSet *session_docs(const Session *s) { return &s->docs; }
void session_set_pictures(Session *s, Pictures *p) { s->pictures = p; }
bool session_wants_pictures(const Session *s) { return s->docs.pictures || s->asked_pictures; }
size_t session_look(Session *s, char *dst, size_t cap, bool *cut) { return script_look(s->script, dst, cap, cut); }
size_t session_script_state(Session *s, void *dst, size_t cap) { return script_save(s->script, dst, cap); }
const char *session_kind_name(const Session *s, uint32_t nth) { return script_kind_name(s->script, nth); }
const World *session_kinds(const Session *s) { return script_kinds(s->script); }
void session_copy_scenes(Session *to, const Session *from) {
    memcpy(to->scenes, from->scenes, sizeof to->scenes);
    memcpy(to->scene_text, from->scene_text, sizeof to->scene_text);
    to->scene_count = from->scene_count;
    to->scene_bytes = from->scene_bytes;
}
