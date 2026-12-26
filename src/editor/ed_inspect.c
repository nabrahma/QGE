// The inspector: the values of the chosen things, or those of the room when nothing is chosen, and the same for a document. Its lines are
// made from the property tables, so a new property needs nothing here. What somebody has set is bright; what comes from the kind, or is so by
// itself, is dim. A value that is dragged changes the world at once and the text when the mouse lets go: that is one step of undo.
#include "editor/ed.h"
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

enum { ROW = 28, TOP = 40, SIDE = 8, MOST_LINES = 400, OWN_ROOM = 120, MOST_PICKS = 1100, MOST_CHANGES = 4, OWN_GROUP = 15, MOST_SHARED = 16 };

typedef struct {
    Editor         *e;
    World          *w;
    const PropTable *table;
    const uint32_t *ids;                                   // of the chosen things, or one 0 for the room
    uint32_t        count, first;                          // first: whose values stand here when they differ, the one that was chosen last
    const Thing    *thing;                                 // the same one; NULL = the room
    const PaperView *paper;                                // of a document: then `ids` are its blocks, and there is no world
} Sheet;

// What was changed in this frame. Applied at the end: the room is read again after every change, and the lines are being drawn.
typedef struct { bool own, reset; char name[OWN_NAME], text[TYPED_IN_FIELD]; PropValue v; uint8_t parts; } Edit;
static Edit edits[MOST_CHANGES];
static uint32_t edit_count;
static bool holding;                                       // the mouse holds a value, so more changes may follow

static Edit *add_edit(const char *name) {
    static Edit spare;
    Edit *c = edit_count < MOST_CHANGES ? &edits[edit_count++] : &spare;         // one mouse and one keyboard never make so many
    *c = (Edit){.parts = 7};
    ed_copy(c->name, sizeof c->name, name);
    return c;
}
static void set_text(const char *name, const char *text) {
    Edit *c = add_edit(name);
    ed_copy(c->text, sizeof c->text, text);
    c->v = (PropValue){.text = c->text, .bytes = (uint32_t)strlen(c->text)};
}
static void set_number(const char *name, double value) { add_edit(name)->v.n[0] = value; }

// ---- the values ----
static PropValue value_in(const Sheet *s, uint32_t id, uint32_t prop) { return s->paper ? prop_load(&s->table->props[prop], &s->paper->parts[id]) : world_get(s->w, id, prop); }
static bool given_in(const Sheet *s, uint32_t id, uint32_t prop) {
    if (!s->paper) return world_given(s->w, id, prop);
    const char *name = s->table->props[prop].name;         // the table may be the one of another kind
    return s->paper->given[id] >> prop_find(&DOC_BLOCK[s->paper->kinds[id]].table, name, (uint32_t)strlen(name)) & 1;
}
static bool equal(const Prop *p, const PropValue *a, const PropValue *b, int part) {
    if (p->kind == PROP_TEXT || p->kind == PROP_ASSET) return a->bytes == b->bytes && memcmp(a->text, b->text, a->bytes) == 0;
    return a->n[part] == b->n[part];
}
static UiShown shown_as(const Sheet *s, uint32_t prop, const PropValue *v, int part) {
    const Prop *p = &s->table->props[prop];
    bool given = given_in(s, s->first, prop);
    for (uint32_t i = 0; i < s->count; i++) {
        if (s->ids[i] == s->first) continue;
        const PropValue other = value_in(s, s->ids[i], prop);
        if (!equal(p, v, &other, part)) return UI_MIXED;
        given |= given_in(s, s->ids[i], prop);
    }
    return given ? UI_GIVEN : UI_QUIET;
}
static bool any_given(const Sheet *s, uint32_t prop) {
    for (uint32_t i = 0; i < s->count; i++)
        if (given_in(s, s->ids[i], prop)) return true;
    return false;
}
static const PropValue *from_kind(const Sheet *s, uint32_t prop) {       // what its kind says about it, or NULL
    static PropValue value;
    const World *gives = s->thing && s->thing->kind[0] && s->e->scene.script ? script_kinds(s->e->scene.script) : NULL;
    for (uint32_t i = 0; gives && i < gives->count; i++)
        if (strcmp(gives->things[i].kind, s->thing->kind) == 0 && world_given(gives, i + 1, prop)) return value = world_get(gives, i + 1, prop), &value;
    return NULL;
}

// Fields of its own, such as hp. What the table of the kind has stands here too, dim, and can get another value for this one thing.
static const char *own_text(const World *w, uint32_t id, const char *name) {
    static OwnField own;
    for (uint32_t n = 0; world_own(w, id, n, &own); n++)
        if (strcmp(own.name, name) == 0) return own.value;
    return NULL;
}
static const char *kind_says(const Sheet *s, const char *name) {
    const char *is, *value;
    for (uint32_t n = 0; s->thing && (is = ed_kind_field(s->e, s->thing->kind, n, &value)) != NULL; n++)
        if (strcmp(is, name) == 0) return value;
    return NULL;
}
static bool any_own(const Sheet *s, const char *name) {
    for (uint32_t i = 0; i < s->count; i++)
        if (own_text(s->w, s->ids[i], name)) return true;
    return false;
}
static bool one_kind(const Sheet *s) {                     // of all that are chosen
    for (uint32_t i = 0; i < s->count; i++)
        if (!s->thing || strcmp(world_thing(s->w, s->ids[i])->kind, s->thing->kind) != 0) return false;
    return true;
}

// ---- which lines there are ----
static bool one_of(const char *name, const char *list) {   // words with a space behind each
    const size_t n = strlen(name);
    for (const char *at = list; (at = strstr(at, name)) != NULL; at += n)
        if ((at == list || at[-1] == ' ') && at[n] == ' ') return true;
    return false;
}
// The few that most people want are there at once, the others behind "More": which ones depends on what the thing is.
static bool usual(const Sheet *s, const char *name) {
    const Thing *t = s->thing;
    if (!t) return !one_of(name, "sun_shadow light_edge rim camera_at camera_flat camera_soft camera_low camera_high ");
    if (one_of(name, "name kind parent at turn scale hidden shape velocity drag bounce lamp lamp_range lamp_power lamp_height lamp_flicker lamp_shadow lamp_angle clip clip_speed clip_loop mark ")) return true;
    if (one_of(name, "model ")) return !t->sprite[0] || t->model[0];
    if (one_of(name, "sprite ")) return !t->model[0];
    if (one_of(name, "tint glow shadow ")) return t->model[0] || t->sprite[0];
    if (one_of(name, "sprite_way sprite_height flip columns rows ")) return t->sprite[0] != 0;
    if (one_of(name, "frame frames frame_rate ")) return t->sprite[0] && (t->columns > 1 || t->rows > 1);
    if (one_of(name, "lamp_gap ")) return t->lamp_shadow > 0;
    if (one_of(name, "lamp_tilt lamp_soft lamp_picture ")) return t->lamp_angle > 0;
    if (one_of(name, "joint ")) return t->parent != 0;
    if (one_of(name, "radius ")) return t->shape == SHAPE_CIRCLE;
    if (one_of(name, "size ")) return t->shape == SHAPE_BOX;
    if (one_of(name, "solid sensor fixed ")) return t->shape != SHAPE_NONE;
    if (one_of(name, "low ")) return t->solid && t->fixed;
    if (one_of(name, "weight ")) return t->solid && !t->fixed;
    if (one_of(name, "team ")) return t->sensor;
    if (one_of(name, "mark_radius mark_fill mark_color ")) return t->mark != SIGN_NONE;
    if (one_of(name, "mark_width ")) return t->mark != SIGN_NONE && t->mark != SIGN_SPOT;
    if (one_of(name, "mark_open ")) return t->mark == SIGN_ARC;
    return false;
}
static bool starts_open(const Sheet *s, const char *group) {
    const Thing *t = s->thing;
    if (!t) return !one_of(group, "film air ");
    if (t->kind[0] && one_of(group, "body movement animation mark ")) return false;              // its kind says all of that, and a note says what
    if (one_of(group, "animation ")) return t->clip[0] || t->joint[0];
    if (one_of(group, "movement ")) return t->velocity[0] != 0 || t->velocity[1] != 0 || t->velocity[2] != 0 || t->drag != 0;
    if (one_of(group, "lamp ")) return t->lamp_range > 0;
    if (one_of(group, "mark ")) return t->mark != SIGN_NONE;
    return true;
}

