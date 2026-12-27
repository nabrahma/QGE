// The pause screen: large, calm, and to be used with the mouse, the keys or a gamepad alone. Laid out for 1920 x 1080 units, of which
// a larger window shows more around it. One line is chosen at any time; the mouse chooses by moving over it.
#include "ship/inner.h"
#include <math.h>
#include <stdio.h>
#include <string.h>

enum { WIDE = 1100, ROW = 66, LETTERS = 34, TITLE = 76 };
static const uint32_t SHADE = UI_RGBA(8, 9, 12, 232), PALE = UI_RGBA(236, 233, 226, 255), DIM = UI_RGBA(160, 162, 168, 255), BRASS = UI_RGBA(217, 164, 65, 255),
                      GROOVE = UI_RGBA(255, 255, 255, 36), CHOSEN = UI_RGBA(255, 255, 255, 20);
static const uint64_t FIRST_NS = 380000000, NEXT_NS = 70000000;            // a direction that is held: until it counts again, and from then on
static const char *const ACTIONS[CONTROL_COUNT] = {"Left", "Right", "Up", "Down", "Attack", "Special", "Dash", "Use", "First", "Second", "Pause", "Jump"};

// What was wanted in this frame, whichever way.
typedef struct { int down, side; bool accept, back, start, moved; } Nav;
typedef struct { Pause *p; Nav nav; Rect area; int line; float y, row; bool open; } Lines;    // row: how high a line is; open: nothing waits for a key

void pause_open(Pause *p, Page page) {
    if (p->page == PAGE_PAUSE) p->came_from = p->chosen;    // the line that leads there
    p->page = page;
    p->chosen = page == PAGE_AGAIN ? 1 : 0;                // whoever hurries does not lose a game
    p->side = p->waits = 0;
    p->read_to = 0;
}
static void go_back(Pause *p) {
    const int line = p->came_from;
    pause_open(p, PAGE_PAUSE);
    p->chosen = line;
}

static Nav read_nav(Pause *p, const PauseInput *in) {
    Nav n = {0};
    for (uint32_t i = 0; i < in->event_count; i++) {
        const PlatEvent *e = &in->events[i];
        if (e->kind != EVENT_KEY || e->mods & (MOD_ALT | MOD_CTRL)) continue;
        switch (e->key) {
        case PKEY_UP: case 'w': n.down--; break;
        case PKEY_DOWN: case 's': n.down++; break;
        case PKEY_LEFT: case 'a': n.side--; break;
        case PKEY_RIGHT: case 'd': n.side++; break;
        case PKEY_TAB: n.down += e->mods & MOD_SHIFT ? -1 : 1; break;
        case PKEY_ENTER: case PKEY_SPACE: n.accept |= !e->repeat; break;
        case PKEY_ESCAPE: n.back |= !e->repeat; break;
        default: break;
        }
    }
    n.accept |= in->pressed == PAD_SOUTH;
    n.back |= in->pressed == PAD_EAST;
    n.start = in->pressed == PAD_START;
    if (in->steer_x != p->steered_x || in->steer_y != p->steered_y) {
        n.side += in->steer_x, n.down += in->steer_y;
        p->steered_x = in->steer_x, p->steered_y = in->steer_y;
        p->steer_ns = in->now_ns + FIRST_NS;
    } else if ((in->steer_x || in->steer_y) && in->now_ns >= p->steer_ns) {
        n.side += in->steer_x, n.down += in->steer_y;
        p->steer_ns = in->now_ns + NEXT_NS;
    }
    n.moved = in->mouse_x != p->mouse_x || in->mouse_y != p->mouse_y;
    p->mouse_x = in->mouse_x, p->mouse_y = in->mouse_y;
    return n;
}

