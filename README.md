# QGE

**Quietide Games Engine**: a small engine with its own editor, for three kinds of game.

- **Desk games**, where you drag papers, stamp them and read small print through a lens.
- **Action games seen from above**, with rooms in 3D, light and shadow, and fast fights.
- **Games seen from the side**, where you run, jump and climb through a world of rooms, with painted layers behind each other.

The engine is written in C17. Games are written in Lua, and change while they run. Everything is one program: no installer, and nothing next to it.

![Ember Hall, the sample action game](docs/images/ember-hall.png)

![The chapel of Ember Hall: moonlight through two windows, and what stands in it throws a shadow](docs/images/chapel.png)

![Tallow, the sample game seen from the side: a candle against the ringer of the last bell](docs/images/tallow.png)

![The Last Ferry, a sample desk game in pixel art](docs/images/night-ferry.png)

![Weather Permitting, a scene of fifteen seconds: a small cloud asks a valley without rain to let it in](docs/images/weather-permitting.png)

![The pixel template: every image in it is drawn by a script](docs/images/pixel-game.png)

![The switchboard desk game, with the lens over the directory](docs/images/desk.png)

## What it can do

- **Rooms:** models with skeletons and animations that blend, lie over each other and look at somebody, sprites, a sun with shadows, 32 lamps, fog, sparks and glow. Things walk, bump, hit and find their way around walls.
- **Light:** lamps and spotlights that throw shadows, light through a window, and baked light from Blender. `qge help light` says how.
- **Effects:** bands of light behind blades and shots, and sparks that burst into more sparks.
- **Look:** pen lines around figures, dark corners, and painted effects that shine, each as strong as you want it. Or square pixel art.
- **Every room its own mood:** colours, contrast and tints, stairs and ramps that figures climb with their feet on the steps.
- **Smooth:** nothing off screen is drawn, everything is made ready before the first picture, and on a slow graphics card the room gets a little coarser while texts stay sharp.
- **Rooms seen from the side:** gravity, slopes, platforms, walls to climb, slabs that carry you, and a camera that stays inside the room. The ground is painted in cells and drawn with round corners and grass along its edge.
- **Papers:** documents with pictures, fields, pages and colours, stamps of your own, and text that stays sharp from tiny print to 32 times its size.
- **Sound:** sounds that vary a little each time, an echo for each room, and music in stereo that fades from one piece to the next.
- **Room for a large game:** 512 rooms, 512 models, 1,024 images and 110 minutes of music, all loaded at the start.
- **Mouse, keys and gamepad**, with rumble, and players can change the keys.
- **Several languages:** `qge play --words de` collects every text of a game into one file to translate. Latin, Cyrillic, Chinese and Japanese letters. A game carries only the Chinese and Japanese ones that it uses, about 4 MB for all of Japanese.
- **Exact replays:** the same input always gives the same game. So a game can be saved, dragged back in time and tested by a program.
- **Pixel art by scripts:** `qge art` draws figures, fire, walls and effects from short Lua files, or makes them out of a Blender model. `style.txt` holds the colours and sizes, and the check says which image breaks them.
- **Import:** drop a `.glb` from Blender, a `.png`, `.jpg`, `.wav` or `.ogg` into `assets/`, and it is in the game. No settings.
- **Ready-made parts:** menus, dialogue that fits what happened, short films, running and jumping, a world of rooms with benches, and a map, as Lua files that you change as you like.
- **Achievements:** kept with the player, and handed to Steam when its library lies next to the game.
- **Export:** a finished game is one file, with its own name and icon, a pause screen, settings and saved games.

It has no visual scripting, physics engine, networking, or support for macOS, phones and consoles. [docs/PRD.md](docs/PRD.md) has the whole list of what it is not.

## Quick start

On Windows, from the root of the repository:

```
.\check.cmd setup           # lists missing tools and how to install them
.\check.cmd fast            # builds QGE and runs the unit tests
.\edit.cmd                  # opens the editor; a double click does the same
```

On Linux, use `./check` instead of `.\check.cmd`, and `./build/qge` instead of `.\build\qge.exe`.

To play the games that come with it:

```
.\build\qge.exe run samples\ember-hall       # the action game
.\build\qge.exe run samples\tallow           # seen from the side: climb a drowned bell tower
.\build\qge.exe run samples\night-ferry      # a desk game in pixel art: who may board the last ferry?
.\build\qge.exe run samples\weather-permitting   # fifteen seconds at a border for weather: may the cloud come in?
.\build\qge.exe run samples\switchboard      # the switchboard, a desk game with a lens
```

The first start of a game takes a little longer, because its assets are made ready.

| | Desk games | Ember Hall | Gamepad in Ember Hall |
|---|---|---|---|
| Move | | `W` `A` `S` `D` | Left stick |
| Left mouse button | Drag a paper | Hit | `X` |
| Right mouse button | Stamp | Throw an ember | `Y` |
| `Space` | Hold for the lens | Dash | `A` |
| `E` | | Take a gift | `B` |
| `1` / `2` | Take the first or the second stamp | | |
| Mouse wheel | Turn the held paper, or zoom the lens | | |
| `Escape` | | Pause | Start |
| `F5` / `F9` | Save / load | Save / load | |

