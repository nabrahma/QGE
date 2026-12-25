// "Export...": the finished game as one program, made by `qge export` in a process of its own, so nobody waits for it. The dialog may be
// closed meanwhile. What it asks for stands in project.qge afterwards, where `qge export` finds it, too.
#include "editor/ed.h"
#include <math.h>
#include <stdio.h>
#include <string.h>

#ifdef _WIN32
static const char ENDING[] = ".exe";
#else
static const char ENDING[] = "";
#endif
static const char OWN_ICON[] = "The one of QGE";

static bool mine(const Editor *e) { return e->has_project && strcmp(e->export.folder, e->folder) == 0; }
static bool runs(const Export *x) { return x->step == EXPORT_WAITS || x->step == EXPORT_RUNS; }
static void usual_folder(const Editor *e, char out[ED_PATH]) { ed_join(out, ED_PATH, e->folder, "export", ""); }

void ed_ask_export(Editor *e) {
    Export *x = &e->export;
    ui_unfocus();
    e->ask = ASK_EXPORT;
    e->ask_error[0] = 0;
    if (runs(x) || (mine(e) && x->step != EXPORT_ASKS && x->unseen)) return;       // how it went comes first
    if (!mine(e)) usual_folder(e, x->to);                  // else where the last one went
    x->step = EXPORT_ASKS;
    e->ask_focus = true;
    ed_copy(x->folder, sizeof x->folder, e->folder);
    app_about(e->folder, &x->was);
    x->about = x->was;
    x->icon_count = 1;
    x->icon = 0;
    ed_copy(x->icons[0], sizeof x->icons[0], OWN_ICON);
    ed_all_files(e);
    for (uint32_t i = 0; i < e->all_count && x->icon_count < EXPORT_ICONS; i++)
        if (!e->all[i].folder && ed_ends_with(e->all[i].path, ".png")) {
            if (strcmp(e->all[i].path, x->was.icon) == 0) x->icon = x->icon_count;
            ed_copy(x->icons[x->icon_count++], sizeof x->icons[0], e->all[i].path);
        }
    if (x->was.icon[0] && !x->icon) {                      // it is not there, or there are more pictures than fit: it stays chosen all the same
        x->icon = x->icon_count < EXPORT_ICONS ? x->icon_count++ : EXPORT_ICONS - 1;
        ed_copy(x->icons[x->icon], sizeof x->icons[0], x->was.icon);
    }
}

// ---- project.qge ----
// `key = value` in place of the line that says it now, or at the end. No other line changes.
static bool set_value(char *text, size_t cap, const char *key, const char *value) {
    char line[400];
    const size_t n = strlen(text), more = (size_t)snprintf(line, sizeof line, "%s = %s", key, value);
    const char *at = text, *from = NULL, *to = NULL;
    for (TextLine l = {0}; text_line(&at, text + n, &l);)
        if (l.key && !l.section && text_is(l.key, l.key_bytes, key)) from = l.key, to = l.value + l.value_bytes;               // the last one counts
    if (more >= sizeof line || n + more + 3 > cap) return false;
    if (!from) {
        snprintf(text + n, cap - n, "%s%s\n", n && text[n - 1] != '\n' ? "\n" : "", line);
        return true;
    }
    const size_t start = (size_t)(from - text), end = (size_t)(to - text);
    memmove(text + start + more, text + end, n - end + 1);
    memcpy(text + start, line, more);
    return true;
}

static bool write_about(Editor *e) {
    Export *x = &e->export;
    const struct { const char *key, *was, *now; } VALUES[] = {{"title", x->was.title, x->about.title}, {"maker", x->was.maker, x->about.maker}, {"version", x->was.version, x->about.version}, {"icon", x->was.icon, x->about.icon}};
    const char *why = "";
    int64_t bytes;
    uint64_t seen = NOT_SEEN;
    bool ok = true, changes = false;
    for (size_t i = 0; i < sizeof VALUES / sizeof *VALUES; i++) changes |= strcmp(VALUES[i].was, VALUES[i].now) != 0;
    if (!changes) return true;
    const Trouble now = ed_disk(e, "project.qge", NOT_SEEN, &bytes);
    LineEnds ends = {0};
    x->text[0] = 0;
    if (now == TROUBLE_CHANGED && bytes < (int64_t)sizeof x->text) {
        seen = hash_bytes(HASH_START, e->buffer, (size_t)bytes);
        ends = ed_line_ends(e->buffer, (size_t)bytes);
        memcpy(x->text, e->buffer, ed_plain(e->buffer, (size_t)bytes) + 1);
    } else if (now != TROUBLE_GONE) return false;
    for (size_t i = 0; i < sizeof VALUES / sizeof *VALUES; i++)
        if (strcmp(VALUES[i].was, VALUES[i].now) != 0) ok &= set_value(x->text, sizeof x->text, VALUES[i].key, VALUES[i].now);
    if (!ok || ed_write(e, "project.qge", &seen, x->text, strlen(x->text), ends, &why) != TROUBLE_NONE) return false;
    x->was = x->about;
    return true;
}

