// `qge art`: runs the scripts in art/ and writes what they draw into assets/images. The scripts are the source, the images are what the
// game loads. A person may take over an image at any time, so nothing that somebody else wrote is ever replaced.
#include "agent/inner.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

enum { FILES = 256, FILE_BYTES = 512 * 1024, MADE_BYTES = 256 * 1024, MODELS = 16 };
static struct {
    const Options *o;
    ArtFile  files[FILES];
    uint32_t count;
    char     names[32 * 1024], images[128 * 1024];
    Blob     models[MODELS];
    char     model_names[MODELS][64];
    uint32_t model_count;
    uint32_t written, same, left, pictures;
} D;

bool cook_files(const char *from, const char *to, bool plain, const char *shown) {
    enum { SAID = 256 * 1024 };
    const char *const words[] = {plat_exe_path(), "cook", from, to, plain ? "plain" : NULL, NULL};
    const uint32_t before = mistakes();
    int code = 1;
    char *said = malloc(SAID);
    if (!said || !plat_make_folder(to) || !plat_run(words)) { mistake("%s was not looked at: %s", shown, plat_error()); free(said); return false; }
    while (plat_run_poll(&code, said, SAID) == RUN_BUSY) plat_sleep_ns(2000000);
    for (char *at = said, *end; *at; at = end) {
        end = at + strcspn(at, "\r\n");
        while (*end == '\r' || *end == '\n') *end++ = 0;
        const bool alone = strncmp(at, "ERROR for 30 seconds ", 21) == 0 || strncmp(at, "ERROR letters: ", 15) == 0;      // not about a file in there
        if (strncmp(at, "ERROR ", 6) == 0) mistake("%s%s%s", alone ? "" : shown, alone ? "" : "/", at + 6);
        else if (strncmp(at, "WARNING letters: ", 17) == 0) warning("%s", at + 17);
        else if (strncmp(at, "WARNING ", 8) == 0) warning("%s/%s", shown, at + 8);
    }
    if (code != 0 && mistakes() == before) mistake("%s cannot be used, and nobody says why", shown);
    free(said);
    return code == 0;
}

static const void *give_model(void *context, const char *name) {
    (void)context;
    for (uint32_t i = 0; i < D.model_count; i++) if (strcmp(D.model_names[i], name) == 0) return D.models[i].content;
    if (D.model_count == MODELS || strlen(name) >= sizeof D.model_names[0] || strpbrk(name, "/\\")) return NULL;
    if (!blob_read(path_join(path_join(D.o->folder, "/.qge/art/models/", name).text, ".blob", "").text, BLOB_MODEL, &D.models[D.model_count])) return NULL;
    memcpy(D.model_names[D.model_count], name, strlen(name) + 1);
    return D.models[D.model_count++].content;
}
static void on_warning(void *context, const char *text) { (void)context; warning("%s", text); }

static bool read_scripts(void) {
    const Path folder = path_join(D.o->folder, "/art", "");
    if (plat_list_files(folder.text, ".lua", D.names, sizeof D.names) <= 0) return false;
    for (char *at = D.names, *end; (end = strchr(at, '\n')) != NULL && D.count < FILES; at = end + 1) {
        *end = 0;
        char *text = malloc(FILE_BYTES);
        const int64_t bytes = text ? plat_read_file(path_join(folder.text, "/", at).text, text, FILE_BYTES) : -1;
        if (bytes < 0) { mistake("art/%s: it cannot be read, or is larger than %d KB", at, FILE_BYTES / 1024); free(text); continue; }
        if (is_wide(at, text, (size_t)bytes)) { free(text); continue; }
        D.files[D.count++] = (ArtFile){at, text, (size_t)bytes};
    }
    return D.count > 0;
}

