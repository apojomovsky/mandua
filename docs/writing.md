# Writing

This page describes the desktop app. The [terminal](terminal.md) and [Android](android.md)
apps have the same features, with their own keys or by touch.

## Formatting

Notes look formatted while you type: Markdown symbols show only on the line you are editing,
and clicking a checkbox ticks it, which strikes its text through. *Toggle Live Preview*
switches to plain source. A row of buttons above the note sets the text style and adds bold,
italic, lists, checklists, quotes, code and links; the same actions are in the Format menu and
the palette, and *Toggle Formatting Bar* hides the row. `Enter` continues a list. An image
alone on its line is shown as a picture; move the cursor to it to see its Markdown. The
formatted note looks the same and opens at the place where you were. See the [live editing specification](../specs/0015-live-editing.md).

## Tables

A Markdown table is drawn as a table while you write, in every app:

    | Day     | Where | Cost |
    | ------- | ----- | ---: |
    | Monday  | Beach |   40 |

You do not need to write that yourself. *Table...* in the *Format* menu (`Ctrl+T`, then `T`), or its
button above the keyboard of the phone, opens a grid for a new table. A click or a tap on a cell of a
table opens the same grid there:

- `Tab` goes to the next cell, and after the last one adds a row. `Enter` goes to the cell below.
- *Row...* and *Column...* add, move and delete, and choose the side of the text. With the keyboard,
  `Ctrl+T` and then `R` or `C` adds a row or a column, `D` or `X` deletes it, and `Alt` with an arrow
  moves it.
- *Save Table* (`Ctrl+S`) writes it in the note, and one *Undo* takes it back. `Esc` closes the grid, and
  asks first if something changed.

To change the Markdown itself, go into the table with the arrows, or choose *Edit Source* in its menu on
the desktop. Its columns need not be aligned, and colons in the line of dashes choose the side of each.
Long text is wrapped so that the table fits in the note. In the terminal app, `z` shows whole a table
that is wider than the window. See the specifications of [tables](../specs/0034-tables.md) and of [their
form](../specs/0044-table-form.md).

## Tasks and lists

*Tasks* (`Ctrl+G`) is a place of its own, beside *Home* and *Notes*. Add a task there and it is
written in the list that you see. It needs neither a note nor a date.

| | Shows |
| --- | --- |
| *Today* | What is overdue and due today, with the next seven days folded below |
| *Upcoming* | Everything after today |
| *Inbox* | Tasks that you have put in no list yet |
| Your lists | One each, such as *House*. *New List...* makes them |
| *In notes* | Notes that have tasks with a date |

- *New Task...* (`Alt+N`) adds one from anywhere. Without a date it has none, except in *Today*.
- *Move Task to List...* takes a task to another list, with what is indented below it.
- *Delete Task* deletes it, also with what is below. *Undo* brings it back.
- A line of a checklist in an ordinary note is a task once it has a date. It stays in its note,
  whose name is beside it. Without a date, it is only a line of that note.

### A task, open

`Enter`, a click or a tap on a task opens it where it is, with its text, a note, its steps and its
date. `Tab` goes from one to the next and `Esc` closes it; on the phone, slide it down. There is
nothing to save. A step without text is removed, and *Undo* takes back the last change.

A closed task says how many steps are done, such as `1/3`. If something changed meanwhile, on
another device or in the note, the app keeps both changes when it can, and asks you when not.

In the file, the note and the steps are indented below the task:

```markdown
- [ ] Paint the door due:2027-01-08
  Ask Ana for the colour.
  - [x] Buy paint
  - [ ] Sand it
```

### Where lists are

Lists are files too: the Inbox is `Tasks.md`, and a list named *House* is `Tasks/House.md`. All
their checkboxes are tasks. They are not in the tree of notes, but *Quick Open* and search find
them.

*Home* (`Alt+Home`) has the last note that you used, what is due today, what comes next and the
notes that changed lately. The apps open there, unless you turn *Open on Home* off in the settings.

From the command line, `mandua today` lists what is overdue, due today and in the next seven days.
`mandua tasks` lists your lists, and `mandua tasks House` one of them.
`mandua add "Pay rent friday 9pm"` adds a task to the Inbox, and understands dates in English and in
Spanish, such as `viernes 9pm`, whatever the language of Mandu'a.

See the [places](../specs/0037-places.md) and [tasks](../specs/0032-tasks.md) specifications.

## Tasks with a date

A line of a checklist can say when it is due, as words in its text:

    - [ ] Pay rent due:2027-01-01 at:21:00

You need not write those words. In every app:

- *Set Date* (`Ctrl+E`, or the calendar button) asks for it: `Enter` is today, or type
  something like `fri 9pm`, `in 3 days` or `14 jan`. A line that is not a task becomes one.
  For the hour with the mouse, click a day, then one of the usual hours or type another below
  the calendar, and *Set Date*; the last line says what will be set.
- Or end a task with the date, as in "Pay rent friday 9pm". The words are underlined, and
  become a date on `Enter` or when you leave the line. Undo brings them back for good.
- With live preview, the date shows as *Today, 21:00* or *Overdue 27 Dec*. Click or tap it to
  change it.

A task with a date can repeat. End it with something like "every friday 9pm", "every 2 weeks",
"every month on the 14th", "cada viernes" or "todos los días a las 9", or add one of these
words to it:

| Word | The next date |
| --- | --- |
| `every:day`, `every:2weeks`, `every:month`, `every:year` | Counted from its date |
| `after:3days`, `after:week` | Counted from the day when you do it |

