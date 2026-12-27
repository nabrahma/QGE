# draw3d: models, sprites and light (M16)

`src/draw3d/draw3d.h` is the contract, with an example at the top. `tests/shots/room_shots.c` uses every part of it.

## The idea

Fill a `List3D`, hand it over with `draw3d_upload` before the first pass, and `draw3d_draw` makes the picture:

1. **Shadow map**, 2048 x 2048, one sun. It covers the ground that the camera sees, and moves in whole texels.
   **Lamp shadows**, 8 x 6 squares of 512: one for a spotlight, six for a lamp that shines all around. Only squares with something new in them are drawn.
2. **Scene** into a texture of light: solid models by kind (all copies of a model are one draw per part), sprites on the ground, marks. Then, when `Look3D` asks for `contact`, `ink` or `ink_room`, the solid scene is looked at once more, see below. Then everything one can see through from far to near, sparks too.
3. **Glow**: six steps down and up.
4. **Finish** into the target at full size: glow, exposure, vignette, PBR Neutral, smoothed edges, sRGB. Then the lines, which hide behind things by reading the scene's depth.

Several views share the textures; a small picture uses their upper left corner. `draw3d_resize` sets the largest size.

| File | What |
|---|---|
| `models.c`, `shapes.c` | Checking a model, the pools, the built-in shapes |
| `pose.c` | Clips, blending, parts of the body, adding, aiming, the place of a joint. `pose3d_over` fixes the side that a joint turns to by its rest pose, `pose3d_blend` takes the shorter way |
| `list.c` | Places, the camera, `add3d_`, what a ray hits |
| `lamps.c` | Shadows and pictures of lamps: which squares are needed, and which are as they were |
| `seen.c` | What is left out, and which lamps reach which part of the picture |
| `draw3d.c` | The numbers of a view, the order, the passes |
| `shaders/world.hlsli` | Light, shadow, fog. `skin.hlsli`: a corner's way into the world |

## Light

All in linear light. `n` is the normal, `v` points to the eye, `smooth(a, b, x)` is the usual smoothstep. `draw3d_test.c` has the same formulas in C: change both.

- `width = 1 - 0.85 edge`
- `warm(t) = t + t (1 - t) (0.45, 0.05, -0.25)` for red, green, blue: the end of light is warm, and shade has the colour of the sky.
- Sun: `sun * warm(smooth(0, width, n.sun) * shadow)`. Shadow is a 5x5 tent, weights 1 2 3 2 1.
- Sky and ground: `lerp(ground, sky, 0.5 + 0.5 n.y)`
- Lamp at distance `d`: `light * warm(smooth(-0.3 (1 - shadow), width, n.l)) * (1 - (d / reach)^4)^2 / (1 + d^2)`, times what gets past, `lerp(1, tent, shadow)`.
- Spotlight: times `smooth(0, 1, (cos - cos(angle / 2)) / (cos(angle / 2 (1 - soft)) - cos(angle / 2)))`, or times the picture that it throws.
- Baked light: `colour * (lamps + min(baked, max(baked - less, shade)))`. `less` is what the sun, and lamps with `in_baked`, would give here without whoever stands in the way; `shade` is sky and ground.
- Rim, figures only: `rim * smooth(0.35, 1, 1 - n.v) * (0.3 + 0.7 n.y) * (sky + sun * 0.5 * shadow)`, added and not multiplied with the colour.
- Order: colour x light, rim, glow of the material, flash, fog.
- Fog at distance `d`: `lerp(colour, fog, smooth(fog_from, fog_to, d) * (1 - fog_thin))`. Where nothing is: `lerp(fog, behind, fog_thin)`.
- A square texel: `uv' = (seam + clamp((t - seam) / fwidth(t), -0.5, 0.5)) / size`, with `t = uv * size` and the nearest `seam` between two texels, read smoothly and with the gradients of `uv`.
- `glow` of a model or sprite is light of its own: `colour * (light + glow)`, whatever the lamps do. 0 draws the same bytes as before it existed. Above 1 it blooms; 1 to 4 is for eyes, blades and shots, and the more, the whiter.

## Dark corners and pen lines