typedef enum { LINE_GROUP, LINE_PROP, LINE_MORE, LINE_KIND, LINE_OWN, LINE_NEW, LINE_TITLE, LINE_ALIGN } LineKind;
typedef struct { LineKind kind; uint16_t at, group; bool open; } Line;                   // at: the property, the field of the kind, or the own field
static Line lines[MOST_LINES];

static uint32_t bit_of(const Sheet *s, uint32_t group) { return 1u << (s->thing ? group : group + 16); }
static bool is_open(const Sheet *s, uint32_t group, const char *name) {
    const SceneView *v = &s->e->scene;
    const uint32_t bit = bit_of(s, group);
    return v->folds & bit ? !(v->folded & bit) : starts_open(s, name);
}

static uint32_t own_lines(const Sheet *s, uint32_t count) {
    const bool open = is_open(s, OWN_GROUP, "own"), same = one_kind(s);
    const char *value;
    OwnField own;
    lines[count++] = (Line){LINE_GROUP, UINT16_MAX, OWN_GROUP, open};
    for (uint32_t n = 0; open && same && count + OWN_ROOM < MOST_LINES && ed_kind_field(s->e, s->thing->kind, n, &value); n++) lines[count++] = (Line){LINE_KIND, (uint16_t)n, OWN_GROUP, false};
    for (uint32_t n = 0; open && count + OWN_ROOM < MOST_LINES && world_own(s->w, s->first, n, &own); n++)
        if (!same || !kind_says(s, own.name)) lines[count++] = (Line){LINE_OWN, (uint16_t)n, OWN_GROUP, false};
    if (open) lines[count++] = (Line){LINE_NEW, 0, OWN_GROUP, false};
    return count;
}
enum { MOST_GROUPS = 16 };
typedef struct { uint16_t first, end, number; } Group;     // of the table. number: which one it is there
static uint32_t groups_of(const Sheet *s, Group out[MOST_GROUPS]) {        // in the order they stand here
    uint32_t count = 0;
    for (uint32_t p = 0; p < s->table->count; p++) {
        if (!p || strcmp(s->table->props[p].group, s->table->props[p - 1].group) != 0) out[count] = (Group){(uint16_t)p, 0, (uint16_t)count}, count++;
        out[count - 1].end = (uint16_t)(p + 1);
    }
    if (!s->thing || !s->thing->kind[0]) return count;
    static const char *const FIRST[] = {"thing", "place", "lamp", "picture"};                    // of a kind the rest is a matter of the script
    uint32_t to = 0;
    for (size_t i = 0; i < sizeof FIRST / sizeof *FIRST; i++) {
        if (i == 2 && !(s->thing->lamp_range > 0)) continue;
        for (uint32_t k = to; k < count; k++) {
            if (strcmp(s->table->props[out[k].first].group, FIRST[i]) != 0) continue;
            const Group one = out[k];
            memmove(&out[to + 1], &out[to], (k - to) * sizeof *out);
            out[to++] = one;
            break;
        }
    }
    return count;
}
// A document has so few properties that all of them are there. What it is about comes first: its name, its text.
static uint32_t paper_lines(const Sheet *s) {
    static const char *const ORDER[] = {"paper", "page", "field", "region", "picture", "text", "look", "place"};
    uint32_t count = 0;
    const DocBlockKind kind = s->paper->kinds[s->first];
    if (kind < DOC_PAPER) lines[count++] = (Line){LINE_ALIGN, 0, 0, false};
    for (size_t g = 0; g < sizeof ORDER / sizeof *ORDER; g++) {
        const uint32_t before = count;
        const int32_t words = strcmp(ORDER[g], "text") == 0 ? prop_find(s->table, "text", 4) : -1;                    // what a text says, before how large it is
        if (words >= 0) lines[count++] = (Line){LINE_PROP, (uint16_t)words, 0, false};
        for (uint32_t p = 0; p < s->table->count; p++) {
            if ((int32_t)p == words) continue;
            const Prop *prop = &s->table->props[p];
            if (strcmp(prop->group, ORDER[g]) != 0) continue;
            if (count == before && g > 4) lines[count++] = (Line){LINE_TITLE, (uint16_t)p, 0, false};
            lines[count++] = (Line){LINE_PROP, (uint16_t)p, 0, false};
        }
    }
    return count;
}
static uint32_t make_lines(const Sheet *s) {
    if (s->paper) return paper_lines(s);
    const SceneView *v = &s->e->scene;
    Group groups[MOST_GROUPS];
    uint32_t count = 0;
    const uint32_t group_count = groups_of(s, groups);
    const bool of_kind = s->thing && s->thing->kind[0];    // then its own fields are what it is about: they come early
    for (uint32_t g = 0; g < group_count; g++) {
        const uint16_t group = groups[g].number;
        const char *name = s->table->props[groups[g].first].group;
        const bool titled = strcmp(name, "thing") != 0, open = !titled || is_open(s, group, name);                    // the first group has no title: it is what the thing is
        uint32_t hidden = 0;
        if (titled) lines[count++] = (Line){LINE_GROUP, groups[g].first, group, open};
        for (uint32_t p = groups[g].first; p < groups[g].end && open; p++) {
            const char *is = s->table->props[p].name;
            if (strcmp(is, "id") == 0 || (strcmp(is, "name") == 0 && s->count > 1)) continue;                         // two things of one name help nobody
            const bool more = !usual(s, is) && !any_given(s, p);
            hidden += more;
            if (!more || v->more & bit_of(s, group)) lines[count++] = (Line){LINE_PROP, (uint16_t)p, group, false};
        }
        if (hidden) lines[count++] = (Line){LINE_MORE, 0, group, (v->more & bit_of(s, group)) != 0};
        if (of_kind && strcmp(name, "place") == 0) count = own_lines(s, count);
    }
    // "More" stands above what it opens, so that it does not run away from the mouse.
    for (uint32_t i = 0; i < count; i++) {
        if (lines[i].kind != LINE_MORE || !lines[i].open) continue;
        const Line more = lines[i];
        uint32_t to = i;
        while (to > 0 && lines[to - 1].kind == LINE_PROP) lines[to] = lines[to - 1], to--;
        lines[to] = more;
        uint32_t next = to;                                // first the usual ones, as before
        for (uint32_t k = to + 1; k <= i; k++) {
            const Prop *prop = &s->table->props[lines[k].at];
            if (!usual(s, prop->name) && !any_given(s, lines[k].at)) continue;
            const Line one = lines[k];
            memmove(&lines[next + 1], &lines[next], (k - next) * sizeof *lines);
            lines[next++] = one;
        }
    }
    return of_kind ? count : own_lines(s, count);
}

