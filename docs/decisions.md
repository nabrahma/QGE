# Decisions

One paragraph each: what, why, and what would change our mind. The number never changes. A decision that is replaced stays, with a note.
Decisions of v0.1: PRD section 2 and `modules/v0.1-notes.md`.

**1. The editor is part of the program and drawn by us** (2026-12-23). `src/ui` is immediate mode in C17 on top of `draw2d`. Dear ImGui would save work, but it is C++, looks like a debug tool, and its text is worse than ours. Change our mind: if a widget we need takes more than a day.

**2. One struct and one table instead of node classes** (2026-12-23). `Thing` holds everything a thing in the world can be, and a table describes its properties. Files, inspector, Lua and help all come from the table. Costs a few hundred bytes per thing; we have at most 1,024. Change our mind: if things need more than about 80 properties.

**3. Floats in the world, whole numbers on the desk** (2026-12-23). Movement needs directions and speeds. Plain arithmetic and `sqrtf` are exact everywhere without fused multiply-add, and our own sine is tested over all inputs. PRD R10.

**4. No physics engine** (2026-12-23). Circles against circles and boxes on flat ground cover both kinds of game. Box2D v3 is the one to take if a game ever needs stacks, joints or slopes.

**5. Text is a plain array with a journal** (2026-12-23). A script is at most 64 KiB. Moving that costs microseconds, and undo comes from the journal, not from the data structure.

**6. The program carries its files at its own end** (2026-12-23). `qge.exe` + pack. Export writes the same program with another pack. A file next to the program wins over the pack, so development keeps live reload.

**7. Undo compares before and after** (2026-12-23). No command classes. The editor keeps what changed between two states of a scene. **Changed 2026-12-24** (order 007): the two states are the texts, not the worlds. The text in the tab is the truth and the `World` is a view of it: a change by hand is written back as text, goes into the document as one edit, and the room is read again from it. So a scene has the undo, drafts, earlier versions and questions of every other file, remarks and the first byte come back by themselves, and the room can never say something else than its file. It costs one `scene_write` and one reading for each finished change, 3.3 to 3.9 ms with 1,000 things (longest 5.7 ms). **Changed 2026-12-26** (review of 007): only the lines that say something else now are written, `scene_change` in `src/world`, because a scene that somebody or an agent wrote by hand came back in another order, without its indents and with its remarks in other places, which breaks PRD R15. The new text is read before it goes into the document and has to give the room that was wanted; if not, the file is written whole as before. 4.7 ms with 1,000 things (longest 5.3 ms) and 5.1 ms with 100 of them moved (longest 7.0 ms), on the four processors of a cloud computer. While something is dragged only the world changes. The journal of a scene is 37 MB. Change our mind: if a finished change ever takes longer than a frame.

**8. Knowledge lives in the repository** (2026-12-23). The chat gets compacted and agents start empty. `STATUS.md` is read first, work orders hold the details, only proved features count. After Anthropic's notes on [long-running agents](https://www.anthropic.com/engineering/effective-harnesses-for-long-running-agents), [a team of agents building a compiler](https://www.anthropic.com/engineering/building-c-compiler) and [context](https://www.anthropic.com/engineering/effective-context-engineering-for-ai-agents).

**9. cgltf, JetBrains Mono and Lucide** (2026-12-23). A glTF reader, a code font and icons are solved problems with permissive licences. The director allowed good existing parts.

**10. We learn from other games, not from their files** (2026-12-23). Talks, papers, interviews, wikis, published source and playing are fine. Extracted, leaked or copied files of commercial games are not a source, not even for one number: QGE's games are sold, and everything in them has to be ours. Researchers leave such finds out and say that they did.

**11. The desk grows before its editor does** (2026-12-24). v0.1's papers are cream sheets with text and two fixed stamps, and a game cannot tell where a paper was put. A Document screen for that would be rebuilt soon. So papers get pictures, colours, pages and own stamps first (013), as files with one property table like things, and then the screen (008). Change our mind: if the director wants to lay out plain sheets sooner.

