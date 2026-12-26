# 0013: Attachments

Status: accepted

## Scope

Images and other files can be added to notes. They are ordinary files in the
`assets/` folder at the top of the notes folder, linked with relative Markdown,
so other editors show them and they synchronize like any file.

## Desktop

- Pasting a picture or copied files into a note adds them.
- Files can be dropped on the editor, or chosen with *Insert File*.
- Pictures are inserted as images and other files as links.
- Following a link to a file copies its path: from the source the app runs in a
  container and cannot open programs.

That container sees only the notes folder and, read-only, the folders
listed in `FILES` (by default `Downloads` and `Pictures`).

## Agents

- `attach_file` stores base64 data and appends its link to a note.
- `read_attachment` returns a file that a note links to, up to 5 MiB.

## Behaviour

- Names are reduced to characters that need no escaping in a link.
- A file never replaces another: a different one gets a numbered name, and
  identical contents are stored once.
- Files over 32 MiB are refused, as they could not synchronize.
- Moving a note to another folder rewrites its links to `assets/`.
- Trashing a note keeps its attachments.
- Nothing is read or written through symbolic links or in hidden files.

The terminal app lists folders to pick a file from; see
[spec 0020](0020-terminal-splits.md). It cannot paste pictures or copied files. The
Android app takes any file that the system offers, and opens attachments with other apps.
