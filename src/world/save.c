// Saving, loading and hashing. One function writes, reads and hashes each part, so the three cannot disagree. A thing is
// saved as what differs from the default, by the property table: a new property needs no change here.
//
// A save outlives the version of QGE that wrote it. Its head says which parts follow, each with a version and a length, and names the
// properties of then with their kinds and their usual values:
//   MAGIC, VERSION, mark, bytes of the head        mark: a hash of the rest of the head, so that a damaged name is not taken for one we do not know
//   parts: how many, then name, version and bytes of each
//   THING_TABLE, SCENE_TABLE: how many properties, then name, kind, bytes and usual value of each
//   the parts, in that order
// Version 3 had no names, only a mark of both tables, and its parts followed each other without a length.
#include "world/inner.h"
#include <assert.h>
#include <string.h>

enum { MAGIC = 0x57454751, VERSION = 4, VERSION_MARKED = 3 };      // "QGEW"

// What the properties in a file are here. Its bits and values follow the order of the file.
enum { FILE_PROPS = 512, FILE_TEXT = 128 };                        // more in one table, or a kind with this bit: its length, one byte, goes before its characters
typedef struct {
    uint32_t count, words;                                         // words: of 64 bits, for a bit for each property
    struct { int16_t here; uint16_t bytes; bool text; } list[FILE_PROPS];      // here: its number in our table, or -1
} FileTable;
typedef struct { FileTable things, scene; Thing thing; Scene room; } FileTables;                 // thing, room: the usual values of then

typedef struct {
    uint8_t *out; const uint8_t *in; size_t at, cap; uint64_t hash; bool ok;               // neither out nor in: hash
    const PropTable  *things, *scene;                              // ours
    const FileTables *file;                                        // when reading
} Bytes;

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

static bool is_text(PropKind kind) { return kind == PROP_TEXT || kind == PROP_ASSET; }

static bool value_right(const Prop *p, const void *owner) {
    if ((p->kind == PROP_YES_NO || p->kind == PROP_CHOICE) && *((const uint8_t *)owner + p->at) > p->high) return false;       // first: a choice without a name cannot be loaded
    PropValue v = prop_load(p, owner);
    const uint32_t length = v.bytes;
    if (p->kind == PROP_CHOICE) v.text = NULL;
    return prop_check(p, &v, NULL) && v.bytes == length;
}

static void prop_bytes(Bytes *b, const Prop *p, void *owner) {
    char *at = (char *)owner + p->at;
    if (is_text(p->kind)) text_bytes(b, at, p->bytes);
    else bytes(b, at, p->bytes);
}

static void pass_over(Bytes *b, size_t count) {
    if (!b->ok || b->cap - b->at < count) b->ok = false;
    else b->at += count;
}
static void pass_over_prop(Bytes *b, const FileTable *f, uint32_t i) {
    uint8_t length = 0;
    if (f->list[i].text) N(length);
    expect(b, !f->list[i].text || length < f->list[i].bytes);
    pass_over(b, f->list[i].text ? length : f->list[i].bytes);
}

static bool bit(const uint64_t *bits, uint32_t n) { return bits[n >> 6] >> (n & 63) & 1; }

// The owner has the usual values of the file already. What is saved must differ from them, or one world would have two saves.
static void table_read(Bytes *b, const PropTable *table, const FileTable *f, void *owner, const void *usual, Given *given) {
    uint64_t differs[FILE_PROPS / 64], was_given[FILE_PROPS / 64];
    bytes(b, differs, f->words * sizeof *differs);
    bytes(b, was_given, f->words * sizeof *was_given);
    for (uint32_t i = f->count; b->ok && i < f->words * 64; i++) expect(b, !bit(differs, i) && !bit(was_given, i));
    for (uint32_t i = 0; b->ok && i < f->count; i++) {
        const int32_t here = f->list[i].here;
        if (here >= 0 && bit(was_given, i)) given_put(given, (uint32_t)here, true);
        if (!bit(differs, i)) continue;
        if (here < 0) { pass_over_prop(b, f, i); continue; }
        const Prop *p = &table->props[here];
        prop_bytes(b, p, owner);
        if (b->ok) expect(b, value_right(p, owner) && memcmp((const char *)owner + p->at, (const char *)usual + p->at, p->bytes) != 0);
    }
}

