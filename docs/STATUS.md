# Status

**2026-12-30. Everything that the PRD asks for in v0.1 and v0.2 is built and on `main`. What is left can only be done by a person: play, look, listen, measure on a Steam Deck.**

## Z is up (2026-12-30)

Asked for by the director: x right, y away from the camera, z up, in the editor, scenes, Lua, commands and guides, see [022](work/022-z-is-up.md) and decision 44. Scenes begin with `qge scene 2`. Inside of the world, the renderer and the importer y stays up, as in glTF, and every recorded game looks the same as before.

**Next:** the director's own game. "i will feed ideas adn all from my end". It gets a folder and a repository of its own, made with `qge new`; faults of the engine come back here.

## Blender's keys for things (2026-12-30)

G, R and S with X, Y, Z and numbers, Shift + D, X, Alt + G, R, S, Alt + H, A and Ctrl + I: see [021](work/021-keys-of-blender.md) and decision 43. W goes through the handles now, and lines and shapes are Shift + Alt + Z. Not tried by a hand yet.

## The Scene screen is steered as in Blender (2026-12-30)

The director played Ember Hall ("really really good") and asked for one thing: the navigation of Blender 5 in the Scene screen. Done, see [020](work/020-steer-as-in-blender.md) and decision 42: middle button, wheel, number pad, axes in the corner. Not tried by a hand yet.

## Vetted and merged on 2026-12-30

`duet` was made in the cloud from 2026-12-25 to 27, from 2f8a333 on. `main` had not moved, so nothing was merged by hand. What was looked at on the director's PC:

- **Against the start:** no test of `main` is gone, no golden picture, limit or expected hash was touched. All 69 entries of `features.json` name proofs that exist. Nothing starts programs, asks the network or carries a secret, except Baku (decision 34).
- **Against the PC:** 007, 013 and 018 existed there a second time. The versions of `duet` stay, because everything later stands on them. Four tests of the PC were taken over, and one found that exactly 1,000,000 degrees pointed nowhere.
- **On Windows, for the first time:** built from nothing, all tests, and on the RTX 3060. The editor's window opens after 1.8 s, F5 plays, Ember Hall and Tallow run in windows of their own, an exported Ember Hall starts, saves and leaves.
- **Repaired:** a game did not save when Windows shut down; `qge art --again` deleted `hero.sketch.png` as if it were `hero`; the editor lost a stray `\r`, and took names like `con.lua`; a closed game left its fonts behind, and whoever drew after it read memory that was gone (`app_close`); the link linter read nothing in a worktree; the gcc fuzzers of `ready` had not been built since the files moved; `export` could not be checked in a worktree.
- **Two picture tests are open, both only on a real graphics card.** GitHub is green, for llvmpipe is exact. No test was loosened; the director decides.
  - `draw3d_gpu_leaves_out_only_what_nobody_sees` fails on the RTX 3060 every time: 1 byte in 18 million differs by 1, in picture 3. Which square of the shadow map a lamp gets depends on the pictures before, and that changes the last bit. It happens with nothing left out, too, so nothing is missing in the picture. Proposal: allow up to 4 bytes that differ by 1 on a real card, and stay exact on llvmpipe.
  - `gpu_measures_each_pass` fails sometimes, when other programs draw: it compares two times that were measured once. In 300 frames the order was wrong 2 times on a quiet PC, and 9 to 89 times on a busy one. Proposal: ask 21 frames, and most of them have to be right.
- **`export` can fail while the PC is very busy** (`PermissionError` in `damage()`, seen once): it writes over a program that has just ended. Run alone it passes.
- **Not kept: `fast` in 10 s.** It was 23 s and is 15 to 20 s now, with nothing to compile. No single thing is slow any more: 721 tests compute for 110 s, and the PC has eight cores. The limit stays as it is until the director or somebody with a better idea decides. So `ready` stops at `fast`; run its other steps by hand (`one` in `ready()`, tools/check.py).

What a picture costs now at 1920x1080 on the RTX 3060: `qge shot samples/ember-hall --at 300 --size 1920x1080 --times`.

## What `duet` brought

