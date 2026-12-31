# 0037: Home, Notes and Tasks

Status: accepted

Tasks and notes become two things of the same rank, each with a place of its own, and the app
opens on a third one that shows a bit of both. It changes [0032](0032-tasks.md), where tasks
were only a view over notes: what is said here replaces its *Today*.

## Goal

- Somebody who never writes a note can use Mandu'a for tasks, and the other way round.
- A task does not need a date, nor a note.
- A line of a checklist in a note can still be a task. It is written once, there.

Not a goal: boards, calendars, tags, priorities, sharing, or a page to be arranged by its user.

## Approaches considered

| | For | Against |
| --- | --- | --- |
| **Some files are lists; elsewhere, only lines with a date** (chosen) | Clear in the file and on screen | One rule to explain |
| Every unticked checkbox is a task | Nothing to learn | Groceries and steps flood the view |
| A database of tasks, or a file for each | Room for anything | The files would stop being the truth |

## In the files

    Tasks.md              the Inbox
    Tasks/House.md        a list named House
    Projects/Garden.md    an ordinary note

- **A list is a file in the folder `Tasks`**, and `Tasks.md` is the *Inbox*. All their checkboxes
  are tasks, with or without a date. In any other note only those with a date are, as before.
- The names are the same in every language and on every device, so the setting for the note of new
  tasks goes away.
- An indented checkbox under another one is a step of it. It is a task only if it has a date.
- Lists are not in the tree of notes. *Quick Open*, search and links find them, and they open as
  any note.
- Nothing is converted. An earlier version shows the lists as notes.

## Places

*Home*, *Notes* and *Tasks* are always in sight: in the middle of the top row on the desktop, in
the heading of the terminal, and in a bar at the bottom of the phone. *Tasks* says how many are
overdue or due today.

| Keys | |
| --- | --- |
| `Alt+Home` | *Home* |
| `Ctrl+G` | *Tasks*, at *Today*; again, back to the notes |
| `Alt+N` | *New Task...* from anywhere: it goes to the list in sight, or the Inbox |
| `Esc` | From *Home* or *Tasks*, to the notes as they were |

- Opening a note, from anywhere, goes to *Notes*.
- The sidebar is of the place: folders in *Notes*, lists in *Tasks*, none in *Home*.
- The name of the note was in the middle of the top row. It is in its tab, and its folder is now in
  the corner of the sheet.

## Home

From top to bottom, on the desktop in two columns:

1. The logo, the name and *your second brain*.
2. A field to add a task, and *New Note*.
3. *Continue*: the last note.
4. *Today*, with the date beside it: at most three that are overdue, then those of today, up to eight in all, and how many
   more there are. Then the next three, however far.
5. *Recent notes*: the last eight that changed, here or on another device, with their folder.

- Without recent notes the home is one column over the whole width; two columns need
  notes to fill the second.
- After the recent notes, *Open another note...* finds any other one, with its key beside it. It is
  not there without recent notes. The phone has its magnifying glass instead.
- The home has no buttons at its foot. On the desktop, *Settings* is a gear beside the connection,
  in the corner of the sheet, as whenever the sidebar is hidden.
- The phone has the logo in the bar of the home, and its large form in the greeting of
  the first day. The terminal greets on the first day with the name and *your second
  brain*.

- On the desktop the logo is large and in the middle if everything on the page then fits without
  scrolling, with some of the height left over above it. If not, it is one line. This is decided
  when *Home* opens, and when the window or the zoom changes: ticking or adding a task moves
  nothing. The terminal and the phone only have the name, in their first row.
- With no note open, *Notes* says so and offers *New Note*, *Open a Note* and, if a tab was closed,
  *Reopen Closed Tab*, with their keys. It does not greet again.
- *Continue* has the keyboard, so `Enter` goes on where one was.
- Tasks are ticked, moved and opened as in *Tasks*.
- The app opens on *Home*. With the setting *Open on Home* off it opens on the notes. Only
  starting does this: a window that is open, or one brought back by the phone, stays as it is,
  and a reminder leads to its task.
- In an empty folder it offers to start or to connect to a server, as the notes do.

## Tasks

The sidebar has:

