// Rooms that are seen from the side: the land, how one falls, runs and stands, what moves with whom, and the camera.
#include "world/inner.h"
#include "base/test.h"
#include <math.h>

static World w, back;
static WorldWork work;
static char why[WORLD_WHY], page[1 << 18];

static uint32_t thing(const char *lines) {                         // "shape = box; size = 1 1 1"
    const uint32_t id = world_add(&w);
    char part[128];
    while (*lines) {
        const char *end = strchr(lines, ';'), *equals = strchr(lines, '=');
        const size_t n = end ? (size_t)(end - lines) : strlen(lines);
        char name[32] = {0};
        memcpy(name, lines, (size_t)(equals - lines));
        name[strcspn(name, " ")] = 0;
        snprintf(part, sizeof part, "%.*s", (int)(n - (size_t)(equals - lines) - 1), equals + 1);
        if (!world_set_text(&w, id, name, part + strspn(part, " "), why)) printf("  %s: %s\n", name, why), CHECK(!"a property");
        lines += n;
        while (*lines == ';' || *lines == ' ') lines++;
    }
    return id;
}
static void set(uint32_t id, const char *name, const char *text) { CHECK(world_set_text(&w, id, name, text, why)); }
static void room(const char *land) {                               // rows from the top down, its lower left corner is at 0, 0
    SceneError error;
    char text[1 << 14];
    snprintf(text, sizeof text, "qge scene 2\n\n[scene]\nside = yes\ncamera_soft = 0\n%s%s", land[0] ? "\n[land]\nat = 0 0\n" : "", land);
    CHECK(scene_read(&w, &work, text, strlen(text), &error));
    if (error.line) printf("  %u: %s\n", error.line, error.message);
}
static void step(int n) { while (n-- > 0 && world_begin(&w)) world_tick(&w, &work); }
static const Thing *is(uint32_t id) { return world_thing(&w, id); }
static bool at(uint32_t id, float x, float y) {
    const bool right = absf(is(id)->at[0] - x) < 0.02f && absf(is(id)->at[1] - y) < 0.02f;
    if (!right) printf("  it is at %.3f %.3f and not at %.3f %.3f\n", (double)is(id)->at[0], (double)is(id)->at[1], (double)x, (double)y);
    return right;
}
#define HERO "solid = yes; shape = box; size = 0.6 0.6 1.2; "

TEST(side_falls_and_stands) {
    room("row = ........\nrow = ........\nrow = ........\nrow = ########\n");
    const uint32_t a = thing(HERO "at = 2 0 3"), ball = thing("solid = yes; shape = circle; radius = 0.25; at = 5 0 3; bounce = 0.5");
    CHECK(!(is(a)->contact & CONTACT_GROUND));
    step(10);
    CHECK(is(a)->at[1] < 3 && is(a)->at[1] > 2.2f && is(a)->velocity[1] < -7 && is(a)->velocity[1] > -8);     // 45 m/s2 for a sixth of a second
    float highest = 0;
    for (int i = 0; i < 120; i++) step(1), highest = i > 25 && is(ball)->at[1] > highest ? is(ball)->at[1] : highest;
    CHECK(at(a, 2, 1) && is(a)->contact == CONTACT_GROUND && is(a)->stands_on == 0 && is(a)->velocity[1] == 0);
    CHECK(at(ball, 5, 1) && highest > 1.05f && highest < 2);
    set(a, "falls", "0");
    set(a, "velocity", "0 0 3");
    step(30);
    CHECK(at(a, 2, 2.5f) && !is(a)->contact);                      // nothing pulls it
    set(a, "falls", "1");
    set(0, "fall_most", "5");
    set(a, "at", "2 0 50");
    step(60);
    CHECK(is(a)->velocity[1] == -5);
}

TEST(side_walls_and_ceilings) {
    room("row = ##########\nrow = #........#\nrow = #........#\nrow = #...#....#\nrow = ##########\n");
    const uint32_t a = thing(HERO "at = 2 0 1; climbs = 0");
    step(2);
    set(a, "velocity", "6 0 0");
    step(40);
    CHECK(at(a, 3.7f, 1) && is(a)->velocity[0] == 0 && is(a)->contact == (CONTACT_GROUND | CONTACT_RIGHT));
    set(a, "velocity", "0 0 16");
    int top = 0;
    for (int i = 0; i < 40; i++) step(1), top += (is(a)->contact & CONTACT_ABOVE) != 0;
    CHECK(top == 1 && at(a, 3.7f, 1));                             // its head was at the ceiling once
    set(a, "climbs", "1");
    set(a, "velocity", "6 0 0");
    step(1);
    CHECK(at(a, 3.7f + 0.1f, 2));                                  // now it steps up
    set(a, "velocity", "-9 0 0");
    step(60);
    CHECK(at(a, 1.3f, 1) && is(a)->contact & CONTACT_LEFT);
    CHECK(world_move(&w, a, 1, 0) && at(a, 2.3f, 1) && !world_move(&w, a, -5, 0) && at(a, 1.3f, 1));
}

