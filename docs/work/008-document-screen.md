# 008: The Document screen

**Owner:** tools-programmer. **Module:** M21, `src/editor`. **State:** ordered. **Needs:** 013 (documents as files) and 007 (its inspector, undo and handles are used again).

## Goal
Somebody lays out a passport with the mouse: sets its size and colour, drags in a photo, types the printed words, draws the field for the name and the place for the stamp, looks at it through the lens, and the running game has it a moment later.

## In
- `documents/*.doc` opens in the Document screen (F2). Tabs, drafts, earlier versions, "Open as text" exactly as for scenes.
- The sheet in the middle, drawn by the code of the game. Wheel: nearer, down to letters of size 6. Middle button: push. Rulers at the edge, a grid of 10, snap to the grid, to other edges and middles with a thin line that shows it.
- Tools: choose, text, field, picture, box, line, region. Draw it with the mouse, then type. Dragging an image from Files makes a picture. Handles at corners and edges; Shift keeps the shape. Arrow keys move by 1, with Shift by 10. Double click edits a text in place.
- The list on the left in drawing order, dragging changes the order. Pages as small sheets below it: add, copy, remove, sort.
- The inspector from the table of document properties. Align and spread for several things.
- A field shows an example text of its own, kept in the file as `example`, and turns red when that does not fit. A region shows its name and value.
- A switch "as in the game" hides all helpers. A switch "lens" makes the cursor the lens.
- Undo with the same code as the Scene screen.
- `templates/desk` uses documents made here instead of `docs.lua`, but only if its game stays the same (features D02).

## Out
Drawing pictures, fonts of the game's own, importing PDF or HTML.

## Gate
As in 007: a robot lays out a passport with every tool and undoes everything, byte for byte; a monkey of 20,000 actions; every property can be changed; pictures at three window sizes, looked at; the real window once. P01 and G12: the desk plays with the result.

## Traps
- A text that was typed over two lines in place is one line in the file; say how a line break is written.
- The person works in document units, whole numbers. At 800 % zoom a drag of one pixel must not make fractions.

---

## Report
Filled in by the owner.
