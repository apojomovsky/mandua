# Files and backups

## Notes on disk

Every `.md` file in the notes directory and its folders is a note, so an existing
Markdown folder can be opened directly. Name a new note `projects/Roadmap` to put
it in a folder. Hidden files, symbolic links and names containing backslashes or
control characters are ignored. If a file changed on disk while you were editing
it, your version is saved as `<name>-conflict` and the other is kept.
Both say *2 versions* in the list until you choose one with *Keep This One*; the other goes to the
trash.

## The trash

What you delete waits in the trash: notes, folders, lists, and what another device deleted. The
trash can opens it: beside the settings on the computer, at the top of *Notes* on the phone. There
you read each thing before deciding.

| | Desktop | Terminal |
| --- | --- | --- |
| Open it | `Alt+Delete` | `D`, `Alt+Delete` |
| Restore | `U` | `u` |
| Mark several | `Space`, or click with `Ctrl` or `Shift` | `Space` |
| Erase for good | `D`, `Delete` | `d`, `Delete` |
| Empty | `E` | `e` |
| Find by name | `/` | `/` |

*Erase from the trash* in the settings says how long things stay: only until you say so, as it
comes, or 7, 30 or 90 days, a year, or any number of days from 7 to 3650. Before something is
erased, the trash shows for at least a week how many days it has left. Each device has its own
trash and its own time.

Restoring replaces nothing. Erasing always asks. *Restore Last Trashed* puts back what was last
deleted on this device, and then the one before. Commands do the same:

```sh
mandua trash                  # lists it, the latest first
mandua trash restore Plan     # puts back the latest with that name; replaces nothing
mandua trash empty            # erases all of it for good, after asking
```

Each deletion has a folder of its own in `.trash/`, named by its time in UTC. Each device has
its own trash, so erasing on one leaves the others as they are.

## The folder of notes

Your notes are in `~/mandua-notes`. `mandua folder ~/other` chooses another folder, which the
desktop and terminal apps, the commands and agents then use. Nothing is moved. To use another
folder just once, add it to the command: `mandua gui ~/other`.

| Place | What |
| --- | --- |
| `<notes>/` | Notes, with attachments in `assets/` and deleted ones in `.trash/` |
| `<notes>/Tasks.md`, `<notes>/Tasks/` | The Inbox and the [lists of tasks](writing.md#tasks-and-lists), as notes |
| `<notes>/.mandua/` | Settings, open tabs, search index, record of the synchronization |
| `~/.local/state/mandua/` | The token and key of the server, readable only by you |
| `~/.config/mandua/config` | Which folder is the main one |
| `~/.config/autostart/mandua.desktop` | Only with [*Start when I log in*](sync.md#while-you-work) |
| `~/.config/autostart/mandua-remind.desktop` | Only with [reminders](writing.md#reminders) also when Mandu'a is closed |

Notes are **not encrypted** on your own devices, and neither is the search index. Use disk
encryption if you need that. On a phone, everything is in the private folder of the app.

The index, `.mandua/index.sqlite`, can always be made again: if it is damaged, delete it and
search.

## Backing up a computer

Copy the folder of notes, hidden files included. That has the notes and the settings, but not
the key. To restore it on a new computer, copy the folder back and run `mandua connect`: only
what differs is sent or received.

## Backing up the server

`mandua server backup you@host` brings a copy here, and `mandua server restore` goes back to
one. Everything the server keeps is in one directory. To include it in backups of your own,
copy its `backup.sqlite`, which that command or `mandua-server /data backup` renews: a live
`server.sqlite` may be copied halfway through a change. After going back to a copy,
synchronize the most up-to-date device first.

The reasons are in [where things are kept](../specs/0025-where-things-are-kept.md).
