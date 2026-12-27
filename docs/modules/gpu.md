# gpu: the thin render interface (M5)

`src/gpu/gpu.h` is the contract. `gpu.c` checks every argument and keeps the tables, `gpu_sdl.c` is the only file that talks to SDL. The null backend draws nothing and writes one line per call, so a test can read what a frame did.

## Rules

- A pipeline is a line in the table at the top of `gpu.c`: its shader, how many buffers and textures it binds, the format of its target, blending, depth, triangles or a strip, back faces. `gpu_draw` asserts that all of it fits the current pass.
- Pipelines, buffers and textures are made before `gpu_seal` (PRD R6). Pictures that a project loads later go into a `gpu_texture_pool`: the ids exist from the start, `gpu_resize` gives them a size, `gpu_shrink` makes the smaller levels.
- `gpu_resize_as` lets a texture of a pool hold BC7 instead: the cook tool packed it with all its levels, and `gpu_upload_packed` brings them. `gpu_resize_sheet` gives one several layers and no smaller levels.
- **`gpu_begin` says false for two reasons.** The window is small, or `gpu_lost`: the driver was restarted or the card is gone. Once is nothing; a finished game ends after a second of it (`ship_card`). `gpu_lose` plays it for tests, `gpu_missing` tells a computer without Vulkan from other mistakes.
- **`gpu_await` stands before `plat_poll` in every loop with a window.** It waits until the card has room for another frame. When only `gpu_begin` waited, the mouse and the keys were read first and then grew old during the wait, by up to a frame.
- `gpu_resize` returns false when there is no memory, and the old texture stays. `gpu_memory_limit` lets a test run into that.
- **What each pass costs.** SDL gives no clock of the graphics card. `gpu_measure(true)` ends the work after every pass and waits for it, so a frame gets slower, but the parts can be compared. `gpu_timings` adds up passes with one name.
- Uploads go before the first pass of a frame, or between frames. Between frames each one is submitted by itself, so that is for loading.
- "The window" (id 0) is a texture of our own that is copied to the screen.

## Traps

- SDL 3.4 makes smaller levels down to a side of zero texels when a texture is not square, and Vulkan forbids that. `level_count` stops when the shorter side has one texel.
- A shader for a pass with `depth_only` must return nothing, or Vulkan warns.
- NVIDIA's compiler crashes on a long fragment shader whose colour is not written at all (`BLEND_HIDDEN`). Give such a pipeline a short one, as `mesh_depth.hlsl`.
- SDL turns y over: counterclockwise is the front, y is up in clip space, depth goes from 0 to 1.
- Which GPU: `VK_LOADER_DRIVERS_SELECT='*amd*'` takes the built-in Radeon of our PC, `'*nv*'` the RTX 3060.
