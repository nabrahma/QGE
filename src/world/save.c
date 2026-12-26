// Saving, loading and hashing. One function writes, reads and hashes each part, so the three cannot disagree. A thing is
// saved as what differs from the default, by the property table: a new property needs no change here.
#include "world/inner.h"
#include <assert.h>
#include <string.h>

enum { MAGIC = 0x57454751, VERSION = 3 };                          // "QGEW"

typedef struct { uint8_t *out; const uint8_t *in; size_t at, cap; uint64_t hash; bool ok; } Bytes;   // neither out nor in: hash

static void bytes(Bytes *b, void *value, size_t count) {
    if (!b->out && !b->in) {
        b->hash = hash_bytes(b->hash, value, count);
        return;
    }
    if (!b->ok || b->cap - b->at < count) {
        b->ok = false;
        return;
    }
    if (b->out) memcpy(b->out + b->at, value, count);
    else memcpy(value, b->in + b->at, count);
    b->at += count;
}
#define N(field) bytes(b, &(field), sizeof(field))

static void expect(Bytes *b, bool right) { if (b->in && !right) b->ok = false; }
static bool in_range(float v, float low, float high) { return v >= low && v <= high; }     // false for NaN

// Length and characters. In the struct, zeros follow up to its end.
static void text_bytes(Bytes *b, char *text, size_t cap) {
    uint8_t length = b->in ? 0 : (uint8_t)strlen(text);
    N(length);
    expect(b, length < cap);
    if (!b->ok) return;
    if (b->in) memset(text, 0, cap);
    bytes(b, text, length);
    expect(b, text_ok(text, length));
}

// A property that is saved must differ from the default, or one world would have two saves.
static void prop_bytes(Bytes *b, const Prop *p, void *owner, const void *fallback) {
    char *at = (char *)owner + p->at;
    const PropValue before = prop_load(p, fallback);
    if (p->kind == PROP_TEXT || p->kind == PROP_ASSET) text_bytes(b, at, p->bytes);
    else bytes(b, at, p->bytes);
    if (!b->in || !b->ok) return;
    if ((p->kind == PROP_YES_NO || p->kind == PROP_CHOICE) && *(uint8_t *)at > p->high) {   // first: a choice without a name cannot be loaded
        b->ok = false;
        return;
    }
    PropValue v = prop_load(p, owner);
    const uint32_t length = v.bytes;
    if (p->kind == PROP_CHOICE) v.text = NULL;
    expect(b, prop_check(p, &v, NULL) && v.bytes == length);
    expect(b, before.bytes != length || memcmp(at, (const char *)fallback + p->at, p->bytes) != 0);
}

static void table_bytes(Bytes *b, const PropTable *table, void *owner, const void *fallback, Given *given) {
    Given differs = {0};
    for (uint32_t i = 0; i < table->count && !b->in; i++) {
        const Prop *p = &table->props[i];
        if (memcmp((char *)owner + p->at, (const char *)fallback + p->at, p->bytes) != 0) given_put(&differs, i, true);
    }
    for (int k = 0; k < 2; k++) N(differs.bits[k]);
    for (int k = 0; k < 2; k++) N(given->bits[k]);
    for (uint32_t i = table->count; i < 128; i++) expect(b, !given_has(differs, i) && !given_has(*given, i));
    for (uint32_t i = 0; i < table->count && b->ok; i++)
        if (given_has(differs, i)) prop_bytes(b, &table->props[i], owner, fallback);
}

// ---- section 1: the things ----
static void things_bytes(Bytes *b, World *w) {
    N(w->count);
    expect(b, w->count <= MAX_THINGS);
    for (uint32_t i = 0; b->ok && i < w->count; i++) {
        Thing *t = &w->things[i];
        if (b->in) *t = *thing_default();
        table_bytes(b, &THING_TABLE, t, thing_default(), &t->given);
        expect(b, t->id > (i ? t[-1].id : 0) && t->id < w->next_id);
        uint8_t kept = (t->fade_from ? 1 : 0) | (t->contact || t->drops ? 2 : 0) | (t->stands_on ? 4 : 0);      // what is not in the table
        N(kept);
        expect(b, kept <= 7 && (kept & 1 || t->fade_ticks == 0));
        if (kept & 1) {
            N(t->fade_from);
            expect(b, t->fade_from > 0 && t->fade_from <= 3600 && t->fade_ticks <= t->fade_from);
        }
        if (kept & 2) {
            N(t->contact); N(t->drops);
            expect(b, t->contact <= CONTACT_ALL && (t->contact || t->drops));
        }
        if (kept & 4) {
            N(t->stands_on);
            expect(b, t->stands_on > 0 && t->stands_on < w->next_id);
        }
    }
}

