// Plays a finished game for tests and pictures, page by page, with mouse, keys or gamepad. Time goes on by a sixtieth of a second a frame.
#ifndef QGE_SHIP_ROBOT_H
#define QGE_SHIP_ROBOT_H
#include "ship/inner.h"
#include <string.h>

typedef struct { Ship *s; ShipInput in; PlatEvent events[16]; bool left; } ShipRobot;

static inline bool robot_frame(ShipRobot *r) {             // with what was put into `in`, which is then let go
    r->in.events = r->events;
    r->in.now_ns += 16666667;
    r->left = !ship_frame(r->s, &r->in);
    r->in.event_count = 0;
    r->in.pressed = 0;
    r->in.in.quit = false;
    r->in.in.frame.keys &= (uint16_t)~KEY_MENU;
    return !r->left;
}
static inline void robot_frames(ShipRobot *r, int n) { while (n-- > 0) robot_frame(r); }
static inline PlatEvent *robot_event(ShipRobot *r, PlatEventKind kind) {
    PlatEvent *e = &r->events[r->in.event_count++];
    *e = (PlatEvent){.kind = (uint8_t)kind, .x = r->in.mouse_x, .y = r->in.mouse_y, .clicks = 1};
    return e;
}
static inline ShipRobot robot_start(Ship *s, int width, int height) {
    ShipRobot r = {.s = s, .in = {.width = width, .height = height, .focus = true, .now_ns = 1000000000, .in.frame = {.cursor_x = 15360, .cursor_y = 8640}}};
    return r;
}
static inline void robot_key(ShipRobot *r, uint16_t key, uint16_t code) {              // key: for the pages, PKEY_; code: for the question which key it was
    robot_event(r, EVENT_KEY)->key = key;
    r->in.pressed = code;
    if (key == PKEY_ESCAPE) r->in.in.frame.keys |= KEY_MENU;
    robot_frame(r);
    robot_frame(r);
}
static inline void robot_pad(ShipRobot *r, uint16_t button) {
    r->in.in.frame.keys |= KEY_PAD;
    r->in.pressed = button;
    r->in.steer_y = (button == PAD_DOWN) - (button == PAD_UP);
    r->in.steer_x = (button == PAD_RIGHT) - (button == PAD_LEFT);
    if (button == PAD_START) r->in.in.frame.keys |= KEY_MENU;
    robot_frame(r);
    r->in.steer_x = r->in.steer_y = 0;
    robot_frame(r);
}
static inline bool robot_click_at(ShipRobot *r, float x, float y) {                    // pixels
    r->in.mouse_x = x, r->in.mouse_y = y;
    r->in.in.frame.keys &= (uint16_t)~KEY_PAD;
    robot_frame(r);
    robot_event(r, EVENT_BUTTON)->button = 1;
    robot_frame(r);
    robot_event(r, EVENT_BUTTON_UP)->button = 1;
    const bool stays = robot_frame(r);
    if (stays) robot_frame(r);
    return stays;
}
static inline bool robot_click(ShipRobot *r, const char *label, float along) {         // along: 0 to 1, where in the line. False: there is none
    Rect at;
    const float w = (float)r->in.width / CANVAS_W, h = (float)r->in.height / CANVAS_H, scale = w < h ? w : h;
    if (!ship_paused(r->s) || !ui_find(label, &at)) return false;
    robot_click_at(r, (at.x + at.w * along) * scale, (at.y + at.h * 0.5f) * scale);
    return true;
}
#endif
