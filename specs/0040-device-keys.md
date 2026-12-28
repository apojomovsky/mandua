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

- **A connection code connects one device, and lasts a day.** *Add Another Device* and
  `mandua server code` make a new one each time. A code that was used or is old says so, and how to
  get another. The passphrase is asked for as before.
- In *Devices*, *Remove...* beside each of the others. It asks first: *Remove Pixel 8? It stops
  receiving your notes. Those already on it stay there, and whoever gets past its screen lock can
  read them.* The phone asks for its screen lock before.
- On the removed one: *This device was removed. Its notes are still here. To synchronize again,
  connect it from another of your devices.* It leads to connecting, and nothing is erased.
- Agents cannot remove nor authorize devices.

## Credentials

- Each device makes a random token of 256 bits, and the server keeps only its hash, with the
  identifier of the device. Requests carry that token.
- A code carries an *invitation* of 128 bits in place of the token of the server. The server
  changes it once for the credential of a device, and then forgets it. It allows nothing else
  but asking for the vault, which the passphrase opens.
- Any device can ask for an invitation, and for the removal of another. The server keeps the
  identifier of the removed one and the notice for it, and answers 403 with that notice.
- Removing also cancels all invitations that were not used, as the lost device may have made some.
- With `--http`, `MANDUA_TOKEN` is an invitation that is never used up, since whoever starts the
  server that way has no other. Its removed devices could join again if they know it: the guide
  says to change it.

## Keys

- The vault has a list of *content keys*, numbered from 1. New content is encrypted with the last
  one. Each sealed object says its number, which is authenticated with it.
- The names of objects depend on another key, which never changes. Whoever was removed can tell the
  identifier of a name that they know, and nothing more.
- The vault has a key pair, the *lock* (X25519). The passphrase and the recovery key each wrap its
  secret half, with the key of the names. A new content key is sealed to its public half, so that
  a device can change it without asking for the passphrase, which keeps opening the vault.
- Each device has such a pair too, made from the one it signs with, whose public half is in its
  card.

### Removing

1. The device that removes makes a new content key, and seals it to the lock and to each device that
   stays.
2. It signs a *change*: the number of the key, who was removed, who stays, the hash of the change
   before, and the sealed keys. Two proofs go with it. One is made with the key of the names: the
   server knows the public halves, and could otherwise seal a key of its own to them. The other is
   made with the last content key, which no removed device has: so a device that was away takes the
   change also from one that it never met.
3. The server stores the change and drops the credential, both or neither. If another change came
   first, it answers so, and the device starts again from that one.
4. The others learn it with their next request: writing with an old number is refused until they
   take the change. They check that a device that was not removed made it.

After a change, a device counts as one of ours if the change says that it stays, or if its card is
encrypted with the new key, which only those who connected later can do.

What was there is not encrypted again: the removed device had it already.

### Authorizing again

It is connecting: a new code and the passphrase, a new identity, a new credential. A code made by a
device also has the hash of the last change, so that the server cannot hide a removal from who
connects. What it had not
sent is kept apart from what is new by the rules for changes in two places, and both are kept.

Every device keeps all the changes. If the always-on device goes back to a copy from before a
removal, the first device that synchronizes gives it the changes that it lacks, so whoever was
removed stays out.

## What it does not protect from

- Reading the notes that were on the lost device.
- A lost device, taken unlocked, that removes others before it is removed. It can be undone by
  connecting them again, and nothing is erased. In the phone the screen lock is in the way.
- An always-on device that was broken into *and* works together with a removed one: it could offer
  old content as if it were current. It still could not read anything new, unless a device is then
  connected with a code of `mandua server code`, which has no hash of the last change.

## Changing to this

All devices and the always-on device are updated together. The server keeps its notes. The first
device that connects again gives the passphrase, not the recovery key, and changes the vault to the
new form. It shows a new recovery key, as the one before opens only what removed devices know too.
The old form is kept beside it. If the network fails just then, the device looks at whether it was
done, so that the new recovery key is shown; if it fails for longer, only the passphrase opens the
vault. What was encrypted before is read as it is. Every device connects once with a new code.
Nothing on any device is erased, and until then they say that they have to be connected again.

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
- A used, old or cancelled invitation connects nobody. Two devices with the same code: one does.
- End to end with three devices: remove, write on all of them, authorize again; no note is lost.
- A vault of the version before is changed with all its notes, also if stopped in between.
