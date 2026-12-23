# Status

**2026-12-23. v0.1 (the desk game) is built and waits for the director's playtest. v0.2 (editor, 3D, action games) is being built.**

## Being built

| Order | Who | Branch | State |
|---|---|---|---|
| [001 editor window](work/001-editor-window.md) | tools-programmer | `worktree-agent-a0923f3265ecfebad`, 771677a | built and checked; waits: repair after [001-review](work/001-review.md) starts when two of the others are done. The builder has merged the list and changed nothing yet |
| [002 draw3d](work/002-draw3d.md) | graphics-programmer | `worktree-agent-a865619c79dae4067` | done at fdc3ded, looks very good (`build/room` there); in review. Linux not run yet |
| [003 world](work/003-world.md) | engine-programmer | `worktree-agent-a95497c7b9fb98e35` | complete but for the bench and the report |
| [004 one file, import](work/004-one-file.md) | pipeline-programmer | `worktree-agent-af659e2677ab3d026, CI on 004-one-file` | complete but for CI, `selftest` and the report |

Worktrees are in `.claude/worktrees/`, the technical director's own is `agent-a79394d0990ed5ac5`. Research for the next steps is done: [combat feel](research/combat-feel.md) for order 010, [agent-made games](research/agent-made-games.md) for [order 009](work/009-agent-commands.md), which is written.

## Next

1. When 001 to 004 report: `reviewer` for each, `ui-designer` for the pictures of 001 and 002, `qa-tester` for 001. Merge in the order 003, 004, 002, 001.
2. Write order 005 (kinds and `me` in Lua, input actions, gamepad) and 006 (the world in `Session` and in the picture), from the reports of 002 and 003.
3. Then 007 Scene screen, 008 Document screen, 009 commands for agents, 010 sample games, 011 look and sound, 012 export.

## Done in v0.2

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
