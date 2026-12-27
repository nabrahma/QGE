#include "desk/desk.h"
#include "base/test.h"
#include <stddef.h>
#include <stdlib.h>
#include <string.h>

// Two documents like the ones in samples/switchboard/docs.lua: a page with rows, and a slip with a field.
static DocSet docs;
static void make_docs(void) {
    static const DocItem items[] = {
        {.kind = DOC_TEXT, .text = "TITLE", .x = 60, .y = 50, .w = 0, .h = 0, .size = 40, .value = 0},
        {.kind = DOC_REGION, .text = "person", .x = 40, .y = 116, .w = 800, .h = 66, .size = 0, .value = 1},
        {.kind = DOC_REGION, .text = "person", .x = 40, .y = 182, .w = 800, .h = 66, .size = 0, .value = 2},       // touches the first row
        {.kind = DOC_FIELD, .text = "request", .x = 40, .y = 110, .w = 540, .h = 0, .size = 32, .value = 0},
        {.kind = DOC_FIELD, .text = "note", .x = 40, .y = 200, .w = 540, .h = 0, .size = 32, .value = 0},
    };
    memset(&docs, 0, sizeof docs);
    memcpy(docs.items, items, sizeof items);
    docs.item_count = 5;
    docs.docs[0] = (DocDef){.name = "page", .hash = hash_name("page"), .w = 880, .h = 980, .first_item = 0, .item_count = 3, .page_count = 1};
    docs.docs[1] = (DocDef){.name = "slip", .hash = hash_name("slip"), .w = 620, .h = 300, .first_item = 3, .item_count = 2, .page_count = 1};
    docs.doc_count = 2;
    docs.stamps[0] = (StampDef){.name = "connect", .text = "CONNECT", .number = TOOL_CONNECT, .key = 1, .frame = FRAME_DOUBLE, .h = 52, .size = 30};
    docs.stamps[1] = (StampDef){.name = "refuse", .text = "REFUSE", .number = TOOL_REFUSE, .key = 2, .frame = FRAME_SINGLE, .h = 52, .size = 30};
    docs.stamp_count = 2;
}

