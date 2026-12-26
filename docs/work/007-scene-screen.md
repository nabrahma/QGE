# 007: The Scene screen

**Owner:** tools-programmer. **Module:** M20, `src/editor`. **State:** built 2026-12-25, waits for review and for a real mouse. **Needs:** 001, 002, 003, 005, all merged.

## Goal
Somebody who has never written a line opens a project, presses F1, drags a floor, four walls, a hero and three imps into an empty room, sets the light, presses F5 and walks around in it. Everything can be undone, and the file is one that a person would have written.

## In

**Scenes are tabs.** `scenes/*.scene` opens in the Scene screen, from Files, Ctrl+P and the menu "New scene". They have the same dot for "not saved", the same drafts, earlier versions and questions as code: `ed_write` and `ed_let_go` are the only ways out here too. A scene with a mistake shows the line and a button "Open as text". The same file can be edited in Code; one of the two is always the owner, the other one follows, and unsaved changes are never lost between them.

**The room in the middle.** Drawn by the same code as the game, with `alpha` 1, clips at rest or playing (a button). Right mouse button: look around, with WASD, Q and E to fly. Middle: push the picture. Wheel: nearer, to the point under the cursor. F: the chosen thing fills the picture. Alt and left: around the chosen thing. Buttons for "from above" and "as the game sees it" (the scene's own camera, with the frame of 16:9). A grid on the ground, metres written at the edge, origin marked. Lines for what cannot be seen: shape on the ground (solid, sensor and low in their own colours), reach of a lamp, sun direction, the camera of the scene. A switch turns them off.

**Choosing.** Click with `list3d_hit`; things without a picture by their shape on the ground or a small icon. Clicking again at the same spot goes to the one behind it. Shift adds, a box dragged from nothing chooses what it covers. A child is chosen by itself; double click takes its topmost parent.

**Moving.** W, E, R: move, turn, scale. Handles that keep their size on the screen: three arrows and the ground plane; one ring for `turn`; three cubes and the middle one. Dragging the thing itself moves it on the ground. Snap is on: 0.25 m and 15 degrees, Ctrl switches it off while held, and the numbers can be changed. While dragging, the change stands next to the cursor ("x +1.25"). Esc puts everything back. Several things move around their common middle. Arrow keys move by one snap.

**Things on the left.** The tree by parents, with an icon for what it is (figure, wall, lamp, sprite, empty), an eye for `hidden`, a filter. Dragging onto another thing hangs it there and it stays where it is; between two changes nothing, because order is by id. F2 renames, Delete removes, Ctrl+D copies, Ctrl+C and Ctrl+V also between scenes, as text in the file's own format.

**Adding.** A button "+" and Shift+A: box, sphere, cylinder, plane, wall, sprite, lamp, empty, and each kind of the game (read from `main.lua`'s kinds in the running or last loaded session; when there is none, from the names used in the scenes). It appears where the picture looks at the ground. Dragging a model, an image or a kind's `.lua` file from Files into the room puts it under the cursor, with a shadow of it while dragging.

**The inspector on the right.** Made from `THING_TABLE`, and from `SCENE_TABLE` when nothing is chosen. Groups that fold, the help sentence as a tip, the right widget for every `PropKind`: number to drag, three numbers, switch, colour with a wheel or field and its hex, choice, asset with a small list and a search. A value that was given is bright, one that comes from the kind or the default is dim; a click on its name's menu resets it. Several chosen things show what is equal and "mixed" otherwise, and a change goes to all. Own fields below, with add and remove. At most seven groups are open at first; the rest is one click away.

**Undo.** Decision 7: what changed between two worlds, not commands. One drag is one step, one word typed in a field is one step. The choice comes back with it. At least 500 steps or 32 MB, whatever is less; old ones go first. Undoing everything gives the file byte for byte.

**Play.** F5 plays the scene that is open (not only the first one of the project). It needs `session_set_scene` for all scenes, unsaved ones too, and `SESSION_SAVE_BYTES` in place of `PLAY_SAVE_BYTES` in `ed_play.c`. While it plays, a change in the Scene screen does not touch the running game; "Restart" takes it over. While paused, clicking a thing in the Game picture shows its values in State.

## Out
Documents (008), exporting, terrain, painting of ground, curves, prefabs (a kind is one), editing materials or animations, several rooms at once.

## Interfaces
`src/editor/ed_scene.c`, `ed_inspect.c`, and what they need in `ed.h`. The picture comes from `room_art_open`, `room_art_update`, `room_picture` and `room_camera` in `desk.h`, which need no Session; the id in `List3D` is that of the thing. Lengths of animations stand in `<project>/clips.txt`: the editor brings it up to date when it opens a project and when a model was imported, by the same function as `qge run`. New widgets go to `src/ui` with a test: a colour field and a list with small pictures. The world is changed through `world.h` only. If a function is missing there, say so in the report before adding it.

## Gate
- `./check fast`, `_gcc`, `_sanitizers`, `_fuzz`.
- A robot builds a room of 40 things with every tool, saves, opens it again, undoes everything: byte for byte the first file. A monkey does 20,000 random actions with saves, undo, redo, Play and files that change on disk; no text or thing is ever lost, and after each undo the hash of the world is that of before.
- Every property of both tables can be changed in the inspector, and the file says it.
- A room with 1,000 things: a frame of the editor under 8 ms on this PC, a drag under 4 ms of our own work per frame.
- Pictures at 1280x720, 1920x1080 and 2560x1440: an empty room, a full one, three things chosen, the inspector of a lamp, a mistake in the file. Look at them, and improve what looks weak. Then the real window once, with a real mouse.
- `docs/modules/editor.md` has a part on scenes; `docs/features.json` says what is proved.

## Traps
- `World` is about 2 MB: keep one for the scene and one from before the change, and store differences only.
- `scene_write` gives back remarks and unknown sections. Ids never change, or Lua's `qge.find` and parents break.
- `at` is measured from the parent. The handles work in the room and have to be turned back.
- Pressing W while the right button is down flies; otherwise it is the tool. A running game and a text field get all keys first.
- `editor_rest`: a moving camera and playing clips keep the window awake, a still room must not.
- The picture is drawn first, the interface over it with a hole, see `docs/modules/editor.md`.
- Under the null backend nothing is drawn, but choosing has to work, or the robot tests nothing.

---

## Report
Two builders in turn. The first one built all four steps and most of the tests. The second one merged them with `main`, went through the gate, looked at the pictures, repaired what was wrong and wrote this.

### What there is

Scenes open as rooms in tabs, beside code and with the same drafts, questions, versions and undo. One looks around, chooses, moves, turns and scales with the mouse, by arrow keys and by number; adds shapes, lamps, sprites and the kinds of the game; hangs things on each other; copies between scenes; sets the light, the air and the camera of the room. The inspector is made from the two tables of the world and also shows a kind's own numbers. Files are dragged into the room, new files in `assets/` make themselves ready. F5 plays the room that is open, saved or not. `docs/modules/editor.md`, part "Scenes", says how it works inside.

### Five things to try first

In a new project made from "Room game".

1. **A room from nothing.** The menu "New scene", then Shift+A: Floor, four times Wall, hero, three times imp. Drag them, W, E and R for the three tools. Does it land where the eye expects it with the steps of 0.25 m, and is Ctrl (no steps) found?
2. **Drag `imp.lua` from Files into the room,** and a model (`.glb`) that you have put into `assets/`. Let one go, and take one back with Esc.
3. **One slow, big imp.** Click an imp, type 1 at `speed` under "Own fields", where the kind says 3, and make it larger with R. Then Alt+Backspace in the field of `speed`: 3 again. Does bright and dim say clearly enough what was given and what comes from the kind?
4. **F5 in the open room without saving.** Walk, pause, click an imp in the Game picture and read its values in State. Back on the Scene screen move a wall: the running game does not notice, "Playing" becomes "Play" again, and the next F5 begins in the new room.
5. **Ctrl+Z until nothing is left,** then Ctrl+Y all the way. Open the scene as text (the `<>` at the top right) and see whether a person would have written it so.

### Decided on the way

- **The text of a scene is the truth, the world a view of it.** That changes decision 7 and is written there. A room cannot say anything else than its file, and a scene has all the safety that code has.
- **Steps are places on the grid of the room,** not distances: what is held lands on the grid, the others go as far as it does.
- **A large flat thing is not dragged with the click that chooses it,** or nobody could begin a box on the floor.
- **A `.lua` in Files opens when the button comes up** while the Scene screen is open, because it may be on its way into the room.
- **In the smallest window** the bar of tools goes without words, and long numbers get smaller letters.

### What changed in contracts

Only additions: `session_start_in`, `room_box`, `room_art_name` (`desk.h`), `script_kinds` (`qge_script.h`), and the fields and lists of `ui.h` that `docs/modules/ui.md` names. `script_look` gives the kinds also before `script_start`. The memory for undo lets go of an eighth when it is full, not of half.

### Wrong, found by the gate, repaired

- **What one saw was not always what the text said.** When a change ended with the same text as before, the room was not read again. So Alt+Backspace on a value that only the kind gives showed the hero at scale 1 instead of 0.8 until the next change. The file was right all the time. A monkey found it (seed 3, step 18,610); a second run of the same seed passed, because files and the cook run on the real clock. With the old fault put back it failed again (seed 3, step 11,187; seeds 7, 8 and 9 passed): one byte differed, where a body stood when the step began, so something had been dragged away and home. Now every way out of a change reads the room again. `scene_there_and_back` tries it with each property, and the monkey prints what differs.
- **The story of this order's goal ended in an error.** In a new project from "Room game" a hero added by hand had no name, the scripts look for `qge.find("Hero")`, and F5 stopped at `main.lua:43: attempt to index a nil value (local 'hero')`. `templates/room/hero.lua` says `name = "Hero"` now, agreed with the technical director. The four tests of the template pass with the same hashes as before.
- **A second hero was silently the wrong one.** All were called "Hero", and scripts found the first. Now the second is "Hero 2" in the file, and the last line says "Called Hero 2, because there is a Hero already. Scripts that look for Hero find the first one". That holds for the menu, a file from Files, Ctrl+D, Ctrl+V and a changed `kind`. In the game both walk, for both read the same keys; imps, camera and the bar of health know only the first. Whoever types "Hero" twice with F2 keeps it and is told.
- **A pasted thing of a kind stood exactly inside the old one,** where nobody sees it. It stands beside it now.
- **A scene with a mistake said "No problems"** until somebody typed in it. It is checked when it opens now.
- **The two bars over the picture lay on each other** at 1280 x 720 with 150 %.
- **"More" in the inspector showed no names** when they were too long together.
- **Colours and long positions read "0..."** in the narrow fields at 1280 x 720.

### Numbers

A room of 1,000 things in a window of 2560 x 1440, only what the processor does, the worst of four quiet runs:

| | median | p99 | limit |
|---|---|---|---|
| a frame while looking around | 0.40 ms | 1.41 ms | 8 ms |
| a frame of dragging one thing | 0.42 ms | 2.00 ms | 4 ms |
| a frame of dragging 100 things | 0.80 ms | 2.57 ms | 4 ms |
| the frame that lets go of one | 3.35 ms | longest 9.51 ms, once; otherwise 5.06 ms | 8 ms for the median |
| the frame that lets go of 100 | 3.80 ms | longest 6.88 ms | 8 ms for the median |

`./check.cmd fast` took 12.7 s with nothing to compile while others used 26 % of the processor. Its limit on a quiet PC is 10 s, and there was no such moment. It may be over it now: the Scene screen alone has 26 tests.

### Gate

On Windows, on this PC.

| Command | Exit code | Last lines |
|---|---|---|
| `./check.cmd ready` on a0a7ad7, with order 013 merged (fast, `_sanitizers`, `_fuzz`, `_gcc`, rules, agent, slice, cook_twice, text, `_images`, cook, script, portable) | 0 | `check ready: PASS in 407.2 s`. Before that on f7e89bb: 393.2 s. `_images` passed at the first go both times. After it only documents changed |
| `engine_tests --filter=scene_a_whole_room_by_hand` | 0 | a room of 40 things with every tool in 71 steps, a file of 3,114 bytes, saved, opened again, all the way back and forth byte for byte |
| `engine_tests --filter=scene_monkey --scene_monkey=20000 --scene_seed=1` to `6` | 0, six times | 11,234 changes undone and done again, each time with the world of before; 1,195 changes by somebody else. After the names of heroes and the merge again with 1 to 3: 0, 5,702 and 639 |
| `engine_tests --filter=scene_the_first_room` | 0 | a new project from "Room game": a floor, four walls, three imps, a hero, the light, F5 without saving, and he walks until the wall stops him |
| `engine_tests --filter=scene_a_second_hero` | 0 | the five ways a second hero can come |
| `engine_tests --filter=scene_every_value` | 0 | each property of both tables changed with mouse and keys, and read in the file |
| `engine_tests --filter=scene_a_new_model` | 0 | a real `.glb` goes into `assets/`, the editor cooks it, it is dragged out of Files, stands there as large as the figure is, and is in the game after F5 |
| `engine_tests --filter=scene_undo_goes_far` | 0 | 600 small steps are all kept; of steps that each change both ends of a file of 81,258 bytes, 210 stay (32 MB) |
| `engine_bench --filter=editor_bench_scene` | 0, four times, with the PC a quarter busy | the numbers above. In two other runs, with the processor at 78 and 100 % from the builds of others, it was over its limits |
| `editor_shots <folder> 4` | 0 | `84 pictures` |

**Faults planted, and found by a test:** a scene that is not checked when it opens (6 checks fail), bars that keep their words in the smallest window (`scene_opens_as_a_room`), a room that is not read again when its text is the same (`scene_there_and_back`, 235 checks), new things that are named before their kind is known (`scene_a_second_hero_gets_his_own_name`, 5 checks).

**Looked at:** 84 pictures are drawn, 21 states in four sizes: 1280 x 720, 1920 x 1080, 2560 x 1440 and 1280 x 720 at 150 %. About 30 of them were looked at one by one, each state that the gate names in at least one size. The real window was opened once on a copy of `tests/room`: six files made themselves ready, F1, Enter into the first value, Ctrl+P, a click that chose the floor, and it closed cleanly.

### Not tested

- **The real window with a real mouse,** which the gate asks for. The PC was in use the whole time, and I did not take the mouse away from anybody. Dragging was done by the robot only, through the same code.
- Smaller letters in narrow fields have no test, they were seen in the pictures.
- A graphics tablet, a touch pad, a second screen with another scale.
- Linux by GitHub, macOS, a Steam Deck.

### Seen, not repaired

- An added wall is called "box 5" in the tree. "wall" would be better.
- In the smallest window (1280 x 720 at 150 %) tabs are cut down to "at...", the colours of the room read "0...", and the handles are large for the picture.
- Two things with one name in a scene that was written by hand: neither the editor nor the game says a word. The game could, once in the log when a room begins. *Since 2026-12-26 `qge check` says it when a script looks for that name.*
- A thing that uses every part would open eight groups, the order says at most seven.
- `docs/work/009-review.md` calls the lock of the cook `<output folder>.lock`, `agent.md` and `import.md` say `<to>/cook.lock`. *It is `<to>.lock`; the two pages are right now (2026-12-26).*

## The repair round (2026-12-26, on `duet`, on Linux)

What [007-review.md](007-review.md) found is repaired: seven faults in the code, seven in the use, twelve points of the designer. Three commits in this order, so that each can be compared alone.

### What changed for a person

- **A change touches only the lines it is about.** Remarks, order, indents, `1.0` and line ends of a scene that was written by hand stay as they are.
- **A copy is whole or refused with the reason,** and remarks go with a thing that is cut and pasted.
- **A drag does what the hand means.** Pulling at the middle of a chosen thing moves it, though an arrow begins there. Handles are smaller in a small picture.
- **What is typed is taken or answered:** `1,5` is a number, "abc is no number", "1000 is the most here".
- **A new wall goes on where the last one ends,** and is called "wall 2".
- **F5 in a room without a hero** runs and says so, instead of stopping in a script.
- **Undo and redo are buttons** that say what they would do, and the last line says what was done.
- **An empty room offers a floor** with one press. A line at the bottom left tells how to look around until somebody has done it.
- **Everything can be read on a light floor:** what is chosen, lamps, the camera, the grid and its numbers.
- **The inspector begins with what matters.** A hero: name, place, "Values of hero", picture; what his script decides is folded and says "circle, solid".
- **Lamps, floors and walls** have their own signs in the list.

### Files

| Part | Files |
|---|---|
| C | new `src/world/scene_change.c`; `src/world/` `scene.c`, `inner.h`, `world.h`, `world_fuzz.c`, `scene_test.c`; `src/editor/` `ed_scene.c`, `ed_change.c`, `ed_keep.c` |
| U | `src/editor/` `ed_handles.c`, `ed_view.c`, `ed_inspect.c`, `ed_change.c`, `ed_play.c`; `src/ui/widgets.c`, `ui.h`; `templates/room/` `main.lua`, `imp.lua`, `door.lua` |
| Design | `src/editor/` `ed_view.c`, `ed_inspect.c`, `ed_scene.c`, `ed_change.c`, `ed_code.c` (tabs), `editor.c` (top bar, messages, settings), `ed.h` |
| Tests | `tests/scene_test.c`, `tests/editor_test.c` |

### Decided on the way

- **The proof of a change is a comparison of worlds.** `scene_change` reads its own text back; when it does not give the wanted world, `scene_write` writes the whole file as before. That happens for nothing that the fuzzer made in 60 s of random hand-written files.
- **Only the up arrow gives way to the thing behind it,** and only near its middle. The other handles stay where they are seen: on a wide pillar one has to be able to pull them.
- **A number beyond the limit becomes the limit and says so,** as before; it is not refused.
- **The numbers of the grid keep away from the hint and the pill** at the lower edge. The review had them on top of each other.
- **A thing of a kind has its lamp and its picture open,** also when a lot of it comes from the kind.

### Tests

`world_scene_change_*`, `scene_a_change_touches_only_its_lines`, `scene_copies_all_or_nothing`, `scene_families_stay_together`, `scene_a_file_that_is_full`, `editor_line_breaks_between_two_changes`, `scene_a_drag_does_what_the_hand_means`, `scene_values_say_why`, `scene_walls_go_on`, `scene_a_room_without_a_hero`, `scene_shows_the_way`. In two tests that existed the hand goes another way, because the review decided so: `scene_moves_turns_and_scales` pulls the up arrow by its head, `scene_inspector_goes_in_steps` opens "Body" of a hero first.

Not tested: a real mouse in a real window.
