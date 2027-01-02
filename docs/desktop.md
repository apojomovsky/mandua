# Desktop app

Open it from the applications menu, or with `mandua gui`. How notes are written is in
[Writing](writing.md).

*Home*, *Notes* and [*Tasks*](writing.md#tasks-and-lists) are at the top of the window. *Notes*
has a sidebar of folders next to tabbed editors in split panes. Drag a tab or a
sidebar note to a side of any pane to split it there, or to the middle to add it to that
pane; the place where it will land is highlighted, and `Esc` cancels. Drag a divider to
resize, or double-click it to make both sides equal. A single click in the sidebar opens a
preview tab (italic) that the next one reuses; editing or double-clicking keeps it.
In the sidebar, the arrows move, `→` opens a folder and `←` closes it. When there is no room
for every tab, scroll over them or use the arrows at their ends.
Right-click the sidebar, a tab or the text for common actions. Open tabs and panes are
restored on the next start, and the window fills the screen again if it did. Shortcuts follow VS Code, and those of the
terminal app work too. Tabs and panes glide to their new place, unless the desktop has its
animations turned off.

Quick Open, the date form and questions close with a click outside, as with `Esc`, and nothing
changes. *Settings* and the forms to connect stay until they are closed.

| Key | Action |
| --- | --- |
| `Ctrl+P` | Find a note by name or text, or create it; `>` lists commands |
| `Ctrl+Shift+P`, `F1` | Find a command by some letters of its name, and run it |
| `Ctrl+N` | New note |
| `F2` | Rename the note; `/` moves it to a folder |
| `F12`, `Ctrl+]`, `Ctrl+click` | Follow the link; a web address opens in the browser |
| `Alt+←`, `Alt+→` | Back to the place you came from, as after a link or a search, and forward again; closed notes open again |
| `Ctrl+T`, then a letter | Format: titles, bold, lists, checklists, tables, ticking a task and more. The letters are shown below |
| `Tab`, `Shift+Tab` | In a list, move an item in or out, with what is below it; outside the text, go to the next or previous part of the window |
| `Shift+F10` or the menu key | Menu of the selected note, folder or task |
| `Ctrl+E` | Set or remove the [date of a task](writing.md#tasks-with-a-date) |
| `Alt+Home` | *Home* |
| `Ctrl+G` | [*Tasks*](writing.md#tasks-and-lists); again, back to the notes |
| `Alt+N` | New task, from anywhere |
| `Ctrl+Shift+B` | Show or hide backlinks |
| `Alt+P` | Switch between the source and the formatted note |
| `Alt+V`, `Ctrl+K V` | Show the formatted note beside the source |
| `Ctrl+F` | Find in the note; `Enter` next, `Shift+Enter` previous |
| `Ctrl+H` | Replace in the note: one match, or all of them at once, which one `Ctrl+Z` undoes |
| `Ctrl+Shift+F` | Search all notes; `Enter` opens the first result where it was found |
| `Ctrl+W`, `Ctrl+Shift+W` | Close this tab; `Ctrl+K Ctrl+W` closes all |
| `Ctrl+Shift+T` | Reopen a closed tab |
| `Ctrl+PageDown`, `Ctrl+PageUp` | Next and previous tab; also `Ctrl+Tab`, `Ctrl+Shift+Tab`, and `Alt+1` to `9` |
| `Ctrl+Shift+PageDown`, `Ctrl+Shift+PageUp` | Move the tab to the right or left; also `Alt+Shift` with the arrows |
| `Ctrl+Shift+C`, `Ctrl+Shift+V` | Copy and paste, as in a terminal; also without `Shift` |
| `Ctrl+\` | Split to the right |
| `Ctrl+B` | Show or hide the sidebar |
| `Ctrl+=`, `Ctrl+-`, `Ctrl+0`, `Ctrl+scroll` | Zoom the whole window in, out or reset |
| `Ctrl+S` | Save now (edits are also saved automatically) |
| `Ctrl+Shift+E` | Go to the sidebar |
| `Ctrl+Shift+D` | Move the open note to the trash; *Undo* at the bottom brings it back |
| `Alt+Delete` | [The trash](files.md#the-trash) |
| `Ctrl+,` | Settings |
| `Esc` | Leave search, back to the folders as they were, leave find, or dismiss a notice |
| `Ctrl+Q` | Save and quit |

*Export to PDF* in the File menu [makes a file to share](writing.md#exporting-to-pdf).

The row at the top has the menus, the three places, and buttons to show the sidebar and the
backlinks. It is the title bar too: drag it to move the window. With *System title bar* in the
settings, or with `GTK_CSD=0`, the desktop adds its own. The buttons at the end of the tabs show the note formatted, or beside its text. The
foot of the sidebar tells about the connection, and synchronizes when clicked; *Settings* and
the trash are beside it.

*New Folder* and *New Note* are the buttons beside the search, and are also in the sidebar menus. An empty folder can
be removed from its menu; it is not synchronized until it holds a note. Drag notes and
folders onto a folder to move them, or below the last row to take them out; `F2` renames the
selected folder. `Ctrl` or `Shift` with a click chooses several notes, to drag, move or delete them
together. *Move to Folder...*, in their menu, finds the folder by its name or makes a new one, and
*Undo* takes them back. Links to the moved notes are updated. Folders stay folded as you left them, and
*Collapse All Folders*, in the menu of any folder, folds them all. *Move to Trash* moves a folder with
everything in it to [the trash](files.md#the-trash), after asking. *Sort Notes...*, the button beside
the search or `o` in the list, puts notes and folders by name or by last change. *Open Containing Folder* (`Alt+Shift+R`) shows a note in your file manager. See the [folders specification](../specs/0016-folders.md). *About Mandu'a* in
the Help menu shows the build and the library versions.

In *Home* and *Tasks*, the arrows move, `Space` ticks, `Enter` [opens the task](writing.md#a-task-open) and `Ctrl+Enter` its note, `Ctrl+E` changes the
date, `M` moves a task to a list, `Delete` deletes it, `Ctrl+Z` undoes and `Esc` goes back to the notes. `←` and `→` go
through the lists, and the other letters are [those of the terminal app](terminal.md).

Settings are kept with the notes, in `.mandua/settings`; a new folder starts with those of
your main one. They cover the language, opening on *Home*, Vim mode, the theme (that of your system, light or dark), accent colour, zoom, title bar, editor font
and size, column width, live preview, formatting bar, line numbers, word wrap, tab width,
autosave delay, automatic sync, [running with the window closed and starting when you log in](sync.md#while-you-work), and [reminders](writing.md#reminders). *Sync Now* is in the Devices menu and the command palette.

Not available yet: custom shortcuts, and opening one note in two panes.
See the [workbench specification](../specs/0009-desktop-workbench.md).
