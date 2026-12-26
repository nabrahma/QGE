// The Game screen: the running game, its past, and its state. The game is a Session, stepped as `qge run` does it: SimClock
// says how many ticks, InputQueue gives each tick its input. Every tick's input is kept, every half second the whole state, and
// the scripts of every reload. So any moment is one state and at most 29 ticks away, and it is always the same moment: the ticks
// before a reload are made again by the code that made them.
#include "editor/ed.h"
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

const float ED_SPEEDS[SPEED_COUNT] = {0.25f, 0.5f, 1, 2, 4};
static const char *const SPEED_NAMES[SPEED_COUNT] = {"1/4", "1/2", "1x", "2x", "4x"};
static const uint64_t CATCH_UP_NS = 8000000;               // of a frame, for running old ticks again

static Editor *listener;                                   // qge.log has no place for a context
static void on_log(const char *text) {
    if (listener && !listener->play.quiet) ed_say(listener, SAY_GAME, "%s", text);
}

void ed_time_text(uint32_t tick, char *out, size_t cap) {
    uint32_t tenths = tick / 6;
    ed_text(out, cap, "%u:%02u.%u", tenths / 600, tenths / 10 % 60, tenths % 10);
}

bool ed_play_init(Editor *e) {
    Play *p = &e->play;
    if (p->memory) return true;
    const size_t bytes = session_bytes() + PLAY_TICKS * sizeof *p->inputs + PLAY_POINTS * sizeof *p->points + SESSION_SAVE_BYTES + PLAY_POINT_BYTES + PLAY_CODE_BYTES + 1024;
    p->memory = plat_allocate(bytes);
    if (!p->memory) return false;
    Arena a = arena_make((uint8_t *)p->memory + session_bytes(), bytes - session_bytes());
    p->inputs = arena_push(&a, PLAY_TICKS * sizeof *p->inputs, 64);
    p->points = arena_push(&a, PLAY_POINTS * sizeof *p->points, 64);
    p->save = arena_push(&a, SESSION_SAVE_BYTES, 64);
    p->bytes = arena_push(&a, PLAY_POINT_BYTES, 64);
    p->codes = arena_push(&a, PLAY_CODE_BYTES, 64);
    return p->inputs && p->points && p->save && p->bytes && p->codes;
}

void ed_play_close(Editor *e) {
    if (e->play.session) session_destroy(e->play.session);
    plat_free(e->play.memory);
    e->play.session = NULL;
    e->play.memory = NULL;
    listener = NULL;
}

// ---- the past ----
static Point *point(const Play *p, uint32_t i) { return &p->points[(p->first_point + i) % PLAY_POINTS]; }
static void drop_oldest(Play *p) {
    p->first_point = (p->first_point + 1) % PLAY_POINTS;
    p->point_count--;
}
uint32_t ed_first_tick(const Play *p) { return p->point_count ? point(p, 0)->tick : p->tick; }

static void forget_after(Play *p, uint32_t tick) {         // states only; the inputs stay
    while (p->point_count && point(p, p->point_count - 1)->tick > tick) p->point_count--;
}

static void add_point(Play *p) {
    const Point *last = p->point_count ? point(p, p->point_count - 1) : NULL;
    if (last && last->tick >= p->tick) return;             // it is known
    uint32_t bytes = (uint32_t)p->rules.save(p->session, p->save, SESSION_SAVE_BYTES), end = last ? last->offset + last->bytes : 0, at = end;
    if (!bytes) return;
    bool around = at + bytes > PLAY_POINT_BYTES;
    if (around) at = 0;
    while (p->point_count) {                               // the oldest ones make room
        const Point *o = point(p, 0);
        bool under = o->offset < at + bytes && o->offset + o->bytes > at;
        if (!under && !(around && o->offset >= end) && p->point_count < PLAY_POINTS) break;
        drop_oldest(p);
    }
    memcpy(p->bytes + at, p->save, bytes);
    p->point_count++;
    *point(p, p->point_count - 1) = (Point){p->tick, at, bytes};
}

// ---- the code of then ----
// One epoch is its files: name, zero, length, text. Copied with memcpy, because nothing is aligned here.
static size_t pack_code(const ScriptFile *files, uint32_t count, char *out, size_t cap) {            // 0: no room
    size_t used = 0;
    for (uint32_t i = 0; i < count; i++) {
        size_t name = strlen(files[i].name) + 1;
        uint32_t bytes = (uint32_t)files[i].len;
        if (used + name + sizeof bytes + bytes > cap) return 0;
        memcpy(out + used, files[i].name, name);
        memcpy(out + used + name, &bytes, sizeof bytes);
        memcpy(out + used + name + sizeof bytes, files[i].text, bytes);
        used += name + sizeof bytes + bytes;
    }
    return used;
}
static uint32_t unpack_code(const char *at, size_t bytes, ScriptFile out[SCRIPT_MAX_FILES]) {
    uint32_t count = 0, length;
    for (const char *end = at + bytes; at < end && count < SCRIPT_MAX_FILES; at += length) {
        const char *name = at;
        at += strlen(at) + 1;
        memcpy(&length, at, sizeof length);
        at += sizeof length;
        out[count++] = (ScriptFile){name, at, length};
    }
    return count;
}

static uint32_t epoch_at(const Play *p, uint32_t tick) {
    uint32_t i = p->epoch_count;
    while (i > 1 && p->epochs[i - 1].tick > tick) i--;
    return i - 1;
}

static void drop_epoch(Play *p) {                          // the oldest one, and the time it made: nobody could show it any more
    const uint32_t bytes = p->epochs[0].bytes, used = p->epochs[p->epoch_count - 1].offset + p->epochs[p->epoch_count - 1].bytes;
    memmove(p->codes, p->codes + bytes, used - bytes);
    memmove(p->epochs, p->epochs + 1, --p->epoch_count * sizeof *p->epochs);
    for (uint32_t i = 0; i < p->epoch_count; i++) p->epochs[i].offset -= bytes;
    if (p->code) p->code--;
    while (p->epoch_count && p->point_count && point(p, 0)->tick < p->epochs[0].tick) drop_oldest(p);
}

// From this tick on the world is made by these scripts, which the session has already. What was known of later is over: other
// code made it. The inputs stay, so going forward plays them again with the new code.
static void new_epoch(Play *p, const ScriptFile *files, uint32_t count) {
    while (p->epoch_count && p->epochs[p->epoch_count - 1].tick >= p->tick) p->epoch_count--;
    while (p->point_count && point(p, p->point_count - 1)->tick >= p->tick) p->point_count--;
    for (;;) {
        uint32_t end = p->epoch_count ? p->epochs[p->epoch_count - 1].offset + p->epochs[p->epoch_count - 1].bytes : 0;
        size_t bytes = p->epoch_count < PLAY_EPOCHS ? pack_code(files, count, p->codes + end, PLAY_CODE_BYTES - end) : 0;
        if (bytes) {
            p->code = p->epoch_count;
            p->epochs[p->epoch_count++] = (Epoch){p->tick, end, (uint32_t)bytes};
            break;
        }
        drop_epoch(p);
    }
    add_point(p);
}

