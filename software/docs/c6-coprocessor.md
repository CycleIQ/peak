# ESP32-C6 co-processor firmware

The ESP32-P4 has no radio. Bluetooth runs on an ESP32-C6-MINI-1 (U3) that runs
Espressif's ESP-Hosted co-processor firmware and talks to the P4 over SDIO. The
P4 side is the managed component `espressif/esp_hosted`; the C6 side is a
separate firmware image that has to be built and flashed on its own.

This page says which source builds that image, how to build and flash it, and
how its version is kept in step with the P4.

## The rule

**The C6 image is built from the ESP-Hosted co-processor example of the same
`espressif/esp_hosted` version that `software/dependencies.lock` pins for the
P4, with the same ESP-IDF version as the P4 build.**

Today that is `espressif/esp_hosted` **3.1.0** (pinned exactly in
`software/main/idf_component.yml`) and ESP-IDF **v6.0.1**.

The host compares versions at connect time but only warns on a mismatch, so a
mismatch doesn't stop boot; it shows up as RPC timeouts or BLE that half
works. Treat a version-mismatch warning in the boot log as a bug, and never
suppress it.

When the host component is upgraded (a change to `dependencies.lock`), the C6
image must be rebuilt from the new version and flashed in the same change.
ESP-Hosted's own upgrade order across a major version is co-processor first,
then host; a 2.x C6 with a 3.x P4 is listed as back-compatible, a 3.x C6 with
a 2.x P4 is not.

## Build

Needs ESP-IDF v6.0.1 with the `esp32c6` target (the cloud environment has it).
From the repository root:

```sh
. "$IDF_PATH/export.sh"
software/coprocessor/build-c6.sh          # optional argument: build directory
```

The script:

1. reads the `espressif/esp_hosted` version from `software/dependencies.lock`;
2. creates the registry example
   `bluetooth/esp_hosted_nimble/bleprph_minimal/cp` at exactly that version in
   `build-c6/` (gitignored), and pins the example's own `esp_hosted`
   dependency to it (the example asks for `'*'`);
3. builds for `esp32c6` with the example's `sdkconfig.defaults` and
   `sdkconfig.defaults.esp32c6`, then Peak's overrides from
   `software/coprocessor/sdkconfig.defaults`;
4. checks that the built version and Peak's overrides are what it expected,
   and prints the image path.

CI runs the same script on every PR (job `Build C6 co-processor (esp32c6)` in
`.github/workflows/ci.yml`) and uploads the image as the artifact
`c6-coprocessor-esp_hosted-<version>`.

Output: `build-c6/cp/build/eh_cp_bt_hosted_hci_mcu.bin` plus the bootloader,
partition table and `ota_data_initial.bin`; `build/flash_args` lists all four
with their offsets.

### What the image is

ESP-Hosted 3.x has no single `slave` project any more; each example has its
own co-processor (`cp/`) project. Peak uses the NimBLE one,
`bluetooth/esp_hosted_nimble/bleprph_minimal/cp`: Bluetooth controller only
(`CONFIG_BT_CONTROLLER_ONLY=y`, NimBLE runs on the P4), HCI over the SDIO bus
(VHCI), **no Wi-Fi** (`CONFIG_ESP_HOSTED_CP_FEAT_WIFI` off), SDIO transport,
two 1792 KiB OTA slots in 4 MB flash. The C6's SDIO pins are fixed in silicon
(CMD 18, CLK 19, D0–D3 20–23).

Peak's overrides (`software/coprocessor/sdkconfig.defaults`), each with its
reason in the file:

- `CONFIG_EH_TRANSPORT_CP_SDIO_MODE_STREAM=y`: the 3.x default datapath
  (software aggregation) needs an ESP-IDF patched past the 4092-byte SDIO send
  cap, which v6.0.1 doesn't have; the build refuses to run on it. Stream is
  what the 2.12.8 image used, and the 3.x host adapts to it.

Verified on 2026-12-13 in the cloud environment: the script built cleanly, a
676,608-byte application image. The previous 2.12.8 `slave` image (Wi-Fi and
Bluetooth) was 1,247,408 bytes.

### P4 side of 3.x

- Bluetooth: `CONFIG_ESP_HOSTED_HOST_FEAT_BT=y` replaces the removed
  `CONFIG_ESP_HOSTED_ENABLE_BT_NIMBLE`, and `peak_ble` binds NimBLE to the
  hosted HCI with `esp_hosted_bt_host_stack_setup()` after it has brought the
  controller up itself (so the stale-controller recovery still runs).
- `CONFIG_ESP_HOSTED_HOST_SDIO_USE_MEMPOOL=y` keeps SDIO packet buffers in a
  pool allocated once, as 2.x did by default, instead of allocating each
  packet on the DMA heap. 2.x's `CONFIG_ESP_HOSTED_MEMPOOL_PREFER_SPIRAM` no
  longer exists.
- The C6 image registers its Bluetooth feature at boot
  (`CONFIG_ESP_HOSTED_CP_FEAT_BT_AUTO_INIT=y`) but doesn't start the
  controller (`CONFIG_ESP_HOSTED_CP_AUTO_START_BT_ON_HOSTED_INIT` is off), so
  the P4 still initializes and enables it, as with 2.x.

## Flash

### Over the J5 debug header (development and recovery)

J5 (`Conn_DEBUG_C6`, JST SH 6-pin) goes to the C6's native USB Serial/JTAG:

| J5 pin | Signal | C6 pin |
| --- | --- | --- |
| 1 | +5V (board 5 V rail) | |
| 2 | RESET | EN / CHIP_PU (10 k pull-up, R707) |
| 3 | BOOT | GPIO9 |
| 4 | USB D+ (33 Ω, R709) | GPIO13 |
| 5 | USB D− (33 Ω, R710) | GPIO12 |
| 6 | GND | |

