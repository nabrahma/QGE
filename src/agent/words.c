// `qge play --words de`: the tests are played, and every text that the game draws meanwhile goes into languages/de.txt, for somebody
// who knows the language. What stands there already stays as it is, so one calls it again whenever the game has got new texts.
#include "agent/inner.h"
#include "platform/platform.h"
#include "text/text.h"
#include <stdio.h>
#include <string.h>

static Words *words;
static char  *file, *heard;
static size_t file_bytes;
static uint32_t missing_before;
enum { HEARD_BYTES = 512 * 1024 };

static Path file_of(const Options *o, const char *code) {
    char name[32];
    snprintf(name, sizeof name, "%s.txt", code);
    return path_join(o->folder, "/languages/", name);
}

// What stands in it now. False: it is there, and cannot be used.
static bool read_file(const Walk *w) {
    const Path path = file_of(w->o, w->o->words);
    file_bytes = 0;
    if (plat_file_size(path.text) < 0) return true;
    const int64_t bytes = plat_read_file(path.text, file, WORDS_BYTES);
    const char *why;
    if (bytes < 0) { mistake("languages/%s.txt: %s", w->o->words, plat_error()); return false; }
    const uint32_t line = words_read(words, file, (size_t)bytes, &why);
    if (line) { mistake("languages/%s.txt:%u: %s", w->o->words, line, why); return false; }
    file_bytes = (size_t)bytes;
    return true;
}

bool words_open(Walk *w) {
    void *memory = arena_push(&w->arena, words_bytes(), 16);
    file = arena_push(&w->arena, WORDS_BYTES + HEARD_BYTES, 16);
    heard = arena_push(&w->arena, HEARD_BYTES, 16);
    if (!memory || !file || !heard) { mistake("not enough memory for the words"); return false; }
    words = words_init(memory);
    if (!read_file(w)) return false;
    words_hear(words, true);
    session_set_words(w->app.session, words);
    return true;
}

bool words_close(Walk *w) {
    // Papers and stamps that no test has shown.
    const DocSet *docs = session_docs(w->app.session);
    for (uint32_t i = 0; i < docs->item_count; i++) if (docs->items[i].kind == DOC_TEXT) words_of(words, docs->items[i].text);
    for (uint32_t i = 0; i < docs->stamp_count; i++) if (docs->stamps[i].text) words_of(words, docs->stamps[i].text);
    if (!session_own_pause(w->app.session)) for (uint32_t i = 0; WORDS_OF_PAUSE[i]; i++) words_of(words, WORDS_OF_PAUSE[i]);

    for (uint32_t i = 0; i < docs->achievement_count; i++) words_of(words, docs->achievements[i].name), words_of(words, docs->achievements[i].says);
    if (docs->achievement_count) for (uint32_t i = 0; WORDS_OF_AWARDS[i]; i++) words_of(words, WORDS_OF_AWARDS[i]);

    size_t bytes;
    if (!read_file(w)) return false;                       // playing took a while, and somebody may have translated meanwhile
    const uint32_t added = words_heard(words, heard, HEARD_BYTES, &bytes), before = words_count(words, &missing_before);
    char folder[AGENT_PATH];
    snprintf(folder, sizeof folder, "%s/languages", w->o->folder);
    const Path path = file_of(w->o, w->o->words);
    if (!file_bytes) file_bytes = (size_t)snprintf(file, WORDS_BYTES, "qge language 1 %s\n# Left what the game writes, right the translation: Day {} = Tag {}. {} is what changes, such as a number. Nothing on the right: not translated yet.\n# The name of the language in the first line is what a player reads. `qge play --words %s` adds what is new.\n",
                                                   w->o->words, w->o->words);
    else if (added && file[file_bytes - 1] != '\n') file[file_bytes++] = '\n';
    if (file_bytes + bytes > WORDS_BYTES || before + added > WORDS_LINES) { mistake("the game says more than fits into languages/%s.txt: %d lines and %d KB", w->o->words, WORDS_LINES, WORDS_BYTES / 1024); return false; }
    memcpy(file + file_bytes, heard, bytes);
    if ((added || !before) && (!plat_make_folder(folder) || !plat_write_file(path.text, file, file_bytes + bytes))) { mistake("languages/%s.txt: %s", w->o->words, plat_error()); return false; }
    say("languages/%s.txt: %u text%s, %u new, %u not translated yet", w->o->words, before + added, before + added == 1 ? "" : "s", added, missing_before + added);
    return true;
}

uint32_t check_words(Walk *w) {
    char names[2048];
    const Path folder = path_join(w->o->folder, "/languages", "");
    if (plat_list_files(folder.text, ".txt", names, sizeof names) <= 0) return 0;
    const size_t start = w->arena.pos;
    void *memory = arena_push(&w->arena, words_bytes(), 16);
    char *text = arena_push(&w->arena, WORDS_BYTES, 16);
    uint32_t count = 0;
    for (char *at = names, *end; memory && text && (end = strchr(at, '\n')) != NULL; at = end + 1, count++) {
        *end = 0;
        const Path path = path_join(folder.text, "/", at);
        const int64_t bytes = plat_read_file(path.text, text, WORDS_BYTES);
        if (bytes < 0) { mistake("languages/%s: %s", at, plat_error()); continue; }
        if (strlen(at) > 19) { mistake("languages/%s: the name of the file is the code of the language and has at most 15 letters, such as pt-BR.txt", at); continue; }
        if (is_wide(path_join("languages/", at, "").text, text, (size_t)bytes)) continue;
        const char *why;
        Words *all = words_init(memory);
        const uint32_t line = words_read(all, text, (size_t)bytes, &why);
        if (line) { mistake("languages/%s:%u: %s", at, line, why); continue; }
        uint32_t left;
        const uint32_t texts = words_count(all, &left);
        if (left) warning("languages/%s: %u of %u texts have no translation yet, and show as the game was written", at, left, texts);
        // A letter that the font lacks would be an empty box.
        uint32_t number = 0;
        for (char *from = text, *stop, *last = text + bytes; from < last; from = stop + 1) {
            char one[TEXT_MAX_BYTES];
            stop = memchr(from, '\n', (size_t)(last - from));
            if (!stop) stop = last;
            number++;
            if (from == stop || *from == '#') continue;
            const uint32_t before = text_stats().missing;
            for (char *part = from; part < stop;) {          // no character is cut in two
                size_t n = (size_t)(stop - part) < sizeof one - 1 ? (size_t)(stop - part) : sizeof one - 1;
                while (part + n < stop && n > 1 && ((uint8_t)part[n] & 0xC0) == 0x80) n--;
                memcpy(one, part, n);
                one[n] = 0;
                text_make_room();
                text_layout(one, 20, 0);
                part += n;
            }
            if (text_stats().missing != before) { mistake("languages/%s:%u: there is a letter in it that the font does not have. It has the Latin letters of Europe and the Americas, the Cyrillic ones, and Chinese and Japanese", at, number); break; }
        }
    }
    if (!memory || !text) mistake("not enough memory for the languages");
    arena_pop_to(&w->arena, start);
    return count;
}
