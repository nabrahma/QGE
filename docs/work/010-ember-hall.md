# 010: Ember Hall, the sample action game

**Owner:** gameplay-programmer. **Module:** M22, `samples/ember-hall/`. **State:** all four steps built 2026-12-24 and 25, not yet played by a person beyond step 1. **Needs:** 005, 009, 014 and 016, all merged. **Next to it:** 011 makes the figures and sounds; until they come, built-in shapes do.

## Goal
Somebody opens the sample, presses Play and is still there ten minutes later. A keeper of lamps walks through a burnt hall. Every room is dark and locked; whoever stands in it wakes up. When the last one falls, the big lamp in the middle catches fire, the room turns warm and the doors open. Five rooms, the last one with something large in it. It is small, but the fighting has to feel like a real game: this is where we learn whether QGE can carry one.

It is also the test of the engine. Whatever has to be worked around in Lua is a finding, not a detail.

## In

**The keeper.** Runs, turns at once, dashes through people, cannot be hurt while dashing. Three hits in a row with the lamp staff, the third one heavy and with a step forward. A thrown ember as the special: three of them, they come back by hitting. Input is remembered for 8 ticks, a dash cancels everything but the active ticks of the third hit. All numbers begin as in `docs/research/combat-feel.md` and stand in one file, `feel.lua`.

**Three enemies that ask three different questions.**

| Who | What it does | What it asks |
|---|---|---|
| Husk | Walks up, lifts an arm for 30 ticks, hits in front | Are you moving? |
| Spitter | Keeps away, glows for 30 ticks, shoots three embers in a fan | Do you close in, or hide behind a pillar? |
| Warden | Large, not pushed back, 60 ticks of announcement, then a ring on the ground | Do you know when to stop hitting? |

Every attack is announced by pose, light and sound. Two may attack at once from near and one from afar, handed out like tokens in one place. The one in the last room is a Warden with two phases, and calls Husks.

**Rooms** are scene files, made to be opened in the Scene screen later: a floor, walls, low pits, pillars that hide from Spitters, doors, one big lamp. Waves stand in a table next to the scene's name. Between two rooms, one of three boons to choose: faster dash, a fourth ember, burning ground behind the dash. Nine boons in all, each a few lines in its own table.

**Feeling.** Hit stop, shake, flash, sparks, knockback, a low sound under heavy hits, a small zoom when the last one of a room falls. When the keeper is hurt: a red edge and a short slow moment. Death and start again in under three seconds. Life, embers and boons on the screen, large enough for a television.

**Pause and end.** Escape stops everything and shows the keys and the pad. A last picture with time and hits taken.

## In four steps, each merged by itself
1. **One room, the keeper and Husks, and it feels right.** Nothing else until then. `samples/ember-hall/` runs with `qge run`, `feel.lua` holds all numbers, a bot and the tests for cancelling, remembered input and tokens are there. Send one line and the name of a sheet of a fight: the director plays this one before the rest is built on it.
2. Spitter and Warden, embers, the lamp that catches fire.
3. Five rooms, waves, the choice of a boon, the boons.
4. The last fight, pause, the end, all of the gate.

## Known since the order was written (2026-12-24)
- `templates/room` is a small fight with everything that a blow needs: the fan of a blow (`mark = "arc"`), warnings on the ground, tokens, remembered input. Take from it what is good; `docs/modules/templates.md` says why it is made like this. The sample must feel clearly better than the template, or it proves nothing.
- Fading, marks, texts in the middle, a thing without a kind: order 016. Music that fades, own sounds, texts over heads: order 014.
- Two agents that knew nothing made whole games in minutes ([017](017-stranger-test.md)). What they missed is what you will miss: look there first.
- Flat things at the same height flicker: 5 mm between them.
- Lit ground that ends in a hard edge looks cheap. Let the light of a lamp end softly, and use a mark's edge only for something that is a rule of the game.
- The two music loops and the sounds of 011 do not exist yet: use the built-in ones, by the names that 011 will give (a table in one place says which file plays for what).

## Out
A story, talking, a shop, saving between runs, difficulty settings, more than five rooms.

