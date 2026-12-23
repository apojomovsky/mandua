# 0017: Terminal editor

Status: accepted

## Scope

The terminal app writes as comfortably as the desktop one: the same live
preview, formatting, undo, autosave and note names, worked out by the same core.
It replaces the text field of the terminal library. Fonts, zoom and drawn
pictures belong to the terminal, and are left out.

## Display

- Long lines wrap between words, and list items continue under their text.
  `wrap=off` in the settings scrolls sideways instead. Line numbers and the tab
  width follow the settings too.
- Live preview follows [spec 0015](0015-live-editing.md): symbols show only on
  the lines being edited, and bullets, checkboxes, quotes and rules are drawn.
  Headings are bold and coloured, since a terminal has one size of text.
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
| `Tab`, `Shift+Tab` | Indent, unindent |
| `Ctrl+F` | Find in the note; `Enter` and the arrows go on, `Esc` stops |
| `Ctrl+T` | Format: one more key picks what to apply, or ticks a task |
| `[[` | Offers note names |

- Typing undoes word by word. A stay in Vim's Insert mode, a paste and a format
  are one step each.
- `Enter` continues lists and quotes. Pasting through the terminal inserts the
  text as it is, and in the list it does nothing.
- With Vim keys on, its modes decide what plain keys do. `Ctrl+A` and selecting
  with `Shift` are left out there.
- `Ctrl+C` quits from the list, but not while editing.

## Saving

A note is saved after the pause set for the desktop, besides when leaving it.
Notes that are not text open read-only, as on the desktop.

## Acceptance criteria

Every point above has a test that draws the screen or reads the file.