// ---- lines ----
static const char *in_words(const Pause *p, const char *text) { return p->app && p->app->language[0] ? words_of(p->app->words, text) : text; }
typedef struct { Rect r; bool chosen, done; UiMouse mouse; } Line;         // done: it was clicked, or accepted
static Line next_line(Lines *l, const char *label) {
    Pause *p = l->p;
    Line out = {.r = {l->area.x, l->y, l->area.w, l->row}};
    const int line = l->line++;
    out.mouse = ui_mouse(ui_id(label), out.r);
    if (l->open && out.mouse.over && (l->nav.moved || out.mouse.pressed)) p->chosen = line;
    out.chosen = p->chosen == line;
    out.done = l->open && (out.mouse.clicked || (out.chosen && l->nav.accept));
    ui_note(label, out.r);
    if (out.chosen) {
        ui_fill((Rect){out.r.x, out.r.y + 3, out.r.w, out.r.h - 6}, CHOSEN, 6);
        ui_fill((Rect){out.r.x, out.r.y + 12, 5, out.r.h - 24}, BRASS, 2);
    }
    if (out.mouse.over && l->open) ui_set_cursor(UI_CURSOR_HAND);
    ui_text_font((Rect){out.r.x + 32, out.r.y, 470, out.r.h}, FONT_TEXT, LETTERS, in_words(p, label), out.chosen ? PALE : DIM, UI_LEFT);
    l->y += l->row;
    return out;
}
static bool button(Lines *l, const char *label) { return next_line(l, label).done; }

static bool slider(Lines *l, const char *label, float *value) {            // true: it has another value now
    enum { STEPS = 20 };
    const Line line = next_line(l, label);
    const Rect bar = {line.r.x + 520, line.r.y + line.r.h / 2 - 4, 400, 8};
    float now = *value;
    if (l->open && line.chosen) now += (float)l->nav.side / STEPS;
    if (l->open && line.mouse.held && ui_mouse_x() >= bar.x - 40) now = (ui_mouse_x() - bar.x) / bar.w;
    now = floorf(fminf(fmaxf(now, 0), 1) * STEPS + 0.5f) / STEPS;
    const bool changed = now != *value;
    *value = now;
    char text[16];
    snprintf(text, sizeof text, "%d", (int)(now * 100 + 0.5f));
    ui_fill(bar, GROOVE, 4);
    if (now > 0) ui_fill((Rect){bar.x, bar.y, bar.w * now, bar.h}, line.chosen ? BRASS : DIM, 4);
    ui_fill(ui_middle((Rect){bar.x + bar.w * now, bar.y + 4, 0, 0}, 24, 24), line.chosen ? PALE : DIM, 12);
    ui_text_font((Rect){bar.x + bar.w + 40, line.r.y, 100, line.r.h}, FONT_TEXT, LETTERS, text, line.chosen ? PALE : DIM, UI_RIGHT);
    return changed;
}

static bool choice(Lines *l, const char *label, const char *value) {       // true: the other one
    const Line line = next_line(l, label);
    ui_text_font((Rect){line.r.x + 520, line.r.y, 540, line.r.h}, FONT_TEXT, LETTERS, value, line.chosen ? PALE : DIM, UI_LEFT);
    return line.done || (l->open && line.chosen && l->nav.side != 0);
}

// How the game was written comes first, then the others in the order of their files.
static void language_line(Lines *l) {
    Pause *p = l->p;
    App *a = p->app;
    int now = 0;
    for (uint32_t i = 0; i < a->language_count; i++) if (strcmp(a->languages[i].code, a->language) == 0) now = (int)i + 1;
    const int count = (int)a->language_count + 1, step = l->open && l->nav.side < 0 ? count - 1 : 1;
    if (!choice(l, "Language", now ? a->languages[now - 1].name : p->own_language)) return;
    for (int tries = 0; tries < count; tries++) {          // one whose file is damaged is passed over
        now = (now + step) % count;
        if (app_language(a, now ? a->languages[now - 1].code : "")) break;
        plat_log(app_error());
    }
    snprintf(p->settings->language, sizeof p->settings->language, "%s", now ? a->languages[now - 1].code : "-");
    p->changed = true;
}

