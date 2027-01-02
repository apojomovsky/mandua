# 0009: Desktop workbench

Status: accepted

Extends the [first desktop slice](0005-desktop-ui.md). Where the two differ,
this one applies. Behaviour and shortcuts follow VS Code.

## Tabs and panes

- A single click or arrowing in the sidebar shows the note in the preview tab,
  whose title is italic and which the next preview in that pane reuses. A double click,
  `Enter`, quick open, creating or editing a note keeps the tab.
- A note is open in at most one tab; opening it again shows that tab.
- Tabs can be dragged to reorder, to another pane, or to a side of any pane to
  split it. See [Splitting with the mouse](#splitting-with-the-mouse).
- Closing a tab saves it. A tab whose text cannot be saved stays open.
- While a note cannot be saved, the foot of the window names it and says why in plain words, whatever
  else happens, and it is tried again every few seconds. The terminal app and the phone do the same.
- Open tabs and panes, with their sizes, are restored at the next start.

## Splitting with the mouse

- Dragging a tab or a sidebar note over a pane highlights where it would land.
  Within 30% of a side it splits the pane there, side by side for left and right
  and stacked for top and bottom; the nearest side wins. In the middle it joins
  the pane, and over the tabs it goes before the tab under the pointer. In the
  sidebar it moves the file instead; see [folders](0016-folders.md).
- Panes split freely inside other panes. The new pane takes half of the space.
- Nothing is highlighted or changed where a drop has no effect: the pane a tab
  is already in, or a side of a pane whose only tab is the dragged one.
- A dropped note keeps its tab and gets the focus. A note that is already open
  moves, because a note has at most one tab. `Esc` cancels the drag.
- Sidebar notes open when the button is released, so dragging one does not
  replace the preview first.
- Dividers can be dragged; a double click makes both sides equal. Panes keep
  their proportions when the window changes size.
- A pane closes with its last tab and its neighbour takes the space. Only the
  focused pane marks its tab with the accent colour, and new tabs open there.

## Scrolling

- The editor, the formatted view, the lists and the settings scroll by pixels, so
  a line may be cut at the top or bottom.
- A step of a mouse wheel glides to its place in an eighth of a second, slowing
  down; more steps meanwhile add up. A touchpad already sends small movements,
  which are followed directly. So is the scroll bar.
- `PageUp`, `PageDown`, `Home`, `End` and the arrows glide in the formatted view.
  In the editor they move the cursor, which is brought into view at once, on a
  whole line.
- Nothing glides when the desktop has animations turned off.

## Session file

`.mandua/session` holds one note identifier per line in tab order, followed by
the shown one again. Lines starting with `.`, which no identifier does, describe
splits: `.columns N` or `.rows N` is followed by its two parts, the first taking
`N` thousandths; `.tabs` starts a pane; `.focused ID` ends the file. A file
without them is a single pane, as written by earlier versions. A damaged file
restores its notes in one pane.

## Commands

Every command appears in the menu bar or the command palette, both built from one table;
the other apps share its names, see [spec 0018](0018-commands.md). Context menus exist for
the editor, sidebar notes, folders, the empty sidebar and tabs.

| Keys | Command |
| --- | --- |
| `Ctrl+P` / `Ctrl+Shift+P` | Quick open / command palette |
| `Ctrl+N` | New note |
| `Ctrl+W`, `Ctrl+Shift+W` | Close tab |
| `Ctrl+K` `Ctrl+W` | Close all tabs |
| `Ctrl+Shift+T` | Reopen closed tab |
| `Ctrl+PageDown`, `Ctrl+Tab` (`Ctrl+PageUp`, `Ctrl+Shift+Tab`) | Next (previous) tab |
| `Ctrl+Shift+PageDown`, `Ctrl+Shift+PageUp` | Move the tab right, left, up to the ends |
| `Ctrl+Shift+C`, `Ctrl+Shift+V` | Copy, paste, for hands used to terminals |
| `Alt+Left`, `Alt+Right` | [Back, forward](0047-back-and-forward.md) |
| `Alt+P` | Preview |
| `Alt+1` … `Alt+9` | Show that tab |
| `Ctrl+\` | Split right |
| `F6` | Focus the next pane |
| `Ctrl+F` | Find in note; `Enter`, `Shift+Enter`, `Esc` |
| `Ctrl+H` | Replace in note; `Tab` changes field, `Enter` replaces one and `Ctrl+Enter` all |
| `Ctrl+Shift+F` | Search all notes |
| `Ctrl+Shift+E` | Focus the sidebar |
| `Ctrl+B` | Show or hide the sidebar |
| `F2` | Rename the note |
| `Ctrl+=`, `Ctrl+-`, `Ctrl+0`, `Ctrl+scroll` | Zoom in, out, reset |
| `Ctrl+,` | Settings |
| `Ctrl+S`, `Ctrl+Q` | Save, quit |

## Mouse pointer

It tells what a click would do before it is done:

| Pointer | Where |
| --- | --- |
| Hand | Checkboxes, buttons, choices, links of the formatted note, and what the status bar opens |
| Hand, while `Ctrl` is held | Links to notes and diagrams in the editor, which that opens |
| Arrow | Pictures in the editor, lists, tabs and menus |
| Bar | Text |
| Double arrow | Borders that can be moved |

It follows `Ctrl` without moving the mouse. A checkbox of a note that may not change, or with
live preview off, is text.

## Keyboard in the window

Outside the text, `Tab` and `Shift+Tab` go through what does something: the search, the list, the
connection, the tabs and the note. What only holds or separates other things is no stop, and every
stop shows that it has the keys. `Enter` or `Space` in the connection does what a click does, and the
arrows change of tab. `Shift+F10` or the menu key opens the menu of the selected row, below it.

A window test goes round with `Tab`, and opens the menus of a note and of a task with the keyboard.

## Keyboard in dialogs

`Tab` and the arrows go only through what can be pressed, chosen or written in. The texts of a
question, and codes that are there to be copied with their button, are not stops.

## Settings

They are in sections, listed at the left: Appearance, Editor, Notes, Devices, Reminders (only on
Linux for now) and PDF. One shows at a time, and the window keeps its size from one to another. It
opens on the list, where the arrows, `Home` and `End` choose; `Tab`, `Enter` or the right arrow goes
to what is in the section. Nothing scrolls unless the screen is low or the zoom high.

Changes apply immediately and persist: theme (system, light, dark), accent colour, zoom,
editor font and size, column width, live preview, formatting bar, line numbers, word
wrap, tab width, autosave delay, automatic sync and Vim mode. Zoom goes in round steps from
70% to 220% and scales the whole
interface together: text, menus, dialogs, tabs and panels. `Ctrl+scroll` does the
same anywhere in the window.

## Renaming

A name follows the rules for new notes and may move the note to another folder.
An existing note is never replaced. The MCP server offers the same operation.

## Light or dark

Until somebody chooses, the app is light or dark as the system is, on Linux, Windows and
Android, from the first window on and also when the system changes. *Light* and *Dark* stay,
whatever the system has, and *Toggle Light Theme* chooses one of them.

- Linux tells through the settings portal of the desktop, which GNOME and KDE have. The app
  waits 300 ms for it at most. Windows is asked when the window comes to the front and every
  ten seconds; Android tells by itself.
- A system that does not say is taken as dark.
- The terminal app is dark until light is chosen, as a terminal does not tell.

A stand-in for the portal checks it on Linux, unit tests on the phone, and pictures on Windows.

## About

*About Mandu'a*, in the Help menu and the palette, shows the author, where it is made,
the version, commit, build type, compiler and system, and the version of every library
in the desktop app. *Copy* puts the same text on the clipboard, for bug reports. A
commit marked as modified was built with changes that are not in it; outside a Git
checkout it is unknown. The line with the heart opens the page of the project, in every app.

## Finding in a note

- A row below the note takes the text, tells which match is selected and how many there are, and has
  buttons for the previous one, the next one and closing. Every match is marked, also while the note
  changes. Capital letters do not matter.
- *Replace in Note...* adds a second row. *Replace* changes the selected match and goes to the next;
  *Replace All* changes them all, and one `Ctrl+Z` brings every byte back. What is written goes in as
  it is.
- Finding from the formatted text shows the source, and closing goes back to it.
- The terminal and the phone do the same. In the terminal it is `Alt+H`, as many terminals send
  `Ctrl+H` for Backspace, and `Alt+A` replaces all, as they do not send `Ctrl+Enter`.

## Logo

The logo is the mark alone, without words or background. `assets/logo-light.svg` is for
light backgrounds; in `assets/logo-dark.svg` a light blue replaces the dark one. The
sidebar header, the empty window and *About* follow the theme, and the README follows
the reader's. The window icon, `assets/icon.svg`, is on a light tile, as docks can have
any colour. The mark is a single stroke with rounded loops, not a traced picture.

## Not included

Synced scrolling, the same note in two panes, custom key bindings and
custom themes.

## Where room is short

- The shown tab is always on the screen; arrows at the ends of the strip tell of others.
- The folder of the notes is in the status bar only if it is not the usual one; the hint of
  the bar always has it.
- The status bar says whether the note is saved: *Saved*, *Saving…* or *Not saved*. They take the
  same width, so nothing beside them moves.
- The status bar leaves out the folder of the notes, then the words, whether the note is saved, and
  then the state of synchronization. A notice is shown whole before any of them.
- What asks for a name says so under the field, and offers nothing for an unchanged name.
- Text has a contrast of at least 4.5 to 1 with what is behind it, in both themes.
- Buttons say what they do, such as *Move to Trash*, instead of *Yes*.

## Acceptance criteria

- Core tests cover renaming, drop zones and the persistence of settings and panes.
- A GUI test replaces one match and all of them, undoes each at once and compares the bytes.
- The GUI test drives tabs, shortcuts, zoom, settings and renaming on real files,
  and splits panes by dragging tabs and notes with the mouse.
