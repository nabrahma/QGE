# How an AI agent should make a game with QGE

"Read" means the page was read. "Search" means only a search summary was seen. No number here depends on our hardware.

## What others do, and what goes wrong

| What | Finding | Source |
|---|---|---|
| Godot MCP servers | They run the project and collect logs. Users report a failed screenshot, a title saying "add_node" falsely reported success, and ask for pictures because logs miss visual bugs | Issues [#15](https://github.com/Coding-Solo/godot-mcp/issues/15), [#55](https://github.com/Coding-Solo/godot-mcp/issues/55), [#88](https://github.com/Coding-Solo/godot-mcp/issues/88) (read) |
| Godot command line | `--script`, `--headless`, `--write-movie` ([docs](https://docs.godotengine.org/en/stable/tutorials/editor/command_line_tutorial.html), read). Headless has no picture ([forum](https://ask.godotengine.org/150510/godot-headless-not-same-godot-window-cant-render-the-backend), search) | |
| Unity | Batch mode, `-executeMethod`, log file, exit code. One instance per project ([docs](https://docs.unity.com/en-us/engine/6000.0/manual/unity-editor/command-line-arguments/editor), read). A Unity MCP log read cost 13,300 tokens for 20 to 30 lines ([issue](https://github.com/CoplayDev/unity-mcp/issues/302), read) | |
| Roblox Studio MCP | 33 built-in tools: scripts, run code, start play, console, screen capture, keys and mouse ([docs](https://create.roblox.com/docs/studio/mcp), read). Users report captures that miss some interface ([forum](https://devforum.roblox.com/t/mcp-screencapture-omits-billboardgui-default-proximityprompt-and-roblox-top-bar-ui-during-play-mode/4736693), search) | |
| Unreal and Blender MCP | Unreal's is experimental. Users report dropped connections ([forum](https://forums.unrealengine.com/t/5-8-experimental-modelcontextprotocol-mcp-server-instantly-drops-connections/2729488), search). One Blender test burned much of a plan's tokens ([blog](https://www.mindstudio.ai/blog/claude-blender-mcp-60-percent-tokens-donut-test-results), search) | |

## Benchmarks

- [GameDevBench](https://arxiv.org/html/2602.11103) (read in part): 132 Godot tasks. Best result 53.8%. Screenshots and video raised one model from 41.1% to 52.0%, at up to 3.3 times the cost.
- [GameCraft-Bench](https://arxiv.org/html/2606.17861v1) (read): 140 whole games. Best 41.46%. Games are judged by replaying input traces. Games were often shallow. Looking more often did not by itself score higher.
- [GameLogicBench](https://arxiv.org/html/2609.21562) (read in part): state is checked every tick. Best 52.78%. Weakest at timing, space and commitment rules. Weaker checking modes let many broken versions pass.
- [Agent playtesting](https://arxiv.org/html/2611.31570) (read): agents finished a 3D RPG from game state, with screenshots only when stuck. Recorded plans broke on moving characters.
- [VideoGameQA-Bench](https://arxiv.org/html/2505.15952v2) (read in part): models find glitches poorly and invent clipping. [VideoGameBench](https://arxiv.org/abs/2505.18134) (search): models can hardly play real games from pixels.

So: assert state. Use pictures for layout and looks. A person still judges feel and sound.

## Command line or MCP

- One [120-run test](https://mariozechner.at/posts/2025-08-15-mcp-vs-cli/) (read) found the two about equal. Tool design mattered more.
- Claude Code now loads MCP tool definitions only when needed. MCP output is capped at 25,000 tokens ([docs](https://code.claude.com/docs/en/mcp), read). Large gaps in other tests are second-hand ([example](https://dev.to/pickuma/cli-vs-mcp-which-tool-interface-actually-works-for-ai-coding-agents-1894), search).
- [Anthropic](https://code.claude.com/docs/en/best-practices) (read): a command-line tool is usually the easiest way in. `--help` is enough to learn it.

**Build the command line only.** QGE's files are already text and replays are exact, so each command can start from tick 0 and no server has to stay alive. Add MCP later only for a client without a shell.

A picture costs `ceil(w/28) * ceil(h/28)` tokens ([vision docs](https://platform.claude.com/docs/en/build-with-claude/vision), read): 960x540 is 700, 1280x720 is 1,196.

## Commands

Every command: exit 0 or 1 (2 for wrong use). Errors are `ERROR file:line: text`, with the fix if known. The last line is `OK ...` or `FAIL ...`. At most 50 lines by default, then `... 214 more, use --all` ([tool advice](https://www.anthropic.com/engineering/writing-tools-for-agents), read).

| Command | Does | Prints |
|---|---|---|
| `qge new <dir>` | Makes a small game that already runs, with `AGENTS.md` and one test | Files made. `OK` |
| `qge check <dir>` | Loads all files, checks names, references and assets, runs 60 ticks | Errors. `OK 7 files, 60 ticks` |
| `qge play <dir> --input t.play` | Runs scripted input and its `expect` lines. Saves a replay. `--bot b.lua` lets Lua play. `--seed n` | `log` lines with tick. `FAIL tick 600: expect state.score >= 3, got 1`. Then `OK ticks, hash, replay path` |
| `qge shot <dir> --input t.play --at 600` | Draws one tick. `--sheet 0:600:50` draws 12 frames, 4 by 3, each labelled with its tick, at most 1536 wide. `--crop` for small print | Path, size, token estimate |
| `qge state <dir> --input t.play --at 600` | Dumps state. `--path state.player` narrows it | One `path = value` per line, stable order. `--diff 500` shows only changes |
| `qge api [name]` | Help made from `api/qge.lua`, so it cannot go stale | No name: one line per function. Name: signature, notes, short example |
| `qge export <dir>` | Checks, then makes the program and runs it for 60 ticks | Path and size. `OK` |

The input script is plain text, one event per tick: `30 click 960 540`, `40 key connect down`, `600 expect state.score >= 3`. `shot` and `state` also take a replay.

Never print `OK` for work that did not happen. An unknown name in a script or an `--at` past the end is an error.

## The loop

1. `qge new`. Read `AGENTS.md`.
2. Write the goal as a few `expect` lines before the code.
3. Make one change.
4. `qge check`.
5. `qge play`. On a failure, use `state --diff` to find the tick.
6. `qge shot --sheet`. Look. Crop only what is unclear.
7. Repeat from 3. Keep every passing script as a test.
8. At the end: run a bot for a long game, try several seeds, `qge export`, and tell the person what was not checked: fun, feel, sound.

Motion: assert numbers over ticks (position, speed, hit frame). A sheet shows poses and paths, not smoothness. A bot shows that the game can be finished.

## The guide file

One study found context files [did not generally raise success and added over 20% cost](https://arxiv.org/abs/2602.11988) (read, abstract). Repository overviews did not help. Anthropic advises [short files with only what cannot be worked out](https://code.claude.com/docs/en/best-practices) (read). So keep the new project's `AGENTS.md` near 40 lines:

- The commands and the loop.
- Where rules, text and art go.
- Traps: everything worth saving lives in `state` or a thing; use `qge.random`; 60 ticks per second; no clock or files.
- "Done" means `check` and `play` pass and you looked at a sheet.
- Point to `qge api`. Do not copy it.

## Not found

No controlled test of command line against MCP for a game engine. No study of contact sheets against video. So test G17 with a fresh agent, count its tokens and failed calls, and change the commands from what it did.
