// The Scene screen: a scene as a room, its undo, and the tree of its things. The text in the tab is the truth. The World is made
// from it, changed by hand, written back as text in one step, and made again. So the room on the screen is always what the file
// says, and undoing everything gives the first byte back. The picture and the mouse are in ed_view.c.
#include "editor/ed.h"
#include <math.h>
#include <stdarg.h>
#include <stdio.h>
#include <string.h>

bool ed_is_scene(const char *path) { return ed_ends_with(path, ".scene"); }
bool ed_as_room(const Tab *t) { return t->scene && !t->as_text; }
uint32_t ed_text_cap(const char *path) { return ed_is_scene(path) ? SCENE_CAP : TAB_CAP; }

// ---- memory ----
// A room is 2 MB, and most projects of today are papers on a desk: so nothing is taken before the first scene is opened.
static int32_t no_paper(void *ctx, const char *doc, int32_t x, int32_t y, int32_t angle) { return (void)ctx, (void)doc, (void)x, (void)y, (void)angle, 0; }
static bool no_slide(void *ctx, int32_t id, int32_t x, int32_t y, int32_t ticks) { return (void)ctx, (void)id, (void)x, (void)y, (void)ticks, false; }
static bool no_removal(void *ctx, int32_t id) { return (void)ctx, (void)id, false; }
static bool no_text(void *ctx, int32_t id, const char *field, const char *text) { return (void)ctx, (void)id, (void)field, (void)text, false; }
static void no_name(void *ctx, const char *name) { (void)ctx, (void)name; }
static void no_words(void *ctx, const char *text, int32_t x, int32_t y, int32_t size, uint32_t rgba) { (void)ctx, (void)text, (void)x, (void)y, (void)size, (void)rgba; }
static void no_rect(void *ctx, int32_t x, int32_t y, int32_t w, int32_t h, uint32_t rgba) { (void)ctx, (void)x, (void)y, (void)w, (void)h, (void)rgba; }
static const char *not_here(void *ctx) { return (void)ctx, "no game is running"; }

bool ed_scene_ready(Editor *e) {
    SceneView *s = &e->scene;
    if (s->block) return true;
    const size_t bytes = 4 * sizeof(World) + world_work_bytes() + SCENE_CAP + KIND_TEXT + SCRIPT_MEMORY + 1024;
    s->block = plat_allocate(bytes);
    if (!s->block) return false;
    Arena a = arena_make(s->block, bytes);
    s->world = arena_push(&a, sizeof(World), 64);
    s->spare = arena_push(&a, sizeof(World), 64);
    ScriptRoom room = {.world = s->spare, .kinds = {arena_push(&a, sizeof(World), 64), arena_push(&a, sizeof(World), 64)}};
    s->work = room.work = world_work_init(arena_push(&a, world_work_bytes(), 64), world_work_bytes());
    s->text = arena_push(&a, SCENE_CAP, 16);
    s->kind_text = arena_push(&a, KIND_TEXT, 16);
    world_init(s->world);
    world_init(s->spare);
    // The scripts are only read: what kinds give to their things stands in tables, and no function of the game is called.
    static const ScriptHost NOBODY = {.add_paper = no_paper, .slide_paper = no_slide, .remove_paper = no_removal, .set_text = no_text, .play = no_name,
                                      .log = no_name, .draw_text = no_words, .draw_rect = no_rect, .why = not_here};
    s->script = script_create(arena_push(&a, SCRIPT_MEMORY, 64), SCRIPT_MEMORY, 1, &NOBODY);
    if (s->script) script_use_room(s->script, &room);
    if (s->fly_speed == 0) s->fly_speed = 1, s->brush_size = 1, s->aids = true;
    ed_scene_scripts(e);
    return true;
}

void ed_scene_close(Editor *e) {
    SceneView *s = &e->scene;
    if (s->script) script_destroy(s->script);
    if (s->block) plat_free(s->block);
    *s = (SceneView){0};
}

bool ed_scene_tab(Editor *e, Tab *t) {
    if (t->scene) return true;
    // As for every other file, and a longer journal: a change of things that stand far apart in the file is a large piece of it.
    const size_t bytes = sizeof(SceneTab) + (size_t)SCENE_CAP * 11 + SCENE_JOURNAL + (1 << 20);
    void *block = ed_scene_ready(e) ? plat_allocate(bytes) : NULL;
    if (!block) return false;
    Arena a = arena_make(block, bytes);
    TextDoc doc;
    SceneTab *scene = PUSH_ARRAY(&a, SceneTab, 1);
    char *journal = arena_push(&a, SCENE_JOURNAL, 16);
    if (!scene || !journal || !doc_init(&doc, &a, SCENE_CAP) || !doc_set(&doc, t->doc.text, t->doc.length)) {
        plat_free(block);
        return false;
    }
    doc.journal = journal, doc.journal_cap = SCENE_JOURNAL;
    doc.never_saved = doc_changed(&t->doc);                // a file that became a scene by its name may have been changed before
    scene->glide = 1;
    t->small = t->doc;
    t->doc = doc;
    t->scene = scene;
    t->block = block;
    return true;
}

