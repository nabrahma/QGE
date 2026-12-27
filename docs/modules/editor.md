# M15 `editor`

The program one works in: projects, code, the running game and its past. `qge edit [folder]`, or `edit.cmd` with a double click. Drawn with `src/ui`; one struct, `Editor` in `ed.h`, holds everything.

| File | Its part |
|---|---|
| `editor.c` | The window: what is where, bars, messages, palette, dialogs, settings, the loop of the program. `COMMANDS` is one table for the shortcuts, the palette and the page of keys |
| `ed_start.c` | The list of projects, the dialog for a new one |
| `ed_files.c` | The project's folder: the tree, creating, renaming, deleting, what changed on disk, the dialog of earlier versions |
| `ed_keep.c` | Nothing disappears: the door into the files, the way out for a text, earlier versions, drafts, the trash |
| `ed_code.c` | Tabs, loading and saving, finding, mistakes, help from `kit/api/qge.lua` |
| `ed_play.c` | The running `Session`, the timeline with the code of every moment, the state as a tree |
| `ed_room.c` | What draws rooms, for the game and for the Scene screen: `draw3d`, the project's models and images, `clips.txt` |
| `ed_scene.c` | A scene as a room: text to `World` and back, undo, the tree, copying as text, what kinds give |
| `ed_view.c` | The picture of a scene: camera, choosing, moving, the lines for what cannot be seen |
| `ed_handles.c` | The arrows, the ring and the cubes: where they are, which one the mouse is on, what dragging them means |
| `ed_change.c` | Adding, copying, deleting, renaming, hanging, a file that is carried into the room. One function is one step of undo |
| `ed_inspect.c` | The values on the right, made from `THING_TABLE` and `SCENE_TABLE`, and for a document from the tables in `DOC_BLOCK` |
| `ed_paper.c` | A document: its text as the sheet, trying and writing a change, choosing, adding, copying, the order, pages |
| `ed_sheet.c` | The Document screen: the picture of the paper, tools, handles, steps and guides, typing in place, rulers, the lens |
| `ed_layers.c` | The list of what is on the page, the pages as small sheets, the menu of the right button, the buttons that line things up |
| `ed_small.c` | Small pictures of models, images and kinds, for lists |
| `ed_assets.c` | Looks at `assets/`, starts `qge cook`, holds the sounds of the project |
| `robot.h` | Mouse and keyboard for tests and pictures. It finds buttons by their label with `ui_find` |

## Rules

- **One door.** `ed_write` is the only function that writes a file of the project. It reads the disk first. If that is not what the tab saw last, it writes nothing and returns a `Trouble`: changed, too large, locked, gone, no folder. Only "gone" allows writing without a question, and a file is gone only when its folder can be listed and it is missing in two looks, a second apart. After an answer the caller passes the hash of the version the person was asked about, not a permission for everything.
- **One way out.** Before a text leaves a tab (close, reload, "Load the other", "Do not save") call `ed_let_go`. True: the text is on the disk or among the earlier versions. False: it could go nowhere, so it has to stay.
- **Earlier versions.** `<project>/.qge/history/<path>/<number> <time> <hash>`, the newest 20 of a file, 20 MB for a project together with everything in the settings' `history/`. If that cannot be written, `history/` in the settings folder takes them. The menu of a file has "Earlier versions...".
- **The graphics card is lost** (`editor_card`, once in a frame): everything that is not saved is a draft in the same frame (`ed_keep_all`). When the card stays away for a second the editor closes, the drafts stay, and a box of the system says what happened and that the work is safe. Nobody was asked about saving, so no file changes, and the next start offers the drafts.
- **Drafts.** Text that is not saved goes to `drafts/<random>.txt` in the settings folder two seconds after typing, through the file thread. Its first two lines are the project and the path. A draft that no tab wrote waits until the person answers for that file, or its text is in the file. Every start opens each file that has one. "Forget it" moves it to the earlier versions. Beside it lies `<random>.lock` (`plat_lock`), held by the editor that writes it: a draft that is locked belongs to another window that is open, and is not offered. A program that dies loses its lock.
- **Deleting** goes to the recycle bin on Windows, and on a drive without one Windows asks before it deletes for good. On Linux the file is renamed into `.qge/trash`; a link goes as a link. Text that is not saved and cannot be saved refuses to be deleted.
- **The file stays the file.** `plat_write_file` refuses one that is for reading only, writes through a link into the file behind it, and keeps the rights (Linux; Windows refuses the first by itself).
- **A question takes the keyboard.** Whoever sets `Editor.ask` calls `ui_unfocus` first, or the letters go into the text behind it.
- **Line breaks.** Inside, a line ends with `\n`. `ed_as_file` puts the text back into the bytes of the old file: lines that did not change keep their own line break, new ones get the kind most lines have. A tab remembers that kind (`ends`) for a file that is gone.
- **Time.** Every tick's input is kept for 20 minutes, every 30 ticks the whole state, in a ring of 80 MB. So even states of the largest size reach back two minutes; those of the desk game, 20. Going to a tick loads the newest state before it and runs the inputs again, at most 8 ms per frame.
- **New code.** A tick has one world. Each reload starts an epoch that keeps its scripts, up to 64 or 8 MB, then the oldest goes together with its time. Going back runs a tick with the scripts that made it. Going forward past a reload loads the newer ones there. Playing on from an older epoch loads the newest code at that moment, as if it had been saved then, and what came after is dropped.
- **Errors.** `report` in `ed_play.c` takes the text out of the session, so the picture stays free, and shows it on the line, in Problems and in a bar. It moves the person to the line, but not while they are typing or dragging time.
- **The picture** is drawn first and the interface over it, with a hole. So menus and tips can lie on top. `gpu_resize` happens in `editor_frame`, never inside a GPU frame.
- **Rest.** `editor_rest` says for how long nothing will happen by itself. Anything new that moves or waits must be in it, or it will stand still until the mouse moves.

