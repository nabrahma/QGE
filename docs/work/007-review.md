# Review of 007, the Scene screen (2026-12-25)

`ui-designer`, `reviewer` and `qa-tester` on 491e612. The technical director accepts all twelve points of the designer. Order: C1, C3, C6, then U1, C2, C4, C5, the rest of U, then design points 1 to 5, then 6 to 12. One commit and one line to the technical director after each group. Pictures: `build/editor_shots <folder> 4`, 21 states in four sizes. "Small" is 1280x720 at 150 %. Sizes are in units.

## Code

By `reviewer`, all reproduced: `./b/engine_tests.exe --filter=<name>` in `agent-ad0c523595cb3ff41/build/tmp/review007`; the tests are at the end of `src/tests/scene_test.c` there. The last column is what the technical director decided.

| # | What | Where | Repair |
|---|---|---|---|
| C1 | **Paste crashes the editor** when the only `[thing]` in the clipboard stands in a remark (`zy_paste_remark`) | `ed_change.c:198` | nothing to paste: say so |
| C2 | **The first change rewrites the whole hand-written file:** sorts things and properties, `1.0 0.50` becomes `1 0.5`, indents and blank lines go, a remark leaves the line it speaks about (`zz_format`). Mixed line ends all become CRLF (`zz_crlf`) | `ed_scene.c:280` | breaks PRD R15. See "Only the lines it is about" |
| C3 | **Copies lose their own fields without a word** when the room's 4,096 are used up (`zz_own_full`) | `ed_change.c:52` | all or nothing: the copy is refused with the reason. The same for every `world_set` there |
| C4 | Table and its child Lamp are both chosen, Table is dragged onto Hall: Lamp hangs on Hall, too (`zz_hang_family`) | `ed_scene.c:511` | `ed_tops` |
| C5 | Cut and paste drops the remarks of a thing (`zz_cut_remarks`) | `ed_change.c:36` | they go with it |
| C6 | **The editor can write a scene that it cannot read:** more than 256 remark lines inside one thing (`zz_remarks`), a new thing when the highest id is 2147482496 (`zz_high_id`) | `ed_scene_done`, `scene.c:104` | read first, then into the document. What cannot be read back is refused, says why, and the room stays |
| C7 | The id of the last thing is given again after it is deleted, though `props.c` says "never used again" (`zy_reuse`) | `props.c` | nothing can still point to it, so the sentence is wrong and not the code: "one of its own in this scene" |

**Only the lines it is about (C2).** New in `src/world`, a file of its own: `scene_change(old text, world that it gives, world as it shall be, out)`.
- A thing that did not change keeps its bytes. In a changed thing or in the head only the lines of changed properties are written anew, with their indent and the remark at their end; a new property goes behind the last one of its block; one that was taken back loses its line. A new thing goes to the end of the file, a deleted one takes the remarks directly above it along, without a blank line between.
- The line ends are those of the line before.
- Things without `id` get theirs from their order. When the new text would give somebody another id, and only then, `id = ` is written into those that have none.
- **The proof, always and not only in tests:** the new text is read, and must give exactly the world that was wanted. If not, `scene_write` writes the whole file as today, and a debug build says so in the log. This is also C6.
- Slow reference first: `scene_write` and this one must read as the same world. A fuzzer changes random things in random hand-written files; a second one counts the lines that differ.
- A finished change may take 6 ms with 1,000 things. Update decision 7 with what it took.

**What the 25 scene tests do not notice** (planted faults that passed; each needs a test): a thing hung under a turned or scaled parent changes its turn or size; a child pasted into another room loses its turn; a duplicated child loses its parent; redo brings back the wrong choice; no cancel when the file gets too large.

**Held:** the monkey, 20,000 rounds with two more seeds; a failed write; renaming and deleting a changed open scene; a change on the disk during a drag; a value typed before another thing was clicked. **Not tested:** a really full disk, sanitizers, a real mouse.

## Use

By `qa-tester`, with the robot, in a copy of `tests/room`. Repeat with `bash run.sh sN` in `agent-ad0c523595cb3ff41/build/tmp/qa007`. No lost work was found.

