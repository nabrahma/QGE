// A robot uses the editor as a person would: mouse, keys, and what is written on the buttons. The names E01 to E11 are the
// lines of docs/features.json. The folders have spaces and an umlaut, because people's folders do.
#include "base/test.h"
#include "editor/robot_home.h"
#include <math.h>

static const char GAME[] =
    "local game = { docs = {} }\n\nfunction game.new_state()\n  return { ticks = 0, x = 0, deep = { word = \"lamp\" } }\nend\n\nfunction game.on_start(state)\nend\n\n"
    "function game.on_tick(state, input)\n  state.ticks = state.ticks + 1\n  state.x = state.x + input.x\nend\n\nfunction game.on_stamp(state, stamp)\nend\n\n"
    "function game.on_draw(state)\nend\n\nreturn game\n";
enum { TICK_LINE = 11 };

static bool make_project(const char *name) {               // with a small game in it
    CHECK(ed_new_project(r->e, projects, name, 1));
    write_file("main.lua", GAME);
    robot_wait(r, 1.2f);                                   // the editor finds the change by itself
    CHECK(strcmp(ed_tab(r->e)->doc.text, GAME) == 0);
    return r->e->has_project;
}
static void caret_behind(const char *words) {
    TextDoc *d = &ed_tab(r->e)->doc;
    const char *at = strstr(d->text, words);
    CHECK(at != NULL);
    if (at) doc_choose(d, (uint32_t)(at - d->text + (ptrdiff_t)strlen(words)), (uint32_t)(at - d->text + (ptrdiff_t)strlen(words)));
}
static void set_code(const char *text) {                   // typed over everything that was there
    robot_key(r, 'a', UI_CTRL);
    robot_key(r, UK_BACKSPACE, 0);
    TextDoc *d = &ed_tab(r->e)->doc;
    CHECK(doc_edit(d, 0, d->length, text, (uint32_t)strlen(text)));
    robot_frame(r);
}

// Every file of the project, so that a test can show that nothing else was touched.
typedef struct { char path[PATH_IN]; uint64_t hash; } FileHash;
static uint32_t hash_files(FileHash out[64]) {
    uint32_t n = 0;
    ed_all_files(r->e);
    for (uint32_t i = 0; i < r->e->all_count && n < 64; i++) {
        if (r->e->all[i].folder) continue;
        ed_copy(out[n].path, PATH_IN, r->e->all[i].path);
        const char *text = file_text(out[n].path);
        out[n++].hash = hash_bytes(HASH_START, text, strlen(text));
    }
    return n;
}
static void check_untouched(const FileHash *before, uint32_t count, const char *changed) {           // but `changed`
    for (uint32_t i = 0; i < count; i++) {
        const char *text = file_text(before[i].path);
        bool same = file_there(before[i].path) && hash_bytes(HASH_START, text, strlen(text)) == before[i].hash;
        if (!same && (!changed || strcmp(changed, before[i].path) != 0)) printf("%s was changed\n", before[i].path);
        CHECK(same || (changed && strcmp(changed, before[i].path) == 0));
    }
}

// ---- E01 ----
TEST(editor_e01_makes_a_project) {
    if (!begin("e01")) return;
    Editor *e = r->e;
    CHECK(!e->has_project);
    robot_press(r, "New project", 1);
    CHECK_EQ(e->ask, ASK_NEW);
    CHECK_EQ(e->ask_kind, 0);
    static const struct { uint16_t key; uint32_t card; } CARDS[] = {{UK_DOWN, 2}, {UK_DOWN, 3}, {UK_UP, 2}, {UK_UP, 0}, {UK_UP, 1}, {UK_DOWN, 0}};      // as they stand there
    for (size_t i = 0; i < sizeof CARDS / sizeof *CARDS; i++) {
        robot_key(r, CARDS[i].key, 0);
        CHECK_EQ(e->ask_kind, CARDS[i].card);
    }
    robot_key(r, 'a', UI_CTRL);
    robot_type(r, "Gr\xC3\xBC\303\237e an der Grenze");
    robot_press(r, "Create", 1);
    CHECK(e->has_project && e->ask == ASK_NOTHING);
    CHECK(strcmp(e->name, "Gr\xC3\xBC\303\237e an der Grenze") == 0);
    CHECK(strstr(file_text("project.qge"), "name = Gr\xC3\xBC\303\237e an der Grenze\n") != NULL);
    char source[ED_PATH], text[64 * 1024];                 // the same bytes as the template
    static const char *const FILES[] = {"main.lua", "docs.lua", "shift_data.lua", "documents/slip.doc"};
    for (int i = 0; i < 4; i++) {
        ed_join(source, sizeof source, plat_exe_folder(), "kit/templates/desk/", FILES[i]);
        int64_t n = plat_read_file(source, text, sizeof text - 1);
        CHECK(n > 0);
        text[n > 0 ? n : 0] = 0;
        CHECK(strcmp(text, file_text(FILES[i])) == 0);
    }
    CHECK(ed_tab(e) && strcmp(ed_tab(e)->path, "main.lua") == 0);
    CHECK_EQ(e->problem_count, 0);
    robot_key(r, UK_F1 + 4, 0);                            // and it plays
    robot_wait(r, 0.5f);
    CHECK(e->play.started && e->play.tick > 20);

    ed_ask_new_project(e);                                 // names that cannot be are refused, and nothing is made
    static const char *const BAD[] = {"", ".x", "a/b", "a:b", "Con", "lpt1.old", "Gr\xC3\xBC\303\237e an der Grenze"};
    for (size_t i = 0; i < sizeof BAD / sizeof *BAD; i++) {
        robot_frame(r);
        robot_key(r, 'a', UI_CTRL);
        robot_key(r, UK_BACKSPACE, 0);
        robot_type(r, BAD[i]);
        robot_key(r, UK_ENTER, 0);
        CHECK(e->ask == ASK_NEW && e->ask_error[0]);
    }
    robot_press(r, "Cancel", 1);                           // clicking away from a field is no Enter
    CHECK_EQ(e->ask, ASK_NOTHING);

    CHECK(ed_new_project(e, projects, "second", 1));
    editor_close(e);                                       // the next start shows both, the newest first
    if (!open_editor()) return;
    e = r->e;
    CHECK(!e->has_project);
    CHECK_EQ(e->recent_count, 2);
    CHECK(e->recent_there[0] && strstr(e->recent[0], "second") != NULL);
    robot_key(r, UK_DOWN, 0);
    robot_key(r, UK_DOWN, 0);
    robot_key(r, UK_ENTER, 0);
    CHECK(e->has_project && strncmp(e->name, "Gr", 2) == 0);
    CHECK(!editor_project(e, home));                       // no main.lua: refused, and the project that is open stays
    CHECK(e->has_project && strncmp(e->name, "Gr", 2) == 0);

    ed_ask_new_project(e);                                 // a template with settings of its own: they stand below the name
    robot_frame(r);
    robot_key(r, UK_UP, 0), robot_key(r, UK_UP, 0);
    CHECK_EQ(e->ask_kind, 4);
    robot_key(r, 'a', UI_CTRL);
    robot_type(r, "Pixels");
    robot_press(r, "Create", 1);
    CHECK(e->ask == ASK_NOTHING && strcmp(file_text("project.qge"), "# A QGE project. Open this folder with QGE.\nname = Pixels\nimages = square\n") == 0);
    end();
}

// ---- the finished game as one file. What `qge export` does is tested by ./check export; here is who asks for it ----
TEST(editor_exports) {
    if (!begin("export") || !make_project("ember")) return;
    Editor *e = r->e;
    Export *x = &e->export;
    write_file("project.qge", "\xEF\xBB\xBF# mine\r\nname = ember\r\nimages = square\r\nmaker =   Me \r\n");
    char images[ED_PATH];
    ed_full_path(e, "assets/images", images);
    CHECK(plat_make_folder(images));
    write_file("assets/images/flame.png", "no picture, but nobody looks at that here");
    robot_click_at(r, 40, 22, 1);                          // the name of the project: its menu
    robot_press(r, "Export...", 1);
    CHECK(e->ask == ASK_EXPORT && x->step == EXPORT_ASKS && strcmp(x->about.title, "ember") == 0 && strcmp(x->about.maker, "Me") == 0 && strcmp(x->about.version, "1.0") == 0);
    robot_key(r, UK_ESCAPE, 0);
    CHECK_EQ(e->ask, ASK_NOTHING);
    CHECK(strstr(file_text("project.qge"), "title") == NULL);

    ed_do(e, DO_EXPORT);
    robot_frames(r, 2);
    robot_type(r, " Ember / Hall ");                       // the title is chosen, so this takes its place
    robot_press(r, "icon", 1);
    robot_press(r, "assets/images/flame.png", 1);
    robot_press(r, "Export", 1);
    CHECK(e->ask_error[0] && x->step == EXPORT_ASKS);      // no program: most tests have none
    ed_copy(e->program, sizeof e->program, "/there/is/no such program");
    robot_press(r, "Export", 1);
    CHECK(strcmp(file_text("project.qge"), "\xEF\xBB\xBF# mine\r\nname = ember\r\nimages = square\r\nmaker =   Me \r\ntitle = Ember / Hall\r\nicon = assets/images/flame.png\r\n") == 0);
    CHECK(strstr(x->file, "/export/Ember Hall") != NULL);
    robot_wait(r, 0.2f);
    CHECK(x->step == EXPORT_FAILED && x->why_count == 1 && strstr(x->why[0], "cannot be started") && e->ask == ASK_EXPORT);
    robot_press(r, "Once more", 1);
    CHECK(x->step == EXPORT_ASKS && x->icon == 1 && strcmp(x->about.title, "Ember / Hall") == 0);
    robot_key(r, UK_ESCAPE, 0);

    x->unseen = true;                                      // what the program says, without the program
    ed_copy(x->output, sizeof x->output, "the game has no mistakes: OK 1 file\nexporting Ember\nERROR main.lua:3: one\nERROR two\nERROR three\nERROR four\nFAIL nothing was exported\n");
    ed_export_heard(e, 1);
    CHECK(x->step == EXPORT_FAILED && x->why_count == 4 && strcmp(x->why[2], "three") == 0 && e->status_kind == SAY_BAD);
    ed_do(e, DO_EXPORT);                                   // it was closed meanwhile: how it went comes first
    robot_frames(r, 2);
    CHECK(x->step == EXPORT_FAILED);
    robot_press(r, "Close", 1);
    CHECK_EQ(e->ask, ASK_NOTHING);
    ed_do(e, DO_EXPORT);
    robot_frames(r, 2);
    CHECK(x->step == EXPORT_ASKS);
    robot_key(r, UK_ESCAPE, 0);
    ed_copy(x->output, sizeof x->output, "OK\n");
    ed_copy(x->file, sizeof x->file, "/there/is/no such game");
    ed_export_heard(e, 0);
    x->unseen = true;
    ed_do(e, DO_EXPORT);
    robot_frames(r, 2);
    CHECK(x->step == EXPORT_DONE && e->status_kind == SAY_GOOD);
    robot_press(r, "Play it", 1);
    CHECK(e->ask == ASK_EXPORT && e->ask_error[0]);        // the file is not there: it says so and stays
    robot_press(r, "Close", 1);
    CHECK_EQ(e->ask, ASK_NOTHING);

    CHECK(ed_new_project(e, projects, "other", 1));        // another project begins with its own words
    ed_do(e, DO_EXPORT);
    robot_frames(r, 2);
    CHECK(strcmp(x->about.title, "other") == 0 && strstr(x->to, "other/export") && x->icon == 0);
    e->program[0] = 0;
    end();
}