| Order | State |
|---|---|
| [011 the look of Ember Hall](work/011-ember-hall-look.md) | done 2026-12-25: figures, hall, sounds, two loops. Reviewed by a reviewer and a designer, their points are repaired. Open: somebody has to listen to it |
| [012 export](work/012-export.md) | done 2026-12-25, with the button in the editor. Open: start an exported game on a real Windows PC, and five decisions in its report |
| Shift and Alt on Windows | repaired 2026-12-25. `windows.h` has its own `MOD_SHIFT` and `MOD_ALT`, so the editor heard Alt when Shift was held, and the other way round. |
| [018 slow time](work/018-slow-time.md) | done: points 6 to 9 on 2026-12-25 (`--set`, `input.gamepad`, `--times`, long games), 3 and 10 on 2026-12-26 (what hangs on a leaning thing leans with it, angles without a limit). |
| [007 Scene screen](work/007-scene-screen.md) | done 2026-12-26: every fault and every design point of its review, and the six of [a second look](work/007-review.md) |
| [013 papers](work/013-papers.md) | done 2026-12-26: steps 4 and 5, [reviewed](work/013-review.md) and repaired |
| [008 Document screen](work/008-document-screen.md) | done 2026-12-26, with the slip of the desk game made in it, [reviewed](work/008-review.md) and repaired |
| [017 a stranger makes a game](work/017-stranger-test.md) | done 2026-12-26: rounds 2 to 4, six games. What they went round is there now: `state --changes`, `play --seeds --show`, `qge.text_size`, a width for `qge.draw_text` |
| [A second look at every choice](research/v0.3-second-look.md) | done 2026-12-26, asked for by the director: every choice held against how Hades and Papers, Please were made. New: pen lines, dark corners and painted effects; music in stereo; pictures packed to a quarter, room for 1,024 images, 512 models and 512 rooms; the input is read after the wait for the screen; `qge run` makes the assets ready; `samples/night-ferry`, a desk game in pixel art |
| [Animation](research/v0.4-animation.md) | done 2026-12-26, asked for by the director: a change of clip in the middle of another one no longer snaps; clips on a part of the body or on top of the others, two clips in step, a head that looks at somebody, moments that the rules hear. Ember Hall uses it. Files: `src/world/figure.c`, `pose.c`, `room.c`, `script_things.c`, `save.c` (older saves with a room are refused) |
| [Large engines and Godot](research/v0.5-large-engines-and-godot.md) | done 2026-12-26, asked for by the director: what nobody sees is left out, lamps by tiles, times of each drawing step, art made ready on all cores, stairs and ramps with feet that stand on them, several languages, rumble, a mood for each room, fewer pixels on a slow card, even time. Decisions 19 to 23. Files: `src/draw3d/seen.c`, `src/session/words.c`, `src/session/pace.c`, `src/world`, `shaders/finish.hlsl` and `world.hlsli`, `tools/cook/cook.cpp`. Saves with a room from before are refused |
| [Light, and what else was missing](research/v0.6-light-and-the-rest.md) | done 2026-12-26, asked for by the director: Chinese and Japanese; lamps and spotlights with shadows, light through a picture, baked light from Blender; bands behind blades, sparks that make sparks; an echo for each room; `qge add menu`, `talk`, `film`; achievements, for Steam too; 128 script files. Decisions 24 to 29. Files: `src/draw3d/lamps.c`, `src/session/trails.c`, `src/platform/echo.c`, `src/text/letters.c`, `src/ship/awards.c` and `steam.c`, `kit/parts/`. Saves with a room from before are refused. Open: nobody has heard the echo or tried the real Steam |
| [Rooms seen from the side](research/v0.7-side-view.md) | done 2026-12-26, asked for by the director: games like Hollow Knight. Gravity, a land of cells with slopes and platforms, walls to climb, lifts, a jump button, a camera that stays inside; ground drawn from distances with grass along its edge; `qge add runner`, `rooms`, `map`; `qge new --template side`; a brush for the land in the Scene screen; `samples/tallow`, seven rooms and a bot that plays them to the end. Decisions 30 to 32. Files: `src/world/side.c` and `land.c`, `scene.c`, `props.c`, `src/script/script_things.c` and `script_room.c`, `src/draw3d/land.c`, `shaders/land.hlsl`, `src/session/room.c`, `src/editor/ed_land.c`, `ed_view.c`, `ed_scene.c`, `src/platform`, `kit/parts/`, `kit/templates/side`. Found on the way: a sprite with `roll` leaned to the other side than a model, and did not lean with what it hung on. Both do now. Saves with a room from before are refused. Open: nobody has played it with their own hands |
| [Art by scripts](research/v0.8-art-tools.md) | done 2026-12-27, asked for by the director: `qge art` draws pixel art from Lua or from a model, `qge look` shows one image or model alone, `style.txt` holds colours and sizes and `qge check` keeps to it, `qge blender` makes a model from a `.blend` or a script, `qge new --template pixel`. Decision 33. Files: `src/art`, `src/agent/draw.c`, `view.c`, `style.c`, `blender.c`, `kit/`, `kit/templates/pixel`, `src/draw3d/land.c`, `shaders/land.hlsl`. Repaired on the way: the image along the edge of the land did not repeat in pixel art. The same day Baku was compared with Blender, and `qge blender` works with it first (decisions 34 and 35, `./check baku`). Open: nobody has tried `qge blender` with Blender itself on Windows |
| The four features that were open | done 2026-12-26: a figure exported by Blender itself (I01), assets that import themselves (I02), the stranger (A02), the program alone (X01). All of `features.json` is true |
| The real window | tried 2026-12-26 on Linux with a real X server and a real mouse moved by a program: Document screen, Scene screen, Play, Export, the finished game with its pause screen. On Windows on 2026-12-30, by a program. By a person's hand: nobody yet |
| [Every file in its place](structure.md) | done 2026-12-27, asked for by the director. Nine folders at the top instead of fifteen, `src/session` beside `src/desk`, `things/` in every game. Decisions 36 and 37. The page has the table of what was moved, and what to look at when merging |
| [A finished game keeps what the player has](work/019-ready-to-sell.md) | done 2026-12-27, asked for by the director: saves outlive an update, three saved games with a second chance, `state.kept`, a jump key for exported games, a mistake in a script does not end a finished game; then two hunts for faults of the same kind. Its report has what is left and what nobody could try |
| A short scene in pixel art | done 2026-12-27, asked for by the director: `samples/weather-permitting`, a border where the travellers are weather. Fifteen seconds with smooth moves, 51 sounds and two endings, all pictures and sounds made by scripts in its `make/`. Open: somebody has to listen to it |