## Interfaces
Lua with `api/qge.lua` alone, as a customer would write it. No file above 300 lines. What is missing in the engine goes into the report as a wish, with the code you wanted to write; the technical director decides.

## Gate
- `qge check` and `qge play` say OK. A test for every rule: cancelling, remembered input, tokens, each boon, doors.
- A bot (`qge play --bot`) that moves, dodges and hits plays from the first room to the end, in at least three seeds of five. Ten minutes of it replay identically, `./check slice` runs them (G11, D01).
- p99 of a tick under 4 ms with the fullest room.
- `qge shot --sheet` of a fight, of every room dark and lit, of the end. Looked at, improved, looked at again.
- Not yours to judge: whether it is fun. Write down five things a person should pay attention to while playing.

## Traps
- Everything that has to survive a load is in `state` or in a thing.
- Hit stop freezes the room, not the player's input.
- Look at one thing only at a time when tuning, and write down before and after.
- `clips.txt` holds the length of animations. A hit is counted in ticks, never "when the clip is over".

---

## Report

### Step 1: one room, the keeper and husks

`samples/ember-hall/`: 12 Lua files, the longest under 230 lines, one scene, eight tests. How it is made: [`../modules/ember-hall.md`](../modules/ember-hall.md).

**Decided on the way**

- **A hit turns towards a foe who is almost where the player aims** (at most 35 degrees, within 3.4 m), and holding the button goes on with the row.
- **A dash does not end the row,** and nothing hurts him in its last tick and two more.
- **A husk that is `sure` finishes its blow** although a light hit lands: the last 16 of its 30 ticks. Light on the ground and a sound say so. A heavy hit still stops it.
- **Those who wait for their turn walk in a ring around him,** 3.8 m away. A turn is given before they come near, not when they lift the arm.
- **The sweep is made of short pieces along the way of the lamp,** not of a `mark = "arc"`: a flat fan with an edge looked cheap, and an edge is kept for what is a rule.

**Tuned, before and after.** Two bots over ten seeds (six for the first line): one steps out of the light, one only hits.

| | Only hits: wounds of 5 | Careful: wounds |
|---|---|---|
| Numbers of the research, waves of 2, 3, 5 | 0.7 | 0 |
| `sure` 16, speed 3.4 to 4.2, waves of 2, 4, 6 | 2.2 | 0 |

**Faults planted, each caught:** input remembered for 7 and for 9 ticks (`early.play`), a wound in the dash (`dash.lua`), the heavy hit can be cancelled (`cancel.play`), the row stays open for 30 ticks (`row.play`), everybody gets a turn, two blows begin together (`turns.lua`). Three of them were not caught at first, and the tests were made sharper.

**Not tested:** how it sounds (nobody can hear it here; the three sounds of the engine stand in), a gamepad, a person.

### Steps 2 to 4: the rest of the game

28 Lua files with 2,063 lines, the longest (`keeper.lua`) with 188; five scenes; 16 files in `tests/`.

**Decided on the way**

- **Each foe asks one question,** as the table of the order says. The spitter shoots along lines that lie on the ground 30 ticks before, a pillar stops its embers. The warden cannot be stopped, but its rest is long.
- **The oldest warden asks all of them at once:** whoever is near meets the shield, whoever stays away is run down over 11 m. If he steps aside it runs into the wall and stands dazed for 95 ticks. At half its life it breaks open, calls three husks, and every blow sends a ring that only a dash goes through. When it falls, they fall with it.
- **Between two rooms** three of the nine boons that he does not have yet. All embers come back, one candle burns again when a lamp catches fire. Whoever falls begins the same room again with all candles, embers and boons.
- **Whoever strikes together comes from different sides** (remark after step 1): 111 to 120 degrees apart on average, before 35 to 48.
- **All words stand on a dark band** above the candles. The names of the rooms lay over the lamp before, and a key hint stood below an offer.
- **In the last room the camera stands 20 m away, not 17,** and goes back to 23 at the end: the run of 11 m was longer than the picture.
- **The fire goes on from the lamp to the pillars,** one every 14 ticks. Before, only the lamp burned in a room that was suddenly bright, and the end looked empty.

