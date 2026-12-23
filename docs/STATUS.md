# Status

**2026-12-23. v0.1 (the desk game) is built and waits for the director's playtest. v0.2 (editor, 3D, action games) is being built.**

## Being built

| Order | Who | Branch | State |
|---|---|---|---|
| [001 editor window](work/001-editor-window.md) | tools-programmer | `worktree-agent-a0923f3265ecfebad`, 771677a | repair nearly done: seven ways to lose a text, then the look, see [001-review](work/001-review.md) |
| [004 one file, import](work/004-one-file.md) | pipeline-programmer | `worktree-agent-af659e2677ab3d026, CI on 004-one-file` | CI green; reviewed: six faults, repairing |

Worktrees are in `.claude/worktrees/`, the technical director's own is `agent-a79394d0990ed5ac5`. Research for the next steps is done: [combat feel](research/combat-feel.md) for order 010, [agent-made games](research/agent-made-games.md) for [order 009](work/009-agent-commands.md), which is written.

## Next

1. **GitHub's Linux run was red since 11:50 on 2026-12-23.** Three causes, one after the other: `readlink` in `desktop.c`, four lines in `draw3d/test_model.h`, and random numbers drawn in an open order, which hid a real fault: whoever ran into a sharp corner slid out of it again, up to 25 mm. All repaired; `_gcc` and `tools/lint_random.py` keep the first and the last from coming back. Watch the run. The director's folder follows when it is green, then W02 passes. Then merge 004 (reviewed, six faults, repairing) and 001 (repaired, being checked on branch `001-editor`).
2. [Order 005](work/005-world-in-lua.md), kinds and `me` in Lua, the world in `Session` and in the picture: written, starts when 004 is merged. It includes 006.
3. Then 007 Scene screen, 008 Document screen, 009 commands for agents, 010 sample games, 011 look and sound, 012 export.

## Done in v0.2

- **world** (order 003, merged): things, scene files, movement, touches, questions, ways, camera, saves. 200 enemies in 0.43 ms per tick. W02 passes once `./check full` is green on Linux.
- **draw3d** (order 002, merged): models, sprites, sun and shadow, lamps, fog, sparks, bloom, poses, picking. 100 figures with 32 lamps at 1920x1080: 3.3 ms on the RTX 3060, 7.6 ms on the Radeon. `docs/images/room.png`. Linux: CI of the merge.
- Fonts: several at once, with a code font and icons. `src/ui`: widgets, menus, a code field with undo and completion, tested by a robot.
- `platform`: keys, letters, clipboard, folders, dialogs, child processes. `base`: our own text files.

## Questions for the director

1. **Play the desk game for ten minutes** (`.\build\qge.exe run game`): does handling the paper feel good?
2. Look at `build\pictures` after `.\check.cmd slice`: is the text sharp at every size?
3. Look at `build\images\desk_cpu.ppm`; if it is right, run `.\check.cmd bless`.
4. Measure on a Steam Deck, or on a laptop with Intel graphics. Nothing is known there.
5. Make the GitHub repository private.

## v0.1, as proved on 2026-12-23

M0 to M8 done, M9 waits for the playtest. 139 tests on Windows, 140 on Linux, 22 digests equal in every build, 60 s of fuzzing per parser, 30 minutes replayed in another process. Details: `modules/v0.1-notes.md`.
