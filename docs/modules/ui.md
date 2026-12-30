# M14 `ui`

Buttons, fields, lists, menus and the code field, drawn with `draw2d`. Immediate mode: a widget is a function call that draws itself and says what the person did. `ui.h` explains the use; here is what one has to know to change it.

- A widget is known by its name and the names pushed around it. The first one that asks for a press gets it, so something small on top of something large asks first.
- Things on top are layers: `ui_popup`, `ui_dialog`. The list of completions is no layer but a `cover`: the mouse over it belongs to the code field alone.
- A widget with the keyboard that is not drawn in a frame loses it.
- `ui_take_mouse`, right after `ui_begin`: in this frame no widget gets the mouse. For something that goes with the mouse while no button is held.
- `ui_busy`: draw the next frame now. `ui_rest`: nothing changes for so many seconds; the caret and tips count.
- `ui_find` tells a robot where a label is. Widgets of one's own say it with `ui_note`.
- Ctrl and Alt together are AltGr and write letters. They are no shortcut.
- `doc_edit` is the only place that changes a text, so undo cannot miss anything.
- Icons: a box of 16, then 8, then the word. Radius 4 for fields, rows and buttons, 8 for panels and dialogs. Text on panels is `UI_TEXT`, `UI_DIM` or `UI_FAINT`; `UI_OFF` only for what cannot be used.
- **Dragging between lists:** `ui_drag(kind, ...)` where it starts, `ui_drop` where it may end, `ui_dragging(kind)` for a place that wants to show something on the way. Esc ends a drag. A row says `clicked` when the button goes down and `let_go` when it comes up again without a drag: take the second one where a row can also be dragged.
- `ui_show_as` says how the next widgets show their value: given, quiet or mixed. A mixed number shows "mixed", one of three numbers a dash, and typing the same number again still counts as a change.
- A number that is too long for its field gets smaller letters, and only then "...".
- `steady` of `ui_number` and the colours is true while the mouse still holds the value. Change the thing at once, make the step of undo when it is false.
- Choosing from many: `ui_pick` is the button, `ui_pick_list` the list with a search, and it says which pictures are seen so that somebody else can draw them.
- Typing somewhere else than in a field, such as on a paper: `ui_typing` takes the keys for a `TextDoc` and draws nothing. Whoever calls it draws the letters, and the caret while `ui_caret()` is true; `text_places` says where that goes.
- A button that has to look different gets a `UiLook` and no function of its own. A path uses `ui_text_end` and `ui_field_path`: its end says more than its start.
- The tip for arguments goes below the line when the line above has a mark.
