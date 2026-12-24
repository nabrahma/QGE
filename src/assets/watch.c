#include "assets/watch.h"
#include "platform/platform.h"
#include <string.h>

#define SWEEP_NS 100000000ull
enum { STATS_AT_ONCE = 16, FIRST_BUFFER = 64 * 1024 };   // the file thread's queue is shared, so only a quarter of it

typedef struct {
    const char *path;
    uint64_t    hash;                // of the content that was last reported, or that was there first
    int64_t     bytes;               // size and time when `hash` was taken; -1 = look at the content next time
    uint64_t    mtime_ns;
    bool        queued;
    bool        look_again;          // a second write in the same tick of the file system's clock leaves the same time
} WatchFile;

struct Watcher {
    Arena     *arena;
    WatchFile *files;
    int32_t   *queue;                // files to read, a ring
    uint32_t   count, cap, queue_first, queue_count;
    uint32_t   next;                 // to be asked for in this sweep; count = the sweep is done
    uint64_t   sweep_ns;
    bool       swept;
    struct { int32_t request; uint32_t file; } stats[STATS_AT_ONCE];   // request -1 = free
    uint8_t   *buffer;
    size_t     buffer_bytes;
    // The file that is being read. Its size and time are asked for again after reading: when they have changed,
    // somebody was still writing.
    bool       reading;
    uint32_t   file;
    uint8_t   *into;
    int32_t    read_request, stat_request;   // -1 = not needed any more, or not accepted yet
    FileResult hint, read, after;
    bool       have_read, have_after;
    const uint8_t *content;
    size_t     content_bytes;
    int32_t    refused;              // the last file for which there was no room, -1 = none
};

Watcher *watcher_create(Arena *a, uint32_t max_files) {
    size_t start = a->pos;
    Watcher *w = PUSH_ARRAY(a, Watcher, 1);
    WatchFile *files = PUSH_ARRAY(a, WatchFile, max_files);
    int32_t *queue = PUSH_ARRAY(a, int32_t, max_files);
    uint8_t *buffer = arena_push(a, FIRST_BUFFER, BLOB_ALIGN);
    if (!w || !files || !queue || !buffer) {
        arena_pop_to(a, start);
        return NULL;
    }
    *w = (Watcher){.arena = a, .files = files, .queue = queue, .cap = max_files, .buffer = buffer, .buffer_bytes = FIRST_BUFFER, .refused = -1};
    for (int i = 0; i < STATS_AT_ONCE; i++) w->stats[i].request = -1;
    return w;
}

static bool make_room(Watcher *w, size_t bytes) {
    if (bytes <= w->buffer_bytes) return true;
    uint8_t *larger = arena_push(w->arena, bytes * 2, BLOB_ALIGN);   // twice, so a growing file does not use up the arena
    if (!larger) return false;
    w->buffer = larger;
    w->buffer_bytes = bytes * 2;
    return true;
}

int32_t watcher_add_loaded(Watcher *w, const char *path, const void *content, size_t bytes) {
    if (w->count == w->cap) return -1;
    size_t length = strlen(path) + 1;
    char *kept = arena_push(w->arena, length, 1);
    if (!kept) return -1;
    memcpy(kept, path, length);
    // No time is known yet, so the first sweep reads the file again and finds the same content.
    w->files[w->count] = (WatchFile){.path = kept, .hash = content ? hash_bytes(HASH_START, content, bytes) : 0, .bytes = -1};
    if (w->next == w->count) w->next++;   // a sweep that is done stays done
    return (int32_t)w->count++;
}

int32_t watcher_add(Watcher *w, const char *path) {
    int64_t bytes = plat_file_size(path);
    if (bytes < 0) return watcher_add_loaded(w, path, NULL, 0);
    uint8_t *old = w->buffer;
    if (w->reading && w->into == old) w->buffer_bytes = 0;   // the file thread is writing there
    if (!make_room(w, (size_t)bytes + 1)) return -1;
    int64_t got = plat_read_file(path, w->buffer, (size_t)bytes);
    return watcher_add_loaded(w, path, got == bytes ? w->buffer : NULL, (size_t)bytes);
}

static void enqueue(Watcher *w, uint32_t file) {
    if (w->files[file].queued) return;
    w->files[file].queued = true;
    w->queue[(w->queue_first + w->queue_count++) % w->cap] = (int32_t)file;
}

static void collect_stats(Watcher *w) {
    for (int i = 0; i < STATS_AT_ONCE; i++) {
        if (w->stats[i].request < 0) continue;
        FileResult r = plat_file_poll(w->stats[i].request);
        if (r.state == FILE_PENDING) continue;
        w->stats[i].request = -1;
        WatchFile *f = &w->files[w->stats[i].file];
        if (r.state != FILE_DONE) f->bytes = -1;   // gone; whatever comes back is read
        else if (r.bytes != f->bytes || r.mtime_ns != f->mtime_ns || f->look_again) enqueue(w, w->stats[i].file);
    }
}