// ---- widgets ----
static void label_of(const Prop *p, char *out, size_t cap) {             // lamp_range in the group lamp is "range"
    const size_t n = strlen(p->group);
    if (strcmp(p->name, "lamp") == 0 || strcmp(p->name, "mark_color") == 0) ed_copy(out, cap, "colour");
    else if (strcmp(p->name, "camera_low") == 0) ed_copy(out, cap, "stay above");
    else if (strcmp(p->name, "camera_high") == 0) ed_copy(out, cap, "stay below");
    else ed_copy(out, cap, strncmp(p->name, p->group, n) == 0 && p->name[n] == '_' ? p->name + n + 1 : p->name);
    for (char *c = out; *c; c++)
        if (*c == '_') *c = ' ';
}

// A field of text. What is being typed stays here until it is done: the thing itself still has the old value.
static UiEdit text_field(const Sheet *s, Rect r, const char *name, const char *value, uint32_t cap, const char *hint, char *out) {
    SceneView *v = &s->e->scene;
    const bool mine = v->typing && v->typed_for == s->first && strcmp(v->typed_name, name) == 0;
    ed_copy(out, cap, value);
    const UiEdit edit = ui_field(r, name, mine ? v->typed : out, cap, hint);
    const bool has = ui_has_focus(name);
    if (!mine && has) {
        v->typing = true;
        v->typed_for = s->first;
        ed_copy(v->typed_name, sizeof v->typed_name, name);
        ed_copy(v->typed, sizeof v->typed, out);
    } else if (mine) {
        ed_copy(out, cap, v->typed);
        if (!has) v->typing = false;
    }
    return edit;
}

static UiPick picks[MOST_PICKS];
static char pick_names[MOST_PICKS][ASSET_NAME + 16];
static uint32_t pick_ids[MOST_PICKS];
static uint32_t add_pick(uint32_t n, const char *name, const char *note, const char *icon, uint32_t color, uint32_t id) {
    if (n >= MOST_PICKS) return n;
    ed_copy(pick_names[n], sizeof pick_names[n], name);
    pick_ids[n] = id;
    picks[n] = (UiPick){.name = pick_names[n], .note = note, .icon = icon, .color = color};
    return n + 1;
}
static bool hangs_on(const World *w, uint32_t id, uint32_t above) {
    for (int deep = 0; id && deep <= MAX_DEPTH; deep++) {
        if (id == above) return true;
        const Thing *t = world_thing(w, id);
        id = t ? t->parent : 0;
    }
    return false;
}
static Handle model_of(const Editor *e, const char *name) {
    const char *one;
    Handle handle = 0;
    for (uint32_t n = 0; name[0] && e->room.art && (one = room_art_name(e->room.art, false, n, &handle)) != NULL; n++)
        if (strcmp(one, name) == 0) return handle;
    return 0;
}

static uint32_t make_picks(const Sheet *s, const Prop *p) {
    const Editor *e = s->e;
    const char *name;
    uint32_t n = add_pick(0, "none", NULL, ICON_X, UI_FAINT, 0);
    if (s->paper) {                                        // sheets of small pictures too: those that lie on papers are another list than those of a room
        for (uint32_t i = 0; (name = pictures_name(e->room.pictures, i, NULL, NULL)) != NULL; i++) n = add_pick(n, name, NULL, ICON_IMAGE, UI_GREEN, 0);
        return n;
    }
    if (strcmp(p->from, "models") == 0) {
        static const char *const SHAPES[] = {"box", "sphere", "cylinder", "cone", "capsule", "plane", "wedge"};
        for (size_t i = 0; i < sizeof SHAPES / sizeof *SHAPES; i++) n = add_pick(n, SHAPES[i], "shape", ICON_BOX, UI_DIM, 0);
    }
    if (strcmp(p->from, "models") == 0 || strcmp(p->from, "images") == 0) {
        const bool image = p->from[0] == 'i';
        for (uint32_t i = 0; e->room.art && (name = room_art_name(e->room.art, image, i, NULL)) != NULL; i++) n = add_pick(n, name, NULL, image ? ICON_IMAGE : ICON_BOX, UI_GREEN, 0);
    } else if (strcmp(p->from, "kinds") == 0) {
        for (uint32_t i = 0; e->scene.script && (name = script_kind_name(e->scene.script, i)) != NULL; i++) n = add_pick(n, name, NULL, ICON_USER, UI_BLUE, 0);
    } else if (strcmp(p->from, "clips") == 0) {
        const Handle model = s->thing ? model_of(e, s->thing->model) : 0;
        for (uint32_t i = 0; model && (name = draw3d_clip_name(model, i)) != NULL; i++) n = add_pick(n, name, NULL, ICON_PLAY, UI_DIM, 0);
    } else if (strcmp(p->from, "joints") == 0) {
        const Thing *up = s->thing && s->thing->parent ? world_thing(s->w, s->thing->parent) : NULL;
        const Handle model = up ? model_of(e, up->model) : 0;
        for (uint32_t i = 0; model && (name = draw3d_joint_name(model, i)) != NULL; i++) n = add_pick(n, name, NULL, ICON_CROSSHAIR, UI_DIM, 0);
    } else if (strcmp(p->from, "things") == 0) {
        for (uint32_t i = 0; i < s->w->count; i++) {
            const uint32_t id = s->w->things[i].id;
            const char *icon;
            uint32_t color;
            char text[ASSET_NAME + 16];
            bool own = false;                              // nobody hangs on himself, nor on one of his own
            for (uint32_t k = 0; s->thing && k < s->count && !own; k++) own = hangs_on(s->w, id, s->ids[k]);
            if (own) continue;
            ed_thing_look(s->w, i, &icon, &color);
            ed_thing_name(s->w, i, text, sizeof text);
            if (s->thing) n = add_pick(n, text, s->w->things[i].kind[0] && s->w->things[i].name[0] ? s->w->things[i].kind : NULL, icon, color, id);
            else if (s->w->things[i].name[0]) n = add_pick(n, text, "name", icon, color, id);
        }
        for (uint32_t i = 0; !s->thing && e->scene.script && (name = script_kind_name(e->scene.script, i)) != NULL; i++) n = add_pick(n, name, "kind", ICON_USER, UI_BLUE, 0);
    }
    return n;
}

