# 004: One file, and models from Blender

**Owner:** pipeline-programmer. **Modules:** M19 `import`, part of M22 `ship`. **State:** building. **Needs:** nothing. The model format is `src/assets/model_blob.h`.

## Goal
`qge.exe`, copied alone into an empty folder, still finds its fonts, shaders, sounds, templates and help, and can import a model. An artist drops a `.glb`, a picture or a sound into a project, and it is there.

## In
- **Import.** `cook` gets `models/*.glb` with cgltf (third_party/cgltf is there, tools only): meshes, materials with base colour, glow and one picture, cutout, two sides, one skeleton, all animations sampled at 30 Hz, node transforms, y up, metres. Pictures get `.jpg` too, and a sheet: `hero@8x4.png` is 8 by 4 frames. Sounds get `.ogg` through `stb_vorbis` from the pinned stb commit. `ImageBlob` may grow; raise the versions. One clear line for each file that cannot be used, with the reason.
- The folders of a project: `cook <project>/assets <project>/.qge/cooked` works as well as the engine's own.
- **Inside.** The cook tool becomes a library that `qge` links, reached by `qge cook <from> <to>`. The program `cook` may go. C++ stays in `tools/cook`.
- **One file.** A pack: names and bytes behind the program, found through a trailer at its end. `platform` reads `pack:/name` everywhere a path is read (read, size, list, list files) without changing its callers; a file next to the program wins over the pack. The build packs shaders, cooked fonts and sounds, `templates/` with `game/` as `desk`, and `api/qge.lua`. Compress it with a small codec of our own, tested and fuzzed, if that pays; say what it gives.
- The C and C++ runtimes are linked in: static CRT on Windows for normal builds (sanitizer builds need the DLL), `-static-libgcc -static-libstdc++` on Linux. SDL has to be built the same way, so its folder in `.deps` gets another name.
- `./check portable`: copies the program alone into an empty folder, lists what it links to (only system libraries), runs `qge cook` on a sample project there, and `qge run` with the null or offscreen backend for a few ticks (add a hidden `--ticks N` if needed).
- `tools/cook/check/make_test_model.py`: makes a small `.glb` with a skeleton and two animations, standard library only, for the tests.
- CI runs all of it on both systems.

## Out
Export of games (order 012), the editor's use of it, drawing models.

## Gate
- `./check fast`, `cook_twice`, `portable`, `selftest` on Windows. What needs Linux runs in CI: push a branch `004-one-file` and watch it.
- Skinned corners at five times, computed from the blob, equal the ones computed straight from the `.glb` within 1 mm.
- Damaged `.glb`, `.png`, `.ogg` and packs: refused, never a crash. Fuzz targets for the pack and the model blob.
- Size of the program, and time of a build after one changed `.c` file: before and after. The second may not become noticeably slower.

## Traps
- The program is running while the build wants to replace it, and a pack behind it must not be read half written.
- `gpu_sdl.c` reads shaders with SDL itself; it may use `platform.h` instead.
- The watcher for live reload must keep working for files next to the program, and ignore the pack.
- Two programs with the same content must be equal byte for byte.
- Signing tools and virus scanners dislike data behind a program less when a proper resource holds it; the trailer is what Godot does, keep to it.

---

## Report