In Tallow you walk with `A` and `D` or the left stick, jump with `Space` (`A` on a gamepad), strike with the left mouse button (`X`), dash with the left `Shift` (right trigger) and rest on a bench with `E` (`B`). Hold `S` and jump to drop through a platform. `Tab` (left shoulder button) shows the map.

## The editor

Start it with `edit.cmd`, or with `qge` alone. **New project** offers five beginnings: a desk game, a room game, a side game, the same in pixel art, or almost nothing.

| Screen | What you do there |
|---|---|
| Scene (`F1`) | Build a room with the mouse: place, move, turn, scale, light. In a room seen from the side, paint its ground with a brush (`B`) |
| Document (`F2`) | Lay out a paper: texts, fields, pictures, places for stamps, pages |
| Code (`F3`) | Write Lua with colours, completion and help. Mistakes are marked in their line |
| Game (`F4`) | Play, pause, go one tick at a time, drag time back, look into the state |

`F5` plays what is open, and a saved script is in the running game at once. `Ctrl+P` opens any file, and `F12` shows all keys. **Export...** is in the menu of the project, at its name.

![The Scene screen with the room template](docs/images/scene-screen.png)

![The Scene screen with the cistern of Tallow](docs/images/side-screen.png)

![The Document screen with a passport](docs/images/document-screen.png)

## Without a window

Everything in a project is a text file or an asset, and every step is also a command. That is how scripts and coding agents make games with QGE.

| Command | Does |
|---|---|
| `qge new <folder>` | Makes a small game that already runs, with an `AGENTS.md` that says how to go on. `--template room`, `side`, `pixel` or `desk` for the others |
| `qge add <part>` | Puts a ready-made `menu`, `talk`, `film`, `runner`, `rooms` or `map` into the game, to change as one likes |
| `qge art` | Draws the images that the scripts in `art/` describe |
| `qge look` | Shows one image or model alone: every pose, its shape, its size, its colours |
| `qge blender` | Makes a model from a `.blend` or a script, with [Baku](https://github.com/anomalyco/baku), which is Blender without a window. `./check baku` fetches it once (`.\check.cmd baku` on Windows) |
| `qge check` | Finds the mistakes in all files |
| `qge play` | Plays the tests of the game, with written input or with a bot |
| `qge shot` | Draws a picture of any moment |
| `qge state` | Says what the game remembers, and what changed |
| `qge api` | Explains every Lua function, with an example |
| `qge export` | Makes the finished game, for the system it runs on |

`qge help <command>` says the rest.

![qge look: the blow of the hero, picture by picture, with its shape, its real size and its colours](docs/images/quick-look.png)

## Where things are

[docs/structure.md](docs/structure.md) says where every kind of file goes, in this repository and in a game.

| Folder | What is in it |
|---|---|
| `samples/switchboard/` | The desk game, in Lua. Start with `main.lua` |
| `samples/ember-hall/` | The action game: five rooms, three kinds of enemy and one that is larger |
| `samples/tallow/` | The game seen from the side: seven rooms, things to find that open the way, a map and a boss. Its pictures and sounds are made by two scripts |
| `samples/night-ferry/` | A small desk game: six travellers, two papers each, two stamps. Its pictures are made by one script |
| `samples/weather-permitting/` | A scene of fifteen seconds with a camera that moves: a passport, a stamping machine, and what comes of it. `make/film.py` makes a film of it |
| `kit/` | What a game is made with: `templates/` for new projects, `parts/` such as menus and dialogue, `api/`, and what draws art |
| `kit/api/qge.lua` | Every function a game can call. `kit/api/examples.lua` has an example of each |
| `src/` | The engine and the editor, one folder per module |
| `shaders/`, `assets/` | Shaders, fonts and sounds |
| `tools/` | The `check` command and what it calls, the importer, and scripts that make committed files |
| `tests/` | Tests that cover more than one module, and small projects for them |
| `docs/` | Plans, decisions, one page for each module, and the first prototypes |
| `third_party/` | Copied libraries, each with its licence |

## Making a change

1. Read [AGENTS.md](AGENTS.md). Its rules apply to people and to coding agents.
2. Run the check that fits:

   | Command | When |
   |---|---|
   | `check rules` | You changed `samples/switchboard/` |
   | `check fast` | After every engine change |
   | `check baku` | Once, to get Blender without a window for `qge blender`. About 330 MB |
   | `check slice` | You changed how a game plays or looks |
   | `check ready` | Before every push. It runs everything and says yes or no |

3. Write commits as `module: what changed`, with a short reason below.
4. Keep the checks on GitHub green, on Linux and Windows.

## Where it stands

Everything planned for v0.1 and v0.2 is built, and the checks pass on Windows and Linux. Some things only a person can do, and they are still open: playing the games, listening to them, trying a real gamepad, and measuring on a Steam Deck.
[docs/STATUS.md](docs/STATUS.md) has every goal and its state.

## Read more

- [docs/PRD.md](docs/PRD.md): what QGE is, what it is not, and when it counts as finished
- [docs/README.md](docs/README.md): every document and what it is for
- [docs/studio.md](docs/studio.md): who does what, and how work goes from idea to merged
- [docs/blueprint.md](docs/blueprint.md): the research behind the engine
- [third_party/README.md](third_party/README.md): the libraries in it. Their notices are in `assets/licences.txt`, in the program and in every exported game

---

Closed source, for internal use only. © 2026 Quietide Games. All rights reserved.