void ed_scene_forget(Editor *e, Tab *t) {
    if (!t->block) return;
    if (strcmp(e->scene.path, t->path) == 0) e->scene.path[0] = 0;
    plat_free(t->block);
    t->doc = t->small;
    t->scene = NULL;
    t->block = NULL;
}

// ---- what kinds give ----
static int32_t kind_number(const Script *script, const char *kind) {
    const char *name;
    for (uint32_t n = 0; kind[0] && (name = script_kind_name(script, n)) != NULL; n++)
        if (strcmp(name, kind) == 0) return (int32_t)n;
    return -1;
}

// Numbers, switches and texts that are no property: hp, speed. Tables and functions are the script's own business.
static bool can_be_own(const char *name, const char *value) {              // a scene file could say it too
    const size_t bytes = strlen(name);
    return bytes && bytes < OWN_NAME && strspn(name, "abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789_") == bytes && value[0] && strlen(value) < OWN_VALUE;
}
static void read_kind_fields(SceneView *s) {
    bool cut;
    int32_t kind = -1;
    s->kind_field_count = 0;
    script_look(s->script, s->kind_text, KIND_TEXT, &cut);
    for (char *at = s->kind_text, *end; (end = strchr(at, '\n')) != NULL; at = end + 1) {      // "2<tab>hp<tab>30"
        *end = 0;
        char *name = strchr(at, '\t'), *value = name ? strchr(name + 1, '\t') : NULL;
        if (!value) continue;
        *name++ = *value++ = 0;
        if (at[0] == '1') kind = kind_number(s->script, name);
        if (at[0] != '2' || kind < 0 || s->kind_field_count == MOST_KIND_FIELDS) continue;
        if (value[0] == '"') value++, end[-1] = 0;         // a text, and in a scene it has no marks around it
        if (!can_be_own(name, value)) continue;            // a table has no value here
        s->kind_fields[s->kind_field_count].name = name, s->kind_fields[s->kind_field_count].value = value;
        s->kind_fields[s->kind_field_count++].kind = kind;
    }
}
const char *ed_kind_field(const Editor *e, const char *kind, uint32_t nth, const char **value) {
    const SceneView *s = &e->scene;
    const int32_t number = s->script ? kind_number(s->script, kind) : -1;
    for (uint32_t i = 0; number >= 0 && i < s->kind_field_count; i++) {
        if (s->kind_fields[i].kind != number || nth-- > 0) continue;
        *value = s->kind_fields[i].value;
        return s->kind_fields[i].name;
    }
    return NULL;
}

void ed_scene_scripts(Editor *e) {
    SceneView *s = &e->scene;
    static DocSet docs;                                    // of the desk; nobody asks for them here
    ScriptFile files[SCRIPT_MAX_FILES];
    uint64_t hash;
    const char *why;
    if (!s->script) return;
    const uint32_t count = ed_scripts(e, files, &hash, &why);
    s->script_error[0] = 0;
    if (count && !script_load(s->script, files, count, &docs)) why = script_error(s->script), ed_copy(s->script_error, sizeof s->script_error, why);
    read_kind_fields(s);
    s->path[0] = 0;                                        // make the room again
    ed_small_forget(e);
}

void ed_give_kinds(const Editor *e, World *w) {            // as the game does it when it enters a room
    const SceneView *s = &e->scene;
    const World *gives = s->script ? script_kinds(s->script) : NULL;
    if (!gives) return;
    char last[THING_NAME] = "";
    int32_t kind = -1;
    for (uint32_t i = 0; i < w->count; i++) {
        const uint32_t id = w->things[i].id;
        if (strcmp(w->things[i].kind, last) != 0) {        // a crowd comes one after the other
            ed_copy(last, sizeof last, w->things[i].kind);
            kind = kind_number(s->script, last);
        }
        if (kind < 0 || !w->things[i].kind[0]) continue;
        for (uint32_t p = 0; p < THING_TABLE.count; p++) {
            if (!world_given(gives, (uint32_t)kind + 1, p) || world_given(w, id, p) || strcmp(THING_TABLE.props[p].name, "kind") == 0) continue;
            const PropValue value = world_get(gives, (uint32_t)kind + 1, p);
            world_set_from_kind(w, id, p, &value, NULL);
        }
    }
}

bool ed_scene_first(Editor *e, char path[PATH_IN]) {
    if (!ed_scene_ready(e)) return false;
    const char *name = e->scene.script ? script_first_scene(e->scene.script) : "";
    char full[ED_PATH];
    if (name[0] && ed_join(path, PATH_IN, "scenes/", name, ".scene")) {
        ed_full_path(e, path, full);
        if (plat_file_size(full) >= 0) return true;
    }
    ed_full_path(e, "scenes", full);
    if (plat_list_files(full, ".scene", e->listing, LISTING) <= 0) return false;
    *strchr(e->listing, '\n') = 0;
    return ed_join(path, PATH_IN, "scenes/", e->listing, "");
}