## Every goal of the PRD, checked one by one on 2026-12-26

The PRD and every order were read against the code, and a script looked for every test, file and link that any page names. "Built" means that a check or a test proves it on every run.

| Goal | State |
|---|---|
| G2 a session of 30 minutes replays | built. The session is played by a program; nobody has recorded one by hand (`tests/replays/`) |
| G5 a saved script is in the game within 250 ms | built, `./check script` |
| G7 gates and CI | built, green on Linux and Windows |
| G9 a room with the mouse, G10 code with help, G12 a paper with the mouse, G13 two minutes back | built and proved by robots, and tried in a real window on Linux. A person has to say how it feels |
| G11 the action game, played for ten minutes by a robot | built, `./check slice` |
| G14 export, G16 one file | built, `./check export` and `portable`. Both were opened on Windows on 2026-12-30 |
| G17 an agent makes a game | built: eight agents made eight games |
| G1 a person plays a shift, G6 a person changes a rule, G8 a new project within a minute | G8 done by hand on Windows on 2026-12-23. G1 and G6 wait for the director |
| G4 text is sharp at five sizes | the image tests pass. The golden pictures do not exist, because a person has to look first and then run `./check bless` |
| **G3 and G15 on a Steam Deck** | **never measured.** 100 figures, 32 lamps and 4,096 sparks take 4.1 ms (p99) on the RTX 3060 and 9.3 ms on the built-in Radeon |

Parked on purpose, as the PRD says: `jobs` (M12), live reload of C code. Left out on purpose: the list "Not in v0.2".

**Found missing in this round, and built:** the notices of licences in every program and game; `window = 1280 720` in `project.qge`; hints that follow changed keys (`qge.key`); the real edges of a picture on wide screens (`qge.view`);
the room template begins in the room that is open. `qge api` says in one line what each drawing function does.

## Next

