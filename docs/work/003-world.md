# 003: The world

**Owner:** engine-programmer. **Module:** M17 `world`. **State:** in review. **Needs:** nothing.

## Goal
The rules of a room in memory: things with properties, files that hold them, walking, bumping, hitting, finding the way. Exact to the last bit, so that a fight can be replayed and time can go back.

## In
- `src/world/world.h`: `Thing`, `World`, at most 1,024 things, ids that rise and are never used twice. The whole world is one block without pointers: copying it is an undo.
- One table of properties: name, kind (number, three numbers, whole number, yes or no, text, colour, choice, asset), place in the struct, default, limits, step, group, and one sentence of help. Functions to read and write a property by name. Later the scene file, the inspector, Lua and the help all use this table and nothing else, so it must be complete: name, kind, position, turn, scale, hidden; model, sprite with sheet and frame, tint; animation clip, time, speed, loop; shape (none, circle, box), size, solid, sensor, fixed; lamp with range and colour; parent. Settings of the scene (sun, sky, fog, camera, exposure) are a second table of the same kind.
- Scene files as in PRD section 13. `text_line`, `text_number` and `text_put_number` in `base.h` are made for it. Reading reports the line of a mistake. Writing gives only what differs from the default, in the order of the table. Reading and writing again changes nothing. Unknown properties are kept and written back, so that an older QGE does not destroy a newer file.
- One tick: velocities, movement with sliding, solid things push each other apart, sensors, a sorted list of who began and stopped touching whom, animation clocks.
- Questions: things of a kind, the nearest, circle, arc (a sword), ray, line of sight.
- The way to a target: one field of distances per target on a grid of half a metre, up to 8 targets, made again when walls change, a few cells per tick if it is expensive.
- Camera state: target, follow with a soft start, shake that dies out, frozen ticks (hit stop) and flash as numbers that drawing reads.
- Save, load with every number checked, hash by sections, for `SimRules`.

## Out
Drawing, Lua, the editor, sound, gravity and jumping, slopes, rigid bodies.

## Gate
- `./check fast`: movement against a slow reference with small steps, every query against a loop over everything, 100,000 ticks of a brawl of 200 with the same digest in every build (`test_digest`; `./check full` compares four builds in CI), save and load at any tick continue equally.
- `world_fuzz.c` for scene files and saved worlds; damaged input is refused with a line number and changes nothing.
- 200 enemies with a way to one target: under 1 ms per tick at p99 on this PC, in `world_bench.c`.
- A list in the report of what the script host and the Scene screen need to know.

## Traps
- PRD R10: only `+ - * /`, `sqrtf`, and the functions of `base.h`. An exact arctangent is missing there; add it with a test over many inputs.
- Order: always by rising id. Never by address, never by hash table.
- A thing that is removed while others touch it, a thing inside a wall, two things at the same place, a zero-size box, a parent that is gone, a circle of parents.
- Things faster than their own size per tick must not pass through walls.

---

## Report

Built as ordered: `src/world`, an exact arctangent in `base`, tests, bench, fuzzer. The module page is `../modules/world.md`; the header explains every call.

### Gate

| What | Command | Result |
|---|---|---|
| Tests, lint | `.\check.cmd fast` | exit 0, `build: 200 tests passed`, `check fast: PASS in 5.8 s` |
| Digests | clang at `-O0`, `-O2` and `-O3 -mavx2 -mfma`, the clang part of `./check full` | 33 of 33 equal. Eight rooms of 12,500 ticks in every run, and one room for 100,000 ticks without a break |
| Sanitizers | `.\check.cmd _sanitizers` | exit 0, `check _sanitizers: PASS in 47.7 s` |
| Fuzzing | `world_fuzz` with both sanitizers, on Windows | over 4 minutes, nothing found |
| Speed | `engine_bench --filter=world_` | 200 enemies who all think and press in every tick, 31 walls, the whole step: median 0.24 ms, **p99 0.37 ms** (raw 0.38 to 0.46). Limit 1 ms |
| Planted faults | 18, one at a time | 17 noticed. The one left skips a check that only matters in a knot of overlapping walls |

Movement is at most 11 mm from a reference that walks in half millimetres, over 1,588 ways with 484 walls met. In 3 of them, head on against a corner, a hair decides, and the reference is as far from itself.

Other numbers, 935 things: copying the world 0.02 ms, saving 0.26, loading 0.31, hashing 0.28, 200 circles 0.23, reading the scene 1.2, writing it 2.9. A save has 58 KB. `World` has 0.87 MB, `WorldWork` 5.9 MB; best is one for each world that runs. In 4,096 square metres with 305 walls and a new field in every tick: median 0.6 ms, p99 1.4 ms.

