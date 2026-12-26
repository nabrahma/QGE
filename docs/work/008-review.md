# Review of 008, 2026-12-26

By somebody who did not build it, at 21a33b7, with a robot and a monkey of their own. Nine faults, most of them about one thing: what is typed on the paper is not in the text of the tab until the typing ends. All are repaired in 49c93da.

| # | Fault | Now | Test |
|---|---|---|---|
| 1 | Typing in place and then another file out of the list, or Ctrl+Tab: the letters were gone | `ed_settle` ends whatever a hand has begun, on every way that leaves the tab | `sheet_typing_is_never_lost` |
| 2 | The same with Ctrl+Q, Ctrl+W and the cross of the window, and nobody asked | asked as about every change that is not saved | the same |
| 3 | Another program writes the file while somebody types: the letters were gone | both versions stay, as with every file | the same |
| 4 | No draft while typing, so a crash took a long text | a draft two seconds after the last letter | the same |
| 5 | One letter more than a text may have threw all of it away | only that letter is refused, and the line below says why | `sheet_typing_what_cannot_be` |
| 6 | A name that is wrong for a moment, such as "photo" on the way to "photo_left", could not be typed | names may be wrong while one types; Enter refuses them | the same |
| 7 | "Type its text" in the menu and in the inspector, and a double click in the list, did nothing with some texts | all three begin to type | `sheet_all_ways_into_typing` |
| 8 | A second button or a key during a drag left the paper between two places | the drag ends first | `sheet_monkey`, which now holds the button while keys come and lets other programs write its file |
| 9 | A row of the list that was pressed and not let go stayed pressed after its file went away | it lets go | the same: without the repair the monkey finds it with 3 seeds of 4 |

**Afterwards:** 20 tests of `sheet_`, the monkey with 8,000 actions and six seeds. And the real window: see the report in [008-document-screen.md](008-document-screen.md).
