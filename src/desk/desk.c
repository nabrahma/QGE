// The desk without the script: every function here works on plain numbers and is tested on its own.
#include "desk/desk.h"
#include <assert.h>
#include <string.h>

// A document can disappear when scripts are reloaded. Its papers stay on the desk as blank sheets.
static const DocDef BLANK = {.name = "?", .w = 400, .h = 300};

const DocDef *desk_doc(const DocSet *docs, uint32_t hash) {
    for (uint32_t i = 0; i < docs->doc_count; i++)
        if (docs->docs[i].hash == hash) return &docs->docs[i];
    return &BLANK;
}

const StampDef *desk_stamp(const DocSet *docs, uint32_t number) {
    for (uint32_t i = 0; i < docs->stamp_count; i++)
        if (docs->stamps[i].number == number) return &docs->stamps[i];
    return NULL;
}

const StampDef *desk_first_stamp(const DocSet *docs) {
    const StampDef *first = NULL;
    for (uint32_t i = 0; i < docs->stamp_count; i++)
        if (docs->stamps[i].key && (!first || docs->stamps[i].key < first->key)) first = &docs->stamps[i];
    return first;
}

// A stamp that a reload took out of the player's hand is replaced by the first one.
const StampDef *desk_in_hand(const DeskState *d, const DocSet *docs) {
    if (!d->tool) return NULL;
    const StampDef *stamp = desk_stamp(docs, d->tool);
    return stamp ? stamp : desk_first_stamp(docs);
}

uint16_t desk_field_key(const char *name) {
    uint32_t h = hash_name(name);
    return (uint16_t)(h ^ h >> 16);
}

void desk_reset(DeskState *d) {
    memset(d, 0, sizeof *d);
    d->next_id = 1;
    d->held = -1;
    d->lens_x = CANVAS_W / 2 * POS_ONE;
    d->lens_y = CANVAS_H / 2 * POS_ONE;
    d->lens_zoom_8_8 = LENS_ZOOM_START;
    d->tool = TOOL_CONNECT;
}

// ---- geometry ----
static int32_t round_shift(int64_t v, int bits) { return (int32_t)((v + ((int64_t)1 << (bits - 1))) >> bits); }

// Turns a vector clockwise on the screen, where y points down.
static void turn(uint16_t angle, int32_t *x, int32_t *y) {
    int64_t s = sin_q15(angle), c = cos_q15(angle), a = *x, b = *y;
    *x = round_shift(a * c - b * s, 15);
    *y = round_shift(a * s + b * c, 15);
}

void desk_to_paper(const Paper *p, const DocDef *doc, int32_t x, int32_t y, int32_t *px, int32_t *py) {
    const int32_t up = STAMP_ONE / POS_ONE;
    int32_t dx = (x - p->x) * up, dy = (y - p->y) * up;
    turn((uint16_t)-p->angle, &dx, &dy);
    *px = dx + doc->w * STAMP_ONE / 2;
    *py = dy + doc->h * STAMP_ONE / 2;
}

int32_t desk_paper_at(const DeskState *d, const DocSet *docs, int32_t x, int32_t y) {
    int32_t best = -1;
    for (uint32_t i = 0; i < d->paper_count; i++) {
        const Paper *p = &d->papers[i];
        const DocDef *doc = desk_doc(docs, p->doc);
        int32_t px, py;
        desk_to_paper(p, doc, x, y, &px, &py);
        if (px < 0 || py < 0 || px >= doc->w * STAMP_ONE || py >= doc->h * STAMP_ONE) continue;
        if (best < 0 || p->z > d->papers[best].z) best = (int32_t)i;
    }
    return best;
}

static void bring_to_front(DeskState *d, uint32_t index) {
    for (uint32_t i = 0; i < d->paper_count; i++)
        if (d->papers[i].z > d->papers[index].z) d->papers[i].z--;
    d->papers[index].z = (uint8_t)(d->paper_count - 1);
}

static int32_t find_paper(const DeskState *d, int32_t id) {
    for (uint32_t i = 0; i < d->paper_count; i++)
        if (d->papers[i].id == id) return (int32_t)i;
    return -1;
}

