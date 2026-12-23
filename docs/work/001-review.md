# 001: what the checks found

Approved by the technical director unless a line says otherwise. The builder ticks each point, or says why not.

**2026-12-23:** every point is done (✓). Where it was done differently, the reason stands behind it in italics. Tests and proofs: the report in [001-editor-window](001-editor-window.md).

## Look (ui-designer, 23 pictures)

1. ✓ **Faint text.** `UI_FAINT` 0x8A8D93, `UI_DIM` 0xAEB0B2, line numbers 0x70747B, times under the timeline 12 with a box of 16, `ui_header` and the titles of the keys 12. In panels only 13 and 12.
2. ✓ **A mistake where one looks.** With problems: icon and label of that tab in `UI_RED`. A game that stops by a mistake shows the problems, but never while somebody types. "Stopped" at the top: red icon on 0x40262A.
3. ✓ **The tip for arguments** goes below the line when the line above the caret has a mark.
4. ✓ **Icons and words.** One rule: icon box 16, then 8. In `ui_tab`, `ui_row`, `ui_button_icon`, banners and file tabs. Cross and dot of a file tab 2 units lower.
5. ✓ **Scene and Document.** Labels 0x70747B with the tip "Not ready yet"; the Document page gets the button "Open docs.lua". The tabs stay: orders 007 and 008 fill them soon.
6. ✓ **Less brass.** `C_KEYWORD` 0xFFE09AC9, `C_VALUE` 0xFFBEC47F. Keys dialog: shortcuts in `UI_DIM`, Close as a plain button. Paused icon: `UI_HOVER` and `UI_TEXT`. The chosen file is brass only on the Code screen.
7. ✓ **Paths** show their end (`end_of_path`) when the field has no keyboard. The message says "Border desk is open", the path is its tip.
8. ✓ **Small windows.** Under 1400 units: `left_w` 184, `bottom_h` 104, unless the person chose. From 1900: `right_w` 320. Otherwise the whole signature wraps in the opened entry of the help. *The whole signature wraps in the opened entry at every width.*
9. ✓ **Playing looks alive.** A green dot of 8 units. The handle of the timeline is red at the tick of a mistake. The stop is said once, not five times.
10. ✓ **No box in a box.** Template cards without a fill, picture over the full width, radius 8, 92 high. The opened entry of the help without a fill. "Put it in" becomes "Insert". *Instead of the fill a thin line of brass shows how far the opened entry goes.*
11. ✓ **Start screen.** The keys stand inside the two buttons, on the right, size 12. `ed_empty` centres its text and returns where it ends.
12. ✓ **Grid of 4.** `GAP` 8, rows of lists 24, radius 4 for fields, rows and buttons, 8 for panels, dialogs and cards. In side panels all text starts at 12, fields at 8. The room for arrows in Files only when there is a folder. *Lines of menus stay 26, because they are targets one passes through with the mouse.*

Must stay: three quiet columns with one clear Play button, the mistake beside its line, the timeline that says what F5 will do, the small live game beside the code.

## Use (qa-tester, reproduced with a robot)

The first three can lose work, so they come before everything else in this file. Every one needs a test that fails without the repair.

1. ✓ **Delete loses unsaved text.** Type in `a.lua`, change it outside or make it read-only, Files > Delete: file and typing are gone, because `ed_delete` ignores a save that failed. Refuse, or keep the text as a draft. *Refused: saving is tried first, and what cannot be saved is not deleted.*
2. ✓ **"Do not save" throws away another file's draft.** After a crash `a.lua` has a draft that nobody has decided about. Edit `main.lua`, quit, Do not save: the draft of `a.lua` is gone. It must stay.
3. ✓ **Save overwrites without asking** when another program made the file too large to read (3 MB). A file that cannot be read any more is a conflict.
4. ✓ **Rename cuts long names.** A name of 74 characters, Rename, Enter: cut to 63, `.lua` lost. Take the whole name or refuse.
5. ✓ **Long script names.** New script takes 70 letters and cuts them silently; Play then says the name is too long. Refuse at once with the limit. A file like this from outside is a problem in the list.
6. ✓ **Small windows.** Give the window a smallest size. At 400x300 panels overlap; rows of the keys dialog overprint at 800x500, and at 1280x720 with 150%. *Smallest window 800x460 units, so 1280x720 at 150% still fits. The keys scroll. Under 1000 units the icons of the screens go, and the timeline shows only the current speed.*
7. ✓ **The project's folder was renamed outside.** Ctrl+S asks "Is it read only?" and cannot save. Say what happened and offer to save elsewhere or to look again. *"Look again" or "Say where it is". A folder that is gone is never made again behind the person's back.*
8. ✓ **`low.lua` to `Low.lua`** is refused as if it existed.
9. ✓ **A path of 250 characters:** the message is cut before its reason.

