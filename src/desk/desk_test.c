#include "desk/desk.h"
#include "base/test.h"
#include <stddef.h>
#include <stdlib.h>
#include <string.h>

// Two documents like the ones in game/docs.lua: a page with rows, and a slip with a field.
static DocSet docs;
static void make_docs(void) {
    static const DocItem items[] = {
        {DOC_TEXT, "TITLE", 60, 50, 0, 0, 40, 0},
        {DOC_REGION, "person", 40, 116, 800, 66, 0, 1},
        {DOC_REGION, "person", 40, 182, 800, 66, 0, 2},       // touches the first row
        {DOC_FIELD, "request", 40, 110, 540, 0, 32, 0},
        {DOC_FIELD, "note", 40, 200, 540, 0, 32, 0},
    };
    memset(&docs, 0, sizeof docs);
    memcpy(docs.items, items, sizeof items);
    docs.item_count = 5;
    docs.docs[0] = (DocDef){"page", hash_name("page"), 880, 980, 0, 3};
    docs.docs[1] = (DocDef){"slip", hash_name("slip"), 620, 300, 3, 2};
    docs.doc_count = 2;
    docs.stamps[0] = (StampDef){.name = "connect", .text = "CONNECT", .number = TOOL_CONNECT, .key = 1, .frame = FRAME_DOUBLE, .h = 52, .size = 30};
    docs.stamps[1] = (StampDef){.name = "refuse", .text = "REFUSE", .number = TOOL_REFUSE, .key = 2, .frame = FRAME_SINGLE, .h = 52, .size = 30};
    docs.stamp_count = 2;
}

static DeskState d;
static const char *why;
static ScriptStamp heard;
static void fresh(void) {
    make_docs();
    desk_reset(&d);
    memset(&heard, 0, sizeof heard);
}
static bool act(int x, int y, uint32_t buttons, int wheel, uint16_t keys) {   // whole canvas units
    InputFrame in = {.cursor_x = (int16_t)(x * 16), .cursor_y = (int16_t)(y * 16), .buttons = input_buttons(buttons, wheel), .keys = keys};
    d.tick++;
    bool stamped = desk_input(&d, &docs, &in, &heard);
    desk_slides(&d);
    return stamped;
}
static bool click_stamp(int x, int y, uint16_t key) {
    act(x, y, 0, 0, key);
    return act(x, y, BUTTON_RIGHT, 0, 0);
}
static int add(const char *doc, int x, int y, int angle) { return desk_add_paper(&d, &docs, doc, x, y, angle, &why); }

TEST(desk_drag_takes_the_topmost_paper) {
    fresh();
    int page = add("page", 700, 540, 0), slip = add("slip", 700, 500, 0);
    CHECK(page == 1 && slip == 2);
    act(700, 500, 0, 0, 0);
    act(700, 500, BUTTON_LEFT, 0, 0);
    CHECK_EQ(d.held, 1);
    act(800, 600, BUTTON_LEFT, 0, 0);
    CHECK_EQ(d.papers[1].x, 800 * 16);
    CHECK_EQ(d.papers[1].y, 600 * 16);
    act(800, 600, 0, 0, 0);
    CHECK_EQ(d.held, -1);
    act(100, 100, 0, 0, 0);
    CHECK_EQ(d.papers[1].x, 800 * 16);

    act(300, 100, BUTTON_LEFT, 0, 0);                        // only the page is here
    CHECK_EQ(d.held, 0);
    CHECK(d.papers[0].z == 1 && d.papers[1].z == 0);         // it came to the front
    act(310, 105, BUTTON_LEFT, 0, 0);
    CHECK_EQ(d.papers[0].x, 710 * 16);                       // keeps the place where it was grabbed
}

TEST(desk_drag_needs_a_press_on_the_paper) {
    fresh();
    add("slip", 500, 500, 0);
    act(1500, 900, BUTTON_LEFT, 0, 0);                       // pressed on the bare desk
    act(500, 500, BUTTON_LEFT, 0, 0);                        // moved over the paper, still held
    CHECK_EQ(d.held, -1);
}

