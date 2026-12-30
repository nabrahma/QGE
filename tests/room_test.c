// From a World to a List3D, with models and images as `qge cook` writes them. The models come from draw3d/test_model.h.
#include "assets/assets.h"
#include "base/test.h"
#include "session/app.h"
#include "session/robot.h"
#include "session/inner.h"
#include "text/text.h"
#include "draw3d/test_model.h"
#include <math.h>

#define FOLDER QGE_BUILD "/room_test/"
static List3D list;
static World world;
static WorldWork *work;
static Arena memory;
static char said[8192];
static void hear(const char *text) {
    const size_t used = strlen(said);
    snprintf(said + used, sizeof said - used, "%s\n", text);
}
static int times(const char *text) {
    int n = 0;
    for (const char *at = said; (at = strstr(at, text)) != NULL; at++) n++;
    return n;
}

// ---- cooked files ----
static void write_blob(const char *path, BlobType type, const void *cpu, size_t cpu_bytes, const void *gpu, size_t gpu_bytes) {
    const size_t gpu_at = (sizeof(BlobHeader) + cpu_bytes + BLOB_ALIGN - 1) / BLOB_ALIGN * BLOB_ALIGN, total = gpu_at + gpu_bytes;
    uint8_t *out = calloc(1, total);
    memcpy(out + sizeof(BlobHeader), cpu, cpu_bytes);
    if (gpu_bytes) memcpy(out + gpu_at, gpu, gpu_bytes);
    BlobHeader h = {.magic = BLOB_MAGIC, .type = (uint32_t)type, .version = BLOB_VERSION, .total_size = (uint32_t)total, .cpu_size = (uint32_t)cpu_bytes,
                    .gpu_offset = (uint32_t)gpu_at, .gpu_size = (uint32_t)gpu_bytes};
    h.content_hash = hash_bytes(HASH_START, out + sizeof h, total - sizeof h);
    memcpy(out, &h, sizeof h);
    CHECK(blob_valid(out, total, type));
    CHECK(plat_write_file(path, out, total));
    free(out);
}
static void cook_model(const char *path, Maker *m) {
    uint8_t *blob;
    const size_t bytes = maker_blob(m, &blob);
    write_blob(path, BLOB_MODEL, blob, bytes, NULL, 0);
    free(blob);
    free(m);
}
static Maker *figure(const Outfit *o) {
    Maker *m = maker_new();
    figure_make(m, o);
    return m;
}
static Maker *box(float w, float h, float d) {
    Maker *m = maker_new();
    maker_part(m, "all", -1, 0, 0, 0, 0);
    maker_box(m, 0, h / 2, 0, w, h, d, 0);
    return m;
}
static void cook_image(const char *path, uint32_t w, uint32_t h, uint32_t columns, uint32_t rows) {
    uint8_t *rgba = malloc((size_t)w * h * 4);
    for (uint32_t i = 0; i < w * h; i++) memcpy(rgba + i * 4, (const uint8_t[4]){(uint8_t)(i % w * 255 / w), (uint8_t)(i / w * 255 / h), 90, 255}, 4);
    const ImageBlob image = {w, h, columns, rows, 0};
    write_blob(path, BLOB_IMAGE, &image, sizeof image, rgba, (size_t)w * h * 4);
    free(rgba);
}
static void clean(const char *folder) {
    static char names[8192], path[8192 + 600];
    if (plat_list_files(folder, "", names, sizeof names) < 0) return;
    for (char *name = names, *end; (end = strchr(name, '\n')) != NULL; name = end + 1) {
        snprintf(path, sizeof path, "%s/%.*s", folder, (int)(end - name), name);
        CHECK(remove(path) == 0);
    }
}

static RoomArt *open_with(GpuBackend gpu, const char *cooked) {
    const Sizes3D sizes = {.vertices = 1 << 17, .indices = 1 << 19, .clip_bytes = 8 << 20, .image_bytes = 64 << 20, .w = 1280, .h = 720};
    CHECK(plat_init(PLAT_NULL, "test", 1, 1, true));                // the file thread
    CHECK(gpu_init(gpu, NULL, QGE_BUILD "/shaders"));
    const size_t bytes = sizes3d_arena(&sizes) + (8u << 20) + (cooked ? room_art_bytes(cooked) : 0);
    memory = arena_make(malloc(bytes), bytes);
    CHECK(draw3d_init(&memory, &sizes) && list3d_init(&list, &memory));
    said[0] = 0;
    RoomArt *art = cooked ? room_art_open(&memory, cooked, hear) : NULL;
    CHECK(art || !cooked);
    return art;
}
static RoomArt *open_art(const char *cooked) { return open_with(GPU_NULL, cooked); }               // nobody draws, one reads the list
static void close_art(void) {
    gpu_shutdown();
    plat_shutdown();
    free(memory.base);
}

// ---- rooms ----
static void room(const char *text) {
    SceneError why = {0};
    if (!work) work = world_work_init(malloc(world_work_bytes()), world_work_bytes());
    world_init(&world);
    if (!scene_read(&world, work, text, strlen(text), &why)) printf("  line %u: %s\n", why.line, why.message);
    CHECK(world.count > 0);
}
static void set(uint32_t id, const char *name, const char *value) {
    char why[WORLD_WHY];
    if (!world_set_text(&world, id, name, value, why)) printf("  %s\n", why), CHECK(false);
}
static void ticks(int n) {
    for (int i = 0; i < n; i++)
        if (world_begin(&world)) world_tick(&world, work);
}
static const Item3D *item(uint32_t id) {
    for (uint32_t i = 0; i < list.item_count; i++)
        if (list.items[i].id == id) return &list.items[i];
    return NULL;
}
static void show(RoomArt *art) {
    const Camera3D camera = room_camera(&world, 1, 1920, 1080);
    room_picture(&list, &world, 1, art, &camera, 0);
}
static bool near(float a, float b, float slack) { return fabsf(a - b) <= slack; }

// ---- clips.txt ----
TEST(room_clips_text) {
    static ClipTable t;
    static char out[CLIPS_BYTES], again[CLIPS_BYTES];
    static const char OLD[] = "# a remark\nlost = 1\n[wolf]\nrun = 0.75\n\n[hero]\nswing = 0.25\n  idle =  2 \nnothing\nbad = x\nzero = 0\nlong = 3601\nnever = -1\n";
    clips_read(&t, OLD, strlen(OLD));
    CHECK_EQ(t.count, 3);
    CHECK(clips_find(&t, "wolf", "run") == 0.75f && clips_find(&t, "hero", "swing") == 0.25f && clips_find(&t, "hero", "idle") == 2);
    CHECK(clips_find(&t, "hero", "run") == 0 && clips_find(&t, "", "") == 0 && clips_find(&t, "wolf2", "run") == 0);
    CHECK(clips_put(&t, "hero", 4, "die now", 7, 1.0f / 3) && !clips_put(&t, "hero", 4, "die now", 7, 1.0f / 3) && clips_put(&t, "hero", 4, "swing", 5, 0.5f));
    CHECK(!clips_put(&t, "hero", 4, "a=b", 3, 1) && !clips_put(&t, "hero", 4, "[x", 2, 1) && !clips_put(&t, "hero", 4, "#x", 2, 1) && !clips_put(&t, "hero", 4, " x", 2, 1));
    const size_t bytes = clips_write(&t, out, sizeof out);
    const char *body = strchr(out, '\n') + 1;
    CHECK(out[0] == '#' && strlen(out) == bytes);
    CHECK(strncmp(body, "\n[hero]\ndie now = 0.33", 22) == 0 && strstr(body, "\nidle = 2\nswing = 0.5\n\n[wolf]\nrun = 0.75\n"));
    static ClipTable back;
    clips_read(&back, out, bytes);
    CHECK(back.count == t.count && memcmp(back.list, t.list, t.count * sizeof *t.list) == 0);
    CHECK(clips_write(&back, again, sizeof again) == bytes && memcmp(out, again, bytes) == 0);
    CHECK_EQ(clips_write(&t, again, bytes), 0);                     // no room for the zero at the end

    // The longest names there are, until it is full: CLIPS_BYTES are always enough.
    t.count = 0;
    char model[ASSET_NAME], clip[THING_NAME];
    for (uint32_t i = 0; i < CLIP_LENGTHS + 10; i++) {
        snprintf(model, sizeof model, "%063u", i * 7919 % 100003);
        snprintf(clip, sizeof clip, "%031u", i);
        CHECK(clips_put(&t, model, 63, clip, 31, 1234.5678f) == (i < CLIP_LENGTHS));
    }
    const size_t full = clips_write(&t, out, sizeof out);
    CHECK(full > 0);
    back.count = 0;
    clips_read(&back, out, full);
    CHECK(back.count == CLIP_LENGTHS && memcmp(back.list, t.list, sizeof t.list) == 0);
}

// ---- files ----
static void cook_figures(const char *cooked) {
    char path[600];
    static const char *const FOLDERS[] = {"models", "images"};
    for (int i = 0; i < 2; i++) {
        snprintf(path, sizeof path, "%s/%s", cooked, FOLDERS[i]);
        CHECK(plat_make_folder(path));
        clean(path);
    }
    snprintf(path, sizeof path, "%s/models/hero.blob", cooked);
    cook_model(path, figure(&HERO_OUTFIT));
    snprintf(path, sizeof path, "%s/models/sword.blob", cooked);
    cook_model(path, box(0.1f, 0.1f, 1));
    snprintf(path, sizeof path, "%s/images/ghost.blob", cooked);
    cook_image(path, 64, 32, 4, 1);
}

