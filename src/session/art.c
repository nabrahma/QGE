// The models and images that `qge cook` made of the project's assets: loaded, found by name, and loaded again when they change.
// Like app.c this is no part of the simulation. It sees files and the clock through platform.h, and no rule hears of it.
#include "session/room.h"
#include <string.h>

enum { ART_FILES = MODELS_3D + IMAGES_3D, ART_SLOTS = 4096, ART_NAMES = 128 * 1024, ART_PATH = 1024, ART_SAID = 256 };
enum { SMALLEST_BUFFER = 16 * 1024 * 1024 };                        // so that a first larger model can still come while the game runs
static const uint64_t LIST_EVERY_NS = 500000000;
static const char *const FOLDERS[2] = {"models", "images"};
static const char ENDING[] = ".blob";

struct RoomArt {
    void      (*log)(const char *text);
    char        folder[ART_PATH];                                   // ends with '/'
    uint32_t    count;
    ArtFile     files[ART_FILES];                                   // entry n is file n of the watcher, or n + 1 when it has a project
    bool        has_project;                                        // file 0 of the watcher is project.qge
    uint16_t    slots[ART_SLOTS];                                   // entry + 1 by name, 0 = empty
    uint32_t    said[ART_SAID], said_count;
    Arena       watch_arena;                                        // the paths, and room for the file that is being read
    Watcher    *watcher;
    int32_t     list_request;                                       // -1 = none
    int         listed;                                             // which of the two folders
    uint64_t    listed_ns;
    char        names[ART_NAMES];
    ClipTable   clips;
};

static void say(const RoomArt *art, const char *const *parts, uint32_t count) {
    char text[512];
    size_t used = 0;
    for (uint32_t i = 0; i < count; i++) {
        const size_t n = strlen(parts[i]);
        if (n >= sizeof text - used) break;
        memcpy(text + used, parts[i], n);
        used += n;
    }
    text[used] = 0;
    if (art->log) art->log(text);
}
#define SAY(art, ...) say(art, (const char *const[]){__VA_ARGS__}, sizeof((const char *const[]){__VA_ARGS__}) / sizeof(char *))

static bool path_of(const char *folder, bool image, const char *name, const char *ending, char path[ART_PATH]) {
    const char *const parts[] = {folder, FOLDERS[image], name[0] ? "/" : "", name, ending};
    size_t used = 0;
    for (size_t i = 0; i < sizeof parts / sizeof *parts; i++) {
        const size_t n = strlen(parts[i]);
        if (n >= ART_PATH - used) return false;
        memcpy(path + used, parts[i], n);
        used += n;
    }
    path[used] = 0;
    return true;
}

// ---- names ----
static uint32_t slot_of(const RoomArt *art, const char *name, bool image) {     // where it is, or the empty place where it belongs
    uint32_t slot = (hash_name(name) + image) % ART_SLOTS;
    for (; art->slots[slot]; slot = (slot + 1) % ART_SLOTS) {
        const ArtFile *f = &art->files[art->slots[slot] - 1];
        if (f->image == image && strcmp(f->name, name) == 0) break;
    }
    return slot;
}
const ArtFile *art_find(const RoomArt *art, const char *name, bool image) {
    const uint16_t at = art->slots[slot_of(art, name, image)];
    return at ? &art->files[at - 1] : NULL;
}
static ArtFile *add_name(RoomArt *art, const char *name, size_t bytes, bool image) {      // NULL: it is there already, or cannot be
    if (bytes == 0 || bytes >= ASSET_NAME || art->count == ART_FILES) return NULL;
    ArtFile *f = &art->files[art->count];
    *f = (ArtFile){.image = image, .columns = 1, .rows = 1};
    memcpy(f->name, name, bytes);
    const uint32_t slot = slot_of(art, f->name, image);
    if (art->slots[slot]) return NULL;
    art->slots[slot] = (uint16_t)++art->count;
    return f;
}

static bool first_time(RoomArt *art, const char *what, const char *name, const char *model) {        // that this is said
    const uint32_t key = (hash_name(name) * 31 + hash_name(what)) * 31 + hash_name(model);
    for (uint32_t i = 0; i < art->said_count; i++)
        if (art->said[i] == key) return false;
    if (art->said_count == ART_SAID) return false;
    art->said[art->said_count++] = key;
    return true;
}
void art_missing(RoomArt *art, const char *what, const char *name, const char *model) {
    if (!first_time(art, what, name, model)) return;
    if (model[0]) SAY(art, "qge: the model '", model, "' has no ", what, " '", name, "'");
    else SAY(art, "qge: there is no ", what, " '", name, "' in assets/", what, "s, or it was not cooked yet. A pink box stands there");
}
void art_full(RoomArt *art, const char *what) {
    if (first_time(art, "full", what, "")) SAY(art, "qge: this room shows more than ", what, ", and the rest is missing");
}

