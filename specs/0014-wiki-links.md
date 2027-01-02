# 0014: Wiki links and backlinks

Status: accepted

## Syntax

`[[Name]]` links to a note and `[[Name|label]]` shows other text. Links in code
are not links. A target is at most 100 bytes.

`[[Name#Heading]]` leads to a heading of the note, and `[[#Heading]]` to one of
the same note. Case, accents, spaces and punctuation do not count, so
`#my-heading`, as other programs write it, is the same. The first one wins; if
there is none, the note opens at its beginning. Relative Markdown links do so too.

## Resolution

A name finds a note in any folder, ignoring ASCII case. A complete identifier
always wins, so every note can be linked. Otherwise the name or the end of an
identifier (`work/Plan`) is matched, preferring the exact spelling, then the
linking note's folder, then the least nested, then the first in order.

Following a link to a note that does not exist creates it, in the linking
note's folder unless the target names one.

Such links are dimmed and underlined, with dashes on the desktop, while written and in the
formatted text, so that nobody creates a note without meaning to. The core tells which they are;
the apps ask when a note opens, is saved or the list of notes changes, and on a pause of typing in
the desktop, but not on each key. A heading that is not there does not count.

Creating a note this way says so and offers *Undo*, which moves it to the trash and goes back to the
link. If something was written in it, it stays.

## Renaming

Renaming or moving a note rewrites every wiki link that would otherwise stop
pointing at the same note, keeping labels and headings. Relative Markdown links
between notes are not rewritten.

If a note begins with a title that is exactly its old name, as the one that a new note gets, it
changes with it. No other title does, and changing the title does not rename the note, as links and
other devices depend on names.

## Backlinks

The index records each note's links. The backlinks of a note are the lines of
other notes that link to it. Only wiki links count.

Choosing one opens the note at that line. Notes open at a place in the same way for
backlinks, headings and what was found in the text: in the source and in the
formatted text alike, a third from the top, and without moving if it shows already.
[*Back*](0047-back-and-forward.md) returns from there.

## Interfaces

- Desktop: `[[` offers note names; `Ctrl+click` or `F12` follows a link, also those that are
  not wiki links: notes and headings open, a web address opens in the browser, and any other
  address is copied. Only `http` and `https` go to the browser, and nothing opens by itself.
  While `Ctrl` is held, the address is shown, as the text may say another;
  links are clickable in the formatted text; `Ctrl+Shift+B` shows backlinks.
- Terminal: `Ctrl+]` follows the link at the cursor; `l` lists the links to and
  from the selected note. It opens no web addresses: it may run in another computer, and
  terminals do it themselves, most with `Ctrl+click`.
- Android: `[[` offers note names; a button follows the link at the cursor, and a tap
  does in the formatted note; *Show Backlinks* is in the menu of a note.
- Agents: `note_links` returns both directions; `rename_note` reports the notes
  it rewrote.
