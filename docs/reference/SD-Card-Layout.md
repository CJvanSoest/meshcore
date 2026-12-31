# SD card layout

Chat history (DM and channel) is stored on the microSD card. The slot used
is the **internal SDMMC slot 0** (slot 1 hosts the WiFi link to the C6).

Mount point: `/sd`. Driver: `esp_vfs_fat_sdmmc_mount` with 4-bit SDMMC,
internal pull-ups, default frequency, no auto-format.

## Directory structure

```
/sd
└── meshcore/
    ├── channel.bin                       ← public-channel history
    ├── coverage/
    │   └── cov_<unix>.csv                ← Toolbox coverage-test session log
    ├── log/
    │   └── pkt_<unix>.csv                ← Toolbox packet-log export (E key)
    └── dm/
        ├── a3f2c91a8b7e4f5d.bin          ← per-peer DM log (16 hex chars
        ├── 7e29c84d1b0f6a52.bin             = first 8 bytes of peer pubkey)
        └── …
```

The filename is `<first 8 bytes of peer pub-key in hex>.bin` (16 chars).
With `MAX_CONTACTS = 16` the 64-bit prefix collision risk is negligible.

## Record format

Each record is a 28-byte header followed by the encrypted text. The layout and
both formats are defined in `components/mc_crypto/mc_record.h`.

```c
uint8_t  magic[4];      // "MCR2", or "MCR1" from older versions
uint16_t plain_len;     // 1 .. MAX_MSG_TEXT
uint8_t  flags;         // bit 0 = is_mine
uint8_t  reserved;
uint32_t ts_unix;       // seconds, little-endian
uint8_t  iv[16];        // random per record
```

## Encryption

- **MCR2** (written now): AES-256-GCM. The header is authenticated; the first
  12 bytes of `iv` are the nonce and a 16-byte tag follows the ciphertext.
  The key is 32 random bytes in NVS (`mc_hist` / `key`), independent of the
  identity, and is included in the sealed backup.
- **MCR1** (read only): AES-128-CBC with a key derived from the identity,
  `HMAC-SHA256(prv_key, "mc-history-v1")[0:16]`. Old records are not converted,
  so they stay as strong as the identity key.

After an NVS wipe, `MCR2` records are readable again only after restoring a
sealed backup. Without a passphrase they are lost. Do not downgrade: older
firmware does not know `MCR2` and removes such a log.

## Append path

`history_append_dm` / `history_append_channel` take `s_mutex`, seal one `MCR2`
record and append it. A short write is rolled back. Nothing is written if the
chat key could not be loaded or stored.

## Load path

Records are read from the start of the file. A record that does not decrypt is
skipped and kept, because its key may return with a restore. Only a damaged
header ends the walk: the tail is truncated, or the file is renamed to `.bad`
if nothing before it is usable.

## Config backup

`backup.bin` mirrors channels, contacts, radio settings and location
(`backup-<unix>.bin` are the copies a factory reset leaves behind).

- **With a passphrase** (Toolbox, Storage, Backup): the file is sealed with
  AES-256-GCM, key from PBKDF2-HMAC-SHA256, and also holds the identity seed.
  Layout in `components/mc_crypto/mc_seal.h`.
- **Without one**: plaintext, including private-channel secrets. The identity
  seed is left out.

After an NVS wipe a sealed file is left untouched until you restore it with the
passphrase. A lost passphrase cannot be recovered. Anyone holding the card can
guess offline, so use several random words. Older plaintext copies stay on the
card until you delete them.

## Coverage-test logs (Toolbox)

The Toolbox coverage test writes one **plaintext CSV per session** under
`/sd/meshcore/coverage/cov_<unix>.csv` (the filename timestamp comes from the C6
RTC). Starting a new session (the `R` key, or re-entering the tool) opens a new
file with a header row; every ping attempt appends one row:

```
ts_unix,repeater,pubkey,lat_e6,lon_e6,attempt,reachable,rtt_ms,uplink_snr_db,downlink_snr_db
```

Unlike chat history these rows are **not encrypted**: they carry no message
content, only reachability telemetry (repeater name, 4-byte pubkey prefix, GPS
position when the fix is valid, attempt index, reachable 0/1, round-trip ms, and
the uplink/downlink SNR the TRACE returned). Owned by `mc_domain/coverage.c`,
which `mkdir`s the directory and appends with the same `fopen("ab")` pattern;
writing is a no-op when no card is mounted.

## Packet-log exports (Toolbox)

The Toolbox packet log (`VIEW_TOOLBOX_LOG`) exports the in-RAM diagnostics ring
to a **plaintext CSV** on the `E` key (`S` is the row-scroll key in that view).
Each press snapshots the ring — newest frame first — and writes one fresh file
`/sd/meshcore/log/pkt_<unix>.csv` (filename timestamp from the C6 RTC). A toast
reports the path and frame count, or the failure (no card / low memory). The
header and columns are:

```
ts_ms,dir,type,route,rssi_dbm,snr_db,len,raw_hex
```

`ts_ms` is capture time since boot, `dir` is `RX`/`TX`, `type`/`route` are the
decoded payload + route names (`?` if the header did not parse), `rssi_dbm` and
`snr_db` are blank on TX rows and on RX frames with no measurement, `len` is the
true on-air length, and `raw_hex` is the captured leading bytes (up to
`DIAG_RAW_MAX`) as lower-case hex. The row is formatted by the pure
`diag_csv_row()` in `mc_proto/diag_decode.c` (host-tested); the UI side in
`mc_ui/packet_log.c` `mkdir`s the directory and writes the file, a no-op
when no card is mounted. These rows carry on-air frame bytes only, no decrypted
message content.

## Locking

A single `s_mutex` (FreeRTOS binary semaphore) serialises all SD access
within `history.c`. Holds are kept short (one append or one full load).
`coverage.c` has its own mutex for its result table + log writes.

## Disabled / missing SD

If `mount_sd` fails the module sets `s_status` to one of:

| Status | Cause |
|---|---|
| `ok` | mounted successfully |
| `no-sd` | `ESP_ERR_NOT_FOUND` / `ESP_ERR_TIMEOUT` |
| `err` | other mount error |
| `off` | initial state, before `history_init` was called |

Append/load become no-ops when `s_ready == false`, so the rest of the app
keeps running without persistence.
