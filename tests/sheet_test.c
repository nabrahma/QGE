// The Document screen. A robot lays out papers with mouse and keys as a person would, and reads in the file what came of it.
// P01 is a line of docs/features.json. The rules of a document itself are tested in src/script/doc_test.c.
#include "base/test.h"
#include "support/cooked.h"
#include "editor/robot_home.h"
#include <math.h>
#include <stdlib.h>

static PaperView *v;                                       // of the editor that is open
static PaperTab *look(void) { return ed_paper_open(r->e); }
static const char *text_now(void) { return ed_tab(r->e)->doc.text; }
static uint32_t steps(void) { return look()->steps.change_count; }
static uint32_t blocks(void) { return ed_paper(r->e) ? v->count : 0; }           // [paper] is one of them
static const DocPart *last(void) { return ed_paper(r->e), &v->parts[v->count - 1]; }
static bool has(const char *text) { return strstr(text_now(), text) != NULL; }

static const char EMPTY[] = "qge document 1\n\n[paper]\nsize = 620 800\n";
static bool open_document(const char *name, const char *text) {                  // a project with this one, on the screen
    char folder[ED_PATH];
    if (!begin(name)) return false;
    ed_text(folder, sizeof folder, "%s/post", projects);
    CHECK(plat_make_folder(folder));
    ed_text(folder, sizeof folder, "%s/post/main.lua", projects);
    CHECK(plat_write_file(folder, "qge.log(\"hello\")\n", 17));
    ed_text(folder, sizeof folder, "%s/post/documents", projects);
    CHECK(plat_make_folder(folder));
    ed_text(folder, sizeof folder, "%s/post/documents/pass.doc", projects);
    CHECK(plat_write_file(folder, text, strlen(text)));
    ed_text(folder, sizeof folder, "%s/post", projects);
    CHECK(editor_project(r->e, folder));
    v = &r->e->paper;
    robot_key(r, UK_F1 + 1, 0);
    robot_frames(r, 2);
    CHECK(r->e->screen == SCREEN_PAPER && v->visible && ed_paper(r->e));
    if (!v->visible) printf("line %u: %s\n", v->error.line, v->error.message), end();
    return v->visible;
}
static float win_x(float x) { return v->shown.x + look()->x + x * look()->scale; }                 // a place of the paper in the window
static float win_y(float y) { return v->shown.y + look()->y + y * look()->scale; }
static void click(float x, float y) { robot_click_at(r, win_x(x), win_y(y), 1); }
static void twice(float x, float y) {
    click(x, y);
    robot_button(r, 1, true, 2);
    robot_button(r, 1, false, 2);
    robot_frame(r);
}
static void hold(float x0, float y0, float x1, float y1) {                       // the button stays down
    robot_move(r, win_x(x0), win_y(y0));
    robot_button(r, 1, true, 1);
    for (int i = 1; i <= 6; i++) robot_move(r, win_x(x0 + (x1 - x0) * (float)i / 6), win_y(y0 + (y1 - y0) * (float)i / 6));
}
static void let_go(void) { robot_button(r, 1, false, 1), robot_frame(r); }
static void drag(float x0, float y0, float x1, float y1) { hold(x0, y0, x1, y1), let_go(); }
static bool at(const DocPart *p, int32_t x, int32_t y) { return p->at[0] == x && p->at[1] == y; }
static bool sized(const DocPart *p, int32_t w, int32_t h) { return p->size[0] == w && p->size[1] == h; }
static bool as_its_text(void) {                            // what is shown is what the text says, and nothing is only tried
    const Tab *t = ed_tab(r->e);
    return ed_paper(r->e) && !v->ahead && v->bytes == t->doc.length && memcmp(v->texts[0], t->doc.text, v->bytes) == 0;
}
static bool back_and_forth(const char *first, uint32_t wanted) {                 // every step back to the first byte, and all of them again
    static char end_text[TAB_CAP];
    ed_copy(end_text, sizeof end_text, text_now());
    CHECK_EQ(steps(), wanted);
    for (uint32_t i = 0; i < wanted; i++) ed_undo(r->e, false), robot_frame(r);
    CHECK(strcmp(text_now(), first) == 0);
    CHECK(!ed_tab_changed(ed_tab(r->e)));
    for (uint32_t i = 0; i < wanted; i++) ed_undo(r->e, true), robot_frame(r);
    CHECK(strcmp(text_now(), end_text) == 0 && as_its_text());
    return true;
}


static void type_value(const char *name, const char *text) {                     // a line of the inspector, as a person does it
    Rect box;
    CHECK(ui_find(name, &box));
    robot_press(r, name, 1);
    robot_key(r, 'a', UI_CTRL);
    robot_type(r, text);
    robot_key(r, UK_ENTER, 0);
    robot_frames(r, 2);
}
static bool put_image(const char *name, uint32_t w, uint32_t h) {                // a picture in assets/images, and what `qge cook` makes of it
    char path[ED_PATH], file[PATH_IN];
    ed_full_path(r->e, ".qge/cooked/images", path);
    CHECK(plat_make_folder(path));
    ed_text(file, sizeof file, ".qge/cooked/images/%s.blob", name);
    ed_full_path(r->e, file, path);
    cooked_image(path, w, h, 1, 1);
    ed_full_path(r->e, "assets/images", path);
    CHECK(plat_make_folder(path));
    ed_text(file, sizeof file, "assets/images/%s.png", name);
    write_file(file, "the cook reads this, nobody else");
    robot_wait(r, 1.2f);                                   // the list of files looks once in a second
    return true;
}
static bool wait_for_image(void) {
    for (int i = 0; i < 400 && !pictures_name(r->e->room.pictures, 0, NULL, NULL); i++) robot_wait(r, 0.1f), plat_sleep_ns(5000000);
    return pictures_name(r->e->room.pictures, 0, NULL, NULL) != NULL;
}
static bool take_file(const char *name, float x, float y) {                      // out of the list and over the paper; the button stays down
    Rect file;
    if (!ui_find("assets/images", &file)) robot_press(r, "assets", 1), robot_frames(r, 2);
    if (!ui_find(name, &file)) robot_press(r, "assets/images", 1), robot_frames(r, 2);
    if (!ui_find(name, &file)) {
        for (uint32_t i = 0; i < r->e->entry_count; i++) printf("  %s\n", r->e->entries[i].path);
        return false;
    }
    robot_move(r, file.x + 30, file.y + 8);
    robot_button(r, 1, true, 1);
    for (int i = 1; i <= 5; i++) robot_move(r, file.x + 30 + (win_x(x) - file.x - 30) * (float)i / 5, file.y + 8 + (win_y(y) - file.y - 8) * (float)i / 5);
    return true;
}

TEST(sheet_a_passport_by_hand) {                           // P01: with every tool, and all the way back
    if (!open_document("a passport", EMPTY)) return;
    Editor *e = r->e;
    CHECK(put_image("ada", 40, 50) && wait_for_image());
    robot_press(r, "New document", 1);
    robot_frame(r);
    robot_type(r, "passport\n");
    robot_frames(r, 3);
    CHECK(strcmp(ed_tab(e)->path, "documents/passport.doc") == 0 && v->visible);
    CHECK(strcmp(text_now(), EMPTY) == 0 && strcmp(file_text("documents/passport.doc"), EMPTY) == 0);

    type_value("size w", "600"), type_value("size h", "420"), type_value("color", "#e4d9c3");
    CHECK(has("size = 600 420\n") && has("color = #e4d9c3\n") && steps() == 3);
    robot_press(r, "Show all of the paper (F)", 1);

    robot_key(r, 'b', 0);                                  // a band across the top
    drag(0, 0, 600, 60);
    CHECK(has("[box]\nat = 0 0\nsize = 600 60\n") && v->pen == PEN_CHOOSE && steps() == 4);
    robot_key(r, 't', 0);
    click(40, 10);
    CHECK(v->typing && steps() == 4);
    robot_type(r, "PASSPORT");
    robot_key(r, UK_ENTER, UI_CTRL);
    CHECK(has("[text]\nat = 40 10\nsize = 28\ntext = PASSPORT\n") && steps() == 5 && !v->typing);
    robot_press(r, "Field: a text that the game fills (E)", 1);
    drag(260, 110, 560, 140);
    robot_frames(r, 2);
    CHECK(has("[field]\nname = name\nat = 260 110\nsize = 28\nwidth = 300\nexample = example\n"));
    robot_type(r, "bearer\n");                             // its name waits in the inspector
    CHECK(has("name = bearer\n") && steps() == 7);
    robot_key(r, 'l', 0);
    drag(260, 160, 560, 162);
    CHECK(has("[line]\nat = 260 160\nto = 560 160\n") && steps() == 8);
    robot_key(r, 'r', 0);
    drag(260, 300, 560, 390);
    robot_frames(r, 2);
    robot_type(r, "visa\n");
    CHECK(has("[region]\nname = visa\nat = 260 300\nsize = 300 90\n") && steps() == 10);
    robot_key(r, 'p', 0);                                  // an empty picture, for a photo that the game chooses
    drag(30, 80, 130, 200);
    CHECK(has("[picture]\nat = 30 80\nsize = 100 120\n") && has("name = picture\n") && steps() == 11);

    CHECK(take_file("assets/images/ada.png", 120, 285));
    CHECK(v->hand == SHEET_CARRY && v->carried && v->ahead && !has("picture = ada"));
    let_go();
    CHECK(has("[picture]\nat = 100 260\nsize = 40 50\npicture = ada\n") && v->hand == SHEET_FREE && steps() == 12);
    drag(140, 310, 210, 360);                              // larger by its corner
    CHECK_EQ(blocks(), 8);
    CHECK(at(last(), 100, 260) && sized(last(), 110, 100) && as_its_text());
    CHECK(ed_next_undo(e, false) && strcmp(ed_next_undo(e, false), "sized ada") == 0);
    back_and_forth(EMPTY, 13);
    robot_key(r, 's', UI_CTRL);
    CHECK(strcmp(file_text("documents/passport.doc"), text_now()) == 0 && !ed_unsaved(e));
    CHECK_EQ(e->problem_count, 0);
    end();
}

