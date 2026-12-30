// Any bytes may arrive as a saved game with a room, as a scene that a game with rules enters, or as clips.txt. First byte: which one.
// 'd' damages a good save: a place, three bytes, and what it gets there. Then its room may be lost, but nothing of `state`. Its marks are made right
// again, so that the parts are read; 'D' is the same without that, and then nothing but the room can be lost.
// What a session takes must save back to the same bytes, the game must survive it, and a refusal must change nothing.
#include "session/room.h"
#include <string.h>

int LLVMFuzzerTestOneInput(const uint8_t *data, size_t size);

// Touches every property and every own field that is there, the way a game would, and asks the room what can be asked.
static const char GAME[] =
    "local imp = { radius = 0.3, solid = true, team = 2 }\n"
    "function imp.on_spawn(me, state) state.n = state.n + 1 me.born = state.n end\n"
    "function imp.on_tick(me, state, input)\n"
    "  local other = qge.nearest('imp', me)\n"
    "  if other then local dx, dz = me:way_to(other) if dx then me:move(dx * 0.05, dz * 0.05) end me:look_at(other) me.friend = other end\n"
    "  for k, v in pairs(me) do if math.type(v) == 'integer' and v < 1000 then me[k] = v + 1 end end\n"
    "  if me.old and not me.old.gone then me.old.x = 0 end\n"
    "end\n"
    "function imp.on_touch(me, other, state) state.last = other end\n"
    "local g = { scene = 'start', kinds = { imp = imp } }\n"
    "function g.new_state() return { n = 0, list = { 1, 2.5 }, name = 'Tom' } end\n"
    "function g.on_tick(state, input)\n"
    "  if input.pressed then qge.load_scene('given') end\n"
    "  if state.last and not state.last.gone then state.last:play('hit', { loop = false }) state.last = nil end\n"
    "  for _, t in ipairs(qge.things()) do local a = t.x + t.radius + t.sx t.turn = t.turn + 1 end\n"
    "end\n"
    "return g\n";
static const char START[] = "qge scene 2\n[thing]\nkind = imp\nat = 1 -2 0\nhp = 5\nangry = yes\n[thing]\nkind = imp\nname = Zoe\nword = hello\n"
                            "[thing]\nat = 4 0 0\nshape = box\nsize = 1 8 1\nsolid = yes\nfixed = yes\n";

static void expect(bool ok, const char *what) {
    if (ok) return;
    plat_log(what);
    __builtin_trap();
}

// The same bytes but for two things that belong to the version and not to the game. The script says the names of the fields beside the state: after
// loading those are the ones of this version. And what a thing has that nobody gave it came from its kind, so it is what the kind of today says
// (kind_of_today). That a room by itself saves back to the same bytes is the work of world_fuzz.
static size_t aside_end(const uint8_t *save, size_t len, size_t *world, size_t *begin) {
    uint32_t head[4], bytes = 0;
    memcpy(head, save, sizeof head);
    *world = sizeof head + head[1];
    *begin = *world + head[2] + sizeof(uint64_t);
    if (*begin + 5 > len || save[*begin] != 'F') return *begin;
    memcpy(&bytes, save + *begin + 1, sizeof bytes);
    return *begin + 9 + bytes;
}
static bool same_save(const uint8_t *a, const uint8_t *b, size_t len) {
    size_t world[2], from[2];
    const size_t end = aside_end(a, len, &world[0], &from[0]), other = aside_end(b, len, &world[1], &from[1]), random = from[0] - sizeof(uint64_t);
    return world[0] == world[1] && from[0] == from[1] && end == other && end <= len && memcmp(a, b, world[0]) == 0 &&
           memcmp(a + random, b + random, sizeof(uint64_t)) == 0 && memcmp(a + end, b + end, len - end) == 0;
}

