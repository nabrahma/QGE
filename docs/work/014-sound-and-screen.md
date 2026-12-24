# 014: Sounds, music and places on the screen

**Owner:** engine-programmer, who built 005. **Module:** M9, M15, `src/desk`, `src/platform`, `src/draw3d`, `src/script`. **State:** being built since 2026-12-24. **Needs:** the repairs after the review of 005. **For:** 010 and 011, which cannot be finished without it.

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
Filled in by the owner.