TEST(sheet_opens_and_goes_back_to_text) {
    if (!open_document("opens", EMPTY)) return;
    Editor *e = r->e;
    ed_visit(e, "main.lua");
    robot_frame(r);
    CHECK(e->screen == SCREEN_CODE);
    robot_key(r, UK_F1 + 1, 0);                            // F2 finds the one that was there last
    CHECK(e->screen == SCREEN_PAPER && strcmp(ed_tab(e)->path, "documents/pass.doc") == 0);
    robot_press(r, "Open as text", 1);
    robot_frame(r);
    CHECK(e->screen == SCREEN_CODE && ed_tab(e)->as_text);
    robot_key(r, UK_END, UI_CTRL);
    robot_type(r, "[box]\nat = 10 10\nsize = 50 40\n");
    robot_press(r, "Show the paper", 1);
    robot_frames(r, 2);
    CHECK(e->screen == SCREEN_PAPER && blocks() == 2 && as_its_text());
    const uint32_t bytes = ed_tab(e)->doc.length;
    robot_key(r, 'z', UI_CTRL);                            // and a change of the text is undone here, too
    CHECK(ed_tab(e)->doc.length < bytes);
    robot_key(r, 'y', UI_CTRL);
    CHECK_EQ(blocks(), 2);
    robot_key(r, 's', UI_CTRL);

    // Another program writes a mistake. The screen says so, and leads to the line.
    write_file("documents/pass.doc", "qge document 1\n[paper]\nsize = 600 400\n[box]\nat = 700 0\nsize = 10 10\n");
    robot_wait(r, 1.5f);
    CHECK(e->screen == SCREEN_PAPER && !ed_paper(e) && !v->visible);
    Rect button;
    CHECK(ui_find("Open as text", &button));
    CHECK(e->problem_count == 1 && strcmp(e->problems[0].path, "documents/pass.doc") == 0);
    robot_key(r, 'b', 0), robot_key(r, UK_DELETE, 0), robot_key(r, 'a', UI_CTRL), robot_key(r, 'v', UI_CTRL);                // nothing to hold
    robot_click_at(r, 640, 400, 1);
    robot_press(r, "Open as text", 1);
    robot_frames(r, 2);
    CHECK(e->screen == SCREEN_CODE && doc_line_of(&ed_tab(e)->doc, ed_tab(e)->doc.caret) + 1 == e->paper.error.line);
    write_file("documents/pass.doc", EMPTY);
    robot_wait(r, 1.5f);
    robot_key(r, UK_F1 + 1, 0);
    robot_frames(r, 2);
    CHECK(ed_paper(e) && blocks() == 1);

    // Two documents: each keeps where one looked and who was chosen, and a file that is renamed stays open.
    write_file("documents/other.doc", "qge document 1\n[paper]\nsize = 300 200\n[box]\nat = 10 10\nsize = 50 40\n");
    ed_visit(e, "documents/other.doc");
    robot_frames(r, 2);
    click(30, 30);
    const float near = look()->scale;
    CHECK(look()->chosen_count == 1);
    robot_key(r, UK_TAB, UI_CTRL);
    robot_frames(r, 2);
    ed_visit(e, "documents/other.doc");
    robot_frames(r, 2);
    CHECK(look()->chosen_count == 1 && look()->chosen[0] == 1 && look()->scale == near);
    ed_ask_rename(e, "documents/other.doc");
    ed_copy(e->ask_name, sizeof e->ask_name, "third.doc");
    CHECK(ed_rename(e));
    e->ask = ASK_NOTHING;
    robot_frames(r, 2);
    CHECK(strcmp(ed_tab(e)->path, "documents/third.doc") == 0 && ed_paper(e) && strcmp(v->docs->docs[0].name, "third") == 0);
    robot_key(r, 'w', UI_CTRL);
    robot_frames(r, 2);
    CHECK_EQ(e->ask, ASK_NOTHING);
    end();
}

TEST(sheet_moves_and_sizes) {
    static const char FIRST[] = "qge document 1\n# a remark stays\n[paper]\nsize = 600 400\n\n[box]\nat = 100 100\nsize = 80 60\n\n[line]\nat = 300 50\nto = 400 50\n\n[text]\nat = 100 300\nsize = 30\ntext = Hello\n";
    if (!open_document("moves", FIRST)) return;
    Editor *e = r->e;
    robot_key(r, 'n', 0);                                  // no steps
    CHECK(!e->snap);
    drag(140, 130, 177, 153);
    CHECK(at(&v->parts[1], 137, 123) && steps() == 1 && has("# a remark stays\n") && look()->chosen[0] == 1);
    robot_key(r, UK_LEFT, 0), robot_key(r, UK_DOWN, UI_SHIFT);
    CHECK(at(&v->parts[1], 136, 133) && steps() == 3);
    drag(180, 160, -900, -900);                            // never beyond the edge
    CHECK(at(&v->parts[1], 0, 0));
    drag(40, 30, 5000, 5000);
    CHECK(at(&v->parts[1], 520, 340));
    robot_key(r, UK_RIGHT, 0);                             // against the edge: no step
    CHECK_EQ(steps(), 5);
    drag(520, 340, 500, 330);                              // the upper left corner: the lower right one stays
    CHECK(at(&v->parts[1], 500, 330) && sized(&v->parts[1], 100, 70) && steps() == 6);
    r->in.mods = UI_SHIFT;                                 // it keeps its shape
    drag(500, 330, 450, 325);
    r->in.mods = 0;
    CHECK(at(&v->parts[1], 450, 295) && sized(&v->parts[1], 150, 105));
    drag(450, 347, 700, 347);                              // over the other side: at least one unit
    CHECK_EQ(v->parts[1].size[0], 1);
    robot_key(r, 'z', UI_CTRL);

    click(350, 50);                                        // a line: its ends
    CHECK_EQ(look()->chosen[0], 2);
    drag(400, 50, 450, 120);
    CHECK(v->parts[2].to[0] == 450 && v->parts[2].to[1] == 120 && at(&v->parts[2], 300, 50));
    r->in.mods = UI_SHIFT;
    drag(450, 120, 330, 200);
    r->in.mods = 0;
    CHECK(v->parts[2].to[0] == 300 && v->parts[2].to[1] == 200);
    drag(300, 130, 310, 140);                              // and as a whole
    CHECK(at(&v->parts[2], 310, 60) && v->parts[2].to[0] == 310 && v->parts[2].to[1] == 210);

    click(120, 320);                                       // a text: how wide it is
    CHECK_EQ(look()->chosen[0], 3);
    int32_t box[4];
    ed_paper_box(v, 3, true, box);
    drag((float)box[2], (float)(box[1] + box[3]) / 2, 400, 320);
    CHECK(v->parts[3].width == 300 && at(&v->parts[3], 100, 300) && has("width = 300\n"));

    // Esc in the middle: as if nothing had been. And going back to where it was is no step.
    const uint32_t before = steps();
    static char text[4096];
    ed_copy(text, sizeof text, text_now());
    hold(120, 320, 200, 200);
    CHECK(v->ahead && strcmp(text_now(), text) == 0 && !at(&v->parts[3], 100, 300));
    robot_key(r, UK_ESCAPE, 0);
    CHECK(as_its_text() && at(&v->parts[3], 100, 300));
    let_go();
    robot_move(r, win_x(120), win_y(320));
    robot_button(r, 1, true, 1);
    robot_move(r, win_x(200), win_y(200)), robot_move(r, win_x(120), win_y(320));
    let_go();
    CHECK(steps() == before && strcmp(text_now(), text) == 0);

    // Three at once keep their places to each other.
    robot_key(r, 'a', UI_CTRL);
    CHECK_EQ(look()->chosen_count, 3);
    const int32_t dx = v->parts[2].at[0] - v->parts[3].at[0], dy = v->parts[2].at[1] - v->parts[3].at[1];
    drag(120, 320, 100, 10);
    CHECK(v->parts[2].at[0] - v->parts[3].at[0] == dx && v->parts[2].at[1] - v->parts[3].at[1] == dy && v->parts[2].at[1] == 0);
    while (steps() && ed_tab(e)->doc.step_now) ed_undo(e, false);
    CHECK(strcmp(text_now(), FIRST) == 0);
    end();
}