static DeskState d;
static const char *why;
static ScriptStamp heard, clicked;
static ScriptPaper dropped;
static HandDid     hand;                 // what desk_let_go said about the last tick
static int         play_x, play_y;       // where the random player's mouse is
static void fresh(void) {                // nothing is left of the test before: which one that was depends on how many processes run them
    make_docs();
    play_x = 900, play_y = 500;
    desk_reset(&d);
    memset(&heard, 0, sizeof heard);
}
// A game that has on_click, on_drop, a counter where papers are 0.4 as large, and a tray that only has a name.
static void fresh_with_areas(void) {
    fresh();
    docs.hears_hand = true;
    docs.desk.areas[0] = (DeskArea){"counter", 0, 0, 1920, 400, 102};
    docs.desk.areas[1] = (DeskArea){"tray", 1500, 700, 300, 300, SHARE_ONE};
    docs.desk.area_count = 2;
}
static bool act(int x, int y, uint32_t buttons, int wheel, uint16_t keys) {   // whole canvas units
    InputFrame in = {.cursor_x = (int16_t)(x * 16), .cursor_y = (int16_t)(y * 16), .buttons = input_buttons(buttons, wheel), .keys = keys};
    d.tick++;
    Press ended;
    bool stamped = desk_input(&d, &docs, &in, &heard, &ended);
    hand = desk_let_go(&d, &docs, &ended, &clicked, &dropped);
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

// A saved game goes on for weeks, and there are 65,535 numbers. A desk that has none left would end the game for good.
TEST(desk_never_runs_out_of_papers) {
    static uint8_t save[64 * 1024];
    fresh();
    const int32_t kept = desk_add_paper(&d, &docs, "page", 900, 500, 0, &why);
    CHECK(desk_set_text(&d, &docs, desk_add_paper(&d, &docs, "slip", 100, 100, 0, &why), "note", "old", &why));
    int32_t last = 0;
    uint32_t same = 0, refused = 0;
    for (uint32_t i = 0; i < 200000; i++) {
        d.tick++;
        const int32_t a = desk_add_paper(&d, &docs, "slip", 300, 300, 0, &why), b = desk_add_paper(&d, &docs, "slip", 1500, 300, 0, &why);
        refused += !a || !b;
        same += a == last || b == last || a == b || a == kept || b == kept;
        last = b;
        if (i == 150000) act(1500, 300, BUTTON_LEFT, 0, 0), CHECK(d.held >= 0 && d.papers[d.held].id == b), act(1400, 300, BUTTON_LEFT, 0, 0);
        if (i == 150000) {                                         // what is in the hand stays there while others come
            for (int k = 0; k < 20; k++) d.tick++, CHECK(desk_add_paper(&d, &docs, "slip", 300, 900, 0, &why) && d.held >= 0 && d.papers[d.held].id == b);
            const size_t bytes = desk_save(&d, save, sizeof save);
            DeskState back;
            CHECK(bytes && desk_load(&back, save, bytes) && memcmp(&back, &d, sizeof d) == 0 && d.next_id > 65536);
            act(1400, 300, 0, 0, 0);
            for (uint32_t k = d.paper_count; k-- > 0;) if (d.papers[k].id != kept && d.papers[k].id != a && d.papers[k].id != b) desk_remove_paper(&d, d.papers[k].id, &why);
        }
        desk_remove_paper(&d, a, &why), desk_remove_paper(&d, b, &why);
    }
    CHECK_EQ(refused, 0);
    CHECK_EQ(same, 0);
    CHECK(d.paper_count == 1 && d.papers[0].id == kept && desk_add_paper(&d, &docs, "slip", 300, 300, 0, &why));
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
    enum { EACH = MAX_FIELDS / MAX_PAPERS };                 // so many fields on every paper just fit
    static const char *const names[EACH + 1] = {"request", "note", "third", "fourth", "fifth"};
    for (int k = 0; k <= EACH; k++) docs.items[3 + k] = (DocItem){.kind = DOC_FIELD, .text = names[k], .x = 40, .y = 40, .w = 0, .h = 0, .size = 20, .value = 0};
    docs.docs[1].item_count = EACH + 1;
    for (uint32_t i = 0; i < MAX_PAPERS; i++)
        for (int k = 0; k < EACH; k++) CHECK(desk_set_text(&d, &docs, d.papers[i].id, names[k], "y", &why));
    CHECK_EQ(d.field_count, MAX_FIELDS);
    CHECK(!desk_set_text(&d, &docs, d.papers[5].id, "fifth", "y", &why) && strstr(why, "256"));
    CHECK(desk_set_text(&d, &docs, d.papers[5].id, "note", "z", &why));              // one that is there can still change
}

TEST(desk_click_or_drop) {
    fresh();
    docs.hears_hand = true;
    const int page = add("page", 700, 540, 0), slip = add("slip", 700, 500, 0);
    const Press none = {0};
    act(400, 290, 0, 0, 0);
    act(400, 290, BUTTON_LEFT, 0, 0);
    CHECK(hand == HAND_NOTHING && d.held == 0 && d.press.paper == page);
    act(406, 284, BUTTON_LEFT, 0, 0);                        // a hand trembles
    act(500, 284, 0, 0, 0);                                  // and where it is when it let go does not matter: the paper does not follow either
    CHECK(hand == HAND_CLICK && clicked.paper == page && strcmp(clicked.doc, "page") == 0 && !clicked.art);
    CHECK(clicked.x == 400 - 260 && clicked.y == 290 - 50 && clicked.region && strcmp(clicked.region, "person") == 0 && clicked.value == 2);
    CHECK(memcmp(&d.press, &none, sizeof none) == 0);
    act(500, 284, 0, 0, 0);
    CHECK_EQ(hand, HAND_NOTHING);                            // once

    act(1700, 900, BUTTON_LEFT, 0, 0);
    act(1703, 900, 0, 0, 0);
    CHECK(hand == HAND_CLICK && !clicked.doc && !clicked.region && clicked.paper == 0 && clicked.x == 1700 && clicked.y == 900);
    act(1700, 900, BUTTON_LEFT, 0, 0);
    act(1500, 900, BUTTON_LEFT, 0, 0);
    act(1700, 900, 0, 0, 0);
    CHECK_EQ(hand, HAND_NOTHING);                            // a stroke over the empty desk, although it came back

    act(700, 500, BUTTON_LEFT, 0, 0);                        // the page came to the front when it was clicked
    act(700, 507, BUTTON_LEFT, 0, 0);
    act(700, 507, 0, 0, 0);
    CHECK(hand == HAND_DROP && dropped.id == page && dropped.x == 706 && dropped.y == 540 - 6 + 7 && !dropped.area && dropped.over == slip && !dropped.held);

    act(700, 500, BUTTON_LEFT, 1, 0);                        // turned on the spot is no click
    act(700, 500, 0, 0, 0);
    CHECK(hand == HAND_DROP && dropped.angle == 6);

    act(700, 500, BUTTON_LEFT, 0, 0);
    CHECK(desk_remove_paper(&d, page, &why));
    act(700, 500, 0, 0, 0);
    CHECK_EQ(hand, HAND_NOTHING);                            // it is gone
    act(700, 500, BUTTON_LEFT, 0, 0);
    act(800, 500, BUTTON_LEFT, 0, 0);
    CHECK(desk_slide_paper(&d, slip, 300, 300, 10, &why));
    act(900, 500, 0, 0, 0);
    CHECK_EQ(hand, HAND_NOTHING);                            // it slid out of the hand

    fresh();                                                 // a game that does not ask: nothing is kept and nothing is said
    add("slip", 700, 500, 0);
    act(700, 500, BUTTON_LEFT, 0, 0);
    CHECK(d.held == 0 && memcmp(&d.press, &none, sizeof none) == 0);
    act(700, 500, 0, 0, 0);
    CHECK_EQ(hand, HAND_NOTHING);
}

TEST(desk_locked_papers_stay) {
    fresh();
    docs.hears_hand = true;
    const int page = add("page", 700, 540, 0), slip = add("slip", 700, 500, 0);
    CHECK(desk_lock_paper(&d, page, true, &why) && !desk_lock_paper(&d, 9, true, &why) && strstr(why, "no paper"));
    act(400, 300, BUTTON_LEFT, 0, 0);
    CHECK(d.held == -1 && d.papers[0].z == 0);               // neither taken nor raised
    act(400, 300, 0, 0, 0);
    CHECK(hand == HAND_CLICK && clicked.paper == page);      // but it can be clicked, and stamped
    CHECK(click_stamp(400, 300, 0) && heard.paper == page);
    act(400, 300, BUTTON_LEFT, 0, 0);
    act(500, 300, BUTTON_LEFT, 0, 0);
    act(500, 300, 0, 0, 0);
    CHECK(hand == HAND_NOTHING && d.papers[0].x == 700 * 16);
    CHECK(desk_slide_paper(&d, page, 710, 540, 1, &why));    // the game itself may move it
    act(0, 0, 0, 0, 0);
    CHECK_EQ(d.papers[0].x, 710 * 16);

    act(700, 500, BUTTON_LEFT, 0, 0);
    CHECK_EQ(d.held, 1);
    CHECK(desk_lock_paper(&d, slip, true, &why) && d.held == -1);
    CHECK(desk_lock_paper(&d, slip, false, &why));
    act(0, 0, 0, 0, 0);
    act(700, 500, BUTTON_LEFT, 0, 0);
    CHECK_EQ(d.held, 1);

    CHECK(desk_raise_paper(&d, page, &why) && d.papers[1].z == 1 && d.papers[0].z == 0);     // not above the one in the hand
    act(700, 500, 0, 0, 0);
    CHECK(desk_raise_paper(&d, page, &why) && d.papers[1].z == 0 && d.papers[0].z == 1);
    CHECK(!desk_raise_paper(&d, 9, &why));
}

TEST(desk_tells_about_its_papers) {
    fresh_with_areas();
    ScriptPaper p;
    const int a = add("page", 700, 700, 0), b = add("slip", 710, 690, 90), c = add("slip", 1600, 800, -30), e = add("page", 600, 600, 0);
    CHECK(!desk_paper(&d, &docs, 99, &p));
    CHECK(desk_paper(&d, &docs, b, &p) && p.id == b && strcmp(p.doc, "slip") == 0 && p.x == 710 && p.y == 690 && p.angle == 90);
    CHECK(p.over == a && p.above == e && !p.area && !p.held && !p.locked);
    CHECK(desk_paper(&d, &docs, a, &p) && p.over == 0 && p.above == b);                      // the next one, not the highest
    CHECK(desk_paper(&d, &docs, c, &p) && p.angle == 330 && strcmp(p.area, "tray") == 0 && p.over == 0 && p.above == 0);
    CHECK(desk_nth_paper(&d, &docs, NULL, 0, &why) == a && desk_nth_paper(&d, &docs, NULL, 3, &why) == e && desk_nth_paper(&d, &docs, NULL, 4, &why) == 0);
    CHECK(desk_raise_paper(&d, b, &why));
    CHECK(desk_nth_paper(&d, &docs, "slip", 0, &why) == c && desk_nth_paper(&d, &docs, "slip", 1, &why) == b && desk_nth_paper(&d, &docs, "slip", 2, &why) == 0);
    CHECK(desk_nth_paper(&d, &docs, "what", 0, &why) == -1 && strstr(why, "no document"));
}

TEST(desk_areas_make_papers_small) {
    fresh_with_areas();
    const int slip = add("slip", 960, 200, 0);               // 620 x 300, so 247 x 119.5 on the counter
    CHECK_EQ(desk_share(&d, &docs, 0), 102);
    CHECK(desk_paper_at(&d, &docs, 960 * 16 + 1970, 200 * 16) == 0 && desk_paper_at(&d, &docs, 960 * 16 + 1980, 200 * 16) == -1);
    CHECK(click_stamp(960 + 60, 200 + 20, 0));               // the print lands where the document says: 60 / 0.4 from the middle
    CHECK(heard.x == 310 + 150 && heard.y == 150 + 50);

    act(1060, 220, 0, 0, 0);
    act(1060, 220, BUTTON_LEFT, 0, 0);
    CHECK(d.held == 0 && d.papers[0].x == 960 * 16 && d.papers[0].y == 200 * 16);            // taking it does not move it
    act(1060, 220, 0, 0, 0);
    CHECK(hand == HAND_CLICK && clicked.x == 310 + 250 && d.papers[0].x == 960 * 16);
    act(1060, 220, BUTTON_LEFT, 0, 0);
    act(1060, 390, BUTTON_LEFT, 0, 0);
    CHECK(desk_share(&d, &docs, 0) == 102 && d.papers[0].y == 370 * 16);
    act(1060, 400, BUTTON_LEFT, 0, 0);                       // over the edge it is large, and held at the same place of the paper
    CHECK(desk_share(&d, &docs, 0) == SHARE_ONE && d.papers[0].x < (1060 - 250) * 16 && d.papers[0].x > (1060 - 252) * 16);
    act(1060, 440, BUTTON_LEFT, 0, 0);
    act(1060, 440, 0, 0, 0);                                 // its middle is still on the counter: there it stays, and is small again
    CHECK(hand == HAND_DROP && strcmp(dropped.area, "counter") == 0 && desk_share(&d, &docs, 0) == 102);

    const int32_t at_x = d.papers[0].x / 16, at_y = d.papers[0].y / 16;
    act(at_x, at_y + 50, BUTTON_LEFT, 0, 0);
    act(1700, 699, BUTTON_LEFT, 0, 0);
    act(1700, 720, BUTTON_LEFT, 0, 0);                       // the hand is in the tray, and the middle of the paper is above it
    CHECK(d.papers[0].y < 700 * 16);
    act(1700, 720, 0, 0, 0);
    CHECK(hand == HAND_DROP && strcmp(dropped.area, "tray") == 0 && dropped.y == 700 && dropped.id == slip);
    CHECK(desk_slide_paper(&d, slip, 1700, 100, 10, &why));
    for (int i = 0; i < 10; i++) act(0, 0, 0, 0, 0);
    CHECK(desk_share(&d, &docs, 0) == 102);

    for (int32_t share = SHARE_MIN; share <= SHARE_ONE; share++) {                           // wherever and how small: a paper that is taken lies still
        docs.desk.areas[0].share = share;
        for (int k = 0; k < 40; k++) {
            const int32_t x = d.papers[0].x + (k * 7919 % (600 * share / SHARE_ONE)) * 16 - 300 * 16 * share / SHARE_ONE + k % 16, y = d.papers[0].y + k * share / 16;
            const InputFrame in = {.cursor_x = (int16_t)x, .cursor_y = (int16_t)y, .buttons = input_buttons(BUTTON_LEFT, 0)}, up = {.cursor_x = (int16_t)x, .cursor_y = (int16_t)y};
            Press ended;
            desk_input(&d, &docs, &in, &heard, &ended);
            if (d.held != 0 || d.papers[0].x != 1700 * 16 || d.papers[0].y != 100 * 16) { CHECK_EQ(share * 100 + k, -1); break; }
            desk_input(&d, &docs, &up, &heard, &ended);
        }
    }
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
    const int x = play_x + (int)pcg32_below(r, 121) - 60, y = play_y + (int)pcg32_below(r, 121) - 60;
    play_x = x < 0 ? 0 : x > 1919 ? 1919 : x;
    play_y = y < 0 ? 0 : y > 1079 ? 1079 : y;
    if (pcg32_below(r, 10) < 7) buttons |= BUTTON_LEFT;
    if (pcg32_below(r, 10) < 2) buttons |= BUTTON_RIGHT;
    int wheel = (int)pcg32_below(r, 5) - 2;
    act(play_x, play_y, buttons, wheel, (uint16_t)pcg32_below(r, 8));
}

static bool same_desk(const DeskState *a, const DeskState *b) {   // field by field through memory, not through desk_save
    return memcmp(a, b, offsetof(DeskState, papers)) == 0 && memcmp(a->papers, b->papers, a->paper_count * sizeof(Paper)) == 0 &&
           memcmp(a->stamps, b->stamps, a->stamp_count * sizeof(StampRec)) == 0 && memcmp(a->fields, b->fields, a->field_count * sizeof(FieldText)) == 0;
}

static void random_play(const char *name) {
    static uint8_t a[65536], b[65536];
    Pcg32 r;
    pcg32_seed(&r, 9, 9);
    uint64_t digest = HASH_START;
    uint32_t clicks = 0, drops = 0;
    for (int i = 0; i < 20000; i++) {
        play(&r);
        if (hand == HAND_CLICK) clicks++, digest = hash_bytes(digest, &clicked.x, 8);
        if (hand == HAND_DROP) {                             // value by value: what lies between the last members and the end of the struct is anything
            const int32_t told[] = {dropped.id, dropped.x, dropped.y, dropped.angle, dropped.over, dropped.above, dropped.held, dropped.locked};
            drops++, digest = hash_bytes(digest, told, sizeof told);
        }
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
    CHECK((clicks > 100 && drops > 100) == docs.hears_hand);
    test_digest(name, digest);
}
TEST(desk_save_load_and_replay) {
    fresh();
    random_play("desk_random_play");
    fresh_with_areas();
    random_play("desk_random_hand");
}

TEST(desk_load_refuses_impossible_desks) {
    static uint8_t bytes[65536];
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
    REFUSED(bad.papers[0].flags = 2);
    REFUSED(bad.press.flags = PRESS_ON | PRESS_CARRIED);     // it has not ended

    REFUSED((bad.press.flags = PRESS_ON, bad.press.area = DESK_AREAS + 1));
    REFUSED((bad.press.flags = PRESS_ON, bad.press.paper = 3));
    REFUSED((bad.press.flags = PRESS_ON, bad.press.x = 40000));
    REFUSED((bad.press.flags = PRESS_ON, bad.press.at_y = 1 << 25));
    fresh();
    d.press = (Press){.flags = PRESS_ON};
    const size_t n = desk_save(&d, bytes, sizeof bytes);
    CHECK(desk_load(&out, bytes, n) && out.press.flags == PRESS_ON && !out.lens_on);
    bytes[48 + 19] = PRESS_MOVED;                            // behind the twelve numbers of the hand: a press that never began
    CHECK(!desk_load(&out, bytes, n));
    bytes[48 + 19] = 0;
    CHECK(!desk_load(&out, bytes, n));
}

TEST(desk_load_refuses_damage) {
    static uint8_t a[65536], b[65536];
    fresh_with_areas();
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

TEST(desk_pages_and_pictures) {                            // a booklet of three pages with a photo, a region and a field, each on a page of its own
    fresh();
    static const DocItem ITEMS[] = {
        {.kind = DOC_TEXT, .text = "PASSPORT", .picture = "", .x = 10, .y = 10, .size = 20, .page = 0},
        {.kind = DOC_PICTURE, .text = "photo", .picture = "nobody", .x = 10, .y = 10, .w = 100, .h = 120, .page = 1},
        {.kind = DOC_FIELD, .text = "photo", .picture = "", .x = 10, .y = 150, .size = 20, .page = 1},       // the same name as the picture
        {.kind = DOC_REGION, .text = "visa", .picture = "", .x = 0, .y = 0, .w = 300, .h = 400, .value = 4, .page = 2},
        {.kind = DOC_PICTURE, .text = "", .picture = "arms", .x = 10, .y = 10, .w = 100, .h = 120, .page = 0},
    };
    memcpy(&docs.items[5], ITEMS, sizeof ITEMS);
    docs.docs[2] = (DocDef){.name = "passport", .hash = hash_name("passport"), .w = 300, .h = 400, .first_item = 5, .item_count = 5, .page_count = 3};
    docs.doc_count = 3, docs.item_count = 10;
    docs.hears_hand = true;
    const int slip = add("slip", 1500, 200, 0), id = add("passport", 960, 540, 0);
    const Paper *p = &d.papers[1];
    const DocItem *photo = &docs.items[6], *arms = &docs.items[9];
    ScriptPaper lies;

    // The page: from 1, no more than there are, and stamps and clicks belong to the one on top.
    CHECK(desk_paper(&d, &docs, id, &lies) && lies.page == 1 && desk_page(p, &docs.docs[2]) == 0);
    CHECK(!desk_set_page(&d, &docs, id, 4, &why) && strstr(why, "not so many pages") && !desk_set_page(&d, &docs, id, 0, &why) && !desk_set_page(&d, &docs, 99, 1, &why) && !desk_set_page(&d, &docs, slip, 2, &why));
    CHECK(click_stamp(960, 540, KEY_CONNECT) && heard.page == 1 && !heard.region && d.stamps[0].page == 0);
    CHECK(desk_set_page(&d, &docs, id, 3, &why) && desk_lock_paper(&d, id, true, &why) && desk_paper(&d, &docs, id, &lies) && lies.page == 3 && lies.locked);
    CHECK(click_stamp(960, 540, 0) && heard.page == 3 && heard.region && strcmp(heard.region, "visa") == 0 && heard.value == 4 && d.stamps[1].page == 2 && d.stamps[1].pressure <= 255);
    act(960, 540, BUTTON_LEFT, 0, 0);
    act(960, 540, 0, 0, 0);
    CHECK(hand == HAND_CLICK && clicked.page == 3 && clicked.region);
    CHECK(desk_lock_paper(&d, id, false, &why) && desk_paper(&d, &docs, id, &lies) && lies.page == 3 && !lies.locked);
    docs.docs[2].page_count = 2;                             // a reload took the third page away
    CHECK(desk_paper(&d, &docs, id, &lies) && lies.page == 2);
    docs.docs[2].page_count = 3;

    // Pictures: another one for this paper, none, and the one in the document again. The field with the same name is something else.
    CHECK(strcmp(desk_shown_picture(&d, p, photo), "nobody") == 0 && strcmp(desk_shown_picture(&d, p, arms), "arms") == 0);
    CHECK(desk_set_text(&d, &docs, id, "photo", "Zoe Finch", &why) && desk_set_picture(&d, &docs, id, "photo", "zoe", &why) && d.field_count == 2);
    CHECK(strcmp(desk_shown_picture(&d, p, photo), "zoe") == 0 && strcmp(desk_shown_picture(&d, &d.papers[0], photo), "nobody") == 0);
    CHECK(desk_set_picture(&d, &docs, id, "photo", "", &why) && desk_shown_picture(&d, p, photo)[0] == 0 && d.field_count == 2);
    CHECK(!desk_set_picture(&d, &docs, id, "arms", "zoe", &why) && strstr(why, "no picture with this name") && !desk_set_picture(&d, &docs, id, "", "zoe", &why) && !desk_set_picture(&d, &docs, slip, "photo", "zoe", &why));
    CHECK(desk_set_picture(&d, &docs, id, "photo", "tom", &why));

    // Saved and loaded, all of it is there, and one bit too much is no desk.
    static uint8_t bytes[128 * 1024], again[128 * 1024];
    static DeskState other;
    const size_t n = desk_save(&d, bytes, sizeof bytes);
    CHECK(n > 0 && desk_load(&other, bytes, n) && desk_save(&other, again, sizeof again) == n && memcmp(bytes, again, n) == 0);
    CHECK(other.stamps[1].page == 2 && other.stamps[1].pressure == d.stamps[1].pressure && other.papers[1].flags == d.papers[1].flags && strcmp(desk_shown_picture(&other, &other.papers[1], photo), "tom") == 0);
    other.papers[1].flags |= 2;
    CHECK(desk_save(&other, again, sizeof again) == n && !desk_load(&other, again, n));

    CHECK(desk_set_picture(&d, &docs, id, "photo", NULL, &why) && d.field_count == 1 && strcmp(desk_shown_picture(&d, p, photo), "nobody") == 0 && desk_set_picture(&d, &docs, id, "photo", NULL, &why));
    CHECK(desk_set_picture(&d, &docs, id, "photo", "tom", &why) && desk_remove_paper(&d, id, &why) && d.field_count == 0 && d.stamp_count == 0);
}