// ---- loading ----
static bool take(RoomArt *art, uint32_t index, const void *blob, size_t bytes) {
    ArtFile *f = &art->files[index];
    const char *why = "it is damaged, or cooked by another version of QGE";
    bool ok = blob_valid(blob, bytes, f->image ? BLOB_IMAGE : BLOB_MODEL);
    if (ok) {
        const BlobHeader *h = blob;
        if (f->image) {
            const ImageBlob *image = (const ImageBlob *)(h + 1);
            const uint8_t *pixels = (const uint8_t *)blob + h->gpu_offset + (image->packed ? (size_t)image->width * image->height * 4 : 0);
            const uint32_t flags = image->packed ? IMAGE_PACKED : 0;
            if (f->handle) ok = draw3d_image_replace(f->handle, pixels, image->width, image->height, flags);
            else ok = (f->handle = draw3d_image(pixels, image->width, image->height, flags)) != 0;
            if (ok) f->w = image->width, f->h = image->height, f->columns = image->columns, f->rows = image->rows;
        } else if (f->handle) ok = draw3d_model_replace(f->handle, h + 1, h->cpu_size);
        else ok = (f->handle = draw3d_model(h + 1, h->cpu_size)) != 0;
        why = draw3d_error();
    }
    if (!ok) SAY(art, "qge: ", FOLDERS[f->image], "/", f->name, " cannot be used: ", why);
    return ok;
}

// `images = square` in project.qge is for pixel art. Everything else there belongs to the editor.
static void read_project(RoomArt *art, const char *text, size_t bytes) {
    bool square = false;
    const char *const end = text + bytes;
    for (TextLine line = {0}; text_line(&text, end, &line);) {
        if (!line.key || !text_is(line.key, line.key_bytes, "images")) continue;
        square = text_is(line.value, line.value_bytes, "square");
        if (!square && !text_is(line.value, line.value_bytes, "smooth")) SAY(art, "qge: project.qge: images is square or smooth, and nothing else");
    }
    draw3d_square(square);
}
bool art_project(const char *folder, char *path, size_t cap) {
    static const char COOKED[] = ".qge/cooked/", NAME[] = "project.qge";
    const size_t length = strlen(folder), cooked = sizeof COOKED - 1;
    if (length < cooked || length - cooked + sizeof NAME > cap || strcmp(folder + length - cooked, COOKED) != 0 || (length > cooked && folder[length - cooked - 1] != '/')) return false;
    memcpy(path, folder, length - cooked);
    memcpy(path + length - cooked, NAME, sizeof NAME);
    return true;
}

// Cuts the next name out of a list, without its ending. False: that was the last one.
static bool next_name(const char **at, const char **name, size_t *bytes) {
    const char *end = strchr(*at, '\n');
    if (!end) return false;
    *name = *at;
    *bytes = (size_t)(end - *at) - strlen(ENDING);               // the list has only names that end so
    *at = end + 1;
    return true;
}

static size_t largest_file(const char *folder, char names[ART_NAMES]) {
    size_t largest = 0;
    char path[ART_PATH], file[ART_PATH];
    for (int image = 0; image < 2; image++) {
        if (!path_of(folder, image, "", "", path) || plat_list_files(path, ENDING, names, ART_NAMES) < 0) continue;
        const char *at = names, *name;
        for (size_t bytes; next_name(&at, &name, &bytes);) {
            char kept[ASSET_NAME] = {0};
            if (bytes == 0 || bytes >= sizeof kept) continue;
            memcpy(kept, name, bytes);
            const int64_t size = path_of(folder, image, kept, ENDING, file) ? plat_file_size(file) : -1;
            if (size > (int64_t)largest) largest = (size_t)size;
        }
    }
    return largest;
}

// The watcher takes twice the size of the first file that is larger than its buffer, so there is room for the largest one
// after a smaller one, and for paths. For a file that comes later and is larger than all this there is no room, and the log says so.
// Files in the program itself never change, and a finished game has no memory to spare for looking at them.
static bool packed(const char *folder) { return strncmp(folder, "pack:", 5) == 0; }
static size_t watch_bytes(const char *folder, size_t largest) { return (packed(folder) ? 0 : 4 * (largest > SMALLEST_BUFFER / 2 ? largest : SMALLEST_BUFFER / 2)) + 1024 * 1024; }
size_t room_art_bytes(const char *cooked_folder) {
    static char names[ART_NAMES];
    const size_t largest = largest_file(cooked_folder, names);
    return sizeof(RoomArt) + watch_bytes(cooked_folder, largest) + largest + 1024;
}

