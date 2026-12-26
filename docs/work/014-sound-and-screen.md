# 014: Sounds, music and places on the screen

**Owner:** engine-programmer, who built 005. **Module:** M9, M15, `src/desk`, `src/platform`, `src/draw3d`, `src/script`. **State:** merged, [reviewed](014-review.md) and repaired 2026-12-24. **Needs:** the repairs after the review of 005. **For:** 010 and 011, which cannot be finished without it.

## Goal
A maker puts `fight.wav` into the project and the game plays it, fades from calm music to fight music, strikes with a sound that is a little different each time, and draws a bar over the head of an enemy.

## In

1. **The project's own sounds.** What `cook` made of the project's `sounds/` is loaded when the game starts, and again when a file changes, like everything else in `app.c`. The engine's own three stay; a file of the project with the same name wins. A sound that is asked for and does not exist is said once, with the file and line of the script, by `qge check`, `run` and `play` alike. The editor's Play gets all this through the same functions.
2. **`qge.play(sound, options)`**. `options` may be left out: `volume` 0 to 1, `pitch` 0.5 to 2, `vary` 0 to 1: how much pitch and volume may differ by chance each time. That chance is drawn where the sound is mixed and never touches `qge.random`: a game sounds a little different when it is replayed and plays exactly the same. `x` and `z`: a place in the room, heard from its side of the picture and softer when it is far from what the camera looks at.
3. **`qge.music(sound, options)`**. One loop at a time, `fade` in ticks, `volume`; `qge.music()` lets it end. Between two loops of the same length the new one goes on at the same moment of the piece, so that a calm and a fight version stay in step. Which music plays is part of the game's state: saved, loaded, undone and hashed; where in the piece it is, is not. Loops have no gap and no click at the seam. Music has its own two voices next to the 16.
4. **`qge.to_screen(x, y, z)`** gives the place in the 1920 x 1080 picture and whether it is in front of the camera and inside. In `on_draw` only, with the camera of the very picture that is drawn, so that a bar sticks to a head without trembling. Elsewhere it is an error that says so: the picture is not part of the rules.
5. **Fog.** The last two digits of `fog` say how thick it gets, as `api/qge.lua` promises: `FF` hides everything at `fog_end`, `80` half of it. Where nothing is, `background` is seen through it.
6. **Pixel art.** `images = square` in `project.qge` keeps the texels of all images square, `smooth` is the rule. For sprites, sheets and models. The editor offers it among the project's settings if there is a place for that, else it is only read.
7. **The black window.** Find out what takes the 2.5 s before the first picture (measure, with a table in the report). The window appears only when its first picture is ready. If the time is spent on pipelines, keep the driver's cache in the settings folder, checked before it is used, and refused when it is damaged or of another driver.
8. **`slice`** also plays `tests/room`, replays it and draws two pictures of it, beside what it does now, without getting slower than it is today by more than two seconds.

## Out
Effects such as echo, filters, several loops at once, sounds that follow a thing, volume sliders for the player (that comes with export, 012).

## Interfaces
`api/qge.lua` gets the new functions and options with an example each; `qge.play("ring")` stays as it is. `audio_...` in `platform.h` grows as needed: say in the report what changed. Say in `docs/modules/session.md` what is state and what is not.

## Gate
- `./check fast`, `_gcc`, `_sanitizers`, `_fuzz`, `slice`, `agent`.
- A test mixes sound without a device and looks at the samples: volume, pitch by a counted sine, side, a loop over its seam without a jump, a fade that never gets louder than its loudest part, more plays than voices.
- `script_hidden_state_in_a_room` and the replay tests with music and `vary` in the test room: same digest in another process.
- A bar over a moving head is drawn at half a tick, and its place agrees with the thing's place in the picture to a pixel.
- The first picture's time before and after, in the real window, three starts each.
- Look at the fog at 40, 80 and FF, and at a sheet of pixel art, at 1280x720 and 4K. Listen to nothing: you cannot. Write the mix of a minute of the test room to a `.wav` for the director and say where it is.

## Traps
- The device's callback runs in its own thread: no locks, no memory from the system, nothing freed that it may still read. A live reload changes samples under a loop.
- Undone ticks take back their sounds (`sound_count` in `session.c`). They have to take back music too.
- Two hits in the same tick with the same sound are one louder sound: play it once.
- `on_draw` runs for every picture, not for every tick.

