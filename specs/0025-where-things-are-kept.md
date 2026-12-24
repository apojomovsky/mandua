# 0025: Where things are kept

Status: accepted

Preferences were kept in each folder of notes, so they did not follow the user to
another one. The key to the notes and the token of the server were there too, so
copying, backing up or sharing the folder gave them away.

| Place | What | Belongs to |
| --- | --- | --- |
| `~/.config/mandua/config` | Which folder of notes to use | The user |
| `~/.config/mandua/settings` | Preferences: theme, font, Vim mode, automatic sync... | The user |
| `~/.local/state/mandua/connections/` | Address, token and key of each connection | The user, on this computer |
| `<notes>/.mandua/` | Search index, open tabs, recent notes, record of the synchronization | The folder |

`XDG_CONFIG_HOME` and `XDG_STATE_HOME` are respected.

## Why the record stays in the folder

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

## Coming from earlier versions

- The first program that opens a connected folder moves its secrets out. They are
  written in the new place before they are removed from the record, whose space is
  then overwritten. Copies and backups made before still have them.
- The first app that opens takes the preferences of its folder for the user, if there
  are none yet. Agents and commands read them, but never decide this.
- A folder keeps one preference: whether *Start Fresh* was chosen in it.
- A program in a container that was not given the place for secrets moves nothing and
  refuses to connect, as they would be lost with the container.

## Acceptance criteria

- Preferences changed with one folder open are there with another.
- After connecting, or moving an earlier folder, no file in the folder has the token
  or the key, and synchronizing works without asking for anything.
- A moved folder stays connected; one without its secrets does not, and connecting it
  again sends and deletes nothing.