Both come from one look at what is solid. `mesh_told.hlsl` writes a second picture beside the light: the normal, whether it is a figure, and how much of its light comes from outside. With all three numbers at 0 nothing of this runs, and the picture is the same bytes as before it existed.

- `contact.hlsl`, at half the size: for two planes through the eye, four steps to both sides within 1.2 metres; what each step meets covers bits of a half circle of 32 bits, as if it were 80 cm thick. Directions and steps change inside every 4 x 4 pixels, and `contact_soft.hlsl` takes the mean of such a square, on one surface only. So there is no noise to see and nothing depends on the frame before.
- `ink.hlsl`, at full size, multiplies the light: contact with the bounce of a surface that gives back a quarter, and the lines. A pixel is dark when, nearly three pixels of 1080 away, something stands in front that is no part of its own surface (5 cm and more). So a line lies outside of what it surrounds. Fog takes both away.
- What shines by itself (`UNLIT_3D`, `glow`) is not darkened. Standing sprites and what is half see-through get no lines: a painted figure brings its own.
- `contact` darkens all light and not only that of the sky, for the light is already added up when it is known. It is chosen by eye anyway.

`SHINE_3D` sprites and sparks with an `image` are for painted effects: fire, smoke, the swing of a blade. A shining sprite only adds light, so black in it is nothing.

**Bands** (`add3d_band`) are what a blade or a shot leaves in the air: a row of points, or two rows for a blade, drawn as at most 2,048 pieces in one draw, sorted in with the sparks. A piece shares its edges with its neighbours, so nothing overlaps on the way. Without a second row the band faces the camera and gets narrow. A way that hardly moves is looked at over half a width, or the end of a swing would tremble.

Sources: contact is after Jimenez and others 2016 and the visibility bitmask of Therrien and others 2023, see `docs/research/v0.3-second-look.md`; the warped light is after Team Fortress 2, the glow after Jimenez, the tone curve is Khronos PBR Neutral, the smoothing after the idea of FXAA; see `docs/research/v0.2.md`. All written anew from the descriptions.

## Lamps with shadows

- **A lamp that shines all around has six squares, one along each axis.** The shader takes the longest part of the way from the lamp, then the two axes after it as right and up, so no table is needed. Each square sees three texels more than its quarter turn, so the soft edge never looks beside it.
- **The comparison follows the surface.** Depth in a square is a straight line along anything flat, also in perspective, so `past` in `world.hlsli` knows the depth that a surface has at every tap. A bare floor shows no rings from any height, and there is no bias to tune.
- **A square is found by what it shows**: a hash of the light, of everything in front of it, and of `content3d()`, which counts whatever is loaded. A figure is never still, so squares with one are drawn in every picture.
- **Which lamps have shadows does not depend on the camera.** They are counted by what they may need, in the order of the list: 48 squares. `src/session/room.c` puts the nearest first and lets the last ones fade.
- `own` is the lantern itself: it never stands in its own light. `gap` is for whatever else is close, like the bowl around a flame.
- A square lies elsewhere after it was drawn anew, and the last bit of a coordinate is rounded another way: some hundred bytes of a picture may differ. That is why the test of kept squares allows it, and why `whole` and usual are only the same bytes when the squares are.

## Light from Blender

An `emissiveTexture` with a UV map of its own is baked light (`tools/cook/check/make_baked_model.py` does by script what an artist does by hand). `ModelPart.light` is its picture and `glow` its strength. It replaces sun, sky and ground on that part; lamps shine on top.

## Decisions

