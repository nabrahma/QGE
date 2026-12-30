// The things of a room as lines: room.Zoe.hp for a thing with a name, room.imp[17].hp for one of a kind, room.thing[3].x for the rest.
#include "agent/inner.h"
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

// ---- names ----
static bool alone(const World *w, uint32_t index) {        // does no other thing have this name?
    for (uint32_t i = 0; i < w->count; i++)
        if (i != index && strcmp(w->things[i].name, w->things[index].name) == 0) return false;
    return true;
}
void room_path(const World *w, uint32_t id, char *out, size_t cap) {
    uint32_t i = world_index(w, id);
    const Thing *t = i == NO_THING ? NULL : &w->things[i];
    if (!t) snprintf(out, cap, "room.thing[%u]", id);
    else if (t->name[0] && alone(w, i)) snprintf(out, cap, is_name(t->name) ? "room.%s" : "room[\"%s\"]", t->name);
    else if (t->kind[0] && !is_name(t->kind)) snprintf(out, cap, "room[\"%s\"][%u]", t->kind, id);
    else snprintf(out, cap, "room.%s[%u]", t->kind[0] ? t->kind : "thing", id);
}

// "room.hero[1].hp" is "room.Zoe.hp" when the first hero is called Zoe: whoever knows the id may use it.
void room_plain_path(const World *w, char *path, size_t cap) {
    char full[512], name[96];
    const char *open = strchr(path, '[');
    if (strncmp(path, "room.", 5) != 0 || !open || open[1] < '0' || open[1] > '9') return;
    char *end;
    const uint32_t id = (uint32_t)strtoul(open + 1, &end, 10);
    const Thing *t = world_thing(w, id);
    const size_t bytes = (size_t)(open - path) - 5;
    if (!t || *end != ']' || strlen(t->kind) != bytes || memcmp(t->kind, path + 5, bytes) != 0) return;
    room_path(w, id, name, sizeof name);
    snprintf(full, sizeof full, "%s%s", name, end + 1);
    snprintf(path, cap, "%s", full);
}

uint32_t room_thing(const World *w, const char *path, const char **field) {
    char name[96];
    size_t longest = 0;                                    // a thing can be called imp, and then room.imp[17] is still another one
    uint32_t id = 0;
    if (strncmp(path, "room", 4) != 0) return 0;
    for (uint32_t i = 0; i < w->count; i++) {
        room_path(w, w->things[i].id, name, sizeof name);
        const size_t n = strlen(name);
        if (n <= longest || !path_below(path, name) || !path[n]) continue;
        longest = n;
        id = w->things[i].id;
        *field = path + n;
    }
    return id;
}

static struct { const char *top; char named[MAX_THINGS][THING_NAME + 12]; uint32_t count; } Q;
void ask_for(const World *w, const char *top) {
    Q.top = top;
    Q.count = 0;
    if (strncmp(top, "room.", 5) != 0) return;
    for (uint32_t i = 0; i < w->count; i++)
        if (w->things[i].name[0] && strcmp(w->things[i].kind, top + 5) == 0) room_path(w, w->things[i].id, Q.named[Q.count++], sizeof Q.named[0]);
}
bool asked_for(const char *path) {
    if (path_below(path, Q.top)) return true;
    for (uint32_t i = 0; i < Q.count; i++)
        if (path_below(path, Q.named[i])) return true;
    return false;
}

