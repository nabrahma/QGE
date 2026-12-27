// The images of a project in their one texture: where each lies, which size of it is taken, and what happens when files come and go.
#include "base/test.h"
#include "session/room.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static const char *cooked(void) {                                   // several of these programs run at once, and each removes what the others wrote
    static char folder[200];
    snprintf(folder, sizeof folder, QGE_BUILD "/pictures_test_%lld/.qge/cooked/", test_option("shard", 0));
    return folder;
}
static char said[4096];
static void hear(const char *text) {
    const size_t n = strlen(said);
    snprintf(said + n, sizeof said - n, "%s\n", text);
}
static uint32_t times_said(const char *words) {
    uint32_t n = 0;
    for (const char *at = said; (at = strstr(at, words)) != NULL; at++) n++;
    return n;
}
static void path_to(char path[300], const char *name) { snprintf(path, 300, "%simages/%s.blob", cooked(), name); }

// As `qge cook` writes it. Every picture of a sheet has a colour of its own: red says the column, green the row, 40 for each.
static void write_image(const char *name, uint32_t w, uint32_t h, uint32_t columns, uint32_t rows, uint8_t blue) {
    const size_t gpu_at = (sizeof(BlobHeader) + sizeof(ImageBlob) + BLOB_ALIGN - 1) / BLOB_ALIGN * BLOB_ALIGN, total = gpu_at + (size_t)w * h * 4;
    uint8_t *file = calloc(1, total);
    char path[300];
    const ImageBlob image = {w, h, columns, rows, 0};
    memcpy(file + sizeof(BlobHeader), &image, sizeof image);
    for (uint32_t i = 0; i < w * h; i++)
        memcpy(file + gpu_at + (size_t)i * 4, (const uint8_t[4]){(uint8_t)(40 * (i % w / (w / columns)) + 40), (uint8_t)(40 * (i / w / (h / rows)) + 40), blue, 255}, 4);
    BlobHeader head = {.magic = BLOB_MAGIC, .type = BLOB_IMAGE, .version = BLOB_VERSION, .total_size = (uint32_t)total, .cpu_size = sizeof image, .gpu_offset = (uint32_t)gpu_at, .gpu_size = w * h * 4};
    head.content_hash = hash_bytes(HASH_START, file + sizeof head, total - sizeof head);
    memcpy(file, &head, sizeof head);
    path_to(path, name);
    CHECK(plat_write_file(path, file, total));
    free(file);
}
static void remove_image(const char *name) {
    char path[300];
    path_to(path, name);
    plat_delete(path);
}
static void remove_images(void) {                      // this program's own, in its folder below the build
    static char names[16 * 1024];
    char folder[300], name[64];
    snprintf(folder, sizeof folder, "%simages", cooked());
    if (plat_list_files(folder, ".blob", names, sizeof names) < 0) return;
    for (char *at = names, *end; (end = strchr(at, '\n')) != NULL; at = end + 1) snprintf(name, sizeof name, "%.*s", (int)(end - at) - 5, at), remove_image(name);
}
static void *block;
static Pictures *open_empty(void) {
    char folder[300];
    snprintf(folder, sizeof folder, "%simages", cooked());
    CHECK(plat_make_folder(folder));
    remove_images();
    said[0] = 0;
    CHECK(plat_init(PLAT_NULL, "test", 64, 64, true) && gpu_init(GPU_NULL, NULL, "") && draw2d_init(16, 16, 16, &(DrawSources){0}));
    block = plat_allocate(pictures_bytes());
    Arena a = arena_make(block, pictures_bytes());
    return pictures_open(&a, cooked(), true, hear);
}
static void close_all(Pictures *p) {
    plat_file_finish();
    pictures_close(p);
    gpu_shutdown();
    plat_shutdown();
    plat_free(block);
    remove_images();
}
static const uint8_t *texel(const Pictures *p, const PictureCut *c, uint32_t x, uint32_t y) {
    DrawSources s = {0};
    CHECK(pictures_sources(p, &s) && x < s.sprite_w && y < s.sprite_h && c->layer < s.sprite_layers);
    return s.sprites + (((size_t)c->layer * s.sprite_h + y) * s.sprite_w + x) * 4;
}
// All of a cut has the colour of this column and row.
static bool is_all(const Pictures *p, const PictureCut *c, uint32_t column, uint32_t row, uint8_t blue) {
    const uint32_t left = c->uv[0] < c->uv[2] ? c->uv[0] : c->uv[2], right = c->uv[0] < c->uv[2] ? c->uv[2] : c->uv[0];
    const uint8_t want[4] = {(uint8_t)(40 * column + 40), (uint8_t)(40 * row + 40), blue, 255};
    for (uint32_t y = c->uv[1]; y < c->uv[3]; y++)
        for (uint32_t x = left; x < right; x++)
            if (memcmp(texel(p, c, x, y), want, 4) != 0) return false;
    return right > left && c->uv[3] > c->uv[1];
}
static uint32_t wide(const PictureCut *c) { return (uint32_t)abs((int)c->uv[2] - (int)c->uv[0]); }