static bool use_epoch(Play *p, uint32_t i) {               // the scripts of then
    ScriptFile files[SCRIPT_MAX_FILES];
    if (p->code == i) return true;
    if (!session_load_scripts(p->session, files, unpack_code(p->codes + p->epochs[i].offset, p->epochs[i].bytes, files))) return false;
    p->code = i;
    return true;
}

static bool load_point(Play *p, const Point *o) {          // with the code that made it
    if (!use_epoch(p, epoch_at(p, o->tick)) || !p->rules.load(p->session, p->bytes + o->offset, o->bytes)) return false;
    p->tick = o->tick;
    p->broken = false;
    p->error[0] = 0;
    return true;
}

static void add_mark(Play *p, bool error) {
    if (p->mark_count && p->marks[p->mark_count - 1].tick == p->tick && p->marks[p->mark_count - 1].error == error) return;
    if (p->mark_count == PLAY_MARKS) memmove(p->marks, p->marks + 1, --p->mark_count * sizeof *p->marks);
    p->marks[p->mark_count++] = (PlayMark){p->tick, error};
}

static bool run_tick(Play *p, InputFrame in) {
    in.tick = p->tick;
    if (!p->rules.step(p->session, &in)) return false;
    p->inputs[p->tick % PLAY_TICKS] = in;
    if (++p->tick > p->end) p->end = p->tick;
    if (p->tick % PLAY_POINT_EVERY == 0) add_point(p);
    while (p->point_count > 1 && p->end - point(p, 0)->tick > PLAY_TICKS) drop_oldest(p);            // the inputs after it are written over
    return true;
}

static void cut_future(Editor *e) {                        // the person plays on from here, always with the newest code
    Play *p = &e->play;
    if (p->tick == p->end) return;
    if (p->code + 1 < p->epoch_count) {                    // as if it had been saved at this moment
        const Epoch newest = p->epochs[p->epoch_count - 1];
        memcpy(e->buffer, p->codes + newest.offset, newest.bytes);                // its place is about to be used again
        ScriptFile files[SCRIPT_MAX_FILES];
        uint32_t count = unpack_code(e->buffer, newest.bytes, files);
        if (session_load_scripts(p->session, files, count)) {
            new_epoch(p, files, count);
            add_mark(p, false);
        }
    }
    while (p->epoch_count > 1 && p->epochs[p->epoch_count - 1].tick > p->tick) p->epoch_count--;
    forget_after(p, p->tick);
    p->end = p->tick;
    uint32_t kept = 0;
    for (uint32_t i = 0; i < p->mark_count; i++)
        if (p->marks[i].tick <= p->tick) p->marks[kept++] = p->marks[i];
    p->mark_count = kept;
}

static void begin(Play *p, const ScriptFile *files, uint32_t count) {            // on_start has just worked
    p->started = p->fresh = true;
    p->broken = false;
    p->tick = p->end = p->goal = p->steps = 0;
    p->first_point = p->point_count = p->mark_count = p->epoch_count = p->code = 0;
    p->clock = (SimClock){0};
    p->queue = (InputQueue){0};
    p->alpha = 1;
    new_epoch(p, files, count);
}

// ---- errors ----
// The editor says what is wrong, in its own words and on the line. The picture stays free of it.
static void report(Editor *e, bool jump) {
    Play *p = &e->play;
    const char *error = session_error(p->session);
    p->broken = p->started && session_paused(p->session);
    if (!error[0]) return;
    char all[1024];
    ed_copy(all, sizeof all, error);
    session_set_error(p->session, "");
    ed_copy(p->error, sizeof p->error, all);
    p->error[strcspn(p->error, "\n")] = 0;
    ed_problem(e, FROM_GAME, all);
    ed_say(e, SAY_BAD, "%s", p->error);
    if (p->broken) add_mark(p, true);
    if (!p->broken && p->started) ed_status(e, SAY_BAD, "The new code has a mistake. The game goes on with the old one");
    const Tab *t = ed_tab(e);
    bool writing = e->screen == SCREEN_CODE && t && ed_tab_changed(t);    // nobody wants to be moved in the middle of a line
    if (p->broken) e->status_for = 0;                      // the bar above says it, once is enough
    if (p->broken && !writing) *ed_bottom(e) = e->show_problems = true;
    if (jump && !writing && (p->broken || !p->started)) ed_go_to_error(e, p->error);
}

// ---- the rooms ----
// Scenes and clips.txt go to the game when it starts, and stay as they were: time that has gone by could not be played again
// if they changed. A scene that is open here counts as it is here.
static const Tab *open_scene(const Editor *e, const char *name) {
    for (int i = 0; i < e->tab_count; i++)
        if (strncmp(e->tabs[i].path, "scenes/", 7) == 0 && strcmp(e->tabs[i].path + 7, name) == 0) return &e->tabs[i];
    return NULL;
}

// Goes over all of them. give: to the session. Returns a number for their names and texts.
static uint64_t look_at_scenes(Editor *e, bool give) {
    char folder[ED_PATH], path[PATH_IN];
    uint64_t hash = HASH_START;
    ed_full_path(e, "scenes", folder);
    if (!folder[0] || plat_list_files(folder, ".scene", e->listing, LISTING) < 0) e->listing[0] = 0;       // a desk game has none
    for (char *at = e->listing, *end; (end = strchr(at, '\n')) != NULL; at = end + 1) {
        *end = 0;
        const Tab *t = open_scene(e, at);
        int64_t bytes = t ? (int64_t)t->doc.length : ed_join(path, sizeof path, "scenes/", at, "") ? ed_read(e, path) : -1;
        const char *text = t ? t->doc.text : e->buffer;
        hash = hash_bytes(hash, at, (size_t)(end - at) + 1);
        if (bytes < 0) {
            if (give) ed_say(e, SAY_BAD, "scenes/%s cannot be read now, so the game does not have it", at);
            continue;
        }
        hash = hash_bytes(hash, text, (size_t)bytes);
        if (give && !session_set_scene(e->play.session, at, text, (size_t)bytes))
            ed_say(e, SAY_BAD, "scenes/%s was left out: a game has at most 512 scenes with 8 MB together, and names of 63 letters", at);
    }
    return hash;
}

