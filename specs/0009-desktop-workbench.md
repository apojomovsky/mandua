# Desktop workbench

Extends the [first desktop slice](0005-desktop-ui.md). Where the two differ,
this one applies. Behaviour and shortcuts follow VS Code.

## Tabs and panes

- A single click or arrowing in the sidebar shows the note in the preview tab,
  whose title is italic and which the next preview reuses. A double click,
  `Enter`, quick open, creating or editing a note keeps the tab.
- A note is open in at most one tab; opening it again shows that tab.
- Tabs can be dragged to reorder, or to an edge of the editor area to split it.
  Pane dividers and the sidebar edge can be dragged.
- Closing a tab saves it. A tab whose text cannot be saved stays open.
- Open tabs are restored at the next start.

## Commands

Every command appears in the menu bar or the command palette, both built from
one table. Context menus exist for the editor, sidebar notes, folders, the empty
sidebar and tabs.

| Keys | Command |
| --- | --- |
| `Ctrl+P` / `Ctrl+Shift+P` | Quick open / command palette |
| `Ctrl+N` | New note |
| `Ctrl+W` | Close tab |
| `Ctrl+K` `Ctrl+W` | Close all tabs |
| `Ctrl+Shift+T` | Reopen closed tab |
| `Ctrl+Tab`, `Ctrl+PageDown` (with `Shift`, `PageUp`) | Next (previous) tab |
| `Alt+1` … `Alt+9` | Show that tab |
| `Ctrl+\` | Split right |
| `Ctrl+F` | Find in note; `Enter`, `Shift+Enter`, `Esc` |
| `Ctrl+Shift+F` | Search all notes |
| `Ctrl+Shift+E` | Focus the sidebar |
| `Ctrl+B` | Show or hide the sidebar |
| `F2` | Rename the note |
| `Ctrl+=`, `Ctrl+-`, `Ctrl+0` | Zoom in, out, reset |
| `Ctrl+,` | Settings |
| `Ctrl+S`, `Ctrl+Q` | Save, quit |

## Settings

Changes apply immediately and persist: theme (dark, light), accent colour, zoom,
editor font and size, column width, line numbers, word wrap, tab width, autosave
delay and Vim mode. Zoom scales the interface and the text together.

## Renaming

A name follows the rules for new notes and may move the note to another folder.
An existing note is never replaced. The MCP server offers the same operation.

## Not included

Replace, synced scrolling, the same note in two panes, custom key bindings and
custom themes.

## Acceptance criteria

- Core tests cover renaming and settings persistence.
- The GUI test drives tabs, shortcuts, zoom, settings and renaming on real files.