// ---- making it ----
static void clean(char *text) {                            // no spaces at the ends: the file would not keep them, and the comparison above would always see a change
    size_t from = strspn(text, " \t"), n = strlen(text);
    while (n > from && (text[n - 1] == ' ' || text[n - 1] == '\t')) n--;
    memmove(text, text + from, n - from);
    text[n - from] = 0;
}

static bool refuse(Editor *e, const char *why) {
    ed_copy(e->ask_error, sizeof e->ask_error, why);
    return false;
}

static bool file_of(const Export *x, char out[ED_PATH]) {
    char name[sizeof x->about.title + 8], full[ED_PATH];
    app_file_name(x->about.title[0] ? x->about.title : x->was.title, name, sizeof name);
    if (!x->to[0] || !plat_full_path(x->to, full, sizeof full)) return false;
    const size_t n = strlen(full);
    char start[ED_PATH];
    return ed_join(start, sizeof start, full, full[n - 1] == '/' ? "" : "/", name) && ed_join(out, ED_PATH, start, ENDING, "");
}

static bool begin(Editor *e) {
    Export *x = &e->export;
    clean(x->about.title), clean(x->about.maker), clean(x->about.version);
    if (!x->about.title[0]) return refuse(e, "The game needs a title");
    if (!x->about.version[0]) ed_copy(x->about.version, sizeof x->about.version, "1.0");
    ed_copy(x->about.icon, sizeof x->about.icon, x->icon ? x->icons[x->icon] : "");
    if (!e->program[0]) return refuse(e, "QGE does not know where its own program is");
    if (!file_of(x, x->file)) return refuse(e, "Choose a folder for it first");
    if (!ed_save_all(e)) return refuse(e, "Not everything could be saved. The files say why");
    if (!write_about(e)) return refuse(e, "project.qge cannot be written. It may be open in another program");
    x->step = EXPORT_WAITS;
    x->ran_for = 0;
    x->unseen = true;
    x->output[0] = 0;
    return true;
}

// What `qge export` printed. Its mistakes are lines that begin with ERROR.
void ed_export_heard(Editor *e, int code) {
    Export *x = &e->export;
    x->step = code == 0 ? EXPORT_DONE : EXPORT_FAILED;
    x->why_count = 0;
    e->awake = 3;
    for (char *at = x->output, *end; *at; at = end) {
        end = at + strcspn(at, "\r\n");
        while (*end == '\r' || *end == '\n') *end++ = 0;
        if (strncmp(at, "ERROR ", 6) != 0 || code == 0) continue;
        if (x->why_count < EXPORT_WHY) ed_copy(x->why[x->why_count], sizeof x->why[0], at + 6);
        x->why_count++;
        ed_say(e, SAY_BAD, "%s", at + 6);
    }
    if (code == 0) {
        x->bytes = plat_file_size(x->file);
        ed_say(e, SAY_GOOD, "%s is ready", ed_file_name(x->file));
        ed_say_tip(e, x->file);
        if (e->ask != ASK_EXPORT) ed_status(e, SAY_GOOD, "The game is one file now. Export in the menu of the project shows it");
        return;
    }
    if (!x->why_count) ed_copy(x->why[x->why_count++], sizeof x->why[0], "QGE ended before it was ready, and did not say why");
    if (e->ask != ASK_EXPORT) ed_status(e, SAY_BAD, "The game was not exported. Messages says why");
}