// ---- properties, with the names they have in Lua ----
static const char *part_name(const Prop *p, int part) {    // three numbers have one name each
    static const char *const PARTS[][4] = {{"at", "x", "y", "z"}, {"velocity", "vx", "vy", "vz"}, {"scale", "sx", "sy", "sz"}, {"size", "width", "depth", "height"}};
    for (size_t i = 0; i < sizeof PARTS / sizeof *PARTS; i++)
        if (strcmp(p->name, PARTS[i][0]) == 0) return PARTS[i][1 + part];
    return p->name;
}
// What changes while one plays. The rest is how a thing looks and what it is, and is only shown to somebody who asks for this thing.
static bool changes(const char *name) {
    static const char *const NAMES[] = {"x", "y", "z", "turn", "vx", "vy", "vz", "hidden", "clip", "flash_ticks", "ghost", "parent"};
    for (size_t i = 0; i < sizeof NAMES / sizeof *NAMES; i++)
        if (strcmp(name, NAMES[i]) == 0) return true;
    return false;
}
static void value_text(const World *w, const Prop *p, const PropValue *v, int part, char *out, size_t cap) {
    char number[64], name[96];
    const PropValue one = {.n = {v->n[part]}};
    const Prop simple = {.kind = p->kind == PROP_WHOLE ? PROP_WHOLE : PROP_NUMBER, .low = p->low, .high = p->high};
    switch (p->kind) {
    case PROP_NUMBER: case PROP_THREE: case PROP_WHOLE: case PROP_PAIR:
        if (p->from && strcmp(p->from, "things") == 0) {   // another thing
            if (v->n[0] == 0) snprintf(out, cap, "nil");
            else room_path(w, (uint32_t)v->n[0], name, sizeof name), snprintf(out, cap, "%s", name);
            return;
        }
        prop_to_text(&simple, &one, number, sizeof number);
        snprintf(out, cap, "%s", number);
        return;
    case PROP_YES_NO: snprintf(out, cap, v->n[0] != 0 ? "true" : "false"); return;
    case PROP_COLOR: snprintf(out, cap, "0x%08X", (uint32_t)v->n[0]); return;
    case PROP_TEXT: case PROP_CHOICE: case PROP_ASSET: snprintf(out, cap, "\"%.*s\"", (int)v->bytes, v->text ? v->text : ""); return;
    }
}
static bool is_default(const Prop *p, const PropValue *v, int part) {
    if (p->kind == PROP_TEXT || p->kind == PROP_ASSET) return v->bytes == 0;
    return (float)v->n[part] == (float)p->def[part];
}

// In a side room: what it met in the last tick, as scripts ask for it. They can read these and not write them, so they are no properties.
enum { MET_COUNT = 5 };
static const char *const MET[MET_COUNT] = {"on_ground", "on_wall", "on_ceiling", "on_slope", "crushed"};
static bool met(const World *w, uint32_t id, uint32_t k, char *out, size_t cap) {
    const uint32_t met_bits = world_thing(w, id)->contact;
    static const uint32_t BIT[MET_COUNT] = {CONTACT_GROUND, 0, CONTACT_ABOVE, CONTACT_SLOPE, CONTACT_CRUSHED};
    if (!w->scene.side) return false;
    if (k == 1) snprintf(out, cap, "%d", met_bits & CONTACT_LEFT ? -1 : met_bits & CONTACT_RIGHT ? 1 : 0);
    else snprintf(out, cap, met_bits & BIT[k] ? "true" : "false");
    return true;
}

static void look_at_thing(Look *l, const World *w, uint32_t id) {
    char path[160], name[96], value[OWN_VALUE + 8];
    room_path(w, id, name, sizeof name);
    LookLine *line = look_add(l, name, "{}");
    if (!line) return;
    const uint32_t at = (uint32_t)(line - l->lines);
    line->table = true;
    line->thing = id;
    line->scenery = !world_thing(w, id)->kind[0];
    for (uint32_t k = 0; k < THING_TABLE.count; k++) {
        const Prop *p = &THING_TABLE.props[k];
        const PropValue v = world_get(w, id, k);
        if (strcmp(p->name, "name") == 0 || strcmp(p->name, "id") == 0 || (strcmp(p->name, "kind") == 0 && strchr(name, '['))) continue;       // its path says that
        for (int part = 0; part < (p->kind == PROP_THREE ? 3 : 1); part++) {
            const char *called = part_name(p, part);
            const bool place = strcmp(called, "x") == 0 || strcmp(called, w->scene.side ? "z" : "y") == 0;
            if (is_default(p, &v, part) && !place) continue;
            snprintf(path, sizeof path, "%s.%s", name, called);
            value_text(w, p, &v, part, value, sizeof value);
            line = look_add(l, path, "%s", value);
            if (!line) return;
            line->quiet = !changes(called);
            l->lines[at].children++;
        }
    }
    for (uint32_t k = 0; k < MET_COUNT; k++) {             // what it met. What it did not is no line, but room_default knows it
        if (!met(w, id, k, value, sizeof value) || strcmp(value, "false") == 0 || strcmp(value, "0") == 0) continue;
        snprintf(path, sizeof path, "%s.%s", name, MET[k]);
        if (!(line = look_add(l, path, "%s", value))) return;
        l->lines[at].children++;
    }
}

