# Status

**2026-12-25. v0.1 (the desk game) is built and waits for the director's playtest. v0.2 (editor, 3D, action games) is being built.**

## On the branch `duet`

Work done in the cloud while the director's PC rests, from 2f8a333 on. The director looks at it and merges it into `main`; nothing else goes there from it.

| Order | State |
|---|---|
| [011 the look of Ember Hall](work/011-ember-hall-look.md) | done 2026-12-25: figures, hall, sounds, two loops. Reviewed by a reviewer and a designer, their points are repaired. Open: somebody has to listen to it |
| [012 export](work/012-export.md) | done 2026-12-25, with the button in the editor. Open: start an exported game on a real Windows PC, and five decisions in its report |
| Shift and Alt on Windows | repaired 2026-12-25. `windows.h` has its own `MOD_SHIFT` and `MOD_ALT`, so the editor heard Alt when Shift was held, and the other way round. It is wrong on `main`, too, until `duet` is merged |
| [018 slow time](work/018-slow-time.md) | done: points 6 to 9 on 2026-12-25 (`--set`, `input.gamepad`, `--times`, long games), 3 and 10 on 2026-12-26 (what hangs on a leaning thing leans with it, angles without a limit). The director may find other versions of 3 and 10 on the PC: this one's files stand in the report |
| [007 Scene screen](work/007-scene-screen.md) | done 2026-12-26: every fault and every design point of its review, and the six of [a second look](work/007-review.md) |
| [013 papers](work/013-papers.md) | done 2026-12-26: steps 4 and 5, [reviewed](work/013-review.md) and repaired |
| [008 Document screen](work/008-document-screen.md) | done 2026-12-26, with the slip of the desk game made in it, [reviewed](work/008-review.md) and repaired |
| [017 a stranger makes a game](work/017-stranger-test.md) | done 2026-12-26: rounds 2 to 4, six games. What they went round is there now: `state --changes`, `play --seeds --show`, `qge.text_size`, a width for `qge.draw_text` |
| The four features that were open | done 2026-12-26: a figure exported by Blender itself (I01), assets that import themselves (I02), the stranger (A02), the program alone (X01). All of `features.json` is true |
| The real window | tried 2026-12-26 on Linux with a real X server and a real mouse moved by a program: Document screen, Scene screen, Play, Export, the finished game with its pause screen. On Windows and by a person's hand: nobody yet |

## Being built

| Order | Who | Where | State |
|---|---|---|---|
| [016 marks and fading](work/016-marks-and-fading.md) | engine-programmer | merged | [reviewed](work/016-review.md) and repaired 2026-12-24. The template became 295 lines |
| [010 Ember Hall](work/010-ember-hall.md) | gameplay-programmer `ab53afec9a4f7649e` | merged 2026-12-25, whole | [reviewed and tested](work/010-review.md): nine faults. Eight are repaired on `main` (3f00447 to 3b455a3), the ninth, the names of a gamepad's buttons, on `duet`. The director's copy in `D:\For coding\QGE\play` is still the first room: replace it after that |
| [018 slow time](work/018-slow-time.md) | engine-programmer `af499e46c44544fcc` | worktree `agent-af499e46c44544fcc` | points 4 and 5 merged; point 1 (`qge.slow`) nearly green; then 2, 3, 10, 6 to 9 |
| [007 Scene screen](work/007-scene-screen.md) | done: 491e612; repaired on `duet` | merged 2026-12-25, repair round on `duet` 2026-12-26 | C1 to C7, U1 to U7 and the designer's twelve points of [the review](work/007-review.md) are done, the report says which files |
| [015 room template](work/015-room-template.md) | gameplay-programmer | merged | done: 313 lines of Lua, the bot wins in 2,294 ticks, who does nothing falls. Its wishes became [016](work/016-marks-and-fading.md), its two engine faults went to 009 and 007 |
| [017 a stranger makes a game](work/017-stranger-test.md) | the technical director | `D:\For coding\QGE\stranger\desk` and `room` | **round 1 passed 2026-12-24:** two agents that knew nothing made two whole games in 6 and 14 minutes. What stood in their way is repaired or stands in 013 and 016. Rounds 2 to 4 on `duet`: done |
| [013 papers of your own](work/013-papers.md) | steps 1 to 3: engine-programmer; 4 and 5: `duet` | steps 1 to 3 merged; 4 and 5 on `duet` | done 2026-12-26: pictures, pages, `qge.draw_image`, and a second desk game in `tests/border`. The report says which files |

Worktrees are in `.claude/worktrees/`, the technical director's own is `agent-a79394d0990ed5ac5`. GitHub has only `main`; builders do not push, they send one line per green step and the technical director merges.

## Next

1. **GitHub: e62a0ab was green everywhere on 2026-12-24**, and the director's folder stands there, built and tried. Red since then, each time for another reason in the checks and never in the engine: hashed padding, sanitizers too slow for a small machine, padding again (now found by `gaps()` in `_gcc`), and on 8e66f62 a test whose game had a random seed (one crowd in sixty pushed the hero too far; `--robot_seed=19` shows it). When the newest run is green: `git -C <folder> merge --ff-only origin/main`, build there, open the editor once, replace the copy in `play`, tell the director.
2. The director asked on 2026-12-24 how long until it feels finished like Godot: told 3 to 5 days for all planned features at this pace, then one or two weeks of making games with it.
3. [011 the look of Ember Hall](work/011-ember-hall-look.md) is done on `duet`. So are [012 export](work/012-export.md) and [008 Document screen](work/008-document-screen.md).
4. The rare crash of the picture tests was a thread inside NVIDIA's driver (decision 13); each test has a process of its own now. If `CRASH` ever stands in `build/ready/*.log` again, its lines name the function.
5. Small, on `duet`: opening the editor in a test takes a quarter of the time in the system that it took before, because memory that nobody touches is not brought in any more without a window. `fast` measured 7.6 to 8.2 s on a quiet PC before the new tests came: measure it again there.
6. Small, seen in the real window: F5 in `crypt.scene` of the room template plays the crypt, but whoever falls there wakes up in the hall, because `state.room` begins as "hall". Ember Hall had the same and asks the open scene now (`place` in `[scene]`). The template could do so too, for three more lines that a beginner has to read.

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
