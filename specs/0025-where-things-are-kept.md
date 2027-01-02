# 0025: Where things are kept

Status: accepted

A copy of the folder of notes has to be a whole backup. It used to give away the key to
the notes on the server and its token too, wherever it was copied, uploaded or shared.

| Place | What | In a backup of the notes |
| --- | --- | --- |
| `<notes>/` | Notes, attachments, trash | Yes |
| `<notes>/.mandua/` | Preferences, open tabs, recent notes, folded folders, a new note that has no name yet, search index, record of the synchronization | Yes |
| `~/.local/state/mandua/connections/` | Address, token and key of each connection | No |
| `~/.config/mandua/config` | Which folder of notes is the main one | No |

On a phone all of them are in the private folder of the app, out of the backups of Android
([spec 0028](0028-android-app.md)). The rest of this page is about computers.

`XDG_CONFIG_HOME` and `XDG_STATE_HOME` are respected. Nothing in `.mandua/` is
synchronized.

## Preferences

- Each folder has its own, in `.mandua/settings`.
- An app that opens a folder without any gives it a copy of those of the main folder.
  Agents and commands only read them.
- One version kept them in `~/.config/mandua/settings`. The main folder takes them back
  when an app opens it, over older ones it may have.

## The record of the synchronization

It tells which version each file had when it was last synchronized. A file that is in
the record but not in the folder was deleted by the user, and is moved to the trash on
the other devices. The record must therefore always be as old as the files. Kept
elsewhere, an old copy of the folder put back in place would delete everything newer
from every device. In the folder, both go back together.

## Connections

- A connection is one file, named at random and readable only by the user. The folder
  knows its name, so moving or renaming the folder changes nothing.
- A copy of the folder on the same computer stays connected. On another one it has to
  be connected again, with the code and the passphrase, and then only sends and
  receives what differs.
- Connecting again writes a new file and removes the former, so other copies of the
  folder made on this computer have to be connected again too.
- A connection whose key is not for the notes in the record is not used.
- The first program that opens a folder connected by an earlier version moves its
  secrets out. They are written in the new place before they are removed from the
  record, whose space is then overwritten. Copies made before still have them.
- A program in a container that was not given the place for secrets moves nothing and
  refuses to connect, as they would be lost with the container.

## Acceptance criteria

- After connecting, or moving an earlier folder, no file in the folder has the token
  or the key, and synchronizing works without asking for anything.
- An old copy of the folder, put on another computer and connected, has the notes and
  preferences it had, receives what is newer and deletes nothing.
- A moved folder stays connected.