// An own field that is another thing is "imp 17" there. It gets the name that this thing has here.
static void name_things(Look *l, const World *w, uint32_t from) {
    char name[96];
    for (uint32_t i = from; i < l->count; i++) {
        char *value = l->text + l->lines[i].value, *space = strrchr(value, ' '), *end;
        if (!space || value[0] == '"' || l->lines[i].table) continue;
        const uint32_t id = (uint32_t)strtoul(space + 1, &end, 10);
        if (*end || end == space + 1 || !world_thing(w, id)) continue;
        room_path(w, id, name, sizeof name);
        const size_t n = strlen(name) + 1;
        if (LOOK_BYTES - l->used < n) return;
        memcpy(l->text + l->used, name, n);
        l->lines[i].value = (uint32_t)l->used;
        l->used += n;
    }
}

// ---- what a thing has from its kind ----
void look_at_kinds(Look *l, char *described) {             // "1<tab>imp<tab>" and what is in it, for every kind in the order of session_kind_name
    uint32_t nth = 0;
    for (char *at = described, *end; at[0] == '1' && at[1] == '\t' && (end = strchr(at, '\n')) != NULL;) {
        LookLine *kind = look_add(l->kinds, "", "%.*s", (int)strcspn(at + 2, "\t"), at + 2);
        if (!kind) return;
        kind->table = true;
        kind->thing = ++nth;
        at = look_at_fields(l->kinds, end + 1, 1, "", (uint32_t)(kind - l->kinds->lines));
    }
}

static const LookLine *kind_line(const Look *kinds, const char *name) {
    for (uint32_t i = 0; i < kinds->count; i++)
        if (kinds->lines[i].thing && strcmp(kinds->text + kinds->lines[i].value, name) == 0) return &kinds->lines[i];
    return NULL;
}

const LookLine *room_next_of_kind(const Look *l, const World *w, uint32_t id, const LookLine *last, const char **field) {
    const Look *k = l->kinds;
    const Thing *t = world_thing(w, id);
    const char *hidden = NULL;                             // the thing has a field of this name itself, and Lua finds that one
    char path[512];
    if (!last && t) last = kind_line(k, t->kind);
    if (!last) return NULL;
    while (++last < k->lines + k->count && !last->thing) {
        *field = k->text + last->path;
        if (hidden && path_below(*field, hidden)) continue;
        if (!last->first) return last;
        room_path(w, id, path, sizeof path);
        const size_t n = strlen(path);
        snprintf(path + n, sizeof path - n, "%s", *field);
        if (!look_find(l, path)) return last;
        hidden = *field;
    }
    return NULL;
}
const LookLine *room_of_kind(const Look *l, const World *w, uint32_t id, const char *field) {
    const char *found;
    for (const LookLine *line = NULL; (line = room_next_of_kind(l, w, id, line, &found)) != NULL;)
        if (strcmp(found, field) == 0) return line;
    return NULL;
}

uint32_t say_of_kind(const Look *l, const World *w, uint32_t id, const char *top) {
    char path[512];
    const char *field;
    uint32_t count = 0;
    for (const LookLine *line = NULL; (line = room_next_of_kind(l, w, id, line, &field)) != NULL;) {
        room_path(w, id, path, sizeof path);
        const size_t n = strlen(path);
        snprintf(path + n, sizeof path - n, "%s", field);
        if ((line->table && line->children) || !path_below(path, top)) continue;
        say("%s = %s (kind)", path, look_short(l->kinds->text + line->value).text);
        count++;
    }
    return count;
}