TEST(desk_papers_stay_half_on_the_desk) {
    fresh();
    add("slip", 960, 540, 0);
    act(960, 540, BUTTON_LEFT, 0, 0);
    act(-2000, -2000, BUTTON_LEFT, 0, 0);
    CHECK(d.papers[0].x == 0 && d.papers[0].y == 0);
    act(2040, 2040, BUTTON_LEFT, 0, 0);
    CHECK(d.papers[0].x == CANVAS_W * 16 && d.papers[0].y == CANVAS_H * 16);
}

TEST(desk_wheel_turns_the_held_paper) {
    fresh();
    add("slip", 960, 540, 0);
    act(960, 540, 0, 3, 0);
    CHECK_EQ(d.papers[0].angle, 0);                          // not held
    act(1060, 540, BUTTON_LEFT, 0, 0);                       // 100 units right of the centre
    for (int i = 0; i < 16; i++) act(1060, 540, BUTTON_LEFT, 1, 0);
    CHECK_EQ(d.papers[0].angle, 16384);                      // 16 steps of 1/64 are a quarter turn
    CHECK(abs(d.papers[0].x - 1060 * 16) <= 16 && abs(d.papers[0].y - 440 * 16) <= 16);   // around the hand
    CHECK_EQ(desk_paper_at(&d, &docs, 1060 * 16, 540 * 16), 0);
    act(1060, 540, BUTTON_LEFT, -16, 0);
    CHECK_EQ(d.papers[0].angle, 0);
}

TEST(desk_keys_choose_the_stamp) {
    fresh();
    add("slip", 960, 540, 0);
    CHECK_EQ(d.tool, TOOL_CONNECT);
    CHECK(click_stamp(960, 540, KEY_REFUSE));
    CHECK(strcmp(heard.art, "refuse") == 0 && d.stamps[0].art_id == TOOL_REFUSE);
    CHECK(click_stamp(960, 540, KEY_CONNECT));
    CHECK(strcmp(heard.art, "connect") == 0 && d.stamps[1].art_id == TOOL_CONNECT);
    act(960, 540, BUTTON_RIGHT, 0, 0);                       // still held from the last click
    CHECK_EQ(d.stamp_count, 2);
    CHECK(!click_stamp(100, 100, 0));                        // the bare desk takes no ink
    CHECK_EQ(d.stamp_count, 2);
}

// A game's own stamps: none in the hand means none, whatever the keys say, and a print keeps its stamp when others come and go.
TEST(desk_stamps_of_the_game) {
    fresh();
    const int slip = add("slip", 960, 540, 0), other = add("slip", 300, 200, 0);
    CHECK(desk_hold(&d, &docs, NULL, &why) && !desk_in_hand(&d, &docs));
    CHECK(!click_stamp(960, 540, KEY_REFUSE) && d.stamp_count == 0 && d.tool == 0);
    CHECK(!desk_hold(&d, &docs, "seal", &why) && strstr(why, "no stamp with this name") && d.tool == 0);
    docs.stamps[2] = (StampDef){.name = "seal", .text = "SEAL", .number = 4711, .key = 3, .frame = FRAME_NONE, .h = 52, .size = 30};
    docs.stamp_count = 3;
    CHECK(desk_hold(&d, &docs, "seal", &why) && desk_in_hand(&d, &docs) == &docs.stamps[2]);
    CHECK(click_stamp(960, 540, 0) && strcmp(heard.art, "seal") == 0 && heard.paper == slip && d.stamps[0].art_id == 4711);
    CHECK(click_stamp(960, 540, KEY_REFUSE) && strcmp(heard.art, "refuse") == 0);
    CHECK(click_stamp(960, 540, KEY_THIRD | KEY_REFUSE) && strcmp(heard.art, "refuse") == 0);      // of two keys the lower one
    CHECK(click_stamp(300, 200, KEY_THIRD) && strcmp(heard.art, "seal") == 0 && heard.paper == other);
    static uint8_t bytes[32768];
    static DeskState loaded;
    CHECK(desk_load(&loaded, bytes, desk_save(&d, bytes, sizeof bytes)) && loaded.stamps[0].art_id == 4711 && loaded.tool == 4711);

    CHECK(desk_clear_stamps(&d, slip, &why) && d.stamp_count == 1 && d.stamps[0].paper_id == (uint32_t)other);
    CHECK(!desk_clear_stamps(&d, 77, &why) && strstr(why, "no paper"));

    docs.stamp_count = 2;                                    // a reload takes the seal away: the first stamp takes its place in the hand
    CHECK(!desk_stamp(&docs, d.stamps[0].art_id) && desk_in_hand(&d, &docs) == &docs.stamps[0]);
    CHECK(click_stamp(960, 540, KEY_THIRD) && strcmp(heard.art, "connect") == 0);
    docs.stamp_count = 0;
    CHECK(!desk_in_hand(&d, &docs) && !click_stamp(960, 540, KEY_CONNECT));
    CHECK_EQ(d.stamp_count, 2);
}

