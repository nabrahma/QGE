// Animation beyond the one clip of a thing: clips that blend into each other, clips on a part of the body, two clips in step, and a
// joint that looks at something. The world only counts times and shares, as exactly as everything else, so a replay and a save show
// the same picture. What it looks like is made of them in src/session/room.c.
//
// Every clip that was left stays until it is no longer seen, and a new change starts from the whole mix of them. When only the last
// one was remembered, a dash out of a blow that had just begun made the figure jump. One that loops runs on, so that no foot sticks to
// the ground; one that does not stands still, or the staff of a blow that was called off would strike all the same. See docs/research/v0.4-animation.md for numbers.
#include "world/inner.h"
#include <string.h>

// ---- time ----
float clip_on(float time, float speed, float length, bool loop) {
    time += speed * TICK;
    if (length > 0 && time >= length) {
        const float times = time / length;
        time = !loop ? length : times < 1e6f ? clampf(time - length * (float)(int32_t)times, 0, length) : 0;
    }
    return time > 1e6f ? 1e6f : time;
}

// One that goes on is between its two moments, also across its end. One that began anew, or stands still, is where it is now.
float clip_between(float was, float now, float speed, float length, bool loop, float alpha) {
    float gone = now - was;
    if (gone < 0 && loop) gone += length;
    return alpha < 1 && gone > 0 && gone <= speed * TICK * 1.01f ? now - gone * (1 - alpha) : now;
}

// The step goes from `time` up to, but not including, where the next one begins. So no moment is passed twice and none is missed.
bool clip_passes(float time, float speed, float length, bool loop, float moment) {
    if (!(speed > 0)) return false;
    const float next = time + speed * TICK;
    if (moment >= time && moment < next && (moment < length || length <= 0)) return true;
    return loop && length > 0 && next >= length && moment < next - length && moment >= 0;
}

// ---- finding ----
static uint32_t place_for(const World *w, uint32_t id) {           // of the first one that is not before it
    uint32_t low = 0, high = w->figure_count;
    while (low < high) {
        const uint32_t middle = (low + high) / 2;
        if (w->figures[middle].id < id) low = middle + 1;
        else high = middle;
    }
    return low;
}

const Figure *world_figure(const World *w, uint32_t id) {
    const uint32_t at = place_for(w, id);
    return at < w->figure_count && w->figures[at].id == id ? &w->figures[at] : NULL;
}

static bool needed(const Figure *f) { return f->past[0].clip[0] || f->layers[0].clip[0] || f->with[0] || f->aim[0]; }

void figures_sweep(World *w) {
    uint32_t kept = 0;
    for (uint32_t i = 0; i < w->figure_count; i++) {
        if (!needed(&w->figures[i]) || world_index(w, w->figures[i].id) == NO_THING) continue;
        if (kept != i) w->figures[kept] = w->figures[i];
        kept++;
    }
    memset(&w->figures[kept], 0, (w->figure_count - kept) * sizeof *w->figures);
    w->figure_count = kept;
}

static Figure *make(World *w, uint32_t id) {                       // or the one that is there. NULL: no room
    const uint32_t at = place_for(w, id);
    if (at < w->figure_count && w->figures[at].id == id) return &w->figures[at];
    if (w->figure_count == MAX_FIGURES) return NULL;
    memmove(&w->figures[at + 1], &w->figures[at], (w->figure_count - at) * sizeof *w->figures);
    w->figure_count++;
    memset(&w->figures[at], 0, sizeof *w->figures);
    w->figures[at].id = id;
    return &w->figures[at];
}

static bool full(char why[WORLD_WHY]) { return refuse(why, "256 figures blend, mix or aim already, which is all a room can have", NULL); }

// ---- one clip after another ----
static void forget_past(Figure *f, uint32_t from) { memset(&f->past[from], 0, (CLIP_PASTS - from) * sizeof *f->past); }