// For the line that counts them: " (kind: full = 3, speed = 2.6)", what each of them has until it says something else.
static void kind_words(const Look *l, const char *name, char *out, size_t cap) {
    const LookLine *line = kind_line(l->kinds, name), *end = l->kinds->lines + l->kinds->count;
    size_t used = 0;
    out[0] = 0;
    while (line && ++line < end && !line->thing) {
        if (!line->first || line->table) continue;
        const char *field = l->kinds->text + line->path;
        const int more = snprintf(out + used, cap - used, "%s%s = %s", used ? ", " : " (kind: ", field + (*field == '.'), look_short(l->kinds->text + line->value).text);
        if (more < 0 || (size_t)more + 8 >= cap - used) { snprintf(out + used, cap - used, "%s...", used ? ", " : " (kind: "); used += strlen(out + used); break; }
        used += (size_t)more;
    }
    if (used) snprintf(out + used, cap - used, ")");
}

// Things and their own fields, side by side. `described`: what session_describe says about things, "1<tab>imp 17<tab>" and what is in it.
void look_at_room(Look *l, const Session *s, char *described) {
    const World *w = session_world(s);
    char path[96];
    LookLine *line = look_add(l, "room", "{}");
    if (!line) return;
    line->table = true;
    line->children = w->count;
    for (uint32_t k = 0; session_kind_name(s, k); k++) {   // also a kind that has nobody: `count room.imp == 0` is a good question
        snprintf(path, sizeof path, is_name(session_kind_name(s, k)) ? "room.%s" : "room[\"%s\"]", session_kind_name(s, k));
        line = look_add(l, path, "{}");
        if (!line) return;
        line->table = true;
        for (uint32_t i = 0; i < w->count; i++) line->children += strcmp(w->things[i].kind, session_kind_name(s, k)) == 0;
    }
    char *at = described;
    for (uint32_t i = 0; i < w->count; i++) {
        const uint32_t id = w->things[i].id, before = l->count;
        look_at_thing(l, w, id);
        for (char *end; at && (end = strchr(at, '\n')) != NULL; at = end + 1) {        // both go by rising id
            const char *name = strchr(at, '\t'), *space;
            *end = 0;
            if (!name || at[0] != '1' || at[1] != '\t') { *end = '\n'; continue; }
            char *tab = strchr(name + 1, '\t');
            if (tab) *tab = 0;
            space = strrchr(name + 1, ' ');
            const uint32_t own = space ? (uint32_t)strtoul(space + 1, NULL, 10) : 0;
            if (tab) *tab = '\t';
            *end = '\n';
            if (own > id) break;
            if (own < id || before == l->count) continue;
            room_path(w, id, path, sizeof path);
            const uint32_t first = l->count;
            at = look_at_fields(l, end + 1, 1, path, before);
            name_things(l, w, first);
            break;
        }
    }
}

// What this property is when nobody says anything. False: it is no property.
bool room_first_value(const World *w, const char *property, char *out, size_t cap) {
    for (uint32_t k = 0; k < THING_TABLE.count; k++)
        for (int part = 0; part < (THING_TABLE.props[k].kind == PROP_THREE ? 3 : 1); part++) {
            const Prop *p = &THING_TABLE.props[k];
            if (strcmp(part_name(p, part), property) != 0) continue;
            char choice[64];
            PropValue v = {.n = {p->def[0], p->def[1], p->def[2]}};
            if (p->kind == PROP_CHOICE) v.text = choice, v.bytes = prop_to_text(p, &v, choice, sizeof choice);
            value_text(w, p, &v, part, out, cap);
            return true;
        }
    return false;
}