static void asset(const Sheet *s, Rect r, const Prop *p, const PropValue *v) {
    char text[ASSET_NAME + 16];
    const bool parent = p->kind == PROP_WHOLE, pictures = strcmp(p->from, "models") == 0 || strcmp(p->from, "images") == 0 || strcmp(p->from, "kinds") == 0;
    const char *icon = ICON_BOX;
    uint32_t color = UI_DIM;
    if (parent) {
        const uint32_t index = v->n[0] > 0 ? world_index(s->w, (uint32_t)v->n[0]) : NO_THING;
        text[0] = 0;
        if (index != NO_THING) ed_thing_name(s->w, index, text, sizeof text), ed_thing_look(s->w, index, &icon, &color);
    } else {
        ed_text(text, sizeof text, "%.*s", (int)v->bytes, v->text);
        if (strcmp(p->from, "images") == 0) icon = ICON_IMAGE;
        else if (strcmp(p->from, "kinds") == 0) icon = ICON_USER, color = UI_BLUE;
        else if (strcmp(p->from, "clips") == 0) icon = ICON_PLAY;
        else if (strcmp(p->from, "joints") == 0) icon = ICON_CROSSHAIR;
        else if (strcmp(p->from, "things") == 0) icon = ICON_CAMERA;
    }
    if (!ui_pick(r, p->name, text[0] ? icon : NULL, color, text, "none")) return;
    const uint32_t count = make_picks(s, p);
    int now = text[0] ? -1 : 0;
    for (uint32_t i = 1; i < count && now < 0; i++)
        if (parent ? pick_ids[i] == (uint32_t)v->n[0] : strcmp(picks[i].name, text) == 0) now = (int)i;
    const int taken = ui_pick_list(r, p->name, picks, count, now, pictures ? 40 : 0);
    for (uint32_t i = 1; pictures && i < count && ed_scene_ready(s->e); i++) ed_small_show(s->e, s->paper ? "sprite" : p->name, picks[i].name, picks[i].picture, picks[i].seen);
    if (taken < 0) return;
    if (parent) set_number(p->name, pick_ids[taken]);
    else set_text(p->name, taken ? picks[taken].name : "");
}

// The text of a document in one line, as it stands in the file: \\n is a new line.
static void in_one_line(const PropValue *v, char *out, size_t cap) {             // cut off when it does not fit
    size_t n = 0;
    for (uint32_t i = 0; i < v->bytes && n + 3 < cap; i++) {
        const char c = v->text[i];
        if (c == '\n' || c == '\\') out[n++] = '\\';
        out[n++] = c;
        if (c == '\n') out[n - 1] = 'n';
    }
    out[n] = 0;
}
static void out_of_one_line(char *text) {
    char *to = text;
    for (const char *from = text; *from; from++) {
        if (*from == '\\' && (from[1] == 'n' || from[1] == '\\')) *to++ = *++from == 'n' ? '\n' : '\\';
        else *to++ = *from;
    }
    *to = 0;
}
static void paper_text(const Sheet *s, Rect r, const Prop *p, const PropValue *v, bool mixed) {
    char old[TYPED_IN_FIELD], text[TYPED_IN_FIELD];
    const bool lines_too = strcmp(p->name, "text") == 0 || strcmp(p->name, "example") == 0;
    if (lines_too) in_one_line(v, old, sizeof old);
    else ed_text(old, sizeof old, "%.*s", (int)v->bytes, v->text);
    if (lines_too && strlen(old) + 8 > sizeof old) {       // a field of the interface would cut it
        if (ui_button(r, "Type it on the paper")) ed_type_in_place(s->e, s->first, false);
        return;
    }
    if (text_field(s, r, p->name, mixed ? "" : old, sizeof text, mixed ? "mixed" : "", text) != UI_DONE || (mixed ? !text[0] : strcmp(text, old) == 0)) return;
    if (lines_too) out_of_one_line(text);
    set_text(p->name, text);
}

static void value_of(const Sheet *s, Rect r, uint32_t prop) {
    static const char *const AXES[2][3] = {{"x", "y", "z"}, {"r", "g", "b"}};
    static const uint32_t COLORS[3] = {UI_RED, UI_GREEN, UI_BLUE};
    const Prop *p = &s->table->props[prop];
    const PropValue v = value_in(s, s->first, prop);
    char text[OWN_VALUE], name[OWN_NAME + 8];
    bool steady = false;
    ui_show_as(shown_as(s, prop, &v, 0));
    if (p->from && (p->kind == PROP_ASSET || p->kind == PROP_WHOLE || p->kind == PROP_TEXT)) asset(s, r, p, &v);
    else switch (p->kind) {
    case PROP_NUMBER:
    case PROP_WHOLE: {
        float n = (float)v.n[0];
        if (ui_number(r, p->name, NULL, 0, &n, p->step, p->low, p->high, &steady)) set_number(p->name, p->kind == PROP_WHOLE ? round((double)n) : (double)n);
        break;
    }
    case PROP_PAIR:                                        // only documents have such a one
        for (int i = 0; i < 2; i++) {
            Rect part = ui_cut_left(&r, floorf(r.w / (float)(2 - i)));
            if (!i) part.w -= 4;
            float n = (float)v.n[i];
            const bool size = strcmp(p->name, "size") == 0;
            const char *axis = size ? i ? "h" : "w" : i ? "y" : "x";
            ed_text(name, sizeof name, "%s %s", p->name, axis);
            ui_show_as(shown_as(s, prop, &v, i));
            const bool changed = ui_number(part, name, axis, UI_FAINT, &n, 1, p->low, p->high, &steady);
            holding |= steady;
            if (!changed) continue;
            Edit *c = add_edit(p->name);
            c->v.n[i] = round((double)n);
            c->parts = (uint8_t)(1 << i);
        }
        break;
    case PROP_THREE: {
        const bool light = strcmp(p->group, "light") == 0;
        if (light) {
            float rgb[3] = {(float)v.n[0], (float)v.n[1], (float)v.n[2]};
            const bool tight = (r.w - 32) / 3 < 44;        // with gaps of 4 a part would be narrower than 40
            const Rect patch = ui_cut_left(&r, tight ? 20 : 28);
            ui_cut_left(&r, tight ? 2 : 4);
            if (ui_colour(patch, p->name, rgb, &steady)) {
                Edit *c = add_edit(p->name);
                for (int i = 0; i < 3; i++) c->v.n[i] = (double)(roundf(rgb[i] * 1000) / 1000);          // the mixer has more digits than anybody wants to read
            }
            holding |= steady;
        }
        for (int i = 0; i < 3; i++) {
            Rect part = ui_cut_left(&r, floorf(r.w / (float)(3 - i)));
            const bool tight = light && r.w + part.w < (float)(3 - i) * 44;
            if (i < 2) part.w -= light && tight ? 2 : 4;
            float n = (float)v.n[i];
            ed_text(name, sizeof name, "%s %s", p->name, AXES[light][i]);
            ui_show_as(shown_as(s, prop, &v, i));
            const bool changed = ui_number(part, name, tight ? NULL : AXES[light][i], COLORS[i], &n, p->step, p->low, p->high, &steady);
            holding |= steady;
            if (!changed) continue;
            Edit *c = add_edit(p->name);
            c->v.n[i] = (double)n;
            c->parts = (uint8_t)(1 << i);
        }
        break;
    }
    case PROP_YES_NO: {
        bool on = v.n[0] != 0;
        ui_note(p->name, (Rect){r.x, r.y, 20, r.h});
        ui_push(p->name, (uint32_t)strlen(p->name));
        if (ui_check((Rect){r.x, r.y, 24, r.h}, "", &on)) set_number(p->name, on);
        ui_pop();
        break;
    }
    case PROP_COLOR: {
        uint32_t color = (uint32_t)v.n[0];
        if (ui_colour_hex(r, p->name, &color, &steady)) set_number(p->name, color);
        break;
    }
    case PROP_CHOICE: {
        const char *options[8];
        char words[128];
        uint32_t count = 0, at = (uint32_t)v.n[0];
        ed_copy(words, sizeof words, p->from);
        for (char *w = words; count < 8 && w; count++) {
            options[count] = w;
            w = strchr(w, '|');
            if (w) *w++ = 0;
            if (!options[count][0]) options[count] = "none";
        }
        if (ui_choice(r, p->name, options, count, &at)) set_number(p->name, at);
        break;
    }
    case PROP_TEXT:
    case PROP_ASSET: {
        if (s->paper) { paper_text(s, r, p, &v, shown_as(s, prop, &v, 0) == UI_MIXED); break; }
        char old[OWN_VALUE], hint[ASSET_NAME + 16] = "";
        ed_text(old, sizeof old, "%.*s", (int)v.bytes, v.text);
        if (strcmp(p->name, "name") == 0) ed_thing_name(s->w, world_index(s->w, s->first), hint, sizeof hint);                  // what the tree calls it without one
        if (text_field(s, r, p->name, old, p->bytes, hint, text) == UI_DONE && strcmp(text, old) != 0) set_text(p->name, text);
        break;
    }
    }
    holding |= steady;
    ui_show_as(UI_GIVEN);
}

