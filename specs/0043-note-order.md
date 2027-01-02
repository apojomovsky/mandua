# 0043: The order of notes

Status: accepted

## Scope

The list of notes had one order, by name. People also look for what they worked on lately, and
names with numbers were out of order. *Sort Notes...* chooses one of four:

| Order | In the settings |
| --- | --- |
| Name, A to Z; what everybody begins with | `sort=name` |
| Name, Z to A | `sort=name-backwards` |
| Last changed, newest first | `sort=newest` |
| Last changed, oldest first | `sort=oldest` |

## Names

- Neither case nor accents count, but ñ comes after n, whatever the language of the app. A search
  for *nandu* still finds *Ñandú*.
- Digits together are a number: *Chapter 2* comes before *Chapter 10*. Of two that are equal, the
  one with fewer zeros in front goes first.
- The full name decides between those that read the same, so that every device agrees.

## Folders

- They come before notes at every level, in the same order as notes.
- By last change, a folder is as new as its newest note, at any depth. Those without notes have
  no date and come after the others, by name.
- Equal dates go by name, from A to Z, in both directions.

## Dates

- The date is that of the file, which [synchronization](0008-sync.md) keeps.
- Correcting the links to a renamed note does not make a note new. Its date moves by a
  millisecond, which is how the search index sees that it changed.
- By last change, each row says its age as *Home* does, a folder that of its newest note. Where
  there is no room, the name stays and the age goes.

## Choosing it

- *Sort Notes...* is in the *View* menu and the palette, and shows the four with the present one
  marked. On the desktop it is also a button beside the search, whose hint tells the order, and in
  the menu of the empty sidebar. On the phone it is a button of the list.
- `o`, with the keyboard in the list, opens it on the desktop and in the terminal.
- The open note stays selected and folders stay folded. If the note was in sight it still is;
  otherwise the list goes to its beginning.
- Each folder of notes on each device has its own, with the other [preferences](0025-where-things-are-kept.md).

It applies to the list of notes and to a [search in it](0022-finder.md#the-list-of-notes), which is
flat: each note goes by its own name or date, whatever its folder, and shows that folder and not its
age.
Quick Open, *Home*, *Tasks* and the trash have orders of their own. `mandua list` and agents do
not depend on what somebody chose on a screen.

## While writing

- The list stays where it was scrolled when a note moves in it.
- On the desktop nothing changes place while the pointer or the keyboard is in the list, so that
  a click does not open another note. It is put in order on leaving. What is new or gone shows
  at once.

## Left out

- By creation: no file system keeps an honest date once a file was copied or synchronized.
- By hand: it needs a file of its own that synchronizes and joins changes. A number before the
  name does it in every program.
- A different order for each folder, and folders among notes.

## Acceptance criteria

- Tests of the core compare names with numbers, ñ and accents, folders at depth, empty ones and
  equal dates, and get the same order from any shuffle.
- Ten thousand notes are listed in less than 100 ms in both kinds of order.
- In each app, choosing an order moves the rows, keeps the open note and lasts after a restart.
