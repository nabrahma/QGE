# 017: A stranger makes a game (feature A02)

**Owner:** the technical director runs it, `gameplay-programmer` is not used: whoever knows QGE proves nothing. **State:** done. Rounds 1 to 4 passed, 2026-12-24 and 2026-12-26, the last two in a row with every call counted. **Needs:** 009 with its repairs, 014. **Best after:** 016.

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

### Round 2, 2026-12-26, engine at b9e7602, on the branch `duet`

The wishes: a pawnbroker who learns to see through people and can lose the shop, and a mouse that steals from the pantry of a sleeping cat.

| | Desk: "The Pawnshop" | Room: "Quiet as a Mouse" |
|---|---|---|
| Time, tool uses, tokens | 20 minutes, 55, 316,000 | 12 minutes, 37, 246,000 |
| Lua | 1,098 lines and 313 of tests | 815 lines and 317 of tests |
| What it made | 18 visits in a week, faces that give a lie away, a lens, a book of marks, a page of what one has learned | 28 pieces of food, noise as rings on the floor, a cat that listens, hunts and gives up |
| `check` and `play` at the end | OK, 11 tests | OK, 12 tests |
| Can be won and lost | yes, in three ways each | yes, both tested |

**Seen by pictures:** both are the game that was wished for. The pawnshop could be shown to people as it is. In the pantry one sees at once why the cat wakes.

**What could not be counted:** the transcripts of the two were not kept here, so nobody knows how often `qge` failed. From round 3 on every call goes through a small program that writes it down.

### Round 3, 2026-12-26, engine at c8f8125

The wishes: the reader of a king who cannot read, powerful first and guilty later, and a sheepdog at dusk.

| | Desk: "He Cannot Read" | Room: the sheepdog |
|---|---|---|
| Time, tool uses, tokens | 28 minutes, 44, 307,000 | 34 minutes, 53, 286,000 |
| Lua | 1,426 lines and 276 of tests. It began with the template `empty` | 922 lines and 214 of tests |
| What it made | 13 letters that can be bent, a view from the tower that shows what came of it, 7 endings | a flock of 12 that stays together, two walls, a pen, wolves in packs, dusk |
| `check` and `play` at the end | OK, 12 tests | OK, 10 tests |
| Can be won and lost | yes: every ending has its bot | yes: win, too many lost, too late |
| Calls of `qge` | 589, of them 488 of `qge state` | 366, of them 274 of `qge play` |
| Failures | 35: 26 times a tick after the end, 3 names that `qge api` does not have, the rest mistakes in the game or the command | 273: 264 on purpose, see below, 9 mistakes in the game or the command |
| Same message three times in a row | only inside of their own loops | the same |
| Looked outside its folder | no | wrote scratch files to `/tmp` |

**Seen by pictures:** both are the game that was wished for, and both could be shown. The king's face and the view from the window say what was done. The flock moves as one expects of sheep.

**Passed**, by the four points above. But both went round something, and a loop that asks 488 times is not what a tool should need:

| What stood in the way | Decision |
|---|---|
| "When does the morning come?" was asked with `qge state --at` for every twentieth tick, eight bots long | done: `qge state --path state.phase --changes` says every tick in which a value became another. The 121 calls for one bot are now one, in a second |
| "How often does this bot win, and how closely?" A bot can print nothing, so one let 264 games end with `error("RESULT all home 12 ...")` | done: `qge play --input win.lua --seeds 20 --show state.ending,state.home` |
| No width of a text and no line breaks in `on_draw`. The desk game has a table of its own with the width of every letter | done: `qge.text_size(text, size, width)`, and `width` as the last argument of `qge.draw_text`. New in the contract `api/qge.lua`, and `ScriptText.width`, `ScriptHost.text_size` |
| `qge api measure_text` and `end_game`: "there is nothing called ..." and no more | done: names the functions with one of its words |
| `--sheet` with `--size` | nothing: the message says why, and it was understood at once |
| `AGENTS.md` still describes the files of the template afterwards. One changed it, three left it because "it is your guide" | done: the guide says that this list is theirs |
| Scratch files in `/tmp` | nothing: that is the habit of the agent, not of QGE |

**Files of these repairs:** `src/agent/play.c`, `look.c`, `help.c`, `agent.c`, `inner.h`, `agent_test.c`; `src/script/qge_script.c`, `.h` and their tests; `src/desk/session.c`, `.h`, `view.c`, `session_test.c`; `api/qge.lua`, `api/examples.lua`; the three `templates/*/AGENTS.md`; `docs/modules/agent.md`. And a fault of our own that only showed when several test programs ran at once: `src/desk/pictures_test.c` wrote into one folder for all of them.

### Round 4, 2026-12-26, engine at 21a33b7

The wishes: the judge of a pet show in a village where everybody knows everybody, and somebody who carries a flame through the night and must not let it go out.

| | Desk: "The Puddock Post" | Room: "Before the Sun" |
|---|---|---|
| Time, tool uses, tokens | 14.5 minutes, 48, 304,000 | 25 minutes, 41, 243,000 |
| Lua | 851 lines and 172 of tests | 802 lines and 235 of tests |
| `check` and `play` at the end | OK, 11 tests | OK, 9 tests |
| Can be won and lost | yes, five endings | yes, won, and lost in two ways |
| Calls of `qge` | 127 | 88 |
| Failures | 15: 9 mistakes in the game or a test, 4 times a picture outside of the game's folder, a tick after the end, 1 more | 11: `help run` and `help edit`, `--sheet` with `--size`, twice a picture outside, a tick after the end, the rest mistakes in the game |
| Same message three times in a row | never | never |
| Looked outside its folder | no | no |

**Seen by pictures:** both are the game that was wished for, clear in the first second, and pretty.

The new commands were found and used without anybody pointing at them: `--changes` 5 times, `--seeds` 28, `--show` 19, `qge.text_size` in both games. Together 215 calls instead of 955 in round 3. Both changed the list of files in `AGENTS.md`.

| What stood in the way | Decision |
|---|---|
| `qge help run` and `qge help edit`: "there is no help about" | done: a page for each, which says that these are for people, and what to use instead |
| `--out /tmp/x.png` is refused | nothing: the message says where it may go, and the next call was right |

**Passed, the second time in a row.** A02 is true.