// ---- the lines ----
static float menu_x = -1, menu_y;                          // where it opens at the end of this frame, -1 = not at all
static void menu_of(Editor *e, const char *name, bool own, float x, float y) {
    ed_copy(e->scene.menu_prop, sizeof e->scene.menu_prop, name);
    e->scene.menu_own = own;
    menu_x = x, menu_y = y;
}
static Rect name_of(const Sheet *s, Rect *row, const char *label, const char *name, const char *help, bool given, bool own) {
    const float wide = fminf(fmaxf(roundf(row->w * 0.33f), 84), 130);
    const Rect at = ui_cut_left(row, wide);
    ui_push(name, (uint32_t)strlen(name));
    const UiId id = ui_id("name");
    const UiMouse m = ui_mouse(id, at);
    if (m.over) ui_set_cursor(UI_CURSOR_HAND);
    char noted[OWN_NAME + 8];
    ed_text(noted, sizeof noted, "%s?", name);             // for robots: the value has the name itself
    ui_note(noted, at);
    ui_text((Rect){at.x, at.y, at.w - 6, at.h}, label, m.over ? UI_ACCENT : given ? UI_TEXT : UI_DIM, UI_LEFT);
    if (help) ui_tip(id, at, help);
    if (m.clicked || m.right) menu_of(s->e, name, own, at.x, at.y + at.h);
    ui_pop();
    return *row;
}

static bool own_mixed(const Sheet *s, const char *name, const char *value, const char *without) {        // without: what those have who say nothing
    for (uint32_t i = 0; i < s->count; i++) {
        const char *other = own_text(s->w, s->ids[i], name);
        if (!other) other = without;
        if (!other || strcmp(other, value) != 0) return true;
    }
    return false;
}
// What the kind says shows what sort of value it is: a switch, a number that can be dragged, or a text.
static const char *switched(const char *text) {            // "1", "0", or NULL when it is no switch
    return strcmp(text, "true") == 0 || strcmp(text, "yes") == 0 ? "1" : strcmp(text, "false") == 0 || strcmp(text, "no") == 0 ? "0" : NULL;
}
static bool is_number(const char *text, float *n) {
    char *end;
    *n = strtof(text, &end);
    return end != text && !*end && isfinite(*n);
}
static float step_of(const char *number) {                 // 30: 1, 0.9: 0.1, 0.25: 0.01
    const char *point = strchr(number, '.');
    return !point ? 1 : strlen(point) < 3 ? 0.1f : 0.01f;
}
static void own_value(const Sheet *s, Rect r, const char *field, const char *says, const char *old, bool mixed) {
    char text[OWN_VALUE], name[OWN_NAME + 8];
    float n, kind_n;
    bool changed = false, steady = false;
    ed_text(name, sizeof name, "own %s", field);
    ui_show_as(mixed ? UI_MIXED : !says || any_own(s, field) ? UI_GIVEN : UI_QUIET);
    if (says && switched(says) && switched(old)) {
        bool on = switched(old)[0] == '1';
        ui_note(name, (Rect){r.x, r.y, 20, r.h});
        ui_push(name, (uint32_t)strlen(name));
        changed = ui_check((Rect){r.x, r.y, 24, r.h}, "", &on);
        ed_copy(text, sizeof text, on ? "yes" : "no");
        ui_pop();
    } else if (says && is_number(says, &kind_n) && is_number(old, &n)) {
        changed = ui_number(r, name, NULL, 0, &n, step_of(says), -1e9f, 1e9f, &steady);
        ed_text(text, sizeof text, "%.7g", (double)n);
    } else changed = text_field(s, r, name, mixed ? "" : old, sizeof text, mixed ? "mixed" : "", text) == UI_DONE && (mixed ? text[0] != 0 : strcmp(text, old) != 0);
    holding |= steady;
    ui_show_as(UI_GIVEN);
    if (!changed) return;
    set_text(field, text);
    edits[edit_count - 1].own = true;
    edits[edit_count - 1].reset = !text[0] && says;        // nothing typed: what the kind says
}
static bool own_field_of(const char *typed, char name[OWN_NAME], char value[OWN_VALUE]) {           // "hp = 30"
    while (*typed == ' ') typed++;
    size_t n = 0;
    while (typed[n] && typed[n] != ' ' && typed[n] != '=') n++;
    if (!n || n >= OWN_NAME) return false;
    ed_text(name, OWN_NAME, "%.*s", (int)n, typed);
    typed += n;
    while (*typed == ' ' || *typed == '=') typed++;
    ed_copy(value, OWN_VALUE, typed);
    return *typed != 0;
}

// What a folded group of a kind is about, so that nobody has to open it to see that a hero is a solid circle.
static bool in_short(const Thing *t, const char *group, char *out, size_t cap) {
    static const char *const SHAPES[] = {"no shape", "circle", "box"}, *const SIGNS[] = {"none", "disc", "ring", "arc", "line", "spot"};
    if (!t || !t->kind[0]) return false;
    if (strcmp(group, "body") == 0) ed_text(out, cap, "%s%s%s", SHAPES[t->shape], t->shape == SHAPE_NONE ? "" : t->solid ? ", solid" : t->sensor ? ", sensor" : "", t->fixed && t->shape != SHAPE_NONE ? ", fixed" : "");
    else if (strcmp(group, "movement") == 0) ed_text(out, cap, t->drag > 0 ? "drag %g" : "none", (double)t->drag);
    else if (strcmp(group, "animation") == 0) ed_copy(out, cap, t->clip[0] ? t->clip : "none");
    else if (strcmp(group, "mark") == 0) ed_copy(out, cap, SIGNS[t->mark]);
    else return false;
    return true;
}

