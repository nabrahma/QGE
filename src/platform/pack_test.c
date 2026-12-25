// The files packed behind the program: squeezing, damage, and reading them through platform.h like files on the disk.
#include "base/test.h"
#include "platform/internal.h"
#include "platform/pack.h"
#include <SDL3/SDL.h>

enum { MOST = 200000 };
static uint8_t input[MOST], squeezed[MOST], output[MOST + 1];

// The kinds of bytes that a pack holds, and those that do not suit it at all.
static void fill(Pcg32 *r, int kind, size_t bytes) {
    static const char WORDS[] = "local function return end state.papers[1] = qge.play(\"ring\")\n";
    uint32_t walk = 128;
    for (size_t i = 0; i < bytes; i++) {
        uint8_t v = 0;
        switch (kind) {
        case 0: v = 7; break;
        case 1: v = (uint8_t)pcg32_next(r); break;
        case 2: v = i > 40 && pcg32_below(r, 20) ? input[i - 1 - pcg32_below(r, 3) * 13] : (uint8_t)WORDS[pcg32_below(r, sizeof WORDS - 1)]; break;
        case 3: v = i >= 4 ? (uint8_t)(input[i - 4] + pcg32_below(r, 3)) : 0; break;                                     // a picture
        case 4: walk += pcg32_below(r, 41) - 20, v = (uint8_t)(i % 2 ? walk >> 8 : walk); break;                         // a sound
        case 5: v = i % 70000 < 60000 ? (uint8_t)((i % 70000) * 2654435761u >> 24) : 0; break;                           // the same again from far away
        default: v = pcg32_below(r, 300) ? 0 : 255; break;
        }
        input[i] = v;
    }
}

TEST(platform_pack_squeezes_any_bytes) {
    static const size_t SIZES[] = {0, 1, 2, 3, 4, 5, 63, 1000, 65535, 65536, 65537, MOST};
    Pcg32 r;
    pcg32_seed(&r, 4, 4);
    uint64_t digest = HASH_START;
    size_t total = 0, total_squeezed = 0;
    for (int kind = 0; kind < 7; kind++) {
        for (size_t s = 0; s < sizeof SIZES / sizeof *SIZES; s++) {
            size_t bytes = SIZES[s];
            fill(&r, kind, bytes);
            size_t packed = pack_squeeze(input, bytes, squeezed);
            CHECK(packed < bytes || packed == 0);
            if (bytes == MOST) CHECK((packed == 0) == (kind == 1));   // only noise cannot be squeezed
            digest = hash_bytes(digest, squeezed, packed);
            total += bytes;
            total_squeezed += packed ? packed : bytes;
            if (!packed) continue;
            memset(output, 0x55, sizeof output);
            CHECK(pack_unsqueeze(squeezed, packed, output, bytes));
            CHECK(memcmp(input, output, bytes) == 0 && output[bytes] == 0x55);
            // Cut off, or asked for another size: an answer in the end, and never a byte outside.
            for (int i = 0; i < 20; i++) CHECK(!pack_unsqueeze(squeezed, pcg32_below(&r, (uint32_t)packed), output, bytes));
            CHECK(!pack_unsqueeze(squeezed, packed, output, bytes - 1 - pcg32_below(&r, (uint32_t)bytes - 1)));
            for (int i = 0; i < 40; i++) {                 // damaged bytes may give other bytes, the hash in the pack finds those
                size_t at = pcg32_below(&r, i % 2 && packed > 300 ? 300 : (uint32_t)packed);
                squeezed[at] ^= (uint8_t)(1u << pcg32_below(&r, 8));
                pack_unsqueeze(squeezed, packed, output, bytes);
            }
            CHECK_EQ(output[bytes], 0x55);
        }
    }
    test_digest("pack_squeezed", digest);                  // the same program from every compiler
    printf("  %zu bytes squeezed to %zu\n", total, total_squeezed);
}

// ---- a pack ----
static const char LONG_NAME[] = "packtest/desk/a folder with a long name/and another one/shift_data.lua";
static const struct { const char *name, *text; } FILES[] = {
    {"api_test/qge.lua", "--- all functions all functions all functions all functions all functions all functions"},
    {"assets/fonts/a.blob", "font"},
    {"assets/sounds/ring.blob", "ringringringringringringringringringringringringringringringringring"},
    {"assets/sounds/stamp.blob", ""},
    {LONG_NAME, "return {}"},
    {"packtest/desk/main.lua", "return 1"},
    {"packtest/empty/main.lua", "return 2"},
};
enum { FILE_COUNT = sizeof FILES / sizeof *FILES };
static uint8_t packed_files[8192];

