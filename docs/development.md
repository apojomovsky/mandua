# Development

Everything is built in Docker and driven by `make`, so a computer needs only Docker with a
working daemon, Git and GNU Make. The first build takes a while and needs network access.

## Installing from the source

```sh
make install     # Into ~/.local, without sudo; again to update
make uninstall   # Remove it, keeping your notes, settings and server connection
make android-apk # The Android app, into .build/android/apk/mandua.apk
make android-bundle # The same for the Play Store, into .build/android/apk/mandua.aab
```

The Android app is signed with a key that is made once, in `.cache/android/key.p12`. **Keep
that file**: Android only updates an app with one of the same key, and removing the app first
deletes the notes that were not synchronized. For the same reason, an app that you build does
not replace one from a release.

Releases are signed since 0.1.1 with an RSA key, `.cache/android/key-rsa.p12`, as the Play Store
takes no other kind. `apps/android/key.lineage` is the word of the first key for it, so phones with
0.1.0 update too. It is public. Only the maintainer has the keys: **keep both**.

## Working on it

```sh
make bootstrap  # Set up the Git hooks.
make check      # Format check, docs, tests, clang-tidy and the smoke tests.
make run ARGS=".notes list"
```

`make android-check` runs the tests of the Android app, which `make check` does not: its
screens, the core on Android, and the app in emulated phones with a server and a second
device. Screenshots are left in `.build/screenshots/android`. GitHub runs only a part of it
for each change, so run it after changing the app or the core.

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

The code is in `core/`, which all programs share, and `apps/`, with a folder for each
([layout](../specs/0027-layout.md)). `specs/` says what each part does and why; a change of
behaviour begins there.

`make help` lists commands. Container image names are derived from the
files in `docker/`; an existing matching image is reused. vcpkg's baseline and checkout
are pinned to the same commit, locking dependency resolution. The Debian base
image is pinned, and the packages installed while building come from one fixed
day of the archive (`docker/dev.Dockerfile` says which), so that building
months later gives the same ones. Moving that day is a change of its own.
Image builds require network access. `make clean` removes
only `.build`; `.cache` retains downloaded packages, vcpkg binary artifacts, what was
compiled (`ccache`, 1 GB at most, so that the same is not compiled twice), the emulated
phone and the key that signs the Android app, so do not delete all of it without a copy of
that key. Building a new image removes older ones of the same name, `mandua-dev` or
`mandua-android`; no volume or worktree pruning is performed.

Only x86_64 Linux is validated. The Android tests use an emulator, which is x86-64 too: the app
for ARM phones has been tried by hand on very few of them. Windows, macOS, Linux on ARM64 and
other packages remain unverified.

Run `make bootstrap` in each clone to set up the Git hooks. Commit messages must be a
single-line Conventional Commit. Hooks take seconds: they format, and check texts and
privacy in the working tree, so keep it consistent with the staged changes.

`master` changes by pull request. GitHub runs there the same `make` targets as here, only
those that the changed files can affect (`scripts/ci_jobs.py`), and all of them after the
merge. The Android app is tried in emulated phones every night, and an issue is opened if
that fails. The rules for a change are in [AGENTS.md](../AGENTS.md).

Code is formatted as it is committed: C++ with clang-format and Kotlin with
[ktfmt](https://github.com/facebook/ktfmt), which is in the image of the Android app. Without
that image Kotlin is left as it is, and `make android-check` refuses it later. A file of which
only a part is staged is not touched. `make format` formats everything at once.

Everybody can read this repository, and what was pushed once cannot be taken back. The hooks
and `make lint` refuse email addresses, home directories, addresses of private networks, keys,
tokens and connection codes, also in earlier commits that are about to be pushed. Commits need
the [no-reply address](https://github.com/settings/emails) that GitHub gives you:

```sh
git config --local user.email <number>+<name>@users.noreply.github.com
```

In examples use `example.org`, `/home/ana` and `192.0.2.5`. `scripts/privacy.sh` has the rules.

## Releases

Pushing a tag such as `v0.1.0` makes GitHub build, test and, once the maintainer approves it,
publish the files. The workflow `release`, started by hand, is a rehearsal that publishes nothing.
On a computer, `make release` leaves the files in `.build/release` and `make release-test` tries
them. `make pictures` takes the pictures of the documentation again.

The version is the one in `CMakeLists.txt`, and its notes are in
[CHANGELOG.md](../CHANGELOG.md). See the [specification](../specs/0029-releases.md).

## Trial for Windows

`make windows-trial` compiles the desktop app for Windows, on Linux, and leaves in
`.build/windows-trial` an installer, a folder and a zip file. It runs on Windows 10 or later and in
Wine. The other programs are missing. GitHub runs the tests of the core and of the installer on
Windows, but not those of the windows of the app. See the [specification](../specs/0042-windows.md).
