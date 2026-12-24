# 018: Slow time, and what Ember Hall found missing

**Owner:** engine-programmer. **Module:** M9, M15, `src/world`, `src/script`, `src/desk`, `src/agent`, one line in `src/editor/ed_play.c` and in the program's loop. **State:** ordered 2026-12-24, points 6 to 9 added on 2026-12-25 from the report of 010; starts when a builder's place is free. **Needs:** 016. **For:** 010, whose report names each of these.

## Goal
The last enemy of a room falls slowly, and it looks smooth on a screen of 144 pictures a second. What the first game with leaning figures had to compute by hand, the engine does.

## In
1. **`qge.slow(factor, ticks)`**, factor 0.1 to 1. The rules do not change: a tick stays a tick, and 40 ticks are 40 ticks. Only the clock that calls them runs slower: while it lasts, a second has 60 x factor ticks, and the picture between two ticks is drawn as always. So it is smooth, and replays, saves and `qge play` never notice.
   - What is left of it is part of the world, saved and undone with it, as `freeze` and `shake` are. A second call replaces the first. 1 ends it.
   - It fades back to full speed in the last quarter of its ticks: a jump back is ugly.
   - The clock of the program and the clock of the editor both ask the session how fast time runs. In the editor it is multiplied with the chosen speed.
   - Presses still count: at most one tick is lost between press and rule, and at factor 0.1 that is 0.17 s. Say so in `api/qge.lua`: slow moments are for looking, not for playing.
   - Sounds go on at their own speed. `pitch` is there for whoever wants them deeper.
2. **`qge.shake(metres, ticks, turn)`**: with `turn`, in degrees as `me.turn`, the camera is pushed that way first and swings back and forth on this line, always weaker. Without it, as today, to the last digit.
3. **What hangs on a leaning thing leans with it, in the picture.** Today a child follows place and turn of its parent and ignores `pitch` and `roll`, which nobody expects. Bodies stay flat as they are. Lamps, sprites, marks (their middle only: a mark lies on the ground) and the boxes of the Scene screen follow the picture. One function says where a thing is drawn, and all of them ask it.
4. **`qge check` takes a field in a table for a local.** `local waves = require "waves"`, and in `new_state` a line `return { n = 0, waves = waves.new() }`: "`waves` is a local of the file and changes during the game". It must be sure before it speaks.
5. **A bot may use another file of `tests/`:** `require "tests/win"`. The game itself never may, and the message says why.

6. **`qge play . --set room=hearth`**, also as the first lines of a script (`0 set state.room = "hearth"`) and for `qge shot`: a value in `state` before the first tick, after `new_state`. Numbers, true, false and texts; a dot leads into a table; a name that `new_state` did not make is a mistake with the names that exist. It is written into the recording, or replays would lie. Then `tools/ember_hall.py` no longer copies the game to change a line.
7. **`input.gamepad`**: true from the last press on a gamepad until the next one of a key or the mouse. `KEY_PAD` in `src/sim/sim.h` already knows it and is recorded; only Lua does not hear it. Our own key hints use it, too, if they do not yet.
8. **`qge play . --times`** adds one line: `36000 ticks, p99 0.40 ms, worst 2.8 ms in tick 14196`. Only the ticks, without drawing and without the second play. It says when other programs use more than 15 % of the processor, for then the numbers mean little.
9. **`qge play` with long games:** 9,900 ticks take 1.4 s to play and 7 s with all its tests. The second play with scripts loaded anew and the drawing of every tick stop after 3,600 ticks each; `--all` does them to the end. The line that `play` prints says so.
10. **`qge.sin` and `qge.cos` take every finite number.** Today a counter that turns something ends the game after 25 minutes: `degrees must be from -1000000 to 1000000`. Go round the circle exactly (`%` for whole numbers, `fmod` for the others: both are exact on every machine) before our own sine is asked. The same for every other angle that Lua gives: `turn`, `pitch`, `roll`, papers. Infinity and not-a-number stay mistakes. The digests of today's angles stay as they are.

## Out
Time that is slow for some things only. Slower sounds. Physics of leaning bodies.

## Gate
- `./check.cmd fast`, the script, world, session and agent tests, `_fuzz`. The director's desk game and the test room replay as before, 0 differences.
- 1: a test with a made-up clock: with factor 0.25 for 40 ticks, the ticks come at the right nanosecond, also when a picture takes 200 ms, when it is saved in the middle, and in the editor at speed 2. The hash after n ticks is the same with and without a slow moment.
- 2: with `turn` the first movement points there, the end is at 0, and never further than asked.
- 3: a tower of four things, each leaning and turned, against the same computed with matrices in double: under 1 mm. A picture before and after, looked at.
- 4 and 5: the examples above, and three more that must still be reported.
- 6: a test that starts in the last room with it, replayed in another process; a wrong name; `check agent` has all four commands in its list.
- 8 and 9: Ember Hall's ten minutes, before and after, in seconds.
- Ember Hall uses 1, 2 and 3 where it helps. Its owner does that, after the merge.

## Traps
- `freeze` and `slow` at the same time: both count. A frozen tick is a tick.
- The place of a thing on the ground (rules, touches, `me.at`) must not change by point 3, or replays break. Only what is drawn does.
- `given` has room for four more properties. None of this needs one.

---

## Report
Filled in by the owner.
