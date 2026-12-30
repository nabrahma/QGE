# world

One room full of things: what they are, where they are, how they move, touch and find their way, and the files that hold them. Contract: `src/world/world.h`. Order and numbers: `../work/003-world.md`.

## The idea

- **One struct, one table.** `Thing` holds everything a thing can be. `THING_TABLE` in `props.c` names, limits and explains every property, `SCENE_TABLE` does the same for the room. Scene files, saves, hashes, the inspector, Lua and the help go through the tables. A new property is one line in the struct and one in the table; saving and files need nothing. `given` has 64 bits and 60 are used: after four more properties it needs a second number.
- **A save outlives its version** (`save.c`). It names the properties of then, with kind, bytes and usual value, and reading goes by name: what this version does not know is passed over, what the file does not know has its usual value, and so has what changed its kind. Usual values are those of then, so a saved room stays as it was when a default becomes another. Every part (things, figures, scene, camera, land, ways, pairs, own fields) has a version and a length. Whoever changes the bytes of a part gives it another version in `PART`; a file with another version there loses that part, and one that is needed makes the room unreadable: then `session.c` enters it anew. New kinds of properties go at the end of `PropKind`, its numbers are in the files. Limits may get wider, never narrower, for a value that is not allowed any more makes the room unreadable. The names take 2 KB. Version 3, with a mark in place of the names, is read as long as the tables are those of 2026-12-27.
- **The hash is not the file.** `world_sections` hashes the same bytes as ever, in the order of our tables. Nothing of the head reaches it.
- **Two ways to say a place** (decision 44). Whoever makes a game has z upwards, as in Blender: x right, y away from the camera, z up. The structs have y upwards and z towards the camera, as glTF, the shaders and every formula in here. So `at = 1 2 3` in a file is `at[] = {1, 3, -2}`. Only `prop_store` and `prop_load` change one into the other, by `Prop.from`: `PROP_WAY` for a place or a way, `PROP_SIZES` for three sizes, which have no sign. A `PropValue` always has the numbers of the file; `world_value` makes one from ours. Turns are the same in both. A scene file says `qge scene 2`; one of version 1 is refused with a sentence, for its numbers would silently mean something else.
- **One block.** `World` has no pointers. `*copy = *world` is a complete undo and takes 0.02 ms.
- **`WorldWork` is only memory.** Fields and lists that save time. Nothing in it changes a result; a fresh one gives the same bits.
- **Read freely, change through functions.** `bodies`, `walls` and `walls_hash` are made from the things. The functions keep them right; writing into `things` does not.

## Files

| File | Holds |
|---|---|
| `props.c` | the two tables, reading, writing and checking one value |
| `world.c` | things, parents, own fields, camera, what drawing asks |
| `shape.c` | gap and sweep for one shape: a box with round corners, circles among them |
| `move.c` | a tick: walking, sliding, pushing, touches, clocks |
| `land.c`, `side.c` | the cells of a side room; a step in it |
| `ask.c` | nearest, circle, arc, ray, sight |
| `way.c` | the way around walls |
| `scene.c`, `save.c` | scene files; saves and hashes |
| `scene_change.c` | a changed room back into the text that somebody wrote by hand: only the lines it is about |
| `brawl.h` | a small game in C for the tests, the bench and the fuzzer. A good example of how to use the header |

## Rules worth knowing