---

## Report

### What there is

| Point | Commit | What |
|---|---|---|
| 7 | fe9b1fb | the window opens with its first picture |
| 1 to 3 | bccfa2e, e330c7d, 96752b3, 566bc40 | a mixer with volume, pitch, chance, side and two voices for music; `qge.play` with options and `qge.music`; the project's sounds, loaded and loaded again; sounds in the test room |
| 4 | 6b7513e | `qge.to_screen(x, y, z)` and `qge.to_screen(thing, height)` |
| 5 | a290e78 | the thickness of `fog`, and `background` behind it |
| 6 | 167fd94 | `images = square` in `project.qge` |
| 8 | dcb1630 | the test room in `slice` |
| besides | 51733d0 | asked for on the way: models and images that are too large while the game runs are named, and the guides know sounds |

Pages: `../modules/sound.md` (new), `session.md`, `script.md`, `draw3d.md`.

**For the director to listen to:** `build/test_room.wav` in the builder's worktree, a minute of the test room as it is heard: 287 sounds, calm and fight music. `engine_tests --tests=sounds_of_the_test_room --keep=1` makes it again anywhere.

### Decisions

- **`qge.to_screen` also takes a thing** (agreed on the way). In `on_draw` `me.x` is from the last tick, but the picture shows the thing between two ticks; with the numbers of the last tick a bar in the test is up to 61 pixels off its head. The answer is whole canvas units, because `qge.draw_rect` takes nothing else, and `seen`. Behind the camera both are -100000, so that a bar which was drawn without asking is not in the picture. `seen` counts the whole window, also what is left and right of the canvas.
- **A thing in somebody's hand** counts from where its holder stands, not from the hand: only the picture knows the pose.
- **`on_draw` draws 1,024 things instead of 128.** A crowd of 200 with bars needs 400. The test of this limit draws 1,200 rectangles instead of 200 now and expects the same as before.
- **Music** is in the save only while it plays, so saves and digests of games without it did not change. After loading, it goes on where the mixer has it. A default `fade` is 30 ticks.
- **`vary` 1** is up to a quarter higher or lower and down to half as loud.
- **A place** is heard up to 0.8 on one side, half as loud 12 metres from what the camera looks at, not at all beyond 120.
- **A sound that is not there** never stops a game: `run` and `play` say it once with the line, `qge check` calls it an error. A sound that was not cooked yet is named too, with what to do.
- **Fog:** thin fog lets through what is far away, and `background` where nothing is. `fog_end = 0` is no fog, as before.
- **Pixel art** is not read with a sampler for whole texels: they would be of unequal width and crawl. The shader keeps squares with an edge of one pixel, and from afar the smaller levels count. The editor has no place for project settings, so `images` is only read; it works in its rooms too, also when the file changes. It is documented at `sprite` in `api/qge.lua`.
- `slice` plays desk and room side by side, and draws them side by side.

### What changed in contracts

- `platform.h`: `MAX_SOUNDS` 32 to 256. New: `AudioPlay`, `audio_play_with`, `audio_music`, `audio_done`. **Changed: `audio_change_sound`** gives a ticket instead of a bool, and what plays goes on in the new samples; before, it went on in the old ones, which then could never be freed. Its test says the new rule.
- `qge_script.h`: `ScriptPlay`, `script_music`; in `ScriptHost` `play_with`, `has_sound`, `to_screen`, all three may be missing.
- `desk.h`: `session_take_plays`, `session_music`, `session_set_sounds`, `sounds_...`. They know no App, for the editor's Play.
- `draw3d.h`: `draw3d_square`; `Look3D.fog_thin` and `behind` at the end. 0 is as before.
- `assets.h`: `watcher_refused`: a file that is too large for the watcher's memory was never seen, and nobody said so. Sounds, models and images name it now.
- `app.h`: `app_open_graphics` lost a parameter that nobody used.
- `src/agent`: `check` cooks first and then looks for sounds; `help` names assets/sounds. `tools/agent_gate.py` removes only the model that it added, no longer the room's whole assets folder.
- The guides in `templates/`: one line about sounds of your own, the same in all three.

### Gate

On Windows, on this PC, which others used at the same time.

