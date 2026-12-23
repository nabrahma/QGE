#include "assets/assets.h"
#include "assets/watch.h"
#include "platform/platform.h"
#include <assert.h>
#include <stdio.h>
#include <string.h>

enum { PATH_CAP = 1024 };
typedef struct {
    const char *name;
    BlobType    type;
    uint8_t    *blocks[2];           // a new version goes into the other one, so the last version outlives its own swap
    size_t      room[2], bytes;
    uint32_t    current, changed_in;
} Asset;

static struct {
    Arena      *arena;
    Watcher    *watcher;             // file i is asset i
    char        folder[PATH_CAP];
    Asset       assets[MAX_ASSETS];
    uint32_t    count, update, generation;
    char        error[256];
} A;

bool assets_init(Arena *level, const char *folder) {
    A.arena = level;
    A.count = A.update = 0;
    A.error[0] = 0;
    A.generation = A.generation % 0xFFFF + 1;   // handles from before are never valid again
    size_t length = strlen(folder);
    while (length > 1 && (folder[length - 1] == '/' || folder[length - 1] == '\\')) length--;
    if (length >= PATH_CAP) return false;
    memcpy(A.folder, folder, length);
    A.folder[length] = 0;
    A.watcher = watcher_create(level, MAX_ASSETS);
    return A.watcher != NULL;
}

static Handle refuse(const char *name, const char *why) {
    snprintf(A.error, sizeof A.error, "%s: %s", name, why);
    return 0;
}

static Handle handle_of(uint32_t i) { return (i + 1) | A.generation << 16; }

static Asset *find(Handle h) {
    uint32_t i = (h & 0xFFFF) - 1;
    return h >> 16 == A.generation && i < A.count ? &A.assets[i] : NULL;
}

Handle asset_load(const char *name, BlobType type) {
    assert(A.watcher && "assets_init comes first");
    A.error[0] = 0;
    for (uint32_t i = 0; i < A.count; i++)
        if (strcmp(A.assets[i].name, name) == 0) return A.assets[i].type == type ? handle_of(i) : refuse(name, "is loaded already, as another type");
    if (A.count == MAX_ASSETS) return refuse(name, "too many assets");
    char path[PATH_CAP + 256];
    if (snprintf(path, sizeof path, "%s/%s.blob", A.folder, name) >= (int)sizeof path) return refuse(name, "the path is too long");
    int64_t bytes = plat_file_size(path);
    if (bytes < 0) return refuse(name, "there is no such file, run ./check cook");
    size_t start = A.arena->pos, length = strlen(name) + 1;
    uint8_t *blob = arena_push(A.arena, (size_t)bytes, BLOB_ALIGN);
    char *kept = arena_push(A.arena, length, 1);
    const char *why = !blob || !kept ? "the arena is full" : plat_read_file(path, blob, (size_t)bytes) != bytes ? "cannot be read" :
                      !blob_valid(blob, (size_t)bytes, type) ? "is damaged or of another type or version" :
                      watcher_add_loaded(A.watcher, path, blob, (size_t)bytes) < 0 ? "the arena is full" : NULL;
    if (why) {
        arena_pop_to(A.arena, start);
        return refuse(name, why);
    }
    memcpy(kept, name, length);
    A.assets[A.count] = (Asset){.name = kept, .type = type, .blocks = {blob}, .room = {(size_t)bytes}, .bytes = (size_t)bytes};
    return handle_of(A.count++);
}

const void *asset_get(Handle h, size_t *bytes) {
    const Asset *a = find(h);
    if (bytes) *bytes = a ? a->bytes : 0;
    return a ? a->blocks[a->current] : NULL;
}

uint32_t assets_update(void) {
    if (!A.watcher) return 0;
    A.update++;
    int32_t i;
    if (watcher_poll(A.watcher, plat_now_ns(), &i, 1) == 0) return 0;
    Asset *a = &A.assets[i];
    size_t bytes;
    const void *content = watcher_content(A.watcher, &bytes);
    if (!blob_valid(content, bytes, a->type)) { refuse(a->name, "the new version is damaged, the old one stays"); return 0; }
    uint32_t other = a->current ^ 1;
    if (a->room[other] < bytes) {
        uint8_t *block = arena_push(A.arena, bytes + bytes / 4, BLOB_ALIGN);
        if (!block) { refuse(a->name, "no room for the new version, the old one stays"); return 0; }
        a->blocks[other] = block;
        a->room[other] = bytes + bytes / 4;
    }
    memcpy(a->blocks[other], content, bytes);
    a->bytes = bytes;
    a->current = other;
    a->changed_in = A.update;
    A.error[0] = 0;
    return 1;
}

bool asset_changed(Handle h) {
    const Asset *a = find(h);
    return a && a->changed_in == A.update && A.update > 0;
}

const char *assets_error(void) { return A.error; }
