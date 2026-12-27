# script

Runs the game's Lua. What a game may write: `kit/api/qge.lua`. What the engine may call: `src/script/qge_script.h`. Order and numbers: `../work/005-world-in-lua.md`; how the desk part came to be: `v0.1-notes.md`.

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
| `doc_file.c` | kinds of paper: the tables of their properties, `documents/<name>.doc` read and changed, and what fills a `DocSet` |
| `script_mistakes.c` | what a finished game leaves out after it failed again and again |
| `lua_config.h` | read before Lua's own source: what differs between computers, and where Lua tells QGE of long work and full memory |
| `script_docs.c` | `game.docs`, read through the same tables, `game.stamps` and `game.desk` |
| `heap.c` | the memory of Lua: one block, a limit, a clean error when it is full |
| `hidden_state.c` | finds data that a script keeps outside of the state |

## Documents

`DOC_BLOCK` in `doc_file.c` has one table for every part of a document: `[paper]`, `[page]`, `[text]`, `[field]`, `[region]`, `[box]`, `[line]`, `[picture]`. Files, `game.docs`, `qge help document`, `kit/api/papers.lua` and the inspector of the editor read those tables and nothing else. A new property is one line there, a member of `DocPart` and of `DocItem`, a line in `doc_item` and what `view.c` draws. Then `./build/engine_tests --filter=doc_api_is_the_table --write=1`.

- **One reader for each side, one meaning.** `doc_read` takes a file, `docs_read` a table of Lua; both end in `doc_begin`, `doc_page` and `doc_item`, where everything is checked that concerns more than one property. A test writes 1,500 random documents in both ways.
- **The text is the truth.** `doc_write` changes one thing in the text of a file: properties of a block, a new block, blocks gone or moved. Every other byte stays: remarks, blank lines, line ends, spaces, small and capital letters. A value that is already there is not written again. Who edits a document calls it, then `doc_read` for the picture, as the Scene screen does. `doc_block` gives the values of one block and which of them the file names.
- **What belongs to a block:** blank lines and remarks above its head, and remarks right below it when a blank line follows them.
- **They come with the scripts.** `script_load` gets the `.lua` files and the documents together, and either all of it is new or nothing. A name that is in a file and in `game.docs` is an error.
- **Limits:** 128 documents, 16 pages in each, 4,096 parts and 256 KiB of texts in all together, 64 KiB for a file, 8,192 units for a side. A set takes 0.5 MB.

## Order of a tick in a room

1. `world_begin`. It says no while the room is frozen; then only main.lua runs.
2. `on_stamp`, `on_click` or `on_drop`, slides, `on_tick(state, input)` of main.lua.
3. `on_tick(me, state, input)` of every thing by rising id. Who came in this tick waits for the next one.
4. `world_tick`, then `on_touch` and `on_leave` in the order it happened, for those who are both still there.
5. Those whose `fade_ticks` are over go, with `on_remove`, each with a limit of steps of its own. Last, so that a touch can still make them whole.
6. The next room, if `qge.load_scene` asked for one. Things of the old room go without `on_remove`.

An error anywhere undoes all of it, world included: the caller puts the world back **first**, then calls `script_rollback`.

## Time and memory

- **The limit** is 2,000,000 steps for each callback. A step is an instruction of Lua, a step of the search for a pattern, a comparison in `table.sort`, 64 bytes that a plain `find` looks at, or 64 bytes of a block of memory of 1 kB or more. No clock: the same script ends in the same place everywhere.
- **Full memory** names file and line as every other error does. Lua calls no message handler then, so `lua_config.h` puts one call in front of Lua's jump.

## Mistakes in front of a player

Only after `script_for_player`, and none of it in state, hash, save or replay. `script_mistake` is asked after a tick that failed and was undone.

- **Whose it is.** Every callback of a thing sets `Mistakes.blame` while it runs, also `on_spawn` inside of `qge.spawn` and `on_remove` inside of `me:remove()`: the innermost one has the mistake. An error in a file that was required belongs to the callback that called it.
- **When.** 10 failed ticks one after the other, then the callback of this thing is left out. With the third thing it is the whole kind, and with 30 failures of a kind in a row, too. An undone tick begins again in the same state, so most mistakes come in a row by themselves. One that comes and goes with the keys is out when it was the larger part of the ticks for some seconds.
- **Long ones** (time or memory used up) count as 5, so two are enough. When three things were left out without one good tick in between, two failures are enough for the next: ten broken kinds cost 75 ticks and not 300.
- **What cannot be saved** is found after the tick, when nobody knows who did it. Then the next ticks write the state in between as a check, after one callback each, and halve their way to the first one after which it was wrong.
- **Never for good.** After 60 ticks it is tried again (`left_out` answers no once, and `Mistakes.tried` remembers it). A good tick makes it whole, with a new count. A bad one is undone, and it rests 120, 240, then 480 ticks each time. Out of time or memory: 480 at once.
  A kind is tried with one of its things, in the first tick with one that has not failed by itself, each time with another. When that one is well the kind is back, and those that failed alone keep a rest of their own. Nothing new is tried in the tick after a failure, so it can neither hide other mistakes nor keep the page away.
  Who comes back and fails at once again (45 ticks; 480 when it fails in most of the ticks and not in a row) goes on with a rest twice as long as its last one. The log hears of each only once in a room. 128 callbacks of kinds can be out at the same time.
- **`script_hurt`**: something was out for 600 ticks and the game still asks for it. With 60 lost ticks in a room (`Slips.lost`) that is `session_hurt`, and `src/ship` tells the player.
- **Forgotten** with the next room, a start, a load and new scripts.
- **`on_draw`** and `on_draw_under` are two calls then, and what one of them drew before its mistake stays. After one that ran too long 240 pictures go by before the next try.