static void draw_line(const Sheet *s, Rect row, const Line *line) {
    SceneView *v = &s->e->scene;
    char label[64];
    switch (line->kind) {
    case LINE_TITLE:
        ed_copy(label, sizeof label, s->table->props[line->at].group);
        label[0] = (char)(label[0] - 32);
        ui_line(row.x, row.y + 0.5f, row.x + row.w, row.y + 0.5f, 1, ui_fade(UI_LINE, 0.7f));
        ui_text_font(row, FONT_BOLD, 12, label, UI_DIM, UI_LEFT);
        break;
    case LINE_ALIGN: ed_align_bar(s->e, row); break;
    case LINE_GROUP: {
        const char *group = line->at == UINT16_MAX ? "your own values" : s->table->props[line->at].group;
        bool open = line->open;
        char note[32] = "";
        uint32_t given = 0;
        ed_copy(label, sizeof label, group);
        label[0] = (char)(label[0] - 32);
        if (line->at == UINT16_MAX && s->thing && s->thing->kind[0]) ed_text(label, sizeof label, one_kind(s) ? "Values of %.40s" : "Their own values", s->thing->kind);
        if (line->at == UINT16_MAX) { for (OwnField own; world_own(s->w, s->first, given, &own); ) given++; }
        else for (uint32_t p = line->at; p < s->table->count && strcmp(s->table->props[p].group, group) == 0; p++) given += any_given(s, p);
        if (!open && !(s->count == 1 && in_short(s->thing, group, note, sizeof note)) && given) ed_text(note, sizeof note, "%u set", given);
        ui_line(row.x, row.y + 0.5f, row.x + row.w, row.y + 0.5f, 1, ui_fade(UI_LINE, 0.7f));
        if (ui_fold(ui_inset((Rect){row.x - 4, row.y, row.w + 8, row.h}, 2), label, note, &open)) {
            const uint32_t bit = bit_of(s, line->group);
            v->folds |= bit;
            v->folded = open ? v->folded & ~bit : v->folded | bit;
        }
        break;
    }
    case LINE_MORE: {
        char names[128] = "";
        bool open = line->open;
        for (uint32_t p = 0, group = 0; p < s->table->count && !open; p++) {
            if (p && strcmp(s->table->props[p].group, s->table->props[p - 1].group) != 0) group++;
            if (group != line->group || strcmp(s->table->props[p].name, "id") == 0 || usual(s, s->table->props[p].name) || any_given(s, p)) continue;
            label_of(&s->table->props[p], label, sizeof label);
            if (strlen(names) + strlen(label) + 3 > sizeof names) break;                 // nobody sees that many
            if (names[0]) ed_join(names, sizeof names, names, ", ", label);
            else ed_copy(names, sizeof names, label);
        }
        ui_push_number(line->group);
        if (ui_fold(ui_inset((Rect){row.x - 4, row.y, row.w + 8, row.h}, 3), "More", names, &open)) v->more ^= bit_of(s, line->group);
        ui_pop();
        break;
    }
    case LINE_PROP: {
        const Prop *p = &s->table->props[line->at];
        label_of(p, label, sizeof label);
        const Rect r = name_of(s, &row, label, p->name, p->help, any_given(s, line->at), false);
        const bool back = ui_focus_inside(r) && ui_key(UK_BACKSPACE, UI_ALT);
        if (back) ui_unfocus();
        value_of(s, ui_inset(r, 2), line->at);
        if (back) add_edit(p->name)->reset = true;         // after what the field may still have to say
        break;
    }
    case LINE_KIND:
    case LINE_OWN: {
        OwnField own;
        char old[OWN_VALUE];
        const char *says = NULL, *value;
        if (line->kind == LINE_KIND) {
            const char *is = ed_kind_field(s->e, s->thing->kind, line->at, &says);
            if (!is) break;
            value = own_text(s->w, s->first, is);
            own.name = is, own.value = value ? value : says;
        } else if (!world_own(s->w, s->first, line->at, &own)) break;
        ed_copy(old, sizeof old, own.value);
        const bool mixed = own_mixed(s, own.name, old, says), given = !says || any_own(s, own.name);
        ui_push("own", 3);
        Rect r = name_of(s, &row, own.name, own.name, NULL, given, true), cross = given ? ui_cut_right(&r, 24) : (Rect){0};
        const bool back = ui_focus_inside(r) && ui_key(UK_BACKSPACE, UI_ALT);
        if (back) ui_unfocus();
        own_value(s, ui_inset(r, 2), own.name, says, old, mixed);
        ui_push(own.name, (uint32_t)strlen(own.name));
        if (given && (back || ui_icon_button(ui_inset(cross, 2), says ? ICON_UNDO_2 : ICON_X, says ? "Back to what the kind says" : "Take this field away", false))) {
            Edit *c = add_edit(own.name);
            c->own = c->reset = true;
        }
        ui_pop();
        ui_pop();
        break;
    }
    case LINE_NEW: {
        char text[OWN_NAME + OWN_VALUE], name[OWN_NAME], value[OWN_VALUE];
        const UiEdit edit = text_field(s, ui_inset(row, 2), "new field", "", sizeof v->typed, "A new one, such as hp = 30", text);
        if (edit != UI_DONE || !text[0]) break;
        if (own_field_of(text, name, value)) set_text(name, value), edits[edit_count - 1].own = true;
        else ed_status(s->e, SAY_BAD, "A field needs a name and a value, such as hp = 30");
        break;
    }
    }
}

static void value_menu(const Sheet *s) {
    SceneView *v = &s->e->scene;
    if (menu_x >= 0) ui_open("value menu", menu_x, menu_y);
    menu_x = -1;
    if (!ui_is_open("value menu")) return;
    const int32_t prop = v->menu_own ? -1 : prop_find(s->table, v->menu_prop, (uint32_t)strlen(v->menu_prop));
    const Prop *p = prop >= 0 ? &s->table->props[prop] : NULL;
    const PropValue *kind = p ? from_kind(s, (uint32_t)prop) : NULL;
    const char *says = v->menu_own ? kind_says(s, v->menu_prop) : NULL;
    bool needed = false;                                   // by one of them, whose table may have it at another place than the common one
    for (uint32_t i = 0; i < s->count && s->paper && p; i++) {
        const int32_t own = prop_find(&DOC_BLOCK[s->paper->kinds[s->ids[i]]].table, p->name, (uint32_t)strlen(p->name));
        needed |= own >= 0 && (uint32_t)own < DOC_BLOCK[s->paper->kinds[s->ids[i]]].needed;
    }
    PropValue def = {0};
    char value[ASSET_NAME + 8] = "", from[ASSET_NAME + THING_NAME + 40] = "";
    if (says) ed_text(from, sizeof from, "Its kind %s says: %.60s", s->thing->kind, says);
    if (p) {
        memcpy(def.n, p->def, sizeof def.n);
        if (kind) def = *kind;
        if (p->kind == PROP_TEXT || p->kind == PROP_ASSET) ed_text(value, sizeof value, "%.*s", (int)def.bytes, def.bytes ? def.text : "");
        else prop_to_text(p, &def, value, sizeof value);
        if (!value[0] || strcmp(p->name, "parent") == 0) ed_copy(value, sizeof value, "none");
        if (needed) ed_copy(from, sizeof from, "It has to be there");
        else ed_text(from, sizeof from, kind ? "Its kind %s says: %s" : "Usually: %s", kind ? s->thing->kind : value, value);
    }
    char own_help[OWN_NAME + 64];
    ed_text(own_help, sizeof own_help, s->thing ? "A field of its own: scripts read it as me.%s" : "A field of the room itself.", v->menu_prop);
    const TextRun *help = text_layout(p ? p->help : own_help, UI_SIZE, 276);
    const float help_h = help ? help->height : 40;
    Rect in;
    if (!ui_popup("value menu", 300, help_h + 34 + (from[0] ? 24 : 0) + 9 + UI_ROW + 14, &in)) return;
    ui_cut_top(&in, 4);
    ui_text_font((Rect){in.x + 8, in.y, in.w - 16, 22}, FONT_CODE, 13, v->menu_prop, UI_TEXT, UI_LEFT);
    ui_cut_top(&in, 26);
    if (help) text_draw(ui_list(), help, in.x + 8, in.y, UI_DIM, ui_xform(), ui_clip_index(), TEXT_AUTO);
    ui_cut_top(&in, help_h + 4);
    if (from[0]) ui_text((Rect){in.x + 8, in.y, in.w - 16, 20}, from, UI_FAINT, UI_LEFT), ui_cut_top(&in, 24);
    ui_item_line(&in);
    if (ui_item(&in, p || says ? ICON_UNDO_2 : ICON_TRASH_2, p || says ? "Back to that value" : "Take it away", p ? "Alt+Backspace" : "", needed ? false : p ? any_given(s, (uint32_t)prop) : any_own(s, v->menu_prop))) {
        Edit *c = add_edit(v->menu_prop);
        c->reset = true;
        c->own = !p;
    }
    ui_popup_end();
}

