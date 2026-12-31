# 0010: Automatic synchronization

Status: accepted

## Scope

Once a notes folder is set up (see [sync](0008-sync.md)), the desktop, terminal
and MCP interfaces keep it synchronized by themselves. Setup is done in the CLI
or [an app](0021-easy-sync-setup.md). The Android app does the same while it is open, and
when it is not, what Android allows ([spec 0028](0028-android-app.md)). "Both apps" below
are the desktop and the terminal ones.

## When it runs

- When the interface starts.
- One second after the last local change is saved. Continuous changes cannot
  postpone it beyond ten seconds.
- As soon as the server announces a change made elsewhere: each open interface keeps
  a request waiting there. What the device sent itself does not count.
- Every minute as well, for servers that cannot announce changes and for files
  changed here by other programs.
- When the server stops answering, and when it is back. It is tried after 5 seconds,
  then less and less often, down to once a minute.
- When asked: *Sync Now* on the desktop, `s` in the terminal list, `sync_notes`
  over MCP.
- On exit, if a change has not been sent yet, also when it was made as a
  synchronization ended. Exit waits at most five seconds.

Turning *Automatic sync* off in the settings leaves only the explicit requests.

## Behaviour

- Editing is never blocked: synchronization runs in the background.
- Notes without unsaved edits are reloaded when a change arrives. Unsaved edits
  stay on screen; if the same note changed underneath, saving writes a conflict
  copy, as for any external change.
- A failure, such as an unreachable server, is shown and retried later.
- Only one synchronization runs per folder. Others wait for their next turn.
- `sync_notes` reports what its own run moved, not what earlier background runs
  already did.
- A folder that was never set up uses no network, and both apps say that its notes are
  on this computer only.
- The announcement only says that something changed. What changed stays encrypted.

## Connection status

Both apps tell how things are, the desktop in its status bar and the terminal app
in its top row:

| Shown | Meaning |
| --- | --- |
| Up to date, Up to date 20 min ago | Everything was the same on both sides then |
| Changes to send | A saved change has not reached the server yet |
| Syncing | One is running |
| 2 files need a look | The rest is up to date, but these cannot be sent or received |
| Not connected | The server does not answer |
| Enter your passphrase, Connect again | It does not let this device in |
| Sync error | The server was reached, or could be, but it failed |
| Auto sync off | Contact happens only on request |

- The words are few, so that they are never cut: 26 letters fit in the sidebar.
- **When all is well, choosing the state synchronizes at once.** That is a click on the desktop, a
  tap on the phone, and `s` or a click in the terminal.
- **When something is wrong, it tells what**, in a small window, a sheet or a page: whether the notes
  are safe, how many changes wait, when it last went well, and one button that does something about
  it. The core writes it, so that all say the same.
- Files that were left out are listed there with their reasons, also those that are too large.
  Those that the next run settles are not told. `mandua sync` lists them all, and ends with 1.
- The command *Sync Now* tries at once in any case, except in the terminal, which has one key for both.
- What arrives is named, as in *Received Groceries*, and so is what was removed.
- If another device deletes a note that is open, its tab closes and a message stays until dismissed:
  *Plan was deleted on Pixel 8. It is in the trash*, with *Restore*, which brings it back on all
  devices. A note that only changed its name says nothing. Without knowing who, it says *on another
  device*.
- When both versions of a note were kept, both apps say where the other one is until
  `Esc` is pressed.
- On the desktop, pointing at it shows the server, the time of the last success and the error.
- The folder is shown beside it. One that was never set up says *On this computer only*.

## Acceptance criteria

- A change made on one device appears on another with both apps open.
- It takes about a second from being sent, and does not wait for the minute.
- A device is not woken by its own changes.
- Bursts of changes cause one synchronization.
- A pending change is sent when the interface exits.
- An unresponsive server cannot keep an interface from closing. The window of the desktop goes away at
  once and the app finishes sending without it; meanwhile it can be opened again.
- Agents can synchronize and learn what changed.