TEST(room_art_loads_and_reloads) {
    static const char COOKED[] = FOLDER "art/";
    static char out[CLIPS_BYTES], old[CLIPS_BYTES];
    cook_figures(COOKED);
    CHECK(plat_write_file(FOLDER "art/models/broken.blob", "no model", 8));
    CHECK(plat_write_file(FOLDER "art/models/readme.txt", "no blob", 7));
    RoomArt *art = open_art(COOKED);
    const ArtFile *hero = art_find(art, "hero", false), *ghost = art_find(art, "ghost", true), *broken = art_find(art, "broken", false);
    CHECK(hero && hero->handle && ghost && ghost->handle && broken && !broken->handle && !art_find(art, "hero", true) && !art_find(art, "readme", false));
    CHECK(ghost->w == 64 && ghost->h == 32 && ghost->columns == 4 && ghost->rows == 1);
    CHECK(times("\n") == 1 && times("models/broken cannot be used") == 1);

    // What the file of clip lengths should say. Nobody else's lines are lost, and saying it twice changes nothing.
    static const char WOLF[] = "[wolf]\nrun = 0.75\n[hero]\nwalk = 9\n";
    const size_t bytes = room_art_clips(art, WOLF, strlen(WOLF), out, sizeof out);
    CHECK(bytes && strstr(out, "[hero]\nidle = 2\nswing = 0.5\nwalk = 0.7\n\n[wolf]\nrun = 0.75\n"));
    memcpy(old, out, bytes);
    CHECK_EQ(room_art_clips(art, old, bytes, out, sizeof out), 0);

    // Painted sparks play the sheet once through, and where there is no such image round ones fly.
    static Sparks painted;
    painted = (Sparks){0};
    ScriptSparks puff = {.width = 360, .size = 1, .seconds = 1, .count = 20, .cover = 1, .color = 0xFFFFFFFF, .image = "ghost"};
    sparks_start(&painted, &puff, 10, 1);
    uint32_t seen = 0;
    for (uint32_t tick = 10; tick < 70; tick++) {
        list3d_clear(&list);
        sparks_draw(&list, &world, &painted, art, tick, 1, 0);
        for (uint32_t i = 0; i < list.spark_count; i++) {
            const GpuSpark *g = &((const GpuSpark *)list.sparks)[i];
            const float left = g->part[0] < g->part[2] ? g->part[0] : g->part[2];
            CHECK(g->image == ghost->handle && fabsf(fabsf(g->part[2] - g->part[0]) - 0.25f) < 1e-6f && g->tail[0] == 0);
            if (tick == 10) CHECK(left == 0);
            seen |= 1u << (int)(left * 4 + 0.5f);
        }
    }
    CHECK_EQ(seen, 15);
    memcpy(puff.image, "nobody", 7);
    sparks_start(&painted, &puff, 70, 1);
    list3d_clear(&list);
    sparks_draw(&list, &world, &painted, art, 71, 1, 0);
    CHECK(list.spark_count == 20 && !((const GpuSpark *)list.sparks)[0].image && times("there is no image 'nobody'") == 1);

    // While it runs: a new model, the broken one repaired, and the hero as somebody else.
    const Handle was = hero->handle;
    Model3DInfo before, after;
    CHECK(draw3d_model_info(was, &before));
    cook_model(FOLDER "art/models/imp.blob", figure(&IMP_OUTFIT));
    cook_model(FOLDER "art/models/broken.blob", box(1, 1, 1));
    cook_model(FOLDER "art/models/hero.blob", box(2, 2, 2));
    cook_image(FOLDER "art/images/ghost.blob", 32, 64, 1, 2);
    bool heard = false;
    const uint64_t start = plat_now_ns();
    for (;;) {
        heard |= room_art_update(art);
        const ArtFile *imp = art_find(art, "imp", false);
        CHECK(draw3d_model_info(was, &after));
        if ((imp && imp->handle && broken->handle && after.joints == 0 && ghost->h == 64) || plat_now_ns() - start > 5000000000u) break;
        plat_sleep_ns(2000000);
    }
    CHECK(heard && before.joints == FIGURE_JOINTS && after.joints == 0 && hero->handle == was);
    CHECK(art_find(art, "imp", false) && art_find(art, "imp", false)->handle && broken->handle && ghost->rows == 2);
    CHECK(room_art_clips(art, old, bytes, out, sizeof out) && strstr(out, "[hero]\nidle = 2") && strstr(out, "[imp]\nidle = 2"));     // the hero lost his clips, the file keeps them

    // A damaged file changes nothing.
    CHECK(plat_write_file(FOLDER "art/models/hero.blob", "half a fi", 9));
    const uint64_t since = plat_now_ns();
    while (!times("models/hero cannot be used") && plat_now_ns() - since < 5000000000u) room_art_update(art), plat_sleep_ns(2000000);
    CHECK(times("models/hero cannot be used") == 1 && hero->handle == was && draw3d_model_info(was, &after));

    // One that is larger than the memory for changes is not taken, and that is said once. The others still come.
    const size_t large = 20 * 1024 * 1024;
    void *zeros = calloc(1, large);
    CHECK(plat_write_file(FOLDER "art/images/ghost.blob", zeros, large));
    free(zeros);
    const uint64_t then = plat_now_ns();
    while (!times("no room for the new images/ghost while the game runs") && plat_now_ns() - then < 5000000000u) room_art_update(art), plat_sleep_ns(2000000);
    cook_model(FOLDER "art/models/hero.blob", figure(&IMP_OUTFIT));
    const uint64_t last = plat_now_ns();
    for (after.joints = 0; after.joints == 0 && plat_now_ns() - last < 5000000000u; plat_sleep_ns(2000000)) room_art_update(art), draw3d_model_info(was, &after);
    CHECK(times("no room for the new images/ghost while the game runs") == 1 && after.joints == FIGURE_JOINTS && ghost->h == 64);
    close_art();
}

// `images = square` in project.qge, at the start and when the file changes. Only the folder of a project has such a file.
static bool square_after(RoomArt *art, const char *text) {
    CHECK(plat_write_file(FOLDER "pixels/project.qge", text, strlen(text)));
    const bool was = image_nearest(0);
    const uint64_t start = plat_now_ns();
    while (image_nearest(0) == was && plat_now_ns() - start < 1500000000u) room_art_update(art), plat_sleep_ns(2000000);
    return image_nearest(0);
}
TEST(room_images_of_a_project_are_square_or_smooth) {
    static const char COOKED[] = FOLDER "pixels/.qge/cooked/", SQUARE[] = "# A QGE project.\nname = Pixels\nimages = square\n";
    cook_figures(COOKED);
    CHECK(plat_write_file(FOLDER "pixels/project.qge", SQUARE, strlen(SQUARE)));
    RoomArt *art = open_art(COOKED);
    CHECK(image_nearest(0) && !image_nearest(-1) && art_find(art, "hero", false)->handle && art_find(art, "ghost", true)->handle);
    CHECK(!square_after(art, "name = Pixels\nimages = smooth\n"));
    CHECK(square_after(art, "images = square\nname = Pixels\n"));
    CHECK(!said[0] && !square_after(art, "name = Pixels\nimages = sqare\n"));
    CHECK(times("project.qge: images is square or smooth") == 1);
    CHECK(square_after(art, SQUARE) && !square_after(art, "name = Pixels\n"));                  // smooth is the rule
    cook_image(FOLDER "pixels/.qge/cooked/images/ghost.blob", 32, 64, 1, 2);                    // and the images still come
    const uint64_t start = plat_now_ns();
    while (art_find(art, "ghost", true)->h != 64 && plat_now_ns() - start < 5000000000u) room_art_update(art), plat_sleep_ns(2000000);
    CHECK(art_find(art, "ghost", true)->h == 64 && square_after(art, SQUARE));
    close_art();
    open_art(FOLDER "art/");
    CHECK(!image_nearest(0));
    close_art();
}

// ---- the picture ----
static const char HALL[] = "qge scene 1\n[scene]\ncamera_follow = hero\nbackground = #ff0000\n"
    "[thing]\nid = 1\nname = hero\nkind = hero\nmodel = hero\nat = 1 0 2\nturn = 90\nradius = 0.4\nshape = circle\n"
    "[thing]\nid = 2\nparent = 1\njoint = hand.R\nmodel = sword\nat = 0 0 0.5\n"
    "[thing]\nid = 3\nparent = 2\nlamp = #ffffff\nlamp_range = 4\nlamp_power = 2\nlamp_height = 0\nat = 0 0 1\n"
    "[thing]\nid = 4\nmodel = box\nat = -3 0 0\nscale = 1 2 1\ntint = #ff800080\nglow = 3\n"
    "[thing]\nid = 5\nsprite = ghost\nat = 2 0 -1\nsprite_height = 1.5\nframe = 3\n"
    "[thing]\nid = 6\nmodel = nothing\nat = 0 0 -3\n"
    "[thing]\nid = 7\nsprite = nothing\nat = 1 0 -3\n"
    "[thing]\nid = 8\nmodel = sphere\nhidden = yes\nlamp = #ffffff\nlamp_range = 4\nlamp_power = 2\n"
    "[thing]\nid = 9\n";

TEST(room_picture_shows_the_world) {
    cook_figures(FOLDER "picture/");
    RoomArt *art = open_art(FOLDER "picture/");
    room(HALL);
    set(1, "clip", "swing");
    ticks(8);
    show(art);
    CHECK_EQ(list.item_count, 6);                                   // not the hidden one, and not the one that is nothing
    CHECK(list.refused == 0 && list.lamp_count == 1 && list.mark_count == 1);
    const Item3D *hero = item(1), *sword = item(2), *crate = item(4), *ghost = item(5), *pink = item(6), *pink2 = item(7);
    CHECK(hero && sword && crate && ghost && pink && pink2 && !item(3) && !item(8) && !item(9));
    CHECK(hero->gpu.joints > 0 && hero->handle == art_find(art, "hero", false)->handle && crate->handle == MODEL_BOX);
    CHECK(near(hero->gpu.row[0][3], 1, 1e-5f) && near(hero->gpu.row[2][3], 2, 1e-5f) && near(hero->gpu.row[0][2], 1, 1e-5f));     // looks along +x
    CHECK(crate->gpu.glow == 3 && crate->see_through && near(crate->gpu.row[1][1], 2, 1e-5f) && near(crate->gpu.tint[0], 1, 1e-5f) && crate->gpu.tint[2] == 0);
    CHECK(ghost->sprite && near(ghost->gpu.part[0], 0.75f, 1e-6f) && near(ghost->gpu.part[2], 1, 1e-6f));     // the fourth picture of the sheet, from the name of its file
    CHECK(near(sqrtf(dot3(ghost->gpu.row[0], ghost->gpu.row[0])), 0.75f, 1e-5f));                             // half as wide as high
    CHECK(near(list.look.fog[0], 1, 1e-5f) && list.look.fog[1] == 0 && list.look.fog_to == 0);
    float light[3];                                                 // blue fog, half as thick as it could be, before the red background
    set(0, "fog", "#0000ff80"), set(0, "fog_end", "60");
    show(art);
    light3d(0xFFFF0000, 1, light);
    CHECK(memcmp(list.look.fog, light, sizeof light) == 0 && near(list.look.behind[0], 1, 1e-5f) && list.look.behind[2] == 0 && near(list.look.fog_thin, 0.498f, 1e-3f) && list.look.fog_to == 60);
    set(0, "fog", "#0000ff");
    show(art);
    CHECK(list.look.fog_thin == 0);
    set(0, "fog_end", "0");
    CHECK(times("no model 'nothing' in assets/models") == 1 && times("no image 'nothing' in assets/images") == 1);
    for (int i = 0; i < 100; i++) show(art);
    CHECK_EQ(times("\n"), 2);                                       // said once and not in every picture

    // The sword is where the hand is, and the lamp a metre and a half further along the blade.
    const Handle model = hero->handle;
    Pose3D pose;
    Place3D hand;
    CHECK(pose3d_sample(model, draw3d_clip(model, "swing"), world.things[0].clip_time, true, &pose) && pose3d_joint(model, &pose, draw3d_joint(model, "hand.R"), &hand));
    const Place3D body = place3d((const float[3]){1, 0, 2}, 1.57079633f, NULL), held = place3d_mul(&body, &hand);
    float at[3], lamp[3];
    place3d_point(&held, (const float[3]){0, 0, 0.5f}, at);
    place3d_point(&held, (const float[3]){0, 0, 1.5f}, lamp);
    CHECK(world.things[0].clip_time > 0.1f && at[1] > 0.3f);
    for (int k = 0; k < 3; k++) CHECK(near(sword->gpu.row[k][3], at[k], 1e-4f) && near(list.lamps[0].at[k], lamp[k], 1e-4f));

    // Seen from the other side, as in the editor, the sprite turns around and shows the picture for that side.
    Camera3D back = list.camera;
    back.turn += 3.14159265f;
    float front[4], right[3], turned[3];
    set(5, "columns", "2"), set(5, "rows", "2"), set(5, "directions", "4"), set(5, "frame", "0");
    show(art);
    memcpy(front, item(5)->gpu.part, sizeof front), memcpy(right, item(5)->gpu.row[0], sizeof right);
    room_picture(&list, &world, 1, art, &back, 0);
    memcpy(turned, item(5)->gpu.row[0], sizeof turned);
    CHECK(near(turned[0], -right[0], 1e-4f) && near(turned[2], -right[2], 1e-4f) && memcmp(front, item(5)->gpu.part, sizeof front) != 0);
    show(art);

    // A thing is found again under the cursor.
    float from[3], way[3], x, y;
    Hit3D hit;
    CHECK(camera3d_pixel(&list.camera, (const float[3]){-3, 1, 0}, 1920, 1080, &x, &y));
    camera3d_ray(&list.camera, x, y, 1920, 1080, from, way);
    CHECK(list3d_hit(&list, from, way, &hit) && hit.id == 4 && !hit.sprite);
    CHECK(camera3d_pixel(&list.camera, (const float[3]){2, 0.7f, -1}, 1920, 1080, &x, &y));
    camera3d_ray(&list.camera, x, y, 1920, 1080, from, way);
    CHECK(list3d_hit(&list, from, way, &hit) && hit.id == 5 && hit.sprite);

    // A flash covers it and goes away. A wrong clip or joint is said once, and the figure stands as it was modelled.
    set(4, "flash", "#ffffff"), set(4, "flash_ticks", "6");
    show(art);
    CHECK(item(4)->gpu.flash[3] == 1);
    ticks(5);
    show(art);
    CHECK(item(4)->gpu.flash[3] > 0.2f && item(4)->gpu.flash[3] < 0.5f);
    ticks(1);
    show(art);
    CHECK(item(4)->gpu.flash[3] == 0);
    set(1, "clip", "dance"), set(2, "joint", "tail");
    show(art), show(art);
    CHECK(times("'hero' has no clip 'dance'") == 1 && times("'hero' has no joint 'tail'") == 1 && item(1) && item(2));

    // Nobody has cooked anything: built-in shapes only.
    show(NULL);
    CHECK(list.item_count == 6 && item(4)->handle == MODEL_BOX && item(1)->handle == MODEL_BOX);
    close_art();
}