// ---- the room of the text ----
static bool still_there(const World *w, uint32_t id) { return world_index(w, id) != NO_THING; }

static void drop_gone(SceneTab *t, const World *w) {
    uint32_t kept = 0;
    for (uint32_t i = 0; i < t->chosen_count; i++)
        if (still_there(w, t->chosen[i])) t->chosen[kept++] = t->chosen[i];
    t->chosen_count = kept;
}

World *ed_scene_world(Editor *e) {
    SceneView *s = &e->scene;
    Tab *t = ed_tab(e);
    if (!t || !t->scene || !s->block) return NULL;
    if (strcmp(s->path, t->path) != 0 || s->version != t->doc.version) {
        if (strcmp(s->path, t->path) != 0) s->clip_time = 0;
        ed_copy(s->path, sizeof s->path, t->path);
        s->version = t->doc.version;
        s->hand = HAND_FREE;                               // whatever the mouse was holding is another thing now
        s->move.grab = GRAB_NONE;
        s->move.turned = 0;
        s->editing = false;
        s->broken = !scene_read(s->world, s->work, t->doc.text, t->doc.length, &s->error);
        if (!s->broken) ed_give_kinds(e, s->world), drop_gone(t->scene, s->world);
    }
    return s->broken ? NULL : s->world;
}
SceneTab *ed_scene(Editor *e) {
    Tab *t = ed_tab(e);
    return t ? t->scene : NULL;
}

void ed_scene_check(Editor *e, const char *path, const char *text, size_t bytes) {
    SceneView *s = &e->scene;
    SceneError error;
    if (!s->block || scene_read(s->spare, s->work, text, bytes, &error)) return;
    Problem p = {.from = FROM_CHECK, .line = error.line};
    ed_copy(p.path, sizeof p.path, path);
    ed_copy(p.text, sizeof p.text, error.message);
    ed_add_problem(e, &p);
}

// ---- who is chosen ----
bool ed_chosen(const SceneTab *s, uint32_t id) {
    for (uint32_t i = 0; i < s->chosen_count; i++)
        if (s->chosen[i] == id) return true;
    return false;
}
void ed_choose(Editor *e, uint32_t id, bool add) {
    SceneTab *t = ed_scene(e);
    if (!t) return;
    if (!add) t->chosen_count = 0;
    if (!id) return;
    for (uint32_t i = 0; i < t->chosen_count; i++)
        if (t->chosen[i] == id) {
            memmove(&t->chosen[i], &t->chosen[i + 1], (t->chosen_count - i - 1) * sizeof *t->chosen);
            t->chosen_count--;
            return;
        }
    if (t->chosen_count < MAX_THINGS) t->chosen[t->chosen_count++] = id;
    e->scene.show_row = id;
}

// ---- changing the room: begin, change the world through world.h, done ----
void ed_scene_begin(Editor *e) {
    const SceneTab *t = ed_scene(e);
    ed_scene_world(e);
    e->scene.said = e->status_count;
    e->scene.was_count = t->chosen_count;
    memcpy(e->scene.was, t->chosen, t->chosen_count * sizeof *t->chosen);
}

void ed_scene_cancel(Editor *e) {
    SceneTab *t = ed_scene(e);
    t->chosen_count = e->scene.was_count;
    memcpy(t->chosen, e->scene.was, t->chosen_count * sizeof *t->chosen);
    e->scene.path[0] = 0;
    ed_scene_world(e);
}

// ---- steps of undo, of a scene and of a document ----
void ed_steps_add(Steps *s, uint32_t group, const char *what, const uint32_t *before, uint32_t before_count, const uint32_t *after, uint32_t after_count) {
    Change *c = &s->changes[s->change_count++ % MAX_CHANGES];
    *c = (Change){.group = group, .at = s->id_count, .before = before_count, .after = after_count};
    ed_copy(c->what, sizeof c->what, what);
    for (uint32_t i = 0; i < before_count; i++) s->ids[s->id_count++ % CHANGE_IDS] = before[i];
    for (uint32_t i = 0; i < after_count; i++) s->ids[s->id_count++ % CHANGE_IDS] = after[i];
}
const Change *ed_steps_of(const Steps *s, uint32_t group) {
    for (uint32_t i = s->change_count; i > 0 && i + MAX_CHANGES > s->change_count; i--)
        if (s->changes[(i - 1) % MAX_CHANGES].group == group) return &s->changes[(i - 1) % MAX_CHANGES];
    return NULL;
}

// scene_change has read the new text into `spare`. That is the room now: what is on the screen is what the file says, to the last digit.
static void new_room(Editor *e, const Tab *t) {
    SceneView *s = &e->scene;
    *s->world = *s->spare;
    ed_give_kinds(e, s->world);
    s->version = t->doc.version;
    s->hand = HAND_FREE;
    s->move.grab = GRAB_NONE;
    s->move.turned = 0;
    s->editing = false;
}

