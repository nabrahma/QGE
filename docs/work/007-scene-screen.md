# 007: The Scene screen

**Owner:** tools-programmer. **Module:** M20, `src/editor`. **State:** being built since 2026-12-24. **Needs:** 001, 002, 003, 005, all merged.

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

## Where it is
Written by the technical director on 2026-12-24, because the first builder could not be woken again. All four steps are built and committed: rooms in the editor, scenes in tabs, moving, adding and the inspector, dragging from Files, F5 in the open room, assets that make themselves ready, a kind's own numbers in the inspector, marks that can be clicked, the robot of 40 things, the monkey, the bench with 1,000 things. Merged up to 01c188f. After it: 318b573 (undo keeps 32 MB), 12a13aa (marks, bench), ccc8589 and 71fc565 (a kind's own numbers), and the module pages, half written.
Left: a picture of an imp whose value was set by hand beside those that its kind says, and the wishes of 016 for the inspector if one is missing (`mark` among the usual ones, its group open when there is a mark, "none" for the empty word); read the module pages against the code and finish them; `docs/features.json`; the gate of this order, line by line; the report, with the numbers of the bench and the five things a person should try first.

## Report
Filled in by the owner.
