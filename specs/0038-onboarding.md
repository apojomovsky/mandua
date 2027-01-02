# 0038: First run, connecting devices, and losing one

Status: accepted

For people who know nothing of servers. Changes the first launch and the joining of
[0021](0021-easy-sync-setup.md), and brings forward from [0033](0033-mesh.md) what a computer
and a phone need to do without a server.

## Goal

- Somebody installs the app, opens it, and knows where their notes are and who can see them.
- A phone and a computer are connected by scanning a QR code: no server, and nothing long
  to type on the phone.
- A lost device is shut out from another one, and a new one takes its place.

Not included: synchronizing over the internet, a phone with a phone, a tutorial, sharing notes.

## Approaches considered

| | For | Against |
| --- | --- | --- |
| **The computer serves the phone, with what the server already does** (chosen) | No server to install; the synchronization that exists and is tested | The computer has to be on, and both on one network |
| All of the mesh first | Any two devices | Much more to build before anybody gains from it |
| A QR code for a server that was installed | Little work | Still needs a server |

## Words

| Before | On screen |
| --- | --- |
| Server | *Always-on device*. The command stays `mandua server`, and the guide says that they are the same |
| Connect to Server | *Devices*, and there *Add a Phone*, *Add a Computer*, *Add an Always-On Device* or *I Have a Code* |
| Start Fresh | *Start Here* |
| Synced | *Up to date* |
| Offline | *Not connected* |
| Recovery key | *Recovery sheet* |

## First run

A card in *Home*, under the logo, not a wizard. Notes and tasks can be written without choosing, and the card goes
away with the first one.

