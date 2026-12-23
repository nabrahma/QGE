# QGE rules

Read `PRD.md` for what to build and `docs/STATUS.md` for the active module. Open `docs/blueprint.md` only at the section the PRD names.

Build and test: `./check fast` after every change, `./check full` before finishing.
One test: `./build/engine_tests --filter=<name>`.

## Always
- Engine code is C17. C++ only in `tools/cook/`. Flags include `-ffp-contract=off`, warnings are errors. Game code is Lua 5.5.
- One module at a time. Edit only `src/<module>/`, its shaders and its tests.
- `game/` belongs to the person. Edit it only when the task says so, and never to hide an engine bug.
- `api/qge.lua` and the C headers are contracts. Propose a change to them in text and stop.
- For fast code, write the slow reference first and test one against the other.
- Plain structs and functions. No inheritance, no callbacks where a switch will do, no interface with a single implementation, except the backends named in the PRD.
- After loading: no `malloc`, no file access on the main thread, no pipeline creation.
- In scripts, everything worth saving lives in `state`. No counters in file-level locals.
- `src/sim/`, `src/desk/`, `src/world/` and scripts read no clock, file, pointer value, thread ID or global random state. Floats in `src/world/` follow PRD R10.

## Never
- Edit `tests/goldens/`, expected hashes, limits, or another module's tests. Never run `./check bless`.
- Edit `engine-reference-kit/`. Copy from it instead.
- Weaken, skip or delete a failing test. Report it.
- Add a dependency, or copy code that has no permissive licence file. Record source, commit and licence in `THIRD_PARTY.md`.
- Start a parked module, or build anything under "Not in v0.2" (PRD section 11).
- Quote a timing from lavapipe. It checks correctness only.

## Done means
Paste the command, its exit code and the last lines of its output. List anything you did not test. Update `docs/STATUS.md`.
