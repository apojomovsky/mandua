# 0011: Markdown preview

Status: accepted

## Scope

Notes can be read as formatted text in the desktop and terminal apps. The parser
lives in the core, so later interfaces show notes the same way. Agents get the
Markdown source from `read_note`, so there is no MCP tool.

Supported: CommonMark, tables, task lists, strikethrough and bare links. Not
supported: syntax highlighting, math, diagrams, wiki links and ticking tasks
from the preview.

## Desktop

- `Ctrl+Shift+V` switches the current tab between source and preview.
- `Ctrl+K V` shows source and preview side by side; the preview follows typing.
- Theme, accent, zoom, fonts and column width apply to the preview.
- Clicking a link to another note opens it. Other addresses are copied to the
  clipboard, as the app cannot start a browser from its container.
- Local images inside the notes folder are shown.

## Terminal

`p` in the note list turns the preview on or off; `PageUp` and `PageDown`
scroll it.

## Safety

- Raw HTML in a note is shown as text.
- Nothing is fetched from the network.
- Links and images cannot reach outside the notes folder or into hidden files.
- Arbitrarily nested input cannot crash the app.