TEST(sheet_steps_and_guides) {                             // to other edges and middles first, then to the grid, and whole units at any size
    static const char FIRST[] = "qge document 1\n[paper]\nsize = 600 400\n[box]\nat = 103 100\nsize = 80 60\n[box]\nat = 300 200\nsize = 80 60\n";
    if (!open_document("guides", FIRST)) return;
    Editor *e = r->e;
    hold(340, 230, 146, 228);                              // its left edge comes near that of the first one
    CHECK(v->parts[2].at[0] == 103 && v->guide[0].on && v->guide[0].down && v->guide[0].at == 103);
    let_go();
    CHECK(v->parts[2].at[0] == 103 && v->parts[2].at[1] % 10 == 0 && !v->guide[0].on);
    robot_key(r, 'z', UI_CTRL);
    drag(340, 230, 363, 262);                              // nothing near: the grid
    CHECK(at(&v->parts[2], 320, 230) || at(&v->parts[2], 320, 240) || at(&v->parts[2], 330, 230));
    robot_key(r, 'z', UI_CTRL);
    r->in.mods = UI_CTRL;                                  // not this time
    hold(340, 230, 363, 262);
    r->in.mods = 0;
    robot_key(r, 'z', UI_CTRL);
    let_go();
    while (ed_tab(e)->doc.step_now) ed_undo(e, false);

    robot_key(r, 'n', 0);
    ed_paper_choose(e, 1, false);                          // 800 %, and far beyond: a drag of one pixel is never a part of a unit
    robot_move(r, win_x(143), win_y(130));
    for (int i = 0; i < 60; i++) robot_event(r, EVENT_WHEEL)->y = 1, robot_frame(r);
    CHECK(look()->scale * e->scale > 60);
    const float px = e->ui.x, py = e->ui.y;
    robot_button(r, 1, true, 1);
    for (int i = 1; i < 80; i++) r->in.mouse_x += 1, robot_frame(r), CHECK(v->parts[1].at[0] >= 103 && v->parts[1].at[0] <= 105);
    robot_button(r, 1, false, 1);
    CHECK(!strstr(text_now(), "."));
    (void)px, (void)py;
    for (int i = 0; i < 120; i++) robot_event(r, EVENT_WHEEL)->y = -1, robot_frame(r);
    CHECK(look()->scale > 0.01f);
    robot_key(r, 'f', 0);
    CHECK(win_x(0) > v->shown.x && win_x(600) < v->shown.x + v->shown.w && win_y(400) < v->shown.y + v->shown.h);
    robot_drag(r, win_x(300), win_y(100), win_x(300) + 90, win_y(100) + 40, 3);                    // the middle button pushes
    CHECK(fabsf(win_x(0) - v->shown.x) > 1 && ed_tab(e)->doc.step_now <= 1);
    end();
}

TEST(sheet_typing_in_place) {
    static const char FIRST[] = "qge document 1\n[paper]\nsize = 600 400\n[text]\nat = 100 100\nsize = 30\ntext = Hello\n[field]\nname = name\nat = 100 200\nsize = 30\nwidth = 200\n[region]\nname = place\nat = 300 200\nsize = 200 100\n";
    if (!open_document("typing", FIRST)) return;
    Editor *e = r->e;
    twice(120, 120);
    CHECK(v->typing == 1);
    robot_key(r, UK_END, 0);
    robot_type(r, ",\nW\xC3\xB6rld \\n");                  // Enter is a new line, and a backslash is itself
    CHECK(!has("rld") && strcmp(v->parts[1].text, "Hello,\nW\xC3\xB6rld \\n") == 0 && steps() == 0);
    robot_key(r, UK_ENTER, UI_CTRL);
    CHECK(has("text = Hello,\\nW\xC3\xB6rld \\\\n\n") && steps() == 1 && as_its_text());
    robot_key(r, UK_ENTER, 0);                             // again, with the key, and given up
    CHECK(v->typing == 1);
    robot_type(r, "all of it is gone");
    robot_key(r, UK_ESCAPE, 0);
    CHECK(!v->typing && steps() == 1 && as_its_text() && has("W\xC3\xB6rld"));
    twice(120, 120);
    robot_type(r, "Bye");
    click(500, 50);                                        // a click beside it ends it, and that is all it does
    CHECK(has("text = Bye\n") && steps() == 2 && !v->typing);
    ed_paper_choose(e, 1, false);
    robot_key(r, UK_ENTER, 0);
    robot_key(r, UK_BACKSPACE, 0);
    robot_key(r, UK_ENTER, UI_CTRL);                       // nothing left: the text goes away
    CHECK(!has("[text]") && steps() == 3 && blocks() == 3);
    robot_key(r, 'z', UI_CTRL);
    CHECK(has("text = Bye\n"));

    twice(130, 215);                                       // of a field its example, of a region its name
    CHECK(v->kinds[v->typing] == DOC_FIELD);
    robot_type(r, "Ada Lovelace of Byron and more");
    robot_key(r, UK_ENTER, UI_CTRL);
    CHECK(has("example = Ada Lovelace of Byron and more\n"));
    twice(400, 260);
    CHECK(v->kinds[v->typing] == DOC_REGION);
    robot_type(r, "stamp_here");
    robot_key(r, UK_ENTER, 0);
    CHECK(has("name = stamp_here\n") && !v->typing);

    robot_key(r, 't', 0);                                  // an empty new text was not meant
    click(50, 350);
    CHECK(v->typing && v->typed_new);
    const uint32_t before = steps();
    robot_key(r, UK_BACKSPACE, 0);
    robot_key(r, UK_ENTER, UI_CTRL);
    CHECK(steps() == before && blocks() == 4 && as_its_text());
    robot_key(r, 't', 0);
    click(50, 350);
    robot_key(r, UK_F1 + 2, 0);                            // the Code screen in the middle of it: what is there stays
    CHECK(e->screen == SCREEN_CODE);
    robot_key(r, UK_F1 + 1, 0);
    robot_frame(r);
    CHECK(!v->typing && as_its_text() && blocks() == 5 && steps() == before + 1);
    end();
}

