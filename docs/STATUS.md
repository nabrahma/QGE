# Status

**Active module:** M9, waiting for a person (see the questions)
**M9a must be playable by:** (write a date before starting)
**Baseline machine:** AMD Ryzen 7 6800HS, NVIDIA RTX 3060 Laptop (and the built-in Radeon), 16 GB, Windows 11

| Module | State | Gate last run | Notes |
|---|---|---|---|
| M0 check | done | 2026-12-22 | `selftest`, `fast`, `rules` green on Windows (clang 23.1.7); those and `full` green in WSL2 (clang 18.1.3, gcc 13.3) |
| M1 base | done | 2026-12-22 | Digests equal in clang and gcc at `-O0` and `-O3`; sine and cosine also over all 2^32 inputs. Five planted bugs caught |
| M2 sim | done | 2026-12-23 | 100,000 ticks replay equally in clang and gcc at `-O0` and `-O3`; 200 saves continue in a new process; 30 to 144 frames per second and stalls change nothing |
| M3 platform | done | 2026-12-23 | Null and SDL3 backends give equal hashes; resizing during a replay changes nothing; the audio callback and the file thread allocate nothing. Main thread never waits longer than 22 us for a 128 MB write |
| M4 script | done | 2026-12-23 | The kit's golden hash comes out exactly. 10,000 reloads leave the state alone. Saving a file to its first tick: 150 ms at worst (limit 250) |
| M5 gpu | done | 2026-12-23 | lavapipe and an RTX 3060: clear exact, 1,000 quads within 1 of 255, validation silent, planted bug found |
| M6 draw2d | done | 2026-12-23 | GPU against the CPU raster: 58.8 dB at worst (limit 45). 10,000 instances built and sorted in 0.14 ms at the median |
| M7 text | done | 2026-12-23 | Wrong edge pixels at worst: MSDF 0.62% (limit 1%), outlines 0.04% (limit 0.1%). Same lines at all five sizes |
| M8 assets | done | 2026-12-23 | Two clean cooks equal; 10,000 file writes, none missed, none false. Placeholder art is not drawn: the desk needs no images |
| M9a toy | **a person decides** | 2026-12-23 | Runs in a window. Whether the paper feels good is for a person |
| M9b shift | **a person decides** | 2026-12-23 | A robot plays the whole shift. `./check slice` replays 30 minutes in another process without a difference |

## Questions for the person

1. **M9a: is handling the paper pleasant?** Play for ten minutes with `build\qge run game` and say go, or what to fix.
2. **G1:** play a full shift with mouse and keyboard, from start to report.
3. **G4:** look at `build/pictures` after `./check slice`. Is the text sharp at every size?
4. **M6 and M7 golden pictures:** look at `build/images/*_cpu.ppm`. If they are right, run `./check bless` in a terminal.
5. **G3:** p99 of CPU and GPU work per frame on a Steam Deck, or on an Intel laptop, with an external tool. Nothing has been measured there.
6. **G6:** change a rule and a line of text in `game/` while the game runs.
7. **By what date must M9a be playable?** Write it at the top (PRD section 10), or strike the line now that it runs.

8. **A sentence for `api/qge.lua`?** The length `#list` of a list with holes (a `nil` in the middle) is not defined in Lua, and it can change after saving and loading. Rules should not depend on it. The contract is yours to change; the proposal is: "`#list` is only reliable when the list has no holes."

## Decisions made while building

**Project**

- QGE is closed source, so the repository has no licence file. A release still carries the notices listed in `THIRD_PARTY.md`.

**M0**

- Headers of ours are included from `src/`: `#include "base/base.h"`. The linter reads the module from the folder name.
- A module's public header is `<name>.h`, and `qge_script.h` for `script`. Other headers are private to their module. The blueprint also says `plat.h` and `asset.h`; the PRD wins, so they are `platform.h` and `assets.h`.
- "Depends on" is read literally. `draw2d` may include `gpu.h` but not `platform.h`.
- The linter also refuses `stdio.h`, `stdlib.h`, `threads.h` and `time.h` in `src/sim/` and `src/desk/`, except in their tests (R1).
- Lua is downloaded at the pinned commit into `.deps/`, not copied into the repository.
- A parser gets its 60 s of fuzzing by adding `src/<module>/<name>_fuzz.c`. Seeds go in `tests/corpus/<name>/`.