Wire pins 4, 5 and 6 to a USB cable, then from `build-c6/cp`:

```sh
idf.py -p <C6 port> flash
```

If the port doesn't auto-reset into the bootloader, hold BOOT (pin 3) to GND,
pulse RESET (pin 2) to GND, release BOOT, then flash. The pin table comes from
the rev A PCB nets; check the cable's 5 V wiring against how the board is
powered before connecting pin 1.

### From the P4 over SDIO (not implemented)

`esp_hosted` 3.1.0 has a host-driven co-processor OTA API
(`esp_hosted_slave_ota_begin/write/end/activate`, example
`examples/ota/coprocessor_ota`),
and the C6 image already has two OTA slots. Peak doesn't use it yet. It is the
only way to update the C6 in a sealed display, so it's a follow-up (below).

## What was on the C6 before this page

Recovered from Dawid's local checkout (`software/esp-hosted-mcu/slave/`):

- The last C6 image was built on 2026-07-08 from the `esp-hosted-mcu`
  submodule at `724065d` (2.12.8), with ESP-IDF **v5.5.1** and default
  settings. The P4 now builds with v6.0.1. The ESP-Hosted wire protocol
  doesn't depend on the IDF version, but rebuild with v6.0.1 so both images
  come from one toolchain.
- That `sdkconfig` was edited 20 minutes after the build
  (`CONFIG_ESP_SDIO_DEFAULT_SPEED=y`, `CONFIG_ESP_SDIO_GPIO_RESET=5`), and the
  build directory doesn't contain an image with those settings. So it isn't
  known which of the two configurations is on the board. The HW test below
  replaces it with a known image.

## Decision: remove the `esp-hosted-mcu` submodule

Decided by Dawid on 2026-12-13, and done in CycleIQ/peak#24 together with the
move to 3.1.0: `software/esp-hosted-mcu` is gone and the C6 image is built
from the registry release, as above. Why:

- The P4 build doesn't use the submodule; it uses the managed component. Two
  copies of the same library can drift apart, and nothing checks that they
  don't.
- Upstream had no git tag for 2.12.8, so the submodule could only be pinned
  to a bare commit. The registry gives an exact, hashed version, the same one
  `dependencies.lock` already records.
- One version number (`dependencies.lock`) then decides both images.
- It is a large third-party checkout that every clone and CI job pays for.

Peak's own C6 settings go in the small committed overlay
`software/coprocessor/sdkconfig.defaults`, not in a fork of the example.

## Resetting the C6

Rev A has no P4 line to the C6's EN. The one P4–C6 line besides SDIO is
`C6_WKUP`: **P4 GPIO5 ↔ C6 GPIO2** (from the rev A PCB nets). Peak uses it as
ESP-Hosted's reset line (CycleIQ/peak#27):

- P4, `software/sdkconfig.defaults`: `CONFIG_ESP_HOSTED_HOST_RESET_GPIO=5`,
  with the default strategy "reset on every host boot"
  (`CONFIG_ESP_HOSTED_HOST_CP_RESET_STRATEGY_ALWAYS`). The host drives the
  pin push-pull, parked HIGH, and pulses it LOW for about 10 ms.
  `CONFIG_ESP_HOSTED_P4_DEV_BOARD_NONE=y` must stay next to it: without it
  the board choice briefly defaults to the P4 Function EV Board while the
  defaults load, which locks the reset pin's range to 54 and silently drops
  the `5`.
- C6, `software/coprocessor/sdkconfig.defaults`:
  `CONFIG_EH_TRANSPORT_CP_SDIO_GPIO_RESET=2`. The C6 configures GPIO2 as an
  input with pull-up and calls `esp_restart()` on the rising edge after a LOW
  of at least 2 ms (`coprocessor/eh_cp_core/src/eh_cp_core.c`,
  `gpio_resetpin_isr_handler`). GPIO2 isn't a C6 strapping pin, and nothing
  else in the P4 firmware uses GPIO5.

Limits:

- It is a **software** restart. It can't recover a C6 whose interrupts are
  dead or that sits in its ROM bootloader; only EN (J5 pin 2) can. The next
  PCB revision should route a P4 GPIO to the C6's EN (CHIP_PU).
- While the P4 is in deep sleep GPIO5 isn't driven, so the C6's pull-up holds
  the line HIGH; the next P4 boot pulses it and restarts the C6.
- `recover_hosted_bt_controller()` in `components/peak_ble/peak_ble.c` stays
  as the fallback for when that restart doesn't happen (an old C6 image
  without the reset pin, or a C6 that missed the pulse). With the reset
  working, its "left active by a prior P4 boot" warning shouldn't appear.

## Open problems found

1. **The host's default reset pin is unconnected.** ESP-Hosted's P4 default
   is reset GPIO54, pulsed on every host boot. On rev A, P4 GPIO54 (pad 98) is
   not connected and the C6's EN goes only to J5, so the P4 never reset the
   C6 and the C6 kept its state across P4 restarts. Fixed in
   CycleIQ/peak#27, see "Resetting the C6" below.
2. **The host version wasn't pinned in the manifest** (`'*'`). Fixed in
   CycleIQ/peak#24: pinned to `==3.1.0`.
3. **The C6 image included Wi-Fi.** Fixed in CycleIQ/peak#24: the 3.x image
   Peak builds is Bluetooth-only (CycleIQ/peak#28).

## Follow-ups

- CycleIQ/peak#26: ship the C6 image with each display release, and update it
  from the P4 over SDIO when its version differs (bike stopped).
