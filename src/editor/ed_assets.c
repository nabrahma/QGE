// What the project has in assets/: models, images and sounds. `qge cook` turns them into what the engine reads, in a process of its
// own, so that nobody waits for a large model. Here we only look, now and then, whether a file in there is another one than before,
// and pass on what the cook tool had to say. What it made is found by room_art_update and sounds_update by themselves.
// The sounds of the project live here as well: a bank belongs to one project, and the mixer starts anew with each of them.
#include "editor/ed.h"
#include <string.h>

// Behind the assets the files that hold text: when it needs other Chinese or Japanese letters than before, the cook tool makes them.
static const char *const FOLDERS[] = {"assets/models", "assets/images", "assets/sounds", "languages", "documents", "scenes", "."};
static const char *const ENDINGS[] = {"", "", "", ".txt", ".doc", ".scene", ".lua"};
enum { FOLDER_COUNT = sizeof FOLDERS / sizeof *FOLDERS, ASSET_FOLDERS = 3 };
_Static_assert((int)FOLDER_COUNT == (int)LOOK_FOLDERS, "Assets.ends has one for each");
static const float LOOK_AGAIN = 1.5f, SAY_AFTER = 0.4f, TRY_AGAIN = 10;    // seconds

// ---- is something new? ----
// One number for the names, sizes and times of all files. The file thread asks the disk, a few files per frame.
static void begin_look(Editor *e) {
    Assets *a = &e->assets;
    size_t used = 0;
    for (int k = 0; k < FOLDER_COUNT; k++) {
        char folder[ED_PATH];
        ed_full_path(e, FOLDERS[k], folder);
        const int64_t bytes = folder[0] ? plat_list_files(folder, ENDINGS[k], a->names + used, sizeof a->names - used) : -1;
        used += bytes > 0 ? (size_t)bytes : 0;             // a folder that is not there has no files
        a->ends[k] = (uint32_t)used;
    }
    a->names[used] = 0;
    a->at = a->asked = 0;
    a->sum = hash_bytes(HASH_START, a->names, a->ends[ASSET_FOLDERS - 1]);
    a->texts = hash_bytes(HASH_START, a->names, used);
    a->looking = true;
}

static bool look(Editor *e) {                              // true: once through all of them
    Assets *a = &e->assets;
    if (!a->looking) {
        if ((a->wait -= e->seconds) > 0) return false;
        begin_look(e);
    }
    for (; a->answered < a->asked; a->answered++) {
        const FileResult r = plat_file_poll(a->requests[a->answered]);
        if (r.state == FILE_PENDING) return false;
        if (r.state == FILE_FREE) return a->looking = false;                     // somebody else ended all requests: again from the start
        const uint64_t what[2] = {r.state == FILE_DONE ? (uint64_t)r.bytes : 0, r.mtime_ns};
        uint64_t *sum = a->of_text[a->answered] ? &a->texts : &a->sum;
        *sum = hash_bytes(*sum, what, sizeof what);
    }
    a->asked = a->answered = 0;
    while (a->asked < ASKED_AT_ONCE && a->names[a->at]) {
        char *name = a->names + a->at, *end = strchr(name, '\n'), path[PATH_IN], full[ED_PATH] = "";
        int k = 0;
        while (a->at >= a->ends[k]) k++;
        *end = 0;
        if (ed_join(path, sizeof path, FOLDERS[k], "/", name)) ed_full_path(e, path, full);
        *end = '\n';
        const int32_t request = full[0] ? plat_file_stat(full) : -1;
        if (request < 0 && full[0]) return false;          // the queue is full: the rest later
        if (request >= 0) a->of_text[a->asked] = k >= ASSET_FOLDERS, a->requests[a->asked++] = request;
        a->at = (uint32_t)(end + 1 - a->names);
    }
    if (a->asked) return false;
    a->looking = false;
    a->wait = LOOK_AGAIN;
    if (a->texts != a->texts_read) a->texts_read = a->texts, a->wants_letters = letters_wanted(e->folder, &a->letters);
    a->sum = hash_bytes(a->sum, &a->letters, sizeof a->letters);
    return true;
}

