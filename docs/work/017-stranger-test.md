# 017: A stranger makes a game (feature A02)

**Owner:** the technical director runs it, `gameplay-programmer` is not used: whoever knows QGE proves nothing. **State:** ordered 2026-12-24. **Needs:** 009 with its repairs, 014. **Best after:** 016.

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
Filled in by the technical director.
