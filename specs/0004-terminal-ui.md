# 0004: Terminal UI

Status: accepted. The first usable version; extended by the [editor](0017-terminal-editor.md),
[tabs](0019-terminal-tabs.md) and [splits](0020-terminal-splits.md), which apply where they
differ.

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
6. Deleting moves the file to the trash, asking only for folders (see 0039), keeping its
   folder and never overwriting an earlier trashed file.
7. Search filters notes by identifier substring or full text, where the last
   word may be a prefix. An empty query shows every note.
8. Every action works from the keyboard and is listed on screen.
9. Wherever text can be typed, the terminal cursor is visible at its place, and
   the view scrolls to keep it on screen. It is a bar while typing and a block in
   the other Vim modes.
10. With 16 colours the app uses those that the terminal names, over its own background,
    and with `NO_COLOR` none. What is selected is then inverted, a field and the open note
    underlined, and a word says that a task is overdue.

## What is sent

- Only the cells that changed since the last frame are sent, and nothing if none did. FTXUI
  writes whole frames, which `frames.h` compares before they leave.
- Terminals do not agree on how wide some characters are, so a row with wide or joined ones is
  sent whole when anything in it changes.
- Everything is sent again when the terminal changes its size, and with `Ctrl+L`, as another
  program may have written over it.

## Folders and managing notes

The list follows [spec 0016](0016-folders.md), over the same operations.

| Keys in the list | Action |
| --- | --- |
| `Enter`, a click | Folds or unfolds a folder |
| Left, right | Fold, or go to the folder around; unfold, or go inside |
| `n`, `f` | New note or folder; starts inside the selected folder |
| `r`, `F2` | Rename; `/` moves. `F2` works while editing too |
| `c` | Copy the note, as *Duplicate* does on the desktop |
| `d`, `Delete` | Trash, asking first; an empty folder is just removed |

- Selecting a folder leaves the note on the right as it was. That note is marked
  in the list.
- Dragging a note or folder onto a folder moves it there, onto a note into the
  folder of that note, and below the last row out of all folders. The folder that
  would receive it is highlighted. Any key cancels.
- Search results are [a flat list with the lines found](0022-finder.md#the-list-of-notes).
- A note opened by a link, or just created, unfolds the folders around it. What
  is folded is forgotten on quitting, as on the desktop.
- After trashing, the next note is selected.
- Unsaved text is saved before anything is moved, because links are rewritten on
  disk. A refused name keeps the prompt open and says why.
