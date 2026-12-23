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
