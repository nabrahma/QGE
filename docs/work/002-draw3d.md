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
