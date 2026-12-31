# AI agents

Agents use your notes through [MCP](https://modelcontextprotocol.io).

```sh
mandua agent install             # Agents of this computer
mandua agent install you@host    # Agents of another one
mandua agent install --read-only # Can read and search notes, but not change them
```

It offers to add Mandu'a to Claude Code where the agent runs, and prints the configuration
for other clients. Agents can list, find, search, read, create, edit, append to, rename and
trash notes, create, rename and trash folders, follow their links and backlinks, attach and
read files, list, add, tick, delete and move tasks between days and [lists](writing.md#tasks-and-lists), and
synchronize, as described in the [MCP specification](../specs/0006-mcp-server.md). An edit is refused if the note changed since
the agent read it, and trashed notes stay in the trash, which
agents can list and restore from, but never erase. Your client can send what it reads
to its model provider: connect only clients you trust with your notes.

The other computer does not need the program, only Docker and an x86_64 processor. This one
needs Docker too, to send it what it needs. Installing asks for the connection code and the
passphrase, once, and that computer then has its own synchronized copy of the notes,
readable, in `mandua-notes` in the home directory or in `--dir`. The sync server still
cannot read them, unless it is on that same computer: then you are asked first. Agents wait
up to ten seconds for the latest notes, and are told when the notes may be out of date, or
when they are not connected to a server.

| Command | Action |
| --- | --- |
| `mandua agent install you@host` | Install, or update without asking for the code |
| `mandua agent install you@host --setup` | Ask for the code again, if the server moved |
| `mandua agent uninstall [you@host]` | Remove it, but not the notes |

`--read-only` does not limit an agent that can also run commands there. See [agents on
another computer](../specs/0023-agents-elsewhere.md).
