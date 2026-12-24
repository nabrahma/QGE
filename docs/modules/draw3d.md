# draw3d: models, sprites and light (M16)

`src/draw3d/draw3d.h` is the contract, with an example at the top. `tests/room_shots.c` uses every part of it.

## The idea

Fill a `List3D`, hand it over with `draw3d_upload` before the first pass, and `draw3d_draw` makes the picture:

1. **Shadow map**, 2048 x 2048, one sun. It covers the ground that the camera sees, and moves in whole texels.
2. **Scene** into a texture of light: solid models by kind (all copies of a model are one draw per part), sprites on the ground, marks, then everything one can see through from far to near, sparks too.
3. **Glow**: six steps down and up.
4. **Finish** into the target at full size: glow, exposure, vignette, PBR Neutral, smoothed edges, sRGB. Then the lines, which hide behind things by reading the scene's depth.

Several views share the textures; a small picture uses their upper left corner. `draw3d_resize` sets the largest size.

| File | What |
|---|---|
| `models.c`, `shapes.c` | Checking a model, the pools, the built-in shapes |
| `pose.c` | Clips, blending, the place of a joint |
| `list.c` | Places, the camera, `add3d_`, what a ray hits |
| `draw3d.c` | The numbers of a view, the order, the passes |
| `shaders/world.hlsli` | Light, shadow, fog. `skin.hlsli`: a corner's way into the world |

## Light

All in linear light. `n` is the normal, `v` points to the eye, `smooth(a, b, x)` is the usual smoothstep. `draw3d_test.c` has the same formulas in C: change both.

- `width = 1 - 0.85 edge`
- `warm(t) = t + t (1 - t) (0.45, 0.05, -0.25)` for red, green, blue: the end of light is warm, and shade has the colour of the sky.
- Sun: `sun * warm(smooth(0, width, n.sun) * shadow)`. Shadow is a 5x5 tent, weights 1 2 3 2 1.
- Sky and ground: `lerp(ground, sky, 0.5 + 0.5 n.y)`
- Lamp at distance `d`: `light * warm(smooth(-0.3, width, n.l)) * (1 - (d / reach)^4)^2 / (1 + d^2)`. No shadow.
- Rim, figures only: `rim * smooth(0.35, 1, 1 - n.v) * (0.3 + 0.7 n.y) * (sky + sun * 0.5 * shadow)`, added and not multiplied with the colour.
- Order: colour x light, rim, glow of the material, flash, fog.
- Fog at distance `d`: `lerp(colour, fog, smooth(fog_from, fog_to, d) * (1 - fog_thin))`. Where nothing is: `lerp(fog, behind, fog_thin)`.
- A square texel: `uv' = (seam + clamp((t - seam) / fwidth(t), -0.5, 0.5)) / size`, with `t = uv * size` and the nearest `seam` between two texels, read smoothly and with the gradients of `uv`.
- `glow` of a model or sprite is light of its own: `colour * (light + glow)`, whatever the lamps do. 0 draws the same bytes as before it existed. Above 1 it blooms; 1 to 4 is for eyes, blades and shots, and the more, the whiter.

Sources: the warped light is after Team Fortress 2, the glow after Jimenez, the tone curve is Khronos PBR Neutral, the smoothing after the idea of FXAA; see `docs/research/v0.2.md`. All written anew from the descriptions.

## Decisions

- **A standing sprite is drawn parallel to the screen but has the depth of something upright.** So it looks as painted from every camera, sorts with models, and does not sink into a wall. The plane that gives its depth leans back a little and more with a steeper camera. An earlier rule that switched per corner broke with steep cameras. For its shadow it is turned to the sun.
- **A faded model** is drawn twice, first only its depth. So one sees what is behind it and not its own inside. Below half it throws no shadow.
- **Every pixel looks at every lamp.** With 32 lamps that is fast enough on the built-in Radeon. If a number ever asks for more: one mask of lamps per tile of the screen.
- **Nothing is left out for being off screen.** Same reason.
- **Pixel art is not read with a sampler for whole texels.** At 3.4 pixels per texel some would be 3 wide and some 4, and they would crawl under a moving camera; from afar they would flicker. The shader mixes only the last pixel between two texels and takes the smaller levels as always. Shadows of sprites do take whole texels.
- `MARK_SPOT` and the smoothing of edges were not in the order. They came from looking at the pictures: figures floated at night, and edges were stairs. `View3D.stairs` switches the smoothing off for pixel art.

- **Light ends at 64 times white** (`shaders/held.hlsli`). Glow carries whatever is in the picture of light over the whole screen, so every shader that writes there or into the glow ends with `held`: what is no number becomes 0, the rest ends at 64. Guarding every read instead cost half a millisecond on the Radeon. Before that, `add3d_` refuses and counts such numbers, and a wrong number in `Look3D` takes its usual value.
- **Replacing keeps the old until the new one is complete**, images too. So for a moment both are in memory.

## Memory

With `sizes3d_default()`: 302 MB on the GPU (201 of them for images, 50 for models, 47 for the textures drawn into) and 69 MB in the arena. A list takes 1.5 MB. All pools refuse and count when full; `draw3d_use` says how full they are.

## Traps

- Load and replace models and images while loading or between frames, never inside one. Fill lists after that: a model replaced in between is left out of the picture.
- A `Model3D` without a `place` is refused. 0 in `Look3D` really is 0: begin with `look3d_default()`.
- A size of `place3d` must be positive. A mirrored model would show its inside.
- Model images: alpha counts only in parts with `MODEL_CUTOUT`.
- The depth of a mark or a lying sprite is moved 1 to 2 cm towards the eye, so it wins against the ground it lies on.
- The shadow map ends about `2 x distance + 8` metres from what the camera looks at. Farther away everything is in the sun; the change is gradual.
- `mesh.hlsl` and `mesh_depth.hlsl` must keep the same vertex stage (both are `mesh.hlsli`), or faded models flicker.

## Tests

`draw3d_gpu_shows_what_rays_hit` is the one to look at first: the picture against rays on the CPU. `./check bench` measures 100 figures. `build/room_shots <folder>` draws 12 pictures for people.