static const GpuMark *sign(uint32_t n) { return (const GpuMark *)list.marks + n; }

// ---- things on a leaning thing ----
// The same once more in double, and without a word of room.c: every thing is a frame that stands in the one below it.
typedef struct { double turn[9], at[3], scale[3]; } Frame;
static void around(double m[9], int axis, double degrees) {        // m = m x (a turn around this axis)
    const double a = degrees * 3.14159265358979323846 / 180, s = sin(a), c = cos(a);
    const int j = (axis + 1) % 3, k = (axis + 2) % 3;
    for (int i = 0; i < 3; i++) {
        const double p = m[i * 3 + j], q = m[i * 3 + k];
        m[i * 3 + j] = p * c + q * s, m[i * 3 + k] = q * c - p * s;
    }
}
static Frame stands_in(const Frame *below, const Thing *t) {
    Frame f = *below;
    for (int i = 0; i < 3; i++) {
        for (int k = 0; k < 3; k++) f.at[i] += below->turn[i * 3 + k] * below->scale[k] * (double)t->at[k];
        f.scale[i] *= (double)t->scale[i];
    }
    around(f.turn, 1, (double)t->turn), around(f.turn, 0, (double)t->pitch), around(f.turn, 2, (double)t->roll);
    return f;
}
static double apart(const float at[3], const double other[3]) {
    double sum = 0;
    for (int i = 0; i < 3; i++) sum += ((double)at[i] - other[i]) * ((double)at[i] - other[i]);
    return sqrt(sum);
}

TEST(room_children_lean_with_their_parent) {
    open_art(NULL);
    const Frame ground = {.turn = {1, 0, 0, 0, 1, 0, 0, 0, 1}, .scale = {1, 1, 1}};
    Pcg32 r;
    pcg32_seed(&r, 18, 3);
    double worst = 0, flat = 0;
    for (int round = 0; round < 300; round++) {
        room("qge scene 1\n[thing]\nid = 1\nmodel = box\n[thing]\nid = 2\nparent = 1\nmodel = box\n[thing]\nid = 3\nparent = 2\nmodel = box\n"
             "[thing]\nid = 4\nparent = 3\nmodel = box\nmark = disc\nmark_radius = 1\nlamp_range = 5\nlamp_power = 1\nlamp_height = 0\n");
        Frame tower[4];
        char text[96];
        for (uint32_t i = 0; i < 4; i++) {
            #define DICE(low, high) ((low) + ((high) - (low)) * (double)pcg32_below(&r, 10001) / 10000)
            snprintf(text, sizeof text, "%.4f %.4f %.4f", DICE(-3, 3), DICE(0, 2), DICE(-3, 3)), set(i + 1, "at", text);
            snprintf(text, sizeof text, "%.4f %.4f %.4f", DICE(0.5, 2), DICE(0.5, 2), DICE(0.5, 2)), set(i + 1, "scale", text);
            snprintf(text, sizeof text, "%.3f", DICE(-360, 360)), set(i + 1, "turn", text);
            snprintf(text, sizeof text, "%.3f", DICE(-180, 180)), set(i + 1, "pitch", text);
            snprintf(text, sizeof text, "%.3f", DICE(-180, 180)), set(i + 1, "roll", text);
        }
        ticks(2);
        show(NULL);
        for (uint32_t i = 0; i < 4; i++) {
            tower[i] = stands_in(i ? &tower[i - 1] : &ground, &world.things[i]);
            const Item3D *one = item(i + 1);
            const double corner[3] = {0.5, 1, -0.5};
            double there[3] = {0};
            float middle[3], point[3] = {0};
            for (int k = 0; k < 3; k++) {
                middle[k] = one->gpu.row[k][3], point[k] = one->gpu.row[k][3], there[k] = tower[i].at[k];
                for (int n = 0; n < 3; n++) there[k] += tower[i].turn[k * 3 + n] * tower[i].scale[n] * corner[n], point[k] += one->gpu.row[k][n] * (float)corner[n];
            }
            worst = fmax(worst, fmax(apart(middle, tower[i].at), apart(point, there)));
            flat = fmax(flat, apart(world.bodies[i].at, tower[i].at));
            const Place3D place = room_place(&world, i, NULL, 1);
            CHECK(place.m[3] == middle[0] && place.m[7] == middle[1] && place.m[11] == middle[2]);
        }
        CHECK(apart(sign(0)->at, tower[3].at) < 0.001 && list.lamp_count == 1 && apart(list.lamps[0].at, tower[3].at) < 0.001);
    }
    printf("  a tower of four is at most %.4f mm off; upright, as the rules have it, it would be %.1f m\n", worst * 1000, flat);
    CHECK(worst < 0.001 && flat > 3);

    // On the way between two ticks it goes with it, and nothing jumps when the parent stands upright again.
    room("qge scene 1\n[thing]\nid = 1\nmodel = box\nturn = 30\n[thing]\nid = 2\nparent = 1\nat = 0 2 0\nmodel = box\n");
    const Camera3D camera = room_camera(&world, 1, 1920, 1080);
    float last[3] = {0, 2, 0};
    for (int i = 0; i < 40; i++) {
        char text[32];
        snprintf(text, sizeof text, "%d", i < 15 ? i * 3 : i < 30 ? 90 - i * 3 : 0);
        CHECK(world_begin(&world));
        set(1, "pitch", text);
        world_tick(&world, work);
        for (int k = 0; k <= 4; k++) {
            room_picture(&list, &world, (float)k / 4, NULL, &camera, 0);
            const float now[3] = {item(2)->gpu.row[0][3], item(2)->gpu.row[1][3], item(2)->gpu.row[2][3]};
            const float dx = now[0] - last[0], dy = now[1] - last[1], dz = now[2] - last[2];
            CHECK(dx * dx + dy * dy + dz * dz < 0.03f * 0.03f);
            memcpy(last, now, sizeof last);
        }
    }
    CHECK(last[0] == 0 && last[1] == 2 && last[2] == 0);
    close_art();
}

// ---- signs and fading ----
TEST(room_signs_are_where_the_thing_is) {
    cook_figures(FOLDER "signs/");
    RoomArt *art = open_art(FOLDER "signs/");
    // One in the hand of somebody who strikes, one that nobody sees, one on a thing that is hidden, and a line.
    room("qge scene 1\n[thing]\nid = 1\nkind = hero\nmodel = hero\nat = 1 0 2\nturn = 90\nscale = 1.5 1.5 1.5\nclip = swing\nshape = circle\nradius = 0.4\n"
         "[thing]\nid = 2\nparent = 1\njoint = hand.R\nat = 0 0 0.5\nturn = 20\nmark = arc\nmark_radius = 2\nmark_open = 180\nmark_fill = 0.25\nmark_glow = 2\nmark_color = #10203080\n"
         "[thing]\nid = 3\nmark = disc\nhidden = yes\n[thing]\nid = 4\nhidden = yes\n[thing]\nid = 5\nparent = 4\nmark = spot\n"
         "[thing]\nid = 6\nat = 3 0.5 1\nturn = 90\nscale = 3 1 3\nmark = line\nmark_radius = 4\nmark_width = 0.5\n");
    ticks(9);
    show(art);
    CHECK(list.item_count == 1 && list.mark_count == 3 && list.refused == 0);
    const Handle model = item(1)->handle;
    Pose3D pose;
    Place3D hand;
    CHECK(pose3d_sample(model, draw3d_clip(model, "swing"), world.things[0].clip_time, true, &pose) && pose3d_joint(model, &pose, draw3d_joint(model, "hand.R"), &hand));
    const Place3D body = place3d((const float[3]){1, 0, 2}, 1.57079633f, (const float[3]){1.5f, 1.5f, 1.5f}), held = place3d_mul(&body, &hand);
    float at[3], ahead[3];
    place3d_point(&held, (const float[3]){0, 0, 0.5f}, at);
    place3d_point(&held, (const float[3]){eng_sinf(0.34906585f), 0, 0.5f + eng_cosf(0.34906585f)}, ahead);
    const GpuMark *shade = sign(0), *arc = sign(1), *line = sign(2);              // the shade under the hero lies under all signs
    CHECK(shade->kind == MARK_SPOT && shade->at[0] == 1 && shade->at[2] == 2);
    CHECK(arc->kind == MARK_ARC && at[1] > 0.4f && arc->radius == 2 && near(arc->open, 3.14159265f, 1e-5f) && arc->fill == 0.25f && arc->glow == 3 && arc->color == 0x80302010);
    for (int k = 0; k < 3; k++) CHECK(near(arc->at[k], at[k], 1e-4f));
    CHECK(near(eng_sinf(arc->turn), (ahead[0] - at[0]) / hypotf(ahead[0] - at[0], ahead[2] - at[2]), 1e-3f) && near(eng_cosf(arc->turn), (ahead[2] - at[2]) / hypotf(ahead[0] - at[0], ahead[2] - at[2]), 1e-3f));
    CHECK(line->kind == MARK_LINE && line->at[0] == 3 && line->at[1] == 0.5f && near(line->to[0], 7, 1e-5f) && line->to[1] == 0.5f && near(line->to[2], 1, 1e-5f) && line->radius == 0.25f && line->glow == 1);

    // In a crowd the signs of the game keep their place, and shades are missing. More signs than there is room for: the first ones.
    room("qge scene 1\n[thing]\nname = floor\n");
    for (int i = 0; i < 200; i++) {
        const uint32_t id = world_add(&world);
        set(id, "model", "box"), set(id, "kind", "imp"), set(id, "shape", "circle"), set(id, "radius", "0.3"), set(id, "mark", "ring");
    }
    ticks(1);
    show(NULL);
    CHECK(list.mark_count == MARKS_3D && list.refused == 200 - (MARKS_3D - 200));
    uint32_t rings = 0;
    for (uint32_t i = 0; i < list.mark_count; i++) rings += sign(i)->kind == MARK_RING;
    CHECK_EQ(rings, 200);
    for (int i = 0; i < 100; i++) set(world_add(&world), "mark", "disc");
    show(NULL);
    rings = 0;
    for (uint32_t i = 0; i < list.mark_count; i++) rings += sign(i)->kind == MARK_RING;
    CHECK(list.mark_count == MARKS_3D && rings == 200 && list.refused == 200 + 300 - MARKS_3D);
    close_art();

    RoomArt *crowd = open_art(FOLDER "full/");                       // whoever makes the game hears of what is missing, once
    show(crowd);
    show(crowd);
    CHECK_EQ(times("more than 256 marks, and the rest is missing"), 1);
    CHECK_EQ(times("models and sprites"), 0);
    room("qge scene 1\n[thing]\nname = floor\n");
    for (int i = 0; i < 600; i++) {
        const uint32_t id = world_add(&world);
        set(id, "model", "box"), set(id, "sprite", "none");
    }
    show(crowd);
    show(crowd);
    CHECK_EQ(times("more than 1024 models and sprites, and the rest is missing"), 1);
    CHECK_EQ(times("more than 256 marks"), 1);
    close_art();
}