// ---- which room it starts in ----
static uint64_t room_hash(Editor *e, const char *name) {   // of the text of a scene as it is here
    char file[ASSET_NAME + 8], path[PATH_IN];
    if (!name[0] || !ed_join(file, sizeof file, name, ".scene", "") || !ed_join(path, sizeof path, "scenes/", file, "")) return 0;
    const Tab *t = open_scene(e, file);
    const int64_t bytes = t ? (int64_t)t->doc.length : ed_read(e, path);
    return bytes < 0 ? 0 : hash_bytes(HASH_START, t ? t->doc.text : e->buffer, (size_t)bytes);
}
static bool scene_here(Editor *e, char name[ASSET_NAME]) {                       // the one that is open on the Scene screen
    const Tab *t = ed_tab(e);
    const size_t head = sizeof "scenes/" - 1, tail = sizeof ".scene" - 1;
    if (e->screen != SCREEN_SCENE || !t || !t->scene || strlen(t->path) <= head + tail || strlen(t->path) - head - tail >= ASSET_NAME) return false;
    ed_text(name, ASSET_NAME, "%.*s", (int)(strlen(t->path) - head - tail), t->path + head);
    return true;
}
static const char *began_in(const Editor *e) {             // "" = nobody knows
    return e->play.from[0] || !e->scene.script ? e->play.from : script_first_scene(e->scene.script);
}
bool ed_play_is_here(Editor *e) {
    Play *p = &e->play;
    char now[ASSET_NAME];
    if (!p->on || !scene_here(e, now) || strcmp(now, began_in(e)) != 0) return false;
    const TextDoc *d = &ed_tab(e)->doc;
    if (p->here.version != d->version || p->here.length != d->length || strcmp(now, p->here.name) != 0) {
        ed_copy(p->here.name, sizeof p->here.name, now);
        p->here.version = d->version, p->here.length = (uint32_t)d->length;
        p->here.hash = room_hash(e, now);
    }
    return p->here.hash == p->from_hash;
}

static void give_rooms(Editor *e) {
    e->play.scenes = look_at_scenes(e, true);
    e->play.from_hash = room_hash(e, began_in(e));
    const int64_t bytes = ed_read(e, "clips.txt");
    session_set_clips(e->play.session, e->buffer, bytes > 0 ? (size_t)bytes : 0);
}

static void load(Editor *e) {
    Play *p = &e->play;
    ScriptFile files[SCRIPT_MAX_FILES];
    uint64_t hash;
    const char *why;
    uint32_t n = ed_scripts(e, files, &hash, &why);
    if (n && p->loaded == hash) return;
    p->loaded = n ? hash : 0;
    p->error[0] = 0;
    ed_no_problems(e, FROM_GAME, NULL);
    bool was_broken = p->broken, ok = n && session_load_scripts(p->session, files, n);
    if (!n) session_set_error(p->session, why);
    if (ok && !p->has_code) {
        p->has_code = true;
        ok = session_start_in(p->session, p->seed, p->from[0] ? p->from : NULL);
    }
    if (ok && !p->started) begin(p, files, n);
    else if (ok) {
        new_epoch(p, files, n);
        add_mark(p, false);
        p->fresh = true;
        ed_status(e, SAY_GOOD, was_broken ? "The game goes on" : "The new code is running");
        ed_say(e, SAY_GOOD, "%s", was_broken ? "Repaired. The game goes on with the new code" : "The new code is running");
    }
    report(e, true);
}

void ed_play_scripts(Editor *e) {
    if (e->play.on) load(e);
}

void ed_play_scenes(Editor *e) {
    Play *p = &e->play;
    if (!p->on || p->started || look_at_scenes(e, false) == p->scenes) return;
    give_rooms(e);
    p->loaded = 0;                                         // the scripts are the same, and shall be tried again
    load(e);
}

// ---- what the buttons do ----
static void start(Editor *e, const char *scene) {          // "" = where the game begins
    Play *p = &e->play;
    char from[ASSET_NAME], text[ASSET_NAME + 40];
    ed_copy(from, sizeof from, scene);                     // it may be p->from
    if (!ed_play_init(e)) return;
    ed_stop(e);
    ed_copy(p->from, sizeof p->from, from);
    listener = e;
    p->seed = e->seed ? e->seed : plat_random_seed();
    p->session = session_create(p->memory, session_bytes(), p->seed, on_log);
    if (!p->session) return;
    p->rules = session_rules(p->session);
    p->on = true;
    p->loaded = 0;
    p->cursor_x = CANVAS_W / 2 * 16, p->cursor_y = CANVAS_H / 2 * 16;       // until the mouse comes to the picture
    ed_screen(e, SCREEN_GAME);
    give_rooms(e);
    load(e);
    if (p->started && from[0] && e->scene.script && strcmp(from, script_first_scene(e->scene.script)) != 0) {
        ed_text(text, sizeof text, "Started in %s", from);
        ed_status(e, SAY_NOTE, text);
    }
}

void ed_play(Editor *e) {
    Play *p = &e->play;
    char scene[ASSET_NAME] = "";
    if (!e->has_project) return;
    ed_scene_settle(e);
    ed_paper_settle(e);
    const bool here = scene_here(e, scene);
    if (p->on && here && !ed_play_is_here(e)) {            // who builds a room wants to see this room, with what was just changed
        ed_restart(e);
        return;
    }
    if (p->on && (p->broken || !p->started)) {
        if (ed_unsaved(e)) ed_save_all(e);                 // the repair may be in there
        if (p->broken || !p->started) ed_go_to_error(e, p->error);
        else ed_screen(e, SCREEN_GAME);
        return;
    }
    if (p->on) {
        if (ed_unsaved(e)) ed_save_all(e);
        ed_screen(e, SCREEN_GAME);
        ed_pause(e, false);
        return;
    }
    ed_save_all(e);                                        // what runs is what one sees
    start(e, scene);
}

void ed_restart(Editor *e) {                               // the same room again; on the Scene screen the one that is open
    char scene[ASSET_NAME];
    if (!e->has_project) return;
    ed_scene_settle(e);
    ed_paper_settle(e);
    if (!scene_here(e, scene)) ed_copy(scene, sizeof scene, e->play.from);
    ed_save_all(e);
    start(e, scene);
}

void ed_pause(Editor *e, bool paused) {
    Play *p = &e->play;
    if (!p->started || p->broken || p->paused == paused) return;
    p->paused = paused;
    p->goal = p->tick;
    p->fresh = true;
    p->steps = 0;
    p->alpha = 1;
    p->clock = (SimClock){0};
    p->queue = (InputQueue){0};                            // clicks from before are not meant for now
}

