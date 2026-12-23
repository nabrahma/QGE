# 001: The editor's window

**Owner:** tools-programmer. **Module:** M15 `editor`. **State:** in review. **Needs:** nothing.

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