| Command | Exit code | Last lines |
|---|---|---|
| `./check.cmd ready` (fast, rules, _gcc, _sanitizers, _fuzz, agent, slice, portable) after points 1 to 3 | 0 | `check ready: PASS in 136.7 s` |
| the same after points 4, 5, 6, 8 | 0 | `check ready: PASS in 154.8 s` |
| `./check.cmd slice` before point 8, and after | 0, 0 | `PASS in 16.2 s`, 48 pictures; `PASS in 14.4 s`, 52 pictures, `a minute in the test room ... replays the same in another: 93792 bytes` |
| `engine_tests --gpu=1 --filter=draw3d_gpu` | 0 | `22 tests passed` |
| `engine_tests --filter=room_to_screen` | 0 | 1,399 places in six shapes of window and at five moments between two ticks: rounded to a canvas unit and otherwise exact, so half a pixel at 1080p and one at 4K |

Replay of the room with music and `vary` in another process, and `script_hidden_state_in_a_room`: in `ready`.

**Faults planted, and found by a test:** the mixer's place not checked at every step; old samples kept; a loop that starts anew; a fade that cannot turn round; a third piece forgotten; music asked for before its file is there; distance and side; the softer of two equal sounds; a play taken from the wrong tick; camera or thing at another moment than the picture; the bars of a tall window; fog without thickness, in the shader and in the scene; square images that stay for the next project; the wrong file of the watcher; a refused model not named; reading past the last sample when a sound is stretched. **Not found by a test:** the engine's own file changing while the project has one of the same name, because a test cannot change the engine's folder.

**Looked at:** the test room with bars at 1280 x 720 and 4K, and in the real window; an avenue in fog 40, 80 and FF at 1280 x 720, and 80 at 4K; a sheet of 16 x 16 pixels, standing and on the ground, square and smooth at 1280 x 720, square at 4K.

### The first picture (point 7)

Real window, RTX 3060 with a Radeon beside it, ms from the start of the process, three starts each. "One colour" is a window without a picture.

| | window seen | first picture | one colour |
|---|---|---|---|
| desk game, before | 995, 200, 196 | 4917, 2202, 1552 | 3818, 1926, 1356 |
| desk game, after | 2570, 1561, 2000 | the same | 0 |
| room, before | 869, 556, 103 | 6809, 2966, 996 | 6064, 2409, 816 |
| room, after | 2046, 1635, 1799 | the same | 0 |

Where the time goes:

| | ms |
|---|---|
| until `main` | 400 to 1050 |
| window made, hidden | 80 to 170 |
| scripts, scenes, fonts | 30 to 110 |
| **Vulkan device** | **880 to 2200** |
| **first swapchain** | **350 to 830** |
| all 15 pipelines | 50 to 80 |
| memory of draw3d, room | 50 to 80 |
| speakers | 86 to 366, after the window now |

SDL alone takes the same for device and swapchain. The pipelines are not the reason, so no cache of the driver is kept. On a PC that is busy with other things it is slower: 2.4 to 8.7 s at 99 % load.

### Numbers

- **Memory for sounds:** a game with 60 sounds of half a second and two loops of a minute has 14.4 MB of samples and takes 51.4 MB (`sounds_bytes`): beside the samples there is room for a changed file, 12 MB or twice the largest one, once for the samples and once for reading. The test room takes 27 MB, the desk game 26. The limit is 20 minutes of sound, 115 MB; the worst case, with one piece of ten minutes in it, is 358 MB.
- **Mixer:** 10 ms of sound with 16 stretched voices and both music voices take 0.055 ms.
- A minute of the test room: 287 sounds, none refused, loudest 0.86, nothing cut off.

### Not tested

- Nobody listened to it. The tests look at samples.
- Another sound system than the one of this PC; Linux only without a device.
- A PC whose graphics driver has never seen the shaders: there the pipelines may take longer than 80 ms.
- Fog and pixel art on models with images were compared with formulas; a model with a real texture was not looked at.
- The bank in the editor's Play: that is step 4 of 007.

### What the next orders should know

- **Many loud sounds are cut off at full level,** there is no limiter. For 010, or together with the volume sliders of 012.
- The first look at a watched file reads and hashes it once more on the main thread, 7 ms for a loop of a minute. It was so for images before; `src/assets/watch.c` could do it in its thread.
- `templates/empty/AGENTS.md` and the others say that `project.qge` belongs to the editor. Whoever makes pixel art finds `images = square` only at `qge api sprite`.
