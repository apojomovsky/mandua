# 0023: Agents on another computer

Status: accepted

Lets an AI agent on any computer use the notes, with one command to install what it
needs. Extends the [MCP server](0006-mcp-server.md) and the
[easy set-up](0021-easy-sync-setup.md). The `make agent-*` commands below work from the
source; the installed program has them as `mandua agent ...`, see
[spec 0024](0024-installed-program.md).

## How it works

The computer of the agent is one more device: it has a synchronized copy of the
notes, and the MCP server runs there, started by the agent.

| | For | Against |
| --- | --- | --- |
| **A synchronized copy beside the agent** (chosen) | The sync server still cannot read notes; fast; works offline | That computer holds readable notes |
| MCP in the sync server | Nothing to install for the agent | The server would need the passphrase, and whoever enters it reads everything |
| MCP through SSH to a device with notes | No copy | That device must be on; the agent gets a login there |

Not included: limiting an agent to some folders, computers that are not x86_64 or
have no Docker, rootless Docker.

## Installing

    make agent-install HOST=you@host [DIR=...] [READ_ONLY=1] [SETUP=1]

Without `HOST`, it installs on this computer. `DIR` is the folder of notes there and
defaults to `mandua-notes` in the home directory, which the apps use too.

1. Checks that computer first and changes nothing if something is missing: Docker
   usable without `sudo`, x86_64, a `DIR` that can be written to. The home
   directory itself, or one that contains it, is refused, as all of it would be sent.
2. Copies a small image over SSH.
3. Unless the folder is already set up, asks for the connection code and the
   passphrase, hidden, and synchronizes. They are typed into the program on that
   computer: they are in no command, environment or file of ours, and never pass
   through the agent. If the folder has files, it first says that they will be
   combined with the notes of the server.
4. Writes one file, `~/.local/bin/mandua-mcp`, which starts the MCP server in a
   container as the user, with a read-only system and no privileges.
5. Starts it as an agent would and synchronizes once. Then prints the configuration
   for MCP clients, and the command that adds it to Claude Code.

- Running it again updates the program and asks nothing. The launcher names the
  exact version, and is replaced only after the new one has answered.
- Images of earlier versions are removed, unless an agent still runs one.
- `SETUP=1` asks for the code again, for a server that moved.
- A file of that name that these commands did not write is never replaced.
- `make agent-uninstall [HOST=...]` removes the launcher and the image. The notes stay,
  with the key to synchronize them, and it says where.

## Fresh notes

- The first tool call waits until the notes were synchronized, at most ten seconds
  after the server started. Later calls do not wait.
- While the last synchronization failed, or the first one is not over, every
  result has a `warning` saying that notes may be missing or old. Failed calls say
  it too: a note may only seem not to exist.
- Notes can still be read and changed then. Changes are sent once the server answers.
- With *Automatic sync* off nothing waits or warns. A folder that was never set up
  does not wait; what agents are told is in [0024](0024-installed-program.md).

## Read-only agents

- `mandua-mcp <notes> --read-only` offers only the tools that change nothing, and
  `sync_notes`. Calling another one is refused with an explanation.
- It is chosen in the configuration of each client, so that one computer can have
  agents of both kinds. `READ_ONLY=1` prints that configuration, for
  `make mcp-config` too.
- It limits what goes through MCP. An agent that can also run commands on that
  computer can still change the files.

## Acceptance criteria

- On a throwaway server and home directory: installing, using, updating, setting up
  again and uninstalling work, and refusals change nothing.
- A note written by the agent reaches another device, and one written there is in
  the first answer the agent gets.
- With the server stopped, answers arrive within the wait and have the warning.
- Neither the code nor the passphrase is in the launcher or known to Docker.
- A read-only agent is not offered, and cannot use, a tool that changes notes.

Installing on a second computer can only be verified with the user.