## Rooms seen from the side

`ed_side` asks whether the open scene is one. Then the camera looks from the front, grid, numbers, shapes and lamps lie on the wall, things move over x and y (arrow keys too, page up and down change `z`), and the ring changes `roll`. `ed_land.c` is the brush (`B`): digits choose what it paints, `[` and `]` its size, Ctrl takes away. Painting beside the land makes the land larger, and what is new there continues the rock that was at the edge. A stroke is one step of undo. A new scene beside a side room lies right of it in the world, so that `rooms.lua` finds it.

## Scenes

- **The text is the truth, the `World` is a view of it** (decision 7). `ed_scene_begin`, any calls of `world.h` on `e->scene.world`, `ed_scene_done(e, "moved %s", name)`. The last one writes the world as text, puts only the lines that changed into the document as one edit (`scene_change` in `src/world`), says in the last line what was done, and reads the room again from it, also when the text came out equal: a value that was reset has lost what its kind says. So drafts, earlier versions, saving, questions, undo and the way back to the first byte are those of every other text, and a room can never say something else than its file. `ed_scene_cancel` reads the room again without a change. No code outside this pair may change the world.
- **While something is dragged** the world is ahead of the text. `Move` and `editing` say so. Whatever takes the screen away in that moment (another tab, a file that changed, Play, Esc) first ends it with `ed_grab_back`, `ed_carry_back` or the last value of the inspector.
- **Undo** steps carry who was chosen before and after, in `SceneTab.changes`. The journal of a scene is 37 MB, that keeps 32 MB of steps.
- **A room or a text.** One tab, two views: `as_text` says which. The tree, the inspector and the picture need the room; a scene with a mistake has none, shows its line and offers "Open as text". The list of problems gets it when the file is opened, and 0.35 s after a change.
- **What stands where.** Handles and lines work in the room, `at` is measured from the parent: `ed_grab` keeps the place in the room of everything that moves and turns it back with `ed_place_in`. A thing moves with its parent, so a child of a chosen thing is left out of `Move.ids`. Every frame of a drag starts from where the things stood when it began, so nothing adds up and Esc has a way back.
- **Steps** (0.25 m, 15 degrees, N or the magnet; Ctrl held: none) are places on the grid of the room, not distances: the thing that is held lands on the grid, the others go as far as it does. Scaling one thing goes by its size in metres, several go by tenths. Without steps numbers are rounded to millimetres, for a person reads the file.
- **The mouse in the picture** is in one state, `Hand`. Who is chosen already stays chosen until the button comes up: it may be a drag, or a click for the one behind. A large flat thing (`is_floor`) is not dragged with the click that chooses it, so that a box can begin on it.
- **Kinds.** The scripts of the project are loaded into `e->scene.script` and never started. `script_kinds` gives the properties, `script_look` the kind's own numbers, switches and texts (`ed_kind_field`). With a mistake in the scripts the last good ones stay.
- **Names.** Scripts find a thing by its name, and only the first one of a name. So whatever comes new into a room, by the menu, a file, a copy, or because its `kind` was changed, goes through `ed_own_name` after `ed_give_kinds`: a kind may give a name, too. A second "Hero" becomes "Hero 2", and the last line says why. Somebody who types a name twice is only told. A text written by hand is not looked at.
- **The inspector.** Three ways to look: bright is given in the file, dim comes from the kind or is usual, "mixed" differs among the chosen ones. What was typed goes to all of them; of three numbers only the one that was typed. Everything is applied at the end of the frame (`Edit`), because the room is read anew by it. A thing of a kind shows its own fields directly under Place ("Values of hero"), then its lamp and its picture; what its kind decides (Body, Movement, Animation, Mark) is folded with a note such as "circle, solid". For others the own fields stand last. A number that cannot be taken says why (`ui_refused`).
- **Marks** (`SIGN_...` on the ground) are clicked where one sees them, also between the arms of an arc: `mark_hit`. `box_of` makes the frame around one, because `room_box` says that it has no picture.
- **What must be seen on every floor** has a darker, wider line below it (`line_on`), numbers and hints stand on a chip. White is a solid body, brass is what is chosen, red, green and blue are only x, y and z. One of several that is chosen is brass (`choice`), a switch that is on is grey.
- **The way back is on the screen:** undo and redo beside the project's name with what they would do in their tip (`ed_next_undo`), "Back to free view" in the two fixed views. The hint about the mouse goes for good when two of its three ways were used (`looked` in `editor.txt`).
- **Messages** are open or closed for the Scene screen and for the others apart (`ed_bottom`).
- **The smallest window** (800 x 460 units): when both bars over the picture have no room beside each other, the left one goes without words.
- **Files into the room.** A row in Files starts `ui_drag(DRAG_FILE, ...)`. `ed_carry` puts the thing into the world without a step and moves it along; letting go is the step, Esc and leaving the picture take it away. Therefore a `.lua` in Files opens on the Scene screen when the button comes up, not when it goes down.
- **F5** plays the scene that is open, as it stands there, saved or not. When it runs already, F5 only goes to the game; when the room is another one than at the start, it starts anew. Ctrl+F5 begins again where the game began. On the other screens F5 is as before, with `game.scene`. A change in the Scene screen never touches the running game.
- **`assets/`.** Every 1.5 s somebody asks for the file times, three folders and 32 files at once, never waiting. Two equal looks after a change start `qge cook`, one at a time. When another program cooks, it is tried again after 10 s.
- **Seen and meant.** What hangs on a leaning thing leans along in the picture, and the rules keep it upright. Handles, frames, nudging and hanging go by what is seen (`room_space`, `ed_seen_at`, `ed_at_for`), the file keeps `at`.
- **Lines** are 8,192 for the whole picture. `lines_of_frame` and `lamps` give each thing fewer when hundreds are chosen.
- **Rest.** Clips that play, a camera on its way and small pictures that are still missing keep the window awake. A still room asks for no new picture.
- **One program at a time.** The cook tool and the export share `plat_run`. Whoever wants it waits until the other has ended, and only the one that started it asks `plat_run_poll` for its end.