**M1**

- `./check full` builds with clang and gcc at `-O0` and at `-O3 -mavx2 -mfma`. A test prints a digest with `test_digest`, and every build must print the same one. No golden hash is stored, so nothing needs blessing.
- The everyday sine test takes every 251st float. `engine_tests --filter=base_float_sine --step=1` takes all of them.
- `pool_find` also rejects the handle a free slot will hand out next. The blueprint's version accepted it.

**M2 and M3**

- `InputQueue` collects the input of frames that run no tick, so a 144 Hz screen loses no click and no wheel step.
- A click counts where it happened, even if the mouse moved on before its tick. The keys are where 1, 2 and space are, on any keyboard.
- The file thread uses a semaphore and atomics, so the main thread never waits for a lock. It calls the system directly, because SDL's file functions allocate (R3). Reading a file that is larger than its buffer fails.
- `audio_init` returns true on a machine without speakers; `plat_error` says why there is no sound.
- The cursor is a 16-bit number of 1/16 units, so on a 21:9 screen it stops about 200 units before the right edge of the desk. Papers cannot be there anyway.
- `InputFrame.text` is always 0: nothing in v0.1 takes letters.

**M4**

- Rules need whole numbers: 5.0 is refused with a hint to use `//`. Extra arguments are errors. A slide takes 1 to 65535 ticks. `draw_text` is white by default and 24 at the smallest.
- All five callbacks and `docs` are required. Every `.lua` file in the folder is loaded, also one that nothing requires.
- `pcall` cannot hide full memory or an endless loop. Rules cannot use the last 3 MB, so undoing and reloading always have room.
- `src/script/lua_config.h` is read before Lua's own source. It keeps `table.sort` from reading the clock, and `x ^ y` from using `pow()` of the system, which differs between Windows and Linux: y may be a whole number or 0.5, anything else is an error with file and line.
- A save from before `new_state()` got a new field loads without that field; only a reload adds defaults.

**M5 and M6**

- The window is always our own RGBA8 texture, copied to the screen, so a readback is what the player saw.
- Tests that need Vulkan have `gpu` in their name and run with `--gpu=1`. Golden pictures come from the CPU raster only, which gives the same bytes everywhere.
- `draw2d_init` limits hold for both lists of a frame together.

**M7**

- No byte of a font file reaches kb: `text.c` checks every number in the blob and `shaper.c` builds a minimal font from them.
- No ligatures. Below 16 pixels per em glyphs are baked bitmaps in four quarter-pixel positions.
- Noto Sans has no Japanese; such text shows boxes and is counted, and does not crash.

**M8**

- Every build cooks `assets/` and copies `game/*.lua` into `build/assets/`. `qge` without arguments plays that copy; `qge run game` plays the originals and follows every change.

**M9**

- A tick is input, `on_stamp`, slides, `on_tick`. A script error undoes all of it, shows file and line, and pauses until a fixed file is saved.
- When `on_start` fails, nothing of it stays, and the next good script starts again with the same seed.
- F5 saves and F9 loads one game, in the user's own folder. A line at the bottom says for two seconds what happened.
- The engine plays "paper" when a paper is picked up and "stamp" for every stamp; scripts play the rest. Every file in `assets/sounds` can be played by its name.
- The scripts are read again when one of them changes and when the list of `.lua` files does (looked at twice a second).
- The desk draws at most 128 things from `on_draw` in a frame, with 8 KiB of text. The log says so once when it is more.
- `./check slice` records its 30 minutes fresh each time. Storing one would store expected hashes, which only a person may approve. Sessions that people play go to `tests/replays/`.
- The tests run in several processes at once, each test in one of them; `./check fast` takes 3 s.
