# 0032: Tasks with dates

Status: accepted; its *Today* and the note for new tasks are now as in
[0037](0037-places.md)

Any checklist line can have a date, and one view gathers what is due from all notes. It is
done in three steps, each useful alone:

1. Dates, a fast way to set them, and the *Today* view.
2. Tasks that repeat.
3. Reminders.

## In the file

    - [ ] Pay rent due:2027-01-01 at:21:00 every:month remind:30m

| Word | Meaning | Step |
| --- | --- | --- |
| `due:2027-01-01` | The day | 1 |
| `at:21:00` | The time, of 24 hours, in whatever zone the device is | 1 |
| `every:day`, `every:2weeks`, `every:month` | Repeats, counted from its date | 2 |
| `after:3days` | Repeats, counted from when it is done | 2 |
| `remind:10m`, `remind:1h`, `remind:1d` | Reminds that long before; with `at:` alone, at the time | 3 |
| `remind:09:00`, `remind:no` | Reminds at that time of the day, or never | 3 |

- They are plain words, in any order, anywhere in the text of the task. The apps write them
  at the end. They mean nothing in code, or outside a checklist.
- What is not understood, such as `due:soon`, is ordinary text and is never changed.
- Notes stay the only place where tasks are. The index of them can be made again.

## Setting a date

*Set Date...* is `Ctrl+E` on computers and also a button after *Checklist*. On a line that is
not a task it makes it one, as a single step to undo; with several selected, all get the date.

    +--------------------------------------------------------+
    | Type a date: fri 9pm, in 3 days, 14 jan                |
    |--------------------------------------------------------|
    | > Today           Tue 29 Dec |  <    December 2026   > |
    |   Tomorrow        Wed 30 Dec |  Mo Tu We Th Fr Sa Su   |
    |   This weekend     Sat 2 Jan |  30  1  2  3  4  5  6   |
    |   Next week        Mon 4 Jan |   7  8  9 10 11 12 13   |
    |   No date                Del |  14 15 16 17 18 19 20   |
    |                              |  21 22 23 24 25 26 27   |
    |                              |  28[29]30 31  1  2  3   |
    |                              |  Time  none             |
    |                              |  09:00 13:00 18:00 21:00|
    |--------------------------------------------------------|
    | Tue 29 Dec 2026                             [Set Date] |
    +--------------------------------------------------------+

- The field has the focus and *Today* is chosen: `Ctrl+E` `Enter` is due today, `Ctrl+E`
  `Down` `Enter` tomorrow. Typing filters the list, and a date it understands goes first.
- If the task has another date, that is what is chosen, in the calendar: `Enter` leaves it as it was, and
  `Down` goes to *Today*.
- `Tab` goes to the calendar and then the time. `Del` in the empty field removes the date.
  `Esc` or a click outside changes nothing.
- A click on a row sets it. One on a day only chooses it, as an hour may follow; a double
  click, `Enter` or the button sets it. The last line says what would be set.
- The usual hours are one click away; a click on the chosen one takes it off. `Up` and `Down` go
  through them while the keyboard is in the time, where any other can be typed. Of an hour in
  the first field and one chosen here, the last one counts.
- A time alone keeps the day of the task, or is the next time that hour comes.
- The terminal has the same; under 60 columns, without the calendar.
- On the phone, *Today*, *Tomorrow* and *Date...* are above the keyboard while the cursor is
  on a task without a date. *Date...*, or a tap on a date, opens the same from below.

## Typing a date

- A date at the end of a task that is being typed is noticed: "Pay rent friday 9pm" underlines
  "friday 9pm" and says which day that is. It is converted on `Enter` or on leaving the line.
- `Ctrl+Z` (`u` in Vim mode) brings the words back, and they are left alone from then on.
- English and Spanish both work, whatever the language of the app: "friday 9pm", "mañana",
  "en 3 días", "14 de enero". Each date is in one of them.
- With the app in English, what may be an English word needs more in Spanish: "vie" needs an
  hour, and "8h" a day.
