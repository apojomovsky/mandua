# 0041: Colours of code

Status: accepted

## Scope

A code block that says its language, as in `` ```python ``, tells its keywords, strings, numbers
and comments apart by colour, the same in the desktop app, the terminal app, the Android app and
PDF files. It helps whoever keeps commands or programs in their notes. The text never changes.

## What it knows

| Language | Names |
| --- | --- |
| Bash and alike | `bash`, `sh`, `shell`, `zsh`, `console` |
| C and C++ | `c`, `h`, `cpp`, `c++`, `cc`, `cxx`, `hpp` |
| Python | `python`, `py`, `python3` |
| JavaScript | `javascript`, `js`, `jsx`, `mjs` |
| TypeScript | `typescript`, `ts`, `tsx` |
| JSON | `json`, `jsonc`, `json5` |
| YAML | `yaml`, `yml` |
| HTML and XML | `html`, `xml`, `svg` |
| CSS | `css`, `scss` |
| SQL | `sql`, `sqlite`, `postgresql`, `mysql` |
| Rust | `rust`, `rs` |

Capital letters do not matter. Any other name, or none, looks as before.

## How it looks

- **Keywords**, and what plays their part: the names of the keys in JSON, YAML and CSS, the tags of
  HTML, what begins with `#` in C, and the decorators of Python.
- **Strings**, **numbers** with constants such as `true`, and **comments**, in the colour of
  secondary text.
- The colours are a blue, and those that the theme has for what is in order and for dates. They
  have the contrast of the rest of the texts on the background of code, and do not change with
  the accent.
- On paper keywords are also bold and comments slanted, as it may be printed without colours.

## How it is read

`ColourCode` in the core has a table for each language with its words, comments and strings, and a
single scanner. `ViewLive` and `Parse` use it, so no app knows any language.

- A string that never ends goes until the end of its line, even where strings can have several. A
  comment that never ends goes until the end of the block. Both happen all the time while typing.
- What has another language inside, such as styles in HTML or code in the template strings of
  JavaScript, has plain colours. So has what needs understanding the program, such as types.
- It takes time only in proportion to the length of the block.

## Left out

- Dependencies for this: the highlighters of the editor of wxWidgets are only in the desktop app,
  and tree-sitter needs a parser for each language.
- Choosing the language of a block without a name, and colours chosen by people.

## How it is verified

- Core tests for each language: comments, strings, numbers and keywords, and strings and comments
  that never end; inside lists and quotes; that the marks are always in order and inside of the
  text, also with random bytes; a thousand lines within a time limit; contrast in both themes.
- Tests of the terminal, of what the phone gets, of the HTML and of PDF files, and pictures of the
  desktop in both themes.
