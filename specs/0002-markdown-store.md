# 0002: Markdown store

Status: accepted

## Acceptance criteria

1. A store opens a directory and creates it when absent.
2. A note's identifier is its UTF-8 path relative to the store, without `.md`,
   using `/` between folders. Identifiers with empty components, components
   starting with `.`, backslashes, control characters or invalid UTF-8 are
   rejected before filesystem access.
3. Saving a note writes its exact bytes to `<identifier>.md`, creating folders
   as needed; saving again replaces its contents. Reading an absent note returns
   an empty optional, distinct from an empty note. The bytes go to another file,
   which takes the place of the first once the disk has them, so that neither
   closing the app nor a power cut leaves half a note.
4. Listing returns the sorted identifiers of regular `.md` files in the store
   and its folders. Hidden entries and symbolic links are ignored, and notes are
   never read or written through a symbolic link below the store. Changes made
   outside the application are visible on the next read or listing.
5. Removing an existing note succeeds; removing a missing note reports false.
   Filesystem errors are surfaced, not silently interpreted as success.
6. Tests exercise validation, persistence, external changes, and errors in
   isolated temporary directories.

Folders without notes, and moving or trashing whole ones, are in
[spec 0016](0016-folders.md).
