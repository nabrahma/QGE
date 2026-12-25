# 011: Figures, rooms and sounds of Ember Hall

**Owner:** technical-artist. **Module:** `samples/ember-hall/assets`, scripts in `samples/ember-hall/make/`. **State:** done 2026-12-25, on the branch `duet`. Nobody has heard the sounds yet. **Needs:** `qge shot` of a room (005 and 009 merged), so that everything can be looked at.

## Goal
Ember Hall stops looking like cones and boxes. Whoever sees one picture of it knows what it is about: a warm lamp in a cold, burnt hall.

## The look
Low-poly with flat colours, large simple forms, no pictures on them. Everything cold and dark grey-blue; warm orange belongs to fire, to the keeper's lamp and to whatever is about to hurt somebody. Nothing else may be orange. Figures are recognised as black shapes from 18 metres away: the keeper by hood and long staff with a lamp, the Husk thin and bent, the Spitter round with a large head, the Warden wide with a stone shield.

## In
- **Figures** as `.glb` with a skeleton, written by a Python script with the standard library: keeper, husk, spitter, warden. Clips: idle, run, hurt, die for all; dash, hit1, hit2, hit3, throw for the keeper; announce and attack for each enemy. Lengths in ticks from `feel.lua`, poses strong and held long, little in between: from above one sees poses, not movement.
- **The hall:** floor plates in three kinds, wall straight and corner, broken wall, pillar whole and broken, door open and shut, pit edge, the big lamp cold and burning, torch, rubble, two kinds of banner. All on a grid of 1 m.
- **Sounds** as `.wav`: swing light and heavy, hit on flesh, bone and stone in three kinds each, dash, step in four kinds, ember thrown and landing, announcements of the three enemies, door, lamp catching fire (the one that has to be beautiful), hurt, death. Made from noise, sines and filters; none louder than the others by accident.
- **Two loops** of about a minute, calm and fight, same key and speed, so that one can fade into the other.
- `make.py` makes everything again, byte for byte.

## Gate
- `qge cook` without a warning. `make.py` twice gives equal files.
- `qge shot` of every figure in four directions and in the middle of every clip, from the game's camera, and as black shapes. Looked at at least three times, with what was changed each time.
- One picture of a fight in the lit room and one in the dark that could stand in a shop window. The `ui-designer` looks at them.

## Traps
- Sine and power differ between systems: round what is written, or compute it with fractions.
- Joints have scale 1 at rest. Feet stand at height 0, the figure looks along +z.
- A sheet of pictures costs little to look at: many poses in one picture instead of many pictures.

---

## Report
**There:** four figures (keeper 780 triangles and 9 clips, husk 678 and 7, spitter 522 and 7, warden 988 and 10, three of them for the elder), 28 pieces of the hall, 39 sounds, `calm` and `fight` of 60 s each (D minor, 96 beats a minute). `python3 samples/ember-hall/make/make.py` makes all of it in 19 s, with the standard library.

**Gate**
- `qge check` and `qge cook`: no warning. `make.py` twice: 72 equal files.
- `make.py --check`, now part of `./check slice`: the models are those of the scripts and of today's `feel.lua`, and in every tick of hits 1 and 2 the lamp is where `strike.lua` draws its light; the heavy hit, the claw and the shield are up before the blow and down in it.
- The rules are the same: 19 tests pass, and `win.lua` needs 9,991 ticks before and after. Five seeds: 9,991, 10,465, 9,926, 10,344, 10,239.
- `tests/row.play` asked for `staff_pitch`, which is gone. It asks for the clip and its time now; that the staff is behind him then and before him three ticks later is asked by `make.py --check`.

**Looked at,** from the game's camera, in four directions, in the middle of every clip, and in black:
1. The cape looked like fingers: one cloth with a torn end. Idle and run held the staff before the body: it is at his side now, and one sees it in black. The husk struck too high.
2. White edges on plates and rubble came from the light for figures: scenery is `fixed`. A cross on a banner became three embers.
3. By the designer, twelve points, all taken over: the lit room had beige light, so that the fire did not look warm; doors, banners and benches were as orange as fire; the elder looked like flesh; husks were as bright as the lamp; the sweep was white and showed steps; signs and burning steps hid the figures; ash looked like holes; plates like scattered squares.

Pictures for a shop window: `qge shot --input <recording of win.lua>`, tick 1182 (five husks in the dark), 9220 (the elder), 3425 (the lit gallery). By the rules nobody fights in a lit room.

**Found by the reviewer and repaired**
- Hit 2 went around behind his back: 201 degrees lay between two pictures of the clip.
- A clip that was over blended into the next one from its first pose. That was the engine, `src/desk/room.c`; `room_picture_blends_from_the_end_of_a_clip` fails without the repair.
- 44 of 69 hits on stone sounded like the one before. The kind now also comes from the life that is left.
- Sparks of the claw came out of the ground. Feet slid by a quarter to a third of the way.

**Not done:** nobody has heard anything; the sounds were checked by numbers (peaks below 0.9, equal loudness, no jump at the seam of the loops) and by pictures of their frequencies. Hits on `flesh` play when he is hurt himself, for no foe is made of it. Four kinds of a step are four files, not four floors.
