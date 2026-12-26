# 009: The agent's hands

**Owner:** engine-programmer. **Module:** M23 `agent`. **State:** done: merged 2026-12-24, reviewed, `export` came with 012. **Needs:** 001, 004; the parts about scenes need 005 and 006.

## Goal
The director says "make me a game where...". An agent that has never seen QGE reads one short file, writes the game, plays it, sees it, and hands over a program. Without a window, and without asking how QGE works.

## In
The commands and the loop of [`docs/research/agent-made-games.md`](../research/agent-made-games.md), which also gives the reasons:
- `qge new`, `check`, `play`, `shot`, `state`, `api`, `export` (the last one calls order 012), and `qge help`.
- One way to print: exit 0, 1, or 2 for wrong use. `ERROR file:line: text`, with the repair when it is known. At most 50 lines unless `--all`. The last line is `OK ...` or `FAIL ...`. Never `OK` for something that did not happen.
- Input scripts: plain text, one event per tick (`30 click 960 540`, `40 key 1 down`, `600 expect state.score >= 3`). `play` saves a replay; `shot` and `state` take a script or a replay. `--bot file.lua`, `--seed n`.
- `shot --sheet from:to:step`: up to 12 frames in one picture, each with its tick written on it, at most 1536 wide.
- `state --path`, and `--diff tick` for what changed since then.
- `qge api` prints from `api/qge.lua`, so that it cannot go stale.
- `AGENTS.md` and `CLAUDE.md` for every template, about 40 lines: commands, the loop, where things go, the traps, what "done" means. It points to `qge api` and copies nothing.
- A test per template, `tests/start.play`.

## Out
An MCP server: the research found no gain for a client that has a shell. Later, if a client without one needs it.

## Interfaces
All commands step the same `Session` as the window does (PRD R14). The texts they print are a contract for agents: change them only with a reason in the report.

## Gate
- `./check agent`: makes a project from each template, breaks it in ten ways, and compares what is printed. Plays, draws, reads and exports.
- Then the real test, by the technical director: a new agent gets only a folder made by `qge new` and the wish for a small game. Count its failed calls and what it misunderstood, and repair the commands and the guide until a second new agent has no failed call that was our fault.

## Traps
- On Windows a program with a window has no console: the output must still arrive in a shell and in a pipe.
- A picture costs tokens by its size: 960x540 is about 700.
- An unknown name in a script, or a tick past the end, is an error and not silence.

---

## Report

**2026-12-24. All commands but `export` work, for desk games and for games with a room.** `export` says that it does not exist yet, with exit code 2, and waits for order 012. How it works and its traps: [`../modules/agent.md`](../modules/agent.md).

### What there is

| Command | Does |
|---|---|
| `qge new <folder> [--template empty/desk]` | a game that runs, a test for it, the guide, `.qge/program` |
| `qge check` | reads Lua, scenes, scripts and bots, cooks `assets/`, plays 60 ticks, and plays them again in a second game that is saved and loaded all the time |
| `qge play` | everything in `tests/`; `--input` a script or recording, `--bot`, `--ticks`, `--seed`. Always leaves a recording that the window plays too |
| `qge shot` | one tick or up to 12 in one picture, a part, any size to 1920 x 1080, after a script, a bot or a recording. Desk and room |
| `qge state` | everything the game remembers as `path = value`, `--path`, `--diff` |
| `qge api`, `qge help` | from `api/qge.lua` and the tables of the world; 46 examples that a test runs; `qge help scene` |

In every project: `AGENTS.md` (46 lines), `CLAUDE.md` with one line, `tests/start.play`. New module `src/agent`, new gate `./check agent` (`tools/agent_gate.py`), also part of `./check full` and of the Windows run on GitHub. Two fuzz targets.

### Decisions

- **`move` and `aim` in a script are places on the ground**, and become a stick and a cursor with the camera of that tick. So a recording holds only what a window can send, and an agent needs no arithmetic with the camera.
- **A room has no slow reference.** With `--cpu` or without a graphics card the picture has papers and texts, and a WARNING says that the room is missing. `OK` stays, because the rest of the picture is right.
- **`--crop` of a room is cut out of a whole picture**, at most twice as large as the canvas. A camera for a part of the picture does not exist in draw3d, and a second kind of camera would not show the same.
- **Bots in `tests/` are tests**, as scripts are. `shot` and `state` take bots too.
- **Only `check` cooks and writes `clips.txt`.** The other commands read, as `qge replay` does.
- A model or image that nobody has is a WARNING: somebody who has just fetched the project from Git has cooked nothing yet, and the rules are right all the same.
- `check` calls the cook tool in a process of its own, as the editor does.
- No server for MCP, as ordered.

### Changed outside of `src/agent`

