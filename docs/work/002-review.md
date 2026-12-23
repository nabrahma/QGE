# 002: what the check found

Reviewer, with planted faults and experiments on this PC's GPU. Fix 1 and 2 before merging, 3 to 5 in the same go.

**The cause of 1 and 3** (technical director): a number that is not one, or far too bright, can reach the HDR picture, and bloom carries it over the whole screen. So one guard, used by every shader that writes there: not a number becomes 0, everything else ends at a fixed brightness that RGBA16F holds with room to spare. And safe normals where they are made. Checks on the CPU stay the first line: `add3d_*` refuses and counts what is not a number.

1. `shaders/skin.hlsli:30`, `shaders/mesh.hlsli:57`, `models.c:67`: a zero normal turns the whole picture black. Seen with normals 0 0 0, with one joint at scale 0 (the usual way to hide a part), and with a sphere of size {1, 0, 1}.
2. `gpu.c` `gpu_resize` ignores a failed `sdl_texture`, and every image goes through it: crash (exit 139) when memory runs out. It must say so and leave something that can be used; `draw3d_model` and `draw3d_image` then refuse.
3. `models.c:46, 82`, `list.c:167, 181`: glow of 70,000 changes 62% of the picture, a spark of 1e6 45%, a lamp with light that is not a number all of it.
4. Tests that stay green without the feature: rim, material glow, shadows of standing sprites, light on sprites, cutout in the shadow map, smaller levels of images, the version check in `order` (`draw3d.c:248`) and in `model_hit` (`list.c:278`).
5. `draw3d.h:15` says 0 always means nothing special, but `exposure` 0 is a black picture and an all-zero `place` an invisible model that nobody counts. Make the sentence true, or name the exceptions.

Held: every offset, count and index of a model, gaps in the pools, limits, stale handles, replacing a model 40 times right after a frame, draw2d and the desk game.

Also approved: uploads between frames after `gpu_seal`, the `FORMATS` table of the linter, `MARK_SPOT`, smoothing of edges with `View3D.stairs`, and `room_shots` in `./check slice` as proposed (a small change of `tools/check.py`; order 004 changes that file too, keep it to a few lines).
