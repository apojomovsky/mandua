# 0015: Live preview and formatting aids

Status: accepted

## Scope

The desktop editor shows Markdown formatted while it is typed, and offers a few
buttons for common formatting. Notes stay plain Markdown: only typing, a
formatting action or ticking a box changes a file.

What is text and what is a symbol comes from the parser of the formatted view
(spec 0011), and formatting is worked out in the core, so later interfaces can
share both. Neither is a note operation, so there is no MCP tool. The terminal
app follows [spec 0017](0017-terminal-editor.md).

## Live preview

- Symbols of headings, bold, italic, strikethrough, inline code and links are
  hidden, except on the lines holding the cursor or the selection. Without the
  keyboard focus nothing is revealed, unless text is selected.
- List markers, quotes, checkboxes and rules are drawn. Their source shows when
  the cursor is inside them, or on the line of a rule.
- Clicking a checkbox ticks or unticks it, as one undo step.
- Code blocks have a background. Tables use the code font.
- Tables, images, link definitions and code fences stay as source. The formatted
  view shows those.
- All lines have the same height, so headings are at most 1.4 times the text.
- Text does not move while a mouse button is down.
- A lone `-` under a paragraph starts a list item here, although Markdown would
  make the paragraph a heading.
- `Toggle Live Preview` switches to plain source, where every symbol shows and
  headings are as large as the text. On by default.

## Formatting

A row above the note offers, for the focused pane only:

| Button | Effect |
| --- | --- |
| Text style | Text, Title, Subtitle or Section (`#`, `##`, `###`) |
| Bold, Italic | Wraps the selection or the word at the cursor |
| Bullets, Numbers, Checklist | Marks the selected lines, replacing other marks |
| Quote | Quotes the selected lines |
| Code | Inline within a line, a fenced block for several |
| Link | Makes the selection the text, or the address if it is one |

- Repeating an action removes the format.
- Every action is one undo step, and is in the `Format` menu and the palette.
- `Toggle Formatting Bar` hides the row. Shown by default. It is also hidden
  in the formatted view.
- `Ctrl+B` stays with the sidebar, so formatting has no shortcuts.

`Enter` in a list item or quote starts the next one, with the following number
or an unticked box, and renumbers the items below. In an empty one it ends the
list instead. In Vim mode this applies while inserting.
