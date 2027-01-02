# 0047: Back and forward

Status: accepted

After following a link or choosing a result, *Back* returns to where one was reading, and *Forward* goes
there again. They go through places in notes, whichever tab shows them.

## What is kept

- A jump keeps the place that it leaves. Jumps are:
  - showing another note, however it is done: a link, a backlink, a result, the list, *Quick Open*, another
    tab or pane, a new note;
  - going to another line of the same note by a link to a heading, a backlink, a result or a task.
- Moving the cursor, scrolling and *Find in Note* are no jumps. Neither is closing a note: what shows then
  was not chosen.
- Notes passed by with the arrows in the list, each for less than a second, do not count, as for
  [recent notes](0022-finder.md#without-a-query).
- The place is that of the cursor, or the first line in sight if the note was scrolled away from it, as
  when it is read formatted.
- The same line is not kept twice in a row, and going back never stays where one is.
- A new jump drops what was forward.
- Up to 100 places are kept, while the app is open.

## Going there

- The note opens where it was: in its tab, or again in the preview tab if that was closed.
- Notes may have changed meanwhile. The line that says the same is looked for, the nearest one if there are
  several, and without one the line with that number.
- A renamed or moved note is followed. One that is gone is passed over, and has its turn again if it comes
  back from the trash.
- From *Home*, the tasks and the trash, *Back* returns to the note that was left, which is below them. In the
  terminal, `Esc` does it from the trash.
- If there is nowhere to go, the app says so.

## Keys

`Alt+Left` and `Alt+Right`, as in browsers, on the desktop and in the terminal. They changed of tab before;
`Ctrl+PageUp`, `Ctrl+PageDown` and, on the desktop, `Ctrl+Tab` still do. In the form of a table they move its
columns, as [before](0044-table-form.md).

## Left out

- The phone: its back gesture leads out of a note, to the place where that was opened. To the note before is
  still to be done.
- Keeping the places for the next start.

## How it is verified

- The rules are in the core, in `mandua/note_history.h`, with unit tests.
- In both apps, a test follows two links, goes back twice to the same lines, also with a tab closed, and
  forward again.