// ---- E02 ----
TEST(editor_e02_files) {
    if (!begin("e02") || !make_project("files")) return;
    Editor *e = r->e;
    FileHash before[64];
    uint32_t count = hash_files(before);
    robot_key(r, 'n', UI_CTRL);
    robot_type(r, "enemies");
    robot_key(r, UK_ENTER, 0);
    CHECK(file_there("enemies.lua"));
    CHECK(strcmp(ed_tab(e)->path, "enemies.lua") == 0);
    robot_key(r, 'n', UI_CTRL);                            // twice the same name: no
    robot_type(r, "enemies\n");
    CHECK(e->ask == ASK_CREATE && e->ask_error[0]);
    robot_key(r, 'a', UI_CTRL);
    robot_type(r, "aux\n");                                // on some versions of Windows that is no file, and the text would be gone
    CHECK(e->ask == ASK_CREATE && strstr(e->ask_error, "Windows keeps names"));
    robot_key(r, UK_ESCAPE, 0);
    CHECK_EQ(e->ask, ASK_NOTHING);

    robot_press(r, "New folder", 1);
    robot_type(r, "scenes\n");
    robot_wait(r, 0.1f);
    CHECK(e->entry_count && e->entries[0].folder && strcmp(e->entries[0].path, "scenes") == 0);

    robot_type(r, "-- mine\n");                            // unsaved text moves with its file
    robot_press(r, "enemies.lua", 2);
    robot_press(r, "Rename...", 1);
    robot_key(r, 'a', UI_CTRL);
    robot_type(r, "imps.lua");
    robot_press(r, "Rename", 1);
    CHECK(file_there("imps.lua") && !file_there("enemies.lua"));
    CHECK(strcmp(ed_tab(e)->path, "imps.lua") == 0 && strstr(ed_tab(e)->doc.text, "-- mine") != NULL);
    robot_press(r, "imps.lua", 2);
    robot_press(r, "Rename...", 1);
    robot_key(r, 'a', UI_CTRL);
    robot_type(r, "main.lua\n");                           // never over another file
    CHECK(e->ask == ASK_RENAME && e->ask_error[0] && file_there("imps.lua"));
    robot_press(r, "Cancel", 1);

    robot_press(r, "imps.lua", 2);
    robot_press(r, "Delete...", 1);
    robot_press(r, "Cancel", 1);
    CHECK(file_there("imps.lua"));
    robot_press(r, "imps.lua", 2);
    robot_press(r, "Delete...", 1);
    robot_press(r, "Delete", 1);
    CHECK(!file_there("imps.lua"));
    CHECK(strcmp(ed_tab(e)->path, "main.lua") == 0);
    check_untouched(before, count, NULL);
    end();
}

// ---- E03 ----
TEST(editor_e03_writes_with_help) {
    if (!begin("e03") || !make_project("words")) return;
    Editor *e = r->e;
    uint32_t engine = 0;
    for (uint32_t i = 0; i < e->word_count; i++) engine += strncmp(e->words[i].name, "qge.", 4) == 0;
    CHECK(engine >= 9);
    for (uint32_t i = 0; script_api_name(i); i++) {        // every function of the engine has help
        char name[64];
        const CodeWord *found = NULL;
        snprintf(name, sizeof name, "qge.%s", script_api_name(i));
        for (uint32_t k = 0; k < e->word_count; k++)
            if (strcmp(e->words[k].name, name) == 0) found = &e->words[k];
        CHECK(found && found->detail[0] == '(' && found->help[0]);
    }
    TextDoc *d = &ed_tab(e)->doc;
    set_code("");
    robot_type(r, "qge.pl\t\"ring\")\n");                  // complete, and type past the bracket that is there already
    robot_key(r, UK_TAB, 0);
    CHECK(strncmp(d->text, "qge.play(\"ring\")\n", 17) == 0);
    set_code("");
    robot_type(r, "function game.on_ti\t\nstate.n = 1");   // the arguments of a callback are written too, and its end
    if (strcmp(d->text, "function game.on_tick(state, input)\n  state.n = 1\nend") != 0) printf("got: %s\n", d->text);
    CHECK(strcmp(d->text, "function game.on_tick(state, input)\n  state.n = 1\nend") == 0);
    set_code("");
    robot_type(r, "input.p\t");
    CHECK(strcmp(d->text, "input.pressed") == 0);
    set_code("");
    robot_type(r, "string.form\t");
    CHECK(strcmp(d->text, "string.format()") == 0);
    robot_wait(r, 0.2f);
    CHECK(e->help_word >= 0 && strcmp(e->words[e->help_word].name, "string.format") == 0);          // help follows the caret

    set_code("one two one\nOne");                          // find and replace
    robot_key(r, UK_HOME, UI_CTRL);
    robot_key(r, 'f', UI_CTRL);
    robot_type(r, "one");
    CHECK_EQ(e->found.count, 3);
    robot_key(r, UK_ENTER, 0);
    CHECK_EQ(d->anchor, 8);
    robot_key(r, UK_ENTER, UI_SHIFT);
    CHECK_EQ(d->anchor, 0);
    robot_key(r, 'h', UI_CTRL);
    robot_press(r, "replace", 1);
    robot_type(r, "three");
    robot_press(r, "All", 1);
    CHECK(strcmp(d->text, "three two three\nthree") == 0);
    robot_key(r, UK_ESCAPE, 0);
    robot_press(r, "Close (Esc)", 1);
    robot_key(r, 'z', UI_CTRL);                            // one step, however many places
    CHECK(strcmp(d->text, "one two one\nOne") == 0);
    robot_key(r, 'g', UI_CTRL);
    robot_type(r, "2\n");
    CHECK_EQ(doc_line_of(d, d->caret), 1);
    float size = e->code_size;
    robot_key(r, '=', UI_CTRL);
    CHECK(e->code_size > size);
    robot_key(r, '0', UI_CTRL);
    CHECK(e->code_size == size);

    ed_open_file(e, "project.qge", 0);                     // Ctrl+Tab goes round
    robot_key(r, UK_TAB, UI_CTRL);
    CHECK_EQ(e->tab, 0);
    robot_key(r, UK_TAB, UI_CTRL);
    robot_key(r, 'w', UI_CTRL);
    CHECK_EQ(e->tab_count, 1);
    end();
}

// ---- E04 ----
TEST(editor_e04_marks_mistakes_while_typing) {
    if (!begin("e04") || !make_project("marks")) return;
    Editor *e = r->e;
    caret_behind("function game.on_start(state)");
    robot_type(r, "\nif x = 1 then\n");
    robot_wait(r, 0.6f);
    CHECK(e->problem_count == 1 && e->problems[0].line == 8 && strcmp(e->problems[0].path, "main.lua") == 0);
    CHECK(strcmp(file_text("main.lua"), GAME) == 0);       // and nothing was written
    for (int i = 0; i < 30 && strcmp(ed_tab(e)->doc.text, GAME) != 0; i++) robot_key(r, 'z', UI_CTRL);
    robot_wait(r, 0.6f);
    CHECK_EQ(e->problem_count, 0);
    CHECK(!ed_tab_changed(ed_tab(e)));
    write_file("other.lua", "return {\n");                 // also in files that are not open
    robot_wait(r, 1.2f);
    CHECK(e->problem_count == 1 && strcmp(e->problems[0].path, "other.lua") == 0);
    robot_press(r, "Problems (1)", 1);
    e->tab = 0;
    Rect dock;
    CHECK(ui_find("Problems (1)", &dock));
    robot_click_at(r, dock.x + 60, dock.y + dock.h + 14, 1);
    CHECK(ed_tab(e) && strcmp(ed_tab(e)->path, "other.lua") == 0);
    end();
}

// ---- E05 ----
TEST(editor_e05_repairs_a_running_game) {
    if (!begin("e05") || !make_project("repair")) return;
    Editor *e = r->e;
    Play *p = &e->play;
    robot_key(r, UK_F1 + 4, 0);
    robot_wait(r, 1);
    CHECK(p->started && !p->broken && p->tick > 50 && e->screen == SCREEN_GAME);
    char broken[sizeof GAME + 64];
    snprintf(broken, sizeof broken, "%s", GAME);
    char *line = strstr(broken, "  state.x = ");
    memcpy(line, "  state.x = nothing.x + 1; --", 29);     // the name does not exist: found when the file loads
    write_file("main.lua", broken);
    robot_wait(r, 1.2f);
    uint32_t at = p->tick;
    CHECK(!p->broken && e->problem_count == 1 && e->problems[0].line == TICK_LINE + 1);              // the old code goes on
    robot_wait(r, 0.2f);
    CHECK(p->tick > at);
    memcpy(line, "  state.x = state.y.z + 1; --", 29);     // this one only fails when it runs
    write_file("main.lua", broken);
    robot_wait(r, 1.2f);
    CHECK(p->broken && p->error[0]);
    CHECK(e->screen == SCREEN_CODE && doc_line_of(&ed_tab(e)->doc, ed_tab(e)->doc.caret) + 1 == TICK_LINE + 1);
    CHECK(e->problem_count == 1 && e->problems[0].from == FROM_GAME && e->problems[0].line == TICK_LINE + 1);
    at = p->tick;
    robot_wait(r, 0.3f);
    CHECK_EQ(p->tick, at);
    set_code(GAME);
    robot_key(r, 's', UI_CTRL);
    CHECK(!p->broken && e->problem_count == 0);
    robot_wait(r, 0.3f);
    CHECK(p->tick > at);                                   // on from where it stopped
    CHECK(strcmp(file_text("main.lua"), GAME) == 0);

    robot_key(r, UK_F1 + 7, 0);                            // with a mistake from the start: Play leads to it, saving starts the game
    CHECK(!p->on);
    set_code("return {\n");
    robot_key(r, UK_F1 + 4, 0);
    CHECK(p->on && !p->started && e->screen == SCREEN_CODE && e->problem_count >= 1);
    robot_wait(r, 0.2f);
    set_code(GAME);
    robot_key(r, 's', UI_CTRL);
    robot_wait(r, 0.3f);
    CHECK(p->started && p->tick > 5);
    end();
}

TEST(editor_e05_documents_are_part_of_the_game) {
    if (!begin("e05doc") || !make_project("papers")) return;
    Editor *e = r->e;
    Play *p = &e->play;
    static const char FIRST[] = "qge document 1\n[paper]\nsize = ";
    char text[128], full[ED_PATH];
    ed_full_path(e, "documents", full);
    CHECK(plat_make_folder(full));
    snprintf(text, sizeof text, "%s300 200\n", FIRST);
    write_file("documents/visa.doc", text);
    robot_key(r, UK_F1 + 4, 0);
    robot_wait(r, 1);
    CHECK(p->started && !p->broken && session_docs(p->session)->doc_count == 1 && session_docs(p->session)->docs[0].w == 300);
    snprintf(text, sizeof text, "%s500 200\n", FIRST);
    write_file("documents/visa.doc", text);
    robot_wait(r, 1.2f);
    CHECK(!p->broken && session_docs(p->session)->docs[0].w == 500 && e->problem_count == 0);
    snprintf(text, sizeof text, "%s500\n", FIRST);
    write_file("documents/visa.doc", text);                    // a mistake: told once with its line, and the game goes on with the old one
    robot_wait(r, 1.2f);
    CHECK(!p->broken && session_docs(p->session)->docs[0].w == 500);
    CHECK(e->problem_count == 1 && e->problems[0].line == 3 && strcmp(e->problems[0].path, "documents/visa.doc") == 0);
    end();
}

// ---- E06 ----
TEST(editor_e06_two_programs_one_file) {
    if (!begin("e06") || !make_project("both")) return;
    Editor *e = r->e;
    write_file("main.lua", "-- theirs 1\nreturn {}\n");
    robot_wait(r, 1.2f);
    CHECK(strcmp(ed_tab(e)->doc.text, "-- theirs 1\nreturn {}\n") == 0 && !ed_tab_changed(ed_tab(e)));
    robot_key(r, UK_HOME, UI_CTRL);
    robot_type(r, "-- mine\n");
    write_file("main.lua", "-- theirs 2\nreturn {}\n");
    robot_key(r, 's', UI_CTRL);                            // at once, before the editor has looked: it still does not write over it
    CHECK(ed_tab(e)->trouble == TROUBLE_CHANGED && strcmp(file_text("main.lua"), "-- theirs 2\nreturn {}\n") == 0);
    robot_press(r, "Load the other", 1);
    CHECK(strcmp(ed_tab(e)->doc.text, "-- theirs 2\nreturn {}\n") == 0 && !ed_tab(e)->trouble);
    robot_key(r, 'z', UI_CTRL);                            // even that can be undone
    CHECK(strcmp(ed_tab(e)->doc.text, "-- mine\n-- theirs 1\nreturn {}\n") == 0);
    write_file("main.lua", "-- theirs 3\n");
    robot_wait(r, 1.2f);
    CHECK(ed_tab(e)->trouble == TROUBLE_CHANGED);
    robot_press(r, "Keep mine", 1);
    CHECK(strcmp(file_text("main.lua"), "-- mine\n-- theirs 1\nreturn {}\n") == 0 && !ed_unsaved(e));

    char full[ED_PATH];                                    // and when it disappears
    ed_full_path(e, "main.lua", full);
    plat_delete(full);
    robot_wait(r, 0.9f);
    CHECK(!ed_unsaved(e));                                 // not at once: a program that saves may take it away for a moment
    robot_wait(r, 1.5f);
    CHECK(ed_unsaved(e));
    robot_press(r, "Save it again", 1);
    CHECK(strcmp(file_text("main.lua"), "-- mine\n-- theirs 1\nreturn {}\n") == 0 && !ed_unsaved(e));
    end();
}