void ed_stop(Editor *e) {
    Play *p = &e->play;
    if (p->session) session_destroy(p->session);
    p->session = NULL;
    p->on = p->paused = p->has_code = p->started = p->broken = p->captured = p->visible = p->over = p->room = false;
    p->tick = p->end = p->goal = p->steps = p->point_count = p->mark_count = 0;
    p->error[0] = p->from[0] = p->here.name[0] = 0;
    p->looked_at = 0;
    e->row_count = 0;
    e->state_crowd = false;
    ed_no_problems(e, FROM_GAME, NULL);
}

void ed_step(Editor *e) {
    Play *p = &e->play;
    if (!p->started || p->broken) return;
    ed_pause(e, true);
    if (p->tick < p->end) ed_go_to_tick(e, p->tick + 1);
    else p->steps++;
}

static void enter_next_epoch(Play *p) {                    // here new code was loaded: the state it had right after that
    for (uint32_t i = p->point_count; i-- > 0;)
        if (point(p, i)->tick == p->tick && load_point(p, point(p, i))) return;
    use_epoch(p, p->code + 1);
}

static void catch_up(Editor *e) {                          // from here to the goal, with the inputs of then
    Play *p = &e->play;
    uint64_t begun = plat_now_ns();
    uint32_t names[16];
    p->quiet = true;
    while (p->tick < p->goal) {
        if (!run_tick(p, p->inputs[p->tick % PLAY_TICKS])) p->goal = p->tick;
        else if (p->code + 1 < p->epoch_count && p->epochs[p->code + 1].tick == p->tick) enter_next_epoch(p);
        if (p->tick % 8 == 0 && plat_now_ns() - begun > CATCH_UP_NS) break;                    // the rest in the next frame
    }
    session_take_sounds(p->session, names, 16);
    p->quiet = false;
    p->alpha = 1;
    e->state_in = 0;
}

void ed_go_to_tick(Editor *e, uint32_t tick) {
    Play *p = &e->play;
    if (!p->started) return;
    p->paused = true;
    p->steps = 0;
    if (tick > p->end) tick = p->end;
    if (tick < ed_first_tick(p)) tick = ed_first_tick(p);
    if (tick == p->tick) {
        p->goal = tick;
        return;
    }
    bool there = tick > p->tick && !p->broken;             // going on from here would do
    for (uint32_t i = p->point_count; i-- > 0;) {
        const Point *o = point(p, i);
        if (o->tick > tick) continue;
        if (there && o->tick <= p->tick) break;            // and no saved state is nearer
        if (!load_point(p, o)) continue;
        there = true;
        break;
    }
    if (!there) {
        ed_status(e, SAY_BAD, "This moment cannot be opened any more");
        p->goal = p->tick;
        return;
    }
    p->goal = tick;
    catch_up(e);
    report(e, false);
}

// ---- a frame ----
static InputFrame input_now(Editor *e, const EditorInput *in) {
    Play *p = &e->play;
    const InputFrame *f = &in->in.frame;
    InputFrame out = {.cursor_x = p->cursor_x, .cursor_y = p->cursor_y};
    bool mine = p->visible && e->screen == SCREEN_GAME && !e->ask && !e->palette;
    if (mine) out.buttons = input_buttons(p->captured ? f->buttons & 0xFF : 0, p->over ? input_wheel(f) : 0);
    if (mine && !ui_wants_keys()) {                        // a letter that is typed into a field walks nowhere
        out.keys = f->keys;
        out.move_x = f->move_x, out.move_y = f->move_y, out.aim_x = f->aim_x, out.aim_y = f->aim_y;
    }
    if (!(f->buttons & 0xFF)) p->captured = false;
    return out;
}

void ed_play_frame(Editor *e, const EditorInput *in) {
    Play *p = &e->play;
    if (!p->on || !p->started) {
        ed_sounds_frame(e, NULL);
        return;
    }
    InputFrame now = input_now(e, in);
    bool heard = false;
    if (p->goal != p->tick) {
        catch_up(e);
        report(e, false);
    } else if (!p->broken && (!p->paused || p->steps)) {
        uint64_t elapsed = p->fresh ? 0 : (uint64_t)((double)e->seconds * (double)ED_SPEEDS[p->speed] * 1e9);
        p->fresh = false;
        bool more = p->paused;                             // one step by hand. Otherwise the clock says when, and the game how fast it goes
        if (p->paused) p->steps--, p->alpha = 1;
        else sim_clock_add(&p->clock, elapsed);
        input_add(&p->queue, &now);
        while (more || (!p->paused && sim_clock_tick(&p->clock, session_pace(p->session)))) {
            more = false;
            cut_future(e);
            if (!run_tick(p, input_take(&p->queue, p->tick))) break;
            p->goal = p->tick;
        }
        if (!p->paused) p->alpha = sim_clock_alpha(&p->clock);
        heard = true;
    }
    ed_sounds_frame(e, heard ? p->session : NULL);         // a game that stands still is silent
    report(e, true);                                       // also what on_draw did wrong in the last picture
}

// ---- the picture ----
static void place_picture(Editor *e, Rect area) {          // the shape of the canvas, on whole pixels
    Play *p = &e->play;
    float w = fminf(area.w, area.h * CANVAS_W / CANVAS_H), h = w * CANVAS_H / CANVAS_W, s = e->scale;
    p->width = (int)(w * s), p->height = (int)(h * s);
    if (p->width < 16 || p->height < 9) return;
    p->pixels_x = floorf((area.x + (area.w - w) * 0.5f) * s + 0.5f), p->pixels_y = floorf((area.y + (area.h - h) * 0.5f) * s + 0.5f);
    p->shown = (Rect){p->pixels_x / s, p->pixels_y / s, (float)p->width / s, (float)p->height / s};
    p->view = plat_view(p->width, p->height);
    p->visible = true;
    // Its corners are as round as those of the panels: a frame in the colour of the background covers them.
    ui_frame(ui_inset(p->shown, -4), UI_BACK, ROUND + 4, 4.5f);
}

static uint32_t thing_under(const Editor *e) {             // in the picture as it was drawn last, 0 = nobody
    const Play *p = &e->play;
    const Camera3D c = room_camera(session_world(p->session), p->alpha, (uint32_t)p->width, (uint32_t)p->height);
    float from[3], way[3];
    Hit3D hit;
    camera3d_ray(&c, e->ui.x * e->scale - p->pixels_x, e->ui.y * e->scale - p->pixels_y, (float)p->width, (float)p->height, from, way);
    return list3d_hit(&e->room.list, from, way, &hit) ? hit.id : 0;
}

