# 0028: Android app

Status: accepted

## Scope

The notes on a phone, with the same core, server and encryption as on the desktop.
It is an app like the others ([layout](0027-layout.md)): `apps/android/` has its
screens, in Kotlin, and nothing about notes, Markdown or synchronization is written
again there.

## Parts

| Part | What it does |
| --- | --- |
| `core/` | Everything that is not a screen, compiled for Android |
| `bridge/` | C++ that puts one folder of notes behind a few functions |
| `app/` | Screens, in Kotlin with Jetpack Compose |

The bridge takes the name of an action and its details as JSON, and answers in JSON.
So it has no code for each action in the language of Java, and is tested on a computer
without a phone. Two things go apart for speed: how a note looks while it is edited,
asked at every key, and pictures of diagrams. Positions in text are bytes in the core
and UTF-16 units in Android; only the bridge converts them.

| Alternative | Why not |
| --- | --- |
| Everything in Kotlin | Two versions of encryption and merging that have to agree always |
| Qt or Flutter | Another toolkit or language; less native |
| An editor in a web view | A browser inside the app |

The editor is the text field of Android itself with styles on it, not the one of
Compose, which cannot put pictures between lines. Keyboards, corrections, selection
and undo are those of the system.

## Screens

- **Notes**: folders and notes as a tree, *New Note*, which opens a blank page
  ([0049](0049-name-from-the-text.md)), and the state of the connection.
  Holding a finger on one offers to rename, move, duplicate or delete it.
- **Find**: notes by name or text as in [spec 0022](0022-finder.md), or a new one.
- **Note**: editing with [live preview](0015-live-editing.md), and a row of formats above
  the keyboard. The formatted view is one tap away.
- **Connect to Server**: the steps of [spec 0021](0021-easy-sync-setup.md).
- **Settings**: theme of the system, light or dark, accent, live preview, formatting bar, backlinks and automatic
  synchronization; the connection; and *About*, with the licences of everything inside.
- **Diagram**: one diagram, to zoom, with two fingers or with buttons, and move around.

## On a wide screen

From 840 dp, which Android calls expanded and is a tablet on its side, a large window or some open
folding phones, it is arranged as on a computer:

- **The places are at the top**, with *Find* and *Settings*, and not at the bottom. A note is in
  *Notes*.
- **The list of notes stays beside the open one**, which it marks. A button in the bar of the note
  hides the list and brings it back.
- **Tasks has its lists beside the tasks.**
- The other screens, and the text of a note, are no wider than 800 dp, to be easy to read.
- **What is for touch stays**: large places to touch, holding a row for its menu, gestures, the
  formats above the keyboard and the sheets from below.
- Turning the tablet or changing the window keeps the note, the cursor and what was typed.
- Narrower, as a tablet upright, all is as on a phone.
- Left out for now: tabs, and notes side by side.

## With a keyboard connected

- The keys of the desktop do the same, for each command that the phone has. They come from
  `mandua/commands.h`, and are not written again for the phone.
- They go first to the row where the arrows are, then to the app, and what nobody takes to the text.
  `Ctrl+Z` and `Ctrl+Y` belong to where one is writing.
- In the lists, the arrows move, `Enter` opens and `M` moves to another folder or list. `Space` ticks a
  task, `Ctrl+Enter` opens its note and `Delete` deletes it; it marks a note. `Ctrl+G` leaves the
  arrows on the first task.
- Nothing on the screen names the keys, as most people have no keyboard there. The guide does.
- Left out: the palette, as the menus have all commands, and Vim.

## Behaviour

- Commands are those of `mandua/commands.h`. A test fails when one that a phone should
  have is missing.
- Notes are saved while typing and when leaving the app, as on the desktop.
- Checkboxes are ticked with a tap. Diagrams and images show in place of their lines;
  a tap opens the lines, and another on the picture shows a diagram on its own.
- With the cursor in a link, a button opens it. In the formatted view a tap does.
  Web addresses open in the browser, and attachments in the app that Android offers.
- Sizes of text follow the ones chosen in Android.
- While the finger goes back, the place where it leads shows behind, and stopping halfway
  leaves all as it was. Not between Home and *Tasks*, nor where the app may ask first or
  goes to another note.
- When the keyboard leaves little room, as on its side, the bar of the note goes away while
  typing, and then the formats, so that two lines show. In the form for dates only the
  answer and *Set Date* stay in place. From 150 % on, dates are below their tasks.
- What is seen is also said by a screen reader: boxes, days with their month, what is
  overdue and what is folded. While writing it reads the note, and offers to tick the
  task of the line with the cursor.
- *Insert File* takes any file that the system offers.

## Synchronization

- While the app is open it is the same as on the desktop. Pulling down Home, the notes or the
  tasks synchronizes at once, if a device is connected.
- When leaving, what is left goes out in the background as soon as there is a network.
  Otherwise about every 15 minutes, which is the most often that Android allows and
  may take longer to save battery.
- The phone has to reach the server: at home through its network, elsewhere through a
  VPN or an address of one's own.

## Safety

- Notes, the index and the key of the vault are in the private folder of the app.
  They are not part of the copies that Android makes to the account of the user, as
  those would not be encrypted end to end. Removing the app removes them, so notes
  that are only on the phone say so.
- It only asks for the network and what Android needs to synchronize in the background:
  to know when there is a network, stay awake meanwhile and go on after a restart.
- Links and images stay inside the notes, as in [spec 0011](0011-markdown-preview.md).

## Development

- `make android` builds the app and opens it in an emulator, with nothing to install
  but Docker. Notes of the emulator are kept until `make android-reset`.
- `make android-apk` leaves an installable file for phones, without what only the emulator
  needs. It is signed with a key made on that computer, in `.cache/android/key.p12`.
  Releases have their own since 0.1.1, an RSA one for which the first vouches, as the Play
  Store asks for that kind.
  Android only updates an app with the same key.
- `make android-bundle` makes what the Play Store takes, signed with the key of the releases if it
  is on that computer. It has every language, as the one of the app is chosen apart from that of
  the phone, and only the processors that the app is built for.
- `make android-check` runs every test. It is apart from `make check`, which has only
  those of the bridge, as it needs virtualization and an image of several gigabytes.
- Tools are in an image of their own on top of the one of the other programs, with
  exact versions. Building it accepts the licence of the Android SDK.
- CMake builds the bridge and the core as for the other programs. Gradle only builds
  the app.
- From Android 17 on, a server on the same network is out of reach until the user allows it.
  The app asks when it connects and goes on whatever the answer, as a server elsewhere needs
  none. While it is refused, a failure explains it and offers to allow it.
- Android 11 or newer, on 64-bit ARM; also x86-64, for the emulator.

## Tests

| Kind | What |
| --- | --- |
| Unit | The bridge on a computer; the logic of screens in the Java machine |
| Integration | Kotlin with the real core, in the Java machine; every test of the core on Android |
| End to end | The app in emulators, used by touch and keyboard, alone and with a real server and a second device |

The emulator is x86-64. The app for ARM is compiled the same way, and has been tried by hand:
on a phone with Android 17 it connects to a server and synchronizes.

## Not included

Several accounts or folders, sharing from other apps, widgets, scanning the connection
code, notes in the shared storage, and publishing to a store.