## Documents

- **The text is the truth here, too, and nothing is ever ahead of a text.** A change is a list of `DocChange` (`ed_paper_new`, `ed_paper_set` or `ed_paper_change`). `ed_paper_try` writes them into a copy of the text and reads the copy: sheet, list and inspector show that. `ed_paper_done(e, "moved %s", name)` makes the copy the text, as one step of undo; `ed_paper_back` throws it away. Every try starts from the text in the tab, so a drag never adds up. What the rules of a document forbid is refused by its reader, with the words of `qge check`.
- **Blocks are numbers** in the order of the file, `[paper]` is 0. They change with every change of the order, so nobody keeps one longer than a frame except `PaperTab.chosen`, which whoever moves blocks has to repair. The heading `[page]` of a page can be chosen, alone, for its colour and picture.
- **The first page may have no heading.** Then a `[page]` that is put in front would become the first side: `keep_first_page`, `ed_page_add` and `ed_page_move` write one when it is needed.
- **The sheet is drawn by the code of the game** (`sheet_draw` in `src/session/view.c`), from a `DocSet` and a `DeskState` of its own with the examples in the fields. Helpers (frames, names, red for what does not fit, the grid) are the interface's and lie on top; G and the lens hide them.
- **Whole units.** The mouse becomes a place of the paper in `paper_x` and `paper_y` and nowhere else.
- **Steps:** first the edges and middles of other things within 6 units of the interface, edges to edges and middles to middles, with a thin line; else the grid of 10. Ctrl held: none.
- **A large thing**, or one that is only a frame, is hit where nothing else is, so a box can be drawn around things and they stay easy to take. A second click at the same place takes the one behind.
- **`ed_settle` ends what a hand has begun**: typing, a value that is being pulled, a drag. Whoever leaves the tab, saves, plays, closes or reads its text calls it first. A name may be wrong while one types; Enter refuses it.
- **Typing in place** uses `ui_typing` with `text_places` for the caret, and every letter is a try. A text keeps Enter as a new line, which is `\n` in the file; a backslash is `\\`. A new text that stays empty was not meant, an old one that becomes empty goes away.
- **Copies** are blocks as they stand in a file. Other words in the clipboard become a text. Fields and pictures get a name of their own (`own_name`), regions may share one.
- **Images** are loaded while the Document screen is to be seen (`ed_room_frame`). One that is dragged from Files is on the paper before the button comes up, as a try.