**How hard it is.** Eight seeds, each room begun with five candles and no boons. Wounds per room, and how many of eight fell:

| | Porch | Gallery | Cistern | Chapel | Hearth |
|---|---|---|---|---|---|
| Careful: steps out of the light | 0.0, none | 0.0, none | 0.4, none | 0.4, none | 1.5, none |
| Only hits | 2.8, one | 3.9, three | 5.0, all | 5.0, all | 5.0, all |

**Faults planted, each caught:** two in `back.lua` (an ember comes back after 2 or 4 hits), the numbers of each of the nine boons, eight in the last fight (the ring hurts in a dash, or never; it breaks at a quarter; a ring before it broke; a wall costs nothing; husks stay; two come and not three; it calls only once) with a harmless change as control, two in the pause (what was pressed counts, nothing stands still), three after a fall (too slow, wrong room, too few candles), and a new game that keeps the old wounds.

**Ticks.** The ten minutes of the bot, 36,000 ticks through all rooms, in a program that times each: mean 0.14 ms, p99 0.40, worst 2.8. With six husks around him p99 0.38, in the last fight 0.38. With other builders on all cores p99 went up to 2.7. The limit is 4. No command prints this, so it is not part of the gate (wish 8).

**The gate,** on 2026-12-25 with the technical director's branch of b40adc1 merged in.

```
$ ./check.cmd ready                                         exit code 0
  slice      ok         96 s
  sanitizers ok        222 s
  fuzz       ok        219 s
  script     ok         81 s
  portable   ok         15 s
check ready: PASS in 553.5 s

$ ./check.cmd slice                                         exit code 0, what it says about this game
  samples/ember-hall: tests: OK 16 tests
  samples/ember-hall: the last fight keeps its rules, and 9 boons do what they say
  samples/ember-hall: five seeds from the first room to the end: 9901, 10791, 9933, 10343, 10238 ticks
  samples/ember-hall: 36000 ticks of a bot replay the same in another process
check slice: PASS in 39.6 s
```

The slice took 82 s with step 3. It is 39.6 s on a PC with 12 % to do, and 96 s while two others build. Nothing was taken out: the ten minutes begin first and run beside the desk game, four at once, and seed 1 is played once and not twice. The ten minutes are the longest part, and point 9 of order 018 will shorten them.

`qge check` says OK, with one warning that stays visible on purpose (fault 1 below). Looked at: a fight in the porch, in the chapel and in the last room, the run of the oldest warden, each room dark and lit, the offer, the pause, the end. Changed because of it: the fire of the pillars, the camera of the last room, the bands behind the words, the white flash of large foes, the table of the pause.

**Five things to pay attention to while playing**

1. The heavy third hit: does it feel worth its 16 ticks of waiting, or do you leave the row after two?
2. A husk that glows brightly strikes although you hit it. Do you learn that in the first room, or does it feel like cheating?
3. When you are hurt: did you see what it was? If not, which foe, and what stood in front of it?
4. The dash: do you ever press it and nothing comes, or it goes where you did not want to go?
5. The oldest warden: is it clear by itself that a dash goes through the ring, and that a wall is good for you?

**Not tested**

- **How it sounds.** Nobody has heard it. Three sounds of the engine stand in for 27 names, there is no music, and a gate cannot say whether they annoy.
- A gamepad. The keys below the candles are those of a keyboard, whatever he holds (wish 7).
- A person, beyond the first room. A screen with more than 60 pictures a second. Linux: this gate ran on Windows only.
- Whether nine boons are equally good. Each does what it says, that is all.

### After the review

[`010-review.md`](010-review.md) found nine faults and six holes in the gate.

