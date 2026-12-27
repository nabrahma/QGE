# PRD: QGE

**For the coding agent.** This file says what to build and in what order. `docs/blueprint.md` explains why, with sources, struct layouts and shader sketches. `AGENTS.md` holds the working rules. `docs/STATUS.md` says which module is active. If this file and the blueprint disagree, this file wins.

**Two parts.** Sections 1 to 10 are v0.1, the engine and the desk game, which is built. Sections 11 to 18 are v0.2: the editor, the 3D world and what a game like Hades needs. Where they differ, v0.2 wins.

## 1. Goal

**QGE** is a small native engine in C17 whose games are written in Lua. Build the engine and one playable desk game together. The engine exists to serve games where the camera is fixed and the player handles documents: dragging papers, stamping, reading small print through a lens. Later games may add isometric rooms and lighting.

QGE stands for **Quietide Games Engine**. Code prefix `qge_`, Lua table `qge`, command `qge`.

v0.1 is finished when a player can start the program, work one shift at a switchboard desk, and see a report of their mistakes at the end.

### Finished means all of these

| ID | Requirement | How it is checked |
|---|---|---|
| G1 | A full shift is playable with mouse and keyboard, from launch to report | A person plays it |
| G2 | A recorded 30-minute session replays with no difference in game state | `./check slice` |
| G3 | On Steam Deck at 1280x800, p99 CPU work and p99 GPU work per frame each stay under 12 ms | 2,000 frames measured on a real Deck |
| G4 | Text is sharp at 1280x720, 1280x800, 1920x1080, 2560x1440 and 3840x2160 | Image tests, then a person looks |
| G5 | Saving a Lua file changes the running game in under 250 ms, with the desk unchanged | `./check script` |
| G6 | The whole game under `game/` is Lua. Changing it never needs a C compiler | A person changes a rule and a line of text |
| G7 | Every module passes its exit gate, and `./check full` is green on Linux | CI |

### Not in v0.1

Lighting, 3D meshes, isometric rooms, GPU culling, multithreaded jobs, a layout editor, live reload of C code, Lua coroutines, player mods, networking, macOS, consoles, mobile, right-to-left text, a gamepad layout, and any PS2-style picture treatment. The look is a later art pass. Use flat placeholder art until M9 is signed off.

## 2. Decisions already made

Do not reopen these. If one looks wrong, write the evidence in `docs/STATUS.md` under "Questions" and stop.

| Topic | Decision |
|---|---|
| Engine language | **C17**, compiled with clang 18 or newer. Also keep it building with gcc 13 or newer |
| Game language | **Lua 5.5.1**, the standard version from lua.org, built into the engine. Not LuaJIT and not Luau |
| C++ | Only inside `tools/cook/`, because msdfgen is C++ |
| Tool scripts | Python 3.10 or newer, standard library only |
| Build | CMake and Ninja. One static engine library and one program, `qge`. `qge run <folder>` plays the game in that folder |
| What the engine owns | The desk: papers, dragging, stamps, the lens. Written in C, saved in `DeskState` |
| What the game owns | The rules: who called, what an answer means, what the report says. Written in Lua, saved in one table called `state` |
| Platform layer | SDL 3.4.22 |
| Graphics | SDL3 GPU API with the **Vulkan backend only**, on Windows and Linux. One shader format to ship: SPIR-V |
| Shaders | HLSL syntax compiled by `glslc -x hlsl`. No unbounded texture arrays |
| Threads | Game and rendering on the main thread. One file thread. One audio callback owned by miniaudio |
| Simulation | 60 ticks per second, integers only, seeded random numbers, state hash every tick |
| Drawing | One instanced draw for the desk, one for the lens |
| Text | Baked bitmaps below 16 pixels per em, MSDF from 16 to 512, curves in the shader inside the lens |
| Resolution | Vector mode. Canvas is 1920x1080 units, uniform scale, extra screen area shows more desk |
| Memory | Arenas created at startup. No heap calls after loading |

**Why C17 underneath.** The simulation runs on one thread, so Rust's main advantage, catching data races at compile time, matters little here. C compiles fast and is what both SDL and Lua are written in. The cost is memory bugs, which is why sanitizers and fuzzing are part of every gate and are never optional.

**Why standard Lua 5.5.** It has real 64-bit whole numbers, which exact replays need; LuaJIT only has floating point for ordinary numbers. It lets the engine declare every allowed global name, so a typo is reported when the file loads and never in the middle of a shift. The engine also passes in a fixed hash seed, which removes one source of randomness.

## 3. Repository layout

