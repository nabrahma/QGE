# M22 ship: one file, and finished games

`build/qge` is the whole of QGE. Copied alone into an empty folder it finds its fonts, shaders, sounds, templates and help. `qge export` makes a finished game out of it in the same way: that is the second half of this page.

## The pack

Behind the program stand the files it needs, and at the very end a trailer that says how many bytes that is (`src/platform/pack.h`). The build does it in two
steps: `build/bare/qge` is what the linker made, `cook pack` writes `build/qge.pack`, and `cook join` puts them together.
`cook unpack <program> <folder>` shows what is inside. `build/pack.list` says what goes in, one line per file. CMake writes it when a file comes, goes or gets another name.

| In the pack | From |
|---|---|
| `shaders/*.spv` | `build/shaders`, without `test_*` |
| `assets/fonts`, `assets/sounds` | `build/assets` |
| `kit/`, with `kit/templates/desk` | `kit/`, and `samples/switchboard/` for that template |
| `licences.txt` | `assets/licences.txt` |

**Reading.** Nobody has to know about it. Every function of `platform.h` that reads (`plat_read_file`, `plat_file_size`, `plat_list_files`, `plat_list_folder`,
`plat_is_folder`, `plat_copy_file` as its source, and the file thread) looks at the disk first. If nothing is there and the path is below
`plat_exe_folder()`, it looks into the pack. `pack:/name` is short for the same place. A folder shows both.

**Live reload.** A packed file has the time 0 and never changes, so the watcher looks at it once and is done. When somebody puts a file next to the program, that
one takes over, and when it goes away the packed one is back.

**While a game runs** nothing is allocated: the program file is mapped into memory at the start, and files are unpacked straight into the buffer of whoever asked.

## The codec

Blocks of 64 KiB. Each can be stored as differences to the byte some places before (the writer tries 17 distances, that is what makes pictures small), then
matches with everything before, then Huffman codes of at most 12 bits. The reader is about 100 lines and checks every step. Measured on 2026-12-23:

| | Bytes | Reading all of it |
|---|---|---|
| As they are | 29.8 MB | |
| zlib, level 9 | 8.9 MB | |
| **Ours** | **5.7 MB** | 66 ms |
| lzma | 5.2 MB | |

## Traps

- **The program runs while the build replaces it.** Windows does not allow to overwrite it, but to rename it. `cook join` writes `qge.exe.qge-new`, gives the old one the
  name `qge.exe.qge-old0` and the new one its place. The next build removes the old one. A file is complete from the moment it has its name.
- On Linux `/proc/self/exe` says `qge (deleted)` after that. `plat_exe_path` takes the remark off, so the editor starts the new program.
- **The runtimes are inside**: `/MT` on Windows, `-static-libgcc -static-libstdc++` on Linux. SDL must be built the same way, so there are two of it on Windows:
  `SDL-<commit>-win32-static`, and without `-static` for the sanitizer build, which insists on the DLL.
- The manifest (`tools/cook/qge.manifest`) makes UTF-8 the code page of the program. Without it, a project in a folder called `日本` could not be opened from the command line.
- Two builds of the same code are equal byte for byte. `/Brepro` keeps the time out of the file. `./check portable` tests it.
- Data behind a program is what Godot does too. A signature is made with the pack in place and then stands behind the trailer. `pack_open` finds the pack before it: see "Trust" below.
- The clang variants and the sanitizer build of `./check` take `build/cook` instead of building it again (`QGE_COOK`), and have no program of their own. It would be the
  same one, and `selftest` on Linux makes all of them three times within a limit. gcc builds everything itself, except in the copies of `selftest`.
- **A file that goes away changes no time**, so a build does not notice it. That is what `pack.list` and `assets.list` are for. A `.spv` whose shader is gone stays in `build/shaders`,
  but only shaders with a source are in the list. `selftest` renames and deletes files in a copy and looks into the next program.
- `qge.pack` is made again when `pack.list`, a file in it or `pack.c` changes, not for every change of `cook`: squeezing takes about a second.

## `./check portable`

Lists the libraries that the program asks the system for, copies it alone into an empty folder, imports a sample project there, plays it for 120 ticks and
its own templates too, compares state and picture with the build folder, compares all templates and the help inside with the project (and shows that a program without one of
them fails), replaces the program while it runs, and builds it again to the same bytes.
`qge run <folder> --ticks <n>` is what it uses to play without a window: one line with the hash of the state and of the last picture.

# A finished game

