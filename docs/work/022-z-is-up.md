# 022: Z is up

**Owner:** the main session. **State:** done on 2026-12-30. **Needs:** 021.

## Goal
"make it up z not y, it is a universal thing, do it" (the director). In Blender one lifts a thing with G, Z. In QGE it was G, Y, and every scene file, script and command said it that way. Now z is up everywhere that a person or an agent reads or writes a place.

## What it means

| | Before | Now |
|---|---|---|
| x | right | right |
| y | up | away from the camera |
| z | towards the camera | up |
| Sizes and scales | width, height, depth | width, depth, height |
| A turn | 0 towards the camera, 90 right, 180 away | the same |
| Seen from the side | x right, y up, z depth towards the camera | x right, z up, y depth away from the camera |
| `move 0 1`, `input.move_y` | towards the camera (`move_z`) | away from the camera; in a side room `move_z`, up |
| First line of a scene | `qge scene 1` | `qge scene 2` |

An old place `1 2 3` is `1 -3 2` now, an old size `1 2 3` is `1 3 2`.

**Not changed:** the desk and everything on the screen (y goes down there, as on paper), `input:steer()`, saved games, models and pictures.

## How
The structs of `src/world`, the renderer, the shaders and the importer keep y up, as glTF and graphics cards have it: then nothing is computed in another order, and every game plays bit for bit as before. The numbers change where they are said: the property table (`PROP_WAY`, `PROP_SIZES`), the second number in the functions of Lua, the editor's axes, `qge state`, `.play` files and bots. Decision 44.

A scene of version 1 is refused with a sentence, and not turned silently: whoever wrote a room must know that its numbers mean something else.

## Gate
Every test, every check of `ready`, and: each game, template and test of theirs is recorded with the program and the files from before, and with those of now. The pictures must be the same.

## Report (2026-12-30)
**Contracts changed, because this order asks for it:** `kit/api/qge.lua`: every place, way and size has z upwards now. `input.move_z` is `input.move_y` in a room seen from above and stays `move_z` in one seen from the side. The functions with two numbers (`qge.spawn`, `ray`, `turn_to`, `me:move` and others) take x and y, and in a room seen from the side x and z, as `qge.land` and `qge.set_land` always do. `world.h`: `world_value()` is new, it makes the value of a property from numbers of the World, and `Prop` has `from`.

**How it is built:** a property knows whether its three numbers are a way (`PROP_WAY`: x, -z, y) or sizes (`PROP_SIZES`: width, depth, height). `prop_load` and `prop_store` turn them, and scenes, the inspector, `qge state` and Lua all go through these two. The editor computes with the numbers of the World and only names, colours, orders and signs of its axes differ.

**Scenes, scripts and texts of this repository** are converted: Ember Hall, Tallow, the templates, the parts, the projects of the tests. `samples/switchboard` has no room and is untouched.

**Old saves are read.** Of the room only `camera_low` and `camera_high` had to change ends, for the near end was the high one. What a script keeps in `state` or in fields of its own is the business of the game. Tallow and Ember Hall are `version = 2` now, and `on_load` gives those places their new names. Tried with 202 saves that the old program made in the middle of both games: all load, and 300 ticks later every thing stands exactly where it stands in the old version. Without `on_load` 17 of the 102 of Tallow stopped with a mistake.

**Tests that were rewritten:** those that type an axis, write a scene or a script, or compare printed places. As many checks as before. New: `world_save_from_when_y_was_up`; G, Z, 1 lifts; a scene of version 1 is refused with a sentence.

**Found on the way, and repaired**
- A thing that was turned by less than 0.26 degrees counted as not turned while it was leaned over, and was up to a quarter of a degree wrong afterwards.
- The square handle in a room seen from the side had the colour of the wrong axis.
- R and S on a thing far outside of the picture drew the dots from there to the mouse in full, up to millions. For those frames the rest of the window had no room in the list. Found by 10,000 rounds of random input; now only the part that can be seen is drawn (`scene_turns_and_scales_by_keys`).
- `scene_copies_all_or_nothing` and `scene_pastes_all_or_nothing` worked in the same folder and failed when both ran at the same moment. Each has its own now, and no other two share one.

**The review** (fresh eyes, 60 lines) found no wrong sign. It found: old saves of Tallow, see above; a call in the guide of the room template with the old names; the editor's benchmark, which built another room than before; the help on `aim`, which said nothing of side rooms. All repaired.

**Looked at:** pictures 40 to 4t of `build/editor_shots`: from above, from the front, a side room, a move along an axis, sizes, the page of keys. The axes in the corner stand as in Blender.

**Not tried:** a hand with a real mouse and keyboard.

**Gate, on Windows:** every row is `./check.cmd <name>`.

| Check | Exit | Last line |
|---|---|---|
| `fast` | 0 | PASS in 19.9 s, 729 tests, with something to compile. With nothing to compile it is still over its limit of 10 s (question to the director) |
| `_sanitizers` | 0 | PASS in 70.4 s, 729 tests |
| `_gcc`, `_fuzz` | 0 | PASS in 105.9 s, PASS in 121.9 s |
| `rules`, `agent`, `slice` | 0 | PASS |
| `cook`, `cook_twice`, `text`, `script`, `portable`, `export` | 0 | PASS |
| `_images` | 1 | `draw3d_gpu_leaves_out_only_what_nobody_sees`: 1 byte differs, as before this order (question to the director). The other 54 pass, each run by itself |

**Before and after:** 44 recordings of all games, templates and their tests, and 24 fights of Ember Hall with other rooms and boons: every picture and every result the same. 202 old saves: every thing in the same place after 300 ticks.

Longer runs of random input, with other seeds: 10,000 rounds in each of the two rooms, 8,000 on a paper, 10,000 on the whole editor.
