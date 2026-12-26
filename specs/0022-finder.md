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
- The time per key is measured with 5000 notes.
