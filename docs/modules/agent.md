# M23 agent: the commands without a window

`qge new`, `check`, `play`, `shot`, `state`, `api`, `art`, `look`, `blender`, `export` and `help`. A coding agent, a test or a person in a shell makes a game with them. `export` makes the finished game: [`ship.md`](ship.md).
Contract: this page and `qge help <command>`; the code around it: `src/agent/agent.h`. Reasons: [`../research/agent-made-games.md`](../research/agent-made-games.md). Order and numbers: [`../work/009-agent-commands.md`](../work/009-agent-commands.md).

## The idea

- **The game does not know who plays.** Every command opens the project as the window does (`App`, `Session`, `SimRules`) and steps it with the same `InputFrame`. Only the hands differ: a script, a bot, a recording, or nobody. So what a test proves is true in the window, and `qge replay` of the window plays what `qge play` recorded.
- **The text is the interface.** Whoever reads it has nothing else. So a mistake says where it is and how to repair it, a wrong name is told the nearest right one, and what is not known is said to be not known.
- **Nothing is silent.** An unknown word, a tick past the end, a path that nobody has: each is an error. `OK` cannot be printed after an `ERROR`; `end_ok` checks it.

## What is printed is a contract

| | |
|---|---|
| Exit code | 0 = OK. 1 = the game or a file has a mistake. 2 = the command was not right |
| Last line | `OK ...` or `FAIL ...`, always, and nothing after it |
| `ERROR file:line: what. The repair` | file and line when they are known. Makes the command fail |
| `WARNING ...` | works, but is probably not meant so. Does not make it fail |
| Length | 40 lines, 8 mistakes and 8 warnings, but never more than 48 together (`qge api` alone: 64), then `... 12 more, use --all`. Warnings are counted apart and come last, just before the last line, so they hide no mistake |
| Never | times (but for `play --times`, which is there for them), paths of this computer, addresses: the same command prints the same text again. Lines end with `\n`, also on Windows, also in a pipe |

Change these texts only with a reason in the report: agents and `./check agent` read them.

## What a value is

`qge state`, `expect` and a bot see what Lua sees.

- A field of a thing is its own, else the one in the table of its kind; `room_of_kind` finds that. `qge state` writes `(kind)` behind it, on the line that counts the kind and with `--path room.Zoe`. Functions and what is there twice (`Hero.__index = Hero`) are left out.
- nil is nothing: `expect a.b ~= nil` fails for a name that is not there and for a property that is empty, such as `parent`.
- Texts are compared whole. In a message a text of more than 150 bytes ends in `...`. A line break or a tab in it is a space.
- `expect drawn` counts what `on_draw` wrote unless its alpha is below 16 or it lies wholly outside of the canvas.
- When there are more than 65,536 values, what is not found is an error and not nil.

## The files

| File | What |
|---|---|
| `agent.c` | the command line, the one way to print, the nearest word |
| `project.c` | `new`: copies a template, writes `.qge/program` and `project.qge` |
| `check.c` | `check`: loads, cooks `assets/`, counts what the engine has places for, reads every file, plays 60 ticks in which nobody does anything, saves and loads a second game all the time and compares. In scenes it finds what is said in vain: unknown blocks, fields that no script reads, a camera that follows nobody, models and images that are missing. Then those of the kinds that stand in no scene and that a script makes: their name stands in quotes, or `qge.spawn` gets a name that is put together. `scan.c` finds those that a script gives as a plain text: `me.sprite = "crow"`, the fields of `qge.spawn`, `image` in `qge.sparks`. A name that is put together is only known when its line runs |
| `scan.c` | reads Lua without running it: functions, kinds, scenes, papers and sounds that do not exist, `math` that differs between PCs, locals that change, functions of the game that nobody calls, fields of `state` that are read and never set, colours whose last two digits are 00. What exists it is told by `check.c` |
| `play.c` | `play`: the tests, what they expect, the recording |
| `walk.c` | a game tick by tick in somebody's hands. `check`, `play`, `state` and `shot` are visitors that look after each tick |
| `input.c` | the words of a script, and the hand that turns them into an `InputFrame` |
| `bot.c` | a Lua file that is asked in every tick what it does |
| `look.c`, `room.c` | everything a game remembers as lines `path = value`; what changed; what `expect` compares |
| `shot.c`, `png.c` | pictures |
| `help.c` | `help` and `api`. `api` is read from `kit/api/qge.lua`, scene names from the tables of `src/world`, so they cannot go stale |

Next to the code: `kit/api/examples.lua` has an example for every function (a test runs them), `kit/api/papers.lua` the format of papers, which `kit/api/qge.lua` does not say. `kit/templates/*/AGENTS.md` is the guide.

## Input

`<tick> <word> ...`, one thing per line; `qge help play` has the list. The first tick is 1. What is expected in tick n is looked at after tick n.

