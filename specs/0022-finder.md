# 0022: Finding notes

Status: accepted

## Scope

`Ctrl+P` opens a popup that finds a note by its name or by what it says, and shows it
before it is opened. The desktop and terminal apps rank alike and use the same keys. The
Android app ranks alike too, on a screen of its own without the note beside it.
Creating notes and `>` for commands stay as in [quick open](0018-commands.md).

## Names

- The query is one or more words, in any order. Each must match the note's path: as
  a piece of it, or as letters in the same order that start words (`rm` finds
  *Road map*) or are close together, which forgives letters left out.
- Case and accents do not count: `cancion` finds *Canción*, `guarani` *Guaraní*.
- Names come before folders, starts of words before their middle, letters together
  before letters apart, and shorter names before longer ones. A note used lately
  wins over a similar match.
- The matching letters are highlighted, and the folder is dimmed at the right.
- The same matching is used for commands, links, files and `find_notes` over MCP.

## Without a query

Notes used lately come first, the one being shown not among them: `Ctrl+P` and
`Enter` goes back to the previous note, and again returns.

A note counts as used after being shown for a second, so that arrowing through the list
does not count, when it is chosen or created in the finder, or when it is shown as the
finder opens. Up to 50 are kept in `.mandua/recent`, on this device only and shared by
both apps. They follow renames.

## Text

- Once a word has two letters, notes that contain every word of the query, in any order and
  at the start of words, follow under *In the text*, the best 20 of them. Notes
  already found by name are not repeated.
- Each shows the line with most of the words. Opening it puts the cursor there.
- If more notes have them, a row after those says so, and choosing it searches the same in the
  [list of notes](#the-list-of-notes), which has them all. The phone does not have it yet.

## The list of notes

Searching in the sidebar of the desktop and the terminal shows what it found instead of the folders.

- It is a flat list. Each note has a row with its name and its folder, or that it has several
  versions, and below it the lines found, with the words marked.
- The lines are those with the most of the words, the first three. If there are more, a row says how
  many and leads to the first of them. Words that are only in the path have no line.
- [Which notes](0003-search-index.md) are found is as before. They follow the
  [order that was chosen](0043-note-order.md).
- Of more than 100 notes, the others show only their name, so that typing does not lag. They also open
  at their first line.
- It says how many notes there are, or *No matching notes*, and each key typed shows it from the top.
- Choosing a line, with a click or `Enter`, opens the note there, ready to type. Choosing the name does
  the same with its first line; if there is none, the note opens as from the folders. `Enter` while
  typing chooses the first one, or in the terminal the one selected. The arrows show each without
  leaving the list.
- Typing opens nothing by itself.
- `Esc`, in the field or in the list, and emptying the field bring the folders back: folded as they
  were, and scrolled to the same place.
- Nothing is moved by dragging it there, as there are no folders; *Move to Folder...* works.

## Popup

- The selected note is shown formatted beside the list, from its beginning or around
  the line found. A narrow window or terminal shows only the list, as do commands.
- Arrows go around the ends, so `Up` from the first row reaches *Create*, the last.
- At most 200 names are listed.

## Speed

With 5000 notes, a key takes less than 50 ms, so typing does not lag.

## Not included

Searching by tag or date, and remembering queries.

## Acceptance criteria

- Tests cover matching, ranking, recent notes, text matches and their lines in the
  core, and the popup in both apps.
- The time per key is measured with 5000 notes, also in the list.
- In both apps, a search finds words at the end of a long note, opens it and types there; the first
  result is in sight though the list was scrolled, and the folders come back as they were.
