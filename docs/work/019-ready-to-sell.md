# 019: A finished game keeps what the player has

**Owners:** three builders, one part each. **State:** done on 2026-12-27. **Needs:** 012, 018.

## Goal
A game that somebody bought survives its own updates, its own mistakes and the player's second thoughts. The vetting of 2026-12-27 found four faults that sit in
the engine, so that no game can mend them. They go first, then others of the same kind. Nothing here is a new feature for its own sake.

## A: saves and state (`src/world/save.c`, `src/script/` where the state is written and read, `src/session/session.c` save and load)
1. **A save outlives new properties.** Today the head has one mark of the whole property table, so one new property refuses every save with a room. The file
   names its properties (name, kind, bytes), once. Reading matches by name: a property this version does not know is passed over, one the file does not know
   has its usual value, one that changed its kind counts as unknown. The other bytes of a world (what is no property) get the same care: a length or a version for each part.
   Saves of today (version 3, same mark) are still read. The hashes of the state, and so all replays and digests, stay as they are: only the file changes.
2. **`state` is never lost because of a room.** When the part of the world cannot be read, or a room of the file is gone, `state` comes back all the same, and the game enters
   the saved room anew (or the first one, if that is gone). `load` then says so, see the interface.
3. **New fields arrive at every depth.** The save knows which fields `new_state()` had, as a tree. After loading, what this version's `new_state()` has and that tree has not
   is added, inside tables too. What the game took out on purpose does not come back. Lists are never filled up. A save without that tree: the first level, as today.
4. **`game.version`** (a whole number, 1 when left out) and **`game.on_load(state, version)`**: called once after a save of another number was read and the new fields were
   added. There a game renames and moves things. A mistake in it counts as a save that cannot be used, and changes nothing. A thing whose kind is gone: `log` says so once per kind.
5. **`state.kept`.** If `new_state()` makes a table `kept`, "Start over" takes the old one along (new fields added, as in 3). Everything else begins anew. It is a part of
   `state`, so replays, saves and undo need nothing new.
6. A save made by this version lies in `tests/saves/` as a file, one with a room and one without, and a test loads them for ever after. Tests change the table of properties
   (new, gone, other kind) and load. `script_fuzz`, `session_fuzz` and `world_fuzz` read the new parts.

## B: what a player has around the game (`src/ship/`, `src/platform/` where needed, `src/session/app.c` only for the path of the save)
1. **Jump.** An exported game with a jump has its usual key from the first start, "Controls" shows "Jump", and it can be changed. Today `ship_open` takes the usual keys before the scripts are loaded, and
   two loops in `pause.c` leave the last action out. A settings file without the line `jump` gets it.
2. **Three saved games.** The pause screen has "Saved games": three places, each with the time played and the day, or "Empty". Choosing one keeps the present game and goes there.
   One can be erased, after a question. The first is `save.qgs` as today, then `save-2.qgs` and `save-3.qgs`; `settings.txt` says which is in use.
   A game that wants none of it sets `saved_games = 1` in `project.qge`, and the line is gone.
3. **A second chance.** The first save of every start keeps the one before as `save.qgs.before`. When a save cannot be read, that one is tried before a new game begins, and the player is told.
4. **"Start over"** uses `session_start_over`. If the game has `state.kept`, the question says that what was kept stays.
5. **`log.txt` helps.** Version of QGE and of the game, system, graphics card and driver at the start; what ended the program when it crashes, with addresses that can be looked up
   (Windows and Linux). `qge --version` works. No Vulkan: a message a player understands, with what to do.
6. **A lost graphics card is said**, and the game is kept before it ends. Today `gpu_begin` that fails looks like a window that is small.
7. **`qge export` never makes a Linux program that cannot open a window.** SDL without X11 and Wayland is refused with what to install.
8. The pause page opens when the gamepad that is used is pulled out, and when Steam's overlay opens. Steam starts whenever its library is there, with or without achievements.
9. The button of "Start over" is not cut off. No line of any page is, in the longest of the usual languages.

## C: mistakes in a script, and the small faults (`src/session/session.c` step, `src/session/view.c`, `src/script/script_room.c`, `kit/`, `samples/tallow`)
1. **One mistake does not end a finished game.** For a player only (`session_for_player`): a callback of a thing that fails in 10 ticks one after the other is left out from then on, for that thing.
   When that happened to three things of a kind, for the kind. A click, a print or a drop that fails 10 times is dropped. All of it until the next room or start. `log.txt` gets one line each time:
   file, line, callback, kind. Only `on_tick` of `main.lua`, `new_state`, `on_start` and entering a room still end on the page. While one makes the game nothing changes: it stops at the first mistake.