TEST(room_fading_takes_all_of_a_thing) {
    cook_figures(FOLDER "fading/");
    RoomArt *art = open_art(FOLDER "fading/");
    room("qge scene 1\n[thing]\nid = 1\nkind = imp\nmodel = hero\nshape = circle\nradius = 0.4\ntint = #ffffff80\nlamp = #ffffff\nlamp_range = 4\nlamp_power = 2\nmark = disc\nmark_color = #ffffffc8\n"
         "[thing]\nid = 2\nparent = 1\nsprite = ghost\n[thing]\nid = 3\nparent = 1\njoint = hand.R\nmodel = sword\nfade_ticks = 6\n[thing]\nid = 4\nmodel = nothing\n[thing]\nid = 5\nsprite = nothing\n");
    ticks(1);
    show(art);
    CHECK(list.item_count == 5 && list.lamp_count == 1 && list.mark_count == 2);
    const float half = 128.0f / 255, shade = (float)(sign(0)->color >> 24);
    CHECK(near(item(1)->gpu.tint[3], half, 1e-5f) && item(2)->gpu.tint[3] == 1 && near(item(3)->gpu.tint[3], 0.8f, 1e-5f) && !item(4)->see_through);
    set(1, "fade_ticks", "11"), set(4, "fade_ticks", "11"), set(5, "fade_ticks", "11");
    for (int tick = 1; tick <= 11; tick++) {                        // ten steps down, the last of them to nothing
        ticks(1);
        const Camera3D camera = room_camera(&world, 1, 1920, 1080);
        const float left = 1 - (float)tick / 10, before = 1 - (float)(tick - 1) / 10;
        room_picture(&list, &world, 0.5f, art, &camera, 0);            // between two ticks it is between the two
        if (tick <= 10) CHECK(item(4) && near(item(4)->gpu.tint[3], (left + before) / 2, 1e-4f));
        show(art);
        CHECK(list.refused == 0);
        if (tick >= 10) { CHECK(list.item_count + list.mark_count + list.lamp_count == 0); continue; }
        CHECK(near(item(1)->gpu.tint[3], half * left, 1e-4f) && near(item(2)->gpu.tint[3], left, 1e-4f) && near(item(4)->gpu.tint[3], left, 1e-4f) && near(item(5)->gpu.tint[3], left, 1e-4f));
        CHECK((item(3) != NULL) == (tick < 4) && (tick >= 4 || near(item(3)->gpu.tint[3], left * (0.8f - 0.2f * (float)tick), 1e-4f)));         // the sword goes with whoever holds it, and by itself
        CHECK(list.mark_count == 2 && near((float)(sign(1)->color >> 24), 200 * left, 0.51f) && near((float)(sign(0)->color >> 24), shade * left, 1.01f) && near(list.lamps[0].light[0], 2 * left, 1e-4f));
    }
    set(1, "fade_ticks", "0");                                      // whole again
    ticks(1);
    show(art);
    CHECK(near(item(1)->gpu.tint[3], half, 1e-5f) && near(list.lamps[0].light[0], 2, 1e-4f) && list.mark_count == 2);
    close_art();
}

// ---- signs, pixel by pixel ----
// How much of a sign is at a point, `x` metres to its side and `z` metres ahead of it. Worked out from what the properties say and not
// copied from the shader. Below 0: too near to an edge to say, for edges are soft.
static float sign_at(const Thing *t, float x, float z) {
    const float far = hypotf(x, z), EDGE = 0.03f;
    float inside = t->mark_radius - far, part = far / t->mark_radius, band = t->mark_width;
    if (t->mark == SIGN_SPOT) return inside > 0 ? (1 - part * part) * (1 - part * part) : 0;
    if (t->mark == SIGN_LINE) {
        inside = min3f(t->mark_width / 2 - fabsf(x), min3f(z, t->mark_radius - z)), part = z / t->mark_radius, band = 0.06f;
    } else if (t->mark == SIGN_ARC && t->mark_open < 360) {
        const float beyond = fabsf(eng_atan2f(x, z)) - t->mark_open / 2 * 0.0174532925f;             // 0 on its straight side
        const float side = fabsf(beyond) < 1.57079633f ? far * eng_sinf(fabsf(beyond)) : far;
        inside = beyond > 0 ? -side : min3f(inside, side);
    }
    if (fabsf(inside) < EDGE || (inside > 0 && fabsf(inside - band) < EDGE)) return -1;
    if (inside < 0) return 0;
    if (inside < band) return 1;
    if (t->mark == SIGN_RING) return 0;
    return fabsf(part - t->mark_fill) * t->mark_radius < EDGE ? -1 : part < t->mark_fill ? 0.55f : 0.22f;
}

TEST(room_gpu_signs) {
    if (!test_option("gpu", 0)) { printf("  skipped, needs --gpu=1\n"); return; }
    enum { WIDE = 640, HIGH = 480 };
    static uint8_t pixels[WIDE * HIGH * 4];
    static const struct { const char *kind, *radius, *width, *open, *fill; } SIGNS[] = {
        {"disc", "1.3", "0.1", "90", "0.6"}, {"ring", "1.1", "0.3", "90", "1"}, {"arc", "1.5", "0.12", "100", "0.5"}, {"arc", "1.2", "0.1", "230", "0.7"}, {"line", "2", "0.5", "90", "0.4"}, {"spot", "1.4", "0", "90", "1"}};
    open_with(GPU_OFFSCREEN, NULL);
    const GpuTexture target = gpu_texture(WIDE, HIGH, 1, GPU_RGBA8, true, "signs");
    const Camera3D above = {.distance = 10, .tilt = 1.57079633f, .height = 5};    // no perspective: 96 pixels are a metre, +x is right and +z is down
    float worst = 0;
    for (int way = 0; way < 3; way++) for (size_t n = 0; n < sizeof SIGNS / sizeof *SIGNS; n++) {
        // Alone. Or on something that stands, turns and is twice as large. Or alone, and half of it is gone.
        room("qge scene 1\n[scene]\nbackground = #000000\nvignette = 0\nbloom = 0\nfog_end = 0\n[thing]\nid = 1\nat = 0.4 0 -0.3\nturn = 50\nscale = 2 2 2\n"
             "[thing]\nid = 2\nat = 0.3 0 -0.2\nturn = -200\nscale = 1.5 1 0.7\nmark_color = #ffffffcc\n");
        if (way == 1) set(2, "parent", "1");
        set(2, "mark", SIGNS[n].kind), set(2, "mark_radius", SIGNS[n].radius), set(2, "mark_width", SIGNS[n].width), set(2, "mark_open", SIGNS[n].open), set(2, "mark_fill", SIGNS[n].fill);
        if (way == 2) set(2, "fade_ticks", "5"), ticks(2);
        const float s = eng_sinf(0.872664626f), c = eng_cosf(0.872664626f);
        const float x = way == 1 ? 0.4f + 2 * (0.3f * c - 0.2f * s) : 0.3f, z = way == 1 ? -0.3f + 2 * (-0.2f * c - 0.3f * s) : -0.2f, turn = (way == 1 ? -150 : -200) * 0.0174532925f;
        room_picture(&list, &world, 1, NULL, &above, 0);
        CHECK(list.mark_count == 1 && gpu_begin(NULL, NULL));
        draw3d_upload(&(View3D){.list = &list, .target = target, .w = WIDE, .h = HIGH, .scale = 1, .stairs = true}, 1);
        draw3d_draw(0);
        gpu_end();
        CHECK(gpu_readback(target, pixels, sizeof pixels));
        uint32_t compared = 0, seen = 0, wrong = 0;
        for (uint32_t py = 0; py < HIGH; py++) for (uint32_t px = 0; px < WIDE; px++) {
            const float dx = ((float)px + 0.5f - WIDE / 2) / 96 - x, dz = ((float)py + 0.5f - HIGH / 2) / 96 - z;
            const float part = sign_at(&world.things[1], dx * eng_cosf(turn) - dz * eng_sinf(turn), dx * eng_sinf(turn) + dz * eng_cosf(turn));
            if (part < 0) continue;
            const float light = part * 0.8f * (way == 2 ? 0.5f : 1);
            float want[3];
            screen_reference((const float[3]){light, light, light}, 1, want);
            const float off = fabsf((float)pixels[(py * WIDE + px) * 4] - want[0]);
            compared++, seen += part > 0, wrong += off > 4;
            worst = max3f(worst, off);
        }
        if (compared < WIDE * HIGH * 8 / 10 || seen < 2000 || wrong) printf("  %s, way %d: %u compared, %u of them in the sign, %u wrong\n", SIGNS[n].kind, way, compared, seen, wrong), CHECK(false);
    }
    printf("  worst pixel: %.1f of 255\n", (double)worst);
    close_art();
}

TEST(room_picture_blends_clips) {
    cook_figures(FOLDER "blend/");
    RoomArt *art = open_art(FOLDER "blend/");
    room("qge scene 1\n[thing]\nid = 1\nmodel = hero\nclip = idle\nclip_blend = 0.2\n");
    ticks(20);
    set(1, "clip", "swing");
    const Handle model = art_find(art, "hero", false)->handle;
    const Thing *t = &world.things[0];
    float most = 0;
    for (int tick = 0; tick < 14; tick++) {                         // a fifth of a second is twelve ticks
        show(art);
        Pose3D want, old;
        static Place3D skin[JOINTS_3D];
        CHECK(pose3d_sample(model, draw3d_clip(model, "swing"), t->clip_time, true, &want) && pose3d_sample(model, draw3d_clip(model, "idle"), (float)(20 + tick) / 60, true, &old));     // which plays on
        const float part = 1 - (float)tick / 12;
        if (part > 0) pose3d_blend(&want, &old, part);
        pose_skin(model_find(model), &want, skin);
        const Place3D *got = &list.joints[item(1)->gpu.joints - 1];
        for (int j = 0; j < FIGURE_JOINTS; j++) for (int k = 0; k < 12; k++) most = max3f(most, fabsf(got[j].m[k] - skin[j].m[k]));
        ticks(1);
    }
    CHECK(most < 1e-4f);
    close_art();
}

// How far the hand, the head and a foot jump, in metres in a tick: how much faster or slower they are than a tick ago.
static float hardest_jerk(RoomArt *art, float places[3][3][3], int seen) {
    static const char *const JOINTS[] = {"hand.R", "head", "foot.L"};
    float hardest = 0;
    memmove(places[0], places[1], 2 * sizeof places[0]);
    for (int j = 0; j < 3; j++) {
        const Place3D at = room_place(&world, world_index(&world, (uint32_t)j + 2), art, 1);
        CHECK(strcmp(world.things[j + 1].joint, JOINTS[j]) == 0);
        float jerk = 0;
        for (int k = 0; k < 3; k++) {
            places[2][j][k] = at.m[k * 4 + 3];
            const float by = places[2][j][k] - 2 * places[1][j][k] + places[0][j][k];
            jerk += by * by;
        }
        if (seen >= 2) hardest = max3f(hardest, sqrtf(jerk));
    }
    return hardest;
}

// A blow out of a run, a dash out of the blow that has just begun, and back: nothing jumps, although each comes before the last is over.
TEST(room_picture_does_not_jump_when_clips_interrupt_each_other) {
    cook_figures(FOLDER "cut/");
    RoomArt *art = open_art(FOLDER "cut/");
    float worst[2] = {0};
    for (int way = 0; way < 2; way++) {                            // 1: as if only the last clip was remembered, for comparison
        room("qge scene 1\n[thing]\nid = 1\nmodel = hero\nclip = walk\nclip_blend = 0.15\n[thing]\nid = 2\nparent = 1\njoint = hand.R\n"
             "[thing]\nid = 3\nparent = 1\njoint = head\n[thing]\nid = 4\nparent = 1\njoint = foot.L\n");
        ticks(7);
        float places[3][3][3];
        for (int tick = 0; tick < 48; tick++) {                    // the last blow is over after 51
            if (tick == 10) set(1, "clip", "swing");
            if (tick == 14) set(1, "clip", "idle");
            if (tick == 17) set(1, "clip", "walk");
            if (tick == 21) set(1, "clip", "swing");
            if (way && world.figure_count) memset(&world.figures[0].past[1], 0, 2 * sizeof world.figures[0].past[1]);
            worst[way] = max3f(worst[way], hardest_jerk(art, places, tick));
            ticks(1);
        }
    }
    printf("  hardest jerk %.1f cm in a tick, with one clip remembered it was %.1f\n", (double)worst[0] * 100, (double)worst[1] * 100);
    CHECK(worst[0] < 0.3f && worst[1] > 3 * worst[0]);           // the blow alone is as fast as that
    close_art();
}