`qge export <project> [--to <file>]`, or "Export..." in the menu of the editor. Order: [`../work/012-export.md`](../work/012-export.md).

| File | What it does |
|---|---|
| `src/agent/export.c` | the command: `check` first, then `qge cook export` in a process of its own |
| `tools/cook/export.cpp` | chooses the files, makes the pack, writes the new program next to its target and renames it |
| `tools/cook/program.cpp` | icon, name and version in the resources of a Windows program, without any other tool |
| `src/ship/ship.c` | the program of the player: window, saves, log, second start, mistakes |
| `src/ship/pause.c`, `settings.c` | the pages over the game; what the player likes, in a file |
| `src/ship/saves.c` | the files of the saved games: read, look at, put aside, erase |
| `src/session/splash.c` | the small window while the graphics card wakes up. Also of the editor and `qge run` |
| `src/editor/ed_export.c` | the dialog. It runs `qge export` and reads what it prints |

**It is the program that exports it**: the same code with another pack. A pack with `game/main.lua` in it makes it a finished game, and then `main` knows no
commands but `--version`. In a finished game what is in the pack is never read from the disk beside it, so a folder `game/` next to it changes nothing. The whole
pack is hashed at the start (10 ms), so a file that was cut or changed says so in one sentence.

**In it:** the scripts as text with those of `things/`, `scenes/`, `documents/`, `clips.txt`, what `project.qge` says without its remarks, everything cooked, the engine's shaders, fonts and three sounds. Lua as bytecode would
be no quicker (a large game has 100 kB of it) and is unsafe to load. The code font is in it because papers use it as their typewriter.
**Not in it:** `tests/`, `.qge/`, `AGENTS.md`, sources of models and pictures, names with a dot in front, templates, the help. `.qge/export.txt` lists what is.

| 2026-12-25, Linux | Size | |
|---|---|---|
| `samples/switchboard/`, the templates | 11.4 MB | 8.1 MB program, 3.0 MB fonts |
| Ember Hall | 19.3 MB | 6 MB of it two loops of music |
| Start of `samples/switchboard/` with `--version` | | 0.02 s, with the look through the whole pack |

## What the player has

- **Another title loses no save.** `save_folder = Old Name` in `project.qge` takes the place of the title in this path, cleaned in the same way (`app_save_names`), with or without quotes. `qge export` prints the folder. The maker has no such line: whoever changes that one leaves the saves behind.
- `%APPDATA%\<maker>\<title>`, on Linux `~/.local/share/<maker>/<title>`: `save.qgs`, `save-2.qgs`, `save-3.qgs`, each with its `.before`, `settings.txt`, `achievements.txt`, `log.txt`. `running` is locked by the game that runs, `front` is what a second start
  writes to bring the first one to the front.
- **The game saves itself**: once in a minute, when it is paused, and when it is left. Windows shutting down counts as leaving: a hidden window in `src/platform/desktop.c` hears it and holds Windows back for up to 4.5 s, so that the game can save and leave. It opens where it was, on the pause page. "Start over" is on that page. No game can say no to it yet.
- **Three saved games.** "Saved games" on the pause page. `settings.txt` says which one is in use (`saved_game = 2`) and has a number for the scripts of each. Going to another one (`go_there`): the present game is written first, and only when
  it is on the disk is the other one read. When that fails one stays, and choosing it once more goes all the same. "Erase" stands on the right of each but the one that is played, and asks. `saved_games = 1` in `project.qge` takes the line away; whoever
  played in the second place before that goes on there.
- **A second chance.** The first save after every start, and after every change of place, writes what it found as `save.qgs.before`, then the new one: two writes in one order, each through a temporary file and a rename, so at every moment at least one is whole.
  A save that is damaged or gone gives way to the one before, and the pause page says so. That one is never written over by itself: only a save that could be read becomes `.before`.
- **No save is lost without a word.** One that cannot be read just now ends the start with a sentence, for a new game would be written over it. The same goes for `achievements.txt` and `settings.txt`: the game starts without them, but writes nothing over them; what was earned is added at the end. One that is damaged gets the name `save.qgs.damaged`, the next one `.damaged2`. When saving
  fails the page says so, and whoever quits is asked once more. Then it is tried a last time, for there may be room now. While ticks fail, the last save stays, if there is one.
- **A save that is whole is never called damaged.** When these scripts cannot use it (a mistake in `game.on_load`, or a game that got its first room), it stays where it is, and a new game begins in the first free place. `settings.txt` has `left_game` until
  a later version opens it; as long as that is there, the page of the saved games is there, too, also with `saved_games = 1`. Only when all three places are taken is it put aside.
