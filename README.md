<p align="center">
  <picture>
    <source media="(prefers-color-scheme: dark)" srcset="assets/logo-dark.svg">
    <img src="assets/logo-light.svg" alt="" width="140">
  </picture>
</p>

# Mandu'a

Your notes as plain Markdown files, in a desktop app, a terminal app and on Android, kept in
step through an encrypted server that you run yourself.

<picture>
  <source media="(prefers-color-scheme: dark)" srcset="docs/pictures/desktop-dark.png">
  <img src="docs/pictures/desktop-light.png" alt="The desktop app: folders on the left, and a note with a checklist and a diagram">
</picture>

Point it at a folder of Markdown files you already have, or start with an empty one. There is
no account and nothing to import. The server is optional: without one, your notes stay on your
computer.

It is for people who like their notes in ordinary files, and who are happy to run a small
server at home. It is young software, so read [Before you rely on it](#before-you-rely-on-it).

[Install](#install) · [Try it on your notes](#try-it-on-notes-you-already-have) ·
[Synchronize](#synchronize-your-devices) · [Documentation](#documentation)

## Why you might like it

- **The files stay yours.** A note is a `.md` file in a folder. Edit it with any other
  program, and Mandu'a picks up the change.
- **The terminal app is a full app.** It has tabs, split panes, formatting while you type and
  mouse support, and shares its commands with the desktop app. Both have an optional Vim mode.
- **A server without the homework.** One command installs it on a computer you reach through
  SSH, and each device joins by pasting one code. Notes and attachments are encrypted before
  they leave the device.
- **It avoids losing edits.** Changes to different lines of a note are merged. If two devices
  change the same lines, both versions are kept. Deleted notes go to a trash folder.
- **Diagrams are drawn where you write them.** Mermaid blocks become pictures, or lines and
  text in the terminal, without a browser.
- **A note becomes a good-looking PDF** with one command, diagrams included, to send to
  somebody who has none of this.
- **Tasks are not an afterthought.** They have a place and lists of their own, with dates, repeats
  and reminders, and a line of a note can be a task too. All of it stays in Markdown files.
- **AI agents can use your notes, if you want.** They connect through MCP. An agent cannot
  overwrite a change it has not seen, and you can make it read-only.

You also get `[[links]]` between notes with backlinks, full-text search, pictures and other
attachments, and light and dark themes.

<p align="center">
  <img src="docs/pictures/terminal.png" alt="The same note in the terminal app, with its diagram drawn in lines and text" width="68%">
  <img src="docs/pictures/android.png" alt="The same note in the Android app" width="24%">
</p>

## Install

| For | Download |
| --- | --- |
| Ubuntu 24.04, Debian 13, or newer | [mandua-linux-amd64.deb](https://github.com/apojomovsky/mandua/releases/latest/download/mandua-linux-amd64.deb) |
| Any other Linux, one file and nothing to install | [mandua-linux-x86_64.AppImage](https://github.com/apojomovsky/mandua/releases/latest/download/mandua-linux-x86_64.AppImage) |
| Any other Linux, into your home directory | [mandua-linux-x86_64.tar.gz](https://github.com/apojomovsky/mandua/releases/latest/download/mandua-linux-x86_64.tar.gz) |
| Windows 10 or newer, as a preview | [mandua-windows-x86_64.exe](https://github.com/apojomovsky/mandua/releases/latest/download/mandua-windows-x86_64.exe) |
| Android 11 or newer | [mandua-android-arm64.apk](https://github.com/apojomovsky/mandua/releases/latest/download/mandua-android-arm64.apk) |

```sh
# Debian and Ubuntu
sudo apt install ./mandua-linux-amd64.deb

# AppImage: the desktop app, or any command below in place of `mandua`
chmod +x mandua-linux-x86_64.AppImage
./mandua-linux-x86_64.AppImage

# tar.gz: into ~/.local, without sudo
tar xf mandua-linux-x86_64.tar.gz
mandua/install.sh
```

On Linux it needs an x86_64 processor and glibc 2.38 or newer, and the desktop app needs
GTK 3, which most desktops have.

**On Android,** open the APK on the phone and allow the installation when asked. It has been
tried on very few real phones so far, so reports are welcome.

**On Windows,** the file is not signed yet, so Windows says that it does not know who made it:
choose *More info* and *Run anyway*. It installs only for you, without an administrator.

[SHA256SUMS](https://github.com/apojomovsky/mandua/releases/latest/download/SHA256SUMS) checks
the downloads. To build it yourself, see [Development](docs/development.md).

## Try it on notes you already have

```sh
mandua gui ~/my-notes    # Desktop app
mandua ~/my-notes        # Terminal app
mandua folder ~/my-notes # Make it your main folder, for every app and command
```

Every `.md` file in the folder and its subfolders is a note. Mandu'a keeps its settings and
search index in a hidden `.mandua` folder there, and changes a note only when you or an agent
do. Renaming a note also updates the `[[links]]` to it in other notes.

If you come from Obsidian, `[[links]]` and `[[links|with a label]]` work. Front matter,
`![[embeds]]` and plugins have no special support.

Without a folder, `mandua` and `mandua gui` use `~/mandua-notes`. While it is empty, the home of
both apps also lets you choose another.

## Synchronize your devices

You need an x86_64 Linux computer to be the server, and Docker both there and on the computer
where you run this:

```sh
mandua server install you@host
```

1. It prints a **connection code**. The apps call the server your
   *always-on device*. On each device, choose *Connect an Always-On Device* and paste it.
2. On the first device, choose a passphrase and save the **recovery key**, which is shown once.
   The other devices ask for either one.

While the apps are open, changes arrive about a second after they are made. You can always
work offline.

- **If you lose both the passphrase and the recovery key, nobody can read the copy on the
  server, including you.**
- **Do not expose the server to the internet.** Use it on your home network, or through a VPN
  when you are away.
- **The server is not a backup.** It keeps only the latest version of each note.

[Synchronization](docs/sync.md) has the options, and what happens with conflicts.

## Let AI agents use your notes

```sh
mandua agent install --read-only # Leave the option out to let agents change notes
```

This offers to add Mandu'a to Claude Code, and prints the configuration for other MCP clients.
An agent can send what it reads to its model provider, so connect only the ones you trust with
your notes. See [AI agents](docs/agents.md).

## Before you rely on it

Mandu'a was started in December 2026 and is in early development. Keep a backup of your notes,
as with any new program that can edit them.

- **The encryption design has had no security audit.** It uses libsodium, a maintained library,
  but nobody independent has reviewed how it is used.
- **The server cannot read your notes, but it does learn** how many files there are, their
  sizes and when they change.
- **Notes are not encrypted on your own devices.** Use disk encryption if you need that.
- **The version for Windows is a preview**, with only the desktop app: no reminders, no icon beside
  the clock, no terminal app. There is none for macOS, iOS or Linux on ARM.
- **On Android, notes live inside the app.** Removing it deletes any that were not
  synchronized.

## Documentation

| Page | What is in it |
| --- | --- |
| [Writing](docs/writing.md) | Formatting, links, diagrams, attachments, Vim mode |
| [Desktop app](docs/desktop.md) | Tabs, panes, settings and shortcuts |
| [Terminal app](docs/terminal.md) | Keys and mouse |
| [Android app](docs/android.md) | Using it, and trying it in an emulator |
| [Synchronization](docs/sync.md) | Server, devices, conflicts and limits |
| [AI agents](docs/agents.md) | What they can do, read-only access, agents on another computer |
| [Files and backups](docs/files.md) | What is kept where, and how to restore it |
| [Development](docs/development.md) | Building, testing and the layout of the code |

`mandua status` checks your setup and gives the command that fixes each problem.

## Contributing

Bug reports are the most useful help now, above all from other Android phones and from other
Linux distributions. Please [open an issue](https://github.com/apojomovsky/mandua/issues) with
the output of `mandua version`. To change the code, start with
[Development](docs/development.md); the reasons behind each part are in [specs/](specs/).

## Licence

[MIT](LICENSE), by Alexis Pojomovsky. *Mandu'a* is Guaraní for memory, or to remember.

Made with ♥ in Paraguay.
