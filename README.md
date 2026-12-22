# Mandu'a

Mandu'a is an offline-first note-taking application in early development. The
[product specification](specs/0001-product.md) records the intended design.
What works today is a **desktop app**, a **terminal app**, an **MCP server** and
a small CLI over plain Markdown files with full-text search. Both apps have an
optional Vim mode. Markdown preview, attachments, sync and encryption are **not
implemented yet**.

## Getting started

Install Docker with a working daemon, Git, and GNU Make. Then run:

```sh
make gui                      # Desktop app; needs an X or Xwayland display
make tui                      # Terminal app
make gui NOTES=/path/to/notes # Default directory is ~/mandua-notes
```

The first run builds the development image and dependencies, which takes a while
and needs network access. Later runs rebuild only what changed.

## Desktop app

A sidebar of folders and notes next to tabbed editors that can be dragged into
split panes. A single click in the sidebar opens a preview tab (italic) that the
next one reuses; editing or double-clicking keeps it. Right-click the sidebar, a
tab or the text for common actions. Open tabs are restored on the next start.
Shortcuts follow VS Code:

| Key | Action |
| --- | --- |
| `Ctrl+P` | Quick open or create a note |
| `Ctrl+Shift+P` | Command palette |
| `Ctrl+N` | New note |
| `F2` | Rename the note; `/` moves it to a folder |
| `Ctrl+F` | Find in the note; `Enter` next, `Shift+Enter` previous |
| `Ctrl+Shift+F` | Search all notes; `Enter` opens the first result |
| `Ctrl+W`, `Ctrl+K Ctrl+W` | Close this tab, or all tabs |
| `Ctrl+Shift+T` | Reopen a closed tab |
| `Ctrl+Tab`, `Alt+1`–`9` | Switch tabs |
| `Ctrl+\` | Split to the right |
| `Ctrl+B` | Show or hide the sidebar |
| `Ctrl+=`, `Ctrl+-`, `Ctrl+0` | Zoom in, out or reset |
| `Ctrl+S` | Save now (edits are also saved automatically) |
| `Ctrl+Shift+D` | Move the open note to `.trash/` (asks first) |
| `Ctrl+,` | Settings |
| `Esc` | Leave search or find, or dismiss a notice |
| `Ctrl+Q` | Save and quit |

Settings cover Vim mode, dark or light theme, accent colour, zoom, editor font
and size, column width, line numbers, word wrap, tab width and autosave delay.
Not there yet: replace, custom keybindings and the same note in two panes. See
the [workbench specification](specs/0009-desktop-workbench.md).

## Terminal app

| Key | Action |
| --- | --- |
| `↑` `↓` or `k` `j` | Select a note |
| `Enter` | Edit the selected note |
| `n`, `Ctrl+N` | New note |
| `/`, `Ctrl+F` | Search; `Enter` keeps the filter, `Esc` clears it |
| `d` | Move to `.trash/` (asks first) |
| `,` | Turn Vim mode on or off |
| `Ctrl+S` | Save |
| `Esc` | Save and return to the list |
| `q`, `Ctrl+Q`, `Ctrl+C` | Save and quit |

The terminal app saves when you leave a note or quit, but not if the terminal
window is closed or the process is killed. Tabs appear as `⇥`; notes containing
other control characters open read-only.

## Vim mode

Off by default; the choice is remembered and shared by both apps. It covers the
everyday motions, operators, text objects, visual selection and undo, but not
`.`, `:` commands, in-note search, named registers or macros. See the
[Vim mode specification](specs/0007-vim-mode.md) for the supported keys.

## Use from agents (MCP)

```sh
make mcp-config                       # or NOTES=/path/to/notes
```

This builds the server and prints the configuration to add to your MCP client.
Agents can list, find, search, read, create, edit, append to, rename and trash
notes, as described in the [MCP specification](specs/0006-mcp-server.md). An
edit is refused if the note changed since the agent read it, and trashed notes
stay in `.trash/`. The server runs in Docker without network access, but your
client can send what it reads to its model provider: connect only clients you
trust with your notes.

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
make check      # Format check, docs, tests, clang-tidy and the GUI test.
make run ARGS=".notes list"
```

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

`make help` lists commands. Container image names are derived from the
Dockerfile; an existing matching image is reused. vcpkg's baseline and checkout
are pinned to the same commit, locking dependency resolution. The Debian base
image is pinned, but OS packages installed during image build are not yet
locked to a snapshot. Image builds require network access. `make clean` removes
only `.build`; `.cache` retains downloaded packages and vcpkg binary artifacts.
Building a new development image removes older `mandua-dev` images; no volume or
worktree pruning is performed.

Linux is the only development target currently validated. Windows, macOS,
ARM64, native packaging and cross-compilation remain unverified. Notes are
plaintext and there is no synchronization or encryption yet.

Run `make bootstrap` in each clone to configure Git hooks and the requested
author email. The global Git name is inherited. Commit messages must be a
single-line Conventional Commit. Hooks check the working tree, so keep it
consistent with the staged changes before committing.