TEST(desk_stamp_hits_the_topmost_paper) {
    fresh();
    int page = add("page", 960, 540, 0), slip = add("slip", 960, 540, 0);
    CHECK(click_stamp(960, 540, 0) && heard.paper == slip && strcmp(heard.doc, "slip") == 0 && !heard.region);
    CHECK(click_stamp(960, 100, 0) && heard.paper == page);
    CHECK_EQ(d.stamps[1].paper_id, page);
}

TEST(desk_stamp_on_a_row_edge) {
    fresh();
    add("page", 960, 540, 0);                                // top left corner at 520, 50
    const int left = 520, top = 50;
    CHECK(click_stamp(left + 100, top + 116, 0) && heard.region && heard.value == 1);   // the first line of row 1
    CHECK(click_stamp(left + 100, top + 181, 0) && heard.value == 1);                    // the last one
    CHECK(click_stamp(left + 100, top + 182, 0) && heard.value == 2);                    // shared edge: only the next row
    CHECK(click_stamp(left + 100, top + 248, 0) && !heard.region);                       // below row 2
    CHECK(click_stamp(left + 100, top + 115, 0) && !heard.region);
    CHECK(click_stamp(left + 40, top + 150, 0) && heard.value == 1);
    CHECK(click_stamp(left + 39, top + 150, 0) && !heard.region);
    CHECK(click_stamp(left + 840, top + 150, 0) && !heard.region);
    CHECK_EQ(heard.x, 840);
    CHECK_EQ(heard.y, 150);
}

TEST(desk_stamp_on_a_rotated_paper) {
    for (int degrees = -720; degrees <= 720; degrees += 15) {
        fresh();
        add("page", 960, 540, degrees);
        // The middle of row 2 is 440 - 440 = 0 right of the centre and 215 - 490 = -275 below it.
        uint16_t a = d.papers[0].angle;
        int32_t dx = -(int32_t)((int64_t)-275 * sin_q15(a) / 32768), dy = (int32_t)((int64_t)-275 * cos_q15(a) / 32768);
        CHECK(click_stamp(960 + dx, 540 + dy, 0));
        CHECK(heard.region && heard.value == 2);
        CHECK(abs(heard.x - 440) <= 2 && abs(heard.y - 215) <= 2);
        int32_t level = (int16_t)(d.stamps[0].angle + a);    // the stamp stays level with the desk
        CHECK(abs(level) <= 546);
    }
}

TEST(desk_stamp_257) {
    fresh();
    add("page", 960, 540, 0);
    for (int i = 0; i < MAX_STAMPS; i++) CHECK(click_stamp(800 + i % 16, 400 + i / 16, 0));
    StampRec last = d.stamps[MAX_STAMPS - 1];
    memset(&heard, 0, sizeof heard);
    CHECK(click_stamp(700, 200, 0));                         // no ink left, but the decision still counts
    CHECK(heard.region && heard.value == 1);
    CHECK_EQ(d.stamp_count, MAX_STAMPS);
    CHECK_EQ(d.stamps_refused, 1);
    CHECK(memcmp(&last, &d.stamps[MAX_STAMPS - 1], sizeof last) == 0);
}

