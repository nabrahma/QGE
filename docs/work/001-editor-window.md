# 001: The editor's window

**Owner:** tools-programmer. **Module:** M15 `editor`. **State:** building. **Needs:** nothing.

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