static void follow_mouse(Editor *e) {
    Play *p = &e->play;
    ui_push("game", 4);
    UiMouse m = ui_mouse(ui_id("picture"), p->shown);
    ui_pop();
    ui_note("game", p->shown);
    if (m.pressed && p->room && (p->paused || p->broken)) p->looked_at = thing_under(e), e->state_top = true;             // a game that runs has the mouse for itself
    if (m.pressed || m.right) p->captured = true, ui_unfocus();
    p->over = m.over;
    if (!m.over && !p->captured) return;                   // outside, the hand stays where it was
    float x = e->ui.x, y = e->ui.y;
    for (uint32_t i = e->ui.count; i-- > 0;)               // a click counts where it happened, as in platform.c
        if (e->events[i].kind == UI_BUTTON) x = e->events[i].x, y = e->events[i].y;
    plat_to_canvas(p->view, x * e->scale - p->pixels_x, y * e->scale - p->pixels_y, &p->cursor_x, &p->cursor_y);
}

// ---- the timeline ----
static void track(Editor *e, Rect r) {
    Play *p = &e->play;
    const uint32_t first = ed_first_tick(p), least = 10 * SIM_HZ, span = p->end - first > least ? p->end - first : least;
    const float per_tick = r.w / (float)span, y = r.y + 13;
    UiMouse m = ui_mouse(ui_id("track"), (Rect){r.x - 6, r.y, r.w + 12, r.h});
    if (m.over || m.held) ui_set_cursor(UI_CURSOR_HAND);
    float mouse = fminf(fmaxf(ui_mouse_x() - r.x, 0), (float)(p->end - first) * per_tick);
    uint32_t under = first + (uint32_t)(mouse / per_tick + 0.5f);
    if (m.held && under != p->goal) ed_go_to_tick(e, under);
    else if (m.pressed) ed_pause(e, true);

    ui_note("timeline", r);
    ui_fill((Rect){r.x, y, r.w, 6}, UI_FIELD, 3);
    ui_fill((Rect){r.x, y, (float)(p->end - first) * per_tick, 6}, UI_HOVER, 3);
    float at = (float)(p->tick - first) * per_tick;
    ui_fill((Rect){r.x, y, at, 6}, UI_ACCENT, 3);

    static const uint32_t STEPS[] = {1, 2, 5, 10, 20, 30, 60, 120, 300};
    uint32_t step = 0;
    while (step + 1 < sizeof STEPS / sizeof *STEPS && (float)(STEPS[step] * SIM_HZ) * per_tick < 64) step++;
    step = STEPS[step] * SIM_HZ;
    for (uint32_t t = (first + step - 1) / step * step; t <= first + span; t += step) {
        char text[16];
        float x = r.x + (float)(t - first) * per_tick;
        ed_text(text, sizeof text, "%u:%02u", t / SIM_HZ / 60, t / SIM_HZ % 60);
        ui_fill((Rect){x, y + 9, 1, 4}, UI_LINE, 0);
        if (x + 34 < r.x + r.w) ui_text_font((Rect){x + 4, y + 8, 44, 16}, FONT_TEXT, 12, text, UI_FAINT, UI_LEFT);
    }
    for (uint32_t i = 0; i < p->mark_count; i++) {
        if (p->marks[i].tick < first) continue;
        float x = r.x + (float)(p->marks[i].tick - first) * per_tick;
        ui_fill((Rect){x - 1, y - 5, 2, 16}, p->marks[i].error ? UI_RED : UI_BLUE, 1);
        ui_push_number(i);
        ui_tip(ui_id("mark"), (Rect){x - 4, r.y, 8, 24}, p->marks[i].error ? "The game stopped here" : "New code from here on");
        ui_pop();
    }
    bool stopped = p->broken;                              // the handle is red on the tick of a mistake
    for (uint32_t i = 0; i < p->mark_count; i++) stopped |= p->marks[i].error && p->marks[i].tick == p->tick;
    ui_fill((Rect){r.x + at - 7, y - 4, 14, 14}, stopped ? UI_RED : m.held || m.over ? UI_RGB(0xF4C871) : UI_ACCENT, 7);
    ui_fill((Rect){r.x + at - 3, y, 6, 6}, UI_ON, 3);
    if (m.over && !m.held) {                               // the time under the mouse
        char text[24];
        ed_time_text(under, text, sizeof text);
        Rect tip = {r.x + mouse - 24, r.y - 17, 48, 18};
        ui_fill(tip, UI_RAISED, 4);
        ui_text_font(tip, FONT_TEXT, 12, text, UI_TEXT, UI_CENTRE);
        ui_fill((Rect){r.x + mouse, y - 3, 1, 12}, UI_DIM, 0);
    }
}

static void time_panel(Editor *e, Rect r) {
    Play *p = &e->play;
    char now[24], end[24], text[64];
    ui_fill(r, UI_PANEL, ROUND);
    ui_push("time", 4);
    Rect top = ui_cut_top(&r, 40), row = {r.x + 8, r.y, r.w - 16, 28};
    track(e, (Rect){top.x + 16, top.y + 4, top.w - 32, 34});

    bool on = p->started, past = on && p->tick > ed_first_tick(p);
    if (ed_tool(ui_cut_left(&row, 28), ICON_REWIND, "To the start of what is kept", false, past)) ed_go_to_tick(e, 0);
    if (ed_tool(ui_cut_left(&row, 28), ICON_CHEVRON_LEFT, "One tick back (Left)", false, past)) ed_pause(e, true), ed_go_to_tick(e, p->tick - 1);
    if (ed_tool(ui_cut_left(&row, 28), ICON_CHEVRON_RIGHT, "One tick on (Right, F7)", false, on && !p->broken)) ed_step(e);
    ui_cut_left(&row, 8);
    ed_time_text(p->tick, now, sizeof now);
    ed_time_text(p->end, end, sizeof end);
    const bool narrow = row.w < 58 + 5 * 38 + 44;           // the smallest window: only the speed it has, and a click takes the next one
    const uint32_t shown = narrow ? 1 : SPEED_COUNT;
    const float speeds = (float)shown * 38 + 34;
    ui_text_font(ui_cut_left(&row, 58), FONT_CODE, 13, now, p->tick < p->end ? UI_ACCENT : UI_TEXT, UI_LEFT);
    if (p->tick < p->end && row.w >= 72 + speeds + 10) {
        ed_text(text, sizeof text, "of %s", end);
        ui_text_font(ui_cut_left(&row, 72), FONT_CODE, 12, text, UI_FAINT, UI_LEFT);
    }
    Rect speed = {row.x + row.w - speeds, row.y, speeds, row.h};
    if (ed_tool(ui_cut_right(&speed, 30), ICON_MAXIMIZE_2, "Only the picture (F11)", e->wide, true)) ed_do(e, DO_BIG_PICTURE);
    ui_cut_right(&speed, 4);
    ui_fill(speed, UI_FIELD, 6);
    for (uint32_t i = narrow ? p->speed : 0, n = 0; n < shown; i++, n++) {
        Rect one = ui_cut_left(&speed, 38);
        ui_tip(ui_id(SPEED_NAMES[i]), one, "How fast time goes (F9 slower, F10 faster)");
        if (ui_tab(ui_inset(one, 2), NULL, SPEED_NAMES[i], p->speed == i)) p->speed = narrow ? (i + 1) % SPEED_COUNT : i;
    }
    ui_cut_right(&row, speeds + 10);
    const char *hint = p->broken ? "" : p->goal != p->tick ? "Going there..." :
                       p->paused && p->tick < p->end ? "F5 plays on from here, and replaces what came after" : p->paused && p->room && !p->looked_at ? "Paused. Click a thing to see its values" : p->paused ? "Paused. Drag the line to go back in time" : "";
    if (ui_width(FONT_TEXT, 12, hint) > row.w) hint = p->tick < p->end ? "F5 plays on from here" : "Paused";
    if (ui_width(FONT_TEXT, 12, hint) > row.w) hint = "";
    ui_text_font(row, FONT_TEXT, 12, hint, UI_DIM, UI_LEFT);
    ui_pop();
}