TEST(desk_stamp_keeps_its_place_on_the_document) {
    fresh();
    add("page", 960, 540, 30);
    click_stamp(1000, 500, 0);
    StampRec before = d.stamps[0];
    static uint8_t bytes[32768];
    act(1000, 500, BUTTON_LEFT, 0, 0);
    act(700, 300, BUTTON_LEFT, 5, 0);                        // moved, turned
    act(700, 300, 0, 0, KEY_LENS);
    act(700, 300, 0, 100, KEY_LENS);                         // 32x zoom
    CHECK_EQ(d.lens_zoom_8_8, LENS_ZOOM_MAX);
    size_t n = desk_save(&d, bytes, sizeof bytes);
    DeskState loaded;
    CHECK(n && desk_load(&loaded, bytes, n));
    CHECK(memcmp(&before, &d.stamps[0], sizeof before) == 0);
    CHECK(memcmp(&before, &loaded.stamps[0], sizeof before) == 0);
}

TEST(desk_lens_zoom_and_wheel) {
    fresh();
    add("slip", 960, 540, 0);
    act(960, 540, BUTTON_LEFT, 0, 0);
    act(960, 540, BUTTON_LEFT, 2, KEY_LENS);
    CHECK(d.lens_on && d.papers[0].angle == 0);              // with the lens up, the wheel zooms
    CHECK_EQ(d.lens_zoom_8_8, 1600);
    act(960, 540, 0, -127, KEY_LENS);
    CHECK_EQ(d.lens_zoom_8_8, LENS_ZOOM_MIN);
    act(960, 540, 0, 127, KEY_LENS);
    CHECK_EQ(d.lens_zoom_8_8, LENS_ZOOM_MAX);
    act(960, 540, 0, 1, 0);
    CHECK(!d.lens_on && d.lens_zoom_8_8 == LENS_ZOOM_MAX);
}

TEST(desk_slide_lands_exactly) {
    fresh();
    int id = add("slip", 1440, -200, 0);
    CHECK(desk_slide_paper(&d, id, 1440, 300, 30, &why));
    act(1440, 300, 0, 0, 0);
    int32_t before = d.papers[0].y;
    act(1440, d.papers[0].y / 16, BUTTON_LEFT, 0, 0);        // cannot be picked up while it moves
    CHECK_EQ(d.held, -1);
    CHECK(d.papers[0].y > before);
    for (int i = 2; i < 29; i++) act(0, 0, 0, 0, 0);
    CHECK(d.papers[0].slide_ticks == 1 && d.papers[0].y < 300 * 16);
    act(0, 0, 0, 0, 0);
    CHECK(d.papers[0].slide_ticks == 0 && d.papers[0].x == 1440 * 16 && d.papers[0].y == 300 * 16);

    act(1440, 300, BUTTON_LEFT, 0, 0);
    CHECK_EQ(d.held, 0);
    CHECK(desk_slide_paper(&d, id, 2400, 300, 60, &why));    // taken out of the player's hand
    CHECK_EQ(d.held, -1);
    CHECK(desk_slide_paper(&d, id, 5, 6, 0, &why));
    CHECK(d.papers[0].x == 80 && d.papers[0].y == 96);
}

TEST(desk_remove_takes_stamps_and_texts_along) {
    fresh();
    int a = add("slip", 400, 300, 0), b = add("slip", 400, 700, 0), c = add("page", 1400, 540, 0);
    CHECK(desk_set_text(&d, &docs, a, "request", "one", &why) && desk_set_text(&d, &docs, b, "request", "two", &why));
    click_stamp(400, 300, 0);
    click_stamp(400, 700, 0);
    act(1400, 540, BUTTON_LEFT, 0, 0);
    CHECK(d.held == 2 && desk_remove_paper(&d, a, &why));
    CHECK(d.held == 1 && d.papers[1].id == c);               // still holding the same paper
    CHECK(d.paper_count == 2 && d.stamp_count == 1 && d.field_count == 1);
    CHECK(d.stamps[0].paper_id == (uint32_t)b && strcmp(d.fields[0].text, "two") == 0);
    CHECK((1 << d.papers[0].z | 1 << d.papers[1].z) == 3);
    CHECK(!desk_remove_paper(&d, a, &why) && strstr(why, "no paper"));
    CHECK_EQ(add("slip", 0, 0, 0), 4);                       // ids are never reused
}

