# cook

Turns the files of an artist into blobs that the engine loads without parsing. It is part of the program: `qge cook <from> <to>`.
[docs/modules/import.md](../../docs/modules/import.md) says what goes in and what comes out, [docs/modules/ship.md](../../docs/modules/ship.md) how the program gets
its files.

| File | Job |
|---|---|
| `cook.cpp` | Walks the folders, adds the `BlobHeader`, remembers in `cooked.txt` what is done |
| `font.cpp` | `.ttf` to `src/text/font_blob.h` |
| `image.cpp` | `.png` and `.jpg` |
| `sound.cpp` | `.wav` and `.ogg` |
| `model.cpp` | `.glb` to `src/assets/model_blob.h` |
| `pack.cpp` | Puts the program and its files into one file, for the build |
| `tool.cpp` | The same as a program of its own, `build/cook`, for the build |
| `cook_test.py`, `check/` | The tests, with slow references in Python |

A blob is the `BlobHeader` from `src/assets/assets.h`, the part the CPU reads, zeros up to a multiple of 16, and the part that goes to the
GPU or the speakers. Offsets inside it are relative, so it works wherever it is loaded.

A file is cooked again only when its content, its grid (`@8x4`) or the version of its cooker changes. A blob whose source is gone is deleted.

`python tools/cook/make_sounds.py` writes the three placeholder sounds. Replace the `.wav` files with real ones at any time.
