# 0006: MCP server

Status: accepted

`mandua-mcp <notes-directory> [--read-only]` lets agents use a notes directory over the
[Model Context Protocol](https://modelcontextprotocol.io) stdio transport. It
uses the same core as the apps, and `mandua mcp` starts it too. See
[agents on another computer](0023-agents-elsewhere.md) for installing it there,
read-only agents, and what agents are told when notes may be out of date.

## Protocol

- Serves revision `2026-07-28` (per-request `_meta`, `server/discover`) and the
  earlier `initialize` handshake revisions.
- Writes only protocol messages to standard output, one per line.
- Exits when standard input closes. Uses the network only to synchronize a
  folder that was set up for it.

## Tools

| Tool | Interface equivalent |
| --- | --- |
| `list_notes` | Sidebar |
| `find_notes` | Quick open: fuzzy match on names |
| `search_notes` | Search |
| `read_note` | Opening a note |
| `create_note` | New note |
| `update_note` | Editing and saving |
| `append_to_note` | (agents only) |
| `note_links` | Following links and seeing backlinks |
| `rename_note` | Rename or move |
| `move_notes` | Moving one or several notes to a folder |
| `attach_file` | Pasting or inserting a file |
| `read_attachment` | Seeing a picture or file |
| `trash_note` | Move to trash |
| `create_folder` | New folder |
| `remove_folder` | Remove empty folder |
| `rename_folder` | Rename or move a folder |
| `trash_folder` | Move a folder to trash |
| `list_trash` | List what is in the trash |
| `restore_trashed` | Restore something from the trash, or the last trashed |
| `list_tasks` | *Today* |
| `add_task` | Adding a task to it |
| `change_task` | Ticking and moving one |
| `delete_task` | Delete Task |
| `export_pdf` | Export to PDF |
| `sync_notes` | Sync now |

New operations on notes must add the corresponding tool in the same change. Setting up
synchronization has none on purpose ([spec 0021](0021-easy-sync-setup.md)).

## Acceptance criteria

- `read_note` returns a revision. `update_note` requires it and changes nothing
  if the note no longer matches, so an agent cannot overwrite an edit it has not
  seen.
- `create_note` never replaces an existing note.
- Trashed notes stay recoverable; there is no permanent delete.
- No tool can reach files outside the notes directory, hidden files or symbolic
  links.
- Notes that are not UTF-8 are reported as unreadable and left unchanged.
- Changes made by other programs are visible to the next call.
- Failures the agent can act on are tool results with `isError`; protocol
  errors are reserved for malformed requests and unknown methods or tools.
