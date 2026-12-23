# 002: The third dimension

**Owner:** graphics-programmer. **Module:** M16 `draw3d`, with additions to M5 `gpu`. **State:** building. **Needs:** nothing. The model format is `src/assets/model_blob.h`.

## Goal
A room that looks painted: models and standing sprites in warm light, a soft shadow from one sun, lamps, fog, sparks, and figures that stand out from the ground. Fast enough for a fight.

## In
- `gpu`: depth textures and tests, HDR targets, mip levels, repeating and nearest samplers, index buffers, a viewport smaller than the target, back faces, blending off, on and additive, depth-only passes. Keep it thin, keep the null backend's log, keep everything that exists working.
- `src/draw3d/draw3d.h`: a camera (perspective, and flat for 2D games), a list for one frame, and `add` functions: model with place, tint, flash colour, fade and pose; sprite from a sheet, standing and facing the camera, or lying on the ground; spark; mark on the ground (ring, disc, arc, line, for warnings and selection); line, in the world or on top of everything (for the editor's grid and handles). At most 1,024 models and sprites, 32 lamps, 4,096 sparks, 8,192 lines, 64 joints per figure.
- Built-in meshes without a file: box, sphere, cylinder, cone, capsule, plane, wedge. One metre in size, standing on the ground.
- Loading a model or an image from a checked blob into fixed pools, and replacing it while running. Refuse and count when full.
- Poses: sample a clip at a time, blend two poses, get the place of a joint (for a sword in a hand).
- Light: warped diffuse with a warm to cool shift, rim, sun shadow moved in whole texels with a soft filter, 32 lamps per picture with a smooth end, sky and ground light, fog by distance, glow, bloom in six steps, exposure, PBR Neutral, a slight vignette that can be switched off.
- Renders into a texture of any size at any scale, so that the editor and the game use the same function. Documents and interface are drawn on top at full size by others.
- What was hit: a ray against a model's triangles or a sprite's rectangle, on the CPU, for the editor.
- `build/room_shots <folder>`: a test room with every feature, from three cameras, day and night, at 1280x720 and 1920x1080.

## Out
Skeletal animation tools, particles as a system (only drawing what it is told), the world, the editor's Scene screen, global illumination, reflections.

## Gate
- `./check fast` on Windows, and the image tests under validation (`_images`), silent.
- Pictures against formulas on the CPU: a lit plane at known angles, a lamp at known distances, the tone curve, fog, a sprite's rectangle, depth order, a shadow's edge. Skinned corners against a CPU reference.
- 100 skinned models, 32 lamps, 4,096 sparks at 1920x1080 on this PC's RTX 3060 and its built-in Radeon: numbers for CPU and, measured by waiting for the GPU, the whole frame.
- You looked at every picture of `room_shots` and improved the look at least twice.

## Traps
- PRD R6: all pipelines are created while loading.
- SDL's sets for shader resources, and the lists of counts in `gpu.c`.
- SDL_GPU depth goes from 0 to 1, and y points down on the screen in Vulkan: SDL turns it already.
- Uploads go before the first pass of a frame.
- lavapipe has no GPU timing worth reading.
- The built-in Radeon has two gigabytes at best: fixed pools together under 400 MB, and say how much.

---

## Report

**2026-12-23, graphics-programmer. State: done on Windows, not yet run on Linux.**

What works: everything under "In". `src/draw3d/draw3d.h` explains itself with an example; `docs/modules/draw3d.md` has the formulas and decisions, `docs/modules/gpu.md` the additions to `gpu`.

### Gate

| Command | Exit | Last lines |
|---|---|---|
| `./check fast` | 0 | `build: 173 tests passed`, `check fast: PASS in 4.8 s` |
| `./check _images` | 0 | `image tests: 28 tests passed, validation silent, planted binding bug reported` |
| `./check bench` | 0 | `CPU: median 0.61 ms, p99 0.78 ms. Whole frame, waiting for the GPU: median 3.38 ms, p99 4.14 ms` |
| `./check _sanitizers` | 0 | `build/sanitize: 173 tests passed` |
| `build/room_shots <folder>`, under validation | 0 | 12 pictures, no message |

One of the 28 image tests skips itself on Windows as before: `gpu_window_shows_the_same_image` needs an extension that Windows drivers lack.

### Against the formulas (largest difference, of 255)

| | RTX 3060 | Radeon |
|---|---|---|
| Ground at 0 to 100 degrees to the sun | 0.74 | 0.78 |
| Two lamps, 1,280 points | 1.01 | 1.10 |
| Fog | 0.81 | 0.81 |
| Tone curve, 6 colours, exposure 0.05 to 40 | 0.63 | 0.61 |
| Shadow's edge | 0.96 | 0.74 |
| Normals of posed and stretched boxes | 1.07 | 1.12 |

Rays against pixels: 30,001 pixels that show a figure, a shape or a sprite, 1 differs at an edge, none elsewhere (before the test was made faster: all 479,137 pixels, 36 at edges).

15 faults planted: 14 caught by tests, one by the compiler. The model reader took 12.2 million damaged inputs under the sanitizers without a finding.

### Speed

100 figures (4,126 triangles, 15 joints, two clips blended), 32 lamps, 4,096 sparks, 1920x1080, `./check bench`. The other builders were working on the same PC.

| | CPU median / p99 | whole frame median / p99 |
|---|---|---|
| RTX 3060 Laptop | 0.57 / 0.81 ms | 3.29 / 4.64 ms |
| Radeon of the Ryzen 7 6800HS | 0.44 / 0.70 ms | 7.57 / 9.32 ms |

Memory with the default sizes: 302 MB on the GPU, 69 MB in the arena.

### The look, three rounds

1. Edges were stairs, daylight too bright and too colourful, figures floated at night. Now: smoothed edges, calmer light, `MARK_SPOT`.
2. Light on figures was flat, thin shadows vanished with a low camera, sprites were pulled out of shape by a steep one, the rim was thinner than a pixel. All four fixed.
3. Red hero and red warnings on a red rug: the rug is cool now.

### For the technical director

- **Contract of `gpu.h`:** one thing that existed is wider now. Uploads are allowed between frames after `gpu_seal`, as `gpu_resize` was already. Before, that asserted.
- The table of 32 textures and its test are untouched. Images have a table of their own (`gpu_texture_pool`, 192).
- `tools/lint_includes.py`: a small new table `FORMATS` lets `draw3d` include `assets/model_blob.h`. Merge with order 004.
- `model_blob.h` is unchanged and enough.
- Not in the order, but added: `MARK_SPOT` and the smoothing of edges (reasons in the module page).
- `room_shots` is not part of `./check slice`; two lines in `tools/check.py` would draw it on lavapipe in CI.

### Not tested

- Linux, gcc and lavapipe: they run in CI after the merge. `src/draw3d/model_fuzz.c` was run here with random input, not with libFuzzer.
- A model from Blender or `tools/cook`. All models were made in code, with 15 joints at most in the measurement; 64 joints are allowed but were not measured.
- A real window, a Steam Deck, two views at once under load.
- Replacing a model while a game runs was tested on the null backend only.