// ---- the panel ----
static void head_of(Rect r, const char *icon, uint32_t color, const char *name, const char *note) {
    ui_cut_left(&r, 12), ui_cut_right(&r, 12);
    ui_icon(ui_cut_left(&r, 24), icon, 16, color);
    ui_text_font(r, FONT_TEXT, 12, note, UI_FAINT, UI_RIGHT);
    ui_cut_right(&r, ui_width(FONT_TEXT, 12, note) + 10);
    ui_text_font(r, FONT_BOLD, 14, name, UI_TEXT, UI_LEFT);
}

// ---- changing ----
static void apply(Editor *e, const Edit *c) {
    static uint32_t ids[MAX_THINGS];
    SceneView *v = &e->scene;
    const SceneTab *t = ed_scene(e);
    const uint32_t count = t->chosen_count ? t->chosen_count : 1;
    char why[WORLD_WHY] = "", text[WORLD_WHY + 40];
    if (t->chosen_count) memcpy(ids, t->chosen, count * sizeof *ids);
    else ids[0] = 0;
    if (strcmp(c->name, "name") == 0 && !c->own && ids[0]) { ed_rename_thing(e, ids[0], c->reset ? "" : c->text); return; }
    if (strcmp(c->name, "parent") == 0 && !c->own && ids[0]) { ed_hang(e, ids, count, c->reset ? 0 : (uint32_t)c->v.n[0]); return; }
    if (!v->editing) ed_scene_begin(e);
    v->editing = true;
    ed_copy(v->edited, sizeof v->edited, c->name);
    World *w = v->world;
    const int32_t prop = c->own ? -1 : prop_find(ids[0] ? &THING_TABLE : &SCENE_TABLE, c->name, (uint32_t)strlen(c->name));
    bool ok = c->own || prop >= 0;
    for (uint32_t i = 0; ok && i < count; i++) {
        if (c->own) { ok = world_set_own(w, ids[i], c->name, c->reset ? NULL : c->text, why); continue; }
        if (c->reset) { world_reset(w, ids[i], (uint32_t)prop); continue; }
        PropValue value = c->v;
        if (c->parts != 7) {
            const PropValue now = world_get(w, ids[i], (uint32_t)prop);
            for (int k = 0; k < 3; k++)
                if (!(c->parts & 1 << k)) value.n[k] = now.n[k];
        }
        if (value.text) value.text = c->text;
        ok = world_set(w, ids[i], (uint32_t)prop, &value, why);
    }
    if (ok && ids[0] && !c->own && strcmp(c->name, "kind") == 0) {                               // a hero brings his name along, and an imp does not keep it
        const uint32_t name = (uint32_t)prop_find(&THING_TABLE, "name", 4);
        for (uint32_t i = 0; i < count; i++)
            if (!world_given(w, ids[i], name)) world_reset(w, ids[i], name);
        ed_give_kinds(e, w);
        for (uint32_t i = 0; i < count; i++) ed_own_name(e, ids[i]);
    }
    if (ok) return;
    v->editing = false;
    ed_scene_cancel(e);
    ed_text(text, sizeof text, "Not changed: %s", why);
    ed_status(e, SAY_BAD, text);
}

static void finish(Editor *e) {                            // one step of undo
    SceneView *v = &e->scene;
    const SceneTab *t = ed_scene(e);
    char who[ASSET_NAME + 16] = "the room";
    v->editing = false;
    if (t->chosen_count == 1) ed_thing_name(v->world, world_index(v->world, t->chosen[0]), who, sizeof who);
    else if (t->chosen_count) ed_text(who, sizeof who, "%u things", t->chosen_count);
    ed_scene_done(e, "changed %s of %s", v->edited, who);
}

void ed_inspect_settle(Editor *e) { finish(e); }

// ---- changing a document ----
static void who_of(const PaperView *v, const PaperTab *t, char *out, size_t cap) {
    if (t->chosen_count == 1) ed_paper_name(v, t->chosen[0], out, cap);
    else if (t->chosen_count) ed_text(out, cap, "%u things", t->chosen_count);
    else ed_copy(out, cap, "the paper");
}
void ed_paper_edited(Editor *e) {                          // what was dragged or typed here becomes a step
    PaperView *v = &e->paper;
    const PaperTab *t = ed_paper_open(e);
    char who[64];
    v->editing = false;
    if (!t || !v->ahead) return;
    who_of(v, t, who, sizeof who);
    ed_paper_done(e, "changed %s of %s", v->edited, who);
}
static void apply_to_paper(Editor *e, const Edit *c) {
    PaperView *v = ed_paper(e);
    if (!v) return;
    const PaperTab *t = ed_paper_open(e);
    if (v->editing && strcmp(v->edited, c->name) != 0) ed_paper_edited(e);
    ed_copy(v->edited, sizeof v->edited, c->name);
    ed_paper_new(v);
    for (uint32_t i = 0; i < (t->chosen_count ? t->chosen_count : 1); i++) {
        const uint32_t block = t->chosen_count ? t->chosen[i] : 0;
        const PropTable *table = &DOC_BLOCK[v->kinds[block]].table;
        PropValue value = c->v;
        if (value.text) value.text = c->text;
        if (c->parts != 7) {                               // the other half stays what it is, in each of them
            const PropValue now = prop_load(&table->props[prop_find(table, c->name, (uint32_t)strlen(c->name))], &v->parts[block]);
            value.n[c->parts & 1] = now.n[c->parts & 1];
        }
        ed_paper_set(v, block, c->name, c->reset ? NULL : &value);
    }
    if (ed_paper_try(e)) { v->editing = true; return; }
    if (!v->editing) ed_paper_back(e);
    ed_paper_refuse(e);
}