// ---- E07 ----
TEST(editor_e07_loses_nothing) {
    if (!begin("e07") || !make_project("safe")) return;
    Editor *e = r->e;
    robot_key(r, UK_HOME, UI_CTRL);
    robot_type(r, "-- 1\n");
    r->in.in.quit = true;
    robot_frames(r, 2);
    CHECK(r->open && e->ask == ASK_UNSAVED);
    robot_press(r, "Cancel", 1);
    CHECK(r->open && e->ask == ASK_NOTHING && strncmp(ed_tab(e)->doc.text, "-- 1\n", 5) == 0);
    robot_key(r, 'w', UI_CTRL);                            // closing a tab asks as well
    CHECK_EQ(e->ask, ASK_UNSAVED);
    robot_key(r, UK_ESCAPE, 0);
    CHECK_EQ(e->tab_count, 1);
    CHECK(strcmp(file_text("main.lua"), GAME) == 0);
    r->in.in.quit = true;
    robot_frames(r, 2);
    robot_press(r, "Save", 1);
    CHECK(!r->open && strncmp(file_text("main.lua"), "-- 1\n", 5) == 0);

    e->quit = false;                                       // go on as if it had been cancelled, type, and let the program die
    robot_type(r, "-- 2\n");
    robot_wait(r, 3);
    e->has_project = false;                                // nothing is tidied up
    char folder[ED_PATH];
    ed_copy(folder, sizeof folder, e->folder);
    editor_close(e);
    if (!open_editor()) return;
    e = r->e;
    CHECK(editor_project(e, folder));
    robot_wait(r, 0.2f);
    CHECK(ed_draft_of(e, "main.lua") && strstr(ed_tab(e)->doc.text, "-- 2") == NULL);
    robot_press(r, "Bring it back", 1);
    CHECK(strstr(ed_tab(e)->doc.text, "-- 2\n") != NULL && ed_unsaved(e));
    CHECK(strstr(file_text("main.lua"), "-- 2") == NULL);
    r->in.in.quit = true;
    robot_frames(r, 2);
    robot_press(r, "Do not save", 1);
    CHECK(!r->open && strstr(file_text("main.lua"), "-- 2") == NULL);
    editor_close(e);
    if (!open_editor()) return;                            // what was thrown away does not come back
    CHECK(editor_project(r->e, folder) && !r->e->draft_count);
    end();
}

// While a question is open the keys are for it. They went into the text behind it, so nobody saw what Enter and D did there.
TEST(editor_keys_of_a_question_are_for_the_question) {
    if (!begin("question") || !make_project("keys")) return;
    Editor *e = r->e;
    char before[4096];
    for (int way = 0; way < 4; way++) {
        robot_key(r, UK_HOME, UI_CTRL);
        robot_type(r, "-- typed\n");
        ed_copy(before, sizeof before, ed_tab(e)->doc.text);
        if (way == 1) robot_key(r, 'f', UI_CTRL);          // the keyboard is in the line for finding
        if (way == 3) robot_key(r, UK_F12, 0);
        else r->in.in.quit = true;
        robot_frames(r, 2);
        CHECK_EQ(e->ask, way == 3 ? ASK_KEYS : ASK_UNSAVED);
        robot_type(r, "x\n");
        CHECK(strcmp(ed_tab(e)->doc.text, before) == 0);
        if (way == 3) {                                    // Enter closes it, and then one writes again
            CHECK_EQ(e->ask, ASK_NOTHING);
            robot_type(r, "y");
            CHECK(strstr(ed_tab(e)->doc.text, "-- typed\ny") != NULL);
            break;
        }
        CHECK(!r->open && e->ask == ASK_NOTHING && strcmp(file_text("main.lua"), before) == 0);                  // Enter is Save
        e->quit = false, r->open = true;
        robot_frames(r, 2);
        if (way != 1) continue;
        robot_type(r, "-- more\n");
        r->in.in.quit = true;
        robot_frames(r, 2);
        robot_key(r, 'd', 0);                              // and D is Do not save
        CHECK(!r->open && strcmp(file_text("main.lua"), before) == 0);
        e->quit = false, r->open = true;
        robot_frames(r, 2);
    }
    end();
}

// ---- E08 ----
TEST(editor_e08_play_pause_step_stop) {
    if (!begin("e08") || !make_project("time")) return;
    Editor *e = r->e;
    Play *p = &e->play;
    static const int WANTED[SPEED_COUNT] = {30, 60, 120, 240, 480};
    robot_press(r, "Play", 1);
    robot_frames(r, 2);
    for (uint32_t i = 0; i < SPEED_COUNT; i++) {
        while (p->speed != i) robot_key(r, p->speed < i ? UK_F1 + 9 : UK_F1 + 8, 0);
        uint32_t from = p->tick;
        robot_frames(r, 120);
        int ran = (int)(p->tick - from);
        if (abs(ran - WANTED[i]) > 2) printf("speed %u: %d ticks, wanted %d\n", i, ran, WANTED[i]);
        CHECK(abs(ran - WANTED[i]) <= 2);
    }
    robot_press(r, "2x", 1);                               // slow time of the game itself, at twice the speed: both count
    write_file("main.lua", "local game = { kinds = { imp = {} } }\nfunction game.new_state() return { t = 0 } end\nfunction game.on_start(state) end\nfunction game.on_draw(state) end\n"
                           "function game.on_tick(state) state.t = state.t + 1 if state.t == 20 then qge.slow(0.25, 40) end end\nreturn game\n");
    robot_wait(r, 1.2f);
    robot_key(r, UK_F1 + 4, UI_CTRL);
    while (p->tick >= 20) robot_frame(r);
    while (p->tick < 20) robot_frame(r);
    double due = 0;                                        // seconds of the person from tick 20 on, to tick 60 and 20 more
    for (int left = 40; left > 0; left--) due += 1.0 / 60 / 2 / (left > 10 ? 0.25 : 1 - 0.75 * left / 11);
    int slow = 0;
    for (; p->tick < 60 && slow < 999; slow++) robot_frame(r);
    if (fabs(slow / 60.0 - due) > 2.0 / 60) printf("40 slow ticks took %.3f s, wanted %.3f\n", slow / 60.0, due);
    CHECK(fabs(slow / 60.0 - due) <= 2.0 / 60);
    write_file("main.lua", GAME);
    robot_wait(r, 1.2f);
    robot_press(r, "1x", 1);
    CHECK_EQ(p->speed, SPEED_NORMAL);
    robot_key(r, UK_F1 + 5, 0);
    uint32_t at = p->tick;
    robot_frames(r, 60);
    CHECK(p->paused && p->tick == at);
    robot_press(r, "One tick (F7)", 1);
    CHECK_EQ(p->tick, at + 1);
    robot_key(r, UK_F1 + 6, 0);
    CHECK_EQ(p->tick, at + 2);
    robot_key(r, UK_LEFT, 0);                              // back into the past, and a second at once
    CHECK_EQ(p->tick, at + 1);
    robot_key(r, UK_LEFT, UI_SHIFT);
    CHECK_EQ(p->tick, at + 1 - 60);
    CHECK_EQ(p->end, at + 2);
    robot_key(r, UK_F1 + 5, 0);
    robot_frames(r, 60);
    CHECK(!p->paused && p->tick > at - 60 && p->end == p->tick);

    // The game gets the mouse in its own units, and only when it is over the picture.
    robot_move(r, p->shown.x + p->shown.w * 0.5f, p->shown.y + p->shown.h * 0.5f);
    robot_frames(r, 3);
    CHECK(abs(session_desk(p->session)->lens_x - 960 * 16) < 32 && abs(session_desk(p->session)->lens_y - 540 * 16) < 32);
    robot_move(r, 5, 300);
    robot_frames(r, 3);
    CHECK(abs(session_desk(p->session)->lens_x - 960 * 16) < 32);
    robot_press(r, "Stop (F8)", 1);
    CHECK(!p->on && e->row_count == 0);
    end();
}

// ---- E09 ----
static void mouse_dance(int i) {                           // some input that is never the same
    const Rect s = r->e->play.shown;
    r->in.mouse_x = (s.x + s.w * (0.5f + 0.4f * eng_sinf((float)i * 0.013f))) * r->e->scale;
    r->in.mouse_y = (s.y + s.h * (0.5f + 0.4f * eng_cosf((float)i * 0.021f))) * r->e->scale;
}

TEST(editor_e09_goes_back_in_time) {
    if (!begin("e09")) return;
    CHECK(ed_new_project(r->e, projects, "past", 0));      // the real desk game
    Editor *e = r->e;
    Play *p = &e->play;
    enum { SECONDS = 135, CHECKS = SECONDS + 1 };
    static uint64_t hashes[CHECKS];
    robot_key(r, UK_F1 + 4, 0);
    robot_frames(r, 2);
    uint64_t seed = p->seed;
    memset(hashes, 0, sizeof hashes);
    while (p->tick < SECONDS * 60) {
        mouse_dance((int)p->tick);
        if (p->tick % 400 == 50) robot_button(r, 1, true, 1);
        if (p->tick % 400 >= 110 && r->in.in.frame.buttons) robot_button(r, 1, false, 1);
        r->in.in.frame.keys = p->tick % 900 < 100 ? KEY_LENS : p->tick % 900 < 120 ? KEY_REFUSE : 0;
        robot_frame(r);
        if (p->tick % 60 == 0) hashes[p->tick / 60] = world();
    }
    if (r->in.in.frame.buttons) robot_button(r, 1, false, 1);
    const uint32_t end_tick = p->tick;
    CHECK(end_tick - ed_first_tick(p) >= 120 * 60);
    robot_key(r, UK_F1 + 5, 0);
    static const int SECOND[] = {134, 60, 61, 3, 0, 120, 14, 133};
    for (size_t i = 0; i < sizeof SECOND / sizeof *SECOND; i++) {
        if (!hashes[SECOND[i]] && SECOND[i]) continue;     // that tick was in the middle of a frame
        ed_go_to_tick(e, (uint32_t)SECOND[i] * 60);
        CHECK_EQ(p->tick, SECOND[i] * 60);
        if (SECOND[i]) CHECK(world() == hashes[SECOND[i]]);
        CHECK_EQ(p->end, end_tick);
        robot_frames(r, 2);
    }
    Rect track;                                            // the same with the mouse on the line
    CHECK(ui_find("timeline", &track));
    const float left = track.x, y = track.y + 14, width = track.w;
    robot_move(r, left, y);
    robot_button(r, 1, true, 1);
    CHECK_EQ(p->tick, 0);
    robot_move(r, left + width * 0.5f, y);
    robot_button(r, 1, false, 1);
    CHECK(p->tick > end_tick / 3 && p->tick < end_tick * 2 / 3);

    // Play on from there: what was after it is gone, and the whole way is the same as in a game that never went back.
    ed_go_to_tick(e, 61 * 60);
    robot_key(r, UK_F1 + 4, 0);
    for (int i = 0; i < 300; i++) {
        mouse_dance(i * 3);
        robot_frame(r);
    }
    robot_key(r, UK_F1 + 5, 0);
    CHECK(p->tick > 61 * 60 + 250 && p->end == p->tick);
    uint64_t here = world();
    void *memory = plat_allocate(session_bytes());
    Session *other = session_create(memory, session_bytes(), seed, NULL);
    ScriptFile files[SCRIPT_MAX_FILES];
    uint64_t hash;
    const char *why;
    uint32_t n = ed_scripts(e, files, &hash, &why);
    CHECK(n && session_load_scripts(other, files, n) && session_start(other, seed));
    SimRules rules = session_rules(other);
    for (uint32_t i = 0; i < p->tick; i++) CHECK(rules.step(other, &p->inputs[i % PLAY_TICKS]));
    CHECK(sim_hash(&rules) == here);
    session_destroy(other);
    plat_free(memory);
    end();
}

