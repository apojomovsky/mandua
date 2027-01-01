# Privacy

Mandu'a has no account, no advertisements and no statistics, and its authors receive nothing about
you or your notes. It does not look for updates either.

**This program will not transfer any information to other networked systems unless specifically
requested by the user or the person installing or operating it.**

It uses the network only for what you ask of it:

| When | What goes where |
| --- | --- |
| You connect an [always-on device](sync.md) | Your notes, encrypted before they leave, to that computer, which is yours. It cannot read them. It sees how many devices you have and the network address of each one, when they connect, how many files there are, how big each one is and when it changes |
| You choose to synchronize [away from home](sync.md#away-from-home) too | Your devices find each other through a relay of n0, the makers of iroh. It sees the internet address of each one, when they connect and how much they send. Your notes may pass through it, encrypted: it cannot read them. With [a relay of your own](relay.md), n0 takes no part |
| You install one with `mandua server install` | It reaches the computer that you name, through SSH, and works with Docker on both |
| You open a link of a note | Your browser goes there. Mandu'a does not |
| You let an [AI assistant](agents.md) use your notes | What it reads may go to the company behind it, under the terms of that company |

Synchronizing is off until you connect a device, no relay is used until you accept it, and *Automatic sync* in the settings makes it wait
for you. [Files and backups](files.md) tells where everything is on your own devices.

Downloading Mandu'a, or opening an issue, is between you and GitHub, which has
[a policy of its own](https://docs.github.com/en/site-policy/privacy-policies/github-general-privacy-statement).

Something here is not so? [Tell us](https://github.com/apojomovsky/mandua/issues).
