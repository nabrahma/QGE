# 016: Marks, fading and text in the middle

**Owner:** engine-programmer, who built 014. **Module:** M9, M15, `src/world`, `src/script`, `src/desk`, `src/draw3d` only if it must. **State:** built, reviewed and repaired 2026-12-24. **Needs:** 014. **For:** 010, whose fights are made of these.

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

### What there is

| Point | Commit | What |
|---|---|---|
| 1, 2 | e77d66f, 6e3876f | eight properties, `mark` to `mark_glow` and `fade_ticks`; fading in the world, in saves and in the script |
| 1, 2 | 474e91a | the picture: a mark lies where its thing is, and model, sprite, lamp, mark and the shade under a figure fade together |
| 3, 4, 5 | 714d3be | `qge.spawn("", ...)`, `align` in `qge.draw_text`, sparks of who fades, the lines in `api/qge.lua` |
| 6 | 3e44b00 | the template; `qge check` knows things without a kind; four texts from round 1 of 017 |
| | c3babbd | the sentence for old saves, the documents |

Do not merge a commit between e77d66f and 714d3be by itself: the template kept something of its own in `me.mark`, which is a property since e77d66f, and all its tests fail there. From 3e44b00 on it is right again.

Pages: `world.md`, `session.md`, `script.md`, `templates.md`.

### Decisions

- **`fade_ticks = 8` is gone at the end of the eighth tick,** counting the one that said it. `on_remove` runs, and what hangs on it goes too. In the picture nothing is left in the last tick in which it is there, so it never goes out with a jump. A new number can only end it sooner, 0 makes it whole (changed after the [review](016-review.md), before it started anew).
- **Everything that hangs on a fading thing fades with it and has no body.** A fading wall lets people through at once. `qge.things` and `qge.find` still find it and its `on_tick` goes on: the game may want to make it whole again.
- **Sparks:** a burst belongs to nobody once it flies. `qge.sparks { at = me }` gives it as much as is left of `me` in that moment.
- **A save from before is refused.** F9 says "The saved game is damaged, or from another version". It said only "damaged", which was not true. The test that quotes the sentence was changed with it.
- **Without a kind and without a body, until somebody says otherwise.** Such a thing that gets a kind later gets the body of that kind.
- **`mark` cannot be a game's own field any more.** One that keeps something there is told "imp 2.mark must be a text, got a thing". Our own template and one test did.
- **Texts:** every line of a text is put into the middle by itself, not the block. `expect drawn` knows where it lies.
- **In a crowd** marks and the soft shades under figures share 256 places. Shades are left out first.
- **A mark lies 2 cm nearer to the camera than its thing,** as `draw3d` always did it. A path 2 cm high hid the marks of the template, so the path is 5 mm high now, and the guide says why.
- **The template's blow** is one fan that opens with the sword, not a ready one as in the example above: it is one more line and looks like a movement.

### What changed in contracts

- `world.h`: the fields of `Thing`, `SIGN_...`, `BODY_FADES`, `Body.shown`, `Place.shown`, `world_faded`. Of the 64 bits in `given` 60 are used now: **four more properties fit, then somebody has to make room.**
- `qge_script.h`: `ScriptText` and, in `ScriptHost`, `draw_text_with`, which may be missing. `draw_text` is as it was, for `src/editor` uses it.
- `src/agent/scan.c`: `""` is a kind that is always there. It is not a module of this order, but `qge check` refused what point 3 allows.
- `tests/scene_test.c` reads the words of a choice from the table instead of knowing two of them. `script_api_matches_contract` knows arguments that are one of a few words. `screen_reference` moved from `draw3d_test.c` to `test_model.h`, unchanged, because two tests compare pixels now. The test that `qge.spawn('')` is refused is gone: it is allowed.

### Numbers

| | before | after |
|---|---|---|
| `Thing` | 488 bytes | 520 |
| `Body` | 104 bytes | 112 |
| `World` (undo copies one per tick) | 887,216 bytes | 928,176 |
| a session | 30.10 MB | 30.32 MB |
| a save of the template with the same 23 things, tick 1,200 | 2,956 bytes | 2,963 |
| what the editor's timeline keeps of the template's whole fight: 76 saves, one every 30 ticks | 235,444 bytes | 212,251, because there are fewer things |
| things in the room at tick 200 | 33 | 22 |
| things for one warning, for one blow | 2, 12 | 1, 1 |
| the template's Lua | 313 lines in 7 files | 295 in 6 |

The timeline keeps saves, not worlds, so `Thing` hardly matters to it. Measured with the saves themselves, not in the running editor.

The fight is the same: the bot wins in 2,294 ticks, and at ticks 900 and 2,290 the hero and the imps stand at the same places to the last digit, with the same health.

### Gate

On Windows, on this PC.

| Command | Exit code | Last lines |
|---|---|---|
| `./check.cmd ready` on c3babbd (fast, rules, gcc, sanitizers, agent, images, cook_twice, slice, portable, script, cook) | 0 | `check ready: PASS in 199.6 s` |
| `./check.cmd _fuzz`, which is not part of `ready` here; the scene and the save fuzzer know the new properties | 0 | `check _fuzz: PASS in 53.1 s`, all clean |
| `engine_tests --filter=room_gpu --gpu=1` | 0 | six kinds of mark, alone, on something that is turned and twice as large, and half faded: every pixel but the soft edges against a formula written from the text of the properties. `worst pixel: 1.1 of 255` |
| `engine_tests --filter=session_room_fades` | 0 | 600 ticks with things that fade in every one of them, freezes and one that is made whole: saved in every tick, played three ticks ahead and put back, every seventh time into another session, always the same hash; and the replay |
| `qge play templates/room` | 0 | `OK 4 tests` |

After `ready` only a number in one test and documents changed.

**Faults planted, and found by a test:** an arc 10% too wide, a line that goes backwards, a mark that grows with its thing, one that forgets its parent or the joint, shades that push marks out, a box that does not fade, a fading thing that keeps its body, a save that forgets how long the fading was, things taken away without `on_remove`, sparks at full strength, lines of a text aligned as one block, `expect drawn` that ignores `align`, a thing whose kind comes later and stays without a body. The third one was not caught at first: the pixel test had no scale of its own. It has one now.

**Looked at:** the template's blow and warning before and after, side by side, the whole fight in eleven moments, a fall, and the end with the door's light.

### Not tested

- The real window, and marks between two ticks on a fast screen: only the numbers, `room_fading_takes_all_of_a_thing` looks half way between ticks.
- The inspector with the new properties by hand. Its test, which changes every property, passes.
- Linux by GitHub, macOS, a Steam Deck.

### For the next orders

- **The inspector** (`src/editor/ed_inspect.c`): the properties are in a group called `mark`. It would be good to have `mark` among the usual ones and to open the group when a thing has a mark. The list shows the first word, `""`, as an empty line: "none" would be better there.
- **The Scene screen:** a thing that is only a mark has the small box of a thing without a picture (`room_box` says no), and a click on the mark does not find it.
- **010** can take the fan of `hero.lua` and the mark as they are.
