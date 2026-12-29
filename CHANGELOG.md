# Changes

## 0.1.0

The first release.

- Desktop app for Linux: tabs, split panes, formatting while you type, diagrams, backlinks.
- Code blocks with colours for a dozen languages, in every app and in PDF files.
- A preview of the desktop app for Windows, without reminders nor the icon beside the clock yet.
- Terminal app with the same features, for keyboard and mouse.
- Tasks in lists of their own or in notes, with dates, repeated tasks, and reminders on the phone
  and on Linux.
- A home with what is due and the last notes, under the logo, which in a new folder says where notes are kept.
- A list of your devices, with what each one is and when it was last seen. A lost one can be removed:
  it gets nothing new, and connects again only if you let it.
- On Linux, closing the window leaves the app beside the icons of the system, so that your devices
  stay up to date. It asks the first time.
- Save a copy of all notes in one `.zip` file and bring it back, which never replaces a note.
- A trash for each device, where each deletion is listed, read, restored or erased on its own,
  and is kept for ever or for as many days as you choose.
- Export to PDF, for paper or for a phone, from every app and from the command line.
- Android app. It asks for access to nearby devices, to reach your server.
- In English and Latin American Spanish, and light or dark, as the system is.
- A server of your own with end-to-end encryption, installed with one command. Each device joins with
  a code of its own, which lasts a day.
- An MCP server for AI agents, which can be read-only.

This is early software: keep a backup of your notes. The encryption design has had no security
audit, so do not expose the server to the internet: away from home, your devices reach it through a
VPN.

On Debian 13, Ubuntu 24.04 or newer, take the `.deb`. On other distributions with glibc 2.38 or
newer, take the AppImage, or the `tar.gz` to install it in your home directory. All are for
x86_64. The `.apk` is for Android 11 or newer.

The `.exe` is for Windows 10 or newer, and installs without an administrator. It is not signed yet,
so Windows says that it does not know who made it: choose *More info* and *Run anyway*.
