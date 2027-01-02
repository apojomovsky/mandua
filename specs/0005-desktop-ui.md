# 0005: Desktop UI

Status: accepted. The first usable version; the [workbench](0009-desktop-workbench.md)
extends it and applies where they differ.

The look follows Zed and Obsidian: one dark window, a quiet sidebar, a centred
writing column and keyboard access to everything. Linux first, using wxWidgets.

## Acceptance criteria

1. The sidebar shows notes as a collapsible folder tree, folders first. A search
   box shows instead [what it finds](0022-finder.md#the-list-of-notes), by path or full text.
2. The editor shows the selected note with Markdown styling. Saving keeps the
   note's bytes, including tabs and line endings.
3. Edits are saved automatically shortly after typing stops, when switching
   notes, when the window loses focus and before quitting.
4. A note changed on disk is never overwritten: the edited text is saved as a
   conflict copy and the user is told. An unedited note is reloaded when the
   window regains focus.
5. Content that is not valid UTF-8, or contains NUL, is shown read-only.
6. Quick open (`Ctrl+P`) [finds notes](0022-finder.md) and offers to create one for an
   unmatched name. `Ctrl+N` creates a note.
7. Moving a note to the trash offers *Undo*; only a folder asks first (see 0039).
8. If saving fails, the text is kept and closing the window asks before
   discarding it.
9. `Ctrl+Shift+F` focuses search, `Ctrl+B` toggles the sidebar, `Ctrl+Q` quits.
10. Whatever the keyboard can reach has a name for a screen reader: that of its label or hint,
    and for a choice also its value. What the keyboard cannot use is not a stop of `Tab`.
    `make gui-names` checks it.
11. In the lists that the app draws, a screen reader finds each row, with all that it shows: a
    task with whether it is done, its date, also if it is late, and its list. Moving to a row
    says it, and so does ticking its task. In the finder, the keyboard stays in the field and the
    row is said all the same.
