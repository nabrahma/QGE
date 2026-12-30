// `qge check`: everything that can be known to be wrong without playing far, all of it at once.
#include "agent/inner.h"
#include "draw3d/draw3d.h"
#include <stdio.h>
#include <string.h>

enum { CHECK_TICKS = 60 };

static const char *no_reason(void *ctx) { (void)ctx; return ""; }
static void no_log(void *ctx, const char *text) { (void)ctx; (void)text; }

static void check_document(DocSet *docs, const ScriptFile *file) {
    SceneError error;
    memset(docs, 0, sizeof *docs);
    if (!is_wide(file->name, file->text, file->len) && !doc_read(docs, "it", file->text, file->len, &error)) mistake("%s:%u: %s", file->name, error.line, error.message);
}

// Each file by itself, because the game stops at the first one that cannot be read.
static void check_files(Walk *w) {
    static const ScriptHost HOST = {.log = no_log, .why = no_reason};                   // nothing runs, so nothing is ever called
    App *a = &w->app;
    size_t start = w->arena.pos;
    void *memory = arena_push(&w->arena, SCRIPT_MEMORY, 64);
    DocSet *docs = arena_push(&w->arena, sizeof *docs, 16);
    Script *s = memory && docs ? script_create(memory, SCRIPT_MEMORY, 1, &HOST) : NULL;
    for (uint32_t i = 0; i < a->script_count && s; i++) {
        int64_t size = plat_file_size(path_join(w->o->folder, "/", a->scripts[i].name).text);
        if (size > SCRIPT_BYTES) mistake("%s:1: this file has %lld bytes, and %d is the most. %s", a->scripts[i].name, (long long)size, SCRIPT_BYTES, is_document(&a->scripts[i]) ? "Make two documents of it" : "Move a part of it into another file and require that");
        else if (is_document(&a->scripts[i])) check_document(docs, &a->scripts[i]);
        else if (!script_check(s, &a->scripts[i])) say_game_error(script_error(s));
    }
    if (s) script_destroy(s);
    arena_pop_to(&w->arena, start);
}

// What project.qge says about the game itself. Names and the icon are for `qge export`, which looks at them.
static void check_project(const Walk *w) {
    static char text[64 * 1024];
    const int64_t size = plat_read_file(path_join(w->o->folder, "/project.qge", "").text, text, sizeof text);
    const char *at = text;
    int window[2], saved;
    static const GameAbout ROOM;                           // for the names. What does not fit there is passed over, and the game would have another one
    static const struct { const char *key; size_t most; } NAMES[] = {{"name", sizeof ROOM.title - 1}, {"title", sizeof ROOM.title - 1}, {"maker", sizeof ROOM.maker - 1}, {"version", sizeof ROOM.version - 1},
                                                                     {"icon", sizeof ROOM.icon - 1}, {"language", sizeof ROOM.language - 1}, {"save_folder", sizeof ROOM.save_folder - 1}};
    for (TextLine l = {0}; size > 0 && text_line(&at, text + size, &l);) {
        if (!l.key) continue;
        for (size_t i = 0; i < sizeof NAMES / sizeof *NAMES; i++)
            if (text_is(l.key, l.key_bytes, NAMES[i].key) && l.value_bytes > NAMES[i].most) mistake("project.qge:%u: %s is too long: it has %u bytes, and %zu is the most", l.number, NAMES[i].key, l.value_bytes, NAMES[i].most);
        if (text_is(l.key, l.key_bytes, "window") && !app_window(l.value, l.value_bytes, window))
            mistake("project.qge:%u: window is its width and height in pixels, such as window = 1280 720, from 320 240 to 7680 4320", l.number);
        if (text_is(l.key, l.key_bytes, "save_folder") && !l.value_bytes)
            mistake("project.qge:%u: save_folder is the title that the game had before, so that its saved games are found. Without one leave the line out", l.number);
        if (text_is(l.key, l.key_bytes, "saved_games") && !app_saved_games(l.value, l.value_bytes, &saved))
            mistake("project.qge:%u: saved_games is how many games a player can keep beside each other: 1, 2 or 3", l.number);
        if (text_is(l.key, l.key_bytes, "images") && !text_is(l.value, l.value_bytes, "square") && !text_is(l.value, l.value_bytes, "smooth"))
            mistake("project.qge:%u: images is square, for pixel art, or smooth", l.number);
    }
}

