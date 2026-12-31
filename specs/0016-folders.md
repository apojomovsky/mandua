# 0016: Folders

Status: accepted

## Scope

Folders are directories below the notes directory. They already appear when a
note is created inside them; here they can also be made and removed by
themselves, moved or trashed with everything in them, and shown in the system's
file manager.

## Empty folders

- The sidebar shows folders holding nothing, besides those holding notes. Hidden
  files do not count. A folder with only other files, such as `assets`, stays
  out of the way. Search results show only folders with matches.
- *New Folder* is in the File menu, the palette, the menu of the empty sidebar
  and a button beside `+`. *New Folder Here* is in the menu of a folder. `/`
  separates nested folders.
- A name follows the rules for notes, and an existing folder is refused.
- *Remove Empty Folder*, in the menu of an empty folder, and `Delete` remove it
  without asking, as nothing is lost. A folder that holds anything, hidden files
  included, is refused.
- Synchronization transfers files only, so an empty folder stays on its device.

## Moving and trashing

- *Rename Folder*, in the menu of a folder, and `F2` while one is selected in the
  sidebar take a new name; `/` moves it into another folder, as for notes.
- *Move to Folder...*, in the menu of a note, the File menu and the palette, asks for the folder
  by some letters of its path. A path that does not exist is offered as a new folder, and *No
  folder* takes the note out. In the terminal it is `M`.
- On the desktop several notes can be chosen in the sidebar: `Ctrl` and a click adds or takes out
  one, and `Shift` with a click or an arrow takes all up to it. Moving, dragging and `Delete` act on
  all of them. Either all move or, if one cannot, none does.
- In the terminal `Space` marks the note under the cursor and goes down one. The foot says how many
  are marked, `M` and `Delete` act on them, and `Esc` leaves none marked.
- On the phone *Select*, first in the menu of a note, marks it. From then on a tap marks or unmarks,
  the bar says how many, and below are *Move to Folder...* and *Move to Trash*. Going back leaves
  none marked.
- Only notes are marked, not folders. One that goes out of sight, as in a folder that is folded, is
  no longer marked: nothing moves without being seen.
- Several notes go to the trash together, all or none, and one *Undo* brings all back.
- What moved that way can go back, links included, with one *Undo*, until something else is told.
- `F2` selects only the name, not the folders before it.
- While dragging, the list scrolls near its edges, and a folded folder unfolds after a moment.
- After `Delete` the next row is selected and the list keeps the keyboard.
- Dragging a note or folder onto a folder of the sidebar moves it there. Dropping
  on a note means the folder of that note, and below the last row, no folder. The
  folder that would receive it is highlighted with its contents. `Esc` cancels.
  Nothing is highlighted where a drop has no effect, such as a folder dropped
  inside itself.
- Everything in a folder moves with it, files that are not notes included. Wiki
  links that would stop meaning the same note and links to `assets` are
  rewritten, as when renaming a note. Open notes stay open, saved first.
- A folder never replaces or joins another: a taken name is refused.
- *Move to Trash*, in the menu of a folder that is not empty, and `Delete` ask
  first, telling how many notes it holds. The folder goes to `.trash` with its
  structure, and its open notes are closed.
- The `assets` folder of the notes directory can be neither moved nor trashed,
  because links to attachments lead there.
- Other devices see the notes move one by one, since synchronization knows files
  only. Emptied folders stay on those devices.

## Restoring

- *Restore Last Trashed* puts back the note or folder last moved to the trash on this
  device, by any app, command or agent. Again, it restores the one before, up to 50.
- It goes where it was, creating the folders around it. If something has that name now, it
  gets a number, as in the trash; nothing is replaced.
- What is no longer in the trash is skipped. What another device deleted is not included, as
  that device can restore it for all.
- Until 0039, `.mandua/trashed` said what was where: the place in the trash, a tab and the path, which
  ends in `/` for a folder, the latest first. Without it the trash is still there.
- The phone also offers *Undo* right after moving something to the trash.

## File manager

- *Open Containing Folder* (`Alt+Shift+R`) shows a note selected in the file
  manager. It is in the File menu, the palette and the menus of sidebar notes,
  tabs and the text.
- *Open Folder* shows a folder, and *Open Notes Folder*, in the menu of the empty
  sidebar, the whole directory.
- The file manager is asked over D-Bus (`org.freedesktop.FileManager1`). Without
  one, the system opens the folder. A failure is shown in the status bar.

From the source the desktop app runs in a container, where notes have another path and
there is no file manager. `make gui` passes the real directory in `MANDUA_HOST_NOTES`,
which *Copy Path* uses as well, and an address in `MANDUA_SESSION_BUS`. That
address is an `xdg-dbus-proxy` that lets through two calls, `ShowItems` and
`ShowFolders`, and nothing else of the desktop session. Without that program on
the host, only this feature is missing.

## Other apps

The [terminal](0004-terminal-ui.md) and [Android](0028-android-app.md) apps do the same,
except for the file manager.

## Folding

- Each device remembers which folders are folded, in `.mandua/folded`, shared by the apps
  of a computer. It is not synchronized, and losing it only unfolds them.
- Creating, moving or restoring something unfolds the folders around it, and no others.
- *Collapse All Folders* folds every one, also those inside others. It is in the View
  menu, the palette and the menu of a folder; in the phone, in the last one. It has no
  key, as it is seldom needed.

## Agents

`create_folder`, `remove_folder`, `rename_folder`, `move_notes`, `trash_folder` and `restore_trashed` do
the same over MCP, and `list_notes` reports `empty_folders`. Opening windows is not offered to agents.

## Acceptance criteria

- Core tests cover listing, creating, removing, moving and trashing folders, the
  links that change, and refusals.
- A GUI test moves three notes to a folder that was out of sight, by the command and by
  dragging, with their links, undoes both, and deletes two neighbours with `Delete` twice.
- The GUI tests create, remove, rename, drag and trash folders, and check what the
  file manager is asked for, with real and container paths.