void ed_export_frame(Editor *e) {
    Export *x = &e->export;
    if (!runs(x)) return;
    x->ran_for += e->seconds;
    if (x->step == EXPORT_WAITS) {
        char usual[ED_PATH];
        if (e->assets.running) return;                     // one program at a time
        usual_folder(e, usual);
        const bool there = strcmp(usual, x->to) != 0;      // in its usual place it finds the way itself, and keeps the file out of repositories
        const char *const words[] = {e->program, "export", x->folder, there ? "--to" : NULL, x->file, NULL};
        if (plat_run(words)) x->step = EXPORT_RUNS;
        else {
            ed_text(x->output, sizeof x->output, "ERROR QGE cannot be started a second time: %s", plat_error());
            ed_export_heard(e, 1);
        }
        return;
    }
    int code = 1;
    const RunState state = plat_run_poll(&code, x->output, sizeof x->output);
    if (state != RUN_BUSY) ed_export_heard(e, state == RUN_DONE ? code : 1);
}
bool ed_export_runs(const Editor *e) { return runs(&e->export); }

// ---- the dialog ----
static void label(Rect *r, const char *text) { ui_text_font(ui_cut_top(r, 20), FONT_TEXT, 12, text, UI_DIM, UI_LEFT); }

static void form(Editor *e, Rect r) {
    Export *x = &e->export;
    Rect buttons = ui_cut_bottom(&r, 32);
    label(&r, "Title");
    if (e->ask_focus) ui_focus("title");
    e->ask_focus = false;
    ui_field(ui_cut_top(&r, 30), "title", x->about.title, sizeof x->about.title, "What the player reads");
    ui_cut_top(&r, 10);
    Rect names = ui_cut_top(&r, 50), version = ui_cut_right(&names, 120);
    ui_cut_right(&names, 12);
    label(&names, "Made by");
    ui_field(names, "maker", x->about.maker, sizeof x->about.maker, "Your name, or that of your studio");
    label(&version, "Version");
    ui_field(version, "version", x->about.version, sizeof x->about.version, "1.0");
    ui_cut_top(&r, 10);
    label(&r, "Picture of the file and the window: a square .png of the project, 256 or more wide");
    const char *options[EXPORT_ICONS];
    for (uint32_t i = 0; i < x->icon_count; i++) options[i] = x->icons[i];
    ui_choice(ui_cut_top(&r, 30), "icon", options, x->icon_count, &x->icon);
    ui_cut_top(&r, 10);
    label(&r, "In the folder");
    Rect line = ui_cut_top(&r, 30);
    if (ui_button(ui_cut_right(&line, 96), "Choose")) e->folder_for = FOLDER_EXPORT, plat_ask_folder();
    ui_cut_right(&line, 8);
    ui_field_path(line, "folder", x->to, sizeof x->to, "Where the file goes");
    ui_cut_top(&r, 8);
    char file[ED_PATH], text[ED_PATH + 40];
    if (e->ask_error[0]) ui_text_font(ui_cut_top(&r, 20), FONT_TEXT, 12, e->ask_error, UI_RED, UI_LEFT);
    else if (file_of(x, file)) {
        ed_text(text, sizeof text, plat_file_size(file) >= 0 ? "%s is there already and will be replaced" : "It will be called %s", ed_file_name(file));
        ui_text_font(ui_cut_top(&r, 20), FONT_TEXT, 12, text, UI_FAINT, UI_LEFT);
    }
    const bool yes = ui_button_main(ui_cut_right(&buttons, 110), "Export") || ed_pressed(e, UK_ENTER);
    ui_cut_right(&buttons, 8);
    const bool no = ui_button(ui_cut_right(&buttons, 92), "Cancel") || ed_pressed(e, UK_ESCAPE);
    if (no) e->ask = ASK_NOTHING, e->focus_code = e->screen == SCREEN_CODE;
    else if (yes && !begin(e)) e->ask_focus = !x->about.title[0];
}

static void step(Rect *r, const char *text, int state) {   // 0 later, 1 now, 2 done
    Rect row = ui_cut_top(r, 26);
    ui_icon(ui_cut_left(&row, 28), state == 2 ? ICON_CHECK : ICON_CHEVRON_RIGHT, 15, state == 2 ? UI_GREEN : state ? UI_ACCENT : UI_OFF);
    ui_text(row, text, state ? UI_TEXT : UI_FAINT, UI_LEFT);
}

