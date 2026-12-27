// Saved games and what became of the game since: files of older versions of QGE, a table with other properties, rooms and kinds that
// are gone, fields that are new, and starting over.
#include "base/test.h"
#include "session/inner.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

enum { TEXT_CAP = 16 * 1024 };
static uint8_t save[SESSION_SAVE_BYTES];
static char said[4096];                                            // everything the log heard

static void hear(const char *text) {
    const size_t used = strlen(said);
    snprintf(said + used, sizeof said - used, "%s\n", text);
}
static size_t read_file(const char *path, void *out, size_t cap) {
    FILE *f = fopen(path, "rb");
    if (!f) { printf("  cannot open %s\n", path); return 0; }
    const size_t bytes = fread(out, 1, cap, f);
    fclose(f);
    return bytes;
}
static Session *new_session(void) {
    Session *s = session_create(malloc(session_bytes()), session_bytes(), 0, hear);
    if (!s) { printf("no session\n"); exit(1); }
    said[0] = 0;
    return s;
}
static void free_session(Session *s) {
    session_destroy(s);
    free(s);
}
static bool good(const Session *s) {
    if (!session_error(s)[0]) return true;
    printf("  %s\n", session_error(s));
    return false;
}
static bool game(Session *s, const char *code) { return session_load_scripts(s, &(ScriptFile){"main.lua", code, strlen(code)}, 1); }
static bool scene(Session *s, const char *name, const char *text) { return session_set_scene(s, name, text, strlen(text)); }

// ---- files that older versions wrote ----
static Session *old_game(const char *name) {
    static char code[TEXT_CAP], hall[TEXT_CAP];
    char path[100];
    snprintf(path, sizeof path, "tests/saves/%s.lua", name);
    code[read_file(path, code, sizeof code - 1)] = 0;
    hall[read_file("tests/saves/hall.scene", hall, sizeof hall - 1)] = 0;
    Session *s = new_session();
    CHECK(scene(s, "hall", hall) && game(s, code) && good(s) && session_start(s, 7) && good(s));
    return s;
}

// `engine_tests --filter=session_save_files_are_written --write=2` made desk-2.qgs and room-2.qgs. The files that are there stay for ever.
TEST(session_save_files_are_written) {
    static const char *const GAMES[] = {"desk", "room"};
    const int number = (int)test_option("write", 0);
    for (int i = 0; number && i < 2; i++) {
        Session *s = old_game(GAMES[i]);
        const SimRules rules = session_rules(s);
        for (uint32_t t = 0; t < 100; t++) CHECK(rules.step(s, &(InputFrame){.tick = t}) && good(s));
        const size_t bytes = rules.save(s, save, sizeof save);
        char path[100];
        snprintf(path, sizeof path, "tests/saves/%s-%d.qgs", GAMES[i], number);
        FILE *f = fopen(path, "wbx");                              // never over one that is there
        CHECK(f && bytes && fwrite(save, 1, bytes, f) == bytes);
        if (f) fclose(f);
        static char text[TEXT_CAP];
        session_describe(s, text, sizeof text);
        printf("  %s: %zu bytes, hash %016llx\n%s", path, bytes, (unsigned long long)sim_hash(&rules), text);
        free_session(s);
    }
}
