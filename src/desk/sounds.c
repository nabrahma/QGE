// The sounds of a project and of the engine: loaded, handed to the mixer, and loaded again when a file changes. And what a session
// wants to be heard, with its place in the room. Like app.c this is no part of the simulation: it sees files and the clock through
// platform.h, and no rule hears of it.
#include "desk/session.h"
#include "assets/assets.h"
#include <assert.h>
#include <string.h>

enum { SOUND_PATH = 1024, LIST_BYTES = 64 * 1024, SAID = 64, WATCHED = 2 * MAX_SOUNDS };
enum { SECOND_BYTES = AUDIO_HZ * 2, LONGEST_MINUTES = 10, HEAD_BYTES = 64 };                   // HEAD_BYTES: more than the front of a blob takes
enum { SPARE = 12 * 1024 * 1024 };               // so that a loop of a minute can still come, or grow, while the game runs: twice 5.5 MB
static const uint64_t LIST_EVERY_NS = 500000000;
static const char ENDING[] = ".blob";
typedef void Log(const char *text);

typedef struct { char name[ASSET_NAME]; uint32_t key; bool own; size_t bytes; } Found;        // own: of the project
typedef struct {
    char     name[ASSET_NAME];
    uint32_t key;                                // hash_name of it
    bool     own, plays;                         // plays: the mixer knows it
    size_t   at, bytes;                          // its file in the pool; no bytes = none
} Entry;

struct SoundBank {
    Log        *log;
    char        project[SOUND_PATH];             // ends with '/'
    Entry       entries[MAX_SOUNDS];
    uint32_t    count;
    struct { uint16_t entry; bool own; } watched[WATCHED];                    // file n of the watcher
    uint32_t    watched_count;
    Arena       watch_arena;                     // the paths, and room for the file that is being read
    Watcher    *watcher;
    uint8_t    *pool;
    size_t      pool_bytes;
    // One change at a time. First the new samples wait for a place in the queue of the mixer, then the old ones until it let go of them.
    struct { bool on, sent; uint32_t entry, ticket; size_t at, bytes; } change;               // at, bytes: of the samples that wait
    int32_t     list_request;                    // -1 = none
    uint64_t    listed_ns;
    char        list[LIST_BYTES];
    uint32_t    said[SAID], said_count;
    bool        news;                            // there are names that the session does not know
    uint32_t    music;                           // what the mixer was told last
    float       music_volume;
};

static bool join(char *to, size_t cap, const char *const *parts, uint32_t count) {
    size_t used = 0;
    for (uint32_t i = 0; i < count; i++) {
        const size_t n = strlen(parts[i]);
        if (n >= cap - used) return false;
        memcpy(to + used, parts[i], n);
        used += n;
    }
    to[used] = 0;
    return true;
}
#define JOIN(to, ...) join(to, sizeof(to), (const char *const[]){__VA_ARGS__}, sizeof((const char *const[]){__VA_ARGS__}) / sizeof(char *))
#define SAY(log, ...) do { char line[2 * SOUND_PATH]; if (log && JOIN(line, "qge: ", __VA_ARGS__)) log(line); } while (0)

static const char *slash(const char *folder) { const size_t n = strlen(folder); return n && folder[n - 1] != '/' && folder[n - 1] != '\\' ? "/" : ""; }

static char *put_line(char *to, const char *name) {
    const size_t n = strlen(name);
    memcpy(to, name, n);
    to[n] = '\n';
    to[n + 1] = 0;
    return to + n + 1;
}
// Cuts the next name out of a list, without its ending. False: that was the last one.
static bool next_name(const char **at, const char **name, size_t *bytes, size_t ending) {
    const char *end = strchr(*at, '\n');
    if (!end) return false;
    *name = *at;
    *bytes = (size_t)(end - *at) - ending;       // the list has only names that end so
    *at = end + 1;
    return true;
}

// ---- which ones there are ----
static bool folder_of(char path[SOUND_PATH], const char *project, bool own) {
    const char *const parts[] = {own ? project : plat_exe_folder(), own ? slash(project) : "", own ? ".qge/cooked/sounds" : "assets/sounds"};
    return join(path, SOUND_PATH, parts, 3);
}

