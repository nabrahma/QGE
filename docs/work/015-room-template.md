# 015: A new project can be an action game

**Owner:** gameplay-programmer. **Module:** `templates/room`. **State:** being built since 2026-12-24. **Needs:** 005, 009 (merged).

## Goal
Somebody chooses "room" for a new project, presses Play and has a small fight that is fun for a minute: a hero that walks, dashes and strikes, a few enemies that come around the walls and say when they will hit, a door that opens when all are gone, and an end. Every file is short enough to be read, and is the example that people and agents copy from.

## In
- `templates/room/`: `main.lua` with the rules, one file for each kind (`hero.lua`, `imp.lua`, what else is needed), two scenes, `tests/start.play` and one bot in `tests/` that plays from the start to the end, `AGENTS.md` for a game with a room, `project.qge`. Only built-in shapes, no assets: it has to work before anything is imported.
- **About 250 lines of Lua altogether**, written to be read: names that say what they mean, numbers at the top of each file with their unit, a comment where a beginner would ask why. No framework, no base classes, no helper library.
- **What makes it feel right**, from `docs/research/combat-feel.md`: attack in three parts, a hit that stops time for a moment, flash, push and sparks, an announcement by light on the ground before every enemy attack, a dash that cannot be hit, a press that is a little early still counts. Pick the few that matter; the sample game 010 has room for the rest.
- `AGENTS.md`: the sibling of the one in `templates/empty`, for rooms: the loop, the files, how a room works, the traps, what done means. At most 50 lines. Keep what both have in common word for word the same.
- `qge new --template room`, the list of `qge new`, the pack, `./check agent`, `./check portable`, and the editor's list of templates (`ED_TEMPLATES` in `src/editor`: one line; its picture on the card may stay as it is for the others).

## Out
Assets, sounds beyond the engine's three, a menu, a second weapon, saving to a file. A framework.

## Gate
- `qge check`, `qge play` with all its tests, `./check fast`, `agent`, `portable`.
- The bot wins, and loses when it does nothing. A minute of it is recorded and played again with the same end.
- Pictures of the start, a fight, a hit, the open door and the end, looked at: at every moment one sees where the hero is, what is dangerous and where to go. Improve what looks weak.
- Read all files once more as somebody who has never seen Lua. What needs explaining twice is rewritten.

## Traps
- What did not work, was not clear or had to be guessed in QGE belongs in the report: this is the first game that is made with it by somebody who did not build it. Do not go around an engine fault, write it down.
- The camera is seen from the hero: walls at its near side hide the floor.

---

## Report
Filled in by the owner.
