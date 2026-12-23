# 0020: Terminal splits, side preview and inserting files

Status: accepted

Extends the [terminal tabs](0019-terminal-tabs.md).

## Panes

- Panes work as on the desktop ([spec 0009](0009-desktop-workbench.md)): each has
  its own tabs, a note has at most one tab, a pane closes with its last tab and
  its neighbour takes the space. New tabs open in the focused pane, the only one
  that marks its tab with the accent colour.
- *Split Right* (`Ctrl+\`) and *Split Down* move the shown tab into a new pane.
- `F6` and `Shift+F6` go to the next and previous pane; `F6` does on the desktop
  too. So does a click, which also acts on what is under it.
- Going to another pane saves the note, as leaving a tab does.
- Dragging a tab or a note of the list over a pane shades where it would land, by
  the rules of the desktop: a side splits, the middle and the tabs join. Dragging
  a tab along the tabs moves it. Nothing is shaded where a drop has no effect.
- Dragging the line between panes moves it, and a double click centres it.
- A pane has at least 12 columns and 6 rows. Where two do not fit, such as after
  the terminal shrinks, only the focused one shows; the arrangement is kept.
- Notes of the list open when the button is released, so that dragging one does
  not replace the preview tab.

The arrangement is kept in the session file shared with the desktop.

## Preview to the side

- *Preview to the Side* (`Alt+V`, or `v` in the list) shows the rendered note
  beside its source, or below it in a narrow pane. It follows typing.
- It keeps to the part of the note that shows in the editor, or around the cursor.
- Links and checkboxes in it work as in the full preview.

## Inserting files

- *Insert File* lists a folder: typing filters, `Enter` opens a folder or inserts
  a file, `Backspace` with nothing typed goes to the folder around. A typed or
  pasted path goes there. Hidden files show once a `.` is typed.
- It starts in the folder used last, or the first one of `FILES`.
- Files are stored as in [spec 0013](0013-attachments.md), and the link goes where
  the cursor is.
- `make tui` sees the folders in `FILES`, read-only, as `make gui` does.

## Acceptance criteria

Tests split by key and by dragging, move between panes, resize and close them,
restore the arrangement, follow a side preview while typing, and insert files.
