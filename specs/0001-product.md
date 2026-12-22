# Mandu'a product specification

## Status

This is the agreed target, not a claim that the features exist. Implementations
must meet their acceptance criteria before being marked complete. The initial
storage slice is specified separately in `0002-markdown-store.md`.

## Product

Mandu'a is an independent, offline-first, personal knowledge application.
Local Markdown files are authoritative and editable by other tools; a SQLite
database is a disposable, rebuildable search and metadata index. Attachments
are first-class data. The server is a self-hostable, single-user synchronization
hub, not an instantaneous source of truth when devices are offline.

## Interfaces

A reusable C++ core exposes application services to a native-feeling wxWidgets
desktop app, a keyboard-operable TUI, and an MCP server. MCP must offer at least
the same data operations as the UI, including attachments and conflict
resolution. Interfaces must not implement independent storage rules.

The desktop should evoke the focused, polished feel of Zed and Obsidian without
copying their branding. Provide dark and light themes, readable typography,
consistent spacing, keyboard shortcuts, accessible focus and contrast, and
clear, non-disruptive feedback. Actions must be discoverable, deletion
recoverable, and synchronization and conflicts understandable.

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
replace a security audit. Until implemented, do not claim sync or encryption.

## Engineering

Develop and test in Docker with a top-level Makefile. Use CMake, Ninja, a pinned
vcpkg baseline, C++20, permissively licensed dependencies and wxWidgets'
library license. Provide a Linux-first cross-platform baseline for x86-64 and
ARM64. Apple SDK acquisition, macOS testing, signing and packaging require
Apple infrastructure. Do not claim cross-compilation has been verified until
the corresponding toolchains and builds have been tested.

Use spec-driven and test-driven development. Public APIs require Doxygen
documentation using `@` commands. Formatting follows Drake's Google-based C++
style. Hooks must check formatting and one-line Conventional Commit messages.
Documentation tools can detect omissions and malformed references, but cannot
prove semantic correctness.