TEST(side_slopes) {
    room("row = ..............\nrow = ..............\nrow = .../##\\.......\nrow = ../####\\..ab##\nrow = ##############\n");
    const uint32_t a = thing(HERO "at = 0.5 0 1; climbs = 0");
    float lowest = 9, highest = 0;
    int in_air = 0, ups = 0;
    step(2);
    for (int i = 0; i < 260; i++) {
        const float y = is(a)->at[1];
        world_set_text(&w, a, "velocity", "3 0 0", why);
        step(1);
        in_air += !(is(a)->contact & CONTACT_GROUND);
        ups += is(a)->at[1] > y;
        lowest = is(a)->at[1] < lowest ? is(a)->at[1] : lowest, highest = is(a)->at[1] > highest ? is(a)->at[1] : highest;
        const float x = is(a)->at[0], wanted = x < 2 ? 1 : x < 4 ? x - 1 : x < 6 ? 3 : x < 8 ? 9 - x : x < 10 ? 1 : x < 12 ? 1 + (x - 10) / 2 : 2;
        if (absf(is(a)->at[1] - wanted) > 0.32f) { printf("  at %.3f it is %.3f high and not %.3f\n", (double)x, (double)is(a)->at[1], (double)wanted); CHECK(!"on the slope"); break; }
        if (x > 2.4f && x < 3.6f) CHECK(absf(is(a)->at[1] - wanted) < 1e-3f && is(a)->contact & CONTACT_SLOPE);
    }
    CHECK(in_air == 0 && ups > 40 && lowest >= 1 && highest == 3);
    CHECK(is(a)->at[0] > 13);
    set(a, "velocity", "0 0 0");
    set(a, "at", "3 0 5");                                         // from above onto the slope, and it stays there
    step(60);
    CHECK(at(a, 3, 2));
}

TEST(side_low_platforms) {
    room("row = ........\nrow = ........\nrow = ..====..\nrow = ........\nrow = ........\nrow = ########\n");
    const uint32_t a = thing(HERO "at = 3 0 1");
    step(2);
    set(a, "velocity", "0 0 18");
    step(50);
    CHECK(at(a, 3, 4) && is(a)->contact == CONTACT_GROUND);        // through it from below, and onto it
    set(a, "velocity", "3 0 0");
    step(20);
    CHECK(at(a, 4, 4));
    CHECK(world_drop(&w, a, 6) && !world_drop(&w, 99, 6));
    set(a, "velocity", "0 0 0");
    step(40);
    CHECK(at(a, 4, 1) && is(a)->drops == 0);
    const uint32_t thin = thing("solid = yes; fixed = yes; low = yes; shape = box; size = 2 1 0.2; at = 1.2 0 2");
    set(a, "at", "1 0 1");
    set(a, "velocity", "0 0 12");
    step(50);
    CHECK(at(a, 1, 2.2f) && is(a)->stands_on == thin);
}

TEST(side_what_moves_takes_along) {
    room("row = ............\nrow = ............\nrow = ............\nrow = ############\n");
    const uint32_t lift = thing("solid = yes; fixed = yes; shape = box; size = 2 1 0.4; at = 2 0 1"), a = thing(HERO "at = 2 0 1.4"), b = thing(HERO "at = 6 0 1");
    step(3);
    CHECK(is(a)->stands_on == lift);
    set(lift, "velocity", "0 0 1");
    step(60);
    CHECK(at(lift, 2, 2) && at(a, 2, 2.4f) && is(a)->contact & CONTACT_GROUND);
    set(lift, "velocity", "0 0 -1");
    step(60);
    CHECK(at(a, 2, 1.4f) && is(a)->contact & CONTACT_GROUND);
    set(lift, "velocity", "2 0 0");
    step(60);
    CHECK(at(lift, 4, 1) && at(a, 4, 1.4f));
    step(60);                                                      // and pushes who stands in its way
    CHECK(at(lift, 6, 1) && at(b, 7.3f, 1) && !(is(b)->contact & CONTACT_CRUSHED));
    set(lift, "velocity", "0 0 0");
    const uint32_t press = thing("solid = yes; fixed = yes; shape = box; size = 1 1 1; at = 7.4 0 3; velocity = 0 0 -2");
    int crushed = 0;
    for (int i = 0; i < 60; i++) step(1), crushed += (is(b)->contact & CONTACT_CRUSHED) != 0;
    CHECK(crushed > 0 && is(press)->at[1] < 1.1f);
}

