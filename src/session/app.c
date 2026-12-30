#include "session/app.h"
#include "text/text.h"
#include <assert.h>
#include <math.h>
#include <string.h>

// This file and art.c are not part of the simulation. They may see the clock and files,
// but only through platform.h, and nothing it learns there reaches a Session except as an InputFrame.

enum { MAX_INSTS = 32768, MAX_XFORMS = 2048, MAX_CLIPS = 256, OVER_INSTS = 4096 };
enum { READ_TRIES = 5 };
static const uint64_t LIST_EVERY_NS = 500000000, READ_AGAIN_NS = 100000000, NOTICE_NS = 2000000000;

static const char *error_text = "";
const char *app_error(void) { return error_text; }
static bool fail(const char *text) {
    error_text = text && *text ? text : "unknown error";
    return false;
}

// "a" + "b" + "c", or false when it does not fit.
static bool join(char *dst, size_t cap, const char *a, const char *b, const char *c) {
    size_t na = strlen(a), nb = strlen(b), nc = strlen(c);
    if (na + nb + nc >= cap) return false;
    memcpy(dst, a, na);
    memcpy(dst + na, b, nb);
    memcpy(dst + na + nb, c, nc + 1);
    return true;
}

// ---- scripts and documents ----
static const char DOCUMENTS[] = "documents/";
// Behind the .lua files that lie beside main.lua, in this order: every .lua file comes before the first document.
static const struct { const char *folder, *ending; } MORE[] = {{"things/", ".lua"}, {DOCUMENTS, ".doc"}};
enum { MORE_FOLDERS = sizeof MORE / sizeof *MORE };

// Puts the names of one of those folders behind the others, with their folder: "documents/passport.doc". False: they do not fit.
static bool add_names(char *names, size_t cap, uint32_t place, const char *found) {
    const size_t folder = strlen(MORE[place].folder);
    size_t used = strlen(names);
    for (const char *at = found, *end; (end = strchr(at, '\n')) != NULL; at = end + 1) {
        size_t bytes = (size_t)(end - at) + 1;
        if (folder + bytes >= cap - used) return false;
        memcpy(names + used, MORE[place].folder, folder);
        memcpy(names + used + folder, at, bytes);
        used += folder + bytes;
        names[used] = 0;
    }
    return true;
}

bool app_list_game(const char *folder, char *names, size_t cap) {
    char path[APP_PATH], found[SCRIPT_NAMES_BYTES];
    if (plat_list_files(folder, ".lua", names, cap) < 0) return false;
    for (uint32_t i = 0; i < MORE_FOLDERS; i++) {
        if (!join(path, sizeof path, folder, folder[0] && folder[strlen(folder) - 1] != '/' ? "/" : "", MORE[i].folder)) return false;
        path[strlen(path) - 1] = 0;
        if (plat_list_files(path, MORE[i].ending, found, sizeof found) < 0) {
            if (plat_is_folder(path)) return false;                                   // else: most games have no such folder
        } else if (!add_names(names, cap, i, found)) return false;
    }
    return true;
}

// Cuts `names` into lines and points every ScriptFile at its name and its buffer.
static bool take_names(App *a) {
    uint32_t documents = 0;
    memcpy(a->loaded_names, a->names, sizeof a->names);
    a->script_count = 0;
    for (char *at = a->names; *at;) {
        char *end = strchr(at, '\n');
        if (!end) break;
        *end = 0;
        const bool document = strncmp(at, DOCUMENTS, sizeof DOCUMENTS - 1) == 0;
        if (document && ++documents > DOC_MAX) return fail("too many documents in the game folder: 128");
        if (!document && a->script_count == SCRIPT_MAX_LUA) return fail("too many .lua files in the game folder: 128 is the most");
        uint32_t i = a->script_count++;
        a->scripts[i] = (ScriptFile){.name = at, .text = a->text[i]};
        at = end + 1;
    }
    return a->script_count > documents || fail("there are no .lua files in the game folder");
}

static void watch_scripts(App *a) {                          // after reading them
    for (uint32_t i = 0; i < a->script_count; i++) {
        const char *name = a->scripts[i].name;
        char path[APP_PATH];
        bool known = strlen(name) >= sizeof a->watched[0] || !join(path, sizeof path, a->folder, name, "");
        for (uint32_t k = 0; k < a->watched_count; k++) known |= strcmp(a->watched[k], name) == 0;
        if (known || a->watched_count == SCRIPT_MAX_FILES || watcher_add_loaded(a->watcher, path, a->scripts[i].text, a->scripts[i].len) < 0) continue;
        memcpy(a->watched[a->watched_count++], name, strlen(name) + 1);
    }
}

static bool load_scripts_now(App *a) {
    if (!app_list_game(a->folder, a->names, sizeof a->names)) return fail("cannot read the game folder, or it has too many files");
    if (!take_names(a)) return a->script_count = 0, false;   // none of them was read, so nobody may look at their texts
    bool all = true;
    for (uint32_t i = 0; i < a->script_count; i++) {
        char path[APP_PATH];
        if (!join(path, sizeof path, a->folder, a->scripts[i].name, "")) return fail("the path of a script is too long");
        int64_t n = plat_read_file(path, a->text[i], SCRIPT_BYTES);
        if (n < 0) {
            static char what[256];
            if (all) fail(join(what, sizeof what, a->scripts[i].name, ": cannot read this file, or it is larger than 64 KiB", "") ? what : "cannot read a script, or it is larger than 64 KiB");
            all = false;                                     // `qge check` looks at the others all the same
        }
        a->scripts[i].len = n < 0 ? 0 : (size_t)n;
    }
    if (!all) return false;
    watch_scripts(a);
    return session_load_scripts(a->session, a->scripts, a->script_count) || fail(session_error(a->session));
}

static void new_segment(App *a, uint64_t seed) {
    if (a->record_path && !session_paused(a->session)) replay_segment(&a->replay, &a->rules, seed);
}

static void no_new_scripts(App *a, const char *why) {
    fail(why);
    session_set_error(a->session, app_error());
}

// The folders are listed through the file thread, one after the other: that of the game, then those in MORE.
static bool list_begin(App *a, char *names) {               // false: the queue is full
    names[0] = 0;
    a->listed_folders = 0;
    return (a->list_request = plat_file_list(a->folder, ".lua", names, SCRIPT_NAMES_BYTES)) >= 0;
}
static FileState list_poll(App *a, char *names) {
    const FileState state = plat_file_poll(a->list_request).state;
    if (state == FILE_PENDING) return state;
    a->list_request = -1;
    if (a->listed_folders == 0 && state != FILE_DONE) return FILE_FAILED;
    if (a->listed_folders > 0 && state == FILE_DONE && !add_names(names, SCRIPT_NAMES_BYTES, a->listed_folders - 1, a->more_names)) return FILE_FAILED;     // most games have no such folder
    if (a->listed_folders == MORE_FOLDERS) return FILE_DONE;
    char path[APP_PATH];
    const uint32_t next = a->listed_folders++;
    if (!join(path, sizeof path, a->folder, MORE[next].folder, "")) return FILE_FAILED;
    path[strlen(path) - 1] = 0;
    a->list_request = plat_file_list(path, MORE[next].ending, a->more_names, sizeof a->more_names);
    return a->list_request < 0 ? FILE_FAILED : FILE_PENDING;
}