TEST(editor_e09_goes_back_with_new_code) {
    if (!begin("e09b") || !make_project("new code")) return;
    Editor *e = r->e;
    Play *p = &e->play;
    robot_key(r, UK_F1 + 4, 0);
    robot_wait(r, 10);
    robot_key(r, UK_F1 + 5, 0);
    const uint32_t end_tick = p->tick;
    ed_go_to_tick(e, 200);
    robot_key(r, UK_F1 + 2, 0);
    caret_behind("state.ticks = state.ticks + 1");
    robot_type(r, "00");                                   // now 100 per tick
    robot_key(r, 's', UI_CTRL);
    CHECK_EQ(p->tick, 200);
    ed_go_to_tick(e, 230);                                 // forward again: the inputs of then, the code of now
    robot_key(r, UK_F1 + 3, 0);
    robot_wait(r, 0.3f);
    const char *ticks = "";
    for (uint32_t i = 0; i < e->row_count; i++)
        if (strcmp(e->rows[i].name, "ticks") == 0) ticks = e->rows[i].value;
    CHECK(strcmp(ticks, "3200") == 0);
    CHECK_EQ(p->end, end_tick);
    robot_key(r, UK_F1 + 4, 0);
    robot_wait(r, 1);
    CHECK(p->tick > 280 && p->tick < 300 && !p->broken);

    // A mistake that only shows later: going forward stops at its tick, and nothing jumps while time is being dragged.
    robot_key(r, UK_F1 + 5, 0);
    robot_key(r, UK_F1 + 2, 0);
    caret_behind("state.ticks = state.ticks + 100");
    robot_type(r, "\nif state.ticks > 9000 then error(\"too far\") end");
    ed_go_to_tick(e, 210);
    robot_key(r, 's', UI_CTRL);
    robot_key(r, UK_F1 + 3, 0);
    ed_go_to_tick(e, p->end);
    robot_wait(r, 0.5f);
    if (!p->broken || p->tick != 288) printf("tick %u of %u, goal %u, %s\n%s\n", p->tick, p->end, p->goal, p->error, file_text("main.lua"));
    CHECK(p->broken && p->tick == 288 && e->screen == SCREEN_GAME);
    robot_key(r, UK_LEFT, 0);                              // and one can go back from it
    CHECK(!p->broken && p->tick == 287);
    end();
}

TEST(editor_e09_keeps_two_minutes_of_the_largest_state) {
    if (!begin("e09c") || !make_project("large")) return;
    Editor *e = r->e;
    Play *p = &e->play;
    set_code("local game = { docs = {} }\nfunction game.new_state()\n  local s = { n = 0, text = {} }\n  for i = 1, 250 do s.text[i] = string.rep(\"x\", 1000) end\n  return s\nend\n"
             "function game.on_start(state) end\nfunction game.on_stamp(state, stamp) end\nfunction game.on_draw(state) end\n"
             "function game.on_tick(state, input)\n  state.n = state.n + 1\nend\nreturn game\n");
    robot_key(r, UK_F1 + 4, 0);
    robot_frame(r);
    CHECK(p->started);
    p->speed = SPEED_COUNT - 1;
    robot_frames(r, 150 * 60 / 4);
    CHECK(p->end - ed_first_tick(p) >= 120 * 60);
    ed_go_to_tick(e, ed_first_tick(p));
    CHECK(p->tick == ed_first_tick(p) && !p->broken);
    end();
}

// ---- E10 ----
static const char *state_value(const char *name) {
    for (uint32_t i = 0; i < r->e->row_count; i++)
        if (strcmp(r->e->rows[i].name, name) == 0) return r->e->rows[i].value;
    return "";
}
static uint32_t rows_shown(void) {
    uint32_t n = 0;
    for (uint32_t i = 0; i < r->e->row_count; i++) n += r->e->rows[i].shown;
    return n;
}

TEST(editor_e10_shows_the_state) {
    if (!begin("e10") || !make_project("state")) return;
    Editor *e = r->e;
    robot_key(r, UK_F1 + 4, 0);
    robot_wait(r, 1);
    int first = atoi(state_value("ticks"));
    CHECK(first > 30);
    CHECK(strcmp(state_value("word"), "\"lamp\"") == 0);
    robot_wait(r, 1);
    CHECK(atoi(state_value("ticks")) > first + 30);
    CHECK_EQ(rows_shown(), 4);                             // deep is open, and word inside it
    robot_press(r, "filter", 1);
    robot_type(r, "LAMP");
    robot_wait(r, 0.2f);
    CHECK_EQ(rows_shown(), 2);                             // the value, and what it is in
    robot_key(r, UK_BACKSPACE, UI_CTRL);
    robot_type(r, "tick");
    CHECK_EQ(rows_shown(), 1);
    CHECK(e->play.tick > 100);                             // typing did not reach the game or stop it
    end();
}

// ---- E11 ----
TEST(editor_e11_opens_any_file) {
    if (!begin("e11") || !make_project("palette")) return;
    Editor *e = r->e;
    char folder[ED_PATH];
    ed_full_path(e, "notes/deep", folder);
    CHECK(plat_make_folder(folder));
    write_file("notes/deep/harbour master.txt", "hello\n");
    write_file("hat.lua", "return {}\n");
    robot_key(r, 'p', UI_CTRL);
    robot_type(r, "hbma");
    robot_key(r, UK_ENTER, 0);
    CHECK(ed_tab(e) && strcmp(ed_tab(e)->path, "notes/deep/harbour master.txt") == 0);
    robot_type(r, "x");                                    // the keyboard is in the text at once
    CHECK(strncmp(ed_tab(e)->doc.text, "xhello", 6) == 0);
    robot_key(r, 'p', UI_CTRL);
    robot_type(r, "zzzz\n");
    CHECK(e->palette);
    robot_key(r, UK_ESCAPE, 0);
    CHECK(!e->palette);
    robot_key(r, 'p', UI_CTRL | UI_SHIFT);                 // and any command
    robot_type(r, "show game\n");
    CHECK_EQ(e->screen, SCREEN_GAME);
    end();
}

// ---- files come back as they were ----
TEST(editor_saves_only_what_was_typed) {
    if (!begin("bytes") || !make_project("bytes")) return;
    Editor *e = r->e;
    static const char *const BEFORE[] = {"a\r\nb\r\nc\r\n", "\357\273\277a\r\nb\nc", "a\nb\r\nc\n", "a\r\n\r\n\r\nb", "\r\n", "x\ry\n", ""};
    static const char *const AFTER[] = {"a\r\nb\r\nc\r\nZ", "\357\273\277a\r\nb\ncZ", "a\nb\r\nc\nZ", "a\r\n\r\n\r\nbZ", "\r\nZ", "x\ry\nZ", "Z"};
    for (size_t i = 0; i < sizeof BEFORE / sizeof *BEFORE; i++) {
        char name[32];
        snprintf(name, sizeof name, "f%u.txt", (unsigned)i);
        write_file(name, BEFORE[i]);
        CHECK(ed_open_file(e, name, 0) >= 0);
        robot_frame(r);
        robot_key(r, UK_END, UI_CTRL);
        robot_type(r, "Z");
        robot_key(r, 's', UI_CTRL);
        CHECK(strcmp(file_text(name), AFTER[i]) == 0);
        robot_key(r, 'z', UI_CTRL);
        robot_key(r, 's', UI_CTRL);
        CHECK(strcmp(file_text(name), BEFORE[i]) == 0);
    }
    write_file("mix.txt", "one\r\ntwo\r\nthree\nfour\r\n");
    CHECK(ed_open_file(e, "mix.txt", 2) >= 0);
    robot_frame(r);
    robot_key(r, UK_END, 0);
    robot_type(r, "\nnew");                                // a new line gets the kind that most lines have
    robot_key(r, 's', UI_CTRL);
    CHECK(strcmp(file_text("mix.txt"), "one\r\ntwo\r\nnew\r\nthree\nfour\r\n") == 0);
    end();
}

TEST(editor_line_breaks_against_a_simple_rule) {           // random files, random edits: lines above and below the edit keep their bytes
    Pcg32 random;
    pcg32_seed(&random, 7, 1);
    for (int round = 0; round < 20000; round++) {
        char old[256], text[256], out[1024], check[1024];
        size_t n = 0, lines = pcg32_below(&random, 7);
        for (size_t i = 0; i < lines; i++) {
            for (uint32_t k = pcg32_below(&random, 4); k-- > 0;) old[n++] = (char)('a' + pcg32_below(&random, 2));
            if (i + 1 == lines && pcg32_below(&random, 2)) break;
            if (pcg32_below(&random, 2)) old[n++] = '\r';
            if (round % 4 == 0 && old[n - (n > 0)] == '\r' && pcg32_below(&random, 2)) old[n++] = '\r';                    // what a careless program leaves behind
            old[n++] = '\n';
        }
        memcpy(text, old, n);
        size_t m = ed_plain(text, n);
        CHECK(ed_as_file(old, n, text, m, ed_line_ends(old, n), out) == n && memcmp(old, out, n) == 0);                    // nothing changed: every byte is the same
        size_t at = pcg32_below(&random, (uint32_t)m + 1), gone = pcg32_below(&random, (uint32_t)(m - at) + 1);
        char put[8];
        size_t add = pcg32_below(&random, 6);
        for (size_t i = 0; i < add; i++) put[i] = "ab\n"[pcg32_below(&random, 3)];
        memmove(text + at + add, text + at + gone, m - at - gone);
        memcpy(text + at, put, add);
        m += add - gone;
        size_t used = ed_as_file(old, n, text, m, ed_line_ends(old, n), out);
        CHECK(used <= n + 2 * m && used < sizeof check);
        memcpy(check, out, used);
        CHECK(ed_plain(check, used) == m && memcmp(check, text, m) == 0);                           // and always the same text
    }
}

TEST(editor_line_breaks_between_two_changes) {            // of a file that has both kinds: review of 007, C2
    static const struct { const char *old, *text, *wanted; } CASES[] = {
        {"a=1\r\nb=2\n\nc=3\r\n\r\nd=4\ne=5\r\n", "a=9\nb=2\n\nc=3\n\nd=4\ne=9\n", "a=9\r\nb=2\n\nc=3\r\n\r\nd=4\ne=9\n"},
        {"a=1\nb=2\r\n\nc=3\nd=4\r\n", "b=2\n\nc=3\nnew=1\nd=5\n", "b=2\r\n\nc=3\nnew=1\nd=5\n"},
        {"one\r\ntwo\nthree\r\n", "one\nand\ntwo\nthree\nfour\n", "one\r\nand\r\ntwo\nthree\r\nfour\r\n"},
        // A new value is also that of a thing further down: the lines of that one stay with it. From the review of these repairs.
        {"[thing]\nid = 1\nat = 3 0 0\n\n[thing]\r\nid = 2\r\nat = 4 0 0\r\n\r\n[thing]\nid = 3\nat = 9 0 0\n", "[thing]\nid = 1\nat = 4 0 0\n\n[thing]\nid = 2\nat = 4 0 0\n\n[thing]\nid = 3\nat = 10 0 0\n",
         "[thing]\nid = 1\nat = 4 0 0\n\n[thing]\r\nid = 2\r\nat = 4 0 0\r\n\r\n[thing]\nid = 3\nat = 10 0 0\n"},
    };
    for (size_t i = 0; i < sizeof CASES / sizeof *CASES; i++) {
        char out[256];
        const size_t n = strlen(CASES[i].old), used = ed_as_file(CASES[i].old, n, CASES[i].text, strlen(CASES[i].text), ed_line_ends(CASES[i].old, n), out);
        CHECK(used == strlen(CASES[i].wanted) && memcmp(out, CASES[i].wanted, used) == 0);
        if (used != strlen(CASES[i].wanted) || memcmp(out, CASES[i].wanted, used) != 0) for (size_t k = 0; k < used; k++) printf(out[k] == '\r' ? "<cr>" : "%c", out[k]);
    }
}