// Pictures, models and sounds go through the cook tool in a process of its own, as the editor does it. One check at a time: each of
// them writes the same files. The lock is kept until clips.txt is written, too. False: not everything is ready, and it is said why.
static bool check_assets(Walk *w, void **lock) {
    Path from = path_join(w->o->folder, "/assets", ""), to = path_join(w->o->folder, "/.qge/cooked", "");
    if (!plat_is_folder(from.text) && !letters_wanted(w->o->folder, NULL) && plat_file_size(path_join(to.text, "/cooked.txt", "").text) < 0) return true;       // cooked.txt: something was there once, and its pictures would still go into a finished game
    char holder[128] = "";
    if (plat_make_folder(to.text)) *lock = plat_lock(path_join(w->o->folder, "/.qge/check.lock", "").text, "qge check", 30000, holder, sizeof holder);
    if (!*lock && holder[0]) { mistake("for 30 seconds somebody else has been checking this game: %s. Wait for it or stop it, then try again", holder); return false; }
    return cook_files(from.text, to.text, false, "assets");
}

// ---- scenes ----
static uint32_t line_of(const char *text, const char *end, const char *key, const char *value) {      // the first "key = value" in a scene file
    uint32_t line = 1;
    for (const char *at = text; at < end; line++) {
        const char *stop = memchr(at, '\n', (size_t)(end - at));
        if (!stop) stop = end;
        while (at < stop && (*at == ' ' || *at == '\t')) at++;
        const char *equals = memchr(at, '=', (size_t)(stop - at));
        if (equals && (size_t)(equals - at) >= strlen(key) && memcmp(at, key, strlen(key)) == 0) {
            const char *from = equals + 1, *to = stop;
            while (from < to && *from == ' ') from++;
            while (to > from && (to[-1] == ' ' || to[-1] == '\r')) to--;
            if ((size_t)(to - from) == strlen(value) && memcmp(from, value, strlen(value)) == 0) return line;
        }
        at = stop + 1;
    }
    return 1;
}