Held: 64 KiB and one byte more, 200 files, endless loop and repair, timeline after an error, Play twenty times, undo after reload, empty and binary scripts, read-only files on quitting, quitting while renaming, two files with one name.

## Code (reviewer, reproduced with robots). Verdict: not ready to merge

**First the cause, then the cases** (technical director). Ten different ways to lose a text mean that writing is spread over too many places. So:
- ✓ **One door.** One function writes a project file, and nothing else does. It reads what is on disk now. Unless that is byte for byte what the tab last saw, or the person has just answered the question about it, it does not write and says so. "Cannot be read", "larger than we take" and "too many lines" are never "gone".
- ✓ **The last version is kept.** Before the door replaces a file, the old content goes to `.qge/history/<path>/<time>`, the newest 20 per file, at most 20 MB per project. "Earlier versions..." in the menu of the file shows and brings them back. So even a mistake of ours costs nothing. *Also what the person throws away goes there: "Do not save", "Load the other", "Forget it".*
- ✓ **A draft belongs to its file** until the person says yes or no to that draft, or its text has been saved. Every start looks at all drafts of the project, whether their files are open or not. *Drafts are in the settings folder with the project and the path inside, so they survive when the project's folder is moved or lost.*
- ✓ **A random robot** opens, types, changes files from outside, makes them huge, renames, deletes, crashes and quits, for thousands of steps. After every step each text that anybody ever wrote is in a tab, on disk, in the history, in a draft, or in the recycle bin.

The cases, each with a test that fails today:

1. ✓ `ed_code.c:104` `replace_text`: more than 17,408 lines outside: `doc_edit` and `doc_set` fail, the empty tab counts as saved, one letter and Ctrl+S turn 40,000 bytes into 1. "Load the other" also destroys one's own text for good.
2. ✓ `ed_code.c:299` `take_theirs`: `t->disk` is set before the size check refuses. 204,800 bytes became 7.
3. ✓ `ed_code.c:233, 315`: a read that fails counts as "gone" and allows the write. 2,097,252 bytes became 6 with nothing typed.
4. ✓ `editor.c:631, 582`: saving jumps to a mistake in another file and changes `e->tab`; `then()` closes that one. Remember the tab, not "the current one".
5. ✓ Drafts vanish before anybody decided: `ed_code.c:256` (typing and saving past the banner), `editor.c:636` ("Do not save" of another file), `ed_code.c:218` (after a rename). The list of open files is written only on saving and closing, so a crashed file may not come back and nothing mentions its draft.
6. ✓ `ed_play.c:152, 265`: after new code, states from before stay although old code made them, so one tick has two worlds. Either the past is computed again with the new code when somebody goes there, or it is marked as old and playing on from it is the start of a new past. What the module page promises must be what happens, and the test must cover the whole range. *Neither of the two. Both would show a past that never was. Each reload keeps its scripts (64 of them, or 8 MB), so going back runs every tick with the code that made it. Playing on from there loads the newest code, as if it had been saved at that moment.*
7. ✓ `ed_files.c:252`: the field for renaming cuts at 63 bytes.
8. ✓ Tests that stay green without the feature: input that never reaches the game (`ed_play.c:292`), an editor that never sleeps (`editor_rest`).
9. ✓ `ed_code.c:247`: "Save it again" writes LF where the file had CRLF.
10. ✓ `editor.c:672`: on Linux the dialog promises a recycle bin and deletes for good, and may follow links into other folders. Move to the system's trash folder, or to `.qge/trash`, and never follow a link. *`.qge/trash`, because the system's trash folder needs rules of its own on every desktop. Moved by renaming, so a link goes as a link. Windows keeps the recycle bin; on a drive without one Windows itself asks before it deletes for good.*

No fault found in: 300-byte names, a state of 6,000 entries, everything under ASan and UBSan, the ring of the timeline, deleting a junction on Windows, the steps of the game compared with `qge run`.

## Order of work

Losing work (use 1 to 3, code 1 to 5 and 10, with the one door), then code 6, 7, 8, 9 and use 4 to 9, then look 1 to 12, then new pictures.
