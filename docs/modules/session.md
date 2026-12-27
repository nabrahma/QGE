# session (`src/session`)

Joins desk, room and scripts into one game that can be stepped, undone, saved, replayed and drawn. Contract: `src/session/session.h`; the program around it: `app.h`. Order and numbers: `../work/005-world-in-lua.md`.

## Files

| File | Holds |
|---|---|
| `src/desk/desk.c` | a module of its own below this one: papers, prints of stamps, what is in the hand, the lens, in whole numbers. The numbers of papers go up to 65,535 and then begin again with those that are free |
| `session.c` | a tick, undo, saves, hashes, scenes, what the scripts' functions do |
| `actions.c` | from mouse, keys and sticks to `attack`, `dash`, a way to go and a point to aim at |
| `view.c` | desk, papers, `on_draw` and messages in 2D |
| `pictures.c` | the images of a project for papers and `qge.draw_image`, all in one texture |
| `trails.c` | what swung blades and fast shots leave in the air |
| `room.c` | a World as a `List3D`: things, joints, clips, lamps, camera, mood, sparks |
| `art.c` | the project's cooked models and images: loaded, found by name, loaded again |
| `slips.c` | mistakes in a finished game: which click is dropped, and what the log hears |
| `sounds.c` | the project's sounds, and what a session wants to be heard: see `sound.md` |
| `clips.c` | `clips.txt` |
| `words.c` | the game in another language |
| `letters.c` | Chinese and Japanese letters of a project |
| `pace.c` | even time, and fewer pixels on a slow card |
| `splash.c` | the small window while the graphics card wakes up |
| `inner.h`, `room.h` | private: what these files share |
| `app.c` | window, frame loop, files, live reload, recording, the command line |

`app.c`, `art.c`, `pictures.c`, `sounds.c`, `letters.c` and `splash.c` see files or the clock, through `platform.h`. Nothing else here does.

## Rules worth knowing

