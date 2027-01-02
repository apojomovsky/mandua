# Synchronization

Everything is encrypted before it leaves the device. Synchronizing is optional: without it, notes stay
where they were written. There are two ways, and you can begin with the first:

- **Your phone and your computer**, with nothing else. They pass changes while the computer is on, with
  Mandu'a running.
- **An always-on device**, such as a small server at home, for any number of devices at any time.

## Your phone and your computer

Both have to be on the same Wi-Fi.

1. On the computer choose *Devices*, *Add a Phone*. The first time you choose a
   passphrase and save a recovery key. After that you type the same passphrase for each device that
   you add, always on the computer and never on the phone.
2. Point the camera of the phone at the code, and touch the link. It opens Mandu'a, which asks whether
   that is your computer. If the phone has notes, it asks once more before they go there.
3. Type on the computer the four digits that the phone shows.

The notes of both are combined, and nothing is deleted. If the camera does not read the code, choose
*Type It Instead*, and in the settings of the phone *Devices*, *I Have a Code*.

- **The computer has to be on, with Mandu'a running.** Its window may be closed if you let it stay in the
  tray. What you write meanwhile waits on the phone.
- If the phone says that your computer does not answer, a firewall on the computer may be in the way,
  or a Wi-Fi for guests that keeps devices apart. Windows asks the first time: allow *private networks*.
- To add another computer, choose *Devices*, *Add a Computer* on the one that has your notes, and type
  its code in *Devices*, *I Have a Code* on the other. That one shows four digits, to type on the first.

### If a device is not connected any more

It may have been removed, or the device that it was connected to was replaced. Its notes stay on it, and
nothing is lost. *Devices* then says what to do: get a code from one that still works. If none does,
choose *None of Them Works* and *Begin Again* on the computer with your notes, and add the others to
it. A phone that is connected elsewhere can also change to another computer: point its camera at the code,
and it asks.

## With an always-on device

A computer that stays on keeps an encrypted copy, which it cannot read, and passes changes between your
devices at any time.

From a computer with Linux choose *Devices*, *Add an Always-On Device*. Give the address of that computer
and the user and password that you have there, and Mandu'a does the rest. Devices that are connected
already go on by themselves. It needs:

- Linux: Debian 13, Ubuntu 24.04, Fedora 39, or a later one, with a processor from Intel or AMD.
- SSH turned on. *What Do I Need?* in the app says how, and where to find its address.

The first time, be sure that the address is right: whatever computer answers there gets the password
that you type. It is not kept.

When the app is newer than what it put there, *Devices* says so: choose *Update It* and type that password
again. The data there is copied first, to `mandua-server-before-update`, and if the new version does not
start, the one of before goes on. Your notes stay on each device meanwhile.

Mandu'a puts a program in the home directory of that user, which starts with the computer. Its port is
open on every network of that computer. **Do not expose it to the internet.**

## With an always-on device, by command

This way is for who prefers a container, or has an older Linux there.

### 1. Install the server

Put it on a computer that you reach through SSH, or leave its name out for this one:

```sh
mandua server install you@host
```

It needs Docker on both computers, usable without `sudo`, and an x86_64 processor on the
server. The server makes its own certificate, so there is no domain, proxy or
certificate authority to set up. At the end it prints the **connection code** and offers to
connect the notes of this computer.

A code connects **one device** and lasts a day. It gives no access without your passphrase, but do not
share it: whoever has it can try to guess the passphrase.

> By default the port is open on every network of that computer, and Docker bypasses
> firewalls such as `ufw`. Use `--listen <address>` to accept connections on one address
> only, such as that of your VPN. **Do not expose the server to the internet:** the design
> has had no security audit.

### 2. Connect each device

