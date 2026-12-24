# 017: A stranger makes a game (feature A02)

**Owner:** the technical director runs it, `gameplay-programmer` is not used: whoever knows QGE proves nothing. **State:** round 1 passed 2026-12-24, repairs being made, round 2 after 013 and 016. **Needs:** 009 with its repairs, 014. **Best after:** 016.

## Goal
We say that an agent gets from a wish to a small working game with nothing but the folder that `qge new` makes. This finds out whether that is true, and what stands in the way.

## How
1. Two folders outside of the repository, `D:\For coding\QGE\stranger\desk` and `...\room`, made by the `qge.exe` of the day in an empty folder (one file, as a customer has it).
2. Two agents of type `general-purpose` (Opus, medium effort: what the director will use when nobody chooses). Each gets the path, the wish and three sentences: work only in this folder; everything you need is in it; stop when the guide's "Done means" is true. Not a word about how QGE works.
3. The wishes, as a director would say them, vague on purpose:
   - **Desk:** "I work the night desk of a small hotel. Guests come with a reservation letter and an ID, and some of them lie. I give them a key or send them away. Three nights, each with a new rule. I want to feel clever when I catch one, and I must be able to lose."
   - **Room:** "I am a lamplighter in a dark cellar. Things in the dark come closer when I stand still, and light hurts them. I have to light five lamps and get out. Short, tense, I can win and I can die."
4. Nobody helps. A question gets the answer "decide yourself".

## What is counted
From the agents' transcripts, by a script: calls of `qge`, how many ended with FAIL, which messages came more than once in a row (then the message did not help), what was looked up with `qge api` or `qge help`, tokens, minutes, lines of Lua. From the games: does `check` and `play` say OK, does its bot win, does it lose when nobody plays, does the recording replay in another process.

Then the technical director plays both by pictures (`qge shot --sheet`), as somebody who has not read the code: is it clear what to do, is it the game that was wished for?

## Passed when
- Both games start, can be won and lost, and replay the same.
- At most one call of `qge` in ten fails for a reason that is not the agent's own mistake in its game.
- No message of `qge` is met three times in a row without the agent getting further.
- Neither agent looked for the engine's source, or gave up on something the guide promises.

Every place where one of them guessed, went round in circles or worked around something is written down here, with a decision: a better message, a line in the guide, a function, or nothing. Then the test is repeated with two new agents and two new wishes, until it passes twice in a row.

## Traps
- An agent that is started from this repository knows its `AGENTS.md`. That is about building the engine and says nothing about making a game, but look in the transcript whether it used it.
- One game that works proves little. The second round, after the repairs, is the real one.

---

## Rounds

### Round 1, 2026-12-24, engine at b7c5a6c

| | Desk: "Hotel Meridian" | Room: "Five Lamps" |
|---|---|---|
| Time, tool uses, tokens | 6 minutes, 27, 104,000 | 14 minutes, 36, 145,000 |
| Lua | 611 lines | 496 lines |
| What it made | 19 guests, 10 of them liars, 3 nights with a rule each | 5 lamps, a door, a lantern that burns down, flares, things that come when you stand still |
| `check` and `play` at the end | OK, 6 tests | OK, 7 tests |
| Can be won and lost | yes, both tested | yes, both tested; its bots win 8 of 10 |
| Failures of `qge` that were not a mistake in the game | 0 | 1 (the false warning about a colour) |
| Same message three times in a row | never | never |
| Looked outside its folder | no | no |

**Seen by pictures:** both are the game that was wished for, and both say in the first second what to do. The hotel is clear and pleasant to read. In the cellar the lamps outside the picture are pointed at from its edge, light and dark are easy to tell apart, and red eyes say who is hunting. Weakest: the CONNECT tag at the mouse in the hotel, and lit ground that ends in a hard edge in the cellar.

**Round 1 is passed.** It proves that the way from the wish to the game exists. It is the first of the two in a row that we ask for only after the repairs, for they change what the next agents read.

| What stood in the way | Decision |
|---|---|
| Desk: the tag of the stamp cannot be changed, stamped papers keep only our words, a paper's place cannot be asked, `on_draw` covers the papers, `input.pressed` against `input:pressed()` | order 013 |
| Desk and room: no text in the middle, no width of a text | order 016 |
| `qge shot --sheet` ends where the bot ends | order 013 |
| `draw_rect` says "use // or math.floor"; with a fraction `//` still gives a float, so the advice fails | better message: `math.floor`. With order 016 |
| `check` says "this colour cannot be seen" about a colour whose opacity is added in the same line | done: it says nothing when more of a sum follows |
| `qge help play` does not say that a bot may keep its own locals, and which seed it plays with | done: two lines in the help |
| A bot cannot say in its own words why it failed; an impossible `expect` was used instead | `error("stuck at the door")` always did this and nobody said so: done, one line in the help |
| `qge api Thing` leaves out 19 lines and says so only at the end; `qge api lamp` does not name the limit of 32 lights | done: whoever asks for one table gets all of it. The limit comes with order 016 |
| `me:way_to` walks through other creatures, and the note speaks only of walls | say it in the note, with order 016; no crowd logic now |
| Two flat discs at the same height flicker | one line in the guide of a room, with order 016: keep 5 mm between flat things |