// The watcher looks into the files it knows. A new file is seen here.
static void look_for_new_files(App *a, uint64_t now) {
    if (a->scripts_state != SCRIPTS_IDLE) return;
    if (a->list_request >= 0) {
        if (list_poll(a, a->listed_names) == FILE_DONE && strcmp(a->listed_names, a->loaded_names) != 0) a->scripts_changed = true;
    } else if (!a->scripts_changed && now - a->listed_ns >= LIST_EVERY_NS) {
        list_begin(a, a->listed_names);
        a->listed_ns = now;
    }
}

// All files of the list, a few at a time, because the file thread's queue is shared. True when every one was asked for and answered.
enum { READS_AT_ONCE = 16, READ_WAITS = -1, READ_OVER = -2 };
static bool read_files(App *a) {
    uint32_t busy = 0, over = 0;
    for (uint32_t i = 0; i < a->script_count; i++) {
        if (a->requests[i] >= 0) {
            const FileResult r = plat_file_poll(a->requests[i]);
            if (r.state == FILE_PENDING) { busy++; continue; }
            a->requests[i] = READ_OVER;
            if (r.state == FILE_DONE) a->scripts[i].len = (size_t)r.bytes;
            else a->scripts[i].text = NULL;
        }
        over += a->requests[i] == READ_OVER;
    }
    for (uint32_t i = 0; i < a->script_count && busy < READS_AT_ONCE; i++) {
        char path[APP_PATH];
        if (a->requests[i] != READ_WAITS) continue;
        if (!join(path, sizeof path, a->folder, a->scripts[i].name, "")) { a->requests[i] = READ_OVER, a->scripts[i].text = NULL; continue; }
        if ((a->requests[i] = plat_file_read(path, a->text[i], SCRIPT_BYTES)) < 0) break;       // the queue is full: go on in the next frame
        busy++;
    }
    return over == a->script_count;
}

// A changed file reloads all of them, through the file thread, so a half-updated set never runs.
static void reload_scripts(App *a) {
    uint64_t now = plat_now_ns();
    int32_t changed;
    if (watcher_poll(a->watcher, now, &changed, 1)) {
        a->scripts_changed = true;
        a->read_failures = 0;
        a->read_again_ns = 0;
    }
    look_for_new_files(a, now);

    if (a->scripts_state == SCRIPTS_IDLE && a->scripts_changed && a->list_request < 0 && now >= a->read_again_ns) {
        if (!list_begin(a, a->names)) return;                // the queue is full, try again next frame
        a->scripts_changed = false;
        a->scripts_state = SCRIPTS_LISTING;
    } else if (a->scripts_state == SCRIPTS_LISTING) {
        const FileState state = list_poll(a, a->names);
        if (state == FILE_PENDING) return;
        a->scripts_state = SCRIPTS_IDLE;
        if (state != FILE_DONE) { no_new_scripts(a, "cannot read the game folder, or it has too many files"); return; }
        if (!take_names(a)) { no_new_scripts(a, app_error()); return; }
        for (uint32_t i = 0; i < a->script_count; i++) a->requests[i] = READ_WAITS;
        a->scripts_state = SCRIPTS_READING;
    }
    if (a->scripts_state == SCRIPTS_READING) {
        const char *missing = NULL;
        if (!read_files(a)) return;
        for (uint32_t i = 0; i < a->script_count; i++)
            if (!a->scripts[i].text) missing = a->scripts[i].name;
        a->scripts_state = SCRIPTS_IDLE;
        if (missing) {                                       // an editor may be in the middle of replacing a file
            if (++a->read_failures < READ_TRIES) {
                a->scripts_changed = true;
                a->read_again_ns = now + READ_AGAIN_NS;
                return;
            }
            char text[256];
            if (!join(text, sizeof text, missing, ": cannot read this file, or it is larger than 64 KiB", "")) memcpy(text, "cannot read a script", 21);
            session_set_error(a->session, text);
            return;
        }
        a->read_failures = 0;
        watch_scripts(a);
        if (session_load_scripts(a->session, a->scripts, a->script_count)) new_segment(a, 0);
    }
}

// ---- scenes: scenes/<name>.scene, handed to the session, which keeps the texts ----
static bool scene_path(const App *a, const char *name, char path[APP_PATH]) {
    char file[ASSET_NAME + 8];
    return join(file, sizeof file, "scenes/", name, "") && join(path, APP_PATH, a->folder, file, "");
}

static bool take_scene(App *a, uint32_t i, const char *text, size_t bytes) {
    if (session_set_scene(a->session, a->scenes[i], text, bytes)) return true;
    char what[128];
    if (join(what, sizeof what, "qge: the scenes are too many or too large: ", a->scenes[i], "")) plat_log(what);
    return false;
}

// The next name in the list that is not known yet goes behind the others. False: there is none, or no place.
static bool next_new_scene(App *a) {
    for (const char *at = a->scene_names, *end; a->scene_count < SESSION_SCENES && (end = strchr(at, '\n')) != NULL; at = end + 1) {
        const size_t bytes = (size_t)(end - at);
        bool known = bytes >= sizeof a->scenes[0];
        for (uint32_t i = 0; i < a->scene_count; i++) known |= strlen(a->scenes[i]) == bytes && memcmp(a->scenes[i], at, bytes) == 0;
        if (known) continue;
        memcpy(a->scenes[a->scene_count], at, bytes);
        a->scenes[a->scene_count++][bytes] = 0;
        return true;
    }
    return false;
}

static bool load_scenes_now(App *a) {
    char path[APP_PATH];
    if (!join(path, sizeof path, a->folder, "scenes", "") || plat_list_files(path, ".scene", a->scene_names, sizeof a->scene_names) < 0) return true;   // none
    while (next_new_scene(a)) {
        const uint32_t i = a->scene_count - 1;
        const int64_t bytes = scene_path(a, a->scenes[i], path) ? plat_read_file(path, a->scene_text, SESSION_SCENE_BYTES) : -1;
        if (bytes < 0 || !take_scene(a, i, a->scene_text, (size_t)bytes)) return fail("cannot read a scene, or it is too large");
        watcher_add_loaded(a->scene_watcher, path, a->scene_text, (size_t)bytes);
    }
    return true;
}