| | Shows |
| --- | --- |
| *Today* | Overdue, today, and the next seven days, folded |
| *Upcoming* | Everything after today: each day of two weeks, then by month |
| *Inbox* | What is in no list yet |
| *Lists* | One each, in the order of the file |
| *In notes* | Notes with tasks |

- The numbers are of what is to be done.
- **Adding** takes the list in sight. In *Today* it is due today unless it says otherwise. In
  *Home*, *Upcoming* and with `Alt+N` it goes to the Inbox, without a date unless it has one, and
  the app says where it went. In a note it is due today, as it would not be a task otherwise.
- **`Space`** ticks, **`Ctrl+E`** changes the date, **`Enter`** [opens the task](#a-task-open),
  **`Ctrl+Z`** undoes. A list also shows tasks without a date, and taking the date of one away keeps it
  there.
- **`M`** moves a task to another list, or a new one, with what is indented below it. It is
  written there before it is taken from here, so a failure may leave two but never none. One that
  is in a note stays in its note.
- **`Delete`** deletes a task, with what is indented below it, and the app says so. It does not go
  to the trash: undoing brings it back to its place, or to the end of its note if that changed
  since. On the phone it is in the menu of the task, and the message has *Undo*.
- A task that is added or moved out of sight says where it went: its list, and its date.
- On the phone, the question about notifications waits until the keyboard closes.
- A list is made with *New List...*, renamed and moved to the trash like a note.
- In the desktop too, single letters do what they do in the terminal.
- Beside each task is its list in grey, or its note in the colour of links.

## A task, open

`Enter`, a click or a tap opens a task under its row, where the rest of the list stays in sight. On
the phone it comes from below.

| Part | In the file |
| --- | --- |
| Its text | The line of the task, without the words of its date |
| Its date, how it repeats and its reminders | Those words. They open the form of dates |
| Its note | What is indented below the task, before its first step |
| Its steps, and *Add a step...* | The checkboxes indented below it |

- `Tab` goes from one part to the next, `Esc` closes it, `Ctrl+Z` undoes, and `Ctrl+Enter` or `O`
  opens its note, as *Open Note* does. The keys are the same on the desktop and in the terminal,
  but for `Ctrl+Enter`, which terminals do not send. `O` works on a row, not while typing.
- **It saves by itself**, on leaving a part. Each change writes only that part: every other byte of
  the file stays, also what is below a step.
- A step without text is removed, with what is below it. Undoing brings it back.
- **What is not a note nor a step**, such as text after the steps or steps of a step, is not shown
  here. The app says that there is more, and *Open Note* shows it.
- **If the task changed meanwhile**, here or on another device, nothing is written over it: the app
  says so, shows what it says now, and leaves what was being typed to be copied or written again.
- A closed row says how many of its steps are done, such as `1/3`. Those of a step are not counted.
- Left out: steps of a step, and dragging them.

## Commands and agents

- `mandua add` writes to the Inbox, and no longer gives a date by itself. `mandua tasks` lists the
  lists, or one of them by its name.
- `list_tasks` also gives the lists, and with `list` the tasks of one. `add_task` takes `list`, and
  gives no date by itself. Moving a task is `change_task` with `list`.
- `list_tasks` gives the note and the steps of each task. `change_task` changes one part at a time:
  `title`, `note`, or a `step`.

## Steps

1. The places, *Home*, and all of the above.
2. **A task opens in place**, to edit its text, its note, its steps, its date, how it repeats and
   its reminders, and to see how many steps are done.
3. Later, each to be decided: a record of what was done, a widget for the phone, sharing into the
   app, priorities.

## Acceptance criteria

- In every app a task without a date is added, found again, given a date, moved to a list and
  ticked without opening a note.
- A checklist without dates in an ordinary note is in no view of tasks.
- Moving a task keeps every byte of it and of what is below it, but for line ends, which are those
  of the file where it goes, and can be undone. If either file changed since, nothing is written.
- With 10,000 notes and 1,000 tasks in lists, *Home* and *Tasks* open in less than 100 ms once the
  notes are indexed, and the app starts as fast as before.
- Changing any part of an open task leaves every other byte of its note as it was, with line ends
  of either kind, tabs, and code that looks like a step.
- `Enter` on the first screen goes to the last note, with the tabs as they were.
- Every text is there in Spanish, and fits in 80 columns and in the bar of the phone.