- To avoid wrong dates, only at the end: "Read the Monday report" stays. "may", "sun" or "sat"
  alone do not count, nor do "1/2" or bare numbers. The field of *Set Date* takes short forms.
- What is pasted, synchronized or already there is never converted.

## How it is shown

- With live preview, the words become a label unless the cursor is in them. A click on it opens
  the form. It says `Overdue 27 Dec`,
  `Today, 21:00`, `Tomorrow`, `Fri 1 Jan`. Overdue has the warning colour and also says so.
- A done task shows its date in grey, never as overdue.
- The formatted note and the [PDF](0031-pdf.md) show the date in full, as "Fri 1 Jan 2027":
  "tomorrow" would be wrong the day after.

## Today

A row above the folders in every app, with the number of tasks that are due. It opens with a
click, `Ctrl+G`, or `g` in the list of the terminal.

    Overdue
    [ ] Fix the drip line            27 Dec   Balcony garden
    Today
    [ ] Pay rent                      21:00   Tasks
    [ ] Call the plumber                      Boiler
    > Next 7 days  4

- Overdue, oldest first; today, by time; and the next seven days, folded.
- `Space` or a click ticks a task, which stays in sight until leaving. `Ctrl+E`, or a click on
  the date, moves it. `Enter`, or a click on the text, opens the note there. `Ctrl+Z` undoes.
- *Add a task* writes it at the end of the note `Tasks`, which is made when needed and can be
  another in the settings. It is due today unless it says otherwise.
- Nothing changes a date by itself. The view follows midnight and changes from other devices.
- It takes the place of the notes, not a tab, and closing it leaves them as they were.
- A change is made on the line that was shown. If the note changed meanwhile and that line is
  not there, nothing is written and the view is read again.

## Step 2: repeating

- Ticking it moves `due:` to the next date on the same line, still unticked, and says which.
  There is no history. In *Today* it stays in sight, ticked, with the next date; ticking it
  there again brings it back.
- It can be typed at the end of a task, as its date can, in either language and in any order
  with a day and an hour: "every friday 9pm", "every 2 weeks", "every other day", "daily",
  "every month on the 14th", "every 14 jan"; "cada viernes", "todos los días a las 9",
  "cada 2 semanas", "el 14 de cada mes", "día por medio" or "día de por medio".
- Without a day it begins with the next one that comes, which may be today. What the words
  above cannot say is left alone, such as "every weekday" or "every friday and monday".
- The field of *Set Date* is for the date only, and the task keeps how it repeats.
- Its label says so: "Fri 1 Jan, every month". Only a task with a date repeats, so one whose
  date is taken away is ticked for good.
- `every:` skips what was missed: a monthly rent ticked two months late goes to the next
  date that is not past. `after:` counts from today.
- Units are days, weeks, months and years. A month that is too short uses its last day; the
  app writes `every:month:31` so that the next one is the 31st again, until the task is moved
  to another day.
- Two devices that tick the same `every:` task without a connection usually write the same,
  so nothing conflicts. With `after:` they may differ if done on different days, and then
  both versions are kept, as with any other change.
- An earlier version of the app would tick such a task for good. All apps get this in the
  same release, whose notes say to update every device.

## Step 3: reminders

In [a specification of its own](0036-reminders.md).

## Commands and agents

- `mandua today` prints the same list; `mandua add "Pay rent tomorrow"` adds to `Tasks`.
- Agents can list tasks by date, add, tick and move them, by the same rules. An edit of a
  task that changed since it was read is refused.

## Not included

Habits, priorities, tags, assigning, boards, timelines, durations, a calendar of the month,
calendar files, and history. The words leave room for them.

## Acceptance criteria

- Each app sets today, tomorrow, next week and no date in the steps told above.
- Every word is kept by every edit of the apps, including those of later steps.
- A table of phrases in both languages, with those that must not be taken as dates, gives the
  expected result, also around midnight, the end of a year and a change of the clock.
- Ticking, moving and undoing from *Today* work on open, closed and just changed notes.
- With 10,000 notes, *Today* opens in less than 100 ms and typing is as fast as without it.
- Two devices that tick and move the same tasks without a connection lose nothing.