static void words(Rect r, float size, const char *text, uint32_t color) {  // in the middle, over several lines
    text_draw(ui_list(), text_layout_aligned(FONT_TEXT, text, size, r.w, TEXT_MIDDLE), r.x, r.y, color, ui_xform(), ui_clip_index(), TEXT_AUTO);
}

// ---- the page of the keys ----
static uint16_t *place_of(Settings *s, PlatControl c, bool pad) { return pad ? &s->keys[c].pad : &s->keys[c].keys[0]; }

static bool has_key(const Settings *s, PlatControl c, uint16_t code) { return s->keys[c].keys[0] == code || s->keys[c].keys[1] == code || s->keys[c].pad == code; }

static void take_key(Pause *p, PlatControl c, uint16_t code) {
    Settings *s = p->settings;
    uint16_t *place = place_of(s, c, code >= PRESS_PAD);
    if (has_key(s, c, code)) {                             // it is one of its own: the two change places
        if (code < PRESS_PAD && s->keys[c].keys[1] == code) s->keys[c].keys[1] = *place, *place = code, p->changed = true;
        return;
    }
    for (int other = 0; other < CONTROL_COUNT; other++)
        if (p->used[other] && has_key(s, (PlatControl)other, code)) {
            p->both = code, p->one = c, p->other = (PlatControl)other;
            const int line = p->chosen, side = p->side;
            pause_open(p, PAGE_BOTH);
            p->key_line = line, p->side = side;
            return;
        }
    *place = code;
    p->changed = true;
}

static void key_name(uint16_t code, char *out, size_t cap) { snprintf(out, cap, "%s", plat_press_name(code)); }

// In this order on the page. Pause is not among them: it stays as it is, so there is always a way back.
static const uint8_t SHOWN[] = {CONTROL_LEFT, CONTROL_RIGHT, CONTROL_UP, CONTROL_DOWN, CONTROL_JUMP, CONTROL_ATTACK, CONTROL_SPECIAL, CONTROL_DASH, CONTROL_USE, CONTROL_FIRST, CONTROL_SECOND};
enum { SHOWN_COUNT = sizeof SHOWN };
_Static_assert((int)SHOWN_COUNT == (int)CONTROL_COUNT - 1, "an action that is not on the page has a key that nobody can change");
static void keys_page(Lines *l) {
    Pause *p = l->p;
    Settings *s = p->settings;
    const float first = l->area.x + 430, second = l->area.x + 800;
    if (l->open && l->nav.side) p->side = l->nav.side > 0;
    ui_text_font((Rect){first, l->y - 54, 340, 50}, FONT_TEXT, 26, in_words(p, "Keys and mouse"), DIM, UI_LEFT);
    ui_text_font((Rect){second, l->y - 54, 300, 50}, FONT_TEXT, 26, in_words(p, "Gamepad"), DIM, UI_LEFT);
    for (int i = 0; i < SHOWN_COUNT; i++) {
        const int c = SHOWN[i];
        if (!p->used[c]) continue;
        const bool walks = c <= CONTROL_DOWN;
        const Line line = next_line(l, ACTIONS[c]);
        if (line.mouse.over && l->open && (l->nav.moved || line.mouse.pressed)) p->side = !walks && ui_mouse_x() >= second - 20;
        const int side = walks ? 0 : p->side;
        for (int k = 0; k < 2; k++) {
            const Rect cell = {(k ? second : first) - 16, line.r.y + 8, k ? 300 : 350, line.r.h - 16};
            const bool here = line.chosen && side == k, asks = p->waits == c + 1 && p->waits_pad == (k == 1);
            char text[96], more[48];
            key_name(k ? s->keys[c].pad : s->keys[c].keys[0], text, sizeof text - 50);
            if (!k && s->keys[c].keys[1]) {
                key_name(s->keys[c].keys[1], more, sizeof more);
                snprintf(text + strlen(text), sizeof text - strlen(text), " or %s", more);
            }
            if (k && walks) snprintf(text, sizeof text, "%s", in_words(p, "Left stick"));
            if (asks) snprintf(text, sizeof text, "%s", in_words(p, k ? "Press a button" : "Press a key"));
            if (here) ui_frame(cell, asks ? BRASS : GROOVE, 6, 2);
            ui_text_font((Rect){cell.x + 16, line.r.y, cell.w - 24, line.r.h}, FONT_TEXT, LETTERS - 4, text, asks ? BRASS : here ? PALE : DIM, UI_LEFT);
        }
        if (line.done) p->waits = -(c + 1), p->waits_pad = side == 1;       // from the next frame on, or the key that chose this line would be the answer
    }
    if (button(l, "Reset all")) {
        for (int c = 0; c < CONTROL_COUNT; c++) s->keys[c] = plat_usual_binding((PlatControl)c);
        p->changed = true;
    }
    if (button(l, "Back") || (l->open && l->nav.back)) go_back(p);
}

