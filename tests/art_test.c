// A model becomes pixels. It is a figure made in code, by draw3d/test_model.h.
#include "art/art.h"
#include "base/test.h"
#include "draw3d/test_model.h"

enum { W = 32, H = 40 };
static uint8_t *man(void) {                                // a red body, and an arm that goes up to its left in a second
    Maker *m = maker_new();
    maker_joint(m, "body", -1, 0, 0, 0), maker_joint(m, "arm", 0, 0.25f, 1.2f, 0);
    maker_part(m, "coat", -1, 0, 0, 0, 0);
    m->parts[0].color[1] = m->parts[0].color[2] = 0.05f;
    maker_box(m, 0, 0, 0, 0.5f, 1.4f, 0.3f, 0);
    maker_part(m, "sleeve", -1, 0, 0, 0, 0);
    m->parts[1].color[0] = m->parts[1].color[1] = 0.05f;
    m->joint = m->next_joint = 1;
    maker_box(m, 0.35f, 0.7f, 0, 0.2f, 0.5f, 0.2f, 0);
    m->clip_count = 1, m->clips[0].frames = 2;
    snprintf(m->clips[0].name, sizeof m->clips[0].name, "wave");
    for (int f = 0; f < 2; f++) {
        m->clips[0].poses[f][0] = (ModelPose){.rotation = {0, 0, 0, 32767}, .scale = 1};
        m->clips[0].poses[f][1] = (ModelPose){.position = {0.25f, 1.2f, 0}, .rotation = {0, 0, (int16_t)(f * 32767), (int16_t)(f ? 0 : 32767)}, .scale = 1};
    }
    uint8_t *blob;
    maker_blob(m, &blob);
    free(m);
    return blob;
}
static uint32_t of_ramp(const uint8_t *px, const ArtPalette *p, uint32_t ramp, uint32_t y0, uint32_t y1) {
    uint32_t n = 0;
    for (uint32_t i = y0 * W; i < y1 * W; i++) n += px[i] && p->ramp[px[i]] == ramp;
    return n;
}

TEST(art_makes_pixels_of_a_model) {
    uint8_t *model = man();
    ArtPalette p;
    char why[ART_WHY];
    art_palette_clear(&p);
    CHECK(art_palette_add(&p, "coat", 4, "#401010 #a02020 #ff6060", 23, why) && art_palette_add(&p, "sea", 3, "#101040 #2020a0 #6060ff", 23, why));
    const size_t bytes = art_figure_bytes(model, W, H);
    void *memory = malloc(bytes);
    uint8_t px[4][W * H];
    CHECK_EQ(art_figure_clip(model, "wave"), 0);
    CHECK_EQ(art_figure_clip(model, "walk"), -1);
    for (int k = 0; k < 4; k++) {                          // from the front: arm down, arm up, down again; and from its right side
        ArtFigure f = {.model = model, .clip = 0, .seconds = k == 1 ? 1.0f / MODEL_CLIP_HZ : 0, .turn = k == 3 ? 90 : 0, .scale = 20, .lines = true};
        memset(f.ramp, -1, sizeof f.ramp), memset(px[k], 0, sizeof px[k]);
        ArtCanvas c;
        art_canvas_start(&c, &p, W, H, px[k], 16, 38, (const float[3]){-0.5f, -0.7f, 0.5f});
        CHECK(art_figure(&c, &f, memory, bytes));
        CHECK(!art_figure(&c, &f, memory, bytes - 1));
    }
    const uint32_t body = of_ramp(px[0], &p, 0, 0, H);
    CHECK(body > 230 && body < 330);                       // 10 x 28
    CHECK(of_ramp(px[0], &p, 1, 14, 24) > 20 && of_ramp(px[0], &p, 1, 0, 10) == 0);
    CHECK(of_ramp(px[1], &p, 1, 2, 14) > 20 && of_ramp(px[1], &p, 1, 16, 24) == 0);
    CHECK(memcmp(px[0], px[2], sizeof px[0]) == 0);
    CHECK(of_ramp(px[3], &p, 0, 0, H) < body);             // 6 wide from the side
    uint64_t digest = hash_bytes(HASH_START, px, sizeof px);
    test_digest("art_figure", digest);
    free(memory), free(model);
}
