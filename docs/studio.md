# How we work

A game studio, run by agents. The director says what and judges what comes out. Everything else is our job.

## Who does what

The employees are files in `.claude/agents/`. Model and effort follow the work, not the title.

| Role | Does | Model, effort |
|---|---|---|
| **Director** (a person) | Goals, taste, playtests, yes or no | |
| **Technical director** (the main session) | Plans, writes work orders, approves designs, merges, keeps the documents, talks to the director | main session |
| `engine-programmer` | Simulation, world, script host, memory | opus, xhigh |
| `graphics-programmer` | GPU, shaders, light, animation on screen | opus, xhigh |
| `tools-programmer` | The editor and `src/ui` | opus, xhigh |
| `pipeline-programmer` | Cook tool, packing, export, `check`, CI | opus, xhigh |
| `gameplay-programmer` | Games in Lua, templates | opus, xhigh |
| `researcher` | Papers, documentation, other engines, short reports | sonnet, medium |
| `ui-designer` | Looks at pictures of the editor and says exactly what to change | opus, medium |
| `technical-artist` | Models, sprites and sounds made by scripts | sonnet, high |
| `reviewer` | Reads finished work with fresh eyes, looks for real faults | opus, high |
| `qa-tester` | Uses the program, tries to break it, writes how to repeat a fault | sonnet, medium |
| `doc-keeper` | Checks that documents and code still agree | haiku, low |

Only builders get extra high effort. Two builders never work on the same files at the same time.

## How a piece of work goes

1. **Question.** If we do not know how the best do it, a `researcher` finds out. Half a page.
2. **Order.** The technical director writes `docs/work/NNN-name.md`: goal, what is in and what is out, interfaces, the gate, traps. If two builders depend on each other, the header file between them comes first.
3. **Build.** One builder in a worktree of their own, from `origin/main`. Small commits. GitHub has one branch, `main` (the director's wish), so builders never push: after each green step they tell the technical director, who merges it into `main`, and Linux tests it there. A question about the goal goes back to the technical director; everything else the builder decides and writes down.
4. **Prove.** The builder runs the gate, looks at pictures where there are any, fills in the report of the work order, updates `docs/modules/`, and sets `passes` in `features.json` with the proof.
5. **Second pair of eyes.** `reviewer` for logic, `ui-designer` for anything one can see, `qa-tester` for anything one can use. What they find goes into `docs/work/NNN-review.md`. When several faults have one cause, the technical director orders the cause to be repaired, not the cases. The builder fixes what holds up, and each fault gets a test that failed before.
6. **Merge.** The technical director reads the diff, merges, runs `./check fast` and what else the change touches, updates `STATUS.md`, pushes. **Nothing is pushed before `./check ready` says PASS** (about two minutes): it runs `fast`, `_gcc` (Linux's compiler), `_sanitizers` (all tests at their full length, `fast` takes a quarter of the longest ones), `_fuzz`, `rules`, `agent`, `slice` and `portable`, and gives one answer. After a change to something that reads files, saves or scripts, `./check _fuzz` too (50 seconds): it finds what only Linux forbids. After pushing, somebody waits for GitHub: a red `main` comes before everything else (on 2026-12-23 it was red for five hours because nobody looked). The director's folder follows `main` once GitHub is green.

What we do better than people: no meetings, no waiting for each other, a full review every time, and every fact written down once. What we do worse: we forget everything between sessions, and we like to say "done" too early. Steps 4 and 6 are there for that.

## Rules that save tokens

- The plan has a limit for every five hours. Four builders at extra high effort reached it in about two hours (2026-12-23). So: at most three builders at once, first those that are close to the end, and nobody starts a large piece shortly before the limit.
- After an interruption: look at each worktree, look through unreviewed changes for anything strange, then wake the same agent with SendMessage and tell it exactly where it stopped.
- A report to the technical director has at most 400 words: what works, what does not, numbers, files. Everything longer goes into the work order.
- Long output goes to a file. Print the last lines, or the lines with `ERROR`.
- Read the part of a file you need. Never read `blueprint.md` or a whole module "to be safe".
- Give an agent the work order's path and what is special today. Never paste documents into a prompt.
- A finished agent that knows the code gets the follow-up question. A new one starts from nothing.
- The technical director updates `STATUS.md` **before** long steps, so that a compaction at any moment loses nothing.

## When the main session starts, or was compacted

Read `STATUS.md`, then the work orders it lists as open. Run `git log --oneline -15` and `./check fast`. Then go on. Do not ask the director what was going on.
