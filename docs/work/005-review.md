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
