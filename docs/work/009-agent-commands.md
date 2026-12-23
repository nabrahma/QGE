# 009: The agent's hands

**Owner:** engine-programmer. **Module:** M23 `agent`. **State:** ordered. **Needs:** 001, 004; the parts about scenes need 005 and 006.

## Goal
The director says "make me a game where...". An agent that has never seen QGE reads one short file, writes the game, plays it, sees it, and hands over a program. Without a window, and without asking how QGE works.

## In
The commands and the loop of [`docs/research/agent-made-games.md`](../research/agent-made-games.md), which also gives the reasons:
- `qge new`, `check`, `play`, `shot`, `state`, `api`, `export` (the last one calls order 012), and `qge help`.
- One way to print: exit 0, 1, or 2 for wrong use. `ERROR file:line: text`, with the repair when it is known. At most 50 lines unless `--all`. The last line is `OK ...` or `FAIL ...`. Never `OK` for something that did not happen.
- Input scripts: plain text, one event per tick (`30 click 960 540`, `40 key 1 down`, `600 expect state.score >= 3`). `play` saves a replay; `shot` and `state` take a script or a replay. `--bot file.lua`, `--seed n`.
- `shot --sheet from:to:step`: up to 12 frames in one picture, each with its tick written on it, at most 1536 wide.
- `state --path`, and `--diff tick` for what changed since then.
- `qge api` prints from `api/qge.lua`, so that it cannot go stale.
- `AGENTS.md` and `CLAUDE.md` for every template, about 40 lines: commands, the loop, where things go, the traps, what "done" means. It points to `qge api` and copies nothing.
- A test per template, `tests/start.play`.

## Out
An MCP server: the research found no gain for a client that has a shell. Later, if a client without one needs it.

## Interfaces
All commands step the same `Session` as the window does (PRD R14). The texts they print are a contract for agents: change them only with a reason in the report.

## Gate
- `./check agent`: makes a project from each template, breaks it in ten ways, and compares what is printed. Plays, draws, reads and exports.
- Then the real test, by the technical director: a new agent gets only a folder made by `qge new` and the wish for a small game. Count its failed calls and what it misunderstood, and repair the commands and the guide until a second new agent has no failed call that was our fault.

## Traps
- On Windows a program with a window has no console: the output must still arrive in a shell and in a pipe.
- A picture costs tokens by its size: 960x540 is about 700.
- An unknown name in a script, or a tick past the end, is an error and not silence.

---

## Report
