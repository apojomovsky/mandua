# 0019: Terminal tabs, session, theme and settings

Status: accepted

## Tabs

Tabs follow the desktop ([spec 0009](0009-desktop-workbench.md)):

- Selecting a note in the list shows it in the preview tab, in italics, which the
  next one reuses. `Enter`, a double click, quick open, creating a note or typing
  in it keeps the tab.
- A note is open in at most one tab. Each tab keeps its place and undo history.
- Leaving a tab saves its note, and so does closing it. One that cannot be saved
  stays.

| Keys | Action |
| --- | --- |
| `Tab`, `Shift+Tab` in the list; `Alt` + right, left; `Ctrl+PageDown`, `Ctrl+PageUp` | Next, previous tab |
| `Alt+1` … `Alt+9` | Show that tab |
| `Alt+Shift+Right`, `Alt+Shift+Left`, `Ctrl+Shift+PageDown`, `Ctrl+Shift+PageUp` | Move the tab, up to the ends |
| `Ctrl+W`, or `w` in the list | Close the tab, as `:q` does |
| `t` in the list | Reopen the last closed tab |
| Click, middle click, click on `×` | Show, close, close the shown tab |

- When not all tabs fit, those around the shown one do; `‹` and `›` tell that
  there are more.
- Dragging moves tabs; see [terminal splits](0020-terminal-splits.md).

## Session

- Kept tabs open again at the next start, in the list, with the last note shown.
  A preview is only remembered when it is the only tab, and is a preview again.
- The desktop uses the same file, panes included.

## Theme

The theme and accent of the settings apply, with the colours of the desktop,
background included, so that both themes read well in any terminal. *System* is dark here
([0009](0009-desktop-workbench.md#light-or-dark)).

## Sidebar

`Ctrl+B`, or `b` in the list, hides the list while a note is edited. It comes
back for choosing notes.

## Settings

`,` in the list, or *Settings* in the palette, opens them. Arrows choose and
change, `Enter` changes too, a click changes, and `Esc` closes. Changes apply at
once and are shared with the desktop; the ones only it uses, such as fonts, are
not listed. Before a change the file is read again, so that what the other app
stored stays.

## Acceptance criteria

Tests open, switch, close and restore tabs, read the session file of the
desktop, and change every setting.
