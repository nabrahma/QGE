# 020: The Scene screen is steered as in Blender

**Owner:** the main session. **State:** done on 2026-12-30. **Needs:** 007.

## Goal
The director builds in Blender and played Ember Hall. The one thing that felt wrong was moving around in the Scene screen. Whoever knows Blender 5 steers a room without learning anything.

## What it does
The table is that of Blender 5.2.1 as it is installed, read in `blender_default.py`.

| Hand | View |
|---|---|
| Middle button | turns around what is under the mouse |
| Shift, Ctrl, Ctrl + Shift with it | push, nearer, walk in |
| Alt with it | the next view along an axis; a click brings that place to the middle; while turning it snaps to the axes |
| Right button during a drag | the picture as it was |
| Wheel | nearer, towards the middle |
| Pad 1, 3, 7, with Ctrl | front, right, above; behind, left, below |
| Pad 9; 4, 6, 8, 2; 5; 0 | the other side; 15 degrees; perspective; as the game sees it |
| Pad +, -, dot; Home | nearer, farther, who is chosen; all of it |
| Axes in the corner | drag turns, a click looks from there, again: from the other side |

Turning a view along an axis gives the perspective back. In such a view everything is moved on the plane one looks at.
Kept: left button chooses and moves, right button is the menu, or looks around and flies with W, A, S, D, Q, E. F as before. Alt + left button for a mouse without a middle one.

## Out
The other keys of Blender (G, R, S, X, Shift + D), views that lean or stand on their head, a choice between two ways of steering.

## Report (2026-12-30)
**Contracts, only added to:** `char keypad` in `PlatEvent` and in `UiEvent`. Before this order the editor heard nothing at all of the number pad: SDL gives it codes of its own, and `desktop.c` dropped them. Now its digits also type into fields, and follow Num Lock.

**A test was rewritten:** `scene_camera_moves` said what the old buttons do. It says now what the new ones do, with as many checks. Nothing else was changed in what a test expects.

**New tests:** `scene_view_turns_as_in_blender`, `scene_view_from_the_number_pad`, `scene_works_upright`, `scene_the_axes_in_the_corner`; the two monkeys press the pad and Home, and a table of the pad is in `platform_keys_can_be_given_away`.

**Also:** on the page of keys (F12) a name no longer runs into its key when the window is small.

**Looked at:** the new pictures 4n (from the front), 4o (turned, with the axes) and 4p (the keys) in several sizes, and the older ones of the Scene screen.

**Not tried:** a hand with a real mouse and a real number pad.

**Gate, on Windows:** every row is `./check.cmd <name>`.

| Check | Exit | Last line |
|---|---|---|
| `fast` | 0 | PASS in 22.3 s, 725 tests (its limit of 10 s is a question to the director) |
| `_sanitizers` | 0 | PASS in 135.3 s, 725 tests |
| `_gcc`, `_fuzz` | 0 | PASS in 118.4 s, PASS in 108.6 s |
| `rules`, `agent`, `slice` | 0 | PASS |
| `cook`, `cook_twice`, `text`, `script`, `portable` | 0 | PASS |
| `export` | 0 | PASS in 41.2 s, after the repair below |
| `_images` | 1 | `draw3d_gpu_leaves_out_only_what_nobody_sees`: 1 byte differs, as before this order (question to the director). The other 54 pass, each run by itself |

**Repaired in a check:** `export` writes over a program that it ran a moment before, and Windows sometimes still held the file. The writing waits now. What is asked did not change.

**What GitHub found on the first push:** four tests that fail only when others run beside them, and four new tests had changed who runs beside whom. Each was made to fail here first.
- `ship_saves_again_after_a_long_time` and `ship_has_room_for_long_languages` used one folder: 11 of 12 runs failed side by side, 0 of 12 now.
- `platform_hears_that_windows_shuts_down` took the window of another test program for its own: 0 of 48 fail now on a PC that is far too busy.
- `sounds_of_a_session` waits five seconds for a sound that comes later. On a PC with 32 other programs at work it needs 4 to 18. The engine finds the file every time. The five seconds were left as they are: a question to the director.