TEST(session_pictures_come_when_they_are_wanted) {
    Pictures *p = open_empty();
    PictureCut c;
    write_image("face", 256, 128, 4, 2, 7);
    write_image("tiny", 5, 3, 1, 1, 9);
    CHECK(p && !pictures_update(p, false, true) && !pictures_find(p, "face", 0, 0, 0, 64, false, &c) && !said[0]);         // a game without images loads none and hears nothing
    CHECK(pictures_update(p, true, false) && !pictures_update(p, true, false));
    uint32_t w, h;
    CHECK(strcmp(pictures_name(p, 0, &w, &h), "face") == 0 && w == 64 && h == 64 && strcmp(pictures_name(p, 1, &w, &h), "tiny") == 0 && w == 5 && h == 3 && !pictures_name(p, 2, NULL, NULL));

    // Each picture of a sheet, in every size: only its own colour, never a neighbour's.
    for (int32_t n = 0; n < 8; n++)
        for (float pixels = 200; pixels > 3; pixels /= 2) {
            CHECK(pictures_find(p, "face", n, 0, 0, pixels, false, &c) && c.w == 64 && c.h == 64);
            CHECK(is_all(p, &c, (uint32_t)n % 4, (uint32_t)n / 4, 7));
            CHECK((float)wide(&c) >= pixels || wide(&c) == 64);               // never fewer texels than pixels, as long as there are more
            CHECK((float)wide(&c) < 2 * pixels || wide(&c) == 16);             // nor many too many, which would flicker
        }
    CHECK(pictures_find(p, "face", 9, 0, 0, 64, true, &c) && c.uv[0] > c.uv[2] && is_all(p, &c, 1, 0, 7));                  // the frame after the last is the first again
    CHECK(pictures_find(p, "face", 1, 2, 1, 128, false, &c) && c.w == 128 && c.h == 128 && wide(&c) == 128);              // cut in another way by the game
    CHECK(texel(p, &c, c.uv[0], c.uv[1])[0] == 120 && texel(p, &c, c.uv[2] - 1u, c.uv[3] - 1u)[0] == 160);
    CHECK(pictures_find(p, "tiny", 0, 0, 0, 1, false, &c) && wide(&c) == 5 && is_all(p, &c, 0, 0, 9));

    // One that is not there is said once, however often it is drawn.
    for (int i = 0; i < 100; i++) CHECK(!pictures_find(p, "nobody", 0, 0, 0, 64, false, &c));
    CHECK_EQ(times_said("there is no image 'nobody'"), 1);
    close_all(p);
}

static bool wait_for_change(Pictures *p) {
    for (const uint64_t start = plat_now_ns(); plat_now_ns() - start < 5000000000u; plat_sleep_ns(2000000))
        if (pictures_update(p, true, true)) return true;
    return false;
}
TEST(session_pictures_follow_their_files) {
    Pictures *p = open_empty();
    PictureCut c;
    char path[300];
    write_image("face", 64, 64, 1, 1, 7);
    CHECK(pictures_update(p, true, true) && !pictures_find(p, "new", 0, 0, 0, 64, false, &c) && times_said("'new'") == 1);
    write_image("new", 32, 32, 1, 1, 8);
    CHECK(wait_for_change(p) && pictures_find(p, "new", 0, 0, 0, 64, false, &c) && is_all(p, &c, 0, 0, 8));
    write_image("face", 128, 64, 1, 1, 50);                         // another size, so that it differs even where files know no time below a second
    CHECK(wait_for_change(p) && pictures_find(p, "face", 0, 0, 0, 500, false, &c) && c.w == 128 && is_all(p, &c, 0, 0, 50) && pictures_find(p, "new", 0, 0, 0, 64, false, &c));
    path_to(path, "damaged");
    CHECK(plat_write_file(path, "not an image", 12));
    CHECK(wait_for_change(p) && times_said("images/damaged cannot be used") == 1 && !pictures_find(p, "damaged", 0, 0, 0, 64, false, &c) && pictures_find(p, "face", 0, 0, 0, 64, false, &c));
    remove_image("new");
    CHECK(wait_for_change(p) && !pictures_find(p, "new", 0, 0, 0, 64, false, &c) && times_said("'new'") == 2);           // said again, because it had been there
    close_all(p);
}