static void paper_dock(Editor *e, Rect inside) {
    static const uint32_t PAPER[1] = {0};
    static Prop shared[MOST_SHARED];
    static PropTable common;
    PaperView *v = ed_paper(e);
    if (!v) {
        ed_empty(inside, ICON_SLIDERS_HORIZONTAL, "Nothing to set", "The document has a mistake.", 0);
        return;
    }
    const PaperTab *t = ed_paper_open(e);
    Sheet s = {.e = e, .paper = v, .ids = t->chosen_count ? t->chosen : PAPER, .count = t->chosen_count ? t->chosen_count : 1};
    s.first = s.ids[s.count - 1];
    s.table = &DOC_BLOCK[v->kinds[s.first]].table;
    common = (PropTable){.props = shared};
    for (uint32_t p = 0; p < s.table->count; p++) {        // of several kinds only what all of them have
        const Prop *prop = &s.table->props[p];
        bool all = true;
        for (uint32_t i = 0; i < s.count && all; i++) {
            const PropTable *other = &DOC_BLOCK[v->kinds[s.ids[i]]].table;
            const int32_t n = prop_find(other, prop->name, (uint32_t)strlen(prop->name));
            all = n >= 0 && other->props[n].kind == prop->kind && other->props[n].at == prop->at;
            if (all && s.count > 1 && strcmp(prop->name, "name") == 0) all = v->kinds[s.ids[i]] == DOC_REGION;       // only regions may share one
        }
        if (all) shared[common.count++] = *prop;
    }
    if (s.count > 1) s.table = &common;
    edit_count = 0;
    holding = false;
    ui_push("paper values", 12);
    ui_push_number(s.first);
    const DocBlockKind kind = v->kinds[s.first];
    char name[SCRIPT_NAME_MAX + 40], note[40] = "";
    const char *icon = ICON_LAYERS;
    uint32_t color = UI_DIM;
    who_of(v, t, name, sizeof name);
    if (s.count == 1) ed_paper_look(v, s.first, &icon, &color), ed_copy(note, sizeof note, kind == DOC_PAPER ? "" : DOC_BLOCK[kind].head);
    else ed_copy(note, sizeof note, "changed together");
    if (kind == DOC_PAPER) ed_copy(name, sizeof name, v->docs->docs[0].name);
    if (kind == DOC_PAGE || strcmp(note, name) == 0) note[0] = 0;
    name[0] = (char)(kind == DOC_BOX || kind == DOC_LINE || kind == DOC_PAGE ? name[0] - 32 * (name[0] >= 'a' && name[0] <= 'z') : name[0]);
    head_of(ui_cut_top(&inside, TOP), icon, color, name, note);

    const uint32_t count = make_lines(&s);
    Rect rows = ui_scroll(inside, "values", (float)count * ROW + 8);
    const Rect seen = ui_visible();
    rows.x += SIDE + 4, rows.w -= 2 * SIDE + 4;
    if (v->first_field[0]) ui_focus(v->first_field);
    v->first_field[0] = 0;
    for (uint32_t i = 0; i < count; i++) {
        const Rect row = {rows.x, rows.y + (float)i * ROW, rows.w, ROW};
        if (row.y + ROW < seen.y - 200 || row.y > seen.y + seen.h + 200) continue;
        draw_line(&s, row, &lines[i]);
    }
    ui_scroll_end();
    value_menu(&s);
    ui_pop();
    ui_pop();
    if (v->editing && ed_pressed(e, UK_ESCAPE)) ed_paper_back(e), v->editing = false, edit_count = 0;               // it was not meant
    for (uint32_t i = 0; i < edit_count; i++) apply_to_paper(e, &edits[i]);
    if (v->editing && !holding) ed_paper_edited(e);
}

bool ed_inspect_waits(Editor *e, Command command) {
    if ((e->screen != SCREEN_SCENE && e->screen != SCREEN_PAPER) || (e->screen == SCREEN_PAPER && e->paper.typing) || !ui_wants_text()) return false;
    ui_unfocus();
    e->scene.later = command;
    return true;
}

static void head(const Sheet *s, Rect r) {
    char name[ASSET_NAME + 16], note[32] = "";
    const char *icon = ICON_CLAPPERBOARD;
    uint32_t color = UI_GREEN;
    ed_copy(name, sizeof name, "The room");
    if (s->count > 1) ed_text(name, sizeof name, "%u things", s->count), icon = ICON_LAYERS, color = UI_DIM;
    else if (s->thing) {
        const uint32_t index = world_index(s->w, s->first);
        ed_thing_name(s->w, index, name, sizeof name);
        ed_thing_look(s->w, index, &icon, &color);
        ed_text(note, sizeof note, "id %u", s->first);
    }
    head_of(r, icon, color, name, s->count > 1 ? "changed together" : note);
}

void ed_inspect_dock(Editor *e, Rect r) {
    static const uint32_t ROOM[1] = {0};
    SceneView *v = &e->scene;
    Rect inside = ed_panel(r, NULL);
    Tab *tab = ed_tab(e);
    if (e->screen == SCREEN_PAPER && tab && ed_as_sheet(tab)) {
        paper_dock(e, inside);
        return;
    }
    World *w = tab && ed_as_room(tab) ? ed_scene_world(e) : NULL;
    if (!w) {
        ed_empty(inside, ICON_SLIDERS_HORIZONTAL, "Nothing to set", tab && ed_as_room(tab) ? "The scene has a mistake." : "The values of what is chosen stand here.", 0);
        return;
    }
    const SceneTab *t = ed_scene(e);
    Sheet s = {.e = e, .w = w, .table = t->chosen_count ? &THING_TABLE : &SCENE_TABLE, .ids = t->chosen_count ? t->chosen : ROOM, .count = t->chosen_count ? t->chosen_count : 1};
    s.first = s.ids[s.count - 1];
    s.thing = s.first ? world_thing(w, s.first) : NULL;
    edit_count = 0;
    holding = false;
    ui_push("inspector", 9);
    ui_push_number(s.first);
    head(&s, ui_cut_top(&inside, TOP));
    const uint32_t count = make_lines(&s);
    Rect rows = ui_scroll(inside, "values", (float)count * ROW + 8);
    const Rect seen = ui_visible();
    rows.x += SIDE + 4, rows.w -= 2 * SIDE + 4;
    if (v->first_field) ui_focus(s.thing ? "at x" : "sun r");
    v->first_field = false;
    for (uint32_t i = 0; i < count; i++) {
        const Rect row = {rows.x, rows.y + (float)i * ROW, rows.w, ROW};
        if (row.y + ROW < seen.y - 200 || row.y > seen.y + seen.h + 200) continue;         // those beside the window too, so that Tab gets there
        draw_line(&s, row, &lines[i]);
    }
    ui_scroll_end();
    value_menu(&s);
    ui_pop();
    ui_pop();

    if (v->editing && ed_pressed(e, UK_ESCAPE)) ed_scene_cancel(e), v->editing = false, edit_count = 0;             // it was not meant
    for (uint32_t i = 0; i < edit_count; i++) apply(e, &edits[i]);
    if (v->editing && !holding) finish(e);
}
