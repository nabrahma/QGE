# 001: The editor's window

**Owner:** tools-programmer. **Module:** M15 `editor`. **State:** repaired after the review. **Needs:** nothing.

## Goal
Somebody starts `qge edit`, makes a project from a template, writes Lua with help and completion, presses Play, sees a mistake in its line, repairs it, drags time back and plays on. All in one window that looks like a tool one wants to open.

## In
- PRD section 15 is the window, R11 to R15 are the promises. Screens Code and Game completely. Scene and Document show an empty state that says they are coming; their tabs exist.
- Project list, new project (templates `desk` = the folder `game/`, `empty` = `templates/empty`), open, recent ones, settings kept in `plat_save_folder()`.
- Code: tabs, colours, completion and help from `api/qge.lua` (the file next to the program, `api/qge.lua`, copied by the build), find and replace, go to line, zoom, check while typing with `script_check` on a second `Script`, marks from errors of the running game, a list of problems, F1 to F4, Ctrl+S, Ctrl+P, Ctrl+W, Ctrl+Tab.
- Game: Play, pause, one tick, stop, speed 1/4 to 4, the picture with the right shape, the timeline (states every 30 ticks in a ring, inputs of 20 minutes), the state as a tree with a filter. Scripts that change on disk or are saved go into the running game.
- Files change on disk: R11. Closing with unsaved work asks.
- The editor sleeps when nothing happens.
- `qge edit [folder]`, and `edit.cmd` in the repository's root that starts it with a double click.
- `build/editor_shots <folder>`: draws the main states of the editor without a window (project list, new project, code with a mistake and completion open, game running, game with the timeline back, state filter) at 1280x720, 1920x1080 and 2560x1440 at scale 1.5.

## Out
Scene and Document screens, assets, export, 3D.

## Interfaces
`src/editor/editor.h` and the private `src/editor/ed.h` are a draft, `ed_files.c` too, written by the technical director: complete, not yet run. Change them as you need. `src/ui` is finished and tested; add widgets there when the editor needs them. The editor uses `Session` directly (`desk/desk.h`), never a copy of the game loop's rules. The game's picture is drawn into a texture and shown with `draw2d_picture`; `gpu_resize` changes its size. `text_init_fonts` takes the four fonts from `assets/fonts` next to the program.

## Gate
- `./check fast`, with a robot in `src/editor/editor_test.c` for E01 to E11 in `docs/features.json`, using the null backends.
- After the robot, every file it did not mean to change is byte for byte the same.
- `./build/editor_shots`, and you looked at every picture.
- The real window on this PC: start, new project, play, close. Also with a project folder whose name has spaces and an umlaut.
- p99 of a frame of the editor without the game under 4 ms of CPU work at 2560x1440.

## Traps
- `session_draw` empties the text cache when it is half full, and the editor's own texts are in the same cache: call `text_make_room` once per frame, before the first `text_layout`, and draw the game's lists before or after the whole interface, not in the middle.
- Clicks that open the list of choices also reach what is below, unless layers are used as `ui.c` does.
- The mouse of the game is in canvas units of the picture, not of the window.
- `plat_list_folder` and reading scripts once a second is fine; doing it every frame is not.
- A saved state that was made by older code may be refused by `load`; then the next older one is tried.
- Windows: a file that an editor is just writing can be missing for a moment.

---

## Report

**2026-12-23, tools-programmer.** All of "In" is built. How it works and its traps: [modules/editor.md](../modules/editor.md), [modules/ui.md](../modules/ui.md).

**The gate**

| Check | Result |
|---|---|
| `.\check.cmd fast` | exit 0. "build: 168 tests passed", "check fast: PASS". 18 new robot tests, E01 to E11 among them, on the null backends |
| Files nobody meant to change | equal byte for byte in E02 and after the monkey (20 files with mixed line breaks). Three more monkeys with 60,000 steps each: clean |
| All tests with AddressSanitizer and UBSan | clean, on Windows |
| `build\editor_shots <folder>` | exit 0, 57 pictures (19 states, three sizes), all looked at, two rounds of repairs. Vulkan validation silent |
| Real window, 2560x1440 at 150% | start with `edit.cmd`, new project, play, pause, drag back, type, save, close with unsaved work; folder `Meine Übung/Brücke eins`. Driven by window messages, everything removed |
| `.\build\engine_bench --filter=editor` | 2560x1440, scale 1.5: median 0.12 ms, p99 0.70 ms, longest 1.12 ms, the look at the disk each second included. Limit 4 ms |
| Planted faults | saving without looking at the disk, old states kept after new code, wrong line breaks: each caught |

At rest it took 1 to 2.5% of one core, while playing 19%. The window was there after 1.5 s. Working set 360 to 500 MB, of which 98 MB are the game's past and its session.

**Added elsewhere, all small**

- `platform.h`: `plat_wait`, `plat_place_window`, `plat_window_place`, `plat_documents_folder`, `plat_full_path`, `plat_delete`, `plat_arguments` (Windows gives `main` no UTF-8, so `qge run` with an umlaut failed too), `plat_leave_console`, `plat_stop_message`. Under the null backend `plat_remove` does not use the recycle bin and no dialog opens.
- `desk.h`: `session_describe`. `ui.h`: `ui_rest`, `ui_find`, `ui_note`, `ui_button_icon`, `ui_caret_to_end`; the list of completions takes the mouse.
- `tools/cook/font.cpp`: Lucide's outlines go the other way round than TrueType's, so every icon of 16 pixels and more came out as a filled box. They are turned now; the text fonts are the same bytes. The cooker's version is 2.
- `desktop.c` lacked `_GNU_SOURCE`; with gcc and `-std=c17` it did not compile.

