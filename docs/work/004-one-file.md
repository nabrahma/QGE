# 004: One file, and models from Blender

**Owner:** pipeline-programmer. **Modules:** M19 `import`, part of M22 `ship`. **State:** in review. **Needs:** nothing. The model format is `src/assets/model_blob.h`.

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

Built on `0340d96`, branch `004-one-file`. The pages [import](../modules/import.md) and [ship](../modules/ship.md) explain how it works.

**What there is now**
- `qge.exe` alone in an empty folder finds everything it needs, imports a project with `qge cook <from> <to>`, and plays.
- Import of `.glb`, `.png`, `.jpg`, sheets (`hero@8x4.png`), `.wav` and `.ogg`, one line for every fact, `ERROR` or `WARNING` with the reason.
- `platform` reads the pack behind the program everywhere it reads. No caller changed. `./check portable` proves it, in `full` and in CI on Windows.

**Decisions worth keeping**
- `build/cook` stays as a small program for the build. If the build used `qge cook`, every changed `.c` file would cook and pack again.
- Everything that moves is a joint, also without a skeleton. Clips have whole frames, so they are up to half a frame longer or shorter, and loops do not jump.
- `cook` prints `ERROR file: reason` as PRD 12 asks for commands. It was `FAILED` before.
- `./check` puts its temporary folders into `build/tmp`. Before, `selftest` and others wrote to drive C.
- The program has a manifest, so arguments and file names are UTF-8 on Windows too.

**Changes to what was there**
- `ImageBlob` has `columns` and `rows`, `BlobType` has `BLOB_MODEL`, `BLOB_VERSION` is 2. `model_blob.h` is as ordered, plus `model_valid`.
- The third argument of `cook`, which copied the scripts of the game, is gone with its test: the game is packed as `templates/desk`, and `qge` without arguments plays that.
- Linux did not build before this order, on main neither: `readlink` in `desktop.c` was not declared. That is repaired here. gcc also refuses `src/editor/ed_files.c`
  (`format-truncation`) and `src/text/text.c` (`maybe-uninitialized`). Neither module is mine, so `CMakeLists.txt` lets these two warnings pass for these two files.
  Whoever owns them should repair them and take the lines out.
- `src/desk/app.c` was not named in the order: `--ticks <n>`, the usage text and the start without arguments.

**Numbers** (Windows, 2026-12-23)

| | Before | After |
|---|---|---|
| Program | 4.8 MB, and 29.8 MB of files next to it | 12.7 MB, all inside: 7.0 program, 5.7 files |
| Build after a change of `view.c` | 0.80 s | 1.07 s |
| Build after a change of `base.c` | 1.21 s | 1.38 s |

Medians of 6, both states measured in turns. The quarter second is the static runtime (every link reads more) and 60 ms for putting the file together.
All packed files are read in 66 ms.

**Gate**

| | Result |
|---|---|
| `.\check.cmd fast` | exit 0, `155 tests passed`, `check fast: PASS in 14.9 s` |
| `.\check.cmd cook_twice` | exit 0, `600 damaged files: 444 refused by name, 156 still usable`, `check cook_twice: PASS in 36.3 s` |
| `.\check.cmd portable` | exit 0, `made again it is the same, byte for byte`, `check portable: PASS in 23.3 s` |
| `.\check.cmd selftest` | exit 0, `check selftest: PASS in 190.5 s` |
| Linux and Windows in CI | `check full: PASS in 480.8 s` (24 digests equal in four builds, sanitizers, 60 s of fuzzing per parser, pictures under validation, `portable` with lavapipe), `check selftest: PASS`, `check rules: PASS`; Windows: `fast`, `cook_twice`, `portable`, `selftest` pass |
| Skinned corners at 5 times | 0.27 mm apart at most, in 2 clips and at rest. A knight exported from Blender (KayKit, CC0, 41 bones, not in the repository): 0.6 mm |
| Damaged files | 600 in `cook_test.py`. Once by hand in WSL, gcc with address and undefined sanitizer: 3.0 million damaged `.glb`, `.png`, `.jpg`, `.ogg`, `.wav`, no crash |
| The same bytes everywhere | 89 files, among them 6 models by others and our own, a font and damaged ones: every blob equal between clang on Windows and gcc `-O3 -mavx2 -mfma` on Linux, compared once by hand |
| Fuzz targets | `pack_fuzz`, `model_fuzz`, 60 s each in `./check full` |

Faults that were caught on the way: a negative error code that turned into 4 billion next to an unsigned number (a test), three copies of `selftest` that built the
second SDL at once in one folder (CI), and `stb_vorbis` taking a shorter pi on Windows, so that a sound differed from Linux (the comparison above; nothing in CI
would see that again, because the two systems do not compare their results).

**Not tested**
- The models have not been drawn by `draw3d` yet, only by a throwaway rasteriser in Python. So `I01` stays open in `features.json`, like `I02` (the editor has to start it) and
  `X01` (the editor and the export). This order alone proves none of them completely.
- A real window started from the packed program: `portable` draws offscreen. No PC without developer tools, no signed program, no virus scanner but Defender.
- A Linux program needs the C library of the system it was built on, or a newer one.

**What the director or the next orders should know**
- The knight has 76 animations and `MODEL_MAX_CLIPS` is 64. It is in the contract, so I left it.
- The editor branch copies `api` and `templates` next to the program (`editor_files` in `CMakeLists.txt`). With the pack that is not needed any more.
- WAV files with 24 bits or floats are common, and are refused with a clear line. Ten lines in `sound.cpp` would take them.
- The program now contains everything in `THIRD_PARTY.md`, and the licences want their notices to come along. Order 012 could pack them.