// More than one layer can hold: they lie on the next one. More than all layers can hold: all of them stay, and the large ones are softer.
TEST(session_pictures_have_room_for_large_ones) {
    Pictures *p = open_empty();
    PictureCut c;
    write_image("large", 3000, 2000, 1, 1, 1);
    write_image("larger", 3000, 2500, 1, 1, 2);
    write_image("largest", 4096, 4096, 4, 4, 3);
    write_image("tiny", 5, 3, 1, 1, 9);
    CHECK(pictures_update(p, true, false) && times_said("a little softer") == 0);
    DrawSources s = {0};
    CHECK(pictures_sources(p, &s) && s.sprite_w == 4096 && s.sprite_layers == 3);
    CHECK(pictures_find(p, "largest", 6, 0, 0, 5000, false, &c) && wide(&c) == 1024 && c.layer == 0 && is_all(p, &c, 2, 1, 3));
    CHECK(pictures_find(p, "large", 0, 0, 0, 5000, false, &c) && wide(&c) == 3000 && c.layer > 0 && is_all(p, &c, 0, 0, 1));
    CHECK(pictures_find(p, "larger", 0, 0, 0, 5000, false, &c) && wide(&c) == 3000 && c.layer > 0 && is_all(p, &c, 0, 0, 2));
    close_all(p);

    p = open_empty();
    pictures_layers(p, 1);
    write_image("large", 3000, 2000, 1, 1, 1);
    write_image("larger", 3000, 2500, 1, 1, 2);
    write_image("largest", 4096, 4096, 4, 4, 3);
    write_image("tiny", 5, 3, 1, 1, 9);
    CHECK(pictures_update(p, true, false) && times_said("a little softer") == 1);
    CHECK(pictures_find(p, "largest", 6, 0, 0, 5000, false, &c) && c.w == 1024 && c.h == 1024 && wide(&c) == 512 && is_all(p, &c, 2, 1, 3));
    CHECK(pictures_find(p, "large", 0, 0, 0, 5000, false, &c) && c.w == 3000 && wide(&c) >= 1500 && is_all(p, &c, 0, 0, 1));
    CHECK(pictures_find(p, "larger", 0, 0, 0, 5000, false, &c) && wide(&c) >= 1500 && is_all(p, &c, 0, 0, 2));
    CHECK(pictures_find(p, "tiny", 0, 0, 0, 5000, false, &c) && wide(&c) == 5);
    close_all(p);
}

// Half see-through edges keep the colour of what is seen, and take none from what is not.
TEST(session_pictures_small_sizes_have_clean_edges) {
    Pictures *p = open_empty();
    PictureCut c;
    char path[300];
    write_image("cross", 64, 64, 1, 1, 7);
    static uint8_t file[32 * 1024];
    path_to(path, "cross");
    const int64_t bytes = plat_read_file(path, file, sizeof file);
    BlobHeader head;
    CHECK(bytes > 0);
    memcpy(&head, file, sizeof head);
    for (uint32_t i = 0; i < 64 * 64; i++)
        if (i % 64 % 2) memcpy(file + head.gpu_offset + i * 4, (const uint8_t[4]){0, 255, 0, 0}, 4);     // every other column is green that nobody sees
    head.content_hash = hash_bytes(HASH_START, file + sizeof head, (size_t)bytes - sizeof head);
    memcpy(file, &head, sizeof head);
    CHECK(plat_write_file(path, file, (size_t)bytes) && pictures_update(p, true, false) && pictures_find(p, "cross", 0, 0, 0, 32, false, &c) && wide(&c) == 32);
    const uint8_t *t = texel(p, &c, c.uv[0] + 5u, c.uv[1] + 5u);
    CHECK(t[0] == 40 && t[1] == 40 && t[2] == 7 && t[3] >= 127 && t[3] <= 128);
    close_all(p);
}

// A request number is also the generation of its place, so after a while it needs more than 16 bits. Half an hour of a game that is being made.
TEST(session_pictures_are_seen_after_many_requests) {
    Pictures *p = open_empty();
    int32_t asked[FILE_REQUESTS], n = 0;
    write_image("face", 64, 64, 1, 1, 7);
    for (int round = 0; round < 513; round++) {
        for (int i = 0; i < FILE_REQUESTS; i++) asked[i] = plat_file_stat("nothing");
        for (int i = 0; i < FILE_REQUESTS; i++) while (plat_file_poll(asked[i]).state == FILE_PENDING) plat_sleep_ns(10000);
    }
    CHECK(pictures_update(p, true, true));
    for (const uint64_t start = plat_now_ns(); plat_now_ns() - start < 1200000000u; plat_sleep_ns(2000000)) CHECK(!pictures_update(p, true, true));
    while (n < FILE_REQUESTS && (asked[n] = plat_file_stat("nothing")) >= 0) n++;
    CHECK(n >= FILE_REQUESTS - 1);                     // each one was given back
    for (int i = 0; i < n; i++) while (plat_file_poll(asked[i]).state == FILE_PENDING) plat_sleep_ns(10000);
    write_image("face", 64, 64, 1, 1, 50);
    CHECK(wait_for_change(p));
    close_all(p);
}

