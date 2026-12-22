# Vim mode

## Scope

Optional modal editing in the desktop and terminal editors, off by default. One
core engine gives both the same behaviour.

## Settings

- `Ctrl+,` opens the settings in the desktop app, where Vim mode is turned on or
  off; `,` in the note list toggles it in the terminal app.
- The choice is stored in `.mandua/settings` inside the notes directory, so it
  survives restarts and applies to both interfaces. It is read at startup.

## Behaviour

- A note opens in Normal mode. The current mode is always visible.
- Insert mode leaves typing to the interface, including dead keys and input
  methods. `Esc` returns to Normal mode.
- In the terminal, `Esc` in Normal mode saves and returns to the note list.
- Application shortcuts keep working in every mode.

| Group | Keys |
| --- | --- |
| Motions | `h j k l`, arrows, `w b e`, `0 ^ $`, `gg G`, `{ }`, `f F t T ; ,` |
| Insert | `i a I A o O` |
| Operators | `d c y` with a motion or text object, `dd cc yy`, `> <` for indentation |
| Text objects | `iw aw`, and `i`/`a` with `" ' ( ) [ ] { }` and backquote |
| Edits | `x X s S D C Y r J ~ p P` |
| History | `u`, `Ctrl+R` |
| Selection | `v`, `V`, `o` |

Counts work before commands and motions. Insert mode and everything typed in it
undo as one step. CRLF notes keep CRLF line endings. As in Vim, a final line
ending does not count as an extra empty line.

## Not included

`.` repeat, `:` commands, in-note `/` search, named registers, the system
clipboard register, macros and marks. Unsupported keys in Normal mode do
nothing.

## Acceptance criteria

- Engine behaviour above is covered by core tests, including UTF-8 and CRLF.
- Both interfaces edit real files correctly with Vim mode on.
- With Vim mode off, editing behaves as before.