static void table_bytes(Bytes *b, const PropTable *table, void *owner, const void *fallback, Given *given) {
    Given differs = {0};
    const uint32_t words = b->out ? (table->count + 63) / 64 : 2;  // the hash has always had two
    for (uint32_t i = 0; i < table->count; i++) {
        const Prop *p = &table->props[i];
        if (memcmp((char *)owner + p->at, (const char *)fallback + p->at, p->bytes) != 0) given_put(&differs, i, true);
    }
    for (uint32_t k = 0; k < words; k++) N(differs.bits[k]);
    for (uint32_t k = 0; k < words; k++) N(given->bits[k]);
    for (uint32_t i = 0; i < table->count && b->ok; i++)
        if (given_has(differs, i)) prop_bytes(b, &table->props[i], owner);
}

// ---- section 1: the things ----
static void things_bytes(Bytes *b, World *w) {
    N(w->count);
    expect(b, w->count <= MAX_THINGS);
    for (uint32_t i = 0; b->ok && i < w->count; i++) {
        Thing *t = &w->things[i];
        if (b->in) *t = b->file->thing, table_read(b, b->things, &b->file->things, t, &b->file->thing, &t->given);
        else table_bytes(b, b->things, t, thing_default(), &t->given);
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
static void camera_bytes(Bytes *b, World *w) {
    Camera *c = &w->camera;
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

static void pairs_bytes(Bytes *b, World *w) {
    N(w->pair_count);
    expect(b, w->pair_count <= MAX_PAIRS);
    for (uint32_t i = 0; b->ok && i < w->pair_count; i++) {
        const uint32_t a = i ? w->pairs[i - 1].a : 0, second = i ? w->pairs[i - 1].b : 0;
        N(w->pairs[i].a);
        N(w->pairs[i].b);
        const uint32_t c = w->pairs[i].a, d = w->pairs[i].b;
        expect(b, c < d && d < w->next_id && (a < c || (a == c && second < d)));
    }
}

static void scene_bytes(Bytes *b, World *w) {
    N(w->tick);
    N(w->refused);
    if (b->in) w->scene = b->file->room, table_read(b, b->scene, &b->file->scene, &w->scene, &b->file->room, &w->scene.given);
    else table_bytes(b, b->scene, &w->scene, scene_default(), &w->scene.given);
}

// ---- the parts ----
typedef enum { PART_THINGS, PART_FIGURES, PART_SCENE, PART_CAMERA, PART_LAND, PART_WAYS, PART_PAIRS, PART_OWN, PARTS } Part;       // the order of the hash and of the file
// When a part gets other bytes, it gets another version here. What this program does not know of a file it passes over, and then that part is as
// in a room that was entered just now. A room without those that are `needed` is none: then nothing is loaded.
static const struct { char name[5]; uint32_t version; bool needed; } PART[PARTS] = {
    {"thin", 1, true}, {"figu", 1, false}, {"room", 1, true}, {"came", 1, false}, {"land", 1, true}, {"ways", 1, false}, {"pair", 1, false}, {"own ", 1, true},
};
enum { FILE_PARTS = 64, HEAD_FIRST = 16 };                         // more parts than that no file has; the bytes before the hashed ones

static void part_bytes(Bytes *b, Part part, World *w) {
    switch (part) {
    case PART_THINGS:
        N(w->next_id);
        expect(b, w->next_id >= 1 && w->next_id <= (uint32_t)THING_TABLE.props[0].high + 1);
        things_bytes(b, w);
        break;
    case PART_FIGURES: figures_bytes(b, w); break;
    case PART_SCENE: scene_bytes(b, w); break;
    case PART_CAMERA: camera_bytes(b, w); break;
    case PART_LAND: land_bytes(b, w); break;
    case PART_WAYS: ways_bytes(b, w); break;
    case PART_PAIRS: pairs_bytes(b, w); break;
    case PART_OWN: own_bytes(b, w); break;
    case PARTS: break;
    }
}
// What the parts after the things ask for. False: somebody hangs on nobody.
static bool family_right(World *w) {
    for (uint32_t i = 0; i < w->count; i++) w->ids[i] = w->things[i].id;
    for (uint32_t i = 0; i < w->count; i++)
        if (parents_wrong(w, i)) return false;
    return true;
}

// ---- the head ----
static void names_write(Bytes *b, const PropTable *table, const void *usual) {
    uint32_t count = table->count;
    N(count);
    for (uint32_t i = 0; b->ok && i < count; i++) {
        const Prop *p = &table->props[i];
        char name[THING_NAME] = {0};
        uint8_t kind = (uint8_t)(p->kind | (is_text(p->kind) ? FILE_TEXT : 0));
        uint16_t wide = p->bytes;
        assert(strlen(p->name) < sizeof name);
        memcpy(name, p->name, strlen(p->name));
        text_bytes(b, name, sizeof name);
        N(kind); N(wide);
        prop_bytes(b, p, (void *)(uintptr_t)usual);                // only read, as all that is written
    }
}
static void names_read(Bytes *b, const PropTable *table, FileTable *f, void *usual) {
    N(f->count);
    expect(b, f->count <= FILE_PROPS);
    f->words = (f->count + 63) / 64;
    uint64_t taken[FILE_PROPS / 64] = {0};
    for (uint32_t i = 0; b->ok && i < f->count; i++) {
        char name[THING_NAME];
        uint8_t kind = 0;
        uint16_t wide = 0;
        text_bytes(b, name, sizeof name);
        N(kind); N(wide);
        expect(b, name[0] && wide > 0);
        if (!b->ok) return;
        const uint32_t length = (uint32_t)strlen(name);
        const bool text = kind & FILE_TEXT, usual_place = i < table->count && strcmp(table->props[i].name, name) == 0;
        const int32_t here = usual_place ? (int32_t)i : prop_find(table, name, length);
        const Prop *p = here >= 0 ? &table->props[here] : NULL;
        f->list[i].text = text;
        f->list[i].bytes = wide;
        f->list[i].here = -1;
        if (p) expect(b, !bit(taken, (uint32_t)here)), taken[here >> 6] |= 1ull << (here & 63);          // nobody has a name twice
        // A text may be longer today. Everything else is only the same when it has the same bytes.
        if (!p || kind != (p->kind | (is_text(p->kind) ? FILE_TEXT : 0)) || (text ? wide > p->bytes : wide != p->bytes)) { pass_over_prop(b, f, i); continue; }
        char *at = (char *)usual + p->at, ours[ASSET_NAME];
        assert(p->bytes <= sizeof ours);
        memcpy(ours, at, p->bytes);
        prop_bytes(b, p, usual);
        if (b->ok && (memcmp(at, ours, p->bytes) == 0 || value_right(p, usual))) f->list[i].here = (int16_t)here;       // our own may be one that nobody can set, such as the id 0
        else memcpy(at, ours, p->bytes);
    }
}

static uint32_t mark_of(const uint8_t *save, size_t head) {
    const uint64_t h = hash_bytes(HASH_START, save + HEAD_FIRST, head - HEAD_FIRST);
    return (uint32_t)(h ^ h >> 32);
}
void world_save_seal(void *save, size_t len) {
    uint32_t head[4];
    if (len < sizeof head) return;
    memcpy(head, save, sizeof head);
    if (head[0] != MAGIC || head[1] != VERSION || head[3] < HEAD_FIRST || head[3] > len) return;
    head[2] = mark_of(save, head[3]);
    memcpy(save, head, sizeof head);
}

size_t world_save_with(const World *w, void *dst, size_t cap, const PropTable *things, const PropTable *scene) {
    Bytes to = {.out = dst, .cap = cap, .ok = true, .things = things, .scene = scene}, *b = &to;
    uint32_t head[4] = {MAGIC, VERSION}, count = PARTS;
    struct { char name[4]; uint32_t version, bytes; } list[PARTS] = {0};
    N(head);
    N(count);
    const size_t list_at = b->at;
    N(list);
    names_write(b, things, thing_default());
    names_write(b, scene, scene_default());
    head[3] = (uint32_t)b->at;
    for (uint32_t i = 0; i < PARTS; i++) {
        const size_t from = b->at;
        part_bytes(b, (Part)i, (World *)w);                        // writing out changes nothing
        memcpy(list[i].name, PART[i].name, 4);
        list[i].version = PART[i].version;
        list[i].bytes = (uint32_t)(b->at - from);
    }
    if (!b->ok) return 0;
    memcpy(b->out + list_at, list, sizeof list);
    memcpy(b->out, head, sizeof head);
    world_save_seal(dst, b->at);
    return b->at;
}
size_t world_save(const World *w, void *dst, size_t cap) { return world_save_with(w, dst, cap, &THING_TABLE, &SCENE_TABLE); }

// ---- reading ----
static uint32_t table_mark(uint32_t mark, const PropTable *table) {
    for (uint32_t i = 0; i < table->count; i++) mark = mark * 31 + hash_name(table->props[i].name) + (uint32_t)table->props[i].kind * 7 + table->props[i].bytes;
    return mark;
}
static void names_ours(const PropTable *table, FileTable *f) {
    f->count = table->count;
    f->words = 2;
    for (uint32_t i = 0; i < table->count; i++) f->list[i].here = (int16_t)i, f->list[i].bytes = table->props[i].bytes, f->list[i].text = is_text(table->props[i].kind);
}
static bool read_marked(Bytes *b, uint32_t mark, FileTables *file, World *w) {       // version 3: only when the tables are still the same
    if (mark != table_mark(table_mark(1, b->things), b->scene)) return false;
    names_ours(b->things, &file->things);
    names_ours(b->scene, &file->scene);
    for (uint32_t i = 0; b->ok && i < PARTS; i++) {
        part_bytes(b, (Part)i, w);
        if (i == PART_THINGS && b->ok && !family_right(w)) return false;
    }
    return b->ok && b->at == b->cap;
}

static bool read_parts(Bytes *b, uint32_t mark, FileTables *file, World *w) {
    const size_t len = b->cap;
    uint32_t head = 0, count = 0;
    struct { char name[4]; uint32_t version, bytes; } list[FILE_PARTS];
    N(head);
    if (!b->ok || head < HEAD_FIRST || head > len || mark_of(b->in, head) != mark) return false;
    b->cap = head;
    N(count);
    expect(b, count <= FILE_PARTS);
    if (!b->ok) return false;
    bytes(b, list, count * sizeof *list);
    names_read(b, b->things, &file->things, &file->thing);
    names_read(b, b->scene, &file->scene, &file->room);
    if (!b->ok || b->at != head) return false;
    uint64_t end = head;
    for (uint32_t i = 0; i < count; i++) end += list[i].bytes;
    if (end != len) return false;
    for (uint32_t i = 0; i < PARTS; i++) {
        uint32_t found = count;
        size_t from = head, at = head;
        for (uint32_t k = 0; k < count; at += list[k].bytes, k++) {
            if (memcmp(list[k].name, PART[i].name, 4) != 0) continue;
            if (found < count) return false;                       // twice
            found = k, from = at;
        }
        if (found == count || list[found].version != PART[i].version) {
            if (PART[i].needed) return false;
            continue;
        }
        b->at = from, b->cap = from + list[found].bytes;
        part_bytes(b, (Part)i, w);
        if (!b->ok || b->at != b->cap || (i == PART_THINGS && !family_right(w))) return false;
    }
    return true;
}

// In saves from when y was up, z grew towards the camera for whoever wrote a room, so the near end was the high one. Now y grows away from
// it, and the far end is. The usual values say from when a save is: the low end was the smaller number here.
static bool from_when_y_was_up(const Scene *usual) { return usual->camera_low[2] < usual->camera_high[2]; }
static void change_ends(Scene *s) {
    const float low = s->camera_low[2];
    s->camera_low[2] = s->camera_high[2], s->camera_high[2] = low;
}

bool world_load(World *w, WorldWork *k, const void *src, size_t len) {
    if (!src) return false;
    World *fresh = &k->spare;
    FileTables file = {.thing = *thing_default(), .room = *scene_default()};
    Bytes from = {.in = src, .cap = len, .ok = true, .things = &THING_TABLE, .scene = &SCENE_TABLE, .file = &file}, *b = &from;
    uint32_t head[3];                                              // magic, version, mark
    world_init(fresh);
    N(head);
    if (!b->ok || head[0] != MAGIC) return false;
    if (head[1] == VERSION_MARKED) change_ends(&file.room);        // it does not say its usual values, but it is that old
    if (!(head[1] == VERSION_MARKED ? read_marked(b, head[2], &file, fresh) : head[1] == VERSION && read_parts(b, head[2], &file, fresh))) return false;
    if (from_when_y_was_up(&file.room)) change_ends(&fresh->scene);
    refresh_all(fresh);
    camera_remember(fresh);
    *w = *fresh;
    return true;
}

uint32_t world_sections(const World *w, SimSection out[2]) {
    Bytes things = {.hash = HASH_START, .ok = true, .things = &THING_TABLE, .scene = &SCENE_TABLE}, room = things;
    things_bytes(&things, (World *)w);
    figures_bytes(&things, (World *)w);
    bytes(&room, (void *)&w->next_id, sizeof w->next_id);
    for (uint32_t i = PART_SCENE; i < PARTS; i++) part_bytes(&room, (Part)i, (World *)w);
    out[0] = (SimSection){"world things", things.hash};
    out[1] = (SimSection){"world room", room.hash};
    return 2;
}