// ---- input ----
static int32_t clamp(int32_t v, int32_t low, int32_t high) { return v < low ? low : v > high ? high : v; }

// The centre stays on the desk, so no paper leaves it by more than half its size.
static void follow_cursor(DeskState *d, Paper *p) {
    p->x = clamp(d->lens_x + d->grab_x, 0, CANVAS_W * POS_ONE);
    p->y = clamp(d->lens_y + d->grab_y, 0, CANVAS_H * POS_ONE);
}

static void zoom_lens(DeskState *d, int steps) {
    for (; steps > 0; steps--) d->lens_zoom_8_8 = d->lens_zoom_8_8 * 5 / 4;
    for (; steps < 0; steps++) d->lens_zoom_8_8 = d->lens_zoom_8_8 * 4 / 5;
    if (d->lens_zoom_8_8 < LENS_ZOOM_MIN) d->lens_zoom_8_8 = LENS_ZOOM_MIN;
    if (d->lens_zoom_8_8 > LENS_ZOOM_MAX) d->lens_zoom_8_8 = LENS_ZOOM_MAX;
}

// The mark a stamp leaves differs a little every time, but only because of where and when it was made.
static void add_ink(DeskState *d, const StampDef *stamp, const Paper *p, int32_t px, int32_t py) {
    if (d->stamp_count == MAX_STAMPS) {
        d->stamps_refused++;
        return;
    }
    uint32_t mix[3] = {(uint32_t)px, (uint32_t)py, d->tick};
    uint64_t h = hash_bytes(HASH_START, mix, sizeof mix);
    d->stamps[d->stamp_count++] = (StampRec){
        .paper_id = p->id,
        .art_id = stamp->number,
        .pressure = (uint16_t)(176 + (h >> 40) % 80),
        .x = px,
        .y = py,
        .angle = (uint16_t)(-p->angle + (int32_t)((h >> 48) % 1093) - 546),   // held level with the desk, 3 degrees either way
        .scale_8_8 = 256,
        .seed = (uint32_t)h,
        .tick = d->tick,
    };
}

bool desk_input(DeskState *d, const DocSet *docs, const InputFrame *in, ScriptStamp *stamp) {
    uint32_t held = input_buttons(in->buttons, 0), pressed = held & ~d->buttons_before;
    int wheel = input_wheel(in);
    d->buttons_before = held;
    d->lens_x = in->cursor_x;
    d->lens_y = in->cursor_y;
    d->lens_on = (in->keys & KEY_LENS) != 0;
    for (int n = 9; n > 0 && d->tool; n--)                  // of several keys the lowest one counts
        for (uint32_t i = 0; i < docs->stamp_count && in->keys & key_of_digit(n); i++)
            if (docs->stamps[i].key == n) d->tool = docs->stamps[i].number;

    if (!(held & BUTTON_LEFT)) d->held = -1;
    if (pressed & BUTTON_LEFT) {
        int32_t i = desk_paper_at(d, docs, d->lens_x, d->lens_y);
        if (i >= 0 && d->papers[i].slide_ticks == 0) {
            bring_to_front(d, (uint32_t)i);
            d->held = i;
            d->grab_x = d->papers[i].x - d->lens_x;
            d->grab_y = d->papers[i].y - d->lens_y;
        }
    }
    if (d->lens_on) {
        zoom_lens(d, wheel);
    } else if (d->held >= 0 && wheel) {
        uint16_t by = (uint16_t)(wheel * 1024);         // 1/64 turn, around the hand that holds the paper
        d->papers[d->held].angle = (uint16_t)(d->papers[d->held].angle + by);
        turn(by, &d->grab_x, &d->grab_y);
    }
    if (d->held >= 0) follow_cursor(d, &d->papers[d->held]);

    const StampDef *in_hand = desk_in_hand(d, docs);
    if (!(pressed & BUTTON_RIGHT) || !in_hand) return false;
    int32_t i = desk_paper_at(d, docs, d->lens_x, d->lens_y);
    if (i < 0) return false;
    const Paper *p = &d->papers[i];
    const DocDef *doc = desk_doc(docs, p->doc);
    int32_t px, py;
    desk_to_paper(p, doc, d->lens_x, d->lens_y, &px, &py);
    add_ink(d, in_hand, p, px, py);

    // The decision counts even when there is no room left for ink, or the shift could never end.
    *stamp = (ScriptStamp){.art = in_hand->name, .doc = doc->name, .paper = p->id,
                           .x = px / STAMP_ONE, .y = py / STAMP_ONE};
    for (uint32_t k = 0; k < doc->item_count; k++) {    // the first pixel of a region belongs to it, the one after the last does not
        const DocItem *it = &docs->items[doc->first_item + k];
        if (it->kind != DOC_REGION || px < it->x * STAMP_ONE || py < it->y * STAMP_ONE) continue;
        if (px >= (it->x + it->w) * STAMP_ONE || py >= (it->y + it->h) * STAMP_ONE) continue;
        stamp->region = it->text;
        stamp->value = it->value;
    }
    return true;
}

