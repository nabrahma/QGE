#include "assets/assets.h"
#include "assets/watch.h"
#include "base/test.h"
#include "platform/platform.h"
#include <time.h>

static size_t round_up(size_t n) { return (n + BLOB_ALIGN - 1) / BLOB_ALIGN * BLOB_ALIGN; }

// What tools/cook/cook.cpp does, written a second time.
static size_t make_blob(uint8_t *out, BlobType type, const void *cpu, size_t cpu_bytes, const void *gpu, size_t gpu_bytes) {
    size_t gpu_at = round_up(sizeof(BlobHeader) + cpu_bytes);
    memset(out, 0, gpu_at);
    memcpy(out + sizeof(BlobHeader), cpu, cpu_bytes);
    if (gpu_bytes) memcpy(out + gpu_at, gpu, gpu_bytes);
    BlobHeader h = {.magic = BLOB_MAGIC, .type = (uint32_t)type, .version = BLOB_VERSION, .total_size = (uint32_t)(gpu_at + gpu_bytes),
                    .cpu_size = (uint32_t)cpu_bytes, .gpu_offset = (uint32_t)gpu_at, .gpu_size = (uint32_t)gpu_bytes};
    h.content_hash = hash_bytes(HASH_START, out + sizeof h, h.total_size - sizeof h);
    memcpy(out, &h, sizeof h);
    return h.total_size;
}
static size_t make_sound(uint8_t *out, uint32_t frames, int16_t first) {
    static int16_t samples[65536];
    for (uint32_t i = 0; i < frames; i++) samples[i] = (int16_t)(first + (int32_t)i);
    return make_blob(out, BLOB_SOUND, &(SoundBlob){frames, 48000, 1, 0}, sizeof(SoundBlob), samples, frames * 2);
}
static size_t make_image(uint8_t *out, uint32_t w, uint32_t h) {
    static uint8_t pixels[64 * 64 * 4];
    for (size_t i = 0; i < sizeof pixels; i++) pixels[i] = (uint8_t)(i * 7);
    return make_blob(out, BLOB_IMAGE, &(ImageBlob){w, h, 1, 1, 0}, sizeof(ImageBlob), pixels, (size_t)w * h * 4);
}
typedef struct { uint32_t count; Rel names; Rel none; } FontLike;   // offsets inside a blob, as fonts use them
static size_t make_font_like(uint8_t *out) {
    struct { FontLike head; char names[12]; } cpu = {.head = {.count = 3}, .names = "Noto Sans"};
    cpu.head.names = (Rel)((char *)cpu.names - (char *)&cpu.head.names);
    return make_blob(out, BLOB_FONT, &cpu, sizeof cpu, "atlas", 5);
}

TEST(assets_blobs_load_at_any_address) {
    static uint8_t blob[8192], block[8192 + 64 * 1024];
    Pcg32 r;
    pcg32_seed(&r, 1, 1);
    uint64_t digest = HASH_START;
    for (int type = BLOB_FONT; type <= BLOB_SOUND; type++) {
        size_t bytes = type == BLOB_FONT ? make_font_like(blob) : type == BLOB_IMAGE ? make_image(blob, 9, 5) : make_sound(blob, 1001, -300);
        digest = hash_bytes(digest, blob, bytes);
        for (int i = 0; i < 16; i++) {
            uint8_t *at = block + (-(uintptr_t)block & 15) + 16 * (size_t)pcg32_below(&r, 4000);
            memcpy(at, blob, bytes);
            CHECK(blob_valid(at, bytes, (BlobType)type));
            for (int other = BLOB_FONT; other <= BLOB_SOUND; other++) CHECK_EQ(blob_valid(at, bytes, (BlobType)other), other == type);
            const BlobHeader *h = (const BlobHeader *)at;
            CHECK((uintptr_t)(at + h->gpu_offset) % BLOB_ALIGN == 0);
            if (type == BLOB_FONT) {
                const FontLike *font = (const FontLike *)(h + 1);
                CHECK(strcmp(rel_get(&font->names), "Noto Sans") == 0 && rel_get(&font->none) == NULL);
            } else if (type == BLOB_SOUND) {
                CHECK_EQ(((const int16_t *)(at + h->gpu_offset))[1000], 700);
            } else {
                CHECK_EQ(at[h->gpu_offset + 9 * 5 * 4 - 1], (uint8_t)(179 * 7));
            }
        }
    }
    test_digest("assets_blobs", digest);
}