// What is read is sorted, written so that it reads back the same, and always fits.
static void read_clips(const char *text, size_t bytes) {
    static ClipTable first, second;
    static char out[CLIPS_BYTES], out2[CLIPS_BYTES];
    first.count = second.count = 0;
    clips_read(&first, text, bytes);
    for (uint32_t i = 0; i < first.count; i++) {
        const ClipLength *c = &first.list[i];
        expect(c->seconds > 0 && c->seconds <= 3600 && clips_find(&first, c->model, c->clip) == c->seconds, "every length can be found");
    }
    const size_t written = clips_write(&first, out, sizeof out);
    clips_read(&second, out, written);
    expect(written > 0 && second.count == first.count && clips_write(&second, out2, sizeof out2) == written && memcmp(out, out2, written) == 0, "clips.txt reads back the same");
}

int LLVMFuzzerTestOneInput(const uint8_t *data, size_t size) {
    static Session *s;
    static uint8_t start[SESSION_SAVE_BYTES], again[SESSION_SAVE_BYTES];
    static size_t start_bytes;
    static SimRules rules;
    if (!s) {
        static _Alignas(64) uint8_t memory[64 * 1024 * 1024];
        expect(session_bytes() <= sizeof memory, "a session fits");
        s = session_create(memory, session_bytes(), 1, NULL);
        const ScriptFile file = {"main.lua", GAME, sizeof GAME - 1};
        expect(s && session_set_scene(s, "start", START, sizeof START - 1) && session_load_scripts(s, &file, 1) && session_start(s, 1), "the game starts");
        rules = session_rules(s);
        for (uint32_t i = 0; i < 5; i++) expect(rules.step(s, &(InputFrame){.tick = i}), "the game runs");
        start_bytes = rules.save(s, start, sizeof start);
        expect(start_bytes > 0, "the game can be saved");
    }
    if (size == 0) return 0;
    if (data[0] == 'c') {
        read_clips((const char *)data + 1, size - 1);
        session_set_clips(s, (const char *)data + 1, size - 1);
        return 0;
    }
    expect(rules.load(s, start, start_bytes), "back to the start");
    InputFrame in = {.tick = 5};
    if (data[0] & 1) {
        if (size - 1 > SESSION_SCENE_BYTES / 2) return 0;
        expect(session_set_scene(s, "given", (const char *)data + 1, size - 1), "there is room for the scene");
        in.buttons = BUTTON_LEFT;
    } else {
        static uint8_t bad[SESSION_SAVE_BYTES], third[SESSION_SAVE_BYTES];
        const uint8_t *file = data + 1;
        size_t bytes = size - 1;
        SaveInfo info;
        if (data[0] == 'd' || data[0] == 'D') {
            memcpy(bad, start, start_bytes);
            for (; bytes >= 4; bytes -= 4, file += 4) bad[(file[0] | (size_t)file[1] << 8 | (size_t)file[2] << 16) % start_bytes] = file[3];
            file = bad, bytes = start_bytes;
            if (data[0] == 'd') session_save_seal(bad, bytes);
        }
        const uint64_t before = sim_hash(&rules);
        const bool known = session_save_info(file, bytes, &info);
        if (!rules.load(s, file, bytes)) {
            expect(sim_hash(&rules) == before, "a refused save changes nothing");
            return 0;
        }
        expect(known, "what loads can be shown in a list");
        const size_t now = rules.save(s, again, sizeof again);
        const uint64_t hash = sim_hash(&rules);
        expect(now > 0, "a save that loads can be saved");
        if (now == bytes && !session_load_note(s)[0]) expect(same_save(again, file, bytes), "as the same bytes");
        expect(rules.load(s, again, now) && !session_load_note(s)[0] && sim_hash(&rules) == hash && rules.save(s, third, sizeof third) == now && memcmp(again, third, now) == 0, "one of today is saved as the same bytes");
    }
    for (int i = 0; i < 3; i++, in = (InputFrame){.tick = 6}) {
        const uint64_t before = sim_hash(&rules);
        if (rules.step(s, &in)) continue;
        expect(session_error(s)[0] != 0 && sim_hash(&rules) == before, "a failure has a message and is undone");
        const ScriptFile file = {"main.lua", GAME, sizeof GAME - 1};
        expect(session_load_scripts(s, &file, 1), "it goes on after a reload");
        break;
    }
    return 0;
}
