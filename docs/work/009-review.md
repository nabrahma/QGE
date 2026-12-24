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

## Repairs

By the builder of 009, 2026-12-24, in b2d092d, e137768, ee9ad3f, 0d5a7ca and the commit after the merge of d79a002. Every fault has a check in `tools/agent_gate.py`, `fault_1` to `fault_14`. Each one fails with the program that was reviewed (391ba31) and passes now. Number 12 is a race: with the old program it failed in 2 of 3 tries.

| # | What changed | Shown by, besides `fault_<n>` | Not done |
|---|---|---|---|
| 1 | `play` and `check` open `<project>/tests/<name>` and nothing else. `--input` and `--bot` look from here, in the game and in its `tests/`. `state` and `shot` say first `played by <file>` | | |
| 2 | Every tick that was played is tried with saving and loading, in recordings too, with the seed and the save of each part: up to 64 parts and 1,000,000 ticks. If it was less, the line says `saving and loading tried only up to tick N` | | It costs time: 14,400 ticks of tests/room with 200 imps take 39 s, before 17 |
| 3 | 64 KB for the names of tests, and an ERROR when they do not fit. The same for scenes, models and images, and for names that are too long. `check` counts models and images after it has cooked them: before, only the second `check` saw that there were too many | | |
| 4 | `play --out` takes only `.replay`, `shot --out` only `.png`. An existing file is replaced only when it begins like a recording, or has the text `Software: qge shot` | | Pictures of an older `qge shot` have no such text and have to be deleted by hand once |
| 5 | Text with alpha below 16, or wholly outside of the canvas, is not drawn for `expect drawn`. `check` warns about colours that end in 00. The guides explain the format | `agent_finds_names_that_do_not_exist` | A colour of six digits that does not end in 00, as `0xFFCC10`, is not found |
| 6 | nil is absent. Whole texts are compared, the message shows 150 bytes and `...`. When a look had to be cut, a value that is missing is an error | `script_look_shows_what_kinds_give` | |
| 7 | Warnings with a line for unknown blocks, for a field that no script reads, for a camera that follows nobody, for a model or image that is missing, also from the kind, in every room | | |
| 8 | A warning for a field of `state` that is read and never set, with the nearest name. When `state` goes to a function that could fill it, only with a near name | `agent_finds_names_that_do_not_exist` | `state` under another name of a parameter |
| 9 | `start.play.replay`, `start.lua.replay` | | Pictures (`start-90.png`) are still shared by `start.play` and `start.lua` |
| 10 | Mistakes and warnings are counted apart, 8 each. Warnings come after all mistakes. Together never more than 48 lines | | |
| 11 | `\` is `/` in every path, the mark in front of UTF-8 is skipped, UTF-16 is named with the PowerShell line that repairs it, the guides' line says `-Encoding utf8`, and a file that declares `math`, `input`, `stamp` or `qge` means its own | the gate runs the guide's line in PowerShell 5 with a program in `Größe ü` | |
| 12 | `plat_lock`, a lock of the system, gone with the program that held it. `qge check` holds `.qge/check.lock` from the cook until `clips.txt` is written, `qge cook` holds `<output folder>.lock`, so the editor waits too (first it lay in the folder, among the finished files, and two equal cooks differed: `cook_twice`). After 30 s they say who holds it. The order is always check, then cook, so nobody waits in a circle. Every way out of `check` gives it back | `platform_lock_is_held_by_one`; the 30 s by hand | Many `play` or `shot` at once can still want the same recording or picture |
| 13 | Without a test there are no hands | | |
| 14 | `state`, `expect`, `--diff` and the bot see the value of the kind, marked `(kind)`. The trap in the guide is gone | `script_look_shows_what_kinds_give` | Fields of its own in `qge.room()` are not in `qge state` |

**Found on the way, after sounds came with 014:** a sound file that cannot be used gave a second, false mistake, `there is no sound "bing"`, and so did a busy lock. While the cook has not succeeded, `check` says nothing about names of sounds (`fault_12`).

**Printed texts that changed**, because tests compare them: `played by ...` before `state` and `shot`, `(kind)` in `state`, mistakes come before warnings and `... 4 more, use --all` counts them apart (the text `HIDDEN` in the gate changed its order because of it), the names of recordings, `saving and loading tried only up to tick N`.

**New outside of `src/agent`:** `script_look` (`src/script`), `session_look`, `session_kinds` and what `session_drew_text` counts (`src/desk/session.c`), `plat_lock` and `plat_unlock` (`src/platform/files.c`), the lock around `qge cook` (`src/main.c`).

**Gate**, on Windows, with other builds on the same PC. `./check.cmd ready` at 492a51e, exit code 1: seven of eight steps passed, `agent` did not, because the gate still expected a warning before a mistake.

```
  fast       ok         17 s
  rules      ok          0 s
  agent      FAILED, see build/ready/agent.log   14 s
  slice      ok         53 s
  gcc        ok         95 s
  portable   ok         46 s
  sanitizers ok        130 s
  fuzz       ok         56 s
check ready: FAIL: agent: do not push
```

Decision 10 turns that order round, so the expected text changed, the same three lines in another order. Nothing else changed, and `./check.cmd agent` alone gave exit code 0. `ready` as a whole was not run again.

```
  14 faults of the review do not come back
  226 commands: exit codes, one last line, at most 50 lines, no path and no address of this computer
check agent: PASS in 37.9 s
```

**Not tested:** anything of this on Linux except that gcc compiles it and the parsers are fuzzed there. So the lock with `flock` was never held by anybody: `platform_lock_is_held_by_one` will do it in the first run on Linux. Also not: a window that is open next to a command, PowerShell 7, a PC without a graphics card.
