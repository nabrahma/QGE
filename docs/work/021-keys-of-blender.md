# 021: Blender's keys for things

**Owner:** the main session. **State:** done on 2026-12-30. **Needs:** 020.

## Goal
The view is steered as in Blender since 020. The director asked for the rest: "add the x to delete and shift d to duplicate too or any similar that can be added". Who knows Blender moves, copies and deletes without looking for anything.

## What it does
Read in the key table of the Blender 5.2.1 that is installed (`blender_default.py`), not guessed.

| Key | What is chosen |
|---|---|
| G, R, S | goes, turns, grows with the mouse, without a button held |
| X, Y, Z on the way | only along or around that axis of the room; the same key again: its own axis; once more: free |
| Shift with X, Y, Z | everything but that axis |
| Middle button on the way | the axis along which the mouse went |
| Digits, dot, minus | exactly so far, so many degrees, so many times |
| Shift held; Ctrl held | ten times finer; the other way round with the steps |
| Click, Enter, Space; right click, Esc | done; back |
| Shift + D | a copy, already on its way. Esc leaves the copy where the first one is |
| X | deletes at once, Ctrl + Z brings it back |
| Alt + G, R, S | the usual place, turn, size |
| H, Alt + H | hides or shows; shows all that are hidden |
| A, Alt + A, Ctrl + I | all, nobody, the others |
| Alt + P | off its parent, where it stands |
| Shift + Tab, N, C on the way | steps on or off; no axis |

On the Document screen X deletes and Shift + D duplicates, too.

**Other than in Blender:** up was Y in QGE, so "one metre up" was G, Y, 1; since [022](022-z-is-up.md) it is G, Z, 1, as in Blender. G alone goes over the ground, for rooms are built on one, and over the plane one looks at in a view along an axis. There is no menu that asks after X.

**Moved, because their keys were needed:** W goes to the next handles (E and R chose them before), lines and shapes are Shift + Alt + Z (before: G).

## Out
Shift + H (hides all others: hidden things are hidden in the game, too), Ctrl + P for a parent (it opens files), trackball turning with R twice, the 3D cursor, vertex keys, mirrored sizes, proportional moving. M, for there are no collections.

## Report (2026-12-30)
**Contracts, only added to:** `ui_take_mouse()` in `ui.h`: for this frame the mouse belongs to nobody else, so a click that ends a move presses no button under it.

**How it is built:** `ed_grab_by_keys` begins, `ed_grab_frame` runs before every other part of the window gets a key, `settle_down` and `give_up` end it. The rules of a drag with the mouse hold: every frame starts from where the things stood, and one move is one step of undo.

**Tests that were rewritten:** the ones that pressed E, R or G for the handles and the grid. They choose the handles in another way now, and check as much as before. `scene_monkey_in_a_side_room` left its room after about 40 rounds and hardly came back (29 of 6,000). It goes back now, and paints the land 60 to 100 times in 2,500 rounds instead of 3 to 13 times in 6,000.

**New tests:** `scene_moves_by_keys`, `scene_turns_and_scales_by_keys` (60 leans around any axis against the formula of Rodrigues), `scene_duplicates_deletes_and_resets_by_keys`; more in `sheet_copies`. The three monkeys press the new keys, too.

**Found on the way, and repaired**
- Enter with nobody chosen went into the first field of the room's settings, and the next keys were typed there. After X that happens to everybody who expects Blender's question.
- Whoever tried X and then took Y left `pitch = 0` in the file. A move forgets its detours now, with the handles, too.
- "-" or "." as the first letter of a size made the thing nearly vanish until a digit came.

**Looked at:** new pictures 4q to 4t (a move, along an axis, a turn by a number, a copy on its way) and 4p, the page of keys, in two sizes.

**Not tried:** a hand with a real mouse and keyboard.

**Gate, on Windows:** every row is `./check.cmd <name>`.

| Check | Exit | Last line |
|---|---|---|
| `fast` | 1 | 728 tests passed; "took 19.9 s with nothing to compile, the limit is 10 s" (question to the director) |
| `_sanitizers` | 0 | PASS in 79.3 s, 728 tests |
| `_gcc`, `_fuzz` | 0 | PASS in 32.5 s, PASS in 83.2 s |
| `rules`, `agent`, `slice` | 0 | PASS |
| `cook`, `cook_twice`, `text`, `script`, `portable`, `export` | 0 | PASS |
| `_images` | 1 | `draw3d_gpu_leaves_out_only_what_nobody_sees`: 1 byte differs, as before this order (question to the director). The other 54 pass, each run by itself |

Longer runs of random input, with another seed: 10,000 rounds in each of the two rooms, 20,000 on a paper, 30,000 on the whole editor. Nothing found.
