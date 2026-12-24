# Review of 007, the Scene screen (2026-12-25)

`ui-designer`, `reviewer` and `qa-tester` on 491e612. The technical director accepts all twelve points of the designer. Order: faults that lose work, then faults that stop somebody, then design points 1 to 5, then the rest. Pictures: `build/editor_shots <folder> 4`, 21 states in four sizes. "Small" is 1280x720 at 150 %. Sizes are in units.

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
