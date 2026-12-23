# cook

Turns the files in `assets/` into blobs that the engine loads without parsing. Run `./check cook`; the output is `build/assets/`.

| Put here | Name in the game | Becomes |
|---|---|---|
| `assets/sounds/ring.wav` | `qge.play "ring"` | `sounds/ring.blob`: 48 kHz, one channel, 16 bits. Any rate and up to 8 channels go in |
| `assets/images/x.png` | `images/x` | `images/x.blob`: RGBA8, not premultiplied |
| `assets/fonts/x.ttf` | `fonts/x` | `fonts/x.blob`: see `font.cpp` |

The `*.lua` files of `game/` are copied to `game/` in the output, byte for byte. `qge` without arguments runs those; `qge run game` runs
the originals and follows every change.

A blob is the `BlobHeader` from `src/assets/assets.h`, the part the CPU reads, zeros up to a multiple of 16, and the part that goes to the
GPU or the speakers. Offsets inside it are relative to their own address, so it works wherever it is loaded.

A file is cooked again only when its content or the version of its cooker changes: raise the number in `KINDS` in `main.cpp` when you change
what a cooker writes. `cooked.txt` in the output remembers what was cooked. A blob whose source is gone is deleted.

`python tools/cook/make_sounds.py` writes the three placeholder sounds. Replace the `.wav` files with real ones at any time.
