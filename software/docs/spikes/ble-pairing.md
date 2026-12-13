# Spike: secure BLE pairing for VESC Tool and OTA

Spike for [CycleIQ/peak#19](https://github.com/CycleIQ/peak/issues/19), under
[ADR-0006](https://github.com/CycleIQ/.github/blob/main/docs/adr/0006-vesc-tool-bridge-bonded-devices-only.md):
the VESC Tool bridge stays usable while riding, but only bonded devices reach
NUS or OTA.

**Status:** the prototype builds; on-device results are pending. The test
matrix below is the HW test. Every row is untested until Dawid runs it on the
bench.

## Question

VESC Tool doesn't pair on its own. Does the phone's or computer's OS start
pairing by itself when VESC Tool touches a protected characteristic? And on our
stack (NimBLE on the P4, the controller on the C6 over ESP-Hosted), do bonds
survive a display reboot and a C6 reset?

## What the prototype does

| Requirement (peak#19) | How |
| --- | --- |
| NUS and OTA need an encrypted, authenticated link (MITM, LE Secure Connections) | Every NUS and OTA characteristic has `*_ENC` and `*_AUTHEN` flags, including the subscribe (CCCD) writes (`peak_ble_gatt.c`). SC only: `CONFIG_BT_NIMBLE_SM_LEGACY=n`, `CONFIG_BT_NIMBLE_SM_SC_ONLY=1`. Peak pairs as DisplayOnly with MITM required. |
| The display shows a 6-digit passkey | A random passkey per pairing, shown full screen on LVGL's top layer (`ui/passkey.c`, a placeholder, not a design). It hides when pairing ends or the link drops. |
| Bonds stored in NVS | `CONFIG_BT_NIMBLE_NVS_PERSIST=y`, up to 3 bonds (`CONFIG_BT_NIMBLE_MAX_BONDS`, default). When full, a new bond replaces the oldest. |
| Pairing only in a temporary pairing mode | The configuration-mode boot (hold POWER+DOWN through the boot hold, the same gate as OTA) opens a 120 s pairing window. The window closes on timeout or after the first device bonds. Outside the window, NimBLE rejects every Pairing Request (`sm_sec_lvl = 1`). Bonded devices still re-encrypt with their stored keys. |

The access check happens twice:

1. The GATT layer refuses the access with "Insufficient Authentication". That
   error is what makes the client's OS start pairing.
2. `peak_ble.c` moves no data (NUS RX/TX, OTA commands, OTA status) unless the
   link is encrypted, authenticated, bonded and uses a 128-bit key
   (`peak_ble_security_link_trusted()`).

A bond that doesn't meet that bar, such as Just Works from a client with no
keyboard, is deleted right away and the link is dropped. A peer that lost its
keys and pairs again replaces its old bond only inside the window.

### Why bonds should survive both resets

- **Display (P4) reboot:** keys are in the P4's NVS and reload at start.
- **C6 reset:** the C6 is only the controller and stores no keys. On every
  host sync, NimBLE reloads the peers' identity keys (IRKs) into the
  controller's resolving list (`ble_hs_misc_restore_irks()`). That's what lets
  Peak recognise phones that use rotating private addresses. It needs
  `CONFIG_BT_NIMBLE_HS_PVCY=y`, which this change turns back on (it was `n`).
- The C6 image is controller-only, and its LE encryption is on by default
  (`CONFIG_BT_LE_SECURITY_ENABLE`), so the C6 image doesn't need to change.
  The bench test confirms it: if the C6 can't encrypt, pairing fails after
  the passkey step.

### Logs to capture during the bench test

`idf.py monitor` shows, under tag `peak_ble_sec`:

- `Pairing window open for 120 s` / `Pairing closed; only bonded devices can connect`
- `N bonded device(s) in NVS` at start
- `Paired: peer id … encrypted=1 authenticated=1 bonded=1 key_size=16`
- `Encrypted: …` when a bonded device reconnects
- `Encryption failed: status=…` when a device has keys Peak doesn't (or the other way round)
- `Refusing pairing …` / `Refusing repeat pairing outside the pairing window`

## Test matrix (HW test)

Bench setup: Peak powered on the bench, controller optional (VESC Tool needs a
CAN-connected ESC to show data, but pairing and NUS subscription work without
one). Start with no bonds: erase NVS once with
`parttool.py erase_partition --partition-name=nvs` (or `idf.py erase-flash`
and reflash), and forget "PEAK-xxxx" on every client.

For each client:

1. Boot in configuration mode (POWER+DOWN). Connect from the client. **Pairs?**
   The OS shows a passkey prompt, the display shows 6 digits, you enter them
   and VESC Tool connects and reads the ESC.
2. Reboot Peak normally (no combo). Reconnect. **Reconnects after display
   reboot?** It connects with no prompt and data flows.
3. Reset only the C6 (pulse RESET, J5 pin 2, to GND; see
   [c6-coprocessor.md](../c6-coprocessor.md)), let BLE come back, and
   reconnect. **After C6 reset?** Same as step 2. If the P4 doesn't recover
   the C6 without a reboot, note it: that's an ESP-Hosted recovery gap, not a
   bonding failure.
4. Negative check, once on any client: boot normally (pairing closed) and
   connect from a client that isn't bonded. NUS must not work, and the
   display must show no passkey.

| Client | Pairs? | Reconnects after display reboot? | After C6 reset? | Notes |
|---|---|---|---|---|
| VESC Tool Android | untested | untested | untested | |
| VESC Tool iOS | untested | untested | untested | |
| VESC Tool macOS | untested | untested | untested | |
| VESC Tool Windows | untested | untested | untested | |
| VESC Tool Linux | untested | untested | untested | |
| `ble-ota.py` (bleak) on macOS/Linux | untested | untested | untested | |

Mark a client you don't have as "untested (no device)".

### What to expect per platform

These are expectations from how each OS's BLE stack is documented to behave.
They are not results.

- **iOS, macOS (CoreBluetooth):** the OS shows the passkey dialog by itself
  on "Insufficient Authentication". The most likely to just work.
- **Android:** the stack starts bonding by itself on that error and shows a
  passkey dialog. On some versions the first write fails and the app has to
  retry. If VESC Tool gives up, disconnecting and reconnecting after pairing
  should work, because the bond is already stored.
- **Windows:** auto-pairing from an app's GATT access isn't reliable for
  devices that aren't paired yet. If it doesn't prompt, pair from
  Settings → Bluetooth → Add device during the pairing window, then open
  VESC Tool.
- **Linux (BlueZ):** BlueZ pairs on that error only if a pairing agent is
  running (for example `bluetoothctl` with `agent on` and `default-agent`).
  Otherwise pair first with `bluetoothctl pair <address>` during the window.
- **`ble-ota.py` (bleak):** on macOS, the first protected access
  (`start_notify` on OTA status) triggers the OS dialog. On Linux, the same
  BlueZ agent rule applies; bleak's `client.pair()` is an option if needed.
  OTA still needs configuration mode, so one configuration-mode boot covers
  both pairing and the upload.

## Recommendation

**Provisional: go, with caveats**, pending the matrix. The firmware side is
standard NimBLE SMP on the P4 and needs nothing from the C6 beyond LE
encryption, which its controller-only build has on by default. The risk is on
the clients' side:

- If **Windows or Linux** can't pair from inside VESC Tool, that's acceptable
  as long as pairing from the OS settings works: document "pair in the OS
  first" for desktop.
- If **Android or iOS VESC Tool** can't pair at all, fall back to this design:
  keep NUS open but **read-only** (telemetry and reading the configuration),
  and require a bond for writes that change the configuration and for OTA. The
  catch is that VESC Tool sends commands and receives replies over the same NUS
  characteristics, so read-only means filtering VESC commands by ID in the
  bridge. That's more work and more fragile, so treat it only as the fallback.
- If bonds don't survive a **C6 reset**, keep the design and fix recovery:
  make sure the host re-syncs (NimBLE reloads the IRKs on sync) once the C6
  restarts. That's ESP-Hosted recovery work (see peak#27), not pairing work.

## Notes for the real implementation (Track 4)

The project files no new issues right now. These are notes to turn into
Track 4 issues when that track is planned:

1. **Pairing mode from the display**, not from the boot combo (decision 6).
   The pairing UI (entering pairing mode, showing the passkey, the result)
   belongs to the UI design track.
2. **List and forget paired devices** in settings, plus "forget all". There's
   no way to remove a bond today except erasing NVS. The oldest-bond eviction
   at 3 bonds is a stopgap.
3. **Decide the bond limit** (3 now) and whether a new bond may evict an old
   one silently.
4. **"OTA installs only when the bike is stopped"** (decision 6) is not part of
   this spike. OTA is still gated only by configuration mode.
5. **Device name and privacy:** Peak still advertises the NUS UUID and
   `PEAK-xxxx` under its public address. Decide whether Peak should use a
   private address once it has bonds.
6. **`ble-ota.py` pairing:** if Linux needs it, add a `--pair` option that
   calls bleak's `pair()`.
7. **Update `ble-architecture.md` fully** once the matrix is in. This spike
   only corrects the line that said there's no pairing.

## Version sensitivity

- All the pairing code is in `components/peak_ble/peak_ble_security.c`, plus
  small hooks in `peak_ble.c` (a trust flag and the GAP event hand-off) and
  the characteristic flags in `peak_ble_gatt.c`. It uses only NimBLE host APIs
  from ESP-IDF v6.0.1 (the host runs on the P4), not ESP-Hosted APIs, so the
  move to ESP-Hosted 3.x (peak#24, peak#36) shouldn't touch it.
  `hosted_bt_start()` is unchanged, so the two branches shouldn't conflict.
- The C6 image changes in that move. LE encryption and the resolving list are
  controller features, so **rerun the "After C6 reset?" column after the 3.x
  move**.
- `BLE_GAP_EVENT_REPEAT_PAIRING` reaches the app only while
  `CONFIG_BT_NIMBLE_HANDLE_REPEAT_PAIRING_DELETION` is `n` (the default). If
  that option is ever turned on, the stack deletes old bonds itself, even
  outside the pairing window.
