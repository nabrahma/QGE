# 005: The world in Lua and on the screen

**Owner:** engine-programmer. **Modules:** M18 `script` and `session`, `api/qge.lua`, `src/desk`. **State:** built 2026-12-24, merged, [reviewed](005-review.md), being repaired. **Needs:** 002, 003, 004 merged. (Order 006 is part of this one.)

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

### What there is

| Step | Commit | What |
|---|---|---|
| Lua and the session | 0b0099b | kinds, `me` and its methods, the functions of `qge`, fractions, errors with the right name; the world stepped, undone, saved, loaded, hashed; live reload |
| Input | 6c6d422 | seven actions, a way to go, a point to aim at, from mouse, keys and up to four gamepads |
| Long runs | 42ae988 | the robot, the bench, gamepads looked for after the first picture |
| Glow | 455f42c | `glow` in `Model3D` and `Sprite3D` (agreed on the way) |
| The picture | 5a16442 | `room_picture`, `room_camera`, `room_art_...`, `session_draw_room`, clips.txt |

One page each: `../modules/script.md`, `../modules/session.md`.

### Decisions

- **Clip lengths** stand in `<project>/clips.txt`, sorted by model and clip. `qge run` writes it when a model says something else, through a temporary file, and takes no line away. `qge replay` and `qge run --ticks` only read it. An unknown clip lasts half a second.
- **Three checks that refused fractions** ask for `0/0` and `1/0` now, as this order says: two in `script_test.c`, one in `session_test.c`.
- `world_begin` comes before `on_tick` of main.lua, so that a thing which is moved there glides and touches like any other.
- A game with a room may leave out `docs`, `new_state` and the callbacks. A desk game gets the same `input` table as before.
- Saves: `QGS1` for the desk as before, `QGS2` with a room. The actions that wait for the kinds are part of the save and of the hash section "script state". That way eight sections are enough and none had to be joined.
- Space is the lens on a desk and the dash in a room. All gamepads together are one player. A release is told one tick late, as before.
- `me.turn` beyond 360 degrees is folded when it is written.
- The picture: fog and background are one colour. `sun_shadow` below 1 moves sunlight into sky and ground. `bloom` of the scene is divided by 3, because draw3d wants the part of the picture that is glow. Clips stand in whole ticks. A figure (rim light, soft spot under it) is what is not fixed and has a kind or a clip. A cooked model goes before a built-in shape of the same name.
- `room_picture` takes the camera as an argument, for sprites turn towards it and lamps are chosen by it.
- draw3d is opened only for a game with a room.
- The guides in `templates/` said "only whole numbers in `state`". That was no longer true and is corrected there, next to the line about clips.txt.

### Gate

On Windows, on this PC. "Again at the end" is after 5a16442.

| Command | Exit code | Last lines |
|---|---|---|
| `./check.cmd fast` | **1** | `330 tests passed`; `FAIL: took 12.7 s with nothing to compile, the limit is 10 s`. When something was compiled, and the limit does not count: 0, `PASS in 13.7 s` |
| `./check.cmd _gcc` | 0 | `check _gcc: PASS in 40.5 s` |
| `./check.cmd _fuzz` | 0 | `desk_session_fuzz clean: 15922 inputs, 6963 branches`, `PASS in 49.8 s` |
| `./check.cmd rules` | 0 | `PASS in 0.3 s` |
| `./check.cmd script` | 0 | `PASS in 82.9 s`; from saving a file to its first tick 86 ms on average, 151 ms at worst (just before 5a16442) |
| `engine_tests --filter=session_room_interrupted --room_ticks=36000` | 0 | 36,000 ticks, 1,702 saves, 873 reloads, 218 things at most, digest a1ba18f185a279c3; again at the end |
| `engine_tests --filter=session_room_replays --room_ticks=36000 --write=1`, then `qge replay tests/room build/room.replay` | 0, 0 | digest 00fc6f607511b082, `the replay gives the same game`; again at the end |
| `engine_tests --filter=script_hidden_state_in_a_room --script_full=1` | 0 | 20,000 ticks; the planted counter is found at tick 104; again at the end |
| `engine_tests --filter=desk_session_recording --ticks=108000` | 0 | digest 1410c5db0a28f267, the same as before this order; again at the end |

