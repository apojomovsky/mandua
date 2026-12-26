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
| Synced just now, Synced 20 s ago | Everything was the same on both sides then |
| Changes to send | A saved change has not reached the server yet |
| Syncing | One is running |
| Offline | The server could not be reached |
| Sync error | The server was reached, or could be, but it failed |
| Auto sync off | Contact happens only on request |

- What arrives is named, as in *Received Groceries*, and so is what was removed.
- When both versions of a note were kept, both apps say where the other one is until
  `Esc` is pressed.
- On the desktop, pointing at it shows the server, the time of the last success and the error.
  Clicking it synchronizes now.
- The folder is shown beside it. One that was never set up says *On this computer only*.

## Acceptance criteria

- A change made on one device appears on another with both apps open.
- It takes about a second from being sent, and does not wait for the minute.
- A device is not woken by its own changes.
- Bursts of changes cause one synchronization.
- A pending change is sent when the interface exits.
- An unresponsive server cannot keep an interface from closing.
- Agents can synchronize and learn what changed.