// Only for its things, and only what is used: a room in which nothing blends is as small as ever.
static void clip_bytes(Bytes *b, char clip[THING_NAME], float *time, float *speed, float *length, bool *loop) {
    text_bytes(b, clip, THING_NAME);
    N(*time); N(*speed); N(*length);
    uint8_t round = *loop;
    N(round);
    *loop = round != 0;
    expect(b, clip[0] && round <= 1 && in_range(*time, 0, 1e6f) && in_range(*speed, 0, 10) && in_range(*length, 0, 3600));
}

static void figures_bytes(Bytes *b, World *w) {
    N(w->figure_count);
    expect(b, w->figure_count <= MAX_FIGURES);
    for (uint32_t i = 0; b->ok && i < w->figure_count; i++) {
        Figure *f = &w->figures[i];
        if (b->in) memset(f, 0, sizeof *f);
        N(f->id);
        expect(b, (i == 0 || f->id > f[-1].id) && world_index(w, f->id) != NO_THING);
        uint8_t kept = (f->with[0] ? 1 : 0) | (f->aim[0] ? 2 : 0), pasts = 0, layers = 0;
        while (pasts < CLIP_PASTS && f->past[pasts].clip[0]) pasts++;
        while (layers < CLIP_LAYERS && f->layers[layers].clip[0]) layers++;
        N(kept); N(pasts); N(layers);
        expect(b, kept <= 3 && pasts <= CLIP_PASTS && layers <= CLIP_LAYERS);
        if (!b->ok) return;
        if (kept & 1) {
            text_bytes(b, f->with, sizeof f->with);
            N(f->share);
            expect(b, f->with[0] && f->share > 0 && f->share <= 1);
        }
        if (kept & 2) {
            text_bytes(b, f->aim, sizeof f->aim);
            N(f->aim_turn); N(f->aim_pitch); N(f->to_turn); N(f->to_pitch);
            expect(b, f->aim[0] && in_range(f->aim_turn, -180, 180) && in_range(f->aim_pitch, -90, 90) && in_range(f->to_turn, -180, 180) && in_range(f->to_pitch, -90, 90));
        }
        for (uint8_t k = 0; b->ok && k < pasts; k++) {
            ClipPast *p = &f->past[k];
            clip_bytes(b, p->clip, &p->time, &p->speed, &p->length, &p->loop);
            text_bytes(b, p->with, sizeof p->with);
            N(p->share); N(p->left); N(p->whole);
            expect(b, in_range(p->share, 0, 1) && (p->with[0] != 0) == (p->share > 0) && p->left > 0 && p->left <= p->whole && p->whole <= 2);
        }
        for (uint8_t k = 0; b->ok && k < layers; k++) {
            ClipLayer *l = &f->layers[k];
            clip_bytes(b, l->clip, &l->time, &l->speed, &l->length, &l->loop);
            text_bytes(b, l->from, sizeof l->from);
            uint8_t add = l->add;
            N(l->blend); N(l->shown); N(add); N(l->state);
            l->add = add != 0;
            expect(b, in_range(l->blend, 0, 2) && in_range(l->shown, 0, 1) && l->length > 0 && add <= 1 && (add || l->from[0]) && l->state <= LAYER_COVERED);
        }
    }
}