- **A standing sprite is drawn parallel to the screen but has the depth of something upright.** So it looks as painted from every camera, sorts with models, and does not sink into a wall. The plane that gives its depth leans back a little and more with a steeper camera. An earlier rule that switched per corner broke with steep cameras. For its shadow it is turned to the sun.
- **Room for a whole game**: 512 models, 1,024 images, 768 MB of them on the graphics card. Large pictures come packed in a quarter of the memory (decision 15). Models whose pictures are the same share one, so a kit of a hundred walls may have one sheet.
- **A faded model** is drawn twice, first only its depth. So one sees what is behind it and not its own inside. Below half it throws no shadow.
- **A pixel looks only at the lamps that reach its tile.** `lamp_tiles` in `seen.c` gives each of 32 x 18 tiles one bit for each lamp, too many rather than too few. `lamps_at` in `world.hlsli` walks along the bits.
- **What nobody sees is left out**, `seen.c`: a box around each thing against the camera, and against the light for the shadow map, because something beside the picture may throw a shadow into it. `View3D.whole` is the slow version that draws all of it; both must make the same bytes. The boxes of figures come from all clips of the model, so a new way to move a joint has to go into `draw3d_model_reach`.
- **Feet.** `pose3d_feet` finds legs by the names of their joints (foot, paw or hoof, and the shin above), `pose3d_step` bends a leg so that its foot stands where it should. A figure without such names glides over stairs.
- **The mood is the last thing** in `finish.hlsl`, after the tone curve and on what the eye sees. At its defaults nothing of it runs.
- **Pixel art is not read with a sampler for whole texels.** At 3.4 pixels per texel some would be 3 wide and some 4, and they would crawl under a moving camera; from afar they would flicker. The shader mixes only the last pixel between two texels and takes the smaller levels as always. Shadows of sprites do take whole texels.
- `MARK_SPOT` and the smoothing of edges were not in the order. They came from looking at the pictures: figures floated at night, and edges were stairs. `View3D.stairs` switches the smoothing off for pixel art.

- **Light ends at 64 times white** (`shaders/held.hlsli`). Glow carries whatever is in the picture of light over the whole screen, so every shader that writes there or into the glow ends with `held`: what is no number becomes 0, the rest ends at 64. Guarding every read instead cost half a millisecond on the Radeon. Before that, `add3d_` refuses and counts such numbers, and a wrong number in `Look3D` takes its usual value.
- **Replacing keeps the old until the new one is complete**, images too. So for a moment both are in memory.

## The land of a side room

`land.c` turns the cells into a picture of distances, 16 texels a metre or fewer, at most 2^20 texels: how far to the border, positive inside, exact near it. `land.hlsl` draws one large rectangle and asks it once for the shape and four times for the direction of the border, which says whether this is a floor, a wall or a ceiling, and so which row of `land_edge` runs there. `land_round` is taken off and put on again, which rounds corners; `land_rough` moves the border by a noise that belongs to the place. `land3d_field` is the slow version on the processor that the tests compare with. The field is made again when a cell changed, not in every frame. Land, sprites and faded models are sorted together, from far to near.

In pixel art (`images = square`) the place that a pixel asks about is moved to the middle of its square before anything else is worked out, `squared` in `world.hlsli`. So slopes, corners and the edge image are made of the same squares as `land_image`, and only the last pixel between two squares is mixed. How large they are follows from the size of that image and `land_fill_size`.

## Memory

With `sizes3d_default()`: 380 MB on the GPU (201 of them for images, 58 for models, 60 for the textures drawn into, 56 for lamp shadows and their pictures) and 69 MB in the arena. A list takes 1.5 MB. All pools refuse and count when full; `draw3d_use` says how full they are.

## Traps

- Load and replace models and images while loading or between frames, never inside one. Fill lists after that: a model replaced in between is left out of the picture.
- A `Model3D` without a `place` is refused. 0 in `Look3D` really is 0: begin with `look3d_default()`.
- A size of `place3d` must be positive. A mirrored model would show its inside.
- Model images: alpha counts only in parts with `MODEL_CUTOUT`.
- The depth of a mark or a lying sprite is moved 1 to 2 cm towards the eye, so it wins against the ground it lies on.
- The shadow map ends about `2 x distance + 8` metres from what the camera looks at. Farther away everything is in the sun; the change is gradual.
- A `flat` or lying sprite throws no shadow in a lamp's light, only standing ones and models do.
- `mesh.hlsl` and `mesh_depth.hlsl` must keep the same vertex stage (both are `mesh.hlsli`), or faded models flicker.
- A pipeline that writes no `SV_Target1` must not run in a pass with an `extra` target: what it leaves there is anything. That is why carpets and marks have a pass of their own.

## Tests

`draw3d_gpu_shows_what_rays_hit` is the one to look at first: the picture against rays on the CPU. `./check bench` measures 100 figures. `build/room_shots <folder>` draws 12 pictures for people.
