# 0046: Letting in a device that is beside the computer

Status: accepted

The exchange behind *Add a Phone* of [0038](0038-onboarding.md#connecting), with the keys and
memberships of [0040](0040-device-keys.md). What a person sees is in 0038.

## Goal

- The new device needs a short code and a number, and never the passphrase.
- Whoever has only the code gets nothing of the notes, nor a device in.
- It is the same whether the computer uses an always-on device or serves the notes itself.

Not included: the texts and steps of the screens, which the core also has: `PhoneConnection` for the
computer, and `ComputerConnection` for the phone.

## The code

28 bytes: the IPv4 address and port of the computer, 128 bits of the fingerprint of its key, a
secret of 40 bits, and one byte that tells a mistake in typing. Typed, they are nine groups of five
letters and digits, without I, L, O and U; those that look alike are read as the same. The link of
0038 has the same after its `#`.

An address that is not of a local network is refused, both on writing and on reading.

## The exchange

The computer listens with TLS 1.3 only while it shows a code, on a port of its own and with a key
made for that window. It is not the server of the notes, and knows two requests.

1. The device checks the key against the code before it sends anything. It sends the secret, its
   name, its public keys and the hash of a credential that it made.
2. The secret is used up. The computer answers a *claim* of 256 bits and the number of four digits.
3. The device shows the number, and asks with its claim until somebody typed it on the computer.
   The third mistake cancels.
4. The computer signs a membership for those public keys and that hash, asks the always-on device
   for an invitation, and answers with both, the keys of the vault, and where the always-on device
   is.
5. The device checks that the membership is for itself, and joins as with any code.

What comes from the passphrase is in the memory of the computer from before the code is shown until
the window closes. It is never sent, and neither is the secret half of the lock. The credential
never leaves the new device, except to the always-on device.

## Another computer

Another computer takes the place of the phone in the same exchange. What is different:

- The code is always typed, so it lasts ten minutes. It goes on by itself once it is whole.
- It is not asked whose computer shows the code, as whoever types it sees it. If the new one has notes, it
  asks before they go anywhere.
- A code that leads back to the same computer is taken. The reason to refuse it is other apps of a phone;
  in a computer they could read the notes anyway.
- For one that is not in the same network, *Not on the Same Wi-Fi?* shows the long code of
  [0021](0021-easy-sync-setup.md), which asks for the passphrase on the new one.

## The computer that serves

Without an always-on device, the computer runs the same server inside the app, and is the first
device of it: it connects to itself, encrypted, as to any other. So *Devices*, removing one,
synchronizing away from home and everything else are the same.

- Its data is with what the app keeps of this computer (`served/` in its state folder), not with the
  notes. It has only what an always-on device would have, sealed.
- It begins with the first device that is connected. What an earlier try left is used again.
- Whichever program synchronizes first runs it: the desktop, the terminal or the one for agents.
  `mandua sync` and `mandua status` run it for as long as they last.
  The others use it, and one of them goes on when that one ends. With none running, other devices
  wait.
- The same server can move to an always-on device, with its data, key and port.
- It keeps the port that it got the first time, as the others know it, and listens in every network
  that the computer is in. Who has no credential gets nothing, as with an always-on device.
- To others it gives the address of the computer in its network, and never the one that leads back
  to themselves. Without a network it says so.
- A folder that was copied to another computer is not served there.
- A firewall may keep the others out. Telling that, and how to allow it, belongs to the screens.

### When its address changes

Routers give another address now and then. If a server that is known by the number of a local
address does not answer there, or somebody else does, the device asks the network where it is, for
less than a second, before trying a relay.

- The question is a datagram to all of the local network, at the port of the server: 16 random bytes
  and their hash, with the fingerprint of the server as the key. Only the devices of the user have
  that, so to others it looks different every time and says nothing of whose it is.
- The computer answers only to a good one, with another hash, and with less than it was asked. So does
  an always-on device, once somebody uses it ([0021](0021-easy-sync-setup.md#set-up-by-the-app)), but not
  from inside a container of Docker, which the question does not reach.
- The answer only gives an address. The device connects there as always, accepting only the key that
  it knows before it sends anything. Once it answered, the new address is kept.
- Some networks, as those for guests, do not let devices see each other. There only a relay helps.

## Who could get in the way

| Who | What happens |
| --- | --- |
| Somebody photographs the code and is first | They get a number, but the phone of the user shows that the code was used, and no number. Nobody types one |
| Somebody in the network answers for the computer | Their key is not the one of the code, and the device sends nothing |
| Somebody in the network asks the computer | Without the secret the answer is always the same. It is one of 2^40, for some minutes |
| Somebody guesses the number | It is typed on the computer, so they have to be there; and three mistakes cancel |
| Somebody in the network opens many connections, or sends slowly | Few are kept, and the others are closed, so the app can go on saving notes. Closing the window does not wait for them |
| A device is removed while the code is shown | The phone gets the keys of after that |
| A link sent by somebody else | It can only lead to a computer in the same network, and not to the phone itself, where another app could wait. The phone asks whose computer it is. If it has notes, it asks again, saying that they will go there, before it tells that computer anything. The number does not help here, as whoever made the link knows it |

## Approaches considered

| | For | Against |
| --- | --- | --- |
| **The membership is signed on the computer** (chosen) | The passphrase is typed where there is a keyboard | The keys travel once between two devices |
| The phone asks for the passphrase | Nothing new | The worst keyboard for it |
| A password protocol (PAKE) with only the number | No fingerprint in the code | A new piece of cryptography for the same result |

## Verification

- Unit: a device enters with the code and the number, and both have the same notes. Three mistakes,
  a used or old code, another key, a claim that is not good, or giving up let nobody in.
- A code that leads back to the phone is refused. A phone with notes asks nothing of the computer until
  its user agreed twice; one without notes, once.
- A code with a letter changed is refused, except one in 256, and then it leads nowhere.
- A folder is served without another device; one program at a time does it, the next one goes on,
  always at the same port; a copy on another computer is not served.
- An emulated phone follows a link, shows its number, and both have the notes of the other. The same
  with the window of the desktop, and one that pretends to be a phone.
- Only who knows a server finds it, and a device goes on with the computer at another address.