TEST(side_nothing_is_ever_in_a_wall) {                             // whatever its speed, over a thousand rooms of chance
    Pcg32 r;
    pcg32_seed(&r, 11, 1);
    static const char CELLS[] = "....................######==/\\ab";
    int landed = 0;
    for (int round = 0; round < 2000; round++) {
        char text[2048], *to = text;
        for (int y = 0; y < 12; y++) {
            to += snprintf(to, 16, "row = ");
            for (int x = 0; x < 20; x++) *to++ = y == 0 || y == 11 || x == 0 || x == 19 ? '#' : CELLS[pcg32_below(&r, sizeof CELLS - 1)];
            *to++ = '\n';
        }
        *to = 0;
        room(text);
        const uint32_t a = thing(HERO "climbs = 0.3");
        float x = 0, y = 0;
        bool found = false;
        for (int n = 0; n < 200 && !found; n++) {
            x = 1.5f + (float)pcg32_below(&r, 17);
            y = 1 + (float)pcg32_below(&r, 9);
            found = world_land(&w, x, y + 0.5f) == LAND_NONE && world_land(&w, x, y + 1.5f) == LAND_NONE;
        }
        if (!found) continue;
        const PropValue there = way_value(x, y + 0.01f, 0);
        world_set(&w, a, (uint32_t)prop_find(&THING_TABLE, "at", 2), &there, why);
        for (int n = 0; n < 60; n++) {
            const float vx = (float)pcg32_below(&r, 4001) / (round % 2 ? 40 : 250) - (round % 2 ? 50 : 8);
            const float vy = (float)pcg32_below(&r, 4001) / (round % 2 ? 40 : 250) - (round % 2 ? 50 : 8);
            const PropValue v = way_value(vx, n % 3 ? is(a)->velocity[1] : vy, 0);
            world_set(&w, a, (uint32_t)prop_find(&THING_TABLE, "velocity", 8), &v, why);
            step(1);
            const Thing *t = is(a);
            landed += (t->contact & CONTACT_GROUND) != 0;
            CHECK(t->at[0] > 1.29f && t->at[0] < 18.71f && t->at[1] > 0.99f && t->at[1] < 9.81f);
            bool in = false;                                       // its middle column may never be in solid land
            for (float up = 0.05f; up < 1.15f; up += 0.25f) in |= world_land(&w, t->at[0], t->at[1] + up) == LAND_SOLID;
            const float x_in = t->at[0] - floorf(t->at[0]), y_in = t->at[1] - floorf(t->at[1]);
            const uint8_t kind = world_land(&w, t->at[0], t->at[1]);
            in |= (kind == LAND_UP && y_in < x_in - 0.01f) || (kind == LAND_DOWN && y_in < 1 - x_in - 0.01f);
            if (in) { printf("  round %d step %d: %.3f %.3f\n%s", round, n, (double)t->at[0], (double)t->at[1], text); CHECK(!"free"); return; }
        }
    }
    printf("  it stood %d times\n", landed);
    CHECK(landed > 10000);
}

TEST(side_rays_and_ways) {
    room("row = ............\nrow = ............\nrow = .....#......\nrow = .....#..==..\nrow = .....#......\nrow = ############\n");
    RayHit hit;
    const Ask tall = {.only = ASK_TALL}, walls = {.only = ASK_WALLS};
    CHECK(world_ray(&w, 1, -2, 10, -2, 0, &tall, &hit) && hit.id == 0 && absf(hit.x - 5) < 1e-4f && absf(hit.nx + 1) < 1e-4f && absf(hit.distance - 4) < 1e-4f);
    CHECK(!world_ray(&w, 1, -5, 10, -5, 0, &tall, &hit));
    CHECK(world_ray(&w, 9, -5, 9, -1.5f, 0, &walls, &hit) && absf(hit.z + 3) < 1e-3f && absf(hit.nz + 1) < 1e-3f);       // onto the platform; up is -z
    CHECK(!world_ray(&w, 9, -5, 9, -1.5f, 0, &tall, &hit));
    CHECK(world_ray(&w, 1, -5, 1, 0, 0.5f, &walls, &hit) && absf(hit.distance - 3.5f) < 1e-3f);

    // Someone who flies finds the way over the wall.
    const uint32_t bat = thing("solid = yes; shape = circle; radius = 0.3; flies = yes; at = 2 0 1.2"), hero = thing(HERO "at = 9 0 1");
    CHECK(!world_sees(&w, 2, -1.5f, 9, -1.5f));
    int steps = 0;
    for (; steps < 600; steps++) {
        const Way way = world_way(&w, &work, bat, hero);
        if (!way.found || way.distance < 1) break;
        const PropValue v = way_value(way.dx * 4, -way.dz * 4, 0);
        world_set(&w, bat, (uint32_t)prop_find(&THING_TABLE, "velocity", 8), &v, why);
        step(1);
    }
    CHECK(steps > 100 && steps < 300 && is(bat)->at[0] > 8);
}