// ---- cooking ----
static void cook(Editor *e) {
    Assets *a = &e->assets;
    char from[ED_PATH], to[ED_PATH];
    ed_full_path(e, "assets", from);
    ed_full_path(e, ".qge/cooked", to);
    const char *const words[] = {e->program, "cook", from, to, NULL};
    if (!from[0] || !to[0] || (!plat_is_folder(from) && !a->wants_letters)) { a->cooked = a->sum; return; }
    if (!plat_run(words)) {
        if (plat_run_poll(NULL, NULL, 0) == RUN_BUSY) return;                    // somebody else's program: later
        a->cooked = a->sum;
        ed_say(e, SAY_BAD, "The files in assets were not looked at: %s", plat_error());
        return;
    }
    a->cooking = a->sum;
    a->running = true;
    a->ran_for = 0;
    a->said = false;
    ed_copy(a->folder, sizeof a->folder, e->folder);
}

static bool about_a_file(const char *text) {
    for (int k = 0; k < ASSET_FOLDERS; k++) {
        const char *folder = FOLDERS[k] + sizeof "assets/" - 1;
        const size_t n = strlen(folder);
        if (strncmp(text, folder, n) == 0 && text[n] == '/') return true;
    }
    return false;
}

static void load_letters(Editor *e) {
    const char *why = letters_load(e->folder);
    if (why) ed_say(e, SAY_BAD, "Texts in Chinese and Japanese show boxes: %s", why);
}

// Its lines: "cooked models/x, 12 bytes" for what is new, "ERROR models/x.glb: why", "WARNING ...", and the numbers at the end.
static void hear(Editor *e, int code) {
    Assets *a = &e->assets;
    char one[PATH_IN] = "", bad[MESSAGE_BYTES] = "", text[MESSAGE_BYTES];
    uint32_t made = 0, wrong = 0;
    bool again = false;
    const char *last = "";
    for (char *at = a->output, *end; *at; at = end) {
        end = at + strcspn(at, "\r\n");
        while (*end == '\r' || *end == '\n') *end++ = 0;
        if (*at) last = at;
        const char *comma = strchr(at, ',');
        if (strncmp(at, "ERROR ", 6) == 0) {
            const bool file = about_a_file(at + 6);        // or about all of them: another program holds the folder, or the disk is full
            const bool letters = strncmp(at + 6, "letters: ", 9) == 0;
            again |= !file && !letters;
            ed_text(text, sizeof text, "%s%s", letters ? "" : file ? "assets/" : "The files in assets are not ready: ", at + 6 + (letters ? 9 : 0));
            ed_say(e, SAY_BAD, "%s", text);
            if (!wrong++) ed_copy(bad, sizeof bad, text);
        } else if (strncmp(at, "WARNING letters: ", 17) == 0) ed_say(e, SAY_NOTE, "%s", at + 17);
        else if (strncmp(at, "cooked letters,", 15) == 0 || strncmp(at, "removed letters,", 16) == 0) load_letters(e);
        else if (strncmp(at, "WARNING ", 8) == 0) ed_say(e, SAY_NOTE, "assets/%s", at + 8);
        else if (strncmp(at, "cooked ", 7) == 0 && comma && comma > at + 7 && !(at[7] >= '0' && at[7] <= '9')) {
            ed_text(one, sizeof one, "%.*s", (int)(comma - at - 7), at + 7);
            made++;
        }
    }
    if (code != 0 && !wrong) {
        ed_say(e, SAY_BAD, "The files in assets cannot be used: %s", *last ? last : "the cook tool did not say why");
        wrong = 1, ed_copy(bad, sizeof bad, "The files in assets cannot be used. Messages says why");
    }
    if (again) a->cooked = 0, a->wait = TRY_AGAIN;
    if (wrong) ed_status(e, SAY_BAD, bad);
    else if (made) {
        if (made == 1) ed_text(text, sizeof text, "%s is ready", one);
        else ed_text(text, sizeof text, "%u files of assets are ready", made);
        ed_status(e, SAY_GOOD, text);
        ed_say(e, SAY_GOOD, "%s", text);
    }
}