- **A new version of the game reads the saves of the old one.** A save knows its `game.version` and which fields `new_state()` had, so what is new is added at every depth and `game.on_load` can do the rest (`script.md`). A save
  from before that order has no such list: for it `settings.txt` has a number of the scripts, and only the first level is filled up. A thing whose kind is gone stays without rules, and the log says so.
- **Settings are no part of the game.** `session_for_player`, `session_set_shake`, `audio_levels` and `plat_bind` stand between the state and what is seen, heard and pressed. A recording has what a key means, never the key.
- **Pause** stops the clock, not the session. `game.own_pause = true` keeps Esc and Start for the game. Whoever holds them for a second gets the engine's page all the same: scripts have no way to change the volume or to leave.
- **A tick that fails** is undone and tried again with the next input. A callback of a thing that fails 10 times in a row is left out, and so is a click, a print or a paper put down (`script.md`, "Mistakes in front of a player"; `src/session/slips.c`). After 120 in a row without anything new to leave out the
  page "Something went wrong" comes: that is `on_tick` of `main.lua`, `new_state`, `on_start` or a room that cannot be entered. An endless loop counts as 12. The log has the Lua, each mistake once and what was left out, the page has none. `log.txt` keeps the last 16 kB of earlier starts.
- **What was left out comes back**: it is tried again after 1, 2, 4 and then every 8 seconds. When something stays away for ten seconds, or 60 ticks of a room failed in all (`session_hurt`), the game goes on and the player reads once "Something in this room has stopped working. If you cannot go on, open a saved
  game or start over", for six seconds and on the pause page until the next room. Whoever makes the game never sees it: there the first mistake stops the game.
- **Texts have room.** A line that is too long gets smaller letters, down to 0.6 of its size (`line_of`), and what stands under a title pushes the lines down (`Says`). `long_words.h` has every text in German and Russian; a new text has to come in there, too, and
  `ship_has_room_for_long_languages` opens every page with them in four shapes of window.
- **Keys**: a control has two keys or mouse buttons and one button of the gamepad. A key that somebody else has asks first: swap, both, or no. A control is never left without any. Esc and Start stay, and 3 to 9 belong to the choices of a game.
  In a room the left mouse button is the attack: when somebody gives the attack another key, `input.pressed` does not come from the mouse any more. A room asks `input:pressed("attack")`.
  A game that draws its own hints asks `qge.key("use")`, and shows the key that the player has now.
  A game that asks for a jump has other usual keys (`plat_usual_jumps`), and only its scripts say that it does: so `ship_open` reads `settings.txt` after them. A file without the line `jump` is of a version that knew none. What stands
  in it as it was usual then has nobody chosen, so it moves to where it is in a game with a jump, and the jump gets the space bar, or what the player's own choices leave free (`make_room_for_jump`).
- **The window** is as large as `window = 1280 720` in `project.qge` says, 1600 x 900 without it. The first start is in full screen, F11 and Alt+Enter change it. On a screen that is smaller the window is smaller, too (`plat_fit_window`).

## When something breaks

- **`log.txt`** begins each start with two lines: the game, the version and the build of QGE and the system; the graphics card and its driver. `qge --version` says the same build.
- **A crash** goes to the end of the log (`src/platform/crash.c`): what it was, the build, and the way through the program as addresses. They count from the start of the program, so they are the same on every computer. Keep `build/bare/qge` (on Windows also
  `qge.pdb`) of the QGE that a game was exported with: `addr2line -i -f -e build/bare/qge 0x1a2b3c`, or `llvm-symbolizer --obj=build/bare/qge.exe --relative-address 0x1a2b3c`. `./check export` ends a game with SIGSEGV and looks its addresses up. The file thread puts no new log in the place of this one after that (`crash_may_move`). **The Windows half was never compiled or run by whoever wrote it.**
- **No Vulkan**: a sentence with the driver to install, in a box when nobody reads the console. On Linux that is when there is a screen and stderr is no terminal.
- **The graphics card is lost** (`gpu_lost`, which is not the same as a window that is small): the game stands still and is saved. If the card does not answer for a second, the game is saved once more and ends with a sentence. Nothing brings a lost device back into a running program.
- **The gamepad that is in use is pulled out, or Steam's overlay opens**: the pause page opens, also in a game with `own_pause`.
- **SDL without X11 and Wayland** is what `./check` builds on a Linux without their headers. `qge export` refuses then (`plat_opens_windows`) and says what to install; `./check` uses an SDL of its own for each of the two, so the next build after installing has the right one.
  The checks themselves go on with `QGE_EXPORT_WITHOUT_WINDOW=1`, which `tools/check.py` sets and nobody else should.