TEST(side_camera) {
    room("row = ########################################\nrow = ........................................\nrow = ........................................\nrow = ........................................\n"
         "row = ........................................\nrow = ........................................\nrow = ........................................\nrow = ........................................\n"
         "row = ........................................\nrow = ........................................\nrow = ........................................\nrow = ........................................\n"
         "row = ........................................\nrow = ........................................\nrow = ........................................\nrow = ########################################\n");
    const uint32_t a = thing(HERO "at = 20 0 1; name = Hero");
    set(0, "camera_follow", "Hero"), set(0, "camera_distance", "10"), set(0, "camera_angle", "40"), set(0, "camera_ahead", "2");
    step(5);
    const float up = 10 * tanf(20 * 3.14159265f / 180), across = up * 16 / 9;
    CHECK(absf(w.camera.at[0] - 20) < 0.01f && absf(w.camera.at[1] - up) < 0.01f);         // its lower edge is the edge of the land
    for (int i = 0; i < 60; i++) set(a, "velocity", "3 0 0"), step(1);
    CHECK(absf(w.camera.at[0] - is(a)->at[0] - 2) < 0.01f);
    for (int i = 0; i < 120; i++) set(a, "velocity", "-9 0 0"), step(1);
    CHECK(absf(w.camera.at[0] - (is(a)->at[0] - 2 > across ? is(a)->at[0] - 2 : across)) < 0.01f);
    set(0, "camera_inside", "no");
    set(a, "velocity", "0 0 14");                                  // a small jump does not move the picture, a high one does
    const float before = w.camera.at[1];
    step(1);
    set(0, "camera_loose", "20");
    const float level = w.camera.at[1];
    step(20);
    CHECK(is(a)->at[1] > 2 && w.camera.at[1] == level && before >= level);
    set(0, "camera_loose", "0.5");
    step(1);
    CHECK(absf(w.camera.at[1] - (is(a)->at[1] - 0.5f)) < 1e-3f);
    set(0, "camera_inside", "yes");
    const uint32_t zone = thing("shape = box; size = 30 1 14; at = 20 0 1; camera_zone = yes");
    set(a, "at", "20 0 1"), set(a, "velocity", "0 0 0");
    step(40);
    CHECK(absf(w.camera.at[1] - 1 - up) < 0.01f);
    set(zone, "size", "3 1 3");                                    // smaller than the picture: its middle
    step(2);
    CHECK(absf(w.camera.at[0] - 20) < 0.01f && absf(w.camera.at[1] - 2.5f) < 0.01f);
    const WorldView v = world_view(&w, 1);
    CHECK(v.pitch == 0 && v.turn == 0);
}

