# Android app

The same notes on a phone with Android 11 or newer and a 64-bit ARM processor: folders,
search, editing with formats and diagrams drawn in place, the formatted view and
synchronization.

It is tested in an emulator, and has been tried on very few real phones. Please
[tell us](https://github.com/apojomovsky/mandua/issues) how it goes on yours.

## Installing

Download `mandua-android-arm64.apk` from the
[latest release](https://github.com/apojomovsky/mandua/releases/latest) on the phone, open
it, and allow the installation when Android asks. Installing a newer one over it keeps your
notes. It does not update by itself.

## Using it

- The bar at the bottom goes to *Home*, *Notes* and [*Tasks*](writing.md#tasks-and-lists), with how
  many are due. *Home* has the last note, what is due and the notes that changed lately; its
  button adds a task or a note.
- *New Note* opens a blank page to write at once. Its first line becomes its name when you go to the next
  line or leave, and only that time: later, *Rename Note* changes it. A page where nothing was written is
  not kept.
- Hold the icon of the app for *New Note* and *New Task*, once you have opened it for the first time.
- In *Tasks*, choose a list at the top, and add to it at the bottom. Touch and hold a task to move
  it to another list. The menu makes a new list, and renames one.
- The button with an arrow and lines, above the list, sorts notes and folders by name or by last
  change.
- Touch and hold a note or folder to rename it or put it in the trash. *Move to Folder...*
  moves a note; a `/` in the name of a folder moves the folder. *Undo* brings it back.
- *Select*, in that same menu, marks the note. Tap others, and move or delete them all together.
- The trash can at the top has [what was deleted](files.md#the-trash), to read, restore or erase.
  Touch and hold to mark several.
- The magnifying glass finds notes by name and text.
- The eye switches to the formatted note, and the menu beside it has the rest.
- On a tablet on its side, the list of notes stays beside the open one, and the bar is at the top. The
  button with two panels hides the list.
- With a keyboard connected, the keys are those of the desktop: `Ctrl+P` finds a note, `Ctrl+N` makes
  one, `Alt+N` adds a task, `Ctrl+G` goes to the tasks and `Ctrl+B` hides the list. The arrows move
  through the lists, and `Space` ticks a task.
- A tap on a diagram shows its source; one on the picture then opens it, to zoom and move
  around.
- With the cursor on a task, *Today*, *Tomorrow* and *Date...* above the keyboard give it a
  date. *Time and Reminders...*, there too, or a tap on the date changes it. Tasks with an hour
  [remind](writing.md#reminders) you, also with the app closed.
- *Save a Copy* and *Bring Back a Copy*, in the settings, [keep all notes in one
  file](sync.md#a-copy-in-one-file).
- *Export to PDF*, in the menu of a note, makes a file to share with another app or to save.
- Notes are saved as you type.

Tabs, panes, the command palette and Vim mode are only on a computer.

## Synchronizing

With a computer that has Mandu'a, choose there *Devices*, *Add a Phone* and point the camera of the phone at
the code: [the steps](sync.md#your-phone-and-your-computer).

With a [server](sync.md#with-an-always-on-device) of yours, choose *Devices*, *I Have a Code* in the settings,
and paste a code of it. The phone has to reach it: connect it at home. Later it can also synchronize [from
elsewhere](sync.md#away-from-home), if you choose so. From Android 17 on, the phone
asks whether the app may find *nearby devices*: allow it, as a server at home is one of them,
and is out of reach otherwise. While the app is open changes
arrive at once. Otherwise they do when Android allows it, every 15 minutes at best.

**Removing the app deletes the notes that were not synchronized.** The app leaves them out of
Android's own backups, because those would not be encrypted by you.

## Trying it in an emulator

From the [source](development.md), with nothing to install but Docker:

```sh
make android        # Build it and open it; close the window to finish
make android-reset  # Forget the emulated phone with its notes
```

The first time it builds an image of about 16 GB, which **accepts the licences of the
Android SDK** for you. The emulator needs an x86_64 computer with `/dev/kvm`. Its notes stay
from one time to the next. From the emulator, this computer is `10.0.2.2`.

See the [specification](../specs/0028-android-app.md) for what it does and why.
