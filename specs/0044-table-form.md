# 0044: Creating and editing tables

Status: accepted

## Scope

Tables are awkward to write in Markdown: one cannot be started without knowing its syntax, and
adding a column means changing every line. *Table...* opens a form with a grid, which creates a
table or changes the one at the cursor. The note keeps an ordinary Markdown table, readable in any
program.

It is one form and not steps, as nobody knows how many rows there will be before writing them.

## The form

- The grid has the names of the columns on top. The current cell is a field with its Markdown; the
  others look formatted. A `|` is written and shown as itself, and the core escapes it in the file.
- A new table begins with three columns and one row, with the keyboard in the first name. A column
  without a name shows *Column 3* in grey, which is not written.
- Rows and columns can be added, moved and deleted, and a column has a side: left, centre or right.
  The last column cannot be deleted. Deleting asks nothing, as it can be undone.
- A cell can have bold, italics, code and links. It has no line breaks.
- It is no pop-up: a click outside does nothing. Closing it with changes asks *Go Back*,
  *Discard* or *Save Table*.

| Keys | In the form |
| --- | --- |
| `Tab`, `Shift+Tab` | Next, previous cell; `Tab` in the last one adds a row |
| `Enter` | The cell below; in the last row, adds one if this has something, or else goes to the button |
| Arrows | Move in the text, and at its ends to the next cell; up and down change row |
| `Ctrl+Home`, `Ctrl+End` | First, last cell |
| `Alt` with an arrow | Moves the row or the column |
| `Ctrl+T` and `R`, `C`, `D`, `X` | New row, new column, delete row, delete column |
| `Ctrl+T` and `A` | Side of the column |
| `Ctrl+T` and `B`, `I`, `K`, `W` | Bold, italics, code, link, as in a note |
| `Ctrl+Z`, `Ctrl+Y` | Undo, redo, inside the form |
| `Ctrl+S` | Save |
| `Esc` | Close |

On the desktop it is a dialog, and `F6` goes to its buttons. In the terminal it is a box, which says
how many columns do not fit. On the phone it is a screen of its own: a cell is too small to write in,
so the field is above the keyboard, with *Row* and *Column* below it. Its marks are typed, as it has no
buttons for bold and the like. The state of the phone's form survives Android closing the app.

## Opening it

- *Table...* is one command, in the menu *Format*, the bar, the palette and `Ctrl+T` `T`. With the
  cursor in a table it opens that one, and otherwise an empty one.
- **A click or a tap on a cell of a drawn table opens the form at that cell**, as one on a date opens
  its form. The Markdown is still at hand: the arrows enter its lines, and the context menu has *Edit
  Source*. In the formatted view, and in notes that cannot be written, a click does not open it.
- Tables in quotes are not drawn, and are edited as text.

## What is written

- A new table goes below the paragraph, item, quote or code with the cursor, never inside, with an empty
  line at each side. In an item it is indented to belong to it. The cursor stays after it.
- Its columns are aligned, padded to 40 characters at most. Width is what is seen, with wide letters as
  two.
- In an existing table **rows that did not change keep every byte**, so that two devices that change
  different rows still merge. All of it is aligned only if a column is added, moved or deleted, or if it
  was aligned and a cell no longer fits.
- Opening and closing without changes leaves the note as it was. Saving is one step to undo.
- Rows that `Tab` or `Enter` added and stayed empty are not written.
- Text beyond the last column, which the note does not show, appears in new columns with a notice.
- Marks, links, `<br>`, the colons of the sides, indentation and Windows line ends are kept.

## If the note changes meanwhile

The note is saved before the form opens, and may change under it. When the form is saved:

| The lines it was opened from | What happens |
| --- | --- |
| are there, even if they moved | They are replaced |
| changed | The new table goes below the other one, and it is said |
| are gone | It goes at the end of the note, and it is said |
| were in a note that is gone | The note comes back with the table; the phone, which had closed the note, says it |

## Where

The state and the rules are of the core, in `table_form.h`, as those of the form of dates are. The
apps draw, and tell what was pressed.

## Agents

Nothing changes: they read and write the source.

## Left out

- Formulas, merged cells, colours and widths, for which Markdown has no place.
- For later: pasting from a spreadsheet, turning lines into a table, and keys for those who write tables
  as text.

## Done when

- For many generated tables, with `|`, backslashes, code, links, wide letters and Windows line ends,
  what is written is read back equal, and no text of a cell is lost.
- Changing one row of a table that was not aligned changes one line.
- The four cases of a note that changed are tested, and two devices that change different rows merge.
- A key in a form of 200 rows by 10 columns takes less than 16 ms.
- Window, terminal and phone tests create a table, change a cell of it and undo it.