// ---- who wrote a file last? ----
// .qge/art.txt has "<hash> <file>" for each file that a command wrote. It stays on this computer; in another one a file counts as somebody else's.
static struct { char text[MADE_BYTES]; size_t bytes; } M;
void made_open(const char *folder) {
    const int64_t bytes = plat_read_file(path_join(folder, "/.qge/art.txt", "").text, M.text, sizeof M.text - 1);
    M.bytes = bytes > 0 ? (size_t)bytes : 0;
    M.text[M.bytes] = 0;
}
void made_save(const char *folder) {
    if (plat_make_folder(path_join(folder, "/.qge", "").text)) plat_write_file(path_join(folder, "/.qge/art.txt", "").text, M.text, M.bytes);
}
static char *made_line(const char *file) {
    const size_t n = strlen(file);
    for (char *at = M.text, *end; (end = strchr(at, '\n')) != NULL; at = end + 1)
        if ((size_t)(end - at) == 17 + n && memcmp(at + 17, file, n) == 0) return at;
    return NULL;
}
void made_forget(const char *file) {
    char *line = made_line(file);
    if (!line) return;
    char *next = strchr(line, '\n') + 1;
    memmove(line, next, strlen(next) + 1);
    M.bytes = strlen(M.text);
}
void made_note(const char *file, const void *content, size_t bytes) {
    made_forget(file);
    const int n = snprintf(M.text + M.bytes, MADE_BYTES - M.bytes, "%016llx %s\n", (unsigned long long)hash_bytes(HASH_START, content, bytes), file);
    if (n > 0 && (size_t)n < MADE_BYTES - M.bytes) M.bytes += (size_t)n;
    else M.text[M.bytes] = 0;
}
bool made_ours(const char *file, const void *content, size_t bytes) {
    char hash[24];
    const char *line = made_line(file);
    snprintf(hash, sizeof hash, "%016llx", (unsigned long long)hash_bytes(HASH_START, content, bytes));
    return line && memcmp(line, hash, 16) == 0;
}

void *read_all(const char *path, size_t *bytes) {
    const int64_t n = plat_file_size(path);
    void *file = n > 0 ? malloc((size_t)n) : NULL;
    if (file && plat_read_file(path, file, (size_t)n) != n) { free(file); return NULL; }
    *bytes = file ? (size_t)n : 0;
    return file;
}

// The same image with another grid, hero.png or hero@4x1.png beside hero@8x1.png: two files for one name. hero.sketch.png is another
// image. What `qge art` did not make goes to the recycle bin, for only a person can make it again.
static bool clear_others(const char *folder, const char *name, const char *file) {
    const size_t n = strlen(name);
    bool clear = true;
    for (const char *at = D.images, *end; (end = strchr(at, '\n')) != NULL; at = end + 1) {
        char other[256];
        if ((size_t)(art_name_end(at, end, true) - at) != n || memcmp(at, name, n) != 0 || (size_t)(end - at) >= sizeof other) continue;
        snprintf(other, sizeof other, "%.*s", (int)(end - at), at);
        if (strcmp(other, file) == 0) continue;
        const Path path = path_join(folder, "/", other);
        size_t bytes;
        void *old = read_all(path.text, &bytes);
        if (!old) continue;
        const bool ours = made_ours(other, old, bytes);
        if (D.o->compare || !(ours || D.o->again)) {
            mistake("assets/images/%s is there too, and would be the same image as %s. %s", other, file, D.o->compare ? "`qge art` takes it away if it made it" : "`qge art` did not make it: take one of the two away");
            clear = false;
        } else if (ours ? plat_delete(path.text) : plat_remove(path.text)) {
            made_forget(other);
            say("  %s is %s, the image has another grid now", other, ours || !plat_has_recycle_bin() ? "gone" : "in the recycle bin");
        }
        free(old);
    }
    return clear;
}

static void write_picture(const char *folder, const ArtPicture *p) {
    char file[128];
    if (p->columns * p->rows > 1) snprintf(file, sizeof file, "%s@%ux%u.png", p->name, p->columns, p->rows);
    else snprintf(file, sizeof file, "%s.png", p->name);
    const uint32_t w = p->w * p->columns, h = p->h * p->rows;
    uint8_t *png = malloc(png_image_room(w, h));
    if (!png) { mistake("not enough memory for %s", file); return; }
    const size_t bytes = png_image((const uint8_t *)p->rgba, w, h, png);
    const Path path = path_join(folder, "/", file);
    size_t old_bytes = 0;
    void *old = read_all(path.text, &old_bytes);
    if (!clear_others(folder, p->name, file)) {
    } else if (old && old_bytes == bytes && memcmp(old, png, bytes) == 0) {
        D.same++;
        made_note(file, png, bytes);
    } else if (D.o->compare) {
        mistake("assets/images/%s is %s what art/ draws. Call `qge art`", file, old ? "not" : "not there, and is");
    } else if (old && !made_ours(file, old, old_bytes) && !D.o->again) {
        D.left++;
        warning("assets/images/%s is not what `qge art` last wrote here, so somebody may have painted in it, and it stays as it is. `qge art --only %s --again` draws it again", file, p->name);
    } else if (!plat_write_file(path.text, png, bytes)) {
        mistake("assets/images/%s: %s", file, plat_error());
    } else {
        made_note(file, png, bytes);
        D.written++;
        char many[64] = "";
        if (p->columns * p->rows > 1) snprintf(many, sizeof many, ", %u pictures%s", p->columns * p->rows, p->rows > 1 ? " in rows" : "");
        say("  assets/images/%s, %u x %u%s%s", file, p->w, p->h, many, p->loop ? ", a loop" : "");
    }
    free(old);
    free(png);
}