| # | What | How to see it | What should happen |
|---|---|---|---|
| U1 | **Dragging the chosen hero lifts her.** She goes to `0, 0.75, 3` instead of sideways, another time to 1.75 m under the floor. From above nobody sees it, and F5 saves it | s12: click Zoe, drag her by her middle 3 m to the right | A drag on the body moves it over the ground. The handles begin clear of the body (design point 4), and a click in the middle never takes the arrow that points up |
| U2 | Alt+Backspace does nothing in a value of one's own (`speed`) | s17. `draw_line` in `ed_inspect.c` does it for `LINE_PROP` only | the kind's value again, as the button beside it does |
| U3 | Letting go outside the picture keeps the move: Zoe at `-129.75, 0, -112.75` | s3, s11: release over the top bar or outside the window | outside the picture the thing stays at the last place inside it |
| U4 | F5 during a drag starts the game with the old place; the move is made afterwards | s4 | Play ends the drag first, as `docs/modules/editor.md` says |
| U5 | `1,5` and `abc` in a number are ignored without a word; `1e99` and `inf` become the limit | s6 | a comma counts as a point; for the rest the field says why not |
| U6 | F5 in a new room without a hero ends in `main.lua:43 attempt to index a nil value (local 'hero')` | s2 | the template's `main.lua` goes on without a hero, and the picture says "This room has no hero" |
| U7 | A name of 200 letters is cut to 31 without a word. Walls added one after another stand 1 m apart and look like one block | s1 | the field takes no more than 31; the next wall goes on at the end of the chosen one |

**Held:** Ctrl+Z, Esc and Ctrl+P during a drag; everything undone and redone, byte for byte; a parent with children deleted and back; circles refused; quotes, umlauts, pasted line breaks; copying between scenes; a scene deleted on the disk; broken `.lua`, `.glb`, `.png`; 300 copies and the limit of 1,024; a tiny window. **Not tried:** the real mouse and window, dragging the handles for turning and scaling, a good `.glb`, a click on an imp in the Game picture.

## Design

1. **What is chosen, and the helper lines, vanish on a light floor.** Contrast against the floor of 41 (3:1 is the least for a line): brass frame 1.23, second frame 0xE8CF9A 1.21, sun 1.23, camera lines 1.39; thin grid lines differ by 0 to 7 steps of 255. In the dark all of it reads well.
   - `ed_view.c`: a dark line under each of these, `UI_RGBA(0x14,0x15,0x18,170)`, 2 units wider than the coloured one: `ed_frame_thing`, `shapes` for chosen things, `lamps`, `sun`, `camera`.
   - `grid`: the dark line only under the strong lines, alpha 0.30, width 2. Strong from 0.26 to 0.40, thin from 0.11 to 0.16.
   - Not everything twice: `LINES_3D` is 8,192, and a room of 1,000 things uses much of it.
2. **The empty room names a shortcut and offers nothing to click** (45, 48).
   - The card in `ed_view`: 330 x 136, top at `shown.y + 56`. Title "This room is empty". Dim: "Begin with a floor. Then add walls, a lamp and a hero." Brass button 144 x 32 "Add a floor", which adds the recipe. Faint: "Or drag a file from Files into the room."
   - No sun and no camera while `w->count == 0`. The tree on the left says "Things you add are listed here."
   - Menu "Add": Floor, Wall, Box, Sphere, Cylinder, Lamp, Sprite, Empty. The grey Sprite row says why at its right: "no images yet", `UI_FAINT`.
3. **No visible way back, and the last line tells old news** (all; 4c).
   - `top_bar`: undo and redo, 28 x 28 each, 8 behind the project's name; 0x44474D when there is nothing. Tips "Undo: moved Zoe (Ctrl+Z)" and "Redo (Ctrl+Y)".
   - `ed_scene_done` sets the status every time: "Added sphere 7", "Moved Zoe". Another tab clears it.
4. **The handles hide the thing they belong to** (small 49, 4c; 4a, 4k).
   - `ed_handles.c`: `arm = clamp(0.22 * min(shown.w, shown.h), 56, 86)`. With it `RING` 0.86, `SQUARE_FROM` 0.26, `SQUARE_TO` 0.51 of `arm`; head 11 long when `arm` is under 70. The shafts of Move begin at 10, so the middle stays free.
5. **Messages take the room's space to say one sentence.** Closed on the Scene screen until somebody opens it, remembered apart from Code. The status line opens Problems already. The small picture grows from 258 to about 370.
6. **Cut text in the small window** (40, 45, 4c).
   - Tabs: the one in front keeps its whole width, the others share the rest. When it is tight, without ".scene" and ".lua". Room for the cross (28) only on the front tab, a hovered one or a changed one.
   - Colours "0...": `right_w` 264 instead of 248 below 1000. When a part is narrower than 40, no letters r, g, b, and the patch is 20 wide with a gap of 2.
   - "backgrou...": least label width in `name_of` 84 instead of 78.