bool ed_scene_done(Editor *e, const char *format, ...) {
    SceneView *s = &e->scene;
    Tab *t = ed_tab(e);
    char what[CHANGE_NAME];
    va_list list;
    va_start(list, format);
    vsnprintf(what, sizeof what, format, list);
    va_end(list);
    for (size_t n = strlen(what); n && (what[n - 1] & 0x80); n--)                 // a name that was cut in the middle of a letter
        if ((what[n - 1] & 0xC0) == 0xC0) what[n - 1] = 0;
    SceneError error;
    char text[WORLD_WHY + 40];
    const uint32_t whole = scene_whole_files(s->work);
    const size_t n = scene_change(t->doc.text, t->doc.length, s->world, s->spare, s->work, s->text, SCENE_CAP, &error);
    if (n && scene_whole_files(s->work) != whole) ed_say(e, SAY_NOTE, "%s was written anew from its first line to its last, for this change could not be put into the lines it is about", t->path);
    if (n && n == t->doc.length && memcmp(s->text, t->doc.text, n) == 0) {                       // it came back to where it was: no step
        new_room(e, t);                                    // but the room is not the same one: a value that was reset has lost what its kind says
        return true;
    }
    if (!n || !ed_replace_text(&t->doc, s->text, (uint32_t)n)) {
        ed_scene_cancel(e);
        ed_text(text, sizeof text, "Not changed: %s", error.message[0] ? error.message : "the file of this scene would be larger than 1 MiB");
        ed_status(e, SAY_BAD, text);
        return false;
    }
    drop_gone(t->scene, s->world);
    ed_steps_add(&t->scene->steps, t->doc.steps[t->doc.step_now - 1].group, what, s->was, s->was_count, t->scene->chosen, t->scene->chosen_count);
    new_room(e, t);
    if (e->scene.said == e->status_count) {
        what[0] = (char)(what[0] - 32);                    // "added wall 2" is how undo calls it
        ed_status(e, SAY_NOTE, what);
        ed_copy(e->status_tab, sizeof e->status_tab, t->path);
    }
    e->awake = 3;
    return true;
}

static Steps *steps_of(const Tab *t) { return !t ? NULL : t->scene ? &t->scene->steps : t->paper ? &t->paper->steps : NULL; }
const char *ed_next_undo(Editor *e, bool redo) {           // what it would take back, or NULL
    const Tab *t = ed_tab(e);
    const Steps *steps = steps_of(t);
    if (!steps || (redo ? t->doc.step_now == t->doc.step_count : t->doc.step_now == 0)) return NULL;
    const Change *c = ed_steps_of(steps, t->doc.steps[redo ? t->doc.step_now : t->doc.step_now - 1].group);
    return c ? c->what : "a change of the text";
}

void ed_undo(Editor *e, bool redo) {
    Tab *t = ed_tab(e);
    const Steps *s = steps_of(t);
    if (!s) return;
    ed_paper_settle(e);
    TextDoc *d = &t->doc;
    if (redo ? d->step_now == d->step_count : d->step_now == 0) {
        ed_status(e, SAY_NOTE, redo ? "There is nothing to do again" : "There is nothing to undo");
        return;
    }
    const uint32_t group = d->steps[redo ? d->step_now : d->step_now - 1].group;
    if (redo) doc_redo(d);
    else doc_undo(d);
    const Change *c = ed_steps_of(s, group);
    if (c && s->id_count - c->at <= CHANGE_IDS) {          // who was chosen comes back with it
        uint32_t from = redo ? c->at + c->before : c->at, count = redo ? c->after : c->before;
        if (t->paper && count) t->paper->page = s->ids[from++ % CHANGE_IDS], count--;
        uint32_t *chosen = t->scene ? t->scene->chosen : t->paper->chosen;
        for (uint32_t i = 0; i < count; i++) chosen[i] = s->ids[(from + i) % CHANGE_IDS];
        if (t->scene) t->scene->chosen_count = count;
        else t->paper->chosen_count = count;
        if (count && t->scene) e->scene.show_row = chosen[count - 1];
        if (count && t->paper) e->paper.show_row = chosen[count - 1];
    }
    if (t->scene) ed_scene_world(e);
    else ed_paper(e);
    char text[CHANGE_NAME + 16];
    ed_text(text, sizeof text, redo ? "Again: %s" : "Undone: %s", c ? c->what : "a change of the text");
    ed_status(e, SAY_NOTE, text);
    if (ed_tab(e)) ed_copy(e->status_tab, sizeof e->status_tab, ed_tab(e)->path);                // another tab clears it
    e->awake = 3;
}

// ---- how a thing is called and what it looks like ----
void ed_thing_name(const World *w, uint32_t index, char *out, size_t cap) {
    const Thing *t = &w->things[index];
    const char *what = t->kind[0] ? t->kind : t->model[0] ? t->model : t->sprite[0] ? t->sprite : t->lamp_range > 0 ? "lamp" : t->mark != SIGN_NONE ? "mark" : t->shape != SHAPE_NONE && (t->solid || t->sensor) ? "zone" : "empty";
    if (t->name[0]) ed_copy(out, cap, t->name);
    else ed_text(out, cap, "%s %u", ed_file_name(what), t->id);
}