TEST(desk_refuses_what_scripts_may_not_do) {
    fresh();
    CHECK(!add("nothing", 0, 0, 0) && strstr(why, "no document"));
    CHECK(!add("slip", 40000, 0, 0) && strstr(why, "too far"));
    int id = add("slip", 0, 0, 0);
    char text[FIELD_TEXT_BYTES + 1];
    memset(text, 'x', sizeof text);
    text[FIELD_TEXT_BYTES] = 0;
    CHECK(!desk_set_text(&d, &docs, id, "request", text, &why) && strstr(why, "155"));
    text[FIELD_TEXT_BYTES - 1] = 0;
    CHECK(desk_set_text(&d, &docs, id, "request", text, &why));
    CHECK(!desk_set_text(&d, &docs, id, "nope", "x", &why) && strstr(why, "no field"));
    CHECK(!desk_slide_paper(&d, id, 0, 0, 70000, &why) && !desk_slide_paper(&d, 99, 0, 0, 1, &why));
    while (d.paper_count < MAX_PAPERS) CHECK(add("slip", 0, 0, 0));
    CHECK(!add("slip", 0, 0, 0) && strstr(why, "full"));
    uint32_t written = 1;
    for (uint32_t i = 0; i < MAX_PAPERS; i++)
        for (int k = 0; k < 2; k++) {
            bool ok = desk_set_text(&d, &docs, d.papers[i].id, k ? "note" : "request", "y", &why);
            written += ok && (i || k);
        }
    CHECK_EQ(written, MAX_FIELDS);                           // 32 papers with 2 fields each just fit
    CHECK_EQ(d.field_count, MAX_FIELDS);
}

TEST(desk_reload_without_a_document) {
    fresh();
    add("slip", 500, 500, 0);
    docs.doc_count = 1;                                      // the new scripts have no "slip"
    CHECK(click_stamp(500, 500, 0) && !heard.region);        // a blank sheet that can still be handled
    CHECK(!desk_set_text(&d, &docs, 1, "request", "x", &why));
}

// A player who does random things, to reach states no single test thinks of.
static void play(Pcg32 *r) {
    static int x = 900, y = 500;
    uint32_t what = pcg32_below(r, 100), buttons = 0;
    if (what < 3) {
        const char *doc = pcg32_below(r, 2) ? "slip" : "page";
        int px = (int)pcg32_below(r, 2400) - 200, py = (int)pcg32_below(r, 1400) - 200, angle = (int)pcg32_below(r, 720) - 360;
        add(doc, px, py, angle);
    }
    if (d.paper_count && what >= 3 && what < 9) {
        int id = d.papers[pcg32_below(r, d.paper_count)].id;
        int to_x = (int)pcg32_below(r, 1920), to_y = (int)pcg32_below(r, 1080), ticks = (int)pcg32_below(r, 50);   // in this order on every compiler
        if (what < 5) desk_remove_paper(&d, id, &why);
        else if (what < 7) desk_slide_paper(&d, id, to_x, to_y, ticks, &why);
        else desk_set_text(&d, &docs, id, what == 7 ? "request" : "note", what == 7 ? "abc" : "", &why);
    }
    x += (int)pcg32_below(r, 121) - 60;
    y += (int)pcg32_below(r, 121) - 60;
    x = x < 0 ? 0 : x > 1919 ? 1919 : x;
    y = y < 0 ? 0 : y > 1079 ? 1079 : y;
    if (pcg32_below(r, 10) < 7) buttons |= BUTTON_LEFT;
    if (pcg32_below(r, 10) < 2) buttons |= BUTTON_RIGHT;
    int wheel = (int)pcg32_below(r, 5) - 2;
    act(x, y, buttons, wheel, (uint16_t)pcg32_below(r, 8));
}