static void both_page(Lines *l) {
    Pause *p = l->p;
    Settings *s = p->settings;
    char text[256], name[48];
    key_name(p->both, name, sizeof name);
    snprintf(text, sizeof text, "%s is there for \"%s\" already", name, ACTIONS[p->other]);
    words((Rect){l->area.x, l->y - 120, l->area.w, 0}, LETTERS, in_words(p, text), PALE);
    const bool pad = p->both >= PRESS_PAD, swap = button(l, "Swap the two"), share = button(l, "Use it for both"), none = button(l, "Leave it as it was") || l->nav.back;
    if (!swap && !share && !none) return;
    if (swap || share) {
        uint16_t *mine = place_of(s, p->one, pad);
        if (swap) {
            PlatBinding *other = &s->keys[p->other];
            if (pad) other->pad = *mine;
            else other->keys[other->keys[0] != p->both] = *mine;
        }
        *mine = p->both;
        p->changed = true;
    }
    p->page = PAGE_KEYS;
    p->chosen = p->key_line;
}

// Whose work is in the game, as their licences want it: with every copy.
static void licences_page(Lines *l) {
    enum { HIGH = 32, SMALL = 22 };
    Pause *p = l->p;
    const Rect all = {l->area.x, l->area.y, l->area.w, l->area.h - l->row - 20};
    const int fit = (int)(all.h / HIGH);
    int count = 0, line = 0;
    for (const char *at = p->licences; *at; at++) count += *at == '\n';
    p->read_to = fminf(fmaxf(p->read_to + (float)l->nav.down * 3 - ui_wheel(all) * 3, 0), (float)(count > fit ? count - fit : 0));
    for (const char *at = p->licences, *end; (end = strchr(at, '\n')) != NULL; at = end + 1, line++) {
        if (line < (int)p->read_to || line >= (int)p->read_to + fit) continue;
        char text[128];
        const bool head = strncmp(at, "== ", 3) == 0 && end - at > 6;
        snprintf(text, sizeof text, "%.*s", (int)(head ? end - at - 6 : end - at), head ? at + 3 : at);
        ui_text_font((Rect){all.x + 32, all.y + (float)((line - (int)p->read_to) * HIGH), all.w - 64, HIGH}, FONT_TEXT, head ? LETTERS - 6 : SMALL, text, head ? BRASS : DIM, UI_LEFT);
    }
    const float part = (float)fit / (float)(count > fit ? count : fit);                      // how much of it there still is
    ui_fill((Rect){all.x + all.w - 6, all.y, 6, all.h}, GROOVE, 3);
    ui_fill((Rect){all.x + all.w - 6, all.y + all.h * p->read_to / (float)(count > 0 ? count : 1), 6, all.h * part}, DIM, 3);
    l->y = all.y + all.h + 20;
    if (button(l, "Back") || l->nav.back) go_back(p);
}