static void time_keys(Editor *e) {
    Play *p = &e->play;
    if (!p->started || (!p->paused && !p->broken) || ui_wants_keys() || e->ask || e->palette) return;
    int64_t to = p->goal;
    for (uint32_t i = 0; i < e->ui.count; i++) {           // every one of them: a held key moves on
        const UiEvent *k = &e->events[i];
        if (k->used || k->kind != UI_KEY || (k->key != UK_LEFT && k->key != UK_RIGHT) || k->mods & ~UI_SHIFT) continue;
        int64_t by = k->mods & UI_SHIFT ? SIM_HZ : 1;
        to += k->key == UK_LEFT ? -by : by;
    }
    if (to == p->goal) return;
    if (to == (int64_t)p->tick + 1 && p->tick == p->end) ed_step(e);                                // past the end is a new tick
    else ed_go_to_tick(e, to < 0 ? 0 : (uint32_t)to);
}

void ed_game_screen(Editor *e, Rect r) {
    Play *p = &e->play;
    if (!p->on) {
        float y = ed_empty(ed_panel(r, NULL), ICON_GAMEPAD_2, "The game is not running", "Play starts it from the beginning. Every script is saved first, and changes of the code go into the running game.", 52);
        Rect button = {roundf(r.x + r.w * 0.5f - 60), roundf(y + 16), 120, 36};
        if (ui_button_icon(button, ICON_PLAY, "Play  F5", true)) ed_do(e, DO_PLAY);
        return;
    }
    Rect time = ui_cut_bottom(&r, 74);
    ui_cut_bottom(&r, GAP);
    if (!p->has_code || !p->started) {
        float y = ed_empty(ed_panel(r, NULL), ICON_CIRCLE_ALERT, "The game cannot start", p->error[0] ? p->error : "Look into Problems.", 48);
        Rect button = {roundf(r.x + r.w * 0.5f - 72), roundf(y + 16), 144, 32};
        if (ui_button_icon(button, ICON_CODE, "Go to the line", true)) ed_go_to_error(e, p->error);
        ui_fill(time, UI_PANEL, ROUND);
        return;
    }
    if (p->broken && p->error[0]) {
        Rect bar = ui_cut_top(&r, 36);
        ui_cut_top(&r, GAP);
        ui_fill(bar, UI_RGB(0x40262A), ROUND);
        ui_cut_left(&bar, 10), ui_cut_right(&bar, 5);
        ui_icon((Rect){bar.x, bar.y, 16, bar.h}, ICON_CIRCLE_ALERT, 15, UI_RED), ui_cut_left(&bar, 24);
        Rect button = ui_cut_right(&bar, 110);
        if (ui_button((Rect){button.x, button.y + 5, button.w, 26}, "Go to the line")) ed_go_to_error(e, p->error);
        ui_cut_right(&bar, 10);
        ui_text(bar, p->error, UI_TEXT, UI_LEFT);
    }
    time_keys(e);
    place_picture(e, r);
    follow_mouse(e);
    time_panel(e, time);
}

void ed_game_preview(Editor *e, Rect r) {
    Play *p = &e->play;
    char time[24], text[64];
    Rect line = {r.x + 10, r.y + r.h - 28, r.w - 14, 26};
    ui_fill((Rect){r.x, line.y - 10, r.w, 38}, UI_PANEL, ROUND);
    ui_push("preview", 7);
    if (p->has_code && p->started) {
        place_picture(e, (Rect){r.x, r.y, r.w, r.h - 30});
        UiMouse m = ui_mouse(ui_id("picture"), p->shown);
        if (m.over) ui_set_cursor(UI_CURSOR_HAND), ui_frame(p->shown, UI_ACCENT, ROUND, 2);
        if (m.clicked) ed_screen(e, SCREEN_GAME);
    } else {
        ui_fill((Rect){r.x, r.y, r.w, r.h - 24}, UI_PANEL, ROUND);
        ed_empty((Rect){r.x, r.y, r.w, r.h - 30}, ICON_CIRCLE_ALERT, "The game cannot start", "It will when the mistake is repaired.", 0);
    }
    ed_time_text(p->tick, time, sizeof time);
    const char *what = !p->started ? "Waiting" : p->broken ? "" : p->paused ? "Paused" : "Playing";
    uint32_t color = !p->started || p->broken ? UI_RED : p->paused ? UI_ACCENT : UI_GREEN;
    ed_text(text, sizeof text, "%s%s%s", what, *what ? "  " : "", time);
    ui_fill(ui_middle(ui_cut_left(&line, 10), 8, 8), color, 4);
    ui_cut_left(&line, 8);
    if (ed_tool(ui_cut_right(&line, 26), ICON_MAXIMIZE_2, "Show the game (F4)", false, true)) ed_screen(e, SCREEN_GAME);
    if (!p->broken && ed_tool(ui_cut_right(&line, 26), p->paused ? ICON_PLAY : ICON_PAUSE, "Pause or go on", false, p->started)) ed_pause(e, !p->paused);
    ui_text_font(line, FONT_TEXT, 12, text, UI_DIM, UI_LEFT);
    ui_pop();
}

// ---- the state as a tree ----
static bool has_letters(const char *text, const char *what) {
    for (; *text; text++) {
        const char *a = text, *b = what;
        while (*b && (*a >= 'A' && *a <= 'Z' ? *a + 32 : *a) == (*b >= 'A' && *b <= 'Z' ? *b + 32 : *b)) a++, b++;
        if (!*b) return true;
    }
    return false;
}

