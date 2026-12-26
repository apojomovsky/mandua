# 0007: Vim mode

Status: accepted

## Scope

Optional modal editing in the desktop and terminal editors, off by default. One
core engine gives both the same behaviour. The Android app has none, as its keys are for
a real keyboard.

## Settings

- `Ctrl+,` opens the settings in the desktop app, where Vim mode is turned on or
  off; `,` in the note list does in the terminal app.
- The choice is stored with the other
  [preferences of the folder](0025-where-things-are-kept.md), so it
  survives restarts and applies to both interfaces. It is read at startup.

## Behaviour

- A note opens in Normal mode. The current mode is always visible.
- Insert mode leaves typing to the interface, including dead keys and input
  methods. `Esc` returns to Normal mode.
- In the terminal, leaving Insert mode saves, and `Esc` in Normal mode saves and returns
  to the note list.
- Application shortcuts keep working in every mode.
- In the terminal, dragging the mouse selects as `v` does.

| Group | Keys |
| --- | --- |
| Motions | `h j k l`, arrows, `w b e`, `0 ^ $`, `gg G`, `{ }`, `%`, `f F t T ; ,`, `Ctrl+D Ctrl+U` |
| Search | `/ ? n N * #` |
| Insert | `i a I A o O` |
| Operators | `d c y` with a motion or text object, `dd cc yy`, `> <` for indentation |
| Text objects | `iw aw`, and `i`/`a` with `" ' ( ) [ ] { }` and backquote |
| Edits | `x X s S D C Y r J ~ p P`, `.` |
| History | `u`, `Ctrl+R` |
| Selection | `v`, `V`, `o`, `J` |
| Clipboard | `"+` or `"*` before `y d c x p` and the like |
| Commands | `:w :q :wq :x`, `:12`, `:s` and those below, `ZZ` |
| Notes | `gt gT` for tabs, `gf gd` to follow a link |

Counts work before commands and motions. Insert mode and everything typed in it
undo as one step. CRLF notes keep CRLF line endings. As in Vim, a final line
ending does not count as an extra empty line.

### Repeating

`.` repeats the last change at the cursor: a command, what was typed after it,
or an operation on a selection of the same size. A count replaces the first one.
As in Vim, motions, undo and `:` commands are not repeated.

### Searching

- `/` and `?` open a prompt where the mode is shown. `Enter` searches, `Esc` or
  erasing past its start cancels, and an empty search repeats the last one.
- Text is looked for as written, not as a regular expression. Case is ignored
  unless the search has a capital letter. Searching wraps around.
- `*` and `#` look for the whole word at the cursor.
- Searches are motions, so `d/word` and `dn` work, and selections grow by them.
- The last search, change and register follow from one note to the next.

### Clipboard

- `"+` and `"*` both name the system clipboard. Other named registers are
  refused, leaving the note alone. Plain `y` and `p` do not touch the clipboard.
- The terminal app copies through the terminal (OSC 52), which has to allow it.
  Terminals rarely let programs read the clipboard, so `"+p` there puts what the
  app itself copied last; the terminal's own paste works in Insert mode.

### Commands

- `:` also runs commands of the app, by the names they have in Vim, short or whole:

  | Typed | Does |
  | --- | --- |
  | `:w :wa :up` | Save |
  | `:q :wq :x :bd :close`, `ZZ` | Close the note, saving it as closing always does; in the terminal it returns to the list |
  | `:qa :wqa :xa` | Quit |
  | `:only` | Close the other tabs |
  | `:e name`, `:find name`, `:b name`, `:ls` | Open or create a note, through the finder |
  | `:new`, `:enew`, `:tabnew` | New note |
  | `:bn :bp`, `:tabn :tabp` | Next and previous tab |
  | `:sp :vs` | Split |
  | `:u :red` | Undo, redo |
  | `:help` | Every command |
  | `:pdf`, `:preview`, `:sync`, `:settings` | What Vim lacks |

- A final `!` changes nothing, except in `:q!`, `:qa!`, `:e!` and `ZQ`. Those mean to
  throw edits away, but notes save themselves, so they say so and do nothing.
- In the terminal, `:` works in the list of notes too, as those used to Vim press
  `Esc` once more than needed. `:q` quits there.
- `:s/old/new/` replaces the first match of the line, and with `g` all of them.
  `:%s` covers the note, `:2,5s` those lines, and `:` in a selection its lines.
  `.` and `$` name the current and last line. Text is plain and case matters;
  `i` ignores it. Any punctuation can take the place of `/`, and a backslash
  makes it literal. A replacement undoes as one step.
- An unknown command changes nothing and says so, as does a failed search.

## Not included

Regular expressions, macros, marks, named registers, `:w` with another name and other
`:` commands.
Unsupported keys in Normal mode do nothing.

## Acceptance criteria

- Engine behaviour above is covered by core tests, including UTF-8 and CRLF.
- Both interfaces edit real files correctly with Vim mode on.
- With Vim mode off, editing behaves as before.