2. A mistake in `on_draw` of a finished game is written to `log.txt`, once per text, and the rest of the picture is drawn.
3. The list "Small faults" below.

**Small faults:** the wheel does not move a `menu` with `rows`; `menu` and `talk` ignore `jump`; Space opens the lens on a desk while `talk` waits for it;
`input:pressed("use")` is always false on a desk, and nothing says so; `sparks{at = me, y = 0.4}` counts from the ground of the world instead of from `me` in the side and
pixel templates (crawler, hero, gift): repair the calls, or `qge.sparks` if its help promises otherwise; `WORLD.new("room")` in `rooms.lua` goes back to the first room at tick 2;
the thorns in Tallow's crypt take all health at once; who jumps off a lift that goes sideways loses its speed; 129 `.doc` files get the wrong message; the check of a save that runs
out of memory has no reason; the remark "changes during the game" is wrong for `foes.kinds`; the guard against endless loops does not count the time inside `string` functions;
"out of memory" has no line; a sound that finds no free voice is dropped without a word in `log`.
`kit/parts` and their copies in `samples/tallow` and `kit/templates` stay equal byte for byte.

## Between the parts
In `src/session/session.h`, built by A, used by B:
```c
typedef struct { uint32_t ticks; char room[ASSET_NAME]; bool kept; } SaveInfo;               // how long it was played
bool session_save_info(const void *src, size_t len, SaveInfo *out);          // any bytes are safe input. False: no saved game
bool session_start_over(Session *s, uint64_t seed);                          // session_start, but state.kept stays
bool session_keeps(const Session *s);                                        // new_state() makes a table `kept`
const char *session_load_note(const Session *s);                             // after a load: "" or what the player should know, such as that the room begins anew
```
B writes against these with a stand-in in its own copy until A is merged. C owns `step()` in `session.c`, A owns `save`, `load` and the start.

## Out
Saves in a cloud, screenshots in the list of saves, more than three places, sending reports to anybody.

## Gate
Every point has a test that fails before it. `./check fast`, `_sanitizers`, `_gcc`, `_fuzz`, `portable`, `export`, `slice`, `compilers`. No digest, golden picture or replay changes.

## Report (2026-12-27)
Three builders, then three hunters who had not written it, then one who read every changed line, one who hunted in art, drawing, sound and input, and one who repaired what was left. 718 tests, 89 of them new, 49 digests unchanged.

**The four faults** are gone, each with tests: see A1 to A5, B1 to B4 and C1. Decisions 38 to 41.

**What the hunts found and what was repaired**, the worst first:
- One wrong bit in a save was accepted, and the game failed in every tick afterwards. Now each part has a mark.
- After 64 failed saves (a full disk) nothing was ever saved again, even with room.
- A room that gives a thing one more field in `on_spawn` failed for ever after loading an older save. So did talks, films, menus and rooms that a later version does not have.
- An update with a mistake in `on_load` pushed good saves aside as damaged. Now they wait for the next update.
- No sound for the rest of the game when the headset was pulled out. A desk game stopped for good after 65,535 papers.
- A finished game kept a copy of every picture it had read: up to 7.5 GB.
- The editor lost a value typed without Enter, took keys behind its question, and offered the draft of another window. `qge play --words` threw away translations. Saving replaced read-only files on Linux.
- `qge check` said OK to missing pictures of the ground, lamps, sprites set by a script and `name@2x`.
- `C1` left a callback out for good, so a hero could stand still. Now it is tried again after a second, and the player is told when it does not come back.

**Changed on the way:** `save_folder` in `project.qge` keeps the saves when a game gets another title.

**Left**
- A new `maker` still moves the folder of the saves.
- After 256 prints a stamp leaves no ink until papers go (PRD R4). The log says so.
- In a room, a picture larger than 4096 pixels is a pink box; `qge check` warns.
- The names of keys on the page "Controls" are English.

**Never tried:** the crash report, the message boxes and the locks on a real Windows screen, a card that is really lost, a real gamepad, Steam, a real power cut.
