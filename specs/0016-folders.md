# 0016: Folders

Status: accepted

## Scope

Folders are directories below the notes directory. They already appear when a
note is created inside them; here they can also be made and removed by
themselves, and shown in the system's file manager. Renaming, moving and
trashing a folder with its notes are not included.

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

## File manager

- *Open Containing Folder* (`Alt+Shift+R`) shows a note selected in the file
  manager. It is in the File menu, the palette and the menus of sidebar notes,
  tabs and the text.
- *Open Folder* shows a folder, and *Open Notes Folder*, in the menu of the empty
  sidebar, the whole directory.
- The file manager is asked over D-Bus (`org.freedesktop.FileManager1`). Without
  one, the system opens the folder. A failure is shown in the status bar.

The desktop app runs in a container, where notes have another path and there is
no file manager. `make gui` passes the real directory in `MANDUA_HOST_NOTES`,
which *Copy Path* uses as well, and an address in `MANDUA_SESSION_BUS`. That
address is an `xdg-dbus-proxy` that lets through two calls, `ShowItems` and
`ShowFolders`, and nothing else of the desktop session. Without that program on
the host, only this feature is missing.

## Agents

`create_folder` and `remove_folder` do the same over MCP, and `list_notes`
reports `empty_folders`. Opening windows is not offered to agents.

## Acceptance criteria

- Core tests cover listing, creating and removing folders, and refusals.
- The GUI test creates and removes a folder with the mouse, and checks what the
  file manager is asked for, with real and container paths.
