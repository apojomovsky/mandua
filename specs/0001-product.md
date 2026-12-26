# Mandu'a product specification

## Status

This is the agreed target, not a claim that everything in it exists; the
[README](../README.md) and `docs/` tell what works. Each part has a specification of its own, and
must meet its acceptance criteria before being marked complete.

## Product

Mandu'a is an independent, offline-first, personal knowledge application.
Local Markdown files are authoritative and editable by other tools; a SQLite
database is a disposable, rebuildable search and metadata index. Attachments
are first-class data. The server is a self-hostable, single-user synchronization
hub, not an instantaneous source of truth when devices are offline.

## Interfaces

A reusable C++ core exposes application services to a native-feeling wxWidgets
desktop app, a keyboard-operable TUI, an [Android app](0028-android-app.md) and an MCP
server. The apps are peers and do the same, except where a device gives a reason not to
([commands](0018-commands.md)). MCP must offer at least the same data operations as the
UI, including attachments and conflict resolution, but not setting up synchronization, as
secrets should not pass through an AI model. Interfaces must not implement independent
storage rules.

The desktop should evoke the focused, polished feel of Zed and Obsidian without
copying their branding. Provide dark and light themes, readable typography,
consistent spacing, keyboard shortcuts, accessible focus and contrast, and
clear, non-disruptive feedback. Actions must be discoverable, deletion
recoverable, and synchronization and conflicts understandable.

The desktop and terminal editors offer an optional Vim mode (modal editing),
off by default and turned on or off in settings. Settings persist across
restarts and are shared by both. See the
[Vim mode specification](0007-vim-mode.md).

## Performance

Speed is a requirement, not an optimisation pass. Typing must feel immediate:
a keystroke reaches the screen within 16 ms in notes of up to 10,000 lines.
Opening a note and searching 10,000 notes each take under 100 ms, and startup
under 500 ms. Applications ship optimised builds. These budgets are targets
until a repeatable benchmark verifies each one.

## Sync and privacy

Synchronization must work after independent offline edits. Conflicting
versions must be preserved, not silently overwritten. Deletions require
explicit tracking. Note content and attachments must be end-to-end encrypted,
including on the server. Devices store local Markdown and the index in
plaintext; users must use OS or disk encryption if local-at-rest protection is
needed. Server metadata may reveal object sizes and update times.

Use maintained cryptographic libraries and documented protocols, not custom
cryptographic primitives. A separate offline recovery key must allow recovery
when the passphrase is forgotten; losing both means the data is unrecoverable.
Key lifecycle, device enrollment, rollback, recovery and conflict behavior
require their own reviewed specification and tests before release. Tests do not
replace a security audit, which the design has not had; say so wherever it matters.

## Engineering

Develop and test in Docker with a top-level Makefile. Use CMake, Ninja, a pinned
vcpkg baseline, C++20, permissively licensed dependencies and wxWidgets'
library license. Provide a Linux-first cross-platform baseline for x86-64 and
ARM64. The screens of the Android app are written in Kotlin and built with Gradle, also in
Docker. Apple SDK acquisition, macOS testing, signing and packaging require
Apple infrastructure. Do not claim cross-compilation has been verified until
the corresponding toolchains and builds have been tested.

Use spec-driven and test-driven development. Public APIs require Doxygen
documentation using `@` commands. Formatting follows Drake's Google-based C++
style. Hooks must check formatting and one-line Conventional Commit messages.
Documentation tools can detect omissions and malformed references, but cannot
prove semantic correctness.
