# Markdown store: initial storage slice

## Acceptance criteria

1. A store opens a directory and creates it when absent.
2. A note's identifier consists of one or more ASCII letters, digits, `_`, or
   `-`; all other identifiers are rejected before filesystem access.
3. Saving a note writes its exact bytes to `<identifier>.md`; saving again
   replaces its contents. Reading an absent note returns an empty optional,
   distinct from an empty note.
4. Listing returns sorted valid identifiers for regular `.md` files only.
   Changes made outside the application are visible on the next read or
   listing. Files whose names do not form valid identifiers are not notes.
5. Removing an existing note succeeds; removing a missing note reports false.
   Filesystem errors are surfaced, not silently interpreted as success.
6. Tests exercise validation, persistence, external changes, and errors in
   isolated temporary directories. This is not yet a notebook, index, desktop
   app, TUI, MCP server, sync server, or encryption implementation.