static bool in_word(char c) { return c == '_' || (c >= '0' && c <= '9') || (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z'); }
// field: only as in me.word or "word"
static bool in_a_script(const Walk *w, const char *word, bool field) {
    const size_t n = strlen(word);
    for (uint32_t i = 0; i < w->app.script_count; i++) {
        if (is_document(&w->app.scripts[i])) continue;
        const char *text = w->app.scripts[i].text, *end = text + w->app.scripts[i].len;
        for (const char *at = text; at + n <= end; at++) {
            if (memcmp(at, word, n) != 0 || (at + n < end && in_word(at[n]))) continue;
            const char before = at == text ? ' ' : at[-1];
            if (field ? before == '.' || before == '"' || before == '\'' : !in_word(before)) return true;
        }
    }
    return false;
}
// What was said about this scene: once for each name is enough.
typedef struct { uint32_t names[128], count; } Said;
static bool said(Said *s, const char *about, const char *name) {
    const uint32_t key = hash_name(about) * 31 + hash_name(name);
    for (uint32_t i = 0; i < s->count; i++)
        if (s->names[i] == key) return true;
    if (s->count < sizeof s->names / sizeof *s->names) s->names[s->count++] = key;
    return false;
}
// `x = 3` and `sun_r = 1`: one number of three, as Lua calls it. A scene may say it like this too.
static bool is_part(uint32_t id, const char *name) {
    char value[OWN_VALUE + 8];
    if (id) return room_first_value(NULL, name, value, sizeof value);
    const char *last = strrchr(name, '_');
    if (!last || !last[1] || last[2] || !strchr("rgbxyz", last[1])) return false;
    const int32_t p = prop_find(&SCENE_TABLE, name, (uint32_t)(last - name));
    return p >= 0 && SCENE_TABLE.props[p].kind == PROP_THREE;
}

// `solidd = yes` is a field of the thing's own and allowed. The engine remarks on it when the room is entered; here it is said for all
// rooms, with the line. The settings of a room have a fixed meaning, and one that is nearly right does nothing: that is a mistake.
// A field that no script reads does nothing either.
static void check_own_fields(const Walk *w, const World *room, uint32_t id, const char *name, const char *text, const char *end, Said *before) {
    static const struct { const char *name, *right; } GUESSES[] = {                      // of somebody who knows other engines, as in scan.c
        {"position", "The place is at = x y z"}, {"pos", "The place is at = x y z"}, {"location", "The place is at = x y z"},
        {"rotation", "It turns with turn, in degrees"}, {"angle", "It turns with turn, in degrees"}, {"color", "Its colour is tint"}, {"colour", "Its colour is tint"},
        {"visible", "It is not to be seen with hidden = yes"}, {"opacity", "The last two digits of tint make it see-through"}, {"alpha", "The last two digits of tint make it see-through"},
        {"image", "An image is sprite"}, {"texture", "An image is sprite"}, {"mesh", "What it looks like is model"},
    };
    const PropTable *table = id ? &THING_TABLE : &SCENE_TABLE;
    OwnField own;
    for (uint32_t n = 0; world_own(room, id, n, &own); n++) {
        const size_t bytes = strlen(own.name);
        const char *guess = NULL;
        bool known = false;                                // or said to be wrong
        for (uint32_t p = 0; p < table->count; p++) {
            const char *right = table->props[p].name;
            const size_t n_right = strlen(right);
            if (n_right < 5 || word_distance(own.name, bytes, right, n_right) != 1 || (bytes == n_right + 1 && memcmp(own.name, right, n_right) == 0)) continue;
            const uint32_t line = line_of(text, end, own.name, own.value);
            if (!id) mistake("scenes/%s:%u: a room has no %s. Did you mean %s?", name, line, own.name, right);
            else if (!in_a_script(w, own.name, false)) warning("scenes/%s:%u: a thing has no %s. Did you mean %s?", name, line, own.name, right);      // else the game knows this name
            known = true;
            break;
        }
        for (size_t k = 0; k < sizeof GUESSES / sizeof *GUESSES && id; k++)
            if (strcmp(own.name, GUESSES[k].name) == 0) guess = GUESSES[k].right;
        if (known || is_part(id, own.name) || in_a_script(w, own.name, guess != NULL) || said(before, "field", own.name)) continue;
        warning("scenes/%s:%u: no script reads the field %s%s%s", name, line_of(text, end, own.name, own.value), own.name, guess ? ". " : ", so it does nothing", guess ? guess : "");
    }
}

// [things] is kept, for it could be of a newer QGE. But nothing under it is in the room.
static void check_blocks(const char *name, const char *text, const char *end, Said *before) {
    TextLine line = {0};
    for (const char *at = text; text_line(&at, end, &line);) {
        char block[AGENT_WORD];
        if (!line.section || text_is(line.key, line.key_bytes, "scene") || text_is(line.key, line.key_bytes, "thing") || text_is(line.key, line.key_bytes, "land")) continue;
        snprintf(block, sizeof block, "%.*s", (int)(line.key_bytes < sizeof block ? line.key_bytes : sizeof block - 1), line.key);
        if (said(before, "block", block)) continue;
        Nearest near;
        nearest_start(&near, block, strlen(block));
        nearest_try(&near, "scene", 5);
        nearest_try(&near, "thing", 5);
        nearest_try(&near, "land", 4);
        const char *found = nearest_found(&near);
        warning("scenes/%s:%u: QGE does not know [%s], so nothing under it does anything%s%s%s", name, line.number, block, found ? ". Did you mean [" : "", found ? found : "", found ? "]?" : "");
    }
}

static void check_camera(const Walk *w, const World *room, const char *name, const char *text, const char *end) {
    const char *who = room->scene.camera_follow;
    if (!who[0] || in_a_script(w, who, false)) return;     // the game could make somebody of this name, or of this kind
    Nearest near;
    nearest_start(&near, who, strlen(who));
    for (uint32_t i = 0; i < room->count; i++) {
        if (strcmp(room->things[i].name, who) == 0 || strcmp(room->things[i].kind, who) == 0) return;
        nearest_try(&near, room->things[i].name, strlen(room->things[i].name));
        nearest_try(&near, room->things[i].kind, strlen(room->things[i].kind));
    }
    const char *found = nearest_found(&near);
    warning("scenes/%s:%u: the camera follows \"%s\", and nobody in this room has such a name or kind%s%s%s", name, line_of(text, end, "camera_follow", who), who,
            found ? ". Did you mean " : "", found ? found : "", found ? "?" : "");
}

// Where the name ends in the name of a file, from `at` to `end`: fire@4x2.png is the image fire, as tools/cook/cook.cpp has it. fire@2x.png
// is no sheet, and its name is fire@2x.
const char *art_name_end(const char *at, const char *end, bool image) {
    const char *stop = end, *mark = NULL;
    while (stop > at && *stop != '.') stop--;
    for (const char *c = at; image && c < stop; c++) if (*c == '@') mark = c;
    char grid[12];
    unsigned columns = 0, rows = 0;
    int used = 0;
    if (!mark || mark == at || (size_t)(stop - mark) >= sizeof grid) return stop;
    snprintf(grid, sizeof grid, "%.*s", (int)(stop - mark), mark);
    return sscanf(grid, "@%3ux%3u%n", &columns, &rows, &used) == 2 && !grid[used] && columns && rows ? mark : stop;
}

static const char *const SHAPES[MODEL_SHAPES] = {"box", "sphere", "cylinder", "cone", "capsule", "plane", "wedge"};       // as in src/session/room.c
// Is there a file for this model or image? assets/images/fire@4x2.png is the image fire. Without assets/ there may still be what
// was made of it. A file that is there but cannot be used is said by check_assets.
static bool has_art(const Walk *w, bool image, const char *wanted, Nearest *near) {
    static char names[64 * 1024];
    const char *what = image ? "/images" : "/models";
    const bool sources = plat_is_folder(path_join(w->o->folder, "/assets", "").text);
    const Path folder = path_join(w->o->folder, sources ? "/assets" : "/.qge/cooked", what);
    nearest_start(near, wanted, strlen(wanted));
    for (int i = 0; !image && i < MODEL_SHAPES; i++) {
        if (strcmp(SHAPES[i], wanted) == 0) return true;
        nearest_try(near, SHAPES[i], strlen(SHAPES[i]));
    }
    if (plat_list_files(folder.text, "", names, sizeof names) < 0) return plat_is_folder(folder.text);   // too many to know
    for (const char *at = names, *end; (end = strchr(at, '\n')) != NULL; at = end + 1) {
        const char *stop = art_name_end(at, end, image);
        if ((size_t)(stop - at) == strlen(wanted) && memcmp(at, wanted, strlen(wanted)) == 0) return true;
        nearest_try(near, at, (size_t)(stop - at));
    }
    return false;
}
static void art_said(Walk *w, const char *what, const char *wanted) {      // so that the picture does not say it again
    const size_t used = strlen(w->missing);
    const int n = snprintf(w->missing + used, sizeof w->missing - used, "%s '%s'\n", what, wanted);
    if (n < 0 || (size_t)n >= sizeof w->missing - used) w->missing[used] = 0;       // then it is said twice
}

// ---- images on papers ----
static void check_picture(Walk *w, const char *file, uint32_t line, const char *who, const char *wanted, Said *before) {
    Nearest near;
    char place[SCRIPT_NAME_MAX + 32];
    if (!wanted || !wanted[0] || said(before, "image", wanted) || has_art(w, true, wanted, &near)) return;
    const char *found = nearest_found(&near);
    snprintf(place, sizeof place, line ? "%s:%u" : "%s", file, line);
    warning("%s: %sthere is no image \"%s\" in assets/images. A pink box is there%s%s%s", place, who, wanted, found ? ". Did you mean \"" : "", found ? found : "", found ? "\"?" : "");
    art_said(w, "image", wanted);
}
static void check_pictures(Walk *w) {
    Said before = {0};
    char who[SCRIPT_NAME_MAX + 32];
    static DocPart part;
    for (uint32_t i = 0; i < w->app.script_count; i++) {
        const ScriptFile *f = &w->app.scripts[i];
        DocBlockKind kind;
        uint64_t given;
        SceneError error;
        for (uint32_t k = 0, count = is_document(f) ? doc_blocks(f->text, f->len, NULL, 0) : 0; k < count; k++)
            if (doc_block(f->text, f->len, k, &kind, &part, &given, &error)) check_picture(w, f->name, line_of(f->text, f->text + f->len, "picture", part.picture), "", part.picture, &before);
    }
    const DocSet *docs = session_docs(w->app.session);
    for (uint32_t i = 0; i < docs->doc_count; i++) {
        const DocDef *d = &docs->docs[i];
        if (!d->in_lua) continue;
        snprintf(who, sizeof who, "document \"%s\": ", d->name);
        check_picture(w, "main.lua", 0, who, d->picture, &before);
        for (uint32_t k = 0; k < d->page_count; k++) check_picture(w, "main.lua", 0, who, d->page_picture[k], &before);
        for (uint32_t k = 0; k < d->item_count; k++) check_picture(w, "main.lua", 0, who, docs->items[d->first_item + k].picture, &before);
    }
    for (uint32_t i = 0; i < docs->stamp_count; i++) {
        snprintf(who, sizeof who, "stamp \"%s\": ", docs->stamps[i].name);
        check_picture(w, "main.lua", 0, who, docs->stamps[i].picture, &before);
    }
    check_picture(w, "main.lua", 0, "game.desk: ", docs->desk.picture, &before);
}

// "\nzoe\ncounter\n" for scan.c. NULL: too many to know, or somebody deleted assets/ and there is only what was made of it.
static const char *art_names(const Walk *w, bool image) {
    static char names[64 * 1024], lists[2][64 * 1024 + 128];
    char *list = lists[image];
    const Path assets = path_join(w->o->folder, "/assets", ""), folder = path_join(assets.text, image ? "/images" : "/models", "");
    if (!plat_is_folder(assets.text) && plat_is_folder(path_join(w->o->folder, "/.qge/cooked", image ? "/images" : "/models").text)) return NULL;
    list[0] = '\n', list[1] = 0;
    size_t used = 1;
    for (int i = 0; !image && i < MODEL_SHAPES; i++) used += (size_t)snprintf(list + used, 32, "%s\n", SHAPES[i]);
    if (!plat_is_folder(folder.text)) names[0] = 0;                // none
    else if (plat_list_files(folder.text, "", names, sizeof names) < 0) return NULL;
    for (const char *at = names, *end; (end = strchr(at, '\n')) != NULL; at = end + 1) {
        const char *stop = art_name_end(at, end, image);
        memcpy(list + used, at, (size_t)(stop - at));               // shorter than in the other list
        used += (size_t)(stop - at);
        list[used++] = '\n', list[used] = 0;
    }
    return used > 1 ? list : list + 1;
}

static const char *const ART_FIELDS[3] = {"model", "sprite", "lamp_picture"}, *const INSTEAD[3] = {"A pink box stands there", "A pink box stands there", "The lamp shines without it"};
static const char *art_of(const Thing *t, int which) { return which == 0 ? t->model : which == 1 ? t->sprite : t->lamp_picture; }
static void check_art(Walk *w, const Thing *t, const char *name, const char *text, const char *end, Said *before) {
    const World *kinds = session_kinds(w->app.session);
    const Thing *kind = NULL;
    for (uint32_t i = 0; kinds && i < kinds->count && t->kind[0]; i++)
        if (strcmp(kinds->things[i].kind, t->kind) == 0) kind = &kinds->things[i];
    for (int k = 0; k < 3; k++) {
        const bool image = k > 0;
        const char *own = art_of(t, k), *wanted = own[0] || !kind ? own : art_of(kind, k), *what = image ? "image" : "model";
        Nearest near;
        if (!wanted[0] || said(before, what, wanted) || has_art(w, image, wanted, &near)) continue;
        const char *found = nearest_found(&near);
        warning("scenes/%s:%u: there is no %s \"%s\" in assets/%ss. %s%s%s%s", name, own[0] ? line_of(text, end, ART_FIELDS[k], own) : line_of(text, end, "kind", t->kind), what, wanted, what, INSTEAD[k],
                found ? ". Did you mean \"" : image ? "" : ". Without a file there are box, sphere, cylinder, cone, capsule, plane and wedge", found ? found : "", found ? "\"?" : "");
        art_said(w, what, wanted);
    }
}

// The pictures that a room itself wears.
static void check_land(Walk *w, const World *room, const char *name, const char *text, const char *end, Said *before) {
    const char *const wanted[2] = {room->scene.land_edge, room->scene.land_image};
    static const char *const KEYS[2] = {"land_edge", "land_image"};
    for (int k = 0; k < 2; k++) {
        Nearest near;
        if (!wanted[k][0] || said(before, "image", wanted[k]) || has_art(w, true, wanted[k], &near)) continue;
        const char *found = nearest_found(&near);
        warning("scenes/%s:%u: there is no image \"%s\" in assets/images. The land has no %s%s%s%s", name, line_of(text, end, KEYS[k], wanted[k]), wanted[k], k ? "picture" : "edge",
                found ? ". Did you mean \"" : "", found ? found : "", found ? "\"?" : "");
        art_said(w, "image", wanted[k]);
    }
}
// Does a script make kinds whose names nobody can read: qge.spawn(state.next, 1, 2), or "imp" .. n?
static bool makes_any_kind(const Walk *w) {
    static const char SPAWN[] = "qge.spawn";
    for (uint32_t i = 0; i < w->app.script_count; i++) {
        if (is_document(&w->app.scripts[i])) continue;
        const char *at = w->app.scripts[i].text, *end = at + w->app.scripts[i].len;
        for (; (size_t)(end - at) > sizeof SPAWN; at++) {
            if (memcmp(at, SPAWN, sizeof SPAWN - 1) != 0) continue;
            const char *c = at + sizeof SPAWN - 1;
            while (c < end && (*c == ' ' || *c == '(')) c++;
            if (c == end || (*c != '"' && *c != '\'')) return true;
            const char quote = *c++;
            while (c < end && *c != quote && *c != '\n') c++;
            for (c += c < end; c < end && *c == ' ';) c++;
            if (c < end && *c == '.') return true;
        }
    }
    return false;
}
// Kinds that stand in no scene, but that a script makes later. Those in a scene were said with their line.
static void check_kinds(Walk *w) {
    const World *kinds = session_kinds(w->app.session);
    const bool any = makes_any_kind(w);
    for (uint32_t i = 0; kinds && i < kinds->count; i++)
        for (int k = 0; k < 3 && (any || in_a_script(w, kinds->things[i].kind, true)); k++) {
            char what[THING_NAME + ASSET_NAME + 16];
            const char *wanted = art_of(&kinds->things[i], k);
            Nearest near;
            snprintf(what, sizeof what, "%s '%s'\n", k ? "image" : "model", wanted);
            if (!wanted[0] || strstr(w->missing, what) || has_art(w, k > 0, wanted, &near)) continue;
            const char *found = nearest_found(&near);
            warning("main.lua: kind \"%s\": %s: there is no %s \"%s\" in assets/%ss. %s%s%s%s", kinds->things[i].kind, ART_FIELDS[k], k ? "image" : "model", wanted, k ? "image" : "model", INSTEAD[k],
                    found ? ". Did you mean \"" : "", found ? found : "", found ? "\"?" : "");
            art_said(w, k ? "image" : "model", wanted);
        }
}

// Two things with one name are fine, as long as no script looks for them by it.
static bool looked_for(const Walk *w, const char *name) {
    const size_t bytes = strlen(name);
    for (uint32_t i = 0; i < w->app.script_count; i++) {
        const char *at = w->app.scripts[i].text, *end = at + w->app.scripts[i].len;
        while (end - at > 8) {
            if (memcmp(at, "qge.find", 8) != 0) { at++; continue; }
            at += 8;
            while (at < end && (*at == ' ' || *at == '(')) at++;
            if (at < end && (*at == '"' || *at == '\'') && (size_t)(end - at) > bytes + 1 && memcmp(at + 1, name, bytes) == 0 && at[bytes + 1] == *at) return true;
        }
    }
    return false;
}
static void check_names(const Walk *w, const World *room, const char *name, const char *text, const char *end) {
    for (uint32_t i = 0; i < room->count; i++) {
        const char *one = room->things[i].name;
        uint32_t same = 0;
        bool first = one[0] != 0;
        for (uint32_t k = 0; k < room->count && one[0]; k++) {
            if (strcmp(room->things[k].name, one) != 0) continue;
            same++;
            first &= k >= i;
        }
        if (first && same > 1 && looked_for(w, one)) warning("scenes/%s:%u: %u things are called \"%s\", and qge.find(\"%s\") gives only the first of them", name, line_of(text, end, "name", one), same, one, one);
    }
}

// Every scene file is read, also those that the game opens much later. `kinds`: "\nhero\nimp\n", or NULL when main.lua does not load.
static uint32_t check_scenes(Walk *w, const char *kinds) {
    const size_t start = w->arena.pos;
    World *room = arena_push(&w->arena, sizeof *room, 16);
    void *work_memory = arena_push(&w->arena, world_work_bytes(), 16);
    char *text = arena_push(&w->arena, SESSION_SCENE_BYTES, 16);
    WorldWork *work = work_memory ? world_work_init(work_memory, world_work_bytes()) : NULL;
    if (!room || !work || !text) { mistake("not enough memory for the scenes"); arena_pop_to(&w->arena, start); return 0; }
    for (uint32_t i = 0; i < w->app.scene_count; i++) {
        const char *name = w->app.scenes[i];
        SceneError error;
        const int64_t bytes = plat_read_file(path_join(w->o->folder, "/scenes/", name).text, text, SESSION_SCENE_BYTES);
        if (bytes < 0) { mistake("scenes/%s: %s", name, plat_error()); continue; }
        if (is_wide(path_join("scenes/", name, "").text, text, (size_t)bytes)) continue;
        world_init(room);
        if (!scene_read(room, work, text, (size_t)bytes, &error)) { mistake("scenes/%s:%u: %s", name, error.line, error.message); continue; }
        Said before = {0};
        check_blocks(name, text, text + bytes, &before);
        check_camera(w, room, name, text, text + bytes);
        check_names(w, room, name, text, text + bytes);
        for (uint32_t k = 0; k <= room->count; k++) check_own_fields(w, room, k ? room->things[k - 1].id : 0, name, text, text + bytes, &before);
        for (uint32_t k = 0; k < room->count; k++) check_art(w, &room->things[k], name, text, text + bytes, &before);
        check_land(w, room, name, text, text + bytes, &before);
        for (uint32_t k = 0; k < room->count && kinds; k++) {
            char wanted[THING_NAME + 3];
            const char *kind = room->things[k].kind;
            snprintf(wanted, sizeof wanted, "\n%s\n", kind);
            if (!kind[0] || strstr(kinds, wanted)) continue;
            Nearest near;
            nearest_start(&near, kind, strlen(kind));
            for (uint32_t n = 0; session_kind_name(w->app.session, n); n++) nearest_try(&near, session_kind_name(w->app.session, n), strlen(session_kind_name(w->app.session, n)));
            const char *found = nearest_found(&near);
            mistake("scenes/%s:%u: game.kinds in main.lua has no \"%s\"%s%s%s", name, line_of(text, text + bytes, "kind", kind), kind, found ? ". Did you mean \"" : "", found ? found : "", found ? "\"?" : "");
        }
    }
    arena_pop_to(&w->arena, start);
    return w->app.scene_count;
}

// ---- names for scan.c: "\npaper\ncard\n" ----
typedef struct { char text[SCRIPT_MAX_KINDS * (THING_NAME + 1) + 2]; size_t used; } NameList;
static void name_add(NameList *l, const char *name) {
    if (!l->used) l->text[l->used++] = '\n';
    const int n = snprintf(l->text + l->used, sizeof l->text - l->used, "%s\n", name);
    if (n > 0 && (size_t)n < sizeof l->text - l->used) l->used += (size_t)n;
    else l->text[l->used] = 0;
}

static uint32_t check_tests(Walk *w) {
    static char names[TEST_NAMES];
    uint32_t count = 0;
    if (walk_tests(w->o, names) <= 0) return 0;
    size_t start = w->arena.pos;
    for (char *at = names, *end; (end = strchr(at, '\n')) != NULL; at = end + 1, count++) {
        *end = 0;
        if (!w->loaded && strcmp(at + strlen(at) - 4, ".lua") == 0) continue;            // a bot needs the files of the game, and what is wrong in those was said
        if (!walk_test(w, at) && w->helps) count--;
        bot_close(w);
        arena_pop_to(&w->arena, start);
    }
    walk_hands(w, NULL, NULL);
    return count;
}

bool check_game(const Options *o, char *said_last, size_t cap) {
    Walk *w = walk_open(o, FOR_CHECK);
    if (!w) { snprintf(said_last, cap, "the game does not load"); return false; }
    App *a = &w->app;
    char why[WHY_BYTES];
    check_project(w);
    if (!w->loaded) check_files(w);
    if (!w->loaded && mistakes() == 0) say_game_error(app_error());
    void *lock = NULL;
    const bool cooked = check_assets(w, &lock);            // first: it cooks, and then there are the sounds that the scripts ask for
    walk_fits(o);                                          // counts what was cooked, too
    static NameList docs, kinds, scenes, stamps;
    static char sounds[1 + SOUND_NAMES_BYTES] = "\n";
    docs = kinds = scenes = stamps = (NameList){.text = "\n"};
    if (cooked) sounds_names(o->folder, sounds + 1, plat_log);
    session_set_sounds(a->session, sounds + 1);
    for (uint32_t i = 0; i < session_docs(a->session)->doc_count; i++) name_add(&docs, session_docs(a->session)->docs[i].name);
    for (uint32_t i = 0; i < session_docs(a->session)->stamp_count; i++) name_add(&stamps, session_docs(a->session)->stamps[i].name);
    for (uint32_t i = 0; session_kind_name(a->session, i); i++) name_add(&kinds, session_kind_name(a->session, i));
    for (uint32_t i = 0; i < a->scene_count; i++) {
        char name[ASSET_NAME];
        snprintf(name, sizeof name, "%.*s", (int)strcspn(a->scenes[i], "."), a->scenes[i]);
        name_add(&scenes, name);
    }
    const Known known = {.docs = w->loaded ? docs.text : NULL, .kinds = w->loaded && session_has_room(a->session) ? kinds.text : NULL, .scenes = scenes.text, .sounds = cooked ? sounds : NULL, .stamps = w->loaded ? stamps.text : NULL, .images = art_names(w, true), .models = art_names(w, false)};
    if (!api_load()) mistake("the help is missing from the program");
    else if (!scan_files(a->scripts, a->script_count, &known, SCAN_ALL, &w->arena)) mistake("not enough memory");
    const uint32_t scene_count = check_scenes(w, known.kinds);
    if (w->loaded) check_kinds(w), check_pictures(w);
    static Style style;
    if (style_read(o->folder, &style) && cooked) style_check(o->folder, &style);
    char others[64] = "";
    uint32_t documents = 0;
    for (uint32_t i = 0; i < a->script_count; i++) documents += is_document(&a->scripts[i]);
    if (documents) snprintf(others, sizeof others, ", %u document%s", documents, documents == 1 ? "" : "s");
    if (scene_count) snprintf(others + strlen(others), sizeof others - strlen(others), ", %u scene%s", scene_count, scene_count == 1 ? "" : "s");
    uint32_t tests = check_tests(w), files = a->script_count - documents;
    const char *stopped = NULL;
    if (mistakes() == 0) {
        w->last = CHECK_TICKS;
        if (!walk_graphics(w, false)) stopped = "the game does not start";
        else {
            plat_unlock(lock);
            lock = NULL;
            gpu_seal();
            check_words(w);
            if (!walk_run(w)) snprintf(why, sizeof why, "it stopped in tick %u", w->tick), stopped = why;
            else if (style_check_room(&style, session_world(a->session), o->folder), !survives_reload(w, why)) mistake("the game is not the same after saving and loading: %s", why);
        }
    }
    uint32_t wrong = mistakes();
    plat_unlock(lock);
    walk_close(w);
    if (stopped) snprintf(said_last, cap, "%s", stopped);
    else if (wrong) snprintf(said_last, cap, "%u mistake%s in %u .lua file%s%s and %u test%s", wrong, wrong == 1 ? "" : "s", files, files == 1 ? "" : "s", others, tests, tests == 1 ? "" : "s");
    else snprintf(said_last, cap, "%u .lua file%s%s, %u test%s written, %u ticks without input", files, files == 1 ? "" : "s", others, tests, tests == 1 ? "" : "s", CHECK_TICKS);
    return !stopped && !wrong;
}

int check_command(const Options *o) {
    char last[2 * WHY_BYTES];
    return check_game(o, last, sizeof last) ? end_ok("%s", last) : end_fail("%s", last);
}