void desk_slides(DeskState *d) {
    for (uint32_t i = 0; i < d->paper_count; i++) {
        Paper *p = &d->papers[i];
        if (p->slide_ticks == 0) continue;
        int32_t n = p->slide_ticks + 1;                 // slows down evenly and lands exactly on the last tick
        p->x += (p->to_x - p->x) * 2 / n;
        p->y += (p->to_y - p->y) * 2 / n;
        p->slide_ticks--;
    }
}

// ---- what scripts can do ----
enum { FAR = 32000 };   // canvas units; keeps every product in desk_slides inside 32 bits

static bool refuse(const char **why, const char *text) {
    *why = text;
    return false;
}

static bool near_enough(int32_t x, int32_t y) { return x >= -FAR && x <= FAR && y >= -FAR && y <= FAR; }

int32_t desk_add_paper(DeskState *d, const DocSet *docs, const char *name, int32_t x, int32_t y, int32_t degrees, const char **why) {
    uint32_t hash = hash_name(name);
    if (desk_doc(docs, hash) == &BLANK) return refuse(why, "there is no document with this name in game.docs");
    if (d->paper_count == MAX_PAPERS) return refuse(why, "the desk is full: 32 papers");
    if (d->next_id > UINT16_MAX) return refuse(why, "too many papers in one shift");
    if (!near_enough(x, y)) return refuse(why, "this place is too far from the desk");
    Paper *p = &d->papers[d->paper_count];
    *p = (Paper){.x = x * POS_ONE, .y = y * POS_ONE, .doc = hash, .id = (uint16_t)d->next_id++, .z = (uint8_t)d->paper_count};
    p->to_x = p->x;
    p->to_y = p->y;
    int32_t turned = (degrees % 360 + 360) % 360;
    p->angle = (uint16_t)((turned * 65536 + 180) / 360);
    d->paper_count++;
    return p->id;
}

bool desk_slide_paper(DeskState *d, int32_t id, int32_t x, int32_t y, int32_t ticks, const char **why) {
    int32_t i = find_paper(d, id);
    if (i < 0) return refuse(why, "there is no paper with this id on the desk");
    if (!near_enough(x, y)) return refuse(why, "this place is too far from the desk");
    if (ticks < 0 || ticks > UINT16_MAX) return refuse(why, "ticks must be from 0 to 65535");
    Paper *p = &d->papers[i];
    if (d->held == i) d->held = -1;
    p->to_x = x * POS_ONE;
    p->to_y = y * POS_ONE;
    p->slide_ticks = (uint16_t)ticks;
    if (ticks == 0) {
        p->x = p->to_x;
        p->y = p->to_y;
    }
    return true;
}

bool desk_hold(DeskState *d, const DocSet *docs, const char *name, const char **why) {
    uint32_t i = 0;
    while (name && i < docs->stamp_count && strcmp(docs->stamps[i].name, name) != 0) i++;
    if (name && i == docs->stamp_count) return refuse(why, "there is no stamp with this name in game.stamps");
    d->tool = name ? docs->stamps[i].number : 0;
    return true;
}

bool desk_clear_stamps(DeskState *d, int32_t id, const char **why) {
    if (find_paper(d, id) < 0) return refuse(why, "there is no paper with this id on the desk");
    uint32_t kept = 0;
    for (uint32_t i = 0; i < d->stamp_count; i++)
        if (d->stamps[i].paper_id != (uint32_t)id) d->stamps[kept++] = d->stamps[i];
    d->stamp_count = kept;
    return true;
}

