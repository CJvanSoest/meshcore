# Bluetooth pairing

How to pair the MeshCore phone app with the Tanmatsu over Bluetooth, and how to
recover when pairing fails with a time out or **"Encryption is insufficient"**.

> **Version note.** Pairing was broken in **v3.8.0 to v3.8.2** (the first
> ESP-IDF 6 builds). Update the Tanmatsu to **v3.8.3 or newer** first. Pairing
> is confirmed with an iPhone; Android is not tested.

## How it works

- The badge advertises as a MeshCore companion under your owner name.
- Pairing uses a **fixed 6-digit code** that the phone asks for. The badge does
  not show a random code. Set it under **Settings → Bluetooth → Pairing code**;
  the default is `000000`.
- A finished pairing is stored as a **bond** on both sides, so later
  connections are encrypted without asking for the code again.
- The badge remembers up to **8 bonds**. See them under
  **Settings → Bluetooth → Paired devices**, together with the live status
  (`Radio`, `Advertising`, `Connection`).

## First pairing

1. On the Tanmatsu open **Settings → Bluetooth** and make sure **BLE companion**
   is on. Check the **Pairing code**.
2. Open the MeshCore phone app, tap connect and pick your Tanmatsu.
3. Enter the pairing code when the phone asks for it. The app shows the
   connection and your contacts.

## It fails: two parts

Pairing goes wrong when the phone and the badge disagree about the bond: one
side forgot it and the other did not. The phone then connects but cannot
encrypt, and the app shows **"Failed to fetch device info … Encryption is
insufficient"** or a time out.

Work through both parts in order. Do **part 1 only when the phone says
"Encryption is insufficient"** or the badge shows a bond the phone no longer
has. If pairing already worked once and the app only times out, skip to part 2.

> **Do not clear a working pairing.** Once pairing has succeeded, leave the
> bond on both sides. Clearing it and pairing again is what causes most of the
> time outs.

### Part 1: remove the old pairing on both sides

1. **Tanmatsu:** **Settings → Bluetooth → Paired devices**, move to
   **Clear all bonds** and press Enter **twice** (the second press confirms).
   The list must be empty afterwards.
2. **Phone:** open the Bluetooth settings, tap the info icon next to the
   Tanmatsu and choose **Forget This Device** (on Android: Unpair).

Both sides must be cleared. Clearing only one side brings the same error back.

### Part 2: pair again and recover from a time out

<p><img src="../../assets/screenshots/guide-ble-pairing-recovery.svg" width="640" alt="The phone app shows a pairing time out; close the app, start it again, connect to the Tanmatsu"></p>

The banner in the picture is illustrative; the wording differs per app version.

1. **Pair.** Open the MeshCore app, tap connect, pick your Tanmatsu and enter
   the pairing code.
2. **If the app times out, close it completely.** Swipe up from the bottom edge
   and hold to open the app switcher, then swipe the MeshCore card up. Going to
   the home screen only is not enough.
3. **Start the app again.** Keep the Tanmatsu close and Bluetooth on. If the
   app starts a connection by itself, tap **Cancel** on it.
4. **Connect to the Tanmatsu** (**Connect BLE**) and it works. Do not forget the
   device again on the phone, and do not clear the bonds on the badge.

The first attempt after clearing can still time out. That is the phone app
holding on to the old state; one restart fixes it, and later connections work
without errors.

## Still not working

- **Check the badge screen** (Settings → Bluetooth → Paired devices): `Radio`
  must say `up` and `Advertising` must say `yes (discoverable)`.
- **Check the badge version** in About; it must be 3.8.3 or newer.
- **Several MeshCore devices nearby** (other badges, T-Beam, Heltec): make sure
  the phone app connects to the Tanmatsu and not to another companion.
- **Read the console.** Connect the Tanmatsu over USB and watch the P4 console
  (see [Build / Deploy](Build-Deploy.md)). A pairing attempt logs
  `ble: connect`, `ble: passkey injected` and `ble: enc_change`:

  | `enc_change` status | Meaning |
  |---|---|
  | `0` with `enc=1 auth=1 bonded=1` | Paired and encrypted |
  | `13` | Time out, the phone did not finish pairing |
  | `1024 + n` | The badge rejected the pairing with Security Manager error `n` (`1035` = `0x0B`, key check failed) |
  | `1280 + n` | The phone rejected the pairing with error `n` |

  A `repeat pairing: dropped stale bond` line means the badge found an old bond
  for the phone, removed it and let the pairing retry.

## Related

- [Settings / NVS](../reference/Settings-NVS.md): the `ble.pin` key
- [UI / UX](../features/UI-UX.md): the Bluetooth category and the Paired devices view