static void ask_for_stats(Watcher *w, uint64_t now_ns) {
    if (w->next == w->count && (!w->swept || now_ns - w->sweep_ns >= SWEEP_NS)) {
        w->next = 0;
        w->sweep_ns = now_ns;
        w->swept = true;
    }
    for (int i = 0; i < STATS_AT_ONCE && w->next < w->count; i++) {
        if (w->stats[i].request >= 0) continue;
        if (w->files[w->next].queued) { w->next++; i--; continue; }   // it is about to be read anyway
        w->stats[i].file = w->next;
        w->stats[i].request = plat_file_stat(w->files[w->next].path);
        if (w->stats[i].request < 0) return;   // the queue is full, go on next time
        w->next++;
    }
}

// Reading needs three answers in a row: size and time, the content, size and time again.
static void start_reading(Watcher *w) {
    if (w->reading || w->queue_count == 0) return;
    w->file = (uint32_t)w->queue[w->queue_first];
    w->stat_request = plat_file_stat(w->files[w->file].path);
    if (w->stat_request < 0) return;
    w->queue_first = (w->queue_first + 1) % w->cap;
    w->queue_count--;
    w->files[w->file].queued = false;
    w->reading = true;
    w->read_request = -1;
    w->hint = w->read = w->after = (FileResult){0};
    w->have_read = w->have_after = false;
}

// Returns true when the file has new content, which is then in w->into.
static bool go_on_reading(Watcher *w) {
    if (!w->reading) return false;
    WatchFile *f = &w->files[w->file];
    if (w->hint.state != FILE_DONE) {
        w->hint = plat_file_poll(w->stat_request);
        if (w->hint.state == FILE_PENDING) return false;
        w->stat_request = -1;
        const bool there = w->hint.state == FILE_DONE;
        if (!there || !make_room(w, (size_t)w->hint.bytes + 1)) {                       // the next sweep tries again
            if (there) w->refused = (int32_t)w->file;
            f->bytes = -1;
            w->reading = false;
            return false;
        }
        w->into = w->buffer;
    }
    if (!w->have_read && w->read_request < 0) {
        w->read_request = plat_file_read(f->path, w->into, (size_t)w->hint.bytes + 1);   // one more, to notice a file that grew
        if (w->read_request < 0) return false;
    }
    if (!w->have_after && w->stat_request < 0) w->stat_request = plat_file_stat(f->path);   // one thread: it runs after the read
    if (!w->have_read) {
        w->read = plat_file_poll(w->read_request);
        w->have_read = w->read.state != FILE_PENDING;
    }
    if (!w->have_after && w->stat_request >= 0) {
        w->after = plat_file_poll(w->stat_request);
        w->have_after = w->after.state != FILE_PENDING;
    }
    if (!w->have_read || !w->have_after) return false;
    w->reading = false;
    if (w->read.state != FILE_DONE || w->after.state != FILE_DONE || w->read.bytes != w->hint.bytes || w->after.bytes != w->hint.bytes ||
        w->after.mtime_ns != w->hint.mtime_ns) {
        f->bytes = -1;
        return false;
    }
    bool hinted = f->bytes != w->hint.bytes || f->mtime_ns != w->hint.mtime_ns;
    f->look_again = hinted;
    f->bytes = w->hint.bytes;
    f->mtime_ns = w->hint.mtime_ns;
    uint64_t hash = hash_bytes(HASH_START, w->into, (size_t)w->hint.bytes);
    if (hash == f->hash) return false;
    f->hash = hash;
    f->look_again = true;
    return true;
}

uint32_t watcher_poll(Watcher *w, uint64_t now_ns, int32_t *changed, uint32_t cap) {
    w->content = NULL;
    if (cap == 0) return 0;
    collect_stats(w);
    ask_for_stats(w, now_ns);
    start_reading(w);
    if (!go_on_reading(w)) return 0;
    changed[0] = (int32_t)w->file;
    w->content = w->into;
    w->content_bytes = (size_t)w->hint.bytes;
    return 1;
}

int32_t watcher_refused(const Watcher *w) { return w->refused; }

const void *watcher_content(const Watcher *w, size_t *bytes) {
    if (bytes) *bytes = w->content ? w->content_bytes : 0;
    return w->content;
}

bool watcher_idle(const Watcher *w) {
    for (int i = 0; i < STATS_AT_ONCE; i++)
        if (w->stats[i].request >= 0) return false;
    return w->next == w->count && w->queue_count == 0 && !w->reading;
}
