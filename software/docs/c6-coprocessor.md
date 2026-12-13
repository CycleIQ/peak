# ESP32-C6 co-processor firmware

The ESP32-P4 has no radio. Bluetooth runs on an ESP32-C6-MINI-1 (U3) that runs
Espressif's ESP-Hosted co-processor firmware and talks to the P4 over SDIO. The
P4 side is the managed component `espressif/esp_hosted`; the C6 side is a
separate firmware image that has to be built and flashed on its own.

This page says which source builds that image, how to build and flash it, and
how its version is kept in step with the P4.

## The rule

**The C6 image is built from the `slave` example of the same
`espressif/esp_hosted` version that `software/dependencies.lock` pins for the
P4, with the same ESP-IDF version as the P4 build.**

Today that is `espressif/esp_hosted` **2.12.8** and ESP-IDF **v6.0.1**.

The host checks this at connect time, but only for `major.minor` and only as a
warning (`host/drivers/transport/transport_drv.c`, `compare_fw_version()`):

```
Version mismatch: Host [x.y.z] > Co-proc [a.b.c] ==> Upgrade co-proc to avoid RPC timeouts
```

So a mismatch doesn't stop boot; it shows up as RPC timeouts or BLE that half
works. Treat that log line as a bug. Never set
`CONFIG_ESP_HOSTED_FW_VERSION_MISMATCH_WARNING_SUPPRESS`.

When the host component is upgraded (a change to `dependencies.lock`), the C6
image must be rebuilt from the new version and flashed in the same change.

## Build

Needs ESP-IDF v6.0.1 with the `esp32c6` target (the cloud environment has it).
Build outside the repository:

```sh
. "$IDF_PATH/export.sh"
export IDF_COMPONENT_CHECK_NEW_VERSION=0

# Use the version from software/dependencies.lock (espressif/esp_hosted).
HOSTED_VERSION=2.12.8

mkdir -p /tmp/c6 && cd /tmp/c6
idf.py create-project-from-example "espressif/esp_hosted==${HOSTED_VERSION}:slave"
cd slave
idf.py set-target esp32c6
idf.py build
```

The build prints `Building ESP-Hosted-MCU FW :: 2.12.8` and produces
`build/network_adapter.bin` plus the bootloader, partition table and
`ota_data_initial.bin`. `build/flash_args` lists all four with their offsets.

The defaults are right for Peak: SDIO transport, 4-bit bus, streaming mode,
high speed, Bluetooth controller only (`CONFIG_BT_CONTROLLER_ONLY=y`, the host
runs NimBLE), two 1920 KiB OTA slots in 4 MB flash. The C6's SDIO pins are
fixed in silicon (CMD 18, CLK 19, D0–D3 20–23), so there is nothing
board-specific to set yet. See "Open problems" for the settings that should
change.

Verified on 2026-12-13 in the cloud environment: the command above built
cleanly (1,247,408-byte `network_adapter.bin`). Building from the
`esp-hosted-mcu` submodule's `slave/` directory gives the same `sdkconfig` and
an image of the same size.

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

Wire pins 4, 5 and 6 to a USB cable, then from the `slave` build directory:

```sh
idf.py -p <C6 port> flash
```

If the port doesn't auto-reset into the bootloader, hold BOOT (pin 3) to GND,
pulse RESET (pin 2) to GND, release BOOT, then flash. The pin table comes from
the rev A PCB nets; check the cable's 5 V wiring against how the board is
powered before connecting pin 1.

### From the P4 over SDIO (not implemented)

`esp_hosted` 2.12.8 has a host-driven co-processor OTA API
(`esp_hosted_slave_ota_begin/write/end/activate` in
`host/api/include/esp_hosted_ota.h`, example `examples/host_performs_slave_ota`),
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

Decided by Dawid on 2026-12-13: delete `software/esp-hosted-mcu` and build the
C6 image from the registry release, as above (CycleIQ/peak#24). Why:

- The P4 build doesn't use the submodule; it uses the managed component. Two
  copies of the same library can drift apart, and nothing checks that they
  don't.
- Upstream has no git tag for 2.12.8 (tags start at `v2.12.12`), so the
  submodule can only be pinned to a bare commit. The registry gives an exact,
  hashed version, the same one `dependencies.lock` already records.
- One version number (`dependencies.lock`) then decides both images.
- It is a large third-party checkout that every clone and CI job pays for.

Peak's own C6 settings go in a small committed `sdkconfig.defaults` overlay
(follow-up below), not in a fork of the example.

## Open problems found

1. **The host's slave reset pin is unconnected.** The P4 build uses
   `CONFIG_ESP_HOSTED_SDIO_GPIO_RESET_SLAVE=54` with
   `CONFIG_ESP_HOSTED_SLAVE_RESET_ON_EVERY_HOST_BOOTUP=y` (component defaults).
   On rev A, P4 GPIO54 (pad 98) is not connected, and the C6's EN goes only to
   J5. So every P4 boot waits on a reset that never happens, and the C6 keeps
   its state across P4 restarts. `recover_hosted_bt_controller()` in
   `components/peak_ble/peak_ble.c` exists to work around exactly that. The
   one P4–C6 line besides SDIO is `C6_WKUP`: P4 GPIO5 ↔ C6 GPIO2. ESP-Hosted
   can use a GPIO for the slave to reset itself: host
   `CONFIG_ESP_HOSTED_SDIO_GPIO_RESET_SLAVE=5`, C6
   `CONFIG_ESP_SDIO_GPIO_RESET=2`. (The `5` in the edited local C6 config is
   the P4's pin number; on the C6 side it's GPIO2.) Needs a HW test.
2. **The host version isn't pinned in the manifest.** `software/main/idf_component.yml`
   asks for `espressif/esp_hosted: '*'`; only the lock file holds 2.12.8. The
   registry is at 3.x now, so a lock refresh would silently move the P4 to a
   new major version and break the pairing with the C6. Pin it (for example
   `~2.12.8`) and upgrade on purpose.
3. **The C6 image includes Wi-Fi.** Decision 5 is BLE only in v1. A BT-only
   image (`CONFIG_ESP_HOSTED_CP_WIFI=n`) drops Wi-Fi and coexistence from the
   C6. Do it with the overlay, together with removing `esp_wifi_remote` from
   the P4.

## Follow-ups

- CycleIQ/peak#24: remove the submodule, pin `espressif/esp_hosted` in the
  manifest, and add `software/coprocessor/` with the Peak `sdkconfig.defaults`
  overlay and a `build-c6.sh` that reads the version from `dependencies.lock`.
- CycleIQ/peak#25: build the C6 image in CI.
- CycleIQ/peak#26: ship the C6 image with each display release, and update it
  from the P4 over SDIO when its version differs (bike stopped).
- CycleIQ/peak#27: reset the C6 through `C6_WKUP` (problem 1).
- CycleIQ/peak#28: Bluetooth-only C6 image (problem 3).