**Decisions**

- An error leads to its line, but not while somebody is typing or dragging time.
- While a game runs, the Code screen shows it small above the help, so a repair is seen without changing the screen.
- After new code, going forward in time plays the old input through the new code.
- Text that is not saved survives a crash as a draft in the settings folder.
- New projects go to `Documents/QGE projects`, or to `<drive>:/QGE projects` when the program is on another drive than the documents.
- The states take 80 MB, so that two minutes fit even when each has the largest size.

**Not tested**

- Linux: the changed files compile with gcc 13 without a warning, the tests did not run there.
- The system's folder dialog, a real crash of the process, a second screen with another scale, AltGr on a real keyboard, sound by ear.
- A person has not used it yet.

**Ideas, not done:** a menu with the right mouse button in the code, finding in all files, an icon for the window, changes from outside seen faster than once a second, `editor_shots` in CI.

---

## Report of the repair

**2026-12-23, tools-programmer.** Everything in [001-review](001-review.md) is done. The names below are tests in `src/editor/editor_test.c`; every `editor_case_*` was run against 771677a and failed there (the long message in `editor_case_names` came later and did not run there).

**The cause**

| Point | Done | Proof |
|---|---|---|
| One door | `ed_write` in the new `ed_keep.c`; "cannot be read", "too large" and "no folder" are never "gone" | `editor_nothing_disappears`, `editor_case_too_large_is_not_gone` |
| The last version is kept | `.qge/history`, 20 of a file, 20 MB of a project, "Earlier versions..." in the menu of the file | `editor_keeps_earlier_versions` |
| A draft belongs to its file | in the settings folder, with the project and the path inside; every start looks at all of them | `editor_case_drafts_wait_for_an_answer` |
| A random robot | numbers every line and looks for each number after every step. 250 steps in `./check fast` | long runs: 12 seeds with 1,500 to 3,500 steps |

**Code**

| | Done | Proof |
|---|---|---|
| 1, 2 | a text that does not fit changes neither the tab nor what it knows about the disk | `editor_case_many_lines_and_much_text` |
| 3 | a failed read is a question, never a permission | `editor_case_too_large_is_not_gone` |
| 4 | a question remembers the path it is about | `editor_case_closing_after_a_jump` |
| 5 | drafts wait for an answer, also after typing past the bar, renaming, or "Do not save" of another file | `editor_case_drafts_wait_for_an_answer`, `editor_case_do_not_save_leaves_other_drafts` |
| 6 | each reload keeps its scripts, so a tick has one world | `editor_e09_every_tick_has_one_world`: every tick from both directions and in random order |
| 7 | the field takes the whole name | `editor_case_names` |
| 8 | the two missing tests | `editor_gives_input_to_the_game`, `editor_rests_and_wakes_in_time`; both fail with the fault planted |
| 9 | the tab remembers the line breaks | `editor_case_saved_again_as_it_was` |
| 10 | `.qge/trash` by renaming, never through a link | `editor_case_deleted_files_can_come_back`; the link itself is not tested |

**Use**

| | Done | Proof |
|---|---|---|
| 1 | what cannot be saved is not deleted | `editor_case_delete_keeps_what_is_not_saved` |
| 2 | only the drafts of the files in the question go | `editor_case_do_not_save_leaves_other_drafts` |
| 3 | too large is a conflict | `editor_case_too_large_is_not_gone` |
| 4, 5, 8, 9 | whole names, a limit of 63 for scripts said at once, `Low.lua`, the reason stays visible | `editor_case_names` |
| 6 | smallest window 800x460 units, the keys scroll | no test; the real window at that size, and the pictures `*-1280x720-at-150` |
| 7 | "Look again" or "Say where it is" | `editor_finds_a_project_that_was_moved`; the real window |

**Look 1 to 12:** done and looked at in the pictures: 03 and 08 (1, 4, 5, 6, 7, 12), 13 and 14 (2, 9), 05 (3, 8, 10), 02 (10), 17 (5), 18 (6), 01 and 19 (11), all at 1280x720 (8).

**The gate, with `origin/main` 1110626 merged**

| Check | Result |
|---|---|
| `.\check.cmd fast` | exit 0, "build: 282 tests passed". **With nothing to compile it is at its limit of 10 s:** 9.7 s once, 10.1 s and FAIL once, 10.9 s while another builder's tests ran. See below |
| `.\check.cmd _gcc` | exit 0, "gcc accepts every file" |
| `build\editor_shots <folder>` | exit 0, 84 pictures: 21 states, four sizes |
| Real window, 150% | made as small as it goes, play, pause, one tick back, the project's folder renamed and renamed back, close. Two faults seen and repaired: the speeds covered the time, a vanished folder was called empty |
| `.\build\engine_bench --filter=editor` | median 0.09 ms, p99 0.52 ms, longest 5.98 ms. Limit for p99: 4 ms |
| AddressSanitizer and UBSan, Windows | clean, before the merge and before the last two repairs |
| Planted faults | a way out that keeps nothing, a door without history, versions cut in half: the robot catches each within 44 steps |

**The time of `./check fast`.** The tests of 001, 002 and 003 together need about 46 s of work, 11 of them the editor's. Tests go to the 8 processes by their place in the list, so one process has 9 s to do and another 5. A process that takes the next free test instead should bring it to about 7 s (an estimate, not tried). That is `src/base/test.h` and `tools/check.py`, not this order, so nothing was changed there.

**Not tested:** no test ran on Linux, it only compiles there. The recycle bin, a drive without one, links, and the folder dialog behind "Say where it is". A real crash of the process. A person has not used it.
