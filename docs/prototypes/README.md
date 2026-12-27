# Engine reference kit

Working prototypes for QGE. `docs/blueprint.md` explains the reasoning. Use them as oracles and starting points, not as finished engine code. All timings in the stored outputs come from a 2-core cloud VM with no GPU. The graphics test uses a software driver.

Run `./verify.sh` (Linux x86-64, gcc). Set `RELACY=<clone of github.com/dvyukov/relacy>` to add the model check, `GPU=1` to add the graphics test, and `SCRIPT=1` to add the Lua test.

| Folder | What it proves | Needs |
|---|---|---|
| `jobs/` | Fork-join job system with arenas; same state hash on 1 to 4 workers | gcc; Relacy for the model check |
| `lighting/rc_ref.c` | 2D Radiance Cascades against brute force, with an analytic check | gcc |
| `lighting/rc_layout_check.c` | The shader's texture layout gives the same result as `rc_ref.c` | gcc |
| `lighting/haar_ref.c` | Sparse Haar against a BC4-style coder | gcc |
| `text/coverage_test.cpp` | SDF, MSDF and outline coverage error by size | clones of msdfgen and stb: `text/build_and_run.sh <msdfgen> <stb>` |
| `text/batch_bench.c` | Cost of building the UI instance buffer | gcc |
| `text/rbox_sdf_test.py` | Rounded-box and hairline coverage | Python, numpy |
| `script/` | Lua 5.5 host: exact replay, saves at any tick, live reload, undo of failed ticks, damaged saves | `script/run.sh`: gcc, git; clang is optional |
| `hot_reload/` | Library reload with a layout hash; five failure cases | gcc; tcc and clang for the comparison rows |
| `gpu_smoke/` | SDL3 GPU renders headlessly; one draw blends in instance order; validation catches a planted bug | `gpu_smoke/run.sh`: cmake, ninja, git, glslc, lavapipe, Vulkan validation layers |
| `textures/` | BC7 against lossless storage | `bcdec.h`, a built `bc7enc`, zstd, Pillow, any photo of 512x512 or more |
| `shaders/` | Slang against glslang compile time | Slang, shaderc, glslang |

Order for `textures/`: `python3 gen.py photo.png`, `gcc -O2 dec.c -o dec`, `python3 m.py <path to bc7enc>`. Your photo changes the painted-sprite numbers. Ignore the BC1 row for pixel art.

Notes:
- `hot_reload/run.sh` skips optimised builds of the large module unless `FULL=1` is set.
- `shaders/sprite.hlsl` indexes an array of textures, unlike the blueprint, which uses one texture array per bucket. It only measures compile time. Do not copy its bindings.
- The job system, arenas and reload code use POSIX calls. Windows needs a port.
- `coverage_test.cpp` contains a CPU port of maths from the MIT-licensed Slug reference shaders by Eric Lengyel. Keep that credit.