TEST(assets_blob_damage_is_found) {
    static uint8_t blob[4096], copy[4096];
    size_t bytes = make_image(blob, 9, 5);
    CHECK(!blob_valid(NULL, 100, BLOB_IMAGE));
    for (size_t i = 0; i < bytes; i++) CHECK(!blob_valid(blob, i, BLOB_IMAGE));
    CHECK(!blob_valid(blob, bytes + 1, BLOB_IMAGE));
    for (size_t bit = 0; bit < bytes * 8; bit++) {
        blob[bit / 8] ^= (uint8_t)(1u << (bit % 8));
        CHECK(!blob_valid(blob, bytes, BLOB_IMAGE));
        blob[bit / 8] ^= (uint8_t)(1u << (bit % 8));
    }
    CHECK(blob_valid(blob, bytes, BLOB_IMAGE));

    // Sizes that do not belong together, with a correct hash.
    static const ImageBlob images[] = {{0, 5, 1, 1, 0}, {9, 0, 1, 1, 0}, {9, 6, 1, 1, 0}, {45, 1, 1, 1, 0}, {0x40000009u, 5, 1, 1, 0}, {UINT32_MAX, UINT32_MAX, 1, 1, 0}, {16385, 1, 1, 1, 0},
                                       {9, 5, 3, 5, 0}, {9, 5, 0, 1, 0}, {9, 5, 1, 0, 0}, {9, 5, 2, 1, 0}, {9, 5, 1, 2, 0}, {9, 5, 18, 1, 0}, {9, 5, UINT32_MAX, 1, 0}, {9, 5, 1, 1, 1}, {9, 5, 1, 1, 2}};
    for (size_t i = 0; i < sizeof images / sizeof *images; i++) {
        bytes = make_blob(copy, BLOB_IMAGE, &images[i], sizeof(ImageBlob), blob, 9 * 5 * 4);
        CHECK_EQ(blob_valid(copy, bytes, BLOB_IMAGE), i == 3 || i == 7);   // 45 x 1 has as many pixels, and 3 by 5 pictures fit
    }
    CHECK_EQ(packed_bytes(9, 5), (6 + 1 + 1) * 16);           // 9 x 5, 4 x 2, 2 x 1
    CHECK(packed_bytes(1, 1) == 16 && packed_bytes(1, 64) == 16 * 16 && packed_levels(1, 64) == 1 && packed_bytes(256, 256) == (4096 + 1024 + 256 + 64 + 16 + 4 + 1 + 1 + 1) * 16);
    static uint8_t both[9 * 5 * 4 + 8 * 16];
    bytes = make_blob(copy, BLOB_IMAGE, &(ImageBlob){9, 5, 1, 1, 1}, sizeof(ImageBlob), both, sizeof both);
    CHECK(blob_valid(copy, bytes, BLOB_IMAGE));
    static const SoundBlob sounds[] = {{0, 48000, 1, 0}, {10, 44100, 1, 0}, {9, 48000, 1, 0}, {0x80000005u, 48000, 1, 0}, {10, 48000, 0, 0}, {5, 48000, 3, 0}, {10, 48000, 1, 1}, {10, 48000, 1, 2}, {5, 48000, 2, 0}, {10, 48000, 1, 0}};
    for (size_t i = 0; i < sizeof sounds / sizeof *sounds; i++) {
        bytes = make_blob(copy, BLOB_SOUND, &sounds[i], sizeof(SoundBlob), blob, 20);
        CHECK_EQ(blob_valid(copy, bytes, BLOB_SOUND), i >= 8);
    }
    bytes = make_blob(copy, BLOB_IMAGE, blob, 0, blob, 16);
    CHECK(!blob_valid(copy, bytes, BLOB_IMAGE) && !blob_valid(copy, bytes, BLOB_FONT));
}

