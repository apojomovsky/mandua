# 0017: Terminal editor

Status: accepted

## Scope

The terminal app writes as comfortably as the desktop one: the same live
preview, formatting, undo, autosave and note names, worked out by the same core.
It replaces the text field of the terminal library. Fonts, zoom and images
belong to the terminal, and are left out.

## Display

- Long lines wrap between words, and list items continue under their text.
  `wrap=off` in the settings scrolls sideways instead. Line numbers and the tab
  width follow the settings too.
- Live preview follows [spec 0015](0015-live-editing.md): symbols show only on
  the lines being edited, and bullets, checkboxes, quotes and rules are drawn.
  Headings are bold and coloured, since a terminal has one size of text.
- Diagrams and [tables](0034-tables.md) are drawn in place of their lines, with the rules for pictures of that
  spec. With the cursor inside, the lines show with the drawing below, which
  follows each key. `Ctrl`+click on a diagram shows it whole, as `z` does. One
  that is too wide is cut and says so.
- Tabs keep their width, and control characters appear as a dot. Neither is
  changed in the file, and nothing in a note reaches the terminal as a command.
- The status line shows whether the note is saved, its words and the position.
- `PageUp` and `PageDown` scroll the note beside the list as well.

## Editing

| Keys | Action |
| --- | --- |
| Arrows, `Home`, `End`, `PageUp`, `PageDown` | Move; up and down go by rows on screen |
| `Ctrl` + left, right, `Home`, `End` | Move by word, or to either end of the note |
| `Shift` with those | Select |
| `Ctrl+A` | Select everything |
| `Ctrl+C`, `Ctrl+X`, `Ctrl+V` | Copy, cut, paste what the app copied |
| `Ctrl+Z`, `Ctrl+Y` | Undo, redo |
| `Tab`, `Shift+Tab` | Move an item of a list in or out; elsewhere, indent or unindent |
| `Ctrl+F` | Find in the note; `Enter` and the arrows go on, `Esc` stops |
| `Ctrl+T` | Format: one more key picks what to apply, or ticks a task |
| `[[` | Offers note names |

- Typing undoes word by word. A stay in Vim's Insert mode, a paste and a format
  are one step each.
- `Enter` continues lists and quotes. Pasting through the terminal inserts the
  text as it is, and in the list it does nothing.
- With Vim keys on, its modes decide what plain keys do. `Ctrl+A` and selecting
  with `Shift` are left out there.
- `Esc` drops the selection if there is one. Otherwise it saves and stops
  editing, with the cursor still in the note to move, select, find and copy.
  There plain keys type nothing, and `i` or `Enter` goes on editing. A second
  `Esc` returns to the list. The status line names the mode, `EDIT` or
  `NAVIGATE`, and the cursor is a bar or a block.
- A read-only note is only navigated, so one `Esc` leaves it.
- `Ctrl+C` quits from the list, but not while editing.

## Mouse

| Action | Effect |
| --- | --- |
| Click a note in the list | Opens it; while editing, the new note is edited too |
| Double-click it | Edits it |
| Click a checkbox | Ticks or unticks it, without moving the cursor |
| Click in the note | Edits it there, or moves the cursor while navigating |
| Drag, double-click in the note | Selects the text, or a word |
| `Ctrl` + click a link | Follows it |
| Click a link or a row in the formatted view or the links | Follows it |
| Click a format, or an offered note name | Applies it |
| Wheel | Scrolls what is under the pointer |

- Scrolling moves neither the cursor nor the chosen note; the next key brings
  them back into view.
- Lines keep their shape while a button is down, as on the desktop.
- With Vim keys on, dragging selects as in Visual mode.
- A tick is one undo step while editing, and is saved at once otherwise.
- Following a link while reading goes on reading.
- An app that takes the mouse keeps the terminal from selecting text, except
  with `Shift` held. `m` in the list gives the mouse back to the terminal; the
  choice is stored as `mouse` in the settings.

## Saving

A note is saved after the pause set for the desktop, besides when leaving it. In every app,
writing without a pause puts that off for 5 seconds at most, or the pause if it is longer.
Notes that are not text open read-only, as on the desktop.

## Acceptance criteria

Every point above has a test that draws the screen or reads the file.
