# Terminal UI: first usable slice

## Acceptance criteria

1. The UI lists notes by filename, grouped under their folders (folders first at
   each level), and shows the selected note in an editor.
2. A new note is created from a name, used as the filename; `/` puts it in a
   folder. Surrounding spaces of each part are removed. Invalid identifiers and
   existing notes are refused.
3. Edits are saved with Ctrl+S, when leaving the editor, when switching notes,
   and before quitting. Unmodified notes are never rewritten.
4. If a note changed on disk after it was opened, saving does not overwrite it.
   The editor contents are saved as a new `<id>-conflict[-N]` note instead.
5. If saving fails, the buffer is kept and the UI does not quit. A second
   consecutive Ctrl+Q discards it.
6. Deleting requires confirmation and moves the file to `.trash/`, keeping its
   folder and never overwriting an earlier trashed file.
7. Search filters notes by identifier substring or full text, where the last
   word may be a prefix. An empty query shows every note.
8. Every action works from the keyboard and is listed on screen.
9. Wherever text can be typed, the terminal cursor is visible at its place, and
   the view scrolls to keep it on screen. It is a bar while typing and a block in
   the other Vim modes.
