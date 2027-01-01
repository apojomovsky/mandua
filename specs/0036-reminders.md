# 0036: Reminders

Status: accepted

The third step of [tasks with dates](0032-tasks.md): being told when a task is due, on the
phone, on Linux and on Windows, also while the window of the app is closed.

## When

- A task with an hour reminds at that hour, with nothing else to write.
- A task with only a day does not, unless it asks for it.
- One word in the task changes that, and may ask for several.

| Word | Meaning |
| --- | --- |
| none, with `at:21:00` | At 21:00 |
| none, without `at:` | No reminder |
| `remind:10m`, `remind:1h` | That long before the hour; needs `at:` |
| `remind:1d`, `remind:2w` | Days or weeks before, at the hour of the task, or at 09:00 without one |
| `remind:09:00` | At that time of the day when it is due |
| `remind:0m,1h,1d` | Several times: at the hour (`0m`), 1 hour and 1 day before |
| `remind:no` | Never |

- What is not understood is ordinary text, as with the other words. Earlier versions of the
  app leave the word alone.
- A task that repeats keeps its word, and the next one reminds in the same way.
- The hour is that of the device, so one that travels reminds at 21:00 of where it is.

## In the date form

A line *Remind* below the hours, in the three apps:

- With an hour: *At the time*, *10 min*, *30 min*, *1 hour* and *1 day* before, or *No*.
- Without one: *At 09:00*, *At 18:00*, or *No*.
- Any of them can be chosen at once, as in a calendar app. *No* takes all of them off.
- `Tab` goes there after the time, the arrows move, and `Space` chooses.
- *Add...*, the last one, asks for any other length: a number, and minutes, hours, days or
  weeks. Without an hour there are only days and weeks, and it says that they are at 09:00.
  What is added is chosen, and stays among the others while the form is open.
- There, digits and `Up` and `Down` change the number, `Left` and `Right` the unit, `Enter`
  adds it and `Esc` leaves it. Setting the date adds it too.
- On the phone, the hours and the reminders stay in sight below the calendar, and nothing
  closes the form but its button. *Other...* opens a clock for any hour. If notifications are
  off, the form says so.
- The last line says it when it is not the usual: "Fri 1 Jan 2027, 21:00, reminds 1 hour
  before". So does the label in the note.
- Typing any length in the note works too, up to three digits: `remind:45m`.

## The notification

    Pay rent
    Today, 21:00 - Tasks                       [Done]  [In an hour]

- A click opens the note at the task.
- *Done* ticks it by the same rules as *Today*: if the task is no longer as it was, nothing
  is written, and the app opens there instead. One that repeats moves to its next date. On
  the phone, where a button may not open an app, a notification says that it changed.
- *In an hour* reminds again on this device only, and changes nothing in the note. Moving or
  ticking the task forgets it.
- Ticking, moving or removing the task takes the notification away. On another device, that
  happens once it synchronizes.
- A task with several reminders has one notification at a time: the next one takes the place
  of the one before.
- Several at the same minute are one for each task up to three, and then one that says how
  many and opens *Today*.

## What was missed

- If the device was off, asleep or without the app running, what was missed in the last 12
  hours is told on coming back: one task by its name, several in one notification that opens
  *Today*.
- Older ones are not told: *Today* has them as overdue.
- Each reminder is told once by each device. What was told is kept in that device and is not
  synchronized.

## Each device by itself

The server cannot read the notes, so it cannot remind. A phone and a computer that are both
on will both remind. *Settings > Reminders* turns them off on one device.

## On the phone

- On by default. It asks for permission to notify when the first task with a reminder is
  there, not before, and says why. If denied, the settings say so and offer to change it.
- Android may delay them, by more while the phone sleeps. *On the minute* in the settings
  leads to the permission for exact alarms, which only the user can give.
- They are set again after a restart, an update of the app, or a change of the hour or zone.
- With the phone locked, it says only that a task is due, unless the phone is set to show
  everything.
- The phone synchronizes in the background now and then, so tasks added elsewhere are known
  some time later.

## On Linux

- While the desktop app is open, it reminds.
- *Also when Mandu'a is closed* is off until the user turns it on. It adds a small program,
  `mandua-remind`, to those that start with the session, and starts it. Turning it off, or
  uninstalling, stops it and removes it.
- That program has no window. It sleeps until the next reminder or until a note changes, and
  writes only when *Done* is pressed. The test for it limits it to 15 MB of memory of its
  own, and to no work while nothing happens.
- If the folder of the notes is not there, as with a disk that is not connected yet, it waits
  for it, looking every five seconds, and never creates it.
- Only one of the two reminds when both run.
- It does **not** synchronize: a task added on the phone is known here after the app
  synchronizes. The phone reminds of it meanwhile.
- The notifications are those of the desktop, through D-Bus, with GIO, which GTK already
  brings. Without buttons, as in some desktops, a click still opens the note.

## On Windows

- While Mandu'a runs, it reminds, also with [its window closed](0042-windows.md#with-the-window-closed).
  The settings say so, and that *Start when I log in* has it always running. There is no second
  program: the app stays beside the clock already, and synchronizes too.
- The notifications are those of Windows, with the same buttons. They stay until they are touched,
  and *Do not disturb* and the settings of Windows for each app hold for them.
- It looks at the clock each minute at least, so it hears of a change of hour or zone, and of having
  slept, that late.
- One that is left after closing the app does nothing when touched: Windows would have to start the
  app for that, which needs more of it registered. What was told is not told again on opening it.
- Uninstalling leaves nothing registered.

## The other parts

- The terminal app has the line in its form, and does not notify by itself: the program above
  does.
- `mandua add "Pay rent friday 9pm remind:1h"` works. Agents see the reminder of each task,
  and can set it with the date, by the same rules.

## Approaches considered

| | For | Against |
| --- | --- | --- |
| **A program of its own on Linux** (chosen) | Small, no window, ends with the session | One more file to install |
| The desktop app hidden in the tray | Nothing new to install | Tens of megabytes all day; GNOME has no tray |
| A systemd timer for each reminder | Nothing runs meanwhile | Not on every system; a timer to rewrite at each change |
| On Windows, a program of its own too | Reminds without the app | Another one that runs all day, when the app beside the clock is enough |
| Asking the server to send them | Reaches a phone that sleeps | It would have to read the notes |

## Steps

1. The words, the form in the three apps, agents and the command line.
2. The phone.
3. Linux.

They are released together, as a form that promises a reminder must have one.

## Not included

- Sounds of our own, and quiet hours: the phone and the desktop have *Do not disturb*.
- Reminding by place.

## Acceptance criteria

- The time of each reminder is tested in the core: before the hour, across midnight, a change
  of zone and of summer time, repeated tasks, and what was missed.
- On an emulator: a reminder arrives with the app closed and after a restart; *Done* ticks the
  note; *In an hour* comes again; ticking the task takes the notification away.
- On Linux, with a stand-in for the desktop on a private bus: the same, with the app open,
  closed, and both programs running, where only one reminds.
- On a real Windows: a notification arrives, and *Done* ticks the note. `windows.yml`, started by
  hand, does it and leaves a picture.
- Turning it off leaves no program running and no file behind.
- Starting the desktop app takes no longer than before.