- `src/desk/desk.h`, end of `session.c`: `session_docs`, `session_script_state`, `session_kind_name`, `session_copy_scenes`.
- `src/script/qge_script.h`, end of `script_room.c`: `script_kind_name`.
- `src/platform`: `plat_log_into`, `plat_print`.
- `src/main.c`, `tools/lint_includes.py`, `tools/check.py`, `CMakeLists.txt`, `api/examples.lua`, `api/papers.lua`, `templates/`.

### Gate

Windows, on this PC, at the end. Another builder's checks ran at the same time for most of it.

| Command | Exit code | Last lines |
|---|---|---|
| `./check.cmd agent` | 0 | `143 commands: exit codes, one last line, at most 50 lines, no path and no address of this computer`, `PASS in 28.7 s` |
| the same with the graphics driver hidden (`VK_DRIVER_FILES=nothing.json`), before the last changes | 0 | `no picture of it was looked at, for there is no graphics card here`, `PASS in 10.1 s` |
| `./check.cmd fast` | 0 | `353 tests passed`, `PASS in 9.3 s`. The limit is 10 s, and next to another builder's checks it took 9.9 to 20.9 s and failed for that alone. My 23 tests are 5 of the 78 seconds of all tests |
| `./check.cmd _gcc` | 0 | `gcc accepts every file`, `PASS in 27.7 s` |
| `./check.cmd _fuzz` | 0 | `agent_input_fuzz clean: 493537 inputs`, `agent_scan_fuzz clean: 54511 inputs`, `PASS in 73.5 s` |
| `./check.cmd _sanitizers` | 0 | `353 tests passed`, `PASS in 46.6 s`, all rounds of the long tests |
| `./check.cmd portable` | 0 | `made again it is the same, byte for byte: 7587328 bytes of program, 5731586 bytes of files` |

**Faults planted.** Found by the small tests: turning of the camera forgotten in `aim`, flat cameras forgotten, a stick with the wrong sign, too few steps towards a point, a second game without `clips.txt`. Found by `./check agent`: exit code 0 after FAIL, a bot that never ends, a damaged checksum in a picture, a wrong command in a guide, `\r\n`, a part of a room one pixel beside its place, `clips.txt` not written. **Missed at first, and the gate made stronger:** all pictures of a sheet in the same place, texts of a room drawn beside their place, `clips.txt` not written.

**Looked at:** both templates; `tests/room`; the game below at start, middle and end, a sheet of 12, a part twice as large, 1920 x 1080; a game with a cooked figure, an image of its own and a model that is missing.

### Numbers

On this PC, with the graphics card: `check` of `tests/room` 0.3 s, `state` 0.1 s, `play` of 600 ticks with 200 imps 1.3 s, `shot` 1.3 s, of which nearly all is opening the graphics card, `shot --cpu` 0.2 s. A picture of 960 x 540 costs an agent about 700 tokens, a sheet of 12 about 1,430.

### A game made with nothing but the guide: every call that failed

"Lantern": one hero with a lamp, shades that come out of the corners, three lamps to light, a wall in the middle, won and lost, two bots that play it. What failed, and what became of it:

| # | Call | Why | Then |
|---|---|---|---|
| 1 | `play`, right after the first version | `tests/start.play` of the template still expected stamps | as it should be, the message was enough |
| 2 | `play`: `expect room.Mira.z < -5: it is -2.25` | my script walked too short a way | the message was enough |
| 3 | `play --bot`: "it is not down" | a bot has to say `up use` again and again | **repaired:** `down` and `up` may be repeated; a refused line shows its words |
| 4 | the same bot: `me:distance: other must be a thing, got a nil` | my mistake, but the trace named a line of a hidden file | **repaired:** the trace shows only the bot's own lines, and the message says what gives nil |
| 5 | `expect drawn` in the tick of a `press` | it is looked at after the tick, when the text was gone | **repaired:** the help says so |
| 6 | `shot --sheet` past the end of a recording | right, but the last line said "the game stopped" | **repaired:** "it ended in tick 846, so there is no picture" |
| 7 | `shot --bot tests/lit.lua` | `shot` had no `--bot` | **repaired**, in `state` too |
| 8 | `shot --out .qge/shots/a.png` | the folder was not there | **repaired:** it is made |
| 9 | `Q=$(cat .qge/program); $Q check` | a path with spaces, without quotes | **repaired:** the guide says so |
| 10 | `shot --at 400` after a script of 392 ticks, `--crop 600 300 480 270` with spaces | mine | the messages were enough |

Not failed, but worse, because nobody said anything: `play` left out bots in `tests/`; `me.position = ...` made a field that does nothing; a game that does not load produced mistakes that were none; a model that nobody has was only seen by whoever looked. All four are repaired. Then I wrote 20 typical mistakes into that game, one after the other: 17 are named with file, line and mostly the repair; a model and an animation that do not exist are named without the line; `state.hero = me` is allowed.