// Changed scenes come from the watcher, new ones from a look into the folder.
static void reload_scenes(App *a) {
    const uint64_t now = plat_now_ns();
    char path[APP_PATH];
    int32_t changed;
    if (watcher_poll(a->scene_watcher, now, &changed, 1)) {
        size_t bytes;
        const void *text = watcher_content(a->scene_watcher, &bytes);
        take_scene(a, (uint32_t)changed, text, bytes);
        a->scripts_changed |= session_paused(a->session);          // perhaps this was what was missing
    }
    if (a->scene_request >= 0) {
        const FileResult r = plat_file_poll(a->scene_request);
        if (r.state == FILE_PENDING) return;
        a->scene_request = -1;
        const uint32_t i = a->scene_count - 1;
        if (r.state != FILE_DONE || !scene_path(a, a->scenes[i], path)) { a->scene_count--; return; }      // seen again in the next list
        take_scene(a, i, a->scene_text, (size_t)r.bytes);
        a->scripts_changed |= session_paused(a->session);
        watcher_add_loaded(a->scene_watcher, path, a->scene_text, (size_t)r.bytes);
    } else if (a->scene_list_request >= 0) {
        const FileState state = plat_file_poll(a->scene_list_request).state;
        if (state == FILE_PENDING) return;
        a->scene_list_request = -1;
        if (state != FILE_DONE) a->scene_names[0] = 0;
    } else if (now - a->scenes_listed_ns >= LIST_EVERY_NS) {
        a->scenes_listed_ns = now;
        if (join(path, sizeof path, a->folder, "scenes", "")) a->scene_list_request = plat_file_list(path, ".scene", a->scene_names, sizeof a->scene_names);
        return;
    }
    if (next_new_scene(a)) {
        a->scene_request = scene_path(a, a->scenes[a->scene_count - 1], path) ? plat_file_read(path, a->scene_text, SESSION_SCENE_BYTES) : -1;
        if (a->scene_request < 0) a->scene_count--;
    }
}

// ---- clips.txt: how long the animations are ----
// The rules read this file and nothing else. A game that is played writes it when its models say something else, so that it is
// right before the first tick, and also after somebody cooked a new model. A replay and a run without a window never do.
static const char CLIPS_REFUSED[] = "qge: clips.txt cannot be written, so the rules do not know how long the new animations are";

static void load_clips_now(App *a) {
    char path[APP_PATH];
    int64_t bytes = join(path, sizeof path, a->folder, "clips.txt", "") ? plat_read_file(path, a->clips, CLIPS_BYTES) : -1;
    if (bytes >= 0) session_set_clips(a->session, a->clips, (size_t)bytes);
    a->clips_bytes = bytes >= 0 ? (size_t)bytes : 0;
    watcher_add_loaded(a->clips_watcher, path, bytes >= 0 ? a->clips : NULL, a->clips_bytes);
}

static void write_clips_now(App *a) {
    char path[APP_PATH];
    const size_t bytes = room_art_clips(a->art, a->clips, a->clips_bytes, a->new_clips, CLIPS_BYTES);
    if (!bytes || !join(path, sizeof path, a->folder, "clips.txt", "")) return;
    if (!plat_write_file(path, a->new_clips, bytes)) {
        plat_log(CLIPS_REFUSED);
        return;
    }
    memcpy(a->clips, a->new_clips, bytes);
    a->clips_bytes = bytes;
    session_set_clips(a->session, a->clips, bytes);
}

static void reload_clips(App *a) {
    int32_t changed;
    if (watcher_poll(a->clips_watcher, plat_now_ns(), &changed, 1)) {
        size_t bytes;
        const void *text = watcher_content(a->clips_watcher, &bytes);
        if (bytes <= CLIPS_BYTES && (bytes != a->clips_bytes || memcmp(text, a->clips, bytes) != 0)) {
            memcpy(a->clips, text, bytes);
            a->clips_bytes = bytes;
            session_set_clips(a->session, a->clips, bytes);
            new_segment(a, 0);                             // from here on it is a game with other rules
        }
        a->clips_dirty = a->writes_clips && a->art;
    }
    if (a->clips_request >= 0) {
        const FileState state = plat_file_poll(a->clips_request).state;
        if (state == FILE_PENDING) return;
        a->clips_request = -1;                             // when it was written, the watcher sees it
        if (state != FILE_DONE) plat_log(CLIPS_REFUSED);
    }
    if (!a->clips_dirty) return;
    char path[APP_PATH];
    const size_t bytes = room_art_clips(a->art, a->clips, a->clips_bytes, a->new_clips, CLIPS_BYTES);
    if (bytes && join(path, sizeof path, a->folder, "clips.txt", "") && (a->clips_request = plat_file_write(path, a->new_clips, bytes)) < 0) return;    // the queue is full
    a->clips_dirty = false;
}

// ---- opening and closing ----
static void notice(App *a, const char *text) {
    if (a->finished) return;                                 // src/ship saves by itself, and says something when that fails
    session_notice(a->session, text);
    a->notice_ns = plat_now_ns();
}

// ---- languages ----
static bool words_wrong(const char *code, uint32_t line, const char *why) {
    static char text[320];
    char number[12] = {0};
    uint32_t at = sizeof number - 1;
    do number[--at] = (char)('0' + line % 10); while ((line /= 10) != 0);
    char where[64];
    if (!join(where, sizeof where, code, ".txt:", number + at) || !join(text, sizeof text, "languages/", where, ": ")) return fail(why);
    const size_t n = strlen(text);
    strncat(text, why, sizeof text - n - 1);
    return fail(text);
}

static bool words_now(App *a, const char *code, const char *text, size_t bytes) {
    const char *why;
    const uint32_t line = words_read(a->words, text, bytes, &why);
    text_forget();                                           // the layouts of the old words are of no use any more
    return !line || words_wrong(code, line, why);
}

bool app_language(App *a, const char *code) {
    char path[APP_PATH];
    if (strlen(code) >= sizeof a->language) return fail("there is no such language");
    if (code[0]) {
        uint32_t i = 0;
        while (i < a->language_count && strcmp(a->languages[i].code, code) != 0) i++;
        if (i == a->language_count || !a->words || !join(path, sizeof path, a->folder, "languages/", code) || !join(path + strlen(path), 8, ".txt", "", "")) return fail("there is no such language");
        Scratch temp = scratch_begin(&a->memory, NULL);
        char *text = arena_push(temp.arena, WORDS_BYTES, 16);
        const int64_t bytes = text ? plat_read_file(path, text, WORDS_BYTES) : -1;
        const bool good = bytes >= 0 ? words_now(a, code, text, (size_t)bytes) : fail(plat_error());
        if (good && !a->finished && a->words_watcher) watcher_add_loaded(a->words_watcher, path, text, (size_t)bytes);
        scratch_end(temp);
        if (!good) return false;
    }
    memcpy(a->language, code, strlen(code) + 1);
    session_set_words(a->session, code[0] ? a->words : NULL);
    text_language(code);
    text_forget();
    return true;
}

