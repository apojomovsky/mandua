# Automatic synchronization

## Status

Implemented.

## Scope

Once a notes folder is set up (see [sync](0008-sync.md)), the desktop, terminal
and MCP interfaces keep it synchronized by themselves. Setup is done in the CLI
or [the desktop app](0012-desktop-sync-setup.md).

## When it runs

- When the interface starts.
- A few seconds after the last local change. Continuous changes cannot postpone
  it indefinitely.
- Every minute, to receive changes made elsewhere.
- When asked: *Sync Now* on the desktop, `s` in the terminal list, `sync_notes`
  over MCP.
- On exit, if a change has not been sent yet. Exit waits at most five seconds.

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
- A folder that was never set up shows nothing and uses no network.
- The terminal app saves on leaving a note, so that is when an edit is sent.

## Connection status

The desktop status bar tells how the last contact with the server went:

| Shown | Meaning |
| --- | --- |
| Connected | The last synchronization succeeded |
| Syncing | One is running |
| Offline | The server could not be reached |
| Sync error | The server was reached, or could be, but it failed |
| Auto sync off | Contact happens only on request |

- Pointing at it shows the server, the time of the last success and the error.
  Clicking it synchronizes now.
- There is no permanent connection: a server that goes away or comes back is
  noticed at the next synchronization, within a minute.
- A folder that was never set up shows nothing.

## Acceptance criteria

- A change made on one device appears on another with both apps open.
- Bursts of changes cause one synchronization.
- A pending change is sent when the interface exits.
- An unresponsive server cannot keep an interface from closing.
- Agents can synchronize and learn what changed.