The apps call the server your **always-on device**, which is all that it is: one that never
sleeps, keeps an encrypted copy that it cannot read, and passes changes between the others.
Connect the first one at home, where they reach it through your network. Whether they also do it [away
from home](#away-from-home) is up to you.

Open an app and paste the code:

- In the app: *Devices*, *I Have a Code*. On the phone, *Devices* is in the settings.
- Without opening an app: `mandua connect`.

Each device needs a code of its own. *Devices*, *Add a Computer*, *Not on the Same Wi-Fi?* makes one on
any computer that is connected, and so does `mandua server code you@host`.

*Devices* also lists every device that shares
the notes, with when it was last seen. There you can give each a name that you recognize.

### Away from home

The first device that you connect asks whether to synchronize from other networks too, for all of
them:

- **Use a relay.** Your devices find each other over the internet through a relay, a computer that
  introduces them. Usually the notes then go straight from one to the other. If they cannot, they
  pass through the relay, sealed: it cannot read them. It sees the internet address of your devices,
  when they connect and how much they send. No port has to be opened.
- **Only at home.** Nobody else takes part. What you write elsewhere waits until you are back, or you
  use a VPN of yours on both sides.

*How does this work?* tells what each one can see and how it is encrypted. Change your answer
whenever you want in *Devices...*, on any of them, while it reaches the always-on device. With a relay,
the codes made from then on also connect a new device from anywhere.

The relays are the public ones of [n0](https://www.iroh.computer), the makers of iroh, which Mandu'a
uses for this. They are free and come with no guarantee: if they close one day, you go on
synchronizing at home. Who has a server on the internet can use [a relay of their own](relay.md).

### If you give a device away

On that one, open *Devices...* and choose *Disconnect...* beside it. It synchronizes once more and then
stops. **Its notes stay on it**: erase it as its system says before giving it away. The others take it off
their lists by themselves.

### If you lose a device

Open *Devices...* on another one and choose *Remove...* beside it.

- It stops synchronizing, and your notes get a new key that it does not have: it cannot read
  what you write from then on, not even with a copy of the server's data.
- **The notes that were already on it stay there.** Whoever gets past its screen lock can read
  them. The phone asks for its own screen lock before it removes another device.
- Nothing changes on your other devices, and the passphrase and the recovery key are the same.
- It stays out, even if you go back to a backup of the server. To let it in again, connect it with a
  new code and your passphrase. What was written on it meanwhile is combined.

## 3. Keep the passphrase and the recovery key

The first device chooses the passphrase that encrypts the notes, and shows a recovery key
**once**. The other devices ask for either one. *Save Recovery Sheet...* makes a page with that key
to print: keep it on paper, away from your devices, and delete the file.

**If you lose both, nobody can read the copy on the server, including you.** The notes on
your devices are not affected.

## While you work

The apps and the MCP server synchronize when they start, a second after a change, as soon as
another device sends one, and before closing. Turn *Automatic sync* off in the settings to
synchronize only on request. A [phone](android.md) does what Android allows while the app is
closed.

Closing the window of the desktop app leaves it running once a device is connected,
with an icon beside those of the system, or beside the clock of Windows. It asks the first time, and *Keep running with the
window closed* in the settings changes it. `Ctrl+Q` ends it. A computer that sleeps does not
synchronize.

*Start when I log in*, in the settings, opens the app with your session, with only its icon and no
window. Open Mandu'a as always, or click the icon, to see it: there is only ever one running.

The apps show the state of synchronization, such as *Up to date*, *Changes to send* or
*Only on this computer*, and name what arrives. Click or tap that to synchronize now, press
`s` in the terminal app, or run `mandua sync`. On the desktop, point at it for details.

If it turns amber, the same click says what is wrong, whether your notes are safe and what to do. Files
that cannot be sent or received are listed there with the reason.

## When two devices change the same note

- Changes to different lines of a Markdown note are merged.
- If they overlap, both versions are kept: the server's under the original name, yours as
  `<name>-conflict`. Both say *2 versions* in the list until you choose one with *Keep This One*.
  The other goes to the trash.
- A note deleted on another device goes to `.trash/`, unless it was changed here.

All files are synchronized, attachments included, except hidden ones, symbolic links and
files over 32 MB, which the apps name.

## Looking after the server

| Command | Action |
| --- | --- |
| `mandua server install` | Install, or update keeping the data |
| `mandua server code` | Make a code, for one more device |
| `mandua server backup` | Bring a copy of the data to this computer; `--file` names it |
| `mandua server restore --file <copy>` | Go back to such a copy; what it replaces is kept. Your devices stay connected, and removed ones stay out. If the data that it replaces was lost, devices added after the copy have to be connected again, and those removed after it have to be removed again |
| `mandua server uninstall` | Remove the server, but not its data |

All take `you@host`. When installing:

| Option | Meaning |
| --- | --- |
| `--dir` | Where the data is kept there; `mandua-server` in the home directory by default |
| `--address` | How devices reach that computer, if not as SSH does |
| `--port` | Another port than 8787 |
| `--listen` | The only address of that computer to accept connections on |

If the server moves to another address, connect each device again with a new code: nothing is
sent twice. Backups are explained in [Files and backups](files.md).

## Behind a proxy of your own

Start from [docker/compose.yaml](../docker/compose.yaml) and `make server-image`, from the
[source](development.md). On each device, *Advanced* takes the address and token instead of a
code, or use `mandua <folder> sync setup https://notes.example.org`, with `--allow-http` to
accept plain HTTP inside a VPN. That token lets any device join, as long as it also has the
passphrase, so after removing a lost device start the server with another one: those that are
connected do not need it again. `MANDUA_CODE`, `MANDUA_TOKEN` and `MANDUA_PASSPHRASE` replace
the prompts when set.

Behind a proxy, Mandu'a cannot limit how many connections each device opens, so let the proxy do it.

## Limits

- The server stores only the latest version of each note, so it does not protect against one
  deleted or changed by mistake.
- It learns how many files there are, their sizes and when they change.
- It has only been built for x86_64.
- Certificates from a private authority are not trusted.
- `.local` host names may not resolve on a phone.

No independent expert has reviewed the encryption: see [what was checked](../SECURITY.md#what-was-checked).
How it works is in the specifications: [encryption](../specs/0008-sync.md),
[automatic synchronization](../specs/0010-automatic-sync.md) and
[setting it up](../specs/0021-easy-sync-setup.md).

## A copy in one file

*Save a Copy...* writes all your notes and their attachments to one `.zip` file. With a single
device, it is what brings them back if that breaks, so keep it somewhere else. Whoever opens the
file can read your notes, as any computer opens it, also without Mandu'a.

*Bring Back a Copy...* adds the notes of such a file, on any device. It never replaces one of
yours: what is there already is skipped, and a note that is different comes back beside yours, as
`Name copy`. If the file is damaged, nothing is added. It only reads files that *Save a Copy* made;
of any other `.zip`, take the files out and put them in the folder of your notes.

Settings and the trash are not part of it. Both commands are in the File menu of the computer and
in the settings of the phone, and also in the command line:

```sh
mandua copy ~/Documents/notes.zip
mandua bring-back ~/Documents/notes.zip
```
