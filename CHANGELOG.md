# Changes

## 0.2.0

- When a note cannot be saved, the apps say which one and why, as in "the disk is full", for as long
  as it is so. They try again every few seconds, without having to type.
- Devices find an always-on device again by themselves when its address in the local network changes, unless
  it runs in Docker.
- A note that changed in two places at once says *2 versions* in the list, on all your devices, and
  above its text, until you keep one. The other goes to the trash.
- If your notes folder is not there, as when its disk is not connected, Mandu'a says so and offers to
  look again or to choose another one. It used to begin with a new, empty one.
- Synchronizing with a disk that is disconnected meanwhile never deletes notes from your other
  devices.
- Files that cannot be sent or received, such as those over 32 MB, are named with the reason. The apps
  used to say that everything was up to date.
- When the synchronization has trouble, choosing its state says what is wrong, that your notes are safe
  and what to do. Its words are no longer cut.
- On the desktop, `Ctrl` and a click on a web address opens it in the browser. Links between brackets that
  lead to notes are followed in the editor too.
- Changing the date of a task begins on the date that it has. `Enter` without choosing another moved it to
  today.
- The buttons of the formats that are on where the cursor is are marked, on the desktop and the phone. Their
  tooltips tell the keys, *Insert File* is a button on the desktop too, and the help of `Ctrl+T` fits whole.
- On the desktop, undo takes away a word at a time, and no longer all that was typed without a pause.
- *Devices* and *Add Another Device* ask for your passphrase when an update needs it, and a device that
  was removed says so when it is connected again.
- A connection code that was used or is old says so at once, before asking for the passphrase, and one
  can go back from there to give another code.
- The window of the desktop closes at once, also if the always-on device does not answer.
- Searching the list finds notes whatever the accents and the order of the words, some of which may be in
  the name and others in the text.
- Renaming a note also changes the title at its top, if that was its old name.
- *Find in Note* on the desktop brings what it found into view.
- Links to a heading, as `[[Note#Heading]]`, lead to it. Backlinks and what is found in the text open the
  note at their line, in the formatted text too.
- When another device deletes a note that is open, it says which device did, and that the note is in the
  trash, until it is dismissed. *Restore* brings it back on all devices.
- Folders stay folded after creating a note and after starting again. *Collapse All Folders* folds them
  all at once.
- On the phone, changing the language changes every text at once. In Spanish, *Miércoles* and *Sábado*
  have their accents.
- Long names are cut in the middle, and the desktop shows the whole path under the pointer. Tabs and
  results in the text show the folder of notes with the same name.
- On Windows, a note that stays out because of its name is told by that name.
- *Save Recovery Sheet...*, where the recovery key is shown, makes a page to print, with the key and how
  to use it.
- On the phone, *Find* or the settings opened right after leaving a note no longer close by themselves.
- Tasks can be deleted from their lists, and brought back. One that is added or moved out of sight says where it went.
- On the phone, the question about notifications waits until you finish typing.
- Links to notes that do not exist yet look dimmed, and following one says that it created the note and
  offers *Undo*.
- The foot of the desktop says whether the note is saved.
- A saved copy no longer has, once in a while, the date of a note two seconds early.
- *Sort Notes...* lists notes and folders by name or by last change, in both directions, on each
  device as you like. *Chapter 2* now comes before *Chapter 10*, and ñ after n.
- Renaming a note no longer makes those that link to it look newly changed.
- *Move to Folder...* moves a note to a folder that you find by some letters, or to a new one, and
  *Undo* takes it back. On the desktop, `Ctrl` or `Shift` with a click chooses several notes to move or
  delete together, dragging reaches folders out of sight, and `Delete` goes on to the next note.
- *Reopen Closed Tab* is in the *Go* menu, with the other commands of tabs.
- On the desktop, *Replace in Note...* (`Ctrl+H`) replaces one match or all of them, and one `Ctrl+Z` undoes it.
  Finding marks every match, has buttons, and goes back to reading if you were.
- `Tab` and `Shift+Tab` move the items of a list in and out, with what is below them, and numbers count again.
  The phone has two buttons for it. `Backspace` where an item begins takes its whole mark away.
- In the terminal, the cursor is on the selected row of each list, for screen readers and magnifiers.
- Errors speak of your notes and your always-on device, not of vaults, servers and directories. A note
  that another program changed is told in the same words in every app.
- A PDF read aloud says which tasks are done, and which language it is in.
- On the desktop, the settings are in sections, so that nothing is out of sight.
- `Enter` in an empty item or quote leaves a blank line, so that what you write next is not part of it in
  other programs either.
- On the phone, the text below a diagram is no longer drawn over its lines while you edit it.
- The terminal app says that it copied, how many settings are below and in which mode you are while typing. The
  language is the first setting, and on quitting the cursor is yours again.
- On the desktop, `Tab` stops only where something can be done, and shows where it is. `Shift+F10` and the
  menu key open the menu of the selected note, folder or task.
