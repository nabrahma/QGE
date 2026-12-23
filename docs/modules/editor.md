# M15 `editor`

The program one works in: projects, code, the running game and its past. `qge edit [folder]`, or `edit.cmd` with a double click. Drawn with `src/ui`; one struct, `Editor` in `ed.h`, holds everything.

| File | Its part |
|---|---|
| `editor.c` | The window: what is where, bars, messages, palette, dialogs, settings, the loop of the program. `COMMANDS` is one table for the shortcuts, the palette and the page of keys |
| `ed_start.c` | The list of projects, the dialog for a new one |
| `ed_files.c` | The project's folder: the tree, creating, renaming, deleting, what changed on disk |
| `ed_code.c` | Tabs, loading and saving, finding, mistakes, help from `api/qge.lua`, drafts |
| `ed_play.c` | The running `Session`, the timeline, the state as a tree |
| `robot.h` | Mouse and keyboard for tests and pictures. It finds buttons by their label with `ui_find` |

## Rules

- **Files.** Inside, a line ends with `\n`. `ed_as_file` puts the text back into the bytes of the old file: lines that did not change keep their own line break, new ones get the kind most lines have. Before every save the file is read again; if somebody else changed it, nothing is written and the person chooses.
- **Nothing is lost.** Text that is not saved goes to a draft in the settings folder two seconds after typing, through the file thread. After a crash the file offers it. Loading the other version is a step that can be undone. A file has to be missing in two looks, a second apart, before the editor believes it.
- **Time.** Every tick's input is kept for 20 minutes, every 30 ticks the whole state, in a ring of 80 MB. So even states of the largest size reach back two minutes; those of the desk game, 20. Going to a tick loads the newest state before it and runs the inputs again, at most 8 ms per frame.
- **New code.** It drops the states after the current moment, because the old code made them, and keeps the inputs. So going forward plays the same input through the new code. Playing on drops the inputs too.
- **Errors.** `report` in `ed_play.c` takes the text out of the session, so the picture stays free, and shows it on the line, in Problems and in a bar. It moves the person to the line, but not while they are typing or dragging time.
- **The picture** is drawn first and the interface over it, with a hole. So menus and tips can lie on top. `gpu_resize` happens in `editor_frame`, never inside a GPU frame.
- **Rest.** `editor_rest` says for how long nothing will happen by itself. Anything new that moves or waits must be in it, or it will stand still until the mouse moves.

## Traps

- `ui_open`, `ui_focus` and `code_jump` use the names that are pushed at that moment. From a menu, set a flag (`ask_focus`, `focus_code`, `Tab.jump`) and act where the widget is drawn.
- `UI_DONE` of a field also comes when the mouse goes elsewhere. Dialogs ask `ed_pressed(e, UK_ENTER)`.
- `e->buffer`, `e->out` and `e->listing` are shared. Whatever calls `ed_read` or `ed_scripts` loses what was in them.
- Under the null backend `plat_remove` deletes for good and no system dialog opens, so tests leave nothing behind.

## Checks

`./check fast` runs the robot. A long monkey: `./build/engine_tests --filter=editor_monkey --editor_monkey=100000 --editor_seed=5`. Time of a frame: `./build/engine_bench --filter=editor`. Pictures: `./build/editor_shots <empty folder>`.
