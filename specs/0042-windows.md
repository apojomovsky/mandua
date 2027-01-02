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
- **The first window fits the screen.** Where the usual size does not, it opens filling it.
- **Texts have the size of the screen that they are on**, also after its scale is changed, and are
  in our font with its own bold and italic. GDI+ imitates them, so wxWidgets is corrected for that.
- **Dialogs** have the title bar of Windows in the colours of the theme, where Windows allows it.

## Installing

- **One file, `mandua-windows-x86_64.exe`**, for whoever is using the computer: it goes in their own
  folder of programs, so that it needs no administrator. In English or Spanish, as Windows is.
- **It adds** Mandu'a to the start menu and to the list of installed apps, from where it can be
  removed. Installing a newer one over it replaces the program and nothing else.
- **If Mandu'a is open** it asks to close it first, as its notes may be being saved.
- **Removing it leaves the notes and the settings**, and says so.
- It brings `mandua-answer` and, in `server`, programs for Linux, to set up an always-on device:
  see [0021](0021-easy-sync-setup.md#from-windows).
- **It is not signed yet**, so Windows says that it does not know who made it.

It is made with NSIS (zlib licence). An `.msi` mostly helps companies that manage many computers.

## With the window closed

- **It stays beside the clock**, as [0038](0038-onboarding.md) says for Linux: it asks the first
  time, and the setting is the same. A click on the icon shows the window, and its menu has the
  state and *Quit*.
- **Starting it again** with the same notes shows the window that is there, closed or not.
- **It reminds of tasks** then too, as [0036](0036-reminders.md#on-windows) says.
- **It can start with the session**, with only its icon, as
  [0038](0038-onboarding.md#starting-with-the-session) says. The Task Manager can turn it off.
- **It ends with the session**, as Windows would wait for it otherwise.

## Left out for now

- The choice of places that Windows 11 offers over the button that fills the screen.
- The terminal app, the command line and the server for agents.

## Verification

- The tests of the core run on a real Windows for each change, in `windows.yml`, which also leaves
  the app there to be tried.
- The installer is tried on Windows by GitHub, with `tests/windows_installer.sh`: it installs, installs over
  itself, does not touch an open app, and removes the program but not the notes.
- For a change of how it looks, `windows.yml` started by hand opens the app on that same Windows, at
  100% and at 150%, and leaves pictures to look at in `windows-pictures`.
- Staying beside the clock is tried by hand, on Windows or in Wine, as is ending the session.
- How Windows treats the window when it is moved and arranged has to be tried by hand.
