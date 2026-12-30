// A robot at the mouse and the keyboard of the editor, for editor_test.c, editor_bench.c and tests/shots/editor_shots.c. It finds
// buttons by what is written on them, so a change of the layout does not break it.
#ifndef QGE_ROBOT_H
#define QGE_ROBOT_H
#include "editor/ed.h"
#include <stdio.h>
#include <string.h>

typedef struct {
    Editor     *e;
    GpuTexture  target;
    EditorInput in;
    PlatEvent   events[PLAT_EVENTS];
    bool        open;                                      // editor_frame has not said that the person closed it
    const char *lost;                                      // the last label that was not on the screen, NULL = found all
} Robot;

static inline void robot_start(Robot *r, Editor *e, int width, int height, float scale) {
    *r = (Robot){.e = e, .open = true, .in = {.width = width, .height = height, .scale = scale, .now_ns = 1000000000, .mouse_x = 2, .mouse_y = 2}};
    e->seed = 1;                                           // the same game in every run
}
static inline void robot_frame(Robot *r) {
    r->in.events = r->events;
    r->open = editor_frame(r->e, &r->in);
    if (gpu_begin(NULL, NULL)) {
        editor_draw(r->e, r->target, r->in.width, r->in.height);
        gpu_end();
    }
    r->in.event_count = 0;
    r->in.in.quit = false;
    r->in.in.frame.buttons &= 0xFF;
    r->in.now_ns += 16666667;
}
static inline void robot_frames(Robot *r, int n) { while (n-- > 0) robot_frame(r); }
static inline void robot_wait(Robot *r, float seconds) { robot_frames(r, (int)(seconds * 60) + 1); }

static inline PlatEvent *robot_event(Robot *r, uint8_t kind) {
    PlatEvent *e = &r->events[r->in.event_count++];
    *e = (PlatEvent){.kind = kind, .mods = r->in.mods, .x = r->in.mouse_x, .y = r->in.mouse_y};
    return e;
}
static inline void robot_key(Robot *r, uint16_t key, uint8_t mods) {
    PlatEvent *e = robot_event(r, EVENT_KEY);
    e->key = key, e->mods = mods;
    robot_frame(r);
}
static inline void robot_keypad(Robot *r, char key, uint8_t mods) {         // of the number pad, with Num Lock on
    PlatEvent *e = robot_event(r, EVENT_KEY);
    e->key = (uint16_t)key, e->keypad = key, e->mods = mods;
    robot_frame(r);
}
static inline void robot_type(Robot *r, const char *text) {                // as the system reports it: one character at a time
    char one[8];
    for (size_t n; *text; text += n) {
        n = 1;
        while ((text[n] & 0xC0) == 0x80) n++;
        if (*text == '\n' || *text == '\t') { robot_key(r, *text == '\n' ? UK_ENTER : UK_TAB, 0); continue; }
        memcpy(one, text, n);
        one[n] = 0;
        robot_event(r, EVENT_TEXT)->text = one;
        robot_frame(r);
    }
}

// The mouse, in units of the interface. Buttons also reach the game, as from platform.c.
static inline void robot_move(Robot *r, float x, float y) {
    r->in.mouse_x = x * r->e->scale, r->in.mouse_y = y * r->e->scale;
    robot_frame(r);
}
static inline void robot_button(Robot *r, uint8_t button, bool down, uint8_t clicks) {
    PlatEvent *e = robot_event(r, down ? EVENT_BUTTON : EVENT_BUTTON_UP);
    e->button = button, e->clicks = clicks;
    uint16_t bit = (uint16_t)(1u << (button - 1));
    r->in.in.frame.buttons = down ? r->in.in.frame.buttons | bit : r->in.in.frame.buttons & (uint16_t)~bit;
    robot_frame(r);
}
static inline void robot_click_at(Robot *r, float x, float y, uint8_t button) {
    robot_move(r, x, y);
    robot_button(r, button, true, 1);
    robot_button(r, button, false, 1);
    robot_frame(r);
}
static inline void robot_drag(Robot *r, float x0, float y0, float x1, float y1, uint8_t button) {         // in five steps, as a hand does it
    robot_move(r, x0, y0);
    robot_button(r, button, true, 1);
    for (int i = 1; i <= 5; i++) robot_move(r, x0 + (x1 - x0) * (float)i / 5, y0 + (y1 - y0) * (float)i / 5);
    robot_button(r, button, false, 1);
    robot_frame(r);
}
static inline bool robot_press(Robot *r, const char *label, uint8_t button) {                       // a click on the widget with this label
    Rect at;
    if (!ui_find(label, &at)) {
        r->lost = label;
        return false;
    }
    robot_click_at(r, at.x + at.w * 0.5f, at.y + at.h * 0.5f, button);
    return true;
}
#endif