// "pt-BR" may be there as such, or as pt. Chinese has two ways of writing: whoever asks for one gets that, else the other.
const char *app_find_language(const App *a, const char *wish) {
    const size_t whole = strlen(wish), front = strcspn(wish, "-");
    for (int k = 0; k < 2; k++)
        for (uint32_t i = 0; i < a->language_count; i++)
            if (strncmp(a->languages[i].code, wish, k ? front : whole) == 0 && !a->languages[i].code[k ? front : whole]) return a->languages[i].code;
    const LetterForm form = letter_form(wish);
    const char *other = "";
    for (uint32_t i = 0; form && form != LETTERS_JAPANESE && i < a->language_count; i++) {
        const LetterForm there = letter_form(a->languages[i].code);
        if (there == form) return a->languages[i].code;
        if (there && there != LETTERS_JAPANESE) other = a->languages[i].code;
    }
    return other;
}

const char *app_own_language(const App *a) {
    char wish[16];
    for (uint32_t n = 0; plat_language(n, wish); n++) {
        const char *found = app_find_language(a, wish);
        if (found[0]) return found;
    }
    return "";
}

static void find_languages(App *a) {
    char path[APP_PATH], names[2048];
    if (!join(path, sizeof path, a->folder, "languages", "") || plat_list_files(path, ".txt", names, sizeof names) <= 0) return;
    void *room = arena_push(&a->memory.permanent, words_bytes(), 16);
    if (!room) return;
    a->words = words_init(room);
    a->words_watcher = watcher_create(&a->memory.permanent, 1);
    for (char *at = names, *end; (end = strchr(at, '\n')) != NULL && a->language_count < sizeof a->languages / sizeof *a->languages; at = end + 1) {
        *end = 0;
        const size_t n = strlen(at) - 4;
        if (n == 0 || n >= sizeof a->languages[0].code) continue;
        memcpy(a->languages[a->language_count].code, at, n);
        // Its name stands in the first line. One that cannot be read keeps the name of its file.
        char head[256];
        memcpy(a->languages[a->language_count].name, a->languages[a->language_count].code, n + 1);
        Scratch temp = scratch_begin(&a->memory, NULL);
        char *text = arena_push(temp.arena, WORDS_BYTES, 16);
        const char *why;
        if (text && join(head, sizeof head, "languages/", at, "") && join(path, sizeof path, a->folder, head, "")) {
            const int64_t bytes = plat_read_file(path, text, WORDS_BYTES);
            if (bytes > 0) words_read(a->words, text, (size_t)bytes, &why);
            if (bytes > 0 && words_name(a->words)[0]) memcpy(a->languages[a->language_count].name, words_name(a->words), sizeof a->languages[0].name);
        }
        scratch_end(temp);
        a->language_count++;
    }
}

static void reload_words(App *a) {                           // whoever translates sees each line where it stands in the game
    int32_t changed;
    if (!a->language[0] || !a->words_watcher || !watcher_poll(a->words_watcher, plat_now_ns(), &changed, 1)) return;
    size_t bytes;
    const void *text = watcher_content(a->words_watcher, &bytes);
    if (!words_now(a, a->language, text, bytes)) plat_log(app_error()), notice(a, app_error());
}

bool app_open(App *a, const char *folder) {
    memset(a, 0, sizeof *a);
    text_language("");
    a->save_request = a->load_request = a->list_request = a->scene_request = a->scene_list_request = a->clips_request = -1;
    size_t n = strlen(folder);
    bool slash = n && (folder[n - 1] == '/' || folder[n - 1] == '\\');
    if (!join(a->folder, sizeof a->folder, folder, slash ? "" : "/", "")) return fail("the path of the game folder is too long");

    MemorySizes sizes = {.permanent = session_bytes() + 96u * 1024 * 1024, .level = 64u * 1024 * 1024, .frame = 1024 * 1024, .scratch = 1024 * 1024};
    size_t bytes = memory_bytes(&sizes);
    a->block = plat_allocate(bytes);
    if (!memory_init(&a->memory, a->block, bytes, &sizes)) return fail("not enough memory");
    Arena *p = &a->memory.permanent;
    a->text = arena_push(p, SCRIPT_MAX_FILES * sizeof *a->text, 16);              // 16 MB, of which a game touches what its files need
    a->save_buffer = arena_push(p, SESSION_SAVE_BYTES, 16);
    a->watcher = watcher_create(p, SCRIPT_MAX_FILES);
    a->scene_watcher = watcher_create(p, SESSION_SCENES);
    a->scene_text = arena_push(p, SESSION_SCENE_BYTES, 16);
    a->clips_watcher = watcher_create(p, 1);
    a->clips = arena_push(p, CLIPS_BYTES, 16);
    a->new_clips = arena_push(p, CLIPS_BYTES, 16);
    void *room = arena_push(p, session_bytes(), 64);
    a->session = room ? session_create(room, session_bytes(), 0, plat_log) : NULL;
    if (!a->text || !a->save_buffer || !a->watcher || !a->scene_watcher || !a->scene_text || !a->clips_watcher || !a->clips || !a->new_clips || !a->session) return fail("not enough memory for the session");
    a->rules = session_rules(a->session);
    load_clips_now(a);
    static char sounds[SOUND_NAMES_BYTES];
    sounds_names(a->folder, sounds, NULL);
    session_set_sounds(a->session, sounds);
    find_languages(a);
    return load_scenes_now(a) && load_scripts_now(a);
}

void app_open_sounds(App *a) {
    const size_t bytes = sounds_bytes(a->folder);
    a->sound_block = plat_allocate(bytes);
    if (!a->sound_block) { plat_log("qge: not enough memory for the sounds"); return; }
    Arena all = arena_make(a->sound_block, bytes);
    a->sounds = sounds_open(&all, a->folder, plat_log);
}

// What draws the room. A desk game does without: it is a third of a gigabyte on the graphics card.
enum { ROOM_STEP = 256, ROOM_PIXELS = 2560 * 1440 };
static float room_scale(float w, float h) {                  // on a 4K screen fewer pixels, so that a small graphics card keeps up
    const float pixels = w * h;
    return pixels > ROOM_PIXELS ? sqrtf(ROOM_PIXELS / pixels) : 1;
}
static uint32_t room_side(int32_t side, float scale) { return ((uint32_t)((float)(side > 1 ? side : 1) * scale) / ROOM_STEP + 1) * ROOM_STEP; }

