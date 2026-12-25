// The first thing to see. Drawn on the processor with the reference of src/draw2d, because the graphics card is what everybody waits for.
#include "desk/app.h"
#include "text/text.h"
#include <string.h>

enum { WIDTH = 460, HEIGHT = 170, ICON = 98, LEFT = 36 };      // units of 1/96 inch
enum { INSTS = 512, FONT_BYTES = 12 * 1024 * 1024, PICTURE_BYTES = 1024 * 1024 + 256 };
#define RGBA(r, g, b, a) ((uint32_t)(r) | (uint32_t)(g) << 8 | (uint32_t)(b) << 16 | (uint32_t)(a) << 24)
static const uint32_t BACK = RGBA(20, 21, 24, 255), LINE = RGBA(47, 51, 58, 255), PALE = RGBA(226, 224, 218, 255), DIM = RGBA(138, 141, 147, 255);

// A square picture laid over what is there, every pixel the mean of 8 x 8 points in it.
static void put_picture(uint8_t *rgba, int w, int h, const uint8_t *from, int side, int left, int top, int size) {
    for (int y = 0; y < size && top + y < h; y++)
        for (int x = 0; x < size && left + x < w; x++) {
            enum { POINTS = 8, count = POINTS * POINTS };
            uint32_t sum[4] = {0};
            for (int k = 0; k < count; k++) {
                const int u = (2 * (x * POINTS + k % POINTS) + 1) * side / (2 * POINTS * size), v = (2 * (y * POINTS + k / POINTS) + 1) * side / (2 * POINTS * size);
                const uint8_t *p = from + 4 * (v * side + u);
                for (int c = 0; c < 3; c++) sum[c] += (uint32_t)p[c] * p[3];
                sum[3] += p[3];
            }
            uint8_t *q = rgba + 4 * ((top + y) * w + left + x);
            const uint32_t whole = 255 * count;
            for (int c = 0; c < 3; c++) q[c] = (uint8_t)((sum[c] + (uint32_t)q[c] * (whole - sum[3])) / whole);
        }
}

static void draw_words(Arena *all, const char *title, const char *below, uint8_t *rgba, int w, int h, float unit) {
    void *font = arena_push(all, FONT_BYTES, 64);
    DrawList list;
    const int64_t bytes = font ? plat_read_file("pack:/assets/fonts/noto-sans.blob", font, FONT_BYTES) : -1;
    if (bytes <= 0 || !draw_list_init(&list, all, INSTS, 8, 8) || !text_init(all, font, (size_t)bytes)) return;           // then there is only the picture
    DrawSources sources = {0};
    text_sources(&sources);
    draw_list_clear(&list);
    const uint16_t units = draw_xform(&list, 0, 0, 0, unit, 0, 0);
    const float left = LEFT + ICON + 28, room = WIDTH - left - 24;
    float size = 30;
    const TextRun *run = text_layout(title, size, 0);
    while (run && run->width > room && size > 15) run = text_layout(title, size -= 3, 0);                                  // a long title is smaller, and a very long one has lines
    if (run && run->width > room) run = text_layout(title, size, room);
    const TextRun *under = below[0] ? text_layout(below, 14, 0) : NULL;
    const float high = (run ? run->height : 0) + (under ? under->height + 4 : 0), top = (HEIGHT - high) / 2;
    text_draw(&list, run, left, top, PALE, units, 0, TEXT_AUTO);
    text_draw(&list, under, left, top + high - (under ? under->height : 0), DIM, units, 0, TEXT_AUTO);
    draw_list_finish(&list);
    draw2d_raster(&list, &sources, rgba, (uint32_t)w, (uint32_t)h);
}

// The picture that this program carries. NULL: it has none.
static const uint8_t *own_picture(Arena *all, int *side) {
    uint8_t *file = arena_push(all, PICTURE_BYTES, 64);
    const int64_t size = file ? plat_read_file("pack:/assets/images/qge.blob", file, PICTURE_BYTES) : -1;
    BlobHeader head;
    ImageBlob image;
    if (size <= 0 || !blob_valid(file, (size_t)size, BLOB_IMAGE)) return NULL;
    memcpy(&head, file, sizeof head);
    memcpy(&image, file + sizeof head, sizeof image);
    *side = (int)image.width;
    return image.width == image.height ? file + head.gpu_offset : NULL;
}

static void draw(Arena *all, const uint8_t *picture, int side, const char *title, const char *below, uint8_t *rgba, int w, int h) {
    const float unit = (float)w / WIDTH;
    for (int y = 0; y < h; y++)
        for (int x = 0; x < w; x++) {
            const uint32_t color = x == 0 || y == 0 || x == w - 1 || y == h - 1 ? LINE : BACK;
            memcpy(rgba + 4 * (y * w + x), &color, 4);
        }
    if (picture) put_picture(rgba, w, h, picture, side, (int)(LEFT * unit), (int)((HEIGHT - ICON) / 2 * unit), (int)(ICON * unit));
    draw_words(all, title, below, rgba, w, h, unit);
}

static size_t bytes_for(int w, int h) { return (size_t)w * (size_t)h * 4 + FONT_BYTES + TEXT_ARENA_BYTES + PICTURE_BYTES + 1024 * 1024; }

bool app_draw_splash(const char *title, const char *below, uint8_t *rgba, int w, int h) {
    int side = 0;
    void *block = plat_allocate(bytes_for(w, h));
    if (!block) return false;
    Arena all = arena_make(block, bytes_for(w, h));
    const uint8_t *picture = own_picture(&all, &side);
    draw(&all, picture, side, title, below, rgba, w, h);
    text_init(&all, "", 0);                                // refused, which makes it forget the font in this block
    plat_free(block);
    return picture != NULL;
}

void app_splash(const char *title, const char *below) {
    int w = 0, h = 0, side = 0;
    if (!plat_window()) return;
    const bool shows = plat_splash_open(WIDTH, HEIGHT, &w, &h);
    void *block = plat_allocate(bytes_for(w, h));
    if (!block) return;
    Arena all = arena_make(block, bytes_for(w, h));
    const uint8_t *picture = own_picture(&all, &side);
    if (picture) plat_set_icon(picture, side);
    uint8_t *rgba = shows ? arena_push(&all, (size_t)w * (size_t)h * 4, 64) : NULL;
    if (rgba) {
        draw(&all, picture, side, title, below, rgba, w, h);
        plat_splash_show(rgba);
        text_init(&all, "", 0);
    }
    plat_free(block);
}
void app_splash_end(void) { plat_splash_close(); }
