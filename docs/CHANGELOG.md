# Changelog

All notable changes to this project are documented in this file.

The format is based on [Keep a Changelog](https://keepachangelog.com/en/1.1.0/),
and this project adheres to [Semantic Versioning](https://semver.org/). The exact
release format, entry style and the steps for cutting a release are fixed in
[Releases.md](guides/Releases.md); follow it rather than inventing per release wording.

Sections per release:
- **Added** — new features
- **Changed** — changes in existing functionality
- **Deprecated** — soon-to-be removed features
- **Removed** — removed features
- **Fixed** — bug fixes
- **Security** — vulnerabilities and mitigations

If a section for a release is missing from this file when running
`scripts/release.sh`, the release notes fall back to a categorized list
of merged PR titles since the previous tag.

## [Unreleased]

## [3.9.0] - 2026-12-31
### Added
- **Encrypted SD backup** — set a passphrase under Toolbox, Storage, Backup to seal the backup with AES-256-GCM; after an NVS wipe the passphrase restores it.
- **Bluetooth pairing guide** — [docs/guides/Bluetooth-Pairing.md](guides/Bluetooth-Pairing.md) explains pairing, clearing bonds and recovering from a time out, with a step by step picture.

### Changed
- **Chat history encryption** — new messages use AES-256-GCM with a random key of their own instead of one derived from the identity. Older messages stay readable. Do not downgrade: older versions remove logs that hold new messages. After an NVS wipe new messages are only readable again after restoring an encrypted backup.
- **Unreadable chat records** — a record that cannot be decrypted is now skipped and kept instead of removing the log.

### Security
- **Identity seed on SD** — the backup no longer contains the identity seed unless it is encrypted. Without a passphrase, an NVS wipe now gives the badge a new identity. Older plaintext backups on the card are not removed.
- **Security overview** — the README now lists what is and is not protected. Restore after a full NVS wipe has not been tested on hardware yet.

## [3.8.3] - 2026-11-29
### Changed
- **Bluetooth bond limit** — the badge now remembers up to 8 paired phones instead of 3, so old pairings crowd out new ones less quickly.

### Fixed
- **Bluetooth pairing** — pairing with the phone app failed with "Encryption is insufficient" since the ESP-IDF 6 build (v3.8.0); the passkey was accepted but the badge rejected the final key check (SMP error 0x0B), because ESP-IDF 6 switched the pairing crypto to TinyCrypt. The pairing crypto is mbedTLS again (PR #105).
- **Clear all bonds** — Settings, Bluetooth, Paired devices never removed any bond on the ESP-IDF 6 build, because `ble_gap_unpair` refuses to run while advertising; advertising is now paused during the clear (PR #105).
- **Pairing after a forgotten device** — a phone that pairs again while the badge still holds an old bond is now accepted by dropping the stale bond instead of being ignored (PR #105).

## [3.8.2] - 2026-11-29
### Fixed
- **DM unread badge** — the `DM n` badge stayed lit after opening and reading the active conversation from the DM inbox; the pinned active conversation skipped `dm_select_target`, which is what clears the unread count, so it now clears it directly (PR #104).
- **Compose cursor** — pressing space did not move the cursor in the DM and channel input; trailing spaces are now counted when measuring the typed text (PR #104).

## [3.8.1] - 2026-11-23
### Fixed
- **SD card and Sounds** — the SD card never mounted on v3.8.0, so history fell back to the internal FAT store and the Sounds list stayed empty (every slot showed `(missing #N)`); `sdmmc_host_init` failed with 0x105 because ESP-Hosted already owns the SDMMC controller, and `mount_sd()` now reuses it and powers the SD LDO (PR #103).

## [3.8.0] - 2026-11-08
### Changed
- **Built for BSP 2 on ESP-IDF 6.0.2** so the app is offered on Tanmatsu boards with the second display panel. It still runs on the original panel (confirmed on hardware with launcher 0.3.1 and radio 3.4.0, DM and channel messages sent and received). The image targets ESP32 P4 revision 1 and up, because the ESP-IDF 6 default of the P4X revision is rejected by the bootloader.
- Dependencies move to `badge-bsp` 2, `appfs` 2, `tanmatsu-wifi` 1.3 and `tanmatsu-lora` 0.6, and the CI image is `espressif/idf:v6.0.2`.
- The `meshcore/` and `companion-radio-protocol/` mirrors stay unedited; three GCC warnings they raise under ESP-IDF 6 are relaxed at the build target.

## [3.7.1] - 2026-08-25
### Changed
- **Cryptography moved to self-contained implementations** so the app also builds on ESP-IDF 6, whose mbedtls 4.1 makes the low-level SHA-256, AES, bignum and ECP headers private. Ed25519 and X25519 now use the public-domain orlp/ed25519 (ref10) code, AES-128 uses a vendored tiny-AES, HMAC-SHA256 is computed on the still-public mbedtls MD hash API, and SHA-256 uses that same MD API. Keys, signatures and on-air behaviour are byte-for-byte unchanged — validated against the RFC 8032, NIST SP800-38A and RFC 4231 test vectors and confirmed on hardware (advert, channel and DM traffic).

## [3.7.0] - 2026-08-25
### Added
- **GPS tracking on/off toggle** — Settings → Location now has a "GPS tracking" switch (default On) that stops the background task from polling the PA1010D over the QWIIC bus, for users who want to save power or run without GPS. Takes effect within about a second, no reboot needed, and persists across restarts.
- **Chat history, DMs and the node list now survive without an SD card.** When no µSD is present the per-DM and per-channel logs plus `nodes.bin` fall back to the internal FAT store (`locfd`) instead of evaporating on every reboot, matching how contacts and channels already persist. Because that partition is small and shared with the launcher's apps and icons, the fallback is bounded: per-DM logs cap at 32 KB and per-channel logs at 48 KB (oldest messages trimmed, newest kept), the persisted node list caps at the 128 most-recently-seen, and appends pause when free space drops below 512 KB. The boot splash shows `int` instead of `ok` when the internal store is in use (issue #85).

### Changed
- **Companion protocol version reported to the phone app is now v1.17.1** (firmware version code 13, matching upstream MeshCore `companion_radio`), up from v1.15.0 / code 11. Keeps the iPhone app's Position Settings and Telemetry screens unlocked and in step with the current app; the higher code only relaxes upstream receive rules and forces no new opcodes on us.

## [3.6.0] - 2026-07-21
### Fixed
- **Radio configuration screen** no longer fails with "C6 unavailable" when paired with tanmatsu-radio firmware v3.4.0 or newer; `tanmatsu-lora` is bumped to the latest registry release (v0.5.7), which also fixes a build dependency bug in the component itself, so the temporary vendored copy is no longer needed (GitHub issue #80, Nicolai-Electronics/esp32-component-tanmatsu-lora#7).

## [3.5.0] - 2026-07-03
### Added
- **Special characters** — receive, display and type European characters: umlauts (ä ö ü ß), accents (é à ñ ç …), and symbols like ° and €. An extended Montserrat display font renders them, an F5 "blue cloud" picker inserts the 40 most used characters, and the AltGr keyboard layer types them directly in chats and free text settings fields (PR #78).

### Fixed
- **Umlauts and accents displayed as `?`** — incoming and typed non ASCII characters were collapsed to `?` because both the receive side sanitiser and the on screen text renderer only passed emoji through; they now draw any character the extended display font covers (PR #78).

## [3.4.0] - 2026-07-03
### Added
- **Paired devices viewer** — Settings > Bluetooth shows live BLE status (radio up, advertising, connection) and the list of bonded phones, with a Clear bonds action to recover from a stale pairing that blocks re pairing (PR #74, GitHub issue #73).
- **Limit counters** — the Nodes view footer shows nodes and contacts against their caps (x/200, x/40); the DM inbox shows saved conversations against the limit (x/40); the channel list and channel view show channel slot usage (x/20) (PR #75).

### Changed
- **Contacts limit raised to 40 and channels to 20** (from 16 and 15), with the SD backup mirror widened to match so backup and restore cover the full tables (PR #75).
- **DM and channel message rings moved to PSRAM**, freeing about 19 KB of internal RAM; capacity stays at 50 messages per conversation with the full history on SD (PR #75).

### Fixed
- **BLE companion was not discoverable** in the phone app for any device name longer than about five characters; the advertising packet overflowed the 31 byte limit because the name shared it with the complete 128 bit service UUID, so advertising never started. The device name now goes in the scan response (PR #74, GitHub issue #73).

## [3.3.0] - 2026-07-03
### Added
- **Storage Viewer in the Toolbox** — a drill down view of where the badge keeps its data: NVS entries with a per namespace table, RAM and PSRAM, AppFS and SD capacity, and the on SD message history. Each summary row opens a detail with Enter and closes with ESC. (GitHub issues #67, #70)
- **Automatic SD backup of your channels and contacts**, refreshed whenever they change, including private channel secrets, the DM inbox, and the node identity, radio config and saved location. After an NVS wipe the badge restores them on the next boot. (GitHub issue #66)
- **Manual backup, restore and factory reset** under the Storage Viewer, with the last backup date shown; factory reset keeps a timestamped safety copy first and prunes to the five newest. (GitHub issues #67, #70)
- **Per conversation message history** in the Storage Viewer: each DM and channel log with its size, named after the contact or channel, with delete for one conversation, Clear orphaned for logs whose contact or channel is gone, and Clear all history. (GitHub issue #70)
- **Scroll in the About view** to read the full node public key. (GitHub issue #70)

### Changed
- **Channels and contacts now live on the internal flash filesystem** instead of the shared NVS partition, keeping the NVS footprint small; existing data migrates automatically on first boot. (GitHub issue #66)

### Fixed
- **A full NVS partition no longer loses your private channels.** The shared 16 KB NVS is blanket erased at boot once it fills, which permanently lost private channel secrets that exist only in NVS; channels and contacts moved to internal flash and are mirrored to SD with a boot restore, so the erase is survivable. (GitHub issue #66)

## [3.2.0] - 2026-07-02
### Added
- **Configure the badge from the MeshCore phone app over BLE.** The companion app can import a channel (add or delete a slot), add, update or remove contacts, set the node advert name, and list the badge's contacts. (PR #63)
- **Set the radio config and clock from the phone app.** Radio parameters (frequency, bandwidth, spreading factor, coding rate and tx power), tx power on its own, and the device time now take effect from the app; the radio reconfigure runs on a background worker so the app stays responsive while the C6 re enters RX. (PR #64)

### Changed
- **Enter starts and sends a chat message**, replacing the 'T' shortcut. In an open DM or channel the first Enter opens the composer and a second sends it; the deliberate two step keeps a stray key from typing or sending by accident. Works on both the keyboard and the D pad. (PR #57)
- **The advert send rows read "press ENTER"** instead of "press OK", since the Tanmatsu has no OK key. (PR #57)

### Fixed
- **The UI no longer freezes when sending.** Radio transmit ran on the UI thread and blocked up to ~2 s waiting for the C6 acknowledgement, freezing the app on every send; transmits now run on a background worker task fed by a queue. (PR #58)
- **Fast key presses no longer crash the app.** A rapid send spawned an unbounded number of background advert tasks; an in flight guard now prevents overlapping runs. (PR #58)
- **A badge with no GPS no longer floods the console.** The QWIIC GPS read blind looped for the whole poll window when no module answered, so the i2c driver logged thousands of NACK errors; the read now bails after a few NACKs, mutes the driver NACK log for the read, and backs off the poll cadence while no module is present. (PR #52)

## [3.1.0] - 2026-07-01
### Removed
- **On-device HTTPS subsystem** — the HTTPS config/`/ping` server, the per badge
  self signed ECDSA P-256 cert generator, the `http_api_key` shared secret, and
  the entire OwnTracks / iOS Shortcuts HTTP / MeshMapper GPS push path (GPS
  source #3, `POST https://tanmatsu.local:8443/ping`) are all gone. The
  Settings → HTTPS category and its fields (Endpoint, API key, Regenerate key,
  Cert fingerprint, Regenerate cert, Show QR), the `_https._tcp:8443` mDNS
  service, and the OwnTracks QR overlay mode are removed with it. **Reason:** cert
  generation ran synchronously in the `sys_evt` system event task on
  `IP_EVENT_STA_GOT_IP`, and mbedTLS ECDSA P-256 keygen + X.509 write overflowed
  that task's small stack → "Stack protection fault" panic → reboot loop / blue
  screen on first boot for any user with WiFi configured. Removing the subsystem
  eliminates the crash class. **WiFi itself is kept** — the WiFi settings tile
  and connect toggle stay; only the HTTPS/cert/OwnTracks layer on top was
  removed. GPS can still be set manually or pushed from the MeshCore phone app.
  (PR #49)

## [3.0.0] - 2026-06-30
### Added
- **Bluetooth pairing code** — a 6-digit code you set in Settings → Bluetooth is
  used as the BLE companion's fixed pairing passkey, so the phone prompts for the
  code you chose (replaces the previous random passkey).
- **Home shortcuts** — the home grid grows to a 4x3 layout (12 tiles) with new
  **WiFi**, **Bluetooth** and **Toolbox** shortcut tiles.

### Changed
- **The entire UI now renders through LVGL 9** instead of PAX. Every screen —
  home, nodes, DM, channel, settings, map, about, toolbox, packet log, coverage,
  the QR and emoji overlays — was rebuilt on LVGL, giving anti-aliased Montserrat
  text and cleaner widgets. Input, navigation and all features are unchanged;
  this is a rendering-layer rewrite.
- **Settings reorganised.** The catch-all "Network" category is split into three
  connectivity tiles — **WiFi**, **HTTPS** and **Bluetooth**. *Role* moved to
  Identity and *Path hash size* moved to Radio, where they fit better.

### Removed
- The PAX graphics library and the vendored PAX bitmap font are gone now that the
  UI is LVGL-only, shrinking the binary.

### Fixed
- Panel pixel format is requested as 16-bit 565RGB so the LVGL flush matches the
  display (no stride corruption).

## [2.8.0] - 2026-06-30
### Added
- **Private channels** — create a channel with a random key and share it by QR
  or secret, or join one by entering a name plus its 32 hex secret. Up to 15
  channels (PR #34).
- **Emoji** — the inline emoji set grows from 8 to 40, with a paged picker (PR #42).
- **HOME Exit tile** — a tile on the 3x3 home grid returns to the launcher,
  alongside the existing red-X / ESC shortcut (PR #38).
- **Packet Log columns** — the live log gains column headers plus SNR and hop
  count as their own columns (PR #37).
- **Coverage Test, nearby repeaters** — the list now holds up to 64 repeaters
  and filters to those within 15 km of your position, so nearby repeaters are no
  longer hidden behind the old 32 cap (PR #45).
- **Channel message status** — your own channel messages show a relayed / not
  sent indicator (PR #33).

### Changed
- **UI font** — the proportional face is now Montserrat for a rounder, more
  legible look; footer hints, column headers and tile spacing were tuned to
  match (PR #40).
- **Coverage Test, direct only** — a repeater counts as reachable only when the
  ping returns within one hop (direct or a single relay), so the result reflects
  direct coverage rather than multi-hop reachability (PR #45).
- **Back navigation** — the red X is the sole back key; ESC exits only from the
  home screen (PR #24, PR #26).

### Removed
- **GPS auto-fill** — the "Auto-fill from GPS" settings action is gone.
  Coordinates are set manually or via the MeshCore phone app, and the on-device
  GPS module feeds only the live map (PR #44).

### Fixed
- **Companion frequency** — the phone app showed e.g. 869618.000 MHz because the
  self-info frequency was sent in Hz; it now reports kHz, so the app shows
  869.618 MHz (PR #44).
- **Duplicate channel messages** — your own channel messages no longer appear
  twice; the self-flood echo is dropped on receive (PR #32).

## [2.7.0] - 2026-06-23
### Added
- **Toolbox** — a new tile under Settings opening a launcher for LoRa
  diagnostic tools. First tool: **Packet Log**, a live hex-dump / dissector
  view of received and transmitted radio frames, with pause, scroll and clear
  (#3).
- **Toolbox → Coverage Test** — probe discovered repeaters 3x with an upstream
  MeshCore TRACE and colour-code reachability (green/orange/red), logging every
  GPS-stamped attempt plus uplink/downlink SNR to one CSV per session on the SD
  card (#3).
- **Toolbox → Packet Log → export to SD** — the `E` key dumps the capture ring
  to a plaintext CSV `/sd/meshcore/log/pkt_<unix>.csv`
  (`ts_ms,dir,type,route,rssi_dbm,snr_db,len,raw_hex`), newest frame first, for
  off-badge analysis. Row formatting is the host-tested pure `diag_csv_row()`.

### Changed
- **Map styles default to Carto-only.** The Settings "Style" picker now cycles
  only the styles listed in `MAP_PROFILES_ENABLED[]` (Carto by default), and the
  NVS loader clamps a stored-but-disabled style to that default. Enable CyclOSM /
  OpenTopoMap / Ripple by editing the one-line list (see Maps.md "Enabled
  styles"); no other code change needed.

## [2.6.0] - 2026-06-19
### Added
- `test_advert_sign` host test: locks the ADVERT signature layout (the
  `to_sign` byte range) with an offset check plus a golden signature, so a
  regression in the signed-bytes construction goes red in CI rather than
  only showing up as silently-rejected adverts on hardware.

### Changed
- **The screensaver also blanks the keyboard backlight**, and now wakes on any
  key instead of only F3. A key press while blanked restores the screen and
  keyboard backlight and is itself ignored (it triggers no function); the RGB
  notification LED keeps blinking throughout, so in-pocket alerts still show.
  (issue #7)
- Extracted the ADVERT signable-bytes construction out of
  `send_advert_internal` into the pure, host-tested
  `meshcore_advert_signable_bytes` (`mc_proto/advert_sign.c`). No wire
  change; both flood and direct adverts sign the same bytes as before.

### Removed
- Dead first-party functions with no caller in the tree or tests:
  `nodes_mark_dirty` / `nodes_dirty`, `save_wifi`, the unused
  `nvs_{load,save}_{u16,u32,i32}` scalar wrappers,
  `http_server_is_running`, `map_tile_to_latlon`, and the `icon_placeholder`
  home tile. See the "Unused code" section in `docs/architecture/Architecture.md`.

### Fixed
- **DM and ACK decrypt under a 1-byte sender-hash collision.** A TXT_MSG
  carries only a 1-byte sender hash; receive resolved it to the first
  node whose pubkey started with that byte, so when two nodes collided the
  wrong key ran the ECDH and decrypt failed (send was unaffected because it
  uses the full contact pubkey). `rx_handle_dm` and `rx_handle_path` now try
  every candidate whose pubkey byte matches and let the MAC/ACK decide, the
  same way channel RX brute-forces keys. Collisions are ~1/256 per node pair.
- **Duty-cycle accounting data race.** The rolling-hour airtime buckets and
  their cached sum were read-modified-written by several TX tasks (advert,
  direct-advert, the RX-task ACK, UI sends) with no lock, despite a comment
  claiming `rx_mutex` was held. A corrupted sum could let TX slip past the
  regulatory budget. Now guarded by a dedicated `dc_mutex`.
- **Node table eviction reused a slot as the wrong identity.** When the table
  was full, the evicted slot kept the previous node's name, packet count,
  position and signal stats while taking the new node's pubkey. A slot is now
  treated as new whenever its pubkey differs from the advert, and reset.
- **Node LRU eviction picked the wrong slot** once any pre-sync
  (`last_seen_unix == 0`) node was scanned, because it poisoned the unix
  comparison. The two clocks are now ranked in separate trackers.
- **Contacts table touched without `node_mutex` on the RX task.** The sender
  resolver read `contacts[]` unlocked, and `rx_handle_dm` wrote it via
  `contact_ensure` / `contact_mark_unread` unlocked, racing UI-thread edits
  that shift the array. All three now hold `node_mutex`.
- **Settings keyboard navigation opened the wrong category.** The keyboard
  Enter path used the visible-slot cursor as the real category index and
  clamped with the real (not visible) count, diverging from the D-pad path;
  it now translates through `settings_visible_category_real_idx`.
- **System-protocol GET request shipped uninitialised stack bytes** to the C6
  (only the header was filled). The request buffer is now zeroed.

## [2.5.0] - 2026-06-18
### Added
- **VIEW_MAP** — slippy-map view that renders OSM PNG tiles from SD with
  live GPS overlay. Pan, zoom (6 → 14), crosshair, scale bar, lock toggle,
  attribution. Status strip shows zoom / SAT count / RX state / battery.
  Persists centre + zoom + lock to NVS so it comes back where you left it.
- **Map style profiles** — Ripple / Carto / Cycle / Topo. Settings →
  Region & Location → Map → Style selects which `/sd/maps/<profile>/`
  the tile reader consumes. Profile switch clears the LRU cache.
- **Live GPS background task** — polls a PA1010D over the QWIIC bus and
  drives the map crosshair. Four tracking profiles (Walking, Cycling,
  Driving, Manual) trade off update interval vs. battery.
- **Async tile-loader task** — render task never blocks on SD I/O.
  Producer/consumer pattern with a 128-slot queue and an LRU cache of
  36 slots in PSRAM. Zoom changes drain the queue so a new zoom level
  starts on a clean slate instead of waiting behind stale requests.
- **Off-screen prefetch ring** — the renderer requests the tile ring
  outside the visible viewport so pans land on warm tiles instead of
  grey placeholders.
- **Node pins with role-specific shapes** — chat=circle, repeater=square,
  room=diamond, sensor=triangle. Contacts/favorites get a white outline
  ring. Nearest-to-crosshair node name is labelled inline.
- **Chat UX polish (v2.5)** — message bubbles, unread indicators per
  conversation, network grouping in the nodes view, WAV filenames now
  show their source slot for easier debugging.
- **WiFi launcher-slot picker + on/off toggle** — drop the in-app
  SSID/password editor in favour of the launcher's polished WiFi-config
  UI. App-side responsibility: which of the stored slots to use, and
  whether WiFi is on right now.

### Changed
- **`MAP_ZOOM_MAX` bumped 10 → 14** — street-name scale is the new ceiling.
- **`FIELD_BLE_ENABLED` moved** from Region & Location → Network so it
  sits next to the other connectivity toggles.
- **Map legend moved top-right → top-left** — keeps the scale bar /
  attribution corner clear.

### Fixed
- **Direct-advert hang** — `send_advert_direct` used to iterate the full
  `node_list[]` (up to 200 background-discovered peers) while holding
  `node_mutex`, which froze the UI for ~30 s and ate ~3 % duty cycle per
  press. Now iterates `contacts[]` (max 16, ~1 % TX) from a background
  task so the UI stays responsive.
- **z=13 stays grey after zoom-out/in** — rapid zoom sweeps used to fill
  the loader queue with stale requests for lower zoom levels, crowding
  out fresh requests for the new top zoom. Queue is drained on every
  zoom change and bumped 64 → 128 slots.

## [2.3.2] - 2026-06-06
### Added
- **RFC 8032 TV1 sign-roundtrip self-test** runs in `identity_init()` at
  boot and exposes `ed25519_tv1_keypair_ok` / `ed25519_tv1_sign_ok` as
  globals so future Ed25519 regressions surface immediately.

### Fixed
- **Advert reception** (PR #14, GitHub issue #1) — adverts broadcast by
  the Tanmatsu were rejected at protocol level by every upstream MeshCore
  verifier (Heltec, T-Deck+, T1000-E, Xiao SX1262, Waveshare USB). Root
  cause: the in-tree ref10-style Ed25519 implementation produced wrong
  points for RFC 8032 test vectors. Rewrote `ed25519_create_keypair` and
  `ed25519_sign` to delegate all field/group arithmetic to `mbedtls_mpi`
  (same battle-tested layer that powers the working X25519 path). Slower
  per call (~250 ms scalar mult) but RFC 8032 TV1 sign-roundtrip now PASSes
  on boot. Confirmed end-to-end against a Heltec node and externally with
  Python's `cryptography.Ed25519PublicKey.verify`.
  - **Side-effect**: `node_pub_key` derives differently for the same NVS
    seed (now canonical encoding). Existing QR contacts see this device
    as a new identity and must re-add via QR.
- **`path_hash_size` setting now actually applied to outgoing packets**.
  Was stored + displayed in Settings → multibyte but `msg.bytes_per_hop`
  stayed at the implicit default for every TX (advert, DM, channel msg,
  PATH_RETURN). Now mirrors upstream `Mesh::sendFlood()`.
- **`sync_word` setting persisted to NVS**. Was pushed to C6 in-session
  but lost on the next cold boot. New `lora.sync` NVS key.

## [2.3.1] - 2026-06-05
### Added
- **Auto-screensaver timer** (PR #8) — extension of the F3 manual
  display-blank from v2.3.0. Configurable idle timeout in
  Settings → Brightness → "Auto-blank display": Off / 30s / 1min /
  5min / 10min / 30min. When idle for the chosen interval the badge
  blanks the backlight the same way a short F3 press does (LoRa RX,
  keyboard backlight and notification LEDs keep running); F3 wake
  re-arms the timer.
- Yellow-icon hint in the Settings → Brightness footer, mirroring
  the home-screen one so users configuring auto-blank also see the
  manual F3 shortcut.

### Fixed
- Repeated F3 blank/wake cycles occasionally failed on the second
  wake because the brightness-on-blank capture could end up as 0.
  Exit-blank now calls `apply_brightness()` to pull the current
  Settings value, dropping the stale local cache.

## [2.3.0] - 2026-06-05
### Added
- **F3 (yellow square) toggles display backlight** (PR #5) — short press
  blanks the MIPI backlight while keyboard input, LoRa RX and the
  notification LEDs keep running. Second press restores the previous
  brightness. Power button stays reserved for firmware-level power-off.
  Home + Brightness footers gained a yellow-icon hint advertising the
  shortcut.
- **Time via C6 RTC, no in-app SNTP** (PR #6) — boot pulls the time
  the launcher already synced into the coprocessor RTC via
  `bsp_rtc_update_time()`. Drops the WiFi-associate + `esp_sntp_init`
  dance so the WiFi PHY stays in `esp_wifi_stop()` for the whole
  MeshCore session. Visibly faster boot; WiFi reconnects automatically
  when the user returns to the launcher.
- CI workflow (`.github/workflows/ci.yml`) — builds the
  tanmatsu target on every push and PR, uploads `application.bin` as
  artifact (PR #1).
- PR template (`.github/PULL_REQUEST_TEMPLATE.md`) — five sections:
  What / Why / Test plan / Breaking changes / Screenshots (PR #2).
- `Architecture.md` — six-layer model, three forbidden-include
  rules, wire-boundary discipline for upstream-compat (PR #3).
- Upstream-tracking comment on `radio_system_protocol_client.h` —
  demonstrates the per-file boundary-tracking pattern.
- `scripts/release.sh` — single command for cutting a release
  + GitHub with changelog + binary attached.

### Changed
- Branch protection rule on `main`: direct push disabled, CI
  status check required, block-on-outdated enabled. Devlog files
  exempted via `unprotected_file_patterns`.

### Fixed
- **Preamble length now persists in NVS** (PR #7) — was a UI-editable
  field that silently reset to 16 on every restart because it wasn't
  in the `load_lora_from_nvs` / `save_lora_to_nvs` schema. Default
  bumped to 8 to match the MeshCore protocol standard.

## [2.2.0] - 2026-06-04
### Added
- `VIEW_HOME` tile-grid landing screen in Pager-stijl — eight tiles
  with PAX-drawn icons (Nodes, DM, Channel, Map, Advert, Settings,
  About, QR).
- Settings drilldown — six category tiles (Identity, Regulatory,
  Radio, Network, Region & Location, Brightness); each opens a focused
  field list.
- Per-app brightness controls — three sliders (display / keyboard /
  LED), cycling through 5/10/25/50/75/100%, persisted in NVS.
- `VIEW_ABOUT` — pulls version from `esp_app_get_description()`, plus
  authors, credits, license, source URL.
- Pager-style status header on every view — view name + inline
  DM/channel unread badges + RX/TX/battery.

### Changed
- Render dispatcher rewritten to a single-flush model — every
  `render_*()` writes the framebuffer without blitting; the dispatcher
  blits exactly once at the end. Kills the v2.1.x QR + emoji overlay
  flicker.
- `render.c` split per view: `render_settings.c`, `render_nodes.c`,
  `render_chat.c`, `render_channel.c`, `render_home.c`, `render_about.c`.
  Cross-file declarations in `render_internal.h`.
- `tanmatsu-lora` dependency switched from the CJ fork to upstream
  `nicolaielectronics/tanmatsu-lora ^0.3.0` (rx_boost landed upstream).
- Radio FW label bumped to `v3.2.0` (upstream `tanmatsu-radio`).

### Fixed
- QR overlay close hint clarified to `[ESC] [X] [Enter] to close`.
- Advert tile no longer dimmed as "soon" placeholder — it has an
  action (`HOME_ACTION_SEND_ADVERT`), so it's live.

[Unreleased]: https://github.com/CJvanSoest/meshcore/compare/v3.8.0...HEAD
[3.8.0]: https://github.com/CJvanSoest/meshcore/releases/tag/v3.8.0
[3.7.1]: https://github.com/CJvanSoest/meshcore/releases/tag/v3.7.1
[3.7.0]: https://github.com/CJvanSoest/meshcore/releases/tag/v3.7.0
[2.2.0]: https://github.com/CJvanSoest/meshcore/releases/tag/v2.2.0