// ---- any file, any script, any click ----
TEST(editor_survives_files) {
    if (!begin("files") || !make_project("odd files")) return;
    Editor *e = r->e;
    char full[ED_PATH];
    static char big[300 * 1024];
    memset(big, 'x', sizeof big);
    ed_full_path(e, "big.txt", full);
    CHECK(plat_write_file(full, big, sizeof big));
    CHECK_EQ(ed_open_file(e, "big.txt", 0), -1);
    ed_full_path(e, "zero.txt", full);
    CHECK(plat_write_file(full, "a\0b", 3));
    CHECK_EQ(ed_open_file(e, "zero.txt", 0), -1);
    for (size_t i = 0; i < 100 * 1024; i++) big[i] = (char)(128 + i * 7 % 128);   // no character is whole
    ed_full_path(e, "wild.lua", full);
    CHECK(plat_write_file(full, big, 100 * 1024));
    CHECK(ed_open_file(e, "wild.lua", 0) >= 0);
    robot_wait(r, 1);
    robot_type(r, "x\n");
    memset(big, '\n', 100 * 1024);
    ed_full_path(e, "lines.txt", full);
    CHECK(plat_write_file(full, big, 100 * 1024));
    ed_open_file(e, "lines.txt", 0);                       // too many lines, or not: it says so
    robot_wait(r, 0.2f);
    CHECK_EQ(ed_open_file(e, "nowhere.lua", 0), -1);
    char name[32];
    for (int i = 0; i < 24; i++) {                         // more files than tabs
        snprintf(name, sizeof name, "many%d.txt", i);
        write_file(name, "x\n");
        CHECK(ed_open_file(e, name, 0) >= 0);
    }
    CHECK_EQ(e->tab_count, MAX_TABS);
    remove_tree(e->folder);                                // somebody deletes the whole project
    robot_wait(r, 3);
    CHECK(r->open && e->has_project);
    robot_key(r, UK_F1 + 4, 0);
    robot_wait(r, 0.2f);
    CHECK(!e->play.started);
    end();
}

TEST(editor_survives_scripts) {
    if (!begin("scripts") || !make_project("odd scripts")) return;
    Editor *e = r->e;
    static const char *const BODIES[] = {
        "while true do end", "local t = {} while true do t[#t + 1] = string.rep(\"x\", 100000) end", "error()", "error({})", "state.me = state",
        "for i = 1, 5000 do state[i] = i end", "for i = 1, 3000 do qge.log(\"a\\tb\\n\" .. i) end", "state.f = function() end", "qge.nothing()",
        "local function f() return f() + 1 end f()", "state.s = string.rep(\"\\255\", 300)",
    };
    for (size_t i = 0; i < sizeof BODIES / sizeof *BODIES; i++) {
        char text[2048];
        snprintf(text, sizeof text, "local game = { docs = {} }\nfunction game.new_state() return {} end\nfunction game.on_start(state) end\nfunction game.on_stamp(state, stamp) end\n"
                                    "function game.on_draw(state) end\nfunction game.on_tick(state, input)\n  %s\nend\nreturn game\n", BODIES[i]);
        write_file("main.lua", text);
        ed_restart(e);
        for (int k = 0; k < 4; k++) robot_frame(r);
        CHECK(e->play.on);
        robot_key(r, UK_F1 + 3, 0);
        robot_frames(r, 3);
        ed_go_to_tick(e, 0);
        robot_frames(r, 2);
    }
    CHECK(r->open);
    end();
}

static void move_anywhere(Pcg32 *random) {
    float x = (float)pcg32_below(random, 1280);
    float y = (float)pcg32_below(random, 720);
    robot_move(r, x, y);
}

TEST(editor_monkey) {                                      // --editor_monkey=100000 for a long one
    if (!begin("monkey") || !make_project("monkey")) return;
    Editor *e = r->e;
    FileHash before[64];
    for (int i = 0; i < 20; i++) {                         // it opens some of them, and changes a few
        char name[32];
        snprintf(name, sizeof name, "file %d.%s", i, i % 2 ? "txt" : "lua");
        write_file(name, i % 3 ? "return {\r\n  1,\n}" : "\xEF\xBB\xBFreturn 1\r\n");
    }
    uint32_t count = hash_files(before);
    bool typed[64] = {0};                                  // somebody typed into this one
    Pcg32 random;
    pcg32_seed(&random, (uint64_t)test_option("editor_seed", 1), 1);
    static const uint16_t KEYS[] = {UK_LEFT, UK_RIGHT, UK_UP, UK_DOWN, UK_HOME, UK_END, UK_PAGE_UP, UK_PAGE_DOWN, UK_ENTER, UK_TAB, UK_BACKSPACE, UK_DELETE, UK_ESCAPE,
                                    'z', 'y', 'd', 'c', 'v', 'x', 'f', 'h', 'g', 'p', '/', '=', '-', '0', 'a', 's', 'j', ' '};
    static const char *const WORDS[] = {"end", "if ", "then", "(", ")", "\"", "qge.", "state", ".", " ", "0", "\xC3\xBC", "{", "}", ">", ":"};
    for (long long i = test_option("editor_monkey", test_rounds(6000)); i > 0; i--) {
        uint32_t what = pcg32_below(&random, 20);
        if (what < 6) robot_type(r, WORDS[pcg32_below(&random, sizeof WORDS / sizeof *WORDS)]);
        else if (what < 10) {
            // One number at a time: C does not say which argument of a call is worked out first.
            uint16_t key = KEYS[pcg32_below(&random, sizeof KEYS / sizeof *KEYS)];
            uint8_t mods = (uint8_t)pcg32_below(&random, 4);
            robot_key(r, key, mods);
        }
        else if (what < 12) robot_key(r, (uint16_t)(UK_F1 + pcg32_below(&random, 12)), 0);
        else if (what < 17) {
            move_anywhere(&random);
            uint8_t button = (uint8_t)(1 + pcg32_below(&random, 3));
            uint8_t clicks = (uint8_t)(1 + pcg32_below(&random, 3));
            robot_button(r, button, true, clicks);
            if (pcg32_below(&random, 3) == 0) move_anywhere(&random);
            for (uint8_t b = 1; b <= 3; b++) robot_button(r, b, false, 1);
        } else if (what == 17) {
            PlatEvent *w = robot_event(r, EVENT_WHEEL);
            w->y = (float)pcg32_below(&random, 5) - 2, w->mods = (uint8_t)(pcg32_below(&random, 2) * MOD_CTRL);
            robot_frame(r);
        } else if (what == 18) {                           // another size of the window
            r->in.width = 200 + (int)pcg32_below(&random, 2400), r->in.height = 150 + (int)pcg32_below(&random, 1300);
            r->in.scale = 1 + (float)pcg32_below(&random, 5) * 0.25f;
            robot_frames(r, 2);
        } else robot_wait(r, 0.3f);
        // It may do what it likes in its project, but not outside: no new projects, no files with other names, no end.
        if (e->ask == ASK_NEW || e->ask == ASK_RENAME || e->ask == ASK_DELETE || e->ask == ASK_CREATE) e->ask = ASK_NOTHING;
        if (!e->has_project) CHECK(ed_open_project(e, e->recent[0]));
        e->quit = false;
        CHECK_EQ(e->list.refused, 0);
        for (int t = 0; t < e->tab_count; t++)
            for (uint32_t k = 0; k < count; k++)
                if (doc_changed(&e->tabs[t].doc) && strcmp(e->tabs[t].path, before[k].path) == 0) typed[k] = true;
    }
    e->ask = ASK_NOTHING;
    uint32_t left = 0;
    for (uint32_t k = 0; k < count; k++)
        if (!typed[k]) before[left++] = before[k];
    check_untouched(before, left, NULL);
    end();
}

// ---- nothing disappears ----
// Every text that is typed, or written by another program, has a number: T00012. A step of the editor may move it, but after the
// step it must still be somewhere: in a tab, in a file, in the history, in a draft or in the trash. Only the other program may
// destroy its own texts. --editor_steps=20000 --editor_seed=3 for a long run.
enum { MARKS = 20000, ROOM = 5 << 20 };
static uint32_t next_mark;
static char *file_room;
typedef struct { bool found[MARKS]; char where[MARKS][80]; } Marks;       // where: one of the places, to say what went wrong

static void marks_in(const char *text, size_t n, const char *where, Marks *m) {
    for (const char *at = text, *end = text + n; at + 6 <= end && (at = memchr(at, 'T', (size_t)(end - at - 5))) != NULL; at++) {
        uint32_t number = 0;
        int k = 1;
        while (k < 6 && at[k] >= '0' && at[k] <= '9') number = number * 10 + (uint32_t)(at[k++] - '0');
        if (k != 6 || number >= MARKS) continue;
        m->found[number] = true;
        size_t length = strlen(where);
        ed_copy(m->where[number], sizeof m->where[number], length < 80 ? where : where + length - 79);
    }
}
static void marks_below(const char *folder, Marks *m) {
    char list[16 * 1024], inside[ED_PATH];
    if (plat_list_folder(folder, list, sizeof list) < 0) return;
    for (char *at = list, *stop; (stop = strchr(at, '\n')) != NULL; at = stop + 1) {
        *stop = 0;
        bool is_folder = stop > at && stop[-1] == '/';
        if (is_folder) stop[-1] = 0;
        if (!ed_join(inside, sizeof inside, folder, "/", at)) continue;
        if (is_folder) {
            marks_below(inside, m);
            continue;
        }
        // Earlier versions never change, so each is read once. That is most of the time of this test.
        static struct { uint64_t path; int64_t bytes; uint32_t count, marks[40]; } known[1 << 14];
        const int64_t size = plat_file_size(inside);
        const uint64_t path = hash_bytes(HASH_START, inside, strlen(inside));
        const bool fixed = strstr(inside, "/history/") != NULL;
        const uint32_t place = (uint32_t)(path >> 7) % (1 << 14);
        if (fixed && known[place].path == path && known[place].bytes == size) {
            for (uint32_t i = 0; i < known[place].count; i++) {
                m->found[known[place].marks[i]] = true;
                ed_copy(m->where[known[place].marks[i]], sizeof m->where[0], "an earlier version");
            }
            continue;
        }
        static Marks own;
        memset(own.found, 0, sizeof own.found);
        int64_t n = plat_read_file(inside, file_room, ROOM);
        if (n > 0) marks_in(file_room, (size_t)n, inside, fixed ? &own : m);
        if (!fixed) continue;
        known[place].count = 0;
        known[place].path = path;
        known[place].bytes = size;
        for (uint32_t i = 0; i < MARKS; i++) {
            if (!own.found[i]) continue;
            m->found[i] = true;
            ed_copy(m->where[i], sizeof m->where[i], own.where[i]);
            if (known[place].count < 40) known[place].marks[known[place].count++] = i;
            else known[place].path = 0;                                   // too many to remember
        }
    }
}
static void all_marks(Marks *m) {
    memset(m->found, 0, sizeof m->found);
    char all[ED_PATH];
    ed_copy(all, sizeof all, home);
    all[strlen(all) - 1] = 0;
    marks_below(all, m);
    for (int i = 0; r->e && i < r->e->tab_count; i++) {
        char where[PATH_IN + 32];
        snprintf(where, sizeof where, "the tab of %s, trouble %d", r->e->tabs[i].path, r->e->tabs[i].trouble);
        marks_in(r->e->tabs[i].doc.text, r->e->tabs[i].doc.length, where, m);
    }
    const PaperView *v = &r->e->paper;                     // what is being typed on a paper is not in the text of its tab yet
    if (r->e && ed_tab(r->e) && ed_paper(r->e) && v->ahead) marks_in(v->texts[0], v->bytes, "the paper on the screen", m);
}

static char project_folder[ED_PATH];
static const char *const POOL[] = {"main.lua", "a.lua", "b.txt", "deep/c.txt", "deep/d.lua", "new.lua", "hall.scene", "yard.scene", "deep/hall.scene", "documents/slip.doc", "documents/card.doc"};
enum { POOL_COUNT = sizeof POOL / sizeof *POOL };

static void outside_path(const char *path, char out[ED_PATH]) { ed_join(out, ED_PATH, project_folder, "/", path); }
static void outside_write(Pcg32 *random, const char *path) {
    char full[ED_PATH], *at = file_room;
    outside_path(path, full);
    char folder[ED_PATH];
    ed_copy(folder, sizeof folder, full);
    *strrchr(folder, '/') = 0;
    if (plat_is_folder(project_folder)) plat_make_folder(folder);
    static const size_t SIZES[] = {40, 40, 40, 40, 200000, 100000, 3 << 20};
    size_t want = SIZES[pcg32_below(random, 7)];
    const char *line = want == 100000 ? "\n" : pcg32_below(random, 2) ? "return {}\r\n" : "local x = 1\n";
    if (want == 200000) line = "-- a longer line of a longer file\n";
    if (ed_ends_with(path, ".scene") && want == 40 && pcg32_below(random, 4)) {          // a room; the others are scenes with a mistake
        at += sprintf(at, "qge scene 1\n\n[thing]\nid = 3\nname = T%05u\nmodel = box\n", next_mark++);
        plat_write_file(full, file_room, (size_t)(at - file_room));
        return;
    }
    if (ed_ends_with(path, ".doc") && want == 40 && pcg32_below(random, 4)) {
        at += sprintf(at, "qge document 1\n[paper]\nsize = 600 400\n[text]\nat = 100 100\nsize = 30\ntext = T%05u\n", next_mark++);
        plat_write_file(full, file_room, (size_t)(at - file_room));
        return;
    }
    at += sprintf(at, "-- T%05u\n", next_mark++);
    while ((size_t)(at - file_room) < want) at += sprintf(at, "%s", line);
    if (pcg32_below(random, 12) == 0) *at++ = 0;                          // and sometimes it is no text
    plat_write_file(full, file_room, (size_t)(at - file_room));
}

