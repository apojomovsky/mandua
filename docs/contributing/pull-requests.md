# Pull requests

Read this before opening one, or when its checks fail.

- One for each ticket or piece of work, from a branch `<type>/<ticket>-<slug>` such as
  `fix/2-places-gap`, made from `master` and never from another branch. Without a ticket, leave the
  number out.
- Its commits are squashed into one, whose message is the title: the rules for commits apply to it,
  and a check reads it.
- If `master` moved and it matters, run `git merge -m "chore: merge master" origin/master` in your
  branch. Do not rewrite what was pushed.
- In the pull request say what changes for whoever uses it, what you ran, what you saw, and what
  you could not check. For anything visible, say where to look.
- The checks run what the change can affect (`scripts/ci_jobs.py`). When one fails, find out why:
  running it again until it passes hides a bug.
- The analysis reads the sources that changed and those that include a header that did
  (`scripts/tidy_files.py`), or everything if how they are compiled changed. After a merge it
  always reads everything.
- End with `Closes #2` if it finishes a ticket, on a line of its own.
- Write the description to a file, and pass it with `--body-file`: a `\n` inside quotes stays as it
  is.
- Pull requests from other people are for the maintainer. Do not review, merge or answer them.
