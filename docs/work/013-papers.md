# 013: Papers of your own

**Owner:** engine-programmer. **Modules:** `src/desk`, `src/script/script_docs.c`, `api/qge.lua`. **State:** being built since 2026-12-24, in five steps; steps 1 and 2 are built. **Needs:** 005 merged (both change the session and the view). Comes before 008.

## Goal
The desk of v0.1 can do what the first game needed: cream sheets with text, two fixed stamps. A game like Papers, Please needs passports with a photo, coloured permits, booklets with pages, stamps of its own, a counter where papers are handed over, and a person at the window. After this order all of that is made with files and Lua, and the desk game still plays exactly as before.

## In

**Documents are files.** `documents/<name>.doc`, in our own text format, read with `text_line`:

```text
qge document 1

[paper]
size = 620 300
color = #ece3cd
picture = passport_cover      # optional, from assets/images, fills the paper
corner = 3

[text]
at = 40 40
size = 28
text = INCOMING CALL

[field]
name = request
at = 40 110
size = 32
width = 540

[picture]
name = photo                  # with a name the game can change it: qge.set_picture(id, "photo", "zoe")
at = 40 60
size = 120 150
picture = nobody

[region]
name = visa
at = 40 200
size = 300 80
value = 1
```

Also `[box]` and `[line]`, with colours. Text and fields take `color`, `align` (left, middle, right), `font` (plain, typed). A second `[page]` begins another side of a booklet. One table describes all properties, as `THING_TABLE` does for things: file, inspector and help read it and nothing else. Loading and saving again changes no byte that nobody changed, remarks stay. `game.docs` in Lua stays and gets the same new properties; a name that is in both is an error that names both. They reload while running.

**Pictures.** `assets/images` by name on papers, in fields that can change (`qge.set_picture`), and in `on_draw`: `qge.draw_image(name, x, y, w, h, options)` with `frame`, `columns`, `rows`, `flip`, `color`, `turn`. What is missing is a bright box with its name, once in the log.

**What the player does.** `game.on_drop(state, drop)`: a paper was let go, `drop.paper, doc, x, y` and `over`, the paper under it. `game.on_click(state, click)`: pressed and let go without moving; `paper, doc, region, value, x, y` or only x, y on the empty desk. `qge.paper(id)` returns a table: `doc, x, y, angle, page, held, above`. `qge.papers(doc)` lists ids from the lowest to the highest. `qge.set_page(id, n)`, `qge.raise(id)`, `qge.lock(id, true)`: cannot be picked up, for a rule book that is screwed on.

**Stamps of the game's own.** `game.stamps = { approved = { text = "APPROVED", color = 0x226E42EB }, denied = { picture = "denied", w = 200, h = 70 } }`. Without it, connect and refuse as today. Keys 1 to 9 take the first nine by name order or by `key = 1`. `qge.hold(name)` puts one in the hand, `qge.hold(nil)` none, so that a game can hide stamping until its moment.

**The desk itself.** `game.desk = { picture = "counter", color = , mat = false }`. `areas = { { name = "counter", x, y, w, h, small = 0.4 } }`: a paper whose middle is in an area is drawn smaller there, as when it lies far away, and grows when it is taken out. `drop.area` says which.


**What a stranger missed.** On 2026-12-24 an agent that had never seen QGE made a hotel desk in six minutes ([017](017-stranger-test.md), `D:\For coding\QGE\stranger\desk`: look at it with `qge shot --input tests/expert.lua --sheet 0:1469:133`). The rules, the faces and the end are good. What stood in its way was the desk of our telephone game, and all of it belongs here:
- The tag CONNECT or REFUSE hangs on the cursor for the whole game, and cannot be hidden, renamed or covered. A game that says nothing about stamps gets none: no tag, no print. The two stamps of today stay for a game that declares them; the templates and `game/` do (that one line in `game/` is approved).
- A stamped word stays printed on the paper, so the game removed and added the paper again to get rid of it. `qge.clear_stamps(id)`.
- What `on_draw` draws lies over papers that are dragged there, so the person at the window and the buttons cover them. `game.on_draw_under(state)` draws on the desk, under all papers.
- `DocRegion` says "invisible", and a line is drawn under each one. Say in the file whether a region or field has a line; the usual value is what today's documents show.
- `input.pressed` is a field and `input:pressed()` a function. Say in `api/qge.lua` which one a desk game wants, or give the field a second, better name and keep the old one.

## Out
The Document screen (008). Typing text in a game, folding, tearing, writing by hand, physics of paper.

## Gate
- `./check fast`, `rules`, `slice`, `script`, `_gcc`, `_fuzz` with a new target for `.doc` files.
- The desk game of the director: the same hashes and pictures for 30 minutes as before. Old saves and replays of it still load, or the report says why not and what the version number says.
- A small second desk in `tests/border/`: a passport with photo and two pages, a permit in another colour, own stamps, a counter with small papers, a person in the window. A robot plays three visitors: takes, opens, compares, stamps, gives back.
- Pictures of it at three sizes and through the lens, looked at.
- Everything new in `api/qge.lua` with an example in `api/examples.lua`, and in the guides under `templates/`.

