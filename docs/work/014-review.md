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

## Repairs, 2026-12-24

By the builder. Each test below failed before its repair.

| # | What was done | Test |
|---|---|---|
| 1, 2 | `host_play` works out side and volume with the camera of that moment. `Heard` holds what is heard and no place any more. Whatever nobody can hear (beyond 120 m) takes no place in the queue of 32 | `session_room_sounds_have_a_place` with both orders, `session_room_sounds_before_the_next_room` |
| 3 | A piece that fades out is left alone when only the new one is asked for something. Silence and a third piece may make it end sooner, never later: whoever asks for silence at once would otherwise still hear it | `audio_music_that_ends_keeps_its_fade` |
| 4 | `send` empties a full queue itself when there is no device | `audio_without_speakers_never_gets_stuck` |
| 5 | `limit` in `audio.c`: one gain for both ears, at once down, 13 dB per second up, in whole numbers, so that every compiler hears the same | `audio_loud_is_softer_and_never_cut` against the same in fractions, `audio_quiet_is_not_touched` |

**Tests that had to change, because the decisions changed what is right:**
- `platform_mix_adds_and_clamps` is now `platform_mix_adds_and_limits`: where it wanted ±32767 it wants the numbers of the limiter. `platform_mix_to_wav` looks for a peak close to full and below it, and its digests are new.
- `audio_music_has_no_seam` and `audio_music_goes_on_at_the_same_moment` use samples below 0.8, for they compare bit for bit.
- Without a device the queue is never full, so the refusals of a full queue are tested with miniaudio's null device: `audio_queue_is_full_for_a_moment`.
- `session_room_sounds_have_a_place`: the sound at 400 m is not in the list any more, instead of being there with volume 0.

The minute of the test room is written again: `build/test_room.wav` in the builder's worktree, loudest 0.84, nothing cut. No recording changes: none of this is state.
