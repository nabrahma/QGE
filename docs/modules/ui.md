# M14 `ui`

Buttons, fields, lists, menus and the code field, drawn with `draw2d`. Immediate mode: a widget is a function call that draws itself and says what the person did. `ui.h` explains the use; here is what one has to know to change it.

- A widget is known by its name and the names pushed around it. The first one that asks for a press gets it, so something small on top of something large asks first.
- Things on top are layers: `ui_popup`, `ui_dialog`. The list of completions is no layer but a `cover`: the mouse over it belongs to the code field alone.
- A widget with the keyboard that is not drawn in a frame loses it.
- `ui_busy`: draw the next frame now. `ui_rest`: nothing changes for so many seconds; the caret and tips count.
- `ui_find` tells a robot where a label is. Widgets of one's own say it with `ui_note`.
- Ctrl and Alt together are AltGr and write letters. They are no shortcut.
- `doc_edit` is the only place that changes a text, so undo cannot miss anything.
- Icons: a box of 16, then 8, then the word. Radius 4 for fields, rows and buttons, 8 for panels and dialogs. Text on panels is `UI_TEXT`, `UI_DIM` or `UI_FAINT`; `UI_OFF` only for what cannot be used.
- A button that has to look different gets a `UiLook` and no function of its own. A path uses `ui_text_end` and `ui_field_path`: its end says more than its start.
- The tip for arguments goes below the line when the line above has a mark.