void ed_thing_look(const World *w, uint32_t index, const char **icon, uint32_t *color) {
    const Thing *t = &w->things[index];
    const uint32_t flags = w->bodies[index].flags;
    if (t->lamp_range > 0) *icon = ICON_LIGHTBULB, *color = UI_ACCENT;                          // also one of a kind, such as a torch
    else if (t->kind[0]) *icon = ICON_USER, *color = UI_BLUE;
    else if (t->sprite[0]) *icon = ICON_IMAGE, *color = UI_GREEN;
    else if (strcmp(t->model, "plane") == 0) *icon = ICON_GRID_3X3, *color = flags & BODY_WALL ? UI_DIM : UI_FAINT;
    else if (t->model[0] && strncmp(t->name, "wall", 4) == 0) *icon = ICON_FRAME, *color = UI_DIM;
    else if (t->model[0]) *icon = ICON_BOX, *color = flags & BODY_WALL ? UI_DIM : UI_FAINT;
    else if (t->mark != SIGN_NONE) *icon = ICON_CIRCLE, *color = UI_DIM;
    else *icon = ICON_SQUARE_DASHED, *color = flags & BODY_SHAPE && t->sensor ? UI_GREEN : UI_FAINT;
}

// ---- the tree ----
static char lower(char c) { return c >= 'A' && c <= 'Z' ? (char)(c + 32) : c; }
bool ed_has_letters(const char *text, const char *part) {
    for (; *text; text++) {
        size_t n = 0;
        while (part[n] && lower(text[n]) == lower(part[n])) n++;
        if (!part[n]) return true;
    }
    return false;
}

typedef struct { uint16_t index; uint8_t depth; int8_t open; } TreeRow;                          // open: as for ui_row
typedef struct { TreeRow rows[MAX_THINGS]; uint32_t count; bool deep; } Tree;

static bool is_closed(const SceneTab *t, uint32_t id) {
    for (uint32_t i = 0; i < t->closed_count; i++)
        if (t->closed[i] == id) return true;
    return false;
}
static void toggle_closed(SceneTab *t, uint32_t id) {
    for (uint32_t i = 0; i < t->closed_count; i++)
        if (t->closed[i] == id) {
            t->closed[i] = t->closed[--t->closed_count];
            return;
        }
    if (t->closed_count < MAX_THINGS) t->closed[t->closed_count++] = id;
}

static void plant(Tree *out, const World *w, const SceneTab *t, const char *filter) {            // by parents, and by id where nobody is the parent
    static uint16_t first[MAX_THINGS + 1], next[MAX_THINGS];             // place 0 holds the topmost ones, place i + 1 the children of i; the same + 1, 0 = none
    out->count = 0;
    out->deep = false;
    if (filter[0]) {
        for (uint32_t i = 0; i < w->count; i++) {
            char name[ASSET_NAME + 16];
            ed_thing_name(w, i, name, sizeof name);
            const Thing *one = &w->things[i];
            if (ed_has_letters(name, filter) || ed_has_letters(one->kind, filter) || ed_has_letters(one->model, filter) || ed_has_letters(one->sprite, filter)) out->rows[out->count++] = (TreeRow){(uint16_t)i, 0, -2};
        }
        return;
    }
    memset(first, 0, sizeof first);
    for (uint32_t i = w->count; i-- > 0;) {
        const uint32_t parent = w->things[i].parent ? world_index(w, w->things[i].parent) : NO_THING, place = parent == NO_THING ? 0 : parent + 1;
        next[i] = first[place];
        first[place] = (uint16_t)(i + 1);
        out->deep |= place > 0;
    }
    uint16_t way[MAX_DEPTH + 2];
    int depth = 0;
    way[0] = first[0];
    while (depth >= 0) {
        if (!way[depth]) {
            depth--;
            continue;
        }
        const uint32_t i = way[depth] - 1u;
        const bool inside = first[i + 1] != 0, open = inside && !is_closed(t, w->things[i].id);
        way[depth] = next[i];
        out->rows[out->count++] = (TreeRow){(uint16_t)i, (uint8_t)depth, (int8_t)(inside ? open : out->deep ? -1 : -2)};
        if (open && depth < MAX_DEPTH) way[++depth] = first[i + 1];
    }
}

static void choose_until(Editor *e, const Tree *tree, const World *w, uint32_t row) {            // with Shift: everything from the last one to here
    const SceneTab *t = ed_scene(e);
    uint32_t from = row;
    for (uint32_t i = 0; t->chosen_count && i < tree->count; i++)
        if (w->things[tree->rows[i].index].id == t->chosen[t->chosen_count - 1]) from = i;
    for (uint32_t i = from; i != row; i += row > from ? 1u : UINT32_MAX)
        if (!ed_chosen(t, w->things[tree->rows[i].index].id)) ed_choose(e, w->things[tree->rows[i].index].id, true);
    if (!ed_chosen(t, w->things[tree->rows[row].index].id)) ed_choose(e, w->things[tree->rows[row].index].id, true);
}

