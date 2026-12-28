# 0039: The trash, and a small set of icons

Status: approved 2026-12-28. Extends 0003, 0006 and 0008; changes the questions of 0004 (6)
and 0005 (7), and the record of the trash of 0016.

What is deleted can be seen, read and restored in each app, and stays for as long as the user
wants. Notes, folders and the trash get icons.

Two words, never mixed: *delete* (eliminar) moves to the trash, *erase* (borrar) is for good.

## How it is kept

Each deletion has a folder of its own in `.trash`:

```text
.trash/20261226-180203-123456-k3f9/
    about                       path, kind, here or elsewhere, erase date
    files/Projects/Balcony garden.md
```

- The name of that folder is the identifier of the deletion: its time in UTC, to the microsecond, and
  four random characters. So names alone tell the order.
- Two deletions never touch each other, so nothing is numbered in the trash, and a note never
  lands inside a folder that was deleted before.
- `about` is written first and the file is moved after, by renaming. A deletion without files
  did not happen, and is cleaned. If `about` is lost, the name tells the time and the tree the
  place.
- Synchronization uses the same code, so what another device deleted is there too, told apart.
- Erasing renames to `.trash/.erasing-<identifier>` and then deletes. What a power cut leaves
  goes on the next check.
- Links to elsewhere are never followed, nor erased through.
- What was in `.trash` before this version is taken in when first seen: each line of
  `.mandua/trashed` as one deletion with its place, the rest file by file at the path it has.
  Their time is unknown (*Before this version*), and any period counts from that day.

## Restoring

- It goes back where it was, and its folder is made again if needed. Nothing is replaced: a
  taken name gets a number, and the message says so. Folders are never joined.
- If the same file, byte for byte, is there already, the copy leaves the trash and the message
  says *It was already back*.
- *Restore Last Trashed* stays, for the last thing deleted on this device, without the limit
  of 50.
- *Undo* restores the thing of its message, by its identifier.

## Asking

| Action | Asks |
| --- | --- |
| Moving a note or list to the trash | No: the message offers *Undo* |
| Moving a folder with things in it | Yes, with how many notes, and then *Undo* |
| Restoring | No |
| Erasing one or several, emptying | Always, with *Cancel* selected |

## The view

It has the shape of *Notes*: things at the side, the latest first, under *Today*, *Last 7
days* and *Before that*; the selected one in the sheet, read-only, with where it was, when it
was deleted, when it will be erased, *Erase...* and *Restore*. A folder is one row and lists
what it holds. Search is by name and former place. The foot says the period, and that this
trash is of this device only.

| | Desktop | Terminal | Phone |
| --- | --- | --- | --- |
| Open | Icon beside the gear, *Go > Trash*, `Alt+Delete` | `D` in the list, *Go > Trash*, `Alt+Delete` | Icon in the bar of *Notes* |
| Restore | `U` | `u` | *Restore* |
| Mark several | `Space`, `Ctrl` or `Shift` click | `Space` | Touch and hold |
| Erase | `Delete` | `Delete`, `d` | *Erase...* |
| Empty | `E` | `e` | Menu |
| Back | `Esc` | `Esc` | Back |

## How long things stay

*Only when I say so* (default), 7, 30 or 90 days, 1 year, or from 7 to 3650 days. Each device
has its own trash and its own period.

> A thing is erased when its period has passed **and** the app showed it as about to go at
> least 7 days before.

- Each check gives an erase date to what has 7 days or less left: the later of *deletion +
  period* and *today + 7 days*. A later check erases what has reached it. Changing the period
  works the dates out again.
- A check runs some seconds after an app opens and once a day while it is open, away from the
  interface. Agents, reminders, synchronization and other commands never check.
- If today is before the last check, the clock was wrong: the dates are worked out again and
  nothing is erased. Before 2026 there is no check. A time before 2026 is unknown.
- The setting says at once how many things are about to be erased, and when.
- The period is in `.mandua/trash`, not in the settings, which a window writes whole from
  memory and a new folder inherits. It is read again just before erasing; if it is missing or
  damaged, nothing is erased.

## Agents and the command line

- `list_trash` is new. `restore_trashed` takes an optional `id`. No tool erases, empties,
  reads what is in the trash or changes the period.
- `mandua trash` lists, `mandua trash restore <name>` restores, and `mandua trash empty` asks,
  or takes `--yes`.

## Icons

One at most for each row, saying what the thing is, in `muted`, from Lucide 1.96.0.

- Notes have `file-text`, and folders `folder` or `folder-open` instead of an arrow, in the
  desktop and the phone. Names do not move.
- The trash has `trash-2`, without its two lines when it is empty; a picture in it, `image`.
- Menus, buttons with words, tabs and settings have none.
- The terminal keeps `▸ ▾` and adds nothing: the characters there are for notes or trash are
  missing from common fonts, take two columns or are emoji.

## Steps

1. How it is kept, in the core, with synchronization, taking in what is there. Icons of the
   tree.
2. Listing, reading, restoring and erasing one thing; command line and agents.
3. The view: desktop, terminal, phone. *Undo* instead of asking.
4. The period, last, once the dates have proved right.

Later: search inside the trash, one note out of a folder, grouping what one synchronization
brought. A trash shared by the devices is not planned: one device could then erase for good on
all.

## Verification

1. Trash `work`, make it again, trash `work/New`: two things, and restoring or erasing one
   leaves the other as it was.
2. Every deletion by an app, command, agent or synchronization is listed with place and time.
3. A note deleted on one device is in the trash of the other, and restoring it there brings it
   back on both.
4. Restoring never replaces, and never duplicates the same contents.
5. With no period, or a damaged one, no check erases anything.
6. With 30 days: there on day 29, erased on day 30 if a check saw it on day 23, and otherwise
   7 days after the first check that did.
7. Shortening the period erases nothing for 7 days, and going back before then saves all.
8. A clock back in 1970 erases nothing; one in 2099 erases nothing that was not marked.
9. After updating, everything that was in `.trash` is listed, and *Restore Last Trashed* puts
   back what it could before.
10. A trash, restore or erase that is cut short leaves each thing whole in one place.
11. *Undo* restores its own thing even if an agent trashed another after it.
12. The list opens in under 300 ms with 10,000 things.
13. Every text is there in Spanish and fits.