static bool open_room(App *a) {
    char cooked[APP_PATH];
    int w, h;
    plat_size(&w, &h);
    Sizes3D sizes = sizes3d_default();
    sizes.w = room_side(w, room_scale((float)w, (float)h)), sizes.h = room_side(h, room_scale((float)w, (float)h));
    if (!join(cooked, sizeof cooked, a->folder, ".qge/cooked/", "")) return fail("the path of the game folder is too long");
    const size_t bytes = sizeof(List3D) + sizes3d_arena(&sizes) + 4 * 1024 * 1024 + room_art_bytes(cooked);     // 4 MB: what the list takes, and room for alignment
    a->room_block = plat_allocate(bytes);
    if (!a->room_block) return fail("not enough memory for the room");
    Arena all = arena_make(a->room_block, bytes);
    a->room = arena_push(&all, sizeof(List3D), 64);
    if (!draw3d_init(&all, &sizes) || !list3d_init(a->room, &all)) return fail(*draw3d_error() ? draw3d_error() : gpu_error());
    a->art = room_art_open(&all, cooked, plat_log);
    a->room_w = sizes.w, a->room_h = sizes.h;
    return a->art || fail("not enough memory for the models and images");
}

bool app_open_graphics(App *a, GpuBackend backend, void *window) {
    Arena *p = &a->memory.permanent;
    char path[APP_PATH];
    if (!join(path, sizeof path, plat_exe_folder(), "shaders/", "")) return fail("the path of the program is too long");
    if (!gpu_init(backend, window, path)) return fail(gpu_error());
    if (!join(path, sizeof path, plat_exe_folder(), "assets/", "") || !assets_init(&a->memory.level, path))
        return fail("cannot open the assets folder next to the program. Run ./check cook");
    TextFont fonts[2];                                       // FONT_TEXT, and FONT_CODE for what is typed on a paper
    fonts[FONT_TEXT].blob = asset_get(asset_load("fonts/noto-sans", BLOB_FONT), &fonts[FONT_TEXT].bytes);
    fonts[FONT_CODE].blob = asset_get(asset_load("fonts/jetbrains-mono", BLOB_FONT), &fonts[FONT_CODE].bytes);
    if (!fonts[0].blob || !fonts[1].blob || !text_init_fonts(p, fonts, 2)) return fail("a font is missing or damaged. Run ./check cook");
    DrawSources sources = {0};
    text_sources(&sources);
    const uint32_t more = a->finished ? OVER_INSTS : 0;
    if (!draw2d_init(2 * MAX_INSTS + more, 2 * MAX_XFORMS + more, 2 * MAX_CLIPS + more, &sources)) return fail(gpu_error());
    const char *letters = letters_load(a->folder);
    if (letters) plat_log(letters);
    if (a->finished && !draw_list_init(&a->over, p, OVER_INSTS, OVER_INSTS, OVER_INSTS)) return fail("not enough memory to draw");
    if (!draw_list_init(&a->desk, p, MAX_INSTS, MAX_XFORMS, MAX_CLIPS) || !draw_list_init(&a->lens, p, MAX_INSTS, MAX_XFORMS, MAX_CLIPS))
        return fail("not enough memory to draw");
    if (session_has_room(a->session) && !open_room(a)) return false;
    if (a->art) session_shows_with(a->session, a->art);
    char cooked[APP_PATH];
    if (!join(cooked, sizeof cooked, a->folder, ".qge/cooked/", "") || !(a->pictures = pictures_open(p, cooked, backend == GPU_NULL, plat_log))) return fail("the path of the game folder is too long");
    session_set_pictures(a->session, a->pictures);
    pictures_update(a->pictures, session_wants_pictures(a->session), false);
    if (a->art && a->writes_clips) write_clips_now(a);
    return true;
}

void app_close(App *a) {
    audio_shutdown();
    plat_file_finish();
    pictures_close(a->pictures);
    gpu_shutdown();
    text_init(&a->memory.permanent, "", 0);                  // refused, which makes it forget the fonts: they lie in the block that goes now
    letters_free();
    if (a->session) session_destroy(a->session);
    plat_shutdown();                                         // ends the file thread first: it writes into this block
    plat_free(a->block);
    plat_free(a->room_block);
    plat_free(a->sound_block);
    a->block = a->room_block = a->sound_block = NULL;
}

// ---- a frame ----
void app_draw(App *a, float alpha, PlatView view, int width, int height, int16_t cursor_x, int16_t cursor_y, GpuTexture target) {
    const uint64_t start = plat_now_ns();
    session_draw(a->session, alpha, view, width, height, cursor_x, cursor_y, &a->desk, &a->lens);
    if ((a->desk.refused || a->lens.refused) && !a->said_full) {
        a->said_full = true;
        plat_log("qge: the papers and texts are more than one picture has room for, and the last of them are missing");
    }
    const DrawList *lists[3] = {&a->desk};
    uint32_t count = 1;
    if (a->lens.inst_count) lists[count++] = &a->lens;
    if (a->over.inst_count) lists[count++] = &a->over;
    const bool room = a->room && session_has_room(a->session);
    if (room) {
        session_draw_room(a->session, alpha, a->room, a->art, (uint32_t)width, (uint32_t)height);
        draw3d_upload(&(View3D){.list = a->room, .target = target, .w = (uint32_t)width, .h = (uint32_t)height, .scale = room_scale((float)width, (float)height) * pace_scale(&a->pace)}, 1);
    } else if (session_has_room(a->session) && !a->said_no_room) {
        plat_log("qge: this game had no room when it was started. Start it again to see it");
        a->said_no_room = true;
    }
    draw2d_upload(lists, count);
    if (room) draw3d_draw(0);
    gpu_pass_begin(&(GpuPass){.name = "desk", .color = target, .clear = {0, 0, 0, 1}, .keep = room});
    for (uint32_t i = 0; i < count; i++) draw2d_draw(i, (uint32_t)width, (uint32_t)height);
    gpu_pass_end();
    a->busy_ns += plat_now_ns() - start;
}