## Traps
- Whole numbers only on the desk. `small` is a fraction in the file and a whole share of 256 inside.
- Hit testing, stamps and the lens have to agree with a paper that is drawn small.
- The limits are small: 32 papers, 64 fields, 32 documents, 1,024 items. Raise what a shift with 40 visitors needs, and say what it costs in a save.
- A photo is a texture. Today everything on the desk is one draw: keep it at one or two, with an atlas or an array.
- `on_drop` and `on_click` come before `on_tick`, like `on_stamp`, and are undone with the tick after an error.

---

## The five steps, and where they are
Written by the technical director on 2026-12-24, because the first builder could not be woken again.

| Step | State |
|---|---|
| 1. Stamps of a game's own, `qge.hold`, `qge.clear_stamps`, `on_draw_under`, keys 3 to 9 | merged (ceb12ce), `ready` passed |
| 2. What the hand does: `on_click`, `on_drop`, `qge.paper`, `qge.papers`, `qge.raise`, `qge.lock`, `game.desk` with areas and `small`, 64 papers and 256 fields | 7f536a2, `ready` passed |
| 3. Documents as files, one table of properties for file, inspector and help, new properties for `game.docs` too, a fuzzer | built, `ready` passed |
| 4. Pictures on papers, in fields and on the screen: `qge.set_picture`, `qge.draw_image`, `picture =` for papers, stamps and the desk. Pages and `qge.set_page` | done on `duet`, 2026-12-26 |
| 5. The second desk in `tests/border/` with its robot, pictures at three sizes and through the lens, guides, examples, report | done on `duet`, 2026-12-26 |

## Report: steps 4 and 5
2026-12-26, on the branch `duet`, built from the state of `main` of 2026-12-25 (2f8a333). The director's PC may have another version of step 4: this list says what to compare.

**What there is now**
- `[picture]` in a document, with `picture`, `name`, `frame`, `flip`, `corner` and `color`; `picture =` for a whole paper, for one `[page]`, for a stamp and for `game.desk`. `qge.set_picture(id, name, image)` changes one on a single paper, `nil` brings back the one of the document, `""` leaves it empty.
- `[page]` begins another side, at most 16. `qge.set_page` turns, `qge.paper(id).page`, `stamp.page` and `click.page` say which one lies on top. Prints stay on the page they were made on.
- `qge.draw_image(name, x, y, w, h, { frame, columns, rows, flip, color, turn })` in `on_draw` and `on_draw_under`.
- All images are in one texture, each in up to six sizes, so a desk is one draw as before and the lens a second one. Loaded only when a game wants one.
- `qge check` knows every picture that a document, a stamp, the desk or a script names, and says which file and line names one that is missing. `qge api` and `qge help document` have all of it.
- `tests/border/`: a border post in 130 lines of Lua and two files in `documents/`, with images made by `tests/make_border_images.py`. `tests/shift.lua` plays three visitors to the end, `tests/mistake.play` does what is wrong. `./check agent` plays both, looks at three pictures of it and takes one image away; `./check export` makes a file of it that looks the same alone.

**Decided on the way**
- `set_picture` takes the name of an image and no frame of a sheet. A photo for each person is a file for each person; add a frame when a game asks for it.
- A page number is in bits that were always 0, so the desk game's saves, replays and hashes are byte for byte those from before.
- The images of a finished game are read once, those of a project again when a file changes.

**Files** (new ones first)
`src/desk/pictures.c`, `src/desk/pictures_test.c`, `tests/border/`, `tests/make_border_images.py`; `src/desk/desk.h`, `desk.c`, `session.h`, `session.c`, `view.c`, `room.h`, `art.c`, `app.h`, `app.c` and their tests; `src/draw2d/draw2d.h`, `draw2d.c` (`draw2d_sheet`); `src/script/qge_script.h`, `qge_script.c`, `doc_file.c`, `script_docs.c` and their tests and fuzzer; `src/agent/check.c`, `scan.c`, `look.c`, `shot.c`, `help.c`, `inner.h` and tests; `src/editor/ed.h`, `ed_room.c`; `api/qge.lua`, `api/papers.lua`, `api/examples.lua`; `templates/desk/AGENTS.md`, `templates/empty/AGENTS.md`; `tools/agent_gate.py`, `tools/export_gate.py`, `tools/check.py`; `docs/modules/session.md`, `docs/modules/script.md`.

**Reviewed:** [eleven faults](013-review.md), all repaired.

**Not tested:** on a real graphics card, only with lavapipe. Nobody has moved these papers by hand in a window yet.