**`fast` is not green at the end.** No test fails, it is the time limit when there is nothing to compile: 13.9 to 17.4 s on battery in the "Silent" power plan, 12.7 s on mains in the "Performance" plan. So it is not the battery. The 36 tests of this order take 22.6 of the 116 seconds that all 330 tests take together, over twelve processes; without them it would still be close to the limit. Neither the tests nor the limit were changed. A proposal: `fast` plays the rooms for fewer ticks, and `slice` for the full length. That is for the technical director to decide.

`script` failed once, in its limit of 250 ms (1,001 ms at worst), while tests of another worktree used twelve processes. Alone it passed.

**Faults planted, and found by a test:** a waiting press overwritten, actions not loaded from a save, `again` and `let_go` of the input queue, a counter in a file-level local, blending the wrong way round, lamps that go out at once, a camera that forgets the shape of the window, clips.txt read only half, sparks of an undone tick, a cooked model that is not found.

**Looked at:** `tests/room` by day and by night, and a game with figures that `tests/room_test.c` writes to `build/room_test/game`: walking and striking with a sword in the hand, sprites, one lying sheet, white flash, sparks, spheres with `glow` 1 to 4 next to their lamps with bloom, at 1280 x 720 and 4K. The glow gets whiter with its strength and its halo is faint at the usual bloom. The pictures of the desk game are the same bytes as before (four compared). The real window: the game with figures by day and by night at 1600 x 900.

### Numbers

- The simulation with 167 things on average: median 0.56 ms, **p99 1.48 ms**, longest 9.0 ms; each tick at its quickest of three runs: p99 0.93 ms, longest 1.61 ms. The limit is 4 ms. Measured at 42ae988, not again since.
- Lua per thing and tick: 0.33 us without `on_tick`, 0.04 us more for an empty one. Reading `me.x` 0.17 us, writing 0.28 us, an own field 0.18 and 0.46 us, `me:move` 1.1 us, `qge.nearest` among 1,000 things 3 to 11 us.
- 1,024 things with ten own fields: 2.4 MB of 17.0 MB, 218 KB in the save. The limit did not have to be raised.
- `room_picture` with 200 figures that blend two clips and hold a sword: 0.82 ms.
- Memory of the program: 569 MB with a room, 324 MB for the desk game.

### Not tested

- A real gamepad: none was there. The tests use SDL's virtual one.
- Linux: `./check full` passed on GitHub with the input step in it, not yet with the long runs and the picture.
- Models that a person made and `qge cook` cooked, together with a game. The tests make blobs in code, in the same format.
- The room in a window that is dragged larger, and on a screen of 4K. A model that changes while the real window is open: only with the pretended GPU.
- Frame times with a room in the real window, and the Steam Deck.

### What the next orders should know

- **007, Scene screen:** `room_picture(list, world, 1, art, &camera)` and `room_camera` for the scene's own view. Play needs `session_set_scene` for every scene, `SESSION_SAVE_BYTES`, the sticks in its input, `session_set_clips`, and writes clips.txt with `room_art_clips`. The help has no group for `input:` yet.
- **009, commands:** `src/agent/input.c` does not know the new keys and sticks.
- **010, 011:** the last two digits of `fog` ("how thick it can get") do nothing yet, draw3d has no such number. Sounds of the project are not loaded. Images are always smooth, `IMAGE_NEAREST` cannot be asked for. There is no function from a place in the room to the screen, which a bar over somebody's head would need.
- **tools:** `slice` could play and replay the room, and draw it with `shots tests/room <folder>`. `cook` could write clips.txt.
- The window is black for about 2.5 s at the start on this PC, with the desk game too.