The first step in a room takes about 3.5 ms, because nothing is remembered yet.

### Decisions, and where they differ from the order

1. **Scene files hold what was given, not what differs from the default.** An imp's kind says `radius = 0.4`; if the scene says 0.5, which is the default, leaving it out would lose it. `world_set` marks as given, `world_set_from_kind` does not and never overwrites, `world_reset` takes the mark away.
2. **Eight goals are eight of target, size and flying**, not eight targets. A big and a small enemy need different doors.
3. **Goals take turns instead of a few cells per tick.** Each remembered goal may move on in its own tick of eight, so there is one new field per tick. It is part of the save. Whoever sees the target does not notice; around a corner the crowd follows where it was up to 0.13 s ago.
4. **Cells know 25 standing points.** With open and closed cells alone, walkers went through walls thinner than half a metre and stuck in doors beside the grid. A test with mazes showed it.
5. **Remarks and sections of a newer QGE survive** in scene files. PRD R15 asks for it, and agents write remarks.
6. **Things removed take their children with them.** A thing with a parent goes where the parent goes and is not pushed.
7. In the table beyond the order: `low`, `flies`, `ghost` (pits and dashes), `team`, `weight`, `velocity`, `drag`, `bounce`, `flash`, `glow`, `shadow`, `directions`, `clip_blend`, `clip_length`, `joint`, more of the lamp. 52 properties, 25 for the room. Left out on purpose: health and other rules (own fields), particles, sound.

### What the script host needs to know (005)

- The step is at the top of `world.h`. Give things added during `on_tick` their first tick in the next step: remember `next_id` before the loop.
- Look up property numbers once with `prop_find`. `at`, `scale` and the like have three numbers, so `me.x` and `me.z` need a name of their own in Lua.
- A new thing: `world_add`, `world_set` for what `spawn` was given, then `world_set_from_kind` for the kind's table. After a script changed, `world_set_from_kind` again for every thing.
- Own fields start from `world_own`: texts like `30`. Turning them into numbers is the host's work. Lua's values themselves live in the script state, by id.
- `why` is ready for a script error. Refusals change nothing.
- `Touch.a` or `b` may be gone when a touch ends. `(nx, nz)` points from b to a, so turn it around for b.
- While frozen no script runs. Keep the player's presses, or a dash during a hit stop is lost.
- `clip_length` must come from the script or the host: the world does not know models. With it, `me.clip_time >= me.clip_length` means that an attack is over.
- Hash sections: the desk has 4, the script 2 and the world 2. That is all of the eight that `sim` allows.

### What the Scene screen needs to know (007)

- Draw with `world_place(w, i, 1)`. Without ticks, nothing moves by itself.
- The inspector is a loop over `THING_TABLE` by `group`: `kind`, `low`, `high`, `step`, `from` (a list of names to offer) and `help` are there. Thing 0 is the room. `world_given` tells what to print bold, `world_reset` is the small arrow back.
- Undo: keep copies of `World`, or the text of `scene_write`. After undoing everything the file is the first one, byte for byte, if QGE wrote it. A file written by hand gets the order of the table at the first save.
- Hanging a thing on a parent keeps its numbers, so it jumps. Work out the new `at` from both places if it should stay.
- There is no function to copy a thing: loop over the given properties and `world_own`.
- The kind's defaults are not in the scene. To show an imp with its model, call `world_set_from_kind` with the script's table.

### What the picture needs to know (006)

- `world_place` and `world_view` with `alpha`, `thing_frame` for the picture of a sheet, `clip_was`, `clip_was_time`, `clip_left / clip_blend` for the mix of two clips, `flash` while `flash_ticks > 0`. A clip whose `clip_length` is 0 counts on; the picture repeats it.
- A child with a `joint` is placed by the parent's pose. Its body on the ground does not follow the joint.

### Not tested

gcc and Linux: `./check full` in CI must confirm the digests, then W02 can pass. The fuzzer in CI. Real models, Lua and drawing on top. Rooms wider than 128 m around the middle have no ways behind walls.

### After the review

All six points of `003-review.md` are repaired; what was done about each stands there. The whole gate ran again: `check fast: PASS in 6.4 s` with 215 tests, 33 digests equal in the three clang builds, one room of 100,000 ticks too, sanitizers clean, 90 s of fuzzing clean, and the brawl of 12,500 ticks in two rooms goes on alike with nothing remembered.

What it costs, old and new side by side on a busy machine, nine rooms each: median 0.427 to 0.429 ms, p99 0.69 to 0.71 ms. The limit is 1 ms.