void ed_things_dock(Editor *e, Rect r) {
    static Tree tree;
    SceneView *s = &e->scene;
    char title[40] = "THINGS";
    const World *w = ed_scene_world(e);
    SceneTab *t = ed_scene(e);
    if (w && w->count) ed_text(title, sizeof title, "THINGS  %u", w->count);
    Rect inside = ed_panel(r, title), tools = {r.x + r.w - 32, r.y + 3, 26, 26};
    if (w && ui_icon_button(tools, ICON_PLUS, "Add a thing (Shift+A)", false)) ed_want_add(e);
    if (!w) {
        s->focus_filter = false;
        return;
    }
    ui_push("things", 6);
    Rect filter = ui_cut_top(&inside, 32);
    if (s->focus_filter) ui_focus("filter");
    s->focus_filter = false;
    ui_field((Rect){filter.x + 8, filter.y, filter.w - 16, 26}, "filter", s->filter, sizeof s->filter, "Find a thing");
    if (ui_has_focus("filter") && ui_key(UK_ESCAPE, 0)) s->filter[0] = 0, ui_unfocus();

    plant(&tree, w, t, s->filter);
    const float row_h = LINE;
    if (s->show_row) {
        for (uint32_t i = 0; i < tree.count; i++)
            if (w->things[tree.rows[i].index].id == s->show_row) ui_scroll_to("rows", (float)i * row_h, row_h);
        s->show_row = 0;
    }
    if (!tree.count) ui_paragraph(ui_inset(inside, 12), w->count ? "No thing has these letters." : "Things you add are listed here.", UI_FAINT);
    const Thing *moving = s->dragged ? world_thing(w, s->dragged) : NULL;
    bool over_room = false;
    uint32_t hide = 0, renamed = 0, hang_on = NO_THING;                 // on whom somebody was dropped; 0 = on nobody
    if (moving && moving->parent) {                        // the way back out of a family
        const Rect strip = ui_inset(ui_cut_bottom(&inside, 34), 4);
        if (ui_drop(strip, DRAG_THING, &over_room)) hang_on = 0;
        ui_fill(strip, over_room ? UI_CHOSEN : UI_RAISED, 4);
        ui_frame(strip, over_room ? UI_ACCENT : UI_LINE, 4, 1);
        ui_note("On its own in the room", strip);
        ui_text(strip, "On its own in the room", over_room ? UI_TEXT : UI_DIM, UI_CENTRE);
    }
    Rect rows = ui_scroll(inside, "rows", (float)tree.count * row_h), seen = ui_visible();
    for (uint32_t i = 0; i < tree.count; i++) {
        const TreeRow *row = &tree.rows[i];
        const Rect line = {rows.x + 4, rows.y + (float)i * row_h, rows.w - 8, row_h};
        if (line.y + row_h < seen.y || line.y > seen.y + seen.h) continue;
        const Thing *one = &w->things[row->index];
        const bool chosen = ed_chosen(t, one->id), away = (w->bodies[row->index].flags & BODY_HIDDEN) != 0;
        const char *icon;
        uint32_t color;
        char name[ASSET_NAME + 16];
        ed_thing_look(w, row->index, &icon, &color);
        ed_thing_name(w, row->index, name, sizeof name);
        ui_push_number(one->id);
        const Rect eye = {line.x + line.w - 24, line.y, 24, row_h};
        const bool on_line = ui_inside(line, ui_mouse_x(), ui_mouse_y()) && ui_inside(seen, ui_mouse_x(), ui_mouse_y()) && !ui_held(1);
        UiMouse on_eye = ui_mouse(ui_id("eye"), eye);
        const bool naming = s->rename == one->id;
        const UiRow hit = ui_row(line, "row", (float)row->depth * 16, icon, away ? ui_fade(color, 0.4f) : color, naming ? "" : name, chosen, row->open);
        ui_note(name, (Rect){line.x, line.y, line.w - 24, line.h});
        if (naming) {
            const float from = 30 + (float)row->depth * 16 + (row->open == -2 ? 0 : 16);
            if (!s->rename_frames++) ui_focus("new name");
            const UiEdit edit = ui_field((Rect){line.x + from, line.y, line.w - from - 26, row_h}, "new name", s->rename_text, sizeof s->rename_text, name);
            if (edit == UI_DONE) renamed = one->id;
            else if (edit == UI_GIVEN_UP || (s->rename_frames > 3 && !ui_has_focus("new name"))) s->rename = 0;
        }
        bool over_row = false;
        if (moving && moving->id != one->id && ui_drop(line, DRAG_THING, &over_row)) hang_on = one->id;
        if (over_row) ui_frame(line, UI_ACCENT, 4, 1.5f);
        if (hit.dragged && !naming && !s->dragged) s->dragged = one->id, ui_drag(DRAG_THING, name, icon);
        if (hit.right) {
            if (!chosen) ed_choose(e, one->id, false);
            s->menu_wanted = true;
        }
        if (hit.toggled) toggle_closed(t, one->id);
        if (hit.clicked && !ui_mods() && chosen && t->chosen_count > 1) s->row_press = one->id;
        else if (hit.clicked && ui_mods() & UI_SHIFT) choose_until(e, &tree, w, i);
        else if (hit.clicked) ed_choose(e, one->id, (ui_mods() & UI_CTRL) != 0);
        if (hit.twice) ed_view_show(e);
        if (one->hidden || on_eye.over || on_line) {       // a long name does not go on under it
            ui_fill(eye, UI_PANEL, 4);
            if (chosen || (on_line && !on_eye.over)) ui_fill(eye, chosen ? UI_CHOSEN : ui_fade(UI_HOVER, 0.6f), 4);
            ui_icon(eye, one->hidden ? ICON_EYE_OFF : ICON_EYE, 13, on_eye.over ? UI_TEXT : UI_FAINT);
        }
        ui_tip(ui_id("eye"), eye, one->hidden ? "Show it again" : "Hide it, in the game too");
        if (on_eye.clicked) hide = one->id;
        ui_pop();
    }
    ui_scroll_end();
    if (ui_mouse(ui_id("below"), inside).right && !s->menu_wanted) s->menu_wanted = true;
    if (hide) ed_hide_things(e, hide);
    if (renamed) s->rename = 0, ed_rename_thing(e, renamed, s->rename_text);
    if (hang_on != NO_THING && moving) {                   // with a chosen one go all of them
        const uint32_t one = moving->id;
        if (ed_chosen(t, one)) ed_hang(e, t->chosen, t->chosen_count, hang_on);
        else ed_hang(e, &one, 1, hang_on);
        for (uint32_t i = 0; hang_on && i < t->closed_count; i++)
            if (t->closed[i] == hang_on) toggle_closed(t, hang_on);
    }
    if (!ui_held(1)) {
        if (s->row_press && !s->dragged) ed_choose(e, s->row_press, false);
        s->dragged = s->row_press = 0;
    }
    ui_pop();
}