static void save_and_load(App *a, const PlatInput *in) {
    if (a->save_request >= 0) {
        FileState state = plat_file_poll(a->save_request).state;
        if (state != FILE_PENDING) {
            a->save_request = -1;
            *(state == FILE_DONE ? &a->saved : &a->not_saved) += 1;
            notice(a, state == FILE_DONE ? "Saved" : "The game could not be saved");
        }
    }
    if (a->load_request >= 0) {
        FileResult r = plat_file_poll(a->load_request);
        if (r.state != FILE_PENDING) {
            a->load_request = -1;
            if (r.state != FILE_DONE) {
                notice(a, "There is no saved game");
            } else if (!a->rules.load(a->session, a->save_buffer, (size_t)r.bytes)) {
                notice(a, "The saved game is damaged, or from another version");
            } else {
                notice(a, session_load_note(a->session)[0] ? session_load_note(a->session) : "Loaded");
                new_segment(a, 0);
            }
        }
    }
    if (!a->wanted && !a->finished) a->wanted = in->save ? WANT_SAVE : in->load ? WANT_LOAD : WANT_NOTHING;
    if (a->save_request >= 0 || a->load_request >= 0) return;   // both use one buffer; the key is not forgotten
    if (a->wanted == WANT_SAVE) {
        size_t n = a->rules.save(a->session, a->save_buffer, SESSION_SAVE_BYTES);
        if (n) a->save_request = plat_file_write(a->save_path, a->save_buffer, n);
        if (a->save_request < 0) a->not_saved++, notice(a, "The game could not be saved");
    } else if (a->wanted == WANT_LOAD) {
        a->load_request = plat_file_read(a->save_path, a->save_buffer, SESSION_SAVE_BYTES);
        if (a->load_request < 0) notice(a, "The game could not be loaded");
    }
    a->wanted = WANT_NOTHING;
}

bool app_saving(const App *a) { return a->save_request >= 0 || a->wanted == WANT_SAVE; }

void app_update(App *a, const PlatInput *in) {
    if (a->notice_ns && plat_now_ns() - a->notice_ns >= NOTICE_NS) {
        session_notice(a->session, NULL);
        a->notice_ns = 0;
    }
    save_and_load(a, in);
    if (!a->finished) {
        reload_scenes(a);
        reload_scripts(a);
        reload_words(a);
        if (a->art && room_art_update(a->art)) a->clips_dirty = a->writes_clips;
        reload_clips(a);
    }
    if (a->room) {
        int w, h;
        plat_size(&w, &h);
        const float scale = room_scale((float)w, (float)h);
        const uint32_t need_w = room_side(w, scale), need_h = room_side(h, scale);
        if (need_w > a->room_w || need_h > a->room_h) {      // only ever larger, and in steps, while somebody drags the edge of the window
            if (need_w > a->room_w) a->room_w = need_w;
            if (need_h > a->room_h) a->room_h = need_h;
            draw3d_resize(a->room_w, a->room_h);             // without the memory for it the picture is coarser
        }
    }
    pictures_update(a->pictures, session_wants_pictures(a->session), !a->finished);
    if (a->finished) return;
    if (a->sounds) sounds_update(a->sounds);
    assets_update();
}

typedef struct { char *to; size_t at, cap; } Line;           // cut where it is full
static void say_text(Line *l, const char *text) {
    while (*text && l->at + 1 < l->cap) l->to[l->at++] = *text++;
    l->to[l->at] = 0;
}
static void say_number(Line *l, const char *before, double v, int places, const char *after) {
    char text[24];
    uint32_t at = sizeof text, whole = (uint32_t)(fmin(fmax(v, 0), 4e6) * (places == 2 ? 100 : places == 1 ? 10 : 1) + 0.5);
    text[--at] = 0;
    for (int i = 0; i <= places || whole; i++, whole /= 10) {
        if (i == places && places) text[--at] = '.';
        text[--at] = (char)('0' + whole % 10);
    }
    say_text(l, before), say_text(l, text + at), say_text(l, after);
}

// Half a second is long enough to be read and short enough to belong to what one sees.
static void meter(App *a, const PlatInput *in, uint64_t frame_ns, uint64_t rules_ns, uint64_t picture_ns) {
    const uint64_t now = plat_now_ns();
    if (in->meter && !a->finished) {
        a->meter.shows = (a->meter.shows + 1) % 3;
        gpu_measure(a->meter.shows == 2);
        a->meter.since_ns = 0;
        if (!a->meter.shows) session_notice(a->session, NULL);
    }
    if (!a->meter.shows) return;
    if (!a->meter.since_ns) { a->meter.since_ns = now, a->meter.frame_ns = a->meter.worst_ns = a->meter.rules_ns = a->meter.picture_ns = 0, a->meter.frames = 0; return; }
    a->meter.frame_ns += frame_ns, a->meter.rules_ns += rules_ns, a->meter.picture_ns += picture_ns, a->meter.frames++;
    if (frame_ns > a->meter.worst_ns) a->meter.worst_ns = frame_ns;
    if (now - a->meter.since_ns < 500000000 || a->notice_ns) return;            // "Saved" may be read first
    const double each = 1e-6 / a->meter.frames;
    Line l = {.to = a->meter.line, .cap = sizeof a->meter.line};
    say_number(&l, "", 1e3 / ((double)a->meter.frame_ns * each), 0, " pictures a second, ");
    say_number(&l, "the slowest ", (double)a->meter.worst_ns * 1e-6, 1, " ms. ");
    say_number(&l, "Rules ", (double)a->meter.rules_ns * each, 2, " ms, ");
    say_number(&l, "making the picture ", (double)a->meter.picture_ns * each, 2, " ms, ");
    say_number(&l, "", gpu_draw_count(), 0, " draws");
    if (a->room && session_has_room(a->session)) {
        const Seen3DCount n = draw3d_seen(0);
        say_number(&l, "\n", n.seen, 0, " of "), say_number(&l, "", n.items, 0, " things seen, "), say_number(&l, "", n.shadows, 0, " throw shadows, ");
        say_number(&l, "", (double)n.lamps, 1, " lamps for a pixel");
        if (pace_scale(&a->pace) < 1) say_number(&l, ", drawn at ", (double)pace_scale(&a->pace) * 100, 0, "% of the size to keep up");
    }
    const char *names[16];
    float ms[16];
    const uint32_t parts = gpu_timings(names, ms, 16);
    for (uint32_t i = 0; i < parts; i++) say_text(&l, i ? ", " : "\nGraphics card, in ms: "), say_text(&l, names[i]), say_number(&l, " ", (double)ms[i], 2, "");
    if (parts) say_text(&l, ". All is slower meanwhile");
    session_notice(a->session, a->meter.line);
    a->meter.since_ns = 0;
}

static bool draw_frame(App *a, float alpha, const InputFrame *in) {
    uint32_t w, h;
    if (!gpu_begin(&w, &h)) return false;                    // minimised
    app_draw(a, alpha, plat_view((int)w, (int)h), (int)w, (int)h, in->cursor_x, in->cursor_y, (GpuTexture){0});
    gpu_end();
    return true;
}