static size_t make_pack(size_t start) {                    // behind `start` bytes of a program
    static uint8_t room[FILE_COUNT][256];
    PackFile files[FILE_COUNT];
    for (int i = 0; i < FILE_COUNT; i++) {
        size_t n = strlen(FILES[i].text), packed = pack_squeeze(FILES[i].text, n, room[i]);
        files[i] = (PackFile){FILES[i].name, packed ? room[i] : (const uint8_t *)FILES[i].text, (uint32_t)(packed ? packed : n), (uint32_t)n};
    }
    memset(packed_files, 0x4D, start);
    CHECK(start + pack_room(files, FILE_COUNT) <= sizeof packed_files);
    CHECK(pack_build(files, FILE_COUNT, packed_files + start));
    PackFile wrong[2] = {files[1], files[0]};
    CHECK(!pack_build(wrong, 2, output));                  // not sorted
    wrong[0] = wrong[1];
    CHECK(!pack_build(wrong, 2, output));                  // twice
    return start + pack_room(files, FILE_COUNT);
}

static int readable(const void *bytes, size_t size, const char **why) {   // how many files come out as they went in; -1 = refused
    Pack p;
    *why = pack_open(&p, bytes, size);
    int good = 0;
    for (int i = 0; i < FILE_COUNT; i++) {
        int32_t at = pack_find(&p, FILES[i].name);
        size_t n = strlen(FILES[i].text);
        if (at < 0 || pack_entry(&p, (uint32_t)at).bytes != n || !pack_read(&p, (uint32_t)at, output)) continue;
        good += memcmp(output, FILES[i].text, n) == 0;
    }
    return *why ? -1 : good;
}

TEST(platform_pack_finds_damage) {
    const char *why;
    for (size_t start = 0; start < 3; start++) {
        size_t bytes = make_pack(start);
        CHECK_EQ(readable(packed_files, bytes, &why), FILE_COUNT);
        CHECK_EQ(readable(packed_files, start, &why), 0);  // a program without a pack is no mistake
        CHECK(why == NULL);
        CHECK_EQ(readable(packed_files, bytes - 1, &why), 0);   // half written: no trailer yet
        Pack p;
        CHECK(pack_open(&p, packed_files, bytes) == NULL);
        CHECK_EQ(p.count, FILE_COUNT);
        CHECK_EQ(pack_find(&p, "api"), -1);
        CHECK_EQ(pack_find(&p, ""), -1);
        CHECK_EQ(pack_find(&p, "zzz"), -1);
        CHECK_EQ(pack_first(&p, "assets/"), 1);
        CHECK_EQ(pack_first(&p, "zzz"), FILE_COUNT);
        size_t end_of_files = bytes - sizeof(PackTrailer);
        for (size_t at = start; at < bytes; at++) {
            packed_files[at] ^= 0x10;
            int good = readable(packed_files, bytes, &why);
            if (at < start + (size_t)(p.entries - p.files)) CHECK_EQ(good, FILE_COUNT - 1);   // one file, the others are fine
            else if (at < bytes - sizeof(((PackTrailer *)0)->magic)) CHECK(good == -1 && why);
            else CHECK(good == 0 && !why);                 // without the word at the end it is no pack
            packed_files[at] ^= 0x10;
        }
        for (size_t cut = 1; cut < end_of_files - start; cut++) CHECK(readable(packed_files + start + cut, bytes - start - cut, &why) == -1);   // the front is gone
        CHECK_EQ(readable(packed_files, bytes, &why), FILE_COUNT);
    }
}

TEST(platform_pack_stands_before_a_signature) {
    enum { FRONT = 512, PE = 128, SIGNATURE = PE + 24 + 112 + 4 * 8 };
    const char *why;
    size_t bytes = make_pack(FRONT);
    memset(packed_files, 0, FRONT);
    memcpy(packed_files, "MZ", 2);
    packed_files[60] = PE;
    memcpy(packed_files + PE, "PE\0", 4);
    packed_files[PE + 24] = 0x0B, packed_files[PE + 25] = 2;
    CHECK_EQ(readable(packed_files, bytes, &why), FILE_COUNT);
    for (uint32_t zeros = 0; zeros < 8; zeros++) {
        const uint32_t at[2] = {(uint32_t)bytes + zeros, 300};
        memset(packed_files + bytes, 0, zeros);
        memset(packed_files + at[0], 0xAB, at[1]);
        memcpy(packed_files + SIGNATURE, at, sizeof at);
        CHECK_EQ(readable(packed_files, at[0] + at[1], &why), FILE_COUNT);
        CHECK_EQ(readable(packed_files, at[0] + at[1] + 1, &why), 0);                     // what stands behind it is no signature
        CHECK_EQ(readable(packed_files, at[0] + at[1] - 1, &why), 0);
    }
    for (uint32_t i = 0; i < 2; i++) {                     // it says nonsense
        const uint32_t at[2] = {i ? UINT32_MAX : 0, i ? 300 : UINT32_MAX};
        memcpy(packed_files + SIGNATURE, at, sizeof at);
        CHECK_EQ(readable(packed_files, bytes, &why), FILE_COUNT);
    }
    memset(packed_files + 60, 0xFF, 4);
    CHECK_EQ(readable(packed_files, bytes, &why), FILE_COUNT);
}

