# 0034: Tables

Status: accepted

## Scope

A Markdown table is shown as a table while a note is written, in every app, as diagrams are.
Until now it was source in the code font, and the terminal app lost the formatting of its cells.

Drawing it never changes its text in the note. Only its [form](0044-table-form.md) does, when it is saved.

## While writing

A table outside of quotes is a picture in the sense of [spec 0015](0015-live-editing.md), and
follows the rules there:

- With the cursor elsewhere, the drawn table takes the place of its lines.
- With the cursor or a selection inside, its lines show in the code font, with the drawn
  table below. The terminal app changes it with every key; the others 300 ms after the last
  one, as with diagrams.
- What is not a table yet, such as a header without the line of dashes, is text.

Also:

- Clicking a cell opens the [form that edits the table](0044-table-form.md) there. Reaching the table
  with a key goes to its first or last line, as with diagrams, and shows its source.
- `Ctrl`+click on a link to a note inside a cell follows it on the desktop. On Android links are
  followed in the formatted view only.

## How it looks

- Lines around the table and between its cells. The header is bold, on a raised background where
  there are pixels.
- Columns are as wide as their text, and the table no wider than the text of the note. If it does
  not fit, the short columns keep their width and the long ones share what is left, wrapping
  between words. Exported PDF files already do so, with the same code.
- Text goes to the side that the line of dashes says.
- Bold, italics, struck text, code and links look as they do outside. Marks are not shown. An
  image is its description.
- Rows with fewer cells than the header have empty ones, and what is left over is not shown,
  as Markdown says.

In the terminal:

```
┌─────────┬──────────────────────┬──────┐
│ Day     │ Where                │ Cost │
├─────────┼──────────────────────┼──────┤
│ Monday  │ The old harbour and  │  120 │
│         │ its market           │      │
├─────────┼──────────────────────┼──────┤
│ Tuesday │ Beach                │   40 │
└─────────┴──────────────────────┴──────┘
```

- Lines go between rows only if some cell takes more than one line.
- Words are cut only if they are longer than 12 columns. If the table is still too wide, it is cut
  at the edge, says so, and `z` or a click on it in the formatted view shows it whole, as with
  diagrams.
- The formatted view draws it alike.

On the desktop and on Android there is always room: words are cut as a last resort, as in PDF
files. On the desktop, a table so long that its picture would take more than 24 million pixels
or 32000 in height shows its source.

## Agents

Nothing changes: they read and write the source.

## Done when

- Tests cover the shares of columns, sides, wrapping, wide letters, empty and missing cells,
  marks inside cells, tables in lists, and Windows line ends.
- Typing in a note with a table of 200 rows is as fast as spec 0009 asks.
- Window, terminal and phone tests draw a table, click a cell, change it and see it change.