static bool start_again(void) {
    if (!open_editor()) return false;
    r->e->history_files = 1000000;                                        // the limits have a test of their own
    r->e->history_bytes = INT64_MAX / 4;
    char full[ED_PATH];
    outside_path("main.lua", full);
    if (plat_file_size(full) < 0) {
        plat_make_folder(project_folder);
        char text[32];
        snprintf(text, sizeof text, "return T%05u\n", next_mark++);
        if (!plat_write_file(full, text, strlen(text))) {                 // a folder stands there
            remove_tree(full);
            plat_write_file(full, text, strlen(text));
        }
    }
    return editor_project(r->e, project_folder);
}

static void answer_question(Pcg32 *random) {
    static const char *const ANSWERS[] = {"Save", "Do not save", "Cancel"};
    robot_frames(r, 2);
    if (r->e->ask == ASK_UNSAVED) robot_press(r, ANSWERS[pcg32_below(random, 3)], 1);
    robot_frame(r);
    if (r->e->ask == ASK_UNSAVED) robot_press(r, "Cancel", 1);            // saving failed, and it says so
    if (!r->open) {
        editor_close(r->e);
        CHECK(start_again());
    }
}

static const char *editor_step(Pcg32 *random) {
    Editor *e = r->e;
    const char *path = POOL[pcg32_below(random, POOL_COUNT)];
    char text[64];
    uint32_t what = pcg32_below(random, 30);
    if (e->ask) e->ask = ASK_NOTHING;
    if (what < 4) {
        if (ed_ends_with(path, ".scene") || ed_ends_with(path, ".doc")) ed_visit(e, path);
        else if (ed_open_file(e, path, 0) >= 0) ed_screen(e, SCREEN_CODE);
        robot_frame(r);
        return "open";
    }
    if (what < 12 && ed_tab(e) && ed_as_room(ed_tab(e)) && ed_scene_world(e)) {          // a thing with this name
        ed_screen(e, SCREEN_SCENE);
        robot_frames(r, 2);
        if (what == 11) { robot_key(r, 'd', UI_CTRL); return "copy a thing"; }
        if (!ed_add_thing(e, "model=box\n", "", NULL)) return "the room is full";
        robot_frame(r);
        robot_key(r, UK_F1 + 1, 0);
        robot_frames(r, 2);
        snprintf(text, sizeof text, "T%05u", next_mark++);
        robot_type(r, text);
        robot_key(r, UK_ENTER, 0);
        return "a new thing";
    }
    if (what < 12 && ed_tab(e) && ed_as_sheet(ed_tab(e)) && ed_paper(e)) {
        ed_screen(e, SCREEN_PAPER);
        robot_frames(r, 2);
        const uint32_t block = ed_paper(e) ? e->paper.count - 1 : 0;
        if (!block || e->paper.kinds[block] != DOC_TEXT) return "a paper without a text";
        if (!e->paper.typing) ed_paper_choose(e, block, false), robot_key(r, UK_ENTER, 0);
        robot_key(r, UK_END, UI_CTRL);
        snprintf(text, sizeof text, " T%05u", next_mark);
        if (e->paper.typing && e->paper.typed.length + 10 < TYPED_CAP) robot_type(r, text), next_mark++;
        if (pcg32_below(random, 2)) return "typing on a paper";                          // whatever comes next comes in the middle of it
        robot_key(r, UK_ENTER, UI_CTRL);
        return "a text on a paper";
    }
    if (what < 12) {
        ed_screen(e, SCREEN_CODE);
        robot_frame(r);
        snprintf(text, sizeof text, " T%05u ", next_mark);
        Tab *t = ed_tab(e);
        robot_key(r, pcg32_below(random, 2) ? UK_HOME : UK_END, UI_CTRL);                 // never into the middle of another number
        if (t && t->doc.length + 10 < TAB_CAP) robot_type(r, text), next_mark++;
        return "type";
    }
    if (what < 15) { robot_key(r, 's', UI_CTRL); return "save"; }
    if (what == 15) { robot_key(r, 's', UI_CTRL | UI_SHIFT); return "save all"; }
    if (what == 16) { ed_screen(e, SCREEN_CODE); robot_key(r, 'w', UI_CTRL); answer_question(random); return "close a file"; }
    if (what == 17) { r->in.in.quit = true; answer_question(random); return "quit"; }
    if (what == 18) {
        ed_ask_rename(e, path);
        ed_copy(e->ask_name, sizeof e->ask_name, ed_file_name(POOL[1 + pcg32_below(random, POOL_COUNT - 1)]));
        if (pcg32_below(random, 4) == 0) e->ask_name[0] = (char)(e->ask_name[0] - 32);
        robot_frames(r, 2);
        robot_press(r, "Rename", 1);
        e->ask = ASK_NOTHING;
        return "rename";
    }
    if (what == 19) {
        ed_ask_delete(e, pcg32_below(random, 4) ? path : "deep");
        robot_frames(r, 2);
        robot_press(r, "Delete", 1);
        e->ask = ASK_NOTHING;
        return "delete";
    }
    if (what < 25) {
        static const char *const BUTTONS[] = {"Keep mine", "Load the other", "Save it again", "Bring it back", "Forget it", "Look again"};
        Rect at;
        if (e->screen != SCREEN_SCENE) ed_screen(e, SCREEN_CODE);         // both ask the same questions
        robot_frame(r);
        for (uint32_t i = 0, from = pcg32_below(random, 6); i < 6; i++) {
            const char *button = BUTTONS[(from + i) % 6];
            if (!ui_find(button, &at)) continue;
            robot_press(r, button, 1);
            return button;
        }
        return "no question";
    }
    if (what == 25) {                                                     // it dies, some time after the last letter
        for (int i = 0; i < 240; i++) robot_frame(r), ed_wait_for_draft(e);               // the clock of the robot is faster than the disk
        e->has_project = false;
        editor_close(e);
        CHECK(start_again());
        return "crash";
    }
    if (what == 26) {
        ed_ask_history(e, path);
        for (uint32_t i = pcg32_below(random, 3); i > 0; i--) robot_key(r, UK_DOWN, 0);
        robot_frame(r);
        Rect at;
        if (ui_find("Bring it back", &at)) robot_press(r, "Bring it back", 1);
        e->ask = ASK_NOTHING;
        return "earlier version";
    }
    if (what == 27) { ed_project_moved(e, project_folder); robot_frame(r); return "say where it is"; }
    robot_wait(r, 1.1f);
    return "wait";
}

static const char *outside_step(Pcg32 *random) {
    const char *path = POOL[pcg32_below(random, POOL_COUNT)];
    char full[ED_PATH], other[ED_PATH];
    outside_path(path, full);
    switch (pcg32_below(random, 8)) {
    case 0: plat_delete(full); return "deleted outside";
    case 1:
        plat_delete(full);
        plat_make_folder(full);
        return "a folder in its place";
    case 2:
        ed_join(other, sizeof other, projects, strstr(project_folder, "two") ? "/one" : "/two", "");
        if (plat_is_folder(other) || !plat_rename(project_folder, other)) return "nothing";
        ed_copy(project_folder, sizeof project_folder, other);
        return "the project was moved";
    default:
        if (plat_is_folder(full)) plat_delete(full);
        outside_write(random, path);
        return "written outside";
    }
}

TEST(editor_nothing_disappears) {
    static Marks before, after;
    const long long steps = test_option("editor_steps", test_rounds(250)), seed = test_option("editor_seed", 1);
    file_room = malloc(ROOM + 1024);
    CHECK(file_room != NULL);
    if (!file_room) return;
    for (long long done = 0; done < steps;) {
        char name[32];
        Pcg32 random;
        pcg32_seed(&random, (uint64_t)(seed * 1000 + done), 5);
        snprintf(name, sizeof name, "robot%lld", seed);
        next_mark = 1;
        if (!begin(name)) return;
        editor_close(r->e);
        ed_join(project_folder, sizeof project_folder, projects, "/one", "");
        if (!start_again()) return;
        for (int i = 0; i < POOL_COUNT; i++) outside_write(&random, POOL[i]);
        const char *last[6] = {"", "", "", "", "", ""};
        bool same = false;                                                // nobody else has written since the last look
        for (int i = 0; i < 250 && done < steps; i++, done++) {
            memmove(last, last + 1, 5 * sizeof *last);
            if (pcg32_below(&random, 5) == 0) {
                last[5] = outside_step(&random);
                same = false;
                continue;
            }
            if (!same) all_marks(&before);
            else before = after;
            uint32_t typed = next_mark;
            last[5] = editor_step(&random);
            all_marks(&after);
            same = true;
            for (uint32_t m = 1; m < typed; m++) {
                if (!before.found[m] || after.found[m]) continue;
                printf("seed %lld, step %lld: T%05u disappeared from %s. The last steps: %s, %s, %s, %s, %s, %s\n", seed, done, m, before.where[m], last[0], last[1], last[2], last[3], last[4], last[5]);
                CHECK(!"a text disappeared");
                done = steps;                                             // one is enough
                break;
            }
        }
        r->lost = NULL;                                                   // a button that was not there is no fault here
        end();
    }
    free(file_room);
}

// ---- one tick, one world ----
static void play_live(uint32_t until, uint64_t *hashes) {  // with input that is never the same, one tick per frame
    Play *p = &r->e->play;
    while (p->tick < until && !p->broken) {
        mouse_dance((int)p->tick * 7);
        robot_frame(r);
        if (p->tick <= until) hashes[p->tick] = world();
    }
}
static void check_past(const uint64_t *hashes, uint32_t end, const char *when) {                       // every tick, from three sides
    Editor *e = r->e;
    Play *p = &e->play;
    uint32_t wrong = 0;
    Pcg32 random;
    pcg32_seed(&random, 3, 3);
    for (uint32_t round = 0; round < 3; round++)
        for (uint32_t i = 0; i <= end; i++) {
            uint32_t t = round == 0 ? i : round == 1 ? end - i : pcg32_below(&random, end + 1);
            ed_go_to_tick(e, t);
            while (p->goal != p->tick) robot_frame(r);
            if (p->tick != t || (hashes[t] && world() != hashes[t])) {
                if (!wrong++) printf("%s: tick %u of %u is another world, we are at %u\n", when, t, end, p->tick);
            }
        }
    CHECK_EQ(wrong, 0);
    ed_go_to_tick(e, end);
    while (p->goal != p->tick) robot_frame(r);
}