RoomArt *room_art_open(Arena *a, const char *cooked_folder, void (*log)(const char *text)) {
    RoomArt *art = arena_push_zero(a, sizeof *art, 16);
    const size_t length = strlen(cooked_folder);
    if (!art || length + 2 > sizeof art->folder) return NULL;
    art->log = log;
    art->list_request = -1;
    memcpy(art->folder, cooked_folder, length);
    if (length && art->folder[length - 1] != '/') art->folder[length] = '/';
    const size_t largest = largest_file(art->folder, art->names);
    void *watching = arena_push(a, watch_bytes(art->folder, largest), 16);
    if (!watching) return NULL;
    art->watch_arena = arena_make(watching, watch_bytes(art->folder, largest));
    art->watcher = watcher_create(&art->watch_arena, ART_FILES + 1);
    const size_t before = a->pos;
    char path[ART_PATH];
    void *buffer = arena_push(a, largest + 1, BLOB_ALIGN);
    if (!art->watcher || !buffer) return NULL;
    draw3d_square(false);
    if (art_project(art->folder, path, sizeof path)) {
        const int64_t size = plat_read_file(path, art->names, sizeof art->names);
        art->has_project = watcher_add_loaded(art->watcher, path, size >= 0 ? art->names : NULL, size >= 0 ? (size_t)size : 0) == 0;
        if (size > 0) read_project(art, art->names, (size_t)size);
    }
    for (int image = 0; image < 2; image++) {
        if (!path_of(art->folder, image, "", "", path)) return NULL;
        const int64_t listed = plat_list_files(path, ENDING, art->names, sizeof art->names);
        if (listed < 0) continue;                                   // there is no such folder: a project without pictures of its own
        const char *at = art->names, *name;
        for (size_t bytes; next_name(&at, &name, &bytes);) {
            const ArtFile *f = add_name(art, name, bytes, image);
            if (!f) continue;
            const int64_t size = path_of(art->folder, image, f->name, ENDING, path) ? plat_read_file(path, buffer, largest + 1) : -1;
            if (size >= 0) take(art, art->count - 1, buffer, (size_t)size);
            else SAY(art, "qge: cannot read ", path);
            watcher_add_loaded(art->watcher, path, size >= 0 ? buffer : NULL, size >= 0 ? (size_t)size : 0);
        }
    }
    arena_pop_to(a, before);
    return art;
}

bool room_art_update(RoomArt *art) {
    const uint64_t now = plat_now_ns();
    int32_t changed;
    bool new_art = false;
    if (watcher_poll(art->watcher, now, &changed, 1)) {
        size_t bytes;
        const void *content = watcher_content(art->watcher, &bytes);
        if (art->has_project && changed == 0) read_project(art, content, bytes);
        else new_art = take(art, (uint32_t)(changed - art->has_project), content, bytes);
    }
    const int32_t refused = watcher_refused(art->watcher);
    if (refused >= art->has_project) {
        const ArtFile *f = &art->files[refused - art->has_project];
        if (first_time(art, "room", f->name, FOLDERS[f->image])) SAY(art, "qge: there is no room for the new ", FOLDERS[f->image], "/", f->name, " while the game runs. Start it again");
    }
    if (art->list_request >= 0) {
        const FileState state = plat_file_poll(art->list_request).state;
        if (state == FILE_PENDING) return new_art;
        art->list_request = -1;
        const char *at = state == FILE_DONE ? art->names : "", *name;
        char path[ART_PATH];
        for (size_t bytes; next_name(&at, &name, &bytes);) {        // a new one: the watcher reads it, and then it is a change like any other
            const ArtFile *f = add_name(art, name, bytes, art->listed);
            if (f && path_of(art->folder, f->image, f->name, ENDING, path)) watcher_add_loaded(art->watcher, path, NULL, 0);
        }
        art->listed = !art->listed;
    } else if (now - art->listed_ns >= LIST_EVERY_NS) {
        char path[ART_PATH];
        art->listed_ns = now;
        if (path_of(art->folder, art->listed, "", "", path)) art->list_request = plat_file_list(path, ENDING, art->names, sizeof art->names);
    }
    return new_art;
}

size_t room_art_clips(RoomArt *art, const char *old, size_t old_bytes, char *out, size_t cap) {
    ClipTable *t = &art->clips;
    t->count = 0;
    clips_read(t, old, old_bytes);
    bool changed = false;
    for (uint32_t i = 0; i < art->count; i++) {
        const ArtFile *f = &art->files[i];
        const char *clip;
        if (f->image || !f->handle) continue;
        for (uint32_t k = 0; (clip = draw3d_clip_name(f->handle, k)) != NULL; k++)
            changed |= clips_put(t, f->name, (uint32_t)strlen(f->name), clip, (uint32_t)strlen(clip), draw3d_clip_seconds(f->handle, (int32_t)k));
    }
    return changed ? clips_write(t, out, cap) : 0;
}

const char *room_art_name(const RoomArt *art, bool image, uint32_t nth, Handle *handle) {
    for (uint32_t i = 0; i < art->count; i++) {
        if (art->files[i].image != image || nth--) continue;
        if (handle) *handle = art->files[i].handle;
        return art->files[i].name;
    }
    return NULL;
}
