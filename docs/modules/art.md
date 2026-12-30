# M24 art: pictures that scripts draw

`src/art` draws small images by rules, for `qge art`. No window, no graphics card, no file: whoever calls it gives it the text of the scripts and takes the pixels. Contract: `src/art/art.h`, `qge help art`. Reasons and sources: [`../research/v0.8-art-tools.md`](../research/v0.8-art-tools.md), decision 33.

## The idea

- **A pixel is a number of the palette.** Colours are ramps, one for each material, from dark to bright. Light, `p:light` and `p:shade` move a pixel along its ramp. So nothing can make a colour that is not in the palette, or half of a pixel.
- **An image is a function of `t`.** `draw(p, t, frame)` is called for each frame on an empty canvas. In a loop `t` stops just before 1.
- **The same bytes everywhere.** Only `+ - * /` and square roots, sines from `base`, no `math.random`, `math.sin`, clock or files in the scripts. `./check agent` draws the images of the pixel template again and compares them with those in the repository, on Linux and Windows.
- **It says what looks wrong**: what is cut off at an edge, a loop that jumps, an animation in which nothing moves, an empty picture.

## Files

| | |
|---|---|
| `canvas.c` | palettes, shapes, light, outline, cleaning |
| `figure.c` | a model as pixels: 16 places in each pixel vote, bands of light that hold on, lines where one part lies before another. Also the smooth view of `qge look` |
| `script.c` | the Lua state, `p`, `art`, and what a picture's table may say |
| `kit/art.lua` | the part of `art` that is written in Lua: `wave`, `ease`, `keys`, `sparks` |
| `kit/blender/run.js`, `qge.js` | what `qge blender` gives to Baku, and `import { Figure } from 'qge'` |
| `kit/blender/run.py`, `qge.py` | the same for scripts in Python, which need Blender itself. Whoever changes `qge.js` changes `qge.py` |
| `src/agent/draw.c`, `view.c`, `style.c`, `blender.c` | the commands around it |

`kit/` is in the program and never in an exported game; neither are `art/` and `style.txt` of a project.

## Traps

- `.qge/art.txt` holds a hash of every image that `qge art` wrote, so that it never replaces one that somebody painted. It is no list of who made what. Without it (a fresh clone) an image that differs from what its script draws is left alone, too: `--again` draws it.
- `--again` takes away only the same image with another grid (`hero.png` or `hero@4x1.png` when it writes `hero@8x1.png`), never `hero.sketch.png`. What `qge art` did not make itself goes to the recycle bin.
- Models for `art/` are cooked `plain`: their images are not packed, for `figure.c` reads single texels.
- 2 billion steps of Lua are the end of one picture, 256 MB the end of one state.
- `qge blender` reads only lines that begin with `QGE `. Blender itself writes lines that begin with `ERROR` about things that nobody needs.
- A Blender that is found by its name is asked for its version first. `QGE_BLENDER` may name a program, or a `python` that has the package `bpy`.
- Baku gets `.js` scripts and `.blend` files, Blender gets `.py`, and a `.blend` where no Baku is. `./check baku` fetches the pinned one into `.deps/baku-<version>`, where `qge` looks first, and builds three models with it. A new version is a new number and two new sums in `tools/check.py`. A session of its own is started for each file and ended after it, so nothing stays running and nothing is left over from the last one. It answers in `.qge/blender/said.txt`, in the words of `run.py`.
