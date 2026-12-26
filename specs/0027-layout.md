# 0027: Layout of the code

Status: accepted

Every program is a peer: none is the main one that others adapt. What two of
them need belongs to the core.

| Folder | Holds |
|---|---|
| `core/` | The C++ library that all share: `include/mandua/`, `src/`, `tests/` |
| `apps/desktop/` | Desktop app, wxWidgets |
| `apps/terminal/` | Terminal app, FTXUI |
| `apps/android/` | Android app: screens in Kotlin, and a bridge in C++ to the core ([parts](0028-android-app.md)) |
| `apps/cli/`, `apps/mcp/`, `apps/server/` | The other programs |
| `docker/` | One file for each image |
| `scripts/`, `tests/` | Installation, and tests of several programs together |

## Rules

- The core knows no toolkit and no app. It never asks which app uses it: apps
  tell it what differs. Each program starts by telling where to keep files
  (`mandua/places.h`), and only the list of commands names the apps, to compare
  them ([commands](0018-commands.md)).
- An app draws, and turns what the user does into calls to the core. Rules about
  notes, Markdown, encryption and synchronization live only in the core.
- An app never includes files of another app.
- Each app has its own build file and its own `tests/`.
- CMake builds C++, Gradle only the Kotlin of the Android app, and `make` runs everything,
  in containers. Bazel was considered:
  it would skip tests that a change cannot affect, but needs its own way to build
  each library that we trim, and is not how Android apps are usually built.