static FileResult wait_for(int32_t request) {
    FileResult r = {FILE_PENDING, 0, 0};
    for (uint64_t start = plat_now_ns(); r.state == FILE_PENDING && plat_now_ns() - start < 20000000000ull; plat_sleep_ns(100000)) r = plat_file_poll(request);
    return r;
}
static bool lists(const char *folder, const char *suffix, const char *want) {
    char list[512];
    int64_t bytes = suffix ? plat_list_files(folder, suffix, list, sizeof list) : plat_list_folder(folder, list, sizeof list);
    if (bytes == (int64_t)strlen(want) && strcmp(list, want) == 0) return true;
    printf("  %s has:\n%s", folder, bytes < 0 ? "nothing at all\n" : list);
    return false;
}

TEST(platform_reads_files_packed_into_the_program) {
    size_t bytes = make_pack(5);
    char top[900], path[1024], text[256];
    CHECK(files_use_pack(packed_files, bytes));
    CHECK(plat_init(PLAT_NULL, "test", 1, 1, true));
    snprintf(top, sizeof top, "%s", plat_exe_folder());

    // By both names, also untidy ones. Nobody else puts anything into build/packtest or build/api_test.
    static const char *const SAME[] = {"pack:/packtest/desk/main.lua", "%spacktest/desk/main.lua", "%s/packtest//desk/./main.lua", "%spacktest\\desk\\main.lua"};
    for (size_t i = 0; i < sizeof SAME / sizeof *SAME; i++) {
        if (SAME[i][0] == '%') snprintf(path, sizeof path, "%s%s", top, SAME[i] + 2);
        else snprintf(path, sizeof path, "%s", SAME[i]);
        CHECK_EQ(plat_file_size(path), 8);
        CHECK_EQ(plat_read_file(path, text, sizeof text), 8);
        CHECK(memcmp(text, "return 1", 8) == 0);
        CHECK_EQ(plat_read_file(path, text, 7), -1);
        FileResult r = wait_for(plat_file_stat(path));
        CHECK(r.state == FILE_DONE && r.bytes == 8 && r.mtime_ns == 0);
        memset(text, 0, sizeof text);
        r = wait_for(plat_file_read(path, text, sizeof text));
        CHECK(r.state == FILE_DONE && r.bytes == 8 && strcmp(text, "return 1") == 0);
        r = wait_for(plat_file_read(path, text, 7));
        CHECK(r.state == FILE_FAILED && r.bytes == -1);
    }
    CHECK_EQ(plat_file_size("pack:/packtest/desk"), -1);   // a folder is no file
    CHECK_EQ(plat_file_size("pack:/packtest/desk/main.lua.bak"), -1);
    CHECK_EQ(plat_file_size("pack:/packtest/../api_test/qge.lua"), -1);
    CHECK_EQ(plat_file_size("packtest/desk/main.lua"), -1);   // some other folder
    CHECK(!plat_write_file("pack:/no such folder/main.lua", "x", 1));

    CHECK(plat_is_folder("pack:/packtest") && plat_is_folder("pack:/packtest/desk/") && !plat_is_folder("pack:/packt") && !plat_is_folder("pack:/api_test/qge.lua"));
    CHECK(lists("pack:/packtest", NULL, "desk/\nempty/\n"));
    CHECK(lists("pack:/packtest/desk/", NULL, "a folder with a long name/\nmain.lua\n"));
    CHECK(lists("pack:/packtest/desk", ".lua", "main.lua\n"));
    CHECK(lists("pack:/packtest", ".lua", ""));
    CHECK_EQ(plat_list_files("pack:/packt", "", text, sizeof text), -1);
    CHECK_EQ(plat_list_folder("pack:/packt", text, sizeof text), -1);
    CHECK_EQ(plat_list_files("pack:/packtest/desk", ".lua", text, 9), -1);
    CHECK_EQ(plat_list_files("pack:/packtest/desk", ".lua", text, 10), 9);

    // What lies next to the program wins, and a folder shows both.
    snprintf(path, sizeof path, "%spacktest/desk", top);
    CHECK(plat_make_folder(path));
    CHECK(lists(path, ".lua", "main.lua\n"));
    snprintf(path, sizeof path, "%spacktest/desk/main.lua", top);
    CHECK(plat_write_file(path, "changed", 7));
    CHECK_EQ(plat_file_size("pack:/packtest/desk/main.lua"), 7);
    CHECK_EQ(plat_read_file("pack:/packtest/desk/main.lua", text, sizeof text), 7);
    FileResult r = wait_for(plat_file_stat(path));
    CHECK(r.state == FILE_DONE && r.bytes == 7 && r.mtime_ns > 0);
    snprintf(path, sizeof path, "%spacktest/desk/b.lua", top);
    CHECK(plat_copy_file("pack:/packtest/empty/main.lua", path));   // out of the pack
    CHECK_EQ(plat_read_file(path, text, sizeof text), 8);
    CHECK(memcmp(text, "return 2", 8) == 0);
    CHECK(!plat_copy_file("pack:/packtest/empty/missing.lua", path));
    CHECK(lists("pack:/packtest/desk", ".lua", "b.lua\nmain.lua\n"));
    CHECK(lists("pack:/packtest/desk", NULL, "a folder with a long name/\nb.lua\nmain.lua\n"));
    CHECK(SDL_RemovePath(path));
    snprintf(path, sizeof path, "%spacktest/desk/main.lua", top);
    CHECK(SDL_RemovePath(path));
    snprintf(path, sizeof path, "%spacktest/desk", top);
    CHECK(SDL_RemovePath(path));
    snprintf(path, sizeof path, "%spacktest", top);
    CHECK(SDL_RemovePath(path));
    CHECK_EQ(plat_file_size("pack:/packtest/desk/main.lua"), 8);   // and the packed one is back

    // One damaged file is named, and the others go on.
    Pack p;
    pack_open(&p, packed_files, bytes);
    packed_files[5 + pack_entry(&p, 0).offset] ^= 1;
    CHECK_EQ(plat_read_file("pack:/api_test/qge.lua", text, sizeof text), -1);
    CHECK(strstr(plat_error(), "damaged") && strstr(plat_error(), "api_test/qge.lua"));
    CHECK_EQ(plat_read_file("pack:/packtest/desk/main.lua", text, sizeof text), 8);
    plat_shutdown();
    files_use_pack(NULL, 0);
}

