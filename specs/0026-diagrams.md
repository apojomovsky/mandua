# 0026: Diagrams

Status: accepted

A code block marked `mermaid` is shown as a diagram, as on GitHub:
a picture in the desktop and Android apps, and a drawing of lines and text in the terminal
app.

## Engine

[merman](https://github.com/Latias94/merman) (Rust; MIT or Apache-2.0) reads Mermaid and
makes both the picture and the text, without a browser. It is compiled from source when
the development image is built, at a fixed version and checksum. It is a shared library,
as a copy inside each app would take twice the space.
Only `core/src/diagram.cc` uses it, through its C interface.

| Alternative | Why not |
| --- | --- |
| Mermaid itself | Needs a browser engine, or a stand-in for one with its own text measuring |
| mermaid-rs-renderer, selkie | No text for terminals |
| mmdflux, mermaid-ascii, beautiful-mermaid | Few kinds of diagram; the last two need Go or Node |

Two lines are changed when it is built: pictures are compressed faster, and labels may be
wider than their boxes, which are measured a little too narrow and cut letters.

Left out of the build: the ELK layout, whose licence (EPL-2.0) is not permissive, and
formulas, PDF and JPEG.

## Every app

- The language is the first word after the fence, in any case.
- Diagrams are drawn in the classic look of Mermaid, dark or light like the app.
- In pictures, boxes, lines and text take the colours of the app, unless the
  diagram chooses a theme. Slices, branches, sections and
  bars have a set of colours for dark and one for light, in which text can be read.
- What cannot be drawn is shown as the code it is, with one line saying why.
- A note is not trusted. Drawing reads no files and uses no network, links in diagrams do
  nothing, and size and time are limited, as Mermaid does with 50,000 characters. Reading
  the fonts, before the first one, does not count as time of the diagram, and does not
  stop the app: on the desktop it is read on another thread from the start.
- Text has the font of the app. A diagram with letters that it lacks, such as Japanese, uses
  the fonts of the system.
- A drawing is kept until the note, the theme or the width changes, so typing beside a
  preview only draws the diagram that changed.
- The live preview of every app shows them too, as [spec 0015](0015-live-editing.md) says.

## Desktop app

- A diagram is as large as the text around it asks for, and never wider than the column.
- It is drawn for the pixels of the screen, not scaled.
- Clicking it opens it in a window of its own, to zoom and move around.

## Android app

- The same pictures. A tap while editing shows the source; one on a picture shows it on its
  own, to zoom and move around.
- The engine is compiled for the processors of phones in the Android image.

## Terminal app

- Lines have the accent colour and text keeps its own.
- One that is too wide is made compact, and then, if it goes from side to side, drawn from
  top to bottom. If it is still too wide, it is cut and says so.
- `z`, or clicking it, opens the diagrams of the note one at a time, whole, and the arrows
  move around. [Tables](0034-tables.md) that are cut are among them.

## Agents

They read and write the source of diagrams, which they understand better than pictures.

## Acceptance criteria

- Every kind of diagram that Mermaid documents is drawn as a picture and as text.
- Broken, endless or enormous diagrams neither end nor hang the app.
- The installed program draws them without Docker, a browser or network access.
- Opening a note without diagrams takes as long as before.
