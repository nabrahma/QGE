# Status

**2026-12-24. v0.1 (the desk game) is built and waits for the director's playtest. v0.2 (editor, 3D, action games) is being built.**

## Being built

| Order | Who | Where | State |
|---|---|---|---|
| [005 world in Lua](work/005-world-in-lua.md) | engine-programmer | worktree `agent-aa564ecaa70adbaae` | in `main`: kinds, `me`, room and world in the session (0b0099b), actions, sticks and gamepads (6c6d422). Left: long runs, the picture of the room, documents, report. Sends one line per green step; the technical director merges each into `main`. Approved changes to the order: a removed thing stays `gone` after loading, `input.pressed` stays a yes/no that can also be called |
| [009 commands for agents](work/009-agent-commands.md) | engine-programmer | worktree `agent-abd2d4501aaac34c7` | step 1 is in `main` (5d43e23): `qge new, check, play, shot, state, api, help`. Left: rooms in these commands (`qge check tests/room` still fails, because scenes are not handed over), tests, fuzz targets, `./check agent`, report |

Worktrees are in `.claude/worktrees/`, the technical director's own is `agent-a79394d0990ed5ac5`. GitHub has only `main`; builders do not push. Research for the next steps is done: [combat feel](research/combat-feel.md) for order 010, [agent-made games](research/agent-made-games.md) for [order 009](work/009-agent-commands.md), which is written.

## Next

1. `./check full` passed on GitHub's Linux for the first time at e607bb9 (run 51410162204); W02 is proved. That run was still red, because `selftest`, which comes after it, did not configure; repaired in 8c61cec. **Look at the newest run first.** When it is green, the director's folder follows (`git -C <folder> merge --ff-only origin/main`). Run `selftest` here after a change to `CMakeLists.txt` or `check.py`.
2. When 005 and 009 report: `reviewer` for each, then the real test of 009 (a fresh agent gets only a folder made by `qge new` and a wish for a small game). Then [007 Scene screen](work/007-scene-screen.md) (written; needs step 2 of 005), [013 papers of your own](work/013-papers.md) and [008 Document screen](work/008-document-screen.md) (both written), the sample game [010 Ember Hall](work/010-ember-hall.md) with [011 its look](work/011-ember-hall-look.md) (both written, need 005 and 009), 012 export.
3. The editor's Play cannot play a room yet: it needs `session_set_scene` for the scenes and `SESSION_SAVE_BYTES` in place of `PLAY_SAVE_BYTES`. `input_now` in `ed_play.c` must pass the sticks. Part of order 007.
4. Small: the editor's tests open the editor about 50 times, 1 to 2 s each. Make opening cheaper before `fast` reaches its limit of 10 s again.

## Done in v0.2

- **editor** (order 001, merged): projects, files, code with help and undo, play with a timeline one can drag back, messages, earlier versions of every file. A robot looks for lost texts. `qge.exe` with a double click, or `edit.cmd`.
- **one file, import** (order 004, merged): `qge.exe` is 13 MB with everything inside, no installer. `qge cook` imports `.glb`, `.png`, `.jpg`, sheets, `.wav`, `.ogg`.
- **world** (order 003, merged): things, scene files, movement, touches, questions, ways, camera, saves. 200 enemies in 0.43 ms per tick. Equal in four builds on Linux.
- **draw3d** (order 002, merged): models, sprites, sun and shadow, lamps, fog, sparks, bloom, poses, picking. 100 figures with 32 lamps at 1920x1080: 3.3 ms on the RTX 3060, 7.6 ms on the Radeon. `docs/images/room.png`. Green on Linux.
- Fonts: several at once, with a code font and icons. `src/ui`: widgets, menus, a code field with undo and completion, tested by a robot.
- `platform`: keys, letters, clipboard, folders, dialogs, child processes. `base`: our own text files.

## Questions for the director

1. **Open the editor** (`edit.cmd`), make a project from "desk", change a line while it plays, drag the time back. What feels wrong?
2. **Play the desk game for ten minutes** (`.\build\qge.exe run game`): does handling the paper feel good?
3. Look at `build\pictures` after `.\check.cmd slice`: is the text sharp at every size?
4. Look at `build\images\desk_cpu.ppm`; if it is right, run `.\check.cmd bless`.
5. Measure on a Steam Deck, or on a laptop with Intel graphics. Nothing is known there.
6. Make the GitHub repository private.

## v0.1, as proved on 2026-12-23

M0 to M8 done, M9 waits for the playtest. 139 tests on Windows, 140 on Linux, 22 digests equal in every build, 60 s of fuzzing per parser, 30 minutes replayed in another process. Details: `modules/v0.1-notes.md`.