// A finished game never reads what lies next to it. A program that is still being made does.
TEST(platform_a_game_reads_its_own_files) {
    static const PackFile GAME[] = {{"assets/fonts/noto-sans.blob", "font", 4, 4}, {"game/a.lua", "a", 1, 1}, {PACK_GAME, "return 1", 8, 8}};
    static uint8_t pack[1024];
    char path[1024], text[64];
    CHECK(pack_room(GAME, 3) <= sizeof pack && pack_build(GAME, 3, pack));
    CHECK(!plat_has_game());
    CHECK(files_use_pack(pack, pack_room(GAME, 3)));
    CHECK(plat_has_game() && plat_is_whole());
    CHECK(plat_init(PLAT_NULL, "test", 1, 1, true));
    snprintf(path, sizeof path, "%sgame", plat_exe_folder());
    CHECK(plat_make_folder(path));
    static const char *const OTHERS[] = {"main.lua", "b.lua"};
    for (int i = 0; i < 2; i++) {
        snprintf(path, sizeof path, "%sgame/%s", plat_exe_folder(), OTHERS[i]);
        CHECK(plat_write_file(path, "of somebody else", 16));
    }
    CHECK_EQ(plat_read_file("pack:/game/main.lua", text, sizeof text), 8);
    CHECK_EQ(plat_file_size("pack:/game/main.lua"), 8);
    snprintf(path, sizeof path, "%sgame/main.lua", plat_exe_folder());
    CHECK_EQ(plat_read_file(path, text, sizeof text), 8);
    CHECK(lists("pack:/game", ".lua", "a.lua\nmain.lua\n"));
    FileResult r = wait_for(plat_file_stat("pack:/game/main.lua"));
    CHECK(r.state == FILE_DONE && r.bytes == 8 && r.mtime_ns == 0);
    for (int i = 0; i < 2; i++) {
        snprintf(path, sizeof path, "%sgame/%s", plat_exe_folder(), OTHERS[i]);
        CHECK(SDL_RemovePath(path));
    }
    snprintf(path, sizeof path, "%sgame", plat_exe_folder());
    CHECK(SDL_RemovePath(path));
    pack[4] ^= 1;                                          // in a.lua
    CHECK(!plat_is_whole());
    plat_shutdown();
    files_use_pack(NULL, 0);
    CHECK(!plat_has_game());
}
