# Tickets

Read this before opening, labelling or closing an issue. They are in
[GitHub](https://github.com/apojomovsky/mandua/issues), where everybody can read them.

## When

- The maintainer asks for one, or agrees to it. What you find while doing something else goes in
  your report, with an offer to file it.
- Search first, closed ones too: `gh issue list --state all --search "words"`.
- One problem or wish for each. If two could be finished on different days, they are two tickets.
- Something that takes minutes and was asked for now needs none.

## Title

Like the commit that will finish it: `fix: the box around the places touches the line under it`.
For a bug say what is wrong, not the remedy. No names of files or functions.

## Text

Look before writing: reproduce it, and find the cause if that is quick. Leave out what is empty.

```markdown
## What happens            (for a wish: "What is missing", and for whom it matters)
## What should happen
## Where                   (app, system, version; how to see it; the cause and its file, if known)
## Done when
- [ ] What somebody can check, the test included.
```

- Say what you measured or saw, and mark what you suppose as such.
- Nothing personal: no notes, names, addresses or pictures of somebody's screen. Repeat the problem
  with invented notes. If a picture says it better, say which test leaves it.
- A security problem is never a ticket: see [SECURITY.md](../../SECURITY.md).
- For a wish that changes how something looks or works, the design is agreed in the ticket before
  the code. Leave open questions in it, with a recommendation.

## Labels

| Kind | Choose |
| --- | --- |
| What it is, one | `bug`, `enhancement`, `documentation` |
| Where, one or more | `area:core`, `area:desktop`, `area:terminal`, `area:android`, `area:sync`, `area:ci` |
| How soon, one | `priority:high`, `priority:normal`, `priority:low` |
| If it applies | `needs-decision`: it waits for an answer from the maintainer |

`priority:high` is for lost notes, security, or something that cannot be used. Without better
reasons it is `priority:normal`; what only looks a bit off is `priority:low`. The maintainer has
the last word.

## Working on one

Take those without `needs-decision`, the most urgent first. Its pull request ends with `Closes #2`,
and that closes it. If it turns out to be different from what it says, correct the ticket first.
