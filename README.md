# MeshCore for Tanmatsu

[![Build and test](https://github.com/CJvanSoest/meshcore/actions/workflows/ci.yml/badge.svg)](https://github.com/CJvanSoest/meshcore/actions/workflows/ci.yml)

A [MeshCore](https://meshcore.co.uk) LoRa mesh chat app for the
**[Tanmatsu](https://tanmatsu.cloud) badge**, fully interoperable with the
MeshCore iOS/Android app: encrypted direct messages and public channel chat
over LoRa. Read [Security](#security) before trusting it with anything
sensitive.

<p>
  <img src="assets/screenshots/screen-home.svg" width="400" alt="Home">
  <img src="assets/screenshots/screen-nodes.svg" width="400" alt="Nodes">
</p>
<p>
  <img src="assets/screenshots/screen-dm.svg" width="400" alt="DM conversation">
  <img src="assets/screenshots/screen-channel.svg" width="400" alt="Channel">
</p>

_All views: [screenshots](docs/features/Screenshots.md)._

## Features

- **Encrypted messaging** — Ed25519 identity, DMs over ECDH + AES, channels
  over a shared key. [What this does and does not protect](#security).
- **DMs, channels and contacts** — per contact conversations with delivery ACKs,
  user added `#channels`, and encrypted chat history on SD.
- **On-device map and GPS** — a slippy OSM map with a live position from any of
  five sources.
- **Regulatory helper** — per country frequency and power limits with hard duty
  cycle enforcement.
- **More** — a BLE companion radio, notification sounds, and a QR contact
  card.

## Security

This is a hobby chat app. The over the air encryption is the MeshCore protocol,
kept unchanged so the badge can talk to every other MeshCore device. **Do not
use it for sensitive information.**

### Protected

- Text of direct messages, against someone who only listens on the radio
  (see the Ed25519 warning below).
- Text of private channels, against someone without the channel key.
- Chat history on the SD card. Messages saved by v3.9.0 and newer use their own
  random key.
- The SD backup, **only if you set a passphrase**.

### Not protected

- The Public channel and `#name` channels. Their keys are public or follow from
  the name, so anyone can read and write them.
- Adverts: name, public key, role and position (if you share it) are sent in the
  clear. So are packet headers, and the timing and size of your traffic.
- Who wrote a channel message. Anyone with the key can use any name.
- Old direct messages if a key leaks later: there is no forward secrecy.
- The badge itself. NVS and internal flash are not encrypted and hold the
  identity seed, channel keys, contacts, the chat history key and the derived
  backup key.
- On the SD card: the node list, coverage and packet logs, and, without a
  passphrase, the backup with your private channel keys and contacts. Backups
  made by older versions stay readable until you delete them.
- Chat history saved by older versions: its key comes from your identity, which
  older plaintext backups contain.

### Encryption used

| Purpose | Algorithm | Key | Note |
|---|---|---|---|
| Identity and advert signatures | Ed25519 | 32 byte seed | MeshCore protocol |
| Key agreement for DMs | X25519, converted from the Ed25519 keys | static per contact | MeshCore protocol |
| DM text | AES-128-ECB with a 2 byte HMAC-SHA256 tag | from the key agreement | MeshCore protocol |
| Channel text | AES-128-ECB with a 2 byte HMAC-SHA256 tag | 16 byte shared key | MeshCore protocol |
| `#name` channel key | SHA-256 of the name, first 16 bytes | public | MeshCore protocol |
| Delivery ACK and region code | Truncated SHA-256 and HMAC-SHA256 | | Matching and routing, not secrecy |
| Chat history on SD | AES-256-GCM | 32 random bytes in NVS | This app |
| Chat history from older versions | AES-128-CBC, no integrity tag | derived from the identity | Read only |
| SD backup | AES-256-GCM, PBKDF2-HMAC-SHA256 (100,000 rounds) | your passphrase | This app |
| Phone pairing | Bluetooth LE Secure Connections (P-256) with passkey | per bond | Bluetooth standard |

AES in ECB mode shows when two blocks of text are the same, and a 2 byte tag is
weak protection against forged messages. Both are part of the MeshCore wire
format and cannot be changed here without breaking compatibility.

### Ed25519 warning (December 2026)

On 2 December 2026 US agencies announced that AI companies had privately
reported findings that affect some cryptography. Their
[follow-up statement](https://www.nist.gov/news-events/news/2026/12/usg-follow-joint-statement-post-quantum-cryptography)
urges moving away from, among others, Ed25519 and P-256.
[NIST](https://csrc.nist.gov/projects/crypto-transitions/timelines) now lists
both as deprecated and disallows new signatures and key agreement with them
after 2027. No attack has been published. The cryptographer Filippo Valsorda
[reads the advice](https://words.filippo.io/nsa-advisory/) as a sign that
256 bit elliptic curves are likely broken or much weaker than thought; that is
an interpretation.

If Ed25519 or X25519 is broken, this would apply here:

- Someone could derive your private key from your advert and pose as you or your
  repeater.
- Direct messages could be read, including traffic recorded earlier.
- Private channels are not directly affected, unless their key was shared in a
  direct message.
- New Ed25519 keys do not help. A fix needs a change in the MeshCore protocol.

Phone pairing relies on P-256, which the same advice names.

### Passphrase and backups

Use several random words: anyone holding the card can guess offline. A lost
passphrase cannot be recovered. Without a passphrase, wiping NVS gives the badge
a new identity and makes newer chat history unreadable.

### Not yet tested on hardware

- Entering a wrong passphrase (covered by a host test only).
- Restoring after a real NVS wipe.

## Quick start

**Install** on a recovered Tanmatsu: open the launcher, run **Tools → Firmware
update** (this pulls the radio firmware MeshCore needs), then install
**MeshCore** from the appstore. Version 3.8.0 and newer are built for BSP 2,
so the app is also offered on boards with the second display panel.

**Build** it yourself (needs the Tanmatsu ESP-IDF 6.0.2 toolchain, or use the
Docker recipe in [Build / Deploy](docs/guides/Build-Deploy.md)):

```sh
make build  DEVICE=tanmatsu      # build/tanmatsu/*.bin
make upload DEVICE=tanmatsu      # badgelink AppFS upload, keeps the launcher
```

## Documentation

Everything beyond this page lives in [`docs/`](docs/README.md).

| Page | About |
|---|---|
| [Getting started](docs/guides/Getting-Started.md) | First run: set your Owner + Advert name, then get on the air |
| [Blueprint](docs/architecture/Blueprint.md) | Design rationale and how to program in this project |
| [Architecture](docs/architecture/Architecture.md) | The enforced layers, forbidden includes, wire boundary |
| [Overview](docs/architecture/Overview.md) | The `mc_*` components and how they interact |
| [Protocol](docs/reference/MeshCore-Protocol.md) | Packet types, encryption, ACK |
| [UI / UX](docs/features/UI-UX.md) | Views, key bindings, edit-mode state machine |
| [Settings / NVS](docs/reference/Settings-NVS.md) | Persistent keys, defaults, regulatory tables |
| [GPS sources](docs/features/GPS-Sources.md) | The four input paths and how to wire them |
| [Maps](docs/features/Maps.md) · [Sounds](docs/features/Sounds.md) · [SD layout](docs/reference/SD-Card-Layout.md) | Feature detail |
| [Bluetooth pairing](docs/guides/Bluetooth-Pairing.md) | Pair the phone app, clear bonds, recover from a time out |
| [C6 radio](docs/reference/C6-Radio.md) · [Build / Deploy](docs/guides/Build-Deploy.md) | Hardware and toolchain |

## Contributing

The app is split into ESP-IDF components with a compiler enforced dependency
graph; pure logic is host tested off device. Start with
[docs/architecture/Blueprint.md](docs/architecture/Blueprint.md) and the
[contributor checklist](docs/guides/CONTRIBUTING.md). AI pair programmers: the same
model is in [`.claude/`](.claude). Issues and ideas go to
[the tracker](https://github.com/CJvanSoest/meshcore/issues). This is a
community build, not the official MeshCore app.

## License

MIT, see [LICENSE](LICENSE). Third-party components and their licences are in
[AUTHORS](AUTHORS).

Developed by **CJ van Soest** with **[Claude AI](https://claude.ai)** (Anthropic)
as AI co-author.
