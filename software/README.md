| Supported Targets | ESP32 | ESP32-C2 | ESP32-C3 | ESP32-C5 | ESP32-C6 | ESP32-C61 | ESP32-H2 | ESP32-H21 | ESP32-H4 | ESP32-P4 | ESP32-S2 | ESP32-S3 | Linux |
| ----------------- | ----- | -------- | -------- | -------- | -------- | --------- | -------- | --------- | -------- | -------- | -------- | -------- | ----- |

# PEAK firmware

## Toolchain setup

The firmware targets ESP-IDF **v6.0.1**. Install it with the
[ESP-IDF Installation Manager](https://docs.espressif.com/projects/esp-idf/en/v6.0.1/esp32p4/get-started/index.html)
or a plain `git clone` of `esp-idf` at tag `v6.0.1`, then activate it in each
new shell:

```bash
# EIM install
source ~/.espressif/tools/activate_idf_v6.0.1.sh
# or a manual install
. "$IDF_PATH/export.sh"
```

Clone with submodules and build from this directory:

```bash
git clone --recurse-submodules https://github.com/CycleIQ/peak.git
cd peak/software
idf.py set-target esp32p4
idf.py build
```

`sdkconfig` is generated from the committed `sdkconfig.defaults` and is not
tracked. After changing options in `idf.py menuconfig`, run
`idf.py save-defconfig` and commit the updated `sdkconfig.defaults`.

## Direct BLE OTA update

Install the PC-side OTA helper dependencies once from the repository root:

```bash
python3 -m venv .venv
source .venv/bin/activate
python3 -m pip install -r scripts/ble-ota/requirements.txt
```

Boot the display in configuration mode by holding POWER+DOWN through the
initial power-button hold. The display advertises as `PEAK-XXXX`; configuration
mode authorizes a direct firmware transfer over BLE for that boot.

```bash
python3 scripts/ble-ota/ble-ota.py --scan
python3 scripts/ble-ota/ble-ota.py build/peak.bin
```

Use a discovered platform address to select a device explicitly:

```bash
python3 scripts/ble-ota/ble-ota.py --address <address> build/peak.bin
```

The helper validates and hashes the local image before connecting, then streams
it directly to the inactive OTA partition with acknowledged, sequential GATT
writes. Wi-Fi and an HTTP server are not involved. A disconnect aborts the v1
transfer; reconnect and restart it from offset zero.

See [docs/ble-architecture.md](docs/ble-architecture.md) for the GATT protocol,
ownership model, authorization policy, future mobile-service boundary, security
hardening plan, and hardware verification matrix.


(See the README.md file in the upper level 'examples' directory for more information about examples.)

## How to use example

Follow detailed instructions provided specifically for this example.

Select the instructions depending on Espressif chip installed on your development board:

- [ESP32 Getting Started Guide](https://docs.espressif.com/projects/esp-idf/en/stable/get-started/index.html)
- [ESP32-S2 Getting Started Guide](https://docs.espressif.com/projects/esp-idf/en/latest/esp32s2/get-started/index.html)


## Example folder contents

The project **hello_world** contains one source file in C language [hello_world_main.c](main/hello_world_main.c). The file is located in folder [main](main).

ESP-IDF projects are built using CMake. The project build configuration is contained in `CMakeLists.txt` files that provide set of directives and instructions describing the project's source files and targets (executable, library, or both).

Below is short explanation of remaining files in the project folder.

```
├── CMakeLists.txt
├── pytest_hello_world.py      Python script used for automated testing
├── main
│   ├── CMakeLists.txt
│   └── hello_world_main.c
└── README.md                  This is the file you are currently reading
```

For more information on structure and contents of ESP-IDF projects, please refer to Section [Build System](https://docs.espressif.com/projects/esp-idf/en/latest/esp32/api-guides/build-system.html) of the ESP-IDF Programming Guide.

## Troubleshooting

* Program upload failure

    * Hardware connection is not correct: run `idf.py -p PORT monitor`, and reboot your board to see if there are any output logs.
    * The baud rate for downloading is too high: lower your baud rate in the `menuconfig` menu, and try again.

## Technical support and feedback

Please use the following feedback channels:

* For technical queries, go to the [esp32.com](https://esp32.com/) forum
* For a feature request or bug report, create a [GitHub issue](https://github.com/espressif/esp-idf/issues)

We will get back to you as soon as possible.
