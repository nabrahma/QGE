// Live reload when the files are packed into the program: the pack never changes, but a file that somebody puts next to the
// program takes over, and when it goes away the packed one is back.
#include "assets/assets.h"
#include "assets/watch.h"
#include "base/test.h"
#include "platform/internal.h"
#include "platform/pack.h"
#include <SDL3/SDL.h>
#include <stdio.h>

static size_t make_sound(uint8_t *out, uint32_t frames) {
    size_t gpu_at = (sizeof(BlobHeader) + sizeof(SoundBlob) + BLOB_ALIGN - 1) / BLOB_ALIGN * BLOB_ALIGN, total = gpu_at + frames * 2;
    memset(out, 0, total);
    memcpy(out + sizeof(BlobHeader), &(SoundBlob){frames, 48000, 1, 0}, sizeof(SoundBlob));
    BlobHeader h = {.magic = BLOB_MAGIC, .type = BLOB_SOUND, .version = BLOB_VERSION, .total_size = (uint32_t)total, .cpu_size = sizeof(SoundBlob),
                    .gpu_offset = (uint32_t)gpu_at, .gpu_size = frames * 2};
    h.content_hash = hash_bytes(HASH_START, out + sizeof h, total - sizeof h);
    memcpy(out, &h, sizeof h);
    return total;
}
static uint32_t frames_of(Handle h) { return ((const SoundBlob *)((const uint8_t *)asset_get(h, NULL) + sizeof(BlobHeader)))->frames; }
static uint32_t wait_for_change(uint32_t ms) {
    for (uint64_t end = plat_now_ns() + ms * 1000000ull; plat_now_ns() < end; plat_sleep_ns(1000000))
        if (assets_update()) return 1;
    return 0;
}

TEST(app_reloads_over_the_pack) {
    static uint8_t blob[4096], packed[4096], memory[1 << 20];
    char name[64], folder[1024], path[1200];
    snprintf(name, sizeof name, "pack_reload_%lld/sounds/ring.blob", test_option("shard", 0));   // several of these programs run at once
    size_t bytes = make_sound(blob, 100);
    PackFile file = {name, blob, (uint32_t)bytes, (uint32_t)bytes};
    CHECK(pack_room(&file, 1) <= sizeof packed && pack_build(&file, 1, packed));
    CHECK(files_use_pack(packed, pack_room(&file, 1)));
    CHECK(plat_init(PLAT_NULL, "test", 1, 1, true));
    snprintf(folder, sizeof folder, "%s%.*s", plat_exe_folder(), (int)strcspn(name, "/"), name);
    Arena level = arena_make(memory, sizeof memory);
    CHECK(assets_init(&level, folder));
    Handle ring = asset_load("sounds/ring", BLOB_SOUND);
    CHECK(ring != 0);
    if (ring) {
        CHECK_EQ(frames_of(ring), 100);
        size_t used = level.pos;
        CHECK_EQ(wait_for_change(500), 0);                  // looked at five times
        CHECK_EQ(level.pos, used);
        CHECK_EQ(frames_of(ring), 100);

        snprintf(path, sizeof path, "%s/sounds", folder);
        CHECK(plat_make_folder(path));
        snprintf(path, sizeof path, "%s/sounds/ring.blob", folder);
        CHECK(plat_write_file(path, blob, make_sound(blob, 200)));
        CHECK_EQ(wait_for_change(5000), 1);
        CHECK_EQ(frames_of(ring), 200);
        CHECK(SDL_RemovePath(path));
        CHECK_EQ(wait_for_change(5000), 1);
        CHECK_EQ(frames_of(ring), 100);
        snprintf(path, sizeof path, "%s/sounds", folder);
        SDL_RemovePath(path);
        SDL_RemovePath(folder);
    }
    plat_shutdown();
    files_use_pack(NULL, 0);
}
