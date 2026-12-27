// The desk without the script: every function here works on plain numbers and is tested on its own.
#include "desk/desk.h"
#include <assert.h>
#include <string.h>

// A document can disappear when scripts are reloaded. Its papers stay on the desk as blank sheets.
static const DocDef BLANK = {.name = "?", .w = 400, .h = 300, .page_count = 1};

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

uint16_t desk_field_key(const char *name) { return doc_key(DOC_FIELD, name); }
uint16_t desk_picture_key(const char *name) { return doc_key(DOC_PICTURE, name); }

uint32_t desk_page(const Paper *p, const DocDef *doc) {
    const uint32_t page = p->flags >> 4;
    return page < doc->page_count ? page : doc->page_count ? doc->page_count - 1 : 0;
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

// Papers in some areas are drawn smaller. Everything about a paper is kept in full size, and these two go there and back:
// desk_grab(full_size(v, share), share) is v again, so taking a small paper up does not move it.
static int32_t full_size(int32_t v, int32_t share) {
    const int64_t n = (int64_t)v * SHARE_ONE + share / 2;
    return (int32_t)(n / share - (n % share < 0));
}
int32_t desk_grab(int32_t grab, int32_t share) { return round_shift((int64_t)grab * share, 8); }
_Static_assert(SHARE_ONE == 1 << 8, "desk_grab shifts by it");

int32_t desk_area_at(const DocSet *docs, int32_t x, int32_t y) {
    for (uint32_t i = 0; i < docs->desk.area_count; i++) {
        const DeskArea *a = &docs->desk.areas[i];
        if (x >= a->x * POS_ONE && y >= a->y * POS_ONE && x < (a->x + a->w) * POS_ONE && y < (a->y + a->h) * POS_ONE) return (int32_t)i;
    }
    return -1;
}

// A paper has the size of the area its middle lies in. In the hand it is the area of the hand: a large sheet that shrinks draws its
// own middle towards the hand, and would jump back and forth at the edge.
int32_t desk_share(const DeskState *d, const DocSet *docs, uint32_t index) {
    const Paper *p = &d->papers[index];
    const int32_t area = d->held == (int32_t)index && d->press.flags ? d->press.area - 1 : desk_area_at(docs, p->x, p->y);
    return area >= 0 && area < (int32_t)docs->desk.area_count ? docs->desk.areas[area].share : SHARE_ONE;
}

void desk_to_paper(const Paper *p, const DocDef *doc, int32_t share, int32_t x, int32_t y, int32_t *px, int32_t *py) {
    const int32_t up = STAMP_ONE / POS_ONE;
    int32_t dx = (x - p->x) * up, dy = (y - p->y) * up;
    turn((uint16_t)-p->angle, &dx, &dy);
    *px = full_size(dx, share) + doc->w * STAMP_ONE / 2;
    *py = full_size(dy, share) + doc->h * STAMP_ONE / 2;
}

static bool covers(const DeskState *d, const DocSet *docs, uint32_t index, int32_t x, int32_t y) {
    const Paper *p = &d->papers[index];
    const DocDef *doc = desk_doc(docs, p->doc);
    int32_t px, py;
    desk_to_paper(p, doc, desk_share(d, docs, index), x, y, &px, &py);
    return px >= 0 && py >= 0 && px < doc->w * STAMP_ONE && py < doc->h * STAMP_ONE;
}

int32_t desk_paper_at(const DeskState *d, const DocSet *docs, int32_t x, int32_t y) {
    int32_t best = -1;
    for (uint32_t i = 0; i < d->paper_count; i++)
        if ((best < 0 || d->papers[i].z > d->papers[best].z) && covers(d, docs, i, x, y)) best = (int32_t)i;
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
static void follow_cursor(DeskState *d, const DocSet *docs) {
    const int32_t share = desk_share(d, docs, (uint32_t)d->held);
    Paper *p = &d->papers[d->held];
    p->x = clamp(d->lens_x + desk_grab(d->grab_x, share), 0, CANVAS_W * POS_ONE);
    p->y = clamp(d->lens_y + desk_grab(d->grab_y, share), 0, CANVAS_H * POS_ONE);
}

enum { CLICK_REACH = 6 * POS_ONE };     // so far a hand may slip and it still is a click

static void press_left(DeskState *d, const DocSet *docs) {
    const int32_t i = desk_paper_at(d, docs, d->lens_x, d->lens_y);
    if (docs->hears_hand || docs->desk.area_count) d->press = (Press){.x = d->lens_x, .y = d->lens_y, .at_x = d->lens_x, .at_y = d->lens_y, .flags = PRESS_ON};
    if (i < 0) return;
    Paper *p = &d->papers[i];
    const int32_t share = desk_share(d, docs, (uint32_t)i);
    if (d->press.flags) {
        d->press.paper = p->id;
        desk_to_paper(p, desk_doc(docs, p->doc), share, d->lens_x, d->lens_y, &d->press.at_x, &d->press.at_y);
    }
    if (p->slide_ticks || p->flags & PAPER_LOCKED) return;
    if (d->press.flags) d->press.area = (uint8_t)(desk_area_at(docs, p->x, p->y) + 1);
    bring_to_front(d, (uint32_t)i);
    d->held = i;
    d->grab_x = full_size(p->x - d->lens_x, share);
    d->grab_y = full_size(p->y - d->lens_y, share);
}

static void moved_far(DeskState *d) {
    const int32_t dx = d->lens_x - d->press.x, dy = d->lens_y - d->press.y;
    if (d->press.flags && (dx > CLICK_REACH || dx < -CLICK_REACH || dy > CLICK_REACH || dy < -CLICK_REACH)) d->press.flags |= PRESS_MOVED;
}

// A paper stays in the area where the hand lets it go, also when it was held at its edge and its middle is outside.
static Press let_go(DeskState *d, const DocSet *docs) {
    Press ended = d->press;
    if (d->held >= 0 && ended.flags) {
        ended.flags |= PRESS_CARRIED;
        if (ended.area && ended.area <= docs->desk.area_count) {
            const DeskArea *a = &docs->desk.areas[ended.area - 1];
            Paper *p = &d->papers[d->held];
            p->x = clamp(p->x, a->x * POS_ONE, (a->x + a->w) * POS_ONE - 1);
            p->y = clamp(p->y, a->y * POS_ONE, (a->y + a->h) * POS_ONE - 1);
        }
    }
    d->held = -1;
    d->press = (Press){0};
    return ended;
}

static void zoom_lens(DeskState *d, int steps) {
    for (; steps > 0; steps--) d->lens_zoom_8_8 = d->lens_zoom_8_8 * 5 / 4;
    for (; steps < 0; steps++) d->lens_zoom_8_8 = d->lens_zoom_8_8 * 4 / 5;
    if (d->lens_zoom_8_8 < LENS_ZOOM_MIN) d->lens_zoom_8_8 = LENS_ZOOM_MIN;
    if (d->lens_zoom_8_8 > LENS_ZOOM_MAX) d->lens_zoom_8_8 = LENS_ZOOM_MAX;
}

// The mark a stamp leaves differs a little every time, but only because of where and when it was made.
static void add_ink(DeskState *d, const StampDef *stamp, const Paper *p, uint32_t page, int32_t px, int32_t py) {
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
        .page = page,
    };
}

static void find_region(const DocSet *docs, const DocDef *doc, uint32_t page, int32_t px, int32_t py, ScriptStamp *out) {
    out->page = (int32_t)page + 1;
    for (uint32_t k = 0; k < doc->item_count; k++) {    // the first pixel of a region belongs to it, the one after the last does not
        const DocItem *it = &docs->items[doc->first_item + k];
        if (it->kind != DOC_REGION || it->page != page || px < it->x * STAMP_ONE || py < it->y * STAMP_ONE) continue;
        if (px >= (it->x + it->w) * STAMP_ONE || py >= (it->y + it->h) * STAMP_ONE) continue;
        out->region = it->text;
        out->value = it->value;
    }
}

bool desk_input(DeskState *d, const DocSet *docs, const InputFrame *in, ScriptStamp *stamp, Press *ended) {
    uint32_t held = input_buttons(in->buttons, 0), pressed = held & ~d->buttons_before;
    int wheel = input_wheel(in);
    d->buttons_before = held;
    d->lens_x = in->cursor_x;
    d->lens_y = in->cursor_y;
    d->lens_shut = d->lens_shut && in->keys & KEY_LENS;
    d->lens_on = in->keys & KEY_LENS && !d->lens_shut;
    for (int n = 9; n > 0 && d->tool; n--)                  // of several keys the lowest one counts
        for (uint32_t i = 0; i < docs->stamp_count && in->keys & key_of_digit(n); i++)
            if (docs->stamps[i].key == n) d->tool = docs->stamps[i].number;

    *ended = held & BUTTON_LEFT ? (Press){0} : let_go(d, docs);
    if (pressed & BUTTON_LEFT) press_left(d, docs);
    moved_far(d);
    if (d->lens_on) {
        zoom_lens(d, wheel);
    } else if (d->held >= 0 && wheel) {
        uint16_t by = (uint16_t)(wheel * 1024);         // 1/64 turn, around the hand that holds the paper
        d->papers[d->held].angle = (uint16_t)(d->papers[d->held].angle + by);
        turn(by, &d->grab_x, &d->grab_y);
        if (d->press.flags) d->press.flags |= PRESS_MOVED;
    }
    if (d->press.flags & PRESS_MOVED && d->held >= 0) d->press.area = (uint8_t)(desk_area_at(docs, d->lens_x, d->lens_y) + 1);
    if (d->held >= 0) follow_cursor(d, docs);

    const StampDef *in_hand = desk_in_hand(d, docs);
    if (!(pressed & BUTTON_RIGHT) || !in_hand) return false;
    int32_t i = desk_paper_at(d, docs, d->lens_x, d->lens_y);
    if (i < 0) return false;
    const Paper *p = &d->papers[i];
    const DocDef *doc = desk_doc(docs, p->doc);
    int32_t px, py;
    desk_to_paper(p, doc, desk_share(d, docs, (uint32_t)i), d->lens_x, d->lens_y, &px, &py);
    const uint32_t page = desk_page(p, doc);
    add_ink(d, in_hand, p, page, px, py);

    // The decision counts even when there is no room left for ink, or the shift could never end.
    *stamp = (ScriptStamp){.art = in_hand->name, .doc = doc->name, .paper = p->id,
                           .x = px / STAMP_ONE, .y = py / STAMP_ONE};
    find_region(docs, doc, page, px, py, stamp);
    return true;
}

HandDid desk_let_go(const DeskState *d, const DocSet *docs, const Press *ended, ScriptStamp *click, ScriptPaper *drop) {
    const int32_t i = ended->paper ? find_paper(d, ended->paper) : -1;
    if (!ended->flags || (ended->paper && i < 0)) return HAND_NOTHING;
    if (ended->flags & PRESS_MOVED) return ended->flags & PRESS_CARRIED && desk_paper(d, docs, ended->paper, drop) ? HAND_DROP : HAND_NOTHING;
    if (i < 0) {
        *click = (ScriptStamp){.x = ended->at_x >> 4, .y = ended->at_y >> 4};       // as input.x: also left of the desk to the lower number
        return HAND_CLICK;
    }
    const DocDef *doc = desk_doc(docs, d->papers[i].doc);
    *click = (ScriptStamp){.doc = doc->name, .paper = ended->paper, .x = ended->at_x / STAMP_ONE, .y = ended->at_y / STAMP_ONE};
    find_region(docs, doc, desk_page(&d->papers[i], doc), ended->at_x, ended->at_y, click);
    return HAND_CLICK;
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
enum { FAR_ON_PAPER = 1 << 24 };        // 1/64 document units: far more than any paper is wide

static bool refuse(const char **why, const char *text) {
    *why = text;
    return false;
}

static bool near_enough(int32_t x, int32_t y) { return x >= -FAR && x <= FAR && y >= -FAR && y <= FAR; }

// After 65,535 papers in one game the numbers begin again, without those that lie there: so a number that a script still keeps is not soon somebody
// else's. next_id goes round once more above them, and every id stays below it.
enum { IDS = UINT16_MAX };
static uint16_t next_number(DeskState *d) {
    uint32_t id;
    do {
        id = (d->next_id - 1) % IDS + 1;
        d->next_id = d->next_id == 2 * IDS ? IDS + 1 : d->next_id + 1;
    } while (find_paper(d, (int32_t)id) >= 0);
    return (uint16_t)id;
}

int32_t desk_add_paper(DeskState *d, const DocSet *docs, const char *name, int32_t x, int32_t y, int32_t degrees, const char **why) {
    uint32_t hash = hash_name(name);
    if (desk_doc(docs, hash) == &BLANK) return refuse(why, "there is no document with this name in game.docs");
    if (d->paper_count == MAX_PAPERS) return refuse(why, "the desk is full: 64 papers");
    if (!near_enough(x, y)) return refuse(why, "this place is too far from the desk");
    const uint16_t id = next_number(d);
    uint32_t at = d->paper_count;
    while (at > 0 && d->papers[at - 1].id > id) at--;               // they lie by rising id
    memmove(&d->papers[at + 1], &d->papers[at], (d->paper_count - at) * sizeof(Paper));
    if (d->held >= (int32_t)at) d->held++;
    Paper *p = &d->papers[at];
    *p = (Paper){.x = x * POS_ONE, .y = y * POS_ONE, .doc = hash, .id = id, .z = (uint8_t)d->paper_count};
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

void desk_close_lens(DeskState *d) { d->lens_on = 0, d->lens_shut = 1; }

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

bool desk_raise_paper(DeskState *d, int32_t id, const char **why) {
    const int32_t at = find_paper(d, id);
    if (at < 0) return refuse(why, "there is no paper with this id on the desk");
    bring_to_front(d, (uint32_t)at);
    if (d->held >= 0) bring_to_front(d, (uint32_t)d->held);
    return true;
}

bool desk_lock_paper(DeskState *d, int32_t id, bool on, const char **why) {
    const int32_t at = find_paper(d, id);
    if (at < 0) return refuse(why, "there is no paper with this id on the desk");
    if (on && d->held == at) d->held = -1;
    d->papers[at].flags = (uint8_t)((d->papers[at].flags & ~PAPER_LOCKED) | (on ? PAPER_LOCKED : 0));
    return true;
}

bool desk_set_page(DeskState *d, const DocSet *docs, int32_t id, int32_t page, const char **why) {
    const int32_t at = find_paper(d, id);
    if (at < 0) return refuse(why, "there is no paper with this id on the desk");
    if (page < 1 || (uint32_t)page > desk_doc(docs, d->papers[at].doc)->page_count) return refuse(why, "this document has not so many pages");
    d->papers[at].flags = (uint8_t)((d->papers[at].flags & ~PAPER_PAGE) | (page - 1) << 4);
    return true;
}

bool desk_paper(const DeskState *d, const DocSet *docs, int32_t id, ScriptPaper *out) {
    const int32_t at = find_paper(d, id);
    if (at < 0) return false;
    const Paper *p = &d->papers[at], *below = NULL, *higher = NULL;
    for (uint32_t i = 0; i < d->paper_count; i++) {
        const Paper *q = &d->papers[i];
        if ((int32_t)i == at || !covers(d, docs, i, p->x, p->y)) continue;
        if (q->z < p->z && (!below || q->z > below->z)) below = q;
        if (q->z > p->z && (!higher || q->z < higher->z)) higher = q;
    }
    const int32_t area = d->held == at && d->press.flags ? d->press.area - 1 : desk_area_at(docs, p->x, p->y);
    *out = (ScriptPaper){
        .doc = desk_doc(docs, p->doc)->name, .area = area >= 0 && area < (int32_t)docs->desk.area_count ? docs->desk.areas[area].name : NULL,
        .id = id, .x = p->x / POS_ONE, .y = p->y / POS_ONE, .angle = (p->angle * 360 + 32768) / 65536 % 360,
        .over = below ? below->id : 0, .above = higher ? higher->id : 0, .held = d->held == at, .locked = (p->flags & PAPER_LOCKED) != 0,
        .page = (int32_t)desk_page(p, desk_doc(docs, p->doc)) + 1,
    };
    return true;
}

int32_t desk_nth_paper(const DeskState *d, const DocSet *docs, const char *doc, uint32_t nth, const char **why) {
    const uint32_t hash = doc ? hash_name(doc) : 0;
    if (doc && desk_doc(docs, hash) == &BLANK) {
        refuse(why, "there is no document with this name in game.docs");
        return -1;
    }
    for (uint32_t z = 0; z < d->paper_count; z++)
        for (uint32_t i = 0; i < d->paper_count; i++)
            if (d->papers[i].z == z && (!doc || d->papers[i].doc == hash) && nth-- == 0) return d->papers[i].id;
    return 0;
}

static bool has_item(const DocSet *docs, const DocDef *doc, DocBlockKind kind, const char *name) {
    for (uint32_t k = 0; k < doc->item_count; k++) {
        const DocItem *it = &docs->items[doc->first_item + k];
        if (it->kind == kind && strcmp(it->text, name) == 0) return true;
    }
    return false;
}

static uint32_t find_text(const DeskState *d, int32_t id, uint16_t key) {      // field_count when there is none
    uint32_t i = 0;
    while (i < d->field_count && (d->fields[i].paper_id != id || d->fields[i].field != key)) i++;
    return i;
}

static bool keep_text(DeskState *d, int32_t id, uint16_t key, const char *text, const char **why) {
    const size_t bytes = strlen(text);
    if (bytes >= FIELD_TEXT_BYTES) return refuse(why, "the text is longer than 155 bytes");
    const uint32_t i = find_text(d, id, key);
    if (i == MAX_FIELDS) return refuse(why, "too many filled-in fields and pictures on the desk: 256");
    if (i == d->field_count) d->field_count++;
    d->fields[i] = (FieldText){.paper_id = (uint16_t)id, .field = key};
    memcpy(d->fields[i].text, text, bytes);
    return true;
}

bool desk_set_text(DeskState *d, const DocSet *docs, int32_t id, const char *field, const char *text, const char **why) {
    const int32_t at = find_paper(d, id);
    if (at < 0) return refuse(why, "there is no paper with this id on the desk");
    if (!has_item(docs, desk_doc(docs, d->papers[at].doc), DOC_FIELD, field)) return refuse(why, "this document has no field with this name");
    return keep_text(d, id, desk_field_key(field), text, why);
}

bool desk_set_picture(DeskState *d, const DocSet *docs, int32_t id, const char *name, const char *picture, const char **why) {
    const int32_t at = find_paper(d, id);
    if (at < 0) return refuse(why, "there is no paper with this id on the desk");
    if (!name[0] || !has_item(docs, desk_doc(docs, d->papers[at].doc), DOC_PICTURE, name)) return refuse(why, "this document has no picture with this name");
    const uint16_t key = desk_picture_key(name);
    if (picture) return keep_text(d, id, key, picture, why);
    const uint32_t i = find_text(d, id, key);
    if (i == d->field_count) return true;
    d->field_count--;
    memmove(&d->fields[i], &d->fields[i + 1], (d->field_count - i) * sizeof *d->fields);
    return true;
}

const char *desk_shown_picture(const DeskState *d, const Paper *p, const DocItem *item) {
    const uint32_t i = item->text[0] ? find_text(d, p->id, desk_picture_key(item->text)) : d->field_count;
    return i < d->field_count ? d->fields[i].text : item->picture;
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

// The press is only there while there is one, and then lens_on has the bit PRESSED: a desk where nobody asks for it is saved as in v0.1.
// The bit SHUT is that of a game which closes the lens.
static void hand_bytes(Bytes *b, DeskState *d) {
    enum { PRESSED = 2, SHUT = 4 };
    uint32_t lens = d->lens_on | (d->press.flags ? PRESSED : 0) | (d->lens_shut ? SHUT : 0);
    N(d->tick); N(d->next_id); N(d->held); N(d->grab_x); N(d->grab_y); N(d->lens_x); N(d->lens_y);
    N(lens); N(d->lens_zoom_8_8); N(d->tool); N(d->stamps_refused); N(d->buttons_before);
    if (b->in) d->lens_on = lens & ~(uint32_t)(PRESSED | SHUT), d->lens_shut = (lens & SHUT) != 0;
    if (!(lens & PRESSED)) return;
    Press *p = &d->press;
    N(p->x); N(p->y); N(p->at_x); N(p->at_y); N(p->paper); N(p->area); N(p->flags);
    if (!(p->flags & PRESS_ON)) b->ok = false;          // only one way to write a desk is right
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
        uint16_t ink = (uint16_t)(s->pressure | s->page << 12);         // so that a save of a desk without pages is what it always was
        N(s->paper_id); N(s->art_id); N(ink); N(s->x); N(s->y); N(s->angle); N(s->scale_8_8); N(s->seed); N(s->tick);
        if (b->in) s->pressure = ink & 0xFFF, s->page = ink >> 12;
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
    if (d->lens_on > 1 || (d->lens_on && d->lens_shut) || d->lens_zoom_8_8 < LENS_ZOOM_MIN || d->lens_zoom_8_8 > LENS_ZOOM_MAX) return false;
    if (d->buttons_before > 255 || d->next_id < 1 || d->next_id > 2 * IDS) return false;
    if (d->lens_x != (int16_t)d->lens_x || d->lens_y != (int16_t)d->lens_y) return false;
    if (d->grab_x < -far || d->grab_x > far || d->grab_y < -far || d->grab_y > far) return false;
    uint64_t depths = 0;
    _Static_assert(MAX_PAPERS <= 64, "one bit for each");
    for (uint32_t i = 0; i < d->paper_count; i++) {
        const Paper *p = &d->papers[i];
        if (p->x < -far || p->x > far || p->y < -far || p->y > far) return false;
        if (p->to_x < -far || p->to_x > far || p->to_y < -far || p->to_y > far) return false;
        if (p->id == 0 || p->id >= d->next_id || (i && p->id <= p[-1].id)) return false;
        if (p->z >= d->paper_count || depths >> p->z & 1) return false;
        depths |= (uint64_t)1 << p->z;
        if (p->flags & ~(PAPER_LOCKED | PAPER_PAGE)) return false;
    }
    const Press *press = &d->press;
    if (press->flags & ~(PRESS_ON | PRESS_MOVED) || press->area > DESK_AREAS || press->paper >= d->next_id) return false;
    if (press->x != (int16_t)press->x || press->y != (int16_t)press->y || press->at_x < -FAR_ON_PAPER || press->at_x > FAR_ON_PAPER || press->at_y < -FAR_ON_PAPER || press->at_y > FAR_ON_PAPER) return false;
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