TEST(editor_e09_every_tick_has_one_world) {
    if (!begin("e09d") || !make_project("worlds")) return;
    Editor *e = r->e;
    Play *p = &e->play;
    static uint64_t hashes[2000];
    memset(hashes, 0, sizeof hashes);
    robot_key(r, UK_F1 + 4, 0);
    play_live(200, hashes);
    robot_key(r, UK_F1 + 5, 0);
    char text[4096];                                       // new code twice, with another speed and a new field in the state
    snprintf(text, sizeof text, "%s", GAME);
    memcpy(strstr(text, "ticks + 1"), "ticks + 5", 9);
    write_file("main.lua", text);
    robot_wait(r, 1.2f);
    CHECK(p->tick == 200 && p->epoch_count == 2);
    check_past(hashes, 199, "after new code");
    hashes[200] = world();
    robot_key(r, UK_F1 + 5, 0);
    play_live(335, hashes);
    robot_key(r, UK_F1 + 5, 0);
    snprintf(text, sizeof text, "local game = { docs = {} }\nfunction game.new_state() return { ticks = 0, x = 0, score = 7, deep = {} } end\nfunction game.on_start(state) end\n"
                                "function game.on_stamp(state, stamp) end\nfunction game.on_draw(state) end\n"
                                "function game.on_tick(state, input)\n  state.ticks = state.ticks - 1\n  state.score = state.score + 1\nend\nreturn game\n");
    write_file("main.lua", text);
    robot_wait(r, 1.2f);
    CHECK(p->tick == 335 && p->epoch_count == 3);
    hashes[335] = world();
    check_past(hashes, 335, "after new code twice");
    robot_key(r, UK_F1 + 5, 0);
    play_live(400, hashes);
    check_past(hashes, 400, "after playing on");

    ed_go_to_tick(e, 95);                                  // playing on from the oldest code: the newest one takes over, with its new field
    robot_key(r, UK_F1 + 5, 0);
    memset(hashes + 95, 0, sizeof hashes - 95 * sizeof *hashes);
    play_live(170, hashes);
    CHECK(!p->broken && p->end == p->tick && p->epoch_count == 2 && p->epochs[1].tick == 95);
    robot_wait(r, 0.2f);
    CHECK(atoi(state_value("score")) > 7);
    check_past(hashes, p->end, "a new past");
    robot_key(r, UK_F1 + 5, 0);                            // many reloads: the oldest time goes away, and what is left is right
    for (int i = 0; i < PLAY_EPOCHS + 6; i++) {
        snprintf(text + strlen(text), sizeof text - strlen(text), "-- %d\n", i);
        write_file("main.lua", text);
        ed_scripts_changed(e);
        robot_frames(r, 3);
    }
    CHECK(p->epoch_count == PLAY_EPOCHS && ed_first_tick(p) == p->epochs[0].tick);
    ed_go_to_tick(e, 0);
    CHECK(p->tick == ed_first_tick(p) && p->code == 0);
    end();
}

// ---- the cases of docs/work/001-review.md ----
// They use only what the version before the repair had too, and were seen to fail there.
static void write_much(const char *path, const char *line, size_t bytes) {
    char full[ED_PATH], *text = malloc(bytes + 64), *at = text;
    CHECK(text != NULL);
    if (!text) return;
    while ((size_t)(at - text) < bytes) at += snprintf(at, 64, "%s", line);
    ed_full_path(r->e, path, full);
    CHECK(plat_write_file(full, text, bytes));
    free(text);
}
static int64_t size_of(const char *path) {
    char full[ED_PATH];
    ed_full_path(r->e, path, full);
    return plat_file_size(full);
}
static bool crash(void) {                                  // a while after the last letter, and nothing is tidied up
    char folder[ED_PATH];
    robot_wait(r, 3);
    plat_sleep_ns(60000000);
    robot_wait(r, 0.2f);
    plat_sleep_ns(60000000);
    robot_frames(r, 2);
    ed_copy(folder, sizeof folder, r->e->folder);
    r->e->has_project = false;
    editor_close(r->e);
    if (!open_editor()) return false;
    bool ok = editor_project(r->e, folder);
    robot_frames(r, 2);
    return ok;
}
static bool offers_draft(void) {
    Rect at;
    robot_frames(r, 2);
    return ui_find("Bring it back", &at) || ui_find("Bring back what I wrote", &at);
}
static void open_in_code(const char *path) {
    CHECK(ed_open_file(r->e, path, 0) >= 0);
    ed_screen(r->e, SCREEN_CODE);
    robot_frames(r, 2);
}
static bool in_a_tab(const char *text) {
    for (int i = 0; i < r->e->tab_count; i++)
        if (strstr(r->e->tabs[i].doc.text, text)) return true;
    return false;
}
static void press_if_there(const char *label) {
    Rect at;
    if (ui_find(label, &at)) robot_press(r, label, 1);
}

TEST(editor_case_delete_keeps_what_is_not_saved) {
    if (!begin("case1") || !make_project("p")) return;
    write_file("a.lua", "return 1\n");
    open_in_code("a.lua");
    robot_type(r, "-- mine ");
    write_file("a.lua", "return 2 -- theirs\n");           // so it cannot be saved without asking
    ed_ask_delete(r->e, "a.lua");
    robot_frames(r, 2);
    robot_press(r, "Delete", 1);
    CHECK(in_a_tab("-- mine"));
    CHECK(strstr(file_text("a.lua"), "theirs") != NULL);
    r->e->ask = ASK_NOTHING;
    end();
}

TEST(editor_case_do_not_save_leaves_other_drafts) {
    if (!begin("case2") || !make_project("p")) return;
    write_file("a.lua", "return 1\n");
    open_in_code("a.lua");
    robot_type(r, "-- lost ");
    robot_key(r, UK_TAB, UI_CTRL);
    CHECK(crash());
    open_in_code("a.lua");
    CHECK(offers_draft());
    open_in_code("main.lua");
    robot_type(r, "-- no ");
    r->in.in.quit = true;
    robot_frames(r, 2);
    robot_press(r, "Do not save", 1);
    CHECK(!r->open);
    char folder[ED_PATH];
    ed_copy(folder, sizeof folder, r->e->folder);
    editor_close(r->e);
    if (!open_editor()) return;
    CHECK(editor_project(r->e, folder));
    open_in_code("a.lua");
    CHECK(offers_draft());                                 // nobody has decided about this one
    end();
}

TEST(editor_case_too_large_is_not_gone) {
    if (!begin("case3") || !make_project("p")) return;
    write_much("main.lua", "-- another program wrote this line\n", 3 << 20);
    robot_wait(r, 3);
    robot_key(r, 's', UI_CTRL);
    robot_type(r, "x");
    robot_key(r, 's', UI_CTRL);
    robot_wait(r, 1.2f);
    robot_key(r, 's', UI_CTRL);
    CHECK_EQ(size_of("main.lua"), 3 << 20);
    press_if_there("Save it again");
    CHECK_EQ(size_of("main.lua"), 3 << 20);
    end();
}

TEST(editor_case_many_lines_and_much_text) {
    if (!begin("case4") || !make_project("p")) return;
    static const struct { const char *line; size_t bytes; } THEIRS[] = {{"\n", 40000}, {"-- a line of a long file\n", 204800}};
    for (int i = 0; i < 2; i++) {
        write_file("main.lua", GAME);
        robot_wait(r, 1.2f);
        write_much("main.lua", THEIRS[i].line, THEIRS[i].bytes);
        robot_wait(r, 2.2f);
        robot_type(r, "x");
        robot_key(r, 's', UI_CTRL);
        CHECK(size_of("main.lua") >= (int64_t)THEIRS[i].bytes);
        for (int k = 0; k < 3; k++) robot_key(r, 'z', UI_CTRL);
        robot_key(r, 's', UI_CTRL);
        press_if_there("Load the other");
        CHECK(r->e->tab_count >= 1);
    }
    write_file("b.txt", "one\n");                          // "Load the other" with many lines: one's own text can come back
    open_in_code("b.txt");
    robot_type(r, "MINE ");
    write_much("b.txt", "\n", 40000);
    robot_wait(r, 1.2f);
    press_if_there("Load the other");
    robot_key(r, 'z', UI_CTRL);
    CHECK(in_a_tab("MINE"));
    end();
}

TEST(editor_case_closing_after_a_jump) {                   // the game waits for main.lua. Saving another file tries again, and the editor goes to the mistake
    if (!begin("case5") || !make_project("p")) return;
    Editor *e = r->e;
    write_file("a.lua", "return 1\n");
    write_file("main.lua", "return nothing.here\n");
    robot_wait(r, 1.2f);
    robot_key(r, UK_F1 + 4, 0);
    robot_wait(r, 0.2f);
    CHECK(e->play.on && !e->play.started);
    open_in_code("a.lua");
    robot_type(r, "-- mine ");
    robot_key(r, 'w', UI_CTRL);
    robot_frames(r, 2);
    CHECK_EQ(e->ask, ASK_UNSAVED);
    robot_press(r, "Save", 1);
    robot_frames(r, 2);
    CHECK(strstr(file_text("a.lua"), "-- mine") != NULL);
    CHECK(e->tab_count == 1 && strcmp(e->tabs[0].path, "main.lua") == 0);
    end();
}

TEST(editor_case_drafts_wait_for_an_answer) {
    if (!begin("case7") || !make_project("p")) return;
    write_file("a.lua", "return 1\n");
    open_in_code("a.lua");
    robot_type(r, "-- lost ");
    open_in_code("main.lua");
    CHECK(crash());                                        // its file comes up by itself, whether the list of open files knew it or not
    CHECK(in_a_tab("return 1"));
    open_in_code("a.lua");
    CHECK(offers_draft());
    robot_type(r, "-- later ");                            // typing and saving past the question
    robot_key(r, 's', UI_CTRL);
    CHECK(offers_draft());
    ed_ask_rename(r->e, "a.lua");
    robot_frames(r, 2);
    robot_key(r, 'a', UI_CTRL);
    robot_type(r, "b.lua\n");
    CHECK(file_there("b.lua"));
    CHECK(crash());                                        // and it goes with its file
    open_in_code("b.lua");
    CHECK(offers_draft());
    press_if_there("Bring it back");
    press_if_there("Bring back what I wrote");
    CHECK(in_a_tab("-- lost"));
    end();
}

// The same project in two windows. What the other one has not saved yet is no text of a run that ended: "Forget it" and "Bring it back"
// here took away what would have been left of it there.
// The card is gone: what was typed a moment ago is on the disk before anything else, and the next start offers it.
TEST(editor_case_a_lost_card_loses_no_work) {
    if (!begin("case lost") || !make_project("p")) return;
    char folder[ED_PATH], text[2048];
    write_file("a.lua", "return 1\n");
    write_file("b.lua", "return 2\n");
    open_in_code("b.lua");
    robot_type(r, "-- other ");
    open_in_code("a.lua");
    robot_type(r, "-- lost ");
    CHECK(!ed_tab(r->e)->draft[0]);                        // two seconds are not over yet
    CHECK(editor_card(r->e, gpu_lost(), r->in.now_ns));
    gpu_lose(true);
    robot_frame(r);
    CHECK(gpu_lost() && editor_card(r->e, gpu_lost(), r->in.now_ns) && editor_rest(r->e) == 0);
    CHECK(ed_tab(r->e)->draft[0] && ed_tab(r->e)->kept == ed_tab(r->e)->doc.version);
    robot_type(r, "-- blind ");
    robot_wait(r, 0.5f);
    CHECK(editor_card(r->e, true, r->in.now_ns));
    gpu_lose(false);                                       // the driver was in the middle of something
    robot_frame(r);
    CHECK(!gpu_lost() && editor_card(r->e, false, r->in.now_ns));
    gpu_lose(true);
    robot_frame(r);
    CHECK(editor_card(r->e, true, r->in.now_ns));
    robot_type(r, "-- more ");
    robot_wait(r, 1);
    CHECK(!editor_card(r->e, true, r->in.now_ns));
    editor_farewell(r->e, text, sizeof text);
    CHECK(strstr(text, "The graphics card stopped answering") && strstr(text, "what you had not saved was kept"));
    ed_copy(folder, sizeof folder, r->e->folder);
    editor_close(r->e);
    gpu_lose(false);
    if (!open_editor()) return;
    CHECK(editor_project(r->e, folder) && r->e->draft_count == 2);
    CHECK(strcmp(file_text("a.lua"), "return 1\n") == 0);  // nobody was asked
    open_in_code("a.lua");
    CHECK(offers_draft());
    press_if_there("Bring it back");
    press_if_there("Bring back what I wrote");
    CHECK(in_a_tab("-- lost -- blind -- more return 1"));
    open_in_code("b.lua");
    CHECK(offers_draft());
    end();
}

TEST(editor_case_a_draft_of_another_window) {
    if (!begin("window") || !make_project("p")) return;
    char folder[ED_PATH], path[ED_PATH], text[ED_PATH + 64], who[64];
    ed_copy(folder, sizeof folder, r->e->folder);
    editor_close(r->e);
    ed_text(path, sizeof path, "%sdrafts", home);
    CHECK(plat_make_folder(path));
    ed_text(path, sizeof path, "%sdrafts/0123456789abcdef.txt", home);
    ed_text(text, sizeof text, "%s\nmain.lua\n-- of the other window\n", folder);
    CHECK(plat_write_file(path, text, strlen(text)));
    ed_text(text, sizeof text, "%sdrafts/0123456789abcdef.lock", home);
    void *other = plat_lock(text, "the other window", 0, who, sizeof who);
    CHECK(other != NULL);
    if (!open_editor()) return;
    CHECK(editor_project(r->e, folder) && !r->e->draft_count);
    robot_type(r, "-- mine\n");
    robot_wait(r, 3), ed_wait_for_draft(r->e);
    const Tab *t = ed_tab(r->e);
    char mine[ED_PATH];
    ed_text(mine, sizeof mine, "%sdrafts/%s.lock", home, t->draft);
    CHECK(t->draft[0] && strcmp(t->draft, "0123456789abcdef") != 0 && !plat_lock(mine, "a third one", 0, who, sizeof who) && strncmp(who, "the editor of QGE, process ", 26) == 0);
    robot_key(r, 's', UI_CTRL);
    robot_frames(r, 2);
    CHECK(plat_file_size(mine) < 0 && plat_file_size(path) > 0);
    editor_close(r->e);

    plat_unlock(other);                                    // the other one dies
    if (!open_editor()) return;
    CHECK(editor_project(r->e, folder) && r->e->draft_count == 1);
    robot_frames(r, 2);
    robot_press(r, "Bring it back", 1);
    CHECK(strcmp(ed_tab(r->e)->doc.text, "-- of the other window\n") == 0 && !plat_lock(text, "a third one", 0, who, sizeof who) && who[0]);
    robot_key(r, 's', UI_CTRL);
    robot_frames(r, 2);
    CHECK(plat_file_size(path) < 0 && plat_file_size(text) < 0);
    end();
}