// What is typed on a paper is not in the text of its tab until the typing ends. So whatever else happens has to end it first.
static const char HELLO[] = "qge document 1\n[paper]\nsize = 600 400\n[text]\nat = 100 100\nsize = 30\ntext = Hello\n";
static void type_a_letter(void) {
    twice(120, 120);
    CHECK(v->typing == 1);
    robot_type(r, "A long letter");
    CHECK(strcmp(v->parts[1].text, "A long letter") == 0 && steps() == 0);
}
static const char *text_of(const char *path) {
    for (int i = 0; i < r->e->tab_count; i++)
        if (strcmp(r->e->tabs[i].path, path) == 0) return r->e->tabs[i].doc.text;
    return "";
}
static char *file_of(const char *folder) {                 // the first one in it
    static char names[4096], text[4096];
    char path[ED_PATH];
    if (plat_list_files(folder, ".txt", names, sizeof names) <= 0) return NULL;
    names[strcspn(names, "\n")] = 0;
    ed_join(path, sizeof path, folder, "/", names);
    const int64_t n = plat_read_file(path, text, sizeof text - 1);
    text[n > 0 ? n : 0] = 0;
    return text;
}
TEST(sheet_typing_is_never_lost) {
    static const char KEPT[] = "text = A long letter\n";
    for (int way = 0; way < 6; way++) {
        char name[40];
        Rect at;
        ed_text(name, sizeof name, "sheet typed %d", way);
        if (!open_document(name, HELLO)) return;
        if (way < 2) {                                     // another file, out of the list or in the row of tabs
            write_file("documents/other.doc", EMPTY);
            robot_wait(r, 1.5f);
            ed_visit(r->e, "documents/other.doc"), robot_frames(r, 2);
            ed_visit(r->e, "documents/pass.doc"), robot_frames(r, 2);
            if (!ui_find("documents/other.doc", &at)) robot_press(r, "documents", 1), robot_frames(r, 2);
        }
        type_a_letter();
        const char *say = "";
        if (way == 0) robot_press(r, "documents/other.doc", 1);
        if (way == 1) robot_key(r, UK_TAB, UI_CTRL);       // the editor's own key goes to the next tab
        if (way == 2) r->in.in.quit = true, robot_frame(r), say = "quit";
        if (way == 3) robot_key(r, 'q', UI_CTRL);
        if (way == 4) robot_key(r, 'w', UI_CTRL);
        if (way == 5) write_file("documents/pass.doc", "qge document 1\n[paper]\nsize = 600 401\n"), robot_wait(r, 2);                 // another program
        robot_frames(r, 2);
        if (!strstr(text_of("documents/pass.doc"), KEPT)) printf("  way %d %s: %s\n", way, say, text_of("documents/pass.doc")), CHECK(!"it is there");
        if (way == 2 || way == 3 || way == 4) CHECK(r->open && r->e->ask == ASK_UNSAVED);
        if (way == 5) CHECK(ed_tab(r->e)->trouble == TROUBLE_CHANGED);
        end();
    }
    // And after a crash: a draft of it, two seconds after the last letter.
    if (!open_document("sheet typed draft", HELLO)) return;
    char drafts[ED_PATH];
    ed_join(drafts, sizeof drafts, r->e->settings_folder, "drafts", "");
    type_a_letter();
    robot_wait(r, 4), ed_wait_for_draft(r->e);
    const char *kept = file_of(drafts);
    CHECK(kept && strstr(kept, KEPT) && v->typing);
    robot_key(r, UK_ESCAPE, 0);                            // as before, so there is nothing to keep
    robot_frames(r, 3), ed_wait_for_draft(r->e);
    CHECK(!file_of(drafts) && strcmp(text_now(), HELLO) == 0);
    type_a_letter();
    robot_wait(r, 4), ed_wait_for_draft(r->e);
    robot_type(r, "!"), robot_key(r, UK_ENTER, UI_CTRL);
    robot_wait(r, 4), ed_wait_for_draft(r->e);
    CHECK((kept = file_of(drafts)) != NULL && strstr(kept, "text = A long letter!\n"));
    end();
}
TEST(sheet_all_ways_into_typing) {
    Rect at;
    for (int way = 0; way < 3; way++) {
        char name[40], doc[1400];
        ed_text(name, sizeof name, "sheet into typing %d", way);
        ed_copy(doc, sizeof doc, HELLO);
        if (way == 2) memset(doc + strlen(doc) - 1, 'a', 1015), strcpy(doc + sizeof HELLO - 2 + 1015, "\n");
        if (!open_document(name, doc)) return;
        if (way == 0) {                                    // the list
            CHECK(ui_find("Hello", &at));
            robot_click_at(r, at.x + 40, at.y + 10, 1);
            robot_button(r, 1, true, 2), robot_button(r, 1, false, 2);
        }
        if (way == 1) robot_click_at(r, win_x(120), win_y(120), 2), robot_frames(r, 2), robot_press(r, "Type its text", 1);                   // the menu
        if (way == 2) ed_paper_choose(r->e, 1, false), robot_frames(r, 2), robot_press(r, "Type it on the paper", 1);                         // the inspector
        robot_frames(r, 2);
        CHECK_EQ(v->typing, 1);
        robot_type(r, "Bye"), robot_key(r, UK_ENTER, UI_CTRL);
        CHECK(has("text = Bye\n") && steps() == 1);
        end();
    }
}
TEST(sheet_typing_what_cannot_be) {
    static char many[1300];
    if (!open_document("sheet typing refused", HELLO)) return;
    memset(many, 'x', sizeof many - 1);
    twice(120, 120);                                       // one letter too many is only one letter
    robot_type(r, "a"), robot_key(r, UK_ENTER, 0);
    many[1020] = 0, robot_type(r, many);                    // a new line has two in the file
    CHECK(v->typed.length == 1022 && strlen(v->parts[1].text) == 1022);
    robot_type(r, "y");
    CHECK(v->typed.length == 1022 && v->typing == 1 && r->e->status_kind == SAY_BAD && strstr(r->e->status, "too long: at most 1023 bytes"));
    robot_key(r, UK_BACKSPACE, 0), robot_type(r, "z"), robot_key(r, UK_ENTER, UI_CTRL);
    CHECK(strlen(v->parts[1].text) == 1022 && v->parts[1].text[0] == 'a' && v->parts[1].text[1] == '\n' && v->parts[1].text[1021] == 'z' && steps() == 1);
    many[1020] = 'x', twice(120, 120), robot_type(r, "b");                             // more at once than there is room for: none of it
    plat_copy_text(many), robot_key(r, 'v', UI_CTRL);
    CHECK(r->e->status_kind == SAY_BAD && strcmp(v->typed.text, "b") == 0);
    robot_key(r, UK_ESCAPE, 0);
    end();

    if (!open_document("sheet names refused", "qge document 1\n[paper]\nsize = 600 400\n[picture]\nat = 20 50\nsize = 100 100\nname = photo\n[picture]\nat = 300 50\nsize = 200 200\nname = x\n")) return;
    twice(400, 150);
    robot_type(r, "photo");
    CHECK(v->typing == 2 && v->typed_wrong && r->e->status_kind == SAY_BAD);           // there is one, but the name is not finished
    robot_type(r, "_left"), robot_key(r, UK_ENTER, 0);
    CHECK(has("name = photo_left\n") && !v->typed_wrong && steps() == 1);
    twice(400, 150), robot_type(r, "photo"), robot_key(r, UK_ENTER, 0);                // now it is
    CHECK(has("name = photo_left\n") && !v->typing && steps() == 1 && r->e->status_kind == SAY_BAD);
    many[70] = 0, twice(400, 150), robot_type(r, "n"), plat_copy_text(many), robot_key(r, 'v', UI_CTRL);
    CHECK(strcmp(v->typed.text, "n") == 0 && !v->typed_wrong);
    robot_key(r, UK_ESCAPE, 0);
    end();

    if (!open_document("sheet empty text", EMPTY)) return;                             // a new one that stays empty was not meant, however the typing ends
    robot_key(r, 't', 0), click(50, 350), robot_key(r, UK_BACKSPACE, 0), robot_key(r, 's', UI_CTRL), robot_frames(r, 2);
    CHECK(blocks() == 1 && !has("[text]") && steps() == 0);
    robot_key(r, 't', 0), click(50, 350), robot_type(r, "yes"), robot_key(r, UK_ESCAPE, 0);                                                   // and one with letters stays: Esc says that it is done
    CHECK(blocks() == 2 && has("text = yes\n") && steps() == 1);
    end();
}
TEST(sheet_keys_while_the_button_is_down) {
    static const char TWO[] = "qge document 1\n[paper]\nsize = 600 400\n[box]\nat = 20 50\nsize = 100 100\n[text]\nat = 300 50\nsize = 20\ntext = Zoe\n[box]\nat = 20 200\nsize = 9 9\n";
    for (int list = 0; list < 2; list++) {
        Rect at;
        if (!open_document(list ? "sheet keys list" : "sheet keys", TWO)) return;
        ed_paper_choose(r->e, 1, false), ed_paper_choose(r->e, 2, true), robot_frame(r);
        if (list) CHECK(ui_find("Zoe", &at)), robot_move(r, at.x + 40, at.y + 10);
        else robot_move(r, win_x(310), win_y(60)), r->in.mods = UI_SHIFT;
        robot_button(r, 1, true, 1);
        r->in.mods = 0;
        robot_key(r, UK_DELETE, 0);
        CHECK_EQ(blocks(), 2);
        let_go();
        CHECK_EQ(look()->chosen_count, 0);                 // the block that is left has the number of one that is gone
        end();
    }
}
TEST(sheet_needed_by_several) {
    static const char TWO[] = "qge document 1\n[paper]\nsize = 600 400\n[field]\nname = a\nat = 20 50\nsize = 20\nwidth = 100\n[field]\nname = b\nat = 20 90\nsize = 20\nwidth = 200\n";
    if (!open_document("sheet needed", TWO)) return;
    for (int both = 0; both < 2; both++) {                 // a width can go back to the usual one, for one and for two, and a size cannot
        ed_paper_choose(r->e, 1, false);
        if (both) ed_paper_choose(r->e, 2, true);
        robot_frames(r, 2), robot_press(r, "width?", 1), robot_frames(r, 2), robot_press(r, "Back to that value", 1), robot_frames(r, 2);
        CHECK(!has("width = 100") && has("width = 200") == !both);
        robot_key(r, UK_ESCAPE, 0), robot_key(r, 'z', UI_CTRL);
        CHECK(strcmp(text_now(), TWO) == 0);
    }
    Rect none;
    robot_press(r, "size?", 1), robot_frames(r, 2);
    CHECK(!ui_find("Back to that value", &none));
    robot_key(r, UK_ESCAPE, 0), robot_key(r, UK_ESCAPE, 0);
    ed_paper_choose(r->e, 0, false), ed_paper_choose(r->e, 1, false), ed_paper_choose(r->e, 2, true), robot_frames(r, 2);
    robot_press(r, "width?", 1), robot_frames(r, 2);
    CHECK(ui_find("Back to that value", &none));
    end();
}