// What one has done and what there still is. The hidden ones only say that they are there.
static void awards_page(Lines *l) {
    enum { HIGH = 84, NAME = 30, SAYS = 22 };
    Pause *p = l->p;
    const Awards *a = p->awards;
    const Rect all = {l->area.x, l->area.y, l->area.w, l->area.h - l->row - 20};
    const int fit = (int)(all.h / HIGH), count = (int)a->count;
    p->read_to = fminf(fmaxf(p->read_to + (float)l->nav.down - ui_wheel(all), 0), (float)(count > fit ? count - fit : 0));
    for (int i = (int)p->read_to; i < count && i < (int)p->read_to + fit; i++) {
        const Achievement *one = &a->list[i];
        const Rect r = {all.x + 20, all.y + (float)((i - (int)p->read_to) * HIGH), all.w - 60, HIGH - 8};
        const bool done = a->done[i], secret = one->hidden && !done;
        ui_fill(r, done ? CHOSEN : UI_RGBA(255, 255, 255, 8), 6);
        ui_fill((Rect){r.x + 20, r.y + r.h / 2 - 13, 26, 26}, done ? BRASS : GROOVE, 13);
        ui_text_font((Rect){r.x + 72, r.y + 6, r.w - 90, 38}, FONT_TEXT, NAME, in_words(p, secret ? "Hidden" : one->name), done ? PALE : DIM, UI_LEFT);
        ui_text_font((Rect){r.x + 72, r.y + 42, r.w - 90, 28}, FONT_TEXT, SAYS, in_words(p, secret ? "You will see" : one->says), DIM, UI_LEFT);
    }
    if (count > fit) {
        ui_fill((Rect){all.x + all.w - 6, all.y, 6, all.h}, GROOVE, 3);
        ui_fill((Rect){all.x + all.w - 6, all.y + all.h * p->read_to / (float)count, 6, all.h * (float)fit / (float)count}, DIM, 3);
    }
    l->y = all.y + all.h + 20;
    if (button(l, "Back") || l->nav.back) go_back(p);
}

// A key is asked for. Escape and Start take the question back, so they can never be given away.
static void wait_for_key(Pause *p, const PauseInput *in) {
    if (p->waits < 0) { p->waits = -p->waits; return; }
    if (!in->pressed) return;
    const PlatControl c = (PlatControl)(p->waits - 1);
    const PlatBinding menu = plat_usual_binding(CONTROL_MENU);
    if (in->pressed == menu.keys[0] || in->pressed == menu.pad) { p->waits = 0; return; }
    if (!plat_can_bind(in->pressed) || (in->pressed >= PRESS_PAD) != p->waits_pad) return;
    if (plat_is_choice(in->pressed)) return;               // the game would lose it without a word
    if (in->pressed >= PAD_UP && in->pressed <= PAD_RIGHT && c <= CONTROL_DOWN) return;
    p->waits = 0;
    take_key(p, c, in->pressed);
}

// ---- a frame ----
static int page_lines(const Pause *p) {
    int lines = 2;
    if (p->page == PAGE_PAUSE) lines = (p->room ? 8 : 6) + (p->licences != NULL) + (p->app && p->app->language_count > 0) + (p->awards != NULL);
    if (p->page == PAGE_KEYS) for (int i = 0; i < SHOWN_COUNT; i++) lines += p->used[SHOWN[i]];
    if (p->page == PAGE_BOTH) lines = 3;
    if (p->page == PAGE_BROKEN) lines = 3 + p->has_save;
    if (p->page == PAGE_LICENCES || p->page == PAGE_AWARDS) lines = 12;
    return lines;
}

