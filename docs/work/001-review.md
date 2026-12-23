# 001: what the checks found

Approved by the technical director unless a line says otherwise. The builder ticks each point, or says why not.

## Look (ui-designer, 23 pictures)

1. **Faint text.** `UI_FAINT` 0x8A8D93, `UI_DIM` 0xAEB0B2, line numbers 0x70747B, times under the timeline 12 with a box of 16, `ui_header` and the titles of the keys 12. In panels only 13 and 12.
2. **A mistake where one looks.** With problems: icon and label of that tab in `UI_RED`. A game that stops by a mistake shows the problems, but never while somebody types. "Stopped" at the top: red icon on 0x40262A.
3. **The tip for arguments** goes below the line when the line above the caret has a mark.
4. **Icons and words.** One rule: icon box 16, then 8. In `ui_tab`, `ui_row`, `ui_button_icon`, banners and file tabs. Cross and dot of a file tab 2 units lower.
5. **Scene and Document.** Labels 0x70747B with the tip "Not ready yet"; the Document page gets the button "Open docs.lua". The tabs stay: orders 007 and 008 fill them soon.
6. **Less brass.** `C_KEYWORD` 0xFFE09AC9, `C_VALUE` 0xFFBEC47F. Keys dialog: shortcuts in `UI_DIM`, Close as a plain button. Paused icon: `UI_HOVER` and `UI_TEXT`. The chosen file is brass only on the Code screen.
7. **Paths** show their end (`end_of_path`) when the field has no keyboard. The message says "Border desk is open", the path is its tip.
8. **Small windows.** Under 1400 units: `left_w` 184, `bottom_h` 104, unless the person chose. From 1900: `right_w` 320. Otherwise the whole signature wraps in the opened entry of the help.
9. **Playing looks alive.** A green dot of 8 units. The handle of the timeline is red at the tick of a mistake. The stop is said once, not five times.
10. **No box in a box.** Template cards without a fill, picture over the full width, radius 8, 92 high. The opened entry of the help without a fill. "Put it in" becomes "Insert".
11. **Start screen.** The keys stand inside the two buttons, on the right, size 12. `ed_empty` centres its text and returns where it ends.
12. **Grid of 4.** `GAP` 8, rows of lists 24, radius 4 for fields, rows and buttons, 8 for panels, dialogs and cards. In side panels all text starts at 12, fields at 8. The room for arrows in Files only when there is a folder.

Must stay: three quiet columns with one clear Play button, the mistake beside its line, the timeline that says what F5 will do, the small live game beside the code.

## Use (qa-tester, reproduced with a robot)

The first three can lose work, so they come before everything else in this file. Every one needs a test that fails without the repair.

1. **Delete loses unsaved text.** Type in `a.lua`, change it outside or make it read-only, Files > Delete: file and typing are gone, because `ed_delete` ignores a save that failed. Refuse, or keep the text as a draft.
2. **"Do not save" throws away another file's draft.** After a crash `a.lua` has a draft that nobody has decided about. Edit `main.lua`, quit, Do not save: the draft of `a.lua` is gone. It must stay.
3. **Save overwrites without asking** when another program made the file too large to read (3 MB). A file that cannot be read any more is a conflict.
4. **Rename cuts long names.** A name of 74 characters, Rename, Enter: cut to 63, `.lua` lost. Take the whole name or refuse.
5. **Long script names.** New script takes 70 letters and cuts them silently; Play then says the name is too long. Refuse at once with the limit. A file like this from outside is a problem in the list.
6. **Small windows.** Give the window a smallest size. At 400x300 panels overlap; rows of the keys dialog overprint at 800x500, and at 1280x720 with 150%.
7. **The project's folder was renamed outside.** Ctrl+S asks "Is it read only?" and cannot save. Say what happened and offer to save elsewhere or to look again.
8. **`low.lua` to `Low.lua`** is refused as if it existed.
9. **A path of 250 characters:** the message is cut before its reason.

Held: 64 KiB and one byte more, 200 files, endless loop and repair, timeline after an error, Play twenty times, undo after reload, empty and binary scripts, read-only files on quitting, quitting while renaming, two files with one name.
