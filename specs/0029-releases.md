# 0029: Releases

Status: accepted

Trying Mandu'a should take a download, not a compiler. A release is a set of files on
GitHub, made from one commit by one command.

## Files

| File | For |
| --- | --- |
| `mandua-linux-x86_64.tar.gz` | Any Linux; installs into the home directory, without `sudo` |
| `mandua-linux-x86_64.AppImage` | Any Linux; one file, nothing to install |
| `mandua-linux-amd64.deb` | Debian 13, Ubuntu 24.04, what derives from them, and newer |
| `mandua-android-arm64.apk` | Android 11 or newer |
| `SHA256SUMS` | Checking the others |

- Names have no version, so that a link to the latest release never changes. The version is
  inside, in `mandua version` and in the name of the release.
- The version is the one in `CMakeLists.txt`, for every file, the Android app included.
- All have the same programs as `make install`, with the licences of everything inside.
- All need glibc 2.38 or newer, and the desktop app GTK 3 of the system.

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
so releases are made only where that key is, and never create one.

## Making one

    make release         # Build the files into .build/release
    make release-test    # Try them on several distributions, and the app on Android
    make release-publish # Put them on GitHub

- `release` refuses changes that are not committed, as the files say which commit they are.
- `release-publish` refuses files that were not tested, or a commit that is not on GitHub.
  It takes the notes from the section of that version in `CHANGELOG.md`, and refuses a
  version that has none or was already published. It asks before publishing.
- They are made on a computer of the author, not by GitHub: the key of the Android app
  stays there.

## Not included

Repositories for `apt`, Flatpak, stores, updates by themselves, other processors, and
signatures of the Linux files.

## Acceptance criteria

- The package installs, runs and is removed on Ubuntu 24.04 and Debian 13.
- The archive and the AppImage run on Ubuntu 24.04, Fedora and Arch, desktop app included.
- An agent set up from an AppImage starts it by its own path.
- Every file has the version of `CMakeLists.txt`.