bool desk_remove_paper(DeskState *d, int32_t id, const char **why) {
    int32_t at = find_paper(d, id);
    if (at < 0) return refuse(why, "there is no paper with this id on the desk");
    desk_clear_stamps(d, id, why);
    bring_to_front(d, (uint32_t)at);                    // the others close ranks
    if (d->held == at) d->held = -1;
    else if (d->held > at) d->held--;
    d->paper_count--;
    memmove(&d->papers[at], &d->papers[at + 1], (d->paper_count - (uint32_t)at) * sizeof(Paper));

    uint32_t kept = 0;
    for (uint32_t i = 0; i < d->field_count; i++)
        if (d->fields[i].paper_id != id) d->fields[kept++] = d->fields[i];
    d->field_count = kept;
    return true;
}

bool desk_set_text(DeskState *d, const DocSet *docs, int32_t id, const char *field, const char *text, const char **why) {
    int32_t at = find_paper(d, id);
    if (at < 0) return refuse(why, "there is no paper with this id on the desk");
    const DocDef *doc = desk_doc(docs, d->papers[at].doc);
    bool known = false;
    for (uint32_t k = 0; k < doc->item_count; k++) {
        const DocItem *it = &docs->items[doc->first_item + k];
        known |= it->kind == DOC_FIELD && strcmp(it->text, field) == 0;
    }
    if (!known) return refuse(why, "this document has no field with this name");
    size_t bytes = strlen(text);
    if (bytes >= FIELD_TEXT_BYTES) return refuse(why, "the text is longer than 155 bytes");

    uint16_t key = desk_field_key(field);
    uint32_t i = 0;
    while (i < d->field_count && (d->fields[i].paper_id != id || d->fields[i].field != key)) i++;
    if (i == MAX_FIELDS) return refuse(why, "too many filled-in fields on the desk: 64");
    if (i == d->field_count) d->field_count++;
    d->fields[i] = (FieldText){.paper_id = (uint16_t)id, .field = key};
    memcpy(d->fields[i].text, text, bytes);
    return true;
}

// ---- saving: named fields in a fixed order, little endian ----
typedef struct { uint8_t *out; const uint8_t *in; size_t at, cap; bool ok; } Bytes;

// One function for both directions, so saving and loading cannot disagree about the format.
static void number(Bytes *b, void *value, size_t bytes) {
    if (!b->ok || b->cap - b->at < bytes) {
        b->ok = false;
        return;
    }
    if (b->out) memcpy(b->out + b->at, value, bytes);
    else memcpy(value, b->in + b->at, bytes);
    b->at += bytes;
}
#define N(field) number(b, &(field), sizeof(field))

static void hand_bytes(Bytes *b, DeskState *d) {
    N(d->tick); N(d->next_id); N(d->held); N(d->grab_x); N(d->grab_y); N(d->lens_x); N(d->lens_y);
    N(d->lens_on); N(d->lens_zoom_8_8); N(d->tool); N(d->stamps_refused); N(d->buttons_before);
}

static void papers_bytes(Bytes *b, DeskState *d) {
    N(d->paper_count);
    if (d->paper_count > MAX_PAPERS) b->ok = false;
    for (uint32_t i = 0; b->ok && i < d->paper_count; i++) {
        Paper *p = &d->papers[i];
        N(p->x); N(p->y); N(p->to_x); N(p->to_y); N(p->doc); N(p->angle); N(p->id); N(p->slide_ticks); N(p->z); N(p->flags);
    }
}

static void stamps_bytes(Bytes *b, DeskState *d) {
    N(d->stamp_count);
    if (d->stamp_count > MAX_STAMPS) b->ok = false;
    for (uint32_t i = 0; b->ok && i < d->stamp_count; i++) {
        StampRec *s = &d->stamps[i];
        N(s->paper_id); N(s->art_id); N(s->pressure); N(s->x); N(s->y); N(s->angle); N(s->scale_8_8); N(s->seed); N(s->tick);
    }
}