// Layers, a clip in step, an added one and an aim, against the same made by hand from the poses.
TEST(room_picture_lays_clips_over_each_other) {
    cook_figures(FOLDER "over/");
    RoomArt *art = open_art(FOLDER "over/");
    room("qge scene 1\n[thing]\nid = 1\nmodel = hero\nclip = walk\nclip_length = 0.7\n");
    ticks(9);
    char why[WORLD_WHY];
    CHECK(world_mix(&world, 1, "idle", 0.4f, why) && world_aim(&world, 1, "head", 50, 10, why));
    CHECK(world_play(&world, 1, &(ClipPlay){.clip = "swing", .from = "arm.R", .speed = 1, .length = 0.5f, .blend = 0.1f, .time = -1}, why));
    CHECK(world_play(&world, 1, &(ClipPlay){.clip = "swing", .from = "", .add = true, .speed = 0.5f, .length = 0.5f, .blend = 0.2f, .time = -1}, why));
    const Handle model = art_find(art, "hero", false)->handle;
    const int32_t walk = draw3d_clip(model, "walk"), idle = draw3d_clip(model, "idle"), swing = draw3d_clip(model, "swing");
    float most = 0;
    for (int tick = 0; tick < 20; tick++) {
        show(art);
        const Figure *f = world_figure(&world, 1);
        const float time = world.things[0].clip_time;
        Pose3D want, other, first;
        static Place3D skin[JOINTS_3D];
        pose3d_sample(model, walk, time, true, &want), pose3d_sample(model, idle, time / 0.7f * draw3d_clip_seconds(model, idle), true, &other);
        pose3d_blend(&want, &other, 0.4f);
        pose3d_sample(model, swing, (float)tick / 60, false, &other);
        pose3d_over(model, &want, &other, ARM_R, min3f((float)tick / 6, 1));
        pose3d_sample(model, swing, (float)tick / 120, false, &other), pose3d_sample(model, swing, 9, false, &first);
        pose3d_add(model, &want, &other, &first, -1, min3f((float)tick / 12, 1));
        pose3d_aim(model, &want, HEAD, f->aim_turn * 0.0174532925f, f->aim_pitch * 0.0174532925f);
        pose_skin(model_find(model), &want, skin);
        const Place3D *got = &list.joints[item(1)->gpu.joints - 1];
        for (int j = 0; j < FIGURE_JOINTS; j++) for (int k = 0; k < 12; k++) most = max3f(most, fabsf(got[j].m[k] - skin[j].m[k]));
        ticks(1);
    }
    CHECK(most < 1e-4f);
    // Names that the model does not have are said once, and the figure moves as if nobody had asked.
    world_stop(&world, 1, NULL), ticks(30);
    CHECK(world_play(&world, 1, &(ClipPlay){.clip = "swing", .from = "tail", .speed = 1, .length = 1, .blend = 0, .time = -1}, why) && world_aim(&world, 1, "wing", 9, 9, why));
    ticks(1), show(art), show(art);
    CHECK(times("tail") == 1 && times("wing") == 1);
    close_art();
}

TEST(room_picture_blends_from_the_end_of_a_clip) {
    cook_figures(FOLDER "end/");
    RoomArt *art = open_art(FOLDER "end/");
    room("qge scene 1\n[thing]\nid = 1\nmodel = hero\nclip = swing\nclip_length = 0.5\nclip_loop = no\nclip_blend = 0.2\n");
    ticks(200);                                                     // long over: it stands as in the last picture of the blow
    const Handle model = art_find(art, "hero", false)->handle;
    Pose3D end;
    static Place3D skin[JOINTS_3D];
    CHECK(pose3d_sample(model, draw3d_clip(model, "swing"), 1000, false, &end));
    pose_skin(model_find(model), &end, skin);
    float most = 0;
    for (int clip = 0; clip < 2; clip++) {                          // and so it does in the first moment of the next clip
        show(art);
        const Place3D *got = &list.joints[item(1)->gpu.joints - 1];
        for (int j = 0; j < FIGURE_JOINTS; j++) for (int k = 0; k < 12; k++) most = max3f(most, fabsf(got[j].m[k] - skin[j].m[k]));
        set(1, "clip", "idle");
    }
    CHECK(most < 1e-4f);
    close_art();
}

TEST(room_picture_of_a_crowd) {
    cook_figures(FOLDER "crowd/");
    RoomArt *art = open_art(FOLDER "crowd/");
    room("qge scene 1\n[thing]\nname = floor\n");
    for (int i = 0; i < 200; i++) {                                 // everybody goes over from one animation to the next, and holds a sword
        char at[64], who[16];
        const uint32_t id = world_add(&world), sword = world_add(&world);
        snprintf(at, sizeof at, "%d 0 %d", i % 20 - 10, i / 20 - 5);
        snprintf(who, sizeof who, "%u", id);
        set(id, "at", at), set(id, "model", "hero"), set(id, "clip", "walk"), set(id, "clip_blend", "2");
        set(sword, "parent", who), set(sword, "model", "sword"), set(sword, "joint", "hand.R");
    }
    ticks(2);
    for (uint32_t i = 1; i < world.count; i += 2) set(world.things[i].id, "clip", "swing");
    ticks(5);
    uint64_t best = UINT64_MAX;
    for (int i = 0; i < 20; i++) {
        const uint64_t start = plat_now_ns();
        show(art);
        const uint64_t took = plat_now_ns() - start;
        if (took < best) best = took;
    }
    CHECK(list.item_count == 400 && list.refused == 0 && list.joint_count == 200 * FIGURE_JOINTS);
    printf("  200 figures in two clips with a sword each: %.2f ms\n", (double)best / 1e6);
    close_art();
}

TEST(room_picture_keeps_the_lamps_that_matter) {
    open_art(NULL);
    room("qge scene 1\n[scene]\ncamera_follow = hero\n[thing]\nid = 1\nname = hero\n");
    for (int i = 0; i < 60; i++) {                                  // a street of lamps along x, two metres apart
        char at[64];
        const uint32_t id = world_add(&world);
        snprintf(at, sizeof at, "%d 0 0", i * 2);
        set(id, "at", at), set(id, "lamp", "#ffffff"), set(id, "lamp_range", "6"), set(id, "lamp_power", "2");
    }
    // Walk along the street: the brightness of a lamp never jumps, and the near ones are always there.
    float was[200] = {0}, jump = 0;
    ticks(1);
    for (int step = 0; step <= 1100; step++) {
        char at[64];
        float now[200] = {0};
        snprintf(at, sizeof at, "%d.%d 0 0", step / 10, step % 10);
        set(1, "at", at);
        world.camera.placed = false;
        ticks(1);
        show(NULL);
        CHECK_EQ(list.lamp_count, LAMPS_3D);
        for (uint32_t i = 0; i < list.lamp_count; i++) now[(int)(list.lamps[i].at[0] / 2 + 0.5f)] = list.lamps[i].light[0];
        for (int i = 0; i < 60; i++) {
            if (step) jump = max3f(jump, fabsf(now[i] - was[i]));
            if (fabsf((float)i * 2 - (float)step / 10) < 25) CHECK(near(now[i], 2, 1e-4f));
            was[i] = now[i];
        }
    }
    CHECK(jump < 0.21f);                                            // it comes up over two metres, and every step makes ten centimetres at both ends
    // A calm lamp is always the same. One in the wind changes, is never brighter than it was set, and goes out for nobody.
    const uint32_t lamp = world.things[1].id;
    set(1, "at", "0 0 0"), set(lamp, "lamp_flicker", "1");
    world.camera.placed = false;
    float low = 9, high = 0;
    for (int i = 0; i < 600; i++) {
        ticks(1);
        show(NULL);
        for (uint32_t k = 0; k < list.lamp_count; k++) {
            if (near(list.lamps[k].at[0], 0, 0.1f)) low = min3f(low, list.lamps[k].light[0]), high = max3f(high, list.lamps[k].light[0]);
            if (near(list.lamps[k].at[0], 2, 0.1f)) CHECK(near(list.lamps[k].light[0], 2, 1e-4f));
        }
    }
    CHECK(low > 0.6f && low < 1.2f && high > 1.6f && high <= 2.0001f);
    close_art();
}

// A spark that is over bursts into others, in the air or where it lands, always the same ones; and what it leaves behind lies on its way.
TEST(room_sparks_make_sparks) {
    open_art(NULL);
    room("qge scene 1\n[thing]\nat = 0 0 0\n");
    static Sparks s;
    const ScriptSparks shot = {.y = 1, .speed = 3, .up = 6, .width = 360, .size = 0.1f, .seconds = 1, .gravity = 12, .glow = 2, .count = 8, .color = 0xFFB050FFu, .trail = 0.1f,
        .into = {.speed = 2, .up = 2, .size = 0.05f, .seconds = 0.4f, .gravity = 10, .glow = 1, .count = 5, .color = 0xFF0000FFu}};
    for (int lands = 0; lands < 2; lands++) {
        ScriptSparks b = shot;
        b.into.lands = lands;
        if (lands) b.seconds = 8;                                   // long enough for every one to come down
        sparks_start(&s, &b, 100, 1);
        uint32_t most = 0, large = 0;
        float last_large = 0;
        for (uint32_t tick = 100; tick < 700; tick++) {
            static float first[SPARKS_3D * 16];
            for (int run = 0; run < 2; run++) {
                list3d_clear(&list);
                sparks_draw(&list, &world, &s, NULL, tick, 1, 0);
                if (!run) memcpy(first, list.sparks, list.spark_count * sizeof(GpuSpark));
                else CHECK_EQ(memcmp(first, list.sparks, list.spark_count * sizeof(GpuSpark)), 0);
            }
            uint32_t small = 0;
            large = 0;
            for (uint32_t i = 0; i < list.spark_count; i++) {
                const GpuSpark *k = &((const GpuSpark *)list.sparks)[i];
                const bool red = (k->color & 0xFFFFFF) == 0xFF;
                small += red, large += !red;
                if (lands && red) CHECK(k->at[1] < 0.3f);               // they come up from the ground
                CHECK(k->at[1] >= 0);
            }
            if (large) last_large = (float)(tick - 100) / 60;
            CHECK(small % 5 == 0 || small < 40);
            CHECK(list.band_count == large * 8 || tick == 100);
            most = small > most ? small : most;
        }
        printf("  %s: up to %u small ones, the last large one after %.2f s\n", lands ? "on the ground" : "in the air", most, (double)last_large);
        CHECK(most >= 5 && large == 0 && last_large > 0.4f && last_large < 1.5f);
        CHECK(list.spark_count == 0);
        s.next = 0;
    }
    close_art();
}

// A blade that is swung around once in 20 ticks: the band lies on the circle, also between the ticks, where straight lines would cut
// corners. What was taken back is gone, and whoever is taken away leaves the band to thin out.
TEST(room_blades_leave_a_band) {
    open_art(NULL);
    room("qge scene 1\n[thing]\nid = 1\nat = 0 1 0\nroll = 90\ntrail_seconds = 0.15\ntrail_blade = 2\ntrail = #ff8000\n[thing]\nid = 2\nat = 5 1 0\ntrail_seconds = 0.2\n");
    static Trails t;
    float worst = 0;
    for (uint32_t tick = 1; tick <= 40; tick++) {
        char turn[32], at[64];
        snprintf(turn, sizeof turn, "%d", (int)tick * 18), snprintf(at, sizeof at, "%.3f 1 0", 5 + 0.4 * tick);
        world_begin(&world), set(1, "turn", turn), set(2, "at", at);
        trails_note(&t, &world, NULL, tick, 1);
        for (int k = 1; k <= 4 && tick > 12; k++) {
            list3d_clear(&list);
            trails_draw(&list, &t, tick, 1, (float)k / 4);
            uint32_t of_blade = 0;
            for (uint32_t i = 0; i < list.band_count; i++) {
                const GpuBand *b = &((const GpuBand *)list.bands)[i];
                if (!b->blade) { CHECK(near(b->at[1] + b->to[1], 2, 1e-3f)); continue; }
                of_blade++;
                const float reach = sqrtf(b->to[0] * b->to[0] + b->to[2] * b->to[2]);
                worst = max3f(worst, fabsf(reach - 2));
                CHECK(near(b->to[1], 1, 1e-3f) && near(b->at[0], 0, 1e-4f) && (b->color & 0xFFFFFF) == 0x0080FF);
            }
            CHECK(of_blade >= 70 && of_blade <= 74);                     // 9 ticks, eight pieces each
            CHECK(list.band_count > of_blade);
        }
    }
    printf("  the band is at most %.1f mm beside the circle of 2 m\n", (double)worst * 1000);
    CHECK(worst < 0.002f);                                          // a straight line between two ticks would be 25 mm beside it

    // Taken back ten ticks: the band ends where the blade was then.
    list3d_clear(&list);
    trails_draw(&list, &t, 30, 1, 1);
    const GpuBand *front = list.bands;
    const uint32_t both = list.band_count;
    CHECK(both > 20 && near(front->to2[0] * front->to2[0] + front->to2[2] * front->to2[2], 4, 0.1f));
    // Another room knows nothing of it, and after the end it gets shorter until nothing is left.
    list3d_clear(&list);
    trails_draw(&list, &t, 40, 2, 1);
    CHECK_EQ(list.band_count, 0);
    uint32_t before = 1000;
    for (uint32_t tick = 41; tick < 60; tick++) {
        list3d_clear(&list);
        trails_draw(&list, &t, tick, 1, 1);
        CHECK(list.band_count <= before);
        before = list.band_count;
    }
    CHECK_EQ(before, 0);
    // A jump across the room is no movement.
    set(2, "at", "-30 1 0");
    trails_note(&t, &world, NULL, 41, 1);
    list3d_clear(&list);
    trails_draw(&list, &t, 41, 1, 1);
    for (uint32_t i = 0; i < list.band_count; i++) CHECK(((const GpuBand *)list.bands)[i].blade);
    // Three ticks for half a circle are enough to see a circle, for between two ticks it turns as in the picture.
    room("qge scene 1\n[thing]\nid = 1\nat = 0 1 0\nroll = 90\ntrail_seconds = 0.15\ntrail_blade = 2\n");
    static Trails fast;
    for (uint32_t tick = 1; tick <= 4; tick++) {
        char turn[32];
        snprintf(turn, sizeof turn, "%d", (int)tick * 60);
        world_begin(&world), set(1, "turn", turn);
        trails_note(&fast, &world, NULL, tick, 1);
    }
    list3d_clear(&list);
    trails_draw(&list, &fast, 4, 1, 1);
    worst = 0;
    for (uint32_t i = 0; i < list.band_count; i++) {
        const GpuBand *b = &((const GpuBand *)list.bands)[i];
        worst = max3f(worst, fabsf(sqrtf(b->to[0] * b->to[0] + b->to[2] * b->to[2]) - 2));
    }
    CHECK(list.band_count >= 24 && worst < 0.02f);
    // More than 32: the others go without, and nothing breaks.
    char text[8192];
    size_t n = (size_t)snprintf(text, sizeof text, "qge scene 1\n");
    for (int i = 0; i < 40; i++) n += (size_t)snprintf(text + n, sizeof text - n, "[thing]\nid = %d\nat = %d 0 0\ntrail_seconds = 1\n", i + 1, i);
    room(text);
    for (uint32_t tick = 50; tick < 60; tick++) trails_note(&t, &world, NULL, tick, 2);
    uint32_t used = 0;
    for (int i = 0; i < TRAILS; i++) used += t.list[i].room == 2 && t.list[i].tick[59] == 59;
    CHECK_EQ(used, TRAILS);
    close_art();
}

