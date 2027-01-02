# 0021: Easy server and device setup

Status: accepted

Changes how a [sync](0008-sync.md) server is deployed and how devices join it.
Replaces the first step of the [desktop setup](0012-desktop-sync-setup.md) and
gives the terminal app the same steps. Encryption of notes, conflicts and the
synchronization itself do not change.

The `make server-*` commands below work from the source. The installed program has the
same ones as `mandua server ...`, see [spec 0024](0024-installed-program.md).

## Goals

- One command puts a server on another computer. No file to edit, no secret to
  invent, no proxy or tunnel.
- A device joins by pasting one code, in any app.
- The server's data is in a directory the user chose, can see and can back up.

Not included: finding servers that nobody knows on the network, QR codes, removing a single device, which came with [0040](0040-device-keys.md),
disconnecting a folder, which came with [0040](0040-device-keys.md#leaving), changing a passphrase, servers that are not x86_64, rootless Docker.

## Approaches considered

| | For | Against |
| --- | --- | --- |
| **Built-in TLS, pinned by the code** (chosen) | Nothing else to set up; works with a bare address | The port is open to the network |
| Own HTTPS proxy or VPN | Standard, no open port of ours | Every user has to build it. Kept as the advanced way |
| SSH tunnel | Exposes nothing | Must stay open on each device |

## Data directory

- Everything the server needs is in one directory, in `server.sqlite`: sealed
  notes, wrapped vault key, token and certificate. It belongs to the user who
  installed the server and only they can read it.
- In a container the server refuses to start if `/data` is not mounted, or is a
  Docker volume, and says how to mount a directory. The image declares no volume,
  so Docker cannot create one silently. `docker/compose.yaml` requires a directory
  as well. Only one server can use a directory at a time.
- Nothing we provide ever deletes the directory.

### Backup

- `mandua-server <directory> backup` writes `backup.sqlite` in the same
  directory, replacing the previous one only once complete. It works while the
  server runs. It needs as much space again as the data.
- `make server-backup [HOST=...] [FILE=...]` does that and brings the copy to this
  computer. Backing up the directory with any other tool is fine too, using
  `backup.sqlite`: a live `server.sqlite` may be copied halfway through a change.
- `mandua-server <directory> restore <file>` checks the file, sets the current
  database aside in the directory and puts the copy in its place. It refuses while
  a server uses the directory. New revisions start far above the old ones, so a
  device never mistakes one for a version it already has.
- `make server-restore FILE=... [HOST=...]` stops the server, does that and starts it
  again. Devices that were connected then keep working.
- The copy has the server's certificate key: whoever holds it could pose
  as the server, but not read the notes.

## Identity and connection code

On its first start the server creates a certificate, and keeps it. It then serves only HTTPS
(TLS 1.3). Each code connects one device and lasts a day ([0040](0040-device-keys.md)).

    mandua://192.0.2.50:8787/#<86 characters>

- The 86 characters are the SHA-256 of the certificate's public key, the invitation, and 16 bytes of
  the hash of the last change of key, which are zeros in a code of the server.
- If a relay was accepted ([0045](0045-anywhere.md)), the code has more, so that a new device can be
  connected from another network: `#<relay>,<relay>~<128 characters>`, where the last ones also have
  the key that the server is found by, which opens nothing.
- The app accepts exactly that key, whatever the name or date in the certificate,
  and checks it before sending the invitation. Another server at that address is
  refused with an explanation, never with an option to continue.
- A code that is cut short or altered in form is refused before any contact.
- The code gives access to the encrypted data: it can be used to download, replace
  or fill the server, not to read notes. It is treated like a password: hidden on
  screen until asked for, and not written to logs by the server.
- `mandua-server <directory> code --address <host[:port]>` prints a new one.
- If the server's address changes, pasting the code with the new address into *Connect to
  Server* is enough; nothing is uploaded again.

Advanced: with `--http` the server speaks plain HTTP, for use behind a proxy, and
takes a token from `MANDUA_TOKEN`, with which devices join; such a server has no code. The address,
token and *Allow unencrypted HTTP* fields stay available under *Advanced*. Devices
already set up keep working against a server started with `--http`.

## Installing the server

    make server-install HOST=you@host [DIR=...] [ADDRESS=...] [PORT=8787]

Without `HOST`, it installs on this computer. `DIR` is a path there and defaults
to `mandua-server` in the home directory.

1. Checks the other computer first and changes nothing if something is missing:
   Docker usable without `sudo`, x86_64, a writable `DIR`, a free port. Each
   failure says what to do.
2. Copies the image over SSH and starts it. The container runs as the user, with a
   read-only system, at most 512 MB of memory, and starts again after a reboot.
3. Waits until the server answers from this computer, using the code.
4. Prints the directory and the connection code. `ADDRESS` defaults to the one SSH
   reached. If step 3 fails, it says so and names the likely causes, a firewall
   or an address other devices cannot reach.

- Running it again updates the server and keeps the directory. If the new
  version does not start, the previous one is put back.
- `make server-code` prints a new code; `make server-uninstall` removes the
  container and image and prints where the data remains. Both take `HOST`.
- An installed server remembers its directory, address and port, so updating needs
  none of them. Installing over it with another `DIR` is refused, as the data
  would be left behind.
- They touch only the container `mandua-server` and its image.
- The port is open on every network of that computer, and Docker bypasses
  firewalls such as `ufw`. `LISTEN=<address>` limits it to one interface, such as
  a VPN. The documentation advises against exposing it to the internet, as the
  design has had no security audit.

## Set up by the app

`ServerSetup` in the core puts the server in another computer for somebody who has only an app. They
give its address, a user and the password there. Neither computer needs Docker, and nothing needs
`sudo`.

What it does, in order. Until step 6 nothing changes in this computer, and a failure or *Cancel* also
takes away what was put in the other one:

1. Enters with the `ssh` of the system and looks: Linux on x86_64, glibc 2.38 or later, a free port,
   and no server there. One that is there is never touched, in Docker or not: the app says to get a
   code from a device that uses it.
2. Copies `mandua-server` and its two libraries to `~/.local/lib/mandua-server`.
3. Copies the data of the server that this computer runs ([0046](0046-pairing.md#the-computer-that-serves)),
   with the backup and restore of above, to `~/mandua-server`. If nothing was connected, one is begun
   here first, only for this, with the passphrase and the recovery key. So there is a single way.
4. Starts it as a service of the user, which starts with the computer as the system lets users ask for
   that themselves (`loginctl enable-linger`). If it does not, `cron` does it. With neither, it says so.
5. Connects to it from here, with its key and the credential of this device. An answer that comes
   from this computer, which has the same key, does not count.
6. Refuses changes in the data of here, and compares both: keys, devices, notes, records and relays. If
   a device changed something meanwhile, it goes back to 3. If they are equal, this folder uses the
   other one from then on.
7. Synchronizes, and the computer stops serving. The other devices find the same server at its new
   address by themselves.

**Nobody uses it yet.** From 3 to 7 two servers have the same key, and a device that wrote in the wrong
one would lose what it wrote. So the new one has a file `waiting`: while it is there it does not
answer to who looks for it, neither in the network nor over a relay. The first thing that a device
writes removes it, and this computer writes only after step 6. A server with that file can be
replaced by another try, which puts aside what it did not make itself. If the app is killed between 6
and 7, any later synchronization does what is missing. What was served here stays in this computer and
is not used again, as another server with that key would confuse the devices.

### What is lost, and what is checked

- **The isolation of the container.** The server runs as that user and can read and write what that
  user can. It only has `NoNewPrivileges`, a limit of memory with systemd, and files that only that
  user reads. Whoever wants the container installs it with the command, as above.
- **The first visit proves nothing.** Nobody can tell that computer from one that pretends to be it in
  the same network, and such a one gets the password that was typed. After that its key is kept, in
  `known_hosts` of the state folder, and another one is refused before the password is sent. A key that
  the user knows from their own ssh counts from the first time.
- When another key answers, the app says that somebody may be posing as it, and offers *It Was Installed
  Anew*, which is never the button that `Enter` presses. Then it forgets the key of that computer in its own
  file, and only what answers now counts: the file of the user's own ssh is not read that time, nor changed.
- It would get no notes: they go encrypted, as to any server. But it would have the credentials' hashes
  and the key of the server, and could pose as it.
- **The password** is in the memory of the app while it works, and is forgotten then. `ssh` gets it
  from a pipe, through `SSH_ASKPASS`, so it is in no argument, environment, file or log. Without one,
  the SSH keys of the user are used.
- The port is open on every network of that computer, as with Docker. A firewall there applies.

### Updating it

What the app put there is as old as the day it was put, so the app that is newer offers to update it.
It never does it by itself: that would need the password to be kept, or a way in that is always open.

- A server that the app set up (`--from-app`) tells its version and the time of its commit to the devices
  that it knows, with each answer. If that is earlier than the app's own, *Devices* says that there is an
  update, with the button *Update It*. One that was installed by command tells nothing, and is updated as
  it was installed.
- It asks for the password there again. The address and the user are filled in; the user is kept in this
  computer once it worked, and the password never.
- It enters, and goes on only if the program and its data are there, and that is the computer that this
  device uses. It copies the new program beside the one of before, and checks that it runs.
- It stops the server, copies `mandua-server` to `mandua-server-before-update`, which replaces the copy
  of the update before, puts the new program in place and starts it. Without room for the copy, or if the
  new one does not start, it goes on with the program and the data of before. The data that the new one
  may have touched is set aside and not erased. No device can have written in it, as it never answered.
- From when it stops the server it cannot be cancelled, and goes on there even if this computer goes
  away.
- Meanwhile the devices keep their notes and changes, and synchronize when it answers again.

It works from any computer with Linux that is connected, with a user and password of there.

### From Windows

The app for Windows does the same, with the `ssh` that Windows brings and never another one:

- The password waits in a named pipe that only this user can open and no other computer can. A small
  program beside the app, `mandua-answer`, gives it to `ssh`, which there cannot run a script.
- That needs OpenSSH 8.4, as one before would wait for ever for somebody to type. The app asks it for its
  version, and without one that serves it asks for a code, as if it could not do it.
- The installer brings the three files that are put in the other computer, in `server`.
- `ssh` and what it starts end together, also if the app ends.

Checked with a stand-in for `ssh` on a real Windows, for each change. That the real one takes the
password this way was tried once, on Windows Server 2022, with its own server of SSH.

Not included: an always-on device with ARM, Windows or macOS; moving from an always-on device to another; IPv6.

| | For | Against |
| --- | --- | --- |
| **The `ssh` of the system** (chosen) | Nothing to add; its fixes come with the system | Its answers have to be told apart by their words |
| A library for SSH | The same in all systems | A large dependency that guards a password |

## Joining from the apps

*Connect to Server* has the same steps in every app, from the command list, the settings,
or *Sync Now* before being set up. The terminal app shows it as a panel, and works
with keyboard and mouse.

1. **Connection code.** A code already on the clipboard is not read without
   asking; the user pastes it. *Advanced* offers address and token.
2. **Passphrase.** New server: choose one, typed once and seen. Otherwise: enter it, or the
   recovery key. If this folder and the server both have notes, it says that they
   will be combined and that nothing is deleted.
3. **Recovery sheet.** New servers only. Saving the page is enough to go on. Who prefers it sees the key
   instead, to copy it or write it down, and says *I Have It*.
4. **First synchronization.** Shows how many files are done, then the result. It
   can be left running in the background.

*Not on the Same Wi-Fi?*, in *Add a Computer* of [*Devices*](0038-onboarding.md#one-window), makes a code, hidden until asked, with a *Copy*
button and what to do with it. It is available once a folder is set up with a code.

Secrets are hidden while typed, except a new passphrase and a code, which serves once. The apps keep responding while the server is
contacted, and waiting can be cancelled, except while a vault is being created.
Neither app can be left, by its own commands, before the recovery key is saved
or seen. A failure keeps what was typed.

Errors say what happened and what to try. At least these are told apart: no answer,
a different server at that address, a refused device, a wrong passphrase.

### First launch

An empty folder that is not set up opens with two choices: *Start Fresh* and
*Connect to Server*. The choice disappears once there is a note, and starting
fresh is remembered. Writing a note is always possible meanwhile.

### Elsewhere

- `mandua <notes> sync setup` asks for the code, so that it does not end up in the
  shell history. `sync setup <url>` keeps working for the advanced way.
- The terminal app's container uses the host network, as the desktop's does, since
  a server can be chosen at any time. The app still contacts nothing until set up.
- MCP has no setup tool on purpose: codes, passphrases and recovery keys should not
  pass through an AI model. This is an exception to its parity with the apps.
- The steps live in the core library, not in the apps, for other front ends.

## Acceptance criteria

- Tests against the real server: a code joins one device; a server with another
  certificate never receives the invitation; cut and malformed codes are refused.
- A backup taken during writes opens, passes SQLite's integrity check and, once
  restored, lets the devices of then synchronize.
- The server refuses a Docker volume and an unmounted `/data`, and accepts a
  directory.
- Installing, updating, restoring and uninstalling are run against a throwaway
  directory on this computer, and leave the directory in place. A failed update
  leaves the previous server running.
- Every step of the setup is driven in both apps, including a wrong passphrase and
  an unreachable server.
- Devices set up before this change still synchronize with a `--http` server.

- `make always-on-test` has the app set one up in a container with systemd and sshd, from another one:
  with a wrong password, a firewall, a restart of that computer and another key. A phone that was
  connected finds it without doing anything. `ALWAYS_ON_SYSTEM` is `debian`, `ubuntu` or `fedora`.
- The same test updates it, first with a program that does not start, after which it goes on as before,
  and then with a good one.
- With a stand-in for ssh: an update that fails at each step leaves the same program and notes working.
- With a stand-in for ssh: every refusal leaves both computers as they were, what a phone writes while
  the server moves is not lost, and the password is in no argument nor environment.

Real computers, with their routers and firewalls, can only be verified with the user.