- **What is only remembered may save work, but never change a result.** `WorldWork`, `clear_of`, `walls_hash` and the bodies are remembered; a save holds none of them. Anything new of this kind has to pass `world_forgets`: `WorldWork.forget` drops all of it in every tick, and 1,000 random rooms and the brawl must go on alike, and also when they are saved and loaded after every tick. `clear_of` once decided what happened, and loaded games went on differently.
- **Order.** By rising id, everywhere. While a game runs ids are never used twice, and a save remembers that. A scene file only knows the highest id in it, so the id of a deleted last thing is given again: nothing can still point to it.
- **Given.** A property is written to the scene file when somebody *gave* it, in the file or with `world_set`. What a kind fills in with `world_set_from_kind` is not given and not written. So `radius = 0.5` on one imp stays, although 0.5 is the default, because its kind may say 0.4.
- **Walls** are things that are solid and rooted (fixed, or hanging on something fixed). Everything solid that is not fixed slides along walls, exactly, and is pushed apart from the others, softly: at most 10 cm per tick.
- **Fast things** are swept. A solid one stops at a wall however thin. A sensor notices whom it flew past.
- **Fixed things move first** in a tick, everybody else after them. A solid one takes along whoever is in its way, however fast it is: swept as the wall sees it, then walked in the room. Who has no room between two walls is let through by the moving one, never by the still one.
- **Touches come in the order they happened**, `when` from 0 to 1 within the tick. Skip those whose thing is gone, and an arrow never hurts anybody behind the wall that stopped it. `when` looks at the straight way since the step began.
- **A jump is not a way.** `at` set further than a metre, or another `parent`: the whole family stands still, and touches nobody in between.
- **Two solid things touch** at 1 cm and let go at 2 cm, so touches do not flicker.
- **`low`** walls stop feet but not sight and shots. **`flies`** passes over them. **`ghost`** passes through everything but walls. A dash sets both.
- **Ways.** One field of distances per goal on half-metre cells. Each cell knows 25 points where one can stand; cells are linked where these points meet, so no thin wall is missed. A goal is remembered in the world, and moves on to its target's new cell in its own tick of eight: one new field per tick at most. Whoever sees the target walks straight.
- **Marks** (`mark`, `mark_...`) are for the picture alone. In C their kinds are `SIGN_...`, because `draw3d` has the names `MARK_...`. The scale of a thing does not change them: a warning of two metres is two metres.
- **Fading.** `fade_ticks` counts down in `world_tick`. `fade_from` is the whole that it is a part of, and is kept in saves outside of the table. Once something was counted (`fade_ticks < fade_from`), a number that is not smaller than what is left changes nothing, so `if me.hp <= 0 then me.fade_ticks = 20 end` may stand in an `on_tick`. A smaller one ends it sooner, and goes on from what one sees now: `fade_from` is worked out again. 0 makes it whole, and 0 and then 20 starts anew, also in one tick, for a property is written at once. Before the first count the last number holds: `qge.spawn` can say something else than the kind, and the editor, where nothing counts, can set what it likes. As long as `fade_from` is not 0, the thing and all that hangs on it carry `BODY_FADES` and have no shape: no touch, no wall, nothing for `ask.c`. `Body.shown` is how much is left, that of all parents multiplied, and reaches 0 in the last tick in which the thing is there, so that it never goes out with a jump. The world removes nobody: `world_faded` names those whose time is over, and the script takes them away, with `on_remove`.
- **Ground.** A box with `ground` is a floor (`World.floors`, 64 at most). `world_floor` says how high it is at a place; `world_place` and the camera add that to whoever has a kind, a clip or a body and is not fixed. Scenery and fixed things stay where the file says. Nothing in a step asks for it.
- **Shake.** `world_shake` trembles: another direction in the plane of the picture in every step. `world_shake_along` pushes the camera one way on the ground (`WorldView.push`), all of it in the first step, then swings to the other side and back in eight steps, always weaker, and rests in the last step. Neither goes further than asked, and the stronger of two counts. The direction is in a save only while such a shake lasts, by the same byte as slow time. Aiming ignores both.
- **Slow time** (`world_slow`, `world_pace`). The steps know nothing of it: the camera counts `slow_left` down, in frozen steps too, and `world_pace` says how fast the clock that calls the steps should run until the next one, in thousandths. The last quarter of the steps goes back to full speed. In a save it is only there while it lasts (a bit of the byte that says whether the camera is placed), so saves without it are byte for byte as before, and when it is over nothing of it is left in the hash.
- **Figures** (`figure.c`). What an animation has besides `clip`: up to three clips that were left (`past`), three layers, a clip in step (`with`, `share`), one aimed joint. A thing has a `Figure` only while it needs one, 256 at most, by rising id. The world counts times and shares; what it looks like is made in `pose_of` of `src/session/room.c`: the clip with its past, then the layers from the oldest on, then the aim. They are in saves and in the hash, and in no scene file. With 256 taken, a clip changes without blending, and `world_play`, `world_mix` and `world_aim` say no.
- **`clip_passes`** looks at the step that comes: from now up to, not including, where the next one begins. So a moment is heard once in every round, and never again while a clip stands at its end.
- **Gliding.** `world_place` and `world_view` are the picture between two steps. Besides the place these glide: `pitch`, `roll`, `scale`, the moment of a clip, `mark_radius`, `mark_fill`, the distance and angles of the camera, a flash. `Body.from` and `Camera.view_was` hold them from the start of the step, are in no save, and nothing in the rules reads them. Colours, glow, lamps and the pictures of a sheet change with the step.
- **Limits.** 1,024 things, 2,048 touching pairs, 8 goals, 4,096 own fields with 96 KB of text, 16 parents deep. Whatever does not fit is refused and counted in `refused`.

## Rooms seen from the side

`side = yes` in the scene (`Settings.side`). Same world, same functions, another way of looking at two of the axes (decision 30).

- **The rules' plane is (x, -y).** `Body` and everything in `ask.c`, `way.c` and the touches count in x and z, and there z is minus the height. So "down" is "towards the camera" for them, and nothing had to be written twice. `at[2]` of a thing is only how far away its picture is. Scripts never see this: they get x and z in a side room and x and y on the ground (`second_name` and `over` in `src/script`).
- **`at` is the middle of the feet**, as in a room seen from above. `body.y` for the rules is the middle of the box.
- **The land** (`Land`, 32,768 cells, a side at most 512) is part of the scene, the save and the hash. Letters in a file: `. # = / \ a b c d`. Outside of it there is nothing to stand on, though the picture lets the rock go on: who runs out falls, and `kit/parts/rooms.lua` finds the room that lies there.
- **A tick** (`side.c`): gravity, then the way aside, then up or down. A long way is gone in parts of 45 cm, so nobody passes through a cell however fast. On a slope only the middle of the feet counts, and they follow the ground down unless he jumps. A head that meets the edge of a ceiling by up to 20 cm slides around it.
- **Fixed things with a velocity move first.** Who stands on one comes along; who is in its way is pushed; who has no room is `crushed`, and the script decides what that means.
- **`low`** is open from below, for cells and for things. `me:drop()` lets him through for some ticks.
- **Solid things that are not fixed stand upright**, whatever their `roll`.

## Traps

- An index and a `const Thing *` are good until something is added, removed or loaded. Keep ids.
- `world_begin` comes first in a step, before scripts. It remembers where everything was, for drawing and for swept touches.
- A box that is not fixed bumps into walls as the largest circle inside it.
- `pitch` and `roll` only lean the picture. In the rules children follow `turn`, not them; in the picture they lean along. `room_place` in `src/session/room.c` is the only one who says where a thing is drawn: models, sprites, lamps, the middle of marks, the boxes of the Scene screen and `qge.to_screen` ask it.
- A thing pushed into several overlapping walls gets out of the deepest one, eight times per tick. In a knot of walls it can stay.
- A wall that turns only pushes out whom it covers in the end. A fast blade can turn past somebody.
- What a function accepts, a save must accept. A new check in `save.c` belongs into `props.c` first.
- Only `+ - * /`, `sqrtf` and `base.h` (PRD R10). A digest that differs between builds means that somebody used something else.