// ---- files. Two builds may test in the same folder at once, so every run has its own names. ----
static const char *file_name(const char *name) {   // valid until the next but three call
    static char names[4][64];
    static unsigned next, run;
    if (!run) {
        struct timespec t;
        timespec_get(&t, TIME_UTC);
        run = (unsigned)t.tv_nsec / 100 | 1;
    }
    char *out = names[next++ % 4];
    snprintf(out, sizeof names[0], "assets_test_%u_%s", run, name);
    return out;
}
static const char *file_path(const char *name) {
    static char paths[4][96];
    static unsigned next;
    char *out = paths[next++ % 4];
    snprintf(out, sizeof paths[0], "build/%s", file_name(name));
    return out;
}
static bool write_in_place(const char *path, const void *data, size_t bytes) {   // as many editors save
    FILE *f = fopen(path, "wb");
    if (!f) return false;
    bool ok = fwrite(data, 1, bytes, f) == bytes;
    return fclose(f) == 0 && ok;
}

static bool save_file(bool in_place, const char *path, const void *data, size_t bytes) {   // on Windows a virus scanner may hold a fresh file
    for (int tries = 0; tries < 100; tries++, plat_sleep_ns(5000000))
        if (in_place ? write_in_place(path, data, bytes) : plat_write_file(path, data, bytes)) return true;
    return false;
}

static uint32_t update_for(uint32_t ms) {   // frames of the running game
    uint32_t changed = 0;
    for (uint64_t end = plat_now_ns() + ms * 1000000ull; plat_now_ns() < end; plat_sleep_ns(1000000)) changed += assets_update();
    return changed;
}
static uint32_t update_until_change(void) {
    for (uint64_t end = plat_now_ns() + 3000000000ull; plat_now_ns() < end; plat_sleep_ns(1000000)) {
        uint32_t changed = assets_update();
        if (changed) return changed;
    }
    return 0;
}
static uint32_t update_until_refused(void) {   // a file that a virus scanner still holds is read one look later, so no fixed time is right
    for (uint64_t end = plat_now_ns() + 3000000000ull; plat_now_ns() < end; plat_sleep_ns(1000000)) {
        uint32_t changed = assets_update();
        if (changed || assets_error()[0]) return changed;
    }
    return 0;
}
static int32_t sound_frames(Handle h) {
    const uint8_t *blob = asset_get(h, NULL);
    return blob ? (int32_t)((const SoundBlob *)(blob + sizeof(BlobHeader)))->frames : -1;
}

