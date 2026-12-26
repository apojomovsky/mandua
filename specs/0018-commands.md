# 0018: Commands and quick open

Status: accepted

## Scope

The apps, on the desktop, in a terminal and on a phone, offer the same commands
under the same names, so that none falls behind unnoticed.

## One list

`mandua/commands.h` names every command. Each app connects them to what they do
and to its own keys. An app may lack a command only if the list says why. The
build fails when a command is missing without a reason, or present despite one; for the
Android app, whose names are in Kotlin, a test does.

The reason is that the command makes no sense there, such as zoom in a terminal or tabs on
a phone. One that is still to be done has to say so with *so far*; today there is none.

## Quick open

- `Ctrl+P`, or the magnifying glass of a phone, [finds notes](0022-finder.md) and opens the
  chosen one for editing. A name that no note has can be created.
- `>` as the first letter lists commands instead, with their keys. A phone has menus for
  that. On the desktop
  `Ctrl+Shift+P` goes there directly; in the terminal, which cannot tell that
  from `Ctrl+P`, `>` in the note list does.
- Arrows choose, `Enter` accepts and `Esc` closes. With the mouse, a click accepts
  and one outside closes.
- Commands act on the note being edited, or on what is selected in the list, and
  keep the selected text. Those that change the text start editing it.

## Acceptance criteria

- Tests run commands of the terminal app from its palette, and check that it
  lists all it should.
- The build checks the desktop and terminal apps against the list, and a test the Android
  one.
