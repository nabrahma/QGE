# Status

**2026-12-24. v0.1 (the desk game) is built and waits for the director's playtest. v0.2 (editor, 3D, action games) is being built.**

## Being built

| Order | Who | Where | State |
|---|---|---|---|
| [016 marks and fading](work/016-marks-and-fading.md) | engine-programmer | merged | [reviewed](work/016-review.md) and repaired 2026-12-24. The template became 295 lines |
| [010 Ember Hall](work/010-ember-hall.md) | gameplay-programmer | worktree `agent-ab53afec9a4f7649e` | step 1 merged 2026-12-24 (one room, the keeper, husks, 8 tests) and given to the director: `D:\For coding\QGE\play`, `.\qge.exe run ember-hall`. Its questions to them stand below. Step 2 (Spitter, Warden, embers) is being built |
| [018 slow time](work/018-slow-time.md) | engine-programmer | | ordered; starts when 007 has reported |
| [007 Scene screen](work/007-scene-screen.md) | tools-programmer | worktree `agent-a1ee60a87d6633db7` | nearly done: rooms play in the editor with the timeline; scenes in tabs with camera, tree, choosing, undo; moving, turning, scaling, adding, copying, the inspector; F5 plays the open scene; assets make themselves ready; files are dragged into the room; a robot builds 40 things with every tool and undoes all of it, a monkey does 20,000 things. Left: marks in the inspector and under the mouse, a kind's own numbers in the inspector, the bench with 1,000 things, documents, report. Then review, `ui-designer`, `qa-tester` |
| [015 room template](work/015-room-template.md) | gameplay-programmer | merged | done: 313 lines of Lua, the bot wins in 2,294 ticks, who does nothing falls. Its wishes became [016](work/016-marks-and-fading.md), its two engine faults went to 009 and 007 |
| [017 a stranger makes a game](work/017-stranger-test.md) | the technical director | `D:\For coding\QGE\stranger\desk` and `room` | **round 1 passed 2026-12-24:** two agents that knew nothing made two whole games in 6 and 14 minutes. What stood in their way is repaired or stands in 013 and 016. Round 2 with new agents and new wishes after those two |
| [013 papers of your own](work/013-papers.md) | engine-programmer | worktree `agent-abd2d4501aaac34c7` | step 1 merged (stamps of a game's own, `qge.hold`, `qge.clear_stamps`, `on_draw_under`): the hotel of 017 got a stamp "A LIE" with one line. Steps 2 to 5: pictures and colours on papers, pages, files, documents |

Worktrees are in `.claude/worktrees/`, the technical director's own is `agent-a79394d0990ed5ac5`. GitHub has only `main`; builders do not push, they send one line per green step and the technical director merges.

## Next

1. **GitHub was green for the first time on 2026-12-24 with e62a0ab** (run 51592128451), and the director's folder stands there, built and tried. Nothing newer is pushed: my branch holds half of 016. When 016 is whole: `ready`, push, watch the run, then the director's folder follows (`git -C <folder> merge --ff-only origin/main`, build there, open the editor once).
2. The director asked on 2026-12-24 how long until it feels finished like Godot: told 3 to 5 days for all planned features at this pace, then one or two weeks of making games with it.
3. When one of the three builders is done: [011 the look of Ember Hall](work/011-ember-hall-look.md). After 007 and 013: [008 Document screen](work/008-document-screen.md). Then [012 export](work/012-export.md) (written).
4. To remember: once, with 2 GB of memory left, `_images` ended with an access violation in `draw3d_gpu`, just after `light_at_known_angles`. Not seen again. If it comes back, look for memory that is used without asking whether it was given.
5. Small: the editor's tests open the editor about 50 times, 1 to 2 s each. Make opening cheaper before `fast` reaches its limit of 10 s again. `fast` measures 7.6 to 8.2 s on a quiet PC on mains power; while builders compile it takes longer, that is no fault.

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

0. **Play Ember Hall, the first room** (`cd "D:\For coding\QGE\play"`, `.\qge.exe run ember-hall`): does a hit feel good? Is it fair when a husk strikes although you just hit it? Does the camera that leans towards the mouse help or annoy? Is it too dark? Do the sounds annoy?
1. **Open the editor** (`edit.cmd`), make a project from "desk", change a line while it plays, drag the time back. What feels wrong?
2. **Play the desk game for ten minutes** (`.\build\qge.exe run game`): does handling the paper feel good?
3. Look at `build\pictures` after `.\check.cmd slice`: is the text sharp at every size?
4. Look at `build\images\desk_cpu.ppm`; if it is right, run `.\check.cmd bless`.
5. Measure on a Steam Deck, or on a laptop with Intel graphics. Nothing is known there.
6. Make the GitHub repository private.

## v0.1, as proved on 2026-12-23

M0 to M8 done, M9 waits for the playtest. 139 tests on Windows, 140 on Linux, 22 digests equal in every build, 60 s of fuzzing per parser, 30 minutes replayed in another process. Details: `modules/v0.1-notes.md`.
