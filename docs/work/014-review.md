# Review of 014, 2026-12-24

By a `reviewer` who did not build it, at ed5ef6b, every fault proved by running it. The programs that show them are in the worktree `agent-abea328dbe86ff7a8`, `build/tmp/t.c`, `u.c`, `v.c` (`bash build/tmp/b.sh t`, then `build/tmp/t.exe`).

| # | Fault | Where | Decision |
|---|---|---|---|
| 1 | A far sound silences the near one: two plays of one sound in a tick are compared by the option `volume`, before distance counts. An imp that strikes far away swallows the hero's hit | `session.c:35-42` | How loud and from which side a play is heard is worked out when `qge.play` is called, with the camera of the room as it is then. The louder one, as heard, stays. Nothing of it is state, hashed or saved |
| 2 | A placed sound in the tick that changes the room is measured with the camera of the new room, so the sound of a door is nearly lost | `sounds.c:346-361` | The same change repairs it |
| 3 | Another volume for the piece that plays starts the fade-out of the piece before it again. A game that ties music to danger hears both for seconds | `audio.c:142-158` | A voice that fades out keeps its own fade, whatever happens to the new one |
| 4 | Without speakers, live reload of sounds stops for good after 64 commands, because nobody empties the queue | `audio.c:126-129` | Without a device whoever sends also takes the commands, before it can fail |
| 5 | (From the builder's report, not a fault of the review) Many loud sounds at once are cut off at full level, which crackles. A fight does that all the time | the end of `audio_mix` | A small limiter on the sum: what stays below 0.8 goes through bit for bit as before, above it never reaches 1.0, and it lets go slowly enough that nothing pumps. A test with 16 loud sounds, and one that quiet ones are untouched |

**Held:** recordings made before the order (1,800 ticks of a room, 18,000 of a desk) replay the same, and all 40 pictures of both games are equal byte for byte. Wrong, endless and huge options are refused with file and line. By reading: the order of queue and tickets between the threads, the places of the pool, the bounds of the "M" tag, undo of music, shutdown.

**Not looked at:** the real window and its start, real speakers or losing them while playing, fog and square pixels by eye, sounds in the editor's Play.