TEST(sheet_an_example_that_does_not_fit) {
    static const char FIRST[] = "qge document 1\n[paper]\nsize = 600 400\n[field]\nname = name\nat = 100 200\nsize = 30\nwidth = 100\nunderline = yes\nexample = Ada\n[text]\nat = 550 20\nsize = 30\ntext = far to the right\n";
    if (!open_document("fits", FIRST)) return;
    CHECK(ed_paper_fits(v, 1) && !ed_paper_fits(v, 2));
    ed_paper_choose(r->e, 1, false);
    robot_frames(r, 2);
    type_value("example", "Bartholomew of the hill");
    CHECK(!ed_paper_fits(v, 1));                           // it breaks into two lines, and there is one rule
    type_value("width", "400");
    CHECK(ed_paper_fits(v, 1));
    end();
}

TEST(sheet_copies) {
    static const char FIRST[] = "qge document 1\n[paper]\nsize = 600 400\n[field]\nname = name\nat = 100 100\nsize = 30\n[box]\nat = 300 100\nsize = 100 50\ncolor = #ff0000\n";
    if (!open_document("copies", FIRST)) return;
    Editor *e = r->e;
    robot_key(r, 'a', UI_CTRL), robot_key(r, 'c', UI_CTRL);
    CHECK(strstr(plat_paste_text(), "[field]\nname = name\n") && strstr(plat_paste_text(), "color = #ff0000"));
    robot_key(r, 'v', UI_CTRL);
    CHECK(blocks() == 5 && has("name = name2\n") && at(&v->parts[4], 310, 110) && look()->chosen_count == 2 && steps() == 1);
    robot_key(r, 'v', UI_CTRL);
    CHECK(blocks() == 7 && has("name = name3\n") && at(&v->parts[6], 320, 120));
    robot_key(r, 'd', UI_CTRL);
    CHECK(blocks() == 9 && has("name = name4\n") && steps() == 3);
    robot_key(r, 'x', UI_CTRL);
    CHECK(blocks() == 7 && !has("name4") && steps() == 4);
    back_and_forth(FIRST, 4);

    write_file("documents/other.doc", "qge document 1\n[paper]\nsize = 200 120\n");               // a smaller paper: they are pushed inside
    ed_visit(e, "documents/other.doc");
    robot_frames(r, 2);
    plat_copy_text("[box]\nat = 500 300\nsize = 100 50\n");
    robot_key(r, 'v', UI_CTRL);
    CHECK(blocks() == 2 && at(&v->parts[1], 100, 70));
    plat_copy_text("Just words\r\nin two lines");          // from any other program
    robot_key(r, 'v', UI_CTRL);
    CHECK(has("text = Just words\\nin two lines\n") && blocks() == 3);
    plat_copy_text("[thing]\nname = Zoe\n");               // a thing of a room is only words here
    robot_key(r, 'v', UI_CTRL);
    CHECK(blocks() == 4 && v->kinds[3] == DOC_TEXT);
    robot_key(r, UK_DELETE, 0);
    CHECK_EQ(blocks(), 3);
    robot_key(r, 'a', UI_CTRL), robot_key(r, 'd', UI_SHIFT);   // the keys of the Scene screen, which has them from Blender
    CHECK_EQ(blocks(), 5);
    robot_key(r, 'x', 0);
    CHECK(blocks() == 3 && as_its_text());
    end();
}

TEST(sheet_order_and_pages) {
    static const char FIRST[] = "qge document 1\n[paper]\nsize = 600 400\n[box]\nat = 10 10\nsize = 100 50\n[text]\nat = 20 20\nsize = 20\ntext = one\n[text]\nat = 30 60\nsize = 20\ntext = two\n";
    if (!open_document("pages", FIRST)) return;
    Editor *e = r->e;
    Rect one, two;
    CHECK(ui_find("box", &one) && ui_find("two", &two));
    robot_drag(r, one.x + 30, one.y + 12, two.x + 40, two.y + 20, 1);            // the box in front of everything
    CHECK(v->kinds[3] == DOC_BOX && steps() == 1 && look()->chosen[0] == 3);
    robot_key(r, UK_PAGE_DOWN, UI_CTRL);
    CHECK(v->kinds[2] == DOC_BOX && look()->chosen[0] == 2);
    ed_paper_layer(e, -2);
    CHECK(v->kinds[1] == DOC_BOX);
    ed_paper_layer(e, -1), ed_paper_layer(e, -2);          // it is there
    CHECK_EQ(steps(), 3);
    back_and_forth(FIRST, 3);
    CHECK(strcmp(text_now(), FIRST) == 0 || v->kinds[1] == DOC_BOX);

    robot_press(r, "Add a page behind this one", 1);
    robot_frame(r);
    CHECK(v->page_count == 2 && look()->page == 1 && has("[page]\n"));
    robot_key(r, 'b', 0);
    drag(100, 100, 200, 200);
    CHECK(v->page_of[last() - v->parts] == 1 && desk_page(&v->desk->papers[0], &v->docs->docs[0]) == 1);                       // and the picture shows this one
    ed_page_copy(e, 1);
    robot_frame(r);
    CHECK(v->page_count == 3 && look()->page == 2 && v->page_to[2] - v->page_from[2] == 1);
    CHECK(ui_find("Page 3", &one) && ui_find("Page 1", &two));
    robot_drag(r, one.x + 20, one.y + 20, two.x + 4, two.y + 20, 1);             // the third one becomes the first
    robot_frame(r);
    CHECK(v->page_count == 3 && look()->page == 0 && v->page_to[0] - v->page_from[0] == 1 && v->page_to[1] - v->page_from[1] == 3);
    robot_press(r, "Page 2", 1);
    robot_frame(r);
    CHECK(look()->page == 1 && look()->chosen_count == 1 && v->kinds[look()->chosen[0]] == DOC_PAGE);
    type_value("color", "#112233");
    CHECK(has("[page]\ncolor = #112233\n"));
    ed_page_remove(e, 1);
    CHECK(v->page_count == 2 && !has("text = one"));
    robot_key(r, UK_PAGE_UP, 0), robot_key(r, UK_PAGE_DOWN, 0), robot_key(r, UK_PAGE_DOWN, 0);
    CHECK_EQ(look()->page, 1);
    ed_page_remove(e, 0);
    ed_page_remove(e, 0);                                  // the last one stays
    CHECK_EQ(v->page_count, 1);
    back_and_forth(FIRST, steps());
    for (int i = 0; i < 20; i++) ed_page_add(e);
    CHECK(v->page_count == DOC_PAGES && as_its_text());
    end();
}

TEST(sheet_lines_things_up) {
    static const char FIRST[] = "qge document 1\n[paper]\nsize = 600 400\n[box]\nat = 10 10\nsize = 100 50\n[box]\nat = 200 100\nsize = 50 20\n[line]\nat = 330 200\nto = 300 220\n[region]\nname = a\nat = 500 300\nsize = 60 60\n";
    if (!open_document("aligned", FIRST)) return;
    Editor *e = r->e;
    robot_key(r, 'a', UI_CTRL);                            // the region was chosen last: all go by it
    robot_frames(r, 2);
    robot_press(r, "Left edges in line", 1);
    CHECK(v->parts[1].at[0] == 500 && v->parts[2].at[0] == 500 && v->parts[3].at[0] == 530 && v->parts[3].to[0] == 500 && steps() == 1);
    robot_key(r, 'z', UI_CTRL);
    robot_press(r, "Middles in line, side by side", 1);
    CHECK(v->parts[1].at[1] == 305 && v->parts[2].at[1] == 320 && v->parts[3].at[1] == 320 && v->parts[3].to[1] == 340);
    robot_key(r, 'z', UI_CTRL);
    robot_press(r, "The same room between them, across", 1);
    CHECK(v->parts[1].at[0] == 10 && v->parts[4].at[0] == 500);
    const int32_t a = v->parts[2].at[0] - 110, b = v->parts[3].to[0] - v->parts[2].at[0] - 50, c = 500 - v->parts[3].at[0];
    CHECK(abs(a - b) <= 1 && abs(b - c) <= 1);
    robot_key(r, 'z', UI_CTRL);
    ed_paper_choose(e, 1, false);                          // one alone: by the paper
    robot_frames(r, 2);
    robot_press(r, "Right edges in line", 1), robot_press(r, "Lower edges in line", 1);
    CHECK(at(&v->parts[1], 500, 350));
    end();
}

