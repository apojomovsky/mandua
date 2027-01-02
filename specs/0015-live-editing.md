# 0015: Live preview and formatting aids

Status: accepted

## Scope

The desktop editor shows Markdown formatted while it is typed, and offers a few
buttons for common formatting. Notes stay plain Markdown: only typing, a
formatting action or ticking a box changes a file.

What is text and what is a symbol comes from the parser of the formatted view
([spec 0011](0011-markdown-preview.md)), and formatting is worked out in the core, so all
apps share both. Neither is a note operation, so there is no MCP tool. The terminal
app follows [spec 0017](0017-terminal-editor.md), and the Android app
[spec 0028](0028-android-app.md).

## Live preview

- Symbols of headings, bold, italic, strikethrough, inline code and links are
  hidden, except on the lines holding the cursor or the selection. Without the
  keyboard focus nothing is revealed, unless text is selected.
- List markers, quotes, checkboxes and rules are drawn. Their source shows when
  the cursor is inside them, or on the line of a rule.
- Clicking a checkbox ticks or unticks it, as one undo step. The text of a ticked one is
  struck through and muted, as in the [formatted view](0011-markdown-preview.md).
- Code blocks have a background. The source of tables uses the code font.
- Link definitions and code fences stay as source. The formatted view shows
  those.
- Diagrams, images and [tables](0034-tables.md) are drawn; see below.
- All lines have the same height, so headings are at most 1.4 times the text.
- Text does not move while a mouse button is down.
- A lone `-` under a paragraph starts a list item here, although Markdown would
  make the paragraph a heading.
- `Toggle Live Preview` switches to plain source, where every symbol shows and
  headings are as large as the text. On by default.

## Pictures

A code block marked `mermaid`, a table, and an image alone on its line are shown as a picture
in place of their lines, unless they are quoted.

- When the cursor or part of a selection is inside, their lines show, with the picture
  below. They stay so when the app loses the keyboard focus, so nothing jumps.
- The row with the cursor, or else the first visible one, stays where it is on the
  screen when a picture appears, changes or goes away.
- Clicking a picture, or reaching it with a key from either side, puts the cursor inside.
  `Ctrl`+click on a diagram opens it in its own window.
- A selection that ends on a picture takes all of its lines. In Vim's visual modes the
  lines show instead.
- `Backspace` after a picture and `Delete` before it, where they would join its last or
  first line with text, only move the cursor inside.
- While typing, a diagram is drawn 300 ms after the last key. If it cannot be drawn, the
  last picture stays, dimmed, with the reason below it. Without the cursor inside, what
  cannot be drawn shows its source and the reason.
- A missing image, or one from an address, stays as source.
- Pictures are drawn when they are about two screens away, so opening a note with many
  takes no longer.
- Pictures never change the note, nor what undo does.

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

The button of each format that is on is marked: at the word of the cursor, or in all of the selection,
which is when pressing it removes the format. *Set date*, *Table* and *Insert File* are in the row too.
The phone has the same order, with *Indent* and *Outdent* after *Checklist*.

- Repeating an action removes the format.
- Every action is one undo step, and is in the `Format` menu and the palette.
- Typing undoes word by word, and a new line is a step too, as in the terminal app. In Vim mode, all that
  was typed in one stay in insert mode is one step.
- `Toggle Formatting Bar` hides the row. Shown by default. It is also hidden
  in the formatted view.
- `Ctrl+B` stays with the sidebar. Formats have `Ctrl+T` and a letter, as in the terminal app, which the
  tooltips tell. While it waits for the letter, the bottom bar shows all of them, in a word each so that
  they fit at 1024 pixels in Spanish too.

`Enter` in a list item or quote starts the next one, with the following number
or an unticked box, and renumbers the items below. In an empty one it ends the
list instead, leaving a blank line, so that what is written next is not part
of it in either view. A list inside a quote ends, and the quote goes on. In Vim mode this applies while inserting.

`Tab` moves an item in, below the one before it, and `Shift+Tab` out, beside the one it
was below. What is below an item goes with it, those after it stay where they are, and
numbers count again. Several selected items move together; if the first one cannot, none
does. It does nothing where an item cannot move, so no list becomes a block of code.
*Indent* and *Outdent* do the same, and are buttons on the phone. In code, and outside
lists, `Tab` writes blanks as before. `Backspace` where an item begins, before its
mark or after it, takes the whole mark away.