// What a scene says about a lamp is what the picture gets: a lantern on a turned arm, a spotlight, and who may have shadows when there are too many.
TEST(room_lamps_reach_the_picture) {
    open_art(NULL);
    room("qge scene 1\n[thing]\nid = 1\nat = 0 0 0\n[thing]\nid = 2\nat = 1 0 0\nturn = 90\nlamp_range = 5\nlamp_shadow = 0.5\nlamp_gap = 0.3\nlamp_baked = yes\n"
         "lamp_angle = 60\nlamp_tilt = 30\nlamp_soft = 0.7\n[thing]\nid = 3\nmodel = box\nbaked = 0.25\nat = 40 0 0\n");
    show(NULL);
    CHECK_EQ(list.lamp_count, 1);
    const Lamp3D *l = &list.lamps[0];
    CHECK(near(l->shadow, 0.5f, 1e-5f) && near(l->gap, 0.3f, 1e-5f) && l->own == 2 && l->in_baked && near(l->angle, 60 * 0.0174532925f, 1e-5f) && near(l->soft, 0.7f, 1e-5f));
    CHECK(near(l->way[0], 0.8660254f, 1e-4f) && near(l->way[1], -0.5f, 1e-4f) && near(l->way[2], 0, 1e-4f));      // a quarter turn looks along +x
    CHECK(near(l->right[0], 0, 1e-4f) && near(l->right[2], 1, 1e-4f));                                            // and has +z at its right hand
    CHECK(list.item_count == 1 && near(list.items[0].gpu.baked, 0.25f, 1e-5f));                                   // private to draw3d, but nobody else says it

    // Nine lanterns: eight have room for their shadows, and the last ones of those fade before one of them goes without.
    char text[4096];
    size_t n = (size_t)snprintf(text, sizeof text, "qge scene 1\n[scene]\ncamera_at = 0 0 0\n");
    for (int i = 0; i < 9; i++) n += (size_t)snprintf(text + n, sizeof text - n, "[thing]\nid = %d\nat = %d 0 0\nlamp_range = 4\nlamp_shadow = 1\n", i + 1, i < 7 ? i : i == 7 ? 9 : 10);
    room(text);
    show(NULL);
    float shadow[10] = {0};
    CHECK_EQ(list.lamp_count, 9);
    for (uint32_t k = 0; k < list.lamp_count; k++) shadow[list.lamps[k].own] = list.lamps[k].shadow;
    for (int i = 1; i <= 7; i++) CHECK(near(shadow[i], 1, 1e-4f));
    CHECK(near(shadow[8], 0.5f, 1e-3f) && shadow[9] == 0);
    close_art();
}

// Whoever clicks on something hits what lies there in the picture, also in a window of another shape.
TEST(room_camera_agrees_with_aiming) {
    static const int WINDOWS[][2] = {{1920, 1080}, {1280, 800}, {1024, 1024}, {3440, 1440}, {700, 900}};
    room("qge scene 1\n[scene]\ncamera_follow = hero\n[thing]\nid = 1\nname = hero\nat = 3 0 -2\n");
    Pcg32 r;
    pcg32_seed(&r, 11, 1);
    float worst = 0;
    for (int i = 0; i < 2000; i++) {
        Scene *s = &world.scene;
        const uint32_t turn = pcg32_below(&r, 360), pitch = pcg32_below(&r, 60), far = pcg32_below(&r, 30), angle = pcg32_below(&r, 50), flat = pcg32_below(&r, 4);
        s->camera_turn = (float)turn, s->camera_pitch = 30 + (float)pitch, s->camera_distance = 4 + (float)far, s->camera_angle = 15 + (float)angle, s->camera_flat = flat == 0;
        const int w = WINDOWS[i % 5][0], h = WINDOWS[i % 5][1];
        const PlatView view = plat_view(w, h);
        const uint32_t ux = pcg32_below(&r, 1920 * 16), uy = pcg32_below(&r, 1080 * 16);
        const InputFrame in = {.cursor_x = (int16_t)ux, .cursor_y = (int16_t)uy};
        Actions a = {0};
        ScriptInput got = {0};
        room_input(&world, &in, &a, &got);
        const Camera3D c = room_camera(&world, 1, (uint32_t)w, (uint32_t)h);
        float x, y;
        if (!camera3d_pixel(&c, (const float[3]){got.aim_x, 0, got.aim_z}, (float)w, (float)h, &x, &y)) continue;        // above the horizon there is no ground
        const float dx = x - (view.x + (float)ux / 16 * view.scale), dy = y - (view.y + (float)uy / 16 * view.scale);
        const float far_away = fabsf(got.aim_x - 3) + fabsf(got.aim_z + 2);      // a hand aims 200 metres from the eye at most
        if (far_away < 140) worst = max3f(worst, max3f(fabsf(dx), fabsf(dy)));
    }
    if (worst > 0.1f) printf("  %g pixels apart\n", (double)worst);
    CHECK(worst < 0.1f);
}

// A blow with a direction moves the camera that way in the room, however it is turned, and nothing else of it.
TEST(room_camera_is_pushed_by_a_blow) {
    room("qge scene 1\n[scene]\ncamera_turn = 30\n[thing]\nid = 1\n");
    static World shaken;
    shaken = world;
    world_shake_along(&shaken, 0.5f, 10, 90);
    for (int i = 0; i <= 2; i++) {                                 // 90 is to the right in the room, not in the picture
        const Camera3D still = room_camera(&world, (float)i / 2, 1920, 1080);
        Camera3D c = room_camera(&shaken, (float)i / 2, 1920, 1080);
        CHECK(fabsf(c.at[0] - still.at[0] - 0.25f * (float)i) < 1e-6f && fabsf(c.at[2] - still.at[2]) < 1e-6f);
        c.at[0] = still.at[0], c.at[2] = still.at[2];
        CHECK(memcmp(&c, &still, sizeof c) == 0);
    }
}

// Drawn between two ticks, at every shape of window: a bar over a head is where the picture has the head, and not where it was at the
// last tick. The room is as restless as it gets: everybody runs, the camera follows softly, turns and shakes.
TEST(room_to_screen_sticks_to_what_is_drawn) {
    static const char SCENE[] = "qge scene 1\n[scene]\ncamera_follow = hero\ncamera_soft = 0.2\ncamera_distance = 14\n"
        "[thing]\nid = 1\nkind = hero\nat = 0 0 0\n[thing]\nid = 2\nkind = imp\nat = 3 0 -2\n[thing]\nid = 3\nkind = imp\nat = -4 0.5 2\n"
        "[thing]\nid = 4\nmodel = box\nparent = 2\nat = 0.5 1 0\n[thing]\nid = 5\nmodel = box\nat = 1 0 -5\n";
    static const char SCRIPT[] = "local hero, imp = { model = 'box' }, { model = 'cone' }\n"
        "function hero.on_tick(me, state) state.n = state.n + 1 me.x = 6 * qge.sin(state.n * 3) me.z = me.z - 0.05 qge.room().camera_turn = state.n qge.shake(0.2, 9) end\n"
        "function imp.on_tick(me, state) me.x, me.y, me.turn, me.roll = me.x + 0.12, 1 + qge.sin(state.n * 9), state.n * 5, 50 * qge.sin(state.n * 4) end\n"
        "local g = { scene = 'one', kinds = { hero = hero, imp = imp } }\n"
        "function g.new_state() return { n = 0 } end\n"
        "local function dot(size, x, y, seen) qge.draw_rect(x, y, size, seen and 2 or 1, 0xFF0000FF) end\n"
        "function g.on_draw(state)\n"
        "  for _, t in ipairs(qge.things()) do dot(t.id, qge.to_screen(t, 1.25)) end\n"
        "  local t = qge.things('imp')[1]\n"
        "  dot(10, qge.to_screen(t.x, t.y + 1.25, t.z)) dot(11, qge.to_screen(1, 0, -5)) dot(12, qge.to_screen(900, 0, -900))\n"
        "end\nreturn g\n";
    static const int WINDOWS[][2] = {{1920, 1080}, {1280, 720}, {3840, 2160}, {1280, 800}, {3440, 1440}, {700, 900}};
    static const float ALPHAS[] = {0.5f, 0, 0.1f, 0.9f, 1};
    open_art(NULL);                                                // there are the built-in shapes
    static DrawList desk, lens;
    void *own = malloc(session_bytes());
    Session *s = session_create(own, session_bytes(), 1, hear);
    CHECK(s && draw_list_init(&desk, &memory, 4096, 64, 64) && draw_list_init(&lens, &memory, 4096, 64, 64));
    CHECK(session_set_scene(s, "one", SCENE, strlen(SCENE)) && session_load_scripts(s, &(ScriptFile){"main.lua", SCRIPT, strlen(SCRIPT)}, 1) && session_start(s, 1));
    SimRules rules = session_rules(s);
    const InputFrame in = {0};
    float worst = 0, trembles = 0;
    int compared = 0, hidden = 0, behind = 0;
    for (int tick = 0; tick < 240; tick++) {
        CHECK(rules.step(s, &in));
        const int w = WINDOWS[tick % 6][0], h = WINDOWS[tick % 6][1];
        const float alpha = ALPHAS[tick % 5];
        const PlatView view = plat_view(w, h);
        session_draw(s, alpha, view, w, h, 0, 0, &desk, &lens);
        session_draw_room(s, alpha, &list, NULL, (uint32_t)w, (uint32_t)h);
        if (*session_error(s)) { printf("  %s\n", session_error(s)); break; }
        CHECK_EQ(s->command_count, 8);
        for (uint32_t i = 0; i < s->command_count; i++) {
            const DrawCommand *c = &s->commands[i];
            const Item3D *of = item(c->w == 10 ? 2 : c->w == 11 ? 5 : (uint32_t)c->w);
            if (!of) { CHECK(c->w > 11); continue; }
            float x, y;
            if (!camera3d_pixel(&list.camera, (const float[3]){of->gpu.row[0][3], of->gpu.row[1][3] + (c->w == 11 ? 0 : 1.25f), of->gpu.row[2][3]}, (float)w, (float)h, &x, &y)) {
                CHECK(c->x == -100000 && c->y == -100000 && c->h == 1);
                behind++;
                continue;
            }
            if (fabsf(x) > 9e4f * view.scale || fabsf(y) > 9e4f * view.scale) { CHECK(c->h == 1); continue; }        // so far out, 100000 is the end
            const float off = max3f(fabsf(x - (view.x + (float)c->x * view.scale)), fabsf(y - (view.y + (float)c->y * view.scale)));     // pixels of this window
            if (c->w == 10) trembles = alpha < 1 && c->h == 2 ? max3f(trembles, off) : trembles;
            else worst = max3f(worst, off), compared++;
            if (c->w == 10) continue;
            CHECK(off <= 0.5f * view.scale + 0.01f);               // rounded to a whole unit of the canvas, and nothing else
            if (x > 1 && y > 1 && x < (float)w - 1 && y < (float)h - 1) CHECK_EQ(c->h, 2);
            if (x < -1 || y < -1 || x > (float)w + 1 || y > (float)h + 1) CHECK_EQ(c->h, 1), hidden++;
        }
        const DrawCommand *far = &s->commands[7];                  // 900 metres away: in front of the camera or behind it, but never to be seen
        CHECK(far->w == 12 && far->h == 1 && far->x >= -100000 && far->x <= 100000 && far->y >= -100000 && far->y <= 100000);
    }
    printf("  %d places are at most %.2f pixels off; with the numbers of the last tick it would be %.1f. %d were outside, %d behind the camera\n", compared, (double)worst, (double)trembles, hidden, behind);
    CHECK(compared > 1000 && behind > 50 && trembles > 5 && hidden > 50);
    session_destroy(s);
    free(own);
    close_art();
}