void figure_leaves(World *w, uint32_t index, bool for_another) {
    const Thing *t = &w->things[index];
    const bool blends = for_another && t->clip[0] && t->clip_blend > 0;
    Figure *f = blends ? make(w, t->id) : (Figure *)world_figure(w, t->id);
    if (!f) return;
    if (blends) {                                                  // with no room left the oldest goes: hardly anything of it is seen any more
        memmove(&f->past[1], &f->past[0], (CLIP_PASTS - 1) * sizeof *f->past);
        ClipPast *p = &f->past[0];
        memset(p, 0, sizeof *p);
        memcpy(p->clip, t->clip, sizeof p->clip);
        memcpy(p->with, f->with, sizeof p->with);
        p->share = f->share;
        p->time = p->time_was = t->clip_time, p->speed = t->clip_loop ? t->clip_speed : 0, p->length = t->clip_length, p->loop = t->clip_loop;
        p->left = p->left_was = p->whole = t->clip_blend;
    } else forget_past(f, 0);
    memset(f->with, 0, sizeof f->with);
    f->share = f->share_was = 0;
}

bool world_play_again(World *w, uint32_t id) {
    const uint32_t index = world_index(w, id);
    if (index == NO_THING || !w->things[index].clip[0]) return false;
    if (w->things[index].clip_time > 0) figure_leaves(w, index, true);
    w->things[index].clip_time = 0;
    return true;
}

// ---- layers ----
static uint32_t layers_of(const Figure *f) {
    uint32_t n = 0;
    while (n < CLIP_LAYERS && f->layers[n].clip[0]) n++;
    return n;
}

static void drop_layer(Figure *f, uint32_t at) {
    memmove(&f->layers[at], &f->layers[at + 1], (CLIP_LAYERS - 1 - at) * sizeof *f->layers);
    memset(&f->layers[CLIP_LAYERS - 1], 0, sizeof *f->layers);
}

static bool name_of(const char *prop, const char *text, char out[THING_NAME], char why[WORLD_WHY]) {      // as strict as the property
    const Prop *p = &THING_TABLE.props[prop_find(&THING_TABLE, prop, (uint32_t)strlen(prop))];
    PropValue v = {.text = text, .bytes = (uint32_t)strlen(text)};
    if (!prop_check(p, &v, why)) return false;
    memset(out, 0, THING_NAME);
    memcpy(out, v.text, v.bytes);
    return true;
}

bool world_play(World *w, uint32_t id, const ClipPlay *play, char why[WORLD_WHY]) {
    char clip[THING_NAME], from[THING_NAME];
    if (world_index(w, id) == NO_THING) return refuse(why, "this thing is not in the room", NULL);
    if (!name_of("clip", play->clip, clip, why) || !name_of("joint", play->from, from, why)) return false;
    if (!clip[0] || (!from[0] && !play->add)) return refuse(why, "a layer needs a clip and the joint it starts from", NULL);
    if (!(play->length > 0 && play->length <= 3600 && play->speed >= 0 && play->speed <= 10 && play->blend >= 0 && play->blend <= 2 && play->time <= 1e6f))
        return refuse(why, "a layer lasts up to 3600 seconds, at a speed from 0 to 10, and blends in up to 2 seconds", NULL);
    Figure *f = make(w, id);
    if (!f) return full(why);
    uint32_t n = layers_of(f);
    ClipLayer *l = NULL;
    for (uint32_t i = 0; i < n; i++) {
        ClipLayer *old = &f->layers[i];
        if (old->state != LAYER_PLAYS || old->add != play->add || strcmp(old->from, from) != 0) continue;
        if (!play->again && strcmp(old->clip, clip) == 0) l = old;
        else if (!play->add) old->state = LAYER_COVERED;
    }
    if (!l) {
        if (n == CLIP_LAYERS) {
            uint32_t least = 0;
            for (uint32_t i = 1; i < n; i++)
                if (f->layers[i].shown < f->layers[least].shown) least = i;
            drop_layer(f, least), n--;
        }
        l = &f->layers[n];
        memcpy(l->clip, clip, sizeof clip);
        memcpy(l->from, from, sizeof from);
        l->add = play->add;
        l->shown = l->shown_was = play->blend > 0 ? 0 : 1;
    }
    l->speed = play->speed, l->length = play->length, l->blend = play->blend, l->loop = play->loop;
    if (play->time >= 0) l->time = l->time_was = play->time < play->length ? play->time : play->length;
    else if (l->time > l->length) l->time = l->time_was = l->length;
    return true;
}