1. The director tries the new steering in the Scene screen, and plays: Tallow, The Last Ferry, Weather Permitting. Ember Hall is liked. What they say comes before everything else.
2. If the rare crash of the picture tests ever comes back (decision 13), its lines in `build/ready/*.log` name the function.
3. `fast` below 10 s again, see above. Ideas: opening the graphics hashes every font twice (`blob_valid`, then `watcher_add_loaded`), a fifth of the time is waiting for changed files.
4. The desk game with more in it than one shift: the director says which.
5. A free KayKit knight has 76 animations and only 64 are taken, so `Walking` is missing. `MODEL_MAX_CLIPS` in `src/assets/model_blob.h` is only a bound: 256 would do.

## Done in v0.2

- **rooms in Lua** (order 005, merged, reviewed): a hero, imps and arrows in forty lines, played with mouse, keys or gamepad, undone, saved and replayed. `tests/projects/room`; draw it with `build/shots tests/projects/room <folder>`.
- **commands for agents** (order 009, merged, reviewed): `qge new, check, play, shot, state, api, help`.
- **editor** (order 001, merged): projects, files, code with help and undo, play with a timeline one can drag back, messages, earlier versions of every file. A robot looks for lost texts. `qge.exe` with a double click, or `edit.cmd`.
- **one file, import** (order 004, merged): `qge.exe` is 13 MB with everything inside, no installer. `qge cook` imports `.glb`, `.png`, `.jpg`, sheets, `.wav`, `.ogg`.
- **world** (order 003, merged): things, scene files, movement, touches, questions, ways, camera, saves. 200 enemies in 0.43 ms per tick. Equal in four builds on Linux.
- **draw3d** (order 002, merged; since 2026-12-24 floors no longer shade themselves in rings): models, sprites, sun and shadow, lamps, fog, sparks, bloom, poses, picking. 100 figures with 32 lamps at 1920x1080: 3.3 ms on the RTX 3060, 7.6 ms on the Radeon. `docs/images/room.png`. Green on Linux.
- Fonts: several at once, with a code font and icons. `src/ui`: widgets, menus, a code field with undo and completion, tested by a robot.
- `platform`: keys, letters, clipboard, folders, dialogs, child processes. `base`: our own text files.
- 2026-12-31: `assets_swap_when_a_file_changes` failed twice in GitHub's self-test on Windows. The test gave the engine 0.2 s to refuse a damaged file, and one file that is still held for a moment takes longer. It waits for the refusal now, for up to 3 s as its other steps do. The engine was right.

## Questions for the director

- **Three limits of checks**, which nobody but the director changes: `fast` takes 15 to 25 s here and may take 10; two picture tests are too strict for a real graphics card; `sounds_of_a_session` gives up after 5 s, and an overloaded PC, such as GitHub's in the self-test, can need longer ([020](work/020-steer-as-in-blender.md)).
0. **Play Ember Hall, all rooms** (`.\build\qge.exe run samples\ember-hall`): does a hit feel good? Is it fair when a husk strikes although you just hit it? Does the camera that leans towards the mouse help or annoy? Is it too dark? Do the sounds annoy?
1. **Open the editor** (`edit.cmd`), make a project from "desk", change a line while it plays, drag the time back. What feels wrong?
2. **Play the desk game for ten minutes** (`.\build\qge.exe run samples\switchboard`): does handling the paper feel good?
3. Look at `build\pictures` after `.\check.cmd slice`: is the text sharp at every size?
4. Look at `build\images\desk_cpu.ppm`; if it is right, run `.\check.cmd bless`.
5. Measure on a Steam Deck, or on a laptop with Intel graphics. Nothing is known there. **And on the RTX 3060 with the new look**: `./check bench`, and a room with `contact`, `ink` and `ink_room` at 0 and at 1.
9. Play `samples/tallow`, best with a gamepad: does the jump feel right? The numbers stand at the top of its `runner.lua` and in `feel.lua`.
7. Play `samples/night-ferry`, and listen to Ember Hall with headphones: its music is in stereo and its rooms have an echo now.
8. Before a game is sold in Chinese or Japanese, somebody who speaks it has to read it.
6. Make the GitHub repository private.

## v0.1, as proved on 2026-12-23

M0 to M8 done, M9 waits for the playtest. 139 tests on Windows, 140 on Linux, 22 digests equal in every build, 60 s of fuzzing per parser, 30 minutes replayed in another process. Details: `modules/v0.1-notes.md`.