TEST(side_land_in_files_and_saves) {
    static const char TEXT[] = "qge scene 2\n\n# a cave\n[scene]\nside = yes\n\n[land]\n  # drawn by hand\n  at = -2 -1\n  row = ....#\n  row = =/#\\.\n  row = abcd#\n\n[thing]\nid = 1\nname = stone\n";
    SceneError error;
    CHECK(scene_read(&w, &work, TEXT, sizeof TEXT - 1, &error));
    CHECK(w.land.x == -2 && w.land.y == -1 && w.land.w == 5 && w.land.h == 3 && w.land_hash != 0);
    CHECK(world_land(&w, 2.5f, 1.5f) == LAND_SOLID && world_land(&w, -1.5f, 0.5f) == LAND_LOW && world_land(&w, -0.5f, 0.5f) == LAND_UP && world_land(&w, 1.5f, 0.5f) == LAND_DOWN);
    CHECK(world_land(&w, -1.5f, -0.5f) == LAND_UP_1 && world_land(&w, 1.5f, -0.5f) == LAND_DOWN_2 && world_land(&w, 9, 0) == LAND_NONE && world_land(&w, -1.5f, -1.5f) == LAND_NONE);
    size_t n = scene_write(&w, page, sizeof page);
    page[n] = 0;
    CHECK(strstr(page, "[land]\nat = -2 -1\nrow = ....#\nrow = =/#\\.\nrow = abcd#\n") && scene_read(&back, &work, page, n, &error) && memcmp(&back.land, &w.land, sizeof w.land) == 0);

    // Only the row that changed is another one in the text of somebody.
    static char out[1 << 16];
    CHECK(world_land_put(&w, 0, 1, 2, 1, LAND_SOLID));
    n = scene_change(TEXT, sizeof TEXT - 1, &w, &back, &work, out, sizeof out, &error);
    out[n] = 0;
    CHECK(strcmp(out, "qge scene 2\n\n# a cave\n[scene]\nside = yes\n\n[land]\n  # drawn by hand\n  at = -2 -1\n  row = ..###\n  row = =/#\\.\n  row = abcd#\n\n[thing]\nid = 1\nname = stone\n") == 0);
    CHECK(world_land_frame(&w, -3, -1, 7, 5) && world_land(&w, 2.5f, 1.5f) == LAND_SOLID && world_land(&w, -1.5f, -0.5f) == LAND_UP_1 && world_land(&w, -2.5f, 0) == LAND_NONE);
    n = scene_change(TEXT, sizeof TEXT - 1, &w, &back, &work, out, sizeof out, &error);
    out[n] = 0;
    CHECK(strstr(out, "  # drawn by hand\n  at = -3 -1\n  row = .......\n  row = .......\n  row = ...###.\n  row = .=/#\\..\n  row = .abcd#.\n\n[thing]"));
    const uint32_t whole = scene_whole_files(&work);
    CHECK(world_land_frame(&w, 0, 0, 0, 0) && w.land_hash == 0);
    n = scene_change(TEXT, sizeof TEXT - 1, &w, &back, &work, out, sizeof out, &error);
    out[n] = 0;
    CHECK(n && !strstr(out, "row") && strstr(out, "name = stone") && back.land.h == 0);
    CHECK(world_land_frame(&w, 0, 0, 3, 1) && world_land_put(&w, -5, -5, 20, 20, LAND_SOLID) && !world_land_put(&w, 9, 9, 1, 1, LAND_SOLID));
    n = scene_change("qge scene 2\n", 12, &w, &back, &work, out, sizeof out, &error);
    out[n] = 0;
    CHECK(strstr(out, "[land]\nat = 0 0\nrow = ###\n"));
    CHECK(scene_whole_files(&work) <= whole + 1);

    static const char *const BAD[] = {"[land]\nrow = ..\nrow = ...\n", "[land]\nrow = .x.\n", "[land]\nat = 1.5 0\n", "[land]\nat = 1 -3 2\n", "[land]\nat = 0 0\nat = 0 0\n", "[land]\ncolor = 1\n", "[land]\nrow = .\n[land]\n", "[land]\nrow =\n"};
    for (uint32_t i = 0; i < sizeof BAD / sizeof *BAD; i++) {
        snprintf(page, sizeof page, "qge scene 2\n%s", BAD[i]);
        CHECK(!scene_read(&back, &work, page, strlen(page), &error) && error.line > 1 && error.message[0]);
    }
}

TEST(side_goes_on_from_a_save) {
    static World other, kept;
    static uint8_t save[1 << 18], again[1 << 18];
    room("row = ....................\nrow = ....................\nrow = ......==............\nrow = ....../\\............\nrow = ####################\n");
    const uint32_t lift = thing("solid = yes; fixed = yes; shape = box; size = 2 1 0.4; at = 12 0 1; velocity = 0.5 0 0"), a = thing(HERO "at = 2 0 4"), b = thing(HERO "at = 12 0 3");
    set(0, "camera_follow", "nobody");
    world_follow(&w, a);
    for (int round = 0; round < 40; round++) {
        set(a, "velocity", round % 3 ? "4 6 0" : "-5 0 0");
        if (round % 5 == 0) world_drop(&w, a, 9);
        step(3);
        const size_t n = world_save(&w, save, sizeof save);
        CHECK(n && n < 4096 && world_load(&other, &work, save, n) && world_save(&other, again, sizeof again) == n && memcmp(save, again, n) == 0);
        SimSection one[2], two[2];
        kept = w;
        step(10);
        world_sections(&w, one);
        back = w, w = other;
        step(10);
        world_sections(&w, two);
        CHECK(one[0].hash == two[0].hash && one[1].hash == two[1].hash);
        w = kept;
        step(2);
    }
    CHECK(is(b)->stands_on == lift);
}