typedef struct { Found *found; uint32_t count; size_t total; Log *log; } Survey;
static void look_into(Survey *s, const char *project, bool own) {
    static char list[LIST_BYTES];                // main thread, loading time
    char folder[SOUND_PATH], path[SOUND_PATH];
    if (!folder_of(folder, project, own) || plat_list_files(folder, ENDING, list, sizeof list) < 0) return;
    const char *at = list, *name;
    for (size_t bytes; next_name(&at, &name, &bytes, sizeof ENDING - 1);) {
        Found f = {.own = own};
        if (bytes == 0 || bytes >= sizeof f.name) { SAY(s->log, "there is a sound with a name of more than 63 letters, and it is left out"); continue; }
        memcpy(f.name, name, bytes);
        f.key = hash_name(f.name);
        const int64_t size = JOIN(path, folder, "/", f.name, ENDING) ? plat_file_size(path) : -1;
        if (size <= 0) continue;
        f.bytes = (size_t)size;
        uint32_t same = 0;
        while (same < s->count && s->found[same].key != f.key) same++;
        const size_t before = same < s->count ? s->found[same].bytes : 0;
        if (f.bytes > (size_t)LONGEST_MINUTES * 60 * SECOND_BYTES + HEAD_BYTES) SAY(s->log, "the sound '", f.name, "' is longer than ten minutes, and it is left out");
        else if (s->total - before + f.bytes > (size_t)SOUND_MINUTES * 60 * SECOND_BYTES) SAY(s->log, "all sounds together are longer than 20 minutes, and '", f.name, "' is left out");
        else if (same < s->count && strcmp(s->found[same].name, f.name) != 0) SAY(s->log, "the sounds '", f.name, "' and '", s->found[same].name, "' cannot be told apart. Give one of them another name");
        else if (same == MAX_SOUNDS) SAY(s->log, "there are more than 256 sounds, and '", f.name, "' is left out");
        else {
            s->found[same] = f;
            s->total += f.bytes - before;
            if (same == s->count) s->count++;
        }
    }
}

static void look_for_uncooked(const char *project, Log *log) {
    static const char *const ENDINGS[2] = {".wav", ".ogg"};      // as tools/cook/cook.cpp
    static char list[LIST_BYTES];
    char path[SOUND_PATH];
    for (int i = 0; i < 2; i++) {
        if (!JOIN(path, project, slash(project), "assets/sounds") || plat_list_files(path, ENDINGS[i], list, sizeof list) < 0) continue;
        const char *at = list, *name;
        for (size_t bytes; next_name(&at, &name, &bytes, strlen(ENDINGS[i]));) {
            char kept[ASSET_NAME] = {0};
            if (bytes >= sizeof kept) continue;                  // cook says something about this one
            memcpy(kept, name, bytes);
            if (JOIN(path, project, slash(project), ".qge/cooked/sounds/", kept, ENDING) && plat_file_size(path) < 0)
                SAY(log, "assets/sounds/", kept, ENDINGS[i], " is not cooked yet, so nobody can hear it. The editor and `qge check` do that");
        }
    }
}

static Survey survey(const char *project, Found found[MAX_SOUNDS], Log *log) {
    Survey s = {.found = found, .log = log};
    look_into(&s, project, false);                               // first, so that no crowd of others pushes these out
    look_into(&s, project, true);
    for (uint32_t i = 1; i < s.count; i++) {                     // by name
        const Found f = found[i];
        uint32_t k = i;
        for (; k > 0 && strcmp(found[k - 1].name, f.name) > 0; k--) found[k] = found[k - 1];
        found[k] = f;
    }
    if (log) look_for_uncooked(project, log);
    return s;
}
static Found found_now[MAX_SOUNDS];                              // main thread, loading time

uint32_t sounds_names(const char *project, char names[SOUND_NAMES_BYTES], Log *log) {
    const Survey s = survey(project, found_now, log);
    names[0] = 0;
    for (uint32_t i = 0; i < s.count; i++) names = put_line(names, found_now[i].name);
    return s.count;
}