TEST(assets_swap_when_a_file_changes) {
    CHECK(plat_init(PLAT_NULL, "test", 1, 1, true));                 // the file thread
    static uint8_t memory[1024 * 1024], blob[160 * 1024];
    Arena level = arena_make(memory, sizeof memory);
    char ring[64], ring_path[96];
    snprintf(ring, sizeof ring, "%s", file_name("ring"));
    snprintf(ring_path, sizeof ring_path, "%s", file_path("ring.blob"));
    CHECK(assets_init(&level, "build/"));   // the slash at the end does not matter
    CHECK_EQ(asset_load(ring, BLOB_SOUND), 0);
    CHECK(strstr(assets_error(), "there is no such file") != NULL);
    CHECK(save_file(true, ring_path, "QGEB but not really", 19));
    size_t empty = level.pos;
    CHECK_EQ(asset_load(ring, BLOB_SOUND), 0);
    CHECK(strstr(assets_error(), "damaged") != NULL);
    CHECK_EQ(level.pos, empty);

    size_t bytes = make_sound(blob, 100, 0), loaded;
    CHECK(save_file(false, ring_path, blob, bytes));
    CHECK_EQ(asset_load(ring, BLOB_IMAGE), 0);
    Handle h = asset_load(ring, BLOB_SOUND);
    CHECK(h != 0 && assets_error()[0] == 0);
    CHECK_EQ(asset_load(ring, BLOB_SOUND), h);
    CHECK_EQ(asset_load(ring, BLOB_IMAGE), 0);
    const void *old = asset_get(h, &loaded);
    CHECK((uintptr_t)old % BLOB_ALIGN == 0 && loaded == bytes && memcmp(old, blob, bytes) == 0);
    CHECK(!asset_changed(h));
    CHECK_EQ(asset_get(h + 1, NULL) == NULL, true);
    CHECK_EQ(asset_get(0, NULL) == NULL, true);

    CHECK_EQ(update_for(200), 0);                                   // nothing happened
    CHECK(save_file(false, ring_path, blob, bytes));                 // the time changes, the content does not
    CHECK_EQ(update_for(200), 0);
    make_sound(blob, 100, 1);                                       // the same size
    CHECK(save_file(false, ring_path, blob, bytes));
    CHECK_EQ(update_until_change(), 1);
    CHECK(asset_changed(h));
    CHECK(asset_get(h, NULL) != old && memcmp(asset_get(h, NULL), blob, bytes) == 0);
    CHECK_EQ(sound_frames(h), 100);
    CHECK_EQ(update_for(20), 0);
    CHECK(!asset_changed(h));

    CHECK(save_file(true, ring_path, blob, bytes - 1));              // damaged: the last good version stays
    CHECK_EQ(update_until_refused(), 0);
    CHECK(strstr(assets_error(), "the old one stays") != NULL);
    CHECK_EQ(update_for(200), 0);                                   // and it is not taken at a second look
    CHECK_EQ(sound_frames(h), 100);
    CHECK_EQ(remove(ring_path), 0);
    CHECK_EQ(update_for(200), 0);
    bytes = make_sound(blob, 50000, 5);                             // larger than the block, and than the watcher's buffer
    CHECK(save_file(true, ring_path, blob, bytes));
    CHECK_EQ(update_until_change(), 1);
    CHECK_EQ(sound_frames(h), 50000);
    CHECK(assets_error()[0] == 0);
    size_t room = level.pos;
    for (int i = 0; i < 4; i++) {                                   // from now on both blocks are large enough
        bytes = make_sound(blob, 40000, (int16_t)i);
        CHECK(save_file(true, ring_path, blob, bytes));
        CHECK_EQ(update_until_change(), 1);
        if (i == 0) room = level.pos;
    }
    CHECK_EQ(level.pos, room);

    arena_pop_to(&level, 0);
    CHECK(assets_init(&level, "build"));
    CHECK(asset_get(h, NULL) == NULL);                              // handles from before are not valid again
    CHECK(asset_load(ring, BLOB_SOUND) != 0);
    remove(ring_path);
    static uint8_t little[1024];
    Arena small = arena_make(little, sizeof little);
    CHECK(!assets_init(&small, "build"));
    plat_shutdown();
}