static void fields_bytes(Bytes *b, DeskState *d) {
    N(d->field_count);
    if (d->field_count > MAX_FIELDS) b->ok = false;
    for (uint32_t i = 0; b->ok && i < d->field_count; i++) {
        FieldText *f = &d->fields[i];
        N(f->paper_id); N(f->field);
        number(b, f->text, sizeof f->text);
    }
}

size_t desk_save(const DeskState *d, void *dst, size_t cap) {
    Bytes b = {.out = dst, .cap = cap, .ok = true};
    DeskState *readable = (DeskState *)d;               // writing out changes nothing
    hand_bytes(&b, readable);
    papers_bytes(&b, readable);
    stamps_bytes(&b, readable);
    fields_bytes(&b, readable);
    return b.ok ? b.at : 0;
}

// Everything the rest of this file takes for granted.
static bool sane(const DeskState *d) {
    const int32_t far = FAR * POS_ONE;
    if (d->held < -1 || d->held >= (int32_t)d->paper_count) return false;
    if (d->tool > UINT16_MAX) return false;
    if (d->lens_on > 1 || d->lens_zoom_8_8 < LENS_ZOOM_MIN || d->lens_zoom_8_8 > LENS_ZOOM_MAX) return false;
    if (d->buttons_before > 255 || d->next_id < 1 || d->next_id > UINT16_MAX + 1u) return false;
    if (d->lens_x != (int16_t)d->lens_x || d->lens_y != (int16_t)d->lens_y) return false;
    if (d->grab_x < -far || d->grab_x > far || d->grab_y < -far || d->grab_y > far) return false;
    uint32_t depths = 0;
    for (uint32_t i = 0; i < d->paper_count; i++) {
        const Paper *p = &d->papers[i];
        if (p->x < -far || p->x > far || p->y < -far || p->y > far) return false;
        if (p->to_x < -far || p->to_x > far || p->to_y < -far || p->to_y > far) return false;
        if (p->id == 0 || p->id >= d->next_id || (i && p->id <= p[-1].id)) return false;
        if (p->z >= d->paper_count || depths >> p->z & 1) return false;
        depths |= 1u << p->z;
    }
    for (uint32_t i = 0; i < d->stamp_count; i++) {
        const StampRec *s = &d->stamps[i];
        if (s->paper_id > UINT16_MAX || find_paper(d, (int32_t)s->paper_id) < 0) return false;
        if (s->art_id == 0) return false;                   // which others there are is for the scripts to say, and they may have changed
    }
    for (uint32_t i = 0; i < d->field_count; i++) {
        const FieldText *f = &d->fields[i];
        if (find_paper(d, f->paper_id) < 0) return false;
        size_t n = 0;
        while (n < sizeof f->text && f->text[n]) n++;
        if (n == sizeof f->text) return false;
        for (; n < sizeof f->text; n++)
            if (f->text[n]) return false;               // hidden bytes would make equal desks hash differently
    }
    return true;
}

bool desk_load(DeskState *d, const void *src, size_t len) {
    static _Thread_local DeskState fresh;
    memset(&fresh, 0, sizeof fresh);
    Bytes b = {.in = src, .cap = len, .ok = true};
    hand_bytes(&b, &fresh);
    papers_bytes(&b, &fresh);
    stamps_bytes(&b, &fresh);
    fields_bytes(&b, &fresh);
    if (!b.ok || b.at != len || !sane(&fresh)) return false;
    *d = fresh;
    return true;
}

uint32_t desk_sections(const DeskState *d, SimSection out[4]) {
    static void (*const parts[4])(Bytes *, DeskState *) = {hand_bytes, papers_bytes, stamps_bytes, fields_bytes};
    static const char *const names[4] = {"desk hand and lens", "desk papers", "desk stamps", "desk texts"};
    static _Thread_local uint8_t bytes[MAX_FIELDS * sizeof(FieldText) + 64];
    _Static_assert(sizeof bytes > MAX_STAMPS * sizeof(StampRec) + 64, "the largest section fits");
    for (int i = 0; i < 4; i++) {
        Bytes b = {.out = bytes, .cap = sizeof bytes, .ok = true};
        parts[i](&b, (DeskState *)d);
        assert(b.ok);
        out[i] = (SimSection){names[i], hash_bytes(HASH_START, bytes, b.at)};
    }
    return 4;
}
