# Where a file goes

One place for each kind of file. Before you make a new one, look here; when nothing fits, ask why before you make a new folder.

## The repository

| Folder | What lies there | What does not |
|---|---|---|
| `src/<module>/` | The engine, in C17. One folder for each module: `<module>.h` is what others may use and every other header is private (`lint_includes.py` names the few exceptions). `<name>_test.c`, `_bench.c` and `_fuzz.c` stand beside the file they are about, and so do the helpers for these tests. `src/main.c` starts the right program | Anything a game writes. Tests of several modules |
| `shaders/` | HLSL. `.hlsli` is included by others, `shaders/test/` is for tests and in no program | |
| `assets/` | What the engine itself brings: fonts, letters, its picture, three sounds, `licences.txt` | Art of a game |
| `kit/` | What a game is made with, and what `qge` carries inside: `api/` (every function, with examples), `templates/` (what `qge new` copies), `parts/` (what `qge add` copies), `art.lua` and `blender/` (drawing) | C code |
| `samples/` | Games made with QGE: `switchboard`, `night-ferry`, `ember-hall`, `tallow`, `weather-permitting`. `switchboard` is the template `desk`, too: the build puts it together with `kit/templates/desk/`, which has the guide and the tests | Projects that only test something |
| `tests/*_test.c` | Tests of several modules together | Tests of one module: they stand in `src/` |
| `tests/projects/` | Small games that only exist to be tested. `room` keeps its kinds beside `main.lua` on purpose, because that has to go on working | |
| `tests/shots/` | Programs that draw pictures for people | |
| `tests/support/` | What all tests are built with | Helpers for one module: they stand in `src/` |
| `tests/corpus/`, `goldens/`, `replays/` | Inputs for the fuzzers, pictures a person has approved, recordings of people | What a check makes: that goes into `build/` |
| `tests/saves/` | Saved games that older versions wrote, with the game that wrote them. Every version has to read them all | A file that is there is never made again |
| `tools/check.py` | The one door to every check | |
| `tools/gates/`, `tools/lints/` | What `check.py` calls: whole games played, and rules about the source | |
| `tools/cook/` | The importer, the only C++. `check/` has slow references to compare it with, and what makes its test files | |
| `tools/make/` | Scripts that make a file which is committed: icons, letters, logo, sounds, licences | Scripts of one game: they lie in its own `make/` |
| `third_party/` | Copied libraries, each with its licence. [Its README](../third_party/README.md) lists every one, also the downloaded ones | Anything with a licence like the GPL |
| `docs/` | [Its README](README.md) says which page is for what. `images/` are those of the pages, `prototypes/` is read only | |
| `.claude/`, `.github/` | The team of agents and its skills; the checks on GitHub | |
| the top | What has to lie there: `README.md`, `AGENTS.md`, `CLAUDE.md`, `CMakeLists.txt`, `check`, `check.cmd`, `edit.cmd`, settings that begin with a dot | Everything else |

Never committed: `build/`, `.deps/`, and `.qge/` and `export/` in a project.

The modules, from the bottom up: `base`, `sim`, `platform`, `world`, `script`, `gpu`, `draw2d`, `text`, `draw3d`, `ui`, `assets`, `art`; then `desk` (the rules of papers), `session` (a game that runs: desk, room, scripts,
pictures and sounds), and the three programs around it: `ship` (a finished game), `agent` (the commands), `editor`. `tools/lints/lint_includes.py` has the table of who may use whom, and `./check fast` keeps to it.

## A game

`qge new` makes it like this. A game has the folders that it needs, and no others.

```text
main.lua        the rules, and the list of kinds
things/         one .lua file for each kind of thing: hero, foe, door
*.lua           what several of them share: numbers, the screen, the parts of `qge add`
scenes/         rooms           .scene
documents/      papers          .doc
languages/      translations    .txt
assets/         images/  models/  sounds/
art/            Lua scripts that draw images, for `qge art`
make/           other scripts that make art, if there are any
tests/          what a player does: .play scripts and .lua bots
project.qge  style.txt  clips.txt
```

QGE looks for `.lua` files beside `main.lua` and in `things/`, and nowhere else. `make/`, `art/`, `tests/` and `style.txt` never get into a finished game.

## What was moved on 2026-12-27

Orders, reviews and research pages say where a file was on the day they were written. This is where it is now.

| Before | Now |
|---|---|
| `game/` | `samples/switchboard/` |
| `api/`, `parts/`, `templates/` | `kit/api/`, `kit/parts/`, `kit/templates/` |
| `engine-reference-kit/` | `docs/prototypes/` |
| `PRD.md`, `THIRD_PARTY.md`, `licences.txt` | `docs/PRD.md`, `third_party/README.md`, `assets/licences.txt` |
| `src/desk/`, but for `desk.c`, `desk.h`, `desk_test.c` | `src/session/`. The old `session.h` is `inner.h`, and the lower half of `desk.h` is the new `session.h` |
| `tests/room`, `border`, `parts` | `tests/projects/` |
| `tests/shots.c` and its three sisters; `main.c`, `fake_steam.c`, `fuzz_gcc.c`, `cooked.h` | `tests/shots/`; `tests/support/` |
| `tests/make_*.py` | `make/` of the project it is for |
| `tools/agent_gate.py`, `export_gate.py`, `ember_hall.py`; `lint_*.py` | `tools/gates/`; `tools/lints/` |
| `tools/make_*.py`, `tools/cook/make_*.py` | `tools/make/`, without `make_` |
| `shaders/test_*.hlsl` | `shaders/test/` |
| kinds of Ember Hall, Tallow and the templates | `things/` of each |

**Merging something from before that day:** git follows the renames by itself. Two files need a look by hand: a change to the lower half of `src/desk/desk.h` belongs into `src/session/session.h`, and a new file in an old folder has to be moved.
