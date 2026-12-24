# 0012: Sync setup in the desktop app

Status: replaced by the [setup of both apps](0021-easy-sync-setup.md)

## Scope

A notes folder can be connected to a server from the desktop app, with the same
result as `mandua <notes> sync setup` (see [sync](0008-sync.md)). It is reached
through *Connect to Server* in the File menu or command palette, from the settings, or
by asking to *Sync Now* before being set up.

Disconnecting, changing a passphrase and managing devices are not included.

## Steps

1. Server address, server token, and whether to accept unencrypted HTTP. An
   existing configuration is filled in.
2. If the server has a vault, its passphrase or recovery key. Otherwise a new
   passphrase, typed twice.
3. For a new vault only, the recovery key. It can be copied, and the dialog does
   not close until the user confirms having saved it.

Synchronization starts as soon as setup finishes.

## Behaviour

- Secrets are hidden while typed.
- The window keeps responding while the server is contacted. Waiting can be
  cancelled, except while a vault is being created.
- A failure is explained in the dialog, which keeps what was typed.
- Cancelling leaves the folder as it was.

## Network

The development container of the desktop app uses the host network, since a
server can be chosen at any time. The app contacts only that server, and nothing
until one is set up. The terminal and MCP containers still have no network until
their folder is set up.

## Acceptance criteria

- A first device can create the vault and another can join it.
- A wrong passphrase or token is refused without configuring the folder.
- Notes synchronize after setup without restarting the app.
