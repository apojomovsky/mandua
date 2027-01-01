<p align="center">
  <picture>
    <source media="(prefers-color-scheme: dark)" srcset="assets/logo-dark.svg">
    <img src="assets/logo-light.svg" alt="" width="140">
  </picture>
</p>

<h1 align="center">Mandu'a</h1>

<p align="center"><b>Your second brain, in files that stay yours.</b></p>

<p align="center">
  <a href="https://github.com/apojomovsky/mandua/actions/workflows/ci.yml"><img src="https://github.com/apojomovsky/mandua/actions/workflows/ci.yml/badge.svg?branch=master" alt="Checks"></a>
  <a href="https://apojomovsky.github.io/mandua/coverage/"><img src="https://apojomovsky.github.io/mandua/coverage/coverage.svg" alt="Coverage of the core"></a>
  <a href="https://github.com/apojomovsky/mandua/releases/latest"><img src="https://img.shields.io/github/v/release/apojomovsky/mandua" alt="Release"></a>
  <a href="#install"><img src="https://img.shields.io/badge/for-Linux%20%7C%20Android%20%7C%20Windows%20%28preview%29-555" alt="For Linux, Android and, as a preview, Windows"></a>
  <a href="LICENSE"><img src="https://img.shields.io/github/license/apojomovsky/mandua" alt="License: MIT"></a>
</p>

Mandu'a is a free, open source app for your notes and tasks, on Linux, Android and, as a preview,
Windows. It works without internet and without an account. Every note is an ordinary text file in
a folder of yours, and your devices can share them, encrypted, through a computer that you own.