```text
PRD.md  AGENTS.md  CLAUDE.md  THIRD_PARTY.md
CMakeLists.txt  check  check.cmd        thin wrappers around tools/check.py
docs/        blueprint.md  STATUS.md
src/base/    arenas, pools, random, hash, maths, test macros
src/sim/     fixed tick loop, input log, save, load
src/platform/  window, input, clock, file thread, audio; SDL3 and null backends
src/script/  the Lua host: sandbox, state, reload, error screen
src/desk/    papers, dragging, stamps, regions, lens state
src/gpu/     thin render interface; null, SDL3 and offscreen backends
src/draw2d/  instance buffer, clips, CPU reference raster
src/text/    shaping, layout, glyph atlas, lens curves
src/assets/  blob loading, handles, file watcher
api/qge.lua the script API contract, also read by the editor for autocomplete
game/        main.lua, docs.lua, shift_data.lua: the game, all Lua
shaders/     *.hlsl
tools/       check.py  lint_includes.py  cook/
tests/       goldens/  replays/  corpus/
third_party/ single-header libraries, copied in at a recorded commit
engine-reference-kit/   working prototypes, read only
```

Each `src/<name>/` holds `<name>.h`, `<name>.c`, `<name>_test.c` and, where speed matters, `<name>_bench.c`. A module may include only its own files, `base.h`, and the headers in its "Depends on" row.

## 4. Dependencies

Record every one in `THIRD_PARTY.md` with its commit and licence. Add nothing else without asking.

