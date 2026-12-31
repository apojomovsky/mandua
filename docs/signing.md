# Code signing policy

A signature lets the system check who made a program, and that nobody changed it since.

| Download | Signed |
| --- | --- |
| Android | Yes, with a key of the project. Android refuses an update with another one |
| Windows | Not yet. The intention is to ask [SignPath Foundation](https://signpath.org), which signs open source programs at no cost |
| Linux | No. [SHA256SUMS](https://github.com/apojomovsky/mandua/releases/latest/download/SHA256SUMS) tells whether a file came whole |

- **What is signed** is only what GitHub builds from this repository, with the steps in
  [release.yml](../.github/workflows/release.yml). Nothing is built or signed on the computer of a
  person.
- **Who changes the code:** all of it enters by pull request, after the automatic checks. Those of
  people outside the project are reviewed by its maintainer.
- **Who approves a release:** its maintainer,
  [Alexis Pojomovsky](https://github.com/apojomovsky), by hand, each time.
- **What the program sends:** see [Privacy](privacy.md).

To report a file that does not look right, see [Security](../SECURITY.md).
