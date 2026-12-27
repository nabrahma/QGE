// Live reload when the files are packed into the program: the pack never changes, but a file that somebody puts next to the
// program takes over, and when it goes away the packed one is back.
#include "assets/assets.h"
#include "assets/watch.h"
#include "base/test.h"
#include "draw3d/draw3d.h"
#include "gpu/gpu.h"
#include "platform/internal.h"
#include "platform/pack.h"
#include "session/session.h"
#include <SDL3/SDL.h>
#include <stdio.h>
#include <stdlib.h>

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

// Of a picture of 4096 x 4096 this was 340 MB, of one that only papers can show up to 6 GB.
TEST(app_keeps_no_memory_for_files_that_cannot_change) {
    enum { SIDE = 1024, PIXELS = SIDE * SIDE * 4 };
    const size_t gpu_at = (sizeof(BlobHeader) + sizeof(ImageBlob) + BLOB_ALIGN - 1) / BLOB_ALIGN * BLOB_ALIGN, total = gpu_at + PIXELS;
    uint8_t *blob = calloc(1, total), *packed = NULL;
    memcpy(blob + sizeof(BlobHeader), &(ImageBlob){SIDE, SIDE, 1, 1, 0}, sizeof(ImageBlob));
    BlobHeader h = {.magic = BLOB_MAGIC, .type = BLOB_IMAGE, .version = BLOB_VERSION, .total_size = (uint32_t)total, .cpu_size = sizeof(ImageBlob), .gpu_offset = (uint32_t)gpu_at, .gpu_size = PIXELS};
    h.content_hash = hash_bytes(HASH_START, blob + sizeof h, total - sizeof h);
    memcpy(blob, &h, sizeof h);
    const PackFile file = {"game/.qge/cooked/images/floor.blob", blob, (uint32_t)total, (uint32_t)total};
    packed = malloc(pack_room(&file, 1));
    CHECK(pack_build(&file, 1, packed) && files_use_pack(packed, pack_room(&file, 1)));
    CHECK(plat_init(PLAT_NULL, "test", 1, 1, true));
    const size_t none = room_art_bytes("pack:/nothing/"), bytes = room_art_bytes("pack:/game/.qge/cooked/");
    CHECK(bytes >= none + total && bytes < none + total + (1 << 16));
    CHECK(none < 8 << 20);
    Sizes3D sizes = {.vertices = 1 << 16, .indices = 1 << 17, .clip_bytes = 1 << 20, .image_bytes = 64 << 20, .w = 64, .h = 64};
    const size_t all = bytes + sizes3d_arena(&sizes) + (1 << 20);
    Arena memory = arena_make(malloc(all), all);
    CHECK(gpu_init(GPU_NULL, NULL, QGE_BUILD "/shaders") && draw3d_init(&memory, &sizes));
    const RoomArt *art = room_art_open(&memory, "pack:/game/.qge/cooked/", NULL);
    Handle floor = 0;
    CHECK(art && room_art_name(art, true, 0, &floor) && floor != 0);
    gpu_shutdown();
    plat_shutdown();
    files_use_pack(NULL, 0);
    free(memory.base), free(packed), free(blob);
}