**What the picture showed and no test did:** the wall at the near side covered a quarter of the picture and the feet of the hero; the shades had the colour of the walls; "The cellar is bright" stood across the hero, and the cellar was not bright. After three small changes all four were gone. The guide has the first one as advice now.

### A whole session, as an agent sees it

```
$ qge new lamp
lamp, from the template empty (there is desk, empty):
  tests/start.play
  AGENTS.md    read this first
  CLAUDE.md
  main.lua
  project.qge
OK 5 files. It runs already: qge play lamp
[exit 0]

# it reads lamp/AGENTS.md, and writes main.lua, hero.lua, scenes/yard.scene and tests/start.play

$ qge check
ERROR scenes/yard.scene:7: game.kinds in main.lua has no "heroe". Did you mean "hero"?
FAIL 1 mistake in 2 .lua files, 1 scene and 1 test
[exit 1]

# scenes/yard.scene:7: kind = hero

$ qge check
ERROR hero.lua:5: me:distance: other must be a thing, got a nil. Something is not there: qge.find and qge.nearest give nil when there is nobody
FAIL it stopped in tick 1
[exit 1]

# hero.lua:5: find "bell" instead of find "bel"

$ qge check
OK 2 .lua files, 1 scene, 1 test written, 60 ticks without input
[exit 0]

$ qge play
ERROR tests/start.play:4: tick 140: expect state.rung == true: it is false
ERROR tests/start.play:5: tick 140: expect drawn "You did it": it is not on the screen
FAILED tests/start.play: 2 of 3 expectations were wrong, replay ./.qge/replays/start.replay
FAIL 1 of 1 test did not pass
[exit 1]

# tests/start.play: the bell is farther away than it had thought, so it walks longer

$ qge play
passed tests/start.play: 180 ticks, 3 expectations, hash 7e80d0e42f6863cb, replay ./.qge/replays/start.replay
OK 1 test
[exit 0]

$ qge state --input tests/start.play --path room
count room.hero = 1
room.Zoe = { x = 3.9999986, z = -2.999999 }
room.bell = { x = 4, y = 1, z = -3 }
room.floor = { x = 0, z = 0 }
OK tick 180, 4 values
[exit 0]

$ qge state --input tests/start.play --at 150 --diff 140
state.ticks = 150, was 140
room.Zoe.z = -0.4999995, was 0.3333339
OK from tick 140 to tick 150, 2 changes
[exit 0]

$ qge shot --input tests/start.play
./.qge/shots/start-180.png
OK tick 180, 960x540, about 700 tokens
[exit 0]

$ qge shot --input tests/start.play --sheet 0:180
./.qge/shots/start-0-180.png
OK 12 ticks from 0 to 165, 1536x716, about 1430 tokens
[exit 0]
```

### Not tested

- **An agent that knows nothing.** That is the second half of the gate and the technical director's. A02 stays open.
- `./check agent` on Linux by hand; it runs in `./check full` on GitHub.
- A real graphics card other than the one of this PC. Pictures of the same tick differ from card to card, so no test compares them with a file.
- A project that a person made, with many models. The figure in the gate is made by a script.
- PowerShell 5 with a path that has letters beyond ASCII. `check` in bash, PowerShell and cmd, through a pipe, is tested.

### For the others

- **Editor, one line:** `ed_new_project` in `src/editor/ed_files.c` has to call `agent_note_program(folder)` after `copy_tree`. The guide comes with the template, but without `.qge/program` it leads nowhere.
- **features.json:** A01 names `export`, so it stays open until 012, although the rest is proved by `./check agent`.
- **Editor and app:** whoever opens a game twice in one process has to call `text_init(arena, "", 0)` before `app_close`, or `src/text` keeps a font in memory that was given back. `app_close` would be the better place.
- **`api/qge.lua`:** has no format of papers (it is in `api/papers.lua`), no sentence for `qge.play`, `qge.cos` and `qge.sqrt`, and says of `me:play` that `qge run` writes `clips.txt`; `qge check` does too.
- **Wishes from the game:** how wide a text is, to centre it (order 014 may have it); looks for the two stamps; a new game in a room as a third template, since `empty` is a desk and an agent has to throw away most of it.
- **draw3d:** on a large single-coloured floor there are faint slanting stripes, which look like rings at 960 x 540. Easy to see with a plane of 16 x 12 metres and the usual sun.
- `hidden_state.c` says "after 1 reloads".
- `tests/start.play` of `templates/desk` plays the director's `game/`: whoever changes the first call there has to change it too. `./check agent` finds it.
- Earlier runs of my tests put small folders of `build/agent_test` into the recycle bin of drive D. The tests do not do that any more; I left the bin alone.
