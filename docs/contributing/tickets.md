# Tickets

Read this before opening, labelling or closing an issue. They are in
[GitHub](https://github.com/apojomovsky/mandua/issues), where everybody can read them.

## When

- Whatever needs somebody to act has one: agreed work, a bug that you find while doing something
  else, what a spec leaves for later, a question for the maintainer. If it is only in your report or
  your notes, nobody else sees it. Filing needs no permission.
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

## Milestones

[Each release](https://github.com/apojomovsky/mandua/milestones) has a milestone, whose description
says when it is done. That decides the release, not a date. A new ticket goes where the first of
these that is true says:

| If it | It goes in |
| --- | --- |
| puts notes at risk or opens a hole in the security | the next release, even one only for it |
| breaks what worked in the last release | the next release |
| has to be done for what the milestone promises to be true | that milestone |
| blocks a ticket of a milestone | the same milestone |
| is anything else | none, until the maintainer plans the next one |

- Once work on a milestone began, only the first four add to it. Anything else takes the place of a
  ticket of about the same size, which leaves.
- What is not ready when the rest is moves to the next one, unless the first two rules put it there.
- A ticket with `needs-decision` can be in a milestone, but nobody begins it without the answer.
- Which ones a milestone has, beyond the first four rules, is for the maintainer to say.

[The board](https://github.com/users/apojomovsky/projects/9) shows all of them. Do not move anything
in it by hand: `python3 scripts/board.py` does it, from labels, claims, milestones and pull requests.
Claiming and releasing run it. It needs `gh auth refresh -h github.com -s project`.

## Working on one

Several people and agents work at the same time, often with the same account of GitHub, so being
assigned says nothing. **Claim a ticket before changing any file for it:**

```sh
sh scripts/ticket.sh next           # those that can be taken: the next release first
git switch -c feat/57-tables        # in a worktree of yours; the branch has the number
sh scripts/ticket.sh claim 57       # only one can have it
```

- If it says that the ticket is taken, choose another. Do not help, continue or replace that work
  unless the maintainer asks.
- The claim is yours while you work on it. If you leave it unfinished, push what is worth keeping,
  say in a comment how far it is, and run `sh scripts/ticket.sh release 57`.
- `sh scripts/ticket.sh claims` lists them. One that seems forgotten, with nothing new in its branch
  for two days, is for the maintainer to release: never take it by yourself.
- The pull request ends with `Closes #57`, which closes the ticket. Then release the claim.
- If it turns out to be different from what it says, correct the ticket first.

Claiming, releasing and telling how it goes in a comment need no permission. Merging and the rest
still follow [AGENTS.md](../../AGENTS.md).

## Order between tickets

If one cannot begin, or cannot be finished, before another, mark it in GitHub: *Relationships*,
*Mark as blocked by*. Do not write it only in the text: `next` and `claim` read the mark, and leave
out what is still blocked.

```sh
# 46 waits for 42
gh api -X POST repos/apojomovsky/mandua/issues/46/dependencies/blocked_by \
  -F issue_id="$(gh api repos/apojomovsky/mandua/issues/42 --jq .id)"
```

Only what is really needed blocks. That one would be better first is a matter of priority.
