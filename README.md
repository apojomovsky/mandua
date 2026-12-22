# Mandu'a

Mandu'a is an offline-first note-taking application in early development. The
[product specification](specs/0001-product.md) records the intended design.
What works today is a **terminal app** and a small CLI over plain Markdown
files with full-text search. The desktop UI, MCP server, attachments, sync and
encryption are **not implemented yet**.

## Getting started

Install Docker with a working daemon, Git, and GNU Make. Then run:

```sh
make tui                      # Notes live in ~/mandua-notes
make tui NOTES=/path/to/notes # or in a directory you choose
```

The first run builds the development image and dependencies, which takes a few
minutes and needs network access.

| Key | Action |
| --- | --- |
| `↑` `↓` or `k` `j` | Select a note |
| `Enter` | Edit the selected note |
| `n`, `Ctrl+N` | New note |
| `/`, `Ctrl+F` | Search; `Enter` keeps the filter, `Esc` clears it |
| `d` | Move to `.trash/` (asks first) |
| `Ctrl+S` | Save |
| `Esc` | Save and return to the list |
| `q`, `Ctrl+Q`, `Ctrl+C` | Save and quit |

Edits are saved when you leave a note or quit, but not if the terminal window
is closed or the process is killed. If a file changed on disk while you were
editing it, your version is saved as `<name>-conflict` and the other is kept.
Restore a trashed note by moving it out of `.trash/`.

Every `.md` file in the notes directory and its folders is a note, so an existing
Markdown folder can be opened directly. Name a new note `projects/Roadmap` to put
it in a folder. Hidden files, symbolic links and names containing backslashes or
control characters are ignored. Tabs appear as `⇥`; notes containing other
control characters open read-only.

## Development

```sh
make bootstrap  # Configure the repository email and hooks.
make check      # Build, test, and check formatting and documentation.
make run ARGS=".notes list"
```

The CLI operates on a directory inside the repository mount. For example:

```sh
printf '# First note\n' | make run ARGS=".notes put first"
make run ARGS=".notes show first"
make run ARGS=".notes search First"
```

`.notes` is ignored by Git and preserved by `make clean`. Notes created under
`.build` are deleted by `make clean`.

Search uses `.mandua/index.sqlite` inside the notes directory. The index is
plaintext and disposable; if corrupted, remove that file and search again. It
is rebuilt by rescanning all notes, so it is not yet optimized for large
collections.

`make help` lists commands. Container image names are derived from the
Dockerfile; an existing matching image is reused. vcpkg's baseline and checkout
are pinned to the same commit, locking dependency resolution. The Debian base
image is pinned, but OS packages installed during image build are not yet
locked to a snapshot. Image builds require network access. `make clean` removes
only `.build`; `.cache` retains downloaded packages and vcpkg binary artifacts.
No automatic Docker image, volume, or worktree pruning is performed.

Linux is the only development target currently validated. Windows, macOS,
ARM64, native packaging and cross-compilation remain unverified. Notes are
plaintext and there is no synchronization or encryption yet.

Run `make bootstrap` in each clone to configure Git hooks and the requested
author email. The global Git name is inherited. Commit messages must be a
single-line Conventional Commit. Hooks check the working tree, so keep it
consistent with the staged changes before committing.
