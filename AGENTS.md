# AGENTS.md

Mandu'a is an offline-first "second brain": notes and tasks in plain Markdown files, with end-to-end
encrypted synchronization. A C++20 core is shared by a desktop app (wxWidgets), a terminal app
(FTXUI), an Android app (Kotlin and Compose), a CLI, an MCP server and a sync server.

These are the rules for whoever changes the code, agents and people alike. Where another document
disagrees, this one wins, except about behaviour, which `specs/` decides. `CLAUDE.md` is a link to
this file: edit only `AGENTS.md`.

## Before the first change

1. Read this file, then the specs of what you will touch. Start with
   [0001](specs/0001-product.md) for what the product is, [0027](specs/0027-layout.md) for where
   code goes, and [0018](specs/0018-commands.md) for how the apps stay alike.
2. Read [docs/development.md](docs/development.md) and run `make help`.
3. Choose a ticket and [claim it](docs/contributing/tickets.md#working-on-one), so that nobody else
   works on the same. Make a worktree of your own (below) and run `make bootstrap` there. Never
   work in the main checkout, nor in a worktree that you did not make: another agent may be using
   it.
4. Run `make build`. The first one takes long; `.cache` makes the next ones quick.

## Read when you need it

| Before | Read |
| --- | --- |
| Writing C++, Kotlin or a text that people see | [Code and texts](docs/contributing/code.md) |
| Writing a test, or if one fails for no clear reason | [Tests](docs/contributing/testing.md) |
| Opening, claiming, linking or closing an issue | [Tickets](docs/contributing/tickets.md) |
| Opening a pull request, or if its checks fail | [Pull requests](docs/contributing/pull-requests.md) |

What only some changes need goes in those files, not here.

## The cycle

1. **Agree on it.** For anything that people will notice, propose the design in a few lines, with
   a recommendation, and wait for a yes. A clear bug or an approved spec needs no more questions.
2. **Spec first.** Behaviour changes in `specs/` before the code, in the same commit. A new feature
   gets the next number. A spec says what and why, what is left out, and how it is verified.
3. **Tests next.** Write the test and see it fail for the right reason. A bug begins with a test
   that reproduces it; find its cause before changing anything.
4. **Code**, the least that does it, in the style of what is around.
5. **Try it.** For anything visible, look at the pictures that the tests leave in
   `.build/screenshots`. Passing tests do not say that it looks right.
6. **Finish it.** Texts in Spanish, `docs/`, `CHANGELOG.md`, specs that no longer hold. Then the
   tests of what changed, and a commit.
7. **Open a pull request**, once the maintainer agrees to it.
8. **Report honestly:** what was done, what was checked and how, and what was not.

One feature or fix at a time. What else you find on the way is reported, not mixed in.

## Commands

Everything runs in Docker through `make`. Install nothing on the computer, and do not call `cmake`,
`gradle` or `clang-format` directly. While working, run only what your change can affect.
`gui-*` alone does not compile: without `build` before it, it tests the old program.

| To | Run |
| --- | --- |
| Compile | `make build` |
| Run some unit tests, by name | `make test TESTS='trash'` |
| Run one test of the desktop | `make build gui-tasks` (or another `gui-*` of the Makefile) |
| Try synchronization end to end | `make sync-test` |
| Analyse some files | `make tidy FILES='core/src/trash.*'` |
| Format, and check texts and privacy | `make format lint` |
| Check the comments of the API | `make docs` |
| Test the Android app without a phone | `make android-unit-test` |
| Test it in emulated phones | `make android-phone-alone` (also `-reminders`, `-editor`, `-connected`) |
| Everything but Android | `make check` |

## Worktrees and Git

```sh
git fetch origin
git worktree add .worktrees/short-name -b feat/short-name origin/master
```

- One worktree for each feature or fix, only under `.worktrees/`. Remove it with its branch once
  merged. Each has its own `.build` and `.cache`, which take gigabytes; copying `.cache` from
  another worktree saves the first build.
- **Commits** have a message of one line in
  [Conventional Commits](https://www.conventionalcommits.org) form, which says what changes for
  whoever uses it: `fix: menus close on leaving the app`. No body, no `Co-authored-by` and no other
  trailer, whatever your tool does by default. A hook refuses them.
- **`master` changes only by pull request**, one for each piece of work.
- **Never push, merge, publish, tag or change anything else on GitHub without a yes from the
  maintainer for that very thing.** An earlier yes was for something else. Tickets are the exception:
  filing, claiming and commenting on them is free.
- Never skip hooks with `--no-verify`, and never weaken them, a test or a limit so that they pass.
  Limits of size may grow with a feature, after comparing what grew, and saying so.
- Do not use a bare `git stash`: the stash is shared by all worktrees.

## Never

- **Lose notes.** This is worth more than any feature. Nothing is replaced or erased without being
  asked; what changed in two places is kept twice; files are written atomically.
- **Touch real data.** `~/mandua-notes`, `~/.config/mandua`, `~/.local/state/mandua` and any real
  server belong to somebody. Tests use temporary directories and, on the computer itself, a home
  and a message bus of their own.
- **Leak anything.** Everybody can read this repository. No names, addresses, hosts, tokens or
  connection codes, not even in tests or messages: use `example.org`, `/home/ana` and `192.0.2.5`.
- **Delete `.cache/android/key.p12`.** It signs the Android app. Without it phones cannot update,
  and removing the app deletes notes that were not synchronized.
- **Prune Docker** or remove volumes, images or files that you did not make.
- **Add a dependency** without asking. Only permissive licences, except wxWidgets. Size matters: a
  test limits that of the installed program.

## Design

- **The core decides, the apps draw.** Rules about notes, Markdown, encryption, synchronization,
  and texts that several apps show belong in `core/`, which knows no toolkit and no app. An app
  never includes files of another.
- **The apps stay alike.** A new command goes in `core/include/mandua/commands.h`, and each app has
  it or a written reason not to. Keys are the same in the desktop and the terminal; an exception
  needs a reason too. In the phone, `Command.kt` follows, and a test compares them.
- **Agents can do what people can**, through MCP, except connecting or managing devices, saving or
  bringing back copies, and erasing or emptying the trash.
- **It feels instant.** Nothing slow on the thread of the interface; some tests have time limits.
- **It explains itself** to somebody who is not technical: plain words, no jargon, what happens to
  their notes. On screen a server is an "always-on device".
- **Security is not traded for ease.** The server never sees notes, names or keys. Changes to
  encryption, pairing or synchronization need an agreed spec first ([0008](specs/0008-sync.md)).
- **No backwards compatibility for now**, until the maintainer says otherwise, but never at the
  cost of real notes. Say so when all devices have to be updated together.
- The desktop is tested on Linux with GTK 3. Keep what is only for Linux inside `#ifdef __WXGTK__`,
  and mention it, as Windows is to have the same.

## Documents

`README.md` and `docs/` are for users, short and in plain English. `specs/` are for whoever builds.
Say each thing once and link to it. Pictures of the documentation come from `make pictures`.