**12. The longest tests have a quick amount and a full one** (2026-12-24). `fast` is only used after every change while it takes about ten seconds, and the robots of the editor and the rooms had grown past that. Tests that play for thousands of ticks take a quarter of their rounds in `fast` (`test_rounds` in `src/base/test.h`), and all of them in `_sanitizers` and in the five builds of `full`. So `_sanitizers` belongs before every push that touches C. No test is left out anywhere. Change our mind: if a fault gets into `main` that the full amount would have found and nobody ran it.

**13. Every picture test has a process of its own** (2026-12-25). `engine_tests --filter=gpu` crashed three times in some thirty runs, always on a busy PC and just when the next test opened the graphics driver again. The report of `tests/main.c` showed a thread inside NVIDIA's driver (`nvoglv64`, 621.24) with none of our functions on its stack; Vulkan's validation had nothing to say. It could not be brought about on purpose in some 1,600 openings. A game and the editor open the driver once, so the tests now do the same, four side by side, which is also faster. No crash is run again or forgiven. What we no longer test: opening the driver a second time in one process. Change our mind: if anything of ours ever does that, or if a crash shows up with one opening.

**14. Pen lines and dark corners come from the finished depth, not from the models** (2026-12-26). One pass over the picture costs the same for one figure or a hundred and needs nothing from the artist. A second, larger black model for each figure is the other known way: it costs per figure and breaks at hard corners. Change our mind: if a game wants lines of its own width on each figure.

**15. Large painted pictures are packed as BC7, by our own encoder** (2026-12-26, PRD section 8, M8, said to wait until size is a measured problem). The measure is Hades: 1,400 painted textures did not fit into 192 MB. Two of the eight modes give 48 to 53 decibels on our pictures. What would fall under 42 decibels stays exact, and so does everything on papers and on the screen. A library would bring a dependency for 300 lines. Change our mind: if somebody sees a fault in a painted texture.

**16. Long sounds are packed as Quite OK Audio** (2026-12-26). Whole numbers, no memory, 200 lines, 3.2 bits for a sample. Vorbis is smaller and not repeatable to the bit. Change our mind: if the music of a game makes the download too large.

**17. Everything is loaded at the start, nothing is streamed** (2026-12-26). A test project with 700 textures and 59 portraits loads in seconds, and no door has to wait. Change our mind: when a game has more art than 1,024 images or 768 MB.

**18. Clips are mixed from what the world remembers, not from what was drawn** (2026-12-26). Every clip that was left stays in the mix until nobody sees it, up to three of them. Inertial blending is known as the better way; on our short changes it was the worse one, and it needs the last pictures, so a replay, a save or `qge shot` would show something else. Numbers: [v0.4-animation.md](research/v0.4-animation.md). Layers, mixes and aims are no properties of a thing, because they last for a moment and no scene file needs them. They stand in 256 `Figure`s of the world and are in every save. Change our mind: if a game needs more than three layers, or feet on stairs.

**19. What nobody sees is left out, and a lamp is asked only where it shines** (2026-12-26, PRD M13, said to wait for a profile). The profile came: the shader asked 32 lamps for every pixel. `View3D.whole` draws everything as before, and a test compares the two byte for byte. Change our mind: if a picture ever differs.

**20. More cores for making art ready, not for a frame** (2026-12-26, PRD M12). A frame needs 1 to 2 ms of one core; waking a second one costs about 0.1 ms, and every shared list would be a danger for replays. `cook` runs up to eight files side by side, and its output is the same as with one. Change our mind: when a game of ours needs more than 6 ms for a frame.

**21. The rules stay flat, the picture climbs** (2026-12-26, PRD "Not in v0.2" said no slopes). A box with `ground = flat`, `ramp` or `stairs` lifts whoever stands over it, in the picture, with their marks and their feet. Fights, ways and saves know nothing of it. Change our mind: if a game needs a bridge that one can also walk under, or a jump.

**22. A translation is put in where letters are drawn** (2026-12-26, PRD "Not in v0.2" said no translations). No keys in the scripts, nothing in the state, and one recording for all languages. Price: a text that is put together from pieces is found by its shape (`Day {}`), so two texts with one shape share a translation. Change our mind: if a game needs the same English word with two meanings.

**23. The picture gets coarser by itself, never the game slower** (2026-12-26). Only the room, only when the card is late and the processor is not, in five steps, and it asks for more again after ten seconds, then less and less often. Players have no switch for it. Change our mind: if somebody sees the steps.