TEST(sheet_lens_and_bare) {                                // looking changes nothing
    static const char FIRST[] = "qge document 1\n[paper]\nsize = 600 400\n[text]\nat = 100 100\nsize = 6\ntext = so small\n[region]\nname = a\nat = 300 100\nsize = 100 100\nunderline = no\n";
    if (!open_document("lens", FIRST)) return;
    Editor *e = r->e;
    robot_key(r, ' ', 0);
    robot_move(r, win_x(110), win_y(104));
    CHECK(v->lens && e->lens.inst_count > 0);
    const float nearer = v->nearer;
    robot_event(r, EVENT_WHEEL)->y = 2;
    const float scale = look()->scale;
    robot_frame(r);
    CHECK(v->nearer > nearer && look()->scale == scale);
    drag(110, 104, 200, 200);
    CHECK(steps() == 0 && look()->chosen_count == 0);
    robot_key(r, ' ', 0);
    CHECK(!v->lens && e->lens.inst_count == 0);
    robot_key(r, 'g', 0);
    drag(350, 150, 200, 200);
    CHECK(v->bare && steps() == 0);
    robot_key(r, UK_ESCAPE, 0);
    CHECK(!v->bare);
    drag(350, 150, 200, 200);
    CHECK_EQ(steps(), 1);
    end();
}

// Every property of every table is changed as a person would do it, and then the file says so. Undone, it is the first file.
TEST(sheet_every_value_in_the_inspector) {
    static const char FIRST[] = "qge document 1\n[paper]\nsize = 600 400\n[page]\n[text]\nat = 20 20\nsize = 20\ntext = one\n[field]\nname = a\nat = 20 50\nsize = 20\n[region]\nname = b\nat = 20 100\nsize = 20 20\n"
        "[box]\nat = 20 150\nsize = 20 20\n[line]\nat = 20 200\nto = 90 200\n[picture]\nat = 20 250\nsize = 20 20\nname = p\n";
    if (!open_document("values", FIRST)) return;
    Editor *e = r->e;
    CHECK(put_image("ada", 40, 50) && wait_for_image());
    CHECK_EQ(blocks(), 8);
    for (uint32_t block = 0; block < 8; block++) {
        const DocBlockKind kind = v->kinds[block];
        const PropTable *table = &DOC_BLOCK[kind].table;
        for (uint32_t p = 0; p < table->count; p++) {
            const Prop *prop = &table->props[p];
            char name[64], line[80], word[32];
            const char *value = "";
            ed_paper_choose(e, block, false);
            robot_frames(r, 2);
            switch (prop->kind) {
            case PROP_WHOLE: case PROP_NUMBER: type_value(prop->name, value = prop->low <= 13 ? "13" : "41"); break;
            case PROP_PAIR: {
                const bool size = strcmp(prop->name, "size") == 0;
                ed_text(name, sizeof name, "%s %s", prop->name, size ? "w" : "x"), type_value(name, block ? "33" : "633");
                ed_text(name, sizeof name, "%s %s", prop->name, size ? "h" : "y"), type_value(name, block ? "44" : "444");
                value = block ? "33 44" : "633 444";
                break;
            }
            case PROP_YES_NO:
                value = prop_load(prop, &v->parts[block]).n[0] != 0 ? "no" : "yes";
                robot_press(r, prop->name, 1);
                break;
            case PROP_COLOR: type_value(prop->name, value = "#12345678"); break;
            case PROP_CHOICE: {
                const char *from = strchr(prop->from, '|') + 1;
                robot_press(r, prop->name, 1);
                robot_frames(r, 2);
                ed_text(word, sizeof word, "%.*s", (int)strcspn(from, "|"), from);
                robot_press(r, value = word, 1);
                break;
            }
            case PROP_TEXT: type_value(prop->name, value = "gruen 7"); break;
            case PROP_ASSET:
                robot_press(r, prop->name, 1);
                robot_frames(r, 2);
                robot_type(r, "ada");
                robot_key(r, UK_ENTER, 0);
                value = "ada";
                break;
            case PROP_THREE: break;
            }
            robot_frames(r, 2);
            ed_text(line, sizeof line, "\n%s = %s\n", prop->name, value);
            if (!has(line)) printf("[%s] %s: the file does not say%s%s\n", DOC_BLOCK[kind].head, prop->name, line, e->status);
            CHECK(has(line) && as_its_text());
            while (ed_tab(e)->doc.step_now) ed_undo(e, false);
            CHECK(strcmp(text_now(), FIRST) == 0);
            robot_frames(r, 2);
        }
    }
    end();
}

TEST(sheet_inspector_goes_in_steps) {
    static const char FIRST[] = "qge document 1\n[paper]\nsize = 600 400\n[box]\nat = 20 150\nsize = 20 20\n[box]\nat = 90 200\nsize = 40 20\n[field]\nname = a\nat = 20 50\nsize = 20\n[field]\nname = b\nat = 20 80\nsize = 20\n[region]\nname = c\nat = 200 80\nsize = 20 20\n";
    if (!open_document("steps", FIRST)) return;
    Editor *e = r->e;
    Rect box;
    ed_paper_choose(e, 1, false);
    robot_frames(r, 2);
    CHECK(ui_find("corner", &box));                        // a number that is dragged is one step
    robot_move(r, box.x + 20, box.y + 10);
    robot_button(r, 1, true, 1);
    for (int i = 1; i <= 4; i++) robot_move(r, box.x + 20 + (float)i * 6, box.y + 10);
    CHECK(v->parts[1].corner > 0 && steps() == 0 && v->ahead);
    let_go();
    CHECK(steps() == 1 && has("corner = ") && strstr(ed_next_undo(e, false), "changed corner of box"));
    robot_key(r, 'z', UI_CTRL);
    robot_move(r, box.x + 20, box.y + 10);
    robot_button(r, 1, true, 1);
    for (int i = 1; i <= 4; i++) robot_move(r, box.x + 20 + (float)i * 6, box.y + 10);
    robot_key(r, UK_ESCAPE, 0);
    let_go();
    CHECK(strcmp(text_now(), FIRST) == 0 && as_its_text());

    ed_paper_choose(e, 2, true);                           // two at once, and only one half of a pair
    robot_frames(r, 2);
    const uint32_t first = steps();
    type_value("at x", "300");
    CHECK(at(&v->parts[1], 300, 150) && at(&v->parts[2], 300, 200) && steps() == first + 1);
    ed_paper_choose(e, 3, true);                           // of several kinds what all of them have
    robot_frames(r, 2);
    CHECK(ui_find("color", &box) && !ui_find("corner", &box) && !ui_find("size w", &box) && !ui_find("name", &box));
    type_value("color", "#ff0000");
    CHECK(v->parts[1].color == 0xFF0000FFu && v->parts[3].color == 0xFF0000FFu);

    // What is not possible is refused in words, and nothing has changed.
    ed_paper_choose(e, 3, false);
    robot_frames(r, 2);
    const uint32_t before = steps();
    type_value("name", "b");
    CHECK(steps() == before && has("name = a\n") && as_its_text() && e->status_kind == SAY_BAD && strncmp(e->status, "Not changed: ", 13) == 0);
    type_value("at x", "5000");
    CHECK(as_its_text());
    ed_paper_choose(e, 0, false);
    robot_frames(r, 2);
    type_value("size w", "100");
    CHECK(has("size = 600 400") && as_its_text());

    // Back to the usual value, with the key and with the menu. What has to be there cannot go.
    ed_paper_choose(e, 1, false);
    robot_frames(r, 2);
    robot_press(r, "color?", 1);
    robot_frames(r, 2);
    robot_press(r, "Back to that value", 1);
    robot_frames(r, 2);
    CHECK(!(v->given[1] & ed_doc_given(DOC_BOX, "color")) && steps() == before + 1);
    robot_press(r, "size?", 1);
    robot_frames(r, 2);
    robot_press(r, "Back to that value", 1);
    robot_frames(r, 2);
    CHECK_EQ(steps(), before + 1);
    robot_key(r, UK_ESCAPE, 0);

    // F5 in the middle of typing takes what was typed.
    robot_press(r, "edge", 1);
    robot_key(r, 'a', UI_CTRL);
    robot_type(r, "4");
    robot_key(r, 's', UI_CTRL);
    robot_frames(r, 3);
    CHECK(strstr(file_text("documents/pass.doc"), "edge = 4\n") != NULL);
    end();
}

