# M15 `editor`

The program one works in: projects, code, the running game and its past. `qge edit [folder]`, or `edit.cmd` with a double click. Drawn with `src/ui`; one struct, `Editor` in `ed.h`, holds everything.

| File | Its part |
|---|---|
| `editor.c` | The window: what is where, bars, messages, palette, dialogs, settings, the loop of the program. `COMMANDS` is one table for the shortcuts, the palette and the page of keys |
| `ed_start.c` | The list of projects, the dialog for a new one |
| `ed_files.c` | The project's folder: the tree, creating, renaming, deleting, what changed on disk, the dialog of earlier versions |
| `ed_keep.c` | Nothing disappears: the door into the files, the way out for a text, earlier versions, drafts, the trash |
| `ed_code.c` | Tabs, loading and saving, finding, mistakes, help from `api/qge.lua` |
| `ed_play.c` | The running `Session`, the timeline with the code of every moment, the state as a tree |
| `robot.h` | Mouse and keyboard for tests and pictures. It finds buttons by their label with `ui_find` |

## Rules

- **One door.** `ed_write` is the only function that writes a file of the project. It reads the disk first. If that is not what the tab saw last, it writes nothing and returns a `Trouble`: changed, too large, locked, gone, no folder. Only "gone" allows writing without a question, and a file is gone only when its folder can be listed and it is missing in two looks, a second apart. After an answer the caller passes the hash of the version the person was asked about, not a permission for everything.
- **One way out.** Before a text leaves a tab (close, reload, "Load the other", "Do not save") call `ed_let_go`. True: the text is on the disk or among the earlier versions. False: it could go nowhere, so it has to stay.
- **Earlier versions.** `<project>/.qge/history/<path>/<number> <time> <hash>`, the newest 20 of a file, 20 MB for a project together with everything in the settings' `history/`. If that cannot be written, `history/` in the settings folder takes them. The menu of a file has "Earlier versions...".
- **Drafts.** Text that is not saved goes to `drafts/<random>.txt` in the settings folder two seconds after typing, through the file thread. Its first two lines are the project and the path. A draft that no tab wrote waits until the person answers for that file, or its text is in the file. Every start opens each file that has one. "Forget it" moves it to the earlier versions.
- **Deleting** goes to the recycle bin on Windows, and on a drive without one Windows asks before it deletes for good. On Linux the file is renamed into `.qge/trash`; a link goes as a link. Text that is not saved and cannot be saved refuses to be deleted.
- **Line breaks.** Inside, a line ends with `\n`. `ed_as_file` puts the text back into the bytes of the old file: lines that did not change keep their own line break, new ones get the kind most lines have. A tab remembers that kind (`ends`) for a file that is gone.
- **Time.** Every tick's input is kept for 20 minutes, every 30 ticks the whole state, in a ring of 80 MB. So even states of the largest size reach back two minutes; those of the desk game, 20. Going to a tick loads the newest state before it and runs the inputs again, at most 8 ms per frame.
- **New code.** A tick has one world. Each reload starts an epoch that keeps its scripts, up to 64 or 8 MB, then the oldest goes together with its time. Going back runs a tick with the scripts that made it. Going forward past a reload loads the newer ones there. Playing on from an older epoch loads the newest code at that moment, as if it had been saved then, and what came after is dropped.
- **Errors.** `report` in `ed_play.c` takes the text out of the session, so the picture stays free, and shows it on the line, in Problems and in a bar. It moves the person to the line, but not while they are typing or dragging time.
- **The picture** is drawn first and the interface over it, with a hole. So menus and tips can lie on top. `gpu_resize` happens in `editor_frame`, never inside a GPU frame.
- **Rest.** `editor_rest` says for how long nothing will happen by itself. Anything new that moves or waits must be in it, or it will stand still until the mouse moves.

## Traps

- `ui_open`, `ui_focus` and `code_jump` use the names that are pushed at that moment. From a menu, set a flag (`ask_focus`, `focus_code`, `Tab.jump`) and act where the widget is drawn.
- `UI_DONE` of a field also comes when the mouse goes elsewhere. Dialogs ask `ed_pressed(e, UK_ENTER)`.
- `e->buffer`, `e->out` and `e->listing` are shared. Whatever calls `ed_read`, `ed_disk`, `ed_write`, `ed_let_go` or `ed_scripts` loses what was in them.
- Saving may jump to a mistake in another file and change `e->tab`. A question remembers the path it is about (`then_path`), never "the current tab".
- Under the null backend there is no recycle bin and no system dialog, so tests leave nothing behind.
- In a robot, draw one random number per statement. C does not say which argument of a call is worked out first, and gcc and clang differ.

## Checks

`./check fast` runs the robot. A long monkey: `./build/engine_tests --filter=editor_monkey --editor_monkey=100000 --editor_seed=5`. `editor_nothing_disappears` numbers every line it writes and looks for each number after every step, in tabs, files, versions, drafts and trash; run it long after a change to `ed_keep.c`: `--filter=nothing_disappears --editor_steps=2500 --editor_seed=5`. Time of a frame: `./build/engine_bench --filter=editor`. Pictures: `./build/editor_shots <empty folder>`.
