# 0049: A new note is written at once and named later

Status: accepted

## Scope

On the phone, *New Note* asked for a name before the first word. Whoever takes out the phone to write
something down does not have a name yet. There it opens a blank page with the keyboard ready, and the
note takes its name from its first line.

The desktop and the terminal keep asking, as does a name typed in *Find*, and a link to a note that does
not exist has its name already. *New Note Here* of a folder opens a blank page for that folder. A page
that should have a name from the beginning gets it with *Rename Note*.

## When it gets its name

**Once, and only while nobody has named it.** From then on it is a note like any other: changing its first
line does not rename it, and *Rename Note* does.

- When its first line is finished, which is when there is another line after it. Before that the name
  would be half a word.
- Or when the page is left: going back, opening another note, finding, synchronizing by hand, or leaving
  the app, also to choose a file. After leaving, Android may end the app at any time, and what was
  written has to go out to the other devices. The price is that going to another app with half a
  line written gives a note with half a name, which *Rename Note* settles.
- Or when something needs it to be in the list: moving, duplicating, exporting, deleting or editing a
  table.

A page without text, or only with spaces, leaves no file, whatever was written in it before. One with
only marks, such as an empty checkbox, is kept: it is not for the app to say that it is worth nothing.

## The name

It is a rule of the core, `NameFromText()`:

- The first line that has words, as it reads: without the marks of headings, lists, boxes, quotes, bold or
  links, and without the date of a task. The text itself is not changed.
- What a file cannot have on some system (`/ \ < > : " | ? *` and control characters), and the brackets
  that would end a link, are spaces. Neither dots at the beginning, which would hide it, nor dots at the end.
- 60 characters at most, cut between words if there is one to cut at, and never inside a letter with its
  accents. 180 bytes at most, so that there is room for the ending of a second version.
- Names that Windows refuses, such as `CON`, get a number after them, and `AUX.x` loses its dot first.
- One that ends in `-conflict` loses the hyphen, as it would pass for a version of another note.
- Without any words, *New Note*.
- If the folder has that note already, a number from 2 on is added. Upper and lower case count as the same,
  as they are on Windows and macOS. Nothing is ever replaced. `Tasks` counts as taken: it is the Inbox.

## Nothing is lost

Until it has a name, the text is written to `.mandua/new/<folder>/new.md`, as soon and as safely as any
note: after the usual pause, and every few seconds while typing without one. Naming it writes the text there
and then moves that file to its place among the notes. So at every moment it is in one of the two, whole.

| Alternative | Why not |
| --- | --- |
| A file among the notes called *Untitled* | It would reach the other devices, and be renamed a moment later on all of them |
| A name from what there is at the first pause | It would be half a word for ever |
| The text only in memory until it has a name | Ending the app would lose it |

| If meanwhile | What happens |
| --- | --- |
| A synchronization arrives | It neither sees the page nor touches it. If it brings a note with the name that this one was to have, this one gets a number |
| The phone turns | Page, cursor and keyboard stay, as in any note |
| Android ends the app, or it fails | The next time the app opens, what was written is a note named as above, in its folder. The page is not opened again: the list shows |
| The battery runs out | The same, up to the last pause |
| The disk is full | The app says that it is not saved and tries again, and the page stays open |
| The user names it | It has that name, and the first line no longer counts |
| Its folder is renamed or deleted | The folder is made again for the note, as when saving any other |
| The form of a table is open when Android ends the app | The form comes back, and saving it makes a note with the table |

Once it has its name, a rename or a deletion on another device, or the same name given on two devices at
once, is what it is for any note ([0008](0008-sync.md), [0010](0010-automatic-sync.md)).

Before it has a name nothing can link to it, and it is not in the list, in *Find*, nor among the
tasks. A link `[[Garden]]` that led nowhere leads to it if it gets that name.

## Holding the icon

Holding the icon of the app offers *New Note* and *New Task*. Each leads to what the command of that name
does, in the language of the app, after saving what was open. Android shows them once the app was opened
for the first time.

## Verification

- Unit tests of the core: the name for each rule above, what is on disk before and after, a name that is
  taken, what was left by an app that ended, and a place that cannot be written to.
- Tests of the phone with the real core: the page is on disk before it has a name, an empty one leaves
  nothing, what arrives meanwhile does not change it, each way of leaving it, and an app that ends midway.
- On an emulated phone: the keyboard comes by itself, and ending the app midway loses nothing.