**[Install](#install)** · [What you can do](#what-you-can-do) · [First steps](#first-steps) ·
[Good to know](#good-to-know) · [Guides](#guides)

<picture>
  <source media="(prefers-color-scheme: dark)" srcset="docs/pictures/desktop-dark.png">
  <img src="docs/pictures/desktop-light.png" alt="The desktop app: folders of notes on the left, and an open note with a checklist and a diagram">
</picture>

## What you can do

### Write, and find it again

Titles, checklists, tables, pictures and diagrams take shape as you type. Link one note to
another by writing `[[` and choosing its name, and see which notes lead to the one you are
reading. `Ctrl+P` finds any note by its name or by what it says.

When somebody else needs a note, [export it to PDF](docs/writing.md#exporting-to-pdf), with its
diagrams, for paper or for the screen of a phone.

### Plan your day

Type "Pay rent friday 9pm" and it becomes a task with a date. Tasks can repeat and be sorted into
lists, and those with an hour remind you, on the phone and on Linux. *Home* shows what is due
beside the notes you used last. A line in a note can be a task too: give it a date.

<picture>
  <source media="(prefers-color-scheme: dark)" srcset="docs/pictures/tasks-dark.png">
  <img src="docs/pictures/tasks-light.png" alt="The tasks for today in the desktop app: one overdue, some for today, and lists on the left">
</picture>

### Have it on your phone

The Android app has the same notes, tasks and search. Write on the bus without a connection, and
your devices catch up through [a computer of yours that stays on](#first-steps), at home or, [if you
choose it](docs/sync.md#away-from-home), from anywhere. If two devices changed the same lines, [both versions are
kept](docs/sync.md#when-two-devices-change-the-same-note).

<p align="center">
  <img src="docs/pictures/android-home.png" alt="Home in the Android app: what is due today and the latest notes" width="30%">
  &nbsp;&nbsp;
  <img src="docs/pictures/android.png" alt="A note with a checklist and a diagram in the Android app" width="30%">
</p>

### Keep it private, and keep it

Your notes stay on your device until you choose to connect others. They are then encrypted before
they leave it, and the computer that passes them on cannot read them.

What you delete waits in the trash, and one command
[saves a copy of everything](docs/sync.md#a-copy-in-one-file) in a `.zip` file. If you ever stop
using Mandu'a, your notes are still Markdown files that other programs can open.

### Let an AI assistant help, if you want

Ask your assistant to find a note, sum up a project or add a task. It is off until you set it up,
and you can let it read without changing anything. It works with Claude Code and other programs
that speak MCP. What an assistant reads may go to the company behind it: see
[AI agents](docs/agents.md).

### Stay in the terminal, if you live there

The terminal app is a full one, with tabs, split panes, the mouse, and even diagrams. It shares its
shortcuts with the desktop app, and both have an optional Vim mode.

<p align="center">
  <img src="docs/pictures/terminal.png" alt="The same note in the terminal app, with its diagram drawn in lines and text" width="75%">
</p>

## Install

| Your device | Download |
| --- | --- |
| Ubuntu 24.04, Debian 13, or newer | [mandua-linux-amd64.deb](https://github.com/apojomovsky/mandua/releases/latest/download/mandua-linux-amd64.deb) |
| Another recent Linux | [mandua-linux-x86_64.AppImage](https://github.com/apojomovsky/mandua/releases/latest/download/mandua-linux-x86_64.AppImage), a single file that needs no installing |
| Android 11 or newer | [mandua-android-arm64.apk](https://github.com/apojomovsky/mandua/releases/latest/download/mandua-android-arm64.apk) |
| Windows 10 or newer (preview) | [mandua-windows-x86_64.exe](https://github.com/apojomovsky/mandua/releases/latest/download/mandua-windows-x86_64.exe) |

Computers need a 64-bit Intel or AMD processor. There is no version for macOS or iOS.

**Ubuntu and Debian.** In the folder of the download:

```sh
sudo apt install ./mandua-linux-amd64.deb
```

Then open Mandu'a from the applications menu.

**Another Linux.** Allow the file to run, and open it:

```sh
chmod +x mandua-linux-x86_64.AppImage
./mandua-linux-x86_64.AppImage
```

**Android.** Open the file on the phone, and allow the installation when Android asks.

**Windows.** Open the file and choose *Install*, then open Mandu'a from the Start menu. It
installs for your user only, so it does not need an administrator, and if Mandu'a is already open
it asks you to close it first. The installer is not signed yet, so Windows warns that it does not
know who made it: choose *More info* and then *Run anyway*.

<details>
<summary>Other ways, requirements and checking a download</summary>

- To install into your home directory without `sudo`, take
  [mandua-linux-x86_64.tar.gz](https://github.com/apojomovsky/mandua/releases/latest/download/mandua-linux-x86_64.tar.gz):

  ```sh
  tar xf mandua-linux-x86_64.tar.gz
  mandua/install.sh
  ```

- Linux needs glibc 2.38 or newer, and GTK 3 for the desktop app. Most desktops have GTK 3.
- With the AppImage, put its name where these pages say `mandua`:
  `./mandua-linux-x86_64.AppImage status`.
- [SHA256SUMS](https://github.com/apojomovsky/mandua/releases/latest/download/SHA256SUMS) has the
  sums of all the files.
- To build it yourself, see [Development](docs/development.md).

</details>

Mandu'a does not update by itself. Install a newer version over the old one, and your notes stay.

## Removing Mandu'a

- **Ubuntu and Debian:** `sudo apt remove mandua`. With the AppImage, delete its file. With the
  `.tar.gz`, run `mandua/install.sh uninstall` in the folder where you unpacked it.
- **Windows:** *Settings*, *Apps*, *Installed apps*, Mandu'a, *Uninstall*.
- **Android:** remove the app as any other.

On a computer, removing the program leaves your notes, your settings and your connection where
they are, so that installing it again finds everything as it was. The notes are in
`~/mandua-notes` (on Windows, `mandua-notes` in your user folder); what each place holds is in
[Files and backups](docs/files.md#the-folder-of-notes). Deleting that folder deletes the notes.

On Android it is the other way round: **removing the app deletes the notes that were not
synchronized**, as they are kept in the private folder of the app. Synchronize first; what was
synchronized stays on your other devices.

## First steps

**Start with nothing.** Open Mandu'a and write a note or a task. On Linux they are kept in
`~/mandua-notes`.

**Or bring the notes you have.** While Mandu'a is empty, *Home* in the desktop app offers *I already
have a folder of notes...*. On Linux you can also run:

```sh
mandua folder ~/my-notes
```

Every `.md` file in it is a note, and nothing is converted or moved. Mandu'a keeps its
settings, search and trash in hidden folders there. From Obsidian, `[[links]]` work; front matter,
`![[embeds]]` and plugins have no special support.

**Then connect your devices.** This is optional, and the part that asks most of you. You need a
Linux computer that stays on, such as an old PC at home. Mandu'a calls it your *always-on device*.
You set it up from another Linux computer that reaches it through SSH, with
[Docker](https://docs.docker.com/engine/install) on both:

```sh
mandua server install ana@192.0.2.5
```

Put your own user and address there. It prints a code: paste it in the app, under *Connect an
Always-On Device*. Each device needs a code of its own, and *Add Another Device* makes the next
one. [Synchronization](docs/sync.md) goes through it step by step.

## Good to know

Mandu'a is young: it was started in December 2026. **Keep a copy of your notes somewhere else**, as
with any new program that can change them.

- **No independent expert has reviewed its encryption.** Only [AI agents and tools](SECURITY.md#what-was-checked)
  tried to break it, and what they found was fixed. Keep your always-on device on your home
  network, and never open a port of it to the internet: [away from
  home](docs/sync.md#away-from-home) needs none.
- **Your always-on device cannot read your notes.** They are encrypted before they reach it, but
  whoever got into it could still see how many files there are, how big each one is and when each
  one changes.
- **Keep the passphrase and the recovery key.** If you lose both, nobody can read the encrypted
  copy, including you.
- **On your own devices, notes are not encrypted**, so that other programs can open them. Use the
  disk encryption of your system if you need it.
- **On Android, removing the app deletes the notes that were not synchronized.** It has been tried
  on very few real phones.
- **Windows is a preview**, with only the desktop app, and no reminders yet.

## Guides

| Guide | What is in it |
| --- | --- |
| [Writing](docs/writing.md) | Formatting, tasks, reminders, links, diagrams, PDF |
| [Desktop app](docs/desktop.md) | Finding your way, settings and shortcuts |
| [Terminal app](docs/terminal.md) | Keys and mouse |
| [Android app](docs/android.md) | Installing and using it |
| [Synchronization](docs/sync.md) | Connecting devices, and what to do if you lose one |
| [AI agents](docs/agents.md) | What they can do, and how to limit them |
| [Files and backups](docs/files.md) | Where everything is, the trash, and how to restore |

Something is not right? On Linux, `mandua status` checks your setup and says how to fix what it
finds.

## Code signing policy and privacy

Mandu'a sends nothing to its authors nor to anybody, except what you ask it to: see
[Privacy](docs/privacy.md). Which downloads are signed, and who approves them, is in the
[code signing policy](docs/signing.md).

## Taking part

The most useful help now is telling how it goes, above all on Android phones and on different
kinds of Linux. [Open an issue](https://github.com/apojomovsky/mandua/issues) and say which version
you have: it is in *About Mandu'a*, in the Help menu or the settings of the phone.

To change the code, start with [Development](docs/development.md). The reasons behind each part are
in [specs/](specs/).

## The name

*Mandu'a* is Guaraní for memory, or to remember.

By Alexis Pojomovsky, under the [MIT licence](LICENSE). Made with ♥ in Paraguay.
