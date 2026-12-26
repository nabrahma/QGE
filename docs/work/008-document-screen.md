# 008: The Document screen

**Owner:** tools-programmer. **Module:** M21, `src/editor`. **State:** done on `duet`, 2026-12-26. **Needs:** 013 (documents as files) and 007 (its inspector, undo and handles are used again).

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
2026-12-26, on the branch `duet`. Nobody had begun this order on GitHub. Should the director's PC have a version of its own, the list of files says what to compare.

**What there is now**
- F2, or a click on a file in `documents/`, opens a paper as it lies in the game. New document, tabs, drafts, earlier versions, "Open as text" and the way to the line of a mistake are those of scenes.
- Tools for text (T), field (E), picture (P), box (B), line (L) and region (R): drag it, then type its text or its name. An image from Files becomes a picture where it is let go. Handles, Shift for the shape or a straight line, arrows by 1 and 10, a box around several, Ctrl for no steps.
- Double click or Enter types in place: the text, the example of a field, the name of a region or picture.
- The list in the order of drawing, and the pages below it as small sheets: both are sorted by dragging. The right button has a menu for each.
- The inspector comes from the tables of the documents. Several things at once show what all of them have, "mixed" where they differ, and eight buttons line them up or spread them.
- Fields and regions show their names, a region its value too. What does not fit is red, on the paper and in the list.
- G shows the paper as in the game, Space makes the mouse the lens; the wheel then makes the lens stronger.
- `templates/desk`: the slip of a call is `game/documents/slip.doc` now, laid out here by the robot. `docs.lua` keeps the directory, because its lines come from the table of people: in a file every name would stand twice. The game has the same pictures and hashes as before (`./check slice`, `./check script`).

**The answer to the trap:** Enter in a text writes `\n` into the file, and a backslash becomes `\\`. The field in the inspector shows both as they stand in the file.

**Decided on the way**
- A change is tried on a copy of the text instead of changing a model that is written later (as scenes do). One way in, one reader, and every refusal has the words of `qge check`.
- Undo of scenes and documents has one code now: `Steps`, `ed_undo`, `ed_next_undo`.
- Large things and empty frames are hit last. Otherwise the header of a passport would catch every click meant for its title.
- A letter of size 6 fills the screen at the nearest: 6,400 %.

**Checked**
| What | Result |
|---|---|
| `engine_tests --filter=sheet_`, 14 tests | pass. `sheet_a_passport_by_hand` uses every tool and goes back to the first byte and forth again; `sheet_every_value_in_the_inspector` changes each property of all eight tables |
| `--filter=sheet_monkey --sheet_monkey=20000`, seeds 1 to 9 | 0, 23,500 changes undone and done again. It found one fault: a key that brought another file to the front in the middle of a frame |
| `build/editor_shots <folder> 5` | 15 states in four sizes, looked at. They showed that every page had the picture of the first one, colours that were mixed up in the small sheets, names that covered what is printed, and two bars that lay on each other in a small window |
| `engine_bench --filter=editor_bench_paper` | 600 parts on one page: a frame 0.14 ms, dragging one 1.0 ms, a hundred 3.9 ms, without a graphics card |

**Files** (new ones first)
`src/editor/ed_paper.c`, `ed_sheet.c`, `ed_layers.c`, `tests/sheet_test.c`, `game/documents/slip.doc`; `src/editor/ed.h`, `editor.c`, `ed_code.c`, `ed_files.c`, `ed_inspect.c`, `ed_scene.c` (undo), `ed_change.c`, `ed_play.c`, `ed_room.c`, `editor_test.c`, `scene_bench.c`; `src/desk/desk.h`, `view.c` (`sheet_draw`), `session_test.c`; `src/script/doc_file.c`, `qge_script.h` (`example`, `doc_parts`); `src/ui/ui.h`, `code.c` (`ui_typing`, `ui_caret`); `src/text/text.h`, `text.c`, `text_test.c` (`text_places`); `api/papers.lua`; `game/docs.lua`; `templates/desk/AGENTS.md`; `tests/editor_shots.c`, `tests/scene_test.c`; `CMakeLists.txt`; `docs/modules/editor.md`, `ui.md`.

**Reviewed:** [nine faults](008-review.md), all repaired.

**The real window once,** on Linux with a real X server and a real mouse (moved by a program): the slip of the template opens, INCOMING CALL is dragged, a new text is set and typed, Ctrl+S, Play, and the game shows both. Then Export from the menu, and the finished file plays in a window of its own, with its pause screen. **Not tested:** the window of Windows, a real graphics card, and a person's hand.
