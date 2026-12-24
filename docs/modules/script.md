# script

Runs the game's Lua. What a game may write: `api/qge.lua`. What the engine may call: `src/script/qge_script.h`. Order and numbers: `../work/005-world-in-lua.md`; how the desk part came to be: `v0.1-notes.md`.

## The idea

- **Everything worth saving is in `state` or in a thing.** A tick is a transaction: `script_commit` turns state, random generator and own fields into bytes, `script_rollback` goes back to them. Saving writes the same bytes.
- **A thing is one light value**, the number of the room and the id. It makes no garbage, two of them can be compared, and it can be saved. What it means is looked up in the world with every use, so one that is gone is always noticed. Ids begin again in the next room; that is why the room has a number.
- **A property goes to the world, every other name is an own field**, a Lua table in `Script.own`. `THING_TABLE` decides, nothing in here knows a property by name but the parts of three numbers (`x`, `vx`, `width`).
- **Kinds are copied into C** when the scripts are loaded (`Kinds`): a tick asks no Lua table which functions there are. What a kind gives to its things stands in a World of its own, one thing per kind, checked like everything else.

## Files

| File | Holds |
|---|---|
| `qge_script.c` | loading, calling, committing, saving; the functions for papers |
| `script_things.c` | `me`: properties, own fields, methods |
| `script_room.c` | kinds, the tick of a room, `qge.spawn` and all that ask or change the room, `input` |
| `script_docs.c` | `game.docs` |
| `heap.c` | the memory of Lua: one block, a limit, a clean error when it is full |
| `hidden_state.c` | finds data that a script keeps outside of the state |

## Order of a tick in a room

1. `world_begin`. It says no while the room is frozen; then only main.lua runs.
2. `on_stamp`, slides, `on_tick(state, input)` of main.lua.
3. `on_tick(me, state, input)` of every thing by rising id. Who came in this tick waits for the next one.
4. `world_tick`, then `on_touch` and `on_leave` in the order it happened, for those who are both still there.
5. The next room, if `qge.load_scene` asked for one. Things of the old room go without `on_remove`.

An error anywhere undoes all of it, world included: the caller puts the world back **first**, then calls `script_rollback`.

## Rules worth knowing

- **Reload.** New files are compiled aside and swapped in together. Kinds are given to all things again; own fields stay, and what a kind newly brings is filled in. A save keeps what the kind gave when it was written.
- **Fractions** may stand in the state. Endless and not-a-number are errors with the path of the field.
- **Order.** `pairs` over a thing gives own fields sorted by name. Lists of things are sorted by id.
- **`on_draw` reads only.** `me` refuses to be written there.
- **How long a clip lasts** is asked from the host once, when the clip or the model of a thing changes, and then stands in the thing. It comes from `clips.txt`, see `session.md`, never from a model that happens to be loaded.
- **A name that is one letter off** is an error with the right name: for properties, functions, options, actions and kinds.
- **Properties in the contract** are made from the tables: `./build/engine_tests --filter=script_room_api_properties --write=1`. A test says when that is due, another one compares every function with `api/qge.lua`.
- **Limits.** 16 MB for Lua (17 with the own fields), 256 KB of state, 512 KB of own fields, 256 kinds, 32 files. 1,024 things with ten own fields take 2.4 MB, and 218 KB in the save.

## Traps

- C may work out arguments in any order. Two calls that change something, or two random draws, never stand in one expression; `./check fast` looks for the draws.
- A new function needs its line in the table with where it is allowed (`IN_RULES`, `IN_ROOM`), its test, also with wrong arguments, and its place in `api/qge.lua`.
- `lua_tostring` on a number changes it in place. Ask for the type first.
- Text in an error must not depend on an address: `tostring(me)` is "imp 17".
