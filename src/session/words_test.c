// A game in another language: what stands in a file, what a text becomes, and what somebody still has to translate.
#include "base/test.h"
#include "session/app.h"
#include "session/session.h"

static Words *made(const char *text) {
    static _Alignas(16) uint8_t memory[4 * 1024 * 1024];
    CHECK(words_bytes() <= sizeof memory);
    Words *w = words_init(memory);
    const char *why;
    const uint32_t line = words_read(w, text, strlen(text), &why);
    if (line) printf("  line %u: %s\n", line, why);
    CHECK(line == 0);
    return w;
}
static bool becomes(Words *w, const char *from, const char *to) {
    const char *is = words_of(w, from);
    if (strcmp(is, to) == 0) return true;
    printf("  \"%s\" became \"%s\", wanted \"%s\"\n", from, is, to);
    return false;
}

TEST(session_words_translate) {
    Words *w = made("\xEF\xBB\xBFqge language 1 Deutsch\r\n# a remark\r\n\r\nThe bell rings = Die Glocke läutet\r\nDay {} = Tag {}\n{} of {} lamps = Von {2} Lampen: {1}\n"
                    "Quit =\nFirst\\nSecond = Eins\\nZwei\na \\= b = c \\= d\n  Papers of {}, the {} = Papiere von {}, {}\nbaker = Bäcker\nleft: {} = übrig: {}\nHe said: {}! = Er sagte: {}!\n");
    CHECK(strcmp(words_name(w), "Deutsch") == 0);
    uint32_t missing;
    CHECK(words_count(w, &missing) == 10 && missing == 1);
    CHECK(becomes(w, "The bell rings", "Die Glocke läutet"));
    CHECK(becomes(w, "Day 12", "Tag 12"));
    CHECK(becomes(w, "3 of 40 lamps", "Von 40 Lampen: 3"));
    CHECK(becomes(w, "Quit", "Quit"));                                                       // nobody has translated it
    CHECK(becomes(w, "First\nSecond", "Eins\nZwei"));
    CHECK(becomes(w, "a = b", "c = d"));
    CHECK(becomes(w, "Papers of Ada, the baker", "Papiere von Ada, Bäcker"));                // a word in a hole has its own translation
    CHECK(becomes(w, "He said: no! no!", "Er sagte: no! no!"));                              // the last letters stand at the end, not where they come first
    CHECK(becomes(w, "The bell rings\nDay 3\nunknown\nQuit", "Die Glocke läutet\nTag 3\nunknown\nQuit"));      // line by line
    CHECK(becomes(w, "    The bell rings\n  unknown \nDay 3  ", "    Die Glocke läutet\n  unknown \nTag 3  ") && becomes(w, " Quit", " Quit") && becomes(w, "  \n ", "  \n "));       // spaces around a line stay
    CHECK(becomes(w, "Day 1\nleft: 2", "Tag 1\nübrig: 2") && becomes(w, "1\n3 of 40 lamps", "1\nVon 40 Lampen: 3"));                 // no hole takes a whole line
    CHECK(becomes(w, "Day ", "Day ") && becomes(w, "day 3", "day 3") && becomes(w, "", "") && becomes(w, "Days", "Days"));
    CHECK(becomes(NULL, "Day 3", "Day 3"));
    const char *one = words_of(w, "Day 1"), *two = words_of(w, "Day 2"), *three = words_of(w, "Day 3");       // several at a time
    CHECK(strcmp(one, "Tag 1") == 0 && strcmp(two, "Tag 2") == 0 && strcmp(three, "Tag 3") == 0);
}

TEST(session_words_say_what_is_wrong) {
    static const struct { const char *text; uint32_t line; const char *part; } WRONG[] = {
        {"", 1, "empty"}, {"Day = Tag\n", 1, "must begin with"}, {"qge language 1 \n", 1, "must begin with"}, {"qge language 1 Deutsch\n\nDay Tag\n", 3, " = "},
        {"qge language 1 Deutsch\nDay = Tag\nDay = Tage\n", 3, "twice"}, {"qge language 1 Deutsch\nDay {} = Tag {} {}\n", 2, "more {}"}, {"qge language 1 Deutsch\nDay {} = Tag {2}\n", 2, "more {}"},
        {"qge language 1 Deutsch\n{}{}{}{}{}{}{}{}{}{} = a\n", 2, "nine"}};
    Words *w = made("qge language 1 Deutsch\n");
    for (size_t i = 0; i < sizeof WRONG / sizeof *WRONG; i++) {
        const char *why = NULL;
        const uint32_t line = words_read(w, WRONG[i].text, strlen(WRONG[i].text), &why);
        if (line != WRONG[i].line || !why || !strstr(why, WRONG[i].part)) printf("  %u: line %u, %s\n", (unsigned)i, line, why ? why : "fine");
        CHECK(line == WRONG[i].line && why && strstr(why, WRONG[i].part));
    }
}

TEST(session_words_are_heard) {
    Words *w = made("qge language 1 Deutsch\nDay {} = Tag {}\nQuit =\n");
    words_hear(w, true);
    words_of(w, "Day 3"), words_of(w, "Quit"), words_of(w, "12:30"), words_of(w, "3 lamps"), words_of(w, "4 lamps"), words_of(w, "a = b\\"), words_of(w, "one\n  two ");
    static char out[1000];
    size_t bytes;
    CHECK(words_heard(w, out, sizeof out, &bytes) == 4);                                     // no number, nothing twice, nothing that the file has
    CHECK(strcmp(out, "{} lamps =\na \\= b\\\\ =\none =\ntwo =\n") == 0 && bytes == strlen(out));
    // And what was written is a file again.
    static char file[1200];
    snprintf(file, sizeof file, "qge language 1 Deutsch\n%s", out);
    w = made(file);
    words_hear(w, true);
    words_of(w, "5 lamps"), words_of(w, "a = b\\");
    CHECK(words_heard(w, out, sizeof out, &bytes) == 0);
}

TEST(session_words_find_the_nearest_language) {
    static App a;
    static const char *const THERE[] = {"de", "pt", "zh-CN", "zh-TW", "ja"};
    static const struct { const char *wish, *gets; uint32_t files; } WISHES[] = {
        {"de-AT", "de", 5}, {"pt-BR", "pt", 5}, {"zh-CN", "zh-CN", 5}, {"zh-SG", "zh-CN", 5}, {"zh", "zh-CN", 5}, {"zh-HK", "zh-TW", 5}, {"zh-HK", "zh-CN", 3}, {"zh-CN", "", 2}, {"ja-JP", "ja", 5}, {"ja-JP", "", 4}, {"fr-FR", "", 5}, {"d", "", 5},
    };
    for (size_t i = 0; i < sizeof WISHES / sizeof *WISHES; i++) {
        a.language_count = WISHES[i].files;
        for (uint32_t k = 0; k < a.language_count; k++) snprintf(a.languages[k].code, sizeof a.languages[k].code, "%s", THERE[k]);
        CHECK(strcmp(app_find_language(&a, WISHES[i].wish), WISHES[i].gets) == 0);
    }
}
