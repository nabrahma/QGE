# sound (`src/platform/audio.c`, `src/platform/echo.c`, `src/session/sounds.c`)

From `qge.play("hit", { x = me.x, z = me.z })` to the speakers. Contracts: the audio part of `src/platform/platform.h`, the sound part of `src/session/session.h`. Order and numbers: `../work/014-sound-and-screen.md`.

## The way of a sound

1. **Script.** `script_room.c` and `qge_script.c` check the arguments. A name that does not exist is said once, with file and line; the game goes on.
2. **Session.** A place becomes side and volume at once, with the camera of the room as it is in this moment: 0.8 to one side at the edge of the picture, half as loud at 12 metres from what the camera looks at, nothing beyond 120. So a door is heard where it was, though it leads to another room in the same tick. The same sound twice in one tick is one play, the one that is louder as it is heard. An undone tick takes its plays back.
3. **`session_take_plays`** gives them to whoever plays them.
4. **`sounds_hear`** hands plays and the wanted music to the mixer, once per frame.
5. **The mixer** is the callback of the device, in its own thread: 16 voices, and two more for music.

## What is state and what is not

| | saved, hashed, undone |
|---|---|
| which music plays, how loud, its last `fade` | yes. In the save only while music plays, so saves of games without music are what they were |
| where in the piece the music is | no. After loading, the piece begins or goes on where the mixer has it |
| plays that nobody took yet | undone with their tick, neither saved nor hashed |
| the echo that is still in the air | no. How the room answers is a property of the scene, so that is saved |
| what `vary` made of a sound | no. The mixer draws it from its own generator and `qge.random` never moves |
| which sounds exist | no. It decides about a line in the log and nothing else |

## Rules worth knowing

- **Nothing is locked.** The main thread writes commands into a queue of 64 with two counters, the callback reads them. When the queue is full the call says so: plays are counted in `audio_refused`, music and changed samples are asked for again with the next frame. Without speakers there is no callback, so whoever sends also empties the queue.
- **Samples belong to the bank.** The callback only reads them. After `audio_change_sound` the old ones may still be read, until `audio_done(ticket)` says no. So a file changes under a loop without a gap: the loop goes on in the new samples at the same place, or from the start of them if they are shorter.
- **The position in the samples is checked at every step**, not once per block: with a pitch, at the end of a loop and after a change it could be anywhere.
- **Two channels** stay in their ears, for sounds and for music. A side takes from the other ear and moves nothing over.
- **Speakers come and go.** A headset is pulled out, or there was none at the start: a thread of its own (`keep_speakers` in `miniaudio_impl.c`) looks after the device and tries again after 1, 2, 4 seconds and so on, 16 at most, because opening one takes up to 0.4 seconds. The mixer has one owner at a time: the audio thread, or without speakers the main thread, and `audio_look`, called by `plat_poll`, hands it over. Music goes on where it was. Sounds that were asked for in the silence are not made up for, and not called refused. The log says when they go and come. `speakers_pull` pulls the plug in tests.
- **What lasts longer than ten seconds is packed** by the cook tool (`src/base/qoa.c`, the Quite OK Audio format): 3.2 bits for a sample instead of 16. The mixer opens it while it plays, 20 samples at a time, in whole numbers, so every system hears the same. What is lost lies 45 to 58 decibels below Ember Hall's music. Short sounds stay as they are: many play at once, and their beginnings are what one hears most. Vorbis would be smaller, but it works with floats and allocates while it plays.
- **Pitch** is a 32.32 fixed point step and a straight line between two samples. At pitch 1 the samples are copied exactly.
- **Loops of one length stay in step.** The new piece begins at the moment where the old one is, so a calm and a fight version can take turns. Others begin at 0. No fade is shorter than 10 ms, so nothing clicks.
- **A third piece** that is asked for while two are fading waits for the first one to be gone. Turning round in the middle of a fade goes back from where the volume is. The piece that ends keeps its own fade, whatever is asked of the new one. Only silence or a third piece can make it end sooner, and nothing makes it end later.
- **The player's two levels**, `audio_levels`, are taken before the limiter, sounds and music each for itself. A change takes a tenth of a second, so a slider does not crackle. At full they change no bit.
- **The echo of a room** (`echo` and `echo_seconds` of a scene) is a feedback delay network of sixteen lines, after Jot: primes from 21 to 81 ms, mixed by a Hadamard matrix, and each line loses exactly what its length asks for, high tones 2.5 times as fast. What has a place goes into it; music, and sounds without a place, stay beside the ear. Farther away less of the sound is heard and more of its echo, which is how one hears that something is far off. It is measured as rooms are: asked for 0.3 to 3 seconds, the fall by 60 decibels takes 0.9 to 1.05 of that. It works in whole numbers, ends in real silence, and costs nothing when no room asks for it. Another room comes in without a click.
- **The limiter.** Many loud sounds add up to more than speakers can play. What stays below 0.8 of full goes through bit for bit. A higher peak is bent so that it never reaches 1.0, and everything together, both ears alike, is softer from then on; it lets go by 13 decibels in a second. Sixteen full sounds stay a clean sine within 0.3 %.
- **A project's file goes before the engine's** of the same name (`paper`, `ring`, `stamp`).
- `sounds_open`, `sounds_update` and `sounds_hear` know no App: the editor's Play uses the same ones.

## Limits, and what happens there

| Limit | Beyond it |
|---|---|
| 1,024 sounds, names up to 63 letters | the rest is left out, and the log names each |
| one sound 10 minutes, all together 256 MB: 110 minutes of music in two channels | left out, and the log names it |
| 32 plays per frame, 16 at once | the later ones are not heard; `audio_refused` counts, and the log names each such sound once |
| a file that comes while the game runs: room for 12 MB, or twice the largest sound of the start | "there is no room for the new ...": after the next start it is there |

Memory: everything is loaded. A second takes 96 KB for each channel, and 19.4 KB when it is packed: a minute of music in two channels is 2.3 MB. Next to them the bank keeps twice the largest sound free for changes, and as much for reading files, 12 MB each at least.

## Traps

- After a very loud moment the music is softer for a while too. That is the limiter, and it is wanted.
- `plat_shutdown` or `audio_shutdown` comes before the bank's memory goes: two threads read and write in it.
- The first time a file is watched it is read and hashed once more, on the main thread: 7 ms for a loop of a minute.
- A new `.wav` has to be cooked before anybody hears it. The editor, `qge check` and `qge run` do that.

## Tests

`src/platform/audio_test.c` looks at the samples: sines are counted, seams and fades have no jump. `tests/sounds_test.c` goes from files to samples. `engine_tests --tests=sounds_of_the_test_room --keep=1` writes a minute of the test room to `build/test_room.wav`. `tests/projects/room/make/sounds.py` makes its sounds.