7. **Too many properties, the important ones not first** (41, 42, 4g).
   - A thing with a kind: name, kind, parent, Place, own values, Lamp (if `lamp_range > 0`), Picture. Folded: Body, Movement, Animation, Mark, each with a note at the right such as "circle, solid".
   - Title "Values of hero" when there is a kind, otherwise "Your own values".
   - The room: Air folded. The camera's `low` and `high` read "stay above" and "stay below".
8. **The list does not say what things are** (40, 4c).
   - `RECIPES`: `name=wall` for Wall, without the note "Called wall 2, because..." for recipes.
   - `ed_thing_look`: first `lamp_range > 0`, also for kinds: `ICON_LIGHTBULB` in `UI_ACCENT`. Model `plane`: `ICON_GRID_3X3`. A name that begins with "wall": `ICON_FRAME`.
9. **Metre numbers cannot be read on light ground** (contrast 1.02 and 1.07). `numbers`: letters of 12 on a chip as wide as the text plus 8, 16 high, radius 4, `UI_RGBA(0x14,0x15,0x18,180)`, no shadow. `compass`: disc alpha 200 instead of 120.
10. **The chosen tool and view are hardly marked, and nothing says how to leave a view** (42, 43, 46, 47).
    - Chosen tool and view: icon in `UI_ACCENT` on 0x282B31. Switches that are on (grid, magnet): grey ground, `UI_TEXT` icon.
    - In both special views a pill at the bottom centre, 28 high, 12 above the edge: "From above" or "As the game sees it", then a button "Back to free view". "Top" and "Game" beside the two icons when the picture is wider than 700.
11. **Blue means three things at once** (41, 46, 47). Ground axes alpha 0.40 instead of 0.75, width 1.5 instead of 2. `SOLID_COLOR` 0xE2E0DA with the dark line of point 1. Blue belongs to z.
12. **Nothing tells how to look around** (45, 4c, 40). One faint line of 12 at the bottom left, 12 from the edge, on the chip of point 9: "Right mouse: look around. Wheel: nearer. F: show what is chosen". Gone for good once two of the three were used. Small: "Right mouse: look. Wheel: nearer".

**Must stay:** the calm three parts with brass on Play and on the chosen row; bright and dim values with "Its kind hero says: 0.8 0.9 0.8" and the way back beside it (4f, 4k); the pickers with small pictures (4d, 4e); the page of a mistake with its one button (44).

Not judged by the designer: hover and dragging. None of the numbers was tried in a build: look, and correct them.

## Repaired (2026-12-26, on `duet`)

All of it: C1 to C7, U1 to U7, design points 1 to 12, and the five faults that no test noticed (`scene_families_stay_together`, `scene_a_file_that_is_full`). The report is in [007-scene-screen.md](007-scene-screen.md), "The repair round".

## A second look, 2026-12-26

By somebody who did not build the repairs, at 21a33b7. Repaired in 71e2f5c.

| # | Fault | Now | Test |
|---|---|---|---|
| 1 | What hangs on a leaning thing is drawn leaning, but its handles stood where the rules have it, and a drag ran away from the mouse | held, nudged, hung and taken off where one sees it (`room_space`, `ed_seen_at`, `ed_at_for`) | `scene_what_leans_is_held_where_it_is_seen` |
| 2 | A lamp chosen together with its table could not be hung on something else that was chosen, too | what comes along ends at the new parent | `scene_second_look` |
| 3 | Some hundred chosen lamps used up all lines, and frames were missing | with many each gets fewer lines, at last a square on the ground | the same |
| 4 | "0.05 is the least here" when 0.05 was typed | compared as the number that is kept | the same |
| 5 | Two equal lines that changed places were written as the end of the file anew, and undo jumped far away | the smallest change there is, and line breaks as in the line before | `editor_line_breaks_between_two_changes` |
| 6 | A scene file that cannot be changed where it is was written anew as a whole, and nobody heard of it | the log says so | `world_scene_change_refuses` |

And four changes to the code that no test noticed now have one: remarks that do not fit, a value that is being pulled when F5 is pressed, the order of the groups for a kind, the signs of lamps on leaning things.

**The real window,** on Linux with a real X server and a real mouse (moved by a program): the room of the template opens, an imp is moved by its red arrow, two are chosen with Shift and doubled with Ctrl+D, Ctrl+Z, Ctrl+S, Play, and the hero walks. The file has the one changed line and no other.
