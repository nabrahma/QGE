// What of a list the camera can see, and what can throw a shadow into that. Both tests are careful: they keep a thing that is just
// outside, and never leave out one that shows. View3D.whole draws without them, and tests hold the two pictures against each other.
#include "draw3d/inside.h"
#include <string.h>

enum { FLAT_BACK = 200 };                           // as in list.c and draw3d.c
static const float SPARE = 0.01f;                   // metres, so that rounding never decides

static void plane(Seen3D *s, const float n[3], const float through[3]) {
    float *p = s->plane[s->planes++];
    memcpy(p, n, 3 * sizeof *p);
    const float length = unit3(p);
    p[3] = length > 0 ? -dot3(p, through) : 1e9f;   // no direction: it keeps everything
}

void seen_make(Seen3D *s, const Camera3D *c, float aspect, const Look3D *look) {
    *s = (Seen3D){0};
    if (!(aspect > 0) || !sane3d(c->at, 3) || !sane3d((const float[]){c->distance, c->turn, c->tilt, c->angle, c->height, aspect}, 6)) return;
    const Axes3D a = camera_axes(c);
    const bool flat = a.tan_half <= 0;
    const float half = flat ? max3f(c->height, 1e-3f) * 0.5f : a.tan_half, wide = half * aspect;
    for (int side = 0; side < 4; side++) {          // right, left, up, down
        const float *way = side < 2 ? a.right : a.up, to = side & 1 ? 1.0f : -1.0f, reach = side < 2 ? wide : half;
        float n[3], through[3];
        for (int i = 0; i < 3; i++) {
            n[i] = way[i] * to + (flat ? 0 : a.forward[i] * reach);
            through[i] = a.eye[i] - (flat ? way[i] * to * reach : 0);
        }
        plane(s, n, through);
    }
    float near[3];
    for (int i = 0; i < 3; i++) near[i] = a.eye[i] - (flat ? a.forward[i] * FLAT_BACK : 0);
    plane(s, a.forward, near);
    memcpy(s->sun_way, look->sun_way, sizeof s->sun_way);
    if (!sane3d(s->sun_way, 3)) { s->planes = 0; return; }           // draw3d.c takes another sun then, so nothing is known here
    unit3(s->sun_way);
    s->shadows = look->sun[0] > 0 || look->sun[1] > 0 || look->sun[2] > 0;
}

// How far a box reaches along a direction, from its middle.
static float reach_along(const Box3D *b, const float n[3]) {
    return fabsf(dot3(b->half[0], n)) + fabsf(dot3(b->half[1], n)) + fabsf(dot3(b->half[2], n)) + SPARE;
}

uint32_t seen_box(const Seen3D *s, const Box3D *b) {
    uint32_t got = SEEN_ITSELF | (s->shadows ? SEEN_SHADOW : 0);
    for (uint32_t i = 0; i < s->planes; i++) {
        const float *p = s->plane[i];
        if (dot3(p, b->at) + p[3] >= -reach_along(b, p)) continue;
        // The box is behind this side of the picture. Its shadow comes no nearer when the light goes away from there as well.
        got &= dot3(p, s->sun_way) > 0 ? SEEN_SHADOW : 0;
        if (!got) break;
    }
    return got;
}

bool seen_spark(const Seen3D *s, const GpuSpark *k) {
    // An image turns around its middle, so its corners are up to 0.71 of its size away. A tail goes from the middle to its end.
    const float reach = k->size + SPARE;
    for (uint32_t i = 0; i < s->planes; i++) {
        const float *p = s->plane[i];
        if (dot3(p, k->at) + p[3] + max3f(dot3(p, k->tail), 0) < -reach) return false;
    }
    return true;
}

bool seen_band(const Seen3D *s, const GpuBand *k) {
    for (uint32_t i = 0; i < s->planes; i++) {
        const float *p = s->plane[i];
        const float nearest = max3f(max3f(dot3(p, k->at), dot3(p, k->to)), max3f(dot3(p, k->at2), dot3(p, k->to2)));
        if (nearest + p[3] < -SPARE) return false;
    }
    return true;
}

bool list3d_sees(const List3D *l, const float at[3], float reach) {
    for (uint32_t i = 0; i < l->lamp_count; i++) {                  // its shadow may come from the side
        const Lamp3D *lamp = &l->lamps[i];
        const float d[3] = {at[0] - lamp->at[0], at[1] - lamp->at[1], at[2] - lamp->at[2]}, far = lamp->reach + reach;
        if (lamp->shadow > 0 && dot3(d, d) <= far * far) return true;
    }
    return seen_box(&l->seen, &(Box3D){.at = {at[0], at[1], at[2]}, .half = {{reach, 0, 0}, {0, reach, 0}, {0, 0, reach}}}) != 0;
}

void list3d_frame(List3D *l, float aspect) { seen_make(&l->seen, &l->camera, aspect, &l->look); }

// ---- lamps ----
// The picture is cut into tiles, and each has one bit for every lamp whose light can reach what shows there. A pixel asks only
// those. The tile is that of the place in the world, so shaders/world.hlsli finds it without knowing how large the picture is.
void lamp_tiles(const List3D *l, float aspect, bool whole, uint32_t tiles[TILES_3D]) {
    memset(tiles, 0, TILES_3D * sizeof *tiles);
    const Axes3D a = camera_axes(&l->camera);
    const bool flat = a.tan_half <= 0;
    const float half = flat ? max3f(l->camera.height, 1e-3f) * 0.5f : a.tan_half;
    for (uint32_t k = 0; k < l->lamp_count; k++) {
        float at[3], r;
        lamp_ball(&l->lamps[k], at, &r);
        const float d[3] = {at[0] - a.eye[0], at[1] - a.eye[1], at[2] - a.eye[2]};
        r += SPARE;
        const float depth = dot3(d, a.forward), to[2] = {dot3(d, a.right), -dot3(d, a.up)}, size[2] = {half * aspect, half};
        int low[2] = {0, 0}, high[2] = {TILES_ACROSS - 1, TILES_DOWN - 1};
        if (!whole && !flat && depth + r <= 0) continue;               // all of it is behind the eye
        for (int i = 0; i < 2 && !whole; i++) {
            float from = to[i] - r, till = to[i] + r;                  // metres from the middle of the picture, or, a metre away from the eye:
            if (!flat) {
                if (depth - r < 0.05f) continue;                       // the eye is in its light: every tile
                from /= from < 0 ? depth - r : depth + r;
                till /= till > 0 ? depth - r : depth + r;
            }
            const float count = i ? TILES_DOWN : TILES_ACROSS;
            const float first = (from / size[i] + 1) * 0.5f * count - 0.02f, last = (till / size[i] + 1) * 0.5f * count + 0.02f;
            low[i] = (int)clamp3f(floorf(first), 0, count), high[i] = (int)clamp3f(floorf(last), -1, count - 1);
        }
        for (int y = low[1]; y <= high[1]; y++) for (int x = low[0]; x <= high[0]; x++) tiles[y * TILES_ACROSS + x] |= 1u << k;
    }
}