| | What happens now | Proven by |
|---|---|---|
| 1, 2, 3 | `peace.lua`: in the tick in which the last foe falls, shots and rings become sparks, every sign goes, and nothing hurts him until the next room | `way.lua` kills the last spitter while its shots fly; `elder.lua` ends while a husk lifts its arm; `win.lua` counts wounds after every won room |
| 4 | every counted angle goes round (`look.wave`) | three runs begin with a game that has counted 1.9 thousand million ticks |
| 5 | the whole room hears the keys through the keeper, who knows what was pressed in the pause | `way.lua` presses E in the pause, in front of a gift |
| 6 | `leap.lua`: a dash goes up to 1.5 m farther and is across, or it stops at the edge | `pit.lua` dashes about in the cistern and in the chapel |
| 7 | with all nine boons the door opens by itself | `way.lua` with nine boons |
| 8 | the list of boons is larger and on a plate; the end names them in its band | pictures |
| 9 | `qge.key` names the key or the button that the player has (2026-12-26) | `session_room_hints_and_edges` |

**Found on the way, and repaired:** a dash also ended inside the lamp and on benches. A gift that appeared where he stood threw him aside by 0.56 m. In the last picture the camera hung on him, wherever he stood, and half of it was black; now it shows the hall, and the words stand below. On a screen that is not 16 to 9 the bands, the pause, the black between two rooms and the red edge ended inside the picture; now they go on to its edge.

**The gate** names the rooms in their order and counts the boons, falls with a boon in the second room, sees the lamp heal, and an ember end at a pillar and at a wall. The ten minutes end in tick 35,900. The six faults of the review were planted again, and each repair was taken out again: all caught by the gate. That nothing hurts him after a won fight was tried with the bot of the review, for the gate sees the shot that stays before it sees the wound.

### Wishes and faults of the engine

1. **Fault: `qge check` takes a field in a table for a local.** `local waves = require "waves"` and in `new_state` a line of its own `return { n = 0, waves = waves.new() }` gives "`waves` is a local of the file and changes during the game". The field is called `come` here because of it.
2. **Fault: a bot cannot use another file of `tests/`.** `require "tests/win"` says "there is no tests/win.lua in the game folder", and there is one. Either it works or the message says that it never does.
3. **Wish: slow time.** `qge.slow(0.5, 40)`. Now it is `qge.freeze(1)` in every second tick, which should look uneven on a screen faster than 60 pictures (thought, not seen), and nothing slower than half is possible without a jerk.
4. **Wish: `pitch` and `roll` that carry children along.** `me.hood.parent = me.cloak`, then `me.cloak.pitch = 30`. Now every part on top of a leaning one is placed with sine and cosine in `look.lua`. Models with a skeleton (011) will not need it.
5. **Wish: a shake with a direction,** `qge.shake(0.2, 12, { turn = from.turn })`. The one there is jumps to a new random side in every tick; now the camera is pushed through `camera_at` as well.

Points 1 to 9 are in order 018. New since step 1:

6. **Wish: a test that begins in a given room.** `qge play . --scene hearth --bot tests/elder.lua`, or as the first line of a script `0 set state.room = "hearth"`. Now `feel.lua` has a line for it, and `tools/ember_hall.py` copies the game and changes that line ten times. A customer cannot do this with `qge play` at all.
7. **Wish: which hands play.** `if input.gamepad then keys = PAD else keys = KEYS end`, true from the last press of a gamepad until the next one of a key or the mouse. It would have to be in the recorded input, for it is shown and not decided with.
8. **Wish: how long ticks take.** `qge play . --times` with a line such as `36000 ticks, p99 0.40 ms, worst 2.8 ms in tick 14196`. The order asks for a p99, and only a C program next to the engine could say it.
9. **`qge play` is slow with long games.** 9,900 ticks take 1.4 s to play and 7 s with `qge play`, for it plays all of it twice more, once with the scripts loaded anew every second, and draws every tick. That is a good test, but for 36,000 ticks it is the longest part of `./check slice`. `qge play . --bot x.lua --reload_ticks 3600` would try only the first minute of a long game.
10. **Wish: how large the picture is.** `local left, top, right, bottom = qge.view()` in `on_draw`: on a screen of 21 to 9 it goes from -240 to 2160. The red edge of a wound begins at 1920 now, and beyond it is all red. Candles and boons could stand in the real corners. **There since 2026-12-26,** and the red edge uses it.
