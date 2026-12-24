# 010: Ember Hall, the sample action game

**Owner:** gameplay-programmer. **Module:** M22, `samples/ember-hall/`. **State:** being built since 2026-12-24. **Needs:** 005, 009, 014 and 016, all merged. **Next to it:** 011 makes the figures and sounds; until they come, built-in shapes do.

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
Filled in by the owner.