// ---- the pool ----
static size_t largest(const Survey *s) {
    size_t most = 0;
    for (uint32_t i = 0; i < s->count; i++) most = s->found[i].bytes > most ? s->found[i].bytes : most;
    return most;
}
static size_t in_pool(size_t bytes) { return (bytes + BLOB_ALIGN - 1) / BLOB_ALIGN * BLOB_ALIGN; }
static size_t pool_bytes(const Survey *s) { return s->total + s->count * BLOB_ALIGN + (2 * largest(s) > SPARE ? 2 * largest(s) : SPARE); }
static size_t watch_bytes(const Survey *s) { return 2 * largest(s) + SPARE + 256 * 1024; }     // the watcher takes twice the size of the file that it reads, and the largest one comes first
size_t sounds_bytes(const char *project) {
    const Survey s = survey(project, found_now, NULL);
    return sizeof(SoundBank) + pool_bytes(&s) + watch_bytes(&s) + 1024;
}

// The first gap that is large enough, or SIZE_MAX. Only while no change is on its way: then every byte in use belongs to an entry.
static size_t find_room(const SoundBank *b, size_t bytes) {
    assert(!b->change.on);
    size_t at = 0;
    for (bool moved = true; moved;) {
        moved = false;
        for (uint32_t i = 0; i < b->count; i++) {
            const Entry *e = &b->entries[i];
            if (!e->bytes || e->at >= at + bytes || e->at + in_pool(e->bytes) <= at) continue;
            at = e->at + in_pool(e->bytes);
            moved = true;
        }
    }
    return at <= b->pool_bytes && bytes <= b->pool_bytes - at ? at : SIZE_MAX;
}

static const int16_t *samples_at(const SoundBank *b, size_t at, uint32_t *frames) {            // of a blob that was checked
    BlobHeader h;
    SoundBlob sound;
    memcpy(&h, b->pool + at, sizeof h);
    memcpy(&sound, b->pool + at + sizeof h, sizeof sound);
    *frames = sound.frames;
    return (const int16_t *)(const void *)(b->pool + at + h.gpu_offset);
}

static bool first_time(SoundBank *b, const char *what, const char *name) {
    const uint32_t key = hash_name(name) * 31 + hash_name(what);
    for (uint32_t i = 0; i < b->said_count; i++)
        if (b->said[i] == key) return false;
    if (b->said_count == SAID) return false;
    b->said[b->said_count++] = key;
    return true;
}

static void no_room(SoundBank *b, const char *name) {
    if (first_time(b, "room", name)) SAY(b->log, "there is no room for the new '", name, "' while the game runs. Start it again, and no sound may be longer than ten minutes");
}

// A new file for the pool, there already or still in `from`. The samples go to the mixer now, or wait in b->change.
static void take(SoundBank *b, uint32_t entry, const void *blob, size_t bytes, bool own) {
    Entry *e = &b->entries[entry];
    if (!own && e->own) return;                                  // the engine's file changed, and the project has one of its own
    if (!blob_valid(blob, bytes, BLOB_SOUND)) {
        SAY(b->log, "the sound '", e->name, "' cannot be used: it is damaged, or cooked by another version of QGE");
        return;
    }
    const bool there = (const uint8_t *)blob >= b->pool && (const uint8_t *)blob < b->pool + b->pool_bytes;
    const size_t at = there ? (size_t)((const uint8_t *)blob - b->pool) : find_room(b, bytes);
    if (at == SIZE_MAX || bytes > (size_t)LONGEST_MINUTES * 60 * SECOND_BYTES + HEAD_BYTES) {
        no_room(b, e->name);
        return;
    }
    if (!there) memcpy(b->pool + at, blob, bytes);
    e->own = own;
    if (e->plays) {
        b->change.on = true, b->change.sent = false, b->change.entry = entry, b->change.at = at, b->change.bytes = bytes;
        return;
    }
    uint32_t frames;
    const int16_t *samples = samples_at(b, at, &frames);
    e->plays = audio_add_sound(e->key, samples, frames);
    if (!e->plays) { SAY(b->log, "the sound '", e->name, "' cannot be used: ", plat_error()); return; }
    e->at = at, e->bytes = bytes;
    if (b->music == e->key) b->music = 0;                        // it was asked for before it was there: it begins now
    b->news = true;
}