Ticking it moves it to that date instead, and says which. `every:` skips the dates that you
missed. If you use several devices, update Mandu'a on all of them first: an older version
ticks such a task for good.

### Reminders

A task with an hour reminds you then, with a notification on the phone and on the computer. *Remind*,
below the hours in the date form, changes that: choose as many as you want. *Add...* there takes any
number of minutes, hours, days or weeks. So do these words:

| Word | Reminds |
| --- | --- |
| `remind:10m`, `remind:3h` | That long before the hour |
| `remind:1d`, `remind:2w` | Days or weeks before, at 09:00 if the task has no hour |
| `remind:09:00` | At that time of the day when it is due, also without an hour |
| `remind:0m,1h,1d` | Several times; `0m` is at the hour |
| `remind:no` | Never |

*Done* in the notification ticks the task, and *In an hour* tells you again. Touch or click
the notification to open the note there. What you missed in the last 12 hours is told when the
device is on again.

Each device reminds by itself, of the tasks that it knows: one added on the phone is known on
the computer after synchronizing. *Reminders* in the settings turns them off on that device.

- On the phone, the app asks to send notifications when you have a task that reminds. Android
  may delay them; *On the minute* in the settings avoids that.
- On Linux, they come while the desktop app is open. To have them always, turn on *Also when
  Mandu'a is closed* in its settings, or run `mandua remind on`. It starts a small program with
  your session, which does not synchronize. `mandua remind off` removes it.
- On Windows, they come while Mandu'a runs, also with its window closed. *Start when I log in*, in
  its settings, has it always running.

See the [reminders specification](../specs/0036-reminders.md).

## Links between notes

Write `[[Name]]` to link to a note in any folder, or `[[Name|label]]` to show other text.
The apps offer names as you type `[[`, links work in the formatted note, and following a
link to a note that does not exist creates it, with *Undo* at hand. Such links are dimmed until
then. Renaming a note updates the links to it, and
backlinks show which lines point at the note you are reading. See the [wiki links
specification](../specs/0014-wiki-links.md).

## Code

Say the language of a code block after its first marks, and its parts get colours, in every app
and in PDF files:

    ```python
    print("Hello")  # to everybody
    ```

It knows `bash`, `c`, `cpp`, `python`, `javascript`, `typescript`, `json`, `yaml`, `html`, `css`,
`sql` and `rust`, and their short names, such as `py` or `js`.

## Diagrams

A code block marked `mermaid` is shown as a diagram, as on GitHub:

    ```mermaid
    flowchart LR
      A[Write] --> B{Connected?}
      B -->|yes| C[(Server)]
    ```

The desktop app draws a picture, also while you write: click it to edit its source, with the
picture below. `Ctrl`+click, or a click in the formatted note, opens it to zoom and move
around. The Android app does the same by touch. The terminal app draws it with lines and
text, also while you write: move the cursor into it to edit its source. `z` or `Ctrl`+click
shows it whole when it is wider than the window. A diagram with a mistake shows
its source and what is wrong. The layout can differ slightly from GitHub's. See the
[diagrams specification](../specs/0026-diagrams.md).

## Pictures and files

Paste a picture or a copied file into a note with `Ctrl+V`, drag a file onto the editor, or
choose *Insert File* from the Edit menu. A copy goes to `assets/` in the notes directory and
a relative Markdown link to it is added; moving the note updates the link. Attachments are
limited to 32 MiB and synchronize with the notes. Attachments stay in `assets/` even when no
note links to them; delete them yourself.

*Insert File* is in the terminal and Android apps too. On the desktop, following a link to a
file or a web address copies the path or address to the clipboard. On a phone it opens. See
the [attachments specification](../specs/0013-attachments.md).

## Exporting to PDF

*Export to PDF* makes a file to send to somebody, in black on white whatever your theme,
with diagrams as sharp drawings, tables that repeat their header on each page, and page numbers. It is in the File menu and the command palette, in the menu of a note on the phone,
and `:pdf` in Vim mode. The path is already written, in your documents folder or where the
last one went; `Enter` accepts it. Choose also what it is for, and the next time that goes
first:

- *Page*, on A4, to print or to read on a computer.
- *Phone*, with pages as large as the screen of a phone held upright, to read without zooming.
- *Custom*, as you have set it up.

In the terminal, `Tab` goes from one to the next.

```sh
mandua pdf Plan                      # Into the documents folder
mandua pdf Plan ~/shared/plan.pdf    # Or elsewhere; --force replaces a file
mandua pdf Plan --for phone          # Or page, or custom
```

The paper, margin, text size, page numbers and table of contents of *Custom* are in the
settings. For fonts, colours, headers and the rest, write what should differ into
`.mandua/pdf.json`, beside your notes:

```json
{
  "paper": "letter",
  "header": "{title}",
  "footer": "{date} - {page} / {pages}"
}
```

`mandua pdf --defaults` prints everything that can go there, and
`mandua pdf Plan --format letter.json` uses another file. A mistake in it is told and nothing
is exported. See the [specification](../specs/0031-pdf.md).

## Vim mode

For the desktop and terminal apps. Off by default; the choice is kept with the notes, so
both share it. It covers the everyday motions, operators, text objects, visual selection and
undo, `.` to repeat, `/` to search, the clipboard as `"+`, and commands such as `:w`, `:q`, `:e name`,
`:vs`, `:preview` and `:s`, but not
regular expressions, named registers or macros. In the terminal, copying to the clipboard
needs a terminal that allows it (OSC 52). See the [Vim mode
specification](../specs/0007-vim-mode.md) for the supported keys.
