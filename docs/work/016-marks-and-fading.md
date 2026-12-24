# 016: Marks, fading and text in the middle

**Owner:** engine-programmer, who built 014. **Module:** M9, M15, `src/world`, `src/script`, `src/desk`, `src/draw3d` only if it must. **State:** ordered 2026-12-24. **Needs:** 014. **For:** 010, whose fights are made of these.

## Goal
The room template (015) needed two things for each warning on the ground, twelve for one swing of the hero, a file `part.lua` for what is only to be seen, and arithmetic with the last two digits of a colour. After this order a warning is one thing, a swing is one line, and nobody computes with colours.

```lua
-- a warning that fills up: the thing that counts is the thing that is seen
return { mark = "disc", mark_radius = 1.4, mark_width = 0.06, mark_color = 0xFF2010C0, shape = "none", left = 40,
  on_tick = function(me, state) me.left = me.left - 1; me.mark_fill = 1 - me.left / 40 end }

-- a swing of the sword, gone by itself after 8 ticks
qge.spawn("", me.x, me.z, { y = 0.9, turn = me.turn, mark = "arc", mark_radius = 2.1, mark_open = 200, mark_color = 0xD8E8FF70, fade_ticks = 8 })

qge.draw_text("You fell", 960, 470, 60, 0xFFFFFFFF, "middle")
```

## In

1. **A mark is something a thing can have,** like its lamp: `mark` (`""`, `disc`, `ring`, `arc`, `line`, `spot`), `mark_radius`, `mark_width`, `mark_open` (degrees), `mark_fill` (0 to 1), `mark_color`, `mark_glow`. It lies where the thing is, at its height, and turns with it; a line goes forward from the thing, `mark_radius` long and `mark_width` wide. `scale` does not change it. Drawn with `Mark3D`. Everything that knows properties learns them from the one table: scene files, Lua, `api/qge.lua`, `qge state`, the inspector.
2. **`fade_ticks`.** Set to 8, the thing becomes see-through in 8 ticks, with its mark, lamp and sparks, and is then removed, as by `me:remove()`. It stands still while the room is frozen, as `flash_ticks` does. 0 is the usual value and does nothing. A thing that fades is not found by `qge.hit`, `nearest` or a touch: it is on its way out. If it is set back to 0, the thing is whole again.
3. **`qge.spawn("", x, z, fields)`** makes a thing without a kind. It has no body unless `fields` name a `shape`, for what a script puts there without a kind is nearly always only to be seen. In a scene file nothing changes: walls have no kind and do have a body.
4. **`qge.draw_text(..., align)`**: `"left"` as today, `"middle"`, `"right"`: where in the text `x` is. `can_be_seen` in `src/desk/session.c`, which `expect drawn` asks, has to know it too.
5. **What the template taught us about `api/qge.lua`,** one line each: how large the built-in shapes are and that they stand on their place; that every spawned thing has a body of half a metre unless it says otherwise; that whoever is hurt first can remove others of the list that `qge.hit` gave; that `parent` in a scene is a number and in Lua a thing.
6. **The template uses all of this.** `part.lua` goes, `mark.lua` becomes one thing, the banner is in the middle. It should get shorter and look the same or better; its bot still wins, and the numbers of the fight do not change.

## Out
Marks that the player's mouse can hit, curves over time for anything else, text with several colours, a general animation system for properties.

## Interfaces
Additions to `Thing`, to the property table and to `api/qge.lua` are approved as written above. A save from before must still load, or be refused with a sentence: say which.

## Gate
- `./check fast`, `_gcc`, `agent`, `slice`, then `ready` once at the end.
- Tests: each kind of mark is where the thing is, also on a parent (one pixel test per kind against the formula); fading ends in the tick that was said, is saved, undone and replayed to the same hash, stands still in a freeze; a fading thing is hit by nobody; `api` test for spawn without a kind, with and without `shape`; the width of centred text.
- `scene` text and back with every new property. The parser's fuzzer knows them.
- Look at a sheet of the template's fight before and after, side by side.

## Traps
- `Thing` grows, and a rewind keeps many worlds: say in the report how many bytes, and measure the editor's memory for the timeline before and after.
- Fading is state. A picture between two ticks may smooth it, the rules may not.
- `on_draw` still may not change anything.

---

## Report
Filled in by the owner.