- `mouse`, `click`, `drag` and `wheel` are places on the canvas of 1920 x 1080.
- `0 set state.room = "hearth"`, or `--set room=hearth` for `play`, `shot` and `state`: a value in `state` after `new_state` and before the first room and `on_start`. Only what `new_state` made, and only a value of the same type: a number, a text, true or false. `script_set_first` does it, for every start of that `Session`; so whoever makes a second one gives it the same. The command goes before the script. A recording begins with a save, so it knows.
- `move x y` and `aim x y` are places on the ground, `x z` in a side room: a second number above 0 is away from the camera, or up. A window sends a stick and a cursor instead, so `room_hand` turns them into those with the camera of that tick (`world_view`), and the game cannot tell the difference. A point outside of the picture is aimed at from the edge.
- `press`, `down` and `up` take `attack special dash use first second menu`. `down` and `up` may be said again; pressing what is held is an error for `key` and `button`, because a script that does it has lost count.
- A bot says the same words without the tick. It gets a copy of the state, and the functions that only look: `qge.paper`, `qge.papers`, and those of a room. It is not asked during a drag, nor in the tick after a click or press, so it writes `tick >= 600` and never `tick == 600`.
- `.play`, `.lua` and `.replay` can stand behind `--input` in `play`, `state` and `shot`. The file is looked for from here, then in the game, then in its `tests/`; `state` and `shot` say `played by <file>` in the first line, `play` in its last ones. A test that `play` finds by itself is `<game>/tests/<name>` and nothing else.
- `\` in a path is `/`. The mark in front of UTF-8 is skipped. UTF-16 is an error that says how to repair it: PowerShell 5 writes it with `>`.

## Recordings

- `play` writes `.qge/replays/<whole name>.replay`: `start.play.replay` and `start.lua.replay` are two games.
- After a run the game is played a second time and saved, reloaded and loaded all the time: the first 3,600 ticks (`WHOLE_TICKS`), also those of a recording with its seeds and saves, and with `--all` every one. `on_draw` is called in the same ticks, then once a second, and whenever something is expected. The line that `play` prints says what was left out. When memory ends before (a million ticks, or 64 parts of a recording) the line says up to which tick it was tried.
- `--out` takes only `.replay` for `play` and only `.png` for `shot`. It replaces a file only when it begins like a recording, or is a picture with the text `Software: qge shot` in it.

## When, and how often

- `qge state --path state.phase --changes`: a line for every tick in which this one value became another. Of a table it says how many are in it. Before that, somebody asked for it 488 times, tick by tick.
- `qge play --input win.lua --seeds 20 --show state.won,state.home`: twenty games with the seeds from `--seed` on, a line for each with what these are at its end. Only the first one is played again for saving and loading, so the others cost only themselves. Each leaves a recording, `win.lua.3.replay`, and `--seed 3` plays it alone. A name that a game has not is `nil`, and a mistake when no game has any of them. A recording is the same game every time, so `--seeds` refuses it.
- What `--show` says is looked up before `survives_reload` plays the game again.
- `qge api` for a name that nothing is near to names the functions with one of its words: `measure_text` finds `qge.text_size`.

## Pictures

`--sheet` ends where the game ends: then its last picture is the last tick, empty rows are left out, and the OK line says `where it ended`. When the game ended before the first picture there is no file, and that is an error.

`shot` calls `app_draw`, as the window does, into a texture, and reads it back. Without a graphics card, or with `--cpu`, the slow reference of `src/draw2d` draws papers and texts to the same picture. A room has no such reference: then it is missing in the picture, and a WARNING says so.

A room is always drawn whole, because the camera belongs to the whole picture, and `--crop` cuts out of that. So a part of a room is at most twice as large as on the canvas. A part of a desk is drawn new at any size.

## Traps

- **Lists are checked when a game is opened** (`everything_fits`): more scenes, models or images than the engine has places for are an ERROR. A new kind of file with a limit needs its line there.
- **One cook at a time.** `qge check` holds `.qge/check.lock` until `clips.txt` is written, `qge cook` holds `<to>.lock` beside that folder, so the editor's cook waits too. The locks are the system's (`plat_lock`): they are gone with the program that held them, the empty files stay. Others wait 30 s and then say who it is. `check` cooks before it reads the scripts, because they name sounds. When the cook did not succeed, nobody knows which sounds there are, and `check` says nothing about their names.
- **`check` cooks `assets/` and writes `clips.txt`** when a model has new animations; the other commands only read, or a recording would change under their hands. It is a part of the rules: whoever makes a second `Session` gives it `session_set_clips`, or it goes on differently.
- **`play --words de`** draws every tick and adds what `words_of` did not know to `languages/de.txt`, then the papers, the stamps and the pause screen (`WORDS_OF_PAUSE`). It never changes a line that is there, and reads the file again just before it writes, for the tests may take minutes and somebody may translate meanwhile. `check_words` reads every file and looks for letters that the font lacks. `check` calls `qge cook` first, which makes the Chinese and Japanese ones, also when there is no `assets/`; `shot` says when some are missing.
- **`expect drawn` knows what was written, not what can be seen.** A text under a paper or behind another one counts as drawn. That is what pictures are for.
- `walk_close` tells `src/text` to forget its font before `app_close` gives the memory back. A second command in the same process would read freed memory otherwise.
- `scan.c` and `input.c` are fuzz targets. They must not open files or start SDL: `check.c` hands them what they need.
- The memory of a walk is 192 MB from `malloc`, not from `plat_allocate`, which touches every page and made short commands slow.
- Tests that need a folder use `begin(name)` and `clean()`. `plat_remove` sends folders to the recycle bin on Windows, 0.6 s each.
- A new word for scripts: the table in `input.c`, `help.c`, a case in `agent_reads_what_a_player_does`. The guides of `empty` and `desk` keep to one line of difference, that of `room` says what they have in common in the same words; `./check agent` compares them and runs every command they name.

## Checks

`./check agent` makes a project of `empty` and of `desk`, breaks it in 16 ways, plays, replays, draws, reads, tries the guide's commands and the shells. Then the bot of the template `room` has to win, and it plays and draws `tests/projects/room`. It decodes the pictures with zlib and not with our code. Without a graphics card it leaves out the room's picture and says so.
It also has one check for each fault of [the review](../work/009-review.md) (`FAULTS`); each fails with the program of before its repair.
`./build/engine_tests --filter=agent` has the 30 small tests, `./check _fuzz` the two parsers.