## Trust

Windows shows "Windows protected your PC" for a program without a signature that many people have not started yet. The friend presses **More info**, then **Run anyway**. A browser may say that the file is not often downloaded.
Both stop when the file is signed, and that costs money: a certificate for code from a public authority, or Microsoft's signing service, both of which check who you are.
It is signed last, `signtool sign /fd SHA256 /tr <time server> /td SHA256 "Ember Hall.exe"`. `platform_pack_stands_before_a_signature` and `./check export` show that the pack is still found behind one.
Steam needs no signature: it starts the game itself.

**Licences.** Lua, SDL, the fonts and the other libraries want their notice to come with every copy. `licences.txt` has all of them; `tools/make/licences.py` makes it from their own files, and `./check export` says when it is
out of date. It is in `qge` (`qge help licences --all`) and in every finished game, on the pause screen under "Licences". A game with `own_pause` has that page, too, when Esc or Start is held for a second. This is what the licences ask for as
we read them; nobody with a law degree has looked at it.

## Achievements

`game.achievements` lists them, `qge.achieve(id)` gives one, once and for good. They belong to the player and not to the state, so "Start over" and an old save take none away; a tick that failed and is undone gives none.

| File | What it does |
|---|---|
| `src/session/session.c` | knows which were earned, and says each once: `session_earned` |
| `src/ship/awards.c` | `achievements.txt` beside the save, one id per line. An id that this version does not know stays in it |
| `src/ship/pause.c` | the banner of four seconds, and the page "Achievements" on the pause screen. A hidden one shows as "Hidden" until it is earned |
| `src/ship/steam.c` | tells Steam, if its library lies next to the game, and hears when its overlay opens |

**Steam.** Its library may not be given on by us, so nothing of it is in QGE or in an exported game (decision 28). Whoever has an account there takes `steam_api64.dll` (Linux: `libsteam_api.so`) out of Valve's SDK, puts it next to the game,
and gives the achievements on Steam's pages the same ids as in `main.lua`. The game loads it when it starts, asks what the player has already, and hands over what is missing. Without the library, or with Steam closed, everything else is the same, and it is handed over at the next start with Steam.
A game without achievements starts Steam, too: for the overlay and the hours played. News of Steam are taken one by one (`SteamAPI_ManualDispatch_...`), because the other way wants a class of C++; number 331 is the overlay.
Five versions of `SteamUserStats` are asked for, the newest first. **Tried only with a stand-in** (`tests/support/fake_steam.c`, `ship_tells_steam`): nobody has started a game of ours from Steam yet.

## A Linux file made on Windows

Not possible today: the program that exports is the program that is exported. It would need the other system's `build/bare/qge` as one more file of the pack (8 MB), and `cook export` would take that one instead of itself.
Nothing else in it is of one system: pack and resources are written byte by byte.

## `./check export`

Exports the templates, `samples/switchboard/` and `tests/projects/room`, copies each alone into a folder with a space and an umlaut, and compares state and picture after 600 ticks with the project. A finished game knows one hidden word for that: `--try play|state|run`, with the options of `qge play` and the rest.
On Linux each also opens its window (nobody sees it), is started twice, is told to end, and comes back. Then: twice the same bytes, no path of this computer and no user in the file, seven kinds of damage, resources read back (on Windows with Windows' own functions).
Pictures for people: `build/ship_shots <game> <folder>`.

## Languages

`languages/*.txt` goes into the game. The first start takes the language of the computer if there is a file for it, `pt-BR` before `pt`; after that `settings.txt` says it (`language = de`, or `-` for how the game was written). The pause screen has the line **Language** only when there are files, and its own words come from the same file. Somebody in Hong Kong gets `zh-TW` before `zh-CN`, and either before none.

**Chinese and Japanese.** `.qge/cooked/letters.blob` goes along: a second font under the others (`text_letters`), with what `tools/cook/letters.cpp` found in the files of the game. About 1.9 kB for each letter in the finished file:
all 2,300 of a Japanese game 4.1 MB, 3,000 Chinese ones 5.8 MB. `qge` itself has all 12,680 in it, as outlines (`assets/letters`), 3.1 MB of the program.
