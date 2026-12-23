# Research behind v0.2

What we read before planning the editor and the 3D world, what it says, and what QGE does with it. The blueprint holds the research for v0.1.
"Read" means the page itself was read. "Search" means only a search summary was seen, so check the source before relying on a detail.

## The editor

| Source | What it says | What QGE does |
|---|---|---|
| [Godot, first look at the editor](https://github.com/godotengine/godot-docs/blob/master/getting_started/introduction/first_look_at_the_editor.rst) (read) | A project manager first. Then one window: main screens at the top, the scene tree and files on one side, the inspector on the other, a folding panel below, play buttons at the top right | The same places, because people know them. Four screens instead of five: Scene, Document, Code, Game |
| [Godot, script editor](https://github.com/godotengine/godot-docs/blob/master/tutorials/editor/script_editor.rst) (read) | Highlighting, checking while typing, automatic indentation, completion, help inside the editor, a status bar that jumps to errors | All of these. No folding, no several carets |
| [Godot, key concepts](https://github.com/godotengine/godot-docs/blob/master/getting_started/introduction/key_concepts_overview.rst) (read) and its `editor/` folder | Scenes are trees of nodes, with a class for every kind of node, and each class needs its own editor parts | No node classes. One struct, `Thing`, and one table that describes its properties. The table makes the file format, the inspector, the Lua fields and the help |
| [Gap buffers against ropes](https://coredumped.dev/2023/08/09/text-showdown-gap-buffers-vs-ropes/) (search) | A gap buffer is as fast as anything else in nearly every test. Undo is what it does not give for free | A script is at most 64 KiB, and moving that much memory takes a few microseconds. So the text is one plain array, with a journal of edits for undo |
| [SpaceTime Programming](https://arxiv.org/abs/2603.18735) and [Glitch](https://microsoft.com/en-us/research/wp-content/uploads/2016/02/onward14-1.pdf) (search) | Going back in time in a running program helps, and it only works when the program can be repeated exactly | QGE repeats every tick exactly since v0.1. So the Game screen gets a timeline: drag it back, change the code, and go on from there |

## One file

| Source | What it says | What QGE does |
|---|---|---|
| Godot, as the owner described it | One program with everything inside: no installer, no registry, settings in the user's folder, and the editor is made with the engine itself | The same. See "One file" in PRD section 12 |

## The picture

| Source | What it says | What QGE does |
|---|---|---|
| Blueprint section 2, [DigiPen on Hades II](https://www.digipen.edu/showcase/news/hades-2-graphic-programmer) | The first Hades shows 3D characters as rendered 2D images. The second draws them in real time: twice as many on screen, and a build over 1 GB smaller | Both ways: sprites that stand on the ground, and skinned models. Same camera, same light |
| [Illustrative Rendering in Team Fortress 2](https://www.cs.princeton.edu/courses/archive/fall07/cos597B/papers/mitchell-team-fortress.pdf), Mitchell, Francke, Eng, 2007 (search) | Diffuse light goes through a warped curve with a warm to cool shift, and rim light separates a figure from the background without an outline | `draw3d` does both. Two numbers per scene: how hard the edge of the light is, and how strong the rim |
| [A Sampling of Shadow Techniques](https://therealmjp.github.io/posts/shadow-maps), Matt Pettineo (search) | Moving the shadow map in whole texels stops its edges from swimming | One sun, one map around the view, moved in whole texels, soft 5x5 filter. No cascades: the camera of these games does not see far |
| [Next Generation Post Processing in Call of Duty](https://www.iryoku.com/next-generation-post-processing-in-call-of-duty-advanced-warfare/), Jimenez, 2014 (search) | Bloom from a chain of smaller and smaller copies | Six steps down and up, no threshold |
| [Khronos PBR Neutral](https://modelviewer.dev/examples/tone-mapping) against ACES and AgX (search) | PBR Neutral keeps the colours the artist chose and only presses the highlights together | PBR Neutral. A painted game must show the painted colour |

## The game

| Source | What it says | What QGE does |
|---|---|---|
| [Box2D, determinism](https://box2d.org/posts/2024/08/determinism/) (read) | Plain arithmetic and `sqrtf` are the same everywhere. Fused multiply-add must be off. `atan2f` differs between systems, `sinf` and `cosf` are not to be trusted | `src/world` may use floats: only `+ - * /`, `sqrtf`, and our own sine, cosine and arctangent. `./check full` compares four builds |
| [Box2D, character movement](https://box2d.org/documentation/md_character.html) (read) | A character is a shape that is moved, not a body with physics: collect the planes it touches, find the nearest allowed place, clip the speed against them | A circle on the ground against boxes and circles. No rigid bodies |
| [Continuum Crowds](https://grail.cs.washington.edu/projects/crowd-flows/78-treuille.pdf), Treuille, Cooper, Popović, 2006 (search) | Many people with one goal share one field, so the cost does not grow with every person | One field of distances per target on a half-metre grid. Every enemy reads its next step from it |
| [ORCA](https://gamma.cs.unc.edu/ORCA/), van den Berg and others, 2011 (search) | Everybody takes half of the work of avoiding each other, solved as a small linear program | Not now. Enemies push each other apart, which fits a brawl. ORCA is the next step if groups jam in doors |
| [What Features Influence Impact Feel?](https://arxiv.org/abs/2208.06155), Lin and others, 2022 (read, abstract) | Of 19 features, hit stop, fitting sound and camera control matter most, and neglecting one may ruin the feel | All three are one line of Lua: `qge.freeze`, `qge.play`, `qge.shake` |
| [Designing Papers, Please](https://www.gamedeveloper.com/design/designing-the-bleak-genius-of-i-papers-please-i-) (search) | Lucas Pope found that moving documents is fun by itself, and built the game on that | The desk stays in C and stays the best part. The Document screen makes papers quick to lay out |

## Not found

- Primary sources on Supergiant's own editor or file formats.
- A test of text buffers with undo on small files.
- Anything about flow fields in released games that could be checked.