static float begin(Pause *p, const PauseInput *in, DrawList *list) {        // units for a pixel
    const float w = (float)(in->width > 0 ? in->width : 1), h = (float)(in->height > 0 ? in->height : 1);
    const float scale = fminf(w / CANVAS_W, h / CANVAS_H), unit = 1 / scale;
    const uint32_t count = in->event_count < PLAT_EVENTS ? in->event_count : PLAT_EVENTS;
    for (uint32_t i = 0; i < count; i++) {
        const PlatEvent *e = &in->events[i];
        p->events[i] = (UiEvent){.kind = e->kind, .button = e->button, .clicks = e->clicks, .mods = e->mods, .key = e->key, .repeat = e->repeat, .x = e->x * unit, .y = e->y * unit, .text = e->text};
    }
    draw_list_clear(list);
    ui_begin(list, &(UiInput){.events = p->events, .count = count, .x = in->mouse_x * unit, .y = in->mouse_y * unit, .w = w * unit, .h = h * unit, .scale = scale,
                              .seconds = p->last_ns ? fminf((float)((double)(in->now_ns - p->last_ns) * 1e-9), 1) : 0});
    p->last_ns = in->now_ns;
    return unit;
}

// For four seconds at the upper right, while the game goes on: it comes in from the edge and leaves by it.
enum { AWARD_SECONDS = 4 };
void award_frame(Pause *p, const Achievement *a, float seconds, const PauseInput *in, DrawList *list) {
    const PauseInput quiet = {.width = in->width, .height = in->height, .mouse_x = -1, .mouse_y = -1, .now_ns = in->now_ns};
    const float unit = begin(p, &quiet, list), w = (float)in->width * unit;
    const float come = fminf(fmaxf(fminf(seconds, AWARD_SECONDS - seconds) / 0.3f, 0), 1), soft = come * come * (3 - 2 * come);
    const Rect r = {w - 600 * soft, 40, 560, 108};
    ui_fill(r, SHADE, 8);
    ui_fill((Rect){r.x, r.y, 6, r.h}, BRASS, 3);
    ui_fill((Rect){r.x + 30, r.y + r.h / 2 - 17, 34, 34}, BRASS, 17);
    ui_text_font((Rect){r.x + 90, r.y + 14, r.w - 110, 42}, FONT_TEXT, 32, in_words(p, a->name), PALE, UI_LEFT);
    ui_text_font((Rect){r.x + 90, r.y + 58, r.w - 110, 32}, FONT_TEXT, 24, in_words(p, a->says), DIM, UI_LEFT);
    ui_end();
    draw_list_finish(list);
}

