# QGE rules

QGE is a C17 engine with its own editor, for two kinds of game: desk games like Papers, Please and action games seen from above like Hades. Nothing else.

`docs/README.md` says where everything is written. `docs/STATUS.md` says where we are. Your work order is in `docs/work/`. Open `PRD.md` and `docs/blueprint.md` only at the section you need.

## Commands
- `./check fast` after every change (on Windows `.\check.cmd fast`), `./check ready` before a push (two minutes, one answer; on Linux it is `./check full`). One test: `./build/engine_tests --filter=<name>`.
- In a worktree, first `export QGE_DEPS=<path of the main folder>/.deps`, or SDL is built a second time.
- `./build/qge run game` plays, `./build/qge edit` opens the editor. `./build/shots game <folder>` draws pictures without a window.

## Always
- Engine code is C17. C++ only in `tools/cook/`. Flags include `-ffp-contract=off`, warnings are errors. Game code is Lua 5.5.
- Edit only the modules your work order names, their shaders and their tests. `tools/lint_includes.py` knows which module may use which.
- `game/` belongs to the director. Edit it only when the order says so, and never to hide an engine bug.
- Public headers and `api/qge.lua` are contracts. Add to them as your order says. To change what is there, say so in the report first.
- For fast code, write the slow reference first and test one against the other.
- Plain structs and functions. No inheritance, no callbacks where a switch will do, no interface with a single implementation.
- While a game runs: no `malloc`, no file access on the main thread, no pipeline creation. The editor may load when a project or scene is opened.
- `src/sim/`, `src/desk/`, `src/world/` and scripts read no clock, file, pointer value, thread ID or global random state. Floats in `src/world/` follow PRD R10. In scripts, everything worth saving lives in `state` or in a thing.
- Comments say why, in plain words. Copy the style of the file next to yours.
- Write code files with LF. Never write temporary files on drive C.

## Never
- Edit `tests/goldens/`, expected hashes or limits. Never run `./check bless`.
- Weaken, skip or delete a failing test. Report it.
- Edit `engine-reference-kit/`. Copy from it instead.
- Add a dependency that is not in the PRD, or copy code without a permissive licence file. Record source, commit and licence in `THIRD_PARTY.md`.
- Build anything under "Not in v0.2" (PRD section 11).
- Quote a timing from lavapipe. It checks correctness only.
- Put personal data in a commit. Commits use the no-reply address that is set in this repository, and no attribution lines.

## Done means
The gate of the order ran, and the report shows the command, its exit code and its last lines. You looked at what can be seen. `docs/modules/`, `docs/features.json` and the report are part of the same work. Say what you did not test.
