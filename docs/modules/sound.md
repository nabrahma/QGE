# sound (`src/platform/audio.c`, `src/desk/sounds.c`)

From `qge.play("hit", { x = me.x, z = me.z })` to the speakers. Contracts: the audio part of `src/platform/platform.h`, the sound part of `src/desk/desk.h`. Order and numbers: `../work/014-sound-and-screen.md`.

## The way of a sound

1. **Script.** `script_room.c` and `qge_script.c` check the arguments. A name that does not exist is said once, with file and line; the game goes on.
2. **Session.** Plays wait in `Session.sounds` until somebody takes them. The same sound twice in one tick is one play, the louder one. An undone tick takes its plays back.
3. **`session_take_plays`** turns a place into side and volume with the camera of the last tick: 0.8 to one side at the edge of the picture, half as loud at 12 metres from what the camera looks at, nothing beyond 120.
4. **`sounds_hear`** hands plays and the wanted music to the mixer, once per frame.
5. **The mixer** is the callback of the device, in its own thread: 16 voices, and two more for music.

## What is state and what is not

| | saved, hashed, undone |
|---|---|
| which music plays, how loud, its last `fade` | yes. In the save only while music plays, so saves of games without music are what they were |
| where in the piece the music is | no. After loading, the piece begins or goes on where the mixer has it |
| plays that nobody took yet | undone with their tick, neither saved nor hashed |
| what `vary` made of a sound | no. The mixer draws it from its own generator and `qge.random` never moves |
| which sounds exist | no. It decides about a line in the log and nothing else |

## Rules worth knowing

- **Nothing is locked.** The main thread writes commands into a queue of 64 with two counters, the callback reads them. When the queue is full the call says so: plays are counted in `audio_refused`, music and changed samples are asked for again with the next frame.
- **Samples belong to the bank.** The callback only reads them. After `audio_change_sound` the old ones may still be read, until `audio_done(ticket)` says no. So a file changes under a loop without a gap: the loop goes on in the new samples at the same place, or from the start of them if they are shorter.
- **The position in the samples is checked at every step**, not once per block: with a pitch, at the end of a loop and after a change it could be anywhere.
- **Pitch** is a 32.32 fixed point step and a straight line between two samples. At pitch 1 the samples are copied exactly: the digest of the old mixer is still the same.
- **Loops of one length stay in step.** The new piece begins at the moment where the old one is, so a calm and a fight version can take turns. Others begin at 0. No fade is shorter than 10 ms, so nothing clicks.
- **A third piece** that is asked for while two are fading waits for the first one to be gone. Turning round in the middle of a fade goes back from where the volume is.
- **A project's file goes before the engine's** of the same name (`paper`, `ring`, `stamp`).
- `sounds_open`, `sounds_update` and `sounds_hear` know no App: the editor's Play uses the same ones.

## Limits, and what happens there

| Limit | Beyond it |
|---|---|
| 256 sounds, names up to 63 letters | the rest is left out, and the log names each |
| one sound 10 minutes, all together 20 (115 MB) | left out, and the log names it |
| 32 plays per frame, 16 at once | the later ones are not heard; `audio_refused` counts |
| a file that comes while the game runs: room for 12 MB, or twice the largest sound of the start | "there is no room for the new ...": after the next start it is there |

Memory: samples are 96 KB per second, all of them loaded. Next to them the bank keeps twice the largest sound free for changes, and as much for reading files, 12 MB each at least. A game with 60 sounds of half a second and two loops of a minute: 14.4 MB of samples, 51 MB in all. Twenty minutes in which one piece lasts ten: 358 MB.

## Traps

- Many loud sounds at once are cut off at full level; there is no limiter. A minute of the test room stays at 0.86.
- `plat_shutdown` or `audio_shutdown` comes before the bank's memory goes: two threads read and write in it.
- The first time a file is watched it is read and hashed once more, on the main thread: 7 ms for a loop of a minute.
- A new `.wav` has to be cooked before anybody hears it. The editor and `qge check` do that; `qge run` says that it was not done.

## Tests

`src/platform/audio_test.c` looks at the samples: sines are counted, seams and fades have no jump. `tests/sounds_test.c` goes from files to samples. `engine_tests --tests=sounds_of_the_test_room --keep=1` writes a minute of the test room to `build/test_room.wav`. `tests/make_room_sounds.py` makes its sounds.