void ed_assets_frame(Editor *e) {
    Assets *a = &e->assets;
    if (a->running) {
        int code = 1;
        a->ran_for += e->seconds;
        const RunState state = plat_run_poll(&code, a->output, sizeof a->output);
        const bool mine = e->has_project && strcmp(a->folder, e->folder) == 0;   // another project may have been opened since
        if (state == RUN_BUSY) {
            if (mine && !a->said && a->ran_for > SAY_AFTER) a->said = true, ed_status(e, SAY_NOTE, "Preparing the files in assets...");
            return;
        }
        a->running = false;
        if (mine) a->cooked = a->cooking;
        if (mine && state == RUN_DONE) hear(e, code);
        e->awake = 3;
    }
    if (!e->has_project || !e->program[0] || !look(e)) return;
    // A file that is being written changes from one look to the next: wait until it stands still. The first time nobody waits.
    const bool still = a->sum == a->last || !a->cooked;
    a->last = a->sum;
    if (still && a->sum != a->cooked && e->export.step != EXPORT_RUNS) cook(e);          // the export asks for the end of its program itself
}

float ed_assets_rest(const Editor *e) {
    const Assets *a = &e->assets;
    if (a->running) return 0.05f;
    if (!e->has_project || !e->program[0]) return 1e6f;
    return a->looking ? 0.1f : a->wait;
}

// ---- sounds ----
static Editor *listener;                                   // the bank has no place for a context
static void on_log(const char *text) {
    if (!listener) return;
    text += strncmp(text, "qge: ", 5) == 0 ? 5 : 0;
    if (strncmp(text, "there is no room for the new", 28) == 0) listener->assets.sounds_full = true;              // see ed_sounds_frame
    else ed_say(listener, SAY_NOTE, "%s", text);
}

static void close_sounds(Editor *e) {
    if (!e->assets.sound_block) return;
    audio_shutdown();                                      // before the memory that it plays from goes
    plat_file_finish();                                    // the file thread may be reading into it
    plat_free(e->assets.sound_block);
    e->assets.sound_block = NULL;
    e->assets.sounds = NULL;
}

static void open_sounds(Editor *e) {
    Assets *a = &e->assets;
    close_sounds(e);
    a->sounds_full = false;
    if (e->hears == HEARS_NOTHING || !audio_init(e->hears == HEARS_SPEAKERS)) return;
    const size_t bytes = sounds_bytes(e->folder);
    a->sound_block = plat_allocate(bytes);
    if (!a->sound_block) {
        audio_shutdown();
        ed_say(e, SAY_BAD, "There is not enough memory for the sounds of this project");
        return;
    }
    Arena all = arena_make(a->sound_block, bytes);
    listener = e;
    a->sounds = sounds_open(&all, e->folder, on_log);
}

// Once per frame. session: the game that is heard now, NULL = nobody, and the music ends.
void ed_sounds_frame(Editor *e, Session *session) {
    Assets *a = &e->assets;
    if (a->sounds_full && !e->play.on) open_sounds(e);     // a large new file: all of them anew, while nobody listens
    if (!a->sounds) {
        uint32_t names[16];
        if (session) session_take_sounds(session, names, 16);                    // or the next bank would play old ones
        return;
    }
    sounds_update(a->sounds);
    sounds_hear(a->sounds, session);
}

// ---- of a project ----
void ed_assets_open(Editor *e) {
    Assets *a = &e->assets;
    a->looking = false;
    a->asked = a->answered = 0;
    a->wait = 0;
    a->cooked = a->last = a->texts_read = 0;
    load_letters(e);
    open_sounds(e);
}

void ed_assets_close(Editor *e) {
    close_sounds(e);
    letters_load("");
    if (e->assets.looking) plat_file_finish();             // nobody wants the answers any more
    e->assets.looking = false;
    e->assets.asked = e->assets.answered = 0;
}