// ---- the screen ----
static void choose_next(Editor *e, int way) {              // so that nobody needs the mouse to choose
    const World *w = e->scene.world;
    const SceneTab *t = ed_scene(e);
    if (!w->count) return;
    const uint32_t at = t->chosen_count ? world_index(w, t->chosen[t->chosen_count - 1]) : way > 0 ? w->count - 1 : 0;
    ed_choose(e, w->things[(at + w->count + (uint32_t)way) % w->count].id, false);
}

static void choose_all(Editor *e, bool others) {           // everything, or what was not chosen until now
    static bool was[MAX_THINGS];
    const World *w = e->scene.world;
    SceneTab *t = ed_scene(e);
    for (uint32_t i = 0; i < w->count; i++) was[i] = false;
    for (uint32_t i = 0; others && i < t->chosen_count; i++) was[world_index(w, t->chosen[i])] = true;
    t->chosen_count = 0;
    for (uint32_t i = 0; i < w->count; i++) if (!was[i]) t->chosen[t->chosen_count++] = w->things[i].id;
}

// ---- G, R, S and Shift+D: see ed_grab_by_keys ----
static bool begins_move(const UiEvent *v, Tool *how, bool *copy) {
    if (v->kind != UI_KEY || v->used || v->repeat) return false;
    *copy = v->key == 'd' && v->mods == UI_SHIFT;
    *how = v->key == 'r' ? TOOL_TURN : v->key == 's' ? TOOL_SCALE : TOOL_MOVE;
    return *copy || (!v->mods && (v->key == 'g' || v->key == 'r' || v->key == 's'));
}

static void other_keys(Editor *e);
static void keys(Editor *e) {                              // whatever no field, menu or running game wanted
    static bool was_used[PLAT_EVENTS];
    if (e->ask || e->palette || ui_wants_keys() || e->scene.hand == HAND_LOOK) return;
    Tool how = TOOL_MOVE;
    bool copy = false;
    uint32_t at = 0;
    while (at < e->ui.count && !begins_move(&e->events[at], &how, &copy)) at++;
    // What was pressed after it is for the move, also in the same frame: a quick G and X is an axis, and deletes nobody.
    for (uint32_t i = at; i < e->ui.count; i++) was_used[i] = e->events[i].used, e->events[i].used = true;
    other_keys(e);
    for (uint32_t i = at + 1; i < e->ui.count; i++) e->events[i].used = was_used[i];
    if (at < e->ui.count && e->scene.hand == HAND_FREE && !ui_wants_keys() && ed_scene_world(e)) ed_grab_by_keys(e, how, copy, at + 1);
}