static bool same_desk(const DeskState *a, const DeskState *b) {   // field by field through memory, not through desk_save
    return memcmp(a, b, offsetof(DeskState, papers)) == 0 && memcmp(a->papers, b->papers, a->paper_count * sizeof(Paper)) == 0 &&
           memcmp(a->stamps, b->stamps, a->stamp_count * sizeof(StampRec)) == 0 && memcmp(a->fields, b->fields, a->field_count * sizeof(FieldText)) == 0;
}

TEST(desk_save_load_and_replay) {
    static uint8_t a[32768], b[32768];
    fresh();
    Pcg32 r;
    pcg32_seed(&r, 9, 9);
    uint64_t digest = HASH_START;
    for (int i = 0; i < 20000; i++) {
        play(&r);
        if (i % 97) continue;
        size_t n = desk_save(&d, a, sizeof a);
        static DeskState loaded;
        CHECK(n && desk_load(&loaded, a, n));
        CHECK(desk_save(&loaded, b, sizeof b) == n && memcmp(a, b, n) == 0);
        CHECK(same_desk(&d, &loaded));
        SimSection s[4];
        CHECK_EQ(desk_sections(&d, s), 4);
        for (int k = 0; k < 4; k++) digest = hash_bytes(digest, &s[k].hash, 8);
        if (i % 194 == 0) d = loaded;                        // going on from the copy must make no difference
    }
    CHECK(d.stamps_refused + d.stamp_count > 100);
    test_digest("desk_random_play", digest);
}

TEST(desk_load_refuses_impossible_desks) {
    static uint8_t bytes[32768];
    static DeskState bad, out;
#define REFUSED(change) do { fresh(); add("slip", 1, 1, 0); add("slip", 2, 2, 0); act(1, 1, BUTTON_RIGHT, 0, 0); \
        desk_set_text(&d, &docs, 1, "note", "x", &why); bad = d; change; CHECK(!desk_load(&out, bytes, desk_save(&bad, bytes, sizeof bytes))); } while (0)
    fresh();
    CHECK(desk_load(&out, bytes, desk_save(&d, bytes, sizeof bytes)));
    REFUSED(bad.papers[1].z = bad.papers[0].z);             // two papers at one depth
    REFUSED(bad.papers[1].z = 2);
    REFUSED(bad.papers[1].id = 1);
    REFUSED(bad.papers[1].id = 3);                           // not handed out yet
    REFUSED(bad.held = 2);
    REFUSED(bad.stamps[0].paper_id = 9);
    REFUSED(bad.stamps[0].art_id = 0);
    REFUSED(bad.tool = 65536);
    REFUSED(bad.fields[0].paper_id = 9);
    REFUSED(bad.fields[0].text[5] = 'h');                    // hidden behind the end of the text
    REFUSED(memset(bad.fields[0].text, 'x', FIELD_TEXT_BYTES));
    REFUSED(bad.lens_zoom_8_8 = 255);
    REFUSED(bad.papers[0].x = 40000 * 16);
}

TEST(desk_load_refuses_damage) {
    static uint8_t a[32768], b[32768];
    fresh();
    Pcg32 r;
    pcg32_seed(&r, 3, 3);
    for (int i = 0; i < 3000; i++) play(&r);
    size_t n = desk_save(&d, a, sizeof a);
    CHECK(n && !desk_save(&d, b, n - 1));
    uint32_t accepted = 0;
    DeskState before = d;
    for (size_t i = 0; i < n; i++) CHECK(!desk_load(&d, a, i));
    CHECK(memcmp(&before, &d, sizeof d) == 0);
    for (int i = 0; i < 20000; i++) {
        memcpy(b, a, n);
        for (uint32_t k = pcg32_below(&r, 3) + 1; k; k--) {
            const uint32_t at = pcg32_below(&r, (uint32_t)n), bit = pcg32_below(&r, 8);
            b[at] ^= (uint8_t)(1u << bit);
        }
        if (!desk_load(&d, b, n)) continue;
        accepted++;
        for (int k = 0; k < 3; k++) play(&r);                // whatever was accepted must be safe to play
    }
    CHECK(accepted > 0 && accepted < 20000);
}