// Writes files in every way and order. After each round the watcher must know what a full rescan finds.
TEST(assets_watcher_matches_rescan) {
    CHECK(plat_init(PLAT_NULL, "test", 1, 1, true));                 // the file thread
    bool full = test_option("assets_full", 0) != 0;
    enum { FILES = 100, BYTES = 40 };
    uint32_t rounds = full ? 100 : 5, writes = full ? 100 : 50;
    static uint8_t memory[1024 * 1024];
    static char paths[FILES][96];
    static uint64_t known[FILES];                                   // what the watcher has told us
    Arena level = arena_make(memory, sizeof memory);
    Watcher *w = watcher_create(&level, FILES);
    CHECK(w != NULL);
    for (int i = 0; i < FILES; i++) {
        char name[32];
        snprintf(name, sizeof name, "watch_%d", i);
        snprintf(paths[i], sizeof paths[i], "%s", file_path(name));
        bool there = i % 4 != 0;                                    // the others appear later
        if (there) CHECK(write_in_place(paths[i], name, strlen(name)));
        known[i] = there ? hash_bytes(HASH_START, name, strlen(name)) : 0;
        CHECK_EQ(watcher_add(w, paths[i]), i);
    }
    CHECK_EQ(watcher_add(w, "one too many"), -1);
    Pcg32 r;
    pcg32_seed(&r, 3, 3);
    uint64_t now = 1;
    uint32_t reports = 0, false_reports = 0, wrong = 0;
    for (uint32_t round = 0; round < rounds; round++) {
        plat_sleep_ns(20000000);                                    // past one step of the file system's clock
        for (uint32_t step = 0; step < writes || step < writes + 3; step++) {
            if (step < writes) {
                const char *path = paths[pcg32_below(&r, FILES)];
                char data[BYTES];
                memset(data, 'a' + (int)pcg32_below(&r, 3), sizeof data);   // few contents, so some writes change nothing
                size_t bytes = pcg32_below(&r, 4) == 0 ? 1 + pcg32_below(&r, BYTES) : BYTES;
                uint32_t how = pcg32_below(&r, 10);
                if (how == 0) remove(path);
                else CHECK(save_file(how >= 5, path, data, bytes));
            } else {
                now += 100000000;                                   // three quiet sweeps
            }
            for (bool settled = step < writes; ;) {                 // one look between two writes, then until the sweep is over
                int32_t changed;
                if (watcher_poll(w, now, &changed, 1)) {
                    size_t bytes;
                    const void *content = watcher_content(w, &bytes);
                    uint64_t hash = hash_bytes(HASH_START, content, bytes);
                    false_reports += hash == known[changed];
                    known[changed] = hash;
                    reports++;
                }
                if (settled || watcher_idle(w)) break;
            }
        }
        for (int i = 0; i < FILES; i++) {                           // the slow reference
            char data[BYTES];
            int64_t bytes = plat_read_file(paths[i], data, sizeof data);
            if (bytes >= 0) wrong += hash_bytes(HASH_START, data, (size_t)bytes) != known[i];
        }
    }
    CHECK_EQ(wrong, 0);
    CHECK_EQ(false_reports, 0);
    CHECK(reports > rounds * 10);
    if (full) printf("  %u writes to %d files, %u changes reported, %u missed, %u false\n", rounds * writes, FILES, reports, wrong, false_reports);
    for (int i = 0; i < FILES; i++) remove(paths[i]);
    plat_shutdown();
}

// Two writes of the same size within one step of the file system's clock leave the same size and time.
TEST(assets_watcher_sees_a_quick_second_write) {
    CHECK(plat_init(PLAT_NULL, "test", 1, 1, true));                 // the file thread
    static uint8_t memory[256 * 1024];
    Arena level = arena_make(memory, sizeof memory);
    Watcher *w = watcher_create(&level, 1);
    char path[96];
    snprintf(path, sizeof path, "%s", file_path("quick"));
    CHECK(save_file(true, path, "0000", 4));
    CHECK_EQ(watcher_add(w, path), 0);
    uint64_t now = 1;
    uint32_t missed = 0;
    for (int i = 1; i <= 25; i++) {
        char data[8], last[5] = "";
        plat_sleep_ns(20000000);   // the sweeps below are 100 ms apart only in name; without this, rounds could share a step too
        for (int write = 0; write < 2; write++) {
            snprintf(data, sizeof data, "%d%03d", write, i);
            CHECK(save_file(true, path, data, 4));
            for (int sweep = 0; sweep < (write ? 3 : 1); sweep++) {   // the second write follows as soon as the first is read
                now += 100000000;
                do {
                    int32_t changed;
                    size_t bytes;
                    if (watcher_poll(w, now, &changed, 1)) memcpy(last, watcher_content(w, &bytes), 4);
                } while (!watcher_idle(w));
            }
        }
        missed += strcmp(last, data) != 0;
    }
    CHECK_EQ(missed, 0);
    remove(path);
    plat_shutdown();
}

// ./check cook runs this on the real build/assets.
TEST(assets_cooked_sounds_load) {
    if (!test_option("cooked", 0)) return;
    static uint8_t memory[8 * 1024 * 1024];
    static const char *const names[] = {"sounds/paper", "sounds/stamp", "sounds/ring"};
    Arena level = arena_make(memory, sizeof memory);
    CHECK(assets_init(&level, "build/assets/"));
    for (int i = 0; i < 3; i++) {
        Handle h = asset_load(names[i], BLOB_SOUND);
        if (!h) printf("  %s\n", assets_error());
        CHECK(sound_frames(h) > 1000);
    }
}
