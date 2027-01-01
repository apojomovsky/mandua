# Security

Mandu'a encrypts what it synchronizes, and no independent expert has audited that design. If you
find a way to read, change or lose somebody's notes, please report it privately with
[Report a vulnerability](https://github.com/apojomovsky/mandua/security/advisories/new), not in a
public issue. Only the latest release is fixed.

How it is meant to work is in the specifications of [encryption](specs/0008-sync.md),
[connecting devices](specs/0021-easy-sync-setup.md) and
[where secrets are kept](specs/0025-where-things-are-kept.md).

## What was checked

This is not an audit, and does not replace one. It was done by an AI agent that had not written the
code, and by tools:

- In December 2026 the agent read the design and the code as an attacker would, and wrote attacks:
  reading notes without the key, coming back after being removed, passing off changes, losing notes.
  What it found was fixed in 0.1.1. What is added later has not had that yet.
- [A model](specs/models/devices.pv) of how devices are added and removed, checked with
  [ProVerif](https://proverif.inria.fr). With the server in the hands of the attacker, and a device
  that was stolen and then removed, what is written afterwards stays secret and nobody gets in without
  the passphrase. It speaks of the design, and not of the code.
- All that is read from the network, from another device or from a copy is
  [spoilt at random](core/tests/random_data_test.cc) in the tests of each change, and each night in
  larger amounts, looking also for mistakes with memory.
