# session (`src/desk`)

Joins desk, room and scripts into one game that can be stepped, undone, saved, replayed and drawn. Contract: `src/desk/desk.h`; the program around it: `app.h`. Order and numbers: `../work/005-world-in-lua.md`.

## Files

| File | Holds |
|---|---|
| `desk.c` | papers, stamps, the lens, in whole numbers |
| `session.c` | a tick, undo, saves, hashes, scenes, what the scripts' functions do |
| `actions.c` | from mouse, keys and sticks to `attack`, `dash`, a way to go and a point to aim at |
| `view.c` | desk, papers, `on_draw` and messages in 2D |
| `room.c` | a World as a `List3D`: things, joints, clips, lamps, camera, mood, sparks |
| `art.c` | the project's cooked models and images: loaded, found by name, loaded again |
| `clips.c` | `clips.txt` |
| `app.c` | window, frame loop, files, live reload, recording, the command line |

`app.c` and `art.c` see files and the clock, through `platform.h`. Nothing else here does.

## Rules worth knowing

- **A game has a room** when its main.lua gives `kinds` or a `scene`. A game without one behaves, hashes and saves as in v0.1 (`QGS1`); with one the save is `QGS2` and there are eight sections of hashes instead of six. The section "script state" also holds the actions that are waiting for the kinds.
- **Undo** is a copy of `World` before each tick. After an error the game stands still, shows file and line, and goes on when a good script is saved.
- **Input.** One bit of `keys` is one control, so replays do not know devices. A press between two ticks or during a freeze is told once, later. Space is the lens on a desk and the dash in a room. Aiming uses the camera without its shake. Whose hand it is, `KEY_PAD`, is no press: a tick with a press in it aims as the one who pressed. A stick rests up to 0.24 (left) and 0.265 (right) of its way, as XInput advises, and takes the aim from the mouse only beyond half.
- **The window opens with its first picture.** A graphics driver takes one to three seconds to wake up, and nothing of that is ours: `VkDevice` 0.6 to 2.2 s and the first swapchain 0.3 to 0.8 s on the PC here, all pipelines together 0.05 s. So the window is made hidden, and shown when two pictures are in it. The speakers and gamepads are opened after that.
- **`room_picture` needs no Session**: a World, the art and any camera. The picture may never reach the rules, so it may do what they may not. Clips stand in whole ticks; only places glide between ticks.
- **What is missing** is a pink box, and its name stands once in the log. A cooked model goes before a built-in shape of the same name.
- **Lamps.** The 32 whose light ends nearest to what the camera looks at. The last ones of them are dim, so that none goes out with a jump.
- **Sparks** are only the numbers of a burst. Where each spark is follows from them and the tick, so nothing is stepped, and nothing of it is saved. A burst belongs to its room and ends with it.
- **Order of drawing:** the room, `qge.flash`, papers if there are any, `on_draw`, messages. Above 2560 x 1440 pixels the room is drawn coarser, texts and papers are not.
- **draw3d takes memory only for a game with a room**: 0.57 GB instead of 0.32 for the program on this PC. A game that gets its first room while it runs has to be started again to be seen; the log says so.

## clips.txt

`[hero]`, then `run = 0.8`: how many seconds each animation lasts. The rules wait for the end of a clip, so its length is part of the game and must be the same where nobody ever cooked the model: in a replay, on a server that tests, on another PC. That is why it is a file of the project, next to main.lua, and belongs into Git.

- `qge run` writes it when a model says something else, before the first tick and after a new model was cooked. `qge replay` and `qge run --ticks` only read it. The editor will write it too when it opens a project (order 007).
- Lines of models that are not there stay. It is sorted, so Git shows small changes.
- A length for a model that is there is the model's: a change by hand is written over.
- A clip that is not in the file lasts half a second for the rules, and the log says so once.

## Traps

- Give `room_picture` the camera it is seen with. Sprites are turned towards it and lamps are chosen by it, so setting `list->camera` afterwards is wrong.
- Another text for `session_set_clips` is another game: begin a new part of a recording, as for new scripts.
- The colour of `fog` has a strength in its last two digits, and `draw3d` cannot do that yet: it is not looked at.
- The project's own sounds (`.qge/cooked/sounds`) are not loaded yet, only those of the engine.
