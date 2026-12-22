# Terminal UI: first usable slice

## Acceptance criteria

1. The UI lists notes with their titles (first non-blank line without leading
   `#`, falling back to the identifier) and shows the selected note in an editor.
2. A new note is created from a name. The name becomes an identifier by
   lowercasing ASCII letters and replacing other ASCII punctuation and spaces
   with `-`. Empty results and existing identifiers are refused.
3. Edits are saved with Ctrl+S, when leaving the editor, when switching notes,
   and before quitting. Unmodified notes are never rewritten.
4. If a note changed on disk after it was opened, saving does not overwrite it.
   The editor contents are saved as a new `<id>-conflict[-N]` note instead.
5. If saving fails, the buffer is kept and the UI does not quit. A second
   consecutive Ctrl+Q discards it.
6. Deleting requires confirmation and moves the file to `.trash/`, never
   overwriting an earlier trashed file.
7. Search filters notes by identifier substring or full text, where the last
   word may be a prefix. An empty query shows every note.
8. Every action works from the keyboard and is listed on screen.
