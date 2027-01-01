# 0024: An installed program that says where things are

Status: accepted

Setting up a server, two devices and an agent took a user through eight snags. They
had three causes: a folder that is not connected looked like one that is, commands
ended with homework, sometimes for another computer, and every `make` command had a
folder of its own by default. This changes all three.

## 1. Where notes go is always shown

- Both apps show the folder and how it is, such as `~/notes  Synced just now`. A
  folder that was never connected says *On this computer only*; in the desktop app
  clicking that connects it.
- Agents are told the folder and whether it is connected when they start. The first
  time one changes notes in a folder that is not connected, the result says that
  they stay on this computer and how to connect it. Later results do not repeat it.
- The same action has one name everywhere: *Connect to Server*. The screens speak of
  encrypting notes, not of vaults.

## 2. Commands finish the job

- Updating a server says that the devices go on by themselves, and that one that needs
  something says so. It does not print the code; `code` does.
- Installing one offers to connect the notes of this computer, without pasting the
  code, also if they were connected to another. The code is printed for other devices.
- Without the name of a computer it is for this one. If the notes of this one have
  theirs elsewhere, it says where and how to update that one, and asks before making a
  second. Without a terminal it stops, unless `--yes` is given.
- Installing an agent offers to add Mandu'a to Claude Code, on the computer where
  the agent runs. If it is not there, what to do is printed under the name of that
  computer. An entry that already points at the same place is left alone; another is
  replaced only after asking.
- Before readable notes are put on the computer of the sync server, it says what that
  means and asks. Without a terminal it stops, unless `--yes` is given.
- Questions have an answer by default and are asked in a terminal only.

## 3. One program

`make install` puts it in `~/.local`, needing neither `sudo` nor Docker to run. Its
files are in `~/.local/lib/mandua`, with the libraries and fonts that a computer may
lack; `~/.local/bin/mandua` is a link, and the desktop app is in the menu.
`make uninstall` removes exactly that, never notes or preferences.

The five programs share one library of ours, `lib/libmandua.so`, with the core, sync and
what they are built on: encryption, networking and SQLite. A copy inside each program took
54 MB instead of 14, before the rest was made smaller too. The images for servers and
agents carry it too. It is not for other programs: nothing promises that its functions
stay the same.

Most of the size is libraries, so those are compiled here, for size, with only the
parts in use. `docker/dev.Dockerfile` has how:

- The desktop app contains its own wxWidgets: the one of Debian brings 19 MB to use a
  third of it. GTK, and what comes with it, is still the one of the system. New versions
  of wxWidgets are ours to take, as Debian does not do it for us.
- OpenSSL has what TLS 1.2 and 1.3 need, with the certificates of ordinary web servers.
  Older algorithms are out. Its recipe is the one of vcpkg with options added, so that
  updating it stays as simple.
- The library that draws diagrams keeps all of its kinds. Its pictures are hardly
  compressed, which makes drawing several times faster.
- Fonts keep all of their characters, without alternative shapes.
- Nothing is compressed to be unpacked at the start, as opening would take longer.

| Command | Action |
| --- | --- |
| `mandua [folder]` | Open the terminal app |
| `mandua gui [folder]` | Open the desktop app |
| `mandua folder [folder]` | Show or choose the folder of notes |
| `mandua connect [folder]` | Connect it to a server |
| `mandua sync [folder]` | Synchronize now |
| `mandua status [folder]` | Tell how everything is, and how to fix what is not |
| `mandua agent install\|uninstall [you@host]` | Let AI agents use the notes, here or there |
| `mandua server install\|code\|backup\|restore\|uninstall [you@host]` | Manage a server |
| `mandua mcp [--read-only] [folder]` | The MCP server, for agents to start |

- **One folder.** It is remembered in `~/.config/mandua/config` and used by the apps,
  the commands, agents and `make`, unless another is named. It is `~/mandua-notes`
  until chosen. Choosing one moves nothing, and says so.
- `status` shows this computer, the folder, the server and Claude Code. Each problem
  has the command that fixes it, and makes the exit status 1. It changes nothing.
- An agent on this computer runs without Docker, on the remembered folder. On another
  one it is installed as in [0023](0023-agents-elsewhere.md).
- `mandua <folder> list|show|put|delete|restore|search|sync` keep working for scripts.
- Docker is still needed for `mandua server` and here to send programs to another computer, but not for
  the always-on device that the app sets up ([0021](0021-easy-sync-setup.md#set-up-by-the-app)). That
  one is for x86_64 and glibc 2.38 too, so neither Debian 12 nor Ubuntu 22.04 serve.

Accepted costs: the programs need x86_64 and glibc 2.38, which installing checks; the
MCP server loses the isolation of a container, though it still reaches only the
folder it is given.

Packages to download are in [spec 0029](0029-releases.md).

Not included: choosing the folder from the apps, connecting a
device without the passphrase, a list of devices.

## Acceptance criteria

- In both apps and over MCP, tests tell a folder that is not connected from one that
  is, and see it change when it is connected.
- Installing, updating and registering an agent are run against a throwaway server,
  home directory and stand-in for Claude Code, including refusing.
- The installed programs run without Docker from a home directory with a space in its
  name, and the desktop app looks the same as from the source.
- `status` finds: no connection, no answer, an agent on another folder, an agent
  whose program is missing.
- The five programs and their library take less than 13 MB, wxWidgets included, and
  everything that is installed less than 38 MB.
- Uninstalling leaves the notes and preferences.