static void shut(Editor *e) {
    if (!runs(&e->export)) e->export.unseen = false;
    e->ask = ASK_NOTHING;
    e->focus_code = e->screen == SCREEN_CODE;
}

static void on_the_way(Editor *e, Rect r) {
    Export *x = &e->export;
    Rect buttons = ui_cut_bottom(&r, 32);
    char text[64];
    const bool checked = strncmp(x->output, "the game has no mistakes", 24) == 0 || strstr(x->output, "\nthe game has no mistakes");
    ui_paragraph(ui_cut_top(&r, 40), "You can close this and go on. A line at the bottom says when it is ready.", UI_DIM);
    ui_cut_top(&r, 6);
    step(&r, "Looking for mistakes in the game", checked ? 2 : 1);
    step(&r, "Putting all of it into one file", checked ? 1 : 0);
    ed_text(text, sizeof text, "%u s", (uint32_t)x->ran_for);
    ui_text(buttons, text, UI_FAINT, UI_LEFT);
    if (ui_button_main(ui_cut_right(&buttons, 110), "Go on") || ui_key(UK_ENTER, 0) || ui_key(UK_ESCAPE, 0)) shut(e);
}

static void ready(Editor *e, Rect r) {
    Export *x = &e->export;
    Rect buttons = ui_cut_bottom(&r, 32);
    char text[ED_PATH + 40];
    Rect head = ui_cut_top(&r, 30);
    ui_icon(ui_cut_left(&head, 34), ICON_CHECK, 20, UI_GREEN);
    ed_text(text, sizeof text, "%s, %.1f MB", ed_file_name(x->file), (double)x->bytes / 1e6);
    ui_text_font(head, FONT_BOLD, 15, text, UI_TEXT, UI_LEFT);
    ui_cut_top(&r, 8);
    ui_paragraph(ui_cut_top(&r, 52), "Send this one file to a friend. Nothing else is needed to play it. It has no signature, so Windows may ask whether it should run: \"More info\", then \"Run anyway\".", UI_DIM);
    ui_text_end(ui_cut_top(&r, 22), 12, x->file, UI_FAINT);
    if (e->ask_error[0]) ui_text_font(ui_cut_top(&r, 20), FONT_TEXT, 12, e->ask_error, UI_RED, UI_LEFT);
    if (ui_button_main(ui_cut_right(&buttons, 100), "Play it")) {
        plat_let_front();
        if (!plat_open_program(x->file)) refuse(e, plat_error());
    }
    ui_cut_right(&buttons, 8);
    if (ui_button(ui_cut_right(&buttons, 130), "Show in folder")) plat_show_in_folder(x->file);
    if (ui_button(ui_cut_left(&buttons, 92), "Close") || ui_key(UK_ENTER, 0) || ui_key(UK_ESCAPE, 0)) shut(e);
}

static void failed(Editor *e, Rect r) {
    Export *x = &e->export;
    Rect buttons = ui_cut_bottom(&r, 32);
    ui_text(ui_cut_top(&r, 24), x->why_count > EXPORT_WHY ? "Nothing was exported. The first reasons, all of them are in Messages:" : "Nothing was exported:", UI_DIM, UI_LEFT);
    ui_cut_top(&r, 4);
    for (uint32_t i = 0; i < x->why_count && i < EXPORT_WHY; i++) {
        const float high = ui_paragraph(ui_cut_top(&r, 38), x->why[i], UI_RED);
        r.y -= 38 - fminf(high + 6, 38), r.h += 38 - fminf(high + 6, 38);
    }
    if (ui_button_main(ui_cut_right(&buttons, 100), "Close") || ui_key(UK_ENTER, 0) || ui_key(UK_ESCAPE, 0)) {
        shut(e);
        e->bottom_open = true;
    }
    ui_cut_right(&buttons, 8);
    if (ui_button(ui_cut_right(&buttons, 110), "Once more")) x->unseen = false, ed_ask_export(e);
}

void ed_export_dialog(Editor *e) {
    Rect r;
    const Export *x = &e->export;
    const bool asks = x->step == EXPORT_ASKS;
    if (!ui_dialog("Export", 560, asks ? 396 : 252, &r)) return;
    if (asks) form(e, r);
    else if (runs(x)) on_the_way(e, r);
    else if (x->step == EXPORT_DONE) ready(e, r);
    else failed(e, r);
    ui_popup_end();
}
