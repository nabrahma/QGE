# 012: A finished game is one file

**Owner:** pipeline-programmer. **Module:** M22 `ship`. **State:** done on `duet`. **Needs:** 004, 005, 009 and 014 merged. The button in the editor is there, too.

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

**Done on the branch `duet`, 2026-12-25**, by another hand than the owner's, because the PC was off. How it works: [`../modules/ship.md`](../modules/ship.md).

- **`qge export`**: checks, packs, writes next to the target, renames. Ember Hall is 19.3 MB and takes 2.5 s, `game/` 11.4 MB. Twice the same bytes.
- **The file's own name**: icon in nine sizes, name, maker, version, written byte by byte. The program becomes one without a console. A project without an icon gets QGE's, a new `assets/images/qge.png` (drawn by `tools/cook/make_logo.py`).
- **The player's side** (`src/ship`): splash, title, full screen, Alt+Enter and F11, a folder of its own, a second start that brings up the first, pause with volumes, shake, window and controls, a page after a mistake.
- **The editor**: "Export..." in the menu of the project and in the list of commands. What it asks for goes into `project.qge`. It can be closed while it works.
- **`./check export`** belongs to `full`, `ready` and the Windows checks on GitHub.

**Decided on the way, to be looked at by the director:**
1. The game saves itself, once a minute, at every pause and when it is left, and opens on the pause page where it was. The order speaks of "the last save" and nobody else makes one. "Start over" begins anew.
2. The code font stays in, because papers use it as a typewriter. Lua stays text.
3. The engine's pause takes the place of Ember Hall's own (`pause.lua`) in an exported game. To keep its own, `game.own_pause = true`.
4. In a room a mouse button that no control has does nothing, so `input.pressed` stops there when the attack gets another key.
5. The button in the editor did not wait for 007. It is a file of its own and a few lines in `editor.c`.

**Open:**
- Nobody has seen it on a real Windows screen: the icon in Explorer, the splash within 200 ms, the sound sliders by ear, a real gamepad.
- Closed on 2026-12-26: hints follow changed keys (`qge.key`), the notices of licences are in every game, and `window = 1280 720` in `project.qge` says how large the window is.
- The writer of Windows resources has no fuzzer in `./check`: it only ever reads QGE itself. The reviewer ran one for 1.4 million rounds without a finding.
- `./check export` opens no window on Windows: the saves of the try-out would land in the real `%APPDATA%`.
- Tests: `ship_*` (10), `editor_exports`, `platform_keys_can_be_given_away`, `platform_splash_and_full_screen`, `platform_mix_has_two_levels`, `platform_pack_stands_before_a_signature`, `platform_a_game_reads_its_own_files`, `session_room_goes_on_for_a_player`, `app_*`; fuzzers `ship_settings_fuzz` and a seed for `platform_pack_fuzz`.

**The review** (2026-12-25, by one who had not seen it before) found nine faults, all repaired: a save that could not be read for a moment was written over; saves of an older version broke the game; pixel art was drawn smooth, for `images = square` was
left behind; "Show in folder" would have started the game on Windows; a failed save was not told; an `export/.gitignore` of one's own was replaced; a second damaged save deleted the first; the log was gone at the next start; and nothing was kept when
somebody quit while ticks failed. Ten tests did not notice when their feature was gone; for seven of them there is one now, and the picture without the script's error, the full screen at the start and the window that comes to the front are seen by people only.
