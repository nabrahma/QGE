# 005: The world in Lua and on the screen

**Owner:** engine-programmer. **Modules:** M18 `script` and `session`, `api/qge.lua`, `src/desk`. **State:** being built since 2026-12-23. **Needs:** 002, 003, 004 merged. (Order 006 is part of this one.)

## Goal
Somebody writes a scene file with a floor, walls, a hero and three imps, and forty lines of Lua. `qge run` shows the room in light and shadow; the hero walks, dashes and hits, the imps come around the walls, and F5, F9, live reload, replays and the editor's timeline work exactly as they do for the desk.

## In

**Kinds.** `game.kinds = { player = require "player", imp = require "imp" }`, and `game.scene = "arena"` for the first room. A kind is a table: properties of the thing table (defaults for every thing of this kind), and the functions it wants: `on_spawn(me, state)`, `on_tick(me, state, input)`, `on_touch(me, other, state)`, `on_leave(me, other, state)`, `on_remove(me, state)`. A game without kinds and scene behaves as in v0.1, byte for byte: the desk game's replays and hashes do not change.

**`me`.** One value per thing, the same one every time within a call. Reading and writing any name works alike: a property of the table goes to the world, everything else is an own field, saved with the game. `me.x`, `me.y`, `me.z` for the three numbers of `at`; `velocity`, `scale` and `size` as `me.vx me.vy me.vz`, `me.sx me.sy me.sz`, `me.width me.height me.depth`. A property that does not exist but is close to one is an error with the right name (`me.raduis`: did you mean `radius`?). A thing that is gone: `me.gone` is true, everything else is an error that says so. Things may be kept in `state` and in own fields; saved as their id, and `nil` after loading when they are gone.

**Methods of a thing.** `me:move(dx, dz)` slides along walls, returns true if nothing was in the way · `me:way_to(other)` returns dx, dz, distance, or nothing · `me:look_at(other | x, z)` · `me:distance(other | x, z)` · `me:sees(other)` · `me:play(clip, options)` · `me:clip_done()` · `me:remove()` · `me:hang_on(other, joint)`.

**New functions of `qge`.** `spawn(kind, x, z, fields)` · `load_scene(name)` at the end of the tick · `things(kind)` a list by id · `nearest(kind, me | x, z, within)` · `hit(me, options)`: circle or arc, distance, width, kind, team; returns a list · `ray(x, z, to_x, to_z, options)` · `find(name)` · `room()` the settings of the scene, read and written like a thing · `follow(thing)`, `shake(metres, ticks)`, `freeze(ticks)`, `flash(color, ticks)` · `sparks(options)`: a burst for the picture only, never part of the state · `sin, cos, turn_to, sqrt` exact ones from `base`, in degrees · `direction(turn)`.

**Fractions in the state.** PRD R10 allows them now: `state` and own fields take any number that is finite. Endless and not-a-number are errors with the field's path. The test that refuses fractions changes on purpose; say so.

**Input.** `input.x, y, pressed` stay. New: `input.move_x, move_z` (one long at most, from WASD, arrows or the left stick), `input.aim_x, aim_z` (the point on the ground under the cursor, or in the direction of the right stick), `input:down(name)`, `input:pressed(name)`, `input:released(name)` for `attack, special, dash, use, first, second, menu`, with keyboard, mouse and gamepad behind them. `InputFrame` keeps its 16 bytes: `keys` has room for them, and `text`, which nothing uses, becomes the two sticks. A press during a freeze or between two ticks is never lost.

**Session.** The world joins desk and script: stepped, undone after an error, saved, loaded, hashed. Order of a tick: input, stamps, slides, `on_tick` of the game, then world_begin, kinds by rising id, world_tick, touches. Things added in a tick get their first `on_tick` in the next one. Eight hash sections are all taken: join two that belong together and say which.

**Scripts change while running:** kinds are given to all things again; own fields stay.

**The picture.** `src/desk/view.c` stays for the desk. A new file turns the world into a `List3D`: models, sprites, sheets, clips with blending, joints, lamps (the 32 that matter most), shadows, flash, sparks with a fixed seed, camera with shake, the scene's look. The world is drawn into a texture at the window's size or less, the desk over it only when it holds a paper or the game has no scene, `on_draw` on top. Assets of the project come from `<project>/.qge/cooked` (order 004) by the names in the files; what is missing is drawn as a bright box with its name once in the log, never an error. New and changed assets appear while running.

**Contract.** Everything new stands in `api/qge.lua` with types and one sentence each; the properties of things and rooms are written into it by a small script from the two tables, and a test says when it is out of date.

## Out
The Scene screen, the editor (it gets all this through `Session`), the sample games, commands for agents.

## Gate
- `./check fast` and `rules`; every new function with a test, also for wrong arguments. The hidden-state test and G5 (`./check script`) with a room.
- A room of 200 imps and a hero played by a robot for ten minutes: replay equal, also in another process, also after saving and loading at random ticks, also with a script reload in the middle.
- The desk game's 30 minutes give the same hashes as before this order.
- p99 of the simulation of that room under 4 ms on this PC; say what Lua costs per thing.
- Pictures of the room, day and night, looked at. The real window once, with a gamepad if there is one.
- `docs/modules/script.md` and `session.md`: what to know in one page each.

## Traps
- `me` must not make garbage for every access: 200 things, 10 accesses each, 60 times a second. One value per thing, kept while the thing lives.
- The heap limit for rules is 16 MB including everything Lua holds; say what 1,024 things with ten own fields take, and raise it if it is tight.
- `pairs` over a thing gives own fields in sorted order.
- An error in one kind undoes the whole tick, world included.
- During `on_draw` nothing may change; `me` is then read-only.
- `clip_length` has to come from the model and may not make the simulation depend on whether assets are there: put the lengths next to the cooked model in a text file that is part of the project, or say how else.

---

## Report