| Library | Use | Pinned to |
|---|---|---|
| [SDL](https://github.com/libsdl-org/SDL) | Window, input, GPU | tag `release-3.4.22`, commit `4efb4a0d95e8187a77f2574d197e6843e483c5bf` |
| [Lua](https://github.com/lua/lua) | Game scripts. Built from `onelua.c` with `-DMAKE_LIB` and `-Dl_randomizePivot(L)=0` | tag `v5.5.1`, commit `7579fc9d7ed90240487251dfb69168f8e64e9294` |
| [stb](https://github.com/nothings/stb) | `stb_truetype`, `stb_rect_pack`; `stb_image` in the cook tool only | `21866938dc8288aec83f31bb02e655a0d3847cd7` |
| [kb](https://github.com/JimmyLefevre/kb) | `kb_text_shape.h`, text shaping | `bb4b226e3343f13e3043f3291193f180d54c5c76` |
| [msdfgen](https://github.com/Chlumsky/msdfgen) | Glyph fields, cook tool only | `32bd963d1377f107805ca7ab2b729ca54e0285fb` |
| [miniaudio](https://github.com/mackron/miniaudio) | Audio | `877ea4a7c2601c7b0f2a44e83dfac42e6470fea6` |
| [Slug shaders](https://github.com/EricLengyel/Slug) | Outline text in the lens. Keep the credit to Eric Lengyel | `e8c5f6dfdf04c7d855cd4a6d00325a96e72e701d` |
| Fonts | One licensed for redistribution, such as Noto Sans under the SIL Open Font License | Record the version |

## 5. Commands

Everything goes through one script. Each command prints a one-line verdict last and exits with 0 only on success.

| Command | Does | Limit |
|---|---|---|
| `./check setup` | Verifies clang, CMake, Ninja, Python, `glslc`, `spirv-val`; prints how to install what is missing | |
| `./check fast` | Builds, lints includes, runs unit tests and one short replay | 10 s after the first build |
| `./check full` | `fast`, plus sanitizer builds, lavapipe image tests with validation, 60 s of fuzzing per parser | Linux |
| `./check selftest` | Plants known faults and proves each one is caught | |
| `./check cook`, `./check cook_twice` | Builds assets; builds them twice and compares bytes | |
| `./check script` | Script host tests, the hidden-state test on `game/`, and the timing in G5 | |
| `./check rules` | Builds the pinned Lua and plays `game/` against the fake engine in `engine-reference-kit/script/shift_test.lua` | 5 s |
| `./check slice` | Replays the recorded session headlessly | |
| `./check bench` | Runs benchmarks, prints medians and p99, compares with the stored baseline | |
| `./check bless` | Replaces golden files. **People only. The agent must never run it** | |

On Windows use `check fast` and `check script` natively. Run `check full` in WSL2 or let CI run it.

## 6. Requirements that apply everywhere

- **R1 Determinism.** `src/sim`, `src/desk` and scripts never read a clock, file, pointer value, thread ID, uninitialised byte or global random state. Compile everything with `-ffp-contract=off`, and never with `-ffast-math`.
- **R2 Integers in game state.** In C, positions are whole numbers of 1/16 canvas unit. Scripts see whole canvas units and whole degrees. Angles are 16-bit turns. Rotation inside the simulation uses a 1024-entry integer sine table in Q15.
- **R3 Memory.** After loading, zero calls to `malloc` and `mmap`. A counting allocator enforces it in tests. Lua gets one fixed 16 MB block at startup and its own allocator inside it.
- **R4 Limits.** Every array has a fixed capacity and a defined result when full: refuse and count, never overwrite.
- **R5 Untrusted bytes.** Save files, replays and blobs are validated before use. Malformed input returns `false`. It never crashes.
- **R6 Pipelines.** Create every GPU pipeline during loading. Creating one later fails a test.
- **R7 Slow version first.** Any optimised routine ships with a simple reference version and a test that compares them.
- **R8 Script mistakes never crash the engine.** A failed tick is undone completely, desk included. The game pauses, shows file, line and message, and continues once a fixed file is saved.
- **R9 Errors in C.** Programmer mistakes assert. Expected failures return a value. No hidden fallback.

## 7. The game slice

This is a small version of a switchboard desk. A first draft of the Lua side is already in `game/`, and it passes `engine-reference-kit/script/shift_test.lua` against a fake engine. Change names, calls and text freely. Keep the rules table for v0.1, because the tests depend on it.

**The shift.** Six calls arrive one at a time. Each prints a slip with a vague request. A directory page lists twelve people with numbers and short descriptions. The player decides who is meant, or refuses the call. Nothing says whether a decision was right until the report at the end.

| Action | Input | Rule |
|---|---|---|
| Drag a paper | Hold left mouse | The topmost paper under the cursor comes to the front and follows it. Papers cannot leave the desk by more than half their size |
| Rotate a paper | Mouse wheel while dragging | 1/64 turn per step |
| Choose a stamp | Keys `1` CONNECT, `2` REFUSE | Shown at the cursor |
| Stamp | Right click | Leaves a permanent mark on the topmost paper under the cursor |
| Decide | Consequence of stamping | CONNECT with its centre in a directory row answers the current call with that person. REFUSE with its centre on the current slip refuses it. Any other stamp is only ink |
| Lens | Hold `Space` | A circle at the cursor, 480 units wide. Wheel changes zoom from 1x to 32x |
| Next call | Automatic | The slip slides away at once. The next call arrives 90 ticks after the decision |
| Report | After the sixth decision | Lists each call, the player's answer and the right answer |
| Save and load | `F5`, `F9` | Whole state, including every stamp |

**At least one call needs the lens:** two directory entries share a name, and only print 6 units tall tells them apart. Ordinary text is never below 24 units, which is 16 pixels at 1280x720 and at 1280x800.

**Desk state, in C.** This is the starting layout. Add fields only with a test that needs them.

```c
#include <stdint.h>

enum { MAX_PAPERS = 32, MAX_STAMPS = 256, MAX_FIELDS = 64, POS_ONE = 16 };  // 16 = one canvas unit

typedef struct {
    int32_t  x, y, to_x, to_y;          // to_x, to_y: end of a slide
    uint32_t doc;                       // FNV-1a hash of the document name, so reloads cannot shift it
    uint16_t angle, id, slide_ticks;    // ids count up and are never reused within a shift
    uint8_t  z, flags;
} Paper;
typedef struct {
    uint32_t paper_id;
    uint16_t art_id, pressure;
    int32_t  x, y;                      // 1/64 document unit, relative to the paper
    uint16_t angle, scale_8_8;
    uint32_t seed, tick, reserved;
} StampRec;
typedef struct { uint16_t paper_id, field; char text[156]; } FieldText;   // UTF-8, zero-terminated

typedef struct {
    uint32_t tick, paper_count, stamp_count, field_count, next_id;
    int32_t  held;                      // index into papers, -1 = none
    int32_t  grab_x, grab_y;            // cursor offset at pickup
    int32_t  lens_x, lens_y;
    uint32_t lens_on, lens_zoom_8_8;    // 256 = 1x, 8192 = 32x
    uint32_t tool, stamps_refused;      // stamps_refused counts marks past MAX_STAMPS
    Paper     papers[MAX_PAPERS];
    StampRec  stamps[MAX_STAMPS];
    FieldText fields[MAX_FIELDS];
} DeskState;

_Static_assert(sizeof(Paper) == 28, "Paper");
_Static_assert(sizeof(StampRec) == 32, "StampRec");
_Static_assert(sizeof(FieldText) == 160, "FieldText");
```

**Rule state, in Lua.** One table called `state`, holding only whole numbers, strings, booleans and tables of those. The game writes its rules like this (full version in `game/main.lua`):

```lua
function game.on_stamp(state, stamp)
  if state.phase ~= "call" then return end
  if stamp.art == "connect" and stamp.region == "person" then
    decide(state, stamp.value)
  elseif stamp.art == "refuse" and stamp.paper == state.slip then
    decide(state, 0)
  end
end
```

**One tick, in order:** desk input, then `on_stamp` once per new stamp, then slides, then `on_tick`. `on_draw` runs once per frame and may only read.

**A save, a replay checkpoint and the hash all cover the same bytes:** `DeskState`, the random generator, then `state` written with sorted keys.

## 8. Modules, in order

Work on one module at a time. The next one starts only when the gate is green and `docs/STATUS.md` says so.

| Module | Depends on | Blueprint section |
|---|---|---|
| M0 `check` | nothing | 6 |
| M1 `base` | M0 | 1 |
| M2 `sim` | M1 | 6, M2 header |
| M3 `platform` | M1, M2 | 6 |
| M4 `script` | M2, M3 | this file, and `engine-reference-kit/script/` |
| M5 `gpu` | M3 | 2 and 6, M5 header |
| M6 `draw2d` | M5 | 4 |
| M7 `text` | M6 | 4 |
| M8 `assets` | M2, M5, M7 | 5 |
| M9 `slice`, with `src/desk/` | all above | this file, section 7 |

### M0 `check`: the safety net

1. CMake project with an empty engine library, the `qge` program and `engine_tests`.
2. `tools/check.py` with `setup`, `fast`, `full` and `selftest`. Later commands print "not built yet" and exit with 1.
3. `tools/lint_includes.py` that enforces the table above.
4. GitHub Actions on Ubuntu 24.04 running `./check full`, and on Windows running `check fast`.
5. A test runner in `src/base/test.h`: under 150 lines, filter by name, prints file and line on failure.
6. `./check rules`, so the person can write and test game rules in Lua from the first day.

**Gate:** `./check selftest` plants a forbidden include, a heap overflow and a failing test in a temporary copy, and reports all three. `./check fast` finishes in under 10 seconds on a second run.

### M1 `base`: memory, handles, numbers

1. Arenas: permanent, level, `frame[2]`, `scratch[2]`. Freed memory is filled with `0xDD` in debug builds.
2. The generational handle pool from blueprint section 1.
3. PCG32 random numbers and a 64-bit FNV-1a hash.
4. Integer sine table, plus `eng_sinf` and `eng_cosf` for drawing.
5. `parallel_for(count, grain, fn, ctx)` with a serial body.

**Gate:** 1 million random pool operations match a plain reference map. Every stale handle is rejected. PCG32 matches the published reference output for the same seed. Results of the float functions hash equally under gcc and clang at `-O0` and `-O3`. Sanitizers are clean.

### M2 `sim`: a world that can be replayed

1. The API in blueprint section 6, M2: `sim_init`, `sim_step`, `sim_hash`, `sim_save`, `sim_load`. `src/sim/` owns the loop, the input log and the replay file. The rule set supplies those functions: a toy one in the tests now, and from M9 on the desk plus the Lua host.
2. `InputFrame` with `cursor_x` and `cursor_y` in 1/16 canvas unit. 1920 x 16 = 30,720 fits a signed 16-bit value.
3. A loop that turns real time into whole ticks, at most 5 per frame, and gives the renderer an interpolation factor.
4. A replay file: header, seed, one `InputFrame` per tick, state hash every 60 ticks. On a mismatch, print the first differing tick and field.
5. The toy rule set: 16 papers that move and spin using the integer rules in section 6.

**Gate:** 100,000 ticks replay to the same hash under gcc and clang, `-O0` and `-O3`. Save at a random tick, load in a new process and continue for 600 ticks, for 200 seeds, with equal hashes. Feeding the same log at 30, 60, 90 and 144 frames per second gives the same hash. 60 seconds of fuzzing `sim_load` is clean.

### M3 `platform`: window, input, files, sound

1. An SDL3 backend and a null backend behind one header.
2. Convert mouse position to canvas units before it reaches the input log.
3. A file thread with a request queue. The main thread polls results and never blocks.
4. miniaudio compiled in its own file, with "play sound" commands coming out of the simulation as data.

**Gate:** one replay gives equal hashes under both backends. An offline mix to WAV has a stable hash. The audio callback makes no allocation. Resizing the window during a replay changes nothing in the state.

### M4 `script`: games written in Lua

`engine-reference-kit/script/` is a working host in 263 lines that passes its tests under gcc, clang and the sanitizers. Start from it.

1. **Move it into `src/script/`** behind `qge_script.h`. No Lua type may appear in that header. Replace its static save buffers with arena memory.
2. **Match `api/qge.lua` exactly.** Every function there exists in C, checks its arguments, and has a test. No function exists in C that is missing there. In M4 the desk functions only record their calls; M9 makes them real.
3. **Add `require`** for files inside the game folder only. All files reload together, so a half-updated set can never run. Add `require` to the list of declared globals.
4. **Keep these protections from the prototype:**
   - Unknown global names are load errors, and `_ENV` is refused.
   - `pairs` runs in sorted order. Clock, files, `math.random`, trigonometry and object addresses are out of reach.
   - Engine tables are read only.
   - An endless loop stops after 2 million steps, even inside `pcall`. Running out of memory is an error, not a crash.
5. **Reload when a file is saved.** Until M8 adds the watcher, the file thread checks the game files' modified times every 100 ms. Keep `state`. Fields that are new in `new_state()` get their default. If the new code fails to load, the old code keeps running.
6. **Transactional ticks.** Snapshot after each good tick. On failure, restore the desk and `state`, pause, and show the error on screen.
7. **Hidden state test.** Run a replay of `game/` twice, once straight through and once with a save, script reload and load every 100 ticks. Different hashes mean the script keeps data outside `state`, for example a counter in a file-level `local`. Report it in those words.
8. Reloading during a recording starts a new replay segment from a saved state.

These limits protect the player's save from the author's mistakes. They are not a wall against hostile code, so loading other people's mods stays out of v0.1.

**Gate:** all 12 kit test groups pass inside the engine, with the golden hash equal under gcc and clang. The hidden state test passes on `game/` and fails on a planted file-level counter. 10,000 reloads during a replay leave the hash unchanged and memory bounded. From saving a file to the first changed frame takes under 250 ms. On Steam Deck, p99 script time per tick stays under 1 ms. The prototype took 0.01 ms for its small test script and 0.22 ms with 300 moving items at the median, on a 2.1 GHz server core.

### M5 `gpu`: the thin render interface

1. The header in blueprint section 6, M5. No SDL or Vulkan type may appear in it.
2. Null, SDL3 and offscreen backends. Start from `engine-reference-kit/gpu_smoke/`, which already renders headlessly.
3. Follow SDL's fixed SPIR-V sets: vertex resources 0, vertex uniforms 1, fragment resources 2, fragment uniforms 3. Compute uses 0 for read-only, 1 for read-write, 2 for uniforms.
4. Shader reload: compile, validate with `spirv-val`, build the pipeline, swap at the frame boundary. On error keep the old one.
5. `gpu_timings` returns 0 entries. SDL 3.4.22 has no GPU timestamps, so measure G3 with an external tool until SDL 3.6 ships.

**Gate:** on lavapipe with validation and synchronisation checks on, a clear is exact, 1,000 overlapping half-transparent quads in one draw match the CPU reference within 2 of 255, and 100 repeats hash equally. **Validation prints to the program's output, not to SDL's log.** The script must search that output for `VUID`, `SYNC-HAZARD` and `Validation Error`, treat a crash as a failure, and prove with a planted binding bug that the search works.

### M6 `draw2d`: everything on the desk in one draw

1. `Inst`, `Xform` and `Clip` from blueprint section 4, with the same sizes.
2. The CPU reference raster first: rounded boxes, borders, sprites, rotated clips, premultiplied blending.
3. The shader and the instance builder. Order comes from paper depth, then insertion order, and the sort is stable.
4. Stamps as instances clipped to their paper.

**Gate:** rounded boxes stay within 0.06 coverage of 32x32 supersampling. GPU and CPU images agree above 45 dB PSNR. A paper at 0, 10, 45 and 90 degrees with three nested clips leaks nothing beyond 1 pixel. At most 2 desk draws per frame. Building 10,000 instances takes under 0.5 ms at the median on the baseline machine.

### M7 `text`: from tiny print to the lens

1. Shape with `kb_text_shape`, lay out once in document units, cache by string and style.
2. Bitmap glyphs below 16 pixels per em.
3. MSDF atlas at 64 pixels per em, range 8, stored uncompressed and sampled as linear data.
4. The lens draw, with glyph curves evaluated in the shader.

**Gate:** in `engine-reference-kit/text/`, the shipping font has under 1% wrong edge pixels from 16 to 512 pixels per em with MSDF, and under 0.1% from 24 to 4096 with outlines. Line breaks are identical at all five resolutions in G4. Zooming never re-wraps a line. A test language with 40% longer strings fits every box.

### M8 `assets`: cooked files

1. The `cook` tool: images, fonts and sounds, written as relocatable blobs keyed by content hash. Lua files are copied as text and packed for release.
2. Loading through handles, with a swap at the frame boundary when a file changes.
3. A watcher that treats events as hints and re-hashes before acting.
4. Placeholder art drawn by the cook tool itself, so no asset blocks progress. Store images as RGBA8. Block compression waits until size is a measured problem. (It was one on 2026-12-26, see decision 15.)

**Gate:** two clean cooks are byte-identical. Touching a file without changing it cooks nothing. Every blob loads at 16 random addresses. 60 seconds of fuzzing per loader is clean.

### M9 `slice`: the game, in two steps

**M9a, the toy.** Build `src/desk/`: one desk, one document, one stamp, one lens, connected to the `qge` functions from M4. Documents come from `game/docs.lua`, including fields and regions. Stop there and ask a person to play it for ten minutes. If handling the paper is not pleasant, fix that before adding rules.

**M9b, the shift.** Run the Lua game in `game/` on the real engine: six calls, the directory, the decisions, the report, saving and loading, and three sounds: paper, stamp, ring.

**Gate:** unit tests cover every row of the action table, including a stamp exactly on a row edge, 257 stamps, a stamp on a rotated paper, and a decision during the slide-away. A stamp keeps its document position at 1x and 32x zoom and after a save and load. `./check slice` replays a recorded 30-minute session. Then a person checks G1, G3, G4 and G6.

### After v0.1

See section 11. M13 `cull` came on 2026-12-26 as `src/draw3d/seen.c` (decision 19). Still waiting for a profile that asks for them: M12 `jobs` (decision 20) and live reload of C code from the blueprint.

## 9. Where a person must decide

| Moment | What the person does |
|---|---|
| End of M0 | Runs `./check selftest` and reads its output |
| Any change to a public header | Approves it before the code changes |
| First golden image of M6 and M7 | Looks at it, then runs `./check bless` |
| End of M9a | Plays the toy and says go or fix |
| G3 | Runs the build on a Steam Deck, or on an Intel laptop if there is no Deck, and records the numbers |

## 10. Stop rule

Before M0, write a date in `docs/STATUS.md` by which M9a must be playable. Eight working weeks is a reasonable start; it is a judgement, not a measured figure. If the date passes, or two weeks in a row produce nothing a player could see, stop and move the game to raylib, Godot or Unity. The Lua rules are short and the document layouts are plain tables, so both can move with it.

---

# Part 2: v0.2, an engine you can sit down and work in

## 11. Goal

**Open QGE, press New, press Play, and change everything from there.** v0.2 turns the engine into a program with windows, a code editor and a scene editor. It can make three kinds of game. The third came on 2026-12-26, asked for by the director:

- **Desk games** like Papers, Please: documents, stamps, a lens. Built in v0.1. v0.2 adds photos, colours and pages on papers, stamps of the game's own, and a counter where papers are handed over (order 013).
- **Action games seen from above** like Hades: a 3D or painted 2D room, a fixed slanted camera, fast fighting, many enemies.
- **Games seen from the side** like Hollow Knight: painted layers with depth, running, jumping and climbing, and a world of rooms that belong together.

One game may use both, for example a desk with a room behind it.

### Finished means all of these

| ID | Requirement | How it is checked |
|---|---|---|
| G8 | From starting QGE to playing a new project: under a minute, without a terminal | A person does it |
| G9 | A room is built with the mouse: place, move, turn, scale, light, undo, save. The running game shows it after a restart of the scene | Editor tests, then a person |
| G10 | All code of a game can be written in QGE. A mistake shows its line within 250 ms of saving | `./check fast`, then a person |
| G11 | The sample action game has moving, dashing, attacking, three kinds of enemy and a room that locks until it is cleared. A robot plays it for ten minutes, and the replay is identical | `./check slice` |
| G12 | A paper is laid out with the mouse and used by the desk game | Editor tests, then a person |
| G13 | The last two minutes of play can be dragged back and continued from any point | Editor tests |
| G14 | Export makes one program file that runs on a PC without QGE | `./check export` runs it from another folder |
| G15 | 100 moving models, 32 lights and 4,000 sparks at 1920x1080: p99 under 12 ms on a Steam Deck | A person measures. Until then only our own PC is known |

| G16 | QGE is one file. No installer, no registry, no Visual C++ package, no SDK. Copied alone into an empty folder, `qge` opens the editor, imports assets, plays and exports | `./check portable` copies it, looks at what it links to, and does all four |

| G17 | An AI agent can make a game with QGE from the command line alone: create, edit, check, play with given input, see a picture, read the state, export | `./check agent`: a script does all of it, and a coding agent that has never seen QGE follows the project's own guide |

### Not in v0.2

Visual scripting, plugins, an asset store, rigid-body physics, slopes and jumping, navigation meshes, terrain, a shader editor, an animation editor (use Blender), global illumination, networking, consoles, mobile and macOS. If a game of ours needs one of these, it gets a line here first.

Added since, because the director asked for an engine that can stand beside the others (2026-12-26): **slopes** as a matter of the picture alone, without jumping (decision 21), and **translations** (decision 22). And **jumping, with slopes that count in the rules**, in rooms seen from the side only (decisions 30 to 32).

## 12. Decisions for v0.2

| Topic | Decision | Why |
|---|---|---|
| The editor | Part of `qge`, drawn by our own `draw2d` and `text`. `qge edit` opens the project list, `qge edit <folder>` a project | One program, sharp at every size, and the editor tests the engine every day |
| Interface code | Our own, in C17, immediate mode: a button is a function call that returns true when it was clicked | No state to keep in step, no callbacks. The usual library is C++ and does not look like ours |
| Things in the world | One struct `Thing`, up to 1,024 per scene, and one table of its properties. The table makes the scene file, the inspector, the Lua fields and the help | A new property is one line. This replaces the node classes of a general engine |
| Scene files | `scenes/<name>.scene`: plain text, one block per thing, only what differs from the default | Readable, and Git can merge it |
| Numbers | `src/world` may use floats under the rules of section 14. The desk keeps whole numbers | Directions and speeds need them. Box2D shows it can be exact |
| Movement | Circles against circles and boxes, on flat ground. x is right, z is towards the camera, y is up. One unit is a metre | Enough for both kinds of game, and testable to the last digit |
| Characters | Skinned glTF models, or sprite sheets that stand on the ground and face the camera | The first Hades did the one, the second does the other |
| Light | One sun with a shadow, up to 32 lamps, a warped diffuse curve and a rim | See `docs/research/v0.2.md` |
| One file | Everything is linked in, the C and C++ runtimes too. Fonts, shaders, sounds, templates and help are packed onto the end of the program. A file of the same name next to the program wins, which is how live reload works while developing QGE | As Godot does it. Deleting the file removes QGE |
| Made for agents too | Everything the editor can do is also a command, and every project file is plain text. Commands print one short line per fact, mistakes as `ERROR file:line: text`. A new project brings its own `AGENTS.md` | The director says what the game should be, an agent builds it. The editor and the agent work on the same files at the same time |
| Exported games | The same program with the game's pack at its end instead. It starts the game, not the editor | One thing to build, and the player gets one file |
| Settings and saves | `%APPDATA%/Quietide Games/QGE` on Windows, `~/.local/share` on Linux. With a file named `qge_portable` next to the program: next to the program | Nothing else is ever written outside a project |
| Project files | `project.qge`, `*.lua`, `scenes/`, `documents/`, `assets/images`, `assets/models`, `assets/sounds` | Fixed places, so nothing has to be configured |
| Importing | The cook tool becomes part of the program. The editor starts `qge cook` as its own process when a file in `assets/` changes. The engine still reads only checked blobs | A damaged picture can stop `cook`, never the editor |
| Undo | Compare the scene before and after each action and keep what changed | One piece of code for every action there will ever be |

New dependencies, each only where it is named: [cgltf](https://github.com/jkuhlmann/cgltf) (MIT, `tools/cook` only), [JetBrains Mono](https://github.com/JetBrains/JetBrainsMono) (OFL 1.1, the code font), [Lucide](https://github.com/lucide-icons/lucide) (ISC, the icons of the editor).

## 13. What a project looks like

```text
my-game/
  project.qge          name, window size, what a player reads. The first scene stands in main.lua
  main.lua  *.lua      the rules, as in v0.1
  scenes/arena.scene   the things in one room
  documents/pass.doc   the layout of one paper
  assets/images/*.png  assets/models/*.glb  assets/sounds/*.wav
  .qge/                made by the editor, never in Git
```

A scene:

```text
qge scene 1

[scene]
sun = 0.9 0.8 0.7
camera_distance = 18

[thing]
id = 1
name = Zoe
kind = player
at = 0 0 2
model = hero
```

A kind in Lua. `me` is the thing. Its built-in properties and your own fields read and write the same way, and all of it is saved:

```lua
local imp = { model = "imp", radius = 0.4, solid = true }

function imp.on_spawn(me, state) me.hp = 30 end

function imp.on_tick(me, state, input)
  local hero = qge.nearest("player", me)
  if not hero then return end
  local dx, dz = me:way_to(hero)
  me:move(dx * 0.05, dz * 0.05)
end

return imp
```

## 14. Requirements, added to section 6

- **R10 Exact floats.** `src/world` uses only `+ - * /`, `sqrtf` and the functions of `base.h`. Things are always visited by rising id. `./check full` compares the digest of a whole fight between four builds.
- **R11 The editor cannot hurt a game.** It never changes a file that the person did not change in it. Every save goes through a temporary file. A file that changed on disk is loaded again, or the person is asked when both sides changed.
- **R12 A game cannot hurt the editor.** Script errors, damaged scenes and missing assets show a message and leave the editor running.
- **R13 Nothing blocks.** Reading, writing, importing and exporting go through the file thread or another process. The only exception is opening or saving one small file because the person asked for it.
- **R14 The same game everywhere.** The Game screen, `qge run`, a replay and an export step the same `Session` with the same code.
- **R15 Text files stay as people wrote them.** A `.lua` file is saved byte for byte. A scene that is loaded and saved again does not change.

R3 and R6 hold while a game runs. The editor may load when a project or a scene is opened.

## 15. The editor window

```text
+-----------------------------------------------------------------------------+
| QGE  my-game      [Scene] [Document] [Code] [Game]      ▶ Play  ❚❚  ■  ⏭   |
+-----------+-----------------------------------------------------+-----------+
| Things    |                                                     | Inspector |
|  Zoe      |                                                     |  name     |
|  Imp      |               the chosen screen                     |  at       |
|  Lamp     |                                                     |  turn     |
+-----------+                                                     |  model    |
| Files     |                                                     |  ...      |
|  main.lua |                                                     |           |
|  scenes   +-----------------------------------------------------+           |
|  assets   | Messages    Problems    State                       |           |
+-----------+-----------------------------------------------------+-----------+
```

| Screen | What you do there |
|---|---|
| Scene | Fly around, pick, drag along an axis, turn, scale, snap, copy, delete. Drag a model from Files into the room |
| Document | Drag texts, fields and stamp regions on a sheet, with a preview through the lens |
| Code | Write Lua: colours, completion from `api/qge.lua`, find and replace, go to line, errors under the line |
| Game | Play, pause, one tick at a time, drag the timeline back, look into `state` |

Keys: Ctrl+S saves, Ctrl+Z and Ctrl+Y undo and redo, F5 plays, F6 pauses, F8 stops, F1 to F4 choose the screen, Ctrl+P opens any file, W E R move, turn and scale. A running game gets all other keys.

## 16. Modules of v0.2, in order

| Module | Depends on | What it is | Gate |
|---|---|---|---|
| M14 `ui` | base, draw2d, text | Buttons, fields, lists, trees, tabs, menus, splitters, scrolling, text fields, the code field | A robot clicks and types through every widget. 10,000 random edits with undo equal a simple reference |
| M15 `editor` | all | The window, projects, files, Code and Game screens, messages, timeline | A robot creates a project, breaks a script, repairs it, plays, goes back, and plays on. No byte of an untouched file changes |
| M16 `draw3d` | base, gpu | Meshes, skinning, sprites, sun and shadow, lamps, fog, sparks, bloom, tone curve, lines | Pictures on lavapipe against formulas worked out by hand. No validation message |
| M17 `world` | base, sim | Things, properties, scene files, movement, touches, rays, the way to a target, animation clocks, camera | The movement against a slow reference. Digest of a fight equal in four builds. 60 s of fuzzing for scene files |
| M18 `script` and `session`, extended | as before, world | Kinds, `me`, the new `qge` functions, input actions, gamepad | The hidden-state test on the sample game. Every new function in `api/qge.lua` is tested |
| M19 `import` | cook | `.glb` models with skeletons and animations, sheets of images, sounds, all from a project folder | Two cooks equal. Skinned corners equal the ones computed from the file |
| M20 Scene screen | editor, world, draw3d | Picking, handles, inspector, undo | A robot builds a room, undoes everything, and the file is byte for byte the first one |
| M21 Document screen | editor, desk | Papers laid out with the mouse | As M20, and the desk game plays with the result |
| M22 `ship` | all | One file, two sample games, templates, `qge export` | G8, G11, G14 and G16 |

| M23 `agent` | all | `qge new`, `check`, `play`, `shot`, `state`, `api`, `export`, and the guide in every project | G17 |
| M24 `art` | base | Pixel art drawn by Lua scripts or made of models, for `qge art` and `qge look` (decision 33) | The images of the pixel template come out the same to the last byte on Linux and Windows |

Each step ends with something a person can open and use. M12 `jobs` keeps its number and stays parked; M13 `cull` is built (decision 19).

## 17. Where a person must decide in v0.2

| Moment | What the person does |
|---|---|
| End of M15 | Writes one script in the Code screen and says what gets in the way |
| End of M20 | Builds one room and says what is slow |
| End of M22 | Plays the sample action game for ten minutes: does a hit feel good? |
| Any time | Chooses the art style. Until then everything is plain shapes |

## 18. Stop rule for v0.2

The rule of section 10 holds: two weeks without anything a person could see or play means stop. And one more: **if a tool in the editor is not used while making our own game, take it out.**