// ---- section 2: the room ----
static void camera_bytes(Bytes *b, Camera *c) {
    for (int i = 0; i < 3; i++) {
        N(c->at[i]);
        N(c->speed[i]);
        expect(b, in_range(c->at[i], -8 * WORLD_FAR, 8 * WORLD_FAR) && in_range(c->speed[i], -1e6f, 1e6f));
    }
    N(c->follow); N(c->shake); N(c->shake_left); N(c->shake_ticks); N(c->freeze); N(c->flash); N(c->flash_left); N(c->flash_ticks);
    uint8_t kept = (c->placed ? 1 : 0) | (c->slow_left > 0 ? 2 : 0) | (c->shake_along ? 4 : 0) | (c->ahead != 0 || c->level != 0 ? 8 : 0);        // what came later is only there when it says something
    N(kept);
    expect(b, kept <= 15);
    c->placed = kept & 1;
    c->shake_along = kept & 4;
    if (kept & 2) {
        N(c->slow); N(c->slow_left); N(c->slow_ticks);
        expect(b, c->slow >= 100 && c->slow < 1000 && c->slow_left > 0 && c->slow_left <= c->slow_ticks && c->slow_ticks <= 3600);
    }
    if (kept & 4) {
        N(c->shake_turn);
        expect(b, c->shake_left > 0 && in_range(c->shake_turn, -1e6f, 1e6f));
    }
    if (kept & 8) {
        N(c->ahead); N(c->level);
        expect(b, in_range(c->ahead, -20, 20) && in_range(c->level, -8 * WORLD_FAR, 8 * WORLD_FAR) && (c->ahead != 0 || c->level != 0));
    }
    expect(b, in_range(c->shake, 0, 100) && c->shake_left >= 0 && c->shake_left <= c->shake_ticks && c->shake_ticks <= 3600);
    expect(b, c->flash_left >= 0 && c->flash_left <= c->flash_ticks && c->flash_ticks <= 3600 && c->freeze >= 0 && c->freeze <= 3600);
}

// The hash of a land is known already. Saved it is short: how many cells of a kind follow each other.
static void land_bytes(Bytes *b, World *w) {
    Land *l = &w->land;
    if (!b->in && !b->out) {
        if (l->w) N(w->land_hash);                                 // a room without land hashes as it always did
        return;
    }
    uint16_t frame[2] = {(uint16_t)l->w, (uint16_t)l->h};
    N(frame);
    if (!b->ok || !(frame[0] | frame[1])) return;
    N(l->x); N(l->y);
    l->w = frame[0], l->h = frame[1];
    const int32_t far = (int32_t)WORLD_FAR;
    expect(b, l->w && l->h && l->w <= LAND_SIDE && l->h <= LAND_SIDE && l->w * l->h <= LAND_CELLS && l->x >= -far && l->y >= -far && l->x <= far - (int32_t)l->w && l->y <= far - (int32_t)l->h);
    for (uint32_t at = 0, end = l->w * l->h; b->ok && at < end;) {
        uint8_t run = 1, kind = l->cells[at];
        while (b->out && at + run < end && run < 255 && l->cells[at + run] == kind) run++;
        N(run); N(kind);
        expect(b, run > 0 && at + run <= end && kind < LAND_KINDS && (at == 0 || l->cells[at - 1] != kind || (at >= 255 && l->cells[at - 255] == kind)));
        if (!b->ok) return;
        if (b->in) memset(l->cells + at, kind, run);
        at += run;
    }
}

static void own_bytes(Bytes *b, World *w) {
    N(w->own_count);
    expect(b, w->own_count <= MAX_OWN);
    for (uint32_t i = 0; b->ok && i < w->own_count; i++) {
        uint32_t owner = w->own[i].owner;
        uint8_t what = w->own[i].what;
        uint8_t lengths[2] = {0};
        char *text = w->own_text + (b->in ? w->own_bytes : w->own[i].text);
        if (!b->in) {
            lengths[0] = (uint8_t)strlen(text);
            lengths[1] = (uint8_t)strlen(text + lengths[0] + 1);
        }
        N(owner);
        N(what);
        N(lengths);
        const uint32_t name = lengths[0], value = lengths[1];
        if (!b->in) {
            bytes(b, text, name);
            bytes(b, text + name + 1, value);
            continue;
        }
        expect(b, what <= OWN_SECTION && (i == 0 || w->own[i - 1].owner <= owner) && name + value + 2 <= OWN_TEXT - w->own_bytes);
        expect(b, owner == 0 || owner == NO_THING || world_index(w, owner) != NO_THING);
        if (!b->ok) return;
        w->own[i].owner = owner;
        w->own[i].what = what;
        w->own[i].text = w->own_bytes;
        bytes(b, text, name);
        bytes(b, text + name + 1, value);
        expect(b, text_ok(text, name) && line_ok(text + name + 1, value) && (what == OWN_FIELD ? name_ok(text, name) : name == 0));
        w->own_bytes += name + value + 2;
    }
}

