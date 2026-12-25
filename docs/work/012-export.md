# 012: A finished game is one file

**Owner:** pipeline-programmer. **Module:** M22 `ship`. **State:** ordered. **Needs:** 004, 005, 009 and 014 merged. The button in the editor waits for 007.

## Goal
The director presses "Export", gets `Ember Hall.exe`, sends it to a friend, and the friend plays it: no QGE, no installer, no folder next to it, its own name and picture in the taskbar, sound that can be turned down.

## In

**`qge export <project> [--to <file>]`**. Without `--to`: `<project>/export/<title>.exe` on Windows, without an ending on Linux. It says what it is doing, how large the file is and what the largest things in it are. Before it writes anything it does what `qge check` does, and refuses a game that does not load. The program that exports is the program that is exported: its own code, with the game's pack in place of QGE's.

- **What goes in:** cooked models, images, sheets, sounds; `scenes/`, `documents/`, `clips.txt`; every `.lua` file, precompiled only if that makes loading measurably quicker, else as text; the engine's shaders, fonts and three sounds. **What stays out:** `tests/`, `.qge/`, `AGENTS.md`, sources of models and pictures, everything that starts with a dot, QGE's templates, the editor's icons and code font. A list of what went in stands in `.qge/export.txt`.
- **Written whole or not at all:** next to the target first, then renamed. A game that is running can be exported again (see the traps in `docs/modules/ship.md`).

**The game's own name.** `project.qge` gets `title`, `maker`, `version` and `icon` (a square `.png` of the project, at least 256 wide). On Windows icon, name, version and maker are written into the program's resources, before the pack is put behind it; own code, no `rc.exe` and no other tool, since QGE runs on PCs without an SDK. Without an icon: QGE's.

**What the player gets.**
- The game starts with a double click: no console window, the title in the title bar, full screen without a border the first time, Alt+Enter or F11 for a window. No editor, no F-keys of ours, no command but `--version`.
- Saves, settings and the log are in a folder of the game's own, `%APPDATA%\<maker>\<title>`, with names that a file system takes.
- **A pause screen of the engine's**, on Esc or Start, unless the game says `game.own_pause = true`: go on; sound and music from 0 to 100; shake from 0 to 100; full screen or window; for rooms, the actions with their keys and buttons, to be changed; quit. Settings are not part of the game's state and never of a replay. While it is open no tick runs. It is drawn with `src/ui` in the look of a game, not of a tool, and works with mouse, keys and gamepad alike.
- **A mistake in the script** in front of a player: the game goes on if it can; if every tick fails, one page says in plain words that something went wrong, where the log lies, and offers to go back to the last save. No file names and no Lua on that page.
- Losing the window's focus pauses a room, not a desk.
- **Something to see at once.** The graphics driver needs 1 to 5 s to wake up, and until then there is no window (order 014, point 7): somebody will click a second time. So a small window without a border shows the game's icon and title within 200 ms, drawn without the graphics card, and goes when the first picture is there. The same for the editor and `qge run`. A second start of the same game brings the first one to the front.

**Trust.** Windows warns of programs without a signature. We cannot sign (that costs money and is the director's decision); `docs/modules/ship.md` says what a friend will see, what a signature needs, and proves with a test that a signature behind the pack does not break finding the pack. Steam does not need one.

**In the editor:** "Export..." in the menu, with title, icon, target and a progress line; then "Show in folder" and "Play it". Done by the same command in another process (R13).

Also: `qge run` shows the name from `project.qge` in the title of the window. Today it says "QGE" (seen with Ember Hall on 2026-12-24).

## Out
Installers, stores, updates, macOS, consoles, languages, encryption of the pack, making a Linux file on Windows (say how it would be done).

## Gate
- `./check export`: exports both templates, `game/` and `tests/room`; copies each alone into an empty folder with a space and an umlaut in its name; plays 600 ticks with given input there and compares the state's hash with `qge play`; looks for anything of the project's path, the user's name or `tests/` in the file; exports twice to the same bytes. It belongs to `full`, and Windows runs it on GitHub.
- The resources are read back with Windows' own functions: icon in all sizes, version, name. Explorer shows them: look once.
- Damaged packs, cut files, a file with something appended: refused with a sentence, never a crash. A fuzzer for what is new in reading.
- The pause screen at 1280x720, 1920x1080, 2560x1440 and on 1280x800 (Steam Deck), looked at and improved; used once with keys only and once with a pretended gamepad only.
- A game that fails in tick 100 in front of a player; a game whose save is damaged.
- Size and start of the exported `game/`: to be measured and written down.

## Traps
- `tools/cook/qge.manifest` is a resource too. Writing resources moves everything behind them: do it on the bare program and join the pack last.
- A 13 MB program is copied for each export: read once, write once.
- `SDL_GetPrefPath` makes the folder. Before the game has a title there must be none.
- Alt+Enter must not reach the game as Enter.
- An action that was given a new key must not be left without any; a key can do two things only if the player confirms it.

---

## Report

**Done on the branch `duet`, 2026-12-25:** the window of `qge run` has the name of the game (`app_name`, `name` in `project.qge`, else the folder). All the rest is open.
