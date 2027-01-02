# 0040: A key for each device

Status: accepted

How a device is removed and authorized again, as [0038](0038-onboarding.md) promises. Changes the
credentials and the vault of [0008](0008-sync.md) and the codes of
[0021](0021-easy-sync-setup.md).

## Why

All devices present the same token, and hold the same key for ever. Whoever has a lost phone can go
on reading what is written after, and the only remedy is to start again with every device.

## Goal

- Any device removes another, and nobody else has to do anything.
- The removed one gets nothing new, even if somebody takes everything that is in it, and even if
  the always-on device gave it the encrypted data.
- It can be authorized again, and what was written on it meanwhile is combined.

Not included: the QR code and the computer that serves (step 4 of 0038), changing the passphrase,
and erasing anything from afar.

## What a person sees

- **A connection code connects one device, and lasts a day.** *Add a Computer* and
  `mandua server code` make a new one each time. A code that was used or is old opens nothing: it is
  refused before asking for the passphrase, saying how to get another. The passphrase is asked for as
  before, with *Back* to the code. A second wrong one mentions the capital letters and the recovery
  key.
- In *Devices*, *Remove...* beside each of the others. It asks first: *Remove Pixel 8? It stops
  receiving your notes. Those already on it stay there, and whoever gets past its screen lock can
  read them.* The phone asks for its screen lock before.
- *Devices* leads to connecting if this device was removed or needs its
  passphrase, and the form of a removed one says that it was, and that its notes are still there.
- On the removed one: *This device was removed. Its notes are still here. To synchronize again,
  connect it from another of your devices.* It leads to connecting, and nothing is erased.
- Agents cannot remove nor authorize devices.

## Credentials

- Each device makes a random token of 256 bits, and the server keeps only its hash, with the
  identifier of the device. Requests carry that token.
- A code carries an *invitation* of 128 bits in place of the token of the server. It allows asking
  for the vault, which the passphrase opens, and joining with a *membership*, which uses it up.
- Any device can ask for an invitation, and for the removal of another. The server keeps the
  identifier of the removed one and the notice for it, and answers 403 with that notice.
- Removing also cancels all invitations that were not used, as the lost device may have made some.
- With `--http`, `MANDUA_TOKEN` is an invitation that is never used up, since whoever starts the
  server that way has no other. It lets nobody in without the passphrase.

## Keys

- The vault has a list of *content keys*, numbered from 1. New content is encrypted with the last
  one. Each sealed object says its number, which is authenticated with it.
- The names of objects depend on another key, which never changes. Whoever was removed can tell the
  identifier of a name that they know, and nothing more.
- The vault has a key pair, the *lock*. The passphrase and the recovery key each wrap the secret that
  it comes from, with the key of the names. A new content key is sealed to its public half, so that
  a device can change it without asking for the passphrase, which keeps opening the vault.
- Each device has such a pair too, which comes from the same secret as the one it signs with.
- Sealing uses X25519 and ML-KEM-768 together (X-Wing, the `crypto_kem` of libsodium), so that what
  the server has stays closed unless both are broken. The secret that they share encrypts the
  content key, bound to all that was sent and to whom.

### Who is in

- The *joining key* is a pair (Ed25519) that comes from the secret half of the lock, so only
  whoever gives the passphrase or the recovery key has it, and no device keeps it. Each keeps its
  public half, which it finds by itself on opening the vault: never as the server tells it.
- Connecting signs a *membership* with it: the vault, the public keys of the device and the hash of
  its credential. The server lets nobody in without one, and lists them. A device believes only
  what the members say about themselves, and shows all of them, also one that says nothing.
- So a thief with an unlocked device, or with a code, cannot add another one.

### Removing

1. The device that removes makes a new content key, and seals it to the lock and to each device that
   stays.
2. It signs a *change*: the number of the key, who was removed, the memberships of who stays, the
   hash of the change before, a commitment to the key, the sealed keys, and the earlier keys
   encrypted with the new one. No device or server takes one that a member did not sign, that is out
   of order, or that keeps somebody who was removed before.
3. The server stores the change and refuses everybody whom it does not keep, both or neither. If
   another change came first, or somebody connected meanwhile whom it forgets, it answers so, and
   the device starts again from there.
4. Who asks is looked at again once a request was read, and nothing is done meanwhile for others. So
   what a device began to ask before it was removed is not done after. Its connections are closed.
5. The server takes no change that is larger than its list of devices needs, nor one of a device that
   removes nobody, nor more than 32 that remove somebody it never knew, as after restoring a backup:
   every device keeps all changes for ever.
6. The others learn it with their next request: writing with an old number is refused until they
   take the change.

A change whose sealed key is not the one it commits to leaves the others without a key. Connecting
again with the passphrase then makes another change, signed with the joining key, which removes
whoever made the bad one.

What was there is not encrypted again: the removed device had it already.

### Leaving

*Disconnect...* beside this device, in *Devices*, is for who gives it away or stops using it. It asks
first, and says that the notes stay. The phone asks for its screen lock before.

- It synchronizes once more, writes in its own signed card that it left, and erases its credential and
  its keys. The folder is then one that was never connected.
- The next of the others that looks at *Devices*, or within an hour the next that synchronizes, removes it
  as above, by itself. A device cannot make that change for itself: a change is signed by one that stays.
