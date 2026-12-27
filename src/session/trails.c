// What a swung blade and a flying shot leave in the air. Each tick says where the thing was, and the picture draws a smooth band
// through that: what flies is asked once in a tick, what swings four times, in the same way in which pictures between two ticks show it.
#include "session/room.h"
#include "platform/platform.h"
#include <math.h>
#include <string.h>

#define TICK_SECONDS (1.0f / 60)
enum { POINTS = 96 };
static const float JUMP = 2.5f;                                     // metres from one place to the next: nobody flies that fast, so it was put there

static Trail *trail_for(Trails *t, uint32_t id, uint32_t room, uint32_t tick) {
    Trail *best = NULL;
    uint32_t oldest = UINT32_MAX;
    for (int i = 0; i < TRAILS; i++) {
        Trail *one = &t->list[i];
        if (one->id == id && one->room == room) return one;
        uint32_t last = 0;                                          // when it was in the air for the last time
        for (int k = 0; one->id && one->room == room && k < TRAIL_TICKS; k++) if (one->tick[k] <= tick && one->tick[k] + 1 > last) last = one->tick[k] + 1;
        if (last < oldest) oldest = last, best = one;
    }
    if (oldest >= tick) return NULL;                                // all of them are in the air now
    *best = (Trail){.id = id, .room = room};
    memset(best->tick, 255, sizeof best->tick);
    return best;
}

void trails_note(Trails *t, const World *w, RoomArt *art, uint32_t tick, uint32_t room) {
    for (uint32_t i = 0; i < w->count; i++) {
        const Thing *thing = &w->things[i];
        if (!(thing->trail_seconds > 0) || !(thing->trail & 255) || w->bodies[i].flags & BODY_HIDDEN) continue;
        Trail *one = trail_for(t, thing->id, room, tick);
        if (!one) continue;
        const uint32_t k = tick % TRAIL_TICKS;
        const float shown = world_place(w, i, 1).shown;
        one->color = (uint32_t)((float)(thing->trail & 255) * shown) << 24 | (thing->trail >> 8 & 255) << 16 | (thing->trail >> 16 & 255) << 8 | thing->trail >> 24;
        one->seconds = thing->trail_seconds, one->width = thing->trail_width, one->glow = thing->trail_glow, one->blade = thing->trail_blade != 0;
        one->swings = one->blade || thing->parent;
        one->tick[k] = tick;
        for (uint32_t part = one->swings ? 0 : TRAIL_PARTS - 1; part < TRAIL_PARTS; part++) {
            const Place3D place = room_place(w, i, art, (float)(part + 1) / TRAIL_PARTS);
            place3d_point(&place, (const float[3]){0, 0, 0}, one->at[k * TRAIL_PARTS + part]);
            place3d_point(&place, (const float[3]){0, thing->trail_blade, 0}, one->to[k * TRAIL_PARTS + part]);
        }
    }
}

// Between the points b and c, at `part` of the way: Catmull and Rom's curve, which goes through all of them.
static void curve(const float a[3], const float b[3], const float c[3], const float d[3], float part, float out[3]) {
    const float p = part, p2 = p * p, p3 = p2 * p;
    for (int i = 0; i < 3; i++) out[i] = 0.5f * (2 * b[i] + (c[i] - a[i]) * p + (2 * a[i] - 5 * b[i] + 4 * c[i] - d[i]) * p2 + (3 * b[i] - a[i] - 3 * c[i] + d[i]) * p3);
}
static bool far_apart(const float a[3], const float b[3]) {
    const float x = a[0] - b[0], y = a[1] - b[1], z = a[2] - b[2];
    return x * x + y * y + z * z > JUMP * JUMP;
}

void trails_draw(List3D *l, const Trails *t, uint32_t tick, uint32_t room, float alpha) {
    for (int i = 0; i < TRAILS; i++) {
        const Trail *one = &t->list[i];
        if (!one->id || one->room != room) continue;
        uint32_t last = 0;
        bool any = false;
        for (int k = 0; k < TRAIL_TICKS; k++) if (one->tick[k] <= tick && (!any || one->tick[k] > last)) last = one->tick[k], any = true;
        if (!any) continue;
        // The picture is between the last tick and the one before. All times are ticks back from `last`, where `now` is the front.
        const float gone = (float)(tick - last) + alpha - 1, now = gone > 0 ? 0 : -gone, end = one->seconds / TICK_SECONDS - gone;
        // A swing has four places in each tick. What flies has one, and the curve goes round its corners.
        const uint32_t parts = one->swings ? TRAIL_PARTS : 1, stride = TRAIL_PARTS / parts;
#define KEPT(back) (((last % TRAIL_TICKS + TRAIL_TICKS + 1) * TRAIL_PARTS - 1 - (back) * stride) % (TRAIL_TICKS * TRAIL_PARTS))
        uint32_t known = 1;                                         // places in a row, the newest counted
        while (known < TRAIL_TICKS * parts && last >= known / parts && one->tick[(last - known / parts) % TRAIL_TICKS] == last - known / parts
               && !far_apart(one->at[KEPT(known)], one->at[KEPT(known - 1)])) known++;
        const float stop = fminf(end, (float)(known - 1) / (float)parts);
        if (stop - now < 0.05f) continue;
        float at[POINTS][3], to[POINTS][3];
        const float wanted = (stop - now) * (one->swings ? 8 : 4);   // pieces for each tick, or as many as there are
        const uint32_t count = wanted < POINTS - 2 ? (uint32_t)wanted + 2 : POINTS;
        for (uint32_t k = 0; k < count; k++) {
            const float back = (now + (stop - now) * (float)k / (float)(count - 1)) * (float)parts;
            uint32_t b = (uint32_t)back;
            if (b > known - 2) b = known - 2;
            for (int edge = 0; edge < 2; edge++) {
                const float (*side)[3] = edge ? one->to : one->at;
                float before[3], after[3];                          // beyond both ends the curve goes on as it is bent there
                for (int axis = 0; axis < 3; axis++) {
#define SIDE(back) side[KEPT(back)][axis]
                    before[axis] = b ? SIDE(b - 1) : known > 2 ? 3 * SIDE(0) - 3 * SIDE(1) + SIDE(2) : SIDE(0);
                    after[axis] = b + 2 < known ? SIDE(b + 2) : b ? 3 * SIDE(b + 1) - 3 * SIDE(b) + SIDE(b - 1) : SIDE(b + 1);
#undef SIDE
                }
                curve(before, side[KEPT(b)], side[KEPT(b + 1)], after, back - (float)b, edge ? to[k] : at[k]);
            }
        }
#undef KEPT
        // Whoever is gone leaves a band that gets shorter and paler until it is over.
        const float left = gone > 0 ? 1 - gone * TICK_SECONDS / one->seconds : 1;
        const uint32_t color = (uint32_t)((float)(one->color >> 24) * left) << 24 | (one->color & 0xFFFFFF);
        if (one->glow > 0) add3d_band(l, &(Band3D){.at = (const float (*)[3])at, .to = one->blade ? (const float (*)[3])to : NULL, .count = count, .width = one->width, .color = color, .glow = one->glow});
    }
}