TEST(editor_case_names) {
    if (!begin("case8") || !make_project("p")) return;
    Editor *e = r->e;
    char name[128];
    memset(name, 'n', sizeof name);
    memcpy(name + 70, ".txt", 5);                          // renaming without changing anything changes nothing
    write_file(name, "x\n");
    ed_ask_rename(e, name);
    robot_frames(r, 2);
    robot_key(r, UK_ENTER, 0);
    CHECK(file_there(name));
    e->ask = ASK_NOTHING;

    char typed[80];                                        // a script with a name that no game can load
    memset(typed, 's', 70);
    typed[70] = 0;
    robot_key(r, 'n', UI_CTRL);
    robot_type(r, typed);
    robot_key(r, UK_ENTER, 0);
    CHECK(e->ask == ASK_CREATE && e->ask_error[0]);
    ed_all_files(e);
    for (uint32_t i = 0; i < e->all_count; i++) CHECK(strstr(e->all[i].path, "ssss") == NULL);
    robot_key(r, UK_ESCAPE, 0);

    memcpy(name + 70, ".lua", 5);
    write_file(name, "return 1\n");
    robot_wait(r, 1.2f);
    bool said = false;
    for (uint32_t i = 0; i < e->problem_count; i++) said |= strstr(e->problems[i].path, "nnnn") && strstr(e->problems[i].text, "63");
    CHECK(said);

    write_file("low.lua", "return 1\n");
    ed_ask_rename(e, "low.lua");
    robot_frames(r, 2);
    robot_key(r, 'a', UI_CTRL);
    robot_type(r, "Low.lua\n");
    CHECK_EQ(e->ask, ASK_NOTHING);
    ed_all_files(e);
    said = false;
    for (uint32_t i = 0; i < e->all_count; i++) said |= strcmp(e->all[i].path, "Low.lua") == 0;
    CHECK(said);

    char far[240];                                         // the reason stands behind the name, and has to fit on the screen with it
    memset(far, 'd', sizeof far - 1);
    far[sizeof far - 1] = 0;
    CHECK(ed_open_file(e, far, 0) < 0);
    const char *text = e->messages[(e->message_first + e->message_count - 1) % MAX_MESSAGES].text;
    CHECK(strlen(text) < 100 && strstr(text, "is not there any more"));
    end();
}

TEST(editor_case_saved_again_as_it_was) {
    if (!begin("case9") || !make_project("p")) return;
    char full[ED_PATH];
    write_file("w.txt", "one\r\ntwo\r\n");
    open_in_code("w.txt");
    ed_full_path(r->e, "w.txt", full);
    plat_delete(full);
    robot_wait(r, 2.2f);
    robot_press(r, "Save it again", 1);
    CHECK(strcmp(file_text("w.txt"), "one\r\ntwo\r\n") == 0);
    end();
}

TEST(editor_case_deleted_files_can_come_back) {            // without a recycle bin they go to .qge/trash
    if (!begin("case10") || !make_project("p")) return;
    char folder[ED_PATH], names[4096] = "";
    ed_full_path(r->e, "deep", folder);
    CHECK(plat_make_folder(folder));
    write_file("deep/a.txt", "x\n");
    ed_ask_delete(r->e, "deep");
    robot_frames(r, 2);
    robot_press(r, "Delete", 1);
    CHECK(!file_there("deep/a.txt"));
    ed_full_path(r->e, ".qge/trash", folder);
    CHECK(plat_list_folder(folder, names, sizeof names) > 0 && strstr(names, "deep/\n") != NULL);
    end();
}

static void a_limit_for_the_project(void) {                // it takes the oldest, but never the last version of a file
    Editor *e = r->e;
    char versions[SHOWN_VERSIONS + 1][VERSION_BYTES];
    write_file("b.txt", "small and old\n");
    open_in_code("b.txt");
    robot_type(r, "x");
    robot_key(r, 's', UI_CTRL);
    e->history_bytes = 100;
    for (int i = 0; i < 5; i++) {
        set_code("-- a line that is long enough to fill the history\n");
        robot_type(r, i % 2 ? "a" : "b");
        robot_key(r, 's', UI_CTRL);
    }
    uint32_t old = ed_versions(e, "main.lua", versions, SHOWN_VERSIONS), young = ed_versions(e, "b.txt", versions, SHOWN_VERSIONS);
    CHECK(old >= 1 && old < 10 && young >= 1 && young <= 2 && e->history_used <= 100);
}

TEST(editor_keeps_earlier_versions) {
    if (!begin("history") || !make_project("p")) return;
    Editor *e = r->e;
    char versions[SHOWN_VERSIONS + 1][VERSION_BYTES], text[64];
    for (int i = 0; i < 30; i++) {
        snprintf(text, sizeof text, "return %d\n", i);
        set_code(text);
        robot_key(r, 's', UI_CTRL);
    }
    CHECK_EQ(ed_versions(e, "main.lua", versions, SHOWN_VERSIONS), 20);
    for (int i = 0; i < 20; i++) {                         // the newest first; the one on the disk is not among them
        snprintf(text, sizeof text, "return %d\n", 28 - i);
        CHECK(ed_read_version(e, "main.lua", versions[i]) > 0 && strcmp(e->buffer, text) == 0);
    }
    robot_press(r, "main.lua", 2);                         // the menu in Files, the third version, and back again
    robot_press(r, "Earlier versions...", 1);
    robot_key(r, UK_DOWN, 0);
    robot_key(r, UK_DOWN, 0);
    CHECK(strcmp(e->preview.text, "return 26\n") == 0);
    robot_press(r, "Bring it back", 1);
    CHECK(e->ask == ASK_NOTHING && strcmp(ed_tab(e)->doc.text, "return 26\n") == 0 && ed_unsaved(e));
    CHECK(strcmp(file_text("main.lua"), "return 29\n") == 0);
    robot_key(r, 'z', UI_CTRL);
    CHECK(strcmp(ed_tab(e)->doc.text, "return 29\n") == 0);

    a_limit_for_the_project();
    end();
}

TEST(editor_keeps_earlier_versions_of_long_paths) {        // too long for Windows: those of main.lua go to the settings, those of b.txt just not
    if (!begin("history long")) return;
    char name[128];
    const int more = 240 - 64 - (int)strlen(projects) - (int)strlen("//.qge/history/main.lua");
    memset(name, 'p', sizeof name);
    name[more < 1 ? 1 : more < 120 ? more : 120] = 0;
    if (!make_project(name)) return;
    char text[64];
    for (int i = 0; i < 12; i++) {
        snprintf(text, sizeof text, "return %d\n", i);
        set_code(text);
        robot_key(r, 's', UI_CTRL);
    }
    a_limit_for_the_project();
    end();
}

TEST(editor_finds_a_project_that_was_moved) {
    if (!begin("moved") || !make_project("p")) return;
    Editor *e = r->e;
    char from[ED_PATH], to[ED_PATH];
    ed_join(from, sizeof from, projects, "/p", "");
    ed_join(to, sizeof to, projects, "/q \xC3\xBC", "");
    robot_type(r, "-- mine\n");
    CHECK(plat_rename(from, to));
    robot_key(r, 's', UI_CTRL);
    CHECK(ed_tab(e)->trouble == TROUBLE_NO_FOLDER && !plat_is_folder(from));                         // it is not made again as a ghost
    robot_wait(r, 3);
    CHECK(!plat_is_folder(from) && in_a_tab("-- mine"));
    Rect at;
    CHECK(ui_find("Say where it is", &at) && ui_find("Look again", &at));
    ed_project_moved(e, to);                               // what the folder dialog answers
    robot_frames(r, 2);
    CHECK(!ed_tab(e)->trouble);
    robot_key(r, 's', UI_CTRL);
    CHECK(strncmp(file_text("main.lua"), "-- mine\n", 8) == 0 && !ed_unsaved(e) && strstr(e->recent[0], "/q ") != NULL);
    end();
}

TEST(editor_gives_input_to_the_game) {
    if (!begin("input")) return;
    CHECK(ed_new_project(r->e, projects, "desk", 0));
    Editor *e = r->e;
    Play *p = &e->play;
    robot_key(r, UK_F1 + 4, 0);
    robot_wait(r, 1.5f);
    const DeskState *d = session_desk(p->session);
    const float unit = p->shown.w / CANVAS_W;
    int32_t paper = d->papers[0].x, from = paper / POS_ONE, y = d->papers[0].y / POS_ONE;
    robot_move(r, p->shown.x + (float)from * unit, p->shown.y + (float)y * unit);
    robot_button(r, 1, true, 1);                           // drag a paper
    robot_frames(r, 3);
    robot_move(r, p->shown.x + (float)(from + 200) * unit, p->shown.y + (float)y * unit);
    robot_frames(r, 4);
    CHECK(d->held >= 0);
    uint16_t angle = d->papers[d->held].angle;
    r->in.in.frame.buttons = input_buttons(BUTTON_LEFT, 2);
    robot_event(r, EVENT_WHEEL)->y = 2;
    robot_frames(r, 4);
    CHECK(d->held >= 0 && d->papers[d->held].angle != angle);                                       // the wheel turns it
    robot_button(r, 1, false, 1);
    robot_frames(r, 4);
    CHECK(d->held < 0);
    bool moved = false;
    for (uint32_t i = 0; i < d->paper_count; i++) moved |= abs(d->papers[i].x - paper - 200 * POS_ONE) < 40;
    CHECK(moved);
    r->in.in.frame.keys = KEY_REFUSE;
    robot_frames(r, 3);
    CHECK_EQ(d->tool, TOOL_REFUSE);
    r->in.in.frame.keys = 0;
    robot_frames(r, 2);
    robot_press(r, "filter", 1);                           // while a field has the keyboard, the game hears no keys
    r->in.in.frame.keys = KEY_CONNECT;
    robot_frames(r, 3);
    CHECK_EQ(d->tool, TOOL_REFUSE);
    r->in.in.frame.keys = 0;
    end();
}

TEST(editor_rests_and_wakes_in_time) {
    if (!begin("rest")) return;
    robot_frames(r, 30);
    CHECK(editor_rest(r->e) > 10);                         // the list of projects: nothing will ever happen by itself
    CHECK(make_project("p"));
    Editor *e = r->e;
    robot_wait(r, 5);
    int frames = 0;
    uint64_t until = r->in.now_ns + 10000000000u;          // ten quiet seconds, sleeping as the program does
    while (r->in.now_ns < until) {
        r->in.now_ns += (uint64_t)((double)editor_rest(e) * 1e9);
        robot_frame(r);
        frames++;
    }
    CHECK(frames > 15 && frames < 60);                     // the caret, and a look at the disk each second
    write_file("main.lua", "-- other\nreturn {}\n");
    until = r->in.now_ns + 1500000000u;
    while (r->in.now_ns < until) {
        r->in.now_ns += (uint64_t)((double)editor_rest(e) * 1e9);
        robot_frame(r);
    }
    CHECK(in_a_tab("-- other"));                           // it did not sleep over that
    write_file("main.lua", GAME);
    robot_wait(r, 1.2f);
    robot_key(r, UK_F1 + 4, 0);
    robot_frames(r, 5);
    CHECK(editor_rest(e) <= 0);                            // a running game never waits
    robot_key(r, UK_F1 + 5, 0);
    robot_frames(r, 30);
    CHECK(editor_rest(e) > 0);
    end();
}