- Nobody else can say it, as each signs its own card. So neither the server nor another device can have
  one removed in this way.
- If the others cannot be told, it says so and offers to disconnect anyway. Then they go on listing it
  until somebody removes it.
- If this computer serves the others, it says that they stop too until they are connected to another. What
  was served stays in its state folder, encrypted, and is not used again.
- Nothing is erased from the folder of notes. Erasing a device is up to its system.
- Like any removal, it cancels the codes that were not used.

### Authorizing again

It is connecting: a new code and the passphrase, a new identity, a new credential. A code made by a
device also has the hash of the last change, so that the server cannot hide a removal from who
connects. What it had not
sent is kept apart from what is new by the rules for changes in two places, and both are kept.

Every device keeps all the changes. Restoring a backup keeps those of the data that it replaces, and
who was in. If the always-on device goes back to a copy from before a
removal, the first device that synchronizes gives it the changes that it lacks, so whoever was
removed stays out.

## What it does not protect from

- Reading the notes that were on the lost device.
- A lost device, taken unlocked, that removes others before it is removed. It can be undone by
  connecting them again, and nothing is erased. In the phone the screen lock is in the way.
- An always-on device that was broken into *and* works together with a removed one. It can hide the
  removal from another device, which goes on writing with the key that the removed one has, and so
  what that one writes can be read. It ends when that device learns of the removal in another way,
  as by connecting with a code made by a device. Devices that talk to each other will tell it.
- An always-on device that was broken into and does not say that a device is in. Whoever removes
  another one then leaves that one out too, and it has to be connected again.
- Somebody who knows the passphrase and has a code or a device. They can add others, which are all
  in *Devices*.

## Changing to this

### From 0.1.1

It sealed the content keys with X25519 alone. Version 0.2.0 does not synchronize with it. The
always-on device is updated first and then the others, and each asks for the passphrase once, with
no new code. The passphrase and the recovery key are the same, and nothing on any device is erased.

- What the passphrase opens stays as it was, as it could not be wrapped for the recovery key without
  asking for that. The new lock comes from it *and* the key of the names. From the first alone it
  would be of no use: its X25519 half was told to the server, and is what a quantum computer opens.
- If a device was ever removed, the first that gives the passphrase makes one more content key, so
  that what is new has one that was never sealed in the old way.
- Changes of the old form are taken only when giving the passphrase, and only before any of the new
  one. The server stores no more of them, also from a device that gives them back after restoring
  an older copy: that removal has to be made again.
- The memberships of then do not say what a key is sealed to, so they let nobody in. Until it is given
  the passphrase, a device is in no list, and the first removal takes it out: it connects again with a
  code.
- What was written before with a key of the old form stays as it was. And in a vault of then,
  somebody with the data of the server, what a removed device knew *and* a quantum computer would
  open what is new too. A vault that is created from 0.2.0 on has neither.

### From 0.1.0

Version 0.1.1 does not synchronize with 0.1.0. The always-on device is updated first and then the
others, and each asks for the passphrase once, with no new code: its credential of before allows
only that. The recovery key is the same. Whoever first gives the passphrase tells the server the
public half of the joining key, and proves that it can open the lock by answering what the server
sealed to it. Removals of 0.1.0 that the server has are taken only then, and only before any of the new form. It
stores no more of them, as anybody could make one. Nothing on any device is erased.

A device that was not updated is in no list, so the first removal of the new form takes it out. It
connects again with a code.

A vault of before 0.1.0, without a lock, is refused: removed devices can open it.

## Approaches considered

| | For | Against |
| --- | --- | --- |
| **A new key on each removal, sealed to those that stay** (chosen) | Works even if the server is not trusted; the others do nothing | The vault changes its form |
| Only refusing the credential | Little work | The key still opens all that is new, if the data leaks |
| Encrypting everything again | Also hides the old names | Slow, and the old content was already there |
| A group protocol such as MLS | Studied by many | Much larger than what a few devices of one person need |

## Verification

- Unit: a removed device that keeps all its keys, and gets all the sealed objects, opens none that
  came after. An altered, repeated, reordered or badly signed change is refused.
- Two devices remove each other, or a third one, at the same time: one change wins, and nobody is
  left with a key that others do not have.
- Killed or without network at each step of a removal: afterwards it happened or it did not.
- The passphrase and the recovery key open the vault after several removals.
- A device leaves with and without the server, and no file of its state has its credential after. What it
  had not sent arrives first, and it can be connected again.
- A used, old or cancelled invitation connects nobody. Two devices with the same code: one does.
- End to end with three devices: remove, write on all of them, authorize again; no note is lost.
- Nobody gets in with a stolen device, a code, the membership of another or one that it signed.
- A stolen device that holds many slow requests can be removed, and none of them is done after.
- A damaged record or a bad key does not keep a device from being removed.
- A folder of 0.1.0 or 0.1.1 goes on with its passphrase, also after a removal of then, and what is
  new has a key that was not sealed in the old way.
- The connection to the always-on device uses X25519 with ML-KEM-768 too.
- `make protocol-test`, to be run when this changes: a [model](models/devices.pv) in ProVerif, where
  the attacker has a removed device, a code and the network. It does not learn what is written after,
  nor gets anybody in.