- Tables show what the note says: an empty cell written as `||` no longer moves the ones after it under
  another column, code shows `|` without its backslash, and `[[Ana\|she]]` leads to *Ana*.
- On the desktop, the form of dates keeps its button on the screen with very large text, and the rest scrolls.
- *Table...* creates a table in a grid, and a click or a tap on a cell of a table opens it there, to write in it
  and to add, move or delete rows and columns. The arrows still go into its Markdown.
- A power cut while a note is saved leaves its old text or the new one, and never an empty note. Copies of your
  notes wait for the disk too.
- On the phone, a reminder is no longer lost, nor left on the screen after ticking its task, when something else
  changes at that very moment.
- On the phone, a screen reader reads the text of the note that is edited, ticks the task at the cursor, and says
  which tasks are done or overdue and the whole date of each day. Diagrams have buttons to zoom.
- The terminal app is readable in terminals with 16 colours, and uses none when `NO_COLOR` is set.
- The terminal app sends only what changes, which makes it quicker through a slow connection: about a hundred
  bytes for a letter in place of twenty thousand. `Ctrl+L` draws the screen again.
- On small phones, on their side and with large text, one sees what one writes, the days to choose and the
  titles of tasks.
- On Windows, closing the window can leave the app beside the clock, up to date with the other devices, and
  starting it again shows the window that is open.
- On the desktop, a screen reader says what each field, list, tab and setting is, and `Tab` no longer stops at
  lines and buttons that do nothing with the keyboard.
- On the phone, pulling a list down synchronizes.
- On the phone, the gesture for going back shows where it leads.
- On Linux, reminders with Mandu'a closed wait for a notes folder that is not there yet, as on a
  disk connected later.
- On the desktop, the buttons for reading and for both views light up at once.
- On the phone, a setting chosen right after another one no longer undoes it.
- The terminal app, with `Alt+H`, and the phone replace text in a note, one match or all of them.
- On the phone, what is found in a note is marked.
- *Start when I log in*, in the settings of the desktop app, on Linux and Windows: it starts with only
  its icon and no window. Starting the app twice at once no longer opens it twice.
- *Home* has no buttons at its foot: *Open another note...* follows the recent notes, also in the
  terminal app, and the settings are a gear beside the connection.
- The terminal app, with `Space`, and the phone, with *Select* in the menu of a note, choose several
  notes to move them or delete them together, with one *Undo*.
- On the desktop, a screen reader says the rows of *Home*, *Tasks*, the notes and the other lists as
  one moves through them.
- A task opens where it is, with a note and steps, on the desktop, in the terminal and on the phone:
  before, `Enter` or a tap went to its note, which is now `Ctrl+Enter`, `o` or *Open Note*. A closed
  one says how many steps are done. Agents can read and change them too.
- On a tablet on its side, the list of notes stays beside the open one and the lists beside the
  tasks, with *Home*, *Notes* and *Tasks* at the top.
- On Windows, a link or a picture in a note can no longer lead to a file out of the notes.
- With a keyboard connected, the phone app has the keys of the desktop.
- The keys that are given out after removing a device are sealed so that not even a future quantum
  computer would open them. **Update all your devices together**, the always-on one first: each asks for
  your passphrase once, and no note is erased. Versions before this one stop synchronizing until then.
- On Windows, tasks remind with a notification while Mandu'a runs, also with its window closed.
- **Synchronize from anywhere, without a VPN.** Connecting asks once whether to do it away from home
  too, through a relay that cannot read your notes, or only at home. *Devices* changes it.
- If you accepted a relay, a new device can be connected while you are away from home too.
- To synchronize away from home you can use [a relay of your own](docs/relay.md).
- **Connect your phone to your computer with the camera, without a server.** On the computer choose
  *Connect My Phone*, point the camera of the phone at the code, and type the number that the phone
  shows. Changes pass between both while the computer is on and Mandu'a runs.
- On the desktop, the recovery key is seen whole when you save it.
- A second server on the same port says that it cannot listen there, instead of taking some of the
  connections of the first.
- Everything about devices is in one window, *Devices*: add a phone, a computer or an always-on device,
  give a code, and see those that are connected. It takes the place of four commands.
- The app for Linux sets up an always-on device by itself: give the address of a computer with Linux and
  SSH, and your user and password there. It needs no Docker, and the devices that were connected go on
  without doing anything.
- *Devices* says at which address the device that shares your notes is, and where it was last if it does not
  answer.
- When the app is newer than an always-on device that it set up, *Devices* says so, and *Update It* updates
  it with the password of that computer. Its data is copied first, and the version of before goes on if the
  new one does not start.
- *Disconnect...*, beside this device in *Devices*, stops sharing its notes, which stay on it. The others take
  it off their lists by themselves.
- If the computer of an always-on device was installed anew, a button says so, and there is no file to edit.
- Another computer is connected like a phone: a short code typed there and a number typed back, with the
  passphrase only on the one that has the notes. For one that is not in the same Wi-Fi there is the long code.
