# 0029: Releases

Status: accepted

Trying Mandu'a should take a download, not a compiler. A release is a set of files on
GitHub, made from one commit.

## Files

| File | For |
| --- | --- |
| `mandua-linux-x86_64.tar.gz` | Any Linux; installs into the home directory, without `sudo` |
| `mandua-linux-x86_64.AppImage` | Any Linux; one file, nothing to install |
| `mandua-linux-amd64.deb` | Debian 13, Ubuntu 24.04, what derives from them, and newer |
| `mandua-android-arm64.apk` | Android 11 or newer |
| `mandua-windows-x86_64.exe` | Windows 10 or newer, as a preview: only the desktop app ([0042](0042-windows.md)) |
| `SHA256SUMS` | Checking the others |

- Names have no version, so that a link to the latest release never changes. The version is
  inside, in `mandua version` and in the name of the release.
- The version is the one in `CMakeLists.txt`, for every file, the Android app included.
- Those for Linux have the same programs as `make install`, with the licences of everything inside.
- They need glibc 2.38 or newer, and the desktop app GTK 3 of the system.

## The archive

It has one folder, `mandua`. `mandua/install.sh` installs it for the user, as `make install`
does, and `install.sh uninstall` removes it, also from the installed copy. It works without
installing too: `mandua/mandua`.

## The AppImage

- Opened without arguments it is the desktop app. With them it is `mandua`:
  `mandua-linux-x86_64.AppImage status`.
- It is found elsewhere each time it runs. So what has to call it later, such as an agent, is
  given the path of the file itself.
- It does not contain GTK, which every desktop with GTK programs has. Bundling it would
  triple the size.

## The Debian package

Programs are in `/usr/lib/mandua`, with a link in `/usr/bin`. It depends on GTK 3. Nothing
runs while it is installed, and removing it leaves notes and preferences.

## Android

The app is `io.github.apojomovsky.mandua`, a name that belongs to who publishes it. It and
the key it is signed with can never change without losing the notes of whoever installed it,
so a release never creates one: it checks the fingerprint of the one it signs with.

## Making one

1. **A rehearsal**, started by hand in GitHub (*Actions*, *release*). It builds every file, tries
   them on several distributions and on Windows, and the app in emulated phones. It publishes
   nothing.
2. **A tag** with the version, such as `v0.1.0`, on a commit of `master`. It does the same again,
   and refuses another version or one without notes in `CHANGELOG.md`.
3. **An approval** by the maintainer, in GitHub. Only then does the last job sign the Android app
   and publish the files, with those notes.

- The key of the Android app is a secret of the environment `release`, which only that job can
  read, and only once approved. That job builds nothing and runs nothing of the repository. What
  was tested before is the same app, signed with a key that is thrown away.
- The maintainer keeps a copy of the key elsewhere, as GitHub does not give secrets back.
- `make release`, `make release-test` and `make release-publish` do it on a computer that has the
  key, if GitHub cannot.

## Not included

Repositories for `apt`, Flatpak, stores, updates by themselves, other processors, and
signatures of the Linux files.

## Acceptance criteria

- The package installs, runs and is removed on Ubuntu 24.04 and Debian 13.
- The archive and the AppImage run on Ubuntu 24.04, Fedora and Arch, desktop app included.
- An agent set up from an AppImage starts it by its own path.
- Every file has the version of `CMakeLists.txt`.
