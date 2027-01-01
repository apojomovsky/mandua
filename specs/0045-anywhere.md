# 0045: Synchronizing from anywhere

Status: accepted

Devices synchronize with the always-on one from any network, without a VPN and without opening
ports. It is step 3 of [0033](0033-mesh.md), brought forward for one server, and
[the QR code](0038-onboarding.md) is then built on it.

## Goal

- A phone with mobile data synchronizes with a computer at home, also behind two routers.
- At home nothing changes: no internet is needed, and nobody else is asked for anything.
- Who is in the middle can read no note, name or key.

Not included: devices that synchronize with each other without the always-on one (#45), a network
of a company that lets nothing through but its own proxy, and finding devices by name.

## What was tried

From a phone with mobile data to a home with two routers and no IPv6:

| | Result |
| --- | --- |
| Directly, asking the router for a way in | It never connected |
| With a relay to introduce them | Connected in 0.4 s, and directly 1.8 s after beginning |

So somebody outside is needed for both to find each other, even if the notes do not go through
there. It is one try with two networks: in others all goes through the relay, sealed.

## How it works

- [iroh](https://github.com/n0-computer/iroh) makes the connection: QUIC with TLS 1.3, between two
  keys. It is tried only if the addresses of home do not answer within two seconds.
- Inside goes the same as today: HTTPS to the certificate that the device knows, with its own
  credential. So iroh or a relay that were broken would give nobody more than being in the same
  network does now, and [0040](0040-device-keys.md) holds as it is.
- The always-on device has a key for this, which is only for being found. The connection code and
  each synchronization tell the others that key and the relays in use.
- Both use the same list of relays. If one does not answer, the next is tried. The lookup service
  of iroh, which would publish where each device is, is off.
- With no relay accepted, the program connects to no one outside, and does not start iroh.
- The system looks up the names of the relays, as for any other program. Left to itself, iroh would
  ask name servers of others where it cannot learn those of the network, as on a phone.

## Relays

| | For | Against |
| --- | --- | --- |
| **The public ones of iroh, only if one accepts** (chosen) | Free, and nothing to install | Their makers call them for development and hobby use, with no guarantee, and advise against them for production |
| **One's own**, in the settings (chosen too) | Nobody else is involved | Needs a server on the internet with a domain |
| One of this project | Works the same for all | Somebody pays for it, keeps it up, and could see who connects from where |

The app names who runs the relay. If those of iroh are closed to it one day, synchronizing goes on
at home, and the app says that away from it changes wait.

## The question

Once a relay is needed it is late to ask: the device at home has to use it too, and cannot be
reached to be told. So it is asked once, when the first device connects, and is in *Devices* of
every app from then on, as it is for all of them. Nothing is chosen beforehand, and the button with
the keyboard is the one that explains it. Who leaves without answering is asked by the next device.

> **Also when you are away from home?**
>
> To find each other over the internet, your devices need a relay: a computer that introduces them.
> Usually your notes then go straight from one to the other. If they cannot, they pass through the
> relay, sealed: it cannot read them.
>
> The relay sees the internet address of your devices, when they connect and how much they send. It
> is run by n0, the makers of iroh, which Mandu'a uses for this.
>
> *Use a Relay* · *Only at Home* · *How does this work?*

- The last one opens a page with a drawing, what each part can see, and the encryption in use.
- Choosing on one device tells the others, by the always-on one.
- Away from home, with *Only at Home*, what is told about the state is *Not at home*, that the notes
  will synchronize there as one chose, and not that something failed.

The always-on device tells the others which relays to use. So one that was broken into can choose a
relay of whoever did it, who then learns the address that each device has in other networks, and
when it connects. They still cannot read the notes.

## Quantum computers

A content key is sealed to the lock of the vault with X25519 alone, and that stays on the server.
It becomes X25519 with ML-KEM-768 (`crypto_kem` of libsodium, from 1.0.22), so that both have to be
broken. The connection of iroh uses both too, as HTTPS already does. Signatures stay: breaking them
reveals no old note. [0040](0040-device-keys.md#changing-to-this) says how a vault changes to it.

**All devices have to be updated together**, once, as the vault changes its form. Nothing on any
device is erased, and the passphrase and the recovery key are the same.

## What it costs

- About 4.6 MB more in the phone, 5.7 MB in Linux and 4.8 MB on Windows, under 3 MB more to
  download, and 0.5 MB of licences. The limits of size grow by that.
- A library in Rust with some 360 packages, all with permissive licences. Nobody independent is known
  to have reviewed it, which is why nothing depends on its encryption alone.

## Steps

1. The lock of the vault, as it changes its form. Done.
2. The library, and the always-on device and the other devices over it. Done.
3. The phone, the question and its page. Done.
4. A relay of one's own, and [its guide](../docs/relay.md). Done. It is chosen in *Devices*, and not in
   the question, which has enough to decide. It is tried before it is kept, and its address may have
   a secret at the end (`?token=`), so that it serves nobody else.

## Verification

- A test puts the device and the always-on one in networks that do not see each other, with a relay
  between them: they synchronize, and directly if the networks allow it.
- With no relay accepted, no packet leaves for the internet.
- What passes through the relay has no name, text or key that the test looks for.
- The relay goes away and comes back, the phone changes network, and the home changes address:
  synchronizing goes on and no change is lost.
- A removed device gets nothing this way either.
- By hand, before each release that changes it: a real phone with mobile data.
