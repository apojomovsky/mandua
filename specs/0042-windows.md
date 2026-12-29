# 0042: Windows

Status: accepted

The desktop app for Windows looks and works like the one for Linux. For 0.1.0 it is a preview:
it installs, synchronizes and looks right. Being equal in everything comes later.

## Goal

Somebody who changes between the two systems does not notice which one it is, and somebody who
uses Windows finds that its windows still behave as all the others there.

## Look

- **The row over everything is the title bar**, as in [0035](0035-look.md): logo, menus, places,
  the buttons of the panels and those of the window. *System title bar* gives back that of Windows,
  with the menus and the places below it.
- **The window is still one of Windows**: it has its shadow, is resized from its edges, moved by the
  empty parts of the row, filled with a double click, and arranged with the Windows key and arrows.
- **The menus open from the row**, in our colours, by clicking or with `Alt` and their letter,
  unless that is a shortcut. With one open, the pointer or the arrows go to the next. `F10` opens
  the first.
- **Fields, buttons, ticks and the scroll bars of notes** are drawn as on Linux. The scroll bars
  of dialogs are the dark or light ones of Windows.
- **Dialogs** have the title bar of Windows in the colours of the theme, where Windows allows it.

## Left out for now

- The choice of places that Windows 11 offers over the button that fills the screen.
- Reminders with the app closed, and staying beside the clock.
- The terminal app, the command line and the server for agents.

## Verification

- The tests of the core run on a real Windows for each change, in `windows.yml`, which also leaves
  the app there to be tried.
- The app is opened with Wine to look at pictures of it: it says how it is drawn, but not how Windows
  itself treats the window, which has to be tried on a real one.