// `qge cook` writes one after another. The second comes just after everything was loaded because of the first, and is as large as before.
TEST(session_pictures_see_the_second_of_two) {
    Pictures *p = open_empty();
    PictureCut c;
    write_image("face", 64, 64, 1, 1, 7), write_image("new", 64, 64, 1, 1, 7);
    CHECK(pictures_update(p, true, true));
    plat_sleep_ns(20000000);
    write_image("face", 64, 64, 1, 1, 50);
    CHECK(wait_for_change(p));
    plat_sleep_ns(20000000);
    write_image("new", 64, 64, 1, 1, 50);
    CHECK(wait_for_change(p));
    CHECK(pictures_find(p, "face", 0, 0, 0, 64, false, &c) && is_all(p, &c, 0, 0, 50) && pictures_find(p, "new", 0, 0, 0, 64, false, &c) && is_all(p, &c, 0, 0, 50));
    close_all(p);
}

// One that has no room takes nobody else's away.
TEST(session_pictures_long_thin_ones) {
    Pictures *p = open_empty();
    PictureCut c;
    char name[16];
    said[0] = 0;
    write_image("face", 64, 64, 1, 1, 7), write_image("ruler", 5000, 16, 1, 1, 7), write_image("tape", 16, 16384, 1, 1, 9);
    CHECK(pictures_update(p, true, false) && !said[0]);
    CHECK(pictures_find(p, "face", 0, 0, 0, 64, false, &c) && wide(&c) == 64 && is_all(p, &c, 0, 0, 7));
    CHECK(pictures_find(p, "ruler", 0, 0, 0, 5000, false, &c) && wide(&c) == 2500 && c.w == 5000 && c.h == 16 && is_all(p, &c, 0, 0, 7));
    CHECK(pictures_find(p, "tape", 0, 0, 0, 16, false, &c) && c.uv[3] - c.uv[1] == 4096 && is_all(p, &c, 0, 0, 9));

    write_image("comb", 8192, 1, 8192, 1, 7);          // it can never get smaller
    CHECK(pictures_update(p, true, true) || wait_for_change(p));
    CHECK(times_said("images/comb cannot be drawn: it is so long") == 1 && !pictures_find(p, "comb", 0, 0, 0, 1, false, &c));
    CHECK(pictures_find(p, "face", 0, 0, 0, 64, false, &c) && is_all(p, &c, 0, 0, 7) && pictures_find(p, "ruler", 0, 0, 0, 5000, false, &c));
    close_all(p);

    p = open_empty();
    pictures_layers(p, 1);
    said[0] = 0;
    write_image("face", 64, 64, 1, 1, 7);
    for (int i = 0; i < 300; i++) snprintf(name, sizeof name, "strip%d", i), write_image(name, 4096, 16, 1, 1, 7);
    CHECK(pictures_update(p, true, false));
    const uint32_t gone = times_said("cannot be drawn");
    uint32_t there = 0;
    for (int i = 0; i < 300; i++) snprintf(name, sizeof name, "strip%d", i), there += pictures_find(p, name, 0, 0, 0, 4096, false, &c);
    CHECK(gone > 0 && there < 300 && there > 200 && pictures_find(p, "face", 0, 0, 0, 64, false, &c) && is_all(p, &c, 0, 0, 7));
    close_all(p);
}

// As a sheet of other columns: never one with nothing in it, however small it is drawn.
TEST(session_pictures_cut_anew_have_pixels) {
    Pictures *p = open_empty();
    PictureCut c;
    said[0] = 0;
    write_image("sheet", 128, 128, 1, 1, 7), write_image("dot", 32, 32, 1, 1, 7);
    CHECK(pictures_update(p, true, false));
    CHECK(pictures_find(p, "sheet", 63, 64, 64, 0.5f, false, &c) && wide(&c) >= 1 && c.uv[3] > c.uv[1] && !said[0]);
    CHECK(!pictures_find(p, "dot", 0, 64, 1, 32, false, &c) && !pictures_find(p, "dot", 1, 1, 33, 32, false, &c) && times_said("'dot' has fewer pixels than the columns and rows") == 1);
    CHECK(pictures_find(p, "dot", 31, 32, 1, 32, false, &c) && wide(&c) == 1);
    close_all(p);
}
