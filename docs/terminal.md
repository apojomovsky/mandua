# Terminal app

Open it with `mandua`, or `mandua ~/other` for another folder. How notes are written is in
[Writing](writing.md). The keys in the list of notes:

| Key | Action |
| --- | --- |
| `↑` `↓` or `k` `j` | Select a note or folder |
| `Enter` | Edit the selected note, or fold the folder |
| `←` `→` | Fold and unfold folders |
| `Ctrl+P` | Open or create a note by some letters of its name |
| `Alt+M`, `F10` | Open the menus, which have every command |
| `F1`, `Ctrl+Shift+P` | Find any command; also `>` in the list, or as the first letter after `Ctrl+P` |
| `n`, `Ctrl+N` | New note |
| `f` | New folder |
| `o` | Choose the order: by name or by last change |
| `r`, `F2` | Rename; `/` in the name moves it to another folder |
| `M` | Move the note to a folder, found by some letters or new; `u` right after moves it back |
| `Space` | Mark the note, or not; `M` and `d` then act on all the marked ones, and `Esc` leaves none |
| `c` | Copy the note |
| `/` | Search all notes; `Enter` opens the one selected where it was found, `Esc` goes back to the folders |
| `d` | Move a note or folder to the trash; only a folder asks first |
| `u` | Restore what was last moved to the trash; again, the one before |
| `D`, `Alt+Delete` | [The trash](files.md#the-trash) |
| `p`, `Alt+P` | Show the note formatted; `PageUp`/`PageDown` scroll either way |
| `z` | Show the diagrams and wide tables of the note whole, one at a time; the arrows move around |
| `l` | List the links to and from the note |
| `F12`, `Ctrl+]` | In the editor, follow the link at the cursor |
| `Alt+←`, `Alt+→` | Back to the place you came from, as after a link or a search, and forward again; closed notes open again |
| `g`, `Ctrl+G` | [*Tasks*](writing.md#tasks-and-lists): your lists, and what is due |
| `Alt+Home` | *Home*: what is due, and the last notes |
| `Alt+N` | New task, from anywhere |
| `,` | Settings: language, Vim mode, theme, accent colour and more |
| `Tab`, `Shift+Tab` | Next and previous tab; `Ctrl+PageDown`, `Ctrl+PageUp` or `Alt` with `1` to `9` while editing |
| `Alt+Shift` with `→` `←` | Move the tab; also `Ctrl+Shift+PageDown` and `PageUp` |
| `w`, `Ctrl+W` | Close the tab |
| `t` | Reopen the last closed tab |
| `b`, `Ctrl+B` | Hide the list while editing, or show it |
| `Ctrl+\` | Split: move the tab to a new pane on the right |
| `F6`, `Shift+F6` | Next and previous pane |
| `v`, `Alt+V` | Show the formatted note, with its diagrams, beside its source |
| `m` | Turn mouse support off, or on again |
| `s` | Sync now |
| `Ctrl+L` | Draw the screen again, if another program wrote over it |
| `Ctrl+S` | Save |
| `Esc` | Save and stop editing; press it again to return to the list |
| `i`, `Enter` | Edit again after `Esc` |
| `:` | A command as in [Vim](writing.md#vim-mode), such as `:e name`, `:vs`, `:preview` or `:q` |
| `q`, `Ctrl+Q` | Save and quit; `Ctrl+C` too, from the list |

It follows the 16 colours of terminals that have no more, and uses none if `NO_COLOR` is set.

While editing, notes look formatted as on the desktop: symbols show only on the
line you are on, and long lines wrap.

| Key | Action |
| --- | --- |
| `Ctrl+F` | Find in the note |
| `Alt+H` | Replace in the note; `Tab` changes field, `Enter` replaces one and `Alt+A` all |
| `Ctrl+T` | Format: titles, bold, lists, checklists, tables, ticking a task and more |
| `Ctrl+E` | Set or remove the date of a task |
| `Ctrl+Z`, `Ctrl+Y` | Undo, redo |
| `Shift` with arrows, `Ctrl+A` | Select, unless Vim mode is on |
| `Ctrl+C`, `Ctrl+X`, `Ctrl+V` | Copy, cut, paste what the app copied |
| `Tab`, `Shift+Tab` | Move an item of a list in or out; elsewhere, indent or unindent |
| `[[` | Pick a note to link to |

In *Home* and *Tasks*:

| Key | Action |
| --- | --- |
| `↑` `↓` or `k` `j` | Select a row |
| `←` `→` or `h` `l` | In *Tasks*, the list before or after |
| `Space` | Tick a task, or untick it |
| `Enter` | [Open the task](writing.md#a-task-open), or show the next days |
| `o` | Open the note of the task |
| `Ctrl+E` | Change its date |
| `m` | Move it to another list |
| `Delete` | Delete it, with what is below it |
| `a` | Add a task |
| `f` | New list |
| `r`, `d` | Rename the list, or move it to the trash |
| `u`, `Ctrl+Z` | Undo the last change made there, or bring back the list just deleted |
| `Esc` | To the notes |

`Alt+P` also goes from editing to reading the note, and back. Some terminals keep `F10` or
the `Ctrl` keys with `PageUp` and `PageDown` for their own menus and tabs; the others here
always work.

With the mouse, click a note to open it, a checkbox to tick it, a date to change it, and the text to edit
there. Drag a note or folder onto a folder of the list to move it. Drag a tab or a note to
a side of a pane to split it, and the line between panes to resize them. In the text, drag
or double-click to select, `Ctrl`+click a link to follow it, and scroll with the wheel.
Hold `Shift` to select with the terminal instead, or press `m` in the list to turn the
mouse off. Inside tmux this needs `set -g mouse on`.

*Insert File*, among the commands, adds a file to the note. Paste from other programs
with your terminal's own shortcut. Notes are saved
after a pause in typing, and when you leave them or quit. See the
[terminal editor specification](../specs/0017-terminal-editor.md).

## Ctrl+Shift+P in a terminal

Most terminals send the same for `Ctrl+P` and `Ctrl+Shift+P`, so use `F1` there. In kitty it
works once kitty does not take it for its own shortcuts. Add this to `kitty.conf`:

    map ctrl+shift+p