static void note_change(Editor *e, const StateRow *row) {  // so that what moves can be seen
    uint32_t at = row->path % STATE_ROWS, value = hash_name(row->value);
    for (uint32_t i = 0; i < 64; i++, at = (at + 1) % STATE_ROWS) {
        Seen *s = &e->seen[at];
        if (s->path == row->path) {
            if (s->value != value) s->value = value, s->changed = e->clock;
            return;
        }
        if (!s->path) {
            *s = (Seen){row->path, value, -10};
            return;
        }
    }
    memset(e->seen, 0, STATE_ROWS * sizeof *e->seen);      // crowded: start again
}
static float changed_ago(const Editor *e, const StateRow *row) {
    uint32_t at = row->path % STATE_ROWS;
    for (uint32_t i = 0; i < 64 && e->seen[at].path; i++, at = (at + 1) % STATE_ROWS)
        if (e->seen[at].path == row->path) return e->clock - e->seen[at].changed;
    return 10;
}

static void read_state(Editor *e) {
    uint32_t parents[256] = {0}, hashes[256] = {1};
    size_t bytes = session_describe(e->play.session, e->state_text, STATE_TEXT);
    uint32_t open = 0;
    e->row_count = 0;
    e->state_text[bytes < STATE_TEXT ? bytes : STATE_TEXT - 1] = 0;
    for (char *at = e->state_text, *end; (end = strchr(at, '\n')) != NULL && e->row_count < STATE_ROWS; at = end + 1) {
        *end = 0;
        char *name = strchr(at, '\t'), *value = name ? strchr(name + 1, '\t') : NULL;
        if (!value) continue;
        uint32_t depth = 0;
        for (const char *c = at; *c >= '0' && *c <= '9'; c++) depth = depth * 10 + (uint32_t)(*c - '0');
        if (depth == 0 || depth > 255) continue;           // the line "state" itself says nothing
        *value++ = 0;
        depth--;
        StateRow *row = &e->rows[e->row_count];
        *row = (StateRow){.name = name + 1, .value = value, .depth = (uint8_t)depth};
        uint32_t up = depth ? hashes[depth - 1] : 1;
        row->path = (uint32_t)hash_bytes(HASH_START ^ up, row->name, strlen(row->name)) | 1;
        hashes[depth] = row->path;
        parents[depth] = e->row_count++;
        if (depth) e->rows[parents[depth - 1]].children++;
        if (depth == 1 && row == &e->rows[parents[0] + 1] && ++open > 12) e->state_crowd = true;       // until it stops: nothing closes because one more came
        note_change(e, row);
    }
}

static bool flipped(const Editor *e, uint32_t path) {
    for (uint32_t i = 0; i < e->state_flipped_count; i++)
        if (e->state_flipped[i] == path) return true;
    return false;
}
static bool row_open(const Editor *e, const StateRow *row) { return (row->depth < 1 && row->children <= 40 && !e->state_crowd) != flipped(e, row->path); }
static void flip(Editor *e, uint32_t path) {
    for (uint32_t i = 0; i < e->state_flipped_count; i++) {
        if (e->state_flipped[i] != path) continue;
        e->state_flipped[i] = e->state_flipped[--e->state_flipped_count];
        return;
    }
    if (e->state_flipped_count < MAX_FOLDERS) e->state_flipped[e->state_flipped_count++] = path;
}

static uint32_t choose_rows(Editor *e) {                   // which of them are shown; returns how many
    uint32_t count = 0;
    if (!e->state_filter[0]) {
        uint32_t closed = 255;                             // below this depth nothing shows
        for (uint32_t i = 0; i < e->row_count; i++) {
            StateRow *row = &e->rows[i];
            if (row->depth <= closed) closed = 255;
            row->shown = closed == 255;
            if (row->shown && row->children && !row_open(e, row)) closed = row->depth;
            count += row->shown;
        }
        return count;
    }
    uint32_t wanted = 0;                                   // from below: what fits, and everything it is in
    for (uint32_t i = e->row_count; i-- > 0;) {
        StateRow *row = &e->rows[i];
        bool inside = wanted > row->depth;
        row->shown = has_letters(row->name, e->state_filter) || (row->value[0] && has_letters(row->value, e->state_filter)) || inside;
        if (row->shown) wanted = row->depth;
        count += row->shown;
    }
    return count;
}

enum { ROW = LINE };
static void state_line(Rect line, const StateRow *row, bool arrows, bool open) {
    Rect name = line;
    ui_cut_left(&name, 8 + (float)row->depth * 12);
    Rect arrow = ui_cut_left(&name, arrows ? 16 : 0);
    if (row->children) ui_icon(arrow, open ? ICON_CHEVRON_DOWN : ICON_CHEVRON_RIGHT, 12, UI_DIM);
    float from = fmaxf(line.w * 0.46f, name.x - line.x + ui_width(FONT_CODE, 12, row->name) + 12);
    from = fminf(from, line.w * 0.72f);
    ui_text_font((Rect){name.x, line.y, line.x + from - name.x - 6, ROW}, FONT_CODE, 12, row->name, UI_RGB(0xC4C3BE), UI_LEFT);
    Rect value = {line.x + from, line.y, line.w - from - 4, ROW};
    char many[32];
    const char *text = row->value;
    uint32_t color = text[0] == '"' ? UI_RGB(0x8CC98F) : text[0] == 't' || text[0] == 'f' ? UI_RGB(0xC99AE0) : UI_RGB(0x7FB4F0);
    if (!text[0]) ed_text(many, sizeof many, row->children == 1 ? "1 entry" : "%u entries", row->children), text = many, color = UI_FAINT;
    if (color == UI_RGB(0x7FB4F0) && strlen(text) > 10 && strchr(text, '.')) ed_text(many, sizeof many, "%.7g", strtod(text, NULL)), text = many;        // 1.2000000000000002
    ui_text_font(value, FONT_CODE, 12, text, color, UI_LEFT);
}

