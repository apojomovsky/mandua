<p align="center">
  <picture>
    <source media="(prefers-color-scheme: dark)" srcset="assets/logo-dark.svg">
    <img src="assets/logo-light.svg" alt="Mandu'a" width="240">
  </picture>
</p>

# Mandu'a

Mandu'a is an offline-first note-taking application in early development. Notes are
plain Markdown files, with links between them, pictures, diagrams and full-text search.
There is a **desktop app**, a **terminal app**, an **Android app**, an **MCP server** for
AI agents and a small CLI, plus **end-to-end encrypted sync** with a server you host.

All of them share one core, so notes look and behave alike everywhere. The
[product specification](specs/0001-product.md) records the intended design.

## Getting started

On a computer it runs on x86_64 Linux with glibc 2.38 or newer, such as Ubuntu 24.04 or
Debian 13, and GTK 3 for the desktop app. There are no packages to download yet: building
needs Docker with a working daemon, Git and GNU Make. For a phone, see the [Android
app](#android-app).

```sh
make install     # Into ~/.local, without sudo; again to update
mandua           # Terminal app
mandua gui       # Desktop app, also in the applications menu
mandua status    # How everything is, and how to fix what is not
```

The first build takes a while and needs network access. Running it does not need
Docker. `make uninstall` removes the program, but not notes, preferences or the connection.

Your notes are in `~/mandua-notes`. `mandua folder ~/other` chooses another folder, which
the desktop and terminal apps, the commands and agents then use. Most commands also take a
folder at the end, for that time only. These apps always show which one is open, and
whether it is *On this computer only* or synchronized.

| To | Run |
| --- | --- |
| Have a [server](#sync) of your own | `mandua server install you@host` |
| Synchronize the notes of this computer with it | `mandua connect` |
| Let [AI agents](#use-from-agents-mcp) use them | `mandua agent install` |

## Desktop app

A sidebar of folders and notes next to tabbed editors in split panes. Drag a tab
or a sidebar note to a side of any pane to split it there, or to the middle to
add it to that pane; the landing place is highlighted and `Esc` cancels. Drag a
divider to resize, or double-click it to make both sides equal. A single click
in the sidebar opens a preview tab (italic) that the next one reuses; editing or
double-clicking keeps it. Right-click the sidebar, a tab or the text for common
actions. Open tabs and panes are restored on the next start. Shortcuts follow VS
Code:

| Key | Action |
| --- | --- |
| `Ctrl+P` | Find a note by name or text, or create it; `>` lists commands |
| `Ctrl+Shift+P` | Command palette |
| `Ctrl+N` | New note |
| `F2` | Rename the note; `/` moves it to a folder |
| `F12`, `Ctrl+click` | Follow the wiki link |
| `Ctrl+Shift+B` | Show or hide backlinks |
| `Ctrl+Shift+V` | Switch between the source and the formatted note |
| `Ctrl+K V` | Show the formatted note beside the source |
| `Ctrl+F` | Find in the note; `Enter` next, `Shift+Enter` previous |
| `Ctrl+Shift+F` | Search all notes; `Enter` opens the first result |
| `Ctrl+W`, `Ctrl+K Ctrl+W` | Close this tab, or all tabs |
| `Ctrl+Shift+T` | Reopen a closed tab |
| `Ctrl+Tab`, `Alt+1`–`9` | Switch tabs |
| `Ctrl+\` | Split to the right |
| `Ctrl+B` | Show or hide the sidebar |
| `Ctrl+=`, `Ctrl+-`, `Ctrl+0`, `Ctrl+scroll` | Zoom the whole window in, out or reset |
| `Ctrl+S` | Save now (edits are also saved automatically) |
| `Ctrl+Shift+D` | Move the open note to `.trash/` (asks first) |
| `Ctrl+,` | Settings |
| `Esc` | Leave search or find, or dismiss a notice |
| `Ctrl+Q` | Save and quit |

*New Folder* is the button beside `+`, and is also in the sidebar menus. An empty
folder can be removed from its menu; it is not synchronized until it holds a
note. Drag notes and folders onto a folder to move them, or below the last row to
take them out; `F2` renames the selected folder. Links follow. *Move to Trash*
moves a folder with everything in it to `.trash/`. *Open Containing Folder*
(`Alt+Shift+R`) shows a note in your file manager. See the
[folders specification](specs/0016-folders.md). *About Mandu'a* in the Help menu shows
the build and the library versions.

Settings are kept with the notes, in `.mandua/settings`; a new folder starts with those
of your main one. They cover Vim mode, dark or light theme, accent colour, zoom, editor
font and size, column width, live preview, formatting bar, line numbers, word wrap, tab
width, autosave delay and automatic sync. *Sync Now* is in the File menu and the command
palette.

Not there yet: replace, custom keybindings and the same note in two panes. See
the [workbench specification](specs/0009-desktop-workbench.md).

## Writing

This is about the desktop app; the others do the same with their own keys or by touch.
Notes look formatted while you type: Markdown symbols show only on the line you
are editing, and clicking a checkbox ticks it. *Toggle Live Preview* switches to
plain source. A row of buttons above the note sets the text style and adds bold,
italic, lists, checklists, quotes, code and links; the same actions are in the
Format menu and the palette, and *Toggle Formatting Bar* hides the row. `Enter`
continues a list. Images on a line of their own are shown; the cursor brings
their source back. Tables are drawn only in the formatted note, which looks the
same otherwise and opens at the place where you were. See
the [live editing specification](specs/0015-live-editing.md).

## Diagrams

A code block marked `mermaid` is shown as a diagram, as on GitHub:

    ```mermaid
    flowchart LR
      A[Write] --> B{Connected?}
      B -->|yes| C[(Server)]
    ```

The desktop app draws a picture, also while you write: click it to edit its source,
with the picture below. `Ctrl`+click, or a click in the formatted note, opens it to
zoom and move around. The Android app does the same by touch. The terminal app draws it
with lines and text; `z` shows it whole when it is wider than the window. A diagram
with a mistake shows its source and what is wrong. The layout can differ slightly
from GitHub's. See the [diagrams specification](specs/0026-diagrams.md).

## Links between notes

Write `[[Name]]` to link to a note in any folder, or `[[Name|label]]` to show
other text. The apps offer names as you type `[[`, links work in the
formatted note, and following a link to a note that does not exist creates it.
Renaming a note updates the links to it, and backlinks show which lines point at
the note you are reading. See the [wiki links specification](specs/0014-wiki-links.md).

## Pictures and files

Paste a picture or a copied file into a note with `Ctrl+V`, drag a file onto the
editor, or choose *Insert File* from the Edit menu. A copy goes to `assets/` in
the notes directory and a relative Markdown link to it is added; moving the note
updates the link. Attachments are limited to 32 MiB and synchronize with the
notes. Nothing removes an attachment once no note links to it.

*Insert File* is in the terminal and Android apps too. Following a link to a file that is
not a note, or to a web address, copies it on the desktop and opens it on a phone. See
the [attachments specification](specs/0013-attachments.md).

## Terminal app

| Key | Action |
| --- | --- |
| `↑` `↓` or `k` `j` | Select a note or folder |
| `Enter` | Edit the selected note, or fold the folder |
| `←` `→` | Fold and unfold folders |
| `Ctrl+P` | Open or create a note by some letters of its name |
| `>` | Find any command, also as the first letter after `Ctrl+P` |
| `n`, `Ctrl+N` | New note |
| `f` | New folder |
| `r`, `F2` | Rename; `/` in the name moves it to another folder |
| `c` | Copy the note |
| `/` | Search all notes; `Enter` keeps the filter, `Esc` clears it |
| `d` | Move a note or folder to `.trash/` (asks first) |
| `p` | Show the note formatted; `PageUp`/`PageDown` scroll either way |
| `z` | Show the diagrams of the note whole, one at a time; the arrows move around |
| `l` | List the links to and from the note |
| `Ctrl+]` | In the editor, follow the link at the cursor |
| `,` | Settings: Vim mode, theme, accent colour and more |
| `Tab`, `Shift+Tab` | Next and previous tab; `Alt` with `→` `←` or `1` to `9` while editing |
| `w`, `Ctrl+W` | Close the tab |
| `t` | Reopen the last closed tab |
| `b`, `Ctrl+B` | Hide the list while editing, or show it |
| `Ctrl+\` | Split: move the tab to a new pane on the right |
| `F6`, `Shift+F6` | Next and previous pane |
| `v`, `Alt+V` | Show the formatted note beside its source |
| `m` | Give the mouse to the terminal, or take it back |
| `s` | Sync now |
| `Ctrl+S` | Save |
| `Esc` | Save and stop editing, keeping the cursor; again, return to the list |
| `i`, `Enter` | Edit again after `Esc` |
| `q`, `Ctrl+Q` | Save and quit; `Ctrl+C` too, from the list |

While editing, notes look formatted as on the desktop: symbols show only on the
line you are on, and long lines wrap.

| Key | Action |
| --- | --- |
| `Ctrl+F` | Find in the note |
| `Ctrl+T` | Format: titles, bold, lists, checklists, ticking a task and more |
| `Ctrl+Z`, `Ctrl+Y` | Undo, redo |
| `Shift` with arrows, `Ctrl+A` | Select, unless Vim mode is on |
| `Ctrl+C`, `Ctrl+X`, `Ctrl+V` | Copy, cut, paste what the app copied |
| `Tab`, `Shift+Tab` | Indent, unindent |
| `[[` | Pick a note to link to |

With the mouse, click a note to open it, a checkbox to tick it, and the text to edit
there. Drag a note or folder onto a folder of the list to move it. Drag a tab or a note to
a side of a pane to split it, and the line between panes to resize them. In the text, drag
or double-click to select, `Ctrl`+click a link to follow it, and scroll with the wheel.
Hold `Shift` to select with the terminal instead, or press `m` in the list to turn the
mouse off. Inside tmux this needs `set -g mouse on`.

*Insert File*, among the commands, adds a file to the note. Paste from other programs
with your terminal's own shortcut. Notes are saved
after a pause in typing, and when you leave them or quit. See the
[terminal editor specification](specs/0017-terminal-editor.md).

## Vim mode

For the desktop and terminal apps. Off by default; the choice is kept with the notes, so
both share it. It covers the
everyday motions, operators, text objects, visual selection and undo, `.` to
repeat, `/` to search, the clipboard as `"+`, and `:w`, `:q` and `:s`, but not
regular expressions, named registers or macros. In the terminal, copying to the
clipboard needs a terminal that allows it (OSC 52). See the
[Vim mode specification](specs/0007-vim-mode.md) for the supported keys.

## Android app

The same notes on a phone with Android 11 or newer: folders, search, editing with
formats and diagrams drawn in place, the formatted view and synchronization. To try it
in an emulated phone, with nothing to install but Docker:

```sh
make android        # Build it and open it; close the window to finish
make android-apk    # Only build it, into .build/android/apk/mandua.apk
make android-reset  # Forget the emulated phone with its notes
```

The first time it builds an image of about 16 GB, which **accepts the licences of the
Android SDK** for you. The emulator needs an x86_64 computer with `/dev/kvm`. Its notes
stay from one time to the next.

Hold a finger on a note or folder to rename it, move it by putting a `/` in its name, or
put it in the trash. The eye switches to the formatted note, and the menu beside it has
the rest. Notes are saved as you type. Tabs, panes, the command palette and Vim mode are
only on a computer.

To synchronize, choose *Connect to Server* and paste the code of your
[server](#sync). The phone must reach its address; from the emulator, this
computer is `10.0.2.2`. While the app is open changes arrive at once, and otherwise when
Android allows it, every 15 minutes at best.

To use it on a real phone, with a 64-bit ARM processor, copy the file there and open it,
or `adb install` it. That has **not been tried yet**: so far it was only tested in the
emulator. It is signed
with a key that is made once in `.cache/android/key.p12`. **Keep that file**: with another
key Android does not update the app, and removing it first also removes the notes
that were not synchronized. The app leaves them out of Android's own backups, which
would not be encrypted by you. See the
[Android specification](specs/0028-android-app.md).

## Use from agents (MCP)

```sh
mandua agent install             # Agents of this computer
mandua agent install you@host    # Agents of another one
mandua agent install --read-only # Can look things up, but not change notes
```

It offers to add Mandu'a to Claude Code where the agent runs, and prints the
configuration for other clients. Agents can list, find, search, read, create, edit,
append to, rename and trash notes, create, rename and trash folders, follow their
links and backlinks, attach and read files, and synchronize, as described in the
[MCP specification](specs/0006-mcp-server.md). An edit is refused if the note changed
since the agent read it, and trashed notes stay in `.trash/`. Your client can send what
it reads to its model provider: connect only clients you trust with your notes.

On another computer the program is not needed, only what the [server](#sync) needs.
Installing asks for the connection code and the passphrase, once, and that computer
then has its own synchronized copy of the notes, readable, in `mandua-notes` in the
home directory or in `--dir`. The sync server still cannot read them, unless it is on
that same computer: then you are asked first. Agents wait up to ten seconds for the
latest notes, and are told when notes may be out of date or stay on this computer.

| Command | Action |
| --- | --- |
| `mandua agent install you@host` | Install, or update without asking for the code |
| `mandua agent install you@host --setup` | Ask for the code again, if the server moved |
| `mandua agent uninstall [you@host]` | Remove it, but not the notes |

`--read-only` does not limit an agent that can also run commands there. See
[agents on another computer](specs/0023-agents-elsewhere.md).

## Sync

A server keeps the reference copy; devices work offline and synchronize when they
can reach it. Everything is encrypted before it leaves the device.

Put the server on a computer you reach through SSH, or leave its name out for this
one:

```sh
mandua server install you@host
```

It needs Docker there, usable without `sudo`, and an x86_64 processor. It prints
the **connection code** for your devices. The server makes its own certificate and
secret; the code carries both, so devices trust that server only and need nothing
else. It then offers to connect the notes of this computer. Treat the code like a
password: whoever has it can fetch or overwrite the encrypted data, though not read your
notes.

| Command | Action |
| --- | --- |
| `mandua server install` | Install, or update keeping the data and the code |
| `mandua server code` | Print the code again, for another device |
| `mandua server backup` | Bring a copy of the data to this computer; `--file` names it |
| `mandua server restore --file <copy>` | Go back to such a copy; what it replaces is kept |
| `mandua server uninstall` | Remove the server, but not its data |

All take `you@host`. When installing, `--dir` chooses where the data is kept there
(`mandua-server` in the home directory by default), `--address` how devices reach that
computer if not as SSH does, `--port` another port than 8787, and `--listen` the only
address of that computer to listen on, such as that of a VPN. Otherwise the port is
open on all its networks, even past a firewall such as `ufw`. Do not expose it to
the internet, as the design has had no security audit.

To run it your own way, such as behind a TLS reverse proxy, start from
[docker/compose.yaml](docker/compose.yaml) and `make server-image`.

On each device, open an app and paste the code:

- A new, empty folder offers *Connect to Server* right away.
- Otherwise choose *Connect to Server*, which is in the settings of every app, among the
  commands of the desktop and terminal apps, and in the File menu of the first.

The first device chooses the passphrase that encrypts the notes; the others ask for
it. *Add Another Device* shows the code again, on any device that has it. For a
server behind a proxy, *Advanced* takes its address and token instead.

Without opening an app:

```sh
mandua connect   # Once; asks for the connection code
mandua sync
```

The apps show how the notes are, such as *Synced 20 s ago*, *Changes to send* or *On this
computer only*, and name what arrives. Click or tap that to synchronize now, or press `s`
in the terminal app; on the desktop, point at it for details. When a note was edited on
two devices at once and the edits cannot be merged, both versions are kept and you are
told where yours is.

After setup, the apps and the MCP server synchronize on start, a second
after a change, as soon as another device sends one, and before closing. Turn *Automatic
sync* off in the settings to synchronize only on request. See the
[automatic sync specification](specs/0010-automatic-sync.md).

For a server behind a proxy, use `mandua <folder> sync setup https://notes.example.org`,
with `--allow-http` to accept plain HTTP inside a VPN. If the server moves to another
address, connect again with its new code: nothing is sent twice. The first setup asks you
to choose a passphrase and shows a recovery key **once**: losing both means the server
copy cannot be read. Later devices ask for either one. The CLI uses `MANDUA_CODE`,
`MANDUA_TOKEN` and `MANDUA_PASSPHRASE` instead of prompts when set.

All files are synchronized, attachments included, except hidden ones, symbolic
links and files over 32 MiB. Separate edits to a Markdown note are merged;
overlapping ones keep both as `<name>-conflict`; files deleted on another device
go to `.trash/`. A computer keeps the token and vault key in `~/.local/state/mandua`,
readable only by you, and a phone in the private folder of the app.

To back up a computer, copy its folder of notes, hidden files included. That has the notes
and the settings, but not the key. To restore it on a new computer, copy the folder back
and run `mandua connect`: only what differs is sent or received.

Everything the server keeps is in one directory. To include it in backups of your
own, copy its `backup.sqlite`, which `mandua server backup` or `mandua-server /data
backup` renews: a live `server.sqlite` may be copied halfway through a change. After
going back to a copy, synchronize the most up-to-date device first.

The server stores only the latest versions, so it does not protect against a
note deleted or changed by mistake. Current limits: the server image has only been built
for x86_64, certificates from a private CA are not trusted, `.local` host names may not
resolve from inside Docker or on a phone, and the design has had no security audit. See the
[sync specification](specs/0008-sync.md).

## Notes on disk

Every `.md` file in the notes directory and its folders is a note, so an existing
Markdown folder can be opened directly. Name a new note `projects/Roadmap` to put
it in a folder. Hidden files, symbolic links and names containing backslashes or
control characters are ignored. If a file changed on disk while you were editing
it, your version is saved as `<name>-conflict` and the other is kept. Restore a
trashed note by moving it out of `.trash/`.

## Development

```sh
make bootstrap  # Configure the repository email and hooks.
make check      # Format check, docs, tests, clang-tidy and the smoke tests.
make run ARGS=".notes list"
```

`make android-check` runs the tests of the Android app, which `make check` does not: its
screens, the core on Android, and the app in emulated phones with a server and a second
device. Screenshots are left in `.build/screenshots/android`. The hook does not run it, so
run it after changing the app or the core.

Everything also runs from the source, in Docker, on the same folder of notes or on
`NOTES=dir`: `make gui`, `make tui`, `make sync`, `make sync-setup`, `make mcp-config`
and `make server-install` or `make agent-install` with `HOST=you@host`. `make server` runs
a server in the foreground for this computer only, with its data in `SERVER_DATA`.

From the source the apps run in Docker, which limits them. To insert files, `make gui` and
`make tui` only see `~/Downloads` and `~/Pictures`, read-only; choose others with
`make gui FILES="$HOME/Documents $HOME/scans"`. *Open Containing Folder* needs
`xdg-dbus-proxy` on the host (installed with Flatpak), which lets the app reach the file
manager and nothing else.

Builds use Clang 22 and lld, for the project and its vcpkg dependencies, and
are optimised with debug symbols by default; use
`make build BUILD_TYPE=Debug` for an unoptimised one. `make gui-test` drives the
desktop app on a virtual display and leaves screenshots in `.build/screenshots`.

The CLI operates on a directory inside the repository mount. For example:

```sh
printf '# First note\n' | make run ARGS=".notes put first"
make run ARGS=".notes show first"
make run ARGS=".notes search First"
```

`.notes` is ignored by Git and preserved by `make clean`. Notes created under
`.build` are deleted by `make clean`.

Search uses `.mandua/index.sqlite` inside the notes directory. The index is
plaintext and disposable; if corrupted, remove that file and search again. Only
notes whose size or modification time changed are read again.

The code is in `core/`, which all programs share, and `apps/`, with a folder for each
([layout](specs/0027-layout.md)). `specs/` says what each part does and why; a change of
behaviour begins there.

`make help` lists commands. Container image names are derived from the
files in `docker/`; an existing matching image is reused. vcpkg's baseline and checkout
are pinned to the same commit, locking dependency resolution. The Debian base
image is pinned, but OS packages installed during image build are not yet
locked to a snapshot. Image builds require network access. `make clean` removes
only `.build`; `.cache` retains downloaded packages, vcpkg binary artifacts, the emulated
phone and the key that signs the Android app, so do not delete all of it without a copy of
that key. Building a new image removes older ones of the same name, `mandua-dev` or
`mandua-android`; no volume or worktree pruning is performed.

Only x86_64 Linux is validated, and Android only in an emulator, which is x86-64 too: the
app for ARM phones is compiled but has not been run. Windows, macOS, Linux on ARM64 and
native packages remain unverified. Notes are plaintext on each device.

Run `make bootstrap` in each clone to configure Git hooks and the requested
author email. The global Git name is inherited. Commit messages must be a
single-line Conventional Commit. Hooks check the working tree, so keep it
consistent with the staged changes before committing.
