# 011: Figures, rooms and sounds of Ember Hall

**Owner:** technical-artist. **Module:** `samples/ember-hall/assets`, scripts in `samples/ember-hall/make/`. **State:** ordered. **Needs:** `qge shot` of a room (005 and 009 merged), so that everything can be looked at.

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
Filled in by the owner.