static void other_keys(Editor *e) {
    SceneView *s = &e->scene;
    if (s->hand == HAND_HOLD && ui_key(UK_ESCAPE, 0)) ed_grab_back(e), s->hand = HAND_FREE;
    if (s->hand == HAND_PAINT && ui_key(UK_ESCAPE, 0)) ed_land_back(e);
    if (s->hand == HAND_PAINT) return;
    if (ui_key('z', UI_CTRL)) ed_undo(e, false);
    if (ui_key('y', UI_CTRL) || ui_key('z', UI_CTRL | UI_SHIFT)) ed_undo(e, true);
    if (!ed_scene_world(e)) return;
    if (s->hand == HAND_HOLD || s->hand == HAND_CARRY) return;
    if (ui_key(UK_DELETE, 0) || ui_key(UK_BACKSPACE, 0) || (s->hand == HAND_FREE && ui_key('x', 0))) ed_delete_things(e);
    if (ui_key('f', 0)) ed_view_show(e);
    ed_view_keys(e);                                       // before the digits of the brushes
    if (ui_key('w', 0)) s->tool = s->tool < TOOL_SCALE ? (Tool)(s->tool + 1) : TOOL_MOVE;
    if (ed_side(e) && ui_key('b', 0)) s->tool = TOOL_LAND;
    if (ui_key('a', UI_SHIFT)) ed_want_add(e);
    if (ui_key('d', UI_CTRL)) ed_duplicate(e);
    if (ui_key('c', UI_CTRL)) ed_copy_things(e);
    if (ui_key('x', UI_CTRL) && ed_copy_things(e)) ed_delete_things(e);
    if (ui_key('v', UI_CTRL)) ed_paste_things(e);
    if (ui_key('h', 0)) ed_hide_things(e, 0);
    if (ui_key('h', UI_ALT)) ed_show_hidden(e);
    if (ui_key('g', UI_ALT)) ed_make_usual(e, TOOL_MOVE);
    if (ui_key('r', UI_ALT)) ed_make_usual(e, TOOL_TURN);
    if (ui_key('s', UI_ALT)) ed_make_usual(e, TOOL_SCALE);
    if (ui_key('p', UI_ALT)) ed_take_off(e);
    if (ui_key(UK_F1 + 1, 0)) ed_want_rename(e);
    if (ui_key(UK_ENTER, 0)) s->first_field = ed_scene(e)->chosen_count > 0;   // not after X, by whoever expects a question there
    ed_land_keys(e);
    if (ui_key('n', 0)) e->snap = !e->snap;
    if (ui_key('z', UI_SHIFT | UI_ALT)) s->aids = !s->aids;
    static const struct { uint16_t key; float right, up, away; } ARROWS[] = {{UK_LEFT, -1, 0, 0}, {UK_RIGHT, 1, 0, 0}, {UK_UP, 0, 0, 1}, {UK_DOWN, 0, 0, -1}, {UK_PAGE_UP, 0, 1, 0}, {UK_PAGE_DOWN, 0, -1, 0}};
    for (size_t i = 0; i < sizeof ARROWS / sizeof *ARROWS; i++)
        while (ui_key(ARROWS[i].key, 0)) ed_nudge(e, ARROWS[i].right, ARROWS[i].up, ARROWS[i].away);
    if (ui_key(UK_TAB, 0)) choose_next(e, 1);
    if (ui_key(UK_TAB, UI_SHIFT)) choose_next(e, -1);
    if (ui_key('a', UI_CTRL) || ui_key('a', 0)) choose_all(e, false);
    if (ui_key('i', UI_CTRL)) choose_all(e, true);
    if (ui_key(UK_ESCAPE, 0) || ui_key('a', UI_ALT)) ed_choose(e, 0, false);
}

void ed_scene_screen(Editor *e, Rect r) {
    if (e->tab_count) ed_tabs(e, &r);
    Tab *t = ed_tab(e);
    if (!t || !ed_as_room(t)) {
        ui_fill(r, UI_FIELD, ROUND);
        const float y = ed_empty(r, ICON_CLAPPERBOARD, "No scene is open", "A scene is a room of your game: its floor, walls, lamps and everybody in it. Make one, or click one in Files.", 48);
        if (ui_button_icon((Rect){roundf(r.x + r.w * 0.5f - 72), y + 16, 144, 32}, ICON_PLUS, "New scene", true)) ed_do(e, DO_NEW_SCENE);
        return;
    }
    ui_push("scene", 5);
    ed_banners(e, &r);
    t = ed_tab(e);
    if (t && ed_as_room(t)) {
        if (ed_scene_world(e)) {
            ed_view(e, r);
            ed_add_menu(e);
            ed_thing_menu(e);
        } else {
            char text[WORLD_WHY + 64];
            ui_fill(r, UI_FIELD, ROUND);
            ed_text(text, sizeof text, "Line %u: %s", e->scene.error.line, e->scene.error.message);
            const float y = ed_empty(r, ICON_TRIANGLE_ALERT, "This scene has a mistake", text, 48);
            if (ui_button_icon((Rect){roundf(r.x + r.w * 0.5f - 72), y + 16, 144, 32}, ICON_CODE, "Open as text", true)) {
                ed_open_file(e, t->path, e->scene.error.line);
                ed_show_tab(e);
            }
        }
        if (ed_tab(e) && ed_as_room(ed_tab(e))) keys(e);
    }
    ui_pop();
}