## Traps

- `ui_open`, `ui_focus` and `code_jump` use the names that are pushed at that moment. From a menu, set a flag (`ask_focus`, `focus_code`, `Tab.jump`) and act where the widget is drawn.
- `UI_DONE` of a field also comes when the mouse goes elsewhere. Dialogs ask `ed_pressed(e, UK_ENTER)`.
- `e->buffer`, `e->out` and `e->listing` are shared. Whatever calls `ed_read`, `ed_disk`, `ed_write`, `ed_let_go` or `ed_scripts` loses what was in them.
- Saving may jump to a mistake in another file and change `e->tab`. A question remembers the path it is about (`then_path`), never "the current tab".
- Under the null backend there is no recycle bin and no system dialog, so tests leave nothing behind.
- In a robot, draw one random number per statement. C does not say which argument of a call is worked out first, and gcc and clang differ.

## Checks

`./check fast` runs the robot. A long monkey: `./build/engine_tests --filter=editor_monkey --editor_monkey=100000 --editor_seed=5`. `editor_nothing_disappears` numbers every line it writes and looks for each number after every step, in tabs, files, versions, drafts and trash; run it long after a change to `ed_keep.c`: `--filter=nothing_disappears --editor_steps=2500 --editor_seed=5`. For papers: `--filter=sheet_monkey --sheet_monkey=20000 --sheet_seed=2`, and `sheet_every_value_in_the_inspector`, which needs nothing for a new property. `sheet_the_slip_of_the_desk_game` lays out `samples/switchboard/documents/slip.doc` with the mouse, to the last byte. For rooms: `--filter=scene_monkey --scene_monkey=20000 --scene_seed=2`: after every undo it compares the hash of the world with that of before, and after every step the room with its text; when they differ it prints the thing and the property. `scene_there_and_back` does the same for each property that was changed and put back in one step. `scene_the_first_room_of_a_beginner` is the shortest whole story: a new project, a room, F5, walk. `scene_a_whole_room_by_hand` builds 40 things with every tool and goes all the way back. Time of a frame: `./build/engine_bench --filter=editor`; `editor_bench_scene` is a room with 1,000 things. `scene_a_new_model_goes_into_the_room` puts a real `.glb` into `assets/`, waits for the cook, drags it and plays. `scene_every_value_in_the_inspector` changes each property of both tables with mouse and keys and reads it in the file, so a new property needs nothing but its line in the table. Pictures: `./build/editor_shots <empty folder>`; with `4` behind the folder only the Scene screen, 21 states in four sizes, 6 s, with `5` only the Document screen, 15 states. They are `.ppm`.
