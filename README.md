# Mandu'a

Mandu'a is an offline-first note-taking application in early development. The
[product specification](specs/0001-product.md) records the intended desktop,
TUI, MCP, attachments, and encrypted sync features; **none of those features
is implemented yet**. The current implementation is a Markdown file store,
rebuildable full-text search index and small development CLI, not a finished
application.

## Getting started

Install Docker with a working daemon, Git, and GNU Make. Then run:

```sh
make bootstrap  # Configure the repository email and hooks.
make check      # Build and run tests, formatting and documentation checks.
make run ARGS=".notes list"
```

The CLI operates on a directory inside the repository mount. For example:

```sh
printf '# First note\n' | make run ARGS=".notes put first"
make run ARGS=".notes show first"
make run ARGS=".notes search First"
```

The CLI is a development interface. Its `delete` command permanently deletes
a file; it does not yet have a trash or undo. `.notes` is ignored by Git and
preserved by `make clean`. Notes created under `.build` are deleted by `make
clean`, so do not use that directory for valuable data.

Search rebuilds `.mandua/index.sqlite` inside the notes directory before each
query. The index is plaintext and disposable; if corrupted, remove that cache
file and search again. This first implementation rescans all notes, so it is
not yet optimized for large collections.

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