static void ways_bytes(Bytes *b, World *w) {
    for (uint32_t i = 0; i < MAX_WAYS; i++) {
        N(w->ways[i].to);
        if (!w->ways[i].to) continue;
        uint8_t flies = w->ways[i].flies;
        N(w->ways[i].asked); N(w->ways[i].cell); N(w->ways[i].size); N(w->ways[i].point); N(flies);
        w->ways[i].flies = flies != 0;
        const uint32_t x = w->ways[i].cell % WAY_SIDE, z = w->ways[i].cell / WAY_SIDE;
        expect(b, x > 0 && x < WAY_SIDE - 1 && z > 0 && z < WAY_SIDE - 1 && w->ways[i].size <= 40 && flies <= 1);
        expect(b, w->ways[i].to < w->next_id && w->ways[i].asked <= w->tick && (w->ways[i].point < 25 || w->ways[i].point == 255));
    }
}

static void room_bytes(Bytes *b, World *w) {
    N(w->tick);
    N(w->refused);
    table_bytes(b, &SCENE_TABLE, &w->scene, scene_default(), &w->scene.given);
    camera_bytes(b, &w->camera);
    land_bytes(b, w);
    ways_bytes(b, w);
    N(w->pair_count);
    expect(b, w->pair_count <= MAX_PAIRS);
    for (uint32_t i = 0; b->ok && i < w->pair_count; i++) {
        const uint32_t a = i ? w->pairs[i - 1].a : 0, second = i ? w->pairs[i - 1].b : 0;
        N(w->pairs[i].a);
        N(w->pairs[i].b);
        const uint32_t c = w->pairs[i].a, d = w->pairs[i].b;
        expect(b, c < d && d < w->next_id && (a < c || (a == c && second < d)));
    }
    own_bytes(b, w);
}

// ---- together ----
static uint32_t table_mark(uint32_t mark, const PropTable *table) {   // another table is another format
    for (uint32_t i = 0; i < table->count; i++) mark = mark * 31 + hash_name(table->props[i].name) + (uint32_t)table->props[i].kind * 7 + table->props[i].bytes;
    return mark;
}

static void head_bytes(Bytes *b, World *w) {
    const uint32_t right[3] = {MAGIC, VERSION, table_mark(table_mark(1, &THING_TABLE), &SCENE_TABLE)};
    uint32_t head[3];
    memcpy(head, right, sizeof head);
    N(head);
    expect(b, memcmp(head, right, sizeof head) == 0);
    N(w->next_id);
    expect(b, w->next_id >= 1 && w->next_id <= (uint32_t)THING_TABLE.props[0].high + 1);
}

size_t world_save(const World *w, void *dst, size_t cap) {
    Bytes b = {.out = dst, .cap = cap, .ok = true};
    World *readable = (World *)w;                                  // writing out changes nothing
    head_bytes(&b, readable);
    things_bytes(&b, readable);
    figures_bytes(&b, readable);
    room_bytes(&b, readable);
    return b.ok ? b.at : 0;
}

bool world_load(World *w, WorldWork *k, const void *src, size_t len) {
    if (!src) return false;
    World *fresh = &k->spare;
    world_init(fresh);
    Bytes b = {.in = src, .cap = len, .ok = true};
    head_bytes(&b, fresh);
    things_bytes(&b, fresh);
    if (!b.ok) return false;
    for (uint32_t i = 0; i < fresh->count; i++) fresh->ids[i] = fresh->things[i].id;
    for (uint32_t i = 0; i < fresh->count; i++)
        if (parents_wrong(fresh, i)) return false;
    figures_bytes(&b, fresh);
    room_bytes(&b, fresh);
    if (!b.ok || b.at != len) return false;
    refresh_all(fresh);
    camera_remember(fresh);
    *w = *fresh;
    return true;
}

uint32_t world_sections(const World *w, SimSection out[2]) {
    Bytes things = {.hash = HASH_START, .ok = true}, room = things;
    things_bytes(&things, (World *)w);
    figures_bytes(&things, (World *)w);
    bytes(&room, (void *)&w->next_id, sizeof w->next_id);
    room_bytes(&room, (World *)w);
    out[0] = (SimSection){"world things", things.hash};
    out[1] = (SimSection){"world room", room.hash};
    return 2;
}