// The driver of a graphics card takes one to three seconds to wake up, and nothing makes that shorter. Until then there is no
// window rather than a black one. What can wait, waits until the picture is there: opening the speakers takes 0.1 to 0.4 s.
static void show_window(App *a) {
    const InputFrame nobody = {0};
    draw_frame(a, 1, &nobody);
    plat_place_window(0, 0, false);
    app_splash_end();
    draw_frame(a, 1, &nobody);                               // some systems throw away what was drawn into a hidden window
    if (audio_init(true)) app_open_sounds(a);
}

float app_tick(App *a, uint64_t elapsed_ns, const InputFrame *polled) {
    const uint64_t start = plat_now_ns();
    input_add(&a->input, polled);                            // frames and ticks do not line up
    sim_clock_add(&a->clock, elapsed_ns);
    while (sim_clock_tick(&a->clock, session_pace(a->session))) {
        InputFrame frame = input_take(&a->input, a->ticks++);
        if (a->rules.step(a->session, &frame) && a->record_path) replay_tick(&a->replay, &a->rules, &frame);
    }
    a->busy_ns = plat_now_ns() - start;
    return sim_clock_alpha(&a->clock);
}

uint64_t app_pace(App *a, uint64_t passed_ns) {
    const float refreshes = plat_refreshes();
    if (a->room && session_has_room(a->session)) pace_quality(&a->pace, passed_ns, a->busy_ns, refreshes);
    return pace_time(&a->pace, passed_ns, refreshes);
}

void app_hear(App *a) {
    if (a->sounds) sounds_hear(a->sounds, a->session);
}

static void play(App *a) {
    show_window(a);
    uint64_t last = plat_now_ns();
    for (;;) {
        gpu_await();                                         // first, so that nothing the player does waits for the screen a second time
        PlatInput in = plat_poll();
        if (in.quit) {
            for (in.save = in.load = false; app_saving(a); plat_sleep_ns(1000000)) app_update(a, &in);
            return;
        }
        uint64_t now = plat_now_ns();
        app_update(a, &in);
        const uint64_t passed = now - last, rules = plat_now_ns();
        const float alpha = app_tick(a, app_pace(a, passed), &in.frame);
        last = now;
        const uint64_t picture = plat_now_ns();
        app_hear(a);
        plat_rumble(session_rumble(a->session));

        memory_next_frame(&a->memory);
        if (!draw_frame(a, alpha, &in.frame)) plat_sleep_ns(10000000);
        meter(a, &in, passed, picture - rules, plat_now_ns() - picture);
    }
}

// ---- the command line ----
static int stop(const char *what) {
    plat_log(what);
    plat_log(app_error());
    return 1;
}

static void keep_value(const TextLine *l, const char *key, char *to, size_t cap) {
    if (!text_is(l->key, l->key_bytes, key) || !l->value_bytes || l->value_bytes >= cap) return;
    memcpy(to, l->value, l->value_bytes);
    to[l->value_bytes] = 0;
}
bool app_window(const char *text, size_t bytes, int window[2]) {
    float side[2];
    const char *at = text, *end = text + bytes;
    for (int i = 0; i < 2; i++)
        if (!text_number(&at, end, &side[i]) || side[i] != floorf(side[i]) || side[i] < (i ? 240 : 320) || side[i] > (i ? 4320 : 7680)) return false;
    while (at < end && *at == ' ') at++;
    if (at < end) return false;
    window[0] = (int)side[0], window[1] = (int)side[1];
    return true;
}
bool app_saved_games(const char *text, size_t bytes, int *count) {
    if (bytes != 1 || text[0] < '1' || text[0] > '3') return false;
    *count = text[0] - '0';
    return true;
}
void app_about(const char *folder, GameAbout *out) {
    static char text[64 * 1024];                             // more than a person writes there
    char path[1024], name[sizeof out->title] = "";
    size_t end = strlen(folder);
    while (end && (folder[end - 1] == '/' || folder[end - 1] == '\\')) end--;
    size_t first = end;
    while (first && folder[first - 1] != '/' && folder[first - 1] != '\\') first--;
    const bool says_nothing = end - first == 0 || end - first >= sizeof name || memcmp(folder + first, "..", end - first < 2 ? end - first : 2) == 0;       // qge run .
    *out = (GameAbout){.version = "1.0", .language = "English", .window = {1600, 900}, .saved_games = 3};
    if (says_nothing) memcpy(name, "QGE", 4);
    else memcpy(name, folder + first, end - first);
    const int64_t size = join(path, sizeof path, folder, "/", "project.qge") ? plat_read_file(path, text, sizeof text) : -1;
    const char *at = text;
    for (TextLine l = {0}; size > 0 && text_line(&at, text + size, &l);) {
        if (!l.key) continue;
        keep_value(&l, "name", name, sizeof name);
        keep_value(&l, "title", out->title, sizeof out->title);
        keep_value(&l, "maker", out->maker, sizeof out->maker);
        keep_value(&l, "version", out->version, sizeof out->version);
        keep_value(&l, "icon", out->icon, sizeof out->icon);
        keep_value(&l, "language", out->language, sizeof out->language);
        keep_value(&l, "save_folder", out->save_folder, sizeof out->save_folder);
        if (text_is(l.key, l.key_bytes, "window")) app_window(l.value, l.value_bytes, out->window);
        if (text_is(l.key, l.key_bytes, "saved_games")) app_saved_games(l.value, l.value_bytes, &out->saved_games);
    }
    if (!out->title[0]) memcpy(out->title, name, sizeof name);
}

void app_file_name(const char *title, char *out, size_t cap) {
    static const char *const TAKEN[] = {"con", "prn", "aux", "nul"};                          // Windows opens devices with these, also with an ending behind them
    size_t n = 0;
    assert(strlen(title) + 8 <= cap);
    for (const char *c = title; *c; c++) {
        const bool bad = (uint8_t)*c < 32 || *c == 127 || strchr("<>:\"/\\|?*", *c);
        if (!bad && !(*c == ' ' && (n == 0 || out[n - 1] == ' '))) out[n++] = *c;               // "Papers: Please" and "A / B" stay readable
    }
    while (n && (out[n - 1] == ' ' || out[n - 1] == '.')) n--;                                // Windows drops them, and then does not find the file
    out[n] = 0;
    const size_t stem = strcspn(out, ".");
    bool taken = false;
    char low[5] = "";
    for (size_t i = 0; i < stem && stem <= 4; i++) low[i] = (char)(out[i] >= 'A' && out[i] <= 'Z' ? out[i] + 32 : out[i]);
    for (size_t i = 0; i < sizeof TAKEN / sizeof *TAKEN; i++) taken |= strcmp(low, TAKEN[i]) == 0;
    taken |= stem == 4 && (memcmp(low, "com", 3) == 0 || memcmp(low, "lpt", 3) == 0) && low[3] >= '0' && low[3] <= '9';
    if (n == 0) memcpy(out, "Game", 5);
    else if (taken) memmove(out + 1, out, n + 1), out[0] = '_';
}

