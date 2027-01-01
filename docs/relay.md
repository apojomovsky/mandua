# A relay of your own

Your devices can synchronize [away from home](sync.md#away-from-home) through the public relays of n0,
or through one of yours. With yours nobody else takes part, and it does not depend on anybody keeping
it free. It is for who already has a server on the internet; everybody else does not need it.

A relay never reads your notes, yours or not: they pass sealed, if they pass at all.

## What you need

- A server on the internet with Docker. The smallest one will do.
- A name that leads to it, such as `relay.example.org`.
- These ports open to everybody: 80 and 443 over TCP, and 7842 over UDP.

It is not the place for your always-on device, which stays at home with no port open.

## Install it

On that server, make a folder with a file `relay.toml`. Write your name, your email, which Let's Encrypt
asks for, and a long secret, such as what `openssl rand -hex 16` gives:

```toml
enable_metrics = false
enable_quic_addr_discovery = true
access.shared_token = ["the-secret"]

[tls]
hostname = "relay.example.org"
cert_mode = "LetsEncrypt"
contact = "ana@example.org"
cert_dir = "/data"
```

Then, in that folder:

```sh
docker run -d --name relay --restart unless-stopped \
  -p 80:80 -p 443:443 -p 7842:7842/udp \
  -v "$PWD/relay.toml:/relay.toml:ro" -v relay-data:/data \
  n0computer/iroh-relay:v1.7.0 --config-path /relay.toml
```

`https://relay.example.org/healthz` answers once it is ready.

The secret keeps it for your devices. Without that line anybody could use your relay, and your
connection, for theirs.

## Use it

On any device, while it reaches the always-on one, open *Devices*, then *Away from home*, and choose *My Own Relay...*.
Its address has the secret at the end:

```text
https://relay.example.org/?token=the-secret
```

It is tried before it is kept, and the others learn it the next time that they synchronize. Do that at
home: a device that is away meanwhile knows only the relay from before, and catches up when it is back.

To change the secret, write another in `relay.toml`, run `docker restart relay`, and choose the relay again
with the new address.

The program is [iroh-relay](https://github.com/n0-computer/iroh/tree/main/iroh-relay), by the makers of
iroh. Its page tells the rest of what it can do.