- **A game has a room** when its main.lua gives `kinds` or a `scene`. A game without one behaves, hashes and saves as in v0.1 (`QGS1`); with one the save is `QGS2` and there are eight sections of hashes instead of six. The section "script state" also holds the actions that are waiting for the kinds.
- **A save outlives its version** (order 019). In front: the magic, the lengths of the parts and the waiting actions, as ever. Then the desk, the world (`world.md` says how it names its properties) and the script's part (`script.md`). That one holds marks, a hash of each of the three: one bit that a disk lost would be another number or another name in `state`, and the game would stop at it for ever. So a save with a damaged desk or script is refused, and whoever keeps an older one takes that; a damaged world is a room that begins anew. `load` takes any bytes; when it says no nothing has changed, not even a sound that waits, because it keeps everything aside as a tick does, and `on_load` and `on_spawn` can reach all of it.
- **`state` never goes with a room.** When the world of a save cannot be read, the script gets an empty world and enters the room of the save again, by its name; when that name is gone, or `on_spawn` fails there, or the save is too old to know it, the first one. A room of the save that is no longer in the game counts as gone although its world can be read. `session_load_note` has a sentence for the player then, and the log one for whoever makes the game. A game that had no room when it was saved and has one now, or the other way round, refuses the save.
- **Starting over** (`session_start_over`) is `session_start` with the old `state.kept`. The number of the room goes on instead of beginning at 0, so that things in `kept` are gone and are not somebody else in the new game.
- **`tests/saves/`** holds files that older versions wrote, with the game that wrote them. They stay as they are. When the bytes of a save change: `engine_tests --filter=session_save_files_are_written --write=4` makes the next pair, and `session_reads_the_files_of_every_version` reads all.
- **Undo** is a copy of `World` before each tick. After an error the game stands still, shows file and line, and goes on when a good script is saved.
- **Input.** One bit of `keys` is one control, so replays do not know devices. A press between two ticks or during a freeze is told once, later. Space is the lens on a desk and the dash in a room; `qge.close_lens` keeps it closed until the key goes down anew, and that is a bit of the desk's state (`lens_shut`) that no other game has in its saves. Aiming uses the camera without its shake. Whose hand it is, `KEY_PAD`, is no press: a tick with a press in it aims as the one who pressed. A stick rests up to 0.24 (left) and 0.265 (right) of its way, as XInput advises, and takes the aim from the mouse only beyond half.
- **The window opens with its first picture.** A graphics driver takes one to three seconds to wake up, and nothing of that is ours: `VkDevice` 0.6 to 2.2 s and the first swapchain 0.3 to 0.8 s on the PC here, all pipelines together 0.05 s. So the window is made hidden, and shown when two pictures are in it. The speakers and gamepads are opened after that.
- **The clock.** `sim_clock_add` takes the time of a picture, `sim_clock_tick(&clock, session_pace(s))` says as often as a tick is due. The speed is asked before every tick, for `qge.slow` changes it from one to the next. `app_tick` does it for the program and `ed_play_frame` for the editor, which has multiplied the time with its own speed before. Whoever steps without a clock (`qge play`, replays) never notices slow time.
- **`session_start_in`** begins the game in another room than `game.scene`, everything else is the same. The editor uses it for F5 on the scene that is open. A replay does not know it: `qge run` always begins in the room of main.lua.
- **`room_picture` needs no Session**: a World, the art and any camera. The picture may never reach the rules, so it may do what they may not. Between two ticks it asks `world_place`, which says what glides.
- **Other languages** (`words.c`). `words_of` stands wherever letters are drawn, in `view.c`, and nowhere else: `state`, `expect drawn` and saves hold what the script wrote. First the whole text, then a shape with holes (`Day {}`; a hole never takes a whole line), then line by line without the spaces around each. What comes out is good until the fourth call after it.
- **Even time and fewer pixels** (`pace.c`). Only numbers, so `pace_test.c` can play any screen. `App.busy_ns` counts the rules and the drawing without any waiting; without that a slow card looks like a slow processor.
- **Rumble** (`session_rumble`) is the shake of the camera as a number from 0 to 1, for `plat_rumble` in every loop with a window.
- **What is missing** is a pink box, and its name stands once in the log. A cooked model goes before a built-in shape of the same name.
- **Marks** are added after everything else: first the soft spots under figures, then the marks of things. Both share the 256 of `draw3d`, and in a crowd spots are left out before a mark is. The angle comes from the world, only on a joint from the pose. A line has an edge of 6 cm, the others the one of `mark_width`.
- **Fading** is `Place.shown`, smoothed between two ticks like a place. It is multiplied into the model, the sprite, the lamp, the mark and the spot. A model below half throws no shadow, that is how `draw3d` does it. A burst of sparks does not belong to its thing: `qge.sparks { at = ... }` gives it as much as is left of the thing in that moment, and then it burns out by itself.
- **`room_box`** says that a thing with nothing but a mark has no picture. The editor then makes a box around the mark by itself (`box_of` in `ed_view.c`).
- **Texts in the middle.** `DrawCommand.align` says what of a text is at x. `draw_lines` in `view.c` gives every line its own beginning, `can_be_seen` in `session.c` uses the widest one, both through `aligned()`.
- **Lamps.** The 32 whose light ends nearest to what the camera looks at. The last ones of them are dim, so that none goes out with a jump.
- **Stamps belong to the game.** `game.stamps` is read by `script_docs.c` into `DocSet.stamps`; the desk only knows their numbers. The number comes from the name, so a stamp keeps its prints when others are added or renamed around it; "connect" and "refuse" are 1 and 2, as in the saves of v0.1. `DeskState.tool` is the one in the hand and 0 is none. A game without stamps has none in its hand and none can be printed. Whose stamp is gone from main.lua after a reload shows its old prints as a dark frame with a question mark.
- **Three layers on a desk:** `on_draw_under`, the papers, `on_draw`. `Session.under_count` says how many of the drawn things lie under the papers.
- **The left hand.** For a game with `on_click`, `on_drop` or areas the desk keeps a `Press` from the moment the button goes down: where, on which paper, and whether the hand went farther than 6 units. When it ends it is either a click or a drop, never both, and it is told after `on_stamp` and before `on_tick`. What `on_stamp` took off the desk is not told any more. In every other game the `Press` stays zero, and then it is neither saved nor hashed: `lens_on` has a second bit when there is one.
- **Areas** (`game.desk.areas`). A paper takes its size from the area its middle lies in, in the hand from the area of the hand: a sheet that shrinks draws its middle towards the hand, and would jump back and forth at the edge. The size is a whole share of 256. `Paper.x`, `grab_x` and places on a document stay in full size; `desk_share`, `desk_grab` and `desk_to_paper` are the only places that know about it, and picture, hit test, stamp and lens all ask them.
- **Documents are followed like scripts.** `app.c` lists `*.lua`, `things/*.lua` and `documents/*.doc`, reads at most 16 files at the same time, and hands all of them over together. `app_list_game` is the list; the editor uses it too, for its own way of loading.
- **A sheet** is drawn from its `DocDef`: colour, corners, then its items in the order of the file. Its edge is a darker shade of its colour. A box and a line are rectangles, a slanted line is a turned one. The colours and corners that nobody names are those of v0.1, byte for byte in every picture.
- **Images on a desk.** `pictures.c` loads all of `.qge/cooked/images` into one texture of at most 4096 x 4096 when a game first wants one: a document, a stamp or the desk has a picture, or a script names `draw_image` or `set_picture`. So the desk stays one draw, and the lens a second. Each image is in there up to six times, each half as large as the one before, and `pictures_find` takes the smallest that has a texel for every pixel: a photo on a paper that lies small does not flicker. When all of them together are too large, the largest go without their full size, and the log says so. They are loaded anew when a file changes. What is missing is a pink box with its name, once in the log.
- **Pages and pictures in a save.** The page of a paper is in the upper four bits of its flags, the page of a print in those of its ink number, and `qge.set_picture` lies among the texts of the fields under a key of its own. So a desk without them has the same bytes as before order 013, and old saves and replays still load.
- **What is state:** papers, `state`, things, actions that wait, and which music plays with its volume and fade. **What is not:** where in its piece the music is, sounds, sparks, everything of the picture. `sound.md` has the table for sounds.
- **`qge.to_screen`** uses the camera of the very picture that `on_draw` belongs to: `session_draw` notes its size, its place on the screen and how far between two ticks it is (`Session.picture`), and `session_draw_room` has to be called with the same numbers. With a thing it takes the place where the picture shows the thing; `me.x` in `on_draw` is still that of the last tick. A thing in somebody's hand counts from the holder's place, not from the hand: only the picture knows the pose. The answer is whole units of the canvas, so at 4K a bar may be one pixel off.
- **`qge.view` and `qge.key`** are answers for pictures only, like `qge.to_screen`: how far the picture goes, and what is printed on a key. `Session.pad` says whose hand the last tick heard; it is not saved. The keys come from `plat_binding`, so a hint in a finished game follows what the player chose on the pause screen.
- **Pixel art.** `art.c` reads `images = square` from the `project.qge` that belongs to `.qge/cooked`, also when it changes, and tells `draw3d_square`. The editor's rooms get it by the same way.
- **Sparks** are only the numbers of a burst. Where each spark is follows from them and the tick, so nothing is stepped, and nothing of it is saved. A burst belongs to its room and ends with it.
- **A spark may turn into sparks** (`into`), where it ends or where it meets the ground. That is a formula too: the end of its way is solved for, and the small ones get dice of their own from the number of the burst and of the spark. One step deep and no more, or one line in a script could ask for a million.
- **Trails** are kept from tick to tick, 32 at once and one second long. They are for the picture only: not saved, not hashed, and after a tick was taken back they show what is left of it. What swings, a blade or what hangs on a joint, is asked four times in a tick, the way pictures between two ticks show it, because a heavy blow goes round in three ticks. `session_shows_with` says before the first tick where joints are to be asked, so `qge shot` has the same bands as the window.
- **Order of drawing:** the room, `qge.flash`, `on_draw_under`, papers if there are any, `on_draw`, messages. Above 2560 x 1440 pixels the room is drawn coarser, texts and papers are not.
- **draw3d takes memory only for a game with a room**: 0.57 GB instead of 0.32 for the program on this PC. A game that gets its first room while it runs has to be started again to be seen; the log says so.
- **A finished game keeps no memory for changes.** Its files lie in the program (`pack:/`), so `art.c` takes nothing for the watcher there. In the workshop that is four times the largest image.

## clips.txt

`[hero]`, then `run = 0.8`: how many seconds each animation lasts. The rules wait for the end of a clip, so its length is part of the game and must be the same where nobody ever cooked the model: in a replay, on a server that tests, on another PC. That is why it is a file of the project, next to main.lua, and belongs into Git.

- `qge run` writes it when a model says something else, before the first tick and after a new model was cooked. `qge replay` and `qge run --ticks` only read it. The editor writes it too, half a second after models came in: when it opens a project and when something was cooked.
- Lines of models that are not there stay. It is sorted, so Git shows small changes.
- A length for a model that is there is the model's: a change by hand is written over.
- A clip that is not in the file lasts half a second for the rules, and the log says so once.

## Traps

- Give `room_picture` the camera it is seen with. Sprites are turned towards it and lamps are chosen by it, so setting `list->camera` afterwards is wrong.
- Another text for `session_set_clips` is another game: begin a new part of a recording, as for new scripts.
- `on_draw` draws at most 1,024 things and 8 KB of text in a picture. The log says once when it is more, and the rest is missing.
- A file that grew beyond the memory for changes does not come in while the game runs. The log names it, for sounds as for models and images.