void world_stop(World *w, uint32_t id, const char *from) {
    Figure *f = (Figure *)world_figure(w, id);
    for (uint32_t i = 0; f && i < CLIP_LAYERS; i++)
        if (f->layers[i].clip[0] && f->layers[i].state == LAYER_PLAYS && (!from || strcmp(f->layers[i].from, from) == 0)) f->layers[i].state = LAYER_ENDS;
}

const ClipLayer *world_layer(const World *w, uint32_t id, const char *from) {
    const Figure *f = world_figure(w, id);
    for (uint32_t i = CLIP_LAYERS; f && i-- > 0;)
        if (f->layers[i].clip[0] && f->layers[i].state != LAYER_COVERED && strcmp(f->layers[i].from, from) == 0) return &f->layers[i];
    return NULL;
}

// ---- in step, and aiming ----
bool world_mix(World *w, uint32_t id, const char *with, float share, char why[WORLD_WHY]) {
    char name[THING_NAME];
    const uint32_t index = world_index(w, id);
    if (index == NO_THING) return refuse(why, "this thing is not in the room", NULL);
    if (!(share >= 0 && share <= 1)) return refuse(why, "share must be 0 to 1", NULL);
    if (!name_of("clip", with, name, why)) return false;
    const bool on = name[0] && share > 0;
    if (on && !w->things[index].clip[0]) return refuse(why, "there is no clip to mix it with", NULL);
    Figure *f = on ? make(w, id) : (Figure *)world_figure(w, id);
    if (!f) return on ? full(why) : true;
    const bool same = strcmp(f->with, name) == 0;
    memset(f->with, 0, sizeof f->with);
    if (on) memcpy(f->with, name, sizeof name);
    f->share = on ? share : 0;
    if (!same) f->share_was = f->share;
    return true;
}

bool world_aim(World *w, uint32_t id, const char *joint, float turn, float pitch, char why[WORLD_WHY]) {
    char name[THING_NAME];
    if (world_index(w, id) == NO_THING) return refuse(why, "this thing is not in the room", NULL);
    if (!(turn >= -180 && turn <= 180 && pitch >= -90 && pitch <= 90)) return refuse(why, "turn must be -180 to 180, and pitch -90 to 90", NULL);
    if (!name_of("joint", joint, name, why)) return false;
    if (!name[0]) return refuse(why, "a joint must have a name", NULL);
    const bool rest = turn == 0 && pitch == 0;
    Figure *f = rest ? (Figure *)world_figure(w, id) : make(w, id);
    if (!f) return rest ? true : full(why);
    if (strcmp(f->aim, name) != 0) {
        if (rest) return true;                                     // it lets go of a joint that nobody holds
        memcpy(f->aim, name, sizeof name);
        f->aim_turn = f->aim_pitch = f->turn_was = f->pitch_was = 0;
    }
    f->to_turn = turn, f->to_pitch = pitch;
    return true;
}

// ---- a step ----
void figures_begin(World *w) {
    for (uint32_t i = 0; i < w->figure_count; i++) {
        Figure *f = &w->figures[i];
        f->share_was = f->share, f->turn_was = f->aim_turn, f->pitch_was = f->aim_pitch;
        for (uint32_t k = 0; k < CLIP_PASTS; k++) f->past[k].time_was = f->past[k].time, f->past[k].left_was = f->past[k].left;
        for (uint32_t k = 0; k < CLIP_LAYERS; k++) f->layers[k].time_was = f->layers[k].time, f->layers[k].shown_was = f->layers[k].shown;
    }
}

