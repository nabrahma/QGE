---
name: work-order
description: Turn a wish or a feature of QGE into a work order and give it to the right specialist. Use when starting any piece of work that is more than a small fix.
---

1. Is the goal in the PRD? If not, and it changes what we build, ask the director.
2. Do we know how the best do it? If not: `researcher`, one question, half a page in `docs/research/`.
3. Copy `docs/work/000-template.md` to `docs/work/NNN-name.md`. Write the goal as something a person does. Name the interfaces others rely on. Write the gate as commands. Write down the traps we know.
4. If two builders depend on each other, commit the header or file format between them first.
5. Commit and push, so that new worktrees contain it. Put the order in `docs/STATUS.md` under "Being built".
6. Start the builder with `isolation: worktree`, the path of the order, and what is special today. No copies of documents in the prompt.
7. When it reports: `reviewer` and, for things one can see or use, `ui-designer` and `qa-tester`. Send what holds up back to the same builder.
8. Merge, `./check fast` and what else it touches, set the order to merged, update `STATUS.md` and `milestones.md`, push, and bring the director's folder up to date.
