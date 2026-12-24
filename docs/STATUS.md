# Status

**2026-12-24. v0.1 (the desk game) is built and waits for the director's playtest. v0.2 (editor, 3D, action games) is being built.**

## Being built

| Order | Who | Where | State |
|---|---|---|---|
| [014 sounds, music, places on the screen](work/014-sound-and-screen.md) | engine-programmer | worktree `agent-aa564ecaa70adbaae` | points 1 to 3 and 7 merged: sounds of the project, options, music, no black window. Now `to_screen` (also with a thing instead of a place, so that a bar does not tremble), fog, square pixels, `slice`; then 016. A minute of the test room to listen to: `build/test_room.wav`. The same builder made 005 and repaired its [12 faults](work/005-review.md), all merged |
| [007 Scene screen](work/007-scene-screen.md) | tools-programmer | worktree `agent-a1ee60a87d6633db7` | steps 1 and 2 merged: rooms play in the editor with the timeline; scenes open as rooms in tabs, with camera, tree, choosing, undo. Now step 3: moving, adding, the inspector. Agreed: the text of a scene is the truth, the world a view of it (changes decision 7); `session_start_in`, `script_kinds`, `room_box`, `room_art_name` are added; step 4 starts `qge cook` when a file in `assets/` changes, and calls `agent_note_program` for new and opened projects |
| [015 room template](work/015-room-template.md) | gameplay-programmer | merged | done: 313 lines of Lua, the bot wins in 2,294 ticks, who does nothing falls. Its wishes became [016](work/016-marks-and-fading.md), its two engine faults went to 009 and 007 |
| [009 commands for agents](work/009-agent-commands.md) | engine-programmer | worktree `agent-abd2d4501aaac34c7` | merged and [reviewed](work/009-review.md); the same builder repairs the 14 faults since 13:20 on 2026-12-24 |

Worktrees are in `.claude/worktrees/`, the technical director's own is `agent-a79394d0990ed5ac5`. GitHub has only `main`; builders do not push, they send one line per green step and the technical director merges.

## Next

1. **Look at the newest run on GitHub first.** Windows is green since d6ccc49. On Linux `full` failed in run 51536079875 on memory that a test did not give back; repaired in 6b3d5a0, and every test on every system now counts the blocks that are out. `selftest` there is still to be seen (its copies were made quicker in 320a20a). When a run is green, the director's folder follows (`git -C <folder> merge --ff-only origin/main`).
2. When the review of 009 is repaired: the real test of 009. Fresh agents get only a folder made by `qge new` and a wish for a small game, one for a desk and one for a room; count the calls that failed.
3. After 014: [016 marks, fading, text in the middle](work/016-marks-and-fading.md) by the same builder. Then the sample game [010 Ember Hall](work/010-ember-hall.md) with [011 its look](work/011-ember-hall-look.md). After 007: [013 papers of your own](work/013-papers.md), then [008 Document screen](work/008-document-screen.md). Then [012 export](work/012-export.md) (written).
4. Small: the editor's tests open the editor about 50 times, 1 to 2 s each. Make opening cheaper before `fast` reaches its limit of 10 s again. `fast` measures 7.6 to 8.2 s on a quiet PC on mains power; while builders compile it takes longer, that is no fault.

## Done in v0.2

- **rooms in Lua** (order 005, merged, in review): a hero, imps and arrows in forty lines, played with mouse, keys or gamepad, undone, saved and replayed. `tests/room`; draw it with `build/shots tests/room <folder>`.
- **commands for agents** (order 009, merged, in review): `qge new, check, play, shot, state, api, help`.
- **editor** (order 001, merged): projects, files, code with help and undo, play with a timeline one can drag back, messages, earlier versions of every file. A robot looks for lost texts. `qge.exe` with a double click, or `edit.cmd`.
- **one file, import** (order 004, merged): `qge.exe` is 13 MB with everything inside, no installer. `qge cook` imports `.glb`, `.png`, `.jpg`, sheets, `.wav`, `.ogg`.
- **world** (order 003, merged): things, scene files, movement, touches, questions, ways, camera, saves. 200 enemies in 0.43 ms per tick. Equal in four builds on Linux.
- **draw3d** (order 002, merged; since 2026-12-24 floors no longer shade themselves in rings): models, sprites, sun and shadow, lamps, fog, sparks, bloom, poses, picking. 100 figures with 32 lamps at 1920x1080: 3.3 ms on the RTX 3060, 7.6 ms on the Radeon. `docs/images/room.png`. Green on Linux.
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