static void go_on_changing(SoundBank *b) {
    Entry *e = &b->entries[b->change.entry];
    if (!b->change.sent) {
        uint32_t frames;
        const int16_t *samples = samples_at(b, b->change.at, &frames);
        b->change.ticket = audio_change_sound(e->key, samples, frames);
        if (!b->change.ticket) return;                           // the queue is full: again in the next frame
        const size_t old_at = e->at, old_bytes = e->bytes;
        e->at = b->change.at, e->bytes = b->change.bytes;
        b->change.at = old_at, b->change.bytes = old_bytes;
        b->change.sent = true;
    }
    if (audio_done(b->change.ticket)) b->change.on = false;      // from here on there is room where the old samples were
}

// ---- loading ----
static uint32_t add_entry(SoundBank *b, const char *name, bool own) {
    b->entries[b->count] = (Entry){.key = hash_name(name), .own = own};
    memcpy(b->entries[b->count].name, name, strlen(name));
    return b->count++;
}
static void watch(SoundBank *b, uint32_t entry, bool own, const void *content, size_t bytes) {
    char folder[SOUND_PATH], path[SOUND_PATH];
    if (b->watched_count == WATCHED || !folder_of(folder, b->project, own) || !JOIN(path, folder, "/", b->entries[entry].name, ENDING)) return;
    if (watcher_add_loaded(b->watcher, path, content, bytes) < 0) return;
    b->watched[b->watched_count].entry = (uint16_t)entry;
    b->watched[b->watched_count++].own = own;
}

static void load(SoundBank *b, const Found *f) {
    char folder[SOUND_PATH], path[SOUND_PATH];
    const uint32_t entry = add_entry(b, f->name, f->own);
    const size_t at = find_room(b, f->bytes);
    int64_t got = -1;
    if (at != SIZE_MAX && folder_of(folder, b->project, f->own) && JOIN(path, folder, "/", f->name, ENDING)) got = plat_read_file(path, b->pool + at, f->bytes);
    if (got < 0) SAY(b->log, "the sound '", f->name, "' cannot be read");
    else take(b, entry, b->pool + at, (size_t)got, f->own);
    watch(b, entry, f->own, got < 0 ? NULL : b->pool + at, got < 0 ? 0 : (size_t)got);
}

SoundBank *sounds_open(Arena *a, const char *project, Log *log) {
    const Survey s = survey(project, found_now, log);
    SoundBank *b = arena_push_zero(a, sizeof *b, 16);
    if (!b || !JOIN(b->project, project, slash(project))) return NULL;
    b->log = log;
    b->list_request = -1;
    b->news = true;
    b->pool_bytes = pool_bytes(&s);
    b->pool = arena_push(a, b->pool_bytes, BLOB_ALIGN);
    void *watching = arena_push(a, watch_bytes(&s), 16);
    if (!b->pool || !watching) return NULL;
    b->watch_arena = arena_make(watching, watch_bytes(&s));
    b->watcher = watcher_create(&b->watch_arena, WATCHED);
    if (!b->watcher) return NULL;
    uint32_t first = 0;                                          // the largest one: see watch_bytes
    for (uint32_t i = 0; i < s.count; i++) first = s.found[i].bytes > s.found[first].bytes ? i : first;
    if (s.count) load(b, &s.found[first]);
    for (uint32_t i = 0; i < s.count; i++)
        if (i != first) load(b, &s.found[i]);
    return b;
}
uint32_t sounds_count(const SoundBank *b) {
    uint32_t count = 0;
    for (uint32_t i = 0; i < b->count; i++) count += b->entries[i].plays;
    return count;
}

// A file that was not there before. The watcher reads it, and then it is a change like any other.
static void new_files(SoundBank *b) {
    const char *at = b->list, *name;
    for (size_t bytes; next_name(&at, &name, &bytes, sizeof ENDING - 1);) {
        char kept[ASSET_NAME] = {0};
        if (bytes == 0 || bytes >= sizeof kept) continue;
        memcpy(kept, name, bytes);
        const uint32_t key = hash_name(kept);
        uint32_t entry = 0, known = 0;
        while (entry < b->count && b->entries[entry].key != key) entry++;
        while (known < b->watched_count && !(b->watched[known].entry == entry && b->watched[known].own)) known++;
        if (known < b->watched_count) continue;
        if (entry == MAX_SOUNDS) {
            if (first_time(b, "count", kept)) SAY(b->log, "there are more than 256 sounds, and '", kept, "' is left out");
            continue;
        }
        watch(b, entry < b->count ? entry : add_entry(b, kept, false), true, NULL, 0);
    }
}