// The value of a property that has no line because nobody changed it. False: there is no such thing, or it has no such property.
bool room_default(const World *w, const char *path, char *out, size_t cap) {
    const char *dot = strrchr(path, '.');
    char name[96];
    for (uint32_t i = 0; dot && i < w->count; i++) {
        room_path(w, w->things[i].id, name, sizeof name);
        if (strlen(name) != (size_t)(dot - path) || memcmp(name, path, strlen(name)) != 0) continue;
        for (uint32_t k = 0; k < THING_TABLE.count; k++)
            for (int part = 0; part < (THING_TABLE.props[k].kind == PROP_THREE ? 3 : 1); part++) {
                if (strcmp(part_name(&THING_TABLE.props[k], part), dot + 1) != 0) continue;
                const PropValue v = world_get(w, w->things[i].id, k);
                value_text(w, &THING_TABLE.props[k], &v, part, out, cap);
                return true;
            }
        for (uint32_t k = 0; k < MET_COUNT; k++) if (strcmp(dot + 1, MET[k]) == 0) return met(w, w->things[i].id, k, out, cap);
    }
    return false;
}

// ---- what `qge state` says about things ----
// room.imp[17] = { x = 3.2, y = 4, hp = 29 }: one line for each, as long as nobody asks for more.
void say_thing(const Look *l, uint32_t at, const char *after) {
    char text[1024];
    const char *name = l->text + l->lines[at].path;
    const size_t n = strlen(name);
    size_t used = 0;
    text[0] = 0;
    for (uint32_t i = at + 1; i < l->count && strncmp(l->text + l->lines[i].path, name, n) == 0; i++) {
        const LookLine *line = &l->lines[i];
        const char *field = l->text + line->path + n;
        if (line->quiet || line->table || strchr(field + 1, '.') || strchr(field + 1, '[')) continue;
        const int more = snprintf(text + used, sizeof text - used, "%s%s = %s", used ? ", " : "", field + (*field == '.'), look_short(l->text + line->value).text);
        if (more < 0 || (size_t)more >= sizeof text - used) { text[used] = 0; break; }
        used += (size_t)more;
    }
    say("%s = { %s }%s", name, text, after);
}

uint32_t say_things(const Look *l, const char *top) {      // top: "", "room" or "room.imp"
    enum { FEW = 3 };                                      // of a crowd, when nobody asked for it
    const bool all = strncmp(top, "room.", 5) == 0;
    uint32_t shown = 0, scenery = 0;
    char kind[96] = "";
    for (uint32_t i = 0; i < l->count; i++) {
        const LookLine *line = &l->lines[i];
        const char *path = l->text + line->path;
        if (line->table && !line->thing && strncmp(path, "room", 4) == 0 && path[4] && asked_for(path)) {
            char name[96];                                 // as it is written in main.lua: the path of one that has no plain name is room["big imp"]
            snprintf(name, sizeof name, "%s", path[4] == '.' ? path + 5 : path + 6);
            if (path[4] == '[') name[strlen(name) - 2] = 0;
            char words[400] = "";
            if (line->children) kind_words(l, name, words, sizeof words);
            say("count %s = %u%s", path, line->children, words);
            shown++;
        }
    }
    for (uint32_t i = 0, of_kind = 0; i < l->count; i++) {
        const LookLine *line = &l->lines[i];
        const char *path = l->text + line->path, *open = strchr(path, '[');
        if (!line->thing || !asked_for(path)) continue;
        if (!*top && line->scenery) { scenery++; continue; }
        const size_t n = open ? (size_t)(open - path) : 0;
        if (!all && n && n < sizeof kind) {
            if (strlen(kind) != n || memcmp(kind, path, n) != 0) { memcpy(kind, path, n); kind[n] = 0; of_kind = 0; }
            if (of_kind++ >= FEW || strcmp(kind, "room.thing") == 0) continue;
        }
        say_thing(l, i, "");
        shown++;
    }
    if (scenery) say("%u thing%s without a kind, such as walls: --path room", scenery, scenery == 1 ? "" : "s");
    return shown;
}