- Connecting the first device takes less: the passphrase is typed once, and seen; saving the recovery sheet
  is enough to go on; and the number of the phone needs no Enter. Then it asks about away from home.
- If no other device works any more, a computer can begin again with its notes and the others are added
  to it. A phone that is connected can change to another computer, after asking.
- When an always-on device no longer knows a device, or was installed anew, the app goes straight to
  where the new code is given, and a phone can also use the code that the computer shows. Before, it
  insisted on the old passphrase.
- A connection code pasted where the passphrase goes is understood.
- `mandua server install` asks before making a second always-on device by mistake, tells where yours
  is, and connects again the notes of this computer.
- On the phone, *New Note* opens a blank page with the keyboard ready, and asks for no name: the first line
  gives it, once. Nothing typed is lost if the app closes before, and an empty page leaves no note. Holding
  the icon of the app offers *New Note* and *New Task*.
- On the desktop and in the terminal, searching the list shows each note with its folder and the lines found,
  from the top and with how many there are. Choosing a line opens the note there, ready to type, and `Esc`
  brings the folders back as they were. *Quick Open* says when more notes have the words, and leads to them.
- On the desktop and in the terminal, *Back* (`Alt+←`) returns to where you were before following a link,
  choosing a result or changing note, also if you closed it, and *Forward* (`Alt+→`) goes there again. Those
  keys no longer change of tab: `Ctrl+PageUp` and `Ctrl+PageDown` do, and `Ctrl+Tab` on the desktop.

## 0.1.1

- An older version of a note that comes back, as after restoring the always-on device, no longer
  replaces what was written since. Edits made apart are kept in two files.
- Only somebody who knows your passphrase can add a device. A stolen device or a connection code is
  not enough.
- A device that was removed stays out, also after restoring the always-on device from a backup.
- A damaged file on the always-on device no longer stops the rest. It is told, and a device that has
  the file sends it again.
- On Windows, a note whose name Windows does not allow is left out, and the app says which one.
- A name that is too long for a device, or any other trouble with one file, no longer stops the rest.
- Many connections, also of a stolen device, no longer keep your devices from the always-on device.
- On the phone, *Move to Trash* in a note takes the one on the screen, also after following a link,
  duplicating or renaming.
- On the phone, touching a finished link offers to open it, and completing one no longer breaks it.
- On the phone, the keyboard goes away on leaving a note.
- In the terminal, the menus no longer rename, copy or delete a note that is not in sight while
  *Home* or *Tasks* is shown.
- Notes have the date of their last change on every device, and also when they come back from a copy.
  Before, it was the day on which they arrived.
- When only your passphrase is missing after an update, or a device was removed, the apps say so
  instead of telling a failure. Touching it opens what is needed.
- Asking a command for help, as in `mandua folder --help`, only shows it. Before, that made a folder
  with that name for your notes, saved a copy or added a task.
- What you write without a pause is saved every few seconds, and not only when you stop.
- *Devices* lists every device that has access, also one that says nothing about itself.
- **To update:** synchronize every device, update the always-on device and then the others, and
  enter your passphrase once on each. A device that you update only after removing another one asks
  for a new connection code. Versions 0.1.0 and 0.1.1 do not synchronize with each other.

## 0.1.0

The first release.

- Desktop app for Linux: tabs, split panes, formatting while you type, diagrams, backlinks.
- Code blocks with colours for a dozen languages, in every app and in PDF files.
- A preview of the desktop app for Windows, without reminders nor the icon beside the clock yet.
- Terminal app with the same features, for keyboard and mouse.
- Tasks in lists of their own or in notes, with dates, repeated tasks, and reminders on the phone
  and on Linux.
- A home with what is due and the last notes, under the logo, which in a new folder says where notes are kept.
- A list of your devices, with what each one is and when it was last seen. A lost one can be removed:
  it gets nothing new, and connects again only if you let it.
- On Linux, closing the window leaves the app beside the icons of the system, so that your devices
  stay up to date. It asks the first time.
- Save a copy of all notes in one `.zip` file and bring it back, which never replaces a note.
- A trash for each device, where each deletion is listed, read, restored or erased on its own,
  and is kept for ever or for as many days as you choose.
- Export to PDF, for paper or for a phone, from every app and from the command line.
- Android app. It asks for access to nearby devices, to reach your server.
- In English and Latin American Spanish, and light or dark, as the system is.
- A server of your own with end-to-end encryption, installed with one command. Each device joins with
  a code of its own, which lasts a day.
- An MCP server for AI agents, which can be read-only.

This is early software: keep a backup of your notes. The encryption design has had no security
audit, so do not expose the server to the internet: away from home, your devices reach it through a
VPN.

On Debian 13, Ubuntu 24.04 or newer, take the `.deb`. On other distributions with glibc 2.38 or
newer, take the AppImage, or the `tar.gz` to install it in your home directory. All are for
x86_64. The `.apk` is for Android 11 or newer.

The `.exe` is for Windows 10 or newer, and installs without an administrator. It is not signed yet,
so Windows says that it does not know who made it: choose *More info* and *Run anyway*.