// ---- sparks ----
TEST(room_sparks_repeat) {
    open_art(NULL);
    static Sparks s;
    const ScriptSparks burst = {.x = 1, .y = 1, .z = 2, .speed = 4, .up = 3, .width = 360, .size = 0.08f, .seconds = 0.4f, .gravity = 10, .glow = 2, .count = 12, .color = 0xFFB050FF};
    sparks_start(&s, &burst, 100, 1);
    sparks_start(&s, &burst, 100, 1);                                  // the same again in the same tick flies another way
    static uint8_t first[64 * sizeof(GpuSpark)];
    uint32_t count = 0;
    for (int run = 0; run < 2; run++) {
        list3d_clear(&list);
        sparks_draw(&list, &world, &s, NULL, 103, 1, 0.5f);
        if (!run) memcpy(first, list.sparks, sizeof first), count = list.spark_count;
        CHECK(list.spark_count == count && memcmp(first, list.sparks, count * sizeof(GpuSpark)) == 0);
    }
    CHECK_EQ(count, 24);
    const GpuSpark *k = list.sparks;
    CHECK(memcmp(&k[0], &k[12], sizeof *k) != 0);
    for (uint32_t i = 0; i < count; i++) CHECK(k[i].at[1] > 0 && fabsf(k[i].at[0] - 1) < 0.5f && fabsf(k[i].at[2] - 2) < 0.5f && k[i].size > 0 && k[i].size < 0.1f);
    list3d_clear(&list);
    sparks_draw(&list, &world, &s, NULL, 124, 1, 0);                                 // 0.4 seconds are 24 ticks
    CHECK_EQ(list.spark_count, 0);
    sparks_draw(&list, &world, &s, NULL, 99, 1, 0);                                  // after F9 a burst may lie ahead
    CHECK_EQ(list.spark_count, 0);

    // More than fit: the oldest are missing, and nothing else breaks.
    ScriptSparks many = burst;
    many.count = 200;
    for (int i = 0; i < 300; i++) sparks_start(&s, &many, 200, 1);
    list3d_clear(&list);
    sparks_draw(&list, &world, &s, NULL, 201, 1, 0);
    CHECK(list.spark_count == SPARKS_3D && list.refused == 0);
    close_art();
}

// ---- a whole game ----
// Written to build/room_test/game, where a person can play it, or look at it: shots build/room_test/game <folder> 100 700
#define GAME FOLDER "game/"
static const char *const GAME_FILES[][2] = {
{"main.lua", "local game = { scene = 'day' }\n"
    "game.kinds = { hero = require 'hero', imp = require 'imp', sword = { model = 'sword', joint = 'hand.R' }, ghost = require 'ghost' }\n"
    "function game.new_state() return { wait = 0, night = false } end\n"
    "function game.on_start(state) game.crowd() end\n"
    "function game.crowd()\n"
    "  for i = 1, 9 do local x, z = qge.direction(i * 40) qge.spawn('imp', x * 5, z * 4) end\n"
    "  for i = 1, 3 do qge.spawn('ghost', i * 2 - 4, -4) end\n"
    "end\n"
    "function game.on_tick(state, input)\n"
    "  state.wait = state.wait + 1\n"
    "  if state.wait == 1 and #qge.things('imp') == 0 then game.crowd() end\n"
    "  if state.wait == 600 then state.wait, state.night = 0, not state.night qge.load_scene(state.night and 'night' or 'day') end\n"
    "end\n"
    "return game\n"},
{"hero.lua", "local Hero = { model = 'hero', clip = 'idle', radius = 0.35, solid = true, team = 1, speed = 4 }\n"
    "function Hero.on_spawn(me) me.busy = 0 qge.spawn('sword', 0, 0, { parent = me, y = -0.04 }) end\n"
    "function Hero.hurt(me, from) me.flash_ticks = 5 end\n"
    "function Hero.on_tick(me, state, input)\n"
    "  me.busy = math.max(0, me.busy - 1)\n"
    "  if input:pressed('attack') and me.busy == 0 then\n"
    "    me.busy = 26 me:look_at(input.aim_x, input.aim_z) me:play('swing', { loop = false, again = true, blend = 0.05 })\n"
    "  end\n"
    "  if me.busy == 14 then for _, other in ipairs(qge.hit(me, { distance = 2.4, width = 140 })) do if other.hurt then other:hurt(me) end end end\n"
    "  if me.busy > 0 then return end\n"
    "  local walks = input.move_x ~= 0 or input.move_z ~= 0\n"
    "  if walks then me:move(input.move_x * me.speed / 60, input.move_z * me.speed / 60) me:look_at(me.x + input.move_x, me.z + input.move_z) end\n"
    "  me:play(walks and 'walk' or 'idle')\n"
    "end\n"
    "return Hero\n"},
{"imp.lua", "local Imp = { model = 'imp', clip = 'walk', scale = { 0.85, 0.85, 0.85 }, radius = 0.3, solid = true, team = 2, drag = 8 }\n"
    "function Imp.on_spawn(me) me.clip_time = qge.random(60) / 60 end\n"
    "function Imp.hurt(me, from)\n"
    "  local dx, dz = me.x - from.x, me.z - from.z\n"
    "  local far = math.max(0.1, qge.sqrt(dx * dx + dz * dz))\n"
    "  me.flash_ticks, me.vx, me.vz = 6, dx / far * 7, dz / far * 7\n"
    "  qge.sparks { at = me, y = 1.1, count = 24, turn = qge.turn_to(dx, dz), width = 100, speed = 7, glow = 5, color = 0xFFA040FF }\n"
    "  qge.freeze(3)\n"
    "end\n"
    "function Imp.on_tick(me, state)\n"
    "  local hero = qge.nearest('hero', me)\n"
    "  local dx, dz = me:way_to(hero)\n"
    "  if not dx or me:distance(hero) < 1.4 then me:play('idle') return end\n"
    "  me:play('walk') me:move(dx * 1.5 / 60, dz * 1.5 / 60) me.turn = qge.turn_to(dx, dz)\n"
    "end\n"
    "return Imp\n"},
{"ghost.lua", "local Ghost = { sprite = 'ghost', sprite_height = 1.1, frame_rate = 6, frames = 4, glow = 0.6, flies = true }\n"
    "function Ghost.on_tick(me, state) me.y = 0.3 + 0.1 * qge.sin(state.wait * 4 + me.id * 40) end\n"
    "return Ghost\n"},
#define ROOM(light) "qge scene 1\n[scene]\ncamera_follow = hero\ncamera_at = 0 0.8 0\ncamera_distance = 13\n" light \
    "[thing]\nid = 1\nkind = hero\nat = 0 0 0\n" \
    "[thing]\nname = floor\nmodel = box\nat = 0 -0.1 0\nscale = 24 0.1 16\ntint = #8d8577\nshape = none\n" \
    "[thing]\nmodel = box\nat = 0 0 -8\nscale = 24 2.5 1\ntint = #6b6470\nshape = box\nsolid = yes\nfixed = yes\n" \
    "[thing]\nmodel = cylinder\nat = -5 0 -3\nscale = 1 2.5 1\ntint = #6b6470\nshape = circle\nradius = 0.5\nsolid = yes\nfixed = yes\n" \
    "[thing]\nmodel = cylinder\nat = 5 0 -3\nscale = 1 2.5 1\ntint = #6b6470\nshape = circle\nradius = 0.5\nsolid = yes\nfixed = yes\n" \
    ORB("-4.5", "1") ORB("-1.5", "2") ORB("1.5", "3") ORB("4.5", "4") \
    "[thing]\nsprite = ghost\nsprite_way = lies\nsprite_height = 2\ncolumns = 4\nrows = 1\nat = 3 0.01 2\nturn = 30\n"
#define ORB(x, glow) "[thing]\nmodel = sphere\nat = " x " 1 -6\nscale = 0.4 0.4 0.4\ntint = #ff7030\nshape = none\nglow = " glow "\nlamp = #ff7030\nlamp_range = 5\nlamp_power = " glow "\nlamp_height = 0.2\n"
{"scenes/day.scene", ROOM("")},
{"scenes/night.scene", ROOM("sun = 0.2 0.3 0.52\nsky = 0.05 0.075 0.15\nground = 0.045 0.035 0.06\nbackground = #07070b\nrim = 1.6\nbloom = 0.3\nvignette = 0.35\n")},
};

static App app;
static const PlatInput NO_KEYS = {0};
static bool open_game(void) {
    CHECK(plat_init(PLAT_NULL, "test", 1280, 720, true));
    app.writes_clips = false;
    return app_open(&app, GAME);
}
static size_t clips_file(char *text, size_t cap) {
    const int64_t bytes = plat_read_file(GAME "clips.txt", text, cap - 1);
    text[bytes > 0 ? bytes : 0] = 0;
    return bytes > 0 ? (size_t)bytes : 0;
}