// ---- the hand in a room ----
// The point of the canvas under which the ground of the room is at x, z: what src/session/actions.c does with a mouse, backwards.
static bool on_picture(const WorldView *v, const float at[2], float *x, float *y) {
    float st, ct, sp, cp, sa, ca;
    world_direction(v->turn, &st, &ct);
    world_direction(v->pitch, &sp, &cp);
    world_direction(v->angle * 0.5f, &sa, &ca);
    const float forward[3] = {-st * cp, -sp, -ct * cp}, right[3] = {ct, 0, -st}, up[3] = {-st * sp, cp, -ct * sp};
    const float from_middle[3] = {at[0] - v->at[0], -v->at[1], at[1] - v->at[2]};
    float deep = v->distance, side = 0, high = 0;
    for (int i = 0; i < 3; i++) {
        deep += v->flat ? 0 : from_middle[i] * forward[i];
        side += from_middle[i] * right[i];
        high += from_middle[i] * up[i];
    }
    if (!(deep > 0.01f)) return false;                     // behind the camera
    const float half = sa / ca * deep;
    *x = 960 + side / half * 540;
    *y = 540 - high / half * 540;
    return *x >= 0 && *x < CANVAS_W && *y >= 0 && *y < CANVAS_H;
}

// The same for a place of a side room, in the depth in which the one is whom the camera follows.
static bool on_side_picture(const World *w, const WorldView *v, const float at[2], float *x, float *y) {
    const uint32_t hero = world_index(w, world_followed(w));
    float sa, ca;
    world_direction(v->angle * 0.5f, &sa, &ca);
    const float half = sa / ca * (v->flat ? v->distance : v->distance + v->at[2] - (hero == NO_THING ? 0 : w->bodies[hero].at[2]));
    *x = 960 + (at[0] - v->at[0]) / half * 540;
    *y = 540 - (at[1] - v->at[1]) / half * 540;
    return half > 0.01f && *x >= 0 && *x < CANVAS_W && *y >= 0 && *y < CANVAS_H;
}

void room_hand(const World *w, Hand *h, InputFrame *f) {
    const WorldView v = world_view(w, 1);
    const bool in_side = w->scene.side;                    // the second number says how high up there, and on the ground how far away
    const float point[2] = {h->aim[0], in_side ? h->aim[1] : -h->aim[1]}, down = -h->way[1];
    float s, c;
    world_direction(v.turn, &s, &c);
    float stick[2] = {h->way[0] * c - down * s, h->way[0] * s + down * c};
    const float length = sqrtf(stick[0] * stick[0] + stick[1] * stick[1]), full = 127 / (length > 1 ? length : 1);
    f->move_x = (int8_t)lroundf(stick[0] * full);
    f->move_y = (int8_t)lroundf(stick[1] * full);
    if (!h->aims) return;

    // A mouse cannot leave the picture. It goes as far as it can on the way from the hero to the point, so the direction is right.
    const uint32_t hero = world_index(w, world_followed(w));
    const Place middle = hero == NO_THING ? (Place){.at = {v.at[0], v.at[1], v.at[2]}} : world_place(w, hero, 1);
    float x = (float)h->x / 16, y = (float)h->y / 16, far_x, far_y, near = 0, far = 1;
    #define SEEN(at) (in_side ? on_side_picture(w, &v, at, &far_x, &far_y) : on_picture(&v, at, &far_x, &far_y))
    const float second = in_side ? middle.at[1] : middle.at[2];
    if (SEEN(point)) near = 1, x = far_x, y = far_y;
    for (int i = 0; i < 20 && near < 1; i++) {
        const float half = (near + far) / 2, at[2] = {middle.at[0] + (point[0] - middle.at[0]) * half, second + (point[1] - second) * half};
        if (SEEN(at)) near = half, x = far_x, y = far_y;
        else far = half;
    }
    #undef SEEN
    h->x = lroundf(x * 16);
    h->y = lroundf(y * 16);
    if (h->x > CANVAS_W * 16 - 1) h->x = CANVAS_W * 16 - 1;
    if (h->y > CANVAS_H * 16 - 1) h->y = CANVAS_H * 16 - 1;
    f->cursor_x = (int16_t)h->x;
    f->cursor_y = (int16_t)h->y;
}
