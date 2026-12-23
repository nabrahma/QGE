# 003: The world

**Owner:** engine-programmer. **Module:** M17 `world`. **State:** building. **Needs:** nothing.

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
