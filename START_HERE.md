# Start here: QGE

1. Make a new Git repository and put everything in this folder at its root. Commit it.
2. Install clang 18 or newer, CMake, Ninja, Python 3.10 or newer, and the Vulkan SDK, which includes `glslc`. In VS Code, add the extensions **clangd** for C, **Lua** by sumneko for scripts, and **CodeLLDB** for debugging. On Windows also install the Visual Studio Build Tools and WSL2 with Ubuntu 24.04.
3. Open `docs/STATUS.md` and write the date by which the toy must be playable.
4. Open your coding agent in the repository and paste the first prompt.
5. When the gate is green, read the diff, commit, mark the module done in `docs/STATUS.md`, and start a **new session** with the next-module prompt.

## Who writes what

The agent builds the engine in C under `src/`. You write the game in Lua under `game/`. Open `game/main.lua` first: it is a complete first draft of the shift. `api/qge.lua` lists every function you can call, and VS Code uses it for autocomplete. Until module M9 the engine cannot run the game yet, but you can already write rules. After M0, `./check rules` plays your script against a fake engine in seconds.

One rule matters most: **anything the game must remember goes in `state`.** A counter kept anywhere else is lost when the player saves and loads.

## Rules file

Claude Code reads `AGENTS.md` only while the project has no `CLAUDE.md`. If you add one, put `@AGENTS.md` on its first line. For Cursor and OpenCode, check that the rules file is being picked up.

## First prompt

```text
Read AGENTS.md, PRD.md and docs/STATUS.md. Then read section 6 of docs/blueprint.md.
We are doing module M0 `check` only.

1. Tell me your plan in under 15 lines: files you will create, and how `./check selftest` will plant each fault. Stop and wait for my OK.
2. Build it in small steps and run what you have after each one.
3. Finish by running `./check selftest` and `./check fast` twice. Paste the commands, exit codes, times and last lines of output.
4. Update docs/STATUS.md. Do not start M1.
```

## Every module after that

```text
Read AGENTS.md, PRD.md and docs/STATUS.md. The active module is <M1 base>.
Read the blueprint section the PRD names for it.

1. List the tests you will write, with their numeric limits from the PRD. Stop and wait for my OK.
2. Write the slow reference and the tests. Show them failing for the right reason.
3. Write the smallest code that passes. Run `./check fast` after each step.
4. Plant one bug in your own code, show that a test catches it, and remove it.
5. Run `./check full`. Report commands, exit codes, measured numbers and anything untested.
6. Update docs/STATUS.md. Do not start the next module.

If a limit looks unreachable, report the measurement. Do not change the limit.
```

## Review, in a second session that did not write the code

```text
Read AGENTS.md and the PRD section for <M1 base>. Review the changes since <commit>.
Look only for wrong behaviour, missing gate items, weakened tests and rule violations. No style comments.
For each problem give the file, the line, and an input that shows it. If you find none, say so.
```