TEST(sheet_the_slip_of_the_desk_game) {                     // D02: made here with the mouse, it is samples/switchboard/documents/slip.doc to the last byte
    static char wanted[4096];
    if (!open_document("slip", EMPTY)) return;
    type_value("size h", "300");
    robot_press(r, "Show all of the paper (F)", 1);
    robot_key(r, 't', 0);
    click(40, 40);
    robot_type(r, "INCOMING CALL");
    robot_key(r, UK_ENTER, UI_CTRL);
    robot_key(r, 'e', 0);
    drag(40, 110, 580, 150);
    robot_frames(r, 2);
    robot_type(r, "request\n");
    type_value("size", "32");
    twice(60, 130);
    robot_type(r, "Mrs. Halloran, please. She keeps the lighthouse.");
    robot_key(r, UK_ENTER, UI_CTRL);
    const int64_t n = plat_read_file(QGE_SOURCE "/samples/switchboard/documents/slip.doc", wanted, sizeof wanted - 1);
    CHECK(n > 0);
    if (strcmp(text_now(), wanted) != 0) printf("%s\n", text_now());
    CHECK(strcmp(text_now(), wanted) == 0);
    CHECK(ed_paper_fits(v, 2));
    end();
}

TEST(sheet_the_running_game_has_it) {                      // a moment after it was saved
    if (!open_document("a game", "qge document 1\n[paper]\nsize = 600 400\n[region]\nname = here\nat = 100 100\nsize = 100 100\n")) return;
    Editor *e = r->e;
    write_file("main.lua", "local game = {}\nfunction game.new_state() return {} end\nfunction game.on_tick() end\nfunction game.on_draw() end\nfunction game.on_start() qge.add_paper(\"pass\", 900, 500) end\nreturn game\n");
    robot_wait(r, 1.5f);
    robot_key(r, UK_F1 + 4, 0);
    robot_frames(r, 5);
    if (!e->play.started) printf("%s\n", e->play.error);
    CHECK(e->play.started && session_desk(e->play.session)->paper_count == 1);
    robot_key(r, UK_F1 + 1, 0);
    robot_frames(r, 2);
    drag(150, 150, 350, 150);
    CHECK(has("at = 300 100\n"));
    robot_key(r, 's', UI_CTRL);
    robot_frames(r, 5);
    CHECK(e->play.started && !e->play.broken);
    CHECK_EQ(session_docs(e->play.session)->items[0].x, 300);
    end();
}

// ---- a monkey ----
static uint32_t any(Pcg32 *random, uint32_t below) { return pcg32_below(random, below); }
static void anywhere(Pcg32 *random, Rect in, float *x, float *y) {
    const float a = (float)any(random, 1000) / 1000, b = (float)any(random, 1000) / 1000;
    *x = in.x + in.w * a, *y = in.y + in.h * b;
}
static bool is_sheet(void) { return r->e->has_project && ed_tab(r->e) && ed_as_sheet(ed_tab(r->e)) && ed_paper(r->e); }

static const char *monkey_does(Pcg32 *random) {
    static const uint16_t KEYS[] = {'v', 't', 'e', 'p', 'b', 'l', 'r', 'n', 'g', ' ', 'f', 'x', UK_DELETE, UK_LEFT, UK_RIGHT, UK_UP, UK_DOWN, UK_PAGE_UP, UK_PAGE_DOWN, UK_TAB, UK_ESCAPE, UK_ENTER, UK_ESCAPE, UK_ESCAPE, UK_ENTER};
    static const uint16_t WITH_CTRL[] = {'d', 'c', 'v', 'x', 'a', 'v', 'd', 's', 'z', 'z', 'z', 'y', 'y', UK_PAGE_UP, UK_PAGE_DOWN, UK_ENTER};
    static const char *const WORDS[] = {"1", "-2.5", "0", "name", "PASSPORT", "#40ff80", "x", " ", "120", "90", "\xC3\xBC", "\\n", "ada", ".", "\\", "a longer text\nof two lines"};
    Editor *e = r->e;
    const float w = e->ui.w, h = e->ui.h;
    const Rect right = {w - e->right_w - 8, 84, e->right_w, h - 120}, left = {8, 60, e->left_w, h - 100}, view = v->shown;
    float x, y, to_x, to_y;
    const uint32_t what = any(random, 43);
    if (what == 40) {                                      // a button that is held where it is, keys, and only then it comes up
        const bool list = any(random, 3) == 0;
        anywhere(random, list ? left : view, &x, &y);
        if (!list && is_sheet() && look()->chosen_count && any(random, 2)) {
            int32_t box[4];
            ed_paper_box(v, look()->chosen[0], true, box);
            x = win_x((float)(box[0] + box[2]) / 2), y = win_y((float)(box[1] + box[3]) / 2);
        }
        const uint32_t mods = any(random, 3), keys = 1 + any(random, 3);
        robot_move(r, x, y);
        r->in.mods = mods == 0 ? UI_SHIFT : mods == 1 ? UI_CTRL : 0;
        robot_button(r, 1, true, 1);
        r->in.mods = 0;
        for (uint32_t k = 0; k < keys; k++) {
            if (any(random, 2)) robot_key(r, KEYS[any(random, sizeof KEYS / sizeof *KEYS)], 0);
            else robot_key(r, WITH_CTRL[any(random, sizeof WITH_CTRL / sizeof *WITH_CTRL)], UI_CTRL);
        }
        robot_button(r, 1, false, 1);
        return "keys while the button is down";
    }
    if (what == 41) {                                      // another program writes the file
        static const char *const TEXTS[] = {"qge document 1\n[paper]\nsize = 300 200\n[page]\n[box]\nat = 10 10\nsize = 50 40\n[page]", "qge document 1\n[paper]\nsize = 1 1\n[box]\nat = 0 0\nsize = 1 1\n", "broken",
                                            "qge document 1\n[paper]\nsize = 600 400\n[text]\nat = 1 1\nsize = 20\ntext =\n[text]\nat = 5 5\nsize = 30\ntext = a\\nb\n"};
        if (any(random, 6)) return "nothing";
        write_file(ed_tab(e) && ed_tab(e)->paper ? ed_tab(e)->path : "documents/other.doc", TEXTS[any(random, 4)]);
        robot_wait(r, 1.5f);
        return "another program";
    }
    if (what == 42) {                                      // what other programs leave in the clipboard
        static const char *const TEXTS[] = {"[box]\nat = 5 5\nsize = 9999 1\n", "[box]\nat = 5 5\nsize = 10 10\n[field]\nname = q\nat = 10 10\nsize = 20\n", "[text]\nat = 1 1\n", "\t\r\n \\q", "[page]\n", "\xff\xfe"};
        plat_copy_text(TEXTS[any(random, 6)]);
        robot_key(r, 'v', UI_CTRL);
        return "an odd clipboard";
    }
    if (what < 13) {                                       // the hand on the paper: tools, things, handles, boxes
        if (what > 9) { const uint32_t pen = any(random, PEN_COUNT); v->pen = (Pen)pen; }
        anywhere(random, view, &x, &y);
        anywhere(random, view, &to_x, &to_y);
        if (what < 6 && is_sheet() && look()->chosen_count) {                    // mostly at what is chosen, and at its handles
            int32_t box[4];
            ed_paper_box(v, look()->chosen[0], true, box);
            const uint32_t right_side = any(random, 3), lower = any(random, 3);
            x = win_x((float)box[0] + (float)(box[2] - box[0]) * (float)right_side * 0.5f), y = win_y((float)box[1] + (float)(box[3] - box[1]) * (float)lower * 0.5f);
            to_x = x + (float)any(random, 200) - 100;
            to_y = y + (float)any(random, 100) - 50;
        }
        const uint32_t mods = any(random, 6), button = any(random, 10);
        r->in.mods = mods < 4 ? 0 : mods == 4 ? UI_SHIFT : UI_CTRL;
        if (any(random, 3)) {
            robot_move(r, x, y);
            robot_button(r, button < 8 ? 1 : button == 8 ? 2 : 3, true, 1);
            robot_move(r, (x + to_x) / 2, (y + to_y) / 2), robot_move(r, to_x, to_y);
            const uint32_t between = any(random, 12);
            if (between == 0) robot_key(r, UK_ESCAPE, 0);
            if (between == 1) robot_key(r, 'z', UI_CTRL);
            if (between == 2) robot_key(r, UK_DELETE, 0);
            for (uint8_t b = 1; b <= 3; b++) robot_button(r, b, false, 1);
        } else if (any(random, 3) == 0) {
            robot_click_at(r, x, y, 1);
            robot_button(r, 1, true, 2), robot_button(r, 1, false, 2);
        } else robot_click_at(r, x, y, button < 8 ? 1 : 2);
        r->in.mods = 0;
        return "the hand on the paper";
    }
    if (what < 18) {
        if (any(random, 12) == 0) robot_key(r, 'd', UI_SHIFT);
        else robot_key(r, KEYS[any(random, sizeof KEYS / sizeof *KEYS)], 0);
        return "a key";
    }
    if (what < 23) { robot_key(r, WITH_CTRL[any(random, sizeof WITH_CTRL / sizeof *WITH_CTRL)], UI_CTRL); return "a key with Ctrl"; }
    if (what < 25) { robot_type(r, WORDS[any(random, sizeof WORDS / sizeof *WORDS)]); return "a word"; }
    if (what < 30) {                                       // the inspector: a click, a word, a number that is dragged
        anywhere(random, right, &x, &y);
        robot_click_at(r, x, y, any(random, 6) ? 1 : 2);
        robot_frame(r);
        if (any(random, 3)) robot_type(r, WORDS[any(random, sizeof WORDS / sizeof *WORDS)]);
        if (any(random, 3)) robot_key(r, any(random, 4) ? UK_ENTER : UK_TAB, 0);
        else {
            anywhere(random, right, &to_x, &to_y);
            robot_drag(r, x, y, to_x, to_y, 1);
        }
        return "the inspector";
    }
    if (what < 34) {                                       // the lists on the left, and a file onto the paper
        anywhere(random, left, &x, &y), anywhere(random, any(random, 4) ? left : view, &to_x, &to_y);
        if (any(random, 3)) robot_drag(r, x, y, to_x, to_y, 1);
        else robot_click_at(r, x, y, any(random, 3) ? 1 : 2);
        return "the lists";
    }
    if (what == 34) { ed_visit(e, any(random, 3) ? "documents/pass.doc" : "documents/other.doc"); return "another document"; }
    if (what == 35) {                                      // buttons over the picture, tabs, questions
        anywhere(random, (Rect){view.x, 50, view.w, view.y + 60 - 50}, &x, &y);
        robot_click_at(r, x, y, 1);
        return "the top";
    }
    if (what == 36) {
        robot_move(r, view.x + view.w / 2, view.y + view.h / 2);
        const float turn = (float)any(random, 7) - 3;
        robot_event(r, EVENT_WHEEL)->y = turn;
        robot_frame(r);
        return "the wheel";
    }
    if (what == 37) { robot_key(r, 'z', UI_CTRL), robot_key(r, 'z', UI_CTRL), robot_key(r, 'z', UI_CTRL); return "undo"; }
    if (what == 38) {                                      // a line of a menu
        robot_click_at(r, view.x + view.w / 2, view.y + view.h / 2, 2);
        robot_frame(r);
        const float down = (float)any(random, 300);
        robot_click_at(r, view.x + view.w / 2 + 40, view.y + view.h / 2 - 150 + down, 1);
        return "a menu";
    }
    robot_key(r, UK_F1 + 4, UI_SHIFT);
    robot_wait(r, 0.1f);
    return "a while";
}