TEST(room_game_with_figures) {
    static char text[4096], later[4096];
    CHECK(plat_make_folder(GAME "scenes"));
    for (size_t i = 0; i < sizeof GAME_FILES / sizeof *GAME_FILES; i++) {
        snprintf(text, sizeof text, GAME "%s", GAME_FILES[i][0]);
        CHECK(plat_write_file(text, GAME_FILES[i][1], strlen(GAME_FILES[i][1])));
    }
    cook_figures(GAME ".qge/cooked");
    cook_model(GAME ".qge/cooked/models/imp.blob", figure(&IMP_OUTFIT));
    remove(GAME "clips.txt");

    // Without a person in front of it, a game only reads: no file, and every clip lasts half a second.
    if (!open_game()) printf("  %s\n", app_error());
    CHECK(app_open_graphics(&app, GPU_NULL, NULL) && app.art && app.room);
    app_update(&app, &NO_KEYS);
    CHECK_EQ(clips_file(text, sizeof text), 0);
    session_start(app.session, 1);
    Robot r = new_robot(3);
    uint32_t most = 0, sparks = 0;
    for (uint32_t tick = 0; tick < 1300; tick++) {
        const InputFrame in = robot(&r, tick);
        app.rules.step(app.session, &in);
        if (*session_error(app.session)) { printf("  %s\n", session_error(app.session)); break; }
        if (tick % 10) continue;
        CHECK(gpu_begin(NULL, NULL));
        app_draw(&app, 0.5f, plat_view(1280, 720), 1280, 720, in.cursor_x, in.cursor_y, (GpuTexture){0});
        gpu_end();
        CHECK(app.room->refused == 0);
        if (app.room->item_count > most) most = app.room->item_count;
        sparks += app.room->spark_count;
    }
    CHECK(most == 23 && sparks > 100);
    CHECK(!*session_error(app.session));
    const uint64_t unknown = sim_hash(&app.rules);
    CHECK(text_layout("a", 24, 0) != NULL);
    app_close(&app);
    CHECK(text_layout("a", 24, 0) == NULL);                          // the fonts lay in the memory that is gone

    // Played in a window it writes the file once, and from then on the lengths are part of the game.
    CHECK(open_game());
    app.writes_clips = true;
    CHECK(app_open_graphics(&app, GPU_NULL, NULL));
    const size_t bytes = clips_file(text, sizeof text);
    CHECK(bytes && strstr(text, "[hero]\nidle = 2\nswing = 0.5\nwalk = 0.7\n\n[imp]\nidle = 2\n"));
    CHECK(clips_find(&app.session->clips, "hero", "walk") == 0.7f);
    session_start(app.session, 1);
    r = new_robot(3);
    for (uint32_t tick = 0; tick < 1300; tick++) {
        const InputFrame in = robot(&r, tick);
        app.rules.step(app.session, &in);
    }
    const uint64_t known = sim_hash(&app.rules);
    CHECK(known != unknown);

    // A model that is cooked while the game runs brings its clips with it.
    cook_model(GAME ".qge/cooked/models/wolf.blob", figure(&IMP_OUTFIT));
    const uint64_t start = plat_now_ns();
    while (!clips_find(&app.session->clips, "wolf", "walk") && plat_now_ns() - start < 5000000000u) app_update(&app, &NO_KEYS), plat_sleep_ns(2000000);
    CHECK(clips_file(later, sizeof later) > bytes && strstr(later, "\n[wolf]\nidle = 2\n") && strstr(later, "[hero]"));
    // And a person may change the file. What a model says goes before that, at once when the person plays.
    CHECK(plat_write_file(GAME "clips.txt", "[bear]\nroar = 3\n[hero]\nwalk = 9\n", 32));
    const uint64_t since = plat_now_ns();
    while (!(clips_find(&app.session->clips, "bear", "roar") == 3 && clips_find(&app.session->clips, "hero", "walk") == 0.7f) && plat_now_ns() - since < 5000000000u) app_update(&app, &NO_KEYS), plat_sleep_ns(2000000);
    CHECK(clips_file(later, sizeof later) && strstr(later, "[bear]\nroar = 3\n") && strstr(later, "walk = 0.7\n") && strstr(later, "[wolf]"));
    app_close(&app);

    // Without the models: the same game, because the file says how long everything is.
    CHECK(remove(GAME ".qge/cooked/models/wolf.blob") == 0);
    CHECK(open_game());
    session_start(app.session, 1);
    r = new_robot(3);
    for (uint32_t tick = 0; tick < 1300; tick++) {
        const InputFrame in = robot(&r, tick);
        app.rules.step(app.session, &in);
    }
    CHECK_EQ(sim_hash(&app.rules), known);
    app_close(&app);
}

// ---- floors ----
// A figure walks up a stair, over a platform and down a ramp. Each ankle has to be as high above what is under it as it is above the
// ground in the same moment of a flat room; its shadow, its sign and sparks lie on the ground there, and nothing jumps.
TEST(room_feet_stand_on_stairs) {
    const char *folder = FOLDER "feet/", *models = FOLDER "feet/models";
    CHECK(plat_make_folder(folder) && plat_make_folder(models));
    cook_model(FOLDER "feet/models/hero.blob", figure(&HERO_OUTFIT));
    RoomArt *art = open_art(folder);
    static const char HERO[] = "qge scene 1\n[thing]\nid = 1\nkind = hero\nmodel = hero\nclip = walk\nclip_length = 0.7\nat = 0 0 4\nturn = 180\nmark = ring\n";
    static const char FLOORS[] = "[thing]\nshape = box\nfixed = yes\nground = stairs\nsize = 3 1.4 2.8\nat = 0 0 1.6\n[thing]\nshape = box\nfixed = yes\nground = flat\nsize = 3 1.4 2\nat = 0 0 -0.8\n"
                                 "[thing]\nshape = box\nfixed = yes\nground = ramp\nsize = 3 1.4 3.5\nturn = 180\nat = 0 0 -3.55\n";
    static char text[1024];
    enum { STEPS = 420, FEET = 2 };
    static float flat[STEPS][FEET][3];
    const float rest[FEET][3] = {{0.13f, 0.09f, -0.01f}, {-0.13f, 0.09f, -0.01f}};
    float worst = 0, last[3] = {0}, most = 0;
    uint32_t short_leg = 0;
    for (int pass = 0; pass < 2; pass++) {
        snprintf(text, sizeof text, "%s%s", HERO, pass ? FLOORS : "");
        room(text);
        for (int k = 0; k < STEPS; k++) {
            CHECK(world_begin(&world));
            world_move(&world, 1, 0, -0.023f);
            world_tick(&world, work);
            const float alpha = (float)(k % 4) / 4;
            const Camera3D camera = room_camera(&world, 1, 1920, 1080);
            room_picture(&list, &world, alpha, art, &camera, 0);
            const Item3D *hero = item(1);
            CHECK(hero && hero->gpu.joints);
            if (!hero || !hero->gpu.joints) continue;
            Place3D place;
            memcpy(&place, hero->gpu.row, sizeof place);
            const float ground = world_floor(&world, place.m[3], place.m[11], false, NULL);
            CHECK(fabsf(place.m[7] - ground) < 1e-5f);
            for (int f = 0; f < FEET; f++) {
                float in[3], at[3];
                place3d_point(&list.joints[hero->gpu.joints - 1 + (uint32_t)(f ? FOOT_R : FOOT_L)], rest[f], in);
                place3d_point(&place, in, at);
                if (!pass) { memcpy(flat[k][f], at, sizeof at); continue; }
                const float want = flat[k][f][1] + world_floor(&world, flat[k][f][0], flat[k][f][2], true, NULL), miss = fabsf(at[1] - want);
                if (miss > 0.01f) short_leg++;                      // it hangs in the air, and there the leg may be too short for a deep step
                else worst = fmaxf(worst, miss);
                CHECK(miss < 0.2f && at[1] > world_floor(&world, at[0], at[2], true, NULL) - 0.02f);
            }
            if (!pass) continue;
            const GpuMark *mark = list.marks;                      // first the spot under it, then its sign
            CHECK(list.mark_count == 2 && fabsf(mark[0].at[1] - ground) < 1e-5f && fabsf(mark[1].at[1] - ground) < 1e-5f && mark[0].slope[1] == mark[1].slope[1]);
            if (k) most = fmaxf(most, fabsf(place.m[7] - last[1]));
            last[0] = place.m[3], last[1] = place.m[7], last[2] = place.m[11];
        }
    }
    printf("  an ankle is at most %.3f mm off, %u of %d times the leg was too short; the body climbs %.1f mm in a tick at most\n", (double)worst * 1000, short_leg, STEPS * FEET, (double)most * 1000);
    CHECK(short_leg < STEPS * FEET / 10 && most < 0.03f);
    static Sparks s;
    sparks_start(&s, &(ScriptSparks){.x = 0, .y = 1, .z = -0.8f, .speed = 1, .width = 360, .size = 0.08f, .seconds = 1, .gravity = 10, .glow = 2, .count = 8, .color = 0xFFB050FF}, 100, 1);
    list3d_clear(&list);
    sparks_draw(&list, &world, &s, NULL, 101, 1, 0);
    for (uint32_t i = 0; i < list.spark_count; i++) CHECK(((const GpuSpark *)list.sparks)[i].at[1] > 2.2f && ((const GpuSpark *)list.sparks)[i].at[1] < 2.6f);
    CHECK_EQ(list.spark_count, 8);
    clean(models);
    close_art();
}

TEST(room_sprites_lean_as_models_do) {
    cook_figures(FOLDER "lean/");
    RoomArt *art = open_art(FOLDER "lean/");
    room("qge scene 1\n[scene]\nside = yes\n[thing]\nid = 1\nmodel = box\nroll = 30\n[thing]\nid = 2\nsprite = ghost\nroll = 30\n"
         "[thing]\nid = 3\nmodel = box\nroll = 20\n[thing]\nid = 4\nparent = 3\nat = 0 1 0\nsprite = ghost\nroll = 10\n");
    ticks(2);
    show(art);
    const float right[2] = {item(1)->gpu.row[0][0], item(1)->gpu.row[1][0]};                    // where the right side of the box is
    CHECK(near(right[1] / right[0], 0.57735f, 1e-3f));                                          // it leans to the left, so its right side is up
    for (uint32_t id = 2; id <= 4; id += 2) {
        const float *side = item(id)->gpu.row[0];
        CHECK(near(side[1] / side[0], right[1] / right[0], 1e-3f) && side[0] > 0);
    }
    close_art();
}

// ---- rooms seen from the side ----
#define SIDE_ROOM "qge scene 1\n\n[scene]\nside = yes\ncamera_soft = 0\ncamera_at = 3 3 0\ncamera_inside = no\ncamera_distance = 10\nland_deep = #10203080\nland_round = 0.2\n"  \
                  "\n[land]\nat = -2 1\nrow = ......\nrow = ..==..\nrow = ######\n"
TEST(room_from_the_side) {
    RoomArt *art = open_art(NULL);
    room(SIDE_ROOM "\n[thing]\nid = 1\nat = 1 2 0\nlamp_range = 3\nmark = arc\nmark_radius = 2\nmark_open = 90\nturn = 180\nsize = 1 2 1\nshape = box\n");
    show(art);
    CHECK(list.camera.tilt == 0 && list.camera.turn == 0 && list.camera.at[0] == 3 && list.camera.at[1] == 3);
    CHECK(list.land.w == 6 && list.land.h == 3 && list.land.at[0] == -2 && list.land.at[1] == 1 && list.land.cells[8] == LAND_LOW_3D && list.land.cells[0] == LAND_SOLID_3D);
    CHECK(list.land.deep >> 24 == 0x80 && (list.land.deep & 0xFF) == 0x10 && list.land.round == 0.2f);
    CHECK(list.mark_count == 1);
    const uint64_t before = list.land.mark;
    world_land_put(&world, -2, 3, 1, 1, LAND_SOLID);
    show(art);
    CHECK(list.land.mark != before && list.land.cells[12] == LAND_SOLID_3D);
    // Each of 40 lamps, one above the other: those shine that are nearest to the picture's middle, upwards too.
    room("qge scene 1\n\n[scene]\nside = yes\ncamera_soft = 0\ncamera_at = 0 100 0\n\n[thing]\nid = 1\n");
    for (int i = 0; i < 40; i++) {
        char at[32];
        snprintf(at, sizeof at, "0 %d 0", 100 + i * 2);
        const uint32_t id = world_add(&world);
        set(id, "at", at), set(id, "lamp_range", "4"), set(id, "lamp_height", "0");
    }
    show(art);
    CHECK_EQ(list.lamp_count, LAMPS_3D);
    float highest = 0;
    for (uint32_t i = 0; i < list.lamp_count; i++) highest = fmaxf(highest, list.lamps[i].at[1]);
    CHECK(highest < 166);
    // A blow pushes the picture along the wall and not into it.
    world_shake_along(&world, 0.5f, 10, 180);
    ticks(1);
    const Camera3D pushed = room_camera(&world, 1, 1920, 1080);
    CHECK(pushed.at[2] == 0 && pushed.at[1] > 100.2f);
    close_art();
}

TEST(room_knows_who_has_a_gamepad) {
    static const char SCENE[] = "qge scene 1\n[thing]\nid = 1\nkind = hero\n";
    static const char SCRIPT[] = "local hero = {} function hero.on_tick(me, state, input) assert(input.gamepad == (state.n % 3 == 0)) end\n"
        "local g = { scene = 'one', kinds = { hero = hero } } function g.new_state() return { n = 0 } end\n"
        "function g.on_tick(state, input) state.n = state.n + 1 assert(input.gamepad == (state.n % 3 == 0)) if state.n == 4 then qge.freeze(3) end end return g\n";
    void *own = malloc(session_bytes());
    Session *s = session_create(own, session_bytes(), 1, hear);
    CHECK(session_set_scene(s, "one", SCENE, strlen(SCENE)) && session_load_scripts(s, &(ScriptFile){"main.lua", SCRIPT, strlen(SCRIPT)}, 1) && session_start(s, 1));
    SimRules rules = session_rules(s);
    for (int n = 1; n <= 30; n++) CHECK(rules.step(s, &(InputFrame){.keys = (uint16_t)(n % 3 == 0 ? KEY_PAD : n % 2 ? KEY_ATTACK : 0)}));
    if (*session_error(s)) printf("  %s\n", session_error(s));
    CHECK(!*session_error(s));
    session_destroy(s);
    free(own);
}