void sounds_update(SoundBank *b) {
    const uint64_t now = plat_now_ns();
    int32_t changed;
    if (b->change.on) go_on_changing(b);
    else if (watcher_poll(b->watcher, now, &changed, 1)) {
        size_t bytes;
        const void *blob = watcher_content(b->watcher, &bytes);
        take(b, b->watched[changed].entry, blob, bytes, b->watched[changed].own);
    }
    const int32_t refused = watcher_refused(b->watcher);
    if (refused >= 0) no_room(b, b->entries[b->watched[refused].entry].name);
    if (b->list_request >= 0) {
        const FileState state = plat_file_poll(b->list_request).state;
        if (state == FILE_PENDING) return;
        b->list_request = -1;
        if (state == FILE_DONE) new_files(b);
    } else if (now - b->listed_ns >= LIST_EVERY_NS) {
        char folder[SOUND_PATH];
        b->listed_ns = now;
        if (folder_of(folder, b->project, true)) b->list_request = plat_file_list(folder, ENDING, b->list, sizeof b->list);
    }
}

// ---- what a session wants to be heard ----
// Somebody stands where the camera looks and turns with it.
static void from_its_place(const World *w, const Heard *h, AudioPlay *play) {
    const Camera3D c = room_camera(w, 1, CANVAS_W, CANVAS_H);
    const float dx = h->x - c.at[0], dz = h->z - c.at[2], right = dx * eng_cosf(c.turn) - dz * eng_sinf(c.turn), far = (dx * dx + dz * dz) / (12.0f * 12.0f);
    const float half = (c.angle > 0 ? c.distance * eng_sinf(c.angle / 2) / eng_cosf(c.angle / 2) : c.height / 2) * CANVAS_W / CANVAS_H;       // of the picture, in metres
    const float side = half > 0 ? right / half : 0;
    play->side = 0.8f * (side < -1 ? -1 : side > 1 ? 1 : side);  // at the edge the other ear still hears a fifth
    play->volume /= 1 + far;                                     // half as loud 12 metres away
    if (play->volume < 0.01f) play->volume = 0;                  // and nothing beyond 120
}

uint32_t session_take_plays(Session *s, AudioPlay *plays, uint32_t cap) {
    const uint32_t n = s->sound_count < cap ? s->sound_count : cap;
    for (uint32_t i = 0; i < n; i++) {
        const Heard *h = &s->sounds[i];
        plays[i] = (AudioPlay){.name = h->name, .volume = h->volume, .pitch = h->pitch, .vary = h->vary};
        if (h->placed) from_its_place(&s->world, h, &plays[i]);
    }
    s->sound_count = s->sounds_before = 0;
    return n;
}

void sounds_hear(SoundBank *b, Session *s) {
    enum { MUSIC_ENDS = 30 };                                    // ticks, when no game runs any more
    float volume = 0;
    uint32_t fade = MUSIC_ENDS, music = 0;
    if (s) {
        if (b->news || !s->knows_sounds) {
            static char names[SOUND_NAMES_BYTES];
            char *to = names;
            *to = 0;
            for (uint32_t i = 0; i < b->count; i++)
                if (b->entries[i].plays) to = put_line(to, b->entries[i].name);
            session_set_sounds(s, names);
            b->news = false;
        }
        AudioPlay plays[SOUND_QUEUE];
        const uint32_t count = session_take_plays(s, plays, SOUND_QUEUE);
        for (uint32_t i = 0; i < count; i++) audio_play_with(&plays[i]);
        const char *name = session_music(s, &volume, &fade);
        music = name[0] ? hash_name(name) : 0;
    }
    if ((music != b->music || volume != b->music_volume) && audio_music(music, volume, fade)) b->music = music, b->music_volume = volume;
}