// The thing that was clicked in the picture: its own values, and what the table of things knows and is not as usual. Before all others.
enum { MOST_OF_ONE = 96 };
static double thousandths(double x) { return round(x * 1000) / 1000 + 0.0; }     // nobody reads nine digits
static uint32_t rows_of_one(Editor *e, StateRow out[MOST_OF_ONE], char texts[MOST_OF_ONE][72]) {
    const World *w = session_world(e->play.session);
    const uint32_t id = e->play.looked_at, index = world_index(w, id);
    uint32_t count = 0;
    char end[16];
    ed_text(end, sizeof end, " %u", id);
    for (uint32_t i = 0; i < e->row_count; i++) {          // "hero 1" in the state, with all below it
        if (e->rows[i].depth || !ed_ends_with(e->rows[i].name, end)) continue;
        for (uint32_t k = i + 1; k < e->row_count && e->rows[k].depth && count < MOST_OF_ONE / 2; k++) out[count] = e->rows[k], out[count++].depth = (uint8_t)(e->rows[k].depth - 1);
        break;
    }
    for (uint32_t p = 0; p < THING_TABLE.count && index != NO_THING && count < MOST_OF_ONE; p++) {
        const Prop *prop = &THING_TABLE.props[p];
        const PropValue v = world_get(w, id, p);
        const bool place = strcmp(prop->name, "at") == 0 || strcmp(prop->name, "turn") == 0;
        const bool words = prop->kind == PROP_TEXT || prop->kind == PROP_ASSET || prop->kind == PROP_CHOICE;
        const bool usual = fabs(v.n[0] - prop->def[0]) < 1e-6 && fabs(v.n[1] - prop->def[1]) < 1e-6 && fabs(v.n[2] - prop->def[2]) < 1e-6;               // 0.15 is not the same in a float
        if (strcmp(prop->name, "id") == 0 || (words && !v.bytes) || (!place && usual && (!words || prop->kind == PROP_CHOICE))) continue;
        if (words) ed_text(texts[count], sizeof texts[count], "\"%.*s\"", (int)v.bytes, v.text);                        // as a script sees it
        else if (prop->kind == PROP_YES_NO) ed_copy(texts[count], sizeof texts[count], v.n[0] != 0 ? "true" : "false");
        else if (prop->kind == PROP_THREE) ed_text(texts[count], sizeof texts[count], "%g  %g  %g", thousandths(v.n[0]), thousandths(v.n[1]), thousandths(v.n[2]));
        else if (prop->kind == PROP_NUMBER) ed_text(texts[count], sizeof texts[count], "%g", thousandths(v.n[0]));
        else prop_to_text(prop, &v, texts[count], sizeof texts[count]);
        out[count] = (StateRow){.name = prop->name, .value = texts[count]};
        count++;
    }
    return count;
}

static void one_thing(Editor *e, Rect *rows, const StateRow *one, uint32_t count) {
    const World *w = session_world(e->play.session);
    const uint32_t index = world_index(w, e->play.looked_at);
    char name[ASSET_NAME + 16] = "It is gone", id[24];
    const char *icon = ICON_SQUARE_DASHED;
    uint32_t color = UI_DIM;
    if (index != NO_THING) ed_thing_name(w, index, name, sizeof name), ed_thing_look(w, index, &icon, &color);
    Rect box = ui_cut_top(rows, (float)(count + 1) * ROW + 10);
    ui_cut_bottom(&box, 6);
    box.x += 4, box.w -= 8;
    ui_fill(box, UI_RAISED, 4);
    ui_note("looked at", box);
    Rect head = ui_cut_top(&box, ROW + 2);
    ui_cut_left(&head, 6);
    ui_icon(ui_cut_left(&head, 18), icon, 14, color);
    if (ui_icon_button(ui_cut_right(&head, 26), ICON_X, "Only the state again", false)) e->play.looked_at = 0;
    ed_text(id, sizeof id, "id %u", e->play.looked_at);
    ui_text_font(ui_cut_right(&head, 48), FONT_TEXT, 12, index != NO_THING ? id : "", UI_FAINT, UI_RIGHT);
    ui_cut_left(&head, 4);
    ui_text_font(head, FONT_BOLD, 13, name, UI_TEXT, UI_LEFT);
    for (uint32_t i = 0; i < count; i++) {
        const Rect line = ui_cut_top(&box, ROW);
        state_line(line, &one[i], false, true);
        ui_push_number(i);
        if (one[i].value[0]) ui_tip(ui_id("of one"), line, one[i].value);
        ui_pop();
    }
}

void ed_state_dock(Editor *e, Rect r) {
    Play *p = &e->play;
    Rect inside = ed_panel(r, "STATE");
    if (!p->started) {
        ui_paragraph((Rect){inside.x + EDGE, inside.y + 4, inside.w - 24, 80}, "Everything your game remembers shows here while it runs.", UI_FAINT);
        return;
    }
    ui_push("state", 5);
    e->state_in -= e->seconds;
    if ((p->tick != e->state_tick && e->state_in <= 0) || !e->row_count) {
        read_state(e);
        e->state_tick = p->tick;
        e->state_in = 0.1f;                                // nobody reads faster
    }
    Rect filter = ui_cut_top(&inside, 34);
    ui_field((Rect){filter.x + 8, filter.y, filter.w - 16, 28}, "filter", e->state_filter, sizeof e->state_filter, "Show only names or values with...");
    uint32_t count = choose_rows(e);
    StateRow one[MOST_OF_ONE];
    char texts[MOST_OF_ONE][72];
    const uint32_t of_one = p->looked_at ? rows_of_one(e, one, texts) : 0;
    const float above = p->looked_at ? (float)(of_one + 1) * ROW + 10 : 0;
    if (!count) ui_text((Rect){inside.x + EDGE, inside.y + above, inside.w - 20, ROW}, e->row_count ? "Nothing has these letters" : "The state is empty", UI_FAINT, UI_LEFT);
    if (e->state_top) ui_scroll_to("rows", 0, ROW), e->state_top = false;
    Rect rows = ui_scroll(inside, "rows", above + (float)(count * ROW)), seen = ui_visible();
    if (p->looked_at) one_thing(e, &rows, one, of_one);
    float y = rows.y;
    bool arrows = false;                                   // room for them only when there is one
    for (uint32_t i = 0; i < e->row_count; i++) arrows |= e->rows[i].children > 0;
    for (uint32_t i = 0; i < e->row_count; i++) {
        const StateRow *row = &e->rows[i];
        if (!row->shown) continue;
        Rect line = {rows.x + 4, y, rows.w - 8, ROW};
        y += ROW;
        if (line.y + ROW < seen.y) continue;
        if (line.y > seen.y + seen.h) break;
        ui_push_number(row->path);
        UiMouse m = ui_mouse(ui_id("row"), line);
        ui_pop();
        float ago = changed_ago(e, row);
        if (ago < 0.5f) ui_fill(line, ui_fade(UI_ACCENT, 0.22f * (1 - ago * 2)), 4);
        else if (m.over) ui_fill(line, ui_fade(UI_HOVER, 0.5f), 4);
        if (m.clicked && row->children) flip(e, row->path);
        state_line(line, row, arrows, e->state_filter[0] || row_open(e, row));
        if (m.over && row->value[0]) ui_tip(row->path, line, row->value);
    }
    ui_scroll_end();
    ui_pop();
}
