# 0018: Commands and quick open

Status: accepted

## Scope

The apps, on the desktop, in a terminal and on a phone, offer the same commands
under the same names, so that none falls behind unnoticed.

## One list

`mandua/commands.h` names every command. Each app connects them to what they do
and to its keys. Those of the desktop are there too, and a phone with a keyboard connected has the
same; the terminal has its own where it cannot tell some of them. An app may lack a command
only if the list says why. The build fails when a command is missing without a reason, or
present despite one; for the Android app, whose names are in Kotlin, a test does.

The reason is that the command makes no sense there, such as zoom in a terminal or tabs on
a phone. One that is still to be done has to say so with *so far*: today, going
[back and forward](0047-back-and-forward.md) between notes on a phone.

## Menus

- The list also says where each menu, and each part of one, begins, so the desktop and the
  terminal have the same menus in the same order, without the commands they lack.
- A command that turns something on or off, *Toggle Sidebar* in the palette, is *Sidebar*
  in the menus, with a tick while it is on.
- In the terminal, `F10`, `Alt+M` or a click on *menu* in the first row opens them over the
  notes; no row is taken otherwise. `Alt+M` is there because some terminals keep `F10` for
  themselves. Left and right change menu, up and down choose, `Enter` or a click runs, and
  `Esc` or a click outside closes. The selected text is kept.

## Quick open

- `Ctrl+P`, or the magnifying glass of a phone, [finds notes](0022-finder.md) and opens the
  chosen one for editing. A name that no note has can be created.
- `>` as the first letter lists commands instead, with their keys. A phone has menus for
  that. `Ctrl+Shift+P` and `F1` go there directly. Most terminals cannot tell
  `Ctrl+Shift+P` from `Ctrl+P`, or keep it for themselves; `F1`, and `>` in the note list,
  work in all of them.
- While it is open, `Ctrl+P` and `Ctrl+Shift+P` go from commands to notes and back, and the
  key of what is shown closes it.
- Arrows choose, `Enter` accepts and `Esc` closes. With the mouse, a click accepts
  and one outside closes.
- Commands act on the note being edited, or on what is selected in the list, and
  keep the selected text. Those that change the text start editing it.

## Acceptance criteria

- Tests run commands of the terminal app from its palette, and check that it
  lists all it should. They do the same with its menus, which have to fit in 80 by 24.
- The build checks the desktop and terminal apps against the list, and a test the Android
  one.