## Rules worth knowing

- **Reload.** New files are compiled aside and swapped in together. Kinds are given to all things again; own fields stay, and what a kind newly brings is filled in. When a kind is gone its things stand still, and the log says how many. A save keeps what the kind gave when it was written.
- **A thing without a kind,** `qge.spawn("", ...)`, has no shape unless its fields name one. That is not a given value: when it gets a kind later, it gets the body of that kind. Things without a kind in a scene file are walls and floors and keep their body.
- **Fractions** may stand in the state. Endless and not-a-number are errors with the path of the field.
- **Order.** `pairs` over a thing gives own fields sorted by name. Lists of things are sorted by id.
- **`on_draw` and `on_draw_under` read only.** `me` refuses to be written there. `qge.to_screen`, `qge.view` and `qge.key` work only there, for where something is on the screen and which key a player likes are no part of the rules.
- **`on_stamp` without `game.stamps`** is a remark, for nothing would ever call it. With stamps and without `on_stamp` it is an error.
- **A save knows its game.** `script_save_whole` puts an aside behind the random generator, under the tag `F`, with a length and a mark: `game.version`, the name of the room, whether there is `state.kept`, the names of the fields that `new_state()` had, as a tree, and marks: a hash of all the rest of the script's part, and two numbers that `src/session` gives, those of the desk and the world. The rest are the bytes of a commit, which are hashed, and those did not change; `script_save` writes them alone, for a bot. Without the tag it is a save from before, of version 1.
- **New fields.** `add_new_fields` puts in what `new_state()` has, the state has not, and the tree of then does not know. So what the game set to nil stays away. Tables that both have are gone through by name, at every depth. Whole numbers are places in a list and no names: lists are never touched, and neither is what lies in them. The same function serves a reload while the game runs. `new_state()` only runs when the trees say that there is something new, and the random numbers it takes are given back.
- **Loading** (`script_restore`): read and compare with what would be written, take the new state, add the fields, `kind_of_today` gives the things what their kinds say now, `game.on_load(state, version)` if the number differs, enter a room if the old one is lost, commit. The old state lies beside it until all of that is well. A room that `on_load` asks for with `qge.load_scene` is entered at the beginning of the next tick (`script_enter_first`), not at its end as always: a tick of today's code with yesterday's things would fail, be undone and never end. That wish is in the aside, so a save before that tick has it too.
- **A desk knows no press.** Its saves are as in v0.1 and hold only what the left button did, so `input:pressed("use")` is never true there. The log says so once.
- **32,768 tables** at most are in `state` and in all own fields together, for the list of those that were written is a table as well. The error names the one too many.
- **Music is state:** `Script.music`, in the save under the tag `M` and only while a piece plays, so that saves without music did not change.
- **How long a clip lasts** is asked from the host once, when the clip or the model of a thing changes, and then stands in the thing. It comes from `clips.txt`, see `session.md`, never from a model that happens to be loaded.
- **Layers.** `me:play` with `from` or `add` is no change of `me.clip`: it goes to `world_play`. A layer does not loop unless it says so, fades out before its end and is gone then. So it is called once, when it begins, and not in every tick as a clip may be.
- **A name that is one letter off** is an error with the right name for functions, options, actions and kinds. For an own field it is a remark, because `mode` and `death` are good names: once in the log with the line, not at all when a kind gives the name a value and some file reads it. Names in the table of main.lua are treated the same, and a function `on_...` that nobody can ever call.
- **A remark** (`remark()`) is a line in the log that begins with `qge: `. `qge check` shows such lines as warnings.
- **References.** What a file keeps in a local outlives F9 and undone ticks, the room does not. A reference to a thing that the room has not had yet is refused when it would be saved, with the name of the field. One whose id was given to another thing since cannot be told apart: `script_hidden_state` finds such scripts.
- **What a `pcall` catches has not happened** as far as the room goes: a thing whose fields or `on_spawn` failed is taken away again, a removal that failed in `on_remove` left everybody there and can be tried again. `safe_pcall` puts back every counter that a call holds while it runs: `key_count`, `chain_length`, `leaving_count`, `coming_count`. A new one belongs there too.
- **`on_remove`** runs once for each thing, also when a child removes its parent in it or something new comes to hang on a thing that goes. All of them are there until the last one is told.
- **Properties in the contract** are made from the tables: `./build/engine_tests --filter=script_room_api_properties --write=1`. A test says when that is due, another one compares every function with `kit/api/qge.lua`.
- **Looking at it.** `script_describe` is for people: the state and own fields as lines, texts cut at 150 bytes. `script_look` is for tests and for the editor's inspector: everything whole, and what each kind gives in a part of its own, without functions, properties and what comes twice. Before `script_start` there are only the kinds.
- **Limits.** 16 MB for Lua (17 with the own fields), 256 KB of state, 512 KB of own fields, 256 kinds, 128 `.lua` files. 1,024 things with ten own fields take 2.4 MB, and 218 KB in the save.

## Traps

- C may work out arguments in any order. Two calls that change something, or two random draws, never stand in one expression; `./check fast` looks for the draws.
- A new function needs its line in the table with where it is allowed (`IN_RULES`, `IN_ROOM`), its test, also with wrong arguments, and its place in `kit/api/qge.lua`.
- `lua_tostring` on a number changes it in place. Ask for the type first.
- Text in an error must not depend on an address: `tostring(me)` is "imp 17".