static bool same_items(const DocSet *a, const DocSet *b) {
    bool same = a->item_count == b->item_count;
    for (uint32_t i = 0; i < a->item_count && same; i++) {
        DocItem x = a->items[i], y = b->items[i];
        same = strcmp(x.text ? x.text : "", y.text ? y.text : "") == 0 && strcmp(x.picture ? x.picture : "", y.picture ? y.picture : "") == 0;
        x.text = y.text = x.picture = y.picture = NULL;    // they point into the set
        same &= memcmp(&x, &y, sizeof x) == 0;
    }
    return same;
}

TEST(sheet_monkey) {                                       // --sheet_monkey=20000 for the whole gate, --sheet_seed=2 for another one
    static char text[TAB_CAP], new_text[TAB_CAP];
    static DocSet fresh;
    char place[40];
    ed_text(place, sizeof place, "monkey on paper %lld", test_option("sheet_seed", 1));                                    // several may run side by side
    if (!open_document(place, "qge document 1\n[paper]\nsize = 600 420\n[box]\nat = 10 10\nsize = 100 50\n[text]\nat = 200 30\nsize = 30\ntext = PASSPORT\n[field]\nname = name\nat = 200 100\nsize = 24\nwidth = 200\n"
                       "[region]\nname = visa\nat = 300 200\nsize = 200 100\n[page]\n[line]\nat = 10 10\nto = 200 100\n")) return;
    Editor *e = r->e;
    write_file("documents/other.doc", EMPTY);
    CHECK(put_image("ada", 40, 50) && wait_for_image());
    robot_press(r, "assets", 1), robot_press(r, "assets/images", 1);
    Pcg32 random;
    pcg32_seed(&random, (uint64_t)test_option("sheet_seed", 1), 13);
    const uint32_t rounds = (uint32_t)test_option("sheet_monkey", test_rounds(3000));
    uint32_t changes = 0;
    const char *lately[4] = {"", "", "", ""};
    for (uint32_t n = 0; n < rounds; n++) {
        if (e->ask) e->ask = ASK_NOTHING;                  // no new files, and no end
        if (e->screen != SCREEN_PAPER && any(&random, 4) == 0) robot_key(r, UK_ESCAPE, 0), robot_key(r, UK_F1 + 1, 0), robot_frame(r);
        if (e->screen == SCREEN_PAPER && !(ed_tab(e) && ed_as_sheet(ed_tab(e)))) ed_visit(e, "documents/pass.doc"), robot_frame(r);
        const bool was = is_sheet() && !v->ahead;
        char path[PATH_IN];
        ed_copy(path, sizeof path, ed_tab(e) ? ed_tab(e)->path : "");
        if (was) memcpy(text, text_now(), ed_tab(e)->doc.length + 1);
        const uint32_t count = was ? steps() : 0, now = was ? ed_tab(e)->doc.step_now : 0;
        memmove(lately, lately + 1, 3 * sizeof *lately);
        lately[3] = monkey_does(&random);
        robot_frame(r);
        const char *wrong = NULL;
        if (e->list.refused) wrong = "the list of letters and boxes is full";
        if (e->paper.visible && e->desk.refused) wrong = "the paper is too full to be drawn";
        if (is_sheet() && !v->ahead) {                     // what one sees is what the text says
            SceneError error;
            if (!as_its_text()) wrong = "the paper is not what its text says";
            memset(&fresh, 0, sizeof fresh);
            if (!doc_read(&fresh, v->docs->docs[0].name, text_now(), ed_tab(e)->doc.length, &error)) wrong = "the text has a mistake";
            else if (!same_items(&fresh, v->docs)) wrong = "the items are not those of the text";
            for (uint32_t i = 0; i < look()->chosen_count; i++)
                if (look()->chosen[i] >= v->count || v->page_of[look()->chosen[i]] != look()->page) wrong = "somebody is chosen who is not there";
                else if (look()->chosen_count > 1 && v->kinds[look()->chosen[i]] == DOC_PAGE) wrong = "the heading of a page is chosen among other things";
        }
        if (!wrong && was && is_sheet() && !v->ahead && strcmp(path, ed_tab(e)->path) == 0) {
            const bool other = strcmp(text_now(), text) != 0;
            if (other && steps() == count && ed_tab(e)->doc.step_now == now) wrong = "the text has changed, and there is no step for it";
            if (steps() == count + 1 && ed_tab(e)->doc.step_now == now + 1) {
                changes++;
                memcpy(new_text, text_now(), ed_tab(e)->doc.length + 1);
                ed_undo(e, false);
                if (strcmp(text_now(), text) != 0) wrong = "undone, it is not what it was";
                ed_undo(e, true);
                if (strcmp(text_now(), new_text) != 0 || !as_its_text()) wrong = "done again, it is not what it was";
            }
        }
        if (!wrong) continue;
        printf("round %u: %s. The last steps: %s, %s, %s, %s\n", n, wrong, lately[0], lately[1], lately[2], lately[3]);
        CHECK(!"the monkey found something");
        break;
    }
    printf("  %u changes undone and done again\n", changes);
    r->lost = NULL;
    end();
}
