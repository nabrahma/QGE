# Review of 005, 2026-12-24

By a `reviewer` who did not build it, at c67d379. 1 to 8 and 10 to 12 were repeated by running them, 9 by its numbers. The games that show them are in the worktree `agent-aa564ecaa70adbaae`, `build/tmp/review005`.

| # | Fault | Where | Decision |
|---|---|---|---|
| 1 | A file-level `local boss` survives F9. `state.target = boss` then stores an id newer than the loaded room: F5 writes a save that F9 refuses, and the next script error stops the program | `qge_script.c:458, 581, 877` | A reference to a thing that this room has never had is refused when it is written, with the field's name. Nothing that a script does may reach an assert |
| 2 | `state.i = input` works until undo or load, then its methods are gone | `qge_script.c:465` | Tables with a metatable are refused, like functions |
| 3 | `me .. {}` gives an address, so the hash differs on every run | `script_things.c:581` | Same check as `tostring` |
| 4 | `me:remove()` does nothing any more after a `pcall` caught an error in `on_remove` | `qge_script.c:331` | Repair. Look for other counters that a `pcall` leaves behind |
| 5 | `on_remove` runs twice when a child removes its parent in it | `script_things.c:616` | Once for each thing, always |
| 6 | `me.mode`, `death`, `flame`, `shade`, `fixer` are refused as typing mistakes | `script_things.c:98` | An own field is never refused. A name close to a property gets one remark, unless the kind gives it a value; `qge check` shows it as a warning |
| 7 | `on_tik`, `on_strat`, `scenes` in main.lua and `on_tick = 5` in a kind say nothing | `qge_script.c:1173`, `script_room.c:74` | Unknown names that are close to a known one: a warning with the line. A known name with a wrong type: an error |
| 8 | After a reload without a kind its things stand still, without a word | `script_room.c:173` | Say it once, with the number of things |
| 9 | The rest zone of a stick is 0.2, XInput advises 0.24 and 0.265. A stick that rests at 7800 walks, and takes the aim from the mouse | `platform.c:199` | 0.24 for the left, 0.265 for the right. The aim changes over only when the stick goes beyond half |
| 10 | `pcall(qge.spawn, ...)` with a wrong field leaves a thing without `on_spawn` | `script_room.c:339` | All or nothing |
| 11 | Sparks of the old room go on in the next one | `session.c:173, 278` | Cleared with the room |
| 12 | The first click after the gamepad aims as the pad did | `sim.c:59` | A mouse button is the mouse from that very press on |

**Held:** 5,000 ticks with random saves, reloads and 1,267 failing ticks equal to the straight run; 1,800 damaged saves under the sanitizers; 40 damaged recordings; endless loops, recursive spawning, cycles, functions in fields, huge numbers; 1,024 things with lamps and 100,000 sparks per tick.

**Not looked at:** the real window, a gamepad, unplugging and focus (read only), pictures, missing models on the screen, Linux, the editor, timings.

## What was done, 2026-12-24

Every fault was repeated with the reviewer's games first, and each repair was taken out once to see its test fail.

| # | Now | Test |
|---|---|---|
| 1 | `state.target is a thing that this room does not know: ...`, the tick is undone, and the state that can be loaded stays | `script_room_references` |
| 2 | `state.i is a table of QGE, such as input: keep what you need of it` | `script_room_mistakes_are_named` |
| 3 | the same words as `tostring` | `script_room_mistakes_are_named` |
| 4 | what an error leaves behind is put back by `safe_pcall`. A removal that failed can be tried again | `script_room_pcall_leaves_nothing` |
| 5 | once for each thing. The parent, and what else goes with it, waits until the child's `on_remove` is over. What comes to hang on a thing that goes is told as well | `script_room_on_remove_runs_once` |
| 6, 7 | one line in the log that begins with `qge: `, which `qge check` shows as a warning. `on_tick = 5` in a kind is an error with its line | `script_room_remarks`, `script_room_kinds` |
| 8 | `main.lua has no kind 'imp' any more. 2 things are of this kind, and they stand still now` | `script_room_reload` |
| 9 | 7849 and 8689 of 32767, the aim beyond half | `platform_gamepad`, `platform_stick_has_a_middle_and_an_end` |
| 10 | the thing is taken away again, also when its `on_spawn` failed | `script_room_pcall_leaves_nothing` |
| 11 | a burst knows its room. Those that `on_spawn` makes in the new room stay | `session_room_sparks_end_with_the_room` |
| 12 | `KEY_PAD` is what it was at the press | `sim_input_knows_whose_hand_it_is` |

**Two things are finer than the decisions.** In 6, a value in the kind keeps the remark away only when some file reads the field: `raduis = 0.4` in a kind is the most likely place for this mistake. In 7, a name is not remarked when some file reads it: `game.scenes[2]` and `other:on_hit()` are the game's own. A kind may therefore have `on_hit` now, which was an error before.

**More of the same kind as 1 and 4, found and repaired:** a main.lua that lost its kinds and its scene while the state still held a thing reached the same assert at the next mistake (now refused when it is loaded); `me:hang_on` with a wrong joint had already changed the parent, and `me:play` with a wrong clip the blend, when a `pcall` caught it.

**Stays:** a file-level local whose id was given to another thing after F9 means that other thing. It cannot be told apart by looking; `qge check` finds such scripts, because it plays them with and without loading.

**Tests that changed on purpose:** near names (`me.raduis`, `imp.raduis`, `raduis` in a scene and in `qge.spawn`) were expected to be errors and are remarks now; `state.keep = input` was expected to work and is refused; `KEY_PAD` is no longer among the presses of `sim_input_loses_no_press`; the numbers of the stick are those of the new zones.
