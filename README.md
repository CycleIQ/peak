# Peak

Peak is the handlebar display for the CycleIQ e-bike system. It shows speed,
assist level, battery and temperatures, and controls the
[CycleIQ ESC](https://github.com/CycleIQ/bldc) (a VESC fork) over CAN, using
the [CycleIQ protocol](https://github.com/CycleIQ/cycleiq-protocol). Legacy KT
controllers are also supported over UART.

- **ESP32-P4** runs the app: a 480×640 ST7701 panel with LVGL 9, three buttons
  (POWER, UP, DOWN), CAN, light and temperature sensors, and VIN sensing.
- **ESP32-C6** runs ESP-Hosted for Bluetooth LE: the VESC Tool bridge and
  firmware updates over BLE. There is no Wi-Fi.

This repo holds the firmware (`software/`). The PCB lives in
[`CycleIQ/peak-hardware`](https://github.com/CycleIQ/peak-hardware); the
current board is [rev A](https://github.com/CycleIQ/peak-hardware/releases/tag/rev-a),
the v1 hardware.

## Build

The firmware targets ESP-IDF **v6.0.1**. Install it with the
[ESP-IDF Installation Manager](https://docs.espressif.com/projects/esp-idf/en/v6.0.1/esp32p4/get-started/index.html)
or a `git clone` of `esp-idf` at tag `v6.0.1`, then activate it in each shell:

```sh
source ~/.espressif/tools/activate_idf_v6.0.1.sh   # EIM install
. "$IDF_PATH/export.sh"                            # or a manual install
export IDF_COMPONENT_CHECK_NEW_VERSION=0
```

Without `IDF_COMPONENT_CHECK_NEW_VERSION=0` the build can fail with "Missing
required kconfig option after retry".

```sh
git clone https://github.com/CycleIQ/peak.git
cd peak
git submodule update --init software/components/cycleiq_protocol
software/coprocessor/build-c6.sh    # the C6 image that peak.bin carries
cd software
idf.py set-target esp32p4
idf.py build
```

The app image is `software/build/peak.bin`. It carries the ESP32-C6
co-processor image, which the display installs on the C6 by itself when it
differs (see [software/docs/c6-coprocessor.md](software/docs/c6-coprocessor.md)). `sdkconfig` is generated from the
committed `sdkconfig.defaults`. After changing options in `idf.py menuconfig`,
run `idf.py save-defconfig` and commit the updated `sdkconfig.defaults`.

The controller backend is chosen in `idf.py menuconfig` under **Peak ESC**:
CycleIQ (CAN, the default) or KT (UART).

## Flash over USB

Connect the board's USB port and flash the full image (bootloader, partition
table and app) from `software/`:

```sh
idf.py -p PORT flash monitor
```

`PORT` is the serial device, for example `/dev/ttyACM0` or
`/dev/cu.usbmodem*`. Exit the monitor with `Ctrl+]`.

Flashing `peak.bin` is enough for the ESP32-C6 too: on its next boot the
display updates the C6 from the image it carries (bike stopped, a few seconds,
then one restart). A C6 can also be flashed directly over the J5 header; see
[software/docs/c6-coprocessor.md](software/docs/c6-coprocessor.md).

## Update over BLE

A board that already runs Peak firmware can be updated over Bluetooth with the
host tool in `software/scripts/ble-ota/`. Install its dependencies once:

```sh
cd software
python3 -m venv .venv
source .venv/bin/activate
python3 -m pip install -r scripts/ble-ota/requirements.txt
```

Boot the display in configuration mode by holding POWER+DOWN through the
initial power-button hold. It advertises as `PEAK-XXXX`, and accepts one
firmware transfer during that boot. Then:

```sh
python3 scripts/ble-ota/ble-ota.py --scan
python3 scripts/ble-ota/ble-ota.py build/peak.bin
python3 scripts/ble-ota/ble-ota.py --address <address> build/peak.bin
```

The tool checks and hashes the image before connecting, then writes it to the
inactive OTA slot. OTA and VESC Tool need a bonded device: pair during the
first 120 s after a configuration-mode boot, entering the passkey shown on
the display ([details](software/docs/spikes/ble-pairing.md)). If the connection drops, run it again; the transfer starts
over. The GATT protocol and the security plan are in
[software/docs/ble-architecture.md](software/docs/ble-architecture.md).

## Releases

Tagged versions (`vX.Y.Z`) are built by CI and published on the
[Releases page](https://github.com/CycleIQ/peak/releases) with `peak.bin` and
its SHA-256. Download `peak.bin` and pass it to the BLE tool:

```sh
sha256sum -c peak.bin.sha256
python3 scripts/ble-ota/ble-ota.py path/to/peak.bin
```

Builds of every pull request and of `main` are kept as the `peak-firmware`
artifact on their CI run.

## Contributing

Work is tracked in GitHub issues and follows the
[CycleIQ contributing guide](https://github.com/CycleIQ/.github/blob/main/CONTRIBUTING.md).
Repo-specific rules, the layout and the test commands are in
[AGENTS.md](AGENTS.md). Design docs are indexed in
[software/docs/README.md](software/docs/README.md).