int art_command(const Options *o) {
    static ArtHost host;
    static Style style;
    static char kit[64 * 1024];
    memset(&D, 0, sizeof D);
    D.o = o;
    int code = 1;
    if (!read_scripts()) {
        if (mistakes()) return end_fail("nothing was drawn");
        return wrong_use("there is no script in art/. `qge help art` shows how to write one");
    }
    const Path images = path_join(o->folder, "/assets/images", "");
    const int64_t kit_bytes = plat_read_file("pack:/kit/art.lua", kit, sizeof kit);
    made_open(o->folder);
    if (plat_list_files(images.text, ".png", D.images, sizeof D.images) < 0) D.images[0] = 0;
    const bool models = plat_is_folder(path_join(o->folder, "/art/models", "").text);
    const bool fine = style_read(o->folder, &style) && (!models || cook_files(path_join(o->folder, "/art", "").text, path_join(o->folder, "/.qge/art", "").text, true, "art"));
    Art *a = NULL;
    if (!fine) end_fail("nothing was drawn");
    else if (kit_bytes < 0 || (!o->compare && !plat_make_folder(images.text))) mistake("%s", plat_error()), end_fail("nothing was drawn");
    else {
        host = (ArtHost){.model = give_model, .warn = on_warning, .kit = kit, .kit_bytes = (size_t)kit_bytes, .palette = style.palette, .pixels = style.pixels};
        memcpy(host.outline, style.outline, sizeof host.outline), memcpy(host.light, style.light, sizeof host.light);
        a = art_open(&host, D.files, D.count);
        if (!a) mistake("not enough memory"), end_fail("nothing was drawn");
    }
    if (a) {
        Nearest near;
        bool found = !o->only;
        if (o->only) nearest_start(&near, o->only, strlen(o->only));
        for (uint32_t f = 0; f < D.count; f++) {
            const int32_t n = art_read(a, f);
            if (n < 0) { mistake("%s", art_error(a)); continue; }
            for (int32_t i = 0; i < n; i++) {
                ArtPicture p;
                const char *name = art_name(a, (uint32_t)i);
                if (o->only) nearest_try(&near, name, strlen(name));
                if (o->only && strcmp(o->only, name) != 0) continue;
                found = true;
                D.pictures++;
                if (art_picture(a, (uint32_t)i, &p)) write_picture(images.text, &p);
                else mistake("%s", art_error(a));
            }
        }
        const char *meant = o->only ? nearest_found(&near) : NULL;
        if (!o->compare && D.pictures) made_save(o->folder);
        // The game and its pictures see what was drawn at once, and nobody looks at an old one.
        if (D.written && !mistakes()) cook_files(path_join(o->folder, "/assets", "").text, path_join(o->folder, "/.qge/cooked", "").text, false, "assets");
        if (!found && !mistakes()) code = wrong_use("--only %s: no script draws that%s%s%s", o->only, meant ? ". Did you mean " : "", meant ? meant : "", meant ? "?" : "");
        else if (mistakes()) end_fail("%u of %u images are fine", D.written + D.same, D.pictures);
        else if (o->compare) code = end_ok("all %u images are what art/ draws", D.pictures);
        else code = end_ok("%u image%s drawn, %u as before%s%s", D.written, D.written == 1 ? "" : "s", D.same, D.left ? ", the others left alone" : "", D.written ? ". Look at them: qge look <name>" : "");
        art_close(a);
    }
    for (uint32_t i = 0; i < D.count; i++) free((void *)(uintptr_t)D.files[i].text);
    for (uint32_t i = 0; i < D.model_count; i++) blob_free(&D.models[i]);
    return code;
}
