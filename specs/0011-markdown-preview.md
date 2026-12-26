# 0011: Markdown preview

Status: accepted

## Scope

Notes can be read as formatted text in every app; for the one on a phone see
[spec 0028](0028-android-app.md). The parser
lives in the core, so all show notes the same way. Agents get the
Markdown source from `read_note`, so there is no MCP tool.

Supported: CommonMark, tables, task lists, strikethrough, bare links,
[wiki links](0014-wiki-links.md) and [diagrams](0026-diagrams.md). Not supported:
syntax highlighting, math and ticking tasks from the preview.

Lines of a paragraph stay apart, as they are written and as the editor shows them,
although strict Markdown would join them.

The text of a finished task is struck through and muted, but not that of the items inside
it, nor code, tables and images. The file only has the `[x]`.

## Desktop

- `Ctrl+Shift+V` switches the current tab between source and preview.
- `Ctrl+K V` shows source and preview side by side; the preview follows typing.
- Theme, accent, zoom, fonts and column width apply to the preview.
- It looks like the editor with live preview: the same height of rows, sizes of
  headings, column, marks of lists and tasks, colours of code and links, and one row
  between blocks. Tables, images and diagrams are what it adds.
- Switching keeps the place: what was at the top stays there, and going back without
  having scrolled returns to exactly where the editor was.
- Clicking a link to another note opens it. Other addresses are copied to the
  clipboard: from the source the app runs in a container and cannot start a browser.
- Local images inside the notes folder are shown.

## Terminal

`p` in the note list turns the preview on or off; `PageUp` and `PageDown`
scroll it.

## Safety

- Raw HTML in a note is shown as text.
- Nothing is fetched from the network.
- Links and images cannot reach outside the notes folder or into hidden files.
- Arbitrarily nested input cannot crash the app.
