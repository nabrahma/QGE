# Review of 009, 2026-12-24

By a `reviewer` who did not build it, at 8a0d518, every fault proved by running it. The projects that show them are in the worktree `agent-abd2d4501aaac34c7`, `build/tmp/review009`; paths below are seen from its `v2`.

An agent believes the last line. So a false OK is the worst thing these commands can do.

| # | Fault | Where | Decision |
|---|---|---|---|
| 1 | `play` and `check` can take another project's tests: `tests/<name>` is looked for in the current folder first. `cd A && qge play ../B` plays A's test and says OK | `walk.c:131, 219` | A test is opened at `<project>/tests/<name>` and nowhere else. Only `--input` and `--bot` look in several places, and say which file they took |
| 2 | The save and load test of `play` replays empty memory after a recording, and only the first 3,600 ticks of anything, without saying so | `walk.c:306-344` | Frames and seed of recordings are kept too. All ticks that were played are tested. If memory ends before that, the line says how many were |
| 3 | More than 16 KB of names in `tests/`: all scripts are gone, `OK 1 test` | `walk.c:214`, `play.c:89`, `check.c:123` | A list that does not fit is an ERROR, here and for scenes and models |
| 4 | `--out` replaces `main.lua`, a test, an image | `play.c:34`, `shot.c:186` | `play --out` takes only `.replay`, `shot --out` only `.png`, and an existing file is replaced only when it begins like a recording, or is a picture that `qge shot` made (a text chunk in the PNG says so) |
| 5 | `expect drawn` passes for text with alpha 0 or outside of the picture | `session.c:320` | Not counted: alpha below 16, wholly outside of the canvas. The guide's traps get the colour format, `check` warns about a colour with alpha 0 that is written as a number |
| 6 | `expect a.b ~= nil` passes for nil in a room; `has` sees 150 bytes | `look.c:218-245` | nil is absent. The whole text is compared, and a shortened one in a message ends in `...` |
| 7 | Silent in scenes: `[things]`, `camera_follow = Zeo`, `position = 1 2 3`, a missing model in a room that was not entered | `scene.c:52`, `check.c:82` | One WARNING with its line for each. The engine goes on keeping unknown blocks |
| 8 | `state.answr` is read and never set, nobody says so | `scan.c:128` | WARNING for a field of `state` that is read and that no file, no kind and no `new_state` ever sets, with the nearest name. Not for `state[...]`; not when `state` itself is handed to a function that could fill it, unless a near name exists |
| 9 | `start.play` and `start.lua` write the same recording | `play.c:24` | The ending stays in the name |
| 10 | Eight warnings hide the only ERROR | `agent.c:65` | Counted apart, errors first |
| 11 | Refused, though right: `tests\b.lua`; a script with a mark at its start or in UTF-16 from PowerShell 5; a path of qge with an umlaut in PowerShell 5; `local math = require "fix"` | `bot.c:66`, `input.c:242`, `agent.c:188`, `scan.c:148` | `\` becomes `/`, the mark is skipped, UTF-16 is named with its repair, the guide's line says `-Encoding utf8`, names that a file declares itself are its own |
| 12 | Six `check` at once report mistakes that are not there | `check.c:28` | One cook at a time for a project: the others wait up to 30 s, then say who holds it. A lock that a crash left behind does not stop anybody |
| 13 | `qge check` plays the last `tests/*.play` for its "60 ticks without input" (found by the builder of 015) | `check.c`, `walk.c` | Nobody's hands are nobody's hands |
| 14 | What stands only in the table of a kind is not in `qge state`, and `expect room.Hero.hp == 5` is an error although `me.hp` is 5 in Lua (found by the builder of 015). It is the first thing a test wants to know | `look.c` | `state`, `expect` and the bot's `room` see what Lua sees: the thing's own value, else the one of its kind. `qge state` marks those with `(kind)` and prints only plain values, no functions. The trap in the guide goes |

**Held:** new projects with spaces, umlauts, Japanese, `'`, `&`, `;`, `..` and 400 letters; everything endless; 60 damaged recordings; random bytes; the same hash from bot, script, recording and `qge replay`; cells of a sheet equal single pictures; of about 100 typical mistakes most are named with line and repair.

**Not looked at:** a window open next to a command, PowerShell 7, Linux, a PC without a graphics card, animations with `clips.txt`, `api/examples.lua`, the fuzz targets.