void app_save_names(const GameAbout *about, char maker[136], char folder[136]) {
    maker[0] = 0;
    if (about->maker[0]) app_file_name(about->maker, maker, 136);
    app_file_name(about->save_folder[0] ? about->save_folder : about->title, folder, 136);
}

static int run_game(const char *folder, const char *record, const char *language) {
    static App a;
    GameAbout about;
    app_about(folder, &about);
    if (!plat_init(PLAT_SDL3, about.title, about.window[0], about.window[1], true)) {        // hidden: show_window
        fail(plat_error());
        return stop("qge: cannot open a window");
    }
    app_splash(about.title, about.maker);
    if (!app_open(&a, folder)) return stop("qge: cannot load the game");
    a.writes_clips = true;
    if (!app_open_graphics(&a, GPU_SDL3, plat_window())) return stop("qge: cannot start the graphics");
    gpu_seal();
    if (language && !app_language(&a, language)) return stop("qge: cannot speak this language");
    if (!join(a.save_path, sizeof a.save_path, plat_save_folder(), "save.qgs", "")) return stop("qge: no place for saved games");

    uint64_t seed = plat_random_seed();
    session_start(a.session, seed);                          // a script error shows on the screen
    if (record) {
        a.replay_buffer = arena_push(&a.memory.level, REPLAY_BYTES, 16);
        if (a.replay_buffer) {
            a.record_path = record;
            replay_begin(&a.replay, a.replay_buffer, REPLAY_BYTES);
            new_segment(&a, seed);
        }
    }
    play(&a);
    int code = 0;
    if (a.record_path) {
        size_t n = replay_end(&a.replay, &a.rules);
        if (!n || !plat_write_file(record, a.replay_buffer, n)) {
            fail("the recording was too long or the file cannot be written");
            code = stop("qge: no replay was written");
        }
    }
    app_close(&a);
    return code;
}

// `qge run <folder> --ticks <n>`: the game without a window, as fast as it goes, for ./check portable. Everything is loaded as
// for a player; the last tick is drawn too, if there is a graphics card. The same game gives the same line every time.
static char *put_hex(char *to, uint64_t value) {
    for (int i = 60; i >= 0; i -= 4) *to++ = "0123456789abcdef"[value >> i & 15];
    *to = 0;
    return to;
}
static int run_ticks(const char *folder, uint32_t ticks) {
    enum { W = 1280, H = 720 };
    static App a;
    if (!plat_init(PLAT_NULL, "QGE", W, H, true)) return stop("qge: cannot start");
    if (!app_open(&a, folder)) return stop("qge: cannot load the game");
    bool draws = gpu_init(GPU_OFFSCREEN, NULL, "");
    gpu_shutdown();
    if (!app_open_graphics(&a, draws ? GPU_OFFSCREEN : GPU_NULL, NULL)) return stop("qge: cannot start the graphics");
    gpu_seal();
    audio_init(false);
    app_open_sounds(&a);
    session_start(a.session, 1);
    for (uint32_t i = 0; i < ticks; i++) a.rules.step(a.session, &(InputFrame){.tick = i, .cursor_x = W / 2, .cursor_y = H / 2});
    bool ok = !*session_error(a.session);
    if (!ok) fail(session_error(a.session));

    char line[128] = "the game is at ", *end = put_hex(line + strlen(line), sim_hash(&a.rules));
    uint8_t *pixels = arena_push(&a.memory.level, W * H * 4, 16);
    if (!draws || !pixels) {
        memcpy(end, ", no graphics card", sizeof ", no graphics card");
    } else {
        gpu_frame_size(W, H);
        ok = ok && gpu_begin(NULL, NULL);
        if (ok) app_draw(&a, 1, plat_view(W, H), W, H, W / 2, H / 2, (GpuTexture){0});
        if (ok) gpu_end();
        ok = ok && gpu_readback((GpuTexture){0}, pixels, W * H * 4);
        memcpy(end, ", its picture is ", sizeof ", its picture is ");
        put_hex(end + strlen(end), hash_bytes(HASH_START, pixels, W * H * 4));
    }
    if (!a.sounds || sounds_count(a.sounds) == 0) ok = fail("there are no sounds");
    if (ok) plat_log(line);
    int code = ok ? 0 : stop("qge: the game stopped");
    app_close(&a);
    return code;
}

static int check_replay(const char *folder, const char *file) {
    static App a;
    if (!plat_init(PLAT_NULL, "QGE", 1920, 1080, true)) return stop("qge: cannot start");
    if (!app_open(&a, folder)) return stop("qge: cannot load the game");
    void *bytes = arena_push(&a.memory.level, REPLAY_BYTES, 16);
    int64_t n = bytes ? plat_read_file(file, bytes, REPLAY_BYTES) : -1;
    if (n < 0) {
        fail("cannot read the replay");
        return stop("qge: no replay");
    }
    ReplayResult r = replay_verify(bytes, (size_t)n, &a.rules);
    plat_log(r.ok ? "the replay gives the same game" : "the replay gives a DIFFERENT game");
    if (!r.ok) plat_log(r.message);
    app_close(&a);
    return r.ok ? 0 : 1;
}

int app_main(int argc, char **argv) {
    if (argc == 3 && strcmp(argv[1], "run") == 0) return run_game(argv[2], NULL, NULL);
    if (argc == 5 && strcmp(argv[1], "run") == 0 && strcmp(argv[3], "--ticks") == 0) {
        uint32_t ticks = 0;
        for (const char *c = argv[4]; *c >= '0' && *c <= '9' && ticks < 10000000; c++) ticks = ticks * 10 + (uint32_t)(*c - '0');
        return run_ticks(argv[2], ticks);
    }
    if (argc == 5 && strcmp(argv[1], "run") == 0 && strcmp(argv[3], "--record") == 0) return run_game(argv[2], argv[4], NULL);
    if (argc == 5 && strcmp(argv[1], "run") == 0 && strcmp(argv[3], "--language") == 0) return run_game(argv[2], NULL, argv[4]);
    if (argc == 4 && strcmp(argv[1], "replay") == 0) return check_replay(argv[2], argv[3]);
    plat_log("usage: qge [edit [<folder>]]\n       qge run <folder> [--record <file>]\n       qge run <folder> [--language <de>]\n       qge replay <folder> <file>\n       qge cook <assets folder> <output folder>");
    return 2;
}
