# Tests

Read this before writing a test, or when one fails for no clear reason.

## Running them

The commands are in [AGENTS.md](../../AGENTS.md#commands).

- `make check` takes ten minutes or more, and GitHub runs the same for each pull request. Here it is
  only worth it for changes that reach everything. Do not edit that worktree meanwhile.
- GitHub tests the Android app without a phone; the emulated ones run there only at night. If you
  touch `apps/android` or what the core gives it, run the phone tests that your change can affect.
- After merging changes to other files, compile and run the tests nearby. No need for all.
- A test with a tight time limit has the label `[time]`, which runs it with no other beside it.
- Tests with a time limit fail on a busy computer. Run them again alone before believing it, and
  never raise the limit to get a pass. Look at `docker ps` before starting something heavy.
- If a build stops with an error, the tests that follow are running an old program.

## Writing them

- Unit tests are in the `tests/` of the core and of each app, with Catch2. In the core the
  build finds new `*_test.cc` files by itself; other tests, and all sources, are listed in the
  `CMakeLists.txt` of their app.
- The terminal is tested by keys and screen with `Bench` (`apps/terminal/tests/bench.h`). A
  paragraph leaves other blanks between its words, so look for one word of it.
- The desktop is tested by scripts with a virtual display, in `apps/desktop/tests/gui_*.sh`. Wait
  with `eventually`, never with a fixed pause nor `xdotool search --sync`, which may hang. A new
  script needs its target in the `Makefile`, also in the list of `gui-test`.
- Most of them have the title bar of the system. For the size or the title of a window, test with
  ours too, as `gui_title.sh` does.
- These scripts, and the journeys in a phone, are for what people do with the app. They are slow, so
  a bug that was fixed for good does not get one of its own, and neither do pixels nor animations:
  look at the pictures instead. If the cause was in a rule of the core, test it there.
- The phone has unit tests with the real core. Those of its screens, in
  `apps/android/app/src/test/kotlin/app/mandua/screens`, use the whole app without a phone, and
  leave pictures in `.build/screenshots/screens`. Only what needs Android itself, such as its
  keyboard, notifications or dialogs for files, is a journey in `apps/android/journeys`.
- `make coverage` tells which lines of the core no unit test runs. It is for finding what was
  forgotten, not a number to reach. Every night it goes to
  [its page](https://apojomovsky.github.io/mandua/coverage/).
- `make memory-test` runs the unit tests, and some of the desktop, with programs that tell where
  memory was used wrongly, even if nothing seems to fail. It runs every night.
- Test what goes wrong as well: a full disk, a damaged file, a wrong clock, no network.
