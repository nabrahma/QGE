# world

One room full of things: what they are, where they are, how they move, touch and find their way, and the files that hold them. Contract: `src/world/world.h`. Order and numbers: `../work/003-world.md`.

## The idea

- **One struct, one table.** `Thing` holds everything a thing can be. `THING_TABLE` in `props.c` names, limits and explains every property, `SCENE_TABLE` does the same for the room. Scene files, saves, hashes, the inspector, Lua and the help go through the tables. A new property is one line in the struct and one in the table; saving and files need nothing. Saves from before are then refused, scene files are not.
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
| `ask.c` | nearest, circle, arc, ray, sight |
| `way.c` | the way around walls |
| `scene.c`, `save.c` | scene files; saves and hashes |
| `brawl.h` | a small game in C for the tests, the bench and the fuzzer. A good example of how to use the header |

## Rules worth knowing

- **Order.** By rising id, everywhere. Ids are never used twice, and a save remembers that. A scene file only knows the highest id in it.
- **Given.** A property is written to the scene file when somebody *gave* it, in the file or with `world_set`. What a kind fills in with `world_set_from_kind` is not given and not written. So `radius = 0.5` on one imp stays, although 0.5 is the default, because its kind may say 0.4.
- **Walls** are things that are solid and rooted (fixed, or hanging on something fixed). Everything solid that is not fixed slides along walls, exactly, and is pushed apart from the others, softly: at most 10 cm per tick.
- **Fast things** are swept. A solid one stops at a wall however thin. A sensor notices whom it flew past.
- **Two solid things touch** at 1 cm and let go at 2 cm, so touches do not flicker.
- **`low`** walls stop feet but not sight and shots. **`flies`** passes over them. **`ghost`** passes through everything but walls. A dash sets both.
- **Ways.** One field of distances per goal on half-metre cells. Each cell knows 25 points where one can stand; cells are linked where these points meet, so no thin wall is missed. A goal is remembered in the world, and moves on to its target's new cell in its own tick of eight: one new field per tick at most. Whoever sees the target walks straight.
- **Limits.** 1,024 things, 2,048 touching pairs, 8 goals, 4,096 own fields with 96 KB of text, 16 parents deep. Whatever does not fit is refused and counted in `refused`.

## Traps

- An index and a `const Thing *` are good until something is added, removed or loaded. Keep ids.
- `world_begin` comes first in a step, before scripts. It remembers where everything was, for drawing and for swept touches.
- A box that is not fixed bumps into walls as the largest circle inside it.
- `pitch` and `roll` only lean the picture. Children follow `turn`, not them.
- A thing pushed into several overlapping walls gets out of the deepest one, eight times per tick. In a knot of walls it can stay.
- Only `+ - * /`, `sqrtf` and `base.h` (PRD R10). A digest that differs between builds means that somebody used something else.
