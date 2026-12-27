# M19 import: from an artist's file to a blob

`qge cook <from> <to>` turns `<from>/images`, `models`, `sounds` and `fonts` into blobs in `<to>`. For a project that is
`qge cook my-game/assets my-game/.qge/cooked`; the editor starts it as its own process, so a damaged file can stop the cook, never the editor.
The code is in `tools/cook`, the only C++ we have. The build uses the same code as `build/cook`, so that a change of the engine cooks nothing again.

## What it prints

One line for each fact, and one summary at the end. Exit code 0 when everything could be used.

```
cooked models/hero, 6918736 bytes
WARNING models/hero.glb: has 76 animations, only the first 64 are used, not "Unarmed_Idle" and what follows
ERROR images/map@5x1.png: is 24 by 8 pixels, which cannot be cut into 5 by 1 pictures of the same size
cooked 1, reused 12, removed 0, FAILED 1
```

- A file that cannot be used gives one `ERROR` line, and the blob from before stays, so the game goes on with it.
- A warning says what was left out or done differently. It comes once, when the file is cooked, not every time.
- Licences and notes (`.txt`, `.md`) and files starting with a dot are passed over in silence. Everything else that does not belong gets a warning.
- Files in folders inside `images`, `models` and `sounds` are not used. Two files that would have the same name: the first by name is used, the other is an error.
  `Hero.png` and `hero.jpg` are the same name on every system, because Windows would write them into one file (Latin, Greek and Cyrillic letters).

- Two at once for the same `<to>`: the second waits, up to 30 seconds, for the lock `<to>.lock` beside it. The system takes it back from a cook that was stopped, so the file may lie there.

## What goes in

| File | Becomes | Good to know |
|---|---|---|
| `images/x.png`, `.jpg` | `images/x` | RGBA8, sRGB, not premultiplied, up to 16384 pixels. From 128 x 128 on it is also packed as BC7 for the 3D room, unless an eye would see the loss (`pack_picture.cpp`). Pictures of models are only packed. A photo that its camera only marked as turned gets a warning: the mark is not used |
| `images/x@8x4.png` | `images/x`, 8 columns and 4 rows | `ImageBlob.columns` and `.rows`. First frame at the top left. `x@2x.png` and `x@4X2.png` are no sheets, and a warning says how they are called then |
| `sounds/x.wav`, `.ogg` | `sounds/x` | 48 kHz, 16 bits, two channels if the file has two that differ, otherwise one. Longer than ten seconds: packed, see `sound.md`. WAV must be 16-bit PCM, OGG must be Vorbis. Ten minutes at most |
| `models/x.glb` | `models/x` | `src/assets/model_blob.h` |
| `fonts/x.ttf` | `fonts/x` | Only for QGE itself. The characters are listed in `font.cpp` |

## Models

Export from Blender with *File > Export > glTF 2.0*, format glTF Binary, compression off. Nothing else has to be set.

- Everything in the scene of the file is one model. A part is everything with the same material: base colour, one picture, glow, cutout, two sides, unlit.
- **Whatever moves is a joint.** The bones of all skeletons, and also a door or a wheel that was animated without one. What stands still above a joint
  (the Armature object, turned and scaled) is multiplied into it. A sword that hangs on a hand follows the hand.
- **A joint has the scale 1 at rest**, or 0 when it is hidden there. How large, stretched or mirrored its object is at rest is its shape: `object = joint * shape`. The shape
  never changes and lies in `inverse_bind`, so the same rule holds at rest and in clips, and what a game hangs on a hand keeps its own size, whatever the scale of the Armature.
  An animated scale counts from there: twice as large as at rest is 2.
- That is exact for every object at rest, and in motion also for mirrored, tiny and stretched ones. Two things cannot be held, and a warning names the clip, the bone and how far off
  it gets: something that turns below something stretched in one direction (*Object > Apply > Scale* helps), and an animation that itself stretches or mirrors.
- Names arrive as they stand in Blender, also `L\u00e4ufer`. 31 bytes are kept, never half a letter. When two clips, bones or materials have the same name after that, a warning says so.
- The same bone can stand in the list twice, with another `inverse_bind`: once for the body, once for what it carries. The first one with a name is the bone itself.
- Bones that move nothing stay, because games hang things on them (`handslot.r`). Only when there are more than 64 the idle ones go, with a warning.
- Animations are sampled 30 times a second, from their first key to their last. The number of frames is whole, so a clip is up to half a frame
  longer or shorter than in Blender, and in exchange the last frame is exactly the end and loops do not jump.
- Neighbouring frames have rotations on the same side, so whoever mixes them takes the short way.
- Not used, with a warning: shape keys, loose edges, half see-through materials (they become cutouts), pictures of what glows. Pictures larger than 2048 are halved until they fit. The cutoff of a cutout is always one half.

## Equal bytes everywhere

The output depends on the files alone. In models there are only `+ - * /` and square roots: `slerp` halves the way ten times instead of asking for a sine.
`stb_vorbis` gets our own sine, cosine, power and pi (Windows has no `M_PI`, and it would take a shorter one), `stb_image` runs without its SSE code. `-fwrapv` makes the overflows of damaged JPEG files defined.
Raise the number in `KINDS` in `cook.cpp` when the output of a cooker changes, and `BLOB_VERSION` when the layout of a blob does.

## Several files at once

`side_by_side` in `cook.cpp` starts as many threads as the computer has cores, eight at most. Each writes its own blob; what is printed comes in the order of the list, so the output is the same as with one.

## Damaged files

PNG and Ogg have checksums, but stb does not look at them; we do, first. `cgltf_validate` adds up sizes that can run over, and reads sparse accessors before it
has checked their place, so `check_ranges` in `model.cpp` goes first. What comes out is checked by `blob_valid`, the same code that the engine uses.

## How it is tested

- `tools/cook/cook_test.py`, run by `./check cook_twice`: small files against slow references, the reasons in the messages, 600 damaged files.
- `tools/cook/check/make_test_model.py` makes a model that is awkward on purpose. `model_reference.py` places every corner straight from any `.glb`
  and from its blob, without any code of the cook tool: `python model_reference.py x.glb x.blob`. The tests also run it on ten changed copies: mirrored, stretched, tiny, hidden.
- `tests/corpus/cook/blender.glb` came out of Blender 5.3 with nothing set, `blender.json` says where Blender itself shows its corners during a stroke. `tools/cook/check/make_blender_model.py` made both
  (`python -m pip install bpy`); no check needs Blender.
- `src/assets/model_test.c` breaks every number in a model once. `assets_model_fuzz` does the rest. Its seed is the payload of the cooked test model, see the README there.
