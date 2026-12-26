# QGE

**Quietide Games Engine**: a small C17 engine for two kinds of game. Desk games, where you drag papers, stamp them and read small print through a lens, and action games seen from above. Games are written in Lua and update while they run.

![The switchboard desk, with the lens over the directory](docs/images/desk.png)

Both kinds of game work, with an editor, commands for agents and export to one file. What is still missing is people who play. [docs/STATUS.md](docs/STATUS.md) always has the current state.

## Quick start

On Windows, from the root of the repository:

```
.\check.cmd setup           # lists missing tools and how to install them
.\check.cmd fast            # builds and runs the unit tests
.\edit.cmd                    # opens the editor; a double click does the same
.\build\qge.exe run game    # plays the game
```

On Linux, use `./check` and `./build/qge`.

| Control | Does |
|---|---|
| Left mouse button | Drag a paper |
| Right mouse button | Stamp |
| `1` / `2` | Choose the connect or the refuse stamp |
| Hold `Space` | Lens |
| Mouse wheel | Turn the held paper, or zoom the lens |
| `F5` / `F9` | Save / load |

## Where things are

| Folder | What is in it |
|---|---|
| `game/` | The game, in Lua. Start with `main.lua` |
| `api/qge.lua` | Every function a game can call |
| `src/` | The engine, one folder per module |
| `shaders/`, `assets/` | Shaders, font and sounds |
| `tools/` | The `check` command and the asset cooker |
| `tests/` | Tests that cover more than one module |

## Making a change

1. Read [AGENTS.md](AGENTS.md). Its rules apply to people and to coding agents.
2. Run the check that fits:

   | Command | When |
   |---|---|
   | `check rules` | You changed `game/` |
   | `check fast` | After every engine change |
   | `check slice` | You changed how the game plays or looks |
   | `check ready` | Before every push. It runs everything and says yes or no |

3. Write commits as `module: what changed`, with a short reason below.
4. Keep CI green on Linux and Windows.

## Read more

- [PRD.md](PRD.md): what v0.1 is, and what it is not
- [docs/blueprint.md](docs/blueprint.md): how the engine works, and why
- [docs/README.md](docs/README.md): every document and what it is for
- [docs/studio.md](docs/studio.md): who does what, and how work goes from idea to merged
- [THIRD_PARTY.md](THIRD_PARTY.md): libraries, and the notices a release must include

---

Closed source, for internal use only. © 2026 Quietide Games. All rights reserved.