static float nearer(float now, float to) {
    const float next = now + (to - now) * 0.2f;
    return absf(to - next) < 0.05f ? to : next;
}

static bool covered(const Figure *f, uint32_t at, bool *whole) {   // is there a newer one on the same joints that stays?
    for (uint32_t i = at + 1; i < CLIP_LAYERS; i++) {
        const ClipLayer *l = &f->layers[i];
        if (!l->clip[0] || l->add || l->state != LAYER_PLAYS || strcmp(l->from, f->layers[at].from) != 0) continue;
        *whole = l->shown >= 1;
        return true;
    }
    return false;
}

static void tick_layers(Figure *f) {
    for (uint32_t i = 0; i < CLIP_LAYERS && f->layers[i].clip[0];) {
        ClipLayer *l = &f->layers[i];
        l->time = clip_on(l->time, l->speed, l->length, l->loop);
        bool whole = false;
        if (l->state == LAYER_COVERED && !covered(f, i, &whole)) l->state = LAYER_ENDS;
        if (l->state == LAYER_PLAYS && !l->loop && l->speed > 0 && l->length - l->time <= l->blend * l->speed) l->state = LAYER_ENDS;
        const float by = l->blend > TICK ? TICK / l->blend : 1;
        if (l->state == LAYER_PLAYS) l->shown = l->shown + by < 1 ? l->shown + by : 1;
        else if (l->state == LAYER_ENDS) l->shown -= by;
        if (whole || l->shown <= 0) drop_layer(f, i);
        else i++;
    }
}

void figures_tick(World *w) {
    bool over = false;
    for (uint32_t i = 0; i < w->figure_count; i++) {
        Figure *f = &w->figures[i];
        for (uint32_t k = 0; k < CLIP_PASTS && f->past[k].clip[0]; k++) {
            ClipPast *p = &f->past[k];
            p->time = clip_on(p->time, p->speed, p->length, p->loop);
            p->left -= TICK;
            if (p->left <= 0) forget_past(f, k);                   // and all before it, which are only seen through it
        }
        tick_layers(f);
        if (f->aim[0]) {
            f->aim_turn = nearer(f->aim_turn, f->to_turn), f->aim_pitch = nearer(f->aim_pitch, f->to_pitch);
            if (f->aim_turn == 0 && f->aim_pitch == 0 && f->to_turn == 0 && f->to_pitch == 0) memset(f->aim, 0, sizeof f->aim), f->turn_was = f->pitch_was = 0;
        }
        over |= !needed(f);
    }
    if (over) figures_sweep(w);
}

// ---- for drawing ----
static float mix(float a, float b, float alpha) { return alpha >= 1 ? b : a + (b - a) * alpha; }

bool world_figure_at(const World *w, uint32_t id, float alpha, Figure *out) {
    const Figure *f = world_figure(w, id);
    if (!f) return false;
    *out = *f;
    out->share = mix(f->share_was, f->share, alpha);
    out->aim_turn = mix(f->turn_was, f->aim_turn, alpha), out->aim_pitch = mix(f->pitch_was, f->aim_pitch, alpha);
    for (uint32_t k = 0; k < CLIP_PASTS; k++) {
        ClipPast *p = &out->past[k];
        p->time = clip_between(p->time_was, p->time, p->speed, p->length, p->loop, alpha);
        p->left = mix(p->left_was, p->left, alpha);
    }
    for (uint32_t k = 0; k < CLIP_LAYERS; k++) {
        ClipLayer *l = &out->layers[k];
        l->time = clip_between(l->time_was, l->time, l->speed, l->length, l->loop, alpha);
        l->shown = mix(l->shown_was, l->shown, alpha);
    }
    return true;
}