- **Use it on this computer**: no account, nothing is sent to anybody, notes are files in a folder.
- **Connect My Devices**: opens [*Devices*](#one-window). On the phone it is *Connect to My Computer*.
- *I already have a folder of notes...*
- The phone also says that what is only there is lost with it.
- The state, *Only on this computer*, is always in sight and leads to connecting.

### A folder that is missing

A disk may not be connected, or the folder may have been moved. That is not a first run:

- Each folder that had something is remembered. If it is not there, or an empty one is in its place,
  the apps say where they looked and that nothing was deleted, and offer to look again or to choose
  another folder. None is created, and there is no button for it: another one can be made while
  choosing. The command line only tells.
- If it goes while the app is open, what is written stays on screen and is told as not saved, and is
  saved when the folder is back. Nothing in the core makes it again.
- Synchronizing stops, also halfway, rather than take the notes as deleted.
- Choosing an empty folder on purpose is fine: then there is nothing to miss.
- In the phone the notes are inside the app, so it does not apply.

## One window

Everything about devices is in *Devices*, the only command for it besides *Sync Now*. Somebody chooses a
thing that they have, never a method.

- **Before connecting** it offers *Add a Phone* and *Add a Computer*, and smaller *I Have a Code* and
  *Add an Always-On Device*. *Add a Computer* asks which of both has the notes: that one chooses the
  passphrase and shows a code, and the other takes it, [as a phone does](0046-pairing.md#another-computer).
- **Once connected** it lists the devices, with the same two buttons, and what to do away from home. If this
  computer serves the others, it says that it works while this computer is on. Otherwise it says at which
  address the device that shares the notes is, and if it does not answer, where it was last. It does not
  call it always-on, as it may be another computer.
- Each thing leads back to the list. The phone has it in its settings, and adds phones from a computer.
- Any code goes where a code is asked for. The phone tells them apart; a computer that is given the
  code for a phone says where to get its own.
- The address and the token of a server without a code are given in the command line only, or on the
  phone by typing the address as the code.

## Connecting

1. On the computer, *Devices*, *Add a Phone*. The first time it asks to choose a passphrase, and offers
   the recovery sheet. After that it asks for the same one, each time that a device is added.
2. It shows a QR code. The user points the camera of the phone at it and touches the link, which
   opens Mandu'a.
3. The phone connects over TLS 1.3, accepts only the key told by the code, and only an address of a
   local network. It asks *Is this your computer?* If the phone has notes, it asks once more,
   saying that they will go to that computer.
4. The phone shows four digits, and they are typed on the computer. Only then does the computer let
   it in, and hands over the keys of the notes.
5. The notes of both are combined, and nothing is deleted.

- The code has an address, 128 bits of the fingerprint of the key, and a secret of 40 bits. It
  serves once and for two minutes, and renews itself for ten.
- The number is random, made by the computer and sent over that connection. Three mistakes cancel.
  Whoever photographs the code can use it up, but the phone of the user then shows no number.
- The same code can be typed, for a phone without a camera or one whose camera does not read codes,
  and then lasts ten minutes. Another computer is connected with *Add a Computer*.
- The computer is found again when its address changes.
- The name that a device gives itself proves nothing, and is shown as such.

### The passphrase

It is typed on the computer and never on the phone. The computer does not keep it, nor what comes
from it: that lets devices in and opens every key that comes after a removal
([0040](0040-device-keys.md#who-is-in)). A computer that kept it could go on reading after it was
removed. It is asked for before the code is shown, and what comes from it is forgotten once the
phone is in or the window closes.

### The link

- It is `https://apojomovsky.github.io/mandua/connect#` and the code. Android verifies with a file
  of that website that it belongs to this app, so no other app can take it, as one could with a
  `mandua://` link.
- What goes after the `#` is not sent to the website. The page has no scripts and loads nothing from
  others. Whoever changed it to read the code would still need to be in the same network, before the
  phone, and the number typed on the computer.
- Without the app, the page says how to get it, and to scan the code again afterwards. It is
  `site/connect.html`, in English and Spanish, and the night job publishes it.
- The file that Android looks for is `/.well-known/assetlinks.json`, in the repository of the website
  `apojomovsky.github.io`, with the certificates of both keys of `key.lineage`.
- A link only leads to a question. It connects nothing by itself. A phone that is connected asks first
  whether to leave its other devices for that computer, with *Stay as It Is* standing out, and then
  asks step 3 as any other.
- The app has *Connect to My Computer*, which says to point the camera at the code, and takes a
  typed one. It has no scanner of its own, so it asks for no camera. One may come later, with the
  same code.

### The drawings

What to do is also drawn, above the text, as not everybody reads it.

- All use four pieces: a computer, a phone, a small box, which is the always-on device, and a sheet.
  The outline is muted. What one has to act on has the accent colour, a connection that works is
  green, and a problem is amber. No drawing says something that the text does not.
- The core describes each one once, in `mandua/sketch.h`: boxes, lines, arcs, dots and short texts on
  320 x 110 units, with names of colours. The desktop (`sketch_panel.cc`) and the phone
  (`SketchPicture.kt`) only paint that list, in their theme and at any size. The terminal has none.
- Each has a description for who hears the screen, in both languages.
- Tests of the core check that they fit, and that each has its description. `make sketches` takes
  pictures of all in both themes, to look at, and a test of the phone leaves its own.

## Staying reachable

- Once a device is connected, closing the window leaves Mandu'a running, with an icon in the
  system tray: *Open Mandu'a*, how things are, *Quit*. The first time it asks, with *Keep Running*
  chosen, and *Quit* turns this off.
- It is on by default from then on. It is a switch when connecting, and in the settings at any
  time. Without a connected device it is off.
- *Quit* ends it all, and so do `Ctrl+Q` and the end of the session. Without a tray, as on some
  desktops, opening the app again shows the window. There is only one window for the same notes.
- The icon is there only while the window is closed. It uses StatusNotifierItem over D-Bus, without
  a library: GNOME shows it with an extension that Ubuntu includes. Windows shows it beside the
  clock, see [0042](0042-windows.md).
- A computer that sleeps is out of reach, and the app says so.

### Starting with the session

- *Start when I log in*, in the settings, is off until somebody turns it on. The question of the
  first time that the window closes offers it too.
- Then the app starts with the session as `mandua-gui --hidden`: no window, only the icon. The icon
  or starting the app show the window. While it is on, closing the window always leaves the app
  running, also with no device connected.
- There is one app for the same notes. Before reading them it claims them, with a lock that the
  system gives back when a program ends in any way. Whoever comes second shows the window of the
  first, waiting up to ten seconds if that one is still starting, and ends. A hidden one that comes
  second only ends.
- If the notes are on a disk that is not there yet, the hidden one waits for them and asks nothing.
  Starting the app by hand asks, as always.
- It is for the user alone: `~/.config/autostart/mandua.desktop` on Linux, and the value `Mandua` in
  the `Run` key of the user on Windows. The switch says what is really there, also if it was turned
  off in the Task Manager or in the settings of the desktop. Removing the app removes it.
- Where nothing shows such icons the settings say so.
- `mandua-remind` stays, for reminders without the whole app. When both run, one reminds.

`gui_login.sh` checks it on Linux, with several apps started at once. Windows is tried in Wine.

### An always-on device from the app

Whoever has another computer that is always on, with Linux and SSH, gives its address, user and
password, and the app does the rest: [0021](0021-easy-sync-setup.md#set-up-by-the-app). Devices that
were connected to this computer have nothing to do. The texts of its steps are in the core
(`TextOf` and `LinesOf` of `ServerSetup`).

## Connecting again

A device that was connected never reaches a place with no way on:

- The server may not know it any more, or be another that was installed in its place. The apps then
  go to where a new code is given, and say why. So does the command line.
- Where the passphrase of before is asked for, a code can be given instead, and one that was pasted
  there is taken as a code.
- **If no other device works**, the computer can begin again: *None of Them Works*, *Begin Again*. It shares
  its notes as on the first day, with a new passphrase, and the others are added to it. Its notes stay,
  and what it was connected to is not touched until the new passphrase is given, nor erased then.
- In both cases a phone also takes the code that a computer shows, as one that was removed does. The
  first synchronization that works again ends that.

## The recovery sheet

The recovery key is shown once, when the notes are first encrypted. *Save Recovery Sheet...*, beside
it, makes a PDF page to print or store: the key on one line, how to use it, and how to keep it.

- It says to keep it on paper, away from the devices and the notes, and to delete the file after
  printing it.
- It is refused inside the folder of notes, from where it would go to the always-on device. Only
  the user of the computer can read the file.
- The terminal writes it where PDF files go, never over another, which may be of other notes. The
  phone hands it to another app or stores it, and keeps none.
- It has no code to scan: whoever photographs the paper would have the key either way, but a
  camera also sends pictures to other places by itself.
- The command line only shows the key.

## Removing a device

- Each device has a credential of its own. Any connected device can remove another; the phone asks
  for its screen lock first, as somebody may have taken it unlocked.
- The removed one is refused from then on, and a new key encrypts what comes after. Other devices
  get it when they next connect.
- **Nothing is erased from it.** It is told, signed, that it was removed. It keeps its notes, stops
  synchronizing, and offers to be authorized again.
- **Authorizing it again** is done from any connected device, the one that removed it or another,
  with the same QR code and number. What was written on it meanwhile is combined.
- Before removing, the app says what it cannot do: whoever has the device can read the notes that
  are on it if they get past its screen lock.

| Case | What to do |
| --- | --- |
| Lost phone | Remove it from the computer; connect the new one |
| Found again | Authorize it again |
| Lost computer | Remove it from the phone; a new computer shows the code and gets everything |
| Selling a device | *Disconnect...* there, and then its system erases it: its notes stay until then |
| All lost | Only a copy, or an always-on device with a recovery sheet, brings the notes back |

## The list of devices

- Each device writes in its own signed and encrypted card which system it runs (Linux, Windows,
  Android) and whether it is a computer, a phone or a tablet. The others only repeat it: like its
  name, it proves nothing. The always-on device cannot read it.
- All have a drawing for what they are, and below the name the system and when they were seen.
- The last list is kept, and is there at once. While there is no answer it says from when it is,
  and names cannot be changed.
- The window is as high as its list, and scrolls only when it would take most of the screen.
- Only cards with all of this are listed: a device of an earlier version appears once updated.

## A copy in one file

*Save a Copy...* writes all notes to one file, which is the protection of who has one device.
*Bring Back a Copy...* reads it, also on a phone, where nobody could put files in the folder of the
app.

- It is a `.zip` with the notes and their attachments as they are, so that any computer opens it
  without Mandu'a. It is not compressed: notes are small, and pictures already are. No library is
  needed. A format of our own, or an encrypted one, was discarded: a forgotten passphrase would
  lose the notes that the copy is for. The app says that whoever opens the file can read them.
- What is hidden stays out: settings, the trash, the index. So do keys, which are elsewhere (0025).
- It is written whole or not at all, and not inside the folder of notes, where it would be
  synchronized and be part of the next copy.
- Bringing back never replaces or erases. What is there already with the same contents is skipped;
  a different one is put beside it as `Name copy`. Doing it twice adds nothing.
- The file is checked before anything is written. One that is damaged, was made by another program
  with compression, or names a place outside the folder is refused, and changes nothing.
- What is brought back has the date of its last change, to within two seconds, which is what the
  format keeps. That is the hour on the clock, so in another time zone it differs by some hours.
- On the computer it is also `mandua copy [file]` and `mandua bring-back <file>`.
- Agents get neither: they can read every note already, and writing files anywhere would be a new
  power.

## Steps

1. The first run, the words and the icons.
2. *Save a Copy...* and *Bring Back a Copy...*
3. A credential for each device, removing and authorizing again ([0040](0040-device-keys.md)).
4. The computer serves, the QR code, the number, and finding it again. The tray came before.
5. *Your devices* with its picture, *Disconnect*, and the recovery sheet.

## Acceptance criteria

- From a new installation on both, a phone and a computer share notes without a terminal
  or a server, and the passphrase is typed only on the computer.
- Somebody with the QR code but not the number gets no key, credential or name of a note.
- A removed device gets nothing new and cannot read what is written after, keeps its own notes, and
  works again once authorized, without losing what was written on it meanwhile.
- An altered or repeated message never adds, removes or authorizes a device.
- In the title bar of the app or that of the desktop, at any zoom, no dialog hides its buttons.
- A copy saved on one device brings back every note and attachment on a new one, byte by byte, and
  other programs can open it.
- With the window closed, a change on the phone arrives at the computer.
- No text says that something was erased, or is safe, when it may not be.
- Every text is there in Spanish, and fits in 80 columns.