Wish pause_frame(Pause *p, const PauseInput *in, DrawList *list) {
    const float unit = begin(p, in, list), w = (float)(in->width > 0 ? in->width : 1), h = (float)(in->height > 0 ? in->height : 1);
    Wish wish = WISH_NOTHING;
    const bool open = p->waits == 0;
    Lines l = {.p = p, .open = open};
    if (open) l.nav = read_nav(p, in);
    else read_nav(p, in), wait_for_key(p, in);
    if (l.nav.down && p->lines && p->page != PAGE_LICENCES && p->page != PAGE_AWARDS) p->chosen = ((p->chosen + l.nav.down) % p->lines + p->lines) % p->lines;

    const Page page = p->page;
    ui_fill((Rect){0, 0, w * unit, h * unit}, SHADE, 0);
    const float above = page == PAGE_KEYS ? 190 : page == PAGE_BROKEN ? 330 : page == PAGE_BOTH ? 250 : 170, lines = (float)page_lines(p);
    l.row = fminf(ROW, floorf((h * unit - above - 20 - 84) / lines));                        // 84: the line at the bottom. A game that asks for everything has 13 lines of keys
    const float high = lines * l.row;
    const float top = fmaxf((h * unit - high - above - 60) / 2, 20);
    l.area = (Rect){(w * unit - WIDE) / 2, top + above, WIDE, high};
    l.y = l.area.y;
    const Rect head = {l.area.x, top, WIDE, TITLE * 1.4f};
    ui_text_font(head, FONT_TEXT, TITLE, in_words(p, page == PAGE_KEYS || page == PAGE_BOTH ? "Controls" : page == PAGE_BROKEN ? "Something went wrong" : page == PAGE_LICENCES ? "Licences" : page == PAGE_AWARDS ? "Achievements" : p->title), PALE, UI_CENTRE);
    ui_fill((Rect){w * unit / 2 - 60, top + TITLE * 1.4f + 14, 120, 3}, BRASS, 1);
    ui_push_number((uint32_t)page);
    switch (page) {
    case PAGE_PAUSE:
        if (button(&l, "Continue") || l.nav.back || l.nav.start) wish = WISH_GO_ON;
        p->changed |= slider(&l, "Sound", &p->settings->sound);
        p->changed |= slider(&l, "Music", &p->settings->music);
        if (p->room) p->changed |= slider(&l, "Shake and rumble", &p->settings->shake);
        if (choice(&l, "Display", in_words(p, p->settings->full ? "Full screen" : "Window"))) wish = WISH_FULL;
        if (p->app && p->app->language_count) language_line(&l);
        if (p->room && button(&l, "Controls")) pause_open(p, PAGE_KEYS);
        if (p->awards && button(&l, "Achievements")) pause_open(p, PAGE_AWARDS);
        if (button(&l, "Start over")) pause_open(p, PAGE_AGAIN);
        if (p->licences && button(&l, "Licences")) pause_open(p, PAGE_LICENCES);
        if (button(&l, "Quit")) wish = WISH_QUIT;
        break;
    case PAGE_LICENCES:
        licences_page(&l);
        if (l.nav.start) wish = WISH_GO_ON;
        break;
    case PAGE_AWARDS:
        awards_page(&l);
        if (l.nav.start) wish = WISH_GO_ON;
        break;
    case PAGE_KEYS:
        keys_page(&l);
        if (l.nav.start) wish = WISH_GO_ON;
        break;
    case PAGE_BOTH: both_page(&l); break;
    case PAGE_AGAIN:
        words((Rect){l.area.x, top + above - 50, WIDE, 0}, LETTERS - 4, in_words(p, "Where you are now will be lost."), DIM);
        l.y += 30;
        if (button(&l, "Start over from the beginning")) wish = WISH_NEW_GAME;
        if (button(&l, "Keep playing this one") || l.nav.back) go_back(p);
        if (l.nav.start) wish = WISH_GO_ON;
        break;
    case PAGE_BROKEN: {
        if (p->trouble) ui_text_font((Rect){l.area.x, h * unit - 70, WIDE, 40}, FONT_TEXT, 24, in_words(p, p->trouble), BRASS, UI_CENTRE);
        char text[1400];
        snprintf(text, sizeof text, "The game cannot go on from here, and that is not your fault.\nWhat happened is written down for the people who made it, in\n%s", p->folder);
        words((Rect){l.area.x - 200, top + 150, WIDE + 400, 0}, LETTERS - 4, in_words(p, text), DIM);
        if (p->has_save && button(&l, "Back to the last save")) wish = WISH_LAST_SAVE;
        if (button(&l, "Start over")) wish = WISH_NEW_GAME;
        if (button(&l, "Show me the folder")) wish = WISH_SHOW_FOLDER;
        if (button(&l, "Quit")) wish = WISH_QUIT;
        break;
    }
    }
    ui_pop();
    if (p->page == page) p->lines = l.line;
    else p->lines = 0;
    if (page == PAGE_PAUSE) {
        const char *hint = in->gamepad ? "Start or B goes back to the game. It is saved when you quit" : "Escape goes back to the game. It is saved when you quit";
        ui_text_font((Rect){l.area.x, h * unit - 70, WIDE, 40}, FONT_TEXT, 24, in_words(p, p->trouble ? p->trouble : hint), p->trouble ? BRASS : DIM, UI_CENTRE);
    }
    if (page == PAGE_KEYS && !open) ui_text_font((Rect){l.area.x, h * unit - 70, WIDE, 40}, FONT_TEXT, 24, in_words(p, p->waits_pad ? "Start leaves it as it was" : "Escape leaves it as it was"), DIM, UI_CENTRE);
    ui_end();
    draw_list_finish(list);
    return wish;
}
